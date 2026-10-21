#pragma once

#include <string>
#include <vector>

namespace pdfkram::cli
{

/// Whether the arguments ask for the command line interface. No arguments, or only files to open,
/// start the UI instead.
[[nodiscard]] bool wants_cli(const std::vector<std::string>& args);

/// Runs the command in `args` (args[0] is the program) and returns the process exit code.
int run(const std::vector<std::string>& args);

} // namespace pdfkram::cli
