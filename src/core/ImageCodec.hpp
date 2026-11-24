#pragma once

#include "core/Renderer.hpp"

import std;

namespace pdfkram
{

/// Pixels as a PDF image XObject stores them: gray or RGB, 8 bits per component, or 1 bit gray
/// for black and white, rows packed to whole bytes
struct RasterImage
{
    int                       width      = 0;
    int                       height     = 0;
    int                       components = 3; ///< 1 (gray) or 3 (RGB)
    int                       bits       = 8; ///< 8, or 1 for black and white (1 is white)
    std::vector<std::uint8_t> pixels;
    std::vector<std::uint8_t> alpha; ///< One byte per pixel, empty when the image is opaque

    [[nodiscard]] std::size_t stride() const
    {
        return (static_cast<std::size_t>(width) * components * bits + 7) / 8;
    }
};

/// What an image file says about one of its frames without decoding it
struct ImageInfo
{
    int    width               = 0;
    int    height              = 0;
    double dpi_x               = 0.0; ///< 0 when the file doesn't say
    double dpi_y               = 0.0;
    int    orientation         = 1; ///< EXIF orientation, 1 to 8; 1 is upright
    bool   is_jpeg             = false;
    int    jpeg_components     = 0;     ///< 1, 3 or 4 for a JPEG
    bool   jpeg_adobe_inverted = false; ///< A CMYK JPEG written by Adobe software, which stores inverted values
};

enum class ImageFormat
{
    Png,
    Jpeg,
};

/// The number of frames (pages) of an image file, 1 except for multi-page TIFFs and animations.
/// All functions here throw std::runtime_error when the file can't be read.
[[nodiscard]] int image_frame_count(const std::filesystem::path& path);

[[nodiscard]] ImageInfo read_image_info(const std::filesystem::path& path, int frame = 0);

/// Decodes a frame upright (with its EXIF orientation applied), keeping gray and black and white
/// images as they are
[[nodiscard]] RasterImage decode_image(const std::filesystem::path& path, int frame = 0);

/// Decodes a frame upright and scales it to fit a square `max_edge` pixels wide, as RGBA on white
[[nodiscard]] Image decode_thumbnail(const std::filesystem::path& path, int frame, int max_edge);

/// Encodes RGBA pixels (alpha ignored), noting `dpi` as the resolution. `quality` 1 to 100 applies
/// to JPEG.
[[nodiscard]] std::vector<std::uint8_t> encode_image(const Image& image, ImageFormat format, int quality = 90, double dpi = 96.0);

/// Encodes gray or RGB pixels as JPEG, for putting into a PDF as they are
[[nodiscard]] std::vector<std::uint8_t> encode_jpeg(const RasterImage& image, int quality);

/// The quality from 1 to 100 a JPEG was saved at, estimated from its luminance table, nothing
/// without one. Other encoders scale the table differently than libjpeg, so only compare the
/// result with another estimate, not with a quality setting.
[[nodiscard]] std::optional<int> jpeg_quality(std::span<const std::uint8_t> jpeg);

/// Scales 8 bit gray or RGB pixels to a new size with an area-averaging filter
[[nodiscard]] RasterImage resize_image(const RasterImage& image, int width, int height);

[[nodiscard]] RasterImage to_gray(const RasterImage& image);

/// Turns an image clockwise in steps of 90 degrees
[[nodiscard]] Image rotate_image(const Image& image, int degrees);

void write_file(const std::filesystem::path& path, std::span<const std::uint8_t> data);
[[nodiscard]] std::vector<std::uint8_t> read_file(const std::filesystem::path& path);

} // namespace pdfkram
