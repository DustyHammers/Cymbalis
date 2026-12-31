// FastEngine.h — the real-time Cymbalis engine used by the plugin.
//
// It renders the model of Engine (the exact port of Python V19) with the same strike logic,
// segment structure, live-engine decisions and contact phase, with one deliberate departure
// that Kris asked for (docs/PORT_MAP.md, "Superposition in the plugin"):
//
//   Each strike's own effects apply only to the energy that strike added. The onset band
//   gains and their tau, the edge onset ramp with its velocity tilt, and the
//   velocity-dependent decay (wash_damp / vel_len_tilt) belong to the strike. What stays
//   cymbal-wide, as in Python: the shared modal state (strikes add together), the LF and
//   MF accumulators' scales, the LF accumulator's wander-rate boost, and the wander itself.
//   For a single strike on its own this is the same computation as before. During a
//   strike's contact phase the whole state is output with only the cymbal-wide LF/MF gain
//   and wander phase (PORT_MAP f.4), so for those samples older strikes' gains and ramps
//   pause.
//
//   The LF and MF accumulators decay continuously; their scales are evaluated at every
//   control point and smoothed (one-pole, 20 ms). The LF scale applies in both its modes.
//   Each mode's wander phase is integrated over time, so changes of the wander rate and
//   depth never make it jump (PORT_MAP, "Live-engine decisions", decision 6).
//
// How it is computed:
//
//   - Every strike becomes a component: per mode, its complex amplitude, its own decay
//     and its own onset envelopes.
//   - Per mode, one recursive complex oscillator in float carries what all components share:
//     frequency, wander phase and the slowest decay a strike can have (T60 / the smallest
//     wash_damp of a velocity in 0..1), so every component's own decay relative to it only
//     ever falls. The oscillator is re-anchored from double at every control point (128
//     samples at 44.1/48 kHz, 256 at 88.2/96 kHz: about 2.8 ms).
//   - At each control point the components are summed into one complex amplitude per mode
//     (times the shared MF scale), four modes per vector, in float; within the block it is
//     interpolated linearly. The output of a mode is Re(oscillator x amplitude) times its
//     pick. A component whose onset ramp reaches 1 inside a block is rendered sample by
//     sample with the exact ramp there.
//   - Components are kept in a fixed pool. When it is full, two components whose envelopes
//     have settled and whose decays are closest are merged (amplitudes added, decay weighted
//     by energy); failing that, the two oldest are merged and their remaining onset
//     envelopes are dropped.
//   - Modes and components below the skip threshold stop being rendered: 140 dB below a
//     velocity-1.0 hit on the last slot struck (each slot's skip_threshold.rel x level, measured
//     by the bake; docs/PORT_MAP.md, "One silence rule"), or 1e-9 x level for a bake without it,
//     as Engine always uses.
//   - Every rate-dependent coefficient comes from the host sample rate: mode steps and the
//     contact force (Python's taus are 44.1 kHz samples).
//   - No right-channel high-pass: Python's render() filters the right channel at 120 Hz
//     (line 703); the plugin plays both channels as rendered (PORT_MAP, live-engine decision 36).
//   - Presets without velocity participation tables use hertz_vel_scale. Presets with NPZ
//     edge data (602, Bettis, Swish) take an edge strike's coupling from the NPZ velw tables
//     and, with a band envelope, drive that strike's level from it for the onset window
//     (PORT_MAP, "602 and Bettis", "Swish"). For those the shared oscillator carries no decay
//     and the control block is 1/7 or 1/8 of the envelope's 20 ms frame. The ring length
//     scales the envelope's time after a kept onset (PORT_MAP, live-engine decision 20).
//   - Energy cascade (docs/TUNING.md; PORT_MAP, plugin mechanism 10), off at amount 0: at
//     every control point the ringing energy of each one-third-octave band is measured; a
//     band above its threshold gives energy to the bands above it. The source modes are
//     scaled down through the shared oscillator's gain (every strike in them alike); the
//     energy arrives in the target modes as a component of its own (cascade component) that
//     decays with each mode's T60. Both change over the block, with no step.
//   - Loud-band damping (plugin mechanism 11), off at amount 0: from the same measurement,
//     the modes of a band above its threshold decay faster, through the same oscillator gain.
//   - Re-hit damping (plugin mechanism 12), off at amount 0: a strike scales the strikes
//     already ringing down over a short ramp, a gain per component evaluated at the control
//     points; the new strike's own energy is not scaled.
//   - Stick click (_add_transient lines 1194-1211; Swish's bow tip), off at gain 0: a strike
//     starts a band-passed noise burst from the strike-phase random sequence, mixed into
//     both channels. It is the engine's only noise source.
//   - 14" HI HATS (bakes with a hihat block, tools/bake_hihat.py; docs/PORT_MAP.md, "Hi-hat"): every
//     strike is an envelope strike whose band envelopes and mode weights are interpolated from
//     the bake's knots at the strike's openness and velocity (docs/hihat_reference.py), at the
//     strike; each mode's level is its weight x its band's envelope x a gain the pedal moves.
//     The pedal (setPedal) sets the openness, smoothed; a strike more open than the pedal now is
//     choked per band, and a TIP or EDGE strike less open than it opens up (HiHat.level_step):
//     once opened, its band levels follow a step of their own, which the envelope's dropouts
//     cannot move. The pedal closing fires FOOT itself. A TIP or EDGE strike rings on past its
//     captured envelope at its openness's rate (or its knots' own tails), to 120 dB under its peak or
//     the bake's max_ring_s; a FOOT ends with its envelope and a 10 ms fade. The shared oscillator carries no decay, and the pool
//     holds kMaxPool strikes, none merged: when it is full the quietest is replaced.
//
// Thread use: the constructor and prepare() allocate and must not run on the audio
// thread. strike() and process() never allocate, lock or touch files.
#pragma once

#include "Bake.h"
#include "Pcg64.h"
#include "JingleLayer.h"
#include "SizzleChain.h"
#include "StackNoise.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <vector>

namespace cymbalis
{

// The hi-hat's FOOT and SPLASH strength curves (the VELOCITY MAP's FOOT and SPLASH lanes, docs/VELOCITY_MAP.md; since
// 2026-12-30), owned by the instrument layer and read by the engine when the pedal fires a FOOT: at each FOOT velocity
// x 127 (0 .. 127) the velocity the FOOT, and the splash after it, is struck with (0 .. 1). A standard lane is not read.
struct PedalStrengthTables
{
    std::atomic<bool> footStandard { true }, splashStandard { true };
    std::array<std::atomic<float>, 128> foot {}, splash {};
};

class FastEngine
{
public:
    static constexpr int kMaxControlBlock = 256;
    static constexpr int kMaxContacts = 64;   // overlapping contacts before the oldest is flushed
    static constexpr int kMaxComponents = 24; // strikes kept apart before merging
    static constexpr int kMaxPool = 48;       // the hi-hat's strikes (never merged)
    // MERGE FADE (a test, docs/TUNING.md): two slots beyond the pool that hold a merged pair as it was,
    // for the blocks its level fades over. Never part of the pool's choices (free slot, merges, oldest).
    static constexpr int kFadeSpares = 2;
    static constexpr int kMaxEnvBandsTwins = 32; // envelope bands a bake with doublets may have (contactAtEnvelope)
    // The sizzle chain's damping scaled by where the stick lands (the owner, 2026-12-05, after listening to
    // the bounce damping: "Too much damping now"; the bow about half of it, the edge 75 % less): a strike's
    // divisor is 1 + s (d - 1), d the chain's divisor, s 0.25 at the edge (position 0), rising linearly to
    // 0.5 at the bow (0.5) and 0.5 from there to the bell (1), which takes the bow's half until the owner
    // says otherwise (docs/PORT_MAP.md, "Sizzle chain").
    static constexpr double kChainScaleEdge = 0.25, kChainScaleBow = 0.5;
    // The CHOKE's constants (decision 46; the prototype's round 3 R1 and round 4): the time to 60 dB down at CC 1 and
    // CC 127, the hand's lift, its grip's floor, the residual modes (sin^2 under this), and the bow's and bell's shares.
    static constexpr double kChokeSlowS = 1.2, kChokeFastS = 0.2651, kChokeLiftS = 0.03;
    static constexpr double kChokeGripFloor = 0.12, kChokeResidualSin2 = 0.25;
    static constexpr double kChokeBow = 0.95, kChokeBowResidual = 0.96, kChokeBell = 0.95 * 0.7;
    // The hand's rate is applied in steps (each one re-damps every component): when it has moved by this share of
    // the larger of its old and new rate, or this many per second, or reached where it goes.
    static constexpr double kChokeStepRel = 0.1, kChokeStepAbs = 0.3;
    static double chainScale(double position) noexcept
    {
        return position >= 0.5 ? kChainScaleBow
                               : kChainScaleEdge + (kChainScaleBow - kChainScaleEdge) * std::max(position, 0.0) / 0.5;
    }

    // Per-mode decay coefficients at one sample rate and control block: the decay rate
    // -ln(1000) / T60, the undamped per-sample step (contact phase), the shared oscillator's
    // per-sample and per-block steps (decay T60 / oscWash) and the contact's response H.
    // prepare() computes them; the live per-band ring lengths (Tuning window) compute them
    // off the audio thread (computeDecay) and hand them to setTuning.
    struct DecaySet
    {
        double sampleRate = 0.0;
        int controlBlock = 0;
        std::vector<double> negLambda, stepR, stepI, oscR, oscI, PKr, PKi, Hr, Hi;
        std::vector<float> H32r, H32i; // H in float, padded
    };
    // The control block at a rate (and the blocks per 20 ms frame with a band envelope).
    static int controlBlockFor(const BakeData& b, double sampleRate, int* frameBlocks = nullptr) noexcept;
    // The shared oscillator's wash_damp (0 with a band envelope).
    static double oscillatorWash(const BakeData& b, const EngineParams& p) noexcept;
    // The contact force at a rate, len x numModes. Allocates.
    static void contactForce(const BakeData& b, const EngineParams& p, double sampleRate, std::vector<double>& force,
                             int& len);
    // Every coefficient from each mode's decay rate (negLambda). Allocates only when `out`
    // does not have the bake's sizes.
    static void computeDecay(const BakeData& b, double sampleRate, int K, double oscWash, const double* negLambda,
                             const std::vector<double>& force, int contactLen, DecaySet& out);

    // Throws BakeError if the bake needs something this engine does not do.
    explicit FastEngine(std::shared_ptr<const BakeData> bake);

    const BakeData& bake() const noexcept { return *bake_; }
    int numSlots() const noexcept { return static_cast<int>(bake_->slots.size()); }
    int slotIndex(const std::string& name) const { return bake_->slotIndex(name); }

    // Sets the sample rate and computes every rate-dependent coefficient. Allocates.
    // The cymbal stops ringing; the engine clock (in seconds) and the strike-phase random
    // sequence continue from where they were (PORT_MAP live-engine decision 2).
    void prepare(double sampleRate);
    bool isPrepared() const noexcept { return sr_ > 0.0; }
    double sampleRate() const noexcept { return sr_; }
    int controlBlock() const noexcept { return K_; }

    // Strikes `slot` at `position` (0 edge, 0.5 bow, 1 bell) on the next sample that
    // process() renders. Call it between process() calls to place a strike exactly.
    void strike(int slot, double velocity, double position) noexcept;
    // The same with EDGE SWELL's scale k (BLEND POSITION 2, 0 .. 1; docs/PORT_MAP.md, live-engine decision 43):
    // a strike on an articulation with the swell's values hands over to a strike of the bake's EDGE entry with
    // the share k x amount x smoothstep((v - from) / (1 - from)). The engine finds the EDGE entry and the
    // loudness tables itself; without them, or with k or the share at 0, exactly the strike above.
    void strike(int slot, double velocity, double position, double swell) noexcept;
    // The same with the share itself (0 .. 1) in place of k x amount x smoothstep: the cymbal VELOCITY MAP's
    // edited EDGE SWELL lane (docs/VELOCITY_MAP.md). The hand-over's times, level and edge cap are the
    // articulation's as above; a share of 0, or no EDGE entry or tables, is exactly strike() without it.
    void strikeShare(int slot, double velocity, double position, double share) noexcept;
    // The share strike(slot, velocity, position, swell) would hand over at this velocity before HIT VARIATION
    // (for a display; 0 where the engine has no EDGE entry for the swell). Not on the audio thread's hot path.
    double swellShareAt(int slot, double swell, double velocity) const noexcept;

    // Renders numSamples of stereo output, overwriting left and right. On the hi-hat a FOOT
    // the pedal fires inside the span is struck at its sample.
    void process(float* left, float* right, int numSamples) noexcept;

    // 14" HI HATS only (otherwise nothing): the pedal's openness, 0 closed to 1 open, from the next
    // sample on, which the engine smooths (one-pole, the bake's pedalSmoothS); immediate: no
    // smoothing (a new engine taking over the pedal where it is). Does not allocate.
    void setPedal(double openness, bool immediate = false) noexcept;
    bool isHiHat() const noexcept { return hihat_; }
    // The smoothed openness at the next sample, the FOOT strikes fired so far, and the last
    // one's engine time and velocity.
    double pedalOpenness() const noexcept { return hihat_ ? pedalAt(timeSeconds()) : 0.0; }
    uint64_t footStrikes() const noexcept { return footStrikes_; }
    uint64_t splashStrikes() const noexcept { return splashStrikes_; } // the foot splashes the pedal played
    uint64_t swellJoins() const noexcept { return swellJoins_; }       // the EDGE SWELL edge strikes that joined
    double lastSplashTime() const noexcept { return lastSplashTime_; }  // the last one's engine time (-1: none)
    double lastFootTime() const noexcept { return lastFootTime_; }
    double lastFootVelocity() const noexcept { return lastFootVelocity_; }
    // The FOOT and SPLASH strength curves (nullptr: none, each FOOT and its splash at the velocity the pedal's close gives),
    // which must outlive the engine. Message or loader thread, before the engine plays.
    void setPedalStrength(const PedalStrengthTables* tables) noexcept { pedalStrength_ = tables; }

    // Takes over another engine's clock when it replaces it (a preset switch): the engine
    // clock continues from that engine's time. The strike-phase sequence is this engine's own,
    // from its preset's seed (as in Python). Does not allocate.
    void continueFrom(const FastEngine& previous) noexcept;
    // Nothing rings: no ringing mode, no running contact, no strike energy.
    bool isSilent() const noexcept;

    // The sizzle chain (SizzleChain.h; docs/PORT_MAP.md, "Sizzle chain"): only on a bake with a
    // chain block. On, the sizzle fades in over 50 ms; off, it fades out over 50 ms (its envelope
    // frozen at the switch). The damping follows the switch: every ringing strike takes it on and
    // loses it off, at the next strike or control point (a rate change only), as do new strikes;
    // while on it also follows the gate (DAMPING g, a step of 0.02 at a control point), and
    // envelope strikes take it through their coupling, which keeps what it lost when switched off;
    // off, the engine plays exactly as without a chain. Its drive is tracked either way. The
    // envelope env (1: a full hit's drive 0.5 s after it, the gate open), its mean over the last
    // process() (over its last span, from one MIDI event to the next), for the chain's drawing; the
    // drive and gate now, for checks.
    bool hasChain() const noexcept { return chain_.built(); }
    void setChain(bool on) noexcept;
    // The CHOKE (live-engine decision 46; docs/PORT_MAP.md, "CHOKE"): a hand on the cymbal, driven by a MIDI CC
    // (0..127; 0 lifts the hand, which is also the default). Every bake but a hi-hat's has it (the instrument layer
    // decides which presets play it). The hand closes over 30 % of the time it takes to bring a strike 60 dB down;
    // that time runs from 1.2 s (CC 1) to 0.265 s (CC 127). Applied at control points.
    bool hasChoke() const noexcept { return chokeBuilt_; }
    void setChoke(int cc) noexcept;
    double chokeRate() const noexcept { return chokeLam_; } // the hand's added decay rate now (1/s), for tests
    bool chainOn() const noexcept { return chain_.on(); }
    float chainEnvelope() const noexcept { return chain_.envelope(); }
    double chainDrive() const noexcept { return chain_.drive(); }
    double chainGate() const noexcept { return chain_.gate(); }
    int chainResonators() const noexcept { return chain_.numResonators(); }

    // The jingle ring (JingleLayer.h; docs/PORT_MAP.md, live-engine decision 45): only on a part the instrument
    // layer gives one (BakeData::jingle). On, the jingles fade in over 50 ms; off, they fade out over 50 ms and
    // clash no more. Its damping follows the switch as the sizzle chain's does (the same machinery: a part never
    // has both); on the hi-hat it acts on the band gains instead, by where each strike was struck. Off, the engine
    // plays exactly as without a ring. Each pair's shake, for the drawing; the drive, gate and clashes, for checks.
    bool hasJingles() const noexcept { return jingle_.built(); }
    void setJingles(bool on) noexcept;
    bool jinglesOn() const noexcept { return jingle_.on(); }
    float jingleShake(int pair) const noexcept { return jingle_.shake(pair); }
    double jingleDrive() const noexcept { return jingle_.drive(); }
    double jingleGate() const noexcept { return jingle_.gate(); }
    int jingleClashes() const noexcept { return jingle_.clashes(); }

#if CYMBALIS_TUNING
    // Tuning code only (CYMBALIS_TUNING, docs/TUNING.md): the live tuning values, every one but the ring
    // length (which needs a new bake: applyTuning). Per-strike values apply from the next
    // strike; the accumulators' values from the next control point, smoothed; wander depth
    // and rate at the next control point without a phase jump; the output gain smoothed.
    // modeGains holds every slot's per-mode excitation gains (slot s at s x numModes, from
    // excitationModeGains), precomputed off the audio thread; with nullptr they are computed
    // here from the band gains of `t`. A change of the per-band ring lengths takes `decay`,
    // computed off the audio thread for this engine's rate and control block (else it is
    // computed here), and applies it at the next control point: the ringing strikes decay
    // at the new rates from there, with no step. gainL and gainR are every mode's output
    // gains for the stereo values of `t` (stereoGains), computed off the audio thread;
    // nullptr: the bake's (BakeData::gainL, gainR). New gains go from one value to the other
    // over the next control block of the free phase (a change during a contact waits for its
    // end); while nothing rings they apply at once. velw is the NPZ velw tables for t's EDGE VOICE FROM BOW
    // (voiceTables, voiceTablesSize values), computed off the audio thread; nullptr: the tables stay. Does not
    // allocate.
    // spacedHalf: with SPACED STEREO on in `t`, each lane's cos (numModes values) then sin (numModes) of its half
    // phase difference for t's width values (spacedStereoHalfAngles), computed off the audio thread; nullptr: they
    // are computed here. Switching SPACED STEREO, or a width change with it on, moves the gains as a stereo
    // change does.
    void setTuning(const Tuning& t, const float* modeGains, const DecaySet* decay = nullptr,
                   const double* gainL = nullptr, const double* gainR = nullptr, const double* velw = nullptr,
                   const double* spacedHalf = nullptr) noexcept;
    // When each one-third-octave band of the slot's last strike peaks, in ms after the strike
    // (-1: the band has no energy in it, or the slot has not been struck): per mode the end of
    // its onset ramp, or with a band envelope when its envelope band peaks (after the onset
    // shift), else 0; per band the mean over its modes, weighted by their energy at the strike.
    const std::array<float, kExcitationBands>& onsetPeaksMs(int slot) const noexcept { return onsetPeakMs_[size_t(slot)]; }
#endif


    // Engine time of the next sample, in seconds since construction.
    double timeSeconds() const noexcept;
    uint64_t strikesApplied() const noexcept { return strikesApplied_; }
    int activeModes() const noexcept { return activeContacts_ > 0 ? n_ : nAct_; }
    int activeComponents() const noexcept;
    int contactLength() const noexcept { return contactLen_; }

    // PRIMAL STACK's round-robin rows (docs/PORT_MAP.md, live-engine decision 38): the capture the slot's last
    // strike played (-1: none yet, or the slot is not a round-robin row).
    int lastCapture(int slot) const noexcept
    {
        return slot >= 0 && size_t(slot) < stackLast_.size() ? stackLast_[size_t(slot)] : -1;
    }
    // Tests only (the reference check): every round-robin strike plays capture k (the row's last if it has
    // fewer), drawing nothing; -1 (the default) restores the random pick.
    void forceCapture(int k) noexcept { forcedCapture_ = k; }
    // PRIMAL STACK's noise layer (StackNoise.h; decision 39), on a part with noise: its voices, for the checks.
    // Tests only: setStackNoise(false) plays the modes alone (no strike adds noise; the default is on).
    const StackNoise& stackNoise() const noexcept { return noise_; }
    void setStackNoise(bool on) noexcept { noiseOn_ = on; }
    // Tests only (the reference check's eight strikes, each on a new engine with noise of its own): restarts the
    // noise layer's stream as sequence k (0: as the engine was built). Does not allocate.
    void seedStackNoise(uint64_t k) noexcept;

private:
    struct Contact
    {
        int k = 0; // next force sample
        std::vector<double> cr, ci;
    };

    // One strike's energy and its own envelopes. Per-mode arrays are indexed by mode.
    struct Component
    {
        bool used = false;
        bool pending = false;     // its contact is still running; Br/Bi hold the coupling
        bool chainDamped = false; // its epsK carry the sizzle chain's damping (chainDamp_, scaled by chainS)
        bool chokeDamped = false; // its epsK carry the choke's damping (chokeDamp_, scaled by chokeS)
        double jingleScale = 1.0; // the hi-hat with a jingle ring: its damping's scale (chainScale, by where it was struck)
        bool cascade = false;     // it holds the energy cascade's moved energy and nothing else
        uint64_t order = 0;       // creation order, for "oldest"
        int64_t contactStart = 0; // engine sample where its contact began
        double eps = 0.0;         // decay relative to the oscillator's (wash_damp - oscWash_), energy-weighted
        double tStrike = 0.0;     // engine time of the strike
        bool onsetOn = false;     // attack band gains (its articulation's; not blended to the edge)
        double onsetTau = 0.08, gm1Max = 0.0;
        bool rampOn = false;      // edge onset ramp
        double ptMax = 0.0;
        bool settled = true;      // its onset envelopes have run out: it only decays
        double env0 = 0.0, env1 = 0.0; // onset envelope at the current block's ends
        // NPZ edge band envelope (render() lines 535-573, 869-894): for its first onsetS
        // seconds this strike's level per mode is |coupling| x band envelope x the decay
        // since the start of the current 20 ms frame, instead of its decaying amplitude.
        bool envOn = false;
        int envV0 = 0;              // velocity interpolation of the envelopes: rows envV0, envV0 + 1
        double envVt = 0.0;         //   and the weight of the second
        double envScale = 1.0;      // 1 / peak of the interpolated envelope (line 549-550)
        int frameBlocksLeft = 0;    // control blocks until the in-frame decay restarts
        double envWindow = 1.5;     // its envelope window (edge_band_env_onset_s)
        bool frameRestart = true;   // its in-frame decay restarts every frame (else: none)
        // The NPZ envelope data it follows (envOn, not the hi-hat): edge_npz, or its slot's own
        // envelope_npz (decision 25). Read by startEnvelope, envelopeAt, restartFrames and
        // contactAtEnvelope.
        const EdgeNpz* npz = nullptr;
        // Its articulation's onset shift at the strike (docs/TUNING.md): band j's envelope
        // is read at (t - envDelay[j]) x envSpeed[j] (seconds). Only with envShift.
        bool envShift = false;
        std::array<float, kExcitationBands> envDelay {}, envSpeed {};
        // The ring length on its envelope at the strike (docs/TUNING.md, "Ring length"): per
        // envelope band 1 / its ring factor x, and the kept onset k (s). With envRing, band b's
        // envelope is read at te up to k and at k + (te - k) / x after it (ringTime).
        bool envRing = false;
        double envKeep = 0.06;
        std::vector<double> envRingInv;
        // A round-robin strike's capture (decision 38; nullptr otherwise): its mode share scales each band's
        // envelope value at the band's envelope time (envelopeModes).
        const StackCapture* stack = nullptr;
        // Per mode, padded to nPad_. The arrays the control loop streams are float.
        std::vector<float> Br, Bi;      // amplitude at the segment's reference time
        std::vector<float> D;           // its own decay since then, at the next control point
        std::vector<float> dmul, invDmul; // that decay over one control block, and its inverse
        std::vector<float> gm1;         // onset gain - 1
        std::vector<float> rc0, rsl;    // ramp = clamp(rc0 + rsl * t, 0, 1): bf, (1 - bf) / pt (1, 0: none)
        std::vector<double> epsK;       // wash_damp - oscWash_ (merged components differ per mode)
        // The sizzle chain (bakes with a chain block): the scale of its damping per mode, the strike's
        // chainScale() (merged components differ per mode, weighted by energy as epsK), and for envelope
        // strikes what one control block of the chain's extra decay leaves of E, exp(chainS x chainEnvLn_)
        // (chainEnvComponent; padded with 1).
        std::vector<double> chainS;
        std::vector<float> chainX;
        // The CHOKE (decision 46; bakes that have it): the strike's share of the hand's damping per mode, by where it was
        // struck (edge 1, bow 0.95 and its residual modes x 0.96, bell 0.665; merged components weighted by energy).
        // Envelope strikes take it through chainX with the chain's (chainEnvComponent).
        std::vector<double> chokeS;
        std::vector<double> pt;         // ramp peak time (0 = none)
        // Re-hit damping: a later strike scales this one by rhoA + (rhoB - rhoA) x
        // smoothstep((t - rhoT0) / rhoT) (rhoT0 < 0: from the start of the next free phase),
        // rho0 and rho1 at the current block's ends. Off: 1.
        bool rhoOn = false;
        double rhoA = 1.0, rhoB = 1.0, rhoT0 = 0.0, rhoT = 0.01;
        float rho0 = 1.0f, rho1 = 1.0f;
        // MERGE FADE (a test): fadeOut, a spare holding one of a merged pair as it was; fadeIn, the merged
        // component. Over the fade their contributions are weighted at the block's ends (sumBlock<, true>).
        bool fadeOut = false, fadeIn = false;
        // Envelope strikes only (allocated when the bake has an NPZ band envelope):
        std::vector<float> Er, Ei;      // |coupling| with this strike's phase
        std::vector<float> fd;          // in-frame decay at the next control point
        std::vector<float> em0, em1;    // band envelope of each mode at the block's ends
        std::vector<float> emax;        // largest band envelope of each mode (bound for dropping)
        // Hi-hat strikes only: this strike's own band envelopes, divided by their peak (bands x
        // (maxFrames + 1) floats, frameS apart; frame hhFrames - 1 is the zero the end fade
        // reaches), the openness it was struck at, and what the pedal does to it (HiHat.level_step
        // of docs/hihat_reference.py): per band the gain on its envelope at hhChokeT and the rate
        // its log changed at since (1/s), the gain at hhT1 (the current block's end), the choke's
        // extra decay rate (amplitude, 1/s), the band decay rates at its openness (floored at its
        // RING FLOOR x their median for TIP and EDGE, raw for FOOT), and each band's peak (the
        // envelope's, so the gain never takes a band above it).
        std::vector<float> hhEnv;
        int hhFrames = 0;
        double hhOpen = 0.0;
        bool hhChoke = false;           // struck open: the pedal can choke it
        // TIP and EDGE (not FOOT): the pedal opening after the strike opens it up, and past its
        // captured envelope it rings on at hhTail (its openness's rate, or its knots' own tails), to
        // -120 dB or the bake's max_ring_s.
        // hhOpened: it has opened up (from its first opening block on, its band levels follow
        // HiHat.level_step's opened step on every block, whatever the pedal does). hhOpenRef:
        // the highest openness the pedal has opened it to (o_ref, from its own), which the choke
        // measures from once it has opened, and hhRateRef the band rates there. hhRingFloor: RING
        // FLOOR at its note-on (a fraction of the median band rate; 0 for FOOT: the raw rates).
        bool hhOpens = false, hhOpened = false;
        double hhChokeT = 0.0, hhT1 = -1.0, hhOpenRef = 0.0, hhRingFloor = 1.0;
        std::array<double, kExcitationBands> hhGain {}, hhGain1 {}, hhExtra {}, hhRate0 {}, hhTail {}, hhLogRate {}, hhPeak {};
        // The hi-hat with a jingle ring: per band, its modes under 1 kHz's (300 Hz / f x |coupling|)^2, the ring's drive.
        std::array<double, kExcitationBands> hhJingleLow {};
        std::array<double, kExcitationBands> hhRateRef {};
        double hhScale = 0.0, hhLevel = 0.0; // its peak level (with its calibration), its loudest band now
        // SPLASH (the foot splash): struck as fully open (hhOpen 1, its rates at 1), it rings on as
        // a TIP or EDGE strike does, but its own choke replaces their choke and opening rule
        // (hiHatPedalStep): hhOMax is the highest smoothed openness since it was struck. Its
        // envelope is read hhEnvT0 seconds ahead of its strike time (from its FOOT's time). Where that is more than
        // kSplashSwellAfterS (a slow close: FOOT fired well before the pedal shut), it swells in over hhSwellS, twice
        // the time past it, instead of stepping in partway through its envelope (else 0: as struck).
        bool hhSplash = false;
        double hhOMax = 0.0, hhEnvT0 = 0.0, hhSwellS = 0.0, hhSwellK = 0.0; // hhSwellK: SPLASH SOFTEN at the strike, ln per dB x dB
        // The edge tail (docs/PORT_MAP.md, live-engine decision 29): a strike on edge_npz of a bake with
        // the edge_tail block. tailJ, tailW: the velw rows its coupling mixes (tailJ, tailJ + 1) and the
        // weight of the second (its remapped velocity, as npzCoupling). Per mode (the bake's modes; twins
        // take their parent's level): tailP, the second row's share of the mix, w velw[j+1] / ((1 - w)
        // velw[j] + w velw[j+1]) (-1: the mix is 0, gain 1); tailHold, the gain held after the last
        // snapshot. tcOwn: its two rows' gains running at its own envelope time (TailRun, tailAt).
        // A run: per mode the two rows' terms of the gain at the run's time, (1 - p) e^L_j and p e^L_j+1 (L
        // linear in envelope time between two snapshots, so each changes by the same ratio every control
        // block, ra and rb), and the gain g there; per band the envelope time, its rate (envelope seconds per
        // engine second), the snapshot interval (-1: before start_s, -2: held after the last snapshot), and
        // the interval and step the ratios are for. Seeded with exp where the time does not advance by a
        // block. any: some band is past start_s at t (else g is all 1). bound: an own run's interval moved
        // (the strike's level bound can come down, tailBound).
        struct TailRun
        {
            std::vector<double> a, b, ra, rb;
            std::vector<float> g;
            std::vector<double> te, rate, d;
            std::vector<int> seg, dseg;
            double t = -1.0;
            bool any = false, bound = false;
        };
        bool tailOn = false;
        int tailJ = 0;
        double tailW = 0.0;
        std::vector<float> tailP, tailHold;
        std::vector<float> tailPeak; // per envelope band: its envelope's peak, the level bound before the tail
        mutable TailRun tcOwn;
        // EDGE SWELL (decision 43): a hit's bow strike and its edge strike, from the hand-over's start (the edge's
        // join) to its end. swId: the hit (0: none), on the bow strike from the hit. While swOn its contribution
        // is scaled by its swell gain g(t) (the bow's cos(thetaMax r(t)), the edge's sin(thetaMax r(t)) x L,
        // r(t) = smoothstep((t - swStart) / (swEnd - swStart))) at the control points, apart from its amplitudes
        // (as a re-hit damping ramp's gain is, and with it: rho0 and rho1 hold their product, dr0 and dr1 the
        // damping's own and sw0 and sw1 the swell's); from swEnd on the gain is the constant swFin and goes into
        // the amplitudes (swOn off). swNow: the gain at the latest rebase.
        bool swOn = false, swEdge = false;
        uint64_t swId = 0;
        double swStart = 0.0, swEnd = 0.0, swTheta = 0.0, swL = 1.0, swFin = 1.0;
        float sw0 = 1.0f, sw1 = 1.0f, dr0 = 1.0f, dr1 = 1.0f, swNow = 1.0f;
    };

    // A component of one mode whose onset ramp reaches 1 inside the current block.
    struct KinkMode
    {
        double yr, yi;  // oscillator x amplitude
        int sa;         // ringing slot of the mode (its oscillator step)
        double dps;     // the component's own decay per sample
        double pl, pr, gm1, pt, te0, env0, env1;
        double dpl, dpr; // the output gains' step per sample during a gain ramp, else 0
        double ql, qr, dql, dqr; // SPACED STEREO: the output gains' imaginary parts and their steps (0 with it off)
        double g0, g1;  // cymbal-wide LF/MF gain at the block's ends
    };

    void processSpan(float* left, float* right, int numSamples) noexcept;
    void renderContactSample(float* left, float* right) noexcept;
    void renderContactRotated(float* left, float* right) noexcept;
    void endContactSample() noexcept;
    void renderFree(float* left, float* right, int n) noexcept;
    void beginControlBlock() noexcept;
    void sumComponents(double t0, double t1) noexcept;
    template <bool Rho, bool Fade, bool Chain>
    void sumBlock(double t0, double t1, int nS, int nO, int nR, int nE) noexcept;
    void cancelFade() noexcept;
    double rhoAt(const Component& c, double t) const noexcept;
    void dropQuietModes() noexcept;
    void renderKinks(float* left, float* right, int j0, int m) noexcept;
    void addKink(const Component& c, int mode, double d0, double te0) noexcept;
    template <int G, bool Ramp, bool Spaced>
    void kernel(int m) noexcept;
    void rebaseComponents() noexcept;
    template <bool Chain, bool Gain = false> // Gain: EDGE SWELL's gain g on the share (rebaseSwell)
    void addEnvelopeShare(Component& c, int j, float frac, float g = 1.0f) noexcept;
    void multiplyAmplitudes(Component& c, const float* ur, const float* ui) noexcept;
    void multiplyAmplitudes(float* re, float* im, const float* ur, const float* ui) noexcept;
    Component& allocateComponent() noexcept;
    void mergeComponents(Component& into, Component& from, bool dropEnvelopes) noexcept;
    void setDecay(Component& c, int mode) noexcept;
    void startFreePhase(bool sameGrid = false) noexcept;
    void takeDecay(DecaySet& d) noexcept;
    void applyDecay() noexcept;
    double wanderRate(double t) const noexcept;
    void smoothScalesTo(double t, double tTarget) noexcept;
    void smoothScalesTo(double t) noexcept { smoothScalesTo(t, t); }
    // Cymbal-wide LF x MF gain of one mode for the scales lf and mf (lines 914-919).
    double modeGain(size_t mode, double lf, double mf) const noexcept
    {
        return (1.0 + (lf - 1.0) * lfW_[mode]) * (1.0 + (mf - 1.0) * mfW_[mode]);
    }
    void cymbalWideAtStrike(double t) noexcept;
    void computeLfWeights() noexcept;
    void computeMfWeights() noexcept;
    void computeWanderTables() noexcept;
    void computeHertzRef() noexcept;
    void computeRemapTable() noexcept;
    void computeAttack(size_t slot) noexcept;
    void setMechanisms(const CymbalTuning& c) noexcept;
    void updateMechanisms() noexcept;
    void computeBandRef() noexcept;
    void bandBlock() noexcept;
    void startRehit(const Component& struck, int slot, double velocity) noexcept;
    // EDGE SWELL (docs/PORT_MAP.md, live-engine decision 43). planSwell: at a strike with swellK_ above 0, after
    // HIT VARIATION, its share, the edge strike's velocity and level, and whether it swells (swellPlan_).
    // holdSwellEdge: at the end of that strike, the edge strike built as strike() builds it, into a held slot
    // (not the pool, so nothing of it plays) with its own random draws after the bow's. joinSwell: at the first
    // control point of the free phase at or after the hand-over's start, the held strikes due there join the
    // pool, their state as if they had rung from the hit. swellGain: a component's swell gain at time t.
    // foldSwell: its gain g into its amplitudes (swOn off). rebaseSwell: rebaseComponents' step for a component
    // with swOn. initComponent: a component's arrays (the constructor's, for the pool and the held slots).
    void planSwell(int slot, double velocity) noexcept;
    void holdSwellEdge(Component& bow, double strikeTime) noexcept;
    void joinSwell() noexcept;
    static double swellGain(const Component& c, double t) noexcept;
    void foldSwell(Component& c, double g) noexcept;
    void rebaseSwell(Component& c, int j, float frac) noexcept;
    void initComponent(Component& c, size_t np) const;
    Component* cascadeComponent() noexcept;
    void commitBlockGains() noexcept;
    void clearBlockGains() noexcept;
    void renormOscillators() noexcept;
    void applyPendingWander(double t) noexcept;
    // Whether mode k's wander phase steps at every control block of the free phase: a ringing
    // mode, and from the first strike on every mode with wander.
    bool wanderSteps(size_t k) const noexcept;
    void stepWander(double qScale, double gW, bool newRate) noexcept;
    void updateWanderSmall() noexcept;
    void updateGainBounds() noexcept;
    // The largest output gain of a mode: of the gains in use and, during a ramp, its target.
    double outputBound(size_t mode) const noexcept;
    // Output gain ramps (stereo, setTuning): at a control point of the free phase, the end of
    // the last block's ramp and the start of a pending one; at a strike, the gains where the
    // ramp is and the rest of it pending.
    void endGainRamp() noexcept;
    void startGainRamp() noexcept;
    void interruptGainRamp() noexcept;
    // SPACED STEREO: the output gains for the stereo gains L, R (with their signs) into tgt*: with the switch on
    // (`spaced`) gL e^{+i phi/2} and gR e^{-i phi/2} from halfCos_ and halfSin_, gL = |L|, gR = |R|; off, L and R
    // as they are with no imaginary part. Returns whether an imaginary part is not 0.
    bool outputTargets(const double* L, const double* R, bool spaced) noexcept;
    void velocityParticipation(const VelocityTable& t, double v, double* out) const noexcept;
    void hertzVelocity(double velocity, double* out) const noexcept;
    // An NPZ strike's coupling from block z: its velw (the edge's: velw_, after EDGE VOICE FROM
    // BOW), its velocities remapped (remapTable, exponent remapExp), normalised as z says.
    void npzCoupling(const EdgeNpz& z, const double* velw, const double* remapTable, double remapExp, double velocity,
                     double* out) const noexcept;
    void startEnvelope(Component& c, double velocity) noexcept;
    void contactAtEnvelope(const Component& c, Contact& ct) noexcept;
    void startStick(int slot, double velocity, double position, double level) noexcept;
#if CYMBALIS_TUNING
    void onsetPeaks(const Component& c, int slot) noexcept;
#endif
    void renderStick(float* left, float* right, int n) noexcept;
    double envelopeAt(const Component& c, int band, double te) const noexcept;
    // tail false: without the edge tail (each band's envelope only).
    void envelopeModes(const Component& c, double t, float* em, bool tail = true) const noexcept;
    // The edge tail (decision 29): a strike's row mix, per-mode shares, held gains and level bound
    // (startEnvelope); its gains per mode (the bake's modes) at engine time t, moved on in a run at its
    // envelope times (nullptr while every band is still at 1); the largest gain of each of its modes; the
    // envelope times per band and their rates.
    void tailStrike(Component& c, double velocity) noexcept;
    const float* tailAt(const Component& c, Component::TailRun& r, double t) const noexcept;
    template <bool WithEm> // one band of a run moved to its envelope time (tailAt; envelopeModes with its level)
    bool tailBand(const Component& c, Component::TailRun& r, int band, double x, double rate, bool known, bool step,
                  float level, float* em) const noexcept;
    void tailBound(Component& c) noexcept; // the level bound from what the strike's gains can still reach
    void tailMax(const Component& c, double* out) const noexcept;
    void tailOwnTimes(const Component& c, double t, double* te, double* rate) const noexcept; // as envelopeModes reads them
    double ringTime(const Component& c, int band, double te) const noexcept;
    void computeEnvRing() noexcept;
    void varyHit(double& position, double& velocity) noexcept;
    void zeroStartPhases() noexcept;
    void fixedStartPhases() noexcept;
    void hitScatter(double zone) noexcept; // decision 37: each lane's g and brightness factor on this strike's phases
    double scatterGauss() noexcept;        // one N(0, 1) number from scatterRng_
    void restartFrames(Component& c, double elapsed) noexcept;
    void envelopeHandOver(Component& c, double t) noexcept; // an envelope strike at its window's end, or in a
                                                            // forced merge (decision 31)
    static void npzCouplingOf(const EdgeNpz& z, int n, const double* velw, const double* remapTable, double remapExp,
                              double velocity, double* out) noexcept;
    // The velw rows (j, j + 1) a strike at this velocity mixes and the weight of the second, as npzCouplingOf.
    static void tailRows(const EdgeNpz& z, const double* remapTable, double remapExp, double velocity, int& j,
                         double& w) noexcept;
    // 14" HI HATS (docs/PORT_MAP.md, "Hi-hat").
    void setupHiHat();
    void strikeHiHat(int slot, double velocity, double position) noexcept;
    double hiHatEnvelope(Component& c, int articulation, double openness, double velocity) noexcept;
    void hiHatClosedLevel(int articulation, double velocity, double* outDb) const noexcept;
    double hiHatEnvelopeAt(const Component& c, int band, double te) const noexcept;
    void hiHatRate(double openness, double* out, double floor) const noexcept;
    static double hiHatRateMedian(const double* rates) noexcept;
    // What the pedal does to a strike over a block (HiHat.level_step): none, the choke (closing),
    // or opening it up, with the opening's blend weight.
    enum class PedalStep
    {
        none,
        closing,
        opening
    };
    PedalStep hiHatPedalStep(Component& c, double t0, double t1, double& openNow, bool& rateDone, double& blend) noexcept;
    Component& allocateHiHat() noexcept;
    double pedalAt(double t) const noexcept;
    void footStrike() noexcept;
    void footFire(double v, double vSplash) noexcept;
    double pedalStrength(double v, bool splash) const noexcept; // v through the FOOT or SPLASH curve
    int envBandOf(int mode) const noexcept { return hihat_ ? modeBand_[size_t(mode)] : bake_->edgeNpz.bandIndex[size_t(mode)]; }

    std::shared_ptr<const BakeData> bake_;
    const int n_;

    // Values the plugin tuning can change (docs/TUNING.md): copies of the bake's, which the
    // engine reads instead of the bake. Only the live tuning changes them (setTuning).
    EngineParams params_;
    std::vector<double> slotTrim_;              // per slot: level trim (gain)
    std::vector<ArticulationTuning> slotCurve_; // per slot: velocity curve
    // Per slot: excitation gain of every mode (slot s at s x n_, from its band gains), and
    // whether any of them is not 1.
    std::vector<float> excGain_;
    std::vector<uint8_t> excGainOn_;
    // Each mode's one-third-octave band (excitationBand), and per slot whether its onset
    // shift (slotCurve_[s].delayMs, .speed) is not the identity.
    std::vector<uint8_t> modeBand_;
    std::vector<uint8_t> onsetShiftOn_;
    // Per slot: its attack band gains (docs/TUNING.md) as gain - 1 per band (0 within 1e-3 of
    // 0 dB; slot s at s x kExcitationBands), the largest |gain - 1| over the bands that have
    // modes, whether any is not 0, and the attack time constant (s).
    std::vector<double> attackGm1_, attackGm1Max_, attackTauS_;
    std::vector<uint8_t> attackOn_;
    // Per slot: whether the SOFT and HARD velocity layers differ, of its onset shift and of
    // its attack gains (docs/TUNING.md). Then a strike takes each band between them at its
    // velocity (strike*_ hold that strike's values); else the slot's values above.
    std::vector<uint8_t> shiftLayers_, attackLayers_;
    std::array<double, kExcitationBands> strikeDelay_ {}, strikeSpeed_ {}, strikeAttackDb_ {}, strikeGm1_ {};
#if CYMBALIS_TUNING
    std::vector<std::array<float, kExcitationBands>> onsetPeakMs_; // per slot (onsetPeaksMs)
#endif
    std::array<bool, kExcitationBands> bandHasModes_ {};
    // Brightness vs velocity: ln(f / 1 kHz) per mode.
    std::vector<double> logF1k_;
    double remapExp_ = 0.5;    // NPZ velocity remap exponent (0.5: sqrt, line 1049)
    double envWindowS_ = 1.5;  // NPZ band envelope window after an edge strike
    bool frameRestart_ = true; // the in-frame decay restarts every 20 ms
    double outGain_ = 1.0, outGainTarget_ = 1.0, outGainCoef_ = 1.0; // output gain, smoothed per sample
    // Wander changes from setTuning wait for the next control point.
    bool wanderPending_ = false;
    double pendingWanderDepth_ = 0.0, pendingWanderRateHz_ = 0.0;
    int nPad_ = 0; // n_ rounded up to the kernel's mode group
    double sr_ = 0.0;
    int K_ = 32;   // control block, samples

    // Engine clock: timeBase_ + clock_ / sr_ seconds. timeBase_ absorbs earlier rates.
    double timeBase_ = 0.0;
    uint64_t clock_ = 0;
    uint64_t strikesApplied_ = 0;
    uint64_t componentOrder_ = 0;
    uint64_t freeOrder_ = 0; // componentOrder_ at the latest free start: strikes up to it have had theirs
    Pcg64 rng_;

    // Total modal state (calibrated, double) during a contact phase, as in Engine.
    std::vector<double> zr_, zi_;
    std::vector<double> omega_, cosLp_;
    std::vector<double> stepR_, stepI_; // undamped per-sample step at the host rate (contact phase)
    std::vector<double> oscR_, oscI_;   // shared oscillator: per-sample step (decay T60 / oscWash_)
    std::vector<double> PKr_, PKi_;     // shared oscillator: step over one control block
    std::vector<double> negLambda_;     // -ln(1000) / T60 per mode (undamped decay rate, 1/s)
    SizzleChain chain_;                 // built only with the bake's chain block
    // The jingle ring (decision 45), built only on a part the instrument layer gives one. Off the hi-hat it damps
    // through the sizzle chain's machinery (jingleDamper_; the damper*() below give whichever the part has); on the
    // hi-hat, each band's gain takes 1 + DAMPING (f_band / 4 kHz) ^ 1.5 (jingleBand_) + DAMPING g while it is on.
    JingleLayer jingle_;
    bool jingleDamper_ = false;
    std::vector<double> jingleBand_, jingleRate_;
    bool damper() const noexcept { return chain_.built() || jingleDamper_; }
    bool damperOn() const noexcept { return chain_.built() ? chain_.on() : jingle_.on(); }
    double damperGate() const noexcept { return chain_.built() ? chain_.gate() : jingle_.gate(); }
    const double* damperFactor() const noexcept { return chain_.built() ? chain_.dampingFactor() : jingle_.dampingFactor(); }
    double damperAmount() const noexcept { return chain_.built() ? chain_.settings().chainDamping : jingle_.settings().jingleDamping; }
    // PRIMAL STACK's noise layer (decision 39), built only on a part with noise: NOISE LEVEL (a factor, from the
    // next strike), 1 / the output gain the noise data is on (the bake's noise_output_gain_db) and the tests' switch.
    StackNoise noise_;
    Pcg64 noiseStream(uint64_t k) const noexcept; // its stream: sequence k (0: the one it is built with)
    double noiseLevel_ = 1.0, noiseOutInv_ = 1.0;
    bool noiseOn_ = true;
    std::vector<double> chainRate_;     // a strike's amplitude decay rate per mode, for the chain
    // The chain's damping per mode that the components marked chainDamped carry (its t60 divisor),
    // and a switch, DAMPING change or gate step not yet applied to the ringing strikes
    // (applyChainDamping).
    std::vector<double> chainDamp_;
    bool chainDampPending_ = false;
    // The damping while the chain bounces (docs/PORT_MAP.md, "Sizzle chain"): the divisor is
    // 1 + DAMPING (f / 4 kHz) ^ 1.5 + DAMPING g, g the chain's gate on a 0.02 grid as last applied
    // (chainGate_); chainTarget_, the factors for it (applyChainDamping's scratch).
    double chainGate_ = 0.0;
    std::vector<double> chainTarget_;
    // Envelope strikes (envOn) take the same extra decay through their coupling E while the chain is
    // on (chainEnvOn_): per mode (factor - 1) x negLambda_ x K / SR, the log of what one control block
    // takes at scale 1 (chainEnvLn_), each strike its own share of it (Component::chainX); chainEnvAt_,
    // the sample their E has taken it to.
    std::vector<double> chainEnvLn_;
    std::vector<float> chainEnvStep_; // chainEnvAdvance's scratch for a part block
    bool chainEnvOn_ = false;   // envelope strikes take an extra decay: the chain's (or ring's) or the choke's
    bool chainEnvChain_ = false; // the chain's (or the jingle ring's) part of it is on
    int64_t chainEnvAt_ = 0;
    // The CHOKE (decision 46): per mode the hand's grip (0.12 + 0.88 sin^2 of a fixed phase: modes with a nodal line
    // near the hand ring on quietly) times a slight tilt to the highs, (f / 1 kHz)^0.25 in 0.6 .. 1.6 (chokeW_), and
    // a bow strike's share (chokeBow_); the hand's added decay rate (1/s): its target from the CC, now (chokeLam_,
    // moving along a smoothstep from chokeFrom_ over chokeTau_), and as the ringing strikes carry it (chokeApplied_),
    // their factors 1 + chokeApplied_ x chokeW_ / own rate (chokeDamp_), and for envelope strikes the log of a control
    // block of it at scale 1 (chokeEnvLn_).
    bool chokeBuilt_ = false;
    std::vector<double> chokeW_, chokeBow_, chokeDamp_, chokeNext_, chokeEnvLn_;
    double chokeTarget_ = 0.0, chokeLam_ = 0.0, chokeFrom_ = 0.0, chokeApplied_ = 0.0;
    double chokeTau_ = 0.12, chokeT_ = 0.0;
    bool chokePending_ = false, chokeEnv_ = false;
    // processSpan's span and how much of it the chain and the stick clicks have been added to: with
    // the chain on they are caught up at each control point, so the gate the engine reads there is
    // the same however the host splits its blocks.
    float* spanL_ = nullptr;
    float* spanR_ = nullptr;
    int spanDone_ = 0;
    // Per-band ring lengths (docs/TUNING.md): the band factors negLambda_ holds, the ring
    // length the engine was built with, and new coefficients waiting for a control point.
    std::array<double, kExcitationBands> ringBandNow_ = kUnitBands;
    CymbalTuning modeRingsNow_; // the MODES view's ring edits the decay in use has (decision 52; its other values unused)
    double ringLengthBuilt_ = 1.0;
    DecaySet pendDecay_;
    bool decayPending_ = false;
    double oscWash_ = 1.0;              // wash_damp of the shared oscillator's decay (the smallest a strike has)

    // Energy cascade (docs/TUNING.md). cascOn_: amount > 0 (otherwise none of it runs).
    bool cascOn_ = false;
    double cascAmount_ = 0.0, cascThrDb_ = -12.0, cascSpeedS_ = 0.1, cascReleaseS_ = 0.15;
    int cascSpread_ = 2, cascLo_ = 0, cascHi_ = kExcitationBands - 1;
    double cascAtk_ = 0.0, cascRel_ = 0.0;   // activation one-pole coefficients per control block
    int cascSlot_ = 0;                       // the BOW articulation (the threshold's reference)
    int cascComp_ = -1;                      // the cascade component (index), -1: none
    std::array<double, kExcitationBands> bandRef_ {};  // band energy of a velocity-1 BOW strike (also the damping's reference)
    std::array<double, kExcitationBands> cascThr_ {};  // threshold energy per band
    std::array<double, kExcitationBands> cascAct_ {};  // activation per band (0 .. 1)
    std::vector<float> cascW_;               // per mode: its share weight of the moved energy (exc_norm)
    std::vector<double> modeE_;              // per ringing mode: its energy at this block's end (scratch)

    // Mode sharing (docs/TUNING.md, live-engine decision 51). shareOn_: amount > 0 (otherwise none of it runs).
    // In each band from shareLo_ to shareHi_, a ringing mode whose energy is over shareLimit_ x its band's mean
    // per mode gives up the excess at rate amount / speed (x the edge amount while an envelope strike plays its
    // window); it lands on the band's other ringing modes with a share weight, in proportion to 1 / T60
    // (shareByRing_) or evenly. Energy is kept within the band.
    bool shareOn_ = false;
    double shareAmount_ = 0.0, shareEdgeAmount_ = 1.0, shareLimit_ = 1.0, shareSpeedS_ = 1.0 / 3.0;
    bool shareByRing_ = true;
    int shareLo_ = 11, shareHi_ = kExcitationBands - 1;
    std::vector<double> shareOut_;           // per ringing mode: the fraction of its energy it gives up this block (scratch)
    std::vector<double> shareAdd_;           // per mode: the energy it receives this block (scratch)

    // Loud-band damping (docs/TUNING.md). dampOn_: amount > 0.
    bool dampOn_ = false;
    double dampAmount_ = 0.0, dampThrDb_ = -12.0, dampTilt_ = 0.0, dampCoef_ = 0.0;
    std::array<double, kExcitationBands> dampThr_ {};  // threshold energy per band
    std::array<double, kExcitationBands> dampX_ {};    // how far above it (0 .. 1), smoothed
    std::array<double, kExcitationBands> dampTiltW_ {}; // tilt weight per band (0 .. 2)

    // Re-hit damping (docs/TUNING.md). rehitOn_: amount > 0. rhoAny_: some component has a
    // ramp (the control loop then applies the components' gains).
    bool rehitOn_ = false, rhoAny_ = false;
    double rehitAmount_ = 0.0, rehitTimeS_ = 0.01;
    std::array<double, kMaxArticulations> rehitW_ {};
    // Gains of the ringing modes through the shared oscillator (mode order): this block's,
    // reaching its value at the block's end, and the product of the earlier blocks' since the
    // segment started (with renormOscillators()' factors); and additions to the cascade
    // component's amplitudes at this block's end. The next control point puts them into the state (commitBlockGains); a strike
    // inside the block takes the part already rendered.
    std::vector<float> blkG_, injR_, injI_;
    std::vector<double> oscG_;
    bool blkGainOn_ = false, oscGainOn_ = false, injOn_ = false;
    std::vector<double> hertzRef_;      // sqrt(1 + (pi f tau_ref)^2) per mode (hertz_vel_scale)

    // NPZ band envelope (bakes with NPZ edge data, whether or not the envelope is on: the
    // tuning can switch it): the shared oscillator has no decay (oscWash_ = 0, every strike
    // carries its whole decay), and the control block divides the 20 ms frame of the
    // in-frame decay into frameBlocks_ blocks. envOn_: edge strikes follow the envelope
    // (edge_npz.envelope_active; EDGE ONSET ENVELOPE in the Tuning window).
    bool envBake_ = false, envOn_ = false;
    int frameBlocks_ = 0;
    std::vector<int> bandStart_, bandEnd_; // mode range of each envelope band
    std::vector<uint8_t> npzShiftBand_;    // the onset-shift band of each envelope band
    std::vector<double> remapTable_;       // the NPZ velocities normalised to 0..1, ^ remapExp_ (line 1049)
    // The NPZ velw table the edge coupling reads (velocities x modes), then those of the round-robin rows on their
    // own data (decision 42; voiceTables): the bake's at EDGE VOICE
    // FROM BOW 0 %, else edgeVoiceVelw at voicePercent_.
    std::vector<double> velw_;
    double voicePercent_ = 0.0;
    // The edge tail (docs/PORT_MAP.md, live-engine decision 29; Bake.h, EdgeTailData): tailOn_, the bake
    // has its block (never the hi-hat); its start, snapshot times and ln gains (rows x snapshots x n_,
    // the twins' their parents'), a control block in seconds (tailStep_), the largest ln gain from each
    // snapshot on (tailSufMax_, tailBound), and scratch: tailMax's and tailBound's.
    bool tailOn_ = false;
    int tailNV_ = 0, tailNS_ = 0;
    double tailStart_ = 0.0, tailStep_ = 0.0;
    std::vector<double> tailT_;
    std::vector<float> tailLn_;
    std::vector<float> tailSufMax_; // per row, snapshot i and mode: the largest ln gain from snapshot i on
    mutable std::vector<double> tailA_, tailB_;
    // Each slot's own envelope data (decision 25; nullptr: none) and its velocities remapped by
    // its own exponent. A strike on such a slot with an edge fraction of 0.1 or less follows it.
    std::vector<const EdgeNpz*> slotNpz_;
    std::vector<std::vector<double>> slotRemap_;
    // Decision 42: a round-robin row on its entry's own data plays it at any position, its table at the piece's
    // remap exponent (ownRemapExponent; the data's own at the bake's value) and its velw from velw_ at
    // slotVelwAt_ (EDGE VOICE FROM BOW). slotRemapExp_: the exponent each slot's table is at.
    std::vector<double> slotRemapExp_;
    std::vector<size_t> slotVelwAt_;
    double ownRemapExponent(const SlotData& s) const noexcept;
    void computeSlotRemap(size_t slot, double exponent) noexcept;
    // An entry's own mode weights and ring times (decision 35, OwnModes): ownExc_ stands in for the bank's
    // excitation while such a strike couples (zero but for its listed modes, which are zeroed again after
    // it); ownLane_ and ownBase_ hold the strike's lanes (its listed modes, then their twins) and each lane's
    // decay factor before the chain, for the chain's step (ownChain). Sized at construction.
    std::vector<double> ownExc_, ownBase_;
    std::vector<size_t> ownLane_;
    size_t ownLanes_ = 0;
    // The row pair of an entry's own modes around velocity v (the end pair outside them) and the upper row's share.
    static void ownRow(const OwnModes& o, double v, size_t& row, double& share) noexcept;
    void ownWeights(const OwnModes& o, double v) noexcept;          // writes the listed modes' weights into ownExc_
    void ownDecay(Component& c, const OwnModes& o, double v) noexcept; // the lanes' own decay factors (comp.epsK)
    void ownChain(Component& c, double scale, const double* damp, bool on) noexcept; // the chain's step on the lanes
    // HIT VARIATION (docs/TUNING.md): on, each strike's position and velocity vary (varyHit)
    // by draws from hitRng_, a stream of its own (the strike phases draw from rng_ as before),
    // fixed per preset: a copy of the bake's render stream mixed with constants.
    bool hitVar_ = false;
    double hitPosSpread_ = 0.04, hitVelSpread_ = 0.03; // position units; a fraction
    // HIT VARIATION's stick scatter and brightness spread (docs/TUNING.md "Hit variation"; docs/PORT_MAP.md, live-
    // engine decision 37), from the next strike, while HIT VARIATION is on: STICK SCATTER's sigma (m), PLATE
    // THICKNESS (m) and BRIGHTNESS SPREAD (dB per octave). With sigma or the spread above 0, each strike draws dx, dy
    // and z from scatterRng_ (a stream of its own; hitRng_ draws as before) and hitScatter scales each lane's strike
    // phase by the lane's g and brightness factor. Per lane, built when the bake loads: scatQ_ = sqrt(omega / kappa),
    // scatCos_ and scatSin_ the cos and sin of the direction beta of its pattern at the strike point, scatTan_ = tan
    // psi, where the strike point sits in it; beta and psi from a fixed hash of the lane index, the same every load.
    double hitScatterM_ = 0.0, plateThicknessM_ = 0.001, hitBrightSpread_ = 0.0;
    std::vector<double> scatQ_, scatCos_, scatSin_, scatTan_;
    Pcg64 scatterRng_;
    // ZERO START (docs/TUNING.md; a test, docs/PORT_MAP.md "ZERO START"), from the next strike: each strike's
    // phase of every mode where the mode's output at the strike sample is zero (zeroStartPhases).
    bool zeroStart_ = false;
    // MERGE FADE (docs/TUNING.md; a test, docs/PORT_MAP.md "ZERO START"), from the next strike: a merge that drops
    // envelopes fades the pair's level to the merged one over fadeBlocks_ control blocks (1) instead of at once.
    bool mergeFade_ = false;
    // FIXED PHASES (docs/TUNING.md; a test, docs/PORT_MAP.md "FIXED PHASES"), from the next strike: each strike's
    // phase of every mode, the twin lanes too, at the mode's fixed phase in absolute terms (fixedStartPhases). fixCos_
    // and fixSin_: each lane's fixed phase, drawn once when the bake loads from a stream of its own.
    bool fixedPhases_ = false;
    std::vector<double> fixCos_, fixSin_;
    int fadeBlocks_ = 1;     // blocks the fade takes (1; the checks also measure 2 and 4)
    int fadeAt_ = -1;        // the fade's block now (0 .. fadeBlocks_ - 1); -1: none armed
    int poolSlots_ = kMaxComponents; // the pool's own slots (the hi-hat's: kMaxPool); spares after them
    uint64_t fadesStarted_ = 0, fadesCancelled_ = 0, reusedOldest_ = 0; // counts, for the checks
    int64_t fadeStartSample_ = -1; // engine sample where the latest fade's first block began
    float fadeOut0_ = 1.0f, fadeOut1_ = 1.0f, fadeIn0_ = 1.0f, fadeIn1_ = 1.0f; // this block's weights at its ends
    std::vector<double> zsCos_, zsSin_; // cos and sin of each mode's wander phase at the strike
    // The hi-hat's tuning (docs/TUNING.md), from the next strike: TIP OPEN LEVEL and RING FLOOR
    // as fractions, TIP OPEN TICK in dB.
    double hhTipOpenLevel_ = 0.0, hhTipOpenTickDb_ = 0.0, hhRingFloor_ = 1.0;
    // The hi-hat's open-hat options (docs/TUNING.md): FREE RING and TIP MODES (dB) from the next
    // strike; MAX OPEN (a fraction) scales the pedal (setPedal), and pedalRaw_ is the last openness
    // the pedal asked for before it.
    bool hhFreeRing_ = false;
    double hhTipModesDb_ = 0.0, hhMaxOpen_ = 1.0, pedalRaw_ = 0.0;
    // SPLASH WINDOW (s) and SPLASH REOPEN (openness), from the tuning; taken at each FOOT.
    double hhSplashWindowS_ = 0.15, hhSplashReopen_ = 0.25;
    double hhFootRearm_ = 0.15; // FOOT RE-ARM: the openness that arms the next FOOT (tuning, since 2026-12-28)
    // FOOT AT SHUT (s) and SPLASH SOFTEN (dB): tuning since 2026-12-30, kFootShutMaxS and kSplashSwellStartDb's values
    // until then (their defaults); 0 turns each off (decisions 49 and 48).
    double hhFootShutS_ = 0.04, hhSplashSoftenDb_ = -30.0;
    Pcg64 hitRng_;
    // PRIMAL STACK's round-robin rows (decision 38): the capture pick's stream (a copy of the render stream mixed
    // with constants of its own, as hitRng_; it draws only on a round-robin row with two captures or more), each
    // slot's last capture (-1: none) and the tests' forced capture (-1: none).
    Pcg64 stackRng_;
    std::vector<int> stackLast_;
    int forcedCapture_ = -1;
    int pickCapture(int slot, int captures) noexcept;
    static double stackShare(const StackCapture& c, int band, double te) noexcept;
    int envBands_ = 0;                        // envelope bands: the NPZ data's, or the hi-hat's 22
    std::vector<double> bandVal0_, bandVal1_; // per band, scratch for one block
    std::vector<double> envPeakS_;            // per band: when the latest envelope strike's envelope peaks (s)
    // The ring length on the band envelope (docs/TUNING.md, "Ring length"): per band 1 / its
    // ring factor x (ring length x the per-band ring length of its onset-shift band), whether
    // a band with modes has x other than 1, the window's multiplier (the largest x, 1..2) and
    // the kept onset (edge_ring_keep_ms, s).
    std::vector<double> envRingInv_;
    bool envRingOn_ = false;
    double envWindowStretch_ = 1.0;
    double envRingKeepS_ = 0.06;

    // Contact force at the host rate (contactLen_ x numModes, DC-normalised per mode) and
    // its response H = sum_j f_j step^(len - j): the state a unit coupling leaves at the
    // end of a contact.
    std::vector<double> force_;
    std::vector<double> Hr_, Hi_;
    std::vector<float> H32r_, H32i_; // H in float (padded), for components
    int contactLen_ = 0;
    std::vector<Contact> contactPool_;
    int activeContacts_ = 0;

    std::vector<Component> components_;
    // EDGE SWELL (decision 43): the edge strikes held from their hit to their join (built only when the bake has an
    // EDGE entry the swell can hand over to; kMaxHeldSwells at once, a hit finding none free plays as without the
    // swell). hit, join: the hit's engine sample and the join's (the hit + start, rounded up); id: the hit's swId;
    // ve, sin2: the edge strike's velocity and sin^2(thetaMax), its share of the cymbal-wide effects; strikes: the
    // engine's strike count after the hit (a strike since: its wander scales stay); chainRate: its drive's decay rate
    // per mode; chainDamp: the chain's damping factors its decay carries.
    struct HeldSwell
    {
        bool used = false;
        Component comp;
        uint64_t id = 0, strikes = 0;
        int64_t hit = 0, join = 0;
        double ve = 0.0, sin2 = 0.0;
        std::vector<double> chainRate, chainDamp;
        std::vector<double> chokeDamp; // the choke's factors its decay carries (decision 46)
    };
    static constexpr int kMaxHeldSwells = 4;
    std::vector<HeldSwell> held_;
    int swellHeld_ = 0;            // held edge strikes
    int64_t swellNextJoin_ = 0;    // the earliest join among them
    bool swellAny_ = false;        // a pool component may have swOn (sumComponents clears it when none has)
    uint64_t swellIds_ = 0;
    int swellEdgeSlot_ = -1;       // the bake's EDGE entry (swellEdgeSlot), -1: no swell
    double swellK_ = 0.0;          // the strike's swell scale (strike(..., swell)), 0 between strikes
    double swellFixed_ = -1.0;     // the strike's share from strikeShare (-1: none, the share from swellK_)
    struct SwellPlan
    {
        bool on = false;
        double ve = 0.0, theta = 0.0, L = 1.0, startS = 0.0, endS = 0.0;
    } swellPlan_;
    int64_t baseSample_ = 0; // engine sample the components' amplitudes refer to
    int64_t sampleNow_ = 0;  // engine sample being rendered (between process() calls: the next one)

    // Current segment.
    bool freeStarted_ = false;
    int64_t freePos_ = 0;
    int64_t freeStartSample_ = 0;
    double segTBase_ = 0.0; // absolute time of the first free-phase sample
    int lastSlot_ = -1;

    // Cymbal-wide state that Python keeps on the engine object.
    double wanderScale_ = 1.0;   // wander depth scale set by the latest strike (edge_wander_depth)
    double edgeRateScale_ = 1.0; // wander rate scale set by the latest strike (edge_wander_rate)
    std::vector<double> scratchBandScale_;

    // LF and MF accumulators (render() lines 652-688), decaying continuously:
    // S(t) = s0 exp(-(t - t0) / tau), t0 the latest strike. Its scale follows the part
    // without that strike's own contribution (`latest`), which enters at the next strike, as
    // in Python. `started` is the explicit "there was a strike" flag (Python tests
    // t_last > 0, f.8).
    struct Accumulator
    {
        double s0 = 0.0, latest = 0.0, t0 = 0.0;
        bool started = false;
        double at(double t, double tau) const noexcept;       // all of S
        double forScale(double t, double tau) const noexcept; // S without the latest strike
        void add(double t, double tau, double amount) noexcept;
    };
    Accumulator lfAcc_, mfAcc_;
    bool lfOn_ = false, mfOn_ = false; // lf_sens_depth > 0, mf_sens_depth > 0
    std::vector<double> lfW_, mfW_;    // per mode: LF weight (1 - sigmoid), MF band-pass weight; 0 when off
    // Their scales after the 20 ms smoothing, at time smTime_, and at the current control
    // block's ends (the gains are interpolated between them).
    double lfSm_ = 1.0, mfSm_ = 1.0, smTime_ = 0.0;
    double blkT0_ = 0.0, blkT1_ = 0.0, blkLf0_ = 1.0, blkLf1_ = 1.0, blkMf0_ = 1.0, blkMf1_ = 1.0;

    // Wander, integrated over time. The LFO phase of mode k is 2 pi lfoUnit_k tau + lfoPhase_k,
    // where tau, the LFO time, rises at wander_rate_hz x the wander rate scale: tauRef_ at
    // tauRefTime_, then tauRate_ per second. Its wander phase W changes by
    // wC_k (wanderScale_ / tauRate_) times the change of cos(LFO phase), which is line 867
    // while the rate and depth stay constant. W_ also holds a mode's phase when wander is off.
    bool wanderOn_ = false;
    double tauRef_ = 0.0, tauRefTime_ = 0.0, tauRate_ = 1.0;
    double blkRate_ = -1.0;   // rate scale of the current control block (-1: none yet)
    double maxDriftDepth_ = 0.0; // largest |drift x wander_depth| of a mode with wander
    double lfoUnitMax_ = 0.0;     // largest lfoUnit_
    bool wanderEvery_ = false;    // every mode has wander (wC_ != 0)
    std::vector<double> lfoUnit_; // per mode: LFO rate / wander_rate_hz (uniform 0.7..1.3, line 210)
    std::vector<double> wC_;  // per mode: -drift x wander_depth / lfoUnit (0: no wander)
    std::vector<double> W_, cW_; // per mode: wander phase at the latest strike, and cos of its LFO phase then
    // From the first strike on, every mode with wander steps its LFO phasor and wander phase
    // at every control block, ringing or not (stepWander), so W depends on the cymbal-wide
    // history alone, not on when a mode went quiet (docs/PORT_MAP.md, live-engine decision 32).
    // Before it every mode is silent and W follows the closed form from t = 0, the same for all.
    bool wanderAll_ = false;
    // Contact phase: the cymbal-wide gain x exp(i W) of each mode at the latest strike,
    // times each output gain (off when the bake has no LF/MF accumulator and no wander).
    bool contactRot_ = false;
    std::vector<double> cuLr_, cuLi_, cuRr_, cuRi_;

    // Output gains per mode (mode order; stereo, docs/TUNING.md): in use (gainL_, gainR_),
    // waiting for the next control point of the free phase (pend*), and the target of the
    // current block's ramp (ramp*). The float copies of the ringing modes (pl32_, pr32_)
    // then move by dpl32_, dpr32_ per sample.
    std::vector<double> gainL_, gainR_, pendL_, pendR_, rampL_, rampR_;
    bool gainPending_ = false, gainRamp_ = false;
    // SPACED STEREO (docs/TUNING.md, "Spaced stereo (test)"; a test, docs/PORT_MAP.md "SPACED STEREO"): each lane's
    // output gain per side is complex, and its output Re(z G) = Re(z) Re(G) - Im(z) Im(G). With the switch on
    // G = gL e^{+i phi/2} on the left and gR e^{-i phi/2} on the right (gL, gR the stereo gains without their
    // signs, phi the lane's fixed phase difference); off, the imaginary parts are 0 and every output path plays
    // exactly as before. They take the real parts' path: in use (gainLi_, gainRi_), pending, the ramp's target;
    // the float copies of the ringing lanes (ql32_, qr32_) and their steps (dql32_, dqr32_). *Imag_: whether those
    // hold an imaginary part other than 0 (the kernel then adds the quadrature term). spaced_: the switch as the
    // latest gains have it; stereoL_, stereoR_: the latest stereo gains with their signs (the sizzle chain's level
    // calibration takes them); halfCos_, halfSin_: each lane's cos and sin of phi / 2 for the width values in use;
    // tgt*: setTuning's new gains (scratch).
    bool spaced_ = false;
    bool gainImag_ = false, pendImag_ = false, rampImag_ = false;
    std::vector<double> gainLi_, gainRi_, pendLi_, pendRi_, rampLi_, rampRi_;
    std::vector<double> stereoL_, stereoR_, halfCos_, halfSin_;
    std::vector<double> tgtL_, tgtR_, tgtLi_, tgtRi_;

    // Segment state.
    double segThreshold_ = 0.0;
    double segGm1Max_ = 0.0; // largest onset gain - 1 of the segment's components
    // Per mode (mode order): its wander phase moves < 0.05 rad per block in this segment, so its
    // oscillator step takes the series instead of std::cos and std::sin (decision 32).
    std::vector<uint8_t> wanderSmall_;

    // Ringing modes of the free phase, compacted (nAct_ used, nPad_ allocated).
    int nAct_ = 0;
    std::vector<int> actIdx_; // mode of each ringing slot
    std::vector<int> actPos_; // ringing slot of each mode, -1 when silent
    // float oscillator and step; complex amplitude and its per-sample increment; output gains
    // and their step per sample during a gain ramp
    std::vector<float> yr_, yi_, sr32_, si32_, ar_, ai_, dar_, dai_, pl32_, pr32_, dpl32_, dpr32_;
    std::vector<float> ql32_, qr32_, dql32_, dqr32_; // SPACED STEREO: the gains' imaginary parts (0 with it off)
    // double control-rate state per active mode
    std::vector<double> Yr_, Yi_;   // oscillator at the next control point (wander included)
    std::vector<double> gBound_;    // bound of the mode's output gains (dropping)
    // double wander state per mode (mode order, nPad_), for the modes wanderSteps() names
    std::vector<double> cr_, ci_;   // LFO phasor at the next control point
    std::vector<double> qr_, qi_;   // LFO step over one control block (at blkRate_)
    std::vector<double> phiW0_, phiW_; // wander phase at the current block's start and at the next control point
    std::vector<double> dW_;        // the wander phase's change over the current block
    // the components' sum at the two ends of the block, per mode (mode order, nPad_)
    std::vector<float> A0r_, A0i_, A1r_, A1i_;
    std::vector<float> dropW_, dropE_; // dropQuietModes(): per-mode weight and energy (mode order)
    std::vector<float> rotR_, rotI_, sumR_, sumI_; // per-mode scratch of strikes (mode order)
    // components by how the control loop treats them (rebuilt every block)
    std::array<Component*, kMaxPool> settledList_ {}, onsetList_ {}, rampList_ {}, envList_ {};

    std::vector<KinkMode> kinks_;
    int nKinks_ = 0;

    // Per-sample accumulators of one control block, one 4-lane vector per sample.
    std::vector<float> accL_, accR_;

    // Stick click voices (startStick): each plays one burst, drawn at its strike into its
    // part of stickNoise_ (stickMaxLen_ samples each), through its own band-pass (order-2
    // Butterworth as two sections b0 (1 - z^-2) / (1 + a1 z^-1 + a2 z^-2), direct form II
    // transposed), times its gain. It ends when its burst is over and its filter has rung down.
    struct StickVoice
    {
        bool on = false;
        uint64_t order = 0;
        int k = 0, len = 0;  // next sample of the burst, its length
        double g = 0.0;      // gain x position weight x velocity^1.7 x level
        double b0[2] {}, a1[2] {}, a2[2] {};
        double s1[2] {}, s2[2] {};
        float* noise = nullptr;
    };
    static constexpr int kStickVoices = 8;
    std::array<StickVoice, kStickVoices> stick_ {};
    std::vector<float> stickNoise_;
    int stickMaxLen_ = 0, stickActive_ = 0;
    uint64_t stickOrder_ = 0;

    // 14" HI HATS (bakes with a hihat block). Each slot's articulation (0 TIP, 1 EDGE, 2 FOOT, -1
    // none) and the FOOT entry; each knot's envelopes in log (ln max(x, 1e-9), bands x frames;
    // raw: the closed EDGE knots); the band decay rates' knots in log (rate knots x bands);
    // scratch for a strike's envelope (bands x maxFrames); a closed TIP strike's peak level per
    // band at velocity 1 (the cascade's and damping's reference); the band rates at the pedal's
    // openness now (hiHatPedalStep), raw, and their median (each strike floors them at its RING
    // FLOOR x the median).
    bool hihat_ = false;
    // HiHat.level_step's constants (docs/hihat_reference.py): the openness over which a ringing
    // strike blends from its own envelope to the pedal's rate (OPEN_BLEND), how long after the
    // strike the pedal can open it up (OPEN_AFTER), and the longest a TIP or EDGE strike rings;
    // how far the pedal must be above the strike's openness to open it up (OPEN_EPS, half a CC
    // step), and the largest log step per second an opened strike takes from its envelope
    // (STEP_MAX); the floor: an envelope under this share of the strike's peak (-120 dB) counts as
    // past the end of its captured data for an opened strike (FLOOR).
    static constexpr double kHiHatOpenBlend = 0.1, kHiHatOpenAfterS = 0.03;
    static constexpr double kHiHatOpenEps = 0.004, kHiHatStepMax = 50.0, kHiHatFloor = 1e-6;
    // A SPLASH that comes more than this after its FOOT swells in from SPLASH SOFTEN (hhSplashSoftenDb_; kSplashSwellStartDb,
    // its default) over twice the time past it
    // (Component::hhSwellS): a fast close's FOOT and SPLASH are about 16 ms apart and fuse; a slow close's, 30 ms
    // and more, were heard as a double attack (the owner, 2026-12-29).
    static constexpr double kSplashSwellAfterS = 0.02, kSplashSwellStartDb = -30.0;
    // A FOOT fires where the smoothed openness falls under footClosedBelow; on a slower close than footFullSpeed that is
    // before the hats shut (0.05 / 2.5 per s: 20 ms). Its strike waits the extra time a close at its speed takes over a
    // full-speed one, footClosedBelow x (1 / speed - 1 / footFullSpeed), at most this, so a soft FOOT and its splash
    // keep a loud one's timing (the owner, 2026-12-29: a soft splash should sound as a loud one, lower). FOOT AT SHUT
    // (hhFootShutS_, tuning since 2026-12-30) is the most; this its default.
    static constexpr double kFootShutMaxS = 0.04;
    std::vector<int8_t> hhArt_;
    // The inferred bell (docs/PORT_MAP.md, "Hi-hat"): per slot whether its strikes take the bell gains
    // (BELL, BELL_SHOULDER); the bell row a strike takes (made at load). The two knots whose mode
    // weights the last hiHatEnvelope blended (0: the closed side, k: the k-th open knot) and the
    // upper one's share, 0 .. 1.
    std::vector<uint8_t> hhBell_;
    std::vector<double> hhBellRow_;
    int hhWeightLo_ = 0, hhWeightHi_ = 0;
    double hhWeightShare_ = 0.0;
    // The hi-hat's blends (live-engine decision 44): each bell row's tip-path partner, whose level trim BLEND
    // POSITION 1 moves it towards (BELL: TIP, BELL_SHOULDER: BOW_SHOULDER; -1 none), and the EDGE's share in
    // the strike being built (BLEND POSITION 2 on the bow rows, the strike's swell; 0 elsewhere).
    std::vector<int> hhTrimPartner_;
    double hhEdgeMix_ = 0.0;
    int hhFootSlot_ = -1, hhSplashSlot_ = -1;
    std::vector<std::vector<double>> hhLnStick_, hhLnRaw_, hhLnStickFree_; // FREE RING's: the knots that have it
    std::vector<double> hhWTip_, hhWEdge_, hhWMod_; // TIP MODES' scratch: closed TIP and EDGE weights at v, the result
    std::vector<double> hhWLo_, hhWHi_; // the mode weights of the two knots around the openness
    std::vector<double> hhWOpenT_, hhWOpenE_, hhWK0_, hhWK1_;
    bool hhTailOn_ = false; std::array<double, kExcitationBands> hhTailRate_ {}; // the last envelope's knots' tail rates (hiHatEnvelope) // an opening's TIP and EDGE weights (BLEND POSITION 2), a knot blend over velocity
    std::vector<double> hhLnRate_, hhLog_, hhExp_;
    std::array<double, kExcitationBands> hhRefPeak_ {}, hhRateNowRaw_ {};
    double hhRateMedianNow_ = 0.0;
    // The pedal: its smoothed openness as segments, from t0 going from o0 towards target with
    // the bake's time constant; a ring of the latest (the FOOT's closing speed looks back
    // footWindowS). footArmed_: the openness was at hhFootRearm_ (FOOT RE-ARM) or more since the last FOOT.
    struct PedalSegment
    {
        double t0 = 0.0, o0 = 0.0, target = 0.0;
    };
    static constexpr int kPedalSegments = 128;
    std::array<PedalSegment, kPedalSegments> pedal_ {};
    int pedalHead_ = 0, pedalCount_ = 1;
    bool footArmed_ = false;
    uint64_t footStrikes_ = 0;
    uint64_t swellJoins_ = 0;
    double lastFootTime_ = -1.0, lastFootVelocity_ = 0.0;
    // A FOOT read from a slower close than footFullSpeed is struck when its hats shut (footStrike): footPendingAt_
    // (< 0: none) at footPendingV_.
    double footPendingAt_ = -1.0, footPendingV_ = 0.0, footPendingSplashV_ = 0.0;
    const PedalStrengthTables* pedalStrength_ = nullptr;
    // The foot splash: after a FOOT, armed until splashUntil_ (< 0: not armed), with the FOOT's
    // time and velocity and the reopen level then; one SPLASH per FOOT (splashStrike). The next
    // SPLASH strike's envelope starts at splashFootNext_ (< 0: at its own time, as when struck
    // directly). footTapLow_: armed, a pedal CC has gone below footClosedBelow since the last FOOT
    // (the fast tap: a later CC back up before the smoothed openness got there fires FOOT).
    double splashUntil_ = -1.0, splashFootTime_ = 0.0, splashVelocity_ = 0.0, splashReopen_ = 0.25;
    double splashFootNext_ = -1.0, lastSplashTime_ = -1.0;
    bool footTapLow_ = false;
    uint64_t splashStrikes_ = 0;
    void splashStrike() noexcept;

    // Per-strike scratch (preallocated).
    std::vector<double> scratchPhase_, scratchVel_, scratchBellVel_, scratchPosW_, scratchPkT_;

    // The next strike's random phases, drawn ahead from the strike-phase sequence (which does
    // not depend on the strike) with their cos and sin, a share in each process() call
    // (drawPhasesAhead): strike() then has them. They hold while rng_ is still at aheadFrom_;
    // aheadRng_ is the sequence after them. phaseCos_ / phaseSin_ hold the phases the strike's
    // coupling uses.
    void drawPhasesAhead(int count) noexcept;
    Pcg64 aheadFrom_, aheadRng_;
    int aheadDone_ = 0; // phases drawn ahead so far
    std::vector<double> phaseCos_, phaseSin_;
    // A bake with added modes (BakeData::addedModes; NOVA RIDE's edge v2): a strike's phases are
    // drawn in this order, the preset's own modes first, in their order, from rng_ as before (so
    // they get the draws they always got), then the added modes from addRng_, a stream of their
    // own (a copy of the render stream mixed with constants, as hitRng_). drawIdx_: the mode of
    // each draw; ownModes_ of them come from rng_. isAdded_: per mode. Empty without added modes.
    std::vector<int> drawIdx_;
    std::vector<uint8_t> isAdded_;
    int ownModes_ = 0;
    Pcg64 addRng_, aheadAddFrom_, aheadAddRng_;
    std::vector<double> drawPhase_, drawSin_, drawCos_;
    double drawPhase (int draw) noexcept; // the next phase for draw position `draw` (rng_ or addRng_)

    // Doublets (docs/PORT_MAP.md, live-engine decision 27): an engine built from bakeWithTwins() has its
    // twins as lanes nBase_ .. n_ - 1, after every mode of the bake (nBase_ == n_ without them), twin t
    // the partner of mode twinParent_[t] (twinOf_: per mode of the bake, its twin or -1). A strike of an
    // articulation at DOUBLETS k gives a parent with a twin 1 / sqrt(1 + r_k^2) of what it gives it now
    // and the twin r_k / sqrt(1 + r_k^2) of it, r_k = min(r k / 100, 1) (twinC_, twinS_ for this
    // strike; twinM_: the parents' magnitudes); at k = 0 the parent exactly what it gets now and the
    // twin nothing. Twin phases come from twinRng_, a stream of their own: rng_ and addRng_ draw for the
    // bake's modes exactly as without twins. cascWEff_: the cascade's weight per mode (cascW_ split
    // between parent and twin at the latest strike's k, cascWK_).
    int nBase_ = 0;
    std::vector<int> twinParent_, twinOf_, twinDrawOrder_; // twinDrawOrder_: the twins by rising frequency
    std::vector<double> twinRatio_, twinC_, twinS_, twinM_;
    Pcg64 twinRng_;
    std::vector<float> cascWEff_;
    double cascWK_ = 0.0;
    // The strike's twin factors at DOUBLETS k (twinC_, twinS_); false (nothing set) at k = 0 or without twins.
    bool twinFactors(double k) noexcept;
    void setCascadeTwins(double k) noexcept;
    // Twin lanes copy their parent's value in a per-mode array.
    template <typename T>
    void copyToTwins(T* a) const noexcept
    {
        for (size_t t = 0; t < twinParent_.size(); ++t)
            a[size_t(nBase_) + t] = a[size_t(twinParent_[t])];
    }

    // Per-mode arguments and results of exp, sin and cos, evaluated two at a time
    // (VecMath.h) in the strike's per-mode loops (preallocated, n each).
    std::vector<double> vmArg_, vmArg2_, vmExp_, vmSin_, vmCos_, vmSin2_, vmCos2_;
    void setDecayAll(Component& c) noexcept; // setDecay for every mode
    // The sizzle chain's damping to the switch and DAMPING now: on every used component (its
    // epsK, then its decay), at a strike (after the rebase) or a free-phase control point.
    void applyChainDamping() noexcept;
    void chainDampComponent(Component& c, bool on, const double* factors, bool sameFactors) noexcept;
    // At a free-phase control point with the chain on: the chain and the stick clicks caught up to
    // `at` (this span's next sample), and a re-damping queued if the gate has moved a step.
    void chainGateStep(const float* at) noexcept;
    void chainCatchUp(int upTo) noexcept;
    void chainEnvRates() noexcept;   // chainEnvLn_ from chainDamp_ and negLambda_, and every envelope strike's chainX
    void chainEnvComponent(Component& c) noexcept; // c.chainX from c.chainS and chainEnvLn_ (and the choke's)
    void chokeStep() noexcept;                     // the hand moves over a control block
    void applyChoke() noexcept;                    // the ringing strikes to the hand as it is now
    void chokeDampComponent(Component& c, bool on, const double* factors) noexcept;
    void chokeStrike(Component& c, double chainPos) noexcept; // a new strike's share and the hand's damping
    void chainEnvAdvance() noexcept; // every envelope strike's E to sampleNow_ (while chainEnvOn_)
};

} // namespace cymbalis
