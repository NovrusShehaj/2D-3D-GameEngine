#pragma once
#include "Engine/Assets/JsonAsset.hpp"
#include "Engine/Render3D/Model.hpp"
#include <filesystem>
#include <memory>
#include <string>
#include <vector>
namespace Engine::Assets::Detail {
enum class AssetKind { Text, Json, Texture, Audio, Model };
struct DecodedAsset {
    AssetKind kind = AssetKind::Text;
    std::string text, error;
    std::vector<unsigned char> bytes;
    std::unique_ptr<JsonAsset> json;
    std::unique_ptr<Render3D::ModelData> model;
    int width = 0, height = 0, channels = 0;
    std::size_t cpuBytes = 0, gpuBytes = 0;
};
DecodedAsset DecodeAsset(const std::filesystem::path &root, AssetKind kind,
                         const std::string &relative, std::size_t maxBytes);
} // namespace Engine::Assets::Detail
