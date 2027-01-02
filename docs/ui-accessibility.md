# Retained UI accessibility contract (ENG-P4-004)

Use Canvas::BindText with a stable key and fallback label. SetStrings replaces the
catalog; missing keys use the fallback. SetText explicitly returns a widget to
literal text. Canvas owns the text and supports noninteractive caption widgets,
which are shown only when captions are enabled.

SetAccessibility selects 100%, 150%, or 200% text size. The fixed virtual
rectangle remains the hit target; authors must allocate sufficient height and
width at 200%. LayoutText uses the existing public-domain font8x8 atlas, converts
unsupported UTF-8 to fallback glyphs, wraps lines at glyph boundaries, and
reports overflow (with a visible > when space permits). It never deliberately
draws a glyph beyond the widget rectangle. Inspect overflow during authoring,
resize controls or shorten/localize strings rather than relying on truncation.

Canvas retains directional focus navigation and confirmation for keyboard or
controller action maps. Focus has an outline as well as a fill. ReducedMotion
is an explicit preference for game-owned transitions; retained Canvas has no
animated transitions itself. It does not automatically disable other engine
effects.

Local headless regression tests cover the three text sizes, navigation,
captions, localization fallback, overflow and pointer cancellation. Native
screen-reader integration, arbitrary Unicode shaping and physical keyboard-only
and gamepad-only usability review are not claimed.
