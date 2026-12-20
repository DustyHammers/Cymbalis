// ModeRules.h — BAND RULES (docs/MODE_TUNING.md, option 1; docs/TUNING.md, "Band rules"): what happens to the
// modes inside each one-third-octave band. CLOSE PAIRS turns down the weaker of two neighbouring modes that beat;
// FOCUS moves a band's energy towards its strongest modes or evens it out; RING SPREAD shortens the weaker modes'
// ring. Plain functions of a bake and its tuning (no JUCE, no engine state), so the engine, the instrument's
// tuning writer and the TUNING page compute the same thing.
//
// They all work on each mode's reference amplitude (slotReference, knotReference): the coupling a velocity-1.0
// strike of the articulation at its base position gives the mode, before its band gains, the brightness tilt and
// HIT VARIATION; on the hi-hat each knot's own. A mode counts as audible within kModeAudibleDb of its band's
// strongest; neighbours are taken in rising frequency within the band.
#pragma once

#include "Bake.h"
#include "Tuning.h"

#include <array>
#include <cstddef>

namespace cymbalis
{

constexpr double kModeAudibleDb = 24.0;

// Whether CLOSE PAIRS or FOCUS acts in some band (a band's dB above 0, a focus other than 0).
bool hasModeRules(const CymbalTuning& c) noexcept;
// Whether RING SPREAD acts in some band.
bool hasRingSpread(const CymbalTuning& c) noexcept;
// Whether two tunings give the same coupling factors (the rules' bands, and the spacing and level while CLOSE
// PAIRS acts), and the same RING SPREAD.
bool sameModeRules(const CymbalTuning& a, const CymbalTuning& b) noexcept;
bool sameRingSpread(const CymbalTuning& a, const CymbalTuning& b) noexcept;

// The number of modes the rules work on: the bank's own (a twin lane takes its parent's factor).
int ruleModes(const BakeData& b) noexcept;

// Entry `slot`'s reference amplitude of each mode (numModes values, >= 0), as its strike's coupling loop at velocity
// 1.0 and the entry's base position (FastEngine::strike): an NPZ strike its envelope data's loudest velw row; an
// entry with its own modes their weights at their loudest row x the velocity law x the position weight; any other
// exc_norm x the velocity law x the position weight. Does not allocate.
void slotReference(const BakeData& b, size_t slot, double* out) noexcept;
// A hi-hat knot's: its weights (with `free`, its FREE RING weights) x the peak of its stick (free stick) envelope in
// each mode's band. numModes values. Does not allocate.
void knotReference(const BakeData& b, const HiHatKnot& k, bool free, double* out) noexcept;

// The coupling factor of each of the first n modes from their reference amplitudes `ref`:
// FOCUS times CLOSE PAIRS, 1 where neither acts. Does not allocate.
void modeRuleFactors(const CymbalTuning& c, const double* freqHz, const double* ref, int n, double* out) noexcept;
// The pairs CLOSE PAIRS finds in each band at the spacing and level (whatever each band's dB). Does not allocate.
void modePairCounts(const CymbalTuning& c, const double* freqHz, const double* ref, int n,
                    std::array<int, kExcitationBands>& out) noexcept;

// Entry `slot`'s coupling factors (numModes values; a twin its parent's). `scratch`: numModes values. Does not
// allocate.
void slotRuleFactors(const BakeData& b, const CymbalTuning& c, size_t slot, double* out, double* scratch) noexcept;

// The hi-hat (docs/PORT_MAP.md, live-engine decision 45): the rules act on each knot's mode weights, from its own reference amplitudes.
// hatWeightsSize: every knot's weights (knots x numModes), then every knot's FREE RING weights (knots x numModes;
// zeros for a knot without them). hatRuleWeights writes them with the rules; `scratch`: 2 x numModes values. Does not
// allocate.
size_t hatWeightsSize(const BakeData& b) noexcept;
void hatRuleWeights(const BakeData& b, const CymbalTuning& c, double* out, double* scratch) noexcept;
// The pairs at one knot (the TUNING page's row on the hi-hat).
void knotPairCounts(const BakeData& b, const CymbalTuning& c, const HiHatKnot& k, bool free, double* scratch,
                    std::array<int, kExcitationBands>& out) noexcept;

// RING SPREAD: each mode's T60 factor (numModes values; a twin its parent's), from one level per mode: its reference
// amplitudes averaged in energy over the bake's entries (on the hi-hat its knots), each set scaled to unit energy
// first. 1 - 0.75 x R / 100 x min(1, (M - L) / 24) in dB, M the band's strongest. `scratch`: numModes values. Does not
// allocate.
void ringSpreadFactors(const BakeData& b, const CymbalTuning& c, double* out, double* scratch) noexcept;

} // namespace cymbalis
