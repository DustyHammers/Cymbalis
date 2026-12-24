#pragma once

// Cymbalis's note map (docs/INSTRUMENT.md): which MIDI notes strike which rows of a CymbalInstrument,
// on which channel, the hi-hat pedal's CC, MIDI learn, and the stick chosen for each row of each
// preset. Cymbalis's own way of playing the instrument; another owner (Modalis) may map its notes its
// own way and call CymbalInstrument::strikeRow itself.
//
// The owner parses its MIDI and hands over note-ons (velocity above 0, on any channel) and control
// changes (any channel) during a block, between the instrument's beginBlock and endBlock.
//
// Part of the cymbal instrument layer (shared/cymbal): plain C++, no JUCE, nothing static.

#include "CymbalInstrument.h"
#include "SlotTable.h"

#include <array>
#include <atomic>

namespace cymbalis
{

class NoteMap
{
public:
    // Default notes (kSlots, the hi-hat's own), sticks (PresetSlot::defaultStick), channel 16, the pedal on CC 4 and the CHOKE on CC 1.
    explicit NoteMap (CymbalInstrument& instrument);
    NoteMap (const NoteMap&) = delete;
    NoteMap& operator= (const NoteMap&) = delete;

    // ---- any thread (settings; the audio thread reads them)
    int midiChannel() const noexcept { return channel.load(); }
    void setMidiChannel (int newChannel) noexcept; // 1..16

    // Note of a row in a preset, -1 = unassigned. The cymbals share their notes; a preset with notes of
    // its own (the hi-hat) keeps its own (noteSet).
    int slotNote (int preset, int slot) const noexcept { return notes[(std::size_t) noteSet (preset)][(std::size_t) slot].load(); }
    void setSlotNote (int preset, int slot, int note) noexcept; // -1..127

    // The hi-hat pedal's MIDI CC (1-127, default 1, the mod wheel), read on every MIDI channel (the notes
    // only on the selected one): its value / 127 is the hi-hat's openness, 0 closed.
    int pedalCc() const noexcept { return pedalController.load(); }
    void setPedalCc (int cc) noexcept;
    // The CHOKE's MIDI CC (1-127, default 1, the mod wheel; decision 46), read on every MIDI channel: its value is
    // the hand on the cymbal, 0 none.
    int chokeCc() const noexcept { return chokeController.load(); }
    void setChokeCc (int cc) noexcept;

    // The stick chosen for a row (TIP or SHOULDER) in a preset, where the preset offers a choice on it
    // (StickDisplay::choice). Each preset keeps its own choices.
    Stick slotStick (int preset, int slot) const noexcept { return (Stick) sticks[(std::size_t) preset][(std::size_t) slot].load(); }
    void setSlotStick (int preset, int slot, Stick stick) noexcept;
    // What a row's stick box shows in a preset (Stick::none: a dash) and whether it offers the choice.
    Stick shownStick (int preset, int slot) const noexcept;
    bool stickSelectable (int preset, int slot) const noexcept;

    // MIDI learn: the next note-on on the selected channel is assigned to this row of the chosen preset
    // (CymbalInstrument::presetIndex).
    void startMidiLearn (int slot) noexcept { learnSlot.store (slot); }
    void cancelMidiLearn() noexcept { learnSlot.store (-1); }
    int midiLearnSlot() const noexcept { return learnSlot.load(); }

    // ---- the audio thread, during a block of the instrument
    // At the start of the block's MIDI: takes the channel and pedal CC for the block.
    void beginBlock() noexcept;
    // A note-on (velocity 0..127, the owner having dropped note-ons of velocity 0) on MIDI channel
    // `midiChannel` (1..16) at sample `sample` of the block: on the selected channel, MIDI learn takes
    // it first; then every row of the playing preset's note set on this note strikes, in row order,
    // with its chosen stick.
    void noteOn (int midiChannel, int note, int velocity, int sample) noexcept;
    // A control change (controller and value 0..127) on any channel: the pedal, if it is the pedal CC, and the
    // CHOKE, if it is the choke's CC (the same CC may be both: only the hi-hats play the pedal, and they have no choke).
    void controlChange (int controller, int value, int sample) noexcept;

private:
    CymbalInstrument& instrument;
    std::atomic<int> channel { kDefaultMidiChannel };
    std::array<std::array<std::atomic<int>, kNumSlots>, kNumNoteSets> notes;
    std::atomic<int> pedalController { kDefaultPedalCc };
    std::atomic<int> chokeController { kDefaultChokeCc };
    std::array<std::array<std::atomic<int>, kNumSlots>, kNumPresets> sticks; // Stick
    std::atomic<int> learnSlot { -1 };
    int blockChannel = kDefaultMidiChannel; // the channel and pedal CC for the block (audio thread)
    int blockPedalCc = kDefaultPedalCc;
    int blockChokeCc = kDefaultChokeCc;
};

} // namespace cymbalis
