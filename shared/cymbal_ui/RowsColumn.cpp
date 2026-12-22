#include "RowsColumn.h"

namespace cymbalis::ui
{

namespace
{
// Page units (UI_SPEC section 3), drawn through PageGroup's translation.

// Row box tops (BELL, BOW, EDGE, BELL2, BOW2; the sixth, RIM, not on a five-row preset), UI_SPEC
// section 3. Since 2026-12-21 74 apart (80 until then), so that the rows and the CC row under them (the hi-hat's
// PEDAL, the others' CHOKE, at 510) are evenly spaced (the owner: "all evenly spaced with each other").
constexpr int kRowStep = 74, kSlotOrderStep = 64;
constexpr std::array<int, kNumSlots> kRowTop { 140, 214, 288, 362, 436, 0 };
// A preset with the sixth row (20" THIN FLAT RIDE, which has no BELL2 row, since 2026-12-19): its five
// rows in the five's places, EDGE last: CENTER 140, BOW 214, BOW2 288, RIM 362, EDGE 436 (80 apart until
// 2026-12-21; six rows 64 apart, CENTER 140, BOW 204, EDGE 268, RIM 332, CENTER2 396, BOW2 460, from 2026-12-05).
constexpr std::array<int, kNumSlots> kRimRowTop { 140, 214, 436, 0, 288, 362 };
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
// whatever its row count; else with RIM where it has the sixth row (rowPlays), five otherwise.
int rowTop (int preset, int slot) noexcept
{
    if (kPresets[(size_t) preset].rowsInSlotOrder)
        return kSlotOrderRowTop[(size_t) slot];
    return (rowPlays (preset, kRimSlot) ? kRimRowTop : kRowTop)[(size_t) slot];
}
// The CC row's box top: a row step below the preset's last row.
int ccRowTop (int preset) noexcept
{
    int last = 0;
    for (int s = 0; s < kNumSlots; ++s)
        if (rowPlays (preset, s))
            last = std::max (last, rowTop (preset, s));
    return last + (kPresets[(size_t) preset].rowsInSlotOrder ? kSlotOrderStep : kRowStep);
}
// The CC row (UI_SPEC section 3): the hi-hat's PEDAL, the CHOKE on a preset with one (decision 46): its label and
// its box, drawn like a row's label and stick box, one row step below the preset's last row (ccRowTop): 510 under
// five rows (BOW2 or EDGE at 436), clear of LEVEL's header (y 573); in slot order 64 below the last; on a preset
// with fewer rows, a step below its last.
const juce::Rectangle<int> kPedalBox (1265, 510, 99, 25);
constexpr float kPedalLabelBelowTop = 7.0f;
constexpr float kPedalLabelSpacing = 3.0f;
constexpr int kPedalMenuLeft = 1196; // its grid's left: the right column's, clear of the cymbal area

// LEVEL (the Volume knob; its host parameter is still named Volume) and PAN below the rows, their
// headers centred over them. Since 2026-12-17 they are here, in the places the Blend Position knobs
// had (LEVEL 28 lower), which are in the knob row.
std::vector<KnobGroup::Spec> levelAndPan()
{
    using Id = CymbalPageModel::KnobId;
    return {
        { Id::volume, { 1349.0f, 670.0f }, "LEVEL", { 0.0f, 573.0f }, true, 3.40f, palette::label, false },
        { Id::pan, { 1350.0f, 881.0f }, "PAN", { 0.0f, 783.0f }, true, 3.40f, palette::label, true },
    };
}
} // namespace

RowsColumn::RowsColumn (CymbalPageModel& m, const Fonts& f) : KnobGroup (m, f, frameOrigin(), levelAndPan()), pedalCcBox (f), chokeCcBox (f)
{
    // The hi-hat's PEDAL row: shown on a preset with a pedal (showPreset).
    pedalCcBox.setBounds (fromPage (kPedalBox));
    pedalCcBox.onClick = [this] { openPedalMenu(); };
    addChildComponent (pedalCcBox);
    // The CHOKE row (decision 46): in the PEDAL row's place on every preset with a choke (presetHasChoke), its CC box
    // drawn as the pedal's.
    chokeCcBox.setBounds (fromPage (kPedalBox));
    chokeCcBox.onClick = [this] { openChokeMenu(); };
    addChildComponent (chokeCcBox);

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
    pedalCcBox.setBounds (fromPage (kPedalBox.withY (ccRowTop (preset))));
    chokeCcBox.setBounds (fromPage (kPedalBox.withY (ccRowTop (preset))));
    pedalCcBox.setVisible (info.pedal);
    chokeCcBox.setVisible (presetHasChoke (preset));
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

    header ("ARTICULATION", 1201.0f, 98.0f, 3.29f, palette::label); // STICK ARTICULATION until 2026-12-19 (the owner)
    header ("MIDI NOTE", 1424.0f, 98.0f, 3.00f, palette::label);

    // LEVEL's and PAN's headers, and their marks: - and + under LEVEL, L and R under PAN (on every preset).
    paintKnobHeaders (g);
    paintKnobEnds (g, 0);
    paintKnobEnds (g, 1, "L", "R");

    const int presetIndex = model.presetIndex();
    const auto& preset = kPresets[(size_t) presetIndex];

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
        drawInkText (g, fonts.font (kRowSize, kPedalLabelSpacing), "PEDAL", { 1201.0f, (float) ccRowTop (presetIndex) + kPedalLabelBelowTop },
                     palette::secondary);
    // The CHOKE row, in the same place on a preset with a choke: its label, drawn as PEDAL's.
    if (presetHasChoke (presetIndex))
        drawInkText (g, fonts.font (kRowSize, kPedalLabelSpacing), "CHOKE", { 1201.0f, (float) ccRowTop (presetIndex) + kPedalLabelBelowTop },
                     palette::secondary);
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
// below the PEDAL box (336 x 400: y 538 to 938, to x 1532, over LEVEL and PAN while it is open),
// clear of the cymbal area.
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
    const auto b = fromPage ({ kPedalMenuLeft, ccRowTop (model.presetIndex()) + kPedalBox.getHeight() + 3, w, h });
    pedalCcBox.setOpen (true);
    model.showPopup (std::move (panel), *this, b, [this] { pedalCcBox.setOpen (false); });
}

// The CHOKE's CC, 1-127: the same grid in the same place as the pedal's.
void RowsColumn::openChokeMenu()
{
    juce::StringArray items;
    for (int c = 1; c <= 127; ++c)
        items.add (juce::String (c));
    auto panel = std::make_unique<PopupPanel> (fonts, items, model.chokeCc() - 1, 8, juce::Point<int> { 40, 24 });
    panel->onChoose = [this] (int i) {
        model.setChokeCc (i + 1);
        model.closePopup();
        changed();
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    const auto b = fromPage ({ kPedalMenuLeft, ccRowTop (model.presetIndex()) + kPedalBox.getHeight() + 3, w, h });
    chokeCcBox.setOpen (true);
    model.showPopup (std::move (panel), *this, b, [this] { chokeCcBox.setOpen (false); });
}

} // namespace cymbalis::ui
