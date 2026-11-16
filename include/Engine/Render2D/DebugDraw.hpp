// DebugDraw.hpp
//
// P08: immediate-mode debug lines, rectangles, and text through SpriteBatch.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"
#include "Engine/Render/RenderTypes.hpp"
#include "Engine/Render/Texture2D.hpp"

#include <string_view>

namespace Engine::Render2D {

class SpriteBatch;
class TextRenderer;

class DebugDraw {
  public:
    DebugDraw() noexcept = default;
    ~DebugDraw();

    DebugDraw(const DebugDraw &) = delete;
    DebugDraw &operator=(const DebugDraw &) = delete;

    bool Create();
    void Destroy() noexcept;
    bool IsValid() const noexcept { return m_White.IsValid(); }

    void Line(SpriteBatch &batch, Vec2 from, Vec2 to, Render::Color color, float thickness = 1.0f,
              int layer = 1000);
    void Rectangle(SpriteBatch &batch, Rect rectangle, Render::Color color, float thickness = 1.0f,
                   bool filled = false, int layer = 1000);
    void Text(SpriteBatch &batch, TextRenderer &textRenderer, std::string_view text, Vec2 position,
              Render::Color color = Render::Color(1.0f, 1.0f, 1.0f, 1.0f), float scale = 1.0f,
              int layer = 1000);

  private:
    Render::Texture2D m_White;
};

} // namespace Engine::Render2D
