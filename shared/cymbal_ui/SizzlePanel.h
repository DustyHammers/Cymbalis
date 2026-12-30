#pragma once

// The SIZZLE panel on the cymbal page (docs/UI_SPEC.md section 3, "SIZZLE"; approved by the owner on 2026-12-21 from
// the project session's mockup SIZZLE_B5_long_sweep.png): under VELOCITY MAP, on 20" MEDIUM NOVA RIDE, 20" THIN FLAT
// RIDE, 22" RAVEN MEDIUM-THIN RIDE and (since 2026-12-30) 21" MEDIUM TURK RIDE only for now (kSizzlePanelPresets; the other presets with a chain keep it on the
// TUNING page only). Its header, the sizzler drawn from above with its chain, one strand of beads sweeping out from
// its clip, as a wireframe (dimmed while the chain is off), and a slide switch (SlideSwitch, as the JINGLES panel's)
// that sets the preset's chain switch, the same one as the TUNING page's SIZZLE CHAIN group (each sets and shows the
// other's).

#include "PageWidgets.h"

#include <array>
#include <vector>

namespace cymbalis::ui
{

// The presets whose cymbal page shows the SIZZLE panel (by id; a preset must also have a chain).
inline constexpr std::array<const char*, 4> kSizzlePanelPresets { "nova_ride", "stine_flat_ride", "raven", "medium_turk_ride_21" };
bool sizzlePanelFor (int preset) noexcept;

class SizzlePanel final : public PageGroup
{
public:
    SizzlePanel (CymbalPageModel& model, const Fonts& fonts);
    ~SizzlePanel() override;

    // Its size, design units, and its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3), where
    // Cymbalis places it (PageGroup): x 44 .. 356, y 584 .. 894, under VELOCITY MAP (the JINGLES panel's place; no
    // preset has both).
    static constexpr int designWidth = 312, designHeight = 310;
    static juce::Point<int> frameOrigin() { return { 44, 584 }; }

    // The chain's switch as the model has it now (the page's timer): repaints on a change.
    void update (int preset);

    SlideSwitch& chainSwitch() noexcept { return *slide; }

    void paint (juce::Graphics& g) override;

private:
    CymbalPageModel& model;
    const Fonts& fonts;
    int preset = -1;
    bool on = false;
    std::unique_ptr<SlideSwitch> slide;
    std::vector<juce::Point<float>> beads; // the strand's bead centres, page units, from the clip out
};

} // namespace cymbalis::ui
