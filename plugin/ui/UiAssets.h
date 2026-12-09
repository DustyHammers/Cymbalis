#pragma once

// Drawing resources for the editor (docs/UI_SPEC.md): the images and fonts, from BinaryData. The cymbal
// page's look and drawing helpers are shared/cymbal_ui/PageLook.h.

#include <juce_gui_basics/juce_gui_basics.h>

#include "PageLook.h"
#include "SlotTable.h"

#include <array>

namespace cymbalis::ui
{

// All coordinates are design units of the 1536 x 1024 artwork (UI_SPEC section 2).
constexpr int kDesignWidth = 1536;
constexpr int kDesignHeight = 1024;

// Cymbalis's colours beyond the cymbal page's palette (PageLook.h).
namespace palette
{
// The DHammers logo (UI_SPEC section 4): a vertical gradient over its ink.
const juce::Colour logoTop { 0xff8e7550 };
const juce::Colour logoBottom { 0xff4a3d2d };
} // namespace palette

// The images and the typefaces, loaded once from BinaryData: the UI typeface is the cymbal page's
// Fonts (typeface, emPerHeight, font()).
class Assets : public Fonts
{
public:
    Assets();

    juce::Image background; // CYMBALIS_Background_logo.png, logo included
    bool isCalibriLight = false; // false: Carlito Regular stands in

    // Pinyon Script, for the DHammers logo (PinyonScript-Regular.ttf), and its em size per
    // unit of JUCE font height: unitsPerEm / (hhea ascender - descender), the height JUCE
    // gives a typeface with CoreText and FreeType alike.
    juce::Typeface::Ptr logoTypeface;
    float logoEmPerHeight = 2048.0f / 2555.0f;

    // The logo font at `sizePx` (em size, design units).
    juce::Font logoFont (float sizePx) const;
};

} // namespace cymbalis::ui
