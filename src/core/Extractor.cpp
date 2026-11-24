#include "core/Extractor.hpp"

#include "core/Renderer.hpp"
#include "core/Utf8.hpp"

#include <fpdf_edit.h>

import std;

namespace pdfkram
{

namespace
{

struct PageCloser
{
    void operator()(fpdf_page_t__* page) const
    {
        FPDF_ClosePage(page);
    }
};

std::string image_filter(FPDF_PAGEOBJECT image)
{
    const int count = FPDFImageObj_GetImageFilterCount(image);
    if (count != 1)
    {
        return count == 0 ? "" : "chain";
    }
    const unsigned long length = FPDFImageObj_GetImageFilter(image, 0, nullptr, 0);
    std::string         name(length, '\0');
    FPDFImageObj_GetImageFilter(image, 0, name.data(), length);
    if (!name.empty() && name.back() == '\0')
    {
        name.pop_back();
    }
    return name;
}

std::vector<std::uint8_t> raw_data(FPDF_PAGEOBJECT image)
{
    std::vector<std::uint8_t> data(FPDFImageObj_GetImageDataRaw(image, nullptr, 0));
    FPDFImageObj_GetImageDataRaw(image, data.data(), static_cast<unsigned long>(data.size()));
    return data;
}

// Always opaque, the masks don't come along
Image decoded(FPDF_PAGEOBJECT object)
{
    FPDF_BITMAP bitmap = FPDFImageObj_GetBitmap(object);
    if (!bitmap)
    {
        throw std::runtime_error("An image couldn't be decoded");
    }
    const std::unique_ptr<fpdf_bitmap_t__, decltype(&FPDFBitmap_Destroy)> owner(bitmap, &FPDFBitmap_Destroy);

    Image image{.width = FPDFBitmap_GetWidth(bitmap), .height = FPDFBitmap_GetHeight(bitmap)};
    image.rgba.resize(static_cast<std::size_t>(image.width) * image.height * 4);
    const int   format = FPDFBitmap_GetFormat(bitmap);
    const int   stride = FPDFBitmap_GetStride(bitmap);
    const auto* buffer = static_cast<const std::uint8_t*>(FPDFBitmap_GetBuffer(bitmap));
    for (int y = 0; y < image.height; ++y)
    {
        const std::uint8_t* row    = buffer + static_cast<std::ptrdiff_t>(y) * stride;
        std::uint8_t*       target = &image.rgba[static_cast<std::size_t>(y) * image.width * 4];
        for (int x = 0; x < image.width; ++x, target += 4)
        {
            switch (format)
            {
                case FPDFBitmap_Gray:
                    target[0] = target[1] = target[2] = row[x];
                    break;
                case FPDFBitmap_BGR:
                    target[0] = row[x * 3 + 2];
                    target[1] = row[x * 3 + 1];
                    target[2] = row[x * 3];
                    break;
                default: // BGRx, BGRA
                    target[0] = row[x * 4 + 2];
                    target[1] = row[x * 4 + 1];
                    target[2] = row[x * 4];
                    break;
            }
            target[3] = 0xFF;
        }
    }
    return image;
}

void for_each_image(FPDF_PAGEOBJECT object, const std::function<void(FPDF_PAGEOBJECT)>& visit)
{
    switch (FPDFPageObj_GetType(object))
    {
        case FPDF_PAGEOBJ_IMAGE:
            visit(object);
            break;
        case FPDF_PAGEOBJ_FORM:
            for (int i = 0; i < FPDFFormObj_CountObjects(object); ++i)
            {
                for_each_image(FPDFFormObj_GetObject(object, static_cast<unsigned long>(i)), visit);
            }
            break;
        default:
            break;
    }
}

} // namespace

const char* extension(ImageFormat format)
{
    return format == ImageFormat::Png ? ".png" : ".jpg";
}

std::vector<std::filesystem::path> extract_images(const PdfiumDocument&        document,
                                                  const std::vector<int>&      pages,
                                                  const std::filesystem::path& folder,
                                                  const std::string&           stem)
{
    std::vector<int> indices = pages;
    if (indices.empty())
    {
        for (int i = 0; i < document.page_count(); ++i)
        {
            indices.push_back(i);
        }
    }

    std::filesystem::create_directories(folder);
    const std::size_t digits = std::to_string(document.page_count()).size();

    std::set<std::size_t>              seen;
    std::vector<std::filesystem::path> written;
    for (int index : indices)
    {
        const std::unique_ptr<fpdf_page_t__, PageCloser> page(FPDF_LoadPage(document.get(), index));
        if (!page)
        {
            throw std::runtime_error(std::format("Can't load page {}", index + 1));
        }

        int number = 0;
        for (int i = 0; i < FPDFPage_CountObjects(page.get()); ++i)
        {
            for_each_image(FPDFPage_GetObject(page.get(), i),
                           [&](FPDF_PAGEOBJECT image)
                           {
                               std::vector<std::uint8_t> data = raw_data(image);
                               const std::size_t         hash = std::hash<std::string_view>{}(
                                   std::string_view(reinterpret_cast<const char*>(data.data()), data.size()));
                               if (!seen.insert(hash).second)
                               {
                                   return;
                               }

                               const std::string filter = image_filter(image);
                               const char*       ext    = filter == "DCTDecode"   ? ".jpg"
                                                          : filter == "JPXDecode" ? ".jp2"
                                                                                  : ".png";
                               const std::filesystem::path
                                   file = folder /
                                          path_from_utf8(
                                              std::format("{}_p{:0{}}_{}{}", stem, index + 1, digits, ++number, ext));
                               if (std::string_view(ext) == ".png")
                               {
                                   data = encode_image(decoded(image), ImageFormat::Png);
                               }
                               write_file(file, data);
                               written.push_back(file);
                           });
        }
    }
    return written;
}

void export_page(const PdfiumDocument&        document,
                 int                          index,
                 int                          rotation,
                 const PageAdjust&            adjust,
                 const ExportOptions&         options,
                 const std::filesystem::path& file)
{
    const Image image = render_page(document, index, rotation, {.dpi = options.dpi}, adjust);
    write_file(file, encode_image(image, options.format, options.quality, options.dpi));
}

} // namespace pdfkram
