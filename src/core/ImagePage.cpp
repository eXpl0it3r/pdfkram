#include <qpdf/Pl_Buffer.hh>
#include <qpdf/Pl_Flate.hh>

#include "core/ImagePage.hpp"

#include "core/ImageCodec.hpp"

import std;

namespace pdfkram
{

namespace
{

double sane_dpi(double dpi)
{
    return dpi >= 10.0 && dpi <= 4800.0 ? dpi : 96.0;
}

std::string as_string(const std::vector<std::uint8_t>& data)
{
    return {reinterpret_cast<const char*>(data.data()), data.size()};
}

// A stream of `data`, Flate-encoded already. The writer would encode it as well, but compressing
// would compare a JPEG with the unencoded size and take it every time.
QPDFObjectHandle flate_stream(QPDF& pdf, const std::vector<std::uint8_t>& data)
{
    Pl_Buffer buffer("image");
    Pl_Flate  deflate("image", &buffer, Pl_Flate::a_deflate);
    deflate.write(data.data(), data.size());
    deflate.finish();
    QPDFObjectHandle stream = QPDFObjectHandle::newStream(&pdf);
    stream.replaceStreamData(buffer.getString(), QPDFObjectHandle::newName("/FlateDecode"), QPDFObjectHandle::newNull());
    return stream;
}

QPDFObjectHandle make_raw_image(QPDF& pdf, const RasterImage& image)
{
    QPDFObjectHandle stream = flate_stream(pdf, image.pixels);
    QPDFObjectHandle dict   = stream.getDict();
    dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    dict.replaceKey("/Width", QPDFObjectHandle::newInteger(image.width));
    dict.replaceKey("/Height", QPDFObjectHandle::newInteger(image.height));
    dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(image.bits));
    dict.replaceKey("/ColorSpace", QPDFObjectHandle::newName(image.components == 1 ? "/DeviceGray" : "/DeviceRGB"));

    if (!image.alpha.empty())
    {
        QPDFObjectHandle mask      = flate_stream(pdf, image.alpha);
        QPDFObjectHandle mask_dict = mask.getDict();
        mask_dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
        mask_dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
        mask_dict.replaceKey("/Width", QPDFObjectHandle::newInteger(image.width));
        mask_dict.replaceKey("/Height", QPDFObjectHandle::newInteger(image.height));
        mask_dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
        mask_dict.replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceGray"));
        dict.replaceKey("/SMask", mask);
    }
    return stream;
}

} // namespace

QPDFObjectHandle make_jpeg_image(QPDF& pdf, std::string data, int width, int height, int components, bool adobe_inverted)
{
    QPDFObjectHandle stream = QPDFObjectHandle::newStream(&pdf);
    stream.replaceStreamData(std::move(data), QPDFObjectHandle::newName("/DCTDecode"), QPDFObjectHandle::newNull());
    QPDFObjectHandle dict = stream.getDict();
    dict.replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    dict.replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    dict.replaceKey("/Width", QPDFObjectHandle::newInteger(width));
    dict.replaceKey("/Height", QPDFObjectHandle::newInteger(height));
    dict.replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
    dict.replaceKey("/ColorSpace",
                    QPDFObjectHandle::newName(components == 1   ? "/DeviceGray"
                                              : components == 4 ? "/DeviceCMYK"
                                                                : "/DeviceRGB"));
    if (components == 4 && adobe_inverted)
    {
        dict.replaceKey("/Decode", QPDFObjectHandle::parse("[1 0 1 0 1 0 1 0]"));
    }
    return stream;
}

QPDFObjectHandle make_image_page(QPDF& pdf, const std::filesystem::path& path, int frame)
{
    const ImageInfo info = read_image_info(path, frame);

    QPDFObjectHandle image;
    int              width    = 0;
    int              height   = 0;
    int              rotation = 0;
    double           dpi_x    = info.dpi_x;
    double           dpi_y    = info.dpi_y;
    const bool       turned   = info.orientation == 3 || info.orientation == 6 || info.orientation == 8;
    if (info.is_jpeg && (info.orientation == 1 || turned))
    {
        // As it is: no quality lost, and the file stays as small as the JPEG
        image = make_jpeg_image(pdf, as_string(read_file(path)), info.width, info.height, info.jpeg_components, info.jpeg_adobe_inverted);
        width    = info.width;
        height   = info.height;
        rotation = info.orientation == 3 ? 180 : info.orientation == 6 ? 90 : info.orientation == 8 ? 270 : 0;
    }
    else
    {
        const RasterImage pixels = decode_image(path, frame);
        // A mirrored photo has to be decoded to be turned upright, and stays a JPEG
        image = info.is_jpeg
                    ? make_jpeg_image(pdf, as_string(encode_jpeg(pixels, 92)), pixels.width, pixels.height, pixels.components)
                    : make_raw_image(pdf, pixels);
        width  = pixels.width;
        height = pixels.height;
        // Turned upright already, so the file's horizontal resolution is the page's vertical one
        if (info.orientation >= 5)
        {
            std::swap(dpi_x, dpi_y);
        }
    }

    // The resolution belongs to the pixels as they're stored, before /Rotate turns them
    const double page_width  = width * 72.0 / sane_dpi(dpi_x);
    const double page_height = height * 72.0 / sane_dpi(dpi_y);

    QPDFObjectHandle page     = pdf.makeIndirectObject(QPDFObjectHandle::parse(
        std::format("<< /Type /Page /MediaBox [0 0 {:.4f} {:.4f}] /Resources << >> >>", page_width, page_height)));
    QPDFObjectHandle xobjects = QPDFObjectHandle::newDictionary();
    xobjects.replaceKey("/Im0", image);
    page.getKey("/Resources").replaceKey("/XObject", xobjects);
    page.replaceKey("/Contents",
                    QPDFObjectHandle::newStream(&pdf,
                                                std::format("q {:.4f} 0 0 {:.4f} 0 0 cm /Im0 Do Q", page_width, page_height)));
    if (rotation != 0)
    {
        page.replaceKey("/Rotate", QPDFObjectHandle::newInteger(rotation));
    }
    return page;
}

} // namespace pdfkram
