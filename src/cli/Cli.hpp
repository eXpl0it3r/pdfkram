#pragma once

import std;

namespace pdfkram::cli
{

/// Whether the arguments ask for the command line interface: a command, an option, or a word that
/// can only be a mistyped command. No arguments, or files to open, start the UI instead, also ones
/// that don't exist, which the UI reports.
[[nodiscard]] bool wants_cli(const std::vector<std::string>& args);

/// Runs the command in `args` (args[0] is the program) and returns the process exit code.
int run(const std::vector<std::string>& args);

} // namespace pdfkram::cli
