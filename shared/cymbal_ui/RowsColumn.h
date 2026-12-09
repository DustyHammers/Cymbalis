#pragma once

// The rows column (docs/UI_SPEC.md section 3; docs/CYMBAL_PAGE.md): the STICK ARTICULATION and MIDI NOTE
// headers, the selected cymbal's rows (label, stick box, note box; lit while their hit flashes), the
// hi-hat's PEDAL row, and the two Blend Position knobs with their headers and end labels (hidden on a
// cymbal without them, the hi-hat). Its menus (the note menu, the stick popup, the pedal's CC grid)
// open in the owner's popup layer (CymbalPageModel::showPopup).

#include "PageWidgets.h"

#include <array>
#include <functional>
#include <memory>

namespace cymbalis::ui
{

class RowsColumn final : public KnobGroup
{
public:
    RowsColumn (CymbalPageModel& model, const Fonts& fonts);

    // Its size, design units: from just left of the row labels (x 1196 on the reference page) to the
    // page's right edge, from just above the headers (y 98) to below BLEND POSITION 2's end labels.
    static constexpr int designWidth = 344, designHeight = 896;
    // Its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3), where Cymbalis
    // places it (PageGroup).
    static juce::Point<int> frameOrigin() { return { 1192, 88 }; }

    // The preset's rows (the hi-hat has two, 20" THIN FLAT RIDE six, placed by its row tops; the
    // others' boxes are hidden), its Blend Position knobs (where they move the rows: not on the
    // hi-hat, where they are hidden and their parameters keep their values) and its PEDAL row.
    void showPreset (int preset);
    // Lights a row's boxes and label, or not (the hit display).
    void setRowLit (int slot, bool lit);

    // Whether a row is lit, read when its label is drawn (the hit display's state).
    std::function<bool (int slot)> rowLit;
    // Called after the column changed a note, a stick, the pedal's CC or MIDI learn.
    std::function<void()> onChanged;

    NoteBox& noteBox (int slot) { return *noteBoxes[(size_t) slot]; }
    StickBox& stickBox (int slot) { return *stickBoxes[(size_t) slot]; }
    PedalBox& pedalBox() noexcept { return pedalCcBox; }

    void paint (juce::Graphics& g) override;

private:
    void openNoteMenu (int slot);
    void openStickMenu (int slot);
    void openPedalMenu();
    void changed();
    juce::Rectangle<int> rowLabelArea (int slot) const; // a row's label, which the hit display lights

    std::array<std::unique_ptr<NoteBox>, kNumSlots> noteBoxes;
    std::array<std::unique_ptr<StickBox>, kNumSlots> stickBoxes;
    PedalBox pedalCcBox;
};

} // namespace cymbalis::ui
