#pragma once

#include <algorithm>

namespace pdfkram
{

struct CompressOptions
{
    double target_dpi   = 150.0; ///< Images placed at a higher resolution get scaled down to this
    int    jpeg_quality = 75;
    bool   grayscale    = false;
    bool   bilevel      = false; ///< Turns gray and color images black and white (JBIG2), for scans of text
    bool   jbig2        = true;  ///< Stores black and white images as JBIG2, losslessly
    /// Splits gray and color scans into sharp text (JBIG2) over the rest at `target_dpi` (JPEG),
    /// unless `bilevel` turns them black and white anyway
    bool   mrc          = false;
    /// Re-encodes JPEGs that don't need scaling at `jpeg_quality`, when that saves a fifth or more
    bool   recompress_jpeg = true;

    friend bool operator==(const CompressOptions&, const CompressOptions&) = default;
};

/// The settings that take the least from an image, for one drawn on pages that ask for `a` and `b`:
/// the higher resolution and quality, and color or gray kept unless both give them up
[[nodiscard]] inline CompressOptions gentler(const CompressOptions& a, const CompressOptions& b)
{
    return {
        .target_dpi      = std::max(a.target_dpi, b.target_dpi),
        .jpeg_quality    = std::max(a.jpeg_quality, b.jpeg_quality),
        .grayscale       = a.grayscale && b.grayscale,
        .bilevel         = a.bilevel && b.bilevel,
        .jbig2           = a.jbig2 && b.jbig2,
        .mrc             = a.mrc && b.mrc,
        .recompress_jpeg = a.recompress_jpeg && b.recompress_jpeg,
    };
}

} // namespace pdfkram
