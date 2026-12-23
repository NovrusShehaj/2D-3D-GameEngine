// TextRenderer.cpp
// P08: bake the public-domain font8x8 table into a nearest-filtered atlas.
#include "Engine/Render2D/TextRenderer.hpp"

#include "Engine/Core/Log.hpp"

#if defined(__GNUC__)
#pragma GCC diagnostic push
#pragma GCC diagnostic ignored "-Wnarrowing"
#pragma GCC diagnostic ignored "-Woverflow"
#elif defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4309)
#endif
// The vendored table initializes `char` with values above 127 (MSVC C4838).
#if defined(_MSC_VER)
#pragma warning(push)
#pragma warning(disable : 4838)
#endif
#include <font8x8_basic.h>
#if defined(_MSC_VER)
#pragma warning(pop)
#endif
#if defined(__GNUC__)
#pragma GCC diagnostic pop
#elif defined(_MSC_VER)
#pragma warning(pop)
#endif

#include <cstdint>
#include <string>
#include <vector>

namespace Engine::Render2D {
namespace {
constexpr int kCellSize = 8;
constexpr int kColumns = 16;
constexpr int kRows = 8;
} // namespace

TextRenderer::~TextRenderer() { Destroy(); }

bool TextRenderer::Create() {
    Destroy();
    m_AtlasWidth = kColumns * kCellSize;
    m_AtlasHeight = kRows * kCellSize;
    std::vector<unsigned char> pixels(
        static_cast<std::size_t>(m_AtlasWidth) * static_cast<std::size_t>(m_AtlasHeight) * 4u, 0u);

    for (int character = 0; character < 128; ++character) {
        const int cellX = (character % kColumns) * kCellSize;
        const int cellY = (character / kColumns) * kCellSize;
        for (int row = 0; row < kCellSize; ++row) {
            const unsigned char bits = static_cast<unsigned char>(font8x8_basic[character][row]);
            for (int column = 0; column < kCellSize; ++column) {
                if ((bits & (1u << column)) == 0u) {
                    continue;
                }
                const int imageX = cellX + column;
                const int imageY = cellY + row;
                // Texture rows are uploaded bottom-up; invert so source-rect
                // y-down coordinates see the glyph upright.
                const int textureY = m_AtlasHeight - 1 - imageY;
                const std::size_t index =
                    (static_cast<std::size_t>(textureY) * static_cast<std::size_t>(m_AtlasWidth) +
                     static_cast<std::size_t>(imageX)) *
                    4u;
                pixels[index + 0] = 255;
                pixels[index + 1] = 255;
                pixels[index + 2] = 255;
                pixels[index + 3] = 255;
            }
        }
    }

    Render::TextureDesc desc;
    desc.width = m_AtlasWidth;
    desc.height = m_AtlasHeight;
    desc.format = Render::TextureFormat::RGBA8;
    desc.filter = Render::TextureFilter::Nearest;
    desc.wrap = Render::TextureWrap::ClampToEdge;
    desc.pixels = pixels.data();
    if (!m_Texture.Create(desc)) {
        Log::Error("[render2d] bitmap font atlas creation failed");
        return false;
    }
    return true;
}

void TextRenderer::Destroy() noexcept { m_Texture.Destroy(); }

void TextRenderer::Draw(SpriteBatch &batch, std::string_view text, Vec2 position,
                        Render::Color tint, float scale, int layer) {
    if (!IsValid() || scale <= 0.0f) {
        return;
    }
    const float glyphSize = static_cast<float>(kCellSize) * scale;
    float cursorX = position.x;
    float cursorY = position.y;
    for (char character : text) {
        if (character == '\n') {
            cursorX = position.x;
            cursorY += glyphSize;
            continue;
        }
        unsigned char glyph = static_cast<unsigned char>(character);
        if (glyph < 32 || glyph > 126) {
            glyph = '?';
        } else if (glyph >= 'a' && glyph <= 'z') {
            glyph = static_cast<unsigned char>(glyph - 'a' + 'A');
        }
        if (glyph != ' ') {
            const int cellX = (glyph % kColumns) * kCellSize;
            const int cellY = (glyph / kColumns) * kCellSize;
            batch.Draw(m_Texture,
                       Rect(static_cast<float>(cellX), static_cast<float>(cellY),
                            static_cast<float>(kCellSize), static_cast<float>(kCellSize)),
                       Rect(cursorX, cursorY, glyphSize, glyphSize), tint, 0.0f, Vec2{}, false,
                       false, layer, 0, Render::BlendMode::Alpha);
        }
        cursorX += glyphSize;
    }
}

} // namespace Engine::Render2D
