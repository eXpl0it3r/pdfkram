#include "core/Pdfium.hpp"

#include "core/Utf8.hpp"

import std;

namespace pdfkram
{

namespace
{

std::string load_error_message()
{
    switch (FPDF_GetLastError())
    {
        case FPDF_ERR_FILE:
            return "the file can't be read";
        case FPDF_ERR_FORMAT:
            return "not a PDF or damaged";
        case FPDF_ERR_PASSWORD:
            return "it needs a password";
        case FPDF_ERR_SECURITY:
            return "unsupported security scheme";
        default:
            return "unknown error";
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
    HANDLE          handle = INVALID_HANDLE_VALUE;
    FPDF_FILEACCESS access{};

    ~File()
    {
        if (handle != INVALID_HANDLE_VALUE)
        {
            CloseHandle(handle);
        }
    }

    static int read_block(void* param, unsigned long position, unsigned char* buffer, unsigned long size)
    {
        auto*      file = static_cast<File*>(param);
        OVERLAPPED at{};
        at.Offset  = position;
        DWORD read = 0;
        return ReadFile(file->handle, buffer, size, &read, &at) && read == size ? 1 : 0;
    }
};

PdfiumDocument::PdfiumDocument(const std::filesystem::path& path, const char* password) :
    m_file(std::make_unique<File>())
{
    // Shared all ways, so other programs can still save over the file while it's open here
    m_file->handle = CreateFileW(path.c_str(),
                                 GENERIC_READ,
                                 FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                 nullptr,
                                 OPEN_EXISTING,
                                 FILE_ATTRIBUTE_NORMAL,
                                 nullptr);
    if (m_file->handle == INVALID_HANDLE_VALUE)
    {
        throw std::runtime_error(std::format("Can't open {}", to_utf8(path)));
    }

    LARGE_INTEGER size{};
    // PDFium's file access takes an unsigned long, which is 32 bits on Windows
    if (!GetFileSizeEx(m_file->handle, &size) || size.QuadPart > 0xFFFF'FFFFLL)
    {
        throw std::runtime_error(std::format("{} is larger than 4 GB", to_utf8(path)));
    }

    m_file->access.m_FileLen  = static_cast<unsigned long>(size.QuadPart);
    m_file->access.m_GetBlock = &File::read_block;
    m_file->access.m_Param    = m_file.get();

    m_document = FPDF_LoadCustomDocument(&m_file->access, password);
    if (!m_document)
    {
        throw std::runtime_error(std::format("Can't load {}: {}", to_utf8(path), load_error_message()));
    }
}

PdfiumDocument::~PdfiumDocument()
{
    if (m_document)
    {
        FPDF_CloseDocument(m_document);
    }
}

PdfiumDocument::PdfiumDocument(PdfiumDocument&& other) noexcept :
    m_file(std::move(other.m_file)),
    m_document(std::exchange(other.m_document, nullptr))
{
}

PdfiumDocument& PdfiumDocument::operator=(PdfiumDocument&& other) noexcept
{
    if (this != &other)
    {
        if (m_document)
        {
            FPDF_CloseDocument(m_document);
        }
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
