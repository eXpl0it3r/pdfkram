#pragma once

#include "core/Compressor.hpp"
#include "core/Document.hpp"
#include "core/Progress.hpp"

#include <filesystem>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace pdfkram
{

/// How the file gets written, apart from what's on the pages
struct WriteOptions
{
    /// Fast web view: a browser shows the first page before the rest of the file has loaded
    bool linearize = false;
    /// Leaves out the title, author and other document information, the XMP metadata, and what
    /// other apps keep in the pages for themselves
    bool remove_metadata = false;

    friend bool operator==(const WriteOptions&, const WriteOptions&) = default;
};

/// Writes `pages` of `sources` in that order into a new PDF at `output`. Annotations and form
/// fields come along; links to pages that aren't part of the output get removed. Bookmarks come
/// along as far as their pages do, one leading to a page that didn't moves its own ones up a
/// level; named destinations are dropped. The document information comes from the first PDF. The
/// images get shrunk on the way with `compression` for all pages, or else with each page's own
/// PageRef::compression. Throws std::runtime_error on failure.
CompressStats assemble(std::span<const Source> sources, std::span<const PageRef> pages, const std::filesystem::path& output,
                       const CompressOptions* compression = nullptr, const ProgressHandler& progress = {},
                       const WriteOptions& writing = {});

/// The images on `pages` of `sources` as saving would put them together, with ImageUse::pages
/// counting positions in `pages`. Writes nothing. Throws std::runtime_error on failure.
[[nodiscard]] std::vector<ImageUse> analyze_document(std::span<const Source> sources, std::span<const PageRef> pages);

/// Writes the whole document
CompressStats assemble(const Document& document, const std::filesystem::path& output, const CompressOptions* compression = nullptr,
                       const WriteOptions& writing = {});

/// A top-level bookmark and where its page is
struct Bookmark
{
    std::string title;
    std::size_t position = 0; ///< In the pages it was looked up for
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
[[nodiscard]] std::vector<PagePart> parts_at_bookmarks(std::span<const Bookmark> bookmarks, std::size_t page_count, const std::string& untitled);

/// `title` as part of a file name: without the characters Windows doesn't allow there, and cut
/// short to 80 characters
[[nodiscard]] std::string file_name_part(std::string_view title);

} // namespace pdfkram
