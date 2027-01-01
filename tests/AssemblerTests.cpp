#include <qpdf/QPDFAcroFormDocumentHelper.hh>
#include <qpdf/QPDFEFStreamObjectHelper.hh>
#include <qpdf/QPDFEmbeddedFileDocumentHelper.hh>
#include <qpdf/QPDFFileSpecObjectHelper.hh>
#include <qpdf/QPDFOutlineDocumentHelper.hh>
#include <qpdf/QPDFPageLabelDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include "TestPdf.hpp"

#include "core/Assembler.hpp"
#include "core/Document.hpp"

import std;

using pdfkram::assemble;
using pdfkram::Document;
using pdfkram::PageRef;
using pdfkram::test::page_widths;
using pdfkram::test::TempPath;
using pdfkram::test::TestPdf;

namespace
{

// The bookmarks of a file, depth first, as the title indented two spaces a level and the number of
// the page it leads to, 0 for none
std::vector<std::string> bookmarks(const std::filesystem::path& path)
{
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(path).c_str());
    std::vector<QPDFObjectHandle> pages = pdf.getAllPages();
    std::vector<std::string>      found;
    const auto walk = [&](this const auto& self, std::vector<QPDFOutlineObjectHelper> items, int depth) -> void
    {
        for (QPDFOutlineObjectHelper& item : items)
        {
            const auto page = std::ranges::find_if(pages,
                                                   [&](QPDFObjectHandle each)
                                                   { return each.getObjGen() == item.getDestPage().getObjGen(); });
            found.push_back(std::format("{}{} {}",
                                        std::string(static_cast<std::size_t>(depth) * 2, ' '),
                                        item.getTitle(),
                                        page == pages.end() ? 0 : page - pages.begin() + 1));
            self(item.getKids(), depth + 1);
        }
    };
    QPDFOutlineDocumentHelper outlines(pdf);
    walk(outlines.getTopLevelOutlines(), 0);
    return found;
}

// qpdf writes the whole file again without a warning
bool passes_check(const std::filesystem::path& path)
{
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(path).c_str());
    QPDFWriter writer(pdf);
    writer.setOutputMemory();
    writer.write();
    return !pdf.anyWarnings();
}

} // namespace

TEST_CASE("Merging keeps every page in order", "[assembler]")
{
    const TestPdf  first(2);
    const TestPdf  second(3);
    const TempPath output("merged.pdf");

    Document document;
    document.add_file(first.path());
    document.add_file(second.path());
    assemble(document, output.path());

    CHECK(page_widths(output.path()) == std::vector{100, 101, 100, 101, 102});
    CHECK(passes_check(output.path()));
}

TEST_CASE("Reordering, duplicating and rotating pages", "[assembler]")
{
    const TestPdf  file(3);
    const TempPath output("reordered.pdf");

    Document document;
    document.add_file(file.path());
    document.pages() = {{.index = 2}, {.index = 0, .rotation = 90}, {.index = 2, .rotation = 180}};
    assemble(document, output.path());

    CHECK(page_widths(output.path()) == std::vector{102, 100, 102});

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const std::vector<QPDFObjectHandle> pages = pdf.getAllPages();
    CHECK(pages[0].getKey("/Rotate").isNull());
    CHECK(pages[1].getKey("/Rotate").getIntValue() == 90);
    CHECK(pages[2].getKey("/Rotate").getIntValue() == 180);
    // The duplicate is a page of its own, not the same object twice
    CHECK(pages[0].getObjGen() != pages[2].getObjGen());
}

TEST_CASE("Overwriting a source", "[assembler]")
{
    const TestPdf file(3);

    Document document;
    document.add_file(file.path());
    document.remove_pages({0});
    assemble(document, file.path());

    CHECK(page_widths(file.path()) == std::vector{101, 102});
}

TEST_CASE("Links survive while their target does", "[assembler]")
{
    const TestPdf  file(3, {.link_first_to_last = true});
    const TempPath output("links.pdf");

    Document document;
    document.add_file(file.path());

    const auto link_count = [&]
    {
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
        QPDFObjectHandle annotations = pdf.getAllPages().front().getKey("/Annots");
        return annotations.isArray() ? annotations.getArrayNItems() : 0;
    };

    SECTION("Target kept")
    {
        document.pages() = {{.index = 0}, {.index = 2}};
        assemble(document, output.path());
        CHECK(link_count() == 1);
    }
    SECTION("Target left out")
    {
        document.pages() = {{.index = 0}, {.index = 1}};
        assemble(document, output.path());
        CHECK(link_count() == 0);
        // The removed link doesn't drag the left out page along
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
        int page_objects = 0;
        for (QPDFObjectHandle object : pdf.getAllObjects())
        {
            page_objects += object.isPageObject() ? 1 : 0;
        }
        CHECK(page_objects == 2);
    }
}

TEST_CASE("A bookmark that opens a web page comes along", "[assembler][bookmarks]")
{
    const TestPdf  plain(2, {.bookmarks = true});
    const TempPath source("website.pdf");
    const TempPath output("website_out.pdf");
    {
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(plain.path()).c_str());
        QPDFObjectHandle outlines = pdf.getRoot().getKey("/Outlines");
        QPDFObjectHandle last     = outlines.getKey("/Last");
        QPDFObjectHandle website  = pdf.makeIndirectObject(
            QPDFObjectHandle::parse("<< /Title (Website) /A << /S /URI /URI (https://example.com) >> >>"));
        website.replaceKey("/Parent", outlines);
        website.replaceKey("/Prev", last);
        last.replaceKey("/Next", website);
        outlines.replaceKey("/Last", website);
        outlines.replaceKey("/Count", QPDFObjectHandle::newInteger(outlines.getKey("/Count").getIntValue() + 1));
        const std::string name = pdfkram::to_utf8(source.path());
        QPDFWriter        writer(pdf, name.c_str());
        writer.write();
    }

    Document document;
    document.add_file(source.path());
    document.pages() = {{.index = 0}};
    assemble(document, output.path());

    CHECK(bookmarks(output.path()) == std::vector<std::string>{"Page 1 1", "Website 0"});
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const QPDFObjectHandle action = pdf.getRoot().getKey("/Outlines").getKey("/Last").getKey("/A");
    CHECK(action.getKey("/URI").getStringValue() == "https://example.com");
    CHECK(passes_check(output.path()));
}

TEST_CASE("A page used twice gets annotations of its own", "[assembler]")
{
    const TestPdf  file(3, {.link_first_to_last = true});
    const TempPath output("twice.pdf");

    Document document;
    document.add_file(file.path());
    document.pages() = {{.index = 0}, {.index = 2}, {.index = 0}};
    assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const std::vector<QPDFObjectHandle> pages  = pdf.getAllPages();
    const QPDFObjectHandle              first  = pages[0].getKey("/Annots");
    const QPDFObjectHandle              second = pages[2].getKey("/Annots");
    REQUIRE(first.isArray());
    REQUIRE(second.isArray());
    REQUIRE(first.getArrayNItems() == 1);
    REQUIRE(second.getArrayNItems() == 1);
    CHECK(first.getArrayItem(0).getObjGen() != second.getArrayItem(0).getObjGen());
    // Both still lead to the last page
    CHECK(second.getArrayItem(0).getKey("/Dest").getArrayItem(0).getObjGen() == pages[1].getObjGen());
    CHECK(passes_check(output.path()));
}

TEST_CASE("Links to named destinations survive while their target does", "[assembler]")
{
    const TestPdf  file(3, {.named_links = true});
    const TempPath output("named.pdf");

    Document document;
    document.add_file(file.path());

    QPDF pdf;
    SECTION("Target kept")
    {
        document.pages() = {{.index = 0}, {.index = 2}};
        assemble(document, output.path());
        pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
        // The names don't come along, so both lead straight to the page
        const std::vector<QPDFObjectHandle> pages = pdf.getAllPages();
        QPDFObjectHandle                    links = pages.front().getKey("/Annots");
        REQUIRE(links.isArray());
        REQUIRE(links.getArrayNItems() == 2);
        CHECK(links.getArrayItem(0).getKey("/Dest").getArrayItem(0).getObjGen() == pages[1].getObjGen());
        CHECK(links.getArrayItem(1).getKey("/A").getKey("/D").getArrayItem(0).getObjGen() == pages[1].getObjGen());
        CHECK(passes_check(output.path()));
    }
    SECTION("Target left out")
    {
        document.pages() = {{.index = 0}, {.index = 1}};
        assemble(document, output.path());
        pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
        const QPDFObjectHandle links = pdf.getAllPages().front().getKey("/Annots");
        CHECK((links.isArray() ? links.getArrayNItems() : 0) == 0);
    }
}

TEST_CASE("Form fields come along when merging", "[assembler]")
{
    const TestPdf  first(1, {.form_field = true}, "first.pdf");
    const TestPdf  second(1, {.form_field = true}, "second.pdf");
    const TempPath output("forms.pdf");

    Document document;
    document.add_file(first.path());
    document.add_file(second.path());
    assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFAcroFormDocumentHelper             forms(pdf);
    std::vector<QPDFFormFieldObjectHelper> fields = forms.getFormFields();
    REQUIRE(fields.size() == 2);
    // Both files call their field "name", so one of them gets renamed
    CHECK(fields[0].getFullyQualifiedName() != fields[1].getFullyQualifiedName());
}

TEST_CASE("Bookmarks follow their pages", "[assembler][bookmarks]")
{
    const TestPdf  file(3, {.bookmarks = true});
    const TempPath output("bookmarks.pdf");
    Document       document;
    document.add_file(file.path());

    SECTION("All pages")
    {
        assemble(document, output.path());
        CHECK(bookmarks(output.path()) == std::vector<std::string>{"Page 1 1", "Page 2 2", "  Detail 3", "Page 3 3"});
        // Closed as it was, and still leading to where on the page it did
        QPDF pdf;
        pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
        QPDFObjectHandle second = pdf.getRoot().getKey("/Outlines").getKey("/First").getKey("/Next");
        CHECK(second.getKey("/Count").getIntValue() == -1);
        CHECK(second.getKey("/First").getKey("/Dest").unparse().ends_with("/XYZ 10 150 0 ]"));
        CHECK(pdf.getRoot().getKey("/Outlines").getKey("/Count").getIntValue() == 3);
        CHECK(passes_check(output.path()));
    }
    SECTION("A page left out takes its bookmark along, the ones below it move up")
    {
        document.pages() = {{.index = 2}, {.index = 0}};
        assemble(document, output.path());
        CHECK(bookmarks(output.path()) == std::vector<std::string>{"Page 1 2", "Detail 1", "Page 3 1"});
    }
    SECTION("Merged files keep theirs one after the other")
    {
        const TestPdf second(2, {.bookmarks = true}, "second.pdf");
        document.add_file(second.path());
        assemble(document, output.path());
        CHECK(bookmarks(output.path()) ==
              std::vector<std::string>{"Page 1 1", "Page 2 2", "  Detail 3", "Page 3 3", "Page 1 4", "Page 2 5", "  Detail 5"});
    }
}

TEST_CASE("Splitting at the top-level bookmarks", "[assembler][bookmarks]")
{
    const TestPdf file(4, {.bookmarks = true});
    Document      document;
    document.add_file(file.path());

    const std::vector<pdfkram::Bookmark> all = pdfkram::top_bookmarks(document.sources(), document.pages());
    REQUIRE(all.size() == 4);
    CHECK(all[1].title == "Page 2");
    CHECK(all[1].position == 1);

    // Without the first page and in another order, they come in page order
    document.pages()                           = {{.index = 3}, {.index = 1}, {.index = 2}};
    const std::vector<pdfkram::Bookmark> some  = pdfkram::top_bookmarks(document.sources(), document.pages());
    const std::vector<pdfkram::PagePart> parts = pdfkram::parts_at_bookmarks(some, 3, "test");
    REQUIRE(parts.size() == 3);
    CHECK(parts[0].title == "Page 4");
    CHECK(parts[0].pages == std::vector<std::size_t>{0});
    CHECK(parts[1].title == "Page 2");
    CHECK(parts[1].pages == std::vector<std::size_t>{1});
    CHECK(parts[2].pages == std::vector<std::size_t>{2});

    const std::vector<pdfkram::Bookmark> late{{.title = "Late", .position = 2}};
    const std::vector<pdfkram::PagePart> split = pdfkram::parts_at_bookmarks(late, 4, "test");
    REQUIRE(split.size() == 2);
    CHECK(split[0].title == "test");
    CHECK(split[0].pages == std::vector<std::size_t>{0, 1});
    CHECK(split[1].pages == std::vector<std::size_t>{2, 3});
}

TEST_CASE("A bookmark grouping all others", "[assembler][bookmarks]")
{
    const TestPdf  file(3, {.bookmarks = true, .grouped_bookmarks = true});
    const TempPath output("grouped.pdf");
    Document       document;
    document.add_file(file.path());

    // It stays, though it leads nowhere
    document.pages() = {{.index = 0}, {.index = 2}};
    assemble(document, output.path());
    CHECK(bookmarks(output.path()) == std::vector<std::string>{"Document 0", "  Page 1 1", "  Detail 2", "  Page 3 2"});

    // Splitting goes by the ones below it
    const std::vector<pdfkram::Bookmark> top = pdfkram::top_bookmarks(document.sources(), document.pages());
    REQUIRE(top.size() == 2);
    CHECK(top[0].title == "Page 1");
    CHECK(top[1].title == "Page 3");
}

TEST_CASE("Bookmark titles as file names", "[bookmarks]")
{
    CHECK(pdfkram::file_name_part("Chapter 1: A/B?") == "Chapter 1  A B");
    CHECK(pdfkram::file_name_part(" Notes... ") == "Notes");
    CHECK(pdfkram::file_name_part("") == "_");
    CHECK(pdfkram::file_name_part(std::string(100, 'x')).size() == 80);
    // Cut between characters, not inside one
    CHECK(pdfkram::file_name_part(std::string(100, 'x') + "\xc3\xa4").size() == 80);
    CHECK(pdfkram::file_name_part(std::string(79, 'x') + "\xc3\xa4\xc3\xa4") == std::string(79, 'x') + "\xc3\xa4");
}

TEST_CASE("Document information comes along unless it's left out", "[assembler]")
{
    const TestPdf  file(2, {.metadata = true});
    const TempPath output("metadata.pdf");
    Document       document;
    document.add_file(file.path());

    const bool remove = GENERATE(false, true);
    assemble(document, output.path(), nullptr, {.remove_metadata = remove});

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    CHECK(pdf.getTrailer().getKey("/Info").isDictionary() == !remove);
    CHECK(pdf.getRoot().getKey("/Metadata").isStream() == !remove);
    CHECK(pdf.getAllPages().front().hasKey("/PieceInfo") == !remove);
    if (!remove)
    {
        CHECK(pdf.getTrailer().getKey("/Info").getKey("/Title").getUTF8Value() == "Test");
    }
}

TEST_CASE("Fast web view writes a linearized file", "[assembler]")
{
    const TestPdf  file(3);
    const TempPath output("web.pdf");
    Document       document;
    document.add_file(file.path());
    const bool linearize = GENERATE(false, true);
    assemble(document, output.path(), nullptr, {.linearize = linearize});

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    CHECK(pdf.isLinearized() == linearize);
    CHECK(passes_check(output.path()));
}

TEST_CASE("Blank pages", "[assembler]")
{
    const TestPdf  file(1);
    const TempPath output("blank.pdf");
    Document       document;
    document.add_file(file.path());
    const std::size_t blank = document.blank_source(300.0, 400.0);
    CHECK(document.blank_source(300.0, 400.0) == blank);
    document.pages().push_back({.source = blank, .rotation = 90});
    document.pages().insert(document.pages().begin(), {.source = blank});
    assemble(document, output.path());

    CHECK(page_widths(output.path()) == std::vector{300, 100, 300});
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    CHECK(pdf.getAllPages().back().getKey("/Rotate").getIntValue() == 90);
    CHECK(passes_check(output.path()));
}

namespace
{

template <typename Change>
void write_changed(const TestPdf& file, const TempPath& output, Change change)
{
    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(file.path()).c_str());
    change(pdf);
    const std::string name = pdfkram::to_utf8(output.path());
    QPDFWriter        writer(pdf, name.c_str());
    writer.write();
}

void attach(QPDF& pdf, const std::string& name)
{
    QPDFEmbeddedFileDocumentHelper(pdf)
        .replaceEmbeddedFile(name,
                             QPDFFileSpecObjectHelper::
                                 createFileSpec(pdf,
                                                name,
                                                QPDFEFStreamObjectHelper::createEFStream(pdf, std::string("<invoice/>"))));
}

} // namespace

TEST_CASE("Attachments, page labels and the output intent come along", "[assembler]")
{
    const TestPdf  plain_first(3);
    const TestPdf  plain_second(1);
    const TempPath first("labeled.pdf");
    const TempPath second("attached.pdf");
    const TempPath output("labels_out.pdf");
    write_changed(plain_first,
                  first,
                  [](QPDF& pdf)
                  {
                      attach(pdf, "invoice.xml");
                      // i, ii, 1
                      pdf.getRoot().replaceKey("/PageLabels",
                                               QPDFObjectHandle::parse("<< /Nums [0 << /S /r >> 2 << /S /D >>] >>"));
                      pdf.getRoot().replaceKey("/OutputIntents",
                                               QPDFObjectHandle::parse("[<< /Type /OutputIntent /S /GTS_PDFA1 >>]"));
                  });
    write_changed(plain_second, second, [](QPDF& pdf) { attach(pdf, "invoice.xml"); });

    Document document;
    document.add_file(first.path());
    document.add_file(second.path());
    document.pages() = {{.source = 0, .index = 2},
                        {.source = 0, .index = 0},
                        {.source = 1, .index = 0},
                        {.source = 0, .index = 1}};
    assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    QPDFPageLabelDocumentHelper labels(pdf);
    const auto                  label = [&](long long page)
    {
        const QPDFObjectHandle found = labels.getLabelForPage(page);
        return std::pair{found.getKey("/S").getName(), found.getKey("/St").getIntValue()};
    };
    CHECK(label(0) == std::pair<std::string, long long>{"/D", 1});
    CHECK(label(1) == std::pair<std::string, long long>{"/r", 1});
    // The page from the file without labels counts on from where it is
    CHECK(label(2) == std::pair<std::string, long long>{"/D", 3});
    CHECK(label(3) == std::pair<std::string, long long>{"/r", 2});

    std::vector<std::string> names;
    for (const auto& [name, file] : QPDFEmbeddedFileDocumentHelper(pdf).getEmbeddedFiles())
    {
        names.push_back(name);
    }
    CHECK(names == std::vector<std::string>{"invoice.xml", "invoice.xml (2)"});
    CHECK(pdf.getRoot().getKey("/OutputIntents").getArrayNItems() == 1);
    CHECK(passes_check(output.path()));
}

TEST_CASE("Layers keep whether they show", "[assembler]")
{
    const TestPdf  plain_first(1);
    const TestPdf  plain_second(1);
    const TempPath first("layers1.pdf");
    const TempPath second("layers2.pdf");
    const TempPath output("layers_out.pdf");
    const auto     layer = [](QPDF& pdf, const char* name)
    { return pdf.makeIndirectObject(QPDFObjectHandle::parse(std::format("<< /Type /OCG /Name ({}) >>", name))); };
    write_changed(plain_first,
                  first,
                  [&](QPDF& pdf)
                  {
                      QPDFObjectHandle shown      = layer(pdf, "Shown");
                      QPDFObjectHandle hidden     = layer(pdf, "Hidden");
                      QPDFObjectHandle properties = QPDFObjectHandle::parse("<< /D << >> >>");
                      properties.replaceKey("/OCGs", QPDFObjectHandle::newArray({shown, hidden}));
                      properties.getKey("/D").replaceKey("/OFF", QPDFObjectHandle::newArray({hidden}));
                      properties.getKey("/D").replaceKey("/Order", QPDFObjectHandle::newArray({shown, hidden}));
                      pdf.getRoot().replaceKey("/OCProperties", properties);
                  });
    // /BaseState /OFF without an /ON list hides every layer
    write_changed(plain_second,
                  second,
                  [&](QPDF& pdf)
                  {
                      QPDFObjectHandle properties = QPDFObjectHandle::parse("<< /D << /BaseState /OFF >> >>");
                      properties.replaceKey("/OCGs", QPDFObjectHandle::newArray({layer(pdf, "Draft")}));
                      pdf.getRoot().replaceKey("/OCProperties", properties);
                  });

    Document document;
    document.add_file(first.path());
    document.add_file(second.path());
    assemble(document, output.path());

    QPDF pdf;
    pdf.processFile(pdfkram::to_utf8(output.path()).c_str());
    const QPDFObjectHandle properties = pdf.getRoot().getKey("/OCProperties");
    const auto             names      = [](QPDFObjectHandle array)
    {
        std::vector<std::string> found;
        for (QPDFObjectHandle group : array.getArrayAsVector())
        {
            found.push_back(group.getKey("/Name").getUTF8Value());
        }
        return found;
    };
    CHECK(names(properties.getKey("/OCGs")) == std::vector<std::string>{"Shown", "Hidden", "Draft"});
    CHECK(names(properties.getKey("/D").getKey("/OFF")) == std::vector<std::string>{"Hidden", "Draft"});
    CHECK(names(properties.getKey("/D").getKey("/Order")) == std::vector<std::string>{"Shown", "Hidden", "Draft"});
    CHECK(passes_check(output.path()));
}
