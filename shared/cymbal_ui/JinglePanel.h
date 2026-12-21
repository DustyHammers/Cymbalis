#pragma once

// The JINGLES panel on the cymbal page (docs/UI_SPEC.md section 3, "JINGLES"; approved by the owner on 2026-12-21
// from the project session's mockup JINGLES_A_top_view.png, option A): under VELOCITY MAP, on a preset whose parts
// carry jingle rings (shared/cymbal/Jingles.h; today 20" 13" 9" PRIMAL STACK's china and hats). Its header, the ring
// drawn flat, seen from above (lit while any of the preset's rings is on), and a row per ring: the piece's name and a
// short OFF / ON slide in the style of Modalis's SNARES switch (the owner, 2026-12-21), which sets that ring's switch, the same one as the TUNING page's JINGLES group (each sets and shows
// the other's).

#include "PageWidgets.h"

#include <array>

namespace cymbalis::ui
{

class JinglePanel final : public PageGroup
{
public:
    JinglePanel (CymbalPageModel& model, const Fonts& fonts);
    ~JinglePanel() override;

    // Its size, design units, and its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3), where
    // Cymbalis places it (PageGroup): x 44 .. 356, y 584 .. 894, under VELOCITY MAP.
    static constexpr int designWidth = 312, designHeight = 310;
    static juce::Point<int> frameOrigin() { return { 44, 584 }; }

    static constexpr int kMaxRings = 2;

    // The preset's rings and their switches as the model has them now (the page's timer): repaints on a change.
    void update (int preset);

    void paint (juce::Graphics& g) override;

    // A ring's switch, a short two-position slide in the style of Modalis's SNARES switch (its TUNING page's TuneRow,
    // Format::onOff): a rounded track, bronze up to the thumb, the thumb at the left (OFF) or the right (ON), OFF and
    // ON under its ends. A click flips it; a drag past the middle sets the side it ends on (onChange with the new side).
    class Switch final : public juce::Component
    {
    public:
        static constexpr float kTrack = 96.0f, kThumb = 7.0f; // Modalis's switchWidth and kThumbRadius

        explicit Switch (const Fonts& f);
        void setOn (bool o);
        bool isOn() const noexcept { return on; }
        std::function<void (bool)> onChange;

        void paint (juce::Graphics& g) override;
        void mouseEnter (const juce::MouseEvent&) override { repaint(); }
        void mouseExit (const juce::MouseEvent&) override { repaint(); }
        void mouseDown (const juce::MouseEvent&) override { repaint(); }
        void mouseUp (const juce::MouseEvent& e) override;

    private:
        const Fonts& fonts;
        bool on = false;
    };

    // Ring r's switch (for tests and tools).
    Switch& ringSwitch (int r) { return *switches[(size_t) r]; }
    int numRings() const noexcept { return rings; }

private:
    CymbalPageModel& model;
    const Fonts& fonts;
    int preset = -1;
    int rings = 0;
    std::array<juce::String, kMaxRings> names;
    std::array<bool, kMaxRings> on {};
    std::array<std::unique_ptr<Switch>, kMaxRings> switches;
};

} // namespace cymbalis::ui
