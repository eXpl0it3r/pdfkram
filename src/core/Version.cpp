#include "core/Version.hpp"

#include <qpdf/QPDF.hh>

namespace pdfkram
{

std::string_view version()
{
    return PDFKRAM_VERSION;
}

std::string_view pdfium_version()
{
    return PDFKRAM_PDFIUM_VERSION;
}

std::string qpdf_version()
{
    return QPDF::QPDFVersion();
}

} // namespace pdfkram
