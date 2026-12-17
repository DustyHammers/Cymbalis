#include "RowsColumn.h"

namespace cymbalis::ui
{

namespace
{
// Page units (UI_SPEC section 3), drawn through PageGroup's translation.

// Row box tops (BELL, BOW, EDGE, BELL2, BOW2; the sixth, RIM, not on a five-row preset), UI_SPEC
// section 3.
constexpr std::array<int, kNumSlots> kRowTop { 140, 220, 300, 380, 460, 0 };
// A preset with the sixth row (20" THIN FLAT RIDE, since 2026-12-05): its six rows 64 apart in the
// five's space, RIM fourth: CENTER 140, BOW 204, EDGE 268, RIM 332, CENTER2 396, BOW2 460.
constexpr std::array<int, kNumSlots> kSixRowTop { 140, 204, 268, 396, 460, 332 };
// A preset whose rows go in slot order (PresetInfo::rowsInSlotOrder): 64 apart from the first, however
// many it has (20" 13" 9" PRIMAL STACK's six, 2026-12-13; each CHIME STACK's four, 2026-12-14).
constexpr std::array<int, kNumSlots> kSlotOrderRowTop { 140, 204, 268, 332, 396, 460 };
// Two-line labels (PresetInfo::twoLineLabels): each line's ink top below its row's box top.
constexpr float kTwoLineFirstBelowTop = -1.0f;
constexpr float kTwoLineSecondBelowTop = 16.0f;
// A row label's ink top below its box top (BELL's label at 148 for its box at 140); RIM's as BELL's.
constexpr std::array<float, kNumSlots> kRowLabelBelowTop { 8.0f, 8.0f, 7.0f, 7.0f, 8.0f, 8.0f };
constexpr std::array<float, kNumSlots> kRowLabelSpacing { 3.33f, 2.88f, 2.83f, 3.50f, 3.25f, 3.0f };
const juce::Rectangle<int> kStickBox (1265, 0, 99, 25);
const juce::Rectangle<int> kNoteBox (1424, 0, 66, 25);
// A row's box top in a preset: in slot order 64 apart where the preset says so (rowsInSlotOrder),
// whatever its row count; else six rows where it has the sixth (rowPlays), five otherwise.
int rowTop (int preset, int slot) noexcept
{
    if (kPresets[(size_t) preset].rowsInSlotOrder)
        return kSlotOrderRowTop[(size_t) slot];
    return (rowPlays (preset, kRimSlot) ? kSixRowTop : kRowTop)[(size_t) slot];
}
// The hi-hat's PEDAL row (UI_SPEC section 3), below its five rows (BOW2 at y 460, since 2026-11-29):
// its label and its box, drawn like a row's label and stick box.
const juce::Rectangle<int> kPedalBox (1265, 540, 99, 25);
constexpr float kPedalLabelY = 547.0f;
constexpr float kPedalLabelSpacing = 3.0f;
constexpr int kPedalMenuLeft = 1196; // its grid's left: the right column's, clear of the cymbal area

std::vector<KnobGroup::Spec> blendKnobs()
{
    using Id = CymbalPageModel::KnobId;
    return {
        { Id::blendPosition1, { 1349.0f, 642.0f }, "BLEND POSITION 1", { 1269.0f, 545.0f }, false, 3.18f, palette::label, false },
        { Id::blendPosition2, { 1350.0f, 881.0f }, "BLEND POSITION 2", { 1270.0f, 783.0f }, false, 2.98f, palette::label, false },
    };
}
} // namespace

RowsColumn::RowsColumn (CymbalPageModel& m, const Fonts& f) : KnobGroup (m, f, frameOrigin(), blendKnobs()), pedalCcBox (f)
{
    // The hi-hat's PEDAL row: shown on a preset with a pedal (showPreset).
    pedalCcBox.setBounds (fromPage (kPedalBox));
    pedalCcBox.onClick = [this] { openPedalMenu(); };
    addChildComponent (pedalCcBox);

    for (int s = 0; s < kNumSlots; ++s)
    {
        auto box = std::make_unique<NoteBox> (fonts);
        box->setBounds (fromPage (kNoteBox.withY (rowTop (model.presetIndex(), s)))); // showPreset places it per preset
        box->onNoteDragged = [this, s] (int n) {
            model.setSlotNote (s, n);
            changed();
        };
        box->onClick = [this, s] { openNoteMenu (s); };
        addAndMakeVisible (*box);
        noteBoxes[(size_t) s] = std::move (box);
    }

    for (int s = 0; s < kNumSlots; ++s)
    {
        auto box = std::make_unique<StickBox> (fonts);
        box->setBounds (fromPage (kStickBox.withY (rowTop (model.presetIndex(), s))));
        box->onClick = [this, s] { openStickMenu (s); };
        addAndMakeVisible (*box);
        stickBoxes[(size_t) s] = std::move (box);
    }
}

void RowsColumn::changed()
{
    if (onChanged)
        onChanged();
}

void RowsColumn::showPreset (int preset)
{
    const auto& info = kPresets[(size_t) preset];
    for (int s = 0; s < kNumSlots; ++s)
    {
        noteBoxes[(size_t) s]->setBounds (fromPage (kNoteBox.withY (rowTop (preset, s))));
        stickBoxes[(size_t) s]->setBounds (fromPage (kStickBox.withY (rowTop (preset, s))));
        noteBoxes[(size_t) s]->setVisible (rowPlays (preset, s));
        stickBoxes[(size_t) s]->setVisible (rowPlays (preset, s));
    }
    knob (0).setVisible (info.blendKnobs); // BLEND POSITION 1
    knob (1).setVisible (swellKnob (preset)); // BLEND POSITION 2 (EDGE SWELL)
    pedalCcBox.setVisible (info.pedal);
}

void RowsColumn::setRowLit (int slot, bool lit)
{
    noteBoxes[(size_t) slot]->setLit (lit);
    stickBoxes[(size_t) slot]->setLit (lit);
    repaint (rowLabelArea (slot));
}

juce::Rectangle<int> RowsColumn::rowLabelArea (int slot) const
{
    return fromPage ({ 1196, rowTop (model.presetIndex(), slot) - 2, 68, 29 });
}

void RowsColumn::paint (juce::Graphics& g)
{
    drawInPageUnits (g);
    const auto header = [this, &g] (const char* text, float x, float y, float spacing, juce::Colour c) {
        drawInkText (g, fonts.font (kHeaderSize, spacing), text, { x, y }, c);
    };
    const auto small = [this, &g] (const char* text, float x, float y, float spacing) {
        drawInkText (g, fonts.font (kRowSize, spacing), text, { x, y }, palette::secondary);
    };

    header ("STICK ARTICULATION", 1201.0f, 98.0f, 3.29f, palette::label);
    header ("MIDI NOTE", 1424.0f, 98.0f, 3.00f, palette::label);

    // The Blend Position knobs' headers, each hidden with its knob (BLEND POSITION 1 where blendKnobs is off,
    // BLEND POSITION 2 where swellKnob is false: the hi-hat, the stacks and chimes).
    paintKnobHeaders (g);

    // BLEND POSITION 1 runs from the preset's bell rows (BELL; CENTER on 20" THIN FLAT RIDE) to BOW.
    const int presetIndex = model.presetIndex();
    const auto& preset = kPresets[(size_t) presetIndex];
    if (preset.blendKnobs)
    {
        small (preset.blend1Left, 1249.0f, 720.0f, 3.33f);
        small ("BOW", 1409.0f, 720.0f, 2.88f);
    }
    // BLEND POSITION 2 runs from BOW to EDGE wherever it shows (swellKnob; the splashes too).
    if (swellKnob (presetIndex))
    {
        small ("BOW", 1249.0f, 958.0f, 2.88f);
        small ("EDGE", 1409.0f, 958.0f, 2.83f);
    }

    // The preset's row labels (SlotTable.h), drawn like the row's own.
    for (size_t s = 0; s < kSlots.size(); ++s)
    {
        if (! rowPlays (presetIndex, (int) s))
            continue; // a row the preset does not have
        const auto& ps = preset.slots[s];
        const float spacing = ps.label != nullptr ? ps.labelSpacing : kRowLabelSpacing[s];
        const bool lit = rowLit != nullptr && rowLit ((int) s);
        const auto colour = lit ? palette::openOutline : palette::secondary;
        const float top = (float) rowTop (presetIndex, (int) s);
        if (preset.twoLineLabels)
        {
            // The piece above the stroke, broken at the label's first space (within rowLabelArea).
            const juce::String label (rowLabel (presetIndex, (int) s));
            drawInkText (g, fonts.font (kRowSize, spacing), label.upToFirstOccurrenceOf (" ", false, false),
                         { 1201.0f, top + kTwoLineFirstBelowTop }, colour);
            drawInkText (g, fonts.font (kRowSize, spacing), label.fromFirstOccurrenceOf (" ", false, false),
                         { 1201.0f, top + kTwoLineSecondBelowTop }, colour);
        }
        else
            drawInkText (g, fonts.font (kRowSize, spacing), rowLabel (presetIndex, (int) s),
                         { 1201.0f, top + kRowLabelBelowTop[s] }, colour);
    }
    // The hi-hat's PEDAL row, below its rows: its label, drawn like theirs (it plays no hit).
    if (preset.pedal)
        drawInkText (g, fonts.font (kRowSize, kPedalLabelSpacing), "PEDAL", { 1201.0f, kPedalLabelY }, palette::secondary);
}

// MIDI LEARN, RESET DEFAULT, NONE and the note list, right-aligned below the note box.
void RowsColumn::openNoteMenu (int slot)
{
    auto menu = std::make_unique<NoteMenu> (fonts, model.slotNote (slot));
    menu->onAction = [this, slot] (int action) {
        model.closePopup();
        if (action == NoteMenu::learn)
            model.startMidiLearn (slot);
        else
        {
            model.cancelMidiLearn();
            model.setSlotNote (slot, action == NoteMenu::resetDefault ? defaultNote (model.presetIndex(), slot) : -1);
        }
        changed();
    };
    menu->onNote = [this, slot] (int note) {
        model.closePopup();
        model.cancelMidiLearn();
        model.setSlotNote (slot, note);
        changed();
    };
    auto* box = noteBoxes[(size_t) slot].get();
    const int w = menu->getWidth(), h = menu->getHeight();
    const juce::Rectangle<int> b (box->getRight() - w, box->getBottom() + 3, w, h);
    box->setOpen (true);
    model.showPopup (std::move (menu), *this, b, [box] { box->setOpen (false); });
}

// TIP / SHOULDER below the stick box.
void RowsColumn::openStickMenu (int slot)
{
    const int current = model.slotStick (slot) == Stick::shoulder ? 1 : 0;
    auto panel = std::make_unique<PopupPanel> (fonts, juce::StringArray { "TIP", "SHOULDER" }, current, 1,
                                               juce::Point<int> { 130, 32 });
    panel->onChoose = [this, slot] (int i) {
        model.closePopup();
        model.setSlotStick (slot, i == 0 ? Stick::tip : Stick::shoulder);
        changed();
    };
    auto* box = stickBoxes[(size_t) slot].get();
    const juce::Rectangle<int> b (box->getX(), box->getBottom() + 3, panel->getWidth(), panel->getHeight());
    box->setOpen (true);
    model.showPopup (std::move (panel), *this, b, [box] { box->setOpen (false); });
}

// The pedal's CC, 1-127: a grid drawn like the MIDI CHANNEL box's, 8 a row (16 rows, the last
// short) of items 40 x 24, so that it fits the right column: from x 1196 (the rows' labels), just
// below the PEDAL box (336 x 400: y 568 to 968, to x 1532, over the hidden blend knobs' area), clear
// of the cymbal area.
void RowsColumn::openPedalMenu()
{
    juce::StringArray items;
    for (int c = 1; c <= 127; ++c)
        items.add (juce::String (c));
    auto panel = std::make_unique<PopupPanel> (fonts, items, model.pedalCc() - 1, 8, juce::Point<int> { 40, 24 });
    panel->onChoose = [this] (int i) {
        model.setPedalCc (i + 1);
        model.closePopup();
        changed();
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    const auto b = fromPage ({ kPedalMenuLeft, kPedalBox.getBottom() + 3, w, h });
    pedalCcBox.setOpen (true);
    model.showPopup (std::move (panel), *this, b, [this] { pedalCcBox.setOpen (false); });
}

} // namespace cymbalis::ui
