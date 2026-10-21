#pragma once

#include <string>
#include <string_view>

namespace pdfkram
{

[[nodiscard]] std::string_view version();
[[nodiscard]] std::string_view pdfium_version();
[[nodiscard]] std::string qpdf_version();

} // namespace pdfkram
