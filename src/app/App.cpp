#include "app/App.hpp"

#include "app/MainWindow.hpp"

namespace pdfkram::app
{

std::optional<StartTask> start_task(std::string_view argument)
{
    if (argument == "--open")
    {
        return StartTask::Open;
    }
    if (argument == "--compress")
    {
        return StartTask::Compress;
    }
    if (argument == "--images-to-pdf")
    {
        return StartTask::ImagesToPdf;
    }
    return std::nullopt;
}

int run(const std::vector<std::filesystem::path>& files, StartTask task)
{
    MainWindow window(files, task);
    return window.run();
}

} // namespace pdfkram::app
