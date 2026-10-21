#include "TestPdf.hpp"

#include "core/Assembler.hpp"
#include "core/Compressor.hpp"
#include "core/Document.hpp"
#include "core/Renderer.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <cmath>
#include <format>

using pdfkram::test::TempPath;

namespace
{

// A page with a 1200 x 900 RGB image stored losslessly, drawn 4 x 3 inches large, so at 300 DPI
void write_scan(const std::filesystem::path& path, bool through_form)
{
    QPDF pdf;
    pdf.emptyPDF();

    std::string pixels(1200 * 900 * 3, '\0');
    for (int y = 0; y < 900; ++y)
    {
        for (int x = 0; x < 1200; ++x)
        {
            char* pixel = &pixels[(static_cast<std::size_t>(y) * 1200 + x) * 3];
            pixel[0]    = static_cast<char>(x * 255 / 1200);
            pixel[1]    = static_cast<char>(y * 255 / 900);
            pixel[2]    = static_cast<char>((x * 7 + y * 13) % 256); // noise that doesn't deflate well
        }
    }
    QPDFObjectHandle image = QPDFObjectHandle::newStream(&pdf, pixels);
    image.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    image.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    image.getDict().replaceKey("/Width", QPDFObjectHandle::newInteger(1200));
    image.getDict().replaceKey("/Height", QPDFObjectHandle::newInteger(900));
    image.getDict().replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
    image.getDict().replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceRGB"));

    QPDFObjectHandle page = pdf.makeIndirectObject(QPDFObjectHandle::parse("<< /Type /Page /MediaBox [0 0 288 216] >>"));
    QPDFObjectHandle resources = QPDFObjectHandle::newDictionary();
    if (through_form)
    {
        // The form scales by 2, the page by 144: still 288 x 216 points
        QPDFObjectHandle form = QPDFObjectHandle::newStream(&pdf, "q 144 0 0 108 0 0 cm /Im0 Do Q");
        form.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
        form.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/Form"));
        form.getDict().replaceKey("/BBox", QPDFObjectHandle::parse("[0 0 288 216]"));
        form.getDict().replaceKey("/Matrix", QPDFObjectHandle::parse("[2 0 0 2 0 0]"));
        form.getDict().replaceKey("/Resources", QPDFObjectHandle::parse("<< >>"));
        form.getDict().getKey("/Resources").replaceKey("/XObject", QPDFObjectHandle::newDictionary());
        form.getDict().getKey("/Resources").getKey("/XObject").replaceKey("/Im0", image);
        resources.replaceKey("/XObject", QPDFObjectHandle::newDictionary());
        resources.getKey("/XObject").replaceKey("/Fm0", form);
        page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, "/Fm0 Do"));
    }
    else
    {
        resources.replaceKey("/XObject", QPDFObjectHandle::newDictionary());
        resources.getKey("/XObject").replaceKey("/Im0", image);
        page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, "q 288 0 0 216 0 0 cm /Im0 Do Q"));
    }
    page.replaceKey("/Resources", resources);
    QPDFPageDocumentHelper(pdf).addPage(QPDFPageObjectHelper(page), false);

    QPDFWriter writer(pdf, pdfkram::to_utf8(path).c_str());
    writer.write();
}

QPDFObjectHandle first_image(QPDF& pdf)
{
    for (QPDFObjectHandle object : pdf.getAllObjects())
    {
        if (object.isStream() && object.getDict().getKey("/Subtype").isNameAndEquals("/Image"))
            return object;
    }
    return QPDFObjectHandle::newNull();
}

} // namespace

TEST_CASE("Compressing scales images down to the target resolution", "[compress]")
{
    const bool     through_form = GENERATE(false, true);
    const TempPath input(std::format("scan{}.pdf", through_form));
    const TempPath output(std::format("small{}.pdf", through_form));
    write_scan(input.path(), through_form);

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options{.target_dpi = 150.0, .jpeg_quality = 75};
    const pdfkram::CompressStats   stats = pdfkram::assemble(document, output.path(), &options);

    CHECK(stats.images == 1);
    CHECK(stats.images_changed == 1);
    CHECK(std::filesystem::file_size(output.path()) < std::filesystem::file_size(input.path()) / 4);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFObjectHandle image = first_image(pdf);
    REQUIRE(image.isStream());
    CHECK(image.getDict().getKey("/Width").getIntValue() == 600);
    CHECK(image.getDict().getKey("/Height").getIntValue() == 450);
    CHECK(image.getDict().getKey("/Filter").isNameAndEquals("/DCTDecode"));
}

TEST_CASE("Compressing tells how far it got", "[compress]")
{
    const TempPath input("scan_progress.pdf");
    const TempPath output("small_progress.pdf");
    write_scan(input.path(), false);

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options{.target_dpi = 150.0, .jpeg_quality = 75};
    std::vector<pdfkram::Progress> steps;
    pdfkram::assemble(document.sources(), document.pages(), output.path(), &options,
                      [&](const pdfkram::Progress& step) { steps.push_back(step); });

    REQUIRE(!steps.empty());
    CHECK(steps.front().stage == pdfkram::Progress::Stage::Compressing);
    CHECK(steps.front().done == 0);
    CHECK(steps.front().total == 1);
    CHECK(steps.back().stage == pdfkram::Progress::Stage::Writing);
    CHECK(steps.back().done == 100);
}

TEST_CASE("Compressing leaves images at the target resolution alone", "[compress]")
{
    const TempPath input("scan.pdf");
    const TempPath output("same.pdf");
    write_scan(input.path(), false);

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options{.target_dpi = 300.0, .jpeg_quality = 75};
    pdfkram::assemble(document, output.path(), &options);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    // Stored losslessly, it still becomes a JPEG of the same size
    QPDFObjectHandle image = first_image(pdf);
    CHECK(image.getDict().getKey("/Width").getIntValue() == 1200);
    CHECK(image.getDict().getKey("/Filter").isNameAndEquals("/DCTDecode"));
}

namespace
{

// A page with a 1 bit image of stripes and a diagonal, stored losslessly
void write_bilevel(const std::filesystem::path& path)
{
    QPDF pdf;
    pdf.emptyPDF();

    constexpr int width  = 203; // not a multiple of 8, so rows have padding
    constexpr int height = 150;
    constexpr int stride = (width + 7) / 8;
    std::string   pixels(stride * height, '\xFF');
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            if (x / 10 % 2 == 0 || x == y)
                pixels[y * stride + x / 8] = static_cast<char>(pixels[y * stride + x / 8] & ~(0x80 >> (x % 8)));
        }
    }
    QPDFObjectHandle image = QPDFObjectHandle::newStream(&pdf, pixels);
    image.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    image.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    image.getDict().replaceKey("/Width", QPDFObjectHandle::newInteger(width));
    image.getDict().replaceKey("/Height", QPDFObjectHandle::newInteger(height));
    image.getDict().replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(1));
    image.getDict().replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceGray"));

    QPDFObjectHandle page = pdf.makeIndirectObject(QPDFObjectHandle::parse(
        std::format("<< /Type /Page /MediaBox [0 0 {} {}] >>", width, height)));
    QPDFObjectHandle resources = QPDFObjectHandle::newDictionary();
    resources.replaceKey("/XObject", QPDFObjectHandle::newDictionary());
    resources.getKey("/XObject").replaceKey("/Im0", image);
    page.replaceKey("/Resources", resources);
    page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, std::format("q {} 0 0 {} 0 0 cm /Im0 Do Q", width, height)));
    QPDFPageDocumentHelper(pdf).addPage(QPDFPageObjectHelper(page), false);

    QPDFWriter writer(pdf, pdfkram::to_utf8(path).c_str());
    writer.setCompressStreams(false); // stored raw, so JBIG2 is smaller
    writer.write();
}

} // namespace

TEST_CASE("Black and white images become JBIG2 without losing a pixel", "[compress]")
{
    const TempPath input("bilevel.pdf");
    const TempPath output("bilevel-jbig2.pdf");
    write_bilevel(input.path());

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options;
    const pdfkram::CompressStats   stats = pdfkram::assemble(document, output.path(), &options);
    CHECK(stats.images_changed == 1);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    CHECK(first_image(pdf).getDict().getKey("/Filter").isNameAndEquals("/JBIG2Decode"));

    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument before(input.path());
    const pdfkram::PdfiumDocument after(output.path());
    CHECK(pdfkram::render_page(before, 0, 0, {.dpi = 72.0}).rgba == pdfkram::render_page(after, 0, 0, {.dpi = 72.0}).rgba);
}

namespace
{

// The widths of the images in the PDF at `path`, smallest first
std::vector<long long> image_widths(const std::filesystem::path& path)
{
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(path).c_str());
    std::vector<long long> widths;
    for (QPDFObjectHandle object : pdf.getAllObjects())
    {
        if (object.isStream() && object.getDict().getKey("/Subtype").isNameAndEquals("/Image"))
            widths.push_back(object.getDict().getKey("/Width").getIntValue());
    }
    std::ranges::sort(widths);
    return widths;
}

} // namespace

TEST_CASE("Each page's own settings compress only its images", "[compress]")
{
    const TempPath first("scan_first.pdf");
    const TempPath second("scan_second.pdf");
    const TempPath output("each.pdf");
    write_scan(first.path(), false);
    write_scan(second.path(), false);

    pdfkram::Document document;
    document.add_file(first.path());
    document.add_file(second.path());
    document.pages()[0].compression = pdfkram::CompressOptions{.target_dpi = 150.0};
    const pdfkram::CompressStats stats = pdfkram::assemble(document, output.path());

    CHECK(stats.images == 2);
    CHECK(stats.images_changed == 1);
    CHECK(image_widths(output.path()) == std::vector<long long>{600, 1200});
}

TEST_CASE("An image on several pages gets the gentlest of their settings", "[compress]")
{
    const TempPath input("scan_shared.pdf");
    const TempPath output("shared.pdf");
    write_scan(input.path(), false);

    pdfkram::Document document;
    document.add_file(input.path());
    // The same page twice shares its image
    document.pages() = {{.index = 0, .compression = pdfkram::CompressOptions{.target_dpi = 150.0}},
                        {.index = 0, .compression = pdfkram::CompressOptions{.target_dpi = 200.0}}};

    SECTION("both pages compressed: the higher resolution wins")
    {
        pdfkram::assemble(document, output.path());
        CHECK(image_widths(output.path()) == std::vector<long long>{800});
    }
    SECTION("one page left as it is: so is the image")
    {
        document.pages()[1].compression.reset();
        const pdfkram::CompressStats stats = pdfkram::assemble(document, output.path());
        CHECK(stats.images_changed == 0);
        CHECK(image_widths(output.path()) == std::vector<long long>{1200});
    }
    SECTION("the analysis knows both pages")
    {
        const std::vector<pdfkram::ImageUse> uses = pdfkram::analyze_document(document.sources(), document.pages());
        REQUIRE(uses.size() == 1);
        CHECK(uses[0].pages == std::vector<std::size_t>{0, 1});
        const std::vector<std::optional<pdfkram::CompressOptions>> each{document.pages()[0].compression, document.pages()[1].compression};
        CHECK(pdfkram::image_options(uses[0], each)->target_dpi == 200.0);
    }
}

namespace
{

// A 1600 x 1200 color scan drawn at 300 DPI: yellowish paper getting darker to the right, lines
// of dark blue "text" in the top half, and a photo in the bottom right
void write_color_scan(const std::filesystem::path& path, bool with_text)
{
    constexpr int Width  = 1600;
    constexpr int Height = 1200;
    std::string   pixels(static_cast<std::size_t>(Width) * Height * 3, '\0');
    for (int y = 0; y < Height; ++y)
    {
        for (int x = 0; x < Width; ++x)
        {
            auto* pixel = reinterpret_cast<std::uint8_t*>(&pixels[(static_cast<std::size_t>(y) * Width + x) * 3]);
            pixel[0]    = static_cast<std::uint8_t>(250 - x / 40);
            pixel[1]    = static_cast<std::uint8_t>(245 - x / 40);
            pixel[2]    = static_cast<std::uint8_t>(215 - x / 40);
            const bool text = with_text && y >= 100 && y < 560 && (y - 100) % 40 < 22 && x >= 100 && x < 1500 && (x / 3) % 7 < 3 &&
                              ((y - 100) % 40 < 4 || (x / 3) % 7 == 0 || (y - 100) % 40 >= 18);
            if (text)
            {
                pixel[0] = 20;
                pixel[1] = 30;
                pixel[2] = 120;
            }
            if (x >= 900 && x < 1400 && y >= 700 && y < 1100)
            {
                // Smooth, mostly mid-tone, like a photo
                pixel[0] = static_cast<std::uint8_t>(60 + (x - 900) / 5);
                pixel[1] = static_cast<std::uint8_t>(80 + (y - 700) / 4);
                pixel[2] = static_cast<std::uint8_t>(100 + ((x + y) % 50));
            }
        }
    }

    QPDF pdf;
    pdf.emptyPDF();
    QPDFObjectHandle image = QPDFObjectHandle::newStream(&pdf, pixels);
    image.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/XObject"));
    image.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/Image"));
    image.getDict().replaceKey("/Width", QPDFObjectHandle::newInteger(Width));
    image.getDict().replaceKey("/Height", QPDFObjectHandle::newInteger(Height));
    image.getDict().replaceKey("/BitsPerComponent", QPDFObjectHandle::newInteger(8));
    image.getDict().replaceKey("/ColorSpace", QPDFObjectHandle::newName("/DeviceRGB"));
    QPDFObjectHandle page = pdf.makeIndirectObject(QPDFObjectHandle::parse("<< /Type /Page /MediaBox [0 0 384 288] >>"));
    QPDFObjectHandle resources = QPDFObjectHandle::newDictionary();
    resources.replaceKey("/XObject", QPDFObjectHandle::newDictionary());
    resources.getKey("/XObject").replaceKey("/Im0", image);
    page.replaceKey("/Resources", resources);
    page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, "q 384 0 0 288 0 0 cm /Im0 Do Q"));
    QPDFPageDocumentHelper(pdf).addPage(QPDFPageObjectHelper(page), false);
    QPDFWriter writer(pdf, pdfkram::to_utf8(path).c_str());
    writer.write();
}

// The average difference of the color bytes of two renders of the same size within a rectangle
double difference(const pdfkram::Image& a, const pdfkram::Image& b, int left, int top, int right, int bottom)
{
    double      sum   = 0.0;
    std::size_t count = 0;
    for (int y = top; y < bottom; ++y)
    {
        for (int x = left; x < right; ++x)
        {
            for (int c = 0; c < 3; ++c)
            {
                const std::size_t at = (static_cast<std::size_t>(y) * a.width + x) * 4 + c;
                sum += std::abs(static_cast<int>(a.rgba[at]) - static_cast<int>(b.rgba[at]));
                ++count;
            }
        }
    }
    return sum / static_cast<double>(count);
}

} // namespace

TEST_CASE("Color scans get split into sharp text over a smaller background", "[compress][mrc]")
{
    const TempPath input("color-scan.pdf");
    const TempPath output("color-scan-mrc.pdf");
    write_color_scan(input.path(), true);

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options{.target_dpi = 100.0, .jpeg_quality = 70, .mrc = true};
    {
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(input.path()).c_str());
        CHECK(pdfkram::preview_compression(pdfkram::analyze_images(pdf), options).to_separate == 1);
    }
    const pdfkram::CompressStats stats = pdfkram::assemble(document, output.path(), &options);
    CHECK(stats.images_changed == 1);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFObjectHandle form = pdf.getAllPages().front().getKey("/Resources").getKey("/XObject").getKey("/Im0");
    REQUIRE(form.isStream());
    CHECK(form.getDict().getKey("/Subtype").isNameAndEquals("/Form"));
    QPDFObjectHandle background = form.getDict().getKey("/Resources").getKey("/XObject").getKey("/Bg");
    QPDFObjectHandle foreground = form.getDict().getKey("/Resources").getKey("/XObject").getKey("/Fg");
    // 1600 pixels across 5.33 inches, at 100 DPI
    CHECK(background.getDict().getKey("/Width").getIntValue() == 533);
    CHECK(foreground.getDict().getKey("/Mask").getDict().getKey("/Filter").isNameAndEquals("/JBIG2Decode"));
    CHECK(foreground.getDict().getKey("/Mask").getDict().getKey("/Width").getIntValue() == 1600);

    const pdfkram::PdfiumLibrary  library;
    const pdfkram::PdfiumDocument before(input.path());
    const pdfkram::PdfiumDocument after(output.path());
    const pdfkram::Image          original = pdfkram::render_page(before, 0, 0, {.dpi = 150.0});
    const pdfkram::Image          layered  = pdfkram::render_page(after, 0, 0, {.dpi = 150.0});
    REQUIRE(original.width == layered.width);
    CHECK(difference(original, layered, 50, 50, 750, 280) < 12.0);  // text
    CHECK(difference(original, layered, 50, 320, 400, 580) < 6.0);  // paper
    CHECK(difference(original, layered, 470, 370, 680, 530) < 12.0); // photo
    // A pixel in the middle of a stroke is as dark as it was
    const std::size_t stroke = (static_cast<std::size_t>(50) * original.width + 54) * 4;
    CHECK(std::abs(static_cast<int>(original.rgba[stroke + 2]) - static_cast<int>(layered.rgba[stroke + 2])) < 40);
    CHECK(layered.rgba[stroke] < 80);
}

TEST_CASE("A scan without text isn't split", "[compress][mrc]")
{
    const TempPath input("photo-scan.pdf");
    const TempPath output("photo-scan-small.pdf");
    write_color_scan(input.path(), false);

    pdfkram::Document document;
    document.add_file(input.path());
    const pdfkram::CompressOptions options{.target_dpi = 100.0, .mrc = true};
    CHECK(pdfkram::assemble(document, output.path(), &options).images_changed == 1);

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFObjectHandle image = pdf.getAllPages().front().getKey("/Resources").getKey("/XObject").getKey("/Im0");
    CHECK(image.getDict().getKey("/Subtype").isNameAndEquals("/Image"));
    CHECK(image.getDict().getKey("/Filter").isNameAndEquals("/DCTDecode"));
    CHECK(image.getDict().getKey("/Width").getIntValue() == 533);
}
