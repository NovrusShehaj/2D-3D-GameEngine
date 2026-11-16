// TiledLoader.cpp
// P08: import embedded-tileset Tiled JSON maps with array tile data.
#include "Engine/Render2D/TiledMap.hpp"

#include "Engine/Assets/JsonAsset.hpp"
#include "Engine/Core/Log.hpp"

#include <filesystem>
#include <string>
#include <utility>

namespace Engine::Render2D {

bool TiledMap::BuildTilemap(std::size_t layerIndex, Tilemap &out) const {
    if (layerIndex >= layers.size() || !layers[layerIndex].IsTileLayer()) {
        return false;
    }
    const TiledLayer &layer = layers[layerIndex];
    if (layer.width <= 0 || layer.height <= 0 || tileWidth <= 0 || tileHeight <= 0 ||
        tilesetColumns <= 0 || tilesetRows <= 0 ||
        layer.data.size() !=
            static_cast<std::size_t>(layer.width) * static_cast<std::size_t>(layer.height)) {
        return false;
    }
    out.width = layer.width;
    out.height = layer.height;
    out.tileWidth = tileWidth;
    out.tileHeight = tileHeight;
    out.tilesetColumns = tilesetColumns;
    out.tilesetRows = tilesetRows;
    out.firstTileId = firstGid;
    out.tiles = layer.data;
    return out.IsValid();
}

bool TiledLoader::Load(Assets::AssetManager &assets, std::string_view mapPath, TiledMap &out,
                       std::string &error) {
    out = {};
    error.clear();
    auto handle = assets.Load<Assets::JsonAsset>(mapPath);
    auto *json = assets.Get(handle);
    if (json == nullptr) {
        error = "could not load map JSON";
        assets.Release(handle);
        return false;
    }
    if (json->IsPlaceholder() || !json->IsValid()) {
        error = json->GetError().empty() ? "invalid map JSON" : json->GetError();
        assets.Release(handle);
        return false;
    }
    if (json->GetString("orientation") != "orthogonal") {
        error = "only orthogonal Tiled maps are supported";
        assets.Release(handle);
        return false;
    }

    TiledMap map;
    map.width = static_cast<int>(json->GetNumber("width"));
    map.height = static_cast<int>(json->GetNumber("height"));
    map.tileWidth = static_cast<int>(json->GetNumber("tilewidth"));
    map.tileHeight = static_cast<int>(json->GetNumber("tileheight"));
    if (map.width <= 0 || map.height <= 0 || map.tileWidth <= 0 || map.tileHeight <= 0) {
        error = "Tiled map has invalid dimensions";
        assets.Release(handle);
        return false;
    }

    if (json->GetArraySize("tilesets") == 0) {
        error = "Tiled map has no tileset";
        assets.Release(handle);
        return false;
    }
    if (!json->GetString("tilesets.0.source").empty()) {
        error = "external Tiled tilesets are unsupported; embed the tileset image";
        assets.Release(handle);
        return false;
    }
    map.tilesetImage = json->GetString("tilesets.0.image");
    map.tilesetColumns = static_cast<int>(json->GetNumber("tilesets.0.columns"));
    const int tileCount = static_cast<int>(json->GetNumber("tilesets.0.tilecount"));
    map.firstGid = static_cast<int>(json->GetNumber("tilesets.0.firstgid", 1));
    if (map.tilesetImage.empty() || map.tilesetColumns <= 0 || tileCount <= 0) {
        error = "Tiled tileset metadata is incomplete";
        assets.Release(handle);
        return false;
    }
    map.tilesetRows = (tileCount + map.tilesetColumns - 1) / map.tilesetColumns;
    map.tilesetImage =
        (std::filesystem::path(std::string(mapPath)).parent_path() / map.tilesetImage)
            .generic_string();

    const std::size_t layerCount = json->GetArraySize("layers");
    if (layerCount == 0) {
        error = "Tiled map has no layers";
        assets.Release(handle);
        return false;
    }
    map.layers.reserve(layerCount);
    for (std::size_t layerIndex = 0; layerIndex < layerCount; ++layerIndex) {
        const std::string base = "layers." + std::to_string(layerIndex);
        TiledLayer layer;
        layer.name = json->GetString(base + ".name");
        layer.type = json->GetString(base + ".type");
        layer.width = static_cast<int>(json->GetNumber(base + ".width"));
        layer.height = static_cast<int>(json->GetNumber(base + ".height"));
        if (layer.IsTileLayer()) {
            const std::size_t dataSize = json->GetArraySize(base + ".data");
            if (dataSize == 0) {
                error = "Tiled tile layer has no array data (compressed data is unsupported)";
                assets.Release(handle);
                return false;
            }
            layer.data.resize(dataSize);
            for (std::size_t i = 0; i < dataSize; ++i) {
                layer.data[i] =
                    static_cast<int>(json->GetNumber(base + ".data." + std::to_string(i)));
            }
        } else if (layer.IsObjectLayer()) {
            const std::size_t objectCount = json->GetArraySize(base + ".objects");
            layer.objects.resize(objectCount);
            for (std::size_t i = 0; i < objectCount; ++i) {
                const std::string objectBase = base + ".objects." + std::to_string(i);
                TiledObject &object = layer.objects[i];
                object.name = json->GetString(objectBase + ".name");
                object.type = json->GetString(objectBase + ".type");
                object.x = static_cast<float>(json->GetNumber(objectBase + ".x"));
                object.y = static_cast<float>(json->GetNumber(objectBase + ".y"));
                object.width = static_cast<float>(json->GetNumber(objectBase + ".width"));
                object.height = static_cast<float>(json->GetNumber(objectBase + ".height"));
            }
        }
        map.layers.push_back(std::move(layer));
    }

    if (map.layers.empty()) {
        error = "Tiled map has no usable layers";
        assets.Release(handle);
        return false;
    }
    out = std::move(map);
    assets.Release(handle);
    return true;
}

} // namespace Engine::Render2D
