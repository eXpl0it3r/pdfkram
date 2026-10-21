#include "TestPdf.hpp"

#include "core/Pdfium.hpp"

#include <catch2/catch_test_macros.hpp>

#include <stdexcept>

TEST_CASE("PDFium loads a file written by qpdf", "[pdfium]")
{
    const pdfkram::test::TestPdf  file(2);
    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument document(file.path());

    REQUIRE(document.page_count() == 2);
    FPDF_PAGE page = FPDF_LoadPage(document.get(), 1);
    REQUIRE(page);
    CHECK(FPDF_GetPageWidthF(page) == 101.0f);
    FPDF_ClosePage(page);
}

TEST_CASE("PDFium reports files it can't load", "[pdfium]")
{
    const pdfkram::PdfiumLibrary library;
    CHECK_THROWS_AS(pdfkram::PdfiumDocument("does-not-exist.pdf"), std::runtime_error);
}
