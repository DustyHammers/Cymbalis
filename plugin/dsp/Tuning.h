// Tuning.h — the values Kris tunes by ear (docs/TUNING.md), as plain data.
//
// A bake may carry a "tuning" block (written by tools/apply_tuning.py from a tuning file of
// the Tuning window). loadBake() applies it with applyTuning(), so BakeData holds the tuned
// values and BakeData::tuning records them. The Tuning window changes the same values live
// (FastEngine::setTuning) and rebuilds the engine for the ring length, with the same
// functions, so what it plays is what the plugin plays from the tuned bake.
#pragma once

#include "ChainSettings.h"
#include "JingleSettings.h"
#include "Json.h"

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace cymbalis
{

struct BakeData;
struct EdgeNpz;

// The 22 one-third-octave bands of the excitation band gains: band j runs from
// 11404 x 2^((j - 21) / 3) to 11404 x 2^((j - 20) / 3) Hz, 89.1-112.2 Hz up to 11404-14368 Hz
// (the onset data's octave edges 89, 178, ... 11404, in thirds).
constexpr int kExcitationBands = 22;
double excitationBandEdge(int j);    // j = 0 .. kExcitationBands
double excitationBandCentre(int band); // geometric centre
int excitationBand(double freqHz) noexcept; // below the first edge 0, above the last 21

// 1 in every band: no onset shift (speed), no ring-length change.
constexpr std::array<double, kExcitationBands> kUnitBands = [] {
    std::array<double, kExcitationBands> a {};
    for (auto& x : a)
        x = 1.0;
    return a;
}();
// 100 in every band: the baked stereo width (%).
constexpr std::array<double, kExcitationBands> kFullWidthBands = [] {
    std::array<double, kExcitationBands> a {};
    for (auto& x : a)
        x = 100.0;
    return a;
}();

// Per articulation (one bake entry).
struct ArticulationTuning
{
    double levelDb = 0.0; // level at velocity 1.0: the slot's level trim (slots[].level_trim.gain_db)
    double vel06Db = 0.0; // level offset at velocity 0.6, on top of the level law
    double vel03Db = 0.0; // level offset at velocity 0.3 (and its slope from 0.6 continues below)
    // VELOCITY RANGE (docs/TUNING.md), 0 .. +18 dB: added to the velocity curve as
    // R x smoothstep((v - 0.4) / 0.6), so 0 up to velocity 0.4, R / 2 at 0.7 and R at 1.0. It raises the
    // loud end without moving soft hits. 0: none (a tuning file writes it only when it isn't 0).
    double velRangeDb = 0.0;
    // Excitation gain of each band (dB): scales the energy this articulation's strikes put
    // into the modes of the band, in every coupling path. Stored in the bake with the slot
    // (slots[].excitation_band_gains_db).
    std::array<double, kExcitationBands> bandDb {};
    // Onset shift of each band: its onset starts delayMs later (negative: earlier) and runs
    // speed times as fast. A band envelope is read at (t - delay) x speed; an onset ramp
    // peaks at peak time / speed + delay. Stored in the bake with the slot
    // (slots[].onset_shift).
    std::array<double, kExcitationBands> delayMs {};
    std::array<double, kExcitationBands> speed = kUnitBands;
    // Attack band gains: per band, a gain (dB) at the strike that fades back to 0 dB with the
    // attack time, exp(-t / time), as Nova's onset gains (bow_onset_band_gains,
    // bow_onset_tau_ms) did. Stored in the bake with the slot (slots[].attack_band_gains),
    // else taken from its onset gains: each band the octave band that contains it.
    std::array<double, kExcitationBands> attackDb {};
    double attackMs = 80.0;
    // Velocity layers of the onset shift and the attack gains: delayMs, speed and attackDb
    // above are the HARD layer (velocity 1.0), these the SOFT layer (velocity 0.3). A strike
    // takes each band between the two in log velocity (onsetLayerT): delay and attack gain
    // linearly, speed geometrically; at 0.3 and below the SOFT value. Equal layers (the
    // default): the same value at every velocity. Stored in the bake with the slot
    // (slots[].onset_shift, slots[].attack_band_gains).
    std::array<double, kExcitationBands> delayMsSoft {};
    std::array<double, kExcitationBands> speedSoft = kUnitBands;
    std::array<double, kExcitationBands> attackDbSoft {};
    // Brightness vs velocity: the spectral tilt of a velocity-0.3 strike relative to a
    // velocity-1.0 one, in dB per octave, pivoting at 1 kHz; 0 at velocity 1.0 and linear in
    // log velocity (brightnessTiltDb). Positive: soft strikes are brighter.
    double brightnessDbOct = 0.0;
    // Stick click (multi_strike_engine_v19.py _add_transient, lines 1194-1211): a band-passed
    // noise burst at the strike, gain x position weight x velocity^1.7, from the engine's
    // random stream. Gain 0: none. The bake's values are the articulation's stick_*
    // parameters (Python's defaults where it has none).
    double stickGain = 0.0;
    double stickLoHz = 2500.0, stickHiHz = 9000.0; // band-pass edges (Butterworth, order 2)
    double stickLenMs = 8.0;                       // length of the noise burst
    double stickDecayMs = 3.0;                     // its exponential decay
    // The click's position weights: its level is gain x (bow fraction x bow weight + bell
    // fraction x bell weight + edge fraction x edge weight) x velocity^1.7. The bake's values
    // are the articulation's stick_*_weight parameters (Python's default 1 where it has none).
    double stickBowWeight = 1.0, stickBellWeight = 1.0, stickEdgeWeight = 1.0;
    // DOUBLETS (docs/TUNING.md; docs/PORT_MAP.md, live-engine decision 27), 0 .. 200 %: how much of each
    // twin's ratio (the bake's doublets block) this articulation's strikes play: r_k = min(r x k / 100, 1),
    // the parent taking 1 / sqrt(1 + r_k^2) of its energy and the twin r_k / sqrt(1 + r_k^2). 100 % = as
    // measured. 0: none (and while every articulation is at 0 no twin lanes are built). Only on a bake with
    // doublets (doubletsApply); elsewhere it stays 0.
    double doubletsPct = 0.0;
    // EDGE SWELL (docs/TUNING.md; docs/PORT_MAP.md, live-engine decision 43): a strike on this bow articulation
    // hands over to a strike of the bake's EDGE entry. The share at velocity 1.0 (0: none) times BLEND
    // POSITION 2, the velocity it starts from, the handover's start and end after the hit, the edge's level over
    // the bow at a full handover (with the edge at its baked levels) and the edge strike's velocity cap. Only on
    // an articulation that takes it (swellApplies); a tuning file writes the six only when the amount isn't 0.
    double swellAmountPct = 0.0;
    double swellFrom = 0.40;
    double swellStartMs = 15.0;
    double swellEndMs = 90.0;
    double swellLevelDb = 0.0;
    double swellEdgeCap = 1.0;
};

constexpr int kMaxArticulations = 8;

// MODES view (docs/TUNING.md, "MODES view"; live-engine decision 52): one mode's own edit, whole cymbal (every
// articulation). Its output level in dB (applied to the mode's output gains, so it acts at once, also while it
// rings), its ring time as a factor of its T60, or muted (output gains 0). mode: the bake's mode index; hz: its
// frequency when the edit was made (a file is checked against it). 16 bytes: a tuning stays small to copy.
struct ModeEdit
{
    std::int16_t mode = -1;
    bool muted = false;
    float hz = 0.0f;
    float gainDb = 0.0f;
    float ring = 1.0f;
    bool operator==(const ModeEdit& o) const noexcept
    {
        return mode == o.mode && hz == o.hz && gainDb == o.gainDb && ring == o.ring && muted == o.muted;
    }
    bool operator!=(const ModeEdit& o) const noexcept { return ! (*this == o); }
};
// A span of frequencies muted whole (MUTE RANGE): every mode from loHz to hiHz, whatever the bake's modes are.
struct MutedRange
{
    float loHz = 0.0f, hiHz = 0.0f;
    bool operator==(const MutedRange& o) const noexcept { return loHz == o.loHz && hiHz == o.hiHz; }
    bool operator!=(const MutedRange& o) const noexcept { return ! (*this == o); }
};
inline constexpr int kMaxModeEdits = 64;
inline constexpr int kMaxMutedRanges = 16;
inline constexpr const char* kModeEditsKey = "mode_edits";     // the cymbal block's list: {mode, hz, db, ring, muted}
inline constexpr const char* kMutedRangesKey = "muted_ranges"; // the cymbal block's list: {lo, hi} (Hz)

// Per cymbal. The defaults are the values of a bake without a tuning block. The sizzle chain's
// eight values are its own small struct (ChainSettings.h), kept as they are inside it; the jingle ring's five
// likewise (JingleSettings.h, decision 45).
struct CymbalTuning : ChainSettings, JingleSettings
{
    double outputGainDb = 0.0;       // whole preset
    double edgeRemapExponent = 0.5;  // NPZ velocity remap of edge strikes (0.5: sqrt)
    double tauRefMs = 0.0;           // hertz_vel_scale contact time at velocity 1 (presets without velocity tables)
    double ringLength = 1.0;         // multiplier of the baked T60 (t60_scale)
    // Per one-third-octave band: a further multiplier of the T60 of its modes (on top of
    // ringLength). 1 everywhere: no change.
    std::array<double, kExcitationBands> ringBand = kUnitBands;
    // Kept onset (edge strikes with a band envelope): the ring length scales the envelope's
    // time after this, k + (t - k) / (ring length x per-band ring length). 0 .. 300 ms.
    double edgeRingKeepMs = 60.0;
    double wanderDepth = 0.0, wanderRateHz = 1.5;
    double edgeWanderDepth = 0.0, edgeWanderRate = 0.0;
    double mfDepth = 0.0, mfTau = 5.0, mfMin = 0.3, mfMax = 1.0;
    double mfWBow = 0.5, mfWEdge = 1.0, mfWBell = 0.1, mfLoHz = 500.0, mfHiHz = 4000.0;
    double lfDepth = 0.0, lfTau = 5.0, lfMin = 0.3, lfMax = 1.0, lfCutoffHz = 2000.0;
    double lfWBow = 0.5, lfWEdge = 1.0, lfWBell = 0.1, lfWanderRateBoost = 0.0;
    double edgeEnvWindowS = 1.5;     // NPZ band envelope window after an edge strike
    bool frameDecayRestart = true;   // in-frame decay restarting every 20 ms (false: none)
    // EDGE ONSET ENVELOPE: whether an edge strike's level follows the NPZ band envelope for
    // the window (presets with NPZ edge data; the bake's edge_npz.envelope_active).
    bool edgeEnvelope = false;
    // EDGE VOICE FROM BOW, 0 .. 100 % (presets with NPZ edge data): within each envelope band
    // the edge's long-ringing modes take the bow's mode pattern (edgeVoiceVelw). 0: the bake's
    // velw.
    double edgeVoiceFromBow = 0.0;
    // HIT VARIATION (docs/TUNING.md): on, each strike's position moves by U(-spread, spread)
    // (mirrored at 0 and 1, never across 0.45) and its velocity is multiplied by
    // 1 + U(-spread, spread), from the engine's own random stream for it. Off: as without it.
    bool hitVariation = false;
    // ZERO START (docs/TUNING.md; a test, docs/PORT_MAP.md, "ZERO START"): on, each new strike starts every mode
    // where its output is zero (its polarity still from the strike's drawn phase), so a strike never makes the
    // output jump. Off: as before.
    bool zeroStart = false;
    // MERGE FADE (docs/TUNING.md; a test, docs/PORT_MAP.md "ZERO START"): on, when the pool is full and two strikes
    // that still follow their envelopes must be merged, their level moves to the merged level over one control block
    // instead of at once. Off: as before.
    bool mergeFade = false;
    // FIXED PHASES (docs/TUNING.md; a test, docs/PORT_MAP.md "FIXED PHASES"): on, every strike starts each mode (and
    // each twin lane) at the same phase, fixed per preset, so repeated hits keep their stereo image. Default on
    // (live-engine decision 36, so a bake's tuning block without the key gives on); off: the old behaviour.
    bool fixedPhases = true;
    // SPACED STEREO (docs/TUNING.md, "Spaced stereo (test)"; a test, docs/PORT_MAP.md "SPACED STEREO"): on, each
    // tone keeps its level per side but drops its sign, and instead gets a fixed left/right phase difference set
    // by the cymbal's size, as a spaced pair of mics hears it (spacedStereoHalfAngles). Default on (decision 36);
    // off: the old behaviour.
    bool spacedStereo = true;
    double hitPositionSpread = 0.04;   // position units (0 edge, 0.5 bow, 1 bell), 0 .. 0.15
    double hitVelocitySpreadPct = 3.0; // %, 0 .. 15
    // HIT VARIATION's stick scatter and brightness spread (docs/TUNING.md "Hit variation"; docs/PORT_MAP.md, live-
    // engine decision 37), with HIT VARIATION on: STICK SCATTER, how far the stick lands from its spot (sigma, in,
    // 0 .. 2); PLATE THICKNESS, the plate under a bow strike (mm, 0.40 .. 3); BRIGHTNESS SPREAD, each hit's random
    // tilt above 1 kHz (dB per octave, 0 .. 2). At 0, 1.00 and 0 every preset plays as before.
    double hitScatterIn = 0.0;
    double plateThicknessMm = 1.0;
    double hitBrightnessSpreadDb = 0.0;
    // A preset made of parts (docs/TUNING.md, "PITCH", "NOISE LEVEL"; docs/PORT_MAP.md, live-engine decisions 39
    // and 40), on a part's bake with a stack block: PITCH, the part's pitch (semitones, -12 .. +12; a change
    // rebuilds the part, as RING LENGTH does); NOISE LEVEL, its round-robin strikes' band noise (dB, -24 .. +6,
    // parts with noise only), for strikes after the change. Elsewhere they stay at 0 and do nothing.
    double pitchSemitones = 0.0;
    double noiseLevelDb = 0.0;
    // 14" HI HATS (docs/TUNING.md; bakes with a hihat block), at a strike's openness o at its note-on:
    // TIP OPEN LEVEL, how much of the closed tip/edge level difference an open TIP strike drops
    // at full opening ((1 - value x o) x the difference, %, 0 .. 100); TIP OPEN TICK, the TIP's
    // stick click raised by value x o (dB, 0 .. 12); RING FLOOR, each band's decay rate at least
    // value x the median of the 22 at that openness (TIP and EDGE; %, 0 .. 200, 0: none).
    double hhTipOpenLevel = 0.0;
    double hhTipOpenTickDb = 0.0;
    double hhRingFloor = 100.0;
    // 14" HI HATS open-hat options (docs/TUNING.md; all off by default): FREE RING, the fully open knot
    // as a single free cymbal (its free weights and smoothed envelope); TIP MODES, how far an open
    // TIP knot's mode weights lean towards the modes a tip strike favours (dB, 0 .. 20, 0: off);
    // MAX OPEN, the openness the pedal reaches at CC 127 (%, 75 .. 100).
    bool hhFreeRing = false;
    double hhTipModesDb = 0.0;
    double hhMaxOpen = 100.0;
    // 14" HI HATS foot splash (docs/TUNING.md; Kris, 2026-11-25): after a FOOT, a SPLASH strike when
    // the pedal's smoothed openness reaches SPLASH REOPEN (%, 5 .. 80) within SPLASH WINDOW (ms,
    // 50 .. 400) of it. From the next FOOT on.
    double hhSplashWindowMs = 150.0;
    double hhSplashReopen = 25.0;
    // FOOT RE-ARM (since 2026-12-28): after a FOOT, the smoothed openness (%, 10 .. 80) the pedal has to reach
    // before it can fire the next one, so a bounce of the foot after closing doesn't chick again. The bakes'
    // hihat.foot.rearm_above was this value until then (15 %); from the next pedal move on.
    double hhFootRearm = 15.0;
    // FOOT AT SHUT and SPLASH SOFTEN (since 2026-12-30; live-engine decisions 48 and 49, their fixed values until then):
    // the longest a FOOT read from a slow close waits for its hats to shut (ms, 0 .. 40; 0: struck at once, as before
    // decision 49), and the level a SPLASH long after its FOOT swells in from (dB, -40 .. 0; 0: no swell, as before
    // decision 48). From the next FOOT on.
    double hhFootShutMs = 40.0;
    double hhSplashSoftenDb = -30.0;
    // Energy cascade (FastEngine): while a band rings above the threshold, energy moves from
    // it into the bands above it. Amount 0: off. Bands are indices 0 .. 21 (as the band gains).
    double cascadeAmount = 0.0;        // 0 .. 1
    double cascadeThresholdDb = -12.0; // relative to the band's energy after a velocity-1 BOW strike
    double cascadeSpeedMs = 100.0;     // attack of the transfer, and its time constant at amount 1
    double cascadeReleaseMs = 150.0;   // how fast the transfer stops below the threshold
    double cascadeSpread = 2.0;        // how many bands up the energy goes (1 .. 6)
    double cascadeLowBand = 0.0, cascadeHighBand = 21.0; // the bands that take part
    // Mode sharing (FastEngine, live-engine decision 51): a mode ringing over its band's limit gives part of its
    // excess to the band's other ringing modes, so no mode rings on alone. Amount 0: off.
    double shareAmount = 0.0;      // 0 .. 2 (x the hand-over rate)
    double shareEdgeAmount = 1.0;  // x Amount while an envelope strike (an edge) plays its envelope window
    double shareLimitDb = 0.0;     // how far a mode may ring over its band's mean per mode before it gives (dB)
    double shareSpeedMs = 1000.0 / 3.0; // the hand-over's time constant at Amount 1
    double shareByRing = 1.0;      // 1: receivers share in proportion to 1 / T60; 0: evenly
    double shareLowBand = 11.0, shareHighBand = 21.0; // the bands that take part
    // MODES view (decision 52): the mode edits, in rising mode order (modeEditCount of them), and the muted
    // ranges (mutedRangeCount); saved in tuning files and sessions, only when there are any. Fixed size, so a
    // tuning copies without allocating.
    std::array<ModeEdit, kMaxModeEdits> modeEdits {};
    int modeEditCount = 0;
    std::array<MutedRange, kMaxMutedRanges> mutedRanges {};
    int mutedRangeCount = 0;
    // The MODES view's audition (SWEEP, MUTE RANGE before it is kept, SOLO, SOLO RANGE): the modes from
    // auditionLoHz to auditionHiHz (Hz) are silent, or with auditionSolo every other mode is. Off when
    // auditionHiHz <= auditionLoHz. Never saved, in files or sessions.
    double auditionLoHz = 0.0, auditionHiHz = 0.0;
    bool auditionSolo = false;
    // Loud-band damping (FastEngine): while a band rings above the threshold its modes decay
    // faster. Amount 0: off.
    double loudDampAmount = 0.0;        // 0 .. 4: decay rate x (1 + amount x how far above, capped)
    double loudDampThresholdDb = -12.0; // as the cascade's threshold
    double loudDampTilt = 0.0;          // -1 .. 1: more effect on the low (-) or high (+) bands
    // Re-hit damping (FastEngine): a strike first scales down what is already ringing by
    // amount x velocity x its articulation's weight, over the ramp time. Amount 0: off.
    double rehitDampAmount = 0.0;       // 0 .. 1
    double rehitDampTimeMs = 10.0;      // 1 .. 50 ms
    // Per articulation (bake slot order): its weight, 0 .. 2.
    std::array<double, kMaxArticulations> rehitWeight = [] {
        std::array<double, kMaxArticulations> a {};
        for (auto& x : a)
            x = 1.0;
        return a;
    }();
    // Stereo (stereoGains): per band the pan of its modes (-100 = L100, 0 = centre,
    // 100 = R100) and their width (%); the overall width (%) multiplies every band's. At
    // centre and 100 % every mode keeps its baked left and right gains. Engine-only: not on
    // the TUNING page, set from code or a bake's tuning block (kEngineOnlyCymbalKeys).
    std::array<double, kExcitationBands> panBands {};
    std::array<double, kExcitationBands> widthBands = kFullWidthBands;
    double stereoWidth = 100.0;
};

struct Tuning
{
    CymbalTuning cymbal;
    std::array<ArticulationTuning, kMaxArticulations> articulations {};
    int numArticulations = 0; // = the bake's slots, in bake order
};

// The JSON key of every numeric cymbal value (Python / bake names where they exist).
struct CymbalKey
{
    const char* key;
    double CymbalTuning::*member;
};
const std::vector<CymbalKey>& cymbalKeys();
constexpr const char* kFrameDecayRestartKey = "edge_frame_decay_restart";
constexpr const char* kEdgeEnvelopeKey = "edge_band_envelope";
constexpr const char* kRingBandsKey = "ring_length_bands";
constexpr const char* kPanBandsKey = "stereo_pan_bands";
constexpr const char* kWidthBandsKey = "stereo_width_bands";
constexpr double kPanMax = 100.0, kWidthMax = 200.0;
constexpr const char* kEdgeVoiceKey = "edge_voice_from_bow"; // EDGE VOICE FROM BOW, %
constexpr double kEdgeVoiceMax = 100.0;
constexpr const char* kHitVariationKey = "hit_variation"; // on / off; its spreads below
// The keys of removed tuning values (docs/PORT_MAP.md): read and ignored in old sessions, tuning files and
// bakes, never written. SHARED BLOOM's edge_shared_bloom (live-engine decision 33); the right-channel
// high-pass's right_highpass and right_highpass_hz (decision 36).
constexpr const char* kRemovedCymbalKeys[] = { "edge_shared_bloom", "right_highpass", "right_highpass_hz" };
inline bool isRemovedCymbalKey(const std::string& key) noexcept
{
    for (const char* k : kRemovedCymbalKeys)
        if (key == k)
            return true;
    return false;
}
// The keys of the engine-only stereo values (docs/TUNING.md, "Engine-only stereo values"; live-engine
// decision 36): not on the TUNING page. A bake's tuning block sets them; tuning files and sessions never
// write them and ignore them on load (the bake's values stay).
constexpr const char* kEngineOnlyCymbalKeys[] = { kPanBandsKey, kWidthBandsKey, "stereo_width" };
inline bool isEngineOnlyCymbalKey(const std::string& key) noexcept
{
    for (const char* k : kEngineOnlyCymbalKeys)
        if (key == k)
            return true;
    return false;
}
constexpr const char* kZeroStartKey = "zero_start"; // ZERO START on / off (a test); written only when on
constexpr const char* kMergeFadeKey = "merge_fade"; // MERGE FADE on / off (a test); written only when on
// FIXED PHASES and SPACED STEREO on / off (tests, default on): always written, true or false; a tuning file or a
// session's stored tuning without one has it off (from before the defaults), a bake's tuning block without one on.
constexpr const char* kFixedPhasesKey = "fixed_phases";
constexpr const char* kSpacedStereoKey = "spaced_stereo";
constexpr const char* kHitPositionSpreadKey = "hit_position_spread";
constexpr const char* kHitVelocitySpreadKey = "hit_velocity_spread_pct";
constexpr double kHitPositionSpreadMax = 0.15, kHitVelocitySpreadMax = 15.0;
constexpr const char* kHitScatterKey = "hit_scatter_in";                    // STICK SCATTER, in
constexpr const char* kPlateThicknessKey = "plate_thickness_mm";            // PLATE THICKNESS, mm
constexpr const char* kHitBrightnessSpreadKey = "hit_brightness_spread_db"; // BRIGHTNESS SPREAD, dB per octave
constexpr double kHitScatterMax = 2.0, kPlateThicknessMin = 0.4, kPlateThicknessMax = 3.0, kHitBrightnessSpreadMax = 2.0;
constexpr const char* kPitchKey = "pitch_semitones";     // PITCH, semitones (stack parts)
constexpr const char* kNoiseLevelKey = "noise_level_db";   // NOISE LEVEL, dB (stack parts with noise)
constexpr double kPitchMin = -12.0, kPitchMax = 12.0, kNoiseLevelMin = -24.0, kNoiseLevelMax = 6.0;
constexpr const char* kHhTipOpenLevelKey = "hh_tip_open_level";  // TIP OPEN LEVEL, %
constexpr const char* kHhTipOpenTickKey = "hh_tip_open_tick_db"; // TIP OPEN TICK, dB
constexpr const char* kHhRingFloorKey = "hh_ring_floor";         // RING FLOOR, %
constexpr double kHhTipOpenLevelMax = 100.0, kHhTipOpenTickMax = 12.0, kHhRingFloorMax = 200.0;
constexpr const char* kHhFreeRingKey = "hh_free_ring";    // FREE RING, on / off
constexpr const char* kHhTipModesKey = "hh_tip_modes_db"; // TIP MODES, dB
constexpr const char* kHhMaxOpenKey = "hh_max_open";      // MAX OPEN, %
constexpr double kHhTipModesMax = 20.0, kHhMaxOpenMin = 75.0, kHhMaxOpenMax = 100.0;
constexpr const char* kHhSplashWindowKey = "hh_splash_window_ms"; // SPLASH WINDOW, ms
constexpr const char* kHhSplashReopenKey = "hh_splash_reopen";    // SPLASH REOPEN, %
constexpr double kHhSplashWindowMin = 50.0, kHhSplashWindowMax = 400.0, kHhSplashReopenMin = 5.0, kHhSplashReopenMax = 80.0;
constexpr const char* kHhFootRearmKey = "hh_foot_rearm"; // FOOT RE-ARM, %
constexpr double kHhFootRearmMin = 10.0, kHhFootRearmMax = 80.0;
constexpr const char* kHhFootShutKey = "hh_foot_shut_ms";         // FOOT AT SHUT, ms
constexpr const char* kHhSplashSoftenKey = "hh_splash_soften_db"; // SPLASH SOFTEN, dB
constexpr double kHhFootShutMax = 40.0, kHhSplashSoftenMin = -40.0;
// The bake's per-mode stereo gains, written by tools/apply_tuning.py (BakeData::gainL/gainR).
constexpr const char* kStereoKey = "stereo";
constexpr const char* kRehitWeightsKey = "rehit_damp_weights"; // {articulation id: weight}
constexpr double kRehitWeightMax = 2.0;
constexpr double kRingBandMin = 0.25, kRingBandMax = 4.0;
constexpr const char* kLevelKey = "level_db";
constexpr const char* kVel06Key = "vel_0.6_db";
constexpr const char* kVel03Key = "vel_0.3_db";
constexpr const char* kVelRangeKey = "velocity_range_db"; // VELOCITY RANGE, dB at velocity 1.0
constexpr double kVelRangeMax = 18.0;
constexpr const char* kBandGainsKey = "band_gains_db";
constexpr double kBandGainMinDb = -24.0, kBandGainMaxDb = 12.0;
constexpr const char* kOnsetDelayKey = "onset_delay_ms";
constexpr const char* kOnsetSpeedKey = "onset_speed";
// The SOFT layers (the keys above are the HARD layers).
constexpr const char* kOnsetDelaySoftKey = "onset_delay_ms_soft";
constexpr const char* kOnsetSpeedSoftKey = "onset_speed_soft";
constexpr const char* kAttackGainsSoftKey = "attack_band_gains_db_soft";
constexpr double kSoftLayerVelocity = 0.3, kHardLayerVelocity = 1.0;
constexpr double kOnsetDelayMinMs = -50.0, kOnsetDelayMaxMs = 200.0;
constexpr double kOnsetSpeedMin = 0.25, kOnsetSpeedMax = 4.0;
constexpr const char* kAttackGainsKey = "attack_band_gains_db";
constexpr const char* kAttackTimeKey = "attack_time_ms";
constexpr double kAttackGainMinDb = -12.0, kAttackGainMaxDb = 12.0;
constexpr double kAttackTimeMinMs = 10.0, kAttackTimeMaxMs = 1000.0;
constexpr const char* kBrightnessKey = "brightness_db_per_oct";
constexpr double kBrightnessMin = -6.0, kBrightnessMax = 6.0;
// Stick click (Python's parameter names).
constexpr const char* kStickGainKey = "stick_gain";
constexpr const char* kStickLoKey = "stick_bp_lo";
constexpr const char* kStickHiKey = "stick_bp_hi";
constexpr const char* kStickLenKey = "stick_len_ms";
constexpr const char* kStickDecayKey = "stick_decay_ms";
constexpr const char* kStickBowWeightKey = "stick_bow_weight";
constexpr const char* kStickBellWeightKey = "stick_bell_weight";
constexpr const char* kStickEdgeWeightKey = "stick_edge_weight";
constexpr double kStickWeightMax = 1.0;
constexpr double kStickGainMax = 24.0;
constexpr double kStickLoMinHz = 100.0, kStickLoMaxHz = 16000.0;
constexpr double kStickHiMinHz = 200.0, kStickHiMaxHz = 20000.0;
constexpr double kStickLenMinMs = 1.0, kStickLenMaxMs = 50.0;
constexpr double kStickDecayMinMs = 0.5, kStickDecayMaxMs = 50.0;
constexpr const char* kDoubletsKey = "doublets_pct"; // DOUBLETS, %
constexpr double kDoubletsMax = 200.0;
// EDGE SWELL (ArticulationTuning::swell*): its six keys and ranges. The handover's end lies at least
// kSwellGapMs after its start.
constexpr const char* kSwellAmountKey = "swell_amount_pct";
constexpr const char* kSwellFromKey = "swell_from";
constexpr const char* kSwellStartKey = "swell_start_ms";
constexpr const char* kSwellEndKey = "swell_end_ms";
constexpr const char* kSwellLevelKey = "swell_level_db";
constexpr const char* kSwellCapKey = "swell_edge_cap";
constexpr double kSwellAmountMax = 100.0, kSwellFromMax = 0.95, kSwellStartMaxMs = 200.0;
constexpr double kSwellEndMinMs = 5.0, kSwellEndMaxMs = 500.0, kSwellGapMs = 5.0;
constexpr double kSwellLevelMinDb = -12.0, kSwellLevelMaxDb = 18.0, kSwellCapMin = 0.05;

// The articulation id of a bake entry without an "articulation" key: its overlay, or its
// name in lower case (the loader's SlotData::id).
std::string articulationId(const std::string& entryName, const std::string& overlay);

// Level offset (dB) of the velocity curve at velocity v: 0 at 1.0, vel06Db at 0.6, vel03Db
// at 0.3, linear in log velocity in between and with the 0.6-to-0.3 slope below 0.3; plus the
// VELOCITY RANGE (velocityRangeDb). With every value at 0 it is exactly 0.
double velocityCurveDb(const ArticulationTuning& a, double v) noexcept;
// VELOCITY RANGE at velocity v: velRangeDb x smoothstep((v - 0.4) / 0.6), smoothstep(x) = x^2 (3 - 2x)
// with x clamped to 0 .. 1. Exactly 0 while velRangeDb is 0.
double velocityRangeDb(const ArticulationTuning& a, double v) noexcept;

// EDGE SWELL: the member of `a` a swell key names (nullptr: not a swell key), and the key's range.
double* swellValue(ArticulationTuning& a, const std::string& key) noexcept;
void swellRange(const std::string& key, double& lo, double& hi) noexcept;
// EDGE SWELL's share of a strike at engine velocity v with BLEND POSITION 2 at k (0 .. 1): k x amount / 100 x
// smoothstep((v - from) / (1 - from)), x clamped to 0 .. 1. Exactly 0 when k, the amount or v - from is 0 or less.
double swellShare(const ArticulationTuning& a, double k, double v) noexcept;

// Whether any band gain of the articulation is not 0 dB.
bool hasBandGains(const ArticulationTuning& a) noexcept;
// Whether any band of the articulation has an onset delay or a speed other than 1, in either layer.
bool hasOnsetShift(const ArticulationTuning& a) noexcept;
// Whether the SOFT and HARD layers differ: of the onset shift (delay or speed), of the attack gains.
bool hasShiftLayers(const ArticulationTuning& a) noexcept;
bool hasAttackLayers(const ArticulationTuning& a) noexcept;
// The weight of the SOFT layer for a strike at velocity v: 0 at 1.0, 1 at 0.3 and below,
// linear in log velocity in between (as the velocity curve).
double onsetLayerT(double v) noexcept;
// A strike's onset delays (ms), speeds and attack gains (dB) per band at SOFT weight t.
void layeredShift(const ArticulationTuning& a, double t, double* delayMs, double* speed) noexcept;
void layeredAttack(const ArticulationTuning& a, double t, double* attackDb) noexcept;
// Brightness vs velocity: the tilt (dB per octave around 1 kHz) of a strike at velocity v:
// 0 at 1.0, brightnessDbOct at 0.3, linear in log velocity, within +/-24 dB per octave.
double brightnessTiltDb(const ArticulationTuning& a, double v) noexcept;
// Brightness vs velocity as a strike applies it (docs/TUNING.md, live-engine decision 26): the
// natural log of each mode's gain, out[i] for lnF1k[i] = ln(f_i / 1 kHz), i < n. In dB, with
// L_i = log2(f_i / 1 kHz) and t = brightnessTiltDb: t(v) L_i at v >= 0.3, as before; below 0.3,
// t(0.3) L_i + min(0, (t(v) - t(0.3)) L_i), so the tilt beyond its 0.3 value only ever cuts a
// mode. Returns false and writes nothing where the strike has no tilt (as brightnessTiltDb 0).
// Does not allocate.
bool brightnessGainLn(const ArticulationTuning& a, double v, const double* lnF1k, int n, double* out) noexcept;
// Attack band gains from Nova-style onset gains: each band takes the gain (in dB) of the band
// of `edgesHz` (numGains bands, ascending edges) that contains its centre.
void attackFromOnsetGains(const double* gains, int numGains, const double* edgesHz,
                          std::array<double, kExcitationBands>& outDb) noexcept;
// Each mode's T60 for a ring length and per-band ring lengths: pythonT60 x ringLength x the
// factor of the mode's band (bands as for the band gains). With every factor 1 this is
// exactly pythonT60 x ringLength.
void tunedT60(const CymbalTuning& c, const double* pythonT60, const double* freqHz, int numModes, double* out) noexcept;
// MODES view (decision 52). Whether the tuning edits any mode's ring time; whether it changes any mode's output
// (an edit's level or mute, or the audition); whether two tunings ring, or sound out, the modes the same.
bool hasModeRings(const CymbalTuning& c) noexcept;
bool hasModeOutput(const CymbalTuning& c) noexcept;
bool sameModeRings(const CymbalTuning& a, const CymbalTuning& b) noexcept;
bool sameModeOutput(const CymbalTuning& a, const CymbalTuning& b) noexcept;
// Whether two tunings hold the same mode edits and muted ranges (every field, the audition aside).
inline bool sameModeEdits(const CymbalTuning& a, const CymbalTuning& b) noexcept
{
    if (a.modeEditCount != b.modeEditCount || a.mutedRangeCount != b.mutedRangeCount)
        return false;
    for (int e = 0; e < a.modeEditCount && e < kMaxModeEdits; ++e)
        if (a.modeEdits[size_t(e)] != b.modeEdits[size_t(e)])
            return false;
    for (int e = 0; e < a.mutedRangeCount && e < kMaxMutedRanges; ++e)
        if (a.mutedRanges[size_t(e)] != b.mutedRanges[size_t(e)])
            return false;
    return true;
}
// Whether the mode at freqHz is in one of the tuning's muted ranges.
inline bool inMutedRange(const CymbalTuning& c, double freqHz) noexcept
{
    for (int e = 0; e < c.mutedRangeCount && e < kMaxMutedRanges; ++e)
        if (freqHz >= double(c.mutedRanges[size_t(e)].loHz) && freqHz <= double(c.mutedRanges[size_t(e)].hiHz))
            return true;
    return false;
}
// Each mode's output factor from the mode edits, the muted ranges and the audition: out[k] for the mode at freqHz[k] (1: as it is).
void modeOutputFactors(const CymbalTuning& c, const double* freqHz, int numModes, double* out) noexcept;
// Each mode's excitation gain (linear) from the articulation's band gains: out[k] for the
// mode at freqHz[k], k < numModes. Does not allocate.
void excitationModeGains(const ArticulationTuning& a, const double* freqHz, int numModes, float* out) noexcept;

// Whether the stereo values differ from the baked stereo (centre, 100 %, 100 %).
bool hasStereo(const CymbalTuning& c) noexcept;
// Each mode's left and right output gains from its baked gains (the pick vectors) and the
// stereo values (docs/TUNING.md, STEREO). A mode's baked gains are a level,
// sqrt(L^2 + R^2), which stays, and a position from -1 (left) to 1 (right),
// atan2(|R|, |L|) / (pi / 4) - 1. Its new position is pan + position x band width x overall
// width, clamped to -1 .. 1; its gains are level x cos and level x sin of
// (position + 1) x pi / 4, with the signs of the baked gains. A band at centre and 100 %
// (overall width included) keeps the baked gains exactly. Bands as for the band gains.
// Does not allocate.
void stereoGains(const CymbalTuning& c, const double* pickL, const double* pickR, const double* freqHz, int numModes,
                 double* outL, double* outR) noexcept;

// SPACED STEREO (docs/TUNING.md, "Spaced stereo (test)"): the spaced pair's constants. tau_max = (s x D) / (2 x r x c),
// D the cymbal's diameter (the bake's geometry block): a point on the plate x from its centre, heard by two mics s
// apart at distance r, arrives with a time difference of about s x / (r c). 20" gives 592 us.
constexpr double kSpacedPairSpacingM = 0.80;  // s, the pair's spacing
constexpr double kSpacedPairDistanceM = 1.00; // r, its distance from the cymbal
constexpr double kSpeedOfSoundMps = 343.0;    // c
constexpr double kMetresPerInch = 0.0254;
// tau_max in seconds for a cymbal of `diameterIn` inches.
double spacedStereoTauMax(double diameterIn) noexcept;
// Each lane's fixed delay unit u_k in [0, 1) (the prototype's hash): key the mode's index in the bake's order (a
// twin's: its parent's). tau_k = (2 u_k - 1) x tau_max x w_k.
double spacedStereoUnit(int key) noexcept;
// Each lane's half phase difference phi_k / 2 as its cosine and sine (numModes values each: the bake's modes, added
// modes, then the twins if they are built). phi_k = omega_k tau_k, omega_k = 2 pi x the lane's own oscillator
// frequency (BakeData::oscFreqHz, a twin's own), tau_k = (2 u_k - 1) x tau_max x w_k, w_k = (the band width % / 100)
// x (the overall width % / 100) of the lane's band (bands as for the band gains): the stereo width values scale the
// spacing as well as the level spread. The engine plays each lane as gL Re(z e^{+i phi/2}) on the left and
// gR Re(z e^{-i phi/2}) on the right, gL and gR its output gains without their signs. Does not allocate.
void spacedStereoHalfAngles(const CymbalTuning& c, const BakeData& b, double* halfCos, double* halfSin) noexcept;

// EDGE VOICE FROM BOW (docs/TUNING.md). Each mode's weight alpha: per envelope band, over
// the band's modes with exc_norm > 0 (at least 2; else 0), clamp((log2(T60 / median T60) + 1)
// / 2, 0, 1) with the baked T60; 0 for a mode with exc_norm 0. Written to `alpha` (numModes).
void edgeVoiceAlpha(const BakeData& b, double* alpha);
// The NPZ velw table (velocities x numModes) at `percent` %: per velocity row and envelope
// band, with a = percent / 100, each mode's new_i = (1 - a alpha_i) velw_i / |velw_band| +
// a alpha_i exc_i / |exc_band|, scaled to the band's velw norm. A band whose velw or exc_norm
// norm is 0 keeps its velw; at 0 % the table is the bake's. Off the audio thread (allocates).
void edgeVoiceVelw(const BakeData& b, double percent, double* out);
// The same for envelope data z with edge_npz's bands (edge_npz, or an entry's own): z's velw, edge_npz's alpha.
void voiceVelw(const BakeData& b, const EdgeNpz& z, double percent, double* out);
// Every velw table an NPZ strike reads, at `percent` %: edge_npz's, then the own envelope data of each
// round-robin row on it (decision 42; StackRow::ownData), in entry order. voiceTablesSize: their length (edge_npz's
// velw size for a bake without such rows). Off the audio thread (allocates).
size_t voiceTablesSize(const BakeData& b);
void voiceTables(const BakeData& b, double percent, double* out);

// Per-mode weights of the LF and MF scales (multi_strike_engine_v19.py lines 391-405).
double lfSigmoid(double freqHz, double cutoffHz) noexcept;
double mfBandpass(double freqHz, double loHz, double hiHz) noexcept;

// Writes `t` into the bake: parameters, the per-mode arrays that follow from them (T60,
// LFO rates, LF and MF weights, stereo gains), the NPZ edge settings and every slot's values.
// Arrays are recomputed only where a value differs from the bake's own value, so the untuned
// values stay bit-exact. Allocates.
void applyTuning(BakeData& bake, const Tuning& t);

// The bake's "tuning" block (format of docs/TUNING.md) read on top of `base`; throws
// std::runtime_error on a malformed block.
Tuning parseTuningBlock(const json::Value& block, const BakeData& bake, const Tuning& base);

} // namespace cymbalis
