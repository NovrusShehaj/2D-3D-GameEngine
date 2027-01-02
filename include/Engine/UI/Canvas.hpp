// Canvas.hpp
//
// P12: minimal retained UI for HUDs and menus. Widgets live in a flat list in
// virtual-resolution coordinates (top-left origin, the same space as a
// Render2D::Camera2D whose position is the view centre).
//
// Contract:
//  * Widget ids are stable and never reused for the canvas lifetime (0 is
//    invalid). Clear() removes every widget and focus.
//  * Focusable widgets are visible, enabled buttons. Focus moves with
//    NavigationInput directions: an explicit neighbour set by SetNeighbors()
//    wins; otherwise the nearest focusable widget whose centre lies in that
//    direction (score = distance along the direction + 2 x perpendicular
//    offset, ties broken by lower id). With wrapping enabled, a direction with
//    no candidate wraps to the farthest widget on the opposite side.
//  * When nothing is focused, the first direction or confirm focuses the first
//    focusable widget (lowest id) without activating it.
//  * Confirm activates the focused button. Cancel is reported to the caller.
//    A pointer move over a focusable widget focuses it; a pointer release over
//    the widget that received the pointer press activates it.
//  * Hiding/disabling the focused widget clears focus.
//  * Update() is deterministic and allocation-free; main-thread only.
#pragma once

#include "Engine/Math/Rect.hpp"
#include "Engine/Math/Vec2.hpp"

#include <cstdint>
#include <map>
#include <string>
#include <string_view>
#include <vector>

namespace Engine::UI {

using WidgetId = std::uint32_t;

enum class WidgetType { Panel, Label, Button, ProgressBar, Caption };
enum class TextSize { Normal, Large, ExtraLarge };

struct AccessibilitySettings {
    TextSize textSize = TextSize::Normal;
    bool captions = true;
    bool reducedMotion = false;
    float TextMultiplier() const noexcept {
        switch (textSize) {
        case TextSize::Large:
            return 1.5f;
        case TextSize::ExtraLarge:
            return 2.0f;
        default:
            return 1.0f;
        }
    }
};
enum class TextAlign { Left, Center, Right };
enum class Direction { Up = 0, Down, Left, Right };

struct Widget {
    WidgetId id = 0;
    WidgetType type = WidgetType::Panel;
    Rect rect;
    std::string text;
    std::string textKey;
    TextAlign align = TextAlign::Left;
    float value = 0.0f; // ProgressBar fill in [0, 1]
    bool visible = true;
    bool enabled = true;
    WidgetId neighbors[4] = {0, 0, 0, 0}; // explicit Up/Down/Left/Right overrides
};

struct NavigationInput {
    bool up = false;
    bool down = false;
    bool left = false;
    bool right = false;
    bool confirm = false;
    bool cancel = false;
    bool pointerActive = false; // pointer position is meaningful this update
    Vec2 pointer;
    bool pointerPressed = false;
    bool pointerReleased = false;
};

struct UpdateResult {
    WidgetId activated = 0;
    bool cancelled = false;
    bool focusChanged = false;
};

class Canvas {
  public:
    WidgetId AddPanel(Rect rect);
    WidgetId AddLabel(Rect rect, std::string text, TextAlign align = TextAlign::Left);
    WidgetId AddButton(Rect rect, std::string text, TextAlign align = TextAlign::Center);
    WidgetId AddProgressBar(Rect rect, float value);
    WidgetId AddCaption(Rect rect, std::string text);
    bool BindText(WidgetId id, std::string key, std::string fallback);
    void SetStrings(std::map<std::string, std::string> strings);
    std::string_view ResolvedText(const Widget &widget) const noexcept;
    void SetAccessibility(AccessibilitySettings settings) noexcept { m_Accessibility = settings; }
    const AccessibilitySettings &GetAccessibility() const noexcept { return m_Accessibility; }
    bool IsShown(const Widget &widget) const noexcept {
        return widget.visible && (widget.type != WidgetType::Caption || m_Accessibility.captions);
    }

    Widget *Get(WidgetId id) noexcept;
    const Widget *Get(WidgetId id) const noexcept;
    bool SetText(WidgetId id, std::string text);
    bool SetVisible(WidgetId id, bool visible);
    bool SetEnabled(WidgetId id, bool enabled);
    bool SetValue(WidgetId id, float value);
    bool SetNeighbors(WidgetId id, WidgetId up, WidgetId down, WidgetId left, WidgetId right);
    void SetWrapNavigation(bool wrap) noexcept { m_Wrap = wrap; }

    // Focus a focusable widget, or 0 to clear focus. False if not focusable.
    bool SetFocus(WidgetId id) noexcept;
    WidgetId GetFocus() const noexcept { return m_Focus; }
    bool IsFocusable(WidgetId id) const noexcept;

    UpdateResult Update(const NavigationInput &input) noexcept;

    void Clear() noexcept;
    const std::vector<Widget> &GetWidgets() const noexcept { return m_Widgets; }

  private:
    WidgetId Add(Widget widget);
    WidgetId FindNeighbor(WidgetId from, Direction direction) const noexcept;
    WidgetId FirstFocusable() const noexcept;
    WidgetId HitTest(Vec2 point) const noexcept;

    std::vector<Widget> m_Widgets;
    std::map<std::string, std::string> m_Strings;
    AccessibilitySettings m_Accessibility;
    WidgetId m_NextId = 1;
    WidgetId m_Focus = 0;
    WidgetId m_PointerDown = 0;
    bool m_Wrap = true;
};

} // namespace Engine::UI
