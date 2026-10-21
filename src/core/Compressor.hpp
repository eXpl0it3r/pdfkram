#pragma once

#include "core/CompressOptions.hpp"
#include "core/Progress.hpp"

#include <qpdf/QPDF.hh>

#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace pdfkram
{

/// One image drawn on the pages, as far as compressing it goes
struct ImageUse
{
    int           width      = 0;
    int           height     = 0;
    double        dpi        = 0.0;   ///< The lowest resolution it's drawn at
    int           components = 0;     ///< 1 or 3; 0 for color spaces compressing leaves alone
    int           bits       = 0;
    std::string   filter;             ///< "JPEG", "Flate", "JBIG2", "CCITTFax", "JPX", "none", ...
    std::uint64_t bytes      = 0;     ///< Stored size
    bool          supported  = false; ///< Whether compressing can change it at all
    bool          masked     = false; ///< Has a mask or soft mask of its own
    std::vector<std::size_t> pages;   ///< The pages it's drawn on, from 0
};

/// What an image drawn on several pages gets when each page asks for its own settings: the gentler
/// of them (see gentler()), or nothing when one of the pages leaves its images as they are
[[nodiscard]] std::optional<CompressOptions> image_options(const ImageUse& use, std::span<const std::optional<CompressOptions>> pages);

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

    [[nodiscard]] std::size_t to_change() const { return to_scale + to_convert + to_recompress + to_bilevel + to_separate; }
};

[[nodiscard]] std::vector<ImageUse> analyze_images(QPDF& pdf);

/// What compressing with `options` would try; an image still stays as it was when its new version
/// isn't smaller
[[nodiscard]] CompressPreview preview_compression(const std::vector<ImageUse>& uses, const CompressOptions& options);

/// The same with settings of each image's own, as image_options() gives them; an image without
/// any stays as it is
[[nodiscard]] CompressPreview preview_compression(const std::vector<ImageUse>& uses, std::span<const std::optional<CompressOptions>> options);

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

/// Shrinks the images used by the pages of `pdf`: scales down those placed at more than the target
/// resolution (by how large they're drawn, not by their pixel count), and stores them as JPEG.
/// JPEGs that don't need scaling only get re-encoded with `recompress_jpeg`, and only kept when
/// that saves a fifth or more. Black and white images become JBIG2, which keeps every pixel, and
/// with `bilevel` gray and color images get turned black and white first, at 300 DPI or more.
/// With `mrc` scans get split into text and background (see separate_text()); one with next to
/// no text gets what it would without. Keeps a new version only when it's smaller. Leaves alone what it can't safely change: images
/// with color key masks or a Decode array, Indexed, CMYK and Lab colors, 2, 4 and 16 bit images,
/// stencil masks, and JBIG2, CCITT and JPEG 2000 data.
CompressStats compress_images(QPDF& pdf, const CompressOptions& options, const ProgressHandler& progress = {});

/// compress_images() with settings for each page of `pdf`, in page order: every image gets its
/// image_options(), so one also drawn on a page without settings stays as it is
CompressStats compress_images(QPDF& pdf, std::span<const std::optional<CompressOptions>> pages, const ProgressHandler& progress = {});

} // namespace pdfkram
