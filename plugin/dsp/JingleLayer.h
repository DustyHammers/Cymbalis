#pragma once

// The jingle ring (docs/PORT_MAP.md, live-engine decision 45; approved by the owner on 2026-12-20 from the project
// session's renders, "B, clash", and mockups): a thin steel ring, 5" across, resting around a cymbal's bell, with
// five pairs of jingles riveted on it. It lives inside the part's own FastEngine (no shared state: one parallel job
// in the kit), as the sizzle chain does, with its own seeded random generator. No samples: each jingle is a set of
// resonators.
//
//  - The drive: the plate's displacement, its modes under 1 kHz each weighted 300 Hz / f, root sum of squares,
//    over the part's driveRef (JingleSpec): a strike's coupling and decay rates, as the sizzle chain tracks them
//    but at their own level, so a harder hit drives the ring harder; on the hi-hat, its band envelopes (with the
//    pedal's choke) at each control point instead (setEnvelopeDrive). The gate g = clamp((20 log10 D - STOPS AT)
//    / -STOPS AT, 0, 1), every kBlock samples.
//  - The swing, as the sizzle chain's: u(t), the plate's displacement waveform from its kSwingModes largest low
//    modes, over its own RMS and clipped to +-3; r(t), white noise through a 2nd-order 60 Hz low-pass, mean 1 and
//    standard deviation 0.45, clipped at 0; the swing factor max(0, 1 + SWING u r) over its mean.
//  - The clashes: each pair clashes at random, with probability DENSITY g^1.5 x the swing factor per second and
//    at least kRefractoryS apart; a clash's strength (g^0.8 x U(0.6, 1.15))^0.9 x U(0.75, 1.25), shared out
//    U(0.3, 0.7) to the pair's lower jingle and the rest to its upper one.
//  - The jingles: each a set of kModes resonators, the tambourine recordings' modes (about 4.1, 4.8, 6.2, 9.8,
//    10.1, 10.5, 10.8 and 16.6 kHz at the reference pair, their levels as measured), each pair's first mode
//    3.9 to 4.4 kHz, its upper jingle 0.6 to 2 % above its lower one, each mode within 1.5 %, t60 0.2 to 0.4 s
//    (the top mode 0.18 to 0.3 s), all from the seed. Each mode plays through the cymbal's stereo: the left and
//    right gains of the cymbal's mode nearest it in frequency (their ratio and sign, at unit level), with
//    SPACED STEREO its half phase difference from the quadrature of its own complex resonator.
//  - The damping: with the ring on, every strike's modes take t60 / (1 + DAMPING (f / 4 kHz) ^ 1.5 + DAMPING g),
//    as the sizzle chain's; dampingFactor() is the first term, FastEngine adds the second (and on the hi-hat
//    applies both to its band gains).
//  - Switching: on, the jingles fade in over 50 ms; off, they fade out over 50 ms, clash no more, and their
//    resonators are cleared at the fade's end. The drive is tracked on or off.
//  - The drawing: each pair's shake, its latest clashes' strength (without JINGLE LEVEL), held and falling with
//    an 80 ms time constant.
//
// Allocates only in build(); everything else is real-time safe.

#include "JingleSettings.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis
{

struct BakeData;

class JingleLayer
{
public:
    static constexpr int kPairs = 5;
    static constexpr int kModes = 8;                     // per jingle
    static constexpr int kResonators = kPairs * 2 * kModes; // 80, a multiple of 4
    static constexpr int kBlock = 32;                    // samples per drive and gate update
    static constexpr int kMaxStrikes = 32;               // strikes whose drive is tracked (then the weakest is replaced)
    static constexpr int kSwingModes = 16;
    static constexpr double kFadeS = 0.05;
    static constexpr double kRefractoryS = 0.005;
    static constexpr double kShakeS = 0.08;

    // From the bake and the part's spec: the drive's modes, the swing's, the jingles' tunings from the seed.
    // `envelopeDrive`: the drive comes from setEnvelopeDrive (the hi-hat), strike() feeds only the swing.
    // Allocates.
    void build (const BakeData& b, const JingleSpec& spec, bool envelopeDrive);
    bool built() const noexcept { return built_; }

    // The sample rate and the cymbal's stereo per mode: its left and right gains (signed), and with SPACED STEREO
    // each mode's cos and sin of its half phase difference (nullptr: off). setGains: new stereo, at once.
    void prepare (double sampleRate, const double* gainL, const double* gainR, const double* halfCos, const double* halfSin) noexcept;
    void setGains (const double* gainL, const double* gainR, const double* halfCos, const double* halfSin) noexcept;
    void setSettings (const JingleSettings& s) noexcept;
    const JingleSettings& settings() const noexcept { return settings_; }

    void setOn (bool on) noexcept;
    bool on() const noexcept { return on_; }
    // Each mode's t60 divisor's first term with the ring on, 1 + DAMPING (f / 4 kHz) ^ 1.5 (numModes values).
    const double* dampingFactor() const noexcept { return damp_.data(); }

    // A strike: its coupling (re, im) of every mode, each mode's amplitude decay rate (1/s, > 0), and its share of
    // a hit (EDGE SWELL's edge strike: sin^2 of its share).
    void strike (const float* re, const float* im, const double* rate, double weight = 1.0) noexcept;
    // A mode's weight in the drive (0: not in it), the same for the hi-hat's band envelopes (FastEngine).
    static double driveWeight (double hz) noexcept;
    // The ring settles on the plate: each hit's drive also falls with this time constant, so the
    // rattle lasts about as long on a long-ringing china as on the hats (docs/PORT_MAP.md, decision 45).
    static constexpr double kSettleS = 0.2;
    // The hi-hat: its plate's displacement now (the same weighting, from its band envelopes), unnormalised.
    void setEnvelopeDrive (double displacement) noexcept { envDrive_ = displacement; }

    void beginSpan() noexcept {}
    // Adds the jingles into left and right (while on or fading), and moves the drive on.
    void process (float* left, float* right, int n) noexcept;

    double drive() const noexcept { return driveNow_; } // D now (1: driveRef)
    double gate() const noexcept { return gateNow_; }
    float shake (int pair) const noexcept { return (float) shake_[(std::size_t) pair]; }
    bool isSilent() const noexcept;
    int clashes() const noexcept { return clashes_; } // since prepare(), for checks

private:
    bool built_ = false;
    bool envelopeDrive_ = false;
    int n_ = 0;
    double sr_ = 0.0;
    JingleSpec spec_;
    JingleSettings settings_;
    double levelGain_ = 1.0;
    double swingMean_ = 1.0, swingMeanFor_ = -1.0;
    bool on_ = false;
    double fade_ = 0.0, fadeStep_ = 0.0;
    std::vector<double> freq_, damp_, excNorm_;
    // The drive: the low modes (index, 300 Hz / f), and per tracked strike each low mode's (weighted amplitude)^2,
    // decaying, and its decay over one block.
    std::vector<int> loIdx_;
    std::vector<double> loW_;
    int nLo_ = 0;
    std::vector<float> recC_, recM_; // kMaxStrikes x nLo_
    std::array<double, kMaxStrikes> recSum_ {}, recShare_ {};
    std::array<bool, kMaxStrikes> recUsed_ {};
    double envDrive_ = 0.0;
    double driveNow_ = 0.0, gateNow_ = 0.0;
    // The swing (as SizzleChain's).
    std::vector<int> swingIdx_;
    std::array<double, kSwingModes> swRe_ {}, swIm_ {}, swRotRe_ {}, swRotIm_ {}, swDec_ {};
    int nSwing_ = 0;
    double lpB0_ = 0.0, lpB1_ = 0.0, lpB2_ = 0.0, lpA1_ = 0.0, lpA2_ = 0.0, lpZ1_ = 0.0, lpZ2_ = 0.0, lpScale_ = 0.0;
    // The jingles: per resonator (pair-major: pair, jingle, mode) its frequency, t60, level and the cymbal mode
    // whose stereo it takes; its pole and state; its output taps (real and imaginary part, per side).
    std::array<double, kResonators> jf_ {}, jt60_ {}, jg_ {};
    std::array<int, kResonators> jnear_ {};
    alignas (16) std::array<float, kResonators> pr_ {}, pi_ {}, zr_ {}, zi_ {}, cl_ {}, hl_ {}, cr_ {}, hr_ {};
    std::array<int, kPairs> refractory_ {};
    std::array<double, kPairs> shake_ {};
    double shakeStep_ = 1.0;
    bool resonating_ = false;
    int quietSamples_ = 0;
    int blockLeft_ = 0;
    int clashes_ = 0;
    std::uint64_t s0_ = 0, s1_ = 0;

    double nextUnit() noexcept; // [0, 1)
    void advanceBlock() noexcept;
    void clash (int pair) noexcept;
};

} // namespace cymbalis
