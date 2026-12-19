#pragma once

// The knob row (docs/UI_SPEC.md sections 3 and 6; docs/CYMBAL_PAGE.md): the two Blend Position knobs under
// the cymbal, each with its header centred over it and its end rows under it (Velocity Sensitivity, at their
// left, is the VELOCITY MAP window's slider since 2026-12-19). A Blend Position knob is hidden
// on a preset without it (showPreset), its header and end rows with it, and its place stays empty.

#include "PageWidgets.h"

namespace cymbalis::ui
{

class KnobRow final : public KnobGroup
{
public:
    KnobRow (CymbalPageModel& model, const Fonts& fonts);

    // Its size, design units: from left of where VELOCITY SENSITIVITY's header was to right of BLEND POSITION 2's
    // EDGE, from below the bottom row's divider (y 757 on the reference page) to below the end marks.
    static constexpr int designWidth = 840, designHeight = 224;
    // Its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3), where Cymbalis
    // places it (PageGroup).
    static juce::Point<int> frameOrigin() { return { 344, 760 }; }

    // The preset's Blend Position knobs: BLEND POSITION 1 where it moves the rows (blendKnobs),
    // BLEND POSITION 2 where it swells them (swellKnob). Hidden, their parameters keep their values.
    void showPreset (int preset);

    void paint (juce::Graphics& g) override;
};

} // namespace cymbalis::ui
