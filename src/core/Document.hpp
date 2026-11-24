#pragma once

#include "core/CompressOptions.hpp"

import std;

namespace pdfkram
{

struct Source
{
    enum class Kind
    {
        Pdf,
        Image,
        Blank, ///< An empty page, no file
    };

    std::filesystem::path path;     ///< What the pages are read from
    std::filesystem::path original; ///< The file as it was opened, when `path` is a copy of it
    Kind                  kind       = Kind::Pdf;
    int                   page_count = 0;
    std::string           password;     ///< For encrypted PDFs
    double                width  = 0.0; ///< Of a blank page, in points
    double                height = 0.0;

    /// The opened file, also while `path` points at a copy, for names and display
    [[nodiscard]] const std::filesystem::path& file() const
    {
        return original.empty() ? path : original;
    }
};

/// Straightening and trimming of a page, as it shows before PageRef::rotation turns it. Saving
/// applies it to the page's content and visible area, so nothing gets encoded again.
struct PageAdjust
{
    double angle  = 0.0; ///< Degrees, clockwise as seen, about the middle of the page
    double left   = 0.0; ///< Fractions of the width and height trimmed off each side, after turning
    double top    = 0.0;
    double right  = 0.0;
    double bottom = 0.0;

    [[nodiscard]] bool empty() const
    {
        return angle == 0.0 && left == 0.0 && top == 0.0 && right == 0.0 && bottom == 0.0;
    }

    friend bool operator==(const PageAdjust&, const PageAdjust&) = default;
};

struct PageRef
{
    std::size_t source   = 0;
    int         index    = 0; ///< Page index in the source, from 0
    int         rotation = 0; ///< Clockwise on top of the page's own rotation: 0, 90, 180 or 270
    PageAdjust  adjust;
    /// How saving shrinks the images on the page; unset leaves them as they are
    std::optional<CompressOptions> compression;

    friend bool operator==(const PageRef&, const PageRef&) = default;
};

/// Page references into the source files. Nothing touches the files until assemble() writes the
/// document.
class Document
{
public:
    /// Appends every page of the file. Images become one page each. Returns the source index.
    /// Throws std::runtime_error when the file can't be read.
    std::size_t add_file(const std::filesystem::path& path, const std::string& password = {});
    /// The source for blank pages of this size in points, made on first use. Adds no page.
    std::size_t blank_source(double width, double height);
    /// Takes the source's pages from `path` from now on, a file with the same content, e.g. a copy
    /// made before the original got replaced
    void relocate_source(std::size_t index, std::filesystem::path path)
    {
        Source& source = m_sources.at(index);
        if (source.original.empty())
        {
            source.original = source.path;
        }
        source.path = std::move(path);
    }

    [[nodiscard]] const std::vector<Source>& sources() const
    {
        return m_sources;
    }
    [[nodiscard]] const std::vector<PageRef>& pages() const
    {
        return m_pages;
    }
    [[nodiscard]] std::vector<PageRef>& pages()
    {
        return m_pages;
    }

    /// Moves the pages at `indices` so they start at `target` (an index into the pages before the
    /// move), keeping their order
    void move_pages(std::vector<std::size_t> indices, std::size_t target);
    void remove_pages(std::vector<std::size_t> indices);
    /// Turns each page at `indices` once, also one that's in there twice
    void rotate_pages(std::vector<std::size_t> indices, int degrees);

    [[nodiscard]] static bool is_image_file(const std::filesystem::path& path);

private:
    std::vector<Source>  m_sources;
    std::vector<PageRef> m_pages;
};

/// The reading order of the pages of a double-sided document scanned one side at a time: the
/// first half are the fronts, the second half the backs, last page first unless `backs_reversed`
/// is false. With an odd count the fronts have the extra page. Returns positions into the pages.
[[nodiscard]] std::vector<std::size_t> interleave_order(std::size_t count, bool backs_reversed = true);

/// Normalizes an angle to 0, 90, 180 or 270. Throws std::invalid_argument for anything that isn't
/// a multiple of 90.
[[nodiscard]] int normalize_rotation(int degrees);

} // namespace pdfkram
