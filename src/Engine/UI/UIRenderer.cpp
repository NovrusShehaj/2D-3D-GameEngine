// UIRenderer.cpp
// P12: SpriteBatch-backed canvas drawing.
#include "Engine/UI/UIRenderer.hpp"

#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"

#include <algorithm>

namespace Engine::UI {

UIRenderer::~UIRenderer() { Destroy(); }

bool UIRenderer::Create() { return m_Draw.Create(); }

void UIRenderer::Destroy() noexcept { m_Draw.Destroy(); }

void UIRenderer::Draw(Render2D::SpriteBatch &batch, Render2D::TextRenderer &text,
                      const Canvas &canvas, const Style &style, int layer) {
    if (!IsValid()) {
        return;
    }
    const float glyph = 8.0f * style.textScale;
    for (const Widget &widget : canvas.GetWidgets()) {
        if (!widget.visible) {
            continue;
        }
        const bool focused = widget.id == canvas.GetFocus();
        Render::Color foreground = style.text;
        switch (widget.type) {
        case WidgetType::Panel:
            m_Draw.Rectangle(batch, widget.rect, style.panel, 1.0f, true, layer);
            m_Draw.Rectangle(batch, widget.rect, style.panelBorder, 1.0f, false, layer + 1);
            break;
        case WidgetType::Button: {
            const Render::Color fill = !widget.enabled ? style.buttonDisabled
                                       : focused       ? style.buttonFocused
                                                       : style.button;
            foreground = !widget.enabled ? style.textDisabled
                         : focused       ? style.textFocused
                                         : style.text;
            m_Draw.Rectangle(batch, widget.rect, fill, 1.0f, true, layer);
            m_Draw.Rectangle(batch, widget.rect, style.panelBorder, 1.0f, false, layer + 1);
            break;
        }
        case WidgetType::ProgressBar: {
            m_Draw.Rectangle(batch, widget.rect, style.progressBack, 1.0f, true, layer);
            Rect fill = widget.rect;
            fill.width = widget.rect.width * std::clamp(widget.value, 0.0f, 1.0f);
            if (fill.width > 0.0f) {
                m_Draw.Rectangle(batch, fill, style.progressFill, 1.0f, true, layer + 1);
            }
            m_Draw.Rectangle(batch, widget.rect, style.panelBorder, 1.0f, false, layer + 1);
            break;
        }
        case WidgetType::Label:
            break;
        }
        if (widget.text.empty()) {
            continue;
        }
        const float width = static_cast<float>(widget.text.size()) * glyph;
        float x = widget.rect.x + style.padding;
        if (widget.align == TextAlign::Center) {
            x = widget.rect.x + (widget.rect.width - width) * 0.5f;
        } else if (widget.align == TextAlign::Right) {
            x = widget.rect.Right() - style.padding - width;
        }
        const float y = widget.rect.y + (widget.rect.height - glyph) * 0.5f;
        m_Draw.Text(batch, text, widget.text, {x, y}, foreground, style.textScale, layer + 1);
    }
}

} // namespace Engine::UI
