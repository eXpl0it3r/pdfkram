#pragma once

#include "core/Assembler.hpp"
#include "core/Compressor.hpp"
#include "core/Extractor.hpp"
#include "core/Language.hpp"

import std;

namespace pdfkram::app
{

/// What the dialogs remember between runs, kept in %APPDATA%\PDFKram\settings.ini
struct Settings
{
    CompressOptions         compression;
    ExportOptions           exporting;
    WriteOptions            writing;
    double                  tile_size = 168.0; ///< Thumbnail edge in the page grid, DIPs
    std::optional<Language> language;          ///< Unset follows Windows
};

/// Missing or invalid values keep their defaults, numbers are clamped to their range
[[nodiscard]] Settings load_settings();

/// Saves the settings, quietly giving up when the file can't be written
void save_settings(const Settings& settings);

} // namespace pdfkram::app
