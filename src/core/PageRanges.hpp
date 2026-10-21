#pragma once

#include <cstddef>
#include <string_view>
#include <vector>

namespace pdfkram
{

/// Parses page ranges like "1-3,7,10-" or "5-1" (backwards) into page indices from 0, in the
/// order given. Page numbers start at 1, "-3" means 1 to 3, "10-" means 10 to the last page, and
/// "z" stands for the last page. Throws std::invalid_argument for malformed ranges or pages past
/// `page_count`.
[[nodiscard]] std::vector<std::size_t> parse_page_ranges(std::string_view text, std::size_t page_count);

/// Splits page ranges at the top-level commas into groups: "1-3,4-9,10-" gives three groups, each
/// a list of page indices. Used by split, where every group becomes its own file.
[[nodiscard]] std::vector<std::vector<std::size_t>> parse_page_groups(std::string_view text, std::size_t page_count);

} // namespace pdfkram
