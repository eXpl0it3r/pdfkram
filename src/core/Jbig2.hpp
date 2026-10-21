#pragma once

#include "core/ImageCodec.hpp"

#include <cstdint>
#include <optional>
#include <vector>

namespace pdfkram
{

/// Encodes a 1 bit image (1 is white, as in a PDF) as a JBIG2 generic region, lossless and
/// without file headers, ready for a PDF stream with /JBIG2Decode
[[nodiscard]] std::vector<std::uint8_t> encode_jbig2(const RasterImage& image);

/// Turns an 8 bit gray image into black and white, evening out the paper's brightness first so
/// shadows and yellowed paper don't turn black. What's darker than `threshold` turns black once the
/// paper is at 200; the default keeps the edges of the strokes and colored ink black.
[[nodiscard]] RasterImage to_bilevel(const RasterImage& gray, int threshold = 190);

/// A scan taken apart into the layers of mixed raster content. Drawn in this order they make up
/// the scan again: the background, then the foreground through the mask.
struct LayeredImage
{
    RasterImage background; ///< The scan without its text, 8 bit
    RasterImage foreground; ///< The colors of the text, at a low resolution, 8 bit
    RasterImage mask;       ///< The shapes of the text, 1 bit, 0 where the text is
};

/// Takes an 8 bit gray or RGB scan drawn at `dpi` apart into sharp text, at 300 DPI or
/// `target_dpi` if that's more, and the rest at `target_dpi` at most. Pictures stay in the
/// background. The layers come out gray for a gray scan or with `gray`. Returns nullopt when
/// there's next to no text, so the layers wouldn't pay off.
[[nodiscard]] std::optional<LayeredImage> separate_text(const RasterImage& image, double dpi, double target_dpi, bool gray);

} // namespace pdfkram
