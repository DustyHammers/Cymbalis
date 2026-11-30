// Bake.h — the engine's data, loaded from the JSON written by tools/bake_preset.py.
//
// loadBake() is PORT_MAP stage 0. It parses every array, proves the parse is
// bit-exact (per-array FNV-1a checksums), re-derives the pick vectors and LFO
// tables from the baked PCG64 states, and compares them bit-for-bit with
// numpy's values. It then refuses bakes that need a mechanism this engine does
// not implement yet (anything after stage 2). Every problem throws BakeError.
#pragma once

#include "Json.h"
#include "Pcg64.h"
#include "Tuning.h"

#include <array>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace cymbalis
{

struct BakeError : std::runtime_error
{
    using std::runtime_error::runtime_error;
};

struct VelocityTable
{
    std::vector<double> norms;  // measured velocities, ascending
    std::vector<double> curves; // numModes x numVel, row-major
    int numVel = 0;
};

// Engine-wide effective parameters: the base preset plus the bake's overrides. They are
// the same for every slot (loadBake checks this), so the engine stores them once.
struct EngineParams
{
    // Stage 3: per-mode contact (_apply_strike lines 1067-1093)
    bool contactPermode = false; // tip_contact_ms > 0 and permode_contact
    double tipTau0 = 3.0, tipTauMax = 10.0;
    double shldTau0 = 10.0, shldTauMax = 35.0;
    double sigmaRatio = 0.35;

    // Stage 4: LFO wander (lines 864-867, 1114-1119)
    double wanderDepth = 0.0, wanderRateHz = 1.5;
    double edgeWanderDepth = 0.0, edgeWanderRate = 0.0;

    // Stage 5: LF accumulator (render() lines 652-672): the LF scale (boost when
    // lf_max_scale > 1, else suppress; FastEngine applies it in both modes, PORT_MAP
    // live-engine decision 6) and the wander-rate boost.
    double lfDepth = 0.0, lfTau = 5.0, lfMin = 0.3, lfMax = 1.0;
    double lfWEdge = 1.0, lfWBow = 0.5, lfWBell = 0.1;
    double lfWanderRateBoost = 0.0;
    double lfCutoffHz = 2000.0;

    // Stage 6: velocity-dependent T60 (lines 1127-1130, 861-862)
    double velLenTilt = 0.0, velLenTiltRef = 0.787;

    // Stage 7: MF accumulator (render() lines 674-688, free ring lines 917-919)
    double mfDepth = 0.0, mfTau = 5.0, mfMin = 0.3, mfMax = 1.0;
    double mfWEdge = 1.0, mfWBow = 0.5, mfWBell = 0.1;
    double mfLoHz = 500.0, mfHiHz = 4000.0;

    // Stage 8: per-mode onset ramp (lines 621-650, 847-856, 895-901) and velocity tilt
    bool bandEnvOnset = false; // mode_pk_t data present
    double birthFrac = 0.5;    // band_env_birth_frac
    bool velTilt = false;      // vel_tilt data present

    // hertz_vel_scale (hertz_velocity.py), used by slots without a velocity participation
    // table (_apply_strike line 979): contact duration at velocity 1, ms.
    double tauRefMs = 0.0;
};

// NPZ-derived edge data (__init__ lines 329-345; 602 and Bettis). For a strike with
// edge_frac > 0.1 it replaces the coupling with a velocity-weighted table (velw, lines
// 1043-1061) and, when envelopeActive, drives each mode's level for onsetS seconds from a
// per-band envelope (lines 535-573, 869-894).
struct EdgeNpz
{
    bool present = false;
    std::vector<double> velocities; // measured velocities, ascending
    std::vector<double> velw;       // velocities x numModes, row-major
    std::vector<double> envelopes;  // velocities x numFrames x numBands, zero-padded
    int numFrames = 0, numBands = 0;
    std::vector<int> bandIndex;     // envelope band of each mode
    double frameDurS = 0.02;        // envelope frame length
    bool useVelw = true;            // edge_use_velw
    bool normalize = true;          // edge_velw_normalize
    double levelVelGainPower = 0.7; // exponent of the velocity level (line 1058)
    std::vector<double> rmsCorrection; // per band; empty = none (edge_rms_correction)
    // An edge band envelope file is set too (line 691), or the bake switches the envelope on
    // itself (edge_npz.envelope_set_by; Swish). The tuning can switch it (EDGE ONSET ENVELOPE).
    bool envelopeActive = false;
    double onsetS = 1.5;            // edge_band_env_onset_s
    double frameDecayPeriodS = 0.02; // the in-frame decay restarts every 20 ms (line 889)
    // Plugin tuning (docs/TUNING.md): the exponent of the velw velocity remap (line 1049:
    // 0.5, sqrt) and whether the in-frame decay restarts every frame (false: no in-frame
    // decay; the level follows the band envelope alone).
    double remapExponent = 0.5;
    bool frameDecayRestart = true;
    // EDGE VOICE FROM BOW (docs/TUNING.md): each mode's weight alpha, from the baked T60 and
    // exc_norm (edgeVoiceAlpha), computed at load. velw stays the bake's.
    std::vector<double> voiceAlpha;
    // A slot's block only (decision 25; "level_db_by_velocity"): a level in dB per velocity on
    // top of the level law, linear in velocity between points, the end values outside them.
    // Empty: none (edge_npz never has one).
    std::vector<double> levelTableV, levelTableDb;
};

// The HI-HAT preset's strike model (docs/hihat_reference.py; docs/PORT_MAP.md, "Hi-hat"),
// written by tools/bake_hihat.py from presets/hihat/. A strike's band envelopes and mode
// weights come from these knots at the strike's openness and velocity (FastEngine).
struct HiHatKnot
{
    std::string id;
    int articulation = 0;         // 0 TIP, 1 EDGE, 2 SPLASH (the foot splash)
    double openness = 0.0;        // 0 closed .. 1 fully open
    double velocity = 0.0;        // the velocity it was captured at
    int frames = 0;               // envelope frames (frameS each)
    std::vector<double> stick;    // bands x frames: the envelope with the strike fired at full level
    std::vector<double> raw;      // bands x frames: SPEAR's own envelope (the closed EDGE knots: FOOT; SPLASH)
    std::vector<double> weights;  // per mode, unit norm per band
    std::array<double, kExcitationBands> levelDb {}; // its level per band, first 100 ms after its peak
    // FREE RING (the fully open knot only; else empty): the knot as a single free cymbal, its
    // smoothed stick envelope (bands x frames) and its mode weights (unit norm per band).
    std::vector<double> stickFree, weightsFree;
};

struct HiHatData
{
    bool present = false;
    double frameS = 0.01;
    std::vector<HiHatKnot> knots;
    // Knot index of the closed TIP [0] and EDGE [1] knots at closedVelocity[0..2].
    int closed[2][3] = { { -1, -1, -1 }, { -1, -1, -1 } };
    double closedVelocity[3] = { 0.3, 0.6, 1.0 };
    std::vector<int> open;              // the open EDGE knots, openness ascending
    std::vector<int> splash;            // the foot splash knots (SPLASH plays them), velocity ascending
    std::vector<double> rateOpenness;   // openness of each row of `rates`, ascending from 0
    std::vector<double> rates;          // rateOpenness x bands: each band's decay rate (amplitude, 1/s)
    double chokeRate = 6.91 / 0.3;      // the pedal choke's rate when fully closed (1/s)
    // FOOT: fires when the openness falls below footClosedBelow after it was at
    // footRearmAbove or more since the last one; its velocity is the openness drop per second
    // over footWindowS, / footFullSpeed, within footMinVelocity .. 1.
    double footClosedBelow = 0.05, footRearmAbove = 0.15, footWindowS = 0.05, footFullSpeed = 10.0,
           footMinVelocity = 0.1;
    double pedalSmoothS = 0.01;         // one-pole time constant of the pedal's openness
    double endFadeS = 0.01;             // a strike ends with this fade after its envelope
    int maxFrames = 0;                  // the longest knot
    // The inferred bell (hihat.bell, 2026-11-29; docs/PORT_MAP.md, "Hi-hat"): per mode a gain on the
    // TIP strike, one row per knot of the TIP path. BELL's and BELL_SHOULDER's strikes multiply their
    // couplings by the row of the knot whose mode weights the strike takes (FastEngine). Empty: no bell.
    std::vector<double> bellGains;           // rows x modes
    int bellClosedRow[3] = { -1, -1, -1 };   // the row of the closed TIP knot at closedVelocity[i]
    std::vector<int> bellOpenRow;            // the row of each open EDGE knot, in `open`'s order
};

// The hi-hat's articulations (docs/PORT_MAP.md, "Hi-hat"): those that strike on the TIP path (TIP,
// BELL and its shoulder copy, the bow's shoulder copy: the same envelope, knots, weights and openness
// rules), and those of them that take the bell gains.
inline bool hiHatTipPath(const std::string& id) noexcept
{
    return id == "tip" || id == "bell" || id == "bell_shoulder" || id == "bow_shoulder";
}
inline bool hiHatBellGains(const std::string& id) noexcept { return id == "bell" || id == "bell_shoulder"; }

// The noise layer (bake block "noise", written by tools/add_noise_data.py and calibrated by
// tools/cymbalis_trims --noise-gains; docs/PORT_MAP.md, live-engine decision 27): per set, the energy
// per band and 10 ms frame of the partials the modal bank drops from its captures. FastEngine plays
// it back as band noise added after the modal output, from a strike whose articulation's NOISE LAYER
// is above 0 and whose path reaches a set.
enum class NoisePath
{
    modal,       // the `bow` and `bell` sets, blended by the strike's bell fraction
    edge,        // the `edge` set: a strike on the NPZ edge path (edge fraction above 0.1)
    ownEnvelope  // a slot's own envelope data (decision 25): the set whose home slot it is
};

struct NoiseCapture
{
    std::string name;
    double velocity = 0.0;
    double frameS = 0.01;
    int frames = 0;
    std::vector<double> dropped; // bands x frames (kExcitationBands)
    std::array<double, kExcitationBands> keptRef {};
    // gain_db per band (NaN: no noise in the band) and the power factor 10^(gain_db / 10) (0: none).
    std::array<double, kExcitationBands> gainDb {};
    std::array<double, kExcitationBands> gainPow {};
};

struct NoiseSet
{
    std::string name;     // the data's articulation: bow, bell, edge, bow_shoulder
    std::string homeSlot; // the entry it was captured on
    int home = -1;        // its slot index
    NoisePath path = NoisePath::modal;
    std::vector<NoiseCapture> captures; // velocity ascending
};

struct NoiseData
{
    bool present = false;
    double fminHz = 300.0;
    std::string sourcePath, sourceMd5;
    std::vector<NoiseSet> sets;
    int bow = -1, bell = -1, edge = -1; // set indices (-1: none)
    std::vector<int> ownSet;            // per slot: the own-envelope set whose home it is (-1: none)
    // The bands with a gain in some capture (the engine filters only these).
    std::array<bool, kExcitationBands> bandOn {};
};

struct SlotData
{
    std::string name;
    std::string overlay;       // empty = no overlay
    // The articulation id (docs/TUNING.md): the entry's "articulation" key, else its overlay,
    // else its name in lower case. Unique within a bake.
    std::string id;
    std::string copyOf;        // the entry this one copies ("copy_of"), empty for the preset's own entries
    double position = 0.0;     // 0 edge, 0.5 bow, 1 bell
    // Optional (plugin bake; docs/PORT_MAP.md, live-engine decision 25): this slot's own envelope
    // data (slots[].envelope_npz), in edge_npz's format and read by the same reader, with its own
    // window (onset_s), velocity remap exponent and frame-decay restart. A strike on the slot
    // with an edge fraction of 0.1 or less follows it as an edge NPZ strike follows edge_npz.
    // Nothing in it is shared with edge_npz. present false: none (every bake but NOVA RIDE).
    EdgeNpz envelopeNpz;
    std::string envelopeSource; // its "source": the file it was taken from and that file's MD5
    double calibScalar = 1.0;  // the slot engine's _calib_scalar
    // Plugin tuning of this articulation (docs/TUNING.md): its velocity curve (level offsets
    // at velocity 0.6 and 0.3 on top of the level law) and its excitation band gains
    // (slots[].excitation_band_gains_db). levelDb is unused here: see levelTrim.
    ArticulationTuning articulation;
    // Level trim (plugin bake only), as a gain: level_trim.gain_db of the bake, measured
    // with FastEngine so that a velocity-0.9 strike at the base position matches BOW (tip)
    // by 1-second RMS, and editable by hand. 1.0 when the bake has none. FastEngine applies
    // it with the calibration; Engine, the Python-matching path, does not.
    double levelTrim = 1.0;
    // Skip threshold factor (plugin bake only): skip_threshold.rel of the bake, measured with
    // FastEngine (tools/cymbalis_trims --skip-thresholds) so that rel x calibration x trim lies
    // 140 dB below a velocity-1.0 hit on this slot (docs/PORT_MAP.md, "One silence rule: 140 dB
    // below a full hit"). 0 when the bake has none: FastEngine then uses ampSkipThreshold, as
    // Engine, the Python-matching path, always does.
    double skipThresholdRel = 0.0;
    VelocityTable bowVp;
    bool hasBellVp = false;
    VelocityTable bellVp;
    double velGainPower = 1.0;
    double edgeLevelBoost = 1.0;
    // false: no velocity participation table; the bow velocity response is hertz_vel_scale.
    bool hasBowVp = true;

    // Stage 9: onset band gains of this slot's overlay (lines 425-442, 902-913).
    bool onsetGainsActive = false;
    // The bake sets this articulation's attack band gains itself (slots[].attack_band_gains,
    // docs/TUNING.md); otherwise they come from its onset gains.
    bool attackTuned = false;
    std::vector<double> onsetGains; // per band (9 bands)
    double onsetTauS = 0.08;

    // Stage 3: contact force matrix for this slot's position, numModes x contactLen,
    // row-major. Each row is DC-normalised. Empty when contact is off.
    std::vector<double> contactForce;
    int contactLen = 0;
};

struct BakeData
{
    int formatVersion = 0;
    double sampleRate = 0.0;
    int numModes = 0;
    // Modes added to the preset's own bank by a step after the bake (tools/apply_nova_edge_v2.py:
    // NOVA RIDE's edge-only modes, docs/PORT_MAP.md, "NOVA RIDE edge v2"), by index, ascending;
    // empty when there are none. The bake lists them ("added_modes"); they are inserted at their
    // frequency. Their seeded values (pick_l / pick_r, lfo_rate_hz / lfo_phase) are taken as baked;
    // the preset's own modes, in their order, are checked against the streams drawn for their
    // count (numOwnModes), and they draw the strike phases they drew before the modes were added.
    std::vector<int> addedModes;
    int numOwnModes = 0;
    // Modes whose stereo picks (pick_l / pick_r) are baked rather than seeded, by index, ascending
    // ("baked_picks"; NOVA RIDE's edge v2 stereo): the loader takes their picks as baked and checks
    // every other own mode's against the seed; lfo_rate_hz / lfo_phase stay seeded for every own mode.
    // Listed apart from addedModes (an added mode can be in both).
    std::vector<int> bakedPicks;

    double log1000 = 0.0;          // np.log(1000.0)
    double twoPi = 0.0;            // 2.*np.pi
    double ampSkipThreshold = 0.0; // Python skips a mode for a segment when |z| < this

    // Shared per-mode arrays (identical for every slot).
    std::vector<double> freqHz, t60S, driftHz, excNorm, edgeWeight, bellWeight;
    std::vector<double> pickL, pickR, lfoRateHz, lfoPhase;
    // Each mode's left and right output gains (docs/TUNING.md, STEREO): the pick vectors, or
    // the bake's stereo gains (written by tools/apply_tuning.py with its stereo values), or
    // the gains of the tuning block's stereo values. FastEngine plays these.
    std::vector<double> gainL, gainR;

    double hpSos[6] = {}; // b0 b1 b2 a0 a1 a2, right channel only

    // Per-sample mode step of the contact phase: exp(1j*2pi*f/SR) * exp(-ln1000/(T60*SR)).
    std::vector<double> modeStepRe, modeStepIm;

    // MF band-pass weight per mode (lines 399-405); empty when the MF accumulator is off.
    std::vector<double> mfBandpass;
    // LF sigmoid per mode, 1 / (1 + exp(-(f - lf_cutoff_hz) / 200)) (lines 391-397); empty
    // when the LF accumulator is off.
    std::vector<double> lfSigmoid;

    // Onset ramp data (stage 8): peak times per mode (indexed by mode position) and the
    // velocity tilt table (velocities x bands), its reference row and each mode's band.
    std::vector<double> pkTBow, pkTEdge;
    // Velocity-bracketed edge pk_t (Bettis format, render() lines 628-631): one row of
    // numModes per velocity. When present, pkTEdge is empty.
    std::vector<double> pkTEdgeByVel, pkTEdgeVelocities;
    std::vector<double> velTiltVelocities, velTiltFractions, velTiltReference;
    std::vector<int> velTiltModeBand;
    int velTiltBands = 0;

    // Onset-gain band of each mode (stage 9, lines 431-438), and the bands' edges (Hz).
    std::vector<int> bowOnsetModeBand;
    std::vector<double> bowOnsetBandEdges;

    EdgeNpz edgeNpz;
    HiHatData hihat;
    NoiseData noise;

    EngineParams params;

    Pcg64 renderStream;  // strike phases: state when the plugin loads
    double phaseLow = 0.0, phaseHigh = 0.0;

    std::vector<SlotData> slots;
    json::Value overrides; // the overrides the bake was made with

    // Plugin tuning (docs/TUNING.md). `untuned` holds the bake's values without its tuning
    // block (level trims included), `tuning` the values in use. pythonT60S and
    // pythonLfoRateHz are the bake's arrays before the ring length and wander rate apply.
    Tuning untuned, tuning;
    bool hasTuningBlock = false;
    double outputGainDb = 0.0;
    std::vector<double> pythonT60S, pythonLfoRateHz;
    std::string path;
    std::vector<std::string> report; // what loadBake verified

    int slotIndex(const std::string& name) const;
};

// Whether a strike of `slot` at its base position reaches a noise set (FastEngine::strike's choice of
// path: the edge set on the NPZ edge path, the slot's own set on its own envelope path, else the bow
// and bell sets by the bell fraction): where NOISE LAYER shows and may be set (docs/TUNING.md).
bool noiseLayerApplies(const BakeData& bake, size_t slot) noexcept;

std::shared_ptr<const BakeData> loadBake(const std::string& path);
// The same from a bake held in memory as JSON text. `name` labels errors.
std::shared_ptr<const BakeData> loadBakeFromText(const std::string& text, const std::string& name);
// The same from a bake's JSON already parsed, or decoded from the packed form the plugin
// embeds (plugin/PackedBake.h): the same tree gives the same BakeData.
std::shared_ptr<const BakeData> loadBakeFromJson(const json::Value& root, const std::string& name);

} // namespace cymbalis
