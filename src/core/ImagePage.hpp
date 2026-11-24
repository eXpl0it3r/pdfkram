#pragma once

#include <qpdf/QPDF.hh>

import std;

namespace pdfkram
{

/// Creates a page in `pdf` that shows frame `frame` of an image file, sized by the image's
/// resolution (96 DPI when it has none). A JPEG goes in as it is, its EXIF orientation becoming
/// the page's rotation; everything else is stored losslessly, black and white as 1 bit per pixel.
/// The page isn't added to the page tree. Throws std::runtime_error.
[[nodiscard]] QPDFObjectHandle make_image_page(QPDF& pdf, const std::filesystem::path& path, int frame);

/// An image XObject holding JPEG data as it is. `components` is 1, 3 or 4.
[[nodiscard]] QPDFObjectHandle make_jpeg_image(
    QPDF&       pdf,
    std::string data,
    int         width,
    int         height,
    int         components,
    bool        adobe_inverted = false);

} // namespace pdfkram
