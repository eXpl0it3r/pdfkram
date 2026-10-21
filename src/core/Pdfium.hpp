#pragma once

// fpdfview.h includes Windows.h, whose min and max macros break std::min and std::max
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <fpdfview.h>

#include <filesystem>
#include <memory>

namespace pdfkram
{

/// Keeps PDFium initialized while it exists. PDFium isn't thread-safe, so every PDFium call has to
/// come from the thread that owns this.
class PdfiumLibrary
{
public:
    PdfiumLibrary();
    ~PdfiumLibrary();

    PdfiumLibrary(const PdfiumLibrary&)            = delete;
    PdfiumLibrary& operator=(const PdfiumLibrary&) = delete;
};

/// A PDFium document read from a file through our own file access, so paths don't depend on the
/// encoding PDFium expects.
class PdfiumDocument
{
public:
    /// Throws std::runtime_error when the file can't be opened or isn't a PDF.
    explicit PdfiumDocument(const std::filesystem::path& path, const char* password = nullptr);
    ~PdfiumDocument();

    PdfiumDocument(PdfiumDocument&&) noexcept;
    PdfiumDocument& operator=(PdfiumDocument&&) noexcept;

    [[nodiscard]] FPDF_DOCUMENT get() const { return m_document; }
    [[nodiscard]] int page_count() const;

private:
    struct File;

    std::unique_ptr<File> m_file;
    FPDF_DOCUMENT         m_document = nullptr;
};

} // namespace pdfkram
