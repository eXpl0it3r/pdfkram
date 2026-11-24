#define NOMINMAX
#include <Windows.h>
#include <propvarutil.h>
#include <wincodec.h>
#include <wrl/client.h> // includes the STL, so before the import std of the headers below

#include "core/ImageCodec.hpp"

#include "core/Utf8.hpp"

import std;

using Microsoft::WRL::ComPtr;

namespace pdfkram
{

namespace
{

// Initializes COM on threads that haven't, and leaves threads alone that already have
class ComScope
{
public:
    ComScope() : m_result(CoInitializeEx(nullptr, COINIT_MULTITHREADED))
    {
    }
    ~ComScope()
    {
        if (SUCCEEDED(m_result))
        {
            CoUninitialize();
        }
    }
    ComScope(const ComScope&)            = delete;
    ComScope& operator=(const ComScope&) = delete;

private:
    HRESULT m_result;
};

void check(HRESULT result, std::string_view what)
{
    if (FAILED(result))
    {
        throw std::runtime_error(std::format("{} failed (0x{:08X})", what, static_cast<unsigned>(result)));
    }
}

ComPtr<IWICImagingFactory> factory()
{
    ComPtr<IWICImagingFactory> result;
    check(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&result)),
          "Creating the WIC factory");
    return result;
}

struct OpenFrame
{
    ComPtr<IWICImagingFactory>    factory;
    ComPtr<IWICBitmapDecoder>     decoder;
    ComPtr<IWICBitmapFrameDecode> frame;
};

OpenFrame open_frame(const std::filesystem::path& path, int index)
{
    OpenFrame result{.factory = factory()};
    if (FAILED(
            result.factory
                ->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &result.decoder)))
    {
        throw std::runtime_error(std::format("Can't read {} as an image", to_utf8(path)));
    }
    check(result.decoder->GetFrame(static_cast<UINT>(index), &result.frame), "Reading the image frame");
    return result;
}

int read_orientation(IWICBitmapFrameDecode& frame, const GUID& container)
{
    ComPtr<IWICMetadataQueryReader> reader;
    if (FAILED(frame.GetMetadataQueryReader(&reader)))
    {
        return 1;
    }
    const wchar_t* query = container == GUID_ContainerFormatJpeg ? L"/app1/ifd/{ushort=274}" : L"/ifd/{ushort=274}";
    PROPVARIANT    value;
    PropVariantInit(&value);
    int orientation = 1;
    if (SUCCEEDED(reader->GetMetadataByName(query, &value)) && value.vt == VT_UI2 && value.uiVal >= 1 && value.uiVal <= 8)
    {
        orientation = value.uiVal;
    }
    PropVariantClear(&value);
    return orientation;
}

// Whether a JPEG carries Adobe's APP14 marker, which Adobe software writes with inverted CMYK
bool has_adobe_marker(const std::vector<std::uint8_t>& data)
{
    std::size_t at = 2;
    while (at + 4 <= data.size() && data[at] == 0xFF)
    {
        const std::uint8_t marker = data[at + 1];
        const std::size_t  length = static_cast<std::size_t>(data[at + 2]) << 8 | data[at + 3];
        if (marker == 0xDA) // start of scan
        {
            break;
        }
        if (marker == 0xEE && length >= 7 && at + 9 <= data.size() && std::memcmp(&data[at + 4], "Adobe", 5) == 0)
        {
            return true;
        }
        at += 2 + length;
    }
    return false;
}

WICBitmapTransformOptions orientation_transform(int orientation)
{
    switch (orientation)
    {
        case 2:
            return WICBitmapTransformFlipHorizontal;
        case 3:
            return WICBitmapTransformRotate180;
        case 4:
            return WICBitmapTransformFlipVertical;
        case 5:
            return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipVertical);
        case 6:
            return WICBitmapTransformRotate90;
        case 7:
            return static_cast<WICBitmapTransformOptions>(WICBitmapTransformRotate90 | WICBitmapTransformFlipHorizontal);
        case 8:
            return WICBitmapTransformRotate270;
        default:
            return WICBitmapTransformRotate0;
    }
}

ComPtr<IWICBitmapSource> upright(IWICImagingFactory& wic, IWICBitmapSource* source, int orientation)
{
    if (orientation == 1)
    {
        return source;
    }
    ComPtr<IWICBitmapFlipRotator> rotator;
    check(wic.CreateBitmapFlipRotator(&rotator), "Creating a rotator");
    check(rotator->Initialize(source, orientation_transform(orientation)), "Rotating the image");
    return rotator;
}

std::vector<std::uint8_t> copy_pixels(IWICImagingFactory& wic, IWICBitmapSource* source, const GUID& format, UINT stride, UINT height)
{
    ComPtr<IWICFormatConverter> converter;
    check(wic.CreateFormatConverter(&converter), "Creating a format converter");
    check(converter->Initialize(source, format, WICBitmapDitherTypeNone, nullptr, 0.0, WICBitmapPaletteTypeMedianCut),
          "Converting the image");
    std::vector<std::uint8_t> pixels(static_cast<std::size_t>(stride) * height);
    check(converter->CopyPixels(nullptr, stride, static_cast<UINT>(pixels.size()), pixels.data()), "Decoding the image");
    return pixels;
}

bool supports_transparency(IWICImagingFactory& wic, const GUID& format)
{
    ComPtr<IWICComponentInfo> info;
    if (FAILED(wic.CreateComponentInfo(format, &info)))
    {
        return true;
    }
    ComPtr<IWICPixelFormatInfo2> pixel_info;
    BOOL                         transparent = TRUE;
    if (SUCCEEDED(info.As(&pixel_info)))
    {
        pixel_info->SupportsTransparency(&transparent);
    }
    return transparent != FALSE;
}

bool is_gray(const GUID& format)
{
    return format == GUID_WICPixelFormat2bppGray || format == GUID_WICPixelFormat4bppGray ||
           format == GUID_WICPixelFormat8bppGray || format == GUID_WICPixelFormat16bppGray ||
           format == GUID_WICPixelFormat16bppGrayFixedPoint || format == GUID_WICPixelFormat16bppGrayHalf ||
           format == GUID_WICPixelFormat32bppGrayFloat || format == GUID_WICPixelFormat32bppGrayFixedPoint;
}

std::vector<std::uint8_t> encode(
    const GUID&                   container,
    const GUID&                   pixel_format,
    int                           width,
    int                           height,
    UINT                          stride,
    std::span<const std::uint8_t> pixels,
    int                           quality,
    double                        dpi = 96.0)
{
    const ComScope             com;
    ComPtr<IWICImagingFactory> wic = factory();

    ComPtr<IStream> stream;
    check(CreateStreamOnHGlobal(nullptr, TRUE, &stream), "Creating a memory stream");
    ComPtr<IWICBitmapEncoder> encoder;
    check(wic->CreateEncoder(container, nullptr, &encoder), "Creating an image encoder");
    check(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "Starting the encoder");

    ComPtr<IWICBitmapFrameEncode> frame;
    ComPtr<IPropertyBag2>         properties;
    check(encoder->CreateNewFrame(&frame, &properties), "Creating an image frame");
    if (container == GUID_ContainerFormatJpeg)
    {
        PROPBAG2 option{};
        option.pstrName = const_cast<wchar_t*>(L"ImageQuality");
        VARIANT value;
        VariantInit(&value);
        value.vt     = VT_R4;
        value.fltVal = std::clamp(quality, 1, 100) / 100.0f;
        check(properties->Write(1, &option, &value), "Setting the JPEG quality");
    }
    check(frame->Initialize(properties.Get()), "Starting the image frame");
    check(frame->SetSize(static_cast<UINT>(width), static_cast<UINT>(height)), "Setting the image size");
    check(frame->SetResolution(dpi, dpi), "Setting the resolution");
    GUID format = pixel_format;
    check(frame->SetPixelFormat(&format), "Setting the pixel format");
    if (format != pixel_format)
    {
        throw std::runtime_error("The encoder doesn't take this pixel format");
    }
    check(frame->WritePixels(static_cast<UINT>(height),
                             stride,
                             static_cast<UINT>(pixels.size()),
                             const_cast<BYTE*>(pixels.data())),
          "Encoding the image");
    check(frame->Commit(), "Finishing the image frame");
    check(encoder->Commit(), "Finishing the image");

    STATSTG stat{};
    check(stream->Stat(&stat, STATFLAG_NONAME), "Reading the encoded size");
    std::vector<std::uint8_t> data(static_cast<std::size_t>(stat.cbSize.QuadPart));
    const LARGE_INTEGER       start{};
    check(stream->Seek(start, STREAM_SEEK_SET, nullptr), "Rewinding the stream");
    ULONG read = 0;
    check(stream->Read(data.data(), static_cast<ULONG>(data.size()), &read), "Reading the encoded image");
    data.resize(read);
    return data;
}

} // namespace

int image_frame_count(const std::filesystem::path& path)
{
    const ComScope             com;
    ComPtr<IWICImagingFactory> wic = factory();
    ComPtr<IWICBitmapDecoder>  decoder;
    if (FAILED(wic->CreateDecoderFromFilename(path.c_str(), nullptr, GENERIC_READ, WICDecodeMetadataCacheOnDemand, &decoder)))
    {
        throw std::runtime_error(std::format("Can't read {} as an image", to_utf8(path)));
    }
    // The frames of an animated GIF are only the patches that change, not pages
    GUID container{};
    if (SUCCEEDED(decoder->GetContainerFormat(&container)) && container == GUID_ContainerFormatGif)
    {
        return 1;
    }
    UINT count = 0;
    check(decoder->GetFrameCount(&count), "Counting the image frames");
    return static_cast<int>(count);
}

ImageInfo read_image_info(const std::filesystem::path& path, int frame_index)
{
    const ComScope com;
    OpenFrame      open = open_frame(path, frame_index);

    ImageInfo info;
    UINT      width = 0, height = 0;
    check(open.frame->GetSize(&width, &height), "Reading the image size");
    info.width  = static_cast<int>(width);
    info.height = static_cast<int>(height);
    open.frame->GetResolution(&info.dpi_x, &info.dpi_y);

    GUID container{};
    open.decoder->GetContainerFormat(&container);
    info.orientation = read_orientation(*open.frame.Get(), container);
    info.is_jpeg     = container == GUID_ContainerFormatJpeg;
    if (info.is_jpeg)
    {
        WICPixelFormatGUID format{};
        open.frame->GetPixelFormat(&format);
        info.jpeg_components = format == GUID_WICPixelFormat8bppGray    ? 1
                               : format == GUID_WICPixelFormat32bppCMYK ? 4
                                                                        : 3;
        if (info.jpeg_components == 4)
        {
            info.jpeg_adobe_inverted = has_adobe_marker(read_file(path));
        }
    }
    return info;
}

RasterImage decode_image(const std::filesystem::path& path, int frame_index)
{
    const ComScope com;
    OpenFrame      open = open_frame(path, frame_index);

    GUID container{};
    open.decoder->GetContainerFormat(&container);
    ComPtr<IWICBitmapSource> source = upright(*open.factory.Get(),
                                              open.frame.Get(),
                                              read_orientation(*open.frame.Get(), container));

    UINT width = 0, height = 0;
    check(source->GetSize(&width, &height), "Reading the image size");
    WICPixelFormatGUID format{};
    check(open.frame->GetPixelFormat(&format), "Reading the pixel format");

    RasterImage image{.width = static_cast<int>(width), .height = static_cast<int>(height)};
    if (format == GUID_WICPixelFormatBlackWhite)
    {
        image.components = 1;
        image.bits       = 1;
        image.pixels     = copy_pixels(*open.factory.Get(),
                                       source.Get(),
                                       GUID_WICPixelFormatBlackWhite,
                                       static_cast<UINT>(image.stride()),
                                       height);
    }
    else if (is_gray(format))
    {
        image.components = 1;
        image.pixels     = copy_pixels(*open.factory.Get(), source.Get(), GUID_WICPixelFormat8bppGray, width, height);
    }
    else if (supports_transparency(*open.factory.Get(), format))
    {
        const std::vector<std::uint8_t>
            rgba = copy_pixels(*open.factory.Get(), source.Get(), GUID_WICPixelFormat32bppRGBA, width * 4, height);
        const std::size_t count = static_cast<std::size_t>(width) * height;
        image.pixels.resize(count * 3);
        image.alpha.resize(count);
        bool opaque = true;
        for (std::size_t i = 0; i < count; ++i)
        {
            std::memcpy(&image.pixels[i * 3], &rgba[i * 4], 3);
            image.alpha[i] = rgba[i * 4 + 3];
            opaque         = opaque && image.alpha[i] == 0xFF;
        }
        if (opaque)
        {
            image.alpha.clear();
        }
    }
    else
    {
        image.pixels = copy_pixels(*open.factory.Get(), source.Get(), GUID_WICPixelFormat24bppRGB, width * 3, height);
    }
    return image;
}

Image decode_thumbnail(const std::filesystem::path& path, int frame_index, int max_edge)
{
    const ComScope com;
    OpenFrame      open = open_frame(path, frame_index);

    UINT width = 0, height = 0;
    check(open.frame->GetSize(&width, &height), "Reading the image size");
    const double scale         = std::min(1.0, static_cast<double>(max_edge) / std::max(width, height));
    const UINT   scaled_width  = std::max(1u, static_cast<UINT>(std::lround(width * scale)));
    const UINT   scaled_height = std::max(1u, static_cast<UINT>(std::lround(height * scale)));

    ComPtr<IWICBitmapScaler> scaler;
    check(open.factory->CreateBitmapScaler(&scaler), "Creating a scaler");
    check(scaler->Initialize(open.frame.Get(), scaled_width, scaled_height, WICBitmapInterpolationModeFant),
          "Scaling the image");

    GUID container{};
    open.decoder->GetContainerFormat(&container);
    ComPtr<IWICBitmapSource> source = upright(*open.factory.Get(), scaler.Get(), read_orientation(*open.frame.Get(), container));
    UINT out_width = 0, out_height = 0;
    check(source->GetSize(&out_width, &out_height), "Reading the image size");

    Image image{.width = static_cast<int>(out_width), .height = static_cast<int>(out_height)};
    image.rgba = copy_pixels(*open.factory.Get(), source.Get(), GUID_WICPixelFormat32bppRGBA, out_width * 4, out_height);
    // On white, like a page
    for (std::size_t i = 0; i < image.rgba.size(); i += 4)
    {
        const unsigned alpha = image.rgba[i + 3];
        for (int c = 0; c < 3; ++c)
        {
            image.rgba[i + c] = static_cast<std::uint8_t>((image.rgba[i + c] * alpha + 255 * (255 - alpha)) / 255);
        }
        image.rgba[i + 3] = 0xFF;
    }
    return image;
}

std::vector<std::uint8_t> encode_image(const Image& image, ImageFormat format, int quality, double dpi)
{
    std::vector<std::uint8_t> bgr(static_cast<std::size_t>(image.width) * image.height * 3);
    for (std::size_t i = 0, j = 0; j < bgr.size(); i += 4, j += 3)
    {
        bgr[j]     = image.rgba[i + 2];
        bgr[j + 1] = image.rgba[i + 1];
        bgr[j + 2] = image.rgba[i];
    }
    return encode(format == ImageFormat::Png ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg,
                  GUID_WICPixelFormat24bppBGR,
                  image.width,
                  image.height,
                  static_cast<UINT>(image.width * 3),
                  bgr,
                  quality,
                  dpi);
}

std::vector<std::uint8_t> encode_jpeg(const RasterImage& image, int quality)
{
    const std::size_t count = static_cast<std::size_t>(image.width) * image.height;
    if (image.components == 1)
    {
        std::vector<std::uint8_t> gray(count);
        if (image.bits == 1)
        {
            for (int y = 0; y < image.height; ++y)
            {
                const std::uint8_t* row = &image.pixels[y * image.stride()];
                for (int x = 0; x < image.width; ++x)
                {
                    gray[static_cast<std::size_t>(y) * image.width + x] = (row[x / 8] >> (7 - x % 8)) & 1 ? 0xFF : 0x00;
                }
            }
        }
        else
        {
            gray = image.pixels;
        }
        return encode(GUID_ContainerFormatJpeg,
                      GUID_WICPixelFormat8bppGray,
                      image.width,
                      image.height,
                      static_cast<UINT>(image.width),
                      gray,
                      quality);
    }

    std::vector<std::uint8_t> bgr(count * 3);
    for (std::size_t i = 0; i < bgr.size(); i += 3)
    {
        bgr[i]     = image.pixels[i + 2];
        bgr[i + 1] = image.pixels[i + 1];
        bgr[i + 2] = image.pixels[i];
    }
    return encode(GUID_ContainerFormatJpeg,
                  GUID_WICPixelFormat24bppBGR,
                  image.width,
                  image.height,
                  static_cast<UINT>(image.width * 3),
                  bgr,
                  quality);
}

std::optional<int> jpeg_quality(std::span<const std::uint8_t> jpeg)
{
    // libjpeg's luminance table at quality 50 (any order: only the sum counts)
    constexpr std::array<int, 64> Base{16, 11, 10, 16, 24,  40,  51,  61,  12, 12, 14, 19, 26,  58,  60,  55,
                                       14, 13, 16, 24, 40,  57,  69,  56,  14, 17, 22, 29, 51,  87,  80,  62,
                                       18, 22, 37, 56, 68,  109, 103, 77,  24, 35, 55, 64, 81,  104, 113, 92,
                                       49, 64, 78, 87, 103, 121, 120, 101, 72, 92, 95, 98, 112, 100, 103, 99};
    if (jpeg.size() < 4 || jpeg[0] != 0xFF || jpeg[1] != 0xD8)
    {
        return std::nullopt;
    }

    std::size_t at = 2;
    while (at + 4 <= jpeg.size())
    {
        if (jpeg[at] != 0xFF)
        {
            return std::nullopt;
        }
        const std::uint8_t marker = jpeg[at + 1];
        if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7) || marker == 0x01 || marker == 0xFF)
        {
            at += marker == 0xFF ? 1 : 2;
            continue;
        }
        if (marker == 0xDA || marker == 0xD9) // the image data starts, no table came first
        {
            return std::nullopt;
        }
        const std::size_t length = (static_cast<std::size_t>(jpeg[at + 2]) << 8) | jpeg[at + 3];
        if (length < 2 || at + 2 + length > jpeg.size())
        {
            return std::nullopt;
        }
        if (marker == 0xDB)
        {
            // One or more tables: a byte of precision (high nibble) and id (low nibble), then 64 values
            for (std::size_t table = at + 4; table < at + 2 + length;)
            {
                const bool        wide = (jpeg[table] >> 4) != 0;
                const int         id   = jpeg[table] & 0x0F;
                const std::size_t size = wide ? 128 : 64;
                if (table + 1 + size > at + 2 + length)
                {
                    return std::nullopt;
                }
                if (id == 0)
                {
                    long long sum = 0;
                    for (std::size_t i = 0; i < 64; ++i)
                    {
                        sum += wide ? (jpeg[table + 1 + 2 * i] << 8) | jpeg[table + 2 + 2 * i] : jpeg[table + 1 + i];
                    }
                    long long base = 0;
                    for (int value : Base)
                    {
                        base += value;
                    }
                    // libjpeg scales the base table by 5000 / quality below 50 and by 200 - 2 * quality above
                    const double scale   = 100.0 * static_cast<double>(sum) / static_cast<double>(base);
                    const double quality = scale <= 100.0 ? (200.0 - scale) / 2.0 : 5000.0 / scale;
                    return std::clamp(static_cast<int>(std::lround(quality)), 1, 100);
                }
                table += 1 + size;
            }
        }
        at += 2 + length;
    }
    return std::nullopt;
}

RasterImage resize_image(const RasterImage& image, int width, int height)
{
    if (image.bits != 8)
    {
        throw std::invalid_argument("Only 8 bit images can be resized");
    }

    const ComScope             com;
    ComPtr<IWICImagingFactory> wic = factory();
    const GUID format              = image.components == 1 ? GUID_WICPixelFormat8bppGray : GUID_WICPixelFormat24bppRGB;

    ComPtr<IWICBitmap> bitmap;
    check(wic->CreateBitmapFromMemory(static_cast<UINT>(image.width),
                                      static_cast<UINT>(image.height),
                                      format,
                                      static_cast<UINT>(image.stride()),
                                      static_cast<UINT>(image.pixels.size()),
                                      const_cast<BYTE*>(image.pixels.data()),
                                      &bitmap),
          "Wrapping the pixels");
    ComPtr<IWICBitmapScaler> scaler;
    check(wic->CreateBitmapScaler(&scaler), "Creating a scaler");
    check(scaler->Initialize(bitmap.Get(), static_cast<UINT>(width), static_cast<UINT>(height), WICBitmapInterpolationModeFant),
          "Scaling the image");

    RasterImage result{.width = width, .height = height, .components = image.components};
    result.pixels.resize(result.stride() * static_cast<std::size_t>(height));
    check(scaler->CopyPixels(nullptr,
                             static_cast<UINT>(result.stride()),
                             static_cast<UINT>(result.pixels.size()),
                             result.pixels.data()),
          "Scaling the image");
    return result;
}

RasterImage to_gray(const RasterImage& image)
{
    if (image.components == 1)
    {
        return image;
    }

    RasterImage       gray{.width = image.width, .height = image.height, .components = 1};
    const std::size_t count = static_cast<std::size_t>(image.width) * image.height;
    gray.pixels.resize(count);
    for (std::size_t i = 0; i < count; ++i)
    {
        const std::uint8_t* rgb = &image.pixels[i * 3];
        gray.pixels[i]          = static_cast<std::uint8_t>((rgb[0] * 299 + rgb[1] * 587 + rgb[2] * 114 + 500) / 1000);
    }
    return gray;
}

Image rotate_image(const Image& source, int degrees)
{
    const int turns = ((degrees / 90) % 4 + 4) % 4;
    if (turns == 0)
    {
        return source;
    }

    const int width  = source.width;
    const int height = source.height;
    Image     target{.width = turns % 2 == 1 ? height : width, .height = turns % 2 == 1 ? width : height};
    target.rgba.resize(source.rgba.size());
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            int tx = x, ty = y;
            if (turns == 1)
            {
                tx = height - 1 - y;
                ty = x;
            }
            else if (turns == 2)
            {
                tx = width - 1 - x;
                ty = height - 1 - y;
            }
            else
            {
                tx = y;
                ty = width - 1 - x;
            }
            std::memcpy(&target.rgba[(static_cast<std::size_t>(ty) * target.width + tx) * 4],
                        &source.rgba[(static_cast<std::size_t>(y) * width + x) * 4],
                        4);
        }
    }
    return target;
}

void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> data)
{
    std::ofstream file(path, std::ios::binary);
    file.write(reinterpret_cast<const char*>(data.data()), static_cast<std::streamsize>(data.size()));
    // The last buffered bytes only reach the disk here, and may fail to
    file.close();
    if (!file)
    {
        throw std::runtime_error(std::format("Can't write {}", to_utf8(path)));
    }
}

std::vector<std::uint8_t> read_file(const std::filesystem::path& path)
{
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
    {
        throw std::runtime_error(std::format("Can't read {}", to_utf8(path)));
    }
    std::vector<std::uint8_t> data(static_cast<std::size_t>(file.tellg()));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
    return data;
}

} // namespace pdfkram
