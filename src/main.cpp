#include "app/App.hpp"
#include "cli/Cli.hpp"

#define NOMINMAX
#include <Windows.h>

#include <cstdio> // stdout and stderr are macros, which import std leaves out
import std;

import winui;

namespace
{

// The manifest's consoleAllocationPolicy means there's no console of our own, so borrow the parent's.
// Without one the output goes nowhere.
void attach_console()
{
    if (GetConsoleWindow() || !AttachConsole(ATTACH_PARENT_PROCESS))
    {
        return;
    }

    FILE* stream = nullptr;
    freopen_s(&stream, "CONOUT$", "w", stdout);
    freopen_s(&stream, "CONOUT$", "w", stderr);
}

// Windows before 11 24H2 ignores consoleAllocationPolicy and opens a console when started from Explorer.
void release_own_console()
{
    DWORD processes[2]{};
    if (GetConsoleProcessList(processes, 2) == 1)
    {
        FreeConsole();
    }
}

} // namespace

int main()
{
    const std::vector<std::string> args = ui::command_line();

    // Before the CLI check, which takes anything starting with "-" as a mistyped command
    if (args.size() == 2)
    {
        if (const std::optional<pdfkram::app::StartTask> task = pdfkram::app::start_task(args[1]))
        {
            release_own_console();
            return pdfkram::app::run({}, *task);
        }
    }

    if (pdfkram::cli::wants_cli(args))
    {
        attach_console();
        return pdfkram::cli::run(args);
    }

    release_own_console();

    std::vector<std::filesystem::path> files;
    for (std::size_t i = 1; i < args.size(); ++i)
    {
        files.push_back(ui::path_from_utf8(args[i]));
    }
    return pdfkram::app::run(files);
}
