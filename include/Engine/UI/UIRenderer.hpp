// UIRenderer.hpp
//
// P12: draws a UI::Canvas through Render2D::SpriteBatch (panels, buttons,
// progress bars as filled/outlined rectangles; text through TextRenderer).
//
// Contract: call between SpriteBatch::Begin/End with a camera whose view covers
// the canvas' virtual coordinates. Widgets draw in list order on `layer`
// (backgrounds) and `layer + 1` (text and outlines). Text is ASCII through the
// built-in 8x8 font; layout wraps and signals overflow within the widget. Create() needs a live GL
// context; Destroy() before the RenderDevice is destroyed.
#pragma once

#include "Engine/Render/RenderTypes.hpp"
#include "Engine/Render2D/DebugDraw.hpp"
#include "Engine/UI/Canvas.hpp"

namespace Engine::Render2D {
class SpriteBatch;
class TextRenderer;
} // namespace Engine::Render2D

namespace Engine::UI {

struct Style {
    Render::Color panel{0.05f, 0.06f, 0.10f, 0.85f};
    Render::Color panelBorder{0.55f, 0.60f, 0.75f, 1.0f};
    Render::Color button{0.16f, 0.19f, 0.28f, 1.0f};
    Render::Color buttonFocused{0.95f, 0.75f, 0.20f, 1.0f};
    Render::Color buttonDisabled{0.10f, 0.10f, 0.12f, 1.0f};
    Render::Color text{0.95f, 0.95f, 0.98f, 1.0f};
    Render::Color textFocused{0.08f, 0.06f, 0.02f, 1.0f};
    Render::Color textDisabled{0.45f, 0.45f, 0.50f, 1.0f};
    Render::Color progressBack{0.12f, 0.12f, 0.16f, 1.0f};
    Render::Color progressFill{0.30f, 0.80f, 0.40f, 1.0f};
    float textScale = 1.0f;
    float padding = 4.0f;
};

class UIRenderer {
  public:
    UIRenderer() noexcept = default;
    ~UIRenderer();

    UIRenderer(const UIRenderer &) = delete;
    UIRenderer &operator=(const UIRenderer &) = delete;

    bool Create();
    void Destroy() noexcept;
    bool IsValid() const noexcept { return m_Draw.IsValid(); }

    void Draw(Render2D::SpriteBatch &batch, Render2D::TextRenderer &text, const Canvas &canvas,
              const Style &style = {}, int layer = 2000);

  private:
    Render2D::DebugDraw m_Draw;
};

} // namespace Engine::UI
