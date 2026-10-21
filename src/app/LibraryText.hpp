#pragma once

#include "core/Language.hpp"

namespace pdfkram::app
{

/// Translates the text libwinui draws itself, English for anything but German
void apply_library_text(Language language);

} // namespace pdfkram::app
