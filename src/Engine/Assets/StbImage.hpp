// StbImage.hpp (internal)
// P07: memory-only PNG/JPEG decode boundary.
#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace Engine::Assets::Detail {

bool DecodeImage(const unsigned char *data, std::size_t size, int &width, int &height,
                 int &channels, std::vector<unsigned char> &rgba, std::string &error,
                 std::size_t maxBytes = 64u * 1024u * 1024u);

} // namespace Engine::Assets::Detail
