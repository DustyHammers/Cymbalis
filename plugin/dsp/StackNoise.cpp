// PRIMAL STACK's noise layer (StackNoise.h; docs/PORT_MAP.md, live-engine decision 39). No JUCE.
#include "StackNoise.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cymbalis
{
namespace
{
constexpr double kPi = 3.14159265358979323846;
// The reference's C[b] (tools/noise_reference.py, from the package; numpy 2, seed 0): a band's STFT energy (Hann
// 2048, hop 512, scipy's "spectrum" scaling) per unit of its mean square, measured on unit white noise. 0.75 in
// expectation; the measured values are kept so the noise has the reference's levels (they differ from 0.75 by
// -0.23 to +0.25 dB, the bands below 300 Hz, which carry no noise, by the most).
constexpr double kC[kExcitationBands] = {
    0.73941702965326295, 0.76851473428587103, 0.71188469866682158, 0.72226595579581954, 0.79464263249252864,
    0.71145961308222327, 0.74369146832271127, 0.76226183564938854, 0.75586512287660323, 0.75273608119651803,
    0.73107285985449888, 0.74106484812708251, 0.75395423023104813, 0.75080849131327754, 0.73138959205060983,
    0.75671177399466527, 0.74832930547760945, 0.74880845291914977, 0.7540686363797402,  0.7565010198849843,
    0.75161952813204602, 0.75153847706805033,
};
} // namespace

void StackNoise::build(const BakeData& b, const Pcg64& stream)
{
    if (b.stack.bandEdgesHz.size() != edges_.size())
        throw BakeError("StackNoise: the part needs its 23 band edges");
    std::copy(b.stack.bandEdgesHz.begin(), b.stack.bandEdgesHz.end(), edges_.begin());
    rng_ = stream;
    // The ziggurat's tables (Marsaglia and Tsang 2000, "The Ziggurat Method for Generating Random Variables",
    // 128 layers): layer i's bound zk (on |a 32-bit signed draw|), its width per unit of draw zw and the density
    // at its edge zf.
    const double m1 = 2147483648.0, vn = 9.91256303526217e-3;
    double dn = 3.442619855899, tn = dn;
    const double q = vn / std::exp(-0.5 * dn * dn);
    zk_[0] = static_cast<uint32_t>((dn / q) * m1);
    zk_[1] = 0;
    zw_[0] = q / m1;
    zw_[127] = dn / m1;
    zf_[0] = 1.0;
    zf_[127] = std::exp(-0.5 * dn * dn);
    for (int i = 126; i >= 1; --i)
    {
        dn = std::sqrt(-2.0 * std::log(vn / dn + std::exp(-0.5 * dn * dn)));
        zk_[size_t(i) + 1] = static_cast<uint32_t>((dn / tn) * m1);
        tn = dn;
        zf_[size_t(i)] = std::exp(-0.5 * dn * dn);
        zw_[size_t(i)] = dn / m1;
    }
    built_ = true;
}

void StackNoise::prepare(double sampleRate)
{
    if (!built_)
        return;
    sr_ = sampleRate;
    N_ = 2048;
    while (sampleRate > 1.5 * 48000.0 * (N_ / 2048))
        N_ *= 2;
    H_ = N_ / 4;
    const size_t n = size_t(N_), h = size_t(H_);
    win_.assign(n, 0.0f);
    std::vector<double> w2(n);
    for (size_t j = 0; j < n; ++j)
    {
        const double w = 0.5 - 0.5 * std::cos(2.0 * kPi * double(j) / double(N_));
        win_[j] = static_cast<float>(w);
        w2[j] = w * w;
    }
    // istft's divisor: the summed squared windows of the frames over each sample. The first hop after the strike
    // lies in frames 0, 1 and 2 (no frame before 0); every later hop in four.
    normHead_.assign(h, 0.0f);
    normFull_.assign(h, 0.0f);
    for (size_t j = 0; j < h; ++j)
    {
        normHead_[j] = static_cast<float>(1.0 / (w2[j] + w2[j + h] + w2[j + 2 * h]));
        normFull_[j] = static_cast<float>(1.0 / (w2[j] + w2[j + h] + w2[j + 2 * h] + w2[j + 3 * h]));
    }
    // Each bin's band: band 0 below edge 1, band 21 from edge 21 up to kTopHz; above it none.
    binBand_.assign(n / 2 + 1, int8_t(-1));
    bandLo_.fill(0);
    bandHi_.fill(0);
    for (size_t k = 0; k <= n / 2; ++k)
    {
        const double f = double(k) * sampleRate / double(N_);
        if (f > kTopHz)
            continue;
        int band = 0;
        while (band < kExcitationBands - 1 && f >= edges_[size_t(band) + 1])
            ++band;
        binBand_[k] = static_cast<int8_t>(band);
        if (bandHi_[size_t(band)] == bandLo_[size_t(band)])
            bandLo_[size_t(band)] = static_cast<int>(k);
        bandHi_[size_t(band)] = static_cast<int>(k) + 1;
    }
    // The FFT's bit reversal (as pairs to swap) and its twiddles, stage by stage: exp(-i pi j / half).
    bitRev_.clear();
    int bits = 0;
    while ((1 << bits) < N_)
        ++bits;
    for (int i = 0; i < N_; ++i)
    {
        int r = 0;
        for (int bt = 0; bt < bits; ++bt)
            r |= ((i >> bt) & 1) << (bits - 1 - bt);
        if (i < r)
        {
            bitRev_.push_back(i);
            bitRev_.push_back(r);
        }
    }
    twRe_.clear();
    twIm_.clear();
    for (int half = 1; half < N_; half *= 2)
        for (int j = 0; j < half; ++j)
        {
            const double a = -kPi * double(j) / double(half);
            twRe_.push_back(static_cast<float>(std::cos(a)));
            twIm_.push_back(static_cast<float>(std::sin(a)));
        }
    re_.assign(n, 0.0f);
    im_.assign(n, 0.0f);
    fadeLen_ = std::max(1, static_cast<int>(std::lround(kFadeS * sampleRate)));
    fadeCurve_.assign(size_t(fadeLen_), 0.0f);
    for (int i = 0; i < fadeLen_; ++i)
        fadeCurve_[size_t(i)] = static_cast<float>(0.5 + 0.5 * std::cos(kPi * double(i + 1) / double(fadeLen_)));
    voices_.assign(size_t(kMaxVoices + kSpareVoices), Voice {});
    for (auto& v : voices_)
    {
        v.inL.assign(n, 0.0f);
        v.inR.assign(n, 0.0f);
        v.olaL.assign(n, 0.0f);
        v.olaR.assign(n, 0.0f);
    }
    reset();
    peakVoices_ = 0;
    faded_ = cut_ = 0;
}

void StackNoise::reset() noexcept
{
    for (auto& v : voices_)
        v.used = false;
    active_ = 0;
}

void StackNoise::stopVoice(Voice& v) noexcept
{
    if (v.used)
    {
        v.used = false;
        --active_;
    }
}

void StackNoise::strike(const StackCapture& c, double amplitude, const TimeMap& map) noexcept
{
    if (!built_ || voices_.empty() || c.noise.empty() || c.noiseFrames <= 0 || !(amplitude > 0.0))
        return;
    // The cap: past kMaxVoices sounding, the oldest of them fades out.
    int sounding = 0;
    Voice* oldest = nullptr;
    for (auto& v : voices_)
        if (v.used && !v.fading)
        {
            ++sounding;
            if (oldest == nullptr || v.order < oldest->order)
                oldest = &v;
        }
    if (sounding >= kMaxVoices && oldest != nullptr)
    {
        oldest->fading = true;
        oldest->fadeLeft = fadeLen_;
        ++faded_;
    }
    Voice* slot = nullptr;
    for (auto& v : voices_)
        if (!v.used)
        {
            slot = &v;
            break;
        }
    if (slot == nullptr) // every voice busy: the oldest fading one stops at once
    {
        for (auto& v : voices_)
            if (v.fading && (slot == nullptr || v.order < slot->order))
                slot = &v;
        if (slot == nullptr)
            return;
        stopVoice(*slot);
        ++cut_;
    }
    Voice& v = *slot;
    v.used = true;
    v.fading = v.primed = v.ended = false;
    v.order = ++order_;
    v.cap = &c;
    v.amp = amplitude;
    v.map = map;
    v.nextFrame = 0;
    v.endFrame = 0;
    v.hop = 0;
    v.pos = 0;
    v.fadeLeft = 0;
    ++active_;
    peakVoices_ = std::max(peakVoices_, active_);
}

// Frame k's target energy per band (unnormalised FFT units: the band's mean square x C[b] x (N/2)^2), from the
// data at each band's envelope time. False: every band's is 0. Sets nothing else.
bool StackNoise::targets(const Voice& v, int64_t k, double* tgt) const noexcept
{
    const StackCapture& c = *v.cap;
    const TimeMap& m = v.map;
    const double t = double(k) * double(H_) / sr_;
    const double half = 0.5 * double(N_), scale = half * half * v.amp * v.amp;
    const int nf = c.noiseFrames;
    bool any = false;
    for (int b = 0; b < kExcitationBands; ++b)
    {
        const size_t bs = size_t(b);
        tgt[b] = 0.0;
        double te = t;
        if (m.shift)
            te = (te - m.delay[bs]) * m.speed[bs];
        if (m.ring && m.ringInv[bs] != 1.0 && te > m.keep)
            te = m.keep + (te - m.keep) * m.ringInv[bs];
        const double f = std::max(te, 0.0) / c.noiseFrameS;
        if (!(f < double(nf)))
            continue;
        const int i0 = static_cast<int>(f);
        const double fr = f - double(i0);
        const double v0 = c.noise[size_t(i0) * size_t(kExcitationBands) + bs];
        const double v1 = i0 + 1 < nf ? c.noise[size_t(i0 + 1) * size_t(kExcitationBands) + bs] : 0.0;
        const double nr = v0 + (v1 - v0) * fr;
        if (nr > 0.0 && bandHi_[bs] > bandLo_[bs])
        {
            tgt[b] = nr * nr * kC[b] * scale;
            any = true;
        }
    }
    return any;
}

// Whether every band of frame k is past its data (the voice has no frame from k on).
static bool pastData(const StackCapture& c, const StackNoise::TimeMap& m, double t)
{
    for (int b = 0; b < kExcitationBands; ++b)
    {
        const size_t bs = size_t(b);
        double te = t;
        if (m.shift)
            te = (te - m.delay[bs]) * m.speed[bs];
        if (m.ring && m.ringInv[bs] != 1.0 && te > m.keep)
            te = m.keep + (te - m.keep) * m.ringInv[bs];
        if (std::max(te, 0.0) / c.noiseFrameS < double(c.noiseFrames))
            return false;
    }
    return true;
}

void StackNoise::addFrame(Voice& v) noexcept
{
    const int64_t k = v.nextFrame;
    const size_t n = size_t(N_), h = size_t(H_);
    if (pastData(*v.cap, v.map, double(k) * double(H_) / sr_))
    {
        // An onset shift or ring length can hold a band back, so this is tested on the times, not the targets.
        v.ended = true;
        v.endFrame = k;
        return;
    }
    std::array<double, kExcitationBands> tgt {};
    if (targets(v, k, tgt.data()))
    {
        float* re = re_.data();
        float* im = im_.data();
        const float* w = win_.data();
        for (size_t j = 0; j < n; ++j)
        {
            re[j] = w[j] * v.inL[j];
            im[j] = w[j] * v.inR[j];
        }
        fft(re, im);
        // Per band, each channel's energy (X_L = (Z[k] + conj Z[N-k]) / 2, X_R = (Z[k] - conj Z[N-k]) / 2i over
        // the one-sided bins), its gain, and the scaled bins: Z'[k] = gA Z[k] + gD conj Z[N-k].
        for (int b = 0; b < kExcitationBands; ++b)
        {
            const int lo = bandLo_[size_t(b)], hi = bandHi_[size_t(b)];
            if (hi <= lo)
                continue;
            double enL = 0.0, enR = 0.0;
            for (int q = lo; q < hi; ++q)
            {
                const int mq = q == 0 ? 0 : N_ - q;
                const double zr = re[q], zi = im[q], wr = re[mq], wi = im[mq];
                const double s = 0.25 * (zr * zr + zi * zi + wr * wr + wi * wi), p = 0.5 * (zr * wr - zi * wi);
                enL += s + p;
                enR += s - p;
            }
            const double gl = tgt[size_t(b)] > 0.0 && enL > 0.0 ? std::sqrt(tgt[size_t(b)] / enL) : 0.0;
            const double gr = tgt[size_t(b)] > 0.0 && enR > 0.0 ? std::sqrt(tgt[size_t(b)] / enR) : 0.0;
            const float gA = static_cast<float>(0.5 * (gl + gr)), gD = static_cast<float>(0.5 * (gl - gr));
            for (int q = lo; q < hi; ++q)
            {
                const int mq = q == 0 ? 0 : N_ - q;
                const float zr = re[q], zi = im[q], wr = re[mq], wi = im[mq];
                if (mq == q) // 0 and N/2: their own mirror
                {
                    re[q] = (gA + gD) * zr;
                    im[q] = (gA - gD) * zi;
                }
                else
                {
                    re[q] = gA * zr + gD * wr;
                    im[q] = gA * zi - gD * wi;
                    re[mq] = gA * wr + gD * zr;
                    im[mq] = gA * wi - gD * zi;
                }
            }
        }
        // Bins in no band (above kTopHz) carry nothing.
        for (size_t q = 0; q <= n / 2; ++q)
            if (binBand_[q] < 0)
            {
                const size_t mq = q == 0 ? 0 : n - q;
                re[q] = im[q] = re[mq] = im[mq] = 0.0f;
            }
        fft(im, re); // the inverse (re and im swapped in and out)
        // The window again, 1 / N, into the overlap-add at the frame's place: frame k starts (k - 2) H after the
        // strike, the overlap-add at v.hop H; what lies before the strike is dropped.
        const int64_t off = (k - 2 - v.hop) * int64_t(H_);
        const float invN = 1.0f / float(N_);
        const size_t j0 = off < 0 ? size_t(-off) : 0;
        for (size_t j = j0; j < n; ++j)
        {
            const size_t at = size_t(int64_t(j) + off);
            if (at >= n)
                break;
            const float g = w[j] * invN;
            v.olaL[at] += re[j] * g;
            v.olaR[at] += im[j] * g;
        }
    }
    // The input moves on a hop: the next frame's last H samples are new noise.
    std::memmove(v.inL.data(), v.inL.data() + h, (n - h) * sizeof(float));
    std::memmove(v.inR.data(), v.inR.data() + h, (n - h) * sizeof(float));
    for (size_t j = n - h; j < n; ++j)
        v.inL[j] = gauss();
    for (size_t j = n - h; j < n; ++j)
        v.inR[j] = gauss();
    ++v.nextFrame;
}

void StackNoise::nextHop(Voice& v) noexcept
{
    const size_t n = size_t(N_), h = size_t(H_);
    std::memmove(v.olaL.data(), v.olaL.data() + h, (n - h) * sizeof(float));
    std::memmove(v.olaR.data(), v.olaR.data() + h, (n - h) * sizeof(float));
    std::fill(v.olaL.begin() + std::ptrdiff_t(n - h), v.olaL.end(), 0.0f);
    std::fill(v.olaR.begin() + std::ptrdiff_t(n - h), v.olaR.end(), 0.0f);
    ++v.hop;
    v.pos = 0;
    if (!v.ended)
        addFrame(v); // frame hop + 2, the last one over this hop
}

void StackNoise::process(float* left, float* right, int numSamples) noexcept
{
    if (active_ == 0)
        return;
    const size_t n = size_t(N_), h = size_t(H_);
    for (auto& v : voices_)
    {
        if (!v.used)
            continue;
        if (!v.primed)
        {
            // Frame 0's input: H x 2 zeros (before the strike), then the strike's first 2 H samples of noise.
            std::fill(v.inL.begin(), v.inL.begin() + std::ptrdiff_t(2 * h), 0.0f);
            std::fill(v.inR.begin(), v.inR.begin() + std::ptrdiff_t(2 * h), 0.0f);
            for (size_t j = 2 * h; j < n; ++j)
                v.inL[j] = gauss();
            for (size_t j = 2 * h; j < n; ++j)
                v.inR[j] = gauss();
            std::fill(v.olaL.begin(), v.olaL.end(), 0.0f);
            std::fill(v.olaR.begin(), v.olaR.end(), 0.0f);
            for (int f = 0; f < 3 && !v.ended; ++f) // frames 0, 1 and 2: the first hop's
                addFrame(v);
            v.primed = true;
        }
        int o = 0;
        while (o < numSamples && v.used)
        {
            if (v.pos == H_)
            {
                nextHop(v);
                if (v.ended && v.hop > v.endFrame) // the last frame with data ends in hop endFrame
                {
                    stopVoice(v);
                    break;
                }
            }
            const int cnt = std::min(H_ - v.pos, numSamples - o);
            const float* norm = (v.hop == 0 ? normHead_.data() : normFull_.data()) + v.pos;
            const float* ol = v.olaL.data() + v.pos;
            const float* orr = v.olaR.data() + v.pos;
            if (!v.fading)
                for (int i = 0; i < cnt; ++i)
                {
                    left[o + i] += ol[i] * norm[i];
                    right[o + i] += orr[i] * norm[i];
                }
            else
            {
                int i = 0;
                for (; i < cnt && v.fadeLeft > 0; ++i, --v.fadeLeft)
                {
                    const float g = fadeCurve_[size_t(fadeLen_ - v.fadeLeft)] * norm[i];
                    left[o + i] += ol[i] * g;
                    right[o + i] += orr[i] * g;
                }
                if (v.fadeLeft == 0)
                {
                    stopVoice(v);
                    break;
                }
            }
            v.pos += cnt;
            o += cnt;
        }
    }
}

// A standard normal draw: the ziggurat on one 64-bit draw (its high 32 bits signed for the value, its low 7 for
// the layer, so the two are independent); the rare draws outside a layer's box take the exact test.
float StackNoise::gauss() noexcept
{
    for (;;)
    {
        const uint64_t u = rng_.nextU64();
        const int32_t hz = static_cast<int32_t>(static_cast<uint32_t>(u >> 32));
        const size_t iz = size_t(u & 127u);
        const uint32_t az = hz < 0 ? static_cast<uint32_t>(-static_cast<int64_t>(hz)) : static_cast<uint32_t>(hz);
        const double x = double(hz) * zw_[iz];
        if (az < zk_[iz])
            return static_cast<float>(x);
        if (iz == 0) // the tail beyond r
        {
            constexpr double r = 3.442619855899;
            double xt, y;
            do
            {
                xt = -std::log(1.0 - rng_.nextDouble()) / r;
                y = -std::log(1.0 - rng_.nextDouble());
            } while (y + y < xt * xt);
            return static_cast<float>(hz > 0 ? r + xt : -r - xt);
        }
        if (zf_[iz] + rng_.nextDouble() * (zf_[iz - 1] - zf_[iz]) < std::exp(-0.5 * x * x))
            return static_cast<float>(x);
    }
}

// In-place radix-2 complex FFT (decimation in time), exp(-2 pi i j k / N), unnormalised. Called with re and im
// swapped it gives the inverse (unnormalised): swap(FFT(swap(z))) = N IFFT(z).
void StackNoise::fft(float* re, float* im) const noexcept
{
    for (size_t p = 0; p < bitRev_.size(); p += 2)
    {
        const size_t i = size_t(bitRev_[p]), j = size_t(bitRev_[p + 1]);
        std::swap(re[i], re[j]);
        std::swap(im[i], im[j]);
    }
    const float* twr = twRe_.data();
    const float* twi = twIm_.data();
    for (int half = 1; half < N_; half *= 2)
    {
        const float* __restrict wr = twr + (half - 1);
        const float* __restrict wi = twi + (half - 1);
        for (int base = 0; base < N_; base += 2 * half)
        {
            float* __restrict ar = re + base;
            float* __restrict ai = im + base;
            float* __restrict br = re + base + half;
            float* __restrict bi = im + base + half;
            for (int j = 0; j < half; ++j)
            {
                const float tr = br[j] * wr[j] - bi[j] * wi[j];
                const float ti = br[j] * wi[j] + bi[j] * wr[j];
                br[j] = ar[j] - tr;
                bi[j] = ai[j] - ti;
                ar[j] += tr;
                ai[j] += ti;
            }
        }
    }
}

} // namespace cymbalis
