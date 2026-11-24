#include "core/Jbig2.hpp"

#include <jbig2enc.h>
#include <leptonica/allheaders.h>

import std;

namespace pdfkram
{

namespace
{

struct PixDeleter
{
    void operator()(Pix* pix) const
    {
        pixDestroy(&pix);
    }
};

using PixPtr = std::unique_ptr<Pix, PixDeleter>;

// Leptonica keeps pixels in native 32 bit words; rows of bytes in reading order become that
// after a byte swap
PixPtr to_pix(const RasterImage& image, bool invert)
{
    PixPtr pix(pixCreate(image.width, image.height, image.bits));
    if (!pix)
    {
        throw std::runtime_error("Can't allocate an image");
    }

    auto*             data       = reinterpret_cast<std::uint8_t*>(pixGetData(pix.get()));
    const std::size_t pix_stride = static_cast<std::size_t>(pixGetWpl(pix.get())) * 4;
    for (int y = 0; y < image.height; ++y)
    {
        const std::uint8_t* source = &image.pixels[static_cast<std::size_t>(y) * image.stride()];
        std::uint8_t*       target = data + static_cast<std::size_t>(y) * pix_stride;
        for (std::size_t x = 0; x < image.stride(); ++x)
        {
            target[x] = invert ? static_cast<std::uint8_t>(~source[x]) : source[x];
        }
    }
    pixEndianByteSwap(pix.get());
    return pix;
}

// A 1 bit pix back as rows of bytes, where PDF calls black 0
RasterImage from_pix(Pix* pix)
{
    PixPtr copy(pixCopy(nullptr, pix));
    if (!copy)
    {
        throw std::runtime_error("Can't allocate an image");
    }
    pixEndianByteSwap(copy.get());
    RasterImage result{.width      = static_cast<int>(pixGetWidth(pix)),
                       .height     = static_cast<int>(pixGetHeight(pix)),
                       .components = 1,
                       .bits       = 1};
    result.pixels.resize(result.stride() * static_cast<std::size_t>(result.height));
    const auto*       data       = reinterpret_cast<const std::uint8_t*>(pixGetData(copy.get()));
    const std::size_t pix_stride = static_cast<std::size_t>(pixGetWpl(copy.get())) * 4;
    for (int y = 0; y < result.height; ++y)
    {
        const std::uint8_t* source = data + static_cast<std::size_t>(y) * pix_stride;
        std::uint8_t*       target = &result.pixels[static_cast<std::size_t>(y) * result.stride()];
        for (std::size_t x = 0; x < result.stride(); ++x)
        {
            target[x] = static_cast<std::uint8_t>(~source[x]);
        }
    }
    return result;
}

// One byte per pixel of a 1 bit pix, 1 where it's set
std::vector<std::uint8_t> pixel_bytes(Pix* pix)
{
    const int                 width  = pixGetWidth(pix);
    const int                 height = pixGetHeight(pix);
    const l_int32             wpl    = pixGetWpl(pix);
    const l_uint32*           data   = pixGetData(pix);
    std::vector<std::uint8_t> bytes(static_cast<std::size_t>(width) * height);
    for (int y = 0; y < height; ++y)
    {
        const l_uint32* line = data + static_cast<std::ptrdiff_t>(y) * wpl;
        for (int x = 0; x < width; ++x)
        {
            bytes[static_cast<std::size_t>(y) * width + x] = static_cast<std::uint8_t>(GET_DATA_BIT(line, x));
        }
    }
    return bytes;
}

struct ColorSums
{
    int                width      = 0;
    int                height     = 0;
    int                components = 1;
    std::vector<float> sums; // components per cell
    std::vector<float> weights;

    ColorSums(int w, int h, int c) :
        width(w),
        height(h),
        components(c),
        sums(static_cast<std::size_t>(w) * h * c),
        weights(static_cast<std::size_t>(w) * h)
    {
    }

    void add(std::size_t cell, const std::uint8_t* color, float weight)
    {
        for (int i = 0; i < components; ++i)
        {
            sums[cell * components + i] += weight * color[i];
        }
        weights[cell] += weight;
    }

    // The average of each cell. One without any color gets the average of the smallest block of
    // cells around it that has some, found by halving the grid: blocky, but these cells end up
    // hidden under the text or have no text to color.
    [[nodiscard]] RasterImage average(std::uint8_t fallback) const
    {
        std::vector<ColorSums> levels{*this};
        while (levels.back().width > 1 || levels.back().height > 1)
        {
            const ColorSums& fine = levels.back();
            ColorSums        coarse((fine.width + 1) / 2, (fine.height + 1) / 2, components);
            for (int y = 0; y < fine.height; ++y)
            {
                for (int x = 0; x < fine.width; ++x)
                {
                    const std::size_t from = static_cast<std::size_t>(y) * fine.width + x;
                    const std::size_t to   = static_cast<std::size_t>(y / 2) * coarse.width + x / 2;
                    for (int i = 0; i < components; ++i)
                    {
                        coarse.sums[to * components + i] += fine.sums[from * components + i];
                    }
                    coarse.weights[to] += fine.weights[from];
                }
            }
            levels.push_back(std::move(coarse));
        }
        // Down again, each empty cell taking its parent's average
        ColorSums& top = levels.back();
        if (top.weights[0] == 0.0f)
        {
            for (int i = 0; i < components; ++i)
            {
                top.sums[i] = fallback;
            }
            top.weights[0] = 1.0f;
        }
        for (std::size_t level = levels.size() - 1; level > 0; --level)
        {
            const ColorSums& coarse = levels[level];
            ColorSums&       fine   = levels[level - 1];
            for (int y = 0; y < fine.height; ++y)
            {
                for (int x = 0; x < fine.width; ++x)
                {
                    const std::size_t cell = static_cast<std::size_t>(y) * fine.width + x;
                    if (fine.weights[cell] > 0.0f)
                    {
                        continue;
                    }
                    const std::size_t parent = static_cast<std::size_t>(y / 2) * coarse.width + x / 2;
                    for (int i = 0; i < components; ++i)
                    {
                        fine.sums[cell * components + i] = coarse.sums[parent * components + i] / coarse.weights[parent];
                    }
                    fine.weights[cell] = 1.0f;
                }
            }
        }

        const ColorSums& filled = levels.front();
        RasterImage      image{.width = width, .height = height, .components = components, .bits = 8};
        image.pixels.resize(filled.sums.size());
        for (std::size_t cell = 0; cell < filled.weights.size(); ++cell)
        {
            for (int i = 0; i < components; ++i)
            {
                image.pixels[cell * components + i] = static_cast<std::uint8_t>(
                    std::clamp(std::lround(filled.sums[cell * components + i] / filled.weights[cell]), 0L, 255L));
            }
        }
        return image;
    }
};

// The brightness of the paper: what a fifth of the page is at least as bright as
int paper_level(const RasterImage& gray)
{
    std::array<std::size_t, 256> histogram{};
    for (std::uint8_t value : gray.pixels)
    {
        ++histogram[value];
    }
    std::size_t brighter = 0;
    for (int level = 255; level > 0; --level)
    {
        brighter += histogram[static_cast<std::size_t>(level)];
        if (brighter * 5 >= gray.pixels.size())
        {
            return level;
        }
    }
    return 0;
}

// The text gets its color from the foreground through the mask, so the mask needs the strokes as
// wide as they show, halfway between ink and the paper at 200. Black and white's 190 makes them
// bold and fills the holes of small letters.
constexpr int MaskLevel = 128;
// Text covering less than this share of the page isn't worth its own layer
constexpr double MinText = 0.002;
// Leptonica's halftone search wants this many pixels at 150 to 200 DPI
constexpr int MinSegmentEdge = 100;

} // namespace

std::vector<std::uint8_t> encode_jbig2(const RasterImage& image)
{
    if (image.bits != 1 || image.components != 1)
    {
        throw std::invalid_argument("JBIG2 takes black and white images only");
    }

    // Leptonica and JBIG2 call black 1, PDF calls it 0
    PixPtr pix = to_pix(image, true);
    // The padding bits past the right edge would otherwise show up as black
    pixSetPadBits(pix.get(), 0);

    int      length = 0;
    uint8_t* data   = jbig2_encode_generic(pix.get(), false, 0, 0, false, &length);
    if (!data)
    {
        throw std::runtime_error("JBIG2 encoding failed");
    }
    std::vector<std::uint8_t> result(data, data + length);
    std::free(data);
    return result;
}

std::optional<LayeredImage> separate_text(const RasterImage& image, double dpi, double target_dpi, bool gray)
{
    if (image.bits != 8 || (image.components != 1 && image.components != 3) || dpi <= 0.0)
    {
        throw std::invalid_argument("Only 8 bit gray and RGB images can be separated");
    }

    const RasterImage luma       = image.components == 3 ? to_gray(image) : image;
    const double      mask_scale = std::min(1.0, std::max(300.0, target_dpi) / dpi);
    const double      back_scale = std::min(1.0, target_dpi / dpi);
    const auto scaled = [](int size, double scale) { return std::max(1, static_cast<int>(std::lround(size * scale))); };
    const int  mask_width  = scaled(image.width, mask_scale);
    const int  mask_height = scaled(image.height, mask_scale);

    // The text: everything dark, as for black and white, but without the pictures
    const RasterImage gray_mask = mask_scale < 1.0 ? resize_image(luma, mask_width, mask_height) : luma;
    PixPtr            ink       = to_pix(to_bilevel(gray_mask, MaskLevel), true);
    pixSetPadBits(ink.get(), 0);
    // Leptonica takes large solid regions for halftones, which is what a picture is once everything
    // clearly darker than the paper is black. to_bilevel() evens out the paper first, which would
    // take the lighter parts of a picture for paper and leave the rest in pieces.
    PixPtr     dark(pixConvertTo1(to_pix(gray_mask, false).get(), static_cast<int>(paper_level(gray_mask) * 0.8)));
    const bool reduce = dpi * mask_scale >= 250.0;
    PixPtr     segment(!dark    ? nullptr
                       : reduce ? pixReduceRankBinaryCascade(dark.get(), 1, 0, 0, 0)
                                : pixClone(dark.get()));
    if (segment && pixGetWidth(segment.get()) >= MinSegmentEdge && pixGetHeight(segment.get()) >= MinSegmentEdge)
    {
        l_int32 found = 0;
        PixPtr  pictures(pixGenerateHalftoneMask(segment.get(), nullptr, &found, nullptr));
        if (pictures && found)
        {
            PixPtr full(reduce ? pixExpandReplicate(pictures.get(), 2) : pixClone(pictures.get()));
            // Their soft edges too
            if (full)
            {
                pixDilateBrick(full.get(), full.get(), 5, 5);
            }
            if (full)
            {
                pixRasterop(ink.get(), 0, 0, mask_width, mask_height, PIX_DST & PIX_NOT(PIX_SRC), full.get(), 0, 0);
            }
        }
    }
    l_int32 text = 0;
    if (pixCountPixels(ink.get(), &text, nullptr) != 0 || text < MinText * mask_width * mask_height)
    {
        return std::nullopt;
    }

    // The background leaves out the text and its blurred edges, which would leave a shadow around it
    PixPtr cover(pixDilateBrick(nullptr, ink.get(), 3, 3));
    // The color of the text comes from the middle of the strokes, where there is one: their edges
    // are part paper, and a cell of mostly edges would come out lighter than the one next to it
    PixPtr core(pixErodeBrick(nullptr, ink.get(), 3, 3));
    if (!cover || !core)
    {
        throw std::runtime_error("Can't allocate an image");
    }
    const std::vector<std::uint8_t> inked   = pixel_bytes(ink.get());
    const std::vector<std::uint8_t> covered = pixel_bytes(cover.get());
    const std::vector<std::uint8_t> middle  = pixel_bytes(core.get());

    const int          components  = gray ? 1 : image.components;
    const RasterImage& colors      = components == 1 ? luma : image;
    const int          back_width  = scaled(image.width, back_scale);
    const int          back_height = scaled(image.height, back_scale);
    // The text's colors change slowly: at 25 DPI, as DjVu has them, a cell spans enough strokes to
    // get their color right. Finer, the cells with only a few edge pixels come out blotchy.
    const int fore_width  = std::max(1, (mask_width + 11) / 12);
    const int fore_height = std::max(1, (mask_height + 11) / 12);
    ColorSums back(back_width, back_height, components);
    ColorSums fore(fore_width, fore_height, components);
    for (int y = 0; y < image.height; ++y)
    {
        const std::size_t mask_row = static_cast<std::size_t>(static_cast<long long>(y) * mask_height / image.height) *
                                     mask_width;
        const std::size_t back_row = static_cast<std::size_t>(static_cast<long long>(y) * back_height / image.height) *
                                     back_width;
        const std::size_t fore_row = static_cast<std::size_t>(static_cast<long long>(y) * fore_height / image.height) *
                                     fore_width;
        const std::uint8_t* row    = &colors.pixels[static_cast<std::size_t>(y) * colors.stride()];
        const std::uint8_t* lumas  = &luma.pixels[static_cast<std::size_t>(y) * luma.stride()];
        for (int x = 0; x < image.width; ++x)
        {
            const std::size_t at = mask_row + static_cast<std::size_t>(static_cast<long long>(x) * mask_width / image.width);
            const std::uint8_t* color = row + static_cast<std::size_t>(x) * components;
            if (inked[at])
            {
                const float darkness = 256.0f - lumas[x];
                fore.add(fore_row + static_cast<std::size_t>(static_cast<long long>(x) * fore_width / image.width),
                         color,
                         darkness * darkness * (middle[at] ? 64.0f : 1.0f));
            }
            if (!covered[at])
            {
                back.add(back_row + static_cast<std::size_t>(static_cast<long long>(x) * back_width / image.width),
                         color,
                         1.0f);
            }
        }
    }

    LayeredImage layers{.background = back.average(255), .foreground = fore.average(0), .mask = from_pix(ink.get())};
    return layers;
}

RasterImage to_bilevel(const RasterImage& gray, int threshold)
{
    if (gray.bits != 8 || gray.components != 1)
    {
        throw std::invalid_argument("Only 8 bit gray images can be turned black and white");
    }

    // Evening out the paper first takes care of shadows and yellowed pages. The threshold is high
    // enough that colored ink (orange is about 150) stays black while highlighter yellow (about
    // 225) goes white; Otsu's threshold tends to sit below colored text and loses it.
    PixPtr pix = to_pix(gray, false);
    PixPtr normalized(pixBackgroundNormSimple(pix.get(), nullptr, nullptr));
    PixPtr bilevel(pixConvertTo1(normalized ? normalized.get() : pix.get(), threshold));
    if (!bilevel)
    {
        throw std::runtime_error("Can't turn the image black and white");
    }

    pixEndianByteSwap(bilevel.get());
    RasterImage result{.width = gray.width, .height = gray.height, .components = 1, .bits = 1};
    result.pixels.resize(result.stride() * static_cast<std::size_t>(result.height));
    const auto*       data       = reinterpret_cast<const std::uint8_t*>(pixGetData(bilevel.get()));
    const std::size_t pix_stride = static_cast<std::size_t>(pixGetWpl(bilevel.get())) * 4;
    for (int y = 0; y < result.height; ++y)
    {
        const std::uint8_t* source = data + static_cast<std::size_t>(y) * pix_stride;
        std::uint8_t*       target = &result.pixels[static_cast<std::size_t>(y) * result.stride()];
        // Back to PDF's 1 is white
        for (std::size_t x = 0; x < result.stride(); ++x)
        {
            target[x] = static_cast<std::uint8_t>(~source[x]);
        }
    }
    return result;
}

} // namespace pdfkram
