#pragma once

// The cymbal page (docs/CYMBAL_PAGE.md): the selected cymbal's page, as groups the owner places on its own
// page: the cymbal area (CymbalView, with the hit display), the hi-hat's pedal, the rows column and the
// knob row. It reads and changes the selected cymbal through a CymbalPageModel, on the message thread
// only, and keeps its groups up to date on the owner's timer (refresh). The owner provides the fonts,
// the cymbal area's backdrop and the layer its popups open in (the model).

#include "CymbalView.h"
#include "HiHatPedal.h"
#include "HitDisplay.h"
#include "JinglePanel.h"
#include "SizzlePanel.h"
#include "KnobRow.h"
#include "RowsColumn.h"

#include <array>
#include <memory>

namespace cymbalis::ui
{

class CymbalPage
{
public:
    // `cymbalBackdrop`: what the cymbal area is drawn over, at its design size (CymbalView). Hits
    // from before the page was made are not shown.
    CymbalPage (CymbalPageModel& model, const Fonts& fonts, const juce::Image& cymbalBackdrop);
    ~CymbalPage();

    // The groups, for the owner to add to its page and place (each group's design size and its
    // place on the reference page are its designWidth, designHeight and frameOrigin()). The page
    // sets their visibility (refresh, setShown).
    CymbalView& cymbal() noexcept { return *cymbalView; }
    HiHatPedal& pedal() noexcept { return pedalDrawing; }
    RowsColumn& rows() noexcept { return rowsColumn; }
    KnobRow& knobs() noexcept { return knobRow; }
    JinglePanel& jingles() noexcept { return jinglePanel; } // on a preset with jingle rings
    SizzlePanel& sizzle() noexcept { return sizzlePanel; }  // on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 22" RAVEN

    // On the owner's timer (30 Hz in Cymbalis): the selected cymbal's hits, and while the page shows,
    // its preset, notes, the hi-hat's opening and pedal CC, the sizzle chain, the sticks and the MIDI
    // learn pulse. Hits are taken while the page is hidden too, so that the model's queue never fills,
    // and dropped. A preset changed while the page is hidden is shown, and its cymbal built, when the
    // page shows again: a page that is never shown never builds a cymbal.
    void refresh();

    // Shows or hides the page's groups (Cymbalis's TUNING page hides them). While hidden the cymbal
    // and its drawing stop and its hits are dropped; shown again, it shows the preset as it is now, at
    // rest (no hit replayed). The owner calls refresh() after showing it.
    void setShown (bool shown);
    bool isShown() const noexcept { return shown; }

    // Hides the cymbal area alone while something covers it (the VELOCITY MAP's window): its drawing stops and
    // its hits are dropped (the model still hands them out), the rows, knobs and pedal stay. Uncovered, the
    // cymbal shows at rest.
    void setCymbalCovered (bool covered);

    // A mouse click anywhere on the owner's page (with no popup open) ends MIDI learn, unless it is
    // on the learning row's note box.
    void clicked (const juce::Component* target);

private:
    void showPreset (int preset, const juce::String& error);
    void applyVisibility();

    CymbalPageModel& model;
    std::unique_ptr<CymbalView> cymbalView;
    std::unique_ptr<HitTracker> hitTracker;
    HiHatPedal pedalDrawing;
    RowsColumn rowsColumn;
    KnobRow knobRow;
    JinglePanel jinglePanel;
    SizzlePanel sizzlePanel;

    bool shown = true;
    bool cymbalCovered = false;
    int shownPreset = -1;
    juce::String shownError;
    std::array<int, kNumSlots> shownNotes {};
    std::array<int, kNumSlots> shownSticks {};
    int shownPedalCc = -1;
    int shownChokeCc = -1;
    float shownOpening = -1.0f; // the pedal's opening the hats and the pedal show
    // The sizzle chain's envelope as the cymbal shows it (smoothed: a rise at once, a fall with a
    // 60 ms release, at most 1.5), and when it was last read.
    float chainEnvelope = 0.0f;
    double chainReadMs = 0.0;
    std::array<float, CymbalView::kMaxJingleRings * wire::kJinglePairs> jingleShakes {}; // the jingle rings' shakes, smoothed
    double jingleReadMs = 0.0;
    int shownLearn = -1;
    double learnStartMs = 0.0;
};

} // namespace cymbalis::ui
