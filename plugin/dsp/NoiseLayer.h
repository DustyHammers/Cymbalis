// NoiseLayer.h — the noise layer of a cymbal (docs/PORT_MAP.md, live-engine decision 27).
//
// Band noise from what the modal bank drops from a preset's SPEAR captures (the bake's "noise"
// block, NoiseData), played on top of the modes. FastEngine owns one and starts a noise strike from
// a strike whose articulation's NOISE LAYER is above 0 and whose path reaches a set; it adds the
// layer's output to its finished left and right samples (after the right channel's high-pass, with
// the output gain), so the modal engine computes exactly what it did without it.
//
// A noise strike's power in band b at t seconds after it is
//     P_b(t) = factor_b x sum over its captures c of  w_c x dropped_c,b(t) x 10^(gain_c,b / 10),
// dropped linear in time between its 10 ms frames and 0 past the last, w_c the capture blend (the
// sets' weights x the velocity interpolation, linear in energy) and factor_b everything the strike's
// articulation adds: (NOISE LAYER / 100)^2 x calibration^2 x band gain^2 x brightness^2. Every band
// with a gain is white Gaussian noise through a 4th-order Butterworth band-pass on its edges (four
// second-order sections, unit output power for unit-power white input), independent per channel,
// times sqrt(the sum of the strikes' P_b): evaluated at control points (every controlBlock samples,
// and at each strike) and ramped linearly between them.
//
// The layer has its own random generator (xoshiro256** and a ziggurat for the normal values),
// seeded from constants at prepare(), so a render repeats; it never draws from the engine's streams.
// With no noise strike sounding it does nothing: no filter runs, and the filters are cleared when the
// last strike ends. When a strike starts the layer again, each filter's state is drawn from its
// stationary distribution under white noise (its covariance's Cholesky factor, from prepare()), so the
// band noise has its full level from the strike's first sample instead of rising as a cold filter
// fills (10-30 ms in the narrow low bands, where the dropped energy is strongest). Nothing is output
// before the strike's sample. strike() and render() never allocate.
#pragma once

#include "Bake.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis
{

class NoiseLayer
{
public:
    static constexpr int kMaxStrikes = 24;
    static constexpr int kSections = 4;
    static constexpr int kMaxSets = 2;       // a modal strike blends the bow and bell sets
    static constexpr int kChunk = 256;       // samples rendered per call of the engine's buffer

    // A 4th-order Butterworth band-pass on [loHz, hiHz] at sampleRate, as scipy.signal.butter(4, [lo, hi],
    // btype='band', fs=sampleRate): four sections b0 (1 - z^-2) / (1 + a1 z^-1 + a2 z^-2), scaled together
    // to unit output power for unit-power white input. sos[s] = {b0, a1, a2}. Does not allocate.
    static void bandPass(double loHz, double hiHz, double sampleRate, double sos[kSections][3]) noexcept;
    // Whether the layer plays band b at this rate: it has a gain (NoiseData::bandOn) and its upper edge is
    // not above 0.45 x the rate.
    static bool bandPlays(const NoiseData& noise, int band, double sampleRate) noexcept;

    NoiseLayer() = default;
    // Takes the bake's noise data (none: the layer never plays). Allocates.
    void setup(const BakeData& bake);
    bool present() const noexcept { return noise_ != nullptr; }

    // The filters at this rate, control points every controlBlock samples; nothing sounds, the random
    // generator starts again from its seed. Allocates.
    void prepare(double sampleRate, int controlBlock);
    // Nothing sounds (an engine reset): every strike ends and the filters are cleared. Does not allocate.
    void clear() noexcept;
    bool active() const noexcept { return count_ > 0; }

    // Starts a noise strike at the next sample render() produces: sets[i] (NoiseData::sets indices) with
    // weights w[i], at velocity v (0 .. 1), with factor[b] per band (see above). A 25th strike replaces
    // the one whose power is lowest now. Does not allocate.
    void strike(const int* sets, const double* w, int numSets, double v,
                const std::array<double, kExcitationBands>& factor) noexcept;

    // Renders up to n samples (n <= kChunk) into outL and outR while the layer sounds and returns how many
    // it produced: n, or fewer when the last strike ended (it is quiet from there). Does not allocate.
    int render(float* outL, float* outR, int n) noexcept;

private:
    struct Entry
    {
        const NoiseCapture* capture = nullptr;
        double w = 0.0;
    };
    struct Strike
    {
        bool used = false;
        int64_t start = 0;  // the layer's sample of the strike
        double endS = 0.0;  // its data has ended this long after it
        int entries = 0;
        std::array<Entry, 2 * kMaxSets> entry {};
        std::array<double, kExcitationBands> factor {};
    };

    // The strike's power in band b (its index among the bands played) at layer sample t.
    double strikePower(const Strike& s, int band, int64_t t) const noexcept;
    double totalPower(const Strike& s, int64_t t) const noexcept;
    // The amplitude of every band at layer sample t, into amp (bands played).
    void amplitudes(int64_t t, float* amp) const noexcept;
    void nextControlPoint() noexcept;
    void clearFilters() noexcept;
    void warmStart() noexcept; // every filter's state from its stationary distribution
    float gauss() noexcept;
    float gaussSlow(int32_t hz, uint32_t iz) noexcept;
    int32_t next32() noexcept;
    uint64_t next64() noexcept;

    const NoiseData* noise_ = nullptr;
    double sr_ = 0.0;
    int K_ = 128;
    std::vector<int> bands_;  // the bands played at this rate
    int nb_ = 0, nbPad_ = 0;  // their number, rounded up to 4 (left lanes 0 .. nbPad, right nbPad ..)
    // Per section and lane (2 x nbPad): b0, a1, a2 and the state (direct form II transposed).
    std::vector<float> b0_, a1_, a2_, z0_, z1_;
    std::vector<float> in_;           // per sample of a segment and lane: the white noise, then the band noise
    std::vector<float> amp_, damp_;   // per lane: its band's amplitude now and its step per sample
    std::vector<float> ampNext_;      // scratch (bands played)
    // Per band played: the lower triangle (row by row, 36 values) of the Cholesky factor of its filter's
    // stationary state covariance (state z0, z1 of each section in turn) for unit-power white input.
    std::vector<double> chol_;

    std::array<Strike, kMaxStrikes> strikes_ {};
    int count_ = 0;
    int64_t clock_ = 0;   // the layer's next sample
    int segLeft_ = 0;     // samples to the next control point

    // xoshiro256** and the ziggurat's tables (Marsaglia & Tsang 2000, 128 strips).
    uint64_t s_[4] = {};
    uint32_t pend_ = 0;
    bool hasPend_ = false;
    std::array<uint32_t, 128> kn_ {};
    std::array<float, 128> wn_ {}, fn_ {};
};

} // namespace cymbalis
