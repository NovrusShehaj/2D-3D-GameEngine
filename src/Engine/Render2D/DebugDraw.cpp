// DebugDraw.cpp
// P08: reusable white texture for solid debug primitives.
#include "Engine/Render2D/DebugDraw.hpp"

#include "Engine/Core/Log.hpp"
#include "Engine/Render2D/SpriteBatch.hpp"
#include "Engine/Render2D/TextRenderer.hpp"

#include <cmath>

namespace Engine::Render2D {

DebugDraw::~DebugDraw() { Destroy(); }

bool DebugDraw::Create() {
    Destroy();
    const unsigned char white[4] = {255, 255, 255, 255};
    Render::TextureDesc desc;
    desc.width = 1;
    desc.height = 1;
    desc.format = Render::TextureFormat::RGBA8;
    desc.filter = Render::TextureFilter::Nearest;
    desc.wrap = Render::TextureWrap::ClampToEdge;
    desc.pixels = white;
    if (!m_White.Create(desc)) {
        Log::Error("[render2d] debug white texture creation failed");
        return false;
    }
    return true;
}

void DebugDraw::Destroy() noexcept { m_White.Destroy(); }

void DebugDraw::Line(SpriteBatch &batch, Vec2 from, Vec2 to, Render::Color color, float thickness,
                     int layer) {
    if (!IsValid() || thickness <= 0.0f) {
        return;
    }
    const Vec2 delta = to - from;
    const float length = std::sqrt(delta.x * delta.x + delta.y * delta.y);
    if (length <= 0.0f) {
        return;
    }
    const float angle = std::atan2(delta.y, delta.x);
    batch.Draw(m_White, Rect(0.0f, 0.0f, 1.0f, 1.0f), Rect(from.x, from.y, length, thickness),
               color, angle, Vec2(0.0f, thickness * 0.5f), false, false, layer, 0,
               Render::BlendMode::Alpha);
}

void DebugDraw::Rectangle(SpriteBatch &batch, Rect rectangle, Render::Color color, float thickness,
                          bool filled, int layer) {
    if (!IsValid() || rectangle.width <= 0.0f || rectangle.height <= 0.0f) {
        return;
    }
    if (filled) {
        batch.Draw(m_White, Rect(0.0f, 0.0f, 1.0f, 1.0f), rectangle, color, 0.0f, Vec2{}, false,
                   false, layer, 0, Render::BlendMode::Alpha);
        return;
    }
    const float t = thickness > 0.0f ? thickness : 1.0f;
    Line(batch, {rectangle.x, rectangle.y}, {rectangle.Right(), rectangle.y}, color, t, layer);
    Line(batch, {rectangle.Right(), rectangle.y}, {rectangle.Right(), rectangle.Bottom()}, color, t,
         layer);
    Line(batch, {rectangle.Right(), rectangle.Bottom()}, {rectangle.x, rectangle.Bottom()}, color,
         t, layer);
    Line(batch, {rectangle.x, rectangle.Bottom()}, {rectangle.x, rectangle.y}, color, t, layer);
}

void DebugDraw::Text(SpriteBatch &batch, TextRenderer &textRenderer, std::string_view text,
                     Vec2 position, Render::Color color, float scale, int layer) {
    textRenderer.Draw(batch, text, position, color, scale, layer);
}

} // namespace Engine::Render2D
