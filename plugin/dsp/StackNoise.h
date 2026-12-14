// PRIMAL STACK's noise layer (docs/PORT_MAP.md, live-engine decision 39). No JUCE.
//
// A strike on a round-robin capture with noise data (StackCapture::noise) adds band noise, independent on left
// and right, made from that data at the strike as tools/noise_reference.py makes it (the noise the owner heard):
//   - frames of N samples (Hann, periodic) every H = N / 4, frame k centred k H samples after the strike;
//     N = 2048 at 44.1 and 48 kHz, 4096 at 88.2 and 96 kHz (twice again above), so a frame lasts about as long at
//     every rate;
//   - each frame: Gaussian white noise from the strike on (zeros before it), windowed, FFT; in each band the bins
//     of each channel are scaled so the band carries its target energy; inverse FFT, the window again,
//     overlap-added and divided by the summed squared windows of the frames there (scipy's istft; the first hop
//     has three frames, not four); nothing before the strike;
//   - a band's target at frame k: the data at the band's envelope time for k H / rate seconds after the strike
//     (the onset shift and the ring length as the band's envelope reads it), linear between the data's frames,
//     0 from one frame past its last; times the strike's amplitude. The data's RMS is per channel of the band's
//     noise; its energy in a frame is that mean square times C[b] (the reference's ratio of a band's STFT energy
//     to its mean square, measured on unit white noise with numpy's seed 0, kept so the noise is the reference's
//     to the hundredth of a dB);
//   - the bands: the envelopes' 22, band 0 taking every bin below its upper edge, band 21 every bin above its
//     lower edge up to 24 kHz (Nyquist at 44.1 and 48 kHz; the bins above 24 kHz at higher rates stay silent, so
//     the band holds what it holds at 48 kHz).
// Left and right go through one complex FFT (x_L + i x_R) and its inverse per frame.
//
// Voices: at most kMaxVoices sound together; a strike beyond them fades the oldest out over 30 ms (a raised
// cosine), in one of kSpareVoices spare voices; with no voice free at all the oldest fading voice stops at once.
// Everything is allocated in prepare(); strike() and process() do not allocate. The Gaussian draws come from the
// stream given to build() (a stream of the noise's own): a 128-layer ziggurat.
#pragma once

#include "Bake.h"
#include "Pcg64.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis
{

class StackNoise
{
public:
    static constexpr int kMaxVoices = 16;  // noise voices sounding together on one part (decision 42: a piece's two rows)
    static constexpr int kSpareVoices = 4; // voices fading out beyond them
    static constexpr double kFadeS = 0.030;
    static constexpr double kTopHz = 24000.0; // band 21's upper edge

    // A strike's band times (the onset shift and ring length of its envelope at the strike, as envelopeModes
    // reads the band): te = t, then (te - delay) x speed with shift, then keep + (te - keep) x ringInv past keep
    // with ring.
    struct TimeMap
    {
        bool shift = false, ring = false;
        double keep = 0.0;
        std::array<double, kExcitationBands> delay {}, speed {}, ringInv {};
    };

    // The part's band edges and the noise's random stream. Once, before prepare().
    void build(const BakeData& b, const Pcg64& stream);
    bool built() const noexcept { return built_; }
    // The stream from here (the tests' seedStackNoise). Does not allocate.
    void setStream(const Pcg64& stream) noexcept { rng_ = stream; }
    // The rate's frame length, the FFT's tables, the bins' bands and every voice's buffers. Allocates. Nothing
    // sounds after it.
    void prepare(double sampleRate);
    // Nothing sounds.
    void reset() noexcept;

    // A strike's noise from `c`'s data at `amplitude` (its RMS on the engine's output before the output gain),
    // starting at the next sample process() renders. Does not allocate.
    void strike(const StackCapture& c, double amplitude, const TimeMap& map) noexcept;
    // Adds the voices into left and right. Does not allocate.
    void process(float* left, float* right, int numSamples) noexcept;

    bool isSilent() const noexcept { return active_ == 0; }
    int activeVoices() const noexcept { return active_; }
    // For the checks: the most voices that sounded together since prepare(), voices the cap faded out and
    // fading voices stopped at once.
    int peakVoices() const noexcept { return peakVoices_; }
    uint64_t voicesFaded() const noexcept { return faded_; }
    uint64_t voicesCut() const noexcept { return cut_; }
    int frameLength() const noexcept { return N_; }

private:
    struct Voice
    {
        bool used = false, fading = false, primed = false, ended = false;
        uint64_t order = 0;
        const StackCapture* cap = nullptr;
        double amp = 0.0;
        TimeMap map;
        int64_t nextFrame = 0;  // the next frame to add (frame k covers samples (k - 2) H .. (k + 2) H)
        int64_t endFrame = 0;   // with ended: the first frame past the data in every band
        int64_t hop = 0;        // the hop being played: samples hop H .. (hop + 1) H after the strike
        int pos = 0;            // samples of it played
        int fadeLeft = 0;       // samples of its fade left (with fading)
        std::vector<float> inL, inR;   // the next frame's input, N samples (oldest first)
        std::vector<float> olaL, olaR; // overlap-add: samples hop H .. hop H + N
    };

    void addFrame(Voice& v) noexcept;   // adds frame v.nextFrame into v's overlap-add, then moves the input on
    void nextHop(Voice& v) noexcept;    // the hop after v.hop: shift the overlap-add, add the frame it needs
    bool targets(const Voice& v, int64_t k, double* tgt) const noexcept; // a frame's band energies; false: none
    float gauss() noexcept;
    void fft(float* re, float* im) const noexcept;
    void stopVoice(Voice& v) noexcept;

    bool built_ = false;
    std::array<double, kExcitationBands + 1> edges_ {};
    Pcg64 rng_;
    // Ziggurat tables (Marsaglia and Tsang, 128 layers).
    std::array<uint32_t, 128> zk_ {};
    std::array<double, 128> zw_ {}, zf_ {};

    double sr_ = 0.0;
    int N_ = 0, H_ = 0, fadeLen_ = 0;
    std::vector<float> win_;            // periodic Hann
    std::vector<float> normHead_;       // 1 / the summed squared windows over the first hop (three frames)
    std::vector<float> normFull_;       // 1 / the same over every later hop (four frames)
    std::vector<int8_t> binBand_;       // each bin 0 .. N/2: its band, -1 above kTopHz
    std::array<int, kExcitationBands> bandLo_ {}, bandHi_ {}; // each band's bins (lo .. hi - 1; empty: lo = hi)
    std::vector<int> bitRev_;           // pairs (i, j) to swap, i < j
    std::vector<float> twRe_, twIm_;    // twiddles, stage by stage (half 1, 2, 4, ...: N - 1 values)
    std::vector<float> re_, im_;        // the frame being transformed
    std::vector<float> fadeCurve_;      // the 30 ms fade, 1 down to 0

    std::vector<Voice> voices_;
    int active_ = 0, peakVoices_ = 0;
    uint64_t order_ = 0, faded_ = 0, cut_ = 0;
};

} // namespace cymbalis
