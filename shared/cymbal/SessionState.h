#pragma once

// The cymbal settings a session saves (docs/INSTRUMENT.md; docs/UI_SPEC.md section 9), as plain data:
// the chosen preset, the MIDI channel, the pedal CC, the notes, the sticks, the sizzle chain switches
// and, with CYMBALIS_TUNING, each preset's tuning. None of them is a host parameter.
//
// capture() reads them from an instrument and its note map, apply() sets them. toAttributes() gives
// them as the named text values Cymbalis saves (the attributes of its session's Session element, in
// their order, with their names and values: preset, midiChannel, pedalCc, note_..., stick_...,
// chain_...); fromAttributes() reads such values back, with the same fall-backs as ever: a missing
// value takes its default, a session naming a former preset (kFormerPresets: smoke_flat_ride) opens on
// the preset in its place with the old one's notes and sticks, and a preset id the plugin does not
// know (konstan, DARK CRASH 18", removed) opens on the first preset, its sticks and chain switch
// passed over and the shared notes kept. The owner writes and reads the text (Cymbalis: XML), and the
// tuning (Cymbalis: as tuning files, tuning::toJson / fromJson, only where they differ from the bake).
//
// Part of the cymbal instrument layer (shared/cymbal): plain C++, no JUCE.

#include "CymbalInstrument.h"
#include "NoteMap.h"
#include "SlotTable.h"

#include <array>
#include <optional>
#include <string>
#include <vector>

namespace cymbalis
{

struct SessionAttribute
{
    std::string name, value;
};
using SessionAttributes = std::vector<SessionAttribute>;

struct SessionState
{
    int preset = 0; // kPresets
    int midiChannel = kDefaultMidiChannel;
    int pedalCc = kDefaultPedalCc;
    std::array<std::array<int, kNumSlots>, kNumNoteSets> notes {};  // per note set (noteSet) and row
    std::array<std::array<Stick, kNumSlots>, kNumPresets> sticks {}; // per preset and row (rows with a choice)
    std::array<bool, kNumPresets> chainOn {};                        // per preset with a sizzle chain
#if CYMBALIS_TUNING
    // Per preset with a bake, and per part (partCount; part 0 for a preset with one bake): its tuning.
    // capture() gives every one; apply() sets each one given and takes the others back to their bake's
    // values. On the heap (kNumPresets entries): every part of every preset is about 0.6 MB, more than a
    // thread's stack holds on macOS (512 KB), and hosts may save and load a session on any thread.
    using PartTunings = std::array<std::optional<Tuning>, kMaxParts>;
    std::vector<PartTunings> tuning = std::vector<PartTunings> ((std::size_t) kNumPresets);
#endif
};

namespace session
{

// The instrument's and note map's settings. Off the audio thread.
SessionState capture (const CymbalInstrument& instrument, const NoteMap& noteMap);

// Sets them, through the setters (which keep values in range), in this order: MIDI channel, pedal CC,
// notes, sticks, chain switches, preset, then (CYMBALIS_TUNING) every preset's tuning, part by part.
// Off the audio thread; safe while it plays.
void apply (const SessionState& state, CymbalInstrument& instrument, NoteMap& noteMap);

// The settings as Cymbalis saves them (the tuning aside): every attribute, in order.
SessionAttributes toAttributes (const SessionState& state);

// The settings from saved attributes (the first of a name counts), with the fall-backs above. The
// tuning is left empty.
SessionState fromAttributes (const SessionAttributes& attributes);

// Session keys: a row's note in a preset (note_BELL ..., shared by the cymbals; note_hihat_BOW for a
// preset with notes of its own) and a row's stick in a preset (stick_BELL ... for 20" MEDIUM NOVA
// RIDE, the keys it had before the other presets had a choice; stick_stine_flat_ride_BELL for the
// others).
std::string noteKey (int preset, int slot);
std::string stickKey (int preset, int slot);

} // namespace session
} // namespace cymbalis
