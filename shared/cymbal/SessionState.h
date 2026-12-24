#pragma once

// The cymbal settings a session saves (docs/INSTRUMENT.md; docs/UI_SPEC.md section 9), as plain data:
// the chosen preset, the MIDI channel, the pedal CC, the notes, the sticks, the sizzle chain switches, the
// jingle ring switches and, with CYMBALIS_TUNING, each preset's tuning. None of them is a host parameter.
//
// capture() reads them from an instrument and its note map, apply() sets them. toAttributes() gives
// them as the named text values Cymbalis saves (the attributes of its session's Session element, in
// their order, with their names and values: preset, midiChannel, pedalCc, note_..., stick_...,
// chain_..., jingles_..., velmap_...); fromAttributes() reads such values back, with the same fall-backs as ever: a missing
// value takes its default, a session naming a former preset (kFormerPresets: smoke_flat_ride) opens on
// the preset in its place with the old one's notes and sticks, and a preset id the plugin does not
// know (konstan, DARK CRASH 18", removed) opens on the first preset, its sticks and chain switch
// passed over and the shared notes kept. The owner writes and reads the text (Cymbalis: XML), and the
// tuning (Cymbalis: as tuning files, tuning::toJson / fromJson, only where they differ from the bake);
// a session naming a preset's former parts (FormerPart: PRIMAL STACK's five parts) loads its tuning into
// the parts in their place through formerParts() and fromFormerParts().
//
// Part of the cymbal instrument layer (shared/cymbal): plain C++, no JUCE.

#include "CymbalInstrument.h"
#include "NoteMap.h"
#include "SlotTable.h"

#include <array>
#include <optional>
#include <string>
#include <utility>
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
    int chokeCc = kDefaultChokeCc; // the CHOKE's CC (decision 46): written as chokeCc after pedalCc only when not 1
    std::array<std::array<int, kNumSlots>, kNumNoteSets> notes {};  // per note set (noteSet) and row
    std::array<std::array<Stick, kNumSlots>, kNumPresets> sticks {}; // per preset and row (rows with a choice)
    std::array<bool, kNumPresets> chainOn {};                        // per preset with a sizzle chain
    std::array<std::array<bool, 2>, kNumPresets> jinglesOn {};       // per preset and ring (CymbalInstrument::kMaxJingleRings; jingles_...)
    std::array<CymbalVelocityMap, kNumPresets> velocityMaps {};       // per preset (standard: none saved)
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

// ---- Parts a preset no longer has (docs/INSTRUMENT.md section 1.5; docs/PORT_MAP.md, live-engine decision 42)
//
// 20" 13" 9" PRIMAL STACK's china and hats were two parts each until 2026-12-14: a TIP part (china_tip,
// hats_tip) and an EDGE part (china_edge, hats_edge), each row on its part's EDGE entry. Each piece is one
// part now (china, hats), its EDGE row on the part's EDGE entry and its TIP row on its TIP entry. Sessions
// (a Tuning element per part) and tuning files (a parts list per piece, each row with its part and entry)
// saved before name the former parts; they load into the part in their place:
//   - the whole values (PITCH, NOISE LEVEL ...) and the entries no row plays, from the EDGE part's
//     (FormerPart::whole; the TUNING page wrote the piece's whole values to both parts alike);
//   - each former part's row: its articulation values and re-hit damping weight, moved from the entry it
//     played (EDGE) to the one that plays it now (EDGE; TIP for the TIP part's row).
struct FormerPart
{
    const char* preset;   // the preset's id
    const char* id;       // the former part's id in sessions and tuning files (china_tip)
    const char* now;      // the id of the part in its place (china)
    const char* entry;    // the bake entry its row played (EDGE)
    const char* nowEntry; // the entry of the part in its place that plays that row now (TIP)
    bool whole;           // the part in its place takes its whole values and other entries from this one
};

// The former parts of a preset's part, in order (none for most parts).
std::vector<FormerPart> formerParts (int preset, int part);

// The preset's former part `id`, or nullptr.
const FormerPart* formerPart (int preset, const std::string& id);

#if CYMBALIS_TUNING
// A former part's tuning as the owner read it: its tuning file (a session's Tuning element) read against the
// bake of the part in its place, with the articulation id of `entry` there taken as that of `nowEntry`, in its
// articulations and in its re-hit damping weights (formerArticulationIds; for the TIP parts: edge as tip).
struct FormerTuning
{
    FormerPart part;
    Tuning tuning;
};

// The articulation ids (as tuning files key them) a former part's file is read with: its row's entry's
// id in the bake of the part in its place, and the id it is taken as. Equal for an EDGE part.
std::pair<std::string, std::string> formerArticulationIds (const BakeData& bake, const FormerPart& part);

// The tuning of a part from its former parts' (bake: the part's bake), by the rule above; none when
// `read` is empty. A former part not read leaves its values at the bake's.
std::optional<Tuning> fromFormerParts (const BakeData& bake, const std::vector<FormerTuning>& read);
#endif

} // namespace session
} // namespace cymbalis
