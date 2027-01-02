// Layout for the existing public-domain font8x8 atlas. Each rendered line fits
// wholly in the supplied rectangle; overflow is explicitly reported.
#pragma once

#include "Engine/UI/Canvas.hpp"

#include <algorithm>
#include <cmath>
#include <string>
#include <vector>

namespace Engine::UI {

struct TextLine {
    std::string glyphs;
    Vec2 position;
};

struct TextLayout {
    std::vector<TextLine> lines;
    bool overflow = false;
};

inline TextLayout LayoutText(std::string_view text, Rect bounds, float scale, float padding,
                             TextAlign align) {
    TextLayout result;
    if (text.empty())
        return result;
    const float glyph = 8.0f * scale;
    const float width = bounds.width - 2.0f * padding;
    const float verticalPadding = std::min(padding, std::max(0.0f, (bounds.height - glyph) * 0.5f));
    const float height = bounds.height - 2.0f * verticalPadding;
    if (!std::isfinite(glyph) || glyph <= 0 || !std::isfinite(width) || !std::isfinite(height) ||
        !std::isfinite(bounds.x) || !std::isfinite(bounds.y) || !std::isfinite(padding) ||
        padding < 0 || width < glyph || height < glyph) {
        result.overflow = true;
        return result;
    }
    // Bound allocation even for oversized virtual canvases.
    const auto columns = static_cast<std::size_t>(std::min(4096.0f, std::floor(width / glyph)));
    const auto rows = static_cast<std::size_t>(std::min(4096.0f, std::floor(height / glyph)));
    result.lines.emplace_back();
    auto nextLine = [&]() {
        if (result.lines.size() == rows) {
            result.overflow = true;
            return false;
        }
        result.lines.emplace_back();
        return true;
    };
    for (std::size_t i = 0; i < text.size();) {
        const auto c = static_cast<unsigned char>(text[i++]);
        if (c == '\r' && i < text.size() && text[i] == '\n')
            continue;
        if (c == '\n') {
            if (!nextLine())
                break;
            continue;
        }
        if (result.lines.back().glyphs.size() == columns && !nextLine())
            break;
        char glyphChar = '?';
        if (c >= 32 && c <= 126) {
            glyphChar = static_cast<char>(c);
        } else if (c >= 0xc2 && c <= 0xf4) {
            // Unsupported UTF-8 code points use a single replacement glyph.
            const std::size_t count = c < 0xe0 ? 1 : c < 0xf0 ? 2 : 3;
            std::size_t end = i;
            while (end < text.size() && end - i < count &&
                   (static_cast<unsigned char>(text[end]) & 0xc0) == 0x80)
                ++end;
            i = end;
        }
        result.lines.back().glyphs.push_back(glyphChar);
    }
    if (result.overflow) {
        auto &last = result.lines.back().glyphs;
        if (last.size() == columns)
            last.back() = '>';
        else
            last.push_back('>');
    }
    const float y = bounds.y + verticalPadding +
                    (height - glyph * static_cast<float>(result.lines.size())) * 0.5f;
    for (std::size_t i = 0; i < result.lines.size(); ++i) {
        auto &line = result.lines[i];
        const float lineWidth = glyph * static_cast<float>(line.glyphs.size());
        float x = bounds.x + padding;
        if (align == TextAlign::Center)
            x += (width - lineWidth) * 0.5f;
        if (align == TextAlign::Right)
            x += width - lineWidth;
        line.position = {x, y + glyph * static_cast<float>(i)};
    }
    return result;
}

} // namespace Engine::UI
