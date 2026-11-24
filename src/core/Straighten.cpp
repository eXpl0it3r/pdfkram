#include "core/Straighten.hpp"

#include "core/ImageCodec.hpp"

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

// Skew below this isn't worth a turn; above it, it's no skew but a page at an angle
constexpr double MinAngle = 0.1;
constexpr double MaxAngle = 7.0;
// What Leptonica itself asks of a measurement before it deskews
constexpr float MinConfidence = 3.0f;
// Scanner edge is this dark; it reaches at most this far in
constexpr int    DarkLevel      = 100;
constexpr double EdgePercentile = 0.98;
constexpr double MaxTrim        = 0.15;
constexpr double ExtraTrim      = 0.004; // past the last dark line, for the blurred border
// A blank page has less ink than this, as a share of what's inside its margins; a page number or
// a punched hole stays below it, a line of text doesn't
constexpr double BlankMargin = 0.06;
constexpr int    InkLevel    = 128; // show-through from the back is lighter
constexpr double MaxInk      = 0.0005;

int luminance(const std::uint8_t* pixel)
{
    // Close enough for finding dark pixels, in RGBA and BGRA alike
    return (pixel[0] + 2 * pixel[1] + pixel[2]) / 4;
}

PixPtr gray_pix(const Image& page)
{
    PixPtr pix(pixCreate(page.width, page.height, 8));
    if (!pix)
    {
        throw std::runtime_error("Can't allocate an image");
    }
    for (int y = 0; y < page.height; ++y)
    {
        const std::uint8_t* row = &page.rgba[static_cast<std::size_t>(y) * page.width * 4];
        for (int x = 0; x < page.width; ++x)
        {
            pixSetPixel(pix.get(), x, y, static_cast<l_uint32>(luminance(row + static_cast<std::size_t>(x) * 4)));
        }
    }
    return pix;
}

// `page` turned clockwise by `angle` degrees about its middle, each pixel looked up bilinearly;
// what the turn uncovers is `fill`
Image turn(const Image& page, double angle, std::array<std::uint8_t, 4> fill)
{
    Image        turned  = page;
    const double radians = angle * std::numbers::pi / 180.0;
    const double cos     = std::cos(radians);
    const double sin     = std::sin(radians);
    const double cx      = (page.width - 1) / 2.0;
    const double cy      = (page.height - 1) / 2.0;
    for (int y = 0; y < page.height; ++y)
    {
        for (int x = 0; x < page.width; ++x)
        {
            // Clockwise on screen, y down: the source is the target turned back
            const double  sx  = cos * (x - cx) + sin * (y - cy) + cx;
            const double  sy  = -sin * (x - cx) + cos * (y - cy) + cy;
            std::uint8_t* out = &turned.rgba[(static_cast<std::size_t>(y) * page.width + x) * 4];
            if (sx < -1.0 || sy < -1.0 || sx > page.width || sy > page.height)
            {
                std::copy(fill.begin(), fill.end(), out);
                continue;
            }
            const int    x0 = static_cast<int>(std::floor(sx));
            const int    y0 = static_cast<int>(std::floor(sy));
            const double fx = sx - x0;
            const double fy = sy - y0;
            for (int c = 0; c < 4; ++c)
            {
                double value = 0.0;
                for (int dy = 0; dy < 2; ++dy)
                {
                    for (int dx = 0; dx < 2; ++dx)
                    {
                        const int    px     = x0 + dx;
                        const int    py     = y0 + dy;
                        const double weight = (dx ? fx : 1.0 - fx) * (dy ? fy : 1.0 - fy);
                        const double sample = px < 0 || py < 0 || px >= page.width || py >= page.height
                                                  ? fill[static_cast<std::size_t>(c)]
                                                  : page.rgba[(static_cast<std::size_t>(py) * page.width + px) * 4 + c];
                        value += weight * sample;
                    }
                }
                out[c] = static_cast<std::uint8_t>(std::clamp(std::lround(value), 0L, 255L));
            }
        }
    }
    return turned;
}

// How far the scanner edge reaches in from one side: for every line across that side, the run of
// dark pixels starting at the edge, of which nearly the longest counts, so a speck doesn't. Text
// never touches the edge, there's always paper between, so it can't pass for scanner edge, and
// the lines dark all the way in belong to the edge of the side next to it.
double dark_side(const Image& page, bool vertical, bool from_end)
{
    const int        size  = vertical ? page.width : page.height; // across the side, inwards
    const int        lines = vertical ? page.height : page.width; // along the side
    const int        limit = static_cast<int>(size * MaxTrim);
    std::vector<int> runs;
    runs.reserve(static_cast<std::size_t>(lines));
    for (int line = 0; line < lines; ++line)
    {
        // What straightening uncovered (transparent) leads up to the edge without being edge
        int  at_depth = 0;
        int  run      = 0;
        bool dark     = false;
        while (at_depth < limit)
        {
            const int at = from_end ? size - 1 - at_depth : at_depth;
            const std::uint8_t*
                pixel = &page.rgba[(static_cast<std::size_t>(vertical ? line : at) * page.width + (vertical ? at : line)) * 4];
            if (pixel[3] < 128 && !dark)
            {
                ++at_depth;
                continue;
            }
            if (pixel[3] < 128 || luminance(pixel) >= DarkLevel)
            {
                break;
            }
            dark = true;
            run  = ++at_depth;
        }
        // A line dark all the way in runs along the edge of the next side, not across this one
        if (at_depth < limit)
        {
            runs.push_back(dark ? run : 0);
        }
    }
    // Hardly a line that ends: that much dark is the page itself, a dark picture, no scanner edge
    if (runs.size() < static_cast<std::size_t>(lines) / 2)
    {
        return 0.0;
    }
    std::ranges::sort(runs);
    const int reach = runs[static_cast<std::size_t>((runs.size() - 1) * EdgePercentile)];
    return reach == 0 ? 0.0 : static_cast<double>(reach) / size + ExtraTrim;
}

} // namespace

PageAdjust find_adjust(const Image& page)
{
    PageAdjust adjust;
    if (page.width < 16 || page.height < 16)
    {
        return adjust;
    }

    PixPtr gray = gray_pix(page);
    PixPtr bilevel(pixConvertTo1(gray.get(), 130));
    float  angle      = 0.0f;
    float  confidence = 0.0f;
    if (bilevel && pixFindSkew(bilevel.get(), &angle, &confidence) == 0 && confidence >= MinConfidence &&
        std::abs(angle) >= MinAngle && std::abs(angle) <= MaxAngle)
    {
        // Leptonica gives the clockwise turn that straightens the page, which is what the angle is
        adjust.angle = std::round(angle * 100.0) / 100.0;
    }

    // The edges, on the page as it will look straightened
    const Image straight = adjust.angle != 0.0 ? turn(page, adjust.angle, {0, 0, 0, 0}) : page;
    adjust.left          = dark_side(straight, true, false);
    adjust.right         = dark_side(straight, true, true);
    adjust.top           = dark_side(straight, false, false);
    adjust.bottom        = dark_side(straight, false, true);
    return adjust;
}

PageAdjust find_page_adjust(const Source& source, int index, const PdfiumDocument* pdf)
{
    // About 150 DPI for a letter or A4 page: plenty for text lines and edges
    constexpr int Edge = 1600;
    if (source.kind == Source::Kind::Blank)
    {
        return {};
    }
    if (source.kind == Source::Kind::Image)
    {
        return find_adjust(decode_thumbnail(source.path, index, Edge));
    }
    if (!pdf)
    {
        throw std::runtime_error("The PDF isn't open");
    }
    return find_adjust(render_page(*pdf, index, 0, {.max_edge = Edge}));
}

bool is_blank(const Image& page)
{
    const int left = static_cast<int>(page.width * BlankMargin);
    const int top  = static_cast<int>(page.height * BlankMargin);
    if (page.width - 2 * left < 8 || page.height - 2 * top < 8)
    {
        return true;
    }

    PixPtr gray = gray_pix(page);
    Box*   box  = boxCreate(left, top, page.width - 2 * left, page.height - 2 * top);
    PixPtr inner(pixClipRectangle(gray.get(), box, nullptr));
    boxDestroy(&box);
    PixPtr ink(inner ? pixConvertTo1(inner.get(), InkLevel) : nullptr);
    if (!ink)
    {
        throw std::runtime_error("Can't look at the page");
    }
    // Specks smaller than about half a millimeter at 150 DPI are dust, whatever the resolution
    const int speck = std::max(2, std::max(page.width, page.height) / 400);
    PixPtr    marks(pixSelectBySize(ink.get(), speck, speck, 8, L_SELECT_IF_EITHER, L_SELECT_IF_GTE, nullptr));
    l_int32   count = 0;
    if (!marks || pixCountPixels(marks.get(), &count, nullptr) != 0)
    {
        throw std::runtime_error("Can't look at the page");
    }
    const double area = static_cast<double>(pixGetWidth(ink.get())) * pixGetHeight(ink.get());
    return count < area * MaxInk;
}

bool is_blank_page(const Source& source, const PageRef& page, const PdfiumDocument* pdf)
{
    // About 90 DPI for a letter or A4 page: a line of text is still lines, and it's quick
    constexpr int Edge = 1000;
    if (source.kind == Source::Kind::Blank)
    {
        return true;
    }
    if (source.kind == Source::Kind::Image)
    {
        return is_blank(adjust_image(decode_thumbnail(source.path, page.index, Edge), page.adjust));
    }
    if (!pdf)
    {
        throw std::runtime_error("The PDF isn't open");
    }
    return is_blank(render_page(*pdf, page.index, 0, {.max_edge = Edge}, page.adjust));
}

std::pair<double, double> shown_page_size(const Source& source, const PageRef& page, const PdfiumDocument* pdf)
{
    double width  = source.width;
    double height = source.height;
    if (source.kind == Source::Kind::Image)
    {
        // As make_image_page() sizes it
        const ImageInfo info = read_image_info(source.path, page.index);
        const auto      sane = [](double dpi) { return dpi >= 10.0 && dpi <= 4800.0 ? dpi : 96.0; };
        width                = info.width * 72.0 / sane(info.dpi_x);
        height               = info.height * 72.0 / sane(info.dpi_y);
        if (info.orientation >= 5)
        {
            std::swap(width, height);
        }
    }
    else if (source.kind == Source::Kind::Pdf)
    {
        if (!pdf)
        {
            throw std::runtime_error("The PDF isn't open");
        }
        // With the page's own rotation
        FS_SIZEF size{};
        if (!FPDF_GetPageSizeByIndexF(pdf->get(), page.index, &size))
        {
            throw std::runtime_error(std::format("Can't load page {}", page.index + 1));
        }
        width  = size.width;
        height = size.height;
    }
    width *= 1.0 - page.adjust.left - page.adjust.right;
    height *= 1.0 - page.adjust.top - page.adjust.bottom;
    if (page.rotation == 90 || page.rotation == 270)
    {
        std::swap(width, height);
    }
    return {width, height};
}

Image adjust_image(const Image& page, const PageAdjust& adjust)
{
    if (adjust.empty())
    {
        return page;
    }

    Image turned = adjust.angle != 0.0 ? turn(page, adjust.angle, {0xFF, 0xFF, 0xFF, 0xFF}) : page;

    const int left   = std::clamp(static_cast<int>(std::lround(adjust.left * page.width)), 0, page.width - 1);
    const int right  = std::clamp(static_cast<int>(std::lround(adjust.right * page.width)), 0, page.width - 1 - left);
    const int top    = std::clamp(static_cast<int>(std::lround(adjust.top * page.height)), 0, page.height - 1);
    const int bottom = std::clamp(static_cast<int>(std::lround(adjust.bottom * page.height)), 0, page.height - 1 - top);
    if (left == 0 && right == 0 && top == 0 && bottom == 0)
    {
        return turned;
    }

    Image trimmed{.width = page.width - left - right, .height = page.height - top - bottom};
    trimmed.rgba.resize(static_cast<std::size_t>(trimmed.width) * trimmed.height * 4);
    for (int y = 0; y < trimmed.height; ++y)
    {
        const std::uint8_t* from = &turned.rgba[(static_cast<std::size_t>(y + top) * page.width + left) * 4];
        std::copy(from,
                  from + static_cast<std::size_t>(trimmed.width) * 4,
                  &trimmed.rgba[static_cast<std::size_t>(y) * trimmed.width * 4]);
    }
    return trimmed;
}

} // namespace pdfkram
