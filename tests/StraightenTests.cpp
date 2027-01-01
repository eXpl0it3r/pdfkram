#include <qpdf/Buffer.hh>
#include <qpdf/QPDFPageObjectHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

#include "core/Assembler.hpp"
#include "core/Document.hpp"
#include "core/Pdfium.hpp"
#include "core/Straighten.hpp"

import std;

using pdfkram::Image;
using pdfkram::PageAdjust;
using pdfkram::test::TempPath;
using pdfkram::test::TestPdf;

namespace
{

// A page of text: white, with dark bars for lines
Image text_page()
{
    Image page{.width = 800, .height = 1000};
    page.rgba.assign(static_cast<std::size_t>(page.width) * page.height * 4, 0xFF);
    for (int line = 0; line < 30; ++line)
    {
        for (int y = 120 + line * 25; y < 120 + line * 25 + 8; ++y)
        {
            for (int x = 100; x < 700; ++x)
            {
                std::uint8_t* pixel = &page.rgba[(static_cast<std::size_t>(y) * page.width + x) * 4];
                pixel[0] = pixel[1] = pixel[2] = 20;
            }
        }
    }
    return page;
}

} // namespace

TEST_CASE("Interleaving puts fronts and backs into reading order", "[interleave]")
{
    // Fronts 1 3 5, backs 6 4 2 as a one-sided scanner gives them
    CHECK(pdfkram::interleave_order(6) == std::vector<std::size_t>{0, 5, 1, 4, 2, 3});
    // Backs scanned in order
    CHECK(pdfkram::interleave_order(6, false) == std::vector<std::size_t>{0, 3, 1, 4, 2, 5});
    // An odd count: the last sheet's back is missing
    CHECK(pdfkram::interleave_order(5) == std::vector<std::size_t>{0, 4, 1, 3, 2});
    CHECK(pdfkram::interleave_order(1) == std::vector<std::size_t>{0});
    CHECK(pdfkram::interleave_order(0).empty());
}

TEST_CASE("A skewed scan gets straightened and its dark edge trimmed", "[straighten]")
{
    // Turned 2 degrees anticlockwise, with a dark scanner edge down the left
    Image scan = pdfkram::adjust_image(text_page(), PageAdjust{.angle = -2.0});
    for (int y = 0; y < scan.height; ++y)
    {
        for (int x = 0; x < 40; ++x)
        {
            std::uint8_t* pixel = &scan.rgba[(static_cast<std::size_t>(y) * scan.width + x) * 4];
            pixel[0] = pixel[1] = pixel[2] = 10;
        }
    }

    const PageAdjust adjust = pdfkram::find_adjust(scan);
    CHECK(adjust.angle == Catch::Approx(2.0).margin(0.2));
    // The 40 pixel edge, tilted by the straightening, reaches up to 40 + 500 * sin 2° = 57 pixels in
    CHECK(adjust.left > 0.065);
    CHECK(adjust.left < 0.085);
    CHECK(adjust.right == 0.0);

    // A straight page with clean sides needs nothing
    CHECK(pdfkram::find_adjust(text_page()).empty());
    // Nor does a dark page: it's dark to the middle, no scanner edge
    Image dark{.width = 400, .height = 300};
    dark.rgba.assign(static_cast<std::size_t>(dark.width) * dark.height * 4, 0x30);
    CHECK(pdfkram::find_adjust(dark).empty());
}

TEST_CASE("Trimming and turning an image keeps it the size the trim says", "[straighten]")
{
    const Image page = text_page();
    const Image trimmed = pdfkram::adjust_image(page,
                                                PageAdjust{.angle = 1.0, .left = 0.1, .top = 0.05, .right = 0.1, .bottom = 0.05});
    CHECK(trimmed.width == 640);
    CHECK(trimmed.height == 900);
    // The corner a turn uncovers is white
    CHECK(pdfkram::adjust_image(page, PageAdjust{.angle = 5.0}).rgba[0] == 0xFF);
}

TEST_CASE("Saving a straightened page turns its content and trims its crop box", "[straighten][assembler]")
{
    const TestPdf     source(1);
    const TempPath    output("straight.pdf");
    pdfkram::Document document;
    document.add_file(source.path());
    document.pages()[0].adjust = PageAdjust{.angle = 1.5, .left = 0.1, .top = 0.2};
    pdfkram::assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFPageObjectHelper page(pdf.getAllPages().front());
    // The page is 100 x 200: a tenth off the left, a fifth off the top
    const QPDFObjectHandle::Rectangle box = page.getObjectHandle().getKey("/CropBox").getArrayAsRectangle();
    CHECK(box.llx == Catch::Approx(10.0));
    CHECK(box.lly == Catch::Approx(0.0));
    CHECK(box.urx == Catch::Approx(100.0));
    CHECK(box.ury == Catch::Approx(160.0));
    // The content is wrapped in a turn
    const std::shared_ptr<Buffer> first = page.getObjectHandle().getKey("/Contents").getArrayItem(0).getStreamData();
    const std::string             content(reinterpret_cast<const char*>(first->getBuffer()), first->getSize());
    CHECK(content.starts_with("q 0.999657 -0.026177 0.026177 0.999657"));

    QPDFWriter check(pdf);
    check.setOutputMemory();
    check.write();
    CHECK_FALSE(pdf.anyWarnings());
}

TEST_CASE("Straightening moves the annotations along", "[straighten][assembler]")
{
    const TestPdf     source(2, {.link_first_to_last = true});
    const TempPath    output("turned_link.pdf");
    pdfkram::Document document;
    document.add_file(source.path());
    // A quarter turn makes the move easy to tell: the page is 100 x 200, turned about (50, 100)
    document.pages()[0].adjust = PageAdjust{.angle = 90.0};
    pdfkram::assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    // The link at [0 0 50 50] has its middle at (25, 25), which turns to (-25, 125)
    const QPDFObjectHandle::Rectangle
        rect = pdf.getAllPages().front().getKey("/Annots").getArrayItem(0).getKey("/Rect").getArrayAsRectangle();
    CHECK(rect.llx == Catch::Approx(-50.0));
    CHECK(rect.lly == Catch::Approx(100.0));
    CHECK(rect.urx == Catch::Approx(0.0).margin(1e-6));
    CHECK(rect.ury == Catch::Approx(150.0));
}

TEST_CASE("Straightening a page used twice leaves the other use's annotations", "[straighten][assembler]")
{
    const TestPdf     source(2, {.link_first_to_last = true});
    const TempPath    output("turned_once.pdf");
    pdfkram::Document document;
    document.add_file(source.path());
    document.pages() = {{.index = 0, .adjust = PageAdjust{.angle = 90.0}}, {.index = 1}, {.index = 0}};
    pdfkram::assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const std::vector<QPDFObjectHandle> pages = pdf.getAllPages();
    const QPDFObjectHandle::Rectangle turned = pages[0].getKey("/Annots").getArrayItem(0).getKey("/Rect").getArrayAsRectangle();
    const QPDFObjectHandle::Rectangle kept = pages[2].getKey("/Annots").getArrayItem(0).getKey("/Rect").getArrayAsRectangle();
    CHECK(turned.llx == Catch::Approx(-50.0));
    CHECK(turned.lly == Catch::Approx(100.0));
    CHECK(kept.llx == Catch::Approx(0.0));
    CHECK(kept.lly == Catch::Approx(0.0));
    CHECK(kept.urx == Catch::Approx(50.0));
    CHECK(kept.ury == Catch::Approx(50.0));
}

TEST_CASE("Trimming a page whose crop box reaches past its media box trims the visible area", "[straighten][assembler]")
{
    const TestPdf  plain(1);
    const TempPath source("wide_crop.pdf");
    const TempPath output("trimmed.pdf");
    {
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(plain.path()).c_str());
        QPDFObjectHandle page = pdf.getAllPages().front();
        page.replaceKey("/CropBox", QPDFObjectHandle::newArray(QPDFObjectHandle::Rectangle(-50, -50, 150, 250)));
        const std::string name = pdfkram::to_utf8(source.path());
        QPDFWriter        writer(pdf, name.c_str());
        writer.write();
    }
    pdfkram::Document document;
    document.add_file(source.path());
    document.pages()[0].adjust = PageAdjust{.left = 0.1, .top = 0.2};
    pdfkram::assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    // The fractions are of the 100 x 200 media box, which is all that shows
    const QPDFObjectHandle::Rectangle box = pdf.getAllPages().front().getKey("/CropBox").getArrayAsRectangle();
    CHECK(box.llx == Catch::Approx(10.0));
    CHECK(box.lly == Catch::Approx(0.0));
    CHECK(box.urx == Catch::Approx(100.0));
    CHECK(box.ury == Catch::Approx(160.0));
}

TEST_CASE("Blank pages are found, pages with a little text aren't", "[blank]")
{
    Image page{.width = 800, .height = 1000};
    page.rgba.assign(static_cast<std::size_t>(page.width) * page.height * 4, 0xFF);
    const auto fill = [&](int left, int top, int width, int height, std::uint8_t value)
    {
        for (int y = top; y < top + height; ++y)
        {
            for (int x = left; x < left + width; ++x)
            {
                std::uint8_t* pixel = &page.rgba[(static_cast<std::size_t>(y) * page.width + x) * 4];
                pixel[0] = pixel[1] = pixel[2] = value;
            }
        }
    };

    CHECK(pdfkram::is_blank(page));
    // Dust, a dark scanner edge and what shows through from the back
    fill(300, 300, 1, 1, 0);
    fill(500, 700, 2, 1, 0);
    fill(0, 0, 20, 1000, 0);
    fill(100, 200, 600, 300, 180);
    CHECK(pdfkram::is_blank(page));
    // One line of text
    for (int letter = 0; letter < 30; ++letter)
    {
        fill(150 + letter * 15, 500, 8, 12, 30);
    }
    CHECK_FALSE(pdfkram::is_blank(page));

    CHECK_FALSE(pdfkram::is_blank(text_page()));
}

TEST_CASE("The size a page shows at", "[blank]")
{
    const TestPdf     file(1);
    pdfkram::Document document;
    document.add_file(file.path());
    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument pdf(file.path());

    const auto size = [&](const pdfkram::PageRef& page)
    { return pdfkram::shown_page_size(document.sources()[page.source], page, &pdf); };
    CHECK(size({}) == std::pair{100.0, 200.0});
    CHECK(size({.rotation = 90}) == std::pair{200.0, 100.0});
    const auto [width, height] = size({.adjust = {.left = 0.1, .top = 0.25}});
    CHECK(width == Catch::Approx(90.0));
    CHECK(height == Catch::Approx(150.0));

    const std::size_t blank = document.blank_source(300.0, 400.0);
    CHECK(size({.source = blank, .rotation = 270}) == std::pair{400.0, 300.0});
    CHECK(pdfkram::is_blank_page(document.sources()[blank], {.source = blank}, nullptr));
}
