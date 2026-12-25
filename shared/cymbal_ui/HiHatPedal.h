#pragma once

// The hi-hat's pedal (docs/UI_SPEC.md section 11, "The pedal"): a remote (cable) pedal, Modalis's KIT page model
// (HiHatPedalModel.h), drawn as a wireframe in the editor's left column from one fixed view, its right side a little
// from above (the owner, 2026-12-25, mockup B; until then the reference's hihat_pedal, a pedal with its posts, at
// 228 x 146 from 48,594). Shown on the presets with a pedal only. Its footboard's toe rises with the pedal's smoothed opening
// (8 degrees closed, 17 open) and the crank, link and pulley follow it. It is not joined to the cymbals and takes no
// clicks.

#include <juce_gui_basics/juce_gui_basics.h>

namespace cymbalis::ui
{

class HiHatPedal final : public juce::Component
{
public:
    HiHatPedal();

    // Its size, design units: the drawing at any opening, 320 wide (the model at kInch units an inch) and 2 around it.
    static constexpr int designWidth = 324, designHeight = 125;
    // The drawing's scale: design units an inch of the model.
    static constexpr double kInch = 320.0 / 16.6502;
    // Where the drawing's ink sits in the component: its left edge (the heel's end cap) at x 2, and the closed
    // drawing's vertical centre at y closedMidY(), about 72.6 (an owner centres the pedal at rest; the toe rises above it).
    static constexpr float kInkLeft = 2.0f;
    static float closedMidY();
    // Its top left corner on Cymbalis's page (1536 x 1024 design units): the ink's left edge on the left column's
    // (x 61, the CYMBAL box's and VELOCITY MAP's), the pedal at rest centred between VELOCITY MAP's bottom (562) and
    // the DHammers logo's top (the owner, 2026-12-25). Another owner places it where it likes (Modalis: its CYMBAL
    // tab's left column the same way).
    static constexpr int kFrameTop = 674;
    static juce::Point<int> frameOrigin() { return { 59, kFrameTop }; }

    // 0 closed to 1 open; repaints its own area when it changes.
    void setOpening (float opening);
    float opening() const noexcept { return shown; }

    void paint (juce::Graphics& g) override;

private:
    float shown = 0.0f;
};

} // namespace cymbalis::ui
