#pragma once

#include "core/Document.hpp"
#include "core/Renderer.hpp"

#include <utility>

namespace pdfkram
{

/// How to straighten a scanned page and trim the dark scanner edges around it, found in a render
/// of it (any resolution, 4 bytes a pixel, as it shows before PageRef::rotation). Leaves the angle
/// at 0 when the page isn't measurably skewed and the sides at 0 when they aren't dark.
[[nodiscard]] PageAdjust find_adjust(const Image& page);

/// find_adjust() of page `index` of `source`, rendered at a resolution that's enough for it.
/// `pdf` is the source opened, for a PDF source. Throws std::runtime_error.
[[nodiscard]] PageAdjust find_page_adjust(const Source& source, int index, const PdfiumDocument* pdf);

/// `page` turned about its middle and trimmed as `adjust` says; the corners turning uncovers are
/// white. Works on any 4 byte pixel layout.
[[nodiscard]] Image adjust_image(const Image& page, const PageAdjust& adjust);

/// Whether a page shows next to nothing: a few specks at most, leaving out a margin all around,
/// where scanners leave dust and shadows. What shows through faintly from the back is nothing too.
/// Any resolution, 4 bytes a pixel.
[[nodiscard]] bool is_blank(const Image& page);

/// is_blank() of `page` as it shows, straightened and trimmed. `pdf` as for find_page_adjust().
/// Throws std::runtime_error.
[[nodiscard]] bool is_blank_page(const Source& source, const PageRef& page, const PdfiumDocument* pdf);

/// Width and height of `page` in points as it shows: trimmed and turned, as saving writes it.
/// `pdf` as for find_page_adjust(). Throws std::runtime_error.
[[nodiscard]] std::pair<double, double> shown_page_size(const Source& source, const PageRef& page, const PdfiumDocument* pdf);

} // namespace pdfkram
