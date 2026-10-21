#pragma once

#include <string>

namespace pdfkram
{

/// The third-party licenses packed into the exe, empty if they can't be unpacked
[[nodiscard]] std::string third_party_notices();

} // namespace pdfkram
