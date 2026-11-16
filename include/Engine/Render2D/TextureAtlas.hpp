// TextureAtlas.hpp
//
// P08: named source rectangles inside a shared texture (sprite atlases).
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Render/Texture2D.hpp"

#include <cstddef>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace Engine::Render2D {

struct AtlasRegion {
    const Render::Texture2D *texture = nullptr;
    Rect source;
};

class TextureAtlas {
  public:
    void Add(std::string name, const Render::Texture2D &texture, Rect source) {
        m_Regions.push_back({std::move(name), {&texture, source}});
    }

    const AtlasRegion *Find(std::string_view name) const noexcept {
        for (const Entry &entry : m_Regions) {
            if (entry.name == name) {
                return &entry.region;
            }
        }
        return nullptr;
    }

    std::size_t GetRegionCount() const noexcept { return m_Regions.size(); }

  private:
    struct Entry {
        std::string name;
        AtlasRegion region;
    };
    std::vector<Entry> m_Regions;
};

} // namespace Engine::Render2D
