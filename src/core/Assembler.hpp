#pragma once

#include "core/Compressor.hpp"
#include "core/Document.hpp"
#include "core/Progress.hpp"

import std;

namespace pdfkram
{

struct WriteOptions
{
    /// Lets a browser show the first page before the rest of the file has loaded
    bool linearize = false;
    /// Drops the document information, the XMP metadata and the private data apps keep in pages
    bool remove_metadata = false;

    friend bool operator==(const WriteOptions&, const WriteOptions&) = default;
};

/// Writes `pages` of `sources` in that order into a new PDF at `output`, with the document
/// information of the first PDF. Links to pages that are left out are removed, named destinations
/// are dropped, and a bookmark whose page is left out hands its children up a level.
/// `compression` applies to all pages, without it each page's PageRef::compression does. Throws
/// std::runtime_error on failure.
CompressStats assemble(std::span<const Source>      sources,
                       std::span<const PageRef>     pages,
                       const std::filesystem::path& output,
                       const CompressOptions*       compression = nullptr,
                       const ProgressHandler&       progress    = {},
                       const WriteOptions&          writing     = {});

/// The images on `pages` of `sources` as saving would put them together, with ImageUse::pages
/// counting positions in `pages`. Writes nothing. Throws std::runtime_error on failure.
[[nodiscard]] std::vector<ImageUse> analyze_document(std::span<const Source> sources, std::span<const PageRef> pages);

/// The overload above for every page of `document`, in its order
CompressStats assemble(const Document&              document,
                       const std::filesystem::path& output,
                       const CompressOptions*       compression = nullptr,
                       const WriteOptions&          writing     = {});

struct Bookmark
{
    std::string title;
    std::size_t position = 0; ///< Index into the `pages` passed to top_bookmarks()
};

/// The top-level bookmarks of the PDFs among `sources` whose page is one of `pages`, in page
/// order, one per page. A single bookmark at the top with others below it stands for the whole
/// file, so the ones below it count instead. A bookmark leading nowhere itself counts with the
/// page of its first sub-bookmark that leads somewhere. Throws std::runtime_error when a file
/// can't be read.
[[nodiscard]] std::vector<Bookmark> top_bookmarks(std::span<const Source> sources, std::span<const PageRef> pages);

struct PagePart
{
    std::string              title;
    std::vector<std::size_t> pages;
};

/// `page_count` pages split where each of `bookmarks` (in page order) starts, each part titled
/// after its bookmark. Pages before the first bookmark make a part titled `untitled`.
[[nodiscard]] std::vector<PagePart> parts_at_bookmarks(std::span<const Bookmark> bookmarks,
                                                       std::size_t               page_count,
                                                       const std::string&        untitled);

/// `title` as part of a file name: without the characters Windows doesn't allow there, and cut
/// short to 80 characters
[[nodiscard]] std::string file_name_part(std::string_view title);

} // namespace pdfkram
