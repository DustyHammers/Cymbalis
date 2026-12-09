#pragma once

// The hi-hat's pedal (docs/UI_SPEC.md section 11, "The pedal"; the approved reference is
// hihat_pedal in docs/ui/wireframe_reference.py): a side-profile wireframe in the editor's left
// column, shown on the hi-hat only. Its footboard's toe rises with the pedal's smoothed opening
// (4 degrees closed, 20 open). It is not joined to the cymbals and takes no clicks.

#include <juce_gui_basics/juce_gui_basics.h>

namespace cymbalis::ui
{

class HiHatPedal final : public juce::Component
{
public:
    HiHatPedal();

    // Its size, design units: the drawing at any opening (base plate from x0 - 6 = 52 to 271.1,
    // the sprocket's top at 598.6, the base plate's bottom at y0 = 735; at 0.745 of its old size
    // since 2026-12-05, when it reached 346 and 552) and about half a line around it. Cymbalis
    // places it at 48,594.
    static constexpr int designWidth = 228, designHeight = 146;
    // The drawing's constants are in the 1536 x 1024 page's design units; this is the pedal's top
    // left corner there, wherever the owner places the pedal.
    static juce::Point<int> frameOrigin() { return { 48, 594 }; }

    // 0 closed to 1 open; repaints its own area when it changes.
    void setOpening (float opening);
    float opening() const noexcept { return shown; }

    void paint (juce::Graphics& g) override;

private:
    float shown = 0.0f;
};

} // namespace cymbalis::ui
