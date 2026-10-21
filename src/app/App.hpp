#pragma once

#include <filesystem>
#include <optional>
#include <string_view>
#include <vector>

namespace pdfkram::app
{

/// What the window does right after it opens, asked for by a jump list task
enum class StartTask
{
    None,
    Open,        ///< --open: pick files to open
    Compress,    ///< --compress: pick a PDF, then compress it
    ImagesToPdf, ///< --images-to-pdf: pick images, then save them as a PDF
};

[[nodiscard]] std::optional<StartTask> start_task(std::string_view argument);

/// Blocks until the window closes and returns the exit code
int run(const std::vector<std::filesystem::path>& files, StartTask task = StartTask::None);

} // namespace pdfkram::app
