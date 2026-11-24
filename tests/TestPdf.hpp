#pragma once

#include <qpdf/QPDF.hh>
#include <qpdf/QPDFPageDocumentHelper.hh>
#include <qpdf/QPDFWriter.hh>

#include "core/Utf8.hpp"

import std;

namespace pdfkram::test
{

/// A path in the temp folder that's removed again with the object
class TempPath
{
public:
    explicit TempPath(const std::string& name)
    {
        static std::atomic<int> counter{0};
        m_path = std::filesystem::temp_directory_path() / std::format("pdfkram_test_{}_{}", ++counter, name);
    }

    ~TempPath()
    {
        std::error_code error;
        std::filesystem::remove_all(m_path, error);
    }

    TempPath(const TempPath&)            = delete;
    TempPath& operator=(const TempPath&) = delete;

    [[nodiscard]] const std::filesystem::path& path() const
    {
        return m_path;
    }

private:
    std::filesystem::path m_path;
};

struct TestPdfOptions
{
    bool link_first_to_last = false; ///< A link on the first page that jumps to the last page
    /// Two more links on the first page to the last page, by name: one through the catalog's /Dests,
    /// one a GoTo action through the /Names tree
    bool named_links = false;
    bool form_field  = false; ///< A text field on the first page
    /// A bookmark for each page, "Page 1" and so on, and below "Page 2" one more, "Detail", that
    /// leads to the last page
    bool bookmarks = false;
    /// The bookmarks below one more, "Document", that leads nowhere
    bool grouped_bookmarks = false;
    /// A title in the document information, XMP metadata, and data of another app on the first page
    bool metadata = false;
};

/// A PDF of `page_count` empty pages, the n-th page `100 + n` points wide so tests can tell the
/// pages apart
class TestPdf
{
public:
    explicit TestPdf(int page_count, TestPdfOptions options = {}, const std::string& name = "test.pdf") : m_file(name)
    {
        QPDF pdf;
        pdf.emptyPDF();
        QPDFPageDocumentHelper        pages(pdf);
        std::vector<QPDFObjectHandle> created;
        for (int i = 0; i < page_count; ++i)
        {
            QPDFObjectHandle page = pdf.makeIndirectObject(QPDFObjectHandle::parse(
                std::format("<< /Type /Page /MediaBox [0 0 {} 200] /Resources << >> >>", 100 + i)));
            page.replaceKey("/Contents", QPDFObjectHandle::newStream(&pdf, ""));
            pages.addPage(QPDFPageObjectHelper(page), false);
            created.push_back(pdf.getAllPages().back());
        }

        QPDFObjectHandle annotations = QPDFObjectHandle::newArray();
        if (options.link_first_to_last)
        {
            QPDFObjectHandle link = pdf.makeIndirectObject(
                QPDFObjectHandle::parse("<< /Type /Annot /Subtype /Link /Rect [0 0 50 50] >>"));
            QPDFObjectHandle destination = QPDFObjectHandle::newArray();
            destination.appendItem(created.back());
            destination.appendItem(QPDFObjectHandle::newName("/Fit"));
            link.replaceKey("/Dest", destination);
            annotations.appendItem(link);
        }
        if (options.named_links)
        {
            QPDFObjectHandle destination = QPDFObjectHandle::newArray({created.back(), QPDFObjectHandle::newName("/Fit")});
            QPDFObjectHandle dests = QPDFObjectHandle::newDictionary();
            dests.replaceKey("/Last", destination);
            pdf.getRoot().replaceKey("/Dests", pdf.makeIndirectObject(dests));
            QPDFObjectHandle tree = QPDFObjectHandle::newDictionary();
            tree.replaceKey("/Names", QPDFObjectHandle::newArray({QPDFObjectHandle::newString("last"), destination}));
            QPDFObjectHandle names = QPDFObjectHandle::newDictionary();
            names.replaceKey("/Dests", pdf.makeIndirectObject(tree));
            pdf.getRoot().replaceKey("/Names", names);

            annotations.appendItem(pdf.makeIndirectObject(
                QPDFObjectHandle::parse("<< /Type /Annot /Subtype /Link /Rect [0 50 50 100] /Dest /Last >>")));
            annotations.appendItem(pdf.makeIndirectObject(QPDFObjectHandle::parse(
                "<< /Type /Annot /Subtype /Link /Rect [0 100 50 150] /A << /S /GoTo /D (last) >> >>")));
        }
        if (options.form_field)
        {
            QPDFObjectHandle field = pdf.makeIndirectObject(QPDFObjectHandle::parse(
                "<< /Type /Annot /Subtype /Widget /FT /Tx /T (name) /V (value) /Rect [10 10 90 30] >>"));
            field.replaceKey("/P", created.front());
            annotations.appendItem(field);
            QPDFObjectHandle form = QPDFObjectHandle::parse("<< /DA (/Helv 0 Tf 0 g) >>");
            form.replaceKey("/Fields", QPDFObjectHandle::newArray({field}));
            pdf.getRoot().replaceKey("/AcroForm", pdf.makeIndirectObject(form));
        }
        if (annotations.getArrayNItems() > 0)
        {
            created.front().replaceKey("/Annots", annotations);
        }

        if (options.bookmarks && page_count > 0)
        {
            QPDFObjectHandle outlines = pdf.makeIndirectObject(QPDFObjectHandle::parse("<< /Type /Outlines >>"));
            std::vector<QPDFObjectHandle> items;
            for (int i = 0; i < page_count; ++i)
            {
                QPDFObjectHandle item = pdf.makeIndirectObject(QPDFObjectHandle::newDictionary());
                item.replaceKey("/Title", QPDFObjectHandle::newUnicodeString(std::format("Page {}", i + 1)));
                item.replaceKey("/Parent", outlines);
                item.replaceKey("/Dest",
                                QPDFObjectHandle::newArray(
                                    {created[static_cast<std::size_t>(i)], QPDFObjectHandle::newName("/Fit")}));
                if (i > 0)
                {
                    item.replaceKey("/Prev", items.back());
                    items.back().replaceKey("/Next", item);
                }
                items.push_back(item);
            }
            if (page_count > 1)
            {
                QPDFObjectHandle detail = pdf.makeIndirectObject(QPDFObjectHandle::newDictionary());
                detail.replaceKey("/Title", QPDFObjectHandle::newUnicodeString("Detail"));
                detail.replaceKey("/Parent", items[1]);
                detail.replaceKey("/Dest", QPDFObjectHandle::parse("[0 /XYZ 10 150 0]"));
                detail.getKey("/Dest").setArrayItem(0, created.back());
                items[1].replaceKey("/First", detail);
                items[1].replaceKey("/Last", detail);
                items[1].replaceKey("/Count", QPDFObjectHandle::newInteger(-1));
            }
            if (options.grouped_bookmarks)
            {
                QPDFObjectHandle group = pdf.makeIndirectObject(QPDFObjectHandle::newDictionary());
                group.replaceKey("/Title", QPDFObjectHandle::newUnicodeString("Document"));
                group.replaceKey("/Parent", outlines);
                group.replaceKey("/First", items.front());
                group.replaceKey("/Last", items.back());
                group.replaceKey("/Count", QPDFObjectHandle::newInteger(page_count));
                for (QPDFObjectHandle item : items)
                {
                    item.replaceKey("/Parent", group);
                }
                items = {group};
            }
            outlines.replaceKey("/First", items.front());
            outlines.replaceKey("/Last", items.back());
            outlines.replaceKey("/Count", QPDFObjectHandle::newInteger(page_count + (options.grouped_bookmarks ? 1 : 0)));
            pdf.getRoot().replaceKey("/Outlines", outlines);
        }
        if (options.metadata && page_count > 0)
        {
            pdf.getTrailer().replaceKey("/Info",
                                        pdf.makeIndirectObject(
                                            QPDFObjectHandle::parse("<< /Title (Test) /Author (Someone) >>")));
            QPDFObjectHandle xmp = QPDFObjectHandle::newStream(&pdf, "<x:xmpmeta xmlns:x='adobe:ns:meta/'/>");
            xmp.getDict().replaceKey("/Type", QPDFObjectHandle::newName("/Metadata"));
            xmp.getDict().replaceKey("/Subtype", QPDFObjectHandle::newName("/XML"));
            pdf.getRoot().replaceKey("/Metadata", xmp);
            created.front().replaceKey("/PieceInfo", QPDFObjectHandle::parse("<< /SomeApp << /Private (data) >> >>"));
        }

        QPDFWriter writer(pdf, to_utf8(path()).c_str());
        writer.write();
    }

    [[nodiscard]] const std::filesystem::path& path() const
    {
        return m_file.path();
    }

private:
    TempPath m_file;
};

/// The widths of the pages of a PDF, which tell the TestPdf pages apart
[[nodiscard]] inline std::vector<int> page_widths(const std::filesystem::path& path)
{
    QPDF pdf;
    pdf.processFile(to_utf8(path).c_str());
    std::vector<int> widths;
    for (QPDFObjectHandle page : pdf.getAllPages())
    {
        widths.push_back(page.getKey("/MediaBox").getArrayItem(2).getIntValueAsInt());
    }
    return widths;
}

} // namespace pdfkram::test
