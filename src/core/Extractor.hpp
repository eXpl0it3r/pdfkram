#pragma once

#include "core/ImageCodec.hpp"
#include "core/Pdfium.hpp"

import std;

namespace pdfkram
{

/// Writes the images embedded in `pages` (every page when empty) into `folder` as
/// `<stem>_p<page>_<n>.<ext>`. JPEG and JPEG 2000 images are written as they're stored; the
/// rest is decoded and written as PNG, without their masks. An image used several times is
/// written once. Returns the files written. Throws std::runtime_error.
std::vector<std::filesystem::path> extract_images(const PdfiumDocument&        document,
                                                  const std::vector<int>&      pages,
                                                  const std::filesystem::path& folder,
                                                  const std::string&           stem);

struct ExportOptions
{
    double      dpi     = 150.0;
    ImageFormat format  = ImageFormat::Png;
    int         quality = 90; ///< For JPEG
};

void export_page(const PdfiumDocument&        document,
                 int                          index,
                 int                          rotation,
                 const PageAdjust&            adjust,
                 const ExportOptions&         options,
                 const std::filesystem::path& file);

/// The file extension for a format, with the dot
[[nodiscard]] const char* extension(ImageFormat format);

} // namespace pdfkram
