// Runs pdfkram.exe on real PDFs (tests/corpus/FetchCorpus.cmake downloads them) and checks what it
// wrote with qpdf. Each command of the command line is covered at least once.

#include <qpdf/Buffer.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>
#include <qpdf/QPDFPageObjectHelper.hh>

#include <catch2/catch_test_macros.hpp>

#include "TestPdf.hpp"

#include <cstdio> // _wpopen is Microsoft's, which import std leaves out
import std;

using pdfkram::test::TempPath;

namespace
{

namespace fs = std::filesystem;

const fs::path ApolloPressKit = fs::path(PDFKRAM_CORPUS_DIR) / "apollo-11-press-kit.pdf";
const fs::path Spinoff1999    = fs::path(PDFKRAM_CORPUS_DIR) / "spinoff-1999.pdf";
const fs::path Spinoff1993    = fs::path(PDFKRAM_CORPUS_DIR) / "spinoff-1993.pdf";

struct Result
{
    int         exit_code = -1;
    std::string output; // stdout and stderr together
};

std::wstring quoted(const std::wstring& text)
{
    return L"\"" + text + L"\"";
}

Result run_pdfkram(const std::vector<std::wstring>& arguments)
{
    std::wstring command = quoted(fs::path(PDFKRAM_EXE).wstring());
    for (const std::wstring& argument : arguments)
    {
        command += L" " + quoted(argument);
    }
    // cmd.exe strips the outer quotes of a line that starts with one
    command = L"\"" + command + L" 2>&1\"";

    Result result;
    FILE*  pipe = _wpopen(command.c_str(), L"rb");
    REQUIRE(pipe != nullptr);
    char buffer[4096];
    for (std::size_t read; (read = std::fread(buffer, 1, sizeof(buffer), pipe)) > 0;)
    {
        result.output.append(buffer, read);
    }
    result.exit_code = _pclose(pipe);
    return result;
}

// Runs pdfkram.exe and requires it to succeed
std::string run(const std::vector<std::wstring>& arguments)
{
    const Result result = run_pdfkram(arguments);
    INFO(result.output);
    REQUIRE(result.exit_code == 0);
    return result.output;
}

std::wstring w(const fs::path& path)
{
    return path.wstring();
}

struct Pdf
{
    explicit Pdf(const fs::path& path)
    {
        qpdf.processFile(pdfkram::to_utf8(path).c_str());
    }

    QPDF qpdf;
};

std::string stream_data(QPDFObjectHandle stream)
{
    const std::shared_ptr<Buffer> data = stream.getRawStreamData();
    return std::string(reinterpret_cast<const char*>(data->getBuffer()), data->getSize());
}

// A hash of what a page shows: its content streams and the images it draws, as stored. Copying a
// page into another file keeps it, so it tells which page of the input ended up where.
std::size_t fingerprint(QPDFObjectHandle page)
{
    std::string      data;
    QPDFObjectHandle contents = page.getKey("/Contents");
    if (contents.isArray())
    {
        for (QPDFObjectHandle part : contents.getArrayAsVector())
        {
            data += stream_data(part);
        }
    }
    else if (contents.isStream())
    {
        data += stream_data(contents);
    }
    for (auto& [name, image] : QPDFPageObjectHelper(page).getImages())
    {
        data += stream_data(image);
    }
    return std::hash<std::string>{}(data);
}

std::vector<std::size_t> fingerprints(const fs::path& path)
{
    Pdf                      pdf(path);
    std::vector<std::size_t> prints;
    for (QPDFObjectHandle page : pdf.qpdf.getAllPages())
    {
        prints.push_back(fingerprint(page));
    }
    return prints;
}

// The fingerprints of the given pages, numbered from 1
std::vector<std::size_t> pick(const std::vector<std::size_t>& prints, const std::vector<int>& numbers)
{
    std::vector<std::size_t> picked;
    for (int number : numbers)
    {
        picked.push_back(prints.at(static_cast<std::size_t>(number - 1)));
    }
    return picked;
}

std::size_t page_count(const fs::path& path)
{
    return Pdf(path).qpdf.getAllPages().size();
}

// The titles of the top-level bookmarks with the number of the page each leads to
std::vector<std::pair<std::string, int>> top_bookmarks(const fs::path& path)
{
    Pdf                                      pdf(path);
    const std::vector<QPDFObjectHandle>      pages = pdf.qpdf.getAllPages();
    std::vector<std::pair<std::string, int>> found;
    QPDFOutlineDocumentHelper                outlines(pdf.qpdf);
    for (QPDFOutlineObjectHelper& item : outlines.getTopLevelOutlines())
    {
        const auto page = std::ranges::find_if(pages,
                                               [&](QPDFObjectHandle each)
                                               { return each.getObjGen() == item.getDestPage().getObjGen(); });
        found.emplace_back(item.getTitle(), page == pages.end() ? 0 : static_cast<int>(page - pages.begin()) + 1);
    }
    return found;
}

// The number of link annotations, and how many of them lead to a page that isn't in the file
std::pair<int, int> links(const fs::path& path)
{
    Pdf                                 pdf(path);
    const std::vector<QPDFObjectHandle> pages  = pdf.qpdf.getAllPages();
    int                                 count  = 0;
    int                                 broken = 0;
    for (QPDFObjectHandle page : pages)
    {
        for (QPDFAnnotationObjectHelper& annotation : QPDFPageObjectHelper(page).getAnnotations("/Link"))
        {
            ++count;
            QPDFObjectHandle destination = annotation.getObjectHandle().getKey("/Dest");
            QPDFObjectHandle action      = annotation.getObjectHandle().getKey("/A");
            if (!destination.isArray() && action.isDictionary() && action.getKey("/S").isNameAndEquals("/GoTo"))
            {
                destination = action.getKey("/D");
            }
            if (destination.isArray() && destination.getArrayNItems() > 0)
            {
                const QPDFObjGen target = destination.getArrayItem(0).getObjGen();
                if (std::ranges::none_of(pages, [&](QPDFObjectHandle each) { return each.getObjGen() == target; }))
                {
                    ++broken;
                }
            }
        }
    }
    return {count, broken};
}

// The filters of the images on the pages, in the forms they draw and in the masks of those
// images, counted. Mixed raster content keeps its text as the JBIG2 mask of a color image.
std::map<std::string, int> image_filters(const fs::path& path)
{
    Pdf                        pdf(path);
    std::map<std::string, int> filters;
    const auto                 count = [&](QPDFObjectHandle image)
    {
        QPDFObjectHandle filter = image.getDict().getKey("/Filter");
        if (filter.isArray() && filter.getArrayNItems() > 0)
        {
            filter = filter.getArrayItem(0);
        }
        ++filters[filter.isName() ? filter.getName() : "none"];
    };
    for (QPDFObjectHandle page : pdf.qpdf.getAllPages())
    {
        QPDFPageObjectHelper(page).forEachImage(true,
                                                [&](QPDFObjectHandle& image, QPDFObjectHandle&, const std::string&)
                                                {
                                                    count(image);
                                                    for (const char* mask : {"/Mask", "/SMask"})
                                                    {
                                                        if (QPDFObjectHandle stream = image.getDict().getKey(mask);
                                                            stream.isStream())
                                                        {
                                                            count(stream);
                                                        }
                                                    }
                                                });
    }
    return filters;
}

// Whether qpdf can read the whole file and write it again without a warning
bool passes_check(const fs::path& path)
{
    Pdf        pdf(path);
    QPDFWriter writer(pdf.qpdf);
    writer.setOutputMemory();
    writer.write();
    return !pdf.qpdf.anyWarnings();
}

std::vector<fs::path> files_in(const fs::path& folder)
{
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::directory_iterator(folder))
    {
        files.push_back(entry.path());
    }
    std::ranges::sort(files);
    return files;
}

std::string read_file(const fs::path& path)
{
    std::ifstream file(path, std::ios::binary);
    return {std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
}

// The width and height in a PNG file's header
std::pair<int, int> png_size(const fs::path& path)
{
    const std::string data = read_file(path);
    REQUIRE(data.size() > 24);
    const auto number = [&](std::size_t at)
    {
        return (static_cast<unsigned char>(data[at]) << 24) | (static_cast<unsigned char>(data[at + 1]) << 16) |
               (static_cast<unsigned char>(data[at + 2]) << 8) | static_cast<unsigned char>(data[at + 3]);
    };
    return {number(16), number(20)};
}

int count_of(const std::string& text, const std::string& part)
{
    int count = 0;
    for (std::size_t at = text.find(part); at != std::string::npos; at = text.find(part, at + part.size()))
    {
        ++count;
    }
    return count;
}

} // namespace

TEST_CASE("info tells the version and page count of each corpus file", "[corpus][info]")
{
    const std::string apollo = run({L"info", w(ApolloPressKit)});
    CHECK(apollo.find("Version:    1.6") != std::string::npos);
    CHECK(apollo.find("Pages:      254") != std::string::npos);
    CHECK(apollo.find("Encrypted:  no") != std::string::npos);
    CHECK(apollo.find("Renderable: 254 pages") != std::string::npos);

    CHECK(run({L"info", w(Spinoff1999)}).find("Pages:      93") != std::string::npos);
    CHECK(run({L"info", w(Spinoff1993)}).find("Pages:      146") != std::string::npos);
}

TEST_CASE("pages writes the given pages in the given order", "[corpus][pages]")
{
    const TempPath output("pages.pdf");
    run({L"pages", w(ApolloPressKit), L"3,1-2,10-12", w(output.path())});

    CHECK(fingerprints(output.path()) == pick(fingerprints(ApolloPressKit), {3, 1, 2, 10, 11, 12}));
    CHECK(passes_check(output.path()));
}

TEST_CASE("pages counts backwards and from the last page", "[corpus][pages]")
{
    const TempPath output("backwards.pdf");
    run({L"pages", w(Spinoff1993), L"5-1,z", w(output.path())});

    CHECK(fingerprints(output.path()) == pick(fingerprints(Spinoff1993), {5, 4, 3, 2, 1, 146}));
}

TEST_CASE("delete leaves out the given pages", "[corpus][delete]")
{
    const TempPath output("deleted.pdf");
    run({L"delete", w(ApolloPressKit), L"2-4,z", w(output.path())});

    const std::vector<std::size_t> source = fingerprints(ApolloPressKit);
    const std::vector<std::size_t> result = fingerprints(output.path());
    REQUIRE(result.size() == 250);
    CHECK(result.front() == source[0]);
    CHECK(result[1] == source[4]);
    CHECK(result.back() == source[252]);
}

TEST_CASE("rotate turns the given pages and only those", "[corpus][rotate]")
{
    const TempPath output("rotated.pdf");
    run({L"rotate", w(Spinoff1999), L"90", w(output.path()), L"1,3"});

    Pdf                           source(Spinoff1999);
    Pdf                           result(output.path());
    std::vector<QPDFObjectHandle> before = source.qpdf.getAllPages();
    std::vector<QPDFObjectHandle> after  = result.qpdf.getAllPages();
    REQUIRE(after.size() == before.size());
    const auto rotation = [](QPDFObjectHandle page)
    {
        QPDFObjectHandle rotate = QPDFPageObjectHelper(page).getAttribute("/Rotate", false);
        return rotate.isInteger() ? rotate.getIntValueAsInt() : 0;
    };
    for (std::size_t i = 0; i < after.size(); ++i)
    {
        const int turned = i == 0 || i == 2 ? 90 : 0;
        CHECK(rotation(after[i]) == (rotation(before[i]) + turned) % 360);
    }
}

TEST_CASE("merge writes all pages and keeps the bookmarks", "[corpus][merge]")
{
    const TempPath    output("merged.pdf");
    const std::string printed = run({L"merge", w(output.path()), w(Spinoff1999), w(Spinoff1993), w(Spinoff1999)});
    CHECK(printed.find("Wrote 332 pages") != std::string::npos);

    std::vector<std::size_t>       expected = fingerprints(Spinoff1999);
    const std::vector<std::size_t> scans    = fingerprints(Spinoff1993);
    expected.insert(expected.end(), scans.begin(), scans.end());
    const std::vector<std::size_t> again = fingerprints(Spinoff1999);
    expected.insert(expected.end(), again.begin(), again.end());
    CHECK(fingerprints(output.path()) == expected);

    // A file that comes twice brings its bookmarks once, leading to where its pages went first
    const std::vector<std::pair<std::string, int>> original = top_bookmarks(Spinoff1999);
    REQUIRE(original.size() == 9);
    CHECK(top_bookmarks(output.path()) == original);
    CHECK(links(output.path()).second == 0);
    CHECK(passes_check(output.path()));
}

TEST_CASE("Links to pages that are left out are removed", "[corpus][links]")
{
    const auto [count, broken] = links(Spinoff1999);
    REQUIRE(count > 0);
    REQUIRE(broken == 0);

    const TempPath output("contents.pdf");
    run({L"pages", w(Spinoff1999), L"1-6", w(output.path())});
    CHECK(links(output.path()).second == 0);
}

TEST_CASE("split writes every few pages into a file of its own", "[corpus][split]")
{
    const TempPath folder("every");
    run({L"split", w(ApolloPressKit), w(folder.path()), L"--every", L"100"});

    const std::vector<fs::path> parts = files_in(folder.path());
    REQUIRE(parts.size() == 3);
    CHECK(parts[0].filename() == "apollo-11-press-kit_part1.pdf");
    CHECK(page_count(parts[0]) == 100);
    CHECK(page_count(parts[1]) == 100);
    CHECK(page_count(parts[2]) == 54);
    CHECK(fingerprints(parts[2]).front() == fingerprints(ApolloPressKit)[200]);
}

TEST_CASE("split writes page ranges into files", "[corpus][split]")
{
    const TempPath folder("ranges");
    run({L"split", w(Spinoff1993), w(folder.path()), L"--ranges", L"1-3,4-"});

    const std::vector<fs::path> parts = files_in(folder.path());
    REQUIRE(parts.size() == 2);
    CHECK(page_count(parts[0]) == 3);
    CHECK(page_count(parts[1]) == 143);
}

TEST_CASE("split starts a file at each top-level bookmark, named after it", "[corpus][split]")
{
    const TempPath folder("bookmarks");
    run({L"split", w(Spinoff1999), w(folder.path()), L"--at-bookmarks"});

    const std::vector<fs::path> parts = files_in(folder.path());
    REQUIRE(parts.size() == 9);
    CHECK(parts.front().filename() == "1 Cover.pdf");
    CHECK(parts.back().filename() == fs::path(u8"9 NASA’s Commercial Technology Network.pdf"));

    const std::vector<std::pair<std::string, int>> bookmarks = top_bookmarks(Spinoff1999);
    const std::vector<std::size_t>                 source    = fingerprints(Spinoff1999);
    std::size_t                                    total     = 0;
    for (std::size_t i = 0; i < parts.size(); ++i)
    {
        const std::vector<std::size_t> part = fingerprints(parts[i]);
        REQUIRE_FALSE(part.empty());
        CHECK(part.front() == source[static_cast<std::size_t>(bookmarks[i].second - 1)]);
        total += part.size();
        CHECK(passes_check(parts[i]));
    }
    CHECK(total == 93);
}

TEST_CASE("interleave puts fronts and backs in order", "[corpus][interleave]")
{
    const std::vector<std::size_t> source = fingerprints(ApolloPressKit);

    SECTION("from one file, the backs last page first")
    {
        const TempPath scan("scan.pdf");
        const TempPath output("interleaved.pdf");
        run({L"pages", w(ApolloPressKit), L"1-6", w(scan.path())});
        run({L"interleave", w(scan.path()), w(output.path())});
        CHECK(fingerprints(output.path()) == pick(source, {1, 6, 2, 5, 3, 4}));
    }
    SECTION("from two files, the backs in order")
    {
        const TempPath fronts("fronts.pdf");
        const TempPath backs("backs.pdf");
        const TempPath output("interleaved.pdf");
        run({L"pages", w(ApolloPressKit), L"1-3", w(fronts.path())});
        run({L"pages", w(ApolloPressKit), L"4-6", w(backs.path())});
        run({L"interleave", w(fronts.path()), w(backs.path()), w(output.path()), L"--backs-in-order"});
        CHECK(fingerprints(output.path()) == pick(source, {1, 4, 2, 5, 3, 6}));
    }
}

TEST_CASE("straighten levels the skewed pages of the scans", "[corpus][straighten]")
{
    SECTION("the press kit")
    {
        const TempPath    output("straight.pdf");
        const std::string printed = run({L"straighten", w(ApolloPressKit), w(output.path())});
        CHECK(printed.find("Straightened 19 and trimmed the edges of 0 of 254 pages") != std::string::npos);
        CHECK(page_count(output.path()) == 254);
        CHECK(passes_check(output.path()));
    }
    SECTION("the color scans")
    {
        const TempPath    output("straight.pdf");
        const std::string printed = run({L"straighten", w(Spinoff1993), w(output.path())});
        CHECK(printed.find("Straightened 45 and trimmed the edges of 1 of 146 pages") != std::string::npos);
        CHECK(passes_check(output.path()));
    }
    SECTION("nothing encoded again")
    {
        const TempPath output("straight.pdf");
        run({L"straighten", w(ApolloPressKit), w(output.path()), L"--pages", L"1-20"});
        CHECK(image_filters(output.path()) == image_filters(ApolloPressKit));
    }
}

TEST_CASE("remove-blank leaves out the empty pages of a scan", "[corpus][blank]")
{
    const TempPath output("no-blank.pdf");
    CHECK(run({L"remove-blank", w(Spinoff1993), w(output.path())}).find("Removed 2 blank pages (5, 7)") !=
          std::string::npos);
    std::vector<std::size_t> expected = fingerprints(Spinoff1993);
    expected.erase(expected.begin() + 6);
    expected.erase(expected.begin() + 4);
    CHECK(fingerprints(output.path()) == expected);

    const TempPath untouched("untouched.pdf");
    CHECK(run({L"remove-blank", w(ApolloPressKit), w(untouched.path())}).find("No blank pages") != std::string::npos);
    CHECK(page_count(untouched.path()) == 254);
}

TEST_CASE("to-images renders pages at the resolution", "[corpus][to-images]")
{
    const TempPath folder("rendered");
    CHECK(run({L"to-images", w(Spinoff1999), w(folder.path()), L"--dpi", L"72", L"--pages", L"1-3"}).find("Wrote 3 images") !=
          std::string::npos);

    const std::vector<fs::path> images = files_in(folder.path());
    REQUIRE(images.size() == 3);
    CHECK(images.front().filename() == "spinoff-1999_01.png");

    // At 72 DPI a pixel is a point. The first page shows the right half of a spread: the crop box
    // is what's rendered.
    Pdf              pdf(Spinoff1999);
    QPDFObjectHandle box       = QPDFPageObjectHelper(pdf.qpdf.getAllPages().front()).getCropBox();
    const auto [width, height] = png_size(images.front());
    CHECK(std::abs(width - box.getArrayItem(2).getNumericValue() + box.getArrayItem(0).getNumericValue()) <= 1);
    CHECK(std::abs(height - box.getArrayItem(3).getNumericValue() + box.getArrayItem(1).getNumericValue()) <= 1);
}

TEST_CASE("from-images puts JPEGs into pages as they are", "[corpus][from-images]")
{
    const TempPath folder("jpegs");
    run({L"to-images", w(Spinoff1993), w(folder.path()), L"--dpi", L"50", L"--format", L"jpg", L"--pages", L"1-4"});
    const std::vector<fs::path> jpegs = files_in(folder.path());
    REQUIRE(jpegs.size() == 4);

    const TempPath            output("from-images.pdf");
    std::vector<std::wstring> arguments{L"from-images", w(output.path())};
    for (const fs::path& jpeg : jpegs)
    {
        arguments.push_back(w(jpeg));
    }
    CHECK(run(arguments).find("Wrote 4 pages") != std::string::npos);

    Pdf                                 pdf(output.path());
    const std::vector<QPDFObjectHandle> pages = pdf.qpdf.getAllPages();
    REQUIRE(pages.size() == 4);
    for (std::size_t i = 0; i < pages.size(); ++i)
    {
        std::map<std::string, QPDFObjectHandle> images = QPDFPageObjectHelper(pages[i]).getImages();
        REQUIRE(images.size() == 1);
        CHECK(stream_data(images.begin()->second) == read_file(jpegs[i]));
    }
}

TEST_CASE("extract-images writes JPEGs as they are stored", "[corpus][extract-images]")
{
    const TempPath folder("extracted");
    CHECK(run({L"extract-images", w(Spinoff1993), w(folder.path()), L"--pages", L"10-14"}).find("Extracted 5 images") !=
          std::string::npos);

    Pdf                                 pdf(Spinoff1993);
    std::vector<std::string>            stored;
    const std::vector<QPDFObjectHandle> pages = pdf.qpdf.getAllPages();
    for (std::size_t i = 9; i < 14; ++i)
    {
        for (auto& [name, image] : QPDFPageObjectHelper(pages[i]).getImages())
        {
            stored.push_back(stream_data(image));
        }
    }
    std::vector<std::string> written;
    for (const fs::path& file : files_in(folder.path()))
    {
        written.push_back(read_file(file));
    }
    std::ranges::sort(stored);
    std::ranges::sort(written);
    CHECK(written == stored);
}

TEST_CASE("images lists each image with its encoding", "[corpus][images]")
{
    const std::string listed = run({L"images", w(ApolloPressKit)});
    CHECK(count_of(listed, "CCITTFax") == 238);
    CHECK(count_of(listed, "Flate") == 16);
    CHECK(count_of(listed, " 300 ") >= 254);
}

TEST_CASE("compress shrinks the images of each kind of scan", "[corpus][compress]")
{
    SECTION("gray text scans as black and white JBIG2")
    {
        const TempPath part("part.pdf");
        const TempPath output("bw.pdf");
        run({L"pages", w(Spinoff1993), L"140,143-145", w(part.path())});
        run({L"compress", w(part.path()), w(output.path()), L"--bw"});

        CHECK(fs::file_size(output.path()) < fs::file_size(part.path()));
        CHECK(image_filters(output.path()) == std::map<std::string, int>{{"/JBIG2Decode", 4}});
        CHECK(passes_check(output.path()));
    }
    SECTION("scans that are black and white already stay as they are")
    {
        const TempPath part("part.pdf");
        const TempPath output("bw.pdf");
        run({L"pages", w(ApolloPressKit), L"2-8", w(part.path())});
        CHECK(run({L"compress", w(part.path()), w(output.path()), L"--bw"}).find("Nothing to compress") !=
              std::string::npos);
        CHECK_FALSE(fs::exists(output.path()));
    }
    SECTION("color scans as mixed raster content")
    {
        const TempPath part("part.pdf");
        const TempPath output("mrc.pdf");
        run({L"pages", w(Spinoff1993), L"11-16", w(part.path())});
        run({L"compress", w(part.path()), w(output.path()), L"--mrc"});

        CHECK(fs::file_size(output.path()) < fs::file_size(part.path()));
        CHECK(image_filters(output.path()).contains("/JBIG2Decode"));
        CHECK(passes_check(output.path()));
    }
    SECTION("grayscale photos stored through a palette, scaled down as JPEG")
    {
        // Pages 9, 11 and 13 of the press kit are halftone photos, 8 bit indexes into a gray palette
        const TempPath part("part.pdf");
        const TempPath output("photos.pdf");
        run({L"pages", w(ApolloPressKit), L"9,11,13", w(part.path())});
        const std::string printed = run({L"compress", w(part.path()), w(output.path())});
        CHECK(printed.find("Shrank 3 of 3 images") != std::string::npos);

        CHECK(fs::file_size(output.path()) < fs::file_size(part.path()) / 2);
        CHECK(image_filters(output.path()) == std::map<std::string, int>{{"/DCTDecode", 3}});
        CHECK(passes_check(output.path()));
    }
    SECTION("photos scaled down and stored as JPEG")
    {
        const TempPath output("smaller.pdf");
        run({L"compress", w(Spinoff1999), w(output.path()), L"--dpi", L"72", L"--quality", L"60"});

        CHECK(fs::file_size(output.path()) < fs::file_size(Spinoff1999));
        CHECK(top_bookmarks(output.path()) == top_bookmarks(Spinoff1999));
        CHECK(passes_check(output.path()));
    }
    SECTION("JPEGs that need no scaling stay as they are")
    {
        const TempPath output("kept.pdf");
        const std::string printed = run({L"compress", w(Spinoff1993), w(output.path()), L"--dpi", L"150", L"--keep-jpegs"});
        CHECK(printed.find("Nothing to compress") != std::string::npos);
        CHECK_FALSE(fs::exists(output.path()));
    }
}

TEST_CASE("Fast web view and leaving out metadata change how a file is written", "[corpus][writing]")
{
    {
        Pdf source(Spinoff1999);
        REQUIRE(source.qpdf.getTrailer().getKey("/Info").hasKey("/Title"));
    }

    const TempPath output("web.pdf");
    run({L"pages", w(Spinoff1999), L"1-10", w(output.path()), L"--web", L"--no-metadata"});

    Pdf pdf(output.path());
    CHECK(pdf.qpdf.isLinearized());
    QPDFObjectHandle info = pdf.qpdf.getTrailer().getKey("/Info");
    CHECK((info.isNull() || !info.hasKey("/Title")));
    CHECK_FALSE(pdf.qpdf.getRoot().hasKey("/Metadata"));

    const TempPath plain("plain.pdf");
    run({L"pages", w(Spinoff1999), L"1-10", w(plain.path())});
    CHECK_FALSE(Pdf(plain.path()).qpdf.isLinearized());
}

TEST_CASE("Wrong commands and files fail with an exit code", "[corpus][errors]")
{
    const Result unknown = run_pdfkram({L"frobnicate"});
    CHECK(unknown.exit_code == 2);
    CHECK(unknown.output.find("Unknown command") != std::string::npos);

    const Result usage = run_pdfkram({L"pages", w(ApolloPressKit)});
    CHECK(usage.exit_code == 2);

    const TempPath output("missing.pdf");
    const Result   missing = run_pdfkram({L"pages", L"does-not-exist.pdf", L"1", w(output.path())});
    CHECK(missing.exit_code == 1);
    CHECK(missing.output.find("Error:") != std::string::npos);
}
