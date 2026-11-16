// TiledMap.hpp
//
// P08: Tiled JSON tile/object layers imported into engine data. External TSX
// tilesets and compressed tile data are intentionally unsupported.
#pragma once

#include "Engine/Assets/AssetManager.hpp"
#include "Engine/Render2D/Tilemap.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::Render2D {

struct TiledObject {
    std::string name;
    std::string type;
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;
};

struct TiledLayer {
    std::string name;
    std::string type;
    int width = 0;
    int height = 0;
    std::vector<int> data;
    std::vector<TiledObject> objects;
    bool IsTileLayer() const noexcept { return type == "tilelayer"; }
    bool IsObjectLayer() const noexcept { return type == "objectgroup"; }
};

struct TiledMap {
    int width = 0;
    int height = 0;
    int tileWidth = 0;
    int tileHeight = 0;
    std::string tilesetImage;
    int tilesetColumns = 0;
    int tilesetRows = 0;
    int firstGid = 1;
    std::vector<TiledLayer> layers;

    bool BuildTilemap(std::size_t layerIndex, Tilemap &out) const;
};

class TiledLoader {
  public:
    static bool Load(Assets::AssetManager &assets, std::string_view mapPath, TiledMap &out,
                     std::string &error);
};

} // namespace Engine::Render2D
