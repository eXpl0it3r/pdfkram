#pragma once

#include <filesystem>
#include <string>

namespace pdfkram
{

/// The path as UTF-8, which is what qpdf takes for file names on Windows. path::string() would
/// convert to the process code page instead.
[[nodiscard]] inline std::string to_utf8(const std::filesystem::path& path)
{
    const std::u8string text = path.u8string();
    return {reinterpret_cast<const char*>(text.data()), text.size()};
}

[[nodiscard]] inline std::filesystem::path path_from_utf8(const std::string& text)
{
    return std::filesystem::path(std::u8string(reinterpret_cast<const char8_t*>(text.data()), text.size()));
}

} // namespace pdfkram
