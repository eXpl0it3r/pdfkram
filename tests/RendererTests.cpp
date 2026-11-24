#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

#include "core/Renderer.hpp"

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

TEST_CASE("Rendering the middle of a page", "[renderer]")
{
    const pdfkram::test::TestPdf  file(2);
    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument document(file.path());

    // 101 x 200 points at 144 DPI is 202 x 400 pixels, of which the middle 100 x 100
    const pdfkram::Image part = pdfkram::render_middle(document, 1, 144.0, 100, 100);
    CHECK(part.width == 100);
    CHECK(part.height == 100);
    CHECK(part.rgba.size() == 100u * 100u * 4u);
    // Larger than the page, it's the page
    const pdfkram::Image whole = pdfkram::render_middle(document, 1, 144.0, 1000, 1000);
    CHECK(whole.width == 202);
    CHECK(whole.height == 400);
    CHECK(whole.rgba == pdfkram::render_page(document, 1, 0, {.dpi = 144.0}).rgba);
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

    auto page_count = thread.run(
        [&](RenderThread::Context& context) { return context.document(file.path()).page_count(); });
    CHECK(page_count.get() == 3);
}

TEST_CASE("Dropping the droppable jobs keeps the others", "[renderer]")
{
    RenderThread       thread;
    std::promise<void> release;
    // Holds the thread, so the jobs below are still queued when they get dropped
    auto busy      = thread.run([gate = release.get_future().share()](RenderThread::Context&) { gate.wait(); });
    auto thumbnail = thread.run_droppable([](RenderThread::Context&) { return 1; });
    auto kept      = thread.run([](RenderThread::Context&) { return 2; });
    auto first     = thread.run_first([](RenderThread::Context&) { return 3; });

    thread.drop_droppable();
    release.set_value();

    CHECK(kept.get() == 2);
    CHECK(first.get() == 3);
    CHECK_THROWS_AS(thumbnail.get(), std::future_error);
    busy.get();
}

TEST_CASE("Jobs still queued when the thread goes away don't run", "[renderer]")
{
    std::atomic<int>               ran{0};
    std::vector<std::future<void>> queued;
    {
        RenderThread       thread;
        std::promise<void> started;
        // Busy while the thread is told to stop, with the other jobs waiting behind it
        thread.run(
            [&](RenderThread::Context&)
            {
                started.set_value();
                std::this_thread::sleep_for(std::chrono::milliseconds(100));
            });
        for (int i = 0; i < 100; ++i)
        {
            queued.push_back(thread.run([&](RenderThread::Context&) { ++ran; }));
        }
        started.get_future().wait();
    }
    CHECK(ran == 0);
    for (std::future<void>& job : queued)
    {
        CHECK_THROWS_AS(job.get(), std::future_error);
    }
}

TEST_CASE("A blocked file isn't opened until it's unblocked", "[renderer]")
{
    const pdfkram::test::TestPdf file(2);
    RenderThread                 thread;
    const auto pages = [&](RenderThread::Context& context) { return context.document(file.path()).page_count(); };

    thread.run([&](RenderThread::Context& context) { context.block(file.path()); }).get();
    CHECK_THROWS_AS(thread.run(pages).get(), pdfkram::FileBlocked);
    thread.run([&](RenderThread::Context& context) { context.unblock(file.path()); }).get();
    CHECK(thread.run(pages).get() == 2);
}

TEST_CASE("Other programs can replace an open file, which is opened again", "[renderer]")
{
    const pdfkram::test::TestPdf  two(2);
    const pdfkram::test::TestPdf  three(3);
    const pdfkram::test::TestPdf  four(4);
    const pdfkram::test::TempPath copy("replaced.pdf");
    const pdfkram::test::TempPath saved("replaced.pdf.tmp");
    std::filesystem::copy_file(two.path(), copy.path());

    RenderThread thread(std::chrono::milliseconds(50));
    const auto   pages = [&](RenderThread::Context& context) { return context.document(copy.path()).page_count(); };
    CHECK(thread.run(pages).get() == 2);

    SECTION("Written in place while it's open")
    {
        std::filesystem::copy_file(three.path(), copy.path(), std::filesystem::copy_options::overwrite_existing);
        CHECK(thread.run(pages).get() == 3);
    }
    SECTION("Moved over it, as most programs save, once the thread is idle")
    {
        // Windows doesn't move a file over an open one, so the idle thread closes it
        std::this_thread::sleep_for(std::chrono::milliseconds(500));
        std::filesystem::copy_file(four.path(), saved.path());
        std::filesystem::rename(saved.path(), copy.path());
        CHECK(thread.run(pages).get() == 4);
    }
}
