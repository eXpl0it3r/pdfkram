#include "TestPdf.hpp"

#include "core/Renderer.hpp"

#include <catch2/catch_test_macros.hpp>

using pdfkram::RenderOptions;
using pdfkram::RenderThread;

TEST_CASE("Rendering a page", "[renderer]")
{
    const pdfkram::test::TestPdf  file(2);
    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument document(file.path());

    SECTION("At a resolution")
    {
        // 101 x 200 points at 144 DPI
        const pdfkram::Image image = pdfkram::render_page(document, 1, 0, {.dpi = 144.0});
        CHECK(image.width == 202);
        CHECK(image.height == 400);
        REQUIRE(image.rgba.size() == 202u * 400u * 4u);
        // An empty page is white and opaque
        CHECK(image.rgba[0] == 0xFF);
        CHECK(image.rgba[3] == 0xFF);
    }
    SECTION("Turned and fitted into a square")
    {
        const pdfkram::Image image = pdfkram::render_page(document, 0, 90, {.max_edge = 100});
        CHECK(image.width == 100);
        CHECK(image.height == 50);
    }
    SECTION("A page that doesn't exist")
    {
        CHECK_THROWS(pdfkram::render_page(document, 2, 0, {.dpi = 72.0}));
    }
}

TEST_CASE("Rendering on the render thread", "[renderer]")
{
    const pdfkram::test::TestPdf file(3);
    RenderThread                 thread;

    auto first  = thread.render(file.path(), 0, 0, {.max_edge = 64});
    auto second = thread.render(file.path(), 2, 0, {.max_edge = 64});
    auto broken = thread.render("does-not-exist.pdf", 0, 0, {.max_edge = 64});

    CHECK(first.get().height == 64);
    CHECK(second.get().width == 33);
    CHECK_THROWS(broken.get());

    auto page_count = thread.run([&](RenderThread::Context& context) { return context.document(file.path()).page_count(); });
    CHECK(page_count.get() == 3);
}
