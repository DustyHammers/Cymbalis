#pragma once

// The sizzle chain (docs/PORT_MAP.md, "Sizzle chain"; approved by the owner on 2026-11-26): a bead
// chain resting on a ride. It lives inside each cymbal's own FastEngine (no shared state: one
// parallel job in the kit) and has its own seeded random generator, so nothing else's draws move.
//
//  - The drive: per strike, the plate's displacement (its modes under 1 kHz, each amplitude
//    weighted 300 Hz / f, root sum of squares, from their amplitudes and decay rates), normalised
//    so that 0.5 s after the strike it is W(position) x (v / 0.9) ^ VELOCITY EFFECT; the total
//    D = sqrt(sum of the strikes' squares) and the gate g = clamp((20 log10 D - STOPS AT) / 6, 0, 1),
//    every kBlock samples.
//  - The swing: u(t), the plate's displacement waveform from its kSwingModes largest low modes
//    (weighted 300 Hz / f), over its own RMS and clipped to +-3; r(t), white noise through a
//    2nd-order 60 Hz low-pass, mean 1 and standard deviation 0.45, clipped at 0; the envelope
//    env = D g max(0, 1 + a u r) / sqrt(E[max(0, 1 + a u r)^2]), a = 3 (SWING / 3)^2 the swing's
//    depth (since 2027-01-01; SWING itself before): the swing factor of mean square 1, so that the
//    bands' power at D g = 1 is their calibration whatever SWING is (the drawing's envelope,
//    envelope(), takes the factor as it is).
//  - The sizzle: one white noise x env, the same for both channels, into a resonator on each of
//    the preset's modes from 3.5 to 16 kHz (t60 the mode's chain-damped t60, at most 0.6 s), each
//    with a fixed Rayleigh weight and the engine's own left and right gains for the mode, scaled
//    so that at env = 1 each one-third-octave band's power (mono mean of L and R, before the
//    output gain, which the sizzle passes through as the cymbal does) is C_b x ref_ms (the bake's,
//    tools/cymbalis_trims --chain-ref) x SIZZLE LEVEL.
//  - The damping: with the chain on, every strike's modes take t60 / (1 + DAMPING (f / 4 kHz) ^ 1.5
//    + DAMPING g), g the gate (the second term since 2026-12-05: a broadband share while the beads
//    bounce). It follows the switch (the owner, 2026-11-27): FastEngine applies it to each new
//    strike made while on and to every ringing strike when switched on, takes it off them all
//    when switched off, and moves them to a new DAMPING or gate step while on (a rate change
//    only); envelope strikes take it through their coupling. dampingFactor() is the first term,
//    which the drive's rates and the resonators' t60 take; FastEngine adds the second.
//  - Switching: the sizzle fades in or out over 50 ms; the drive is tracked on or off. Switched
//    off, the envelope freezes for the fade at the drive and gate it had at the switch (D g, the
//    envelope's RMS, the swing having a mean square of 1), so strikes made in the fade add nothing
//    to the sizzle; at the fade's end the resonators are cleared (no ring-out). (The owner, 2026-11-27.)
//
// Allocates only in build(); everything else is real-time safe.

#include "ChainSettings.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis
{

struct BakeData;

class SizzleChain
{
public:
    static constexpr int kBlock = 32;      // samples per drive and gate update
    static constexpr int kMaxStrikes = 32; // strikes whose drive is tracked (then the weakest is replaced)
    static constexpr int kSwingModes = 16; // the swing waveform's modes
    static constexpr double kFadeS = 0.05;
    static constexpr double kMaxT60S = 0.6;
    static constexpr double kSpacedRampS = 0.003; // SPACED STEREO: the mix moves to new gains over this (setGains)

    // From the bake: the modes that drive the chain (under 1 kHz), those that ring (3.5 to 16 kHz),
    // the swing's modes and the seeded weights. `refMs`: the bake's ref_ms (0: not measured, no
    // sizzle). Allocates.
    void build (const BakeData& b, std::uint64_t seed, double refMs);
    bool built() const noexcept { return built_; }

    // The sample rate, each mode's decay rate (-ln 1000 / T60: the engine's) and its left and
    // right gains.
    void prepare (double sampleRate, const double* negLambda, const double* gainL, const double* gainR) noexcept;
    // New settings: the level, colour, gate, swing and damping from the next block; the drive
    // weights on the ringing strikes too.
    void setSettings (const ChainSettings& s) noexcept;
    const ChainSettings& settings() const noexcept { return settings_; }
    void setDecay (const double* negLambda) noexcept;           // the ring lengths changed
    void setGains (const double* gainL, const double* gainR) noexcept; // the stereo gains changed
    // SPACED STEREO (docs/TUNING.md, "Spaced stereo (test)"): each mode's cos and sin of its half phase
    // difference phi/2 (numModes values each, copied), or nullptr: off. Each resonator then plays its mode's
    // level per side |gain| turned by +-phi/2, from two taps of its own output (its previous output gives the
    // quadrature); the level calibration stays on the signed gains, as off. It applies from the next
    // prepare() or setGains(), which FastEngine calls right after it: while the resonators ring, setGains()
    // then moves the mix to the new gains linearly over kSpacedRampS (switching it on or off, or new stereo
    // gains with it on), so that it doesn't click. Off, and staying off, is exactly as before (new gains at once).
    void setSpaced (const double* halfCos, const double* halfSin) noexcept;

    // On: the sizzle fades in over 50 ms (the drive is always tracked); off: it fades out over
    // 50 ms with its envelope frozen at the switch (D g then), so nothing struck in the fade
    // reaches it. FastEngine applies the damping (dampingFactor()) to every ringing strike.
    void setOn (bool on) noexcept;
    bool on() const noexcept { return on_; }
    // Each mode's t60 divisor's first term with the chain on, 1 + DAMPING (f / 4 kHz) ^ 1.5
    // (numModes values); FastEngine adds DAMPING g while the chain bounces.
    const double* dampingFactor() const noexcept { return damp_.data(); }

    // A strike: its position (0 edge, 0.5 bow, 1 bell) and velocity, its coupling (re, im) of
    // every mode and each mode's amplitude decay rate (1/s, > 0). weight scales its drive's d^2 (its share of
    // a hit: EDGE SWELL's edge strike counts sin^2 of its share, docs/PORT_MAP.md, live-engine decision 43).
    void strike (double position, double velocity, const float* re, const float* im, const double* rate,
                 double weight = 1.0) noexcept;

    // Adds the sizzle into left and right (while on or fading), and moves the drive on. FastEngine
    // calls beginSpan() at each span's start and process() for its parts (with the chain on, up to
    // each control point, so that the gate it reads there is the gate at that sample).
    void beginSpan() noexcept { spanEnvSum_ = 0.0; spanEnvCount_ = 0; }
    void process (float* left, float* right, int n) noexcept;

    // The envelope env (1 = a full hit's drive 0.5 s after it, gate open, no swing), its mean
    // over the span (since beginSpan()); the drive D now and the gate g now.
    float envelope() const noexcept { return lastEnv_; }
    double drive() const noexcept { return driveNow_; }
    double gate() const noexcept { return gateNow_; }
    // Nothing left to add: off and faded out, or the gate shut and the resonators rung out.
    bool isSilent() const noexcept;

    // For checks: the resonators ringing (3.5 to 16 kHz) and the swing's modes.
    int numResonators() const noexcept { return numRes_; }
    const std::vector<int>& swingModes() const noexcept { return swingIdx_; }

private:
    bool built_ = false;
    int n_ = 0; // the bake's modes
    double sr_ = 0.0;
    double refMs_ = 0.0;
    ChainSettings settings_;
    double swingNorm_ = 1.0, swingNormFor_ = 0.0; // 1 / the swing factor's RMS, for SWING swingNormFor_
    double swingEff_ = 0.0; // the swing's depth for SWING swingNormFor_ (swingDepth)
    bool on_ = false;
    double fade_ = 0.0, fadeStep_ = 0.0;
    bool frozen_ = false;    // fading out with the envelope frozen at the switch
    double frozenEnv_ = 0.0; // D g at the switch
    std::vector<double> freq_, damp_, excNorm_;
    // The drive: the low modes (index, 300 Hz / f), and per tracked strike each low mode's
    // (weighted amplitude)^2 / its displacement^2 at 0.5 s, decaying, its decay over one block,
    // and the strike's position and velocity (for its weight, recomputed when the settings change).
    std::vector<int> loIdx_;
    std::vector<float> loW_;
    int nLo_ = 0, nLoPad_ = 0;
    std::vector<float> recC_, recM_; // kMaxStrikes x nLoPad_
    std::array<double, kMaxStrikes> recSum_ {}, recPos_ {}, recVel_ {}, recWeight_ {};
    std::array<double, kMaxStrikes> recShare_ {}; // strike()'s weight (1: a whole strike)
    std::array<bool, kMaxStrikes> recUsed_ {};
    std::vector<double> rateScratch_;
    double driveNow_ = 0.0, gateNow_ = 0.0;
    // The swing: its modes, their complex amplitudes now (weighted, with the strikes' phases and
    // drive), their rotation per sample and their decay per sample (the last strike's).
    std::vector<int> swingIdx_;
    std::array<double, kSwingModes> swRe_ {}, swIm_ {}, swRotRe_ {}, swRotIm_ {}, swDec_ {};
    int nSwing_ = 0;
    // r(t): its low-pass state and coefficients, and its scale to standard deviation kFlutterSd (0.45).
    double lpB0_ = 0.0, lpB1_ = 0.0, lpB2_ = 0.0, lpA1_ = 0.0, lpA2_ = 0.0, lpZ1_ = 0.0, lpZ2_ = 0.0, lpScale_ = 0.0;
    // The resonators: their modes, a fixed Rayleigh weight each, their coefficients and state
    // (padded to 4), and their output gains to left and right.
    std::vector<int> resIdx_;
    std::vector<double> resWeight_;
    int numRes_ = 0, numResPad_ = 0;
    std::vector<float> a1_, a2_, y1_, y2_, cl_, cr_;
    std::vector<double> gainL_, gainR_, negLambda_;
    // SPACED STEREO: on, each mode's cos and sin of phi/2, and each resonator's taps on its previous output.
    bool spaced_ = false;
    bool spacedChanged_ = false; // setSpaced() switched it: the next setGains() ramps
    std::vector<double> halfCos_, halfSin_;
    std::vector<float> hl_, hr_;
    // The ramp to new gains (setGains with SPACED STEREO on or just switched): the mix it starts from, and
    // its samples left and length.
    std::vector<float> cl0_, cr0_, hl0_, hr0_;
    int rampLeft_ = 0, rampLen_ = 0;
    bool resonating_ = false; // the resonators' state is not all zero
    int quietBlocks_ = 0;     // blocks since the input was last above nothing
    // Its random generator (xorshift128+, seeded per preset).
    std::uint64_t s0_ = 0, s1_ = 0;
    float lastEnv_ = 0.0f;
    double spanEnvSum_ = 0.0; // the drawing's envelope summed over the span so far
    int spanEnvCount_ = 0;
    int blockLeft_ = 0; // samples left in the current block
    double env0_ = 0.0, env1_ = 0.0; // D g at the current block's ends

    double nextUniform() noexcept; // -sqrt(3) .. sqrt(3): unit variance
    void computeResonators() noexcept;
    void computeWeights() noexcept;
    double strikeWeight (double position, double velocity) const noexcept;
    void advanceBlock() noexcept;
};

} // namespace cymbalis
