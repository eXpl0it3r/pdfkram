#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

TEST_CASE("qpdf reads back the pages it wrote", "[qpdf]")
{
    const pdfkram::test::TestPdf file(3);
    CHECK(pdfkram::test::page_widths(file.path()) == std::vector{100, 101, 102});
}
