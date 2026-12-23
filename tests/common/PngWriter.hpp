// PngWriter.hpp
//
// P19 test helper: writes an RGBA8 PNG with uncompressed (stored) deflate
// blocks so tests can produce real image files for the PNG-only asset path
// without a third-party encoder. Rows are top-down, as PNG requires.
#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace TestPng {

inline std::uint32_t Crc32(const unsigned char *data, std::size_t size,
                           std::uint32_t crc = 0xFFFFFFFFu) {
    static const std::array<std::uint32_t, 256> table = [] {
        std::array<std::uint32_t, 256> values{};
        for (std::uint32_t n = 0; n < 256; ++n) {
            std::uint32_t c = n;
            for (int k = 0; k < 8; ++k) {
                c = (c & 1u) != 0 ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            }
            values[n] = c;
        }
        return values;
    }();
    for (std::size_t i = 0; i < size; ++i) {
        crc = table[(crc ^ data[i]) & 0xFFu] ^ (crc >> 8);
    }
    return crc;
}

inline void PutU32(std::vector<unsigned char> &out, std::uint32_t value) {
    out.push_back(static_cast<unsigned char>(value >> 24));
    out.push_back(static_cast<unsigned char>(value >> 16));
    out.push_back(static_cast<unsigned char>(value >> 8));
    out.push_back(static_cast<unsigned char>(value));
}

inline void Chunk(std::vector<unsigned char> &out, const char *type,
                  const std::vector<unsigned char> &data) {
    PutU32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<unsigned char> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    PutU32(out, Crc32(body.data(), body.size()) ^ 0xFFFFFFFFu);
}

inline std::vector<unsigned char> Encode(int width, int height,
                                         const std::vector<unsigned char> &rgba) {
    std::vector<unsigned char> raw;
    const std::size_t stride = static_cast<std::size_t>(width) * 4u;
    for (int y = 0; y < height; ++y) {
        raw.push_back(0); // filter: none
        const auto *row = rgba.data() + static_cast<std::size_t>(y) * stride;
        raw.insert(raw.end(), row, row + stride);
    }
    std::vector<unsigned char> zlib = {0x78, 0x01};
    std::size_t offset = 0;
    do {
        const std::size_t block = std::min<std::size_t>(65535u, raw.size() - offset);
        const bool last = offset + block == raw.size();
        zlib.push_back(last ? 1 : 0);
        zlib.push_back(static_cast<unsigned char>(block & 0xFFu));
        zlib.push_back(static_cast<unsigned char>(block >> 8));
        zlib.push_back(static_cast<unsigned char>(~block & 0xFFu));
        zlib.push_back(static_cast<unsigned char>((~block >> 8) & 0xFFu));
        zlib.insert(zlib.end(), raw.begin() + static_cast<std::ptrdiff_t>(offset),
                    raw.begin() + static_cast<std::ptrdiff_t>(offset + block));
        offset += block;
    } while (offset < raw.size());
    std::uint32_t a = 1;
    std::uint32_t b = 0;
    for (unsigned char byte : raw) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    PutU32(zlib, (b << 16) | a);

    std::vector<unsigned char> png = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    std::vector<unsigned char> header;
    PutU32(header, static_cast<std::uint32_t>(width));
    PutU32(header, static_cast<std::uint32_t>(height));
    header.insert(header.end(), {8, 6, 0, 0, 0}); // 8-bit RGBA
    Chunk(png, "IHDR", header);
    Chunk(png, "IDAT", zlib);
    Chunk(png, "IEND", {});
    return png;
}

inline bool Write(const std::filesystem::path &path, int width, int height,
                  const std::vector<unsigned char> &rgba) {
    const std::vector<unsigned char> png = Encode(width, height, rgba);
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    output.write(reinterpret_cast<const char *>(png.data()),
                 static_cast<std::streamsize>(png.size()));
    return static_cast<bool>(output);
}

inline std::vector<unsigned char> Solid(int width, int height, unsigned char r, unsigned char g,
                                        unsigned char b) {
    std::vector<unsigned char> rgba;
    for (int i = 0; i < width * height; ++i) {
        rgba.insert(rgba.end(), {r, g, b, 255});
    }
    return rgba;
}

} // namespace TestPng
