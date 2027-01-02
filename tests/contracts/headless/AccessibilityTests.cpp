#include "Engine/UI/TextLayout.hpp"

#include <cstdlib>
#include <iostream>

using namespace Engine;
using namespace Engine::UI;

#define REQUIRE(expression)                                                                        \
    do {                                                                                           \
        if (!(expression)) {                                                                       \
            std::cerr << "failed: " << #expression << " at " << __LINE__ << '\n';                  \
            std::exit(1);                                                                          \
        }                                                                                          \
    } while (false)

int main() {
    Canvas canvas;
    const auto first = canvas.AddButton({0, 0, 160, 48}, "FIRST");
    const auto second = canvas.AddButton({0, 56, 160, 48}, "SECOND");
    const auto caption = canvas.AddCaption({0, 110, 160, 50}, "Bell rings");
    REQUIRE(canvas.BindText(first, "menu.first", "fallback"));
    REQUIRE(canvas.ResolvedText(*canvas.Get(first)) == "fallback");
    canvas.SetStrings({{"menu.first", "Localized label with a long string"}});
    REQUIRE(canvas.ResolvedText(*canvas.Get(first)) == "Localized label with a long string");
    for (const auto size : {TextSize::Normal, TextSize::Large, TextSize::ExtraLarge}) {
        canvas.SetAccessibility({size, false, true});
        REQUIRE(!canvas.IsShown(*canvas.Get(caption)));
        REQUIRE(canvas.GetAccessibility().reducedMotion);
        const auto scale = canvas.GetAccessibility().TextMultiplier();
        const Rect rect{5, 9, 160, 48};
        const auto layout =
            LayoutText(canvas.ResolvedText(*canvas.Get(first)), rect, scale, 4, TextAlign::Center);
        REQUIRE(!layout.lines.empty());
        for (const auto &line : layout.lines) {
            REQUIRE(line.position.x >= rect.x && line.position.y >= rect.y);
            REQUIRE(line.position.x + static_cast<float>(line.glyphs.size()) * 8 * scale <=
                    rect.Right());
            REQUIRE(line.position.y + 8 * scale <= rect.Bottom());
        }
        REQUIRE(canvas.SetFocus(0));
        NavigationInput input;
        input.down = true;
        REQUIRE(canvas.Update(input).activated == 0 && canvas.GetFocus() == first);
        REQUIRE(canvas.Update(input).activated == 0 && canvas.GetFocus() == second);
        input = {};
        input.confirm = true;
        REQUIRE(canvas.Update(input).activated == second);
    }
    canvas.SetAccessibility({});
    REQUIRE(canvas.IsShown(*canvas.Get(caption)));
    const auto fallback =
        LayoutText("A\xc3\xa9\xf0\x9f\x98\x80", {0, 0, 64, 12}, 1, 4, TextAlign::Left);
    REQUIRE(!fallback.overflow && fallback.lines.size() == 1);
    REQUIRE(fallback.lines[0].glyphs == "A??");
    const auto longText = LayoutText("abcdefghijk", {0, 0, 32, 16}, 1, 0, TextAlign::Left);
    REQUIRE(longText.overflow && longText.lines[1].glyphs == "efg>");
    REQUIRE(LayoutText("A", {0, 0, 1, 1}, 2, 0, TextAlign::Left).overflow);
    REQUIRE(canvas.SetText(first, "direct"));
    REQUIRE(canvas.ResolvedText(*canvas.Get(first)) == "direct");
    NavigationInput pointer;
    pointer.pointerActive = true;
    pointer.pointerPressed = true;
    pointer.pointer = {2, 2};
    canvas.Update(pointer);
    canvas.SetEnabled(first, false);
    canvas.SetEnabled(first, true);
    pointer.pointerPressed = false;
    pointer.pointerReleased = true;
    REQUIRE(canvas.Update(pointer).activated == 0);
    std::cout << "accessibility contracts passed\n";
}
