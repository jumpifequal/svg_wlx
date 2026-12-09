#include "pch.h"
#include "svg_source.h"

#include "../third_party/zlib/zlib.h"

#include <memory>
#include <new>

namespace {

constexpr DWORD MAX_COMPRESSED_SIZE = 64 * 1024 * 1024;
constexpr DWORD MAX_EXPANDED_SIZE = 32 * 1024 * 1024;

std::vector<BYTE> decompress_svgz(std::vector<BYTE>& compressed, DWORD limit)
{
    z_stream stream{};
    if (inflateInit2(&stream, MAX_WBITS + 16) != Z_OK)
        return {};
    const std::unique_ptr<z_stream, decltype(&inflateEnd)> cleanup(&stream, inflateEnd);
    stream.next_in = compressed.data();
    stream.avail_in = static_cast<uInt>(compressed.size());

    std::vector<BYTE> expanded;
    BYTE chunk[32 * 1024];
    for (;;)
    {
        stream.next_out = chunk;
        stream.avail_out = sizeof(chunk);
        const auto status = inflate(&stream, Z_NO_FLUSH);
        if (status != Z_OK && status != Z_STREAM_END)
            return {};

        const auto produced = sizeof(chunk) - stream.avail_out;
        if (produced > limit - expanded.size())
            return {};
        expanded.insert(expanded.end(), chunk, chunk + produced);

        if (status == Z_STREAM_END)
        {
            if (!stream.avail_in)
                return expanded;
            // Each concatenated gzip member has its own checksum and deflate stream.
            if (inflateReset(&stream) != Z_OK)
                return {};
        }
    }
}

} // namespace

std::vector<BYTE> read_svg_source(PCWSTR path, DWORD size_limit)
{
    auto file = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ, nullptr,
        OPEN_EXISTING, FILE_FLAG_SEQUENTIAL_SCAN, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return {};
    const std::unique_ptr<void, decltype(&CloseHandle)> close_file(file, CloseHandle);

    LARGE_INTEGER size;
    BYTE header[2];
    DWORD read;
    if (!GetFileSizeEx(file, &size) || size.QuadPart < 2
        || !ReadFile(file, header, sizeof(header), &read, nullptr) || read != sizeof(header))
    {
        return {};
    }

    const bool gzip = header[0] == 0x1f && header[1] == 0x8b;
    const auto input_limit = gzip ? MAX_COMPRESSED_SIZE : size_limit;
    std::vector<BYTE> bytes;
    if (size.QuadPart > input_limit || static_cast<ULONGLONG>(size.QuadPart) > bytes.max_size()
        || !SetFilePointerEx(file, LARGE_INTEGER{}, nullptr, FILE_BEGIN))
    {
        return {};
    }

    try
    {
        bytes.resize(static_cast<size_t>(size.QuadPart));
        if (!ReadFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &read, nullptr))
            return {};
        // A short read can occur if the file changed. Never parse unfilled bytes.
        bytes.resize(read);
        if (gzip)
            return decompress_svgz(bytes, size_limit < MAX_EXPANDED_SIZE ? size_limit : MAX_EXPANDED_SIZE);
        return bytes;
    }
    catch (const std::bad_alloc&)
    {
        return {};
    }
}
