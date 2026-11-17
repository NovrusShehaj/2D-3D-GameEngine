// StbImageImpl.cpp
// P07: vendored stb_image is compiled only in this private translation unit.
// Files are read by AssetManager; stb never opens a path or uses stdio.
#define STBI_NO_STDIO
#define STBI_NO_HDR
#define STBI_NO_LINEAR
#define STBI_NO_GIF
#define STBI_NO_PIC
#define STBI_NO_PNM
#define STBI_ONLY_PNG
#define STBI_ONLY_JPEG
#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

#include "StbImage.hpp"

#include <algorithm>
#include <climits>
#include <cstddef>
#include <exception>
#include <string>
#include <vector>

namespace Engine::Assets::Detail {
namespace {
constexpr std::size_t kMaxDecodedBytes = 64u * 1024u * 1024u;
constexpr int kMaxDimension = 16384;
} // namespace

bool DecodeImage(const unsigned char *data, std::size_t size, int &width, int &height,
                 int &channels, std::vector<unsigned char> &rgba, std::string &error,
                 std::size_t maxBytes) {
    width = 0;
    height = 0;
    channels = 0;
    rgba.clear();
    error.clear();

    if (data == nullptr || size == 0) {
        error = "empty image data";
        return false;
    }
    if (size > static_cast<std::size_t>(INT_MAX)) {
        error = "image data is too large";
        return false;
    }

    int sourceChannels = 0;
    int probedWidth = 0;
    int probedHeight = 0;
    if (stbi_info_from_memory(data, static_cast<int>(size), &probedWidth, &probedHeight,
                              &sourceChannels) == 0) {
        const char *reason = stbi_failure_reason();
        error = reason != nullptr ? reason : "image header decode failed";
        return false;
    }
    if (probedWidth <= 0 || probedHeight <= 0 || probedWidth > kMaxDimension ||
        probedHeight > kMaxDimension ||
        static_cast<std::size_t>(probedWidth) * static_cast<std::size_t>(probedHeight) * 4u >
            std::min(maxBytes, kMaxDecodedBytes)) {
        error = "image dimensions exceed the decoder limit";
        return false;
    }

    stbi_set_flip_vertically_on_load_thread(1);
    stbi_uc *pixels =
        stbi_load_from_memory(data, static_cast<int>(size), &width, &height, &sourceChannels, 4);
    if (pixels == nullptr) {
        const char *reason = stbi_failure_reason();
        error = reason != nullptr ? reason : "image decode failed";
        width = 0;
        height = 0;
        return false;
    }

    try {
        const std::size_t bytes =
            static_cast<std::size_t>(width) * static_cast<std::size_t>(height) * 4u;
        rgba.assign(pixels, pixels + bytes);
    } catch (const std::exception &exception) {
        stbi_image_free(pixels);
        error = exception.what();
        return false;
    }

    stbi_image_free(pixels);
    channels = 4;
    return width > 0 && height > 0;
}

} // namespace Engine::Assets::Detail
