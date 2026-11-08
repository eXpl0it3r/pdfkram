#include "core/Pdfium.hpp"

#include "core/Utf8.hpp"

#include <cstdio> // _fseeki64 and _wfopen_s are Microsoft's, which import std leaves out
import std;

namespace pdfkram
{

namespace
{

std::string load_error_message()
{
    switch (FPDF_GetLastError())
    {
        case FPDF_ERR_FILE: return "the file can't be read";
        case FPDF_ERR_FORMAT: return "not a PDF or damaged";
        case FPDF_ERR_PASSWORD: return "it needs a password";
        case FPDF_ERR_SECURITY: return "unsupported security scheme";
        default: return "unknown error";
    }
}

} // namespace

PdfiumLibrary::PdfiumLibrary()
{
    FPDF_LIBRARY_CONFIG config{};
    config.version = 2;
    FPDF_InitLibraryWithConfig(&config);
}

PdfiumLibrary::~PdfiumLibrary()
{
    FPDF_DestroyLibrary();
}

struct PdfiumDocument::File
{
    std::FILE*      handle = nullptr;
    FPDF_FILEACCESS access{};

    ~File()
    {
        if (handle)
            std::fclose(handle);
    }

    static int read_block(void* param, unsigned long position, unsigned char* buffer, unsigned long size)
    {
        auto* file = static_cast<File*>(param);
        if (_fseeki64(file->handle, static_cast<long long>(position), SEEK_SET) != 0)
            return 0;
        return std::fread(buffer, 1, size, file->handle) == size ? 1 : 0;
    }
};

PdfiumDocument::PdfiumDocument(const std::filesystem::path& path, const char* password) : m_file(std::make_unique<File>())
{
    if (_wfopen_s(&m_file->handle, path.c_str(), L"rb") != 0 || !m_file->handle)
        throw std::runtime_error(std::format("Can't open {}", to_utf8(path)));

    _fseeki64(m_file->handle, 0, SEEK_END);
    const long long size = _ftelli64(m_file->handle);
    // PDFium's file access takes an unsigned long, which is 32 bits on Windows
    if (size < 0 || size > 0xFFFF'FFFFLL)
        throw std::runtime_error(std::format("{} is larger than 4 GB", to_utf8(path)));

    m_file->access.m_FileLen  = static_cast<unsigned long>(size);
    m_file->access.m_GetBlock = &File::read_block;
    m_file->access.m_Param    = m_file.get();

    m_document = FPDF_LoadCustomDocument(&m_file->access, password);
    if (!m_document)
        throw std::runtime_error(std::format("Can't load {}: {}", to_utf8(path), load_error_message()));
}

PdfiumDocument::~PdfiumDocument()
{
    if (m_document)
        FPDF_CloseDocument(m_document);
}

PdfiumDocument::PdfiumDocument(PdfiumDocument&& other) noexcept
    : m_file(std::move(other.m_file)), m_document(std::exchange(other.m_document, nullptr))
{
}

PdfiumDocument& PdfiumDocument::operator=(PdfiumDocument&& other) noexcept
{
    if (this != &other)
    {
        if (m_document)
            FPDF_CloseDocument(m_document);
        m_file     = std::move(other.m_file);
        m_document = std::exchange(other.m_document, nullptr);
    }
    return *this;
}

int PdfiumDocument::page_count() const
{
    return FPDF_GetPageCount(m_document);
}

} // namespace pdfkram
