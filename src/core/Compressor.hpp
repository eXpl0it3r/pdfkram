#pragma once

#include "core/CompressOptions.hpp"
#include "core/Progress.hpp"

import std;

// qpdf's headers include the STL, which can't come after `import std` in the same file
class QPDF;

namespace pdfkram
{

struct ImageUse
{
    int           width      = 0;
    int           height     = 0;
    double        dpi        = 0.0; ///< The lowest resolution it's drawn at
    int           components = 0;   ///< 1 or 3; 0 for color spaces compressing leaves alone
    int           bits       = 0;
    std::string   filter;            ///< "JPEG", "Flate", "JBIG2", "CCITTFax", "JPX", "none", ...
    std::uint64_t bytes     = 0;     ///< Stored size
    bool          supported = false; ///< Whether compressing can change it at all
    bool          masked    = false; ///< Has a mask or soft mask of its own
    /// Stored as `bits` bit indexes into a palette of gray or RGB colors, `components` of them each
    bool                     indexed = false;
    std::vector<std::size_t> pages; ///< The pages it's drawn on, from 0
};

/// What an image drawn on several pages gets when each page asks for its own settings: the gentler
/// of them (see gentler()), or nothing when one of the pages leaves its images as they are
[[nodiscard]] std::optional<CompressOptions> image_options(const ImageUse&                                 use,
                                                           std::span<const std::optional<CompressOptions>> pages);

enum class ImageAction
{
    None,       ///< Stays as it is
    Scale,      ///< Scaled down to the target resolution, as JPEG
    Convert,    ///< Stored as JPEG (gray, or from lossless) at its size
    Recompress, ///< A JPEG at its size, at a lower quality
    Bilevel,    ///< Turned black and white, as JBIG2
    Jbig2,      ///< Black and white already, as JBIG2
    Separate,   ///< Split into sharp text (JBIG2) over a background scaled to the target resolution (JPEG)
};

struct CompressPreview
{
    std::size_t   images        = 0;
    std::size_t   to_scale      = 0;
    std::size_t   to_convert    = 0;
    std::size_t   to_recompress = 0;
    std::size_t   to_bilevel    = 0;
    std::size_t   to_separate   = 0;
    std::uint64_t bytes         = 0; ///< Stored size of all images
    std::uint64_t bytes_touched = 0; ///< Stored size of the images that would be tried
    double        max_dpi       = 0.0;

    [[nodiscard]] std::size_t to_change() const
    {
        return to_scale + to_convert + to_recompress + to_bilevel + to_separate;
    }
};

[[nodiscard]] std::vector<ImageUse> analyze_images(QPDF& pdf);

/// What compressing with `options` would try; an image still stays as it was when its new version
/// isn't smaller
[[nodiscard]] CompressPreview preview_compression(const std::vector<ImageUse>& uses, const CompressOptions& options);

/// The same with settings of each image's own, as image_options() gives them; an image without
/// any stays as it is
[[nodiscard]] CompressPreview preview_compression(const std::vector<ImageUse>&                    uses,
                                                  std::span<const std::optional<CompressOptions>> options);

[[nodiscard]] std::string describe_preview(const CompressPreview& preview, const CompressOptions& options);

[[nodiscard]] ImageAction plan_image(const ImageUse& use, const CompressOptions& options);

/// How much an image gets scaled, 1 when it keeps its size
[[nodiscard]] double scale_factor(const ImageUse& use, const CompressOptions& options);

struct CompressStats
{
    std::size_t   images         = 0; ///< Images found in the page content
    std::size_t   images_changed = 0;
    std::uint64_t bytes_before   = 0; ///< Stored size of the images changed, before and after
    std::uint64_t bytes_after    = 0;
};

/// Shrinks the images drawn on the pages of `pdf`, keeping a new version only when it's smaller.
/// The resolution counts by how large an image is drawn, not by its pixels, and `bilevel` keeps at
/// least 300 DPI. A scan with next to no text gets what it would without `mrc`. Leaves alone what
/// it can't safely change: color key masks, Decode arrays, CMYK and Lab colors, palettes over
/// those, 16 bit and unpaletted 2 and 4 bit images, stencil masks, and JBIG2, CCITT and JPEG 2000
/// data.
CompressStats compress_images(QPDF& pdf, const CompressOptions& options, const ProgressHandler& progress = {});

/// compress_images() with settings for each page of `pdf`, in page order: every image gets its
/// image_options(), so one also drawn on a page without settings stays as it is
CompressStats compress_images(QPDF&                                           pdf,
                              std::span<const std::optional<CompressOptions>> pages,
                              const ProgressHandler&                          progress = {});

} // namespace pdfkram
