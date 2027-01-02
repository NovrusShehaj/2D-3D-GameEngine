// Canvas.cpp
// P12: retained widgets and spatial focus navigation.
#include "Engine/UI/Canvas.hpp"

#include <cmath>
#include <limits>
#include <utility>

namespace Engine::UI {
namespace {

Vec2 Centre(const Rect &rect) noexcept {
    return {rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f};
}

Vec2 Axis(Direction direction) noexcept {
    switch (direction) {
    case Direction::Up:
        return {0.0f, -1.0f};
    case Direction::Down:
        return {0.0f, 1.0f};
    case Direction::Left:
        return {-1.0f, 0.0f};
    case Direction::Right:
        return {1.0f, 0.0f};
    }
    return {};
}

float Dot(Vec2 a, Vec2 b) noexcept { return a.x * b.x + a.y * b.y; }

} // namespace

WidgetId Canvas::Add(Widget widget) {
    widget.id = m_NextId++;
    if (m_NextId == 0) {
        m_NextId = 1;
    }
    m_Widgets.push_back(std::move(widget));
    return m_Widgets.back().id;
}

WidgetId Canvas::AddPanel(Rect rect) {
    Widget widget;
    widget.type = WidgetType::Panel;
    widget.rect = rect;
    return Add(std::move(widget));
}

WidgetId Canvas::AddLabel(Rect rect, std::string text, TextAlign align) {
    Widget widget;
    widget.type = WidgetType::Label;
    widget.rect = rect;
    widget.text = std::move(text);
    widget.align = align;
    return Add(std::move(widget));
}

WidgetId Canvas::AddButton(Rect rect, std::string text, TextAlign align) {
    Widget widget;
    widget.type = WidgetType::Button;
    widget.rect = rect;
    widget.text = std::move(text);
    widget.align = align;
    return Add(std::move(widget));
}

WidgetId Canvas::AddProgressBar(Rect rect, float value) {
    Widget widget;
    widget.type = WidgetType::ProgressBar;
    widget.rect = rect;
    widget.value = std::isfinite(value) ? std::fmin(1.0f, std::fmax(0.0f, value)) : 0.0f;
    return Add(std::move(widget));
}

WidgetId Canvas::AddCaption(Rect rect, std::string text) {
    Widget widget;
    widget.type = WidgetType::Caption;
    widget.rect = rect;
    widget.text = std::move(text);
    widget.align = TextAlign::Center;
    return Add(std::move(widget));
}

bool Canvas::BindText(WidgetId id, std::string key, std::string fallback) {
    Widget *widget = Get(id);
    if (widget == nullptr || key.empty())
        return false;
    widget->textKey = std::move(key);
    widget->text = std::move(fallback);
    return true;
}

void Canvas::SetStrings(std::map<std::string, std::string> strings) { m_Strings.swap(strings); }

std::string_view Canvas::ResolvedText(const Widget &widget) const noexcept {
    const auto found = m_Strings.find(widget.textKey);
    return !widget.textKey.empty() && found != m_Strings.end() ? found->second : widget.text;
}

Widget *Canvas::Get(WidgetId id) noexcept {
    for (Widget &widget : m_Widgets) {
        if (widget.id == id) {
            return &widget;
        }
    }
    return nullptr;
}

const Widget *Canvas::Get(WidgetId id) const noexcept {
    for (const Widget &widget : m_Widgets) {
        if (widget.id == id) {
            return &widget;
        }
    }
    return nullptr;
}

bool Canvas::SetText(WidgetId id, std::string text) {
    Widget *widget = Get(id);
    if (widget == nullptr) {
        return false;
    }
    widget->text = std::move(text);
    widget->textKey.clear();
    return true;
}

bool Canvas::SetVisible(WidgetId id, bool visible) {
    Widget *widget = Get(id);
    if (widget == nullptr) {
        return false;
    }
    widget->visible = visible;
    if (!visible && m_PointerDown == id)
        m_PointerDown = 0;
    if (!IsFocusable(m_Focus)) {
        m_Focus = 0;
    }
    return true;
}

bool Canvas::SetEnabled(WidgetId id, bool enabled) {
    Widget *widget = Get(id);
    if (widget == nullptr) {
        return false;
    }
    widget->enabled = enabled;
    if (!enabled && m_PointerDown == id)
        m_PointerDown = 0;
    if (!IsFocusable(m_Focus)) {
        m_Focus = 0;
    }
    return true;
}

bool Canvas::SetValue(WidgetId id, float value) {
    Widget *widget = Get(id);
    if (widget == nullptr || !std::isfinite(value)) {
        return false;
    }
    widget->value = std::fmin(1.0f, std::fmax(0.0f, value));
    return true;
}

bool Canvas::SetNeighbors(WidgetId id, WidgetId up, WidgetId down, WidgetId left, WidgetId right) {
    Widget *widget = Get(id);
    if (widget == nullptr) {
        return false;
    }
    widget->neighbors[0] = up;
    widget->neighbors[1] = down;
    widget->neighbors[2] = left;
    widget->neighbors[3] = right;
    return true;
}

bool Canvas::IsFocusable(WidgetId id) const noexcept {
    const Widget *widget = Get(id);
    return widget != nullptr && widget->type == WidgetType::Button && widget->visible &&
           widget->enabled;
}

bool Canvas::SetFocus(WidgetId id) noexcept {
    if (id == 0) {
        m_Focus = 0;
        return true;
    }
    if (!IsFocusable(id)) {
        return false;
    }
    m_Focus = id;
    return true;
}

WidgetId Canvas::FirstFocusable() const noexcept {
    for (const Widget &widget : m_Widgets) {
        if (IsFocusable(widget.id)) {
            return widget.id;
        }
    }
    return 0;
}

WidgetId Canvas::FindNeighbor(WidgetId from, Direction direction) const noexcept {
    const Widget *origin = Get(from);
    if (origin == nullptr) {
        return 0;
    }
    const WidgetId explicitNeighbor = origin->neighbors[static_cast<int>(direction)];
    if (explicitNeighbor != 0 && IsFocusable(explicitNeighbor)) {
        return explicitNeighbor;
    }
    const Vec2 axis = Axis(direction);
    const Vec2 start = Centre(origin->rect);
    WidgetId best = 0;
    float bestScore = std::numeric_limits<float>::infinity();
    WidgetId wrap = 0;
    float wrapScore = std::numeric_limits<float>::infinity();
    for (const Widget &widget : m_Widgets) {
        if (widget.id == from || !IsFocusable(widget.id)) {
            continue;
        }
        const Vec2 delta = Centre(widget.rect) - start;
        const float along = Dot(delta, axis);
        const float across = std::fabs(Dot(delta, {axis.y, axis.x}));
        if (along > 0.5f) {
            const float score = along + 2.0f * across;
            if (score < bestScore) {
                bestScore = score;
                best = widget.id;
            }
        } else if (along < -0.5f) {
            // Wrap target: farthest on the opposite side, then least offset.
            const float score = along + 2.0f * across;
            if (score < wrapScore) {
                wrapScore = score;
                wrap = widget.id;
            }
        }
    }
    if (best != 0) {
        return best;
    }
    return m_Wrap ? wrap : 0;
}

WidgetId Canvas::HitTest(Vec2 point) const noexcept {
    for (auto it = m_Widgets.rbegin(); it != m_Widgets.rend(); ++it) {
        if (IsFocusable(it->id) && it->rect.Contains(point.x, point.y)) {
            return it->id;
        }
    }
    return 0;
}

UpdateResult Canvas::Update(const NavigationInput &input) noexcept {
    UpdateResult result;
    const WidgetId before = m_Focus;
    if (!IsFocusable(m_Focus)) {
        m_Focus = 0;
    }

    if (input.pointerActive) {
        const WidgetId hovered = HitTest(input.pointer);
        if (hovered != 0) {
            m_Focus = hovered;
        }
        if (input.pointerPressed) {
            m_PointerDown = hovered;
        }
        if (input.pointerReleased) {
            if (hovered != 0 && hovered == m_PointerDown) {
                result.activated = hovered;
            }
            m_PointerDown = 0;
        }
    }

    const bool anyDirection = input.up || input.down || input.left || input.right;
    if (m_Focus == 0 && (anyDirection || input.confirm)) {
        m_Focus = FirstFocusable();
    } else if (m_Focus != 0) {
        const struct {
            bool pressed;
            Direction direction;
        } moves[] = {{input.up, Direction::Up},
                     {input.down, Direction::Down},
                     {input.left, Direction::Left},
                     {input.right, Direction::Right}};
        for (const auto &move : moves) {
            if (move.pressed) {
                const WidgetId next = FindNeighbor(m_Focus, move.direction);
                if (next != 0) {
                    m_Focus = next;
                }
                break; // one move per update, in Up/Down/Left/Right priority
            }
        }
        if (input.confirm && result.activated == 0 && before == m_Focus) {
            result.activated = m_Focus;
        }
    }
    result.cancelled = input.cancel;
    result.focusChanged = m_Focus != before;
    return result;
}

void Canvas::Clear() noexcept {
    m_Widgets.clear();
    m_Focus = 0;
    m_PointerDown = 0;
}

} // namespace Engine::UI
