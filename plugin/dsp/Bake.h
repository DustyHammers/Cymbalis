// Bake.h — the engine's data, loaded from the JSON written by tools/bake_preset.py.
//
// loadBake() is PORT_MAP stage 0. It parses every array, proves the parse is
// bit-exact (per-array FNV-1a checksums), re-derives the pick vectors and LFO
// tables from the baked PCG64 states, and compares them bit-for-bit with
// numpy's values. It then refuses bakes that need a mechanism this engine does
// not implement yet (anything after stage 2). Every problem throws BakeError.
#pragma once

#include <cstdint>

#include "Json.h"
#include "Pcg64.h"
#include "JingleSettings.h"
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

// The 14" HI HATS preset's strike model (docs/hihat_reference.py; docs/PORT_MAP.md, "Hi-hat"),
// written by tools/bake_hihat.py from presets/hihat/. A strike's band envelopes and mode
// weights come from these knots at the strike's openness and velocity (FastEngine).
struct HiHatKnot
{
    std::string id;
    int articulation = 0;         // 0 TIP, 1 EDGE, 2 SPLASH (the foot splash), 3 FOOT (its own chick)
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
    // Its tail (optional; empty: none): each band's decay rate (amplitude, 1/s) past its last frame, so a stored
    // envelope can stop once the band is a steady decay. Blended with a longer knot it goes on at this rate, and a
    // strike of knots that all have one rings on at their blend of these rates (else at its openness's rate).
    std::vector<double> tailRate;
};

struct HiHatData
{
    bool present = false;
    double frameS = 0.01;
    std::vector<HiHatKnot> knots;
    // Knot index of the closed TIP [0] and EDGE [1] knots at closedVelocity[0..2].
    int closed[2][3] = { { -1, -1, -1 }, { -1, -1, -1 } };
    double closedVelocity[3] = { 0.3, 0.6, 1.0 };
    std::vector<int> open;              // the open EDGE knots, openness ascending (at an opening with several, its loudest)
    // The open knots by articulation (0 TIP, 1 EDGE) and opening (gridOpenness ascending), each opening's knots by
    // velocity ascending. grid[1] holds every open EDGE knot; grid[0] the open TIP knots, at the EDGE's openings
    // (empty: a TIP strike at an opening plays the EDGE's knots, as before).
    std::vector<double> gridOpenness[2];
    std::vector<std::vector<int>> grid[2];
    int foot[3] = { -1, -1, -1 };       // FOOT's own knots at closedVelocity (none: FOOT plays the closed EDGE's rise)
    double maxRingS = 8.0;              // an open strike ends here at the latest (max_ring_s, 8 to 30 s; 8 when absent)
    std::vector<int> splash;            // the foot splash knots (SPLASH plays them), velocity ascending
    std::vector<double> rateOpenness;   // openness of each row of `rates`, ascending from 0
    std::vector<double> rates;          // rateOpenness x bands: each band's decay rate (amplitude, 1/s)
    double chokeRate = 6.91 / 0.3;      // the pedal choke's rate when fully closed (1/s)
    // FOOT: fires when the openness falls below footClosedBelow after it was at FOOT RE-ARM (the
    // tuning's hh_foot_rearm since 2026-12-28; footRearmAbove, the bake's foot.rearm_above, until
    // then, still read and checked) or more since the last one; its velocity is the openness drop per
    // second from the highest openness in the last footWindowS (FastEngine::footStrike), / footFullSpeed,
    // within footMinVelocity .. 1.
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
// The center rows (20" THIN FLAT RIDE's bell rows, which play its centre) count as the bow for the sizzle
// chain only (the owner, 2026-12-05: they need both its damping and its sizzle): its drive weight and its
// damping scale take position 0.5. Everything else about them keeps their own position.
inline bool chainCountsAsBow(const std::string& id) noexcept { return id == "center" || id == "center_shoulder"; }
// The rim strike (20" THIN FLAT RIDE's RIM, articulation id "rim") counts as the edge for the sizzle chain
// (the owner, 2026-12-05): its drive weight and its damping scale take position 0.0, whatever its own.
inline bool chainCountsAsEdge(const std::string& id) noexcept { return id == "rim"; }

// An entry's own mode weights and ring times (docs/PORT_MAP.md, live-engine decision 35; the entry's
// optional "own_modes" block, written by tools/add_strike_data.py): a strike on the entry couples only the
// listed modes, each with its own weight in place of the bank's excitation, velocity law and position
// weight, and rings each at its own time in place of the bank's. Rows are velocities; a strike between
// two rows interpolates the weights in dB and the ring times in log, and takes the end row outside them.
// The level, the tuning curves and every other value of the entry act as on any strike. present false:
// none (every entry but 20" THIN FLAT RIDE's RIM).
struct OwnModes
{
    bool present = false;
    std::vector<int> index;        // the listed modes, the bake's mode order, rising
    std::vector<double> velocity;  // the rows' velocities, rising within 0-1, at least two
    std::vector<double> lnWeight;  // rows x modes, row-major: ln of each mode's coupling weight
    std::vector<double> lnRingS;   // rows x modes, row-major: ln of each mode's ring time (s, to -60 dB)
    std::string source;            // the data file and its MD5
};

// A preset made of parts (docs/PORT_MAP.md, live-engine decisions 38 to 40): an entry's row, written by
// tools/add_stack_rows.py (`slots[].stack_row`). A round-robin row's capture: the envelope velocity row it
// strikes, its gain on the part's output, its mode share (frames x 22 bands: each band's envelope value times
// the share at the envelope's time) and its noise (frames x 22 bands: the band noise's RMS per channel on the
// output after the bake's output gain noise_output_gain_db, at velocity 1.0). Both are at the part's built pitch
// (StackPart::builtPitch): moved from the data's pitch when the part is built.
struct StackCapture
{
    std::string source;
    double velocity = 1.0;
    int envRow = 0;               // its row of the envelope data (edge_npz.velocities)
    double gainDb = 0.0, gain = 1.0;
    double shareFrameS = 0.01;
    int shareFrames = 0;
    std::vector<double> share;    // shareFrames x 22
    double noiseFrameS = 512.0 / 48000.0;
    int noiseFrames = 0;
    std::vector<double> noise;    // noiseFrames x 22; empty: no noise
};
constexpr int kMaxStackCaptures = 8; // a round-robin row's captures, at most
struct StackRow
{
    bool present = false;
    std::string label;
    bool roundRobin = false;
    double gainDb = 0.0, gain = 1.0; // a row that is not round robin (the chime's)
    std::vector<StackCapture> captures;
    // Decision 42: a round-robin row on its entry's own envelope data (slots[].envelope_npz; PRIMAL STACK's TIP
    // entries). Its strikes play that data wherever they land, never edge_npz, and the piece's edge values reach
    // it: at the values below (the bake's own, as loaded) the data plays its own remap exponent, window and
    // frame-decay restart; at any other value, that value.
    bool ownData = false;
    double pieceRemapExponent = 0.5, pieceWindowS = 1.5;
    bool pieceFrameDecayRestart = true;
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
    // Nothing in it is shared with edge_npz. present false: none (every bake but NOVA RIDE and
    // PRIMAL STACK's). A round-robin row on it (decision 42, stack.ownData) plays it at any position.
    EdgeNpz envelopeNpz;
    std::string envelopeSource; // its "source": the file it was taken from and that file's MD5
    OwnModes ownModes;          // optional: the entry's own mode weights and ring times
    StackRow stack;             // optional: the stack row that plays it (tools/add_stack_rows.py)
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

    // EDGE SWELL's loudness table (slots[].loudness_db_by_velocity, written by tools/set_loudness_tables.py from
    // cymbalis_trims --loudness; docs/TUNING.md, "EDGE SWELL"): the entry's level (dB) at each of loudnessV, the rms
    // over 0.2-1.5 s after a single strike (the two channels' mean power) on a fresh engine with HIT VARIATION off
    // and its level trim and velocity curve at 0 dB. Empty: none (no swell plays from or to the entry).
    std::vector<double> loudnessV, loudnessDb;
};

// Doublets (docs/PORT_MAP.md, live-engine decision 27; the bake's optional "doublets" block, written
// by tools/add_doublets_data.py): twin partners for modes of the bank. Twin t partners mode parent[t]
// at its frequency + splitHz[t] (the beat rate; the sign says above or below) with amplitude ratio[t]
// against it. The DOUBLETS tuning value (ArticulationTuning::doubletsPct) sets how much of each ratio
// a strike plays. The block alone changes nothing: the twins are lanes of an engine built from
// bakeWithTwins(), which the plugin builds only while an articulation's value is above 0.
struct DoubletData
{
    bool present = false;
    std::vector<int> parent;        // per twin: its parent mode (the bake's mode order)
    std::vector<double> splitHz;    // per twin: its frequency minus its parent's
    std::vector<double> ratio;      // per twin: its amplitude against its parent, in (0, 1]
    std::string sourcePath, sourceMd5;
};

// The edge tail (docs/PORT_MAP.md, live-engine decision 29; the bake's optional "edge_tail" block, written
// by tools/apply_refit.py from a preset's refit data): a gain per mode over time inside each envelope band
// of a strike that plays the edge's envelope data (edge_npz). lnGain holds the natural log of an amplitude
// gain per edge velocity row, snapshot and mode (numRows x numSnaps x numModes, row-major; numRows is the
// edge data's velocity rows). A row's value is 0 up to startS, linear from 0 to its first snapshot, linear
// between snapshots and held after the last. A strike mixes two rows by their share of its coupling
// (FastEngine). Without the block the engine plays as before.
struct EdgeTailData
{
    bool present = false;
    double startS = 0.0;
    std::vector<double> timesS;  // the snapshot times, rising, each after startS
    int numRows = 0, numSnaps = 0;
    std::vector<double> lnGain;  // numRows x numSnaps x numModes
    std::string sourcePath, sourceMd5;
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
    DoubletData doublets;
    EdgeTailData edgeTail;
    // Twins built (bakeWithTwins, FastEngine only): modes numBaseModes .. numModes - 1 are the twins,
    // mode numBaseModes + t the twin of doublets.parent[t]. Every per-mode value of a twin is its
    // parent's, its frequency included (so its bands, contact, brightness, stereo and decay are its
    // parent's); only its oscillator runs at oscFreqHz. Without twins numBaseModes == numModes.
    bool twinsBuilt = false;
    int numBaseModes = 0;
    double oscFreqHz(size_t i) const noexcept
    {
        return twinsBuilt && i >= size_t(numBaseModes) ? freqHz[i] + doublets.splitHz[i - size_t(numBaseModes)] : freqHz[i];
    }
    // The sizzle chain (docs/PORT_MAP.md, "Sizzle chain"; SizzleChain.h): the presets whose bake has
    // a chain block (20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN
    // RIDE and 20" MEDIUM NOVA RIDE) have a chain. refMs: the mean square of the output's 40-1000 Hz
    // band 0.3-1.0 s after a lone BOW strike at velocity 0.9, the chain's damping on, before the
    // output gain (tools/cymbalis_trims --chain-ref, stored by tools/set_chain_ref.py; 0: not
    // measured, no sizzle); seed: its random generator's, per preset.
    struct ChainData
    {
        bool present = false;
        double refMs = 0.0;
        std::uint64_t seed = 0;
    } chain;
    // The jingle ring (JingleLayer.h; docs/PORT_MAP.md, live-engine decision 45): not read from the bake but given by
    // the instrument layer's table when the preset library loads the part (shared/cymbal/Jingles.h), so no bake and
    // no delta's lock changes; a copy of the bake (a tuned copy, one at another pitch) keeps it.
    JingleSpec jingle;
    // The cymbal's size (docs/TUNING.md, "Spaced stereo (test)"): the bake's optional top-level geometry
    // block, written by tools/set_geometry.py; SPACED STEREO's spacing follows the diameter. Without the
    // block (an archived bake) 20" is assumed and the report says so.
    static constexpr double kAssumedDiameterIn = 20.0;
    struct GeometryData
    {
        bool present = false;
        double diameterIn = kAssumedDiameterIn;
    } geometry;

    // A part of a preset made of parts (docs/PORT_MAP.md, live-engine decisions 38 to 41): the bake's optional
    // top-level stack block, written by tools/add_stack_rows.py. dataPitch: the pitch its rows' share and noise
    // data are at (its piece's default); builtPitch: the pitch this BakeData was built at (PITCH: its modes moved
    // by 2^(p/12), its envelopes, share and noise data by bands, as decision 40 says); noise: whether its rows
    // carry band noise; noiseOutputGainDb: the output gain the noise data was measured after.
    struct StackPart
    {
        bool present = false;
        std::string preset, part, piece;
        double dataPitch = 0.0, builtPitch = 0.0;
        bool noise = false;
        double noiseOutputGainDb = 0.0;
        std::vector<double> bandEdgesHz; // 23
    } stack;

    EngineParams params;

    Pcg64 renderStream;  // strike phases: state when the plugin loads
    double phaseLow = 0.0, phaseHigh = 0.0;

    std::vector<SlotData> slots;
    json::Value overrides; // the overrides the bake was made with

    // Plugin tuning (docs/TUNING.md). `untuned` holds the bake's values without its tuning
    // block (level trims included), `tuning` the values in use. pythonT60S and
    // pythonLfoRateHz are the bake's arrays before the ring length and wander rate apply.
    Tuning untuned, tuning;
    // The bake's values as loaded, its tuning block applied. applyTuning leaves it: EDGE SWELL takes the EDGE
    // entry's level and velocity curve as baked from it (docs/PORT_MAP.md, live-engine decision 43).
    Tuning baked;
    bool hasTuningBlock = false;
    double outputGainDb = 0.0;
    std::vector<double> pythonT60S, pythonLfoRateHz;
    std::string path;
    std::vector<std::string> report; // what loadBake verified

    int slotIndex(const std::string& name) const;
};

// A part delta (PartDelta.h) is resolved against the base bake it names, in the same folder.
std::shared_ptr<const BakeData> loadBake(const std::string& path);
// The same from a bake held in memory as JSON text. `name` labels errors. A part delta is refused here
// and by loadBakeFromJson (it needs its base: delta::resolve first).
std::shared_ptr<const BakeData> loadBakeFromText(const std::string& text, const std::string& name);
// The same from a bake's JSON already parsed, or decoded from the packed form the plugin
// embeds (plugin/PackedBake.h): the same tree gives the same BakeData.
std::shared_ptr<const BakeData> loadBakeFromJson(const json::Value& root, const std::string& name);
// The same at another pitch (a stack part, docs/PORT_MAP.md, live-engine decision 40): the bake as if
// tools/scratch/pitch.py had moved it to `pitchSemitones` (-12 .. 12), in place of its tuning block's
// pitch_semitones. Throws BakeError for a bake without a stack block at a pitch other than 0.
std::shared_ptr<const BakeData> loadBakeFromJson(const json::Value& root, const std::string& name, double pitchSemitones);

// Whether the DOUBLETS tuning value applies to slot s of the bake: every articulation of a bake with
// a doublets block (not the hi-hat).
bool doubletsApply(const BakeData& b, size_t slot) noexcept;
// EDGE SWELL (docs/PORT_MAP.md, live-engine decision 43): whether its values apply to slot s of the bake: an
// entry struck on the bow (position above 0.25 and below 0.75; not the rim strike, which counts as the edge) of a
// bake with an entry named EDGE, neither the hi-hat nor a stack part. swellEdgeSlot: that EDGE entry, or -1 for a
// bake the swell does not apply to.
bool swellApplies(const BakeData& b, size_t slot) noexcept;
int swellEdgeSlot(const BakeData& b) noexcept;
// Whether the swell can play on slot s: it applies there and both the entry and the bake's EDGE entry have a loudness
// table (SlotData::loudnessDb). Without them it is off, whatever the values.
bool swellHasTables(const BakeData& b, size_t slot) noexcept;
// An entry's loudness at velocity v from its table (SlotData::loudnessDb): linear in dB between the points, the
// first value below the first point and the last above the last. 0 without a table.
double loudnessAt(const SlotData& s, double v) noexcept;
// Whether the cymbal plays its twins with tuning t: the bake has doublets and an articulation's DOUBLETS is
// above 0. Then it is built from bakeWithTwins(); otherwise from the bake itself, as without doublets.
bool doubletsOn(const BakeData& b, const Tuning& t) noexcept;
// A copy of `b` with its twins built (twinsBuilt): every per-mode array grows by one entry per twin,
// the parent's value (the twin's oscillator frequency is oscFreqHz). For FastEngine only (the slots'
// contact force rows, which only Engine reads, are left out). Throws BakeError for a bake without a
// doublets block, the hi-hat, or a bake with twins already. Allocates.
std::shared_ptr<const BakeData> bakeWithTwins(const BakeData& b);

} // namespace cymbalis
