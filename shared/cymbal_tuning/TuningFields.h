#pragma once

// Tuning code only (CYMBALIS_WITH_TUNING, docs/TUNING.md): what the tuning window shows for each value, and the
// tuning file format.

#include <juce_core/juce_core.h>

#include "Bake.h"
#include "ShoulderProfiles.h"
#include "TurkShoulderProfile.h"
#include "SlotTable.h"

#include <array>
#include <memory>
#include <vector>

namespace cymbalis::tuning
{

enum class Group
{
    cymbal,
    wander,
    mf,
    lf,
    edgeEnvelope,
    hitVariation,
    cascade,
    modeShare, // MODE SHARING (live-engine decision 51)
    loudDamping,
    rehitDamping,
    chain, // SIZZLE CHAIN: its own group at the top of the page, above ARTICULATIONS
    jingles, // JINGLES: the jingle ring's own group at the top of the page (decision 45)
    piece  // PIECE: a stack part's PITCH and NOISE LEVEL (one set per piece, docs/TUNING.md)
};

const char* groupName (Group g);

// Which presets a value applies to.
enum class Needs
{
    always,
    npzEdge,          // presets with NPZ edge data (602, Bettis)
    noVelocityTables, // presets whose bow has no velocity participation table (602, Bettis, Swish)
    envelope,         // presets with an NPZ band envelope, on or switched off (602, Bettis, Swish)
    bandEnvelope,     // strikes that follow band envelopes: the NPZ presets' edge, the hi-hat
    positions,        // strikes at a position on the cymbal (every preset but the hi-hat)
    hihat,            // the hi-hat only
    chain,            // presets with a sizzle chain (their bake has a chain block)
    jingles,          // parts with a jingle ring (BakeData::jingle, from shared/cymbal/Jingles.h)
    stack,            // a part of a preset made of parts (its bake has a stack block)
    stackNoise        // such a part whose rows carry band noise
};

bool applies (Needs needs, const BakeData& bake);

// Which articulations a whole-cymbal value acts on: every one, or only those struck at some
// places. The window names them after the value's label.
enum class Scope
{
    all,
    edge,         // entries at the edge (position 0.25 or below)
    bow,          // entries on the bow (between 0.25 and 0.75)
    bell,         // entries at the bell or centre (0.75 or above)
    hertz,        // entries off the edge without velocity tables (hertz_vel_scale)
    envelope,     // entries whose strikes follow band envelopes: at the edge with NPZ data, every one on the hi-hat
    hhTipPath     // the hi-hat's entries on the TIP path: TIP, BELL, BELL_SHOULDER, BOW_SHOULDER (hiHatTipPath)
};
// Whether a value of `scope` acts on entry `slot` of `bake` (false for Scope::all).
bool inScope (Scope scope, const BakeData& bake, size_t slot);
// The ids of the articulations of `bake` in `scope`, in upper case, joined by ", " (empty
// for Scope::all).
juce::String scopeNames (Scope scope, const BakeData& bake);

struct Field
{
    const char* key;   // JSON key (cymbalKeys())
    const char* label;
    const char* unit;
    Group group;
    Needs needs;
    double lo, hi;     // slider range (widened to include a baked value outside it)
    int decimals;
    double CymbalTuning::*member;
    bool rebuild;      // the cymbal is rebuilt when it changes (ring length)
    Scope scope = Scope::all;
    double step = 0.0; // slider step (0: continuous)
    bool band = false; // a one-third-octave band index, shown as the band's centre frequency
};

// Every numeric per-cymbal value, in display order.
const std::vector<Field>& cymbalFields();

// The articulation values.
struct ArticulationField
{
    const char* key;
    const char* label;
    const char* unit;
    double lo, hi;
    int decimals;
    double ArticulationTuning::*member;
    bool inBands = false;    // shown in the BANDS section (attack time), not with the others
    bool positional = false; // acts through the strike's position (stick click weights): not on the hi-hat
    bool doublets = false;   // DOUBLETS: only on a bake with doublets (doubletsApply)
    bool zeroOmitted = false; // VELOCITY RANGE: written only when it isn't 0; a missing key loads as 0
    double step = 0.0;        // the row's slider step (0: continuous)
    bool swell = false;       // EDGE SWELL: on a bow entry of a bake with EDGE (swellApplies); the six are written
                              // only when the amount isn't 0, and a missing key loads as its default
};
// Whether the articulation value f shows for (and may be set on) slot s of the bake.
bool articulationFieldApplies (const ArticulationField& f, const BakeData& bake, size_t slot);
const std::vector<ArticulationField>& articulationFields();
// EDGE SWELL's handover end lies at least kSwellGapMs (5 ms) after its start: after `changed` (its start or its end)
// moved, the other one moves to keep the gap (the end up to start + 5, or the start down to end - 5).
void keepSwellGap (ArticulationTuning& a, double ArticulationTuning::*changed) noexcept;

// A per-band value: one value per one-third-octave band, saved as all 22 (lowest band
// first) when any differs from the bake.
struct BandSpec
{
    const char* key;
    const char* title;    // row title in the window
    const char* unit;
    double lo, hi, flat;  // slider range; FLAT sets every band to `flat` (no change)
    int decimals;
    bool logarithmic;     // the slider is logarithmic (speed, ring length)
};
// Per articulation. A layered value (onset delay, onset speed, attack gain) has a SOFT layer
// (velocity 0.3) besides `member`, its HARD layer (velocity 1.0); a tuning file holds both,
// the SOFT one under softKey (a file without it uses the HARD values for both).
struct BandField
{
    BandSpec spec;
    std::array<double, kExcitationBands> ArticulationTuning::*member;
    std::array<double, kExcitationBands> ArticulationTuning::*softMember = nullptr;
    const char* softKey = nullptr;
};
const std::vector<BandField>& bandFields();
// Per cymbal.
struct CymbalBandField
{
    BandSpec spec;
    Group group;
    std::array<double, kExcitationBands> CymbalTuning::*member;
};
const std::vector<CymbalBandField>& cymbalBandFields();

// NOVA SHOULDER PROFILE (ShoulderProfiles.h): the band gains, attack gains and attack time
// for a shoulder articulation of any preset but NOVA RIDE, a copy of its tip or its own
// capture (SWISH's bow_shoulder): the bell profile for bell_shoulder, the bow profile for
// bow_shoulder and center_shoulder; nullptr for any other.
const NovaShoulderProfile* novaShoulderProfile (const BakeData& bake, const juce::String& presetId, size_t slot);

// TURK SHOULDER PROFILE (TurkShoulderProfile.h): the band gains, attack, onset delay and onset speed (both
// layers) for a shoulder articulation of any preset but 21" MEDIUM TURK RIDE (the source): the bell profile for
// bell_shoulder, the bow profile for bow_shoulder and center_shoulder; nullptr for any other.
const TurkShoulderProfile* turkShoulderProfile (const BakeData& bake, const juce::String& presetId, size_t slot);

constexpr const char* kFormat = "cymbalis-tuning";
constexpr int kVersion = 1;

// A tuning file (docs/TUNING.md): the values that differ from the bake, and an "effective"
// copy of all of them.
juce::String toJson (const BakeData& bake, const juce::String& presetId, const Tuning& t, const juce::String& producer);

// Reads a tuning file for this preset and bake into `out` (the bake's values, then the
// file's). Returns an error message, or an empty string.
juce::String fromJson (const juce::String& text, const BakeData& bake, const juce::String& presetId, Tuning& out);
// The same, with the file's articulation `fromId` taken as `toId` (in its articulations and its re-hit damping
// weights): a session's Tuning element for a part a preset no longer has, read against the bake of the part in
// its place (shared/cymbal/SessionState.h, FormerPart). Equal ids: fromJson.
juce::String fromJson (const juce::String& text, const BakeData& bake, const juce::String& presetId, Tuning& out,
                       const juce::String& fromId, const juce::String& toId);

// Whether any value differs from the bake.
bool isModified (const BakeData& bake, const Tuning& t);

// ---- A preset made of parts (20" 13" 9" PRIMAL STACK; docs/TUNING.md, "Presets made of parts").
// Each part has its bake and its tuning; the page and the tuning file work per piece: a piece's
// whole values are one set, the same in each of its parts, and each row's articulation values its
// own, in its part's entry.
using PartBakes = std::array<std::shared_ptr<const BakeData>, kMaxParts>;
using PartTunings = std::array<Tuning, kMaxParts>;

// A row of a piece: the row (its slot in the preset), its part and that part's bake entry.
struct PieceRow
{
    int slot;
    int part;
    size_t entry;
};
// A piece's rows in the preset's order, the TIP rows before the EDGE rows' (the table's order),
// those whose part's bake is missing or lacks the entry left out.
std::vector<PieceRow> pieceRows (int preset, int piece, const PartBakes& bakes);
// The piece's parts, in the preset's order.
std::vector<int> pieceParts (int preset, int piece);
// A row's id in a tuning file: its label in lower case, spaces as underscores (CHINA TIP: china_tip).
juce::String rowId (int preset, int slot);

// The preset's tuning file: a section per piece, under "pieces" (docs/TUNING.md). Every part's
// bake must be loaded.
juce::String toJsonStack (int preset, const PartBakes& bakes, const PartTunings& t, const juce::String& producer);
// Reads a tuning file for this preset into `out` (each part: its bake's values, then the file's;
// a piece the file leaves out keeps its bakes' values). Returns an error message, or an empty
// string; on an error `out` is unchanged. A file naming a piece's former parts (PRIMAL STACK's
// china_tip and china_edge, hats_tip and hats_edge, before live-engine decision 42) reads the same:
// its rows' values go to the entries that play them now (shared/cymbal/SessionState.h, FormerPart).
juce::String fromJsonStack (const juce::String& text, int preset, const PartBakes& bakes, PartTunings& out);

} // namespace cymbalis::tuning
