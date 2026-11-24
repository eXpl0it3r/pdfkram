#include <qpdf/QPDF.hh>

#include "core/Document.hpp"

#include "core/ImageCodec.hpp"
#include "core/Utf8.hpp"

import std;

namespace pdfkram
{

std::size_t Document::add_file(const std::filesystem::path& path, const std::string& password)
{
    Source source{.path = path, .password = password};
    if (is_image_file(path))
    {
        source.kind       = Source::Kind::Image;
        source.page_count = image_frame_count(path);
    }
    else
    {
        QPDF pdf;
        pdf.processFile(to_utf8(path).c_str(), password.empty() ? nullptr : password.c_str());
        source.page_count = static_cast<int>(pdf.getAllPages().size());
    }

    const std::size_t index = m_sources.size();
    m_sources.push_back(std::move(source));
    for (int page = 0; page < m_sources.back().page_count; ++page)
    {
        m_pages.push_back({.source = index, .index = page});
    }
    return index;
}

std::size_t Document::blank_source(double width, double height)
{
    for (std::size_t i = 0; i < m_sources.size(); ++i)
    {
        if (m_sources[i].kind == Source::Kind::Blank && m_sources[i].width == width && m_sources[i].height == height)
        {
            return i;
        }
    }
    m_sources.push_back({.kind = Source::Kind::Blank, .page_count = 1, .width = width, .height = height});
    return m_sources.size() - 1;
}

void Document::move_pages(std::vector<std::size_t> indices, std::size_t target)
{
    std::ranges::sort(indices);
    const auto [first, last] = std::ranges::unique(indices);
    indices.erase(first, last);

    std::vector<PageRef> moved;
    std::vector<PageRef> rest;
    std::size_t          insert_at = 0;
    for (std::size_t i = 0; i < m_pages.size(); ++i)
    {
        if (std::ranges::binary_search(indices, i))
        {
            moved.push_back(m_pages[i]);
        }
        else
        {
            if (i < target)
            {
                ++insert_at;
            }
            rest.push_back(m_pages[i]);
        }
    }
    rest.insert(rest.begin() + static_cast<std::ptrdiff_t>(insert_at), moved.begin(), moved.end());
    m_pages = std::move(rest);
}

void Document::remove_pages(std::vector<std::size_t> indices)
{
    std::ranges::sort(indices, std::greater{});
    const auto [first, last] = std::ranges::unique(indices);
    indices.erase(first, last);
    for (std::size_t index : indices)
    {
        if (index < m_pages.size())
        {
            m_pages.erase(m_pages.begin() + static_cast<std::ptrdiff_t>(index));
        }
    }
}

void Document::rotate_pages(std::vector<std::size_t> indices, int degrees)
{
    // A page named twice, e.g. by overlapping ranges, still turns once
    std::ranges::sort(indices);
    const auto repeated = std::ranges::unique(indices);
    indices.erase(repeated.begin(), repeated.end());
    for (std::size_t index : indices)
    {
        if (index < m_pages.size())
        {
            m_pages[index].rotation = normalize_rotation(m_pages[index].rotation + degrees);
        }
    }
}

bool Document::is_image_file(const std::filesystem::path& path)
{
    static constexpr std::array extensions{L".jpg", L".jpeg", L".png", L".tif", L".tiff", L".bmp", L".gif", L".webp"};
    std::wstring                extension = path.extension().wstring();
    std::ranges::transform(extension, extension.begin(), [](wchar_t c) { return static_cast<wchar_t>(std::towlower(c)); });
    return std::ranges::find(extensions, extension) != extensions.end();
}

std::vector<std::size_t> interleave_order(std::size_t count, bool backs_reversed)
{
    const std::size_t        fronts = (count + 1) / 2;
    const std::size_t        backs  = count - fronts;
    std::vector<std::size_t> order;
    order.reserve(count);
    for (std::size_t i = 0; i < fronts; ++i)
    {
        order.push_back(i);
        if (i < backs)
        {
            order.push_back(backs_reversed ? count - 1 - i : fronts + i);
        }
    }
    return order;
}

int normalize_rotation(int degrees)
{
    if (degrees % 90 != 0)
    {
        throw std::invalid_argument(std::format("Pages turn in steps of 90 degrees, not {}", degrees));
    }
    return ((degrees % 360) + 360) % 360;
}

} // namespace pdfkram
