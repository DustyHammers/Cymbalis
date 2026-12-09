#pragma once

// The knob row (docs/UI_SPEC.md sections 3 and 6; docs/CYMBAL_PAGE.md): Velocity Sensitivity, Volume and
// Pan under the cymbal, each with its header centred over it, the - and + marks under Velocity
// Sensitivity and Volume, and L and R under Pan.

#include "PageWidgets.h"

namespace cymbalis::ui
{

class KnobRow final : public KnobGroup
{
public:
    KnobRow (CymbalPageModel& model, const Fonts& fonts);

    // Its size, design units: from left of VELOCITY SENSITIVITY's header to right of Pan's R, from
    // below the bottom row's divider (y 757 on the reference page) to below the L and R marks.
    static constexpr int designWidth = 840, designHeight = 224;
    // Its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3), where Cymbalis
    // places it (PageGroup).
    static juce::Point<int> frameOrigin() { return { 344, 760 }; }

    void paint (juce::Graphics& g) override;
};

} // namespace cymbalis::ui
