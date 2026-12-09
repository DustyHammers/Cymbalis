#pragma once

// The cymbal page's look (docs/UI_SPEC.md sections 4 and 5; docs/CYMBAL_PAGE.md): its palette, its fonts
// (the owner's typeface; no images or font files here) and the drawing helpers its labels, boxes and
// popups share. The owner's own controls (Cymbalis's preset and channel boxes, its tabs, its TUNING
// page) use them too.

#include <juce_gui_basics/juce_gui_basics.h>

namespace cymbalis::ui
{

// Palette, sampled from the background artwork (UI_SPEC section 5).
namespace palette
{
const juce::Colour background { 0xff0f0e0f };
const juce::Colour label { 0xffa7a7a4 };       // main labels, headers, values
const juce::Colour knobLabel { 0xffa09c99 };   // Velocity Sensitivity, Volume
const juce::Colour secondary { 0xff695e52 };   // row labels, knob end labels, secondary text
const juce::Colour bronze { 0xff76624c };      // accent; hover outline
const juce::Colour boxOutline { 0xff534739 };  // preset and channel boxes; popup border
const juce::Colour rowOutline { 0xff463c30 };  // row boxes
const juce::Colour arrow { 0xff999489 };       // dropdown arrow
const juce::Colour divider { 0xff353231 };
const juce::Colour popup { 0xff141313 };       // popup background
const juce::Colour openOutline { 0xffa5a299 }; // outline of a box whose popup is open; a lit row's label
// The knobs' position arcs (UI_SPEC section 6): the track, and the lit part from dark bronze
// to bright gold.
const juce::Colour arcTrack { 0xff1c1a18 };
const juce::Colour arcDark { 0xff5a4a36 };
const juce::Colour arcBright { 0xffecc88c };
// The knob (UI_SPEC section 6, "The knob"), lit from the top left: its body's gradient, light
// to dark; its rim's gradient, at 0, 0.06, 0.14, 0.5, 0.8 and 1 along the same line; its
// pointer, and the pointer's shadow (black at alpha 0.48).
const juce::Colour knobBodyLight { 0xff555555 };
const juce::Colour knobBodyDark { 0xff191919 };
const juce::Colour knobRim[] { juce::Colour (0xff969696), juce::Colour (0xff606060), juce::Colour (0xff3c3c3c),
                               juce::Colour (0xff1a1a1a), juce::Colour (0xff060606), juce::Colour (0xff000000) };
const juce::Colour knobPointer { 0xffb8b8b8 };
const juce::Colour knobPointerShadow { (juce::uint8) 0, (juce::uint8) 0, (juce::uint8) 0, 0.48f };
// The hi-hat's pedal (UI_SPEC section 11, "The pedal"): its lines and highlights, its far side
// 0.55 x the lines (the reference's BGR (118, 121, 127) and (170, 173, 178)).
const juce::Colour pedalLine { 0xff7f7976 };
const juce::Colour pedalHighlight { 0xffb2adaa };
// A lit row (UI_SPEC section 10): its label is openOutline, its boxes bronze. The wireframe
// cymbal's colours are in CymbalModel.h (UI_SPEC section 11), the hi-hat's clutch and rod's too.
} // namespace palette

// Font sizes and letter spacing for labels and values (UI_SPEC section 4: the labels; values use
// the same font, section 4, last line).
constexpr float kHeaderSize = 17.1f;
constexpr float kRowSize = 15.6f;
constexpr float kBoxValueSpacing = 3.2f;   // dropdown boxes (Cymbalis's CYMBAL and MIDI CHANNEL)
constexpr float kBoxValueLeft = 12.0f;     // a box value's ink inset when it does not sit centred
constexpr float kStickValueSpacing = 2.0f; // stick boxes
constexpr float kNoteValueSpacing = 1.0f;  // note boxes
constexpr float kPopupSpacing = 2.5f;

// The page's typeface, given by the owner (Calibri Light, or Carlito Regular standing in: UI_SPEC
// section 1), and its em size per unit of JUCE font height.
class Fonts
{
public:
    juce::Typeface::Ptr typeface;

    // Em size per unit of JUCE font height for this typeface. JUCE's "points" are the em
    // size with CoreText but the ascent with FreeType, so it is measured (setTypeface): the ink
    // height of "H" against the font's cap height (OS/2 table).
    float emPerHeight = 2048.0f / 2500.0f;

    // The typeface made from a TrueType/OpenType file's data, and emPerHeight measured from it
    // (kept as it is if the data has no cap height). Null data or a typeface JUCE cannot make: no
    // typeface (JUCE's default font).
    void setTypeface (juce::Typeface::Ptr made, const char* fontData, int size);

    // The UI font at `sizePx` (em size, design units) with `spacingPx` of letter spacing.
    juce::Font font (float sizePx, float spacingPx = 0.0f) const;
};

// Tight ink bounds of `text` set on a baseline at y = 0.
juce::Rectangle<float> inkBounds (const juce::Font& font, const juce::String& text);

// Draws `text` so that its ink starts at `inkTopLeft`.
void drawInkText (juce::Graphics& g, const juce::Font& font, const juce::String& text, juce::Point<float> inkTopLeft,
                  juce::Colour colour);

// Draws `text` with its ink centred on `centre`.
void drawInkTextCentred (juce::Graphics& g, const juce::Font& font, const juce::String& text,
                         juce::Point<float> centre, juce::Colour colour);

// Baseline that centres capital letters vertically in `area`.
float capBaseline (const juce::Font& f, juce::Rectangle<float> area);

// `text` centred in `area`: horizontally by its ink, vertically by the capital height.
void drawValue (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area,
                juce::Colour c);

// `text` at the left of `area` (its ink from area's left edge), vertically by the capital height.
void drawValueLeft (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area,
                    juce::Colour c);

// A dropdown box's arrow, 13 x 9, its top left corner at `topLeft`.
void drawTriangle (juce::Graphics& g, juce::Point<float> topLeft);

// A box's outline, 2 units inside `r`.
void drawBoxOutline (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c);

// The dash an empty box shows.
extern const juce::String emDash;

// "C3 60" style note naming (Logic/Ableton: 60 = C3). Empty name for -1 (unassigned).
juce::String noteName (int note);

} // namespace cymbalis::ui
