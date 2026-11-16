// TextRenderer.hpp
//
// P08: built-in 8x8 bitmap font atlas and a SpriteBatch-backed text renderer.
#pragma once

#include "Engine/Render/Texture2D.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"

#include <string_view>

namespace Engine::Render2D {

class TextRenderer {
  public:
    TextRenderer() noexcept = default;
    ~TextRenderer();

    TextRenderer(const TextRenderer &) = delete;
    TextRenderer &operator=(const TextRenderer &) = delete;

    bool Create();
    void Destroy() noexcept;
    bool IsValid() const noexcept { return m_Texture.IsValid(); }

    // ASCII text, top-left origin. Lowercase is rendered with the uppercase
    // glyph table; unsupported characters render as '?'.
    void Draw(SpriteBatch &batch, std::string_view text, Vec2 position,
              Render::Color tint = Render::Color(1.0f, 1.0f, 1.0f, 1.0f), float scale = 1.0f,
              int layer = 0);

    float GetLineHeight(float scale = 1.0f) const noexcept { return 8.0f * scale; }

  private:
    Render::Texture2D m_Texture;
    int m_AtlasWidth = 128;
    int m_AtlasHeight = 64;
};

} // namespace Engine::Render2D
