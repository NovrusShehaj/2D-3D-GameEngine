// TiledLoader.cpp
// P08: import embedded-tileset Tiled JSON maps with array tile data.
#include "Engine/Render2D/TiledMap.hpp"

#include "Engine/Assets/CheckedValue.hpp"
#include "Engine/Assets/JsonAsset.hpp"
#include "Engine/Core/Log.hpp"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <string>
#include <system_error>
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

namespace {

// ENG-P0-005 (F08): documented bounds for one map.
constexpr int kMaxMapDimension = 16384;        // tiles per axis
constexpr std::size_t kMaxMapTiles = 1u << 22; // width * height per layer
constexpr int kMaxTileSize = 4096;             // pixels
constexpr int kMaxTilesetTiles = 1 << 20;      // tiles in the tileset
constexpr std::size_t kMaxLayers = 256;
constexpr std::size_t kMaxObjects = 65536; // per object layer
constexpr std::size_t kMaxText = 4096;     // names, types, image paths

// Tiled stores flip/rotation flags in the top four GID bits; the renderer and
// collision builder do not support them, so such tiles are rejected rather
// than misread as huge tile ids.
constexpr std::int64_t kMaxGid = 0x0FFFFFFF;

// Reads an optional number that must be zero when present (unsupported feature).
bool RequireZero(Assets::CheckedReader &read, const std::string &path, const char *feature) {
    float value = 0.0f;
    if (!read.OptionalFloat(path, value)) {
        return false;
    }
    return value == 0.0f || read.Fail(path, std::string("0 (") + feature + " is unsupported)");
}

bool DecodeMap(Assets::CheckedReader &read, std::string_view mapPath, TiledMap &map) {
    const Assets::JsonAsset &json = read.GetDocument();
    std::string orientation;
    if (!read.Object("") || !read.String("orientation", kMaxText, orientation)) {
        return false;
    }
    if (orientation != "orthogonal") {
        return read.Fail("orientation", "\"orthogonal\" (only orthogonal maps are supported)");
    }
    bool infinite = false;
    if (!read.OptionalBool("infinite", infinite)) {
        return false;
    }
    if (infinite) {
        return read.Fail("infinite", "false (infinite/chunked maps are unsupported)");
    }
    std::size_t mapTiles = 0;
    if (!read.Int("width", 1, kMaxMapDimension, map.width) ||
        !read.Int("height", 1, kMaxMapDimension, map.height) ||
        !read.Int("tilewidth", 1, kMaxTileSize, map.tileWidth) ||
        !read.Int("tileheight", 1, kMaxTileSize, map.tileHeight)) {
        return false;
    }
    if (!Assets::CheckedMultiply(static_cast<std::size_t>(map.width),
                                 static_cast<std::size_t>(map.height), kMaxMapTiles, mapTiles)) {
        return read.Fail("width", "width * height of at most " + std::to_string(kMaxMapTiles));
    }

    // Exactly one embedded tileset.
    std::size_t tilesets = 0;
    if (!read.Array("tilesets", kMaxLayers, tilesets)) {
        return false;
    }
    if (tilesets != 1) {
        return read.Fail("tilesets", "exactly one embedded tileset");
    }
    if (!read.Object("tilesets.0")) {
        return false;
    }
    if (json.Has("tilesets.0.source")) {
        return read.Fail("tilesets.0.source",
                         "an embedded tileset (external Tiled tilesets are unsupported)");
    }
    int tileCount = 0;
    if (!read.String("tilesets.0.image", kMaxText, map.tilesetImage) ||
        !read.Int("tilesets.0.columns", 1, kMaxTilesetTiles, map.tilesetColumns) ||
        !read.Int("tilesets.0.tilecount", 1, kMaxTilesetTiles, tileCount) ||
        !read.OptionalInt("tilesets.0.firstgid", 1, static_cast<int>(kMaxGid), map.firstGid) ||
        !RequireZero(read, "tilesets.0.margin", "tileset margin") ||
        !RequireZero(read, "tilesets.0.spacing", "tileset spacing")) {
        return false;
    }
    if (map.tilesetImage.empty()) {
        return read.Fail("tilesets.0.image", "a non-empty image path");
    }
    if (static_cast<std::int64_t>(map.firstGid) + tileCount - 1 > kMaxGid) {
        return read.Fail("tilesets.0.tilecount", "a GID range below the Tiled flag bits");
    }
    for (const char *key : {"tilewidth", "tileheight"}) {
        int size = 0;
        const std::string path = std::string("tilesets.0.") + key;
        if (!read.OptionalInt(path, 1, kMaxTileSize, size)) {
            return false;
        }
        const int expected = key[4] == 'w' ? map.tileWidth : map.tileHeight;
        if (size != 0 && size != expected) {
            return read.Fail(path, "the map's tile size (" + std::to_string(expected) + ")");
        }
    }
    map.tilesetRows = (tileCount + map.tilesetColumns - 1) / map.tilesetColumns;
    // P01-T01: the map path and the JSON image are UTF-8; join them as UTF-8 so the
    // result round-trips on Windows whatever the ANSI code page.
    try {
        map.tilesetImage = (std::filesystem::u8path(std::string(mapPath)).parent_path() /
                            std::filesystem::u8path(map.tilesetImage))
                               .generic_u8string();
    } catch (const std::system_error &) {
        return read.Fail("tilesets.0.image", "a UTF-8 path");
    }
    const std::int64_t lastGid = static_cast<std::int64_t>(map.firstGid) + tileCount - 1;

    std::size_t layerCount = 0;
    if (!read.Array("layers", kMaxLayers, layerCount)) {
        return false;
    }
    if (layerCount == 0) {
        return read.Fail("layers", "at least one layer");
    }
    map.layers.reserve(layerCount);
    for (std::size_t layerIndex = 0; layerIndex < layerCount; ++layerIndex) {
        const std::string base = "layers." + std::to_string(layerIndex);
        TiledLayer layer;
        if (!read.Object(base) || !read.String(base + ".type", kMaxText, layer.type) ||
            !read.OptionalString(base + ".name", kMaxText, layer.name)) {
            return false;
        }
        if (layer.IsTileLayer()) {
            if (json.Has(base + ".encoding") || json.Has(base + ".compression") ||
                json.Has(base + ".chunks")) {
                return read.Fail(base + ".data",
                                 "a plain JSON array (encoded or chunked data is unsupported)");
            }
            std::size_t dataSize = 0;
            if (!read.Int(base + ".width", 1, kMaxMapDimension, layer.width) ||
                !read.Int(base + ".height", 1, kMaxMapDimension, layer.height) ||
                !read.Array(base + ".data", kMaxMapTiles, dataSize)) {
                return false;
            }
            if (layer.width != map.width || layer.height != map.height) {
                return read.Fail(base + ".width", "the map's width and height");
            }
            if (dataSize != mapTiles) {
                return read.Fail(base + ".data",
                                 "exactly width * height (" + std::to_string(mapTiles) + ") tiles");
            }
            layer.data.resize(dataSize);
            for (std::size_t i = 0; i < dataSize; ++i) {
                const std::string path = base + ".data." + std::to_string(i);
                std::int64_t gid = 0;
                if (!read.Integer(path, 0, 0xFFFFFFFFll, gid)) {
                    return false;
                }
                if (gid > kMaxGid) {
                    return read.Fail(path, "a tile id without flip/rotation flags (unsupported)");
                }
                if (gid != 0 && (gid < map.firstGid || gid > lastGid)) {
                    return read.Fail(path, "0 or a tile id in [" + std::to_string(map.firstGid) +
                                               ", " + std::to_string(lastGid) + "]");
                }
                layer.data[i] = static_cast<int>(gid);
            }
        } else if (layer.IsObjectLayer()) {
            std::size_t objectCount = 0;
            if (!read.Array(base + ".objects", kMaxObjects, objectCount)) {
                return false;
            }
            layer.objects.resize(objectCount);
            for (std::size_t i = 0; i < objectCount; ++i) {
                const std::string objectBase = base + ".objects." + std::to_string(i);
                TiledObject &object = layer.objects[i];
                if (!read.Object(objectBase) ||
                    !read.OptionalString(objectBase + ".name", kMaxText, object.name) ||
                    !read.OptionalString(objectBase + ".type", kMaxText, object.type) ||
                    !read.Float(objectBase + ".x", object.x) ||
                    !read.Float(objectBase + ".y", object.y) ||
                    !read.OptionalFloat(objectBase + ".width", 0.0f, 1.0e7f, object.width) ||
                    !read.OptionalFloat(objectBase + ".height", 0.0f, 1.0e7f, object.height) ||
                    !RequireZero(read, objectBase + ".rotation", "object rotation")) {
                    return false;
                }
            }
        }
        map.layers.push_back(std::move(layer));
    }
    return true;
}

} // namespace

bool TiledLoader::Load(Assets::AssetManager &assets, std::string_view mapPath, TiledMap &out,
                       std::string &error) {
    // ENG-P0-005: decode into a local map; `out` changes only on success.
    error.clear();
    auto handle = assets.Load<Assets::JsonAsset>(mapPath);
    auto *json = assets.Get(handle);
    bool ok = false;
    TiledMap map;
    if (json == nullptr) {
        error = "could not load map JSON";
    } else if (json->IsPlaceholder() || !json->IsValid()) {
        error = json->GetError().empty() ? "invalid map JSON" : json->GetError();
    } else {
        try {
            Assets::CheckedReader read(*json, error);
            ok = DecodeMap(read, mapPath, map);
        } catch (const std::exception &exception) {
            error = std::string("map load failed: ") + exception.what();
        }
        if (!ok && !error.empty()) {
            error = std::string(mapPath) + ": " + error;
        }
    }
    assets.Release(handle);
    if (ok) {
        out = std::move(map);
    }
    return ok;
}

} // namespace Engine::Render2D
