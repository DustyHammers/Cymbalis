#pragma once

// The articulation rows (docs/UI_SPEC.md sections 7-8): five on every preset, and a sixth, the rim
// strike's, that only 20" THIN FLAT RIDE plays; and the twelve presets (UI_SPEC section 8,
// docs/PORT_MAP.md "Live-engine decisions"). Each preset maps every row to the bake entries it plays
// with TIP and with SHOULDER (by entry name in the preset's bake, tools/bake_preset.py or
// tools/bake_hihat.py), or to none, says how its stick box shows and, where it offers both sticks,
// which one a row starts with. A preset made of parts (20" 13" 9" PRIMAL STACK and the two CHIME STACKS;
// docs/PORT_MAP.md, live-engine decision 41) has a bake per part, and each row names its part.
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): plain C++, no JUCE. The
// wireframe shapes it points to are the cymbal page's data (shared/cymbal_ui/CymbalShapes.h, also plain C++).

#include "../cymbal_ui/CymbalShapes.h"

#include <array>

namespace cymbalis
{

enum class Blend
{
    none,
    bellToBow, // Blend Position 1: position 1.0 - 0.5 * blend_1
    bowToEdge  // Blend Position 2: EDGE SWELL's scale (rowSwell); the strike stays at 0.5 (since 2026-12-17)
};

// Stick choice of a row, per preset. Saved with the session; not a parameter.
enum class Stick
{
    none = -1, // no choice: a dash
    tip = 0,
    shoulder = 1
};

// One articulation row, the same in every preset.
struct SlotInfo
{
    const char* label;           // row label in the editor (unless the preset names the row), and its session key
    int defaultNote;             // MIDI note, -1 = unassigned
    Blend blend;
    double basePosition;         // 0 edge, 0.5 bow, 1 bell
};

constexpr int kNumSlots = 6;

// The rim strike's row (docs/PORT_MAP.md, "Rim strike"; live-engine decision 35): the sixth, after the
// five every preset has, so that their indices, notes and session keys stay as they were. Only 20" THIN
// FLAT RIDE plays it; it is struck at 0.5, where its data was fitted, and the blend knobs don't move it.
// Its note is a cymbal note (the notes the cymbals share), F3 (65) by default (G3, 67, until 2026-12-07),
// saved as note_RIM.
constexpr int kRimSlot = 5;

// The rim strike's working name (the owner hasn't chosen one): the row's label on 20" THIN FLAT RIDE and
// its bake entry there (tools/add_strike_data.py names the entry from its data file's working_name). Its
// session key stays note_RIM whatever it is called.
constexpr const char* kRimName = "RIM";

constexpr std::array<SlotInfo, kNumSlots> kSlots {{
    { "BELL", 60, Blend::bellToBow, 1.0 },
    { "BOW", 62, Blend::bowToEdge, 0.5 },
    { "EDGE", 64, Blend::none, 0.0 },
    { "BELL2", 61, Blend::bellToBow, 1.0 },
    { "BOW2", 63, Blend::bowToEdge, 0.5 },
    { "RIM", 65, Blend::none, 0.5 },
}};

// How a row's stick box shows in a preset.
enum class StickDisplay
{
    choice,   // TIP / SHOULDER popup (every preset's bell and bow rows)
    tip,      // fixed, shows TIP
    shoulder, // fixed, shows SHOULDER
    dash      // fixed, shows a dash
};

constexpr int kRowNote = -2; // PresetSlot::defaultNote: the row's own (SlotInfo::defaultNote)

struct PresetSlot
{
    const char* tipEntry;      // bake entry played with TIP ("" = the row is silent: the preset has no such row)
    const char* shoulderEntry; // bake entry played with SHOULDER
    StickDisplay stick;
    Stick defaultStick;        // the stick a row with a choice starts with (Stick::none: no choice)
    const char* label = nullptr; // the row's label in this preset (nullptr: the row's own, SlotInfo::label)
    float labelSpacing = 0.0f;   // its letter spacing in design units (UI_SPEC section 4)
    int defaultNote = kRowNote;  // a preset with notes of its own (PresetInfo::ownNotes): this row's default
    // The bake may lack its entries (a bake from before them, as the archived 20" THIN FLAT RIDE bake,
    // resources/presets/archive/): the row then draws as usual and plays nothing. Otherwise a missing
    // entry is the preset's load error.
    bool mayBeMissing = false;
    // A preset made of parts (PresetInfo::numParts): the part whose bake has the row's entries.
    int part = 0;
    // The row's own strike position (0 edge .. 1 bell), or below 0: its slot's (SlotInfo::basePosition,
    // or the blend knobs' where they move it). A preset made of parts strikes each row where its data was
    // fitted, which need not be its slot's base position.
    double position = -1.0;
};

// The row a preset doesn't have (every preset's sixth but 20" THIN FLAT RIDE's).
constexpr PresetSlot kNoRow { "", "", StickDisplay::dash, Stick::none };

// A preset made of parts (docs/PORT_MAP.md, "PRIMAL STACK"; live-engine decisions 41 and 42): several bakes,
// each played by an engine copy of its own (a part), all summed into the preset's one stereo output before
// Volume and Pan. The parts are grouped into pieces (the cymbals of the stack): the TUNING page and the
// tuning files work per piece, and a piece's whole values (PITCH, NOISE LEVEL ...) are one set written to
// each of its parts. Today every piece is one part (PRIMAL STACK's three, the CHIME STACKS' two); a piece
// of several parts still works as before (PRIMAL STACK had five parts until decision 42).
constexpr int kMaxParts = 5;
constexpr int kMaxPieces = 3;

struct PresetPart
{
    const char* id;       // the part's id (tuning files, sessions)
    const char* bakeFile; // resources/presets/; embedded packed, as a preset's
    int piece;            // its piece (PresetInfo::pieces)
};

struct PresetPiece
{
    const char* id;   // the piece's id (tuning files)
    const char* name; // its name on the TUNING page
};

struct PresetInfo
{
    const char* id;        // saved with the session
    const char* name;      // shown in the CYMBAL box
    const char* bakeFile;  // resources/presets/; the plugin embeds its packed form (PackedBake.h)
    const ui::CymbalShape* shape; // its wireframe cymbal (UI_SPEC section 11); shape->bell is the bell (or centre) zone; nullptr: none drawn
    std::array<PresetSlot, kNumSlots> slots;
    const char* blend1Left = "BELL"; // the left end label of BLEND POSITION 1 (its right end: BOW)
    // Notes of its own (the hi-hat): its rows keep their own notes, apart from the notes the
    // cymbals share, with its own defaults (PresetSlot::defaultNote).
    bool ownNotes = false;
    // BLEND POSITION 1 moves its bell rows' strike positions (slotPosition), and the editor shows it;
    // otherwise each row strikes at its base position, and the editor hides it. BLEND POSITION 2 shows
    // where it swells the bow rows (swellKnob), whatever this says.
    bool blendKnobs = true;
    // A pedal (the hi-hat's, a MIDI CC): the editor shows it and its PEDAL row.
    bool pedal = false;
    // A preset made of parts (bakeFile nullptr): its parts, each with a bake, and their pieces. 0: one
    // bake, bakeFile, played as part 0.
    int numParts = 0;
    std::array<PresetPart, kMaxParts> parts {};
    int numPieces = 0;
    std::array<PresetPiece, kMaxPieces> pieces {};
    // Its rows drawn top to bottom in slot order, 64 apart from the first row's top, however many it has
    // (20" 13" 9" PRIMAL STACK, 2026-12-13, and the two CHIME STACKS, 2026-12-14); otherwise a preset with
    // the sixth row (20" THIN FLAT RIDE, which has no BELL2 row) draws its five rows in the five's places
    // as CENTER, BOW, BOW2, RIM, EDGE (UI_SPEC section 3).
    bool rowsInSlotOrder = false;
    // Each row label drawn on two lines, broken at its first space: the piece above the stroke (20" 13" 9"
    // PRIMAL STACK and the two CHIME STACKS; UI_SPEC section 4).
    bool twoLineLabels = false;
};

constexpr int kNumPresets = 22;

// Every EDGE row is SHOULDER only. The other rows choose TIP or SHOULDER: in every preset BELL
// and BOW start on TIP, BELL2 and BOW2 on SHOULDER (UI_SPEC section 8; Kris, 2026-10-31).
constexpr std::array<PresetInfo, kNumPresets> kPresets {{
    // 20" MEDIUM NOVA RIDE (NOVA RIDE until 2026-12-04). Bake entries: BELL bell_shoulder, BOW
    // bow_tip, EDGE edge (a copy of bow_shoulder played at the edge), BELL2 bell_tip, BOW2 bow_shoulder.
    { "nova_ride", "20\" MEDIUM NOVA RIDE", "nova_ride.bake.json", &ui::kNovaShape, {{
        { "BELL2", "BELL", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW2", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL2", "BELL", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW2", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 20" THIN FLAT RIDE (STINE FLAT RIDE until 2026-12-04; since 2026-11-23 in SMOKE FLAT RIDE's
    // place, with its rows; drawn with SMOKE's shape until 2026-12-04, then its own, kStineShape,
    // with a rod and sleeve on the bell): no bell. The bell row plays center (a
    // copy of the bow, tuned on its own) and is labelled CENTER, tighter than the other labels
    // (as was CENTER2, the BELL2 row, until 2026-12-19) so that it ends clear of the stick box. The shoulder entries are copies of the
    // tip ones, tuned on their own. Since 2026-12-05 a sixth row, RIM (kRimName), plays the rim strike:
    // its stick box SHOULDER, fixed, as EDGE's (a dash until 2026-12-07; the rim strike has no stick
    // choice, and both its entries are RIM), its label spaced 3.0 as the PEDAL label. Since 2026-12-19
    // no CENTER2 row (the owner: five rows, as the other rides; CENTER_SHOULDER stays CENTER's
    // SHOULDER), and the editor draws the five rows 80 apart as CENTER, BOW, BOW2, RIM, EDGE (UI_SPEC
    // section 3); six rows 64 apart, CENTER2 fifth, until then.
    { "stine_flat_ride", "20\" THIN FLAT RIDE", "stine_flat_ride.bake.json", &ui::kStineShape, {{
        { "CENTER", "CENTER_SHOULDER", StickDisplay::choice, Stick::tip, "CENTER", 1.5f },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        kNoRow,
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { kRimName, kRimName, StickDisplay::shoulder, Stick::none, kRimName, 3.0f, kRowNote, true },
    }}, "CENTER" },
    // 20" PAPER-THIN RIDE (HAMMERED THIN RIDE until 2026-12-04): no overlays; one entry per
    // position, and the shoulder copies of the bell and bow.
    { "hammered_thin_ride", "20\" PAPER-THIN RIDE", "hammered_thin_ride.bake.json", &ui::kHammeredShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 20" HEAVY EARTH RIDE (docs/PORT_MAP.md, "20\" HEAVY EARTH RIDE"; 2026-12-22; with the other 20" rides, fourth in
    // the list, since its revision 2, so every preset after it moved one place on): a heavy, raw 20" ride re-voiced
    // from 22" RAVEN MEDIUM-THIN RIDE's bake in the project session, lower by its weights (no PITCH). Its bake is the
    // locked base bake (presets/heavy_earth_ride/base/) with geometry, skip thresholds and
    // loudness tables measured on it (docs/BUILDS.md); its own tuning block, so tuning it never reaches RAVEN. RAVEN's
    // five rows, entries, stick choices and blend knobs; one engine copy, 900 modes, the edge on its envelope data. No
    // sizzle chain. Its own wireframe, raw (kHeavyEarthRideShape).
    { "heavy_earth_ride", "20\" HEAVY EARTH RIDE", "heavy_earth_ride.bake.json", &ui::kHeavyEarthRideShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 22" SWISH (SWISH until 2026-12-04): BELL the base preset at the bell (TIP) and BELL_SHOULDER
    // its copy; BOW and BOW_SHOULDER the bow_tip and bow_shoulder overlays; EDGE the base preset at
    // the edge.
    { "swish", "22\" SWISH", "swish.bake.json", &ui::kSwishShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // Raven (20" dry ride): as Bettis, no overlays; one entry per position, and the shoulder
    // copies of the bell and bow.
    { "raven", "22\" RAVEN MEDIUM-THIN RIDE", "raven.bake.json", &ui::kRavenShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 24" EXTRA PAPER-THIN RIDE (EXTRA PAPER THIN 24" until 2026-12-04): as Raven, no overlays; one
    // entry per position, and the shoulder copies of the bell and bow.
    { "paperthin", "24\" EXTRA PAPER-THIN RIDE", "paperthin.bake.json", &ui::kPaperThinShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // Crash 16": as Extra Paper Thin, no overlays; one entry per position, and the
    // shoulder copies of the bell and bow.
    { "azcrash", "16\" THIN CRASH", "azcrash.bake.json", &ui::kAzCrashShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // Crash 18" (an 18" crash; 2026-11-29): as Crash 16", no overlays; one entry per position, and the shoulder copies of the bell and bow.
    { "crash18", "18\" MEDIUM-THIN CRASH", "crash18.bake.json", &ui::kCrash18Shape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 14" HI HATS (a pair of 14" hats; docs/PORT_MAP.md, "Hi-hat"; a placeholder name until it is named): the
    // cymbals' five rows (2026-11-29). The BELL rows play BELL (the inferred bell on the TIP path) or
    // its shoulder copy, the BOW rows TIP or its shoulder copy, BELL and BOW starting on TIP, BELL2 and
    // BOW2 on SHOULDER; the EDGE row plays EDGE, SHOULDER only. Notes of its own: BOW and EDGE on
    // General MIDI's closed and open hi-hat notes, BELL on 53, BELL2 and BOW2 unassigned. FOOT and
    // SPLASH have no row: the pedal (a MIDI CC) plays them. Its wireframe is the pair of hats (the top
    // cymbal's shape names the bottom one). Its Blend Position controls (since 2026-12-19, hatBlend): BLEND
    // POSITION 1 fades the bell rows' bell gains to the plain tip, BLEND POSITION 2 mixes the bow rows from
    // TIP to EDGE.
    { "hihat", "14\" HI HATS", "hihat.bake.json", &ui::kHiHatTopShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 53 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 42 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, nullptr, 0.0f, 46 },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        kNoRow,
    }}, "BELL", true, true, true },
    // 15" RAVEN HIHATS (2026-12-19; docs/PORT_MAP.md, "15\" RAVEN HIHATS"): a pair of 15" hats, since 2026-12-25 a
    // delta of 14" THIN DARK HI HATS' bake by the hats-voice rule (raven_hihats_15.bake.json, 1471 modes, derived at
    // load); until then from 14" HI HATS' sound by the hats rule, a delta of 14" HI HATS' bake. 14" HI HATS' rows, notes, pedal and Blend Position controls; its own wireframe, the pair of 15" hats.
    { "raven_hihats_15", "15\" RAVEN HIHATS", "raven_hihats_15.bake.json", &ui::kRavenHiHatTopShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 53 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 42 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, nullptr, 0.0f, 46 },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        kNoRow,
    }}, "BELL", true, true, true },
    // 14" THIN DARK HI HATS (2026-12-25; docs/PORT_MAP.md, "14\" THIN DARK HI HATS"): a pair of 14" thin dark hats
    // made from the owner's recordings of them, a full hi-hat bake of its own (thin_dark_hihats_14.bake.json, from
    // presets/thin_dark_hihats_14/ by tools/bake_hihat.py, 2042 modes). 14" HI HATS' rows, notes, pedal and Blend Position
    // controls, notes of its own (note set 3); its own wireframe, the pair of 14" hats in 18" CHINA LOW's light gold.
    { "thin_dark_hihats_14", "14\" THIN DARK HI HATS", "thin_dark_hihats_14.bake.json", &ui::kThinDarkHiHatTopShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 53 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 42 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, nullptr, 0.0f, 46 },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        kNoRow,
    }}, "BELL", true, true, true },
    // 20" 13" 9" PRIMAL STACK (docs/PORT_MAP.md, "PRIMAL STACK"; live-engine decisions 38-41): a stack of
    // three pieces, CHINA, HATS and CHIME, each one part (live-engine decision 42, 2026-12-14; five parts
    // before it). Each china and hats row plays an NPZ envelope strike at 0.0 with round robins (its
    // captures) on its piece's one mode bank: EDGE the part's EDGE entry on the part's own edge_npz, TIP its
    // TIP entry on the entry's own envelope data (tools/merge_stack_part.py). The chime's rows play its two
    // own-mode entries, CTIP and CEDGE, at 0.5, where they were fitted. The parts' BELL and BOW entries are
    // the builder's and play nowhere. Every stick box is fixed; the rows play the cymbals' shared notes, slot
    // 5's being RIM's (F3). No blend knobs, no pedal, no sizzle chain. Its wireframe (2026-12-12) is the
    // stack, kStackBellShape: its bell, with the hats and the china under it (CymbalShapes.h), each row
    // striking its own piece (CymbalShape::stackRows). Its rows are drawn in slot order, each label on two
    // lines (the piece above the stroke, letter spacing 3.0), so that every label ends clear of the stick
    // box (docs/UI_SPEC.md sections 3 and 4; the owner's choice B, 2026-12-13).
    { "primal_stack", "22\" 20\" 13\" 9\" PRIMAL STACK", nullptr, &ui::kStackBellShape, {{
        { "TIP", "TIP", StickDisplay::tip, Stick::none, "CHINA TIP", 3.0f, kRowNote, false, 0, 0.0 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, "CHINA EDGE", 3.0f, kRowNote, false, 0, 0.0 },
        { "TIP", "TIP", StickDisplay::tip, Stick::none, "HATS TIP", 3.0f, kRowNote, false, 1, 0.0 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, "HATS EDGE", 3.0f, kRowNote, false, 1, 0.0 },
        { "CTIP", "CTIP", StickDisplay::tip, Stick::none, "CHIME TIP", 3.0f, kRowNote, false, 2, 0.5 },
        { "CEDGE", "CEDGE", StickDisplay::shoulder, Stick::none, "CHIME EDGE", 3.0f, kRowNote, false, 2, 0.5 },
    }}, "BELL", false, false, false, 3, {{
        { "china", "primal_stack_china.bake.json", 0 },
        { "hats", "primal_stack_hats.bake.json", 1 },
        { "chime", "primal_stack_chime.bake.json", 2 },
    }}, 3, {{ { "china", "CHINA" }, { "hats", "HATS" }, { "chime", "CHIME" } }}, true, true },
    // 9" 6" CHIME STACK and 10" 7" CHIME STACK (docs/PORT_MAP.md, "CHIME STACKS"; live-engine decision 41,
    // 2026-12-13): a larger chime bell up with a smaller chime upside down on it, bell to bell, felt
    // between; two pieces, each chime a piece and a part of its own. Each chime plays as PRIMAL STACK's
    // chime: TIP its CTIP entry (stick box TIP), EDGE its CEDGE entry (SHOULDER), both at 0.5, where they
    // were fitted. The 9" chime is PRIMAL STACK's chime; the 6", 7" and 10" chimes are derived from it.
    // Four rows, the larger chime's first, on the cymbals' shared notes; no blend knobs, no pedal, no
    // sizzle chain. Rows in slot order, labels on two lines (the size above the stroke), as PRIMAL STACK's.
    // Its wireframe (2026-12-13, option A) is the stack, kChimeStack96Shape / kChimeStack107Shape: the
    // smaller chime, with the larger one under it (CymbalShapes.h), each row striking its own chime.
    { "chime_stack_9_6", "9\" 6\" CHIME STACK", nullptr, &ui::kChimeStack96Shape, {{
        { "CTIP", "CTIP", StickDisplay::tip, Stick::none, "9\" TIP", 3.0f, kRowNote, false, 0, 0.5 },
        { "CEDGE", "CEDGE", StickDisplay::shoulder, Stick::none, "9\" EDGE", 3.0f, kRowNote, false, 0, 0.5 },
        { "CTIP", "CTIP", StickDisplay::tip, Stick::none, "6\" TIP", 3.0f, kRowNote, false, 1, 0.5 },
        { "CEDGE", "CEDGE", StickDisplay::shoulder, Stick::none, "6\" EDGE", 3.0f, kRowNote, false, 1, 0.5 },
        kNoRow,
        kNoRow,
    }}, "BELL", false, false, false, 2, {{
        { "chime_9", "chime_stack_9_6_chime_9.bake.json", 0 },
        { "chime_6", "chime_stack_9_6_chime_6.bake.json", 1 },
    }}, 2, {{ { "chime_9", "9\" CHIME" }, { "chime_6", "6\" CHIME" } }}, true, true },
    { "chime_stack_10_7", "10\" 7\" CHIME STACK", nullptr, &ui::kChimeStack107Shape, {{
        { "CTIP", "CTIP", StickDisplay::tip, Stick::none, "10\" TIP", 3.0f, kRowNote, false, 0, 0.5 },
        { "CEDGE", "CEDGE", StickDisplay::shoulder, Stick::none, "10\" EDGE", 3.0f, kRowNote, false, 0, 0.5 },
        { "CTIP", "CTIP", StickDisplay::tip, Stick::none, "7\" TIP", 3.0f, kRowNote, false, 1, 0.5 },
        { "CEDGE", "CEDGE", StickDisplay::shoulder, Stick::none, "7\" EDGE", 3.0f, kRowNote, false, 1, 0.5 },
        kNoRow,
        kNoRow,
    }}, "BELL", false, false, false, 2, {{
        { "chime_10", "chime_stack_10_7_chime_10.bake.json", 0 },
        { "chime_7", "chime_stack_10_7_chime_7.bake.json", 1 },
    }}, 2, {{ { "chime_10", "10\" CHIME" }, { "chime_7", "7\" CHIME" } }}, true, true },
    // 10" SPLASH, 8" SPLASH and 6" SPLASH (docs/PORT_MAP.md, "SPLASHES"; 2026-12-15): smaller, faster
    // cymbals made from 16" THIN CRASH by the splash rule. Each bake is a part delta of the crash's
    // (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"), resolved when the plugin loads it, with its
    // own tuning block and entry values: tuning a splash never touches the crash, nor the crash a splash.
    // Two rows on the shared notes in their slots: BOW plays the BOW entry with the TIP, EDGE the EDGE
    // entry with the SHOULDER; no blend knobs. One engine copy each, as the crash.
    { "splash_10", "10\" SPLASH", "splash_10.bake.json", &ui::kSplash10Shape, {{
        kNoRow,
        { "BOW", "BOW", StickDisplay::tip, Stick::none },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        kNoRow,
        kNoRow,
        kNoRow,
    }}, "BELL", false, false },
    { "splash_8", "8\" SPLASH", "splash_8.bake.json", &ui::kSplash8Shape, {{
        kNoRow,
        { "BOW", "BOW", StickDisplay::tip, Stick::none },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        kNoRow,
        kNoRow,
        kNoRow,
    }}, "BELL", false, false },
    { "splash_6", "6\" SPLASH", "splash_6.bake.json", &ui::kSplash6Shape, {{
        kNoRow,
        { "BOW", "BOW", StickDisplay::tip, Stick::none },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        kNoRow,
        kNoRow,
        kNoRow,
    }}, "BELL", false, false },
    // 18" CHINA LOW (docs/PORT_MAP.md, "18\" CHINA LOW"; 2026-12-15): a china made from 22" SWISH by the
    // china rule. Its bake is a part delta of SWISH's (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"),
    // resolved when the plugin loads it, with its own tuning block and entry values: tuning the china never
    // touches SWISH, nor SWISH the china. SWISH's five rows, entries, stick choices and blend knobs; one
    // engine copy, 900 modes, as SWISH.
    { "china_18_low", "18\" CHINA LOW", "china_18_low.bake.json", &ui::kChina18LowShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 18" THIN DARK CRASH (docs/PORT_MAP.md, "18\" THIN DARK CRASH"; 2026-12-16): an 18" crash built from SPEAR
    // captures. Its bake is the locked base bake (presets/thin_dark_crash_18/base/) with the owner's tuning of
    // 2026-12-16 applied (docs/BUILDS.md); trims, skip thresholds, tuning block and geometry in it. 18" MEDIUM-THIN
    // CRASH's five rows, entries, stick choices and blend knobs; one engine copy, 900 modes, the edge on its envelope
    // data, as 18" MEDIUM-THIN CRASH.
    { "thin_dark_crash_18", "18\" THIN DARK CRASH", "thin_dark_crash_18.bake.json", &ui::kThinDarkCrash18Shape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::tip },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder },
        { "BOW", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder },
        kNoRow,
    }} },
    // 14" MEDIUM-THIN HI HATS (2026-12-29; docs/PORT_MAP.md, "14\" MEDIUM-THIN HI HATS"): a pair of 14" medium-thin hats
    // (938 g top, 1220 g bottom) made from the owner's multisampled recordings of them, a full hi-hat bake of its own
    // (medium_thin_hihats_14.bake.json, 1946 modes, made in the project session) with open TIP knots, velocities at
    // every opening and FOOT knots of its own. 14" HI HATS' rows, notes, pedal and Blend Position controls, notes of
    // its own (note set 4); its own wireframe, the top cymbal's profile from the owner's photo, evenly lathed.
    { "medium_thin_hihats_14", "14\" MEDIUM-THIN HI HATS", "medium_thin_hihats_14.bake.json", &ui::kMediumThinHiHatTopShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 53 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 42 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, nullptr, 0.0f, 46 },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        kNoRow,
    }}, "BELL", true, true, true },
    // 14" MEDIUM TURK HI HATS (2026-12-30; docs/PORT_MAP.md, "14\" MEDIUM TURK HI HATS"): a pair of 14" hats made from the
    // owner's multisampled recordings of them, a full hi-hat bake of its own (medium_turk_hihats_14.bake.json, 1973 modes,
    // made in the project session) with velocities at every opening and FOOT knots of its own, and no open TIP knots
    // (the engine makes the open tip from the open EDGE knots, as 14" HI HATS'). 14" HI HATS' rows, notes, pedal, Blend
    // Position controls and wireframe (the owner, 2026-12-30), notes of its own (note set 5); no spec line yet.
    { "medium_turk_hihats_14", "14\" MEDIUM TURK HI HATS", "medium_turk_hihats_14.bake.json", &ui::kHiHatTopShape, {{
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 53 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::tip, nullptr, 0.0f, 42 },
        { "EDGE", "EDGE", StickDisplay::shoulder, Stick::none, nullptr, 0.0f, 46 },
        { "BELL", "BELL_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        { "TIP", "BOW_SHOULDER", StickDisplay::choice, Stick::shoulder, nullptr, 0.0f, -1 },
        kNoRow,
    }}, "BELL", true, true, true },
}};

// The cymbal categories (moved here from Modalis's kit, plugin/KitCymbals.h, on 2026-12-17, so every preset
// declares its own where it is added): Modalis's six, named in the singular (its lists' headers and the line
// under its CYMBAL tab's dropdown), in this order. Cymbalis's own editor doesn't use them. Which category may
// take another's place in a kit stays Modalis's rule (docs/INSTRUMENT.md, "Categories").
enum class CymbalCategory
{
    ride,
    crash,
    hiHat,
    multi, // several cymbals on one stand (the stacks)
    china,
    splash
};
constexpr int kNumCymbalCategories = 6;
constexpr std::array<const char*, kNumCymbalCategories> kCymbalCategoryNames { { "RIDE", "CRASH", "HI HAT", "MULTI", "CHINA", "SPLASH" } };

// Each preset's category: one line per preset, in kPresets's order, by its id (checked below, so a preset added
// without its line, or out of order, doesn't compile).
struct PresetCategoryLine
{
    const char* preset; // a kPresets id
    CymbalCategory category;
};
constexpr std::array<PresetCategoryLine, kNumPresets> kPresetCategories { {
    { "nova_ride", CymbalCategory::ride },           // 20" MEDIUM NOVA RIDE
    { "stine_flat_ride", CymbalCategory::ride },     // 20" THIN FLAT RIDE
    { "hammered_thin_ride", CymbalCategory::ride },  // 20" PAPER-THIN RIDE
    { "heavy_earth_ride", CymbalCategory::ride },    // 20" HEAVY EARTH RIDE
    { "swish", CymbalCategory::china },              // 22" SWISH (a china in Modalis's kit since 2026-12-16)
    { "raven", CymbalCategory::ride },               // 22" RAVEN MEDIUM-THIN RIDE
    { "paperthin", CymbalCategory::ride },           // 24" EXTRA PAPER-THIN RIDE
    { "azcrash", CymbalCategory::crash },            // 16" THIN CRASH
    { "crash18", CymbalCategory::crash },            // 18" MEDIUM-THIN CRASH
    { "hihat", CymbalCategory::hiHat },              // 14" HI HATS
    { "raven_hihats_15", CymbalCategory::hiHat },    // 15" RAVEN HIHATS
    { "thin_dark_hihats_14", CymbalCategory::hiHat }, // 14" THIN DARK HI HATS
    { "primal_stack", CymbalCategory::multi },       // 20" 13" 9" PRIMAL STACK
    { "chime_stack_9_6", CymbalCategory::multi },    // 9" 6" CHIME STACK
    { "chime_stack_10_7", CymbalCategory::multi },   // 10" 7" CHIME STACK
    { "splash_10", CymbalCategory::splash },         // 10" SPLASH
    { "splash_8", CymbalCategory::splash },          // 8" SPLASH
    { "splash_6", CymbalCategory::splash },          // 6" SPLASH
    { "china_18_low", CymbalCategory::china },       // 18" CHINA LOW
    { "thin_dark_crash_18", CymbalCategory::crash }, // 18" THIN DARK CRASH
    { "medium_thin_hihats_14", CymbalCategory::hiHat }, // 14" MEDIUM-THIN HI HATS
    { "medium_turk_hihats_14", CymbalCategory::hiHat }, // 14" MEDIUM TURK HI HATS
} };
static_assert ([] {
    for (size_t k = 0; k < kPresets.size(); ++k)
    {
        const char* a = kPresetCategories[k].preset;
        const char* b = kPresets[k].id;
        if (a == nullptr)
            return false;
        while (*a != 0 && *a == *b)
            ++a, ++b;
        if (*a != *b)
            return false;
    }
    return true;
}(), "kPresetCategories: one line per preset, in kPresets's order");

// A preset's category (RIDE for an index out of range, as Modalis's cymbalType), and a category's name.
constexpr CymbalCategory presetCategory (int preset) noexcept
{
    return preset >= 0 && preset < kNumPresets ? kPresetCategories[(size_t) preset].category : CymbalCategory::ride;
}
constexpr const char* categoryName (CymbalCategory c) noexcept
{
    return kCymbalCategoryNames[(size_t) c];
}

constexpr int kDefaultMidiChannel = 16;
constexpr int kDefaultPedalCc = 4; // the hi-hat pedal's MIDI CC (a foot controller), per instance; CC 1 until 2026-12-22, now the CHOKE's
// The hi-hat pedal's CC value with the pedal pressed down, the hats closed (since 2026-12-28: 0 is open, as hi-hat
// controller pedals and trigger modules send it; 0 was closed until then). The hats start closed, before any CC.
constexpr int kPedalClosedCc = 127;
constexpr int kDefaultChokeCc = 1; // the CHOKE's MIDI CC (the mod wheel; decision 46), per instance

// The presets with a CHOKE row (decision 46; the owner, 2026-12-21): every preset but the hi-hats (their pedal chokes
// them) and 22" 20" 13" 9" PRIMAL STACK.
constexpr bool presetHasChoke (int preset) noexcept
{
    if (preset < 0 || preset >= (int) kPresets.size() || kPresets[(size_t) preset].pedal)
        return false;
    const char* id = kPresets[(size_t) preset].id;
    const char* stack = "primal_stack";
    for (; *id != 0 && *id == *stack; ++id, ++stack)
    {
    }
    return ! (*id == 0 && *stack == 0);
}

// How many parts a preset plays (1 for a preset with one bake), and the bake file of each.
constexpr int partCount (int preset) noexcept
{
    return kPresets[(size_t) preset].numParts > 0 ? kPresets[(size_t) preset].numParts : 1;
}
constexpr const char* partBakeFile (int preset, int part) noexcept
{
    return kPresets[(size_t) preset].numParts > 0 ? kPresets[(size_t) preset].parts[(size_t) part].bakeFile
                                                  : kPresets[(size_t) preset].bakeFile;
}
// The part a row plays (0 on a preset with one bake).
constexpr int rowPart (int preset, int slot) noexcept
{
    return kPresets[(size_t) preset].numParts > 0 ? kPresets[(size_t) preset].slots[(size_t) slot].part : 0;
}

// Whether a preset has this row (an entry to play).
inline bool rowPlays (int preset, int slot) noexcept
{
    return *kPresets[(size_t) preset].slots[(size_t) slot].tipEntry != 0;
}

// A row's default note in a preset: its own where the preset has notes of its own, -1 for a
// row it does not have; else the row's.
inline int defaultNote (int preset, int slot) noexcept
{
    const auto& p = kPresets[(size_t) preset];
    if (! p.ownNotes)
        return kSlots[(size_t) slot].defaultNote;
    const int n = p.slots[(size_t) slot].defaultNote;
    return rowPlays (preset, slot) && n != kRowNote ? n : -1;
}

// The note set a preset plays: 0 the notes the cymbals share; each preset with notes of its own (the
// hi-hats: 14" HI HATS, since 2026-12-19 15" RAVEN HIHATS, since 2026-12-25 14" THIN DARK HI HATS, since 2026-12-29
// 14" MEDIUM-THIN HI HATS and since 2026-12-30 14" MEDIUM TURK HI HATS) its own set, 1, 2,
// ... in kPresets's order.
constexpr int kOwnNotePresets = [] {
    int count = 0;
    for (const auto& p : kPresets)
        count += p.ownNotes ? 1 : 0;
    return count;
}();
constexpr int kNumNoteSets = 1 + kOwnNotePresets;
constexpr int noteSet (int preset) noexcept
{
    if (! kPresets[(size_t) preset].ownNotes)
        return 0;
    int set = 1;
    for (int k = 0; k < preset; ++k)
        set += kPresets[(size_t) k].ownNotes ? 1 : 0;
    return set;
}
// A preset's index from its id, at compile time (-1: none).
constexpr int presetIndexOfId (const char* id) noexcept
{
    for (int k = 0; k < kNumPresets; ++k)
    {
        const char* a = kPresets[(size_t) k].id;
        const char* b = id;
        while (*a != 0 && *a == *b)
            ++a, ++b;
        if (*a == *b)
            return k;
    }
    return -1;
}
static_assert (kNumNoteSets == 6 && noteSet (presetIndexOfId ("hihat")) == 1 && noteSet (presetIndexOfId ("raven_hihats_15")) == 2
                   && noteSet (presetIndexOfId ("thin_dark_hihats_14")) == 3 && noteSet (presetIndexOfId ("medium_thin_hihats_14")) == 4
                   && noteSet (presetIndexOfId ("medium_turk_hihats_14")) == 5,
               "14\" HI HATS plays note set 1, 15\" RAVEN HIHATS set 2, 14\" THIN DARK HI HATS set 3, 14\" MEDIUM-THIN HI HATS set 4, "
               "14\" MEDIUM TURK HI HATS set 5");

// Whether a row offers a TIP / SHOULDER choice in a preset; that choice is saved with the
// session, per preset.
inline bool hasStickChoice (int preset, int slot) noexcept
{
    return kPresets[(size_t) preset].slots[(size_t) slot].stick == StickDisplay::choice;
}

// The label of a row in a preset.
inline const char* rowLabel (int preset, int slot) noexcept
{
    const char* l = kPresets[(size_t) preset].slots[(size_t) slot].label;
    return l != nullptr ? l : kSlots[(size_t) slot].label;
}

inline const char* stickName (Stick s) noexcept
{
    return s == Stick::tip ? "TIP" : (s == Stick::shoulder ? "SHOULDER" : "");
}

// Strike position of a slot for BLEND POSITION 1 (UI_SPEC section 9). A preset whose rows the knob
// does not move (PresetInfo::blendKnobs) strikes each row at its base position, or at the row's own
// (PresetSlot::position) where the preset gives one. BLEND POSITION 2 moves no row: since 2026-12-17
// it swells the bow rows into the edge at their base position (rowSwell).
inline double slotPosition (const SlotInfo& s, double blend1) noexcept
{
    return s.blend == Blend::bellToBow ? 1.0 - 0.5 * blend1 : s.basePosition;
}

// Where a preset strikes a row: its own position if it has one, else as slotPosition, the knob moving
// it only on a preset with blend knobs.
inline double rowPosition (int preset, int slot, double blend1) noexcept
{
    const auto& p = kPresets[(size_t) preset];
    const auto& s = kSlots[(size_t) slot];
    if (p.slots[(size_t) slot].position >= 0.0)
        return p.slots[(size_t) slot].position;
    return p.blendKnobs ? slotPosition (s, blend1) : s.basePosition;
}

// EDGE SWELL (docs/TUNING.md, "EDGE SWELL"; docs/PORT_MAP.md, live-engine decision 43): BLEND POSITION 2
// swells the bow rows (Blend::bowToEdge: BOW and BOW2) into the edge on a preset of one bake, without a
// pedal, that has a BOW row and an EDGE row: the rides, the crashes, 22" SWISH, 18" CHINA LOW and the
// splashes; not 14" HI HATS, the stacks or the chimes. There the editor shows the knob.
inline bool swellKnob (int preset) noexcept
{
    const auto& p = kPresets[(size_t) preset];
    return p.numParts == 0 && ! p.pedal && rowPlays (preset, 1) && rowPlays (preset, 2); // BOW, EDGE
}

// The hi-hat's blends (since 2026-12-19; docs/PORT_MAP.md, live-engine decision 44): on the preset with a pedal,
// BLEND POSITION 1 moves its bell rows as on every preset with blend knobs (the engine fades their bell gains to
// the plain tip), and BLEND POSITION 2 mixes its bow rows from the TIP capture to the EDGE capture, no swell.
inline bool hatBlend (int preset) noexcept { return kPresets[(size_t) preset].pedal; }

// Where the editor shows BLEND POSITION 2: where it swells the bow rows, or mixes the hi-hat's.
inline bool blend2Shown (int preset) noexcept { return swellKnob (preset) || hatBlend (preset); }

// The scale a row's strike carries (FastEngine::strike's swell): BLEND POSITION 2 on a row it swells, or on the
// hi-hat's bow rows its TIP-to-EDGE mix, else 0. The engine plays a swell where the struck entry takes it
// (swellApplies) and its tuning values have it on; the hi-hat's strike takes it as the mix.
inline double rowSwell (int preset, int slot, double blend2) noexcept
{
    return kSlots[(size_t) slot].blend == Blend::bowToEdge && blend2Shown (preset) ? blend2 : 0.0;
}

} // namespace cymbalis
