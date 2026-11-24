#include "core/PageRanges.hpp"

import std;

namespace pdfkram
{

namespace
{

std::string_view trim(std::string_view text)
{
    while (!text.empty() && text.front() == ' ')
    {
        text.remove_prefix(1);
    }
    while (!text.empty() && text.back() == ' ')
    {
        text.remove_suffix(1);
    }
    return text;
}

std::size_t parse_page_number(std::string_view text, std::size_t page_count)
{
    text = trim(text);
    if (text == "z")
    {
        return page_count;
    }

    std::size_t number      = 0;
    const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), number);
    if (error != std::errc{} || end != text.data() + text.size())
    {
        throw std::invalid_argument(std::format("'{}' is not a page number", text));
    }
    if (number < 1 || number > page_count)
    {
        throw std::invalid_argument(std::format("There is no page {}, the document has {} pages", number, page_count));
    }
    return number;
}

std::vector<std::size_t> parse_range(std::string_view range, std::size_t page_count)
{
    range = trim(range);
    if (range.empty())
    {
        throw std::invalid_argument("Empty page range");
    }

    std::size_t first = 0;
    std::size_t last  = 0;
    if (const std::size_t dash = range.find('-'); dash == std::string_view::npos)
    {
        first = last = parse_page_number(range, page_count);
    }
    else
    {
        const std::string_view from = trim(range.substr(0, dash));
        const std::string_view to   = trim(range.substr(dash + 1));
        first                       = from.empty() ? 1 : parse_page_number(from, page_count);
        last                        = to.empty() ? page_count : parse_page_number(to, page_count);
    }

    std::vector<std::size_t> pages;
    if (first <= last)
    {
        for (std::size_t page = first; page <= last; ++page)
        {
            pages.push_back(page - 1);
        }
    }
    else
    {
        for (std::size_t page = first; page >= last; --page)
        {
            pages.push_back(page - 1);
        }
    }
    return pages;
}

} // namespace

std::vector<std::size_t> parse_page_ranges(std::string_view text, std::size_t page_count)
{
    std::vector<std::size_t> pages;
    for (const std::vector<std::size_t>& group : parse_page_groups(text, page_count))
    {
        pages.insert(pages.end(), group.begin(), group.end());
    }
    return pages;
}

std::vector<std::vector<std::size_t>> parse_page_groups(std::string_view text, std::size_t page_count)
{
    // "z" and an open end would stand for page 0
    if (page_count == 0)
    {
        throw std::invalid_argument("The document has no pages");
    }

    std::vector<std::vector<std::size_t>> groups;
    while (true)
    {
        const std::size_t comma = text.find(',');
        groups.push_back(parse_range(text.substr(0, comma), page_count));
        if (comma == std::string_view::npos)
        {
            break;
        }
        text.remove_prefix(comma + 1);
    }
    return groups;
}

} // namespace pdfkram
