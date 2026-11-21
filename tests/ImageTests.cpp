#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

#include "core/Assembler.hpp"
#include "core/Document.hpp"
#include "core/Extractor.hpp"
#include "core/ImageCodec.hpp"

using pdfkram::Image;
using pdfkram::test::TempPath;

namespace
{

// A 40 x 20 image, red on the left half and blue on the right
Image test_image()
{
    Image image{.width = 40, .height = 20};
    image.rgba.resize(40 * 20 * 4);
    for (int y = 0; y < 20; ++y)
    {
        for (int x = 0; x < 40; ++x)
        {
            std::uint8_t* pixel = &image.rgba[(y * 40 + x) * 4];
            pixel[0]            = x < 20 ? 0xFF : 0x00;
            pixel[1]            = 0x00;
            pixel[2]            = x < 20 ? 0x00 : 0xFF;
            pixel[3]            = 0xFF;
        }
    }
    return image;
}

} // namespace

TEST_CASE("Rotating images", "[images]")
{
    const Image image   = test_image();
    const Image rotated = pdfkram::rotate_image(image, 90);
    CHECK(rotated.width == 20);
    CHECK(rotated.height == 40);
    // The red left half ends up at the top
    CHECK(rotated.rgba[0] == 0xFF);
    CHECK(rotated.rgba[(39 * 20) * 4 + 2] == 0xFF);
    CHECK(pdfkram::rotate_image(pdfkram::rotate_image(rotated, 180), 90).rgba == image.rgba);
}

TEST_CASE("A JPEG becomes a page as it is", "[images]")
{
    const TempPath jpeg("photo.jpg");
    const TempPath output("photo.pdf");
    const TempPath folder("extracted");
    const std::vector<std::uint8_t> data = pdfkram::encode_image(test_image(), pdfkram::ImageFormat::Jpeg, 90);
    pdfkram::write_file(jpeg.path(), data);

    pdfkram::Document document;
    document.add_file(jpeg.path());
    REQUIRE(document.pages().size() == 1);
    pdfkram::assemble(document, output.path());

    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument pdf(output.path());
    const std::vector<std::filesystem::path> files = pdfkram::extract_images(pdf, {}, folder.path(), "photo");
    REQUIRE(files.size() == 1);
    CHECK(files[0].extension() == ".jpg");
    CHECK(pdfkram::read_file(files[0]) == data);
}

TEST_CASE("A PNG becomes a lossless page", "[images]")
{
    const TempPath png("drawing.png");
    const TempPath output("drawing.pdf");
    pdfkram::write_file(png.path(), pdfkram::encode_image(test_image(), pdfkram::ImageFormat::Png));

    pdfkram::Document document;
    document.add_file(png.path());
    pdfkram::assemble(document, output.path());

    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument pdf(output.path());
    // 40 x 20 pixels at 96 DPI is 30 x 15 points; rendered at 96 DPI it's the image again
    const Image page = pdfkram::render_page(pdf, 0, 0, {.dpi = 96.0});
    REQUIRE(page.width == 40);
    REQUIRE(page.height == 20);
    CHECK(page.rgba[(10 * 40 + 5) * 4] == 0xFF);
    CHECK(page.rgba[(10 * 40 + 35) * 4 + 2] == 0xFF);
}

TEST_CASE("An image used twice is stored once", "[images]")
{
    const TempPath png("twice.png");
    const TempPath output("twice.pdf");
    pdfkram::write_file(png.path(), pdfkram::encode_image(test_image(), pdfkram::ImageFormat::Png));

    pdfkram::Document document;
    document.add_file(png.path());
    document.pages().push_back({.source = 0, .index = 0, .rotation = 90});
    pdfkram::assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const std::vector<QPDFObjectHandle> pages = pdf.getAllPages();
    REQUIRE(pages.size() == 2);
    const auto image = [](QPDFObjectHandle page) { return page.getKey("/Resources").getKey("/XObject").getKey("/Im0").getObjGen(); };
    CHECK(image(pages[0]) == image(pages[1]));
    // Turning the second leaves the first as it was
    CHECK(pages[0].getKey("/Rotate").isNull());
    CHECK(pages[1].getKey("/Rotate").getIntValue() == 90);
}

TEST_CASE("Compressing a PNG page keeps it lossless when a JPEG wouldn't be smaller", "[images][compress]")
{
    // Flat colors, which Flate packs far smaller than any JPEG
    Image image{.width = 400, .height = 300};
    image.rgba.resize(static_cast<std::size_t>(image.width) * image.height * 4);
    for (std::size_t i = 0; i < image.rgba.size(); i += 4)
    {
        const bool left   = (i / 4) % 400 < 200;
        image.rgba[i]     = left ? 0xFF : 0x00;
        image.rgba[i + 1] = 0x00;
        image.rgba[i + 2] = left ? 0x00 : 0xFF;
        image.rgba[i + 3] = 0xFF;
    }
    const TempPath png("flat.png");
    const TempPath output("flat.pdf");
    pdfkram::write_file(png.path(), pdfkram::encode_image(image, pdfkram::ImageFormat::Png));

    pdfkram::Document document;
    document.add_file(png.path());
    const pdfkram::CompressOptions options;
    const pdfkram::CompressStats   stats = pdfkram::assemble(document, output.path(), &options);
    CHECK(stats.images_changed == 0);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFObjectHandle xobjects = pdf.getAllPages().front().getKey("/Resources").getKey("/XObject");
    REQUIRE(xobjects.isDictionary());
    const QPDFObjectHandle stored = xobjects.getKey(*xobjects.getKeys().begin());
    CHECK(stored.getDict().getKey("/Filter").isNameAndEquals("/FlateDecode"));
}
