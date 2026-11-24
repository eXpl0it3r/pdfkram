#include "app/Settings.hpp"

#define NOMINMAX
#include <Windows.h>

#include <ShlObj.h>

import std;

namespace pdfkram::app
{

namespace
{

std::filesystem::path settings_path()
{
    PWSTR folder = nullptr;
    if (FAILED(SHGetKnownFolderPath(FOLDERID_RoamingAppData, 0, nullptr, &folder)))
    {
        CoTaskMemFree(folder);
        return {};
    }
    std::filesystem::path path = std::filesystem::path(folder) / L"PDFKram" / L"settings.ini";
    CoTaskMemFree(folder);
    return path;
}

template <typename T>
void read(const std::map<std::string, std::string>& values, const std::string& key, T& value, T min, T max)
{
    const auto it = values.find(key);
    if (it == values.end())
    {
        return;
    }
    T parsed{};
    if (std::from_chars(it->second.data(), it->second.data() + it->second.size(), parsed).ec != std::errc{})
    {
        return;
    }
    // from_chars takes "nan" and "inf", and clamp lets NaN through
    if constexpr (std::is_floating_point_v<T>)
    {
        if (!std::isfinite(parsed))
        {
            return;
        }
    }
    value = std::clamp(parsed, min, max);
}

void read(const std::map<std::string, std::string>& values, const std::string& key, bool& value)
{
    if (const auto it = values.find(key); it != values.end())
    {
        value = it->second == "1";
    }
}

} // namespace

Settings load_settings()
{
    Settings                           settings;
    std::map<std::string, std::string> values;

    std::ifstream file(settings_path());
    for (std::string line; std::getline(file, line);)
    {
        const std::size_t equals = line.find('=');
        if (equals != std::string::npos)
        {
            values[line.substr(0, equals)] = line.substr(equals + 1);
        }
    }

    read(values, "compress_dpi", settings.compression.target_dpi, 36.0, 1200.0);
    read(values, "compress_quality", settings.compression.jpeg_quality, 1, 100);
    read(values, "compress_gray", settings.compression.grayscale);
    read(values, "compress_bw", settings.compression.bilevel);
    read(values, "compress_jpegs", settings.compression.recompress_jpeg);
    read(values, "compress_mrc", settings.compression.mrc);
    read(values, "save_web", settings.writing.linearize);
    read(values, "save_no_metadata", settings.writing.remove_metadata);
    read(values, "export_dpi", settings.exporting.dpi, 36.0, 1200.0);
    read(values, "export_quality", settings.exporting.quality, 1, 100);
    read(values, "tile_size", settings.tile_size, 64.0, 512.0);
    if (const auto it = values.find("language"); it != values.end())
    {
        if (it->second == "en")
        {
            settings.language = Language::English;
        }
        else if (it->second == "de")
        {
            settings.language = Language::German;
        }
    }
    bool jpeg = settings.exporting.format == ImageFormat::Jpeg;
    read(values, "export_jpeg", jpeg);
    settings.exporting.format = jpeg ? ImageFormat::Jpeg : ImageFormat::Png;
    return settings;
}

void save_settings(const Settings& settings)
{
    const std::filesystem::path path = settings_path();
    if (path.empty())
    {
        return;
    }
    std::error_code error;
    std::filesystem::create_directories(path.parent_path(), error);

    std::ofstream file(path);
    file << std::format("compress_dpi={}\ncompress_quality={}\ncompress_gray={}\ncompress_bw={}\ncompress_jpegs={}\n",
                        settings.compression.target_dpi,
                        settings.compression.jpeg_quality,
                        settings.compression.grayscale ? 1 : 0,
                        settings.compression.bilevel ? 1 : 0,
                        settings.compression.recompress_jpeg ? 1 : 0);
    file << std::format("compress_mrc={}\nsave_web={}\nsave_no_metadata={}\n",
                        settings.compression.mrc ? 1 : 0,
                        settings.writing.linearize ? 1 : 0,
                        settings.writing.remove_metadata ? 1 : 0);
    file << std::format("export_dpi={}\nexport_quality={}\nexport_jpeg={}\n",
                        settings.exporting.dpi,
                        settings.exporting.quality,
                        settings.exporting.format == ImageFormat::Jpeg ? 1 : 0);
    file << std::format("tile_size={}\n", settings.tile_size);
    if (settings.language)
    {
        file << std::format("language={}\n", settings.language == Language::German ? "de" : "en");
    }
}

} // namespace pdfkram::app
