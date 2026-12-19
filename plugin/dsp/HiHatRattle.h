#pragma once

#include "Bake.h"
#include "Pcg64.h"

#include <cstdint>
#include <vector>

namespace cymbalis
{

// The hi-hat's rattle (docs/PORT_MAP.md, live-engine decision 45; data: hihat.rattle, tools/set_hihat_rattle.py).
// After each stick hit, sparse random micro-hits of the two cymbals chattering drive a small voice of the hat's own
// modes (the cheap voice: each band's strongest modes, its energy kept). The engine feeds it, per control block,
// each ringing stick hit's level against its peak (e) and scale: micro-hits arrive at random (Poisson) at
// rate(o) x e^2, each of strength sqrt(e) x uniform(strengthMin, 1) x gain(o) x the hit's scale, at the current
// openness o ringing the modes as a soft EDGE contact weights them, each band at the TIP strike's level (the
// template), with one of a few fixed strike-phase sets, decaying with exp(-t / decay(o)). The voice is linear, so one voice for every hit is the same as one per hit. Its own random
// stream; it touches no other state of the engine. Nothing allocated after prepare().
class HiHatRattle
{
public:
    static constexpr int kMaxPending = 512; // micro-hits waiting for their sample (beyond: dropped)

    // From the bake's rattle data; nothing if it has none.
    void build(const BakeData& b);
    bool built() const noexcept { return built_; }
    // Its buffers at this rate. Allocates. Nothing sounds after it.
    void prepare(double sampleRate);
    // Nothing sounds, nothing waits; the random stream from its start.
    void reset() noexcept;

    // Once per control block, before its streams: the openness now (the rate, decay and gain between the points).
    void setOpenness(double o) noexcept;
    double rate() const noexcept { return rate_; }
    // Whether the template was made at another openness (within half a CC step it is kept).
    bool templateStale(double o) const noexcept;
    // The template per base mode (mode order) at openness o: the soft EDGE weights, each band at the TIP's level.
    void setTemplate(const double* coupling, double o) noexcept;
    // The hat's output gains per base mode (real, and imaginary or null), copied for the voice's modes.
    void setOutputGains(const double* gL, const double* gLi, const double* gR, const double* gRi) noexcept;
    // One hit's micro-hits over samples [s0, s1) (the engine's sample clock): its level e against its peak and its
    // scale (the strike's coupling scale).
    void addStream(int64_t s0, int64_t s1, double e, double scale) noexcept;
    // Adds the voice into left and right for the samples [start, start + n). Does not allocate.
    void process(float* left, float* right, int n, int64_t start) noexcept;
    bool isSilent() const noexcept { return !active_ && count_ == 0; }

    // For the checks: micro-hits fired since prepare() and dropped for want of room.
    int64_t fired() const noexcept { return fired_; }
    int64_t dropped() const noexcept { return dropped_; }

private:
    struct Pending
    {
        int64_t at = 0;
        double amp = 0.0;
        int set = 0;
    };
    void impulse(const Pending& p) noexcept;
    double interp(const std::vector<double>& v, double o) const noexcept;

    bool built_ = false, active_ = false;
    std::vector<double> openness_, rate_s_, decay_s_, gain_s_;
    std::vector<int> modes_;
    std::vector<double> modeGain_, freq_;
    double strengthMin_ = 0.3;
    int sets_ = 4;
    std::uint64_t seed_ = 0;
    double sr_ = 0.0;
    double rate_ = 0.0, decay_ = 0.08, gain_ = 0.0, decayFor_ = -1.0;
    double tmplOpen_ = -1.0;
    Pcg64 rng_;
    std::vector<double> zr_, zi_, stepR_, stepI_, tmpl_; // the voice's modes: state, per-sample step, template
    std::vector<double> cos_, sin_; // sets x modes
    std::vector<double> gl_, gli_, gr_, gri_;
    std::vector<Pending> pending_;
    int count_ = 0;
    double floor_ = 0.0; // 1e-6 of the strongest micro-hit since the voice was last silent
    int64_t fired_ = 0, dropped_ = 0;
};

} // namespace cymbalis
