#include "core/Compressor.hpp"

#include "core/ImageCodec.hpp"
#include "core/Jbig2.hpp"
#include "core/Language.hpp"

#include <qpdf/Buffer.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <map>
#include <set>

namespace pdfkram
{

namespace
{

using Matrix = std::array<double, 6>; // a b c d e f

constexpr Matrix Identity{1, 0, 0, 1, 0, 0};

// Applies m first, then n
Matrix multiply(const Matrix& m, const Matrix& n)
{
    return {m[0] * n[0] + m[1] * n[2],        m[0] * n[1] + m[1] * n[3],        m[2] * n[0] + m[3] * n[2],
            m[2] * n[1] + m[3] * n[3],        m[4] * n[0] + m[5] * n[2] + n[4], m[4] * n[1] + m[5] * n[3] + n[5]};
}

Matrix to_matrix(QPDFObjectHandle array)
{
    Matrix matrix = Identity;
    if (array.isArray() && array.getArrayNItems() == 6)
    {
        for (int i = 0; i < 6; ++i)
        {
            if (QPDFObjectHandle item = array.getArrayItem(i); item.isNumber())
                matrix[static_cast<std::size_t>(i)] = item.getNumericValue();
        }
    }
    return matrix;
}

// `dpi` is the lowest an image is drawn at, it has to stay sharp where it's drawn largest
struct Placement
{
    double                   dpi = 0.0;
    std::vector<std::size_t> pages;
};

class PlacementScanner final : public QPDFObjectHandle::ParserCallbacks
{
public:
    PlacementScanner(std::map<QPDFObjGen, Placement>& placements, std::size_t page, QPDFObjectHandle resources, const Matrix& ctm,
                     int depth = 0)
        : m_placements(placements), m_page(page), m_resources(std::move(resources)), m_depth(depth)
    {
        m_stack.push_back(ctm);
    }

    void handleObject(QPDFObjectHandle object) override
    {
        if (!object.isOperator())
        {
            m_operands.push_back(object);
            return;
        }

        const std::string op = object.getOperatorValue();
        if (op == "q")
            m_stack.push_back(m_stack.back());
        else if (op == "Q")
        {
            if (m_stack.size() > 1)
                m_stack.pop_back();
        }
        else if (op == "cm" && m_operands.size() == 6)
        {
            Matrix matrix{};
            bool   valid = true;
            for (std::size_t i = 0; i < 6; ++i)
            {
                valid     = valid && m_operands[i].isNumber();
                matrix[i] = valid ? m_operands[i].getNumericValue() : 0.0;
            }
            if (valid)
                m_stack.back() = multiply(matrix, m_stack.back());
        }
        else if (op == "Do" && m_operands.size() == 1 && m_operands[0].isName())
            draw(m_operands[0].getName());
        m_operands.clear();
    }

    void handleEOF() override {}

private:
    void draw(const std::string& name)
    {
        QPDFObjectHandle xobjects = m_resources.isDictionary() ? m_resources.getKey("/XObject") : QPDFObjectHandle::newNull();
        if (!xobjects.isDictionary())
            return;
        QPDFObjectHandle xobject = xobjects.getKey(name);
        if (!xobject.isStream())
            return;

        QPDFObjectHandle dict    = xobject.getDict();
        const Matrix&    ctm     = m_stack.back();
        if (dict.getKey("/Subtype").isNameAndEquals("/Image"))
        {
            const double inches_x = std::hypot(ctm[0], ctm[1]) / 72.0;
            const double inches_y = std::hypot(ctm[2], ctm[3]) / 72.0;
            if (inches_x <= 0.0 || inches_y <= 0.0 || !dict.getKey("/Width").isInteger() || !dict.getKey("/Height").isInteger())
                return;
            const double dpi = std::min(dict.getKey("/Width").getIntValue() / inches_x, dict.getKey("/Height").getIntValue() / inches_y);
            auto [it, inserted] = m_placements.emplace(xobject.getObjGen(), Placement{.dpi = dpi});
            if (!inserted)
                it->second.dpi = std::min(it->second.dpi, dpi);
            if (it->second.pages.empty() || it->second.pages.back() != m_page)
                it->second.pages.push_back(m_page);
        }
        else if (dict.getKey("/Subtype").isNameAndEquals("/Form") && m_depth < 16)
        {
            QPDFObjectHandle resources = dict.getKey("/Resources");
            PlacementScanner inner(m_placements, m_page, resources.isDictionary() ? resources : m_resources,
                                   multiply(to_matrix(dict.getKey("/Matrix")), ctm), m_depth + 1);
            try
            {
                xobject.parseAsContents(&inner);
            } catch (const std::exception&)
            {
                // A damaged form doesn't stop the rest of the page
            }
        }
    }

    std::map<QPDFObjGen, Placement>& m_placements;
    std::size_t                      m_page;
    QPDFObjectHandle              m_resources;
    int                           m_depth;
    std::vector<Matrix>           m_stack;
    std::vector<QPDFObjectHandle> m_operands;
};

// 0 unless JPEG can store the color space, i.e. gray or RGB, plain or through an ICC profile
int jpeg_components(QPDFObjectHandle color_space)
{
    if (color_space.isNameAndEquals("/DeviceGray") || color_space.isNameAndEquals("/CalGray"))
        return 1;
    if (color_space.isNameAndEquals("/DeviceRGB") || color_space.isNameAndEquals("/CalRGB"))
        return 3;
    if (color_space.isArray() && color_space.getArrayNItems() == 2 && color_space.getArrayItem(0).isNameAndEquals("/ICCBased"))
    {
        QPDFObjectHandle profile = color_space.getArrayItem(1);
        if (profile.isStream() && profile.getDict().getKey("/N").isInteger())
        {
            const long long n = profile.getDict().getKey("/N").getIntValue();
            return n == 1 || n == 3 ? static_cast<int>(n) : 0;
        }
    }
    if (color_space.isArray() && color_space.getArrayNItems() == 2 &&
        (color_space.getArrayItem(0).isNameAndEquals("/CalGray") || color_space.getArrayItem(0).isNameAndEquals("/CalRGB")))
        return color_space.getArrayItem(0).isNameAndEquals("/CalGray") ? 1 : 3;
    return 0;
}

std::vector<std::string> filters(QPDFObjectHandle dict)
{
    std::vector<std::string> names;
    QPDFObjectHandle         filter = dict.getKey("/Filter");
    if (filter.isName())
        names.push_back(filter.getName());
    else if (filter.isArray())
    {
        for (QPDFObjectHandle item : filter.getArrayAsVector())
            names.push_back(item.isName() ? item.getName() : "?");
    }
    return names;
}

ImageUse describe(QPDFObjectHandle image, const Placement& placement)
{
    QPDFObjectHandle dict = image.getDict();
    ImageUse         use{.dpi = placement.dpi, .pages = placement.pages};
    if (dict.getKey("/Width").isInteger())
        use.width = static_cast<int>(dict.getKey("/Width").getIntValue());
    if (dict.getKey("/Height").isInteger())
        use.height = static_cast<int>(dict.getKey("/Height").getIntValue());
    if (dict.getKey("/BitsPerComponent").isInteger())
        use.bits = static_cast<int>(dict.getKey("/BitsPerComponent").getIntValue());
    use.components = jpeg_components(dict.getKey("/ColorSpace"));
    use.bytes      = static_cast<std::uint64_t>(dict.getKey("/Length").isInteger() ? dict.getKey("/Length").getIntValue() : 0);
    if (use.bytes == 0)
    {
        // A stream copied from another file has no length until it's written
        try
        {
            use.bytes = image.getRawStreamData()->getSize();
        } catch (const std::exception&)
        {
        }
    }

    bool decodable = true;
    for (const std::string& name : filters(dict))
    {
        if (name == "/ASCII85Decode" || name == "/ASCIIHexDecode")
            continue;
        use.filter = name == "/DCTDecode" ? "JPEG" : name == "/FlateDecode" ? "Flate" : name.substr(1, name.size() - 7);
        decodable  = decodable && (name == "/FlateDecode" || name == "/LZWDecode" || name == "/RunLengthDecode" || name == "/DCTDecode");
    }
    if (use.filter.empty())
        use.filter = "none";

    const bool mask = dict.getKey("/ImageMask").isBool() && dict.getKey("/ImageMask").getBoolValue();
    use.masked      = dict.hasKey("/Mask") || dict.hasKey("/SMask");
    use.supported   = decodable && !mask && !(dict.hasKey("/Mask") && dict.getKey("/Mask").isArray()) && !dict.hasKey("/Decode") &&
                    use.width > 0 && use.height > 0 && use.components != 0 && (use.bits == 8 || (use.bits == 1 && use.components == 1));
    return use;
}

QPDFObjectHandle image_stream(QPDF& pdf, const std::vector<std::uint8_t>& data, const char* filter, int width, int height)
{
    QPDFObjectHandle stream = QPDFObjectHandle::newStream(&pdf);
    stream.replaceStreamData(std::string(reinterpret_cast<const char*>(data.data()), data.size()), QPDFObjectHandle::newName(filter),
                             QPDFObjectHandle::newNull());
    QPDFObjectHandle dict = stream.getDict();
    dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    dict.replaceKey("/Width", QPDFObjectHandle::newInteger(width));
    dict.replaceKey("/Height", QPDFObjectHandle::newInteger(height));
    return stream;
}

// Replaces `image` with a form drawing the layers separate_text() makes of `pixels`, when there's
// enough text and that's smaller. The form keeps the image's object, so every page drawing the
// image draws the form, which fills the same unit square.
bool replace_with_layers(QPDFObjectHandle image, const RasterImage& pixels, const ImageUse& use, const CompressOptions& options,
                         std::size_t raw_size, CompressStats& stats)
{
    const std::optional<LayeredImage> layers = separate_text(pixels, use.dpi, options.target_dpi, options.grayscale);
    if (!layers)
        return false;
    const std::vector<std::uint8_t> background = encode_jpeg(layers->background, options.jpeg_quality);
    const std::vector<std::uint8_t> foreground = encode_jpeg(layers->foreground, options.jpeg_quality);
    const std::vector<std::uint8_t> mask       = encode_jbig2(layers->mask);
    const std::size_t               size       = background.size() + foreground.size() + mask.size();
    if (size >= raw_size)
        return false;

    QPDF&            pdf        = image.getQPDF();
    QPDFObjectHandle mask_image = image_stream(pdf, mask, "/JBIG2Decode", layers->mask.width, layers->mask.height);
    mask_image.getDict().replaceKey("/ImageMask", QPDFObjectHandle::newBool(true));
    mask_image.getDict().replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(1));
    const auto color_image = [&](const std::vector<std::uint8_t>& data, const RasterImage& layer) {
        QPDFObjectHandle stream = image_stream(pdf, data, "/DCTDecode", layer.width, layer.height);
        stream.getDict().replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
        stream.getDict().replaceKey("/ColorSpace", QPDFObjectHandle::newName(layer.components == 1 ? "/DeviceGray" : "/DeviceRGB"));
        return stream;
    };
    QPDFObjectHandle back = color_image(background, layers->background);
    QPDFObjectHandle fore = color_image(foreground, layers->foreground);
    fore.getDict().replaceKey("/Mask", mask_image);

    // Only optional content (a layer the image is on) still applies to the form
    QPDFObjectHandle dict = image.getDict();
    for (const std::string& key : dict.getKeys())
    {
        if (key != "/OC")
            dict.removeKey(key);
    }
    image.replaceStreamData("/Bg Do /Fg Do\n", QPDFObjectHandle::newNull(), QPDFObjectHandle::newNull());
    dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Form"));
    dict.replaceKey("/BBox", QPDFObjectHandle::newArray(QPDFObjectHandle::Rectangle(0, 0, 1, 1)));
    QPDFObjectHandle xobjects = QPDFObjectHandle::newDictionary();
    xobjects.replaceKey("/Bg", back);
    xobjects.replaceKey("/Fg", fore);
    QPDFObjectHandle resources = QPDFObjectHandle::newDictionary();
    resources.replaceKey("/XObject", xobjects);
    dict.replaceKey("/Resources", resources);

    stats.bytes_before += raw_size;
    stats.bytes_after += size;
    return true;
}

bool compress_image(QPDFObjectHandle image, const ImageUse& use, CompressOptions options, CompressStats& stats)
{
    ImageAction action = plan_image(use, options);
    if (action == ImageAction::None)
        return false;

    std::shared_ptr<Buffer> decoded;
    try
    {
        decoded = image.getStreamData(qpdf_dl_all);
    } catch (const std::exception&)
    {
        return false;
    }
    RasterImage pixels{.width = use.width, .height = use.height, .components = use.components, .bits = use.bits};
    if (decoded->getSize() < pixels.stride() * static_cast<std::size_t>(use.height))
        return false;
    pixels.pixels.assign(decoded->getBuffer(), decoded->getBuffer() + pixels.stride() * static_cast<std::size_t>(use.height));
    const std::size_t raw_size = image.getRawStreamData()->getSize();

    if (action == ImageAction::Separate)
    {
        if (replace_with_layers(image, pixels, use, options, raw_size, stats))
            return true;
        // Too little text, or the layers weren't smaller
        options.mrc = false;
        action      = plan_image(use, options);
        if (action == ImageAction::None)
            return false;
    }

    const bool bilevel   = action == ImageAction::Bilevel || action == ImageAction::Jbig2;
    const bool make_gray = !bilevel && options.grayscale && use.components == 3;
    if (make_gray || action == ImageAction::Bilevel)
        pixels = to_gray(pixels);
    if (const double scale = scale_factor(use, options); scale < 1.0)
        pixels = resize_image(pixels, std::max(1, static_cast<int>(std::lround(use.width * scale))),
                              std::max(1, static_cast<int>(std::lround(use.height * scale))));
    if (action == ImageAction::Bilevel)
        pixels = to_bilevel(pixels);

    const std::vector<std::uint8_t> data = bilevel ? encode_jbig2(pixels) : encode_jpeg(pixels, options.jpeg_quality);
    // A JPEG at its size has to save a fifth to be worth the lower quality
    const std::size_t limit = action == ImageAction::Recompress ? raw_size * 4 / 5 : raw_size;
    if (data.size() >= limit)
        return false;

    QPDFObjectHandle dict = image.getDict();
    image.replaceStreamData(std::string(reinterpret_cast<const char*>(data.data()), data.size()),
                            QPDFObjectHandle::newName(bilevel ? "/JBIG2Decode" : "/DCTDecode"), QPDFObjectHandle::newNull());
    dict.replaceKey("/Width", QPDFObjectHandle::newInteger(pixels.width));
    dict.replaceKey("/Height", QPDFObjectHandle::newInteger(pixels.height));
    dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(pixels.bits));
    if (make_gray || bilevel)
        dict.replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceGray"));
    dict.removeKey("/DecodeParms");

    stats.bytes_before += raw_size;
    stats.bytes_after += data.size();
    return true;
}

std::map<QPDFObjGen, Placement> placements(QPDF& pdf)
{
    std::map<QPDFObjGen, Placement> found;
    std::size_t                     index = 0;
    for (QPDFPageObjectHelper page : QPDFPageDocumentHelper(pdf).getAllPages())
    {
        PlacementScanner scanner(found, index++, page.getAttribute("/Resources", false), Identity);
        try
        {
            page.parseContents(&scanner);
        } catch (const std::exception&)
        {
            // Images of a page whose content can't be read stay as they are
        }
    }
    return found;
}

} // namespace

// Separating text pays off for scans of whole pages, not for pictures on a page
constexpr double MinScanDpi    = 150.0;
constexpr double MinScanPixels = 1'000'000.0;

double scale_factor(const ImageUse& use, const CompressOptions& options)
{
    if (use.bits != 8)
        return 1.0;
    // Black and white needs more pixels than gray to keep text readable
    const double target = options.bilevel ? std::max(options.target_dpi, 300.0) : options.target_dpi;
    return use.dpi > target * 1.1 ? target / use.dpi : 1.0;
}

ImageAction plan_image(const ImageUse& use, const CompressOptions& options)
{
    if (!use.supported)
        return ImageAction::None;
    if (use.bits == 1)
        return options.jbig2 ? ImageAction::Jbig2 : ImageAction::None;
    if (options.bilevel)
        return ImageAction::Bilevel;
    if (options.mrc && !use.masked && use.dpi >= MinScanDpi && static_cast<double>(use.width) * use.height >= MinScanPixels)
        return ImageAction::Separate;
    if (scale_factor(use, options) < 1.0)
        return ImageAction::Scale;
    if ((options.grayscale && use.components == 3) || use.filter != "JPEG")
        return ImageAction::Convert;
    return options.recompress_jpeg ? ImageAction::Recompress : ImageAction::None;
}

std::vector<ImageUse> analyze_images(QPDF& pdf)
{
    std::vector<ImageUse> uses;
    for (const auto& [id, placement] : placements(pdf))
    {
        QPDFObjectHandle image = pdf.getObjectByObjGen(id);
        if (image.isStream())
            uses.push_back(describe(image, placement));
    }
    return uses;
}

std::optional<CompressOptions> image_options(const ImageUse& use, std::span<const std::optional<CompressOptions>> pages)
{
    std::optional<CompressOptions> options;
    for (std::size_t page : use.pages)
    {
        if (page >= pages.size() || !pages[page])
            return std::nullopt;
        options = options ? gentler(*options, *pages[page]) : *pages[page];
    }
    return options;
}

CompressPreview preview_compression(const std::vector<ImageUse>& uses, const CompressOptions& options)
{
    const std::vector<std::optional<CompressOptions>> each(uses.size(), options);
    return preview_compression(uses, each);
}

CompressPreview preview_compression(const std::vector<ImageUse>& uses, std::span<const std::optional<CompressOptions>> options)
{
    CompressPreview preview;
    for (std::size_t i = 0; i < uses.size(); ++i)
    {
        const ImageUse& use = uses[i];
        preview.images++;
        preview.bytes += use.bytes;
        preview.max_dpi = std::max(preview.max_dpi, use.dpi);
        const ImageAction action = i < options.size() && options[i] ? plan_image(use, *options[i]) : ImageAction::None;
        switch (action)
        {
            case ImageAction::None: break;
            case ImageAction::Scale: preview.to_scale++; break;
            case ImageAction::Convert: preview.to_convert++; break;
            case ImageAction::Recompress: preview.to_recompress++; break;
            case ImageAction::Bilevel:
            case ImageAction::Jbig2: preview.to_bilevel++; break;
            case ImageAction::Separate: preview.to_separate++; break;
        }
        if (action != ImageAction::None)
            preview.bytes_touched += use.bytes;
    }
    return preview;
}

std::string describe_preview(const CompressPreview& preview, const CompressOptions& options)
{
    if (preview.images == 0)
        return tr("There are no images on the pages");

    std::string text = trn(preview.images, "{} image, {:.1Lf} MB, drawn at up to {:.0f} DPI", "{} images, {:.1Lf} MB, drawn at up to {:.0f} DPI",
                           preview.bytes / 1e6, preview.max_dpi);
    if (preview.to_scale > 0)
        text += trn(preview.to_scale, "\n- {} gets scaled down to {:.0f} DPI", "\n- {} get scaled down to {:.0f} DPI", options.target_dpi);
    if (preview.to_convert > 0)
        text += trn(preview.to_convert, "\n- {} gets stored as JPEG", "\n- {} get stored as JPEG");
    if (preview.to_recompress > 0)
        text += trn(preview.to_recompress, "\n- {} JPEG gets re-encoded at quality {}", "\n- {} JPEGs get re-encoded at quality {}",
                    options.jpeg_quality);
    if (preview.to_bilevel > 0)
        text += trn(preview.to_bilevel, "\n- {} gets stored black and white as JBIG2", "\n- {} get stored black and white as JBIG2");
    if (preview.to_separate > 0)
        text += trn(preview.to_separate, "\n- {} gets split into sharp text and a background at {:.0f} DPI",
                    "\n- {} get split into sharp text and a background at {:.0f} DPI", options.target_dpi);
    if (preview.to_change() == 0)
        text += tr("\nNothing would change with these settings");
    return text;
}

CompressStats compress_images(QPDF& pdf, const CompressOptions& options, const ProgressHandler& progress)
{
    const std::vector<std::optional<CompressOptions>> pages(QPDFPageDocumentHelper(pdf).getAllPages().size(), options);
    return compress_images(pdf, pages, progress);
}

CompressStats compress_images(QPDF& pdf, std::span<const std::optional<CompressOptions>> pages, const ProgressHandler& progress)
{
    CompressStats                         stats;
    const std::map<QPDFObjGen, Placement> images = placements(pdf);
    std::size_t                           done   = 0;
    for (const auto& [id, placement] : images)
    {
        if (progress)
            progress({.stage = Progress::Stage::Compressing, .done = done, .total = images.size()});
        ++done;
        QPDFObjectHandle image = pdf.getObjectByObjGen(id);
        if (!image.isStream())
            continue;
        ++stats.images;
        try
        {
            const ImageUse                       use     = describe(image, placement);
            const std::optional<CompressOptions> options = image_options(use, pages);
            if (options && compress_image(image, use, *options, stats))
                ++stats.images_changed;
        } catch (const std::exception&)
        {
            // Leave an image that fails as it is
        }
    }
    return stats;
}

} // namespace pdfkram
