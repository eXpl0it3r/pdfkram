#include "Notices.hpp"

#define NOMINMAX
#include <Windows.h>
#include <zlib.h>

import std;

namespace pdfkram
{

namespace
{

std::span<const unsigned char> resource_bytes()
{
    HRSRC resource = FindResourceW(nullptr, MAKEINTRESOURCEW(1), MAKEINTRESOURCEW(10)); // RT_RCDATA
    if (!resource)
    {
        return {};
    }
    HGLOBAL data = LoadResource(nullptr, resource);
    if (!data)
    {
        return {};
    }
    return {static_cast<const unsigned char*>(LockResource(data)), SizeofResource(nullptr, resource)};
}

} // namespace

std::string third_party_notices()
{
    const std::span<const unsigned char> packed = resource_bytes();
    if (packed.empty())
    {
        return {};
    }

    z_stream stream{};
    // Adding 16 makes zlib expect a gzip header
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK)
    {
        return {};
    }
    stream.next_in  = const_cast<Bytef*>(packed.data());
    stream.avail_in = static_cast<uInt>(packed.size());

    std::string text;
    int         result = Z_OK;
    while (result == Z_OK)
    {
        char chunk[64 * 1024];
        stream.next_out  = reinterpret_cast<Bytef*>(chunk);
        stream.avail_out = sizeof(chunk);
        result           = inflate(&stream, Z_NO_FLUSH);
        text.append(chunk, sizeof(chunk) - stream.avail_out);
    }
    inflateEnd(&stream);
    return result == Z_STREAM_END ? text : std::string{};
}

} // namespace pdfkram
