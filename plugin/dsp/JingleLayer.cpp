#include "JingleLayer.h"

#include "Bake.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cymbalis
{

namespace
{
typedef float v4f __attribute__ ((vector_size (16)));
inline v4f ld (const float* p) noexcept
{
    v4f v;
    std::memcpy (&v, p, sizeof v);
    return v;
}
inline void st (float* p, v4f v) noexcept { std::memcpy (p, &v, sizeof v); }
inline float hsum (v4f v) noexcept { return (v[0] + v[1]) + (v[2] + v[3]); }

constexpr double kPi = 3.14159265358979323846;
constexpr double kLn1000 = 6.907755278982137;

// A jingle's modes, from the owner's tambourine recordings (2026-12-20, seven close shakes): the spectrum's peak
// clusters at about 4.1, 4.8, 6.2, 9.8, 10.1, 10.5, 10.8 and 16.6 kHz, as ratios to the first, with their levels
// (dB re the strongest, 10.1 kHz).
constexpr std::array<double, JingleLayer::kModes> kRatio { 1.000, 1.165, 1.500, 2.380, 2.460, 2.560, 2.630, 4.020 };
constexpr std::array<double, JingleLayer::kModes> kLevelDb { -11.0, -12.0, -3.0, -13.0, 0.0, -6.0, -11.0, -14.0 };
constexpr double kFirstHz = 4120.0;
// r(t), as the sizzle chain's.
constexpr double kFlutterHz = 60.0, kFlutterSd = 0.45;

std::uint64_t splitMix (std::uint64_t& x) noexcept
{
    std::uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

// E[max(0, 1 + swing u r)]: u Gaussian clipped to +-3 (unit RMS), r = max(0, 1 + kFlutterSd z), z Gaussian,
// independent; the clash rate divides the swing factor by it, so SWING moves the clashes but not their number.
double swingMean (double swing) noexcept
{
    if (! (swing > 0.0))
        return 1.0;
    const auto phi = [] (double x) { return 0.3989422804014327 * std::exp (-0.5 * x * x); };
    const auto cdf = [] (double x) { return 0.5 * std::erfc (-x * 0.7071067811865476); };
    constexpr int nu = 120, nz = 120;
    const double du = 6.0 / nu, z0 = -1.0 / kFlutterSd, dz = (8.0 - z0) / nz, tail = cdf (-3.0);
    double sum = 0.0;
    for (int j = 0; j < nz; ++j)
    {
        const double z = z0 + (j + 0.5) * dz, r = 1.0 + kFlutterSd * z, wz = phi (z) * dz;
        double over = tail * (std::max (0.0, 1.0 + swing * 3.0 * r) + std::max (0.0, 1.0 - swing * 3.0 * r));
        for (int i = 0; i < nu; ++i)
        {
            const double u = -3.0 + (i + 0.5) * du;
            over += phi (u) * du * std::max (0.0, 1.0 + swing * u * r);
        }
        sum += wz * over;
    }
    return sum + cdf (z0); // r = 0 below z0: the factor is 1 there
}
} // namespace

double JingleLayer::driveWeight (double hz) noexcept
{
    // The modes under 1 kHz, weighted 300/f: the plate's displacement, which throws the jingles.
    return hz > 0.0 && hz < 1000.0 ? 300.0 / hz : 0.0;
}

double JingleLayer::nextUnit() noexcept
{
    std::uint64_t x = s0_;
    const std::uint64_t y = s1_;
    s0_ = y;
    x ^= x << 23;
    s1_ = x ^ y ^ (x >> 17) ^ (y >> 26);
    return (double) ((s1_ + y) >> 11) * (1.0 / 9007199254740992.0);
}

void JingleLayer::build (const BakeData& b, const JingleSpec& spec, bool envelopeDrive)
{
    n_ = b.numModes;
    spec_ = spec;
    envelopeDrive_ = envelopeDrive;
    freq_ = b.freqHz;
    excNorm_ = b.excNorm;
    damp_.assign ((std::size_t) n_, 1.0);

    // The drive's modes: under 1 kHz, weighted 300 Hz / f.
    loIdx_.clear();
    loW_.clear();
    for (int k = 0; k < n_; ++k)
        if (const double w = driveWeight (freq_[(std::size_t) k]); w > 0.0)
        {
            loIdx_.push_back (k);
            loW_.push_back (w);
        }
    nLo_ = (int) loIdx_.size();
    recC_.assign ((std::size_t) (kMaxStrikes * std::max (nLo_, 1)), 0.0f);
    recM_.assign ((std::size_t) (kMaxStrikes * std::max (nLo_, 1)), 0.0f);
    recUsed_.fill (false);

    // The swing's modes, as the sizzle chain's: the kSwingModes low modes with the largest weighted coupling, the
    // bake's own modes only (not DOUBLETS' twins).
    const int nBase = b.twinsBuilt ? b.numBaseModes : n_;
    std::vector<int> order;
    for (int k : loIdx_)
        if (k < nBase)
            order.push_back (k);
    std::stable_sort (order.begin(), order.end(), [this] (int a, int c) {
        return excNorm_[(std::size_t) a] * 300.0 / freq_[(std::size_t) a] > excNorm_[(std::size_t) c] * 300.0 / freq_[(std::size_t) c];
    });
    order.resize ((std::size_t) std::min ((int) order.size(), kSwingModes));
    std::sort (order.begin(), order.end());
    swingIdx_ = order;
    nSwing_ = (int) swingIdx_.size();

    // The jingles, from the seed: per pair its first mode, its upper jingle a little above its lower one, each
    // mode within 1.5 %, its t60 and its level; each takes the stereo of the cymbal's mode nearest it.
    std::uint64_t sm = spec.seed;
    s0_ = splitMix (sm);
    s1_ = splitMix (sm);
    const auto uniform = [this] (double lo, double hi) { return lo + (hi - lo) * nextUnit(); };
    for (int p = 0; p < kPairs; ++p)
    {
        const double f1 = kFirstHz * uniform (0.95, 1.06);
        for (int d = 0; d < 2; ++d)
        {
            const double fd = f1 * (d == 0 ? 1.0 : uniform (1.006, 1.02));
            for (int m = 0; m < kModes; ++m)
            {
                const auto r = (std::size_t) ((p * 2 + d) * kModes + m);
                jf_[r] = fd * kRatio[(std::size_t) m] * uniform (0.985, 1.015);
                jt60_[r] = m == kModes - 1 ? uniform (0.18, 0.30) : uniform (0.20, 0.40);
                jg_[r] = std::pow (10.0, kLevelDb[(std::size_t) m] / 20.0) * uniform (0.7, 1.3);
                int nearest = 0;
                for (int k = 1; k < nBase; ++k)
                    if (std::abs (freq_[(std::size_t) k] - jf_[r]) < std::abs (freq_[(std::size_t) nearest] - jf_[r]))
                        nearest = k;
                jnear_[r] = nearest;
            }
        }
    }
    built_ = true;
    setSettings (settings_);
}

void JingleLayer::prepare (double sampleRate, const double* gainL, const double* gainR, const double* halfCos, const double* halfSin) noexcept
{
    if (! built_)
        return;
    sr_ = sampleRate;
    fadeStep_ = 1.0 / (kFadeS * sr_);
    shakeStep_ = std::exp (-(double) kBlock / (kShakeS * sr_));
    for (std::size_t r = 0; r < (std::size_t) kResonators; ++r)
    {
        const double w = 2.0 * kPi * jf_[r] / sr_;
        const double rho = jf_[r] < 0.48 * sr_ ? std::exp (-kLn1000 / (jt60_[r] * sr_)) : 0.0; // none above Nyquist
        pr_[r] = (float) (rho * std::cos (w));
        pi_[r] = (float) (rho * std::sin (w));
        zr_[r] = zi_[r] = 0.0f;
    }
    for (int j = 0; j < nSwing_; ++j)
    {
        const double w = 2.0 * kPi * freq_[(std::size_t) swingIdx_[(std::size_t) j]] / sr_;
        swRotRe_[(std::size_t) j] = std::cos (w);
        swRotIm_[(std::size_t) j] = std::sin (w);
        swRe_[(std::size_t) j] = swIm_[(std::size_t) j] = 0.0;
        swDec_[(std::size_t) j] = 1.0;
    }
    {
        // r(t)'s low-pass, as the sizzle chain's: 2nd-order Butterworth at kFlutterHz, its output scaled to
        // standard deviation kFlutterSd for unit-variance noise in.
        const double w0 = 2.0 * kPi * kFlutterHz / sr_, cw = std::cos (w0), alpha = std::sin (w0) / (2.0 * std::sqrt (0.5));
        const double a0 = 1.0 + alpha;
        lpB0_ = (1.0 - cw) * 0.5 / a0;
        lpB1_ = (1.0 - cw) / a0;
        lpB2_ = lpB0_;
        lpA1_ = -2.0 * cw / a0;
        lpA2_ = (1.0 - alpha) / a0;
        double z1 = 0.0, z2 = 0.0, energy = 0.0;
        for (int i = 0; i < (int) (2.0 * sr_); ++i)
        {
            const double x = i == 0 ? 1.0 : 0.0;
            const double y = lpB0_ * x + z1;
            z1 = lpB1_ * x - lpA1_ * y + z2;
            z2 = lpB2_ * x - lpA2_ * y;
            energy += y * y;
        }
        lpScale_ = kFlutterSd / std::sqrt (energy);
        lpZ1_ = lpZ2_ = 0.0;
    }
    // The clashes' draws start again from the seed's own stream at every prepare (a render from the start plays
    // the same).
    std::uint64_t sm = spec_.seed ^ 0x6a09e667f3bcc909ULL;
    s0_ = splitMix (sm);
    s1_ = splitMix (sm);
    recUsed_.fill (false);
    envDrive_ = 0.0;
    driveNow_ = gateNow_ = 0.0;
    refractory_.fill (0);
    shake_.fill (0.0);
    resonating_ = false;
    quietSamples_ = 0;
    blockLeft_ = 0;
    clashes_ = 0;
    fade_ = on_ ? 1.0 : 0.0;
    setGains (gainL, gainR, halfCos, halfSin);
}

void JingleLayer::setGains (const double* gainL, const double* gainR, const double* halfCos, const double* halfSin) noexcept
{
    if (! built_)
        return;
    for (std::size_t r = 0; r < (std::size_t) kResonators; ++r)
    {
        const auto k = (std::size_t) jnear_[r];
        double gl = gainL[k], gr = gainR[k];
        const double s = std::sqrt (0.5 * (gl * gl + gr * gr));
        if (! (s > 0.0))
        {
            gl = gr = 1.0;
        }
        else
        {
            gl /= s;
            gr /= s;
        }
        const double g = jg_[r];
        if (halfCos != nullptr)
        {
            // SPACED STEREO: each side the mode's level, turned by +-phi/2 (Re (z e^(+-i phi/2))).
            const double hc = halfCos[k], hs = halfSin[k];
            cl_[r] = (float) (g * std::abs (gl) * hc);
            hl_[r] = (float) (-g * std::abs (gl) * hs);
            cr_[r] = (float) (g * std::abs (gr) * hc);
            hr_[r] = (float) (g * std::abs (gr) * hs);
        }
        else
        {
            cl_[r] = (float) (g * gl);
            cr_[r] = (float) (g * gr);
            hl_[r] = hr_[r] = 0.0f;
        }
    }
}

void JingleLayer::setSettings (const JingleSettings& s) noexcept
{
    settings_ = s;
    if (! built_)
        return;
    levelGain_ = spec_.levelRef * std::pow (10.0, s.jingleLevelDb / 20.0);
    if (s.jingleSwing != swingMeanFor_)
    {
        swingMeanFor_ = s.jingleSwing;
        swingMean_ = swingMean (s.jingleSwing);
    }
    for (int k = 0; k < n_; ++k)
        damp_[(std::size_t) k] = 1.0 + s.jingleDamping * std::pow (freq_[(std::size_t) k] / 4000.0, 1.5);
}

void JingleLayer::setOn (bool on) noexcept
{
    on_ = on;
}

void JingleLayer::strike (const float* re, const float* im, const double* rate, double weight) noexcept
{
    if (! built_ || sr_ <= 0.0 || ! (weight > 0.0))
        return;
    // The swing's modes take the strike's weighted amplitudes and its decay.
    const double share = std::sqrt (weight);
    for (int j = 0; j < nSwing_; ++j)
    {
        const auto k = (std::size_t) swingIdx_[(std::size_t) j];
        const double w = 300.0 / freq_[k] * share;
        swRe_[(std::size_t) j] += w * re[k];
        swIm_[(std::size_t) j] += w * im[k];
        swDec_[(std::size_t) j] = std::exp (-rate[k] / sr_);
    }
    if (envelopeDrive_ || nLo_ == 0)
        return;
    double sum = 0.0;
    for (int i = 0; i < nLo_; ++i)
    {
        const auto k = (std::size_t) loIdx_[(std::size_t) i];
        const double w = loW_[(std::size_t) i];
        sum += w * w * ((double) re[k] * re[k] + (double) im[k] * im[k]);
    }
    if (! (sum > 0.0))
        return;
    // A record: the first free one, else the weakest now.
    int slot = -1;
    double weakest = 0.0;
    for (int s = 0; s < kMaxStrikes; ++s)
    {
        if (! recUsed_[(std::size_t) s])
        {
            slot = s;
            break;
        }
        const double d2 = recShare_[(std::size_t) s] * recSum_[(std::size_t) s];
        if (slot < 0 || d2 < weakest)
        {
            slot = s;
            weakest = d2;
        }
    }
    float* c = recC_.data() + (std::size_t) slot * (std::size_t) nLo_;
    float* m = recM_.data() + (std::size_t) slot * (std::size_t) nLo_;
    const double blockS = (double) kBlock / sr_;
    for (int i = 0; i < nLo_; ++i)
    {
        const auto k = (std::size_t) loIdx_[(std::size_t) i];
        const double w = loW_[(std::size_t) i];
        c[i] = (float) (w * w * ((double) re[k] * re[k] + (double) im[k] * im[k]));
        m[i] = (float) std::exp (-2.0 * (rate[k] + 1.0 / kSettleS) * blockS);
    }
    recSum_[(std::size_t) slot] = sum;
    recShare_[(std::size_t) slot] = weight;
    recUsed_[(std::size_t) slot] = true;
}

// The drive and gate for the block starting here, then the records' decay over it.
void JingleLayer::advanceBlock() noexcept
{
    double d2 = 0.0;
    if (envelopeDrive_)
        d2 = envDrive_ * envDrive_;
    else
        for (int s = 0; s < kMaxStrikes; ++s)
            if (recUsed_[(std::size_t) s])
                d2 += recShare_[(std::size_t) s] * recSum_[(std::size_t) s];
    driveNow_ = std::sqrt (d2) / spec_.driveRef;
    const double stop = settings_.jingleStopDb;
    gateNow_ = driveNow_ > 0.0 ? std::clamp ((20.0 * std::log10 (driveNow_) - stop) / -stop, 0.0, 1.0) : 0.0;
    if (envelopeDrive_)
        return;
    const double floor2 = 1e-12 * spec_.driveRef * spec_.driveRef; // 120 dB under a full hit's
    for (int s = 0; s < kMaxStrikes; ++s)
    {
        if (! recUsed_[(std::size_t) s])
            continue;
        float* c = recC_.data() + (std::size_t) s * (std::size_t) nLo_;
        const float* m = recM_.data() + (std::size_t) s * (std::size_t) nLo_;
        double sum = 0.0;
        for (int i = 0; i < nLo_; ++i)
        {
            c[i] *= m[i];
            sum += c[i];
        }
        recSum_[(std::size_t) s] = sum;
        if (recShare_[(std::size_t) s] * sum < floor2)
            recUsed_[(std::size_t) s] = false;
    }
}

void JingleLayer::clash (int pair) noexcept
{
    const double g = gateNow_;
    const double a0 = std::pow (std::pow (g, 0.8) * (0.6 + 0.55 * nextUnit()), 0.9) * (0.75 + 0.5 * nextUnit());
    const double split = 0.3 + 0.4 * nextUnit();
    const double amp = a0 * levelGain_;
    for (int d = 0; d < 2; ++d)
    {
        const float x = (float) (amp * (d == 0 ? split : 1.0 - split));
        for (int m = 0; m < kModes; ++m)
            zr_[(std::size_t) ((pair * 2 + d) * kModes + m)] += x;
    }
    shake_[(std::size_t) pair] = std::max (shake_[(std::size_t) pair], a0);
    refractory_[(std::size_t) pair] = std::max (1, (int) std::lround (kRefractoryS * sr_));
    resonating_ = true;
    quietSamples_ = 0;
    ++clashes_;
}

bool JingleLayer::isSilent() const noexcept
{
    return ! built_ || ! resonating_;
}

void JingleLayer::process (float* left, float* right, int n) noexcept
{
    if (! built_ || sr_ <= 0.0)
        return;
    const auto& s = settings_;
    int pos = 0;
    while (pos < n)
    {
        if (blockLeft_ == 0)
        {
            advanceBlock();
            for (auto& v : shake_)
                v = v * shakeStep_ < 1e-4 ? 0.0 : v * shakeStep_;
            blockLeft_ = kBlock;
        }
        const int m = std::min (blockLeft_, n - pos);
        const bool active = on_ || fade_ > 0.0;
        const bool clashing = on_ && gateNow_ > 0.0;
        if (! active && ! resonating_)
        {
            blockLeft_ -= m;
            pos += m;
            continue;
        }
        // The swing's RMS over its modes now, and the clash rate per sample before the swing.
        double rms2 = 0.0;
        for (int j = 0; j < nSwing_; ++j)
            rms2 += 0.5 * (swRe_[(std::size_t) j] * swRe_[(std::size_t) j] + swIm_[(std::size_t) j] * swIm_[(std::size_t) j]);
        const double invRms = rms2 > 1e-30 ? 1.0 / std::sqrt (rms2) : 0.0;
        const double rate = clashing ? s.jingleDensity * std::pow (gateNow_, 1.5) / (sr_ * swingMean_) : 0.0;
        for (int i = 0; i < m; ++i)
        {
            if (clashing)
            {
                // u(t) and r(t), as the sizzle chain's; then each pair's draw.
                double sum = 0.0;
                for (int j = 0; j < nSwing_; ++j)
                {
                    const auto q = (std::size_t) j;
                    sum += swRe_[q];
                    const double re = (swRe_[q] * swRotRe_[q] - swIm_[q] * swRotIm_[q]) * swDec_[q];
                    swIm_[q] = (swRe_[q] * swRotIm_[q] + swIm_[q] * swRotRe_[q]) * swDec_[q];
                    swRe_[q] = re;
                }
                const double u = std::clamp (sum * invRms, -3.0, 3.0);
                const double noise = (2.0 * nextUnit() - 1.0) * 1.7320508075688772;
                const double y = lpB0_ * noise + lpZ1_;
                lpZ1_ = lpB1_ * noise - lpA1_ * y + lpZ2_;
                lpZ2_ = lpB2_ * noise - lpA2_ * y;
                const double r = std::max (0.0, 1.0 + lpScale_ * y);
                const double p = rate * std::max (0.0, 1.0 + s.jingleSwing * u * r);
                for (int q = 0; q < kPairs; ++q)
                {
                    if (refractory_[(std::size_t) q] > 0)
                        --refractory_[(std::size_t) q];
                    else if (nextUnit() < p)
                        clash (q);
                }
            }
            fade_ = on_ ? std::min (1.0, fade_ + fadeStep_) : std::max (0.0, fade_ - fadeStep_);
            if (! resonating_)
                continue;
            float* __restrict zr = zr_.data();
            float* __restrict zi = zi_.data();
            v4f accL {}, accR {};
            for (int r = 0; r < kResonators; r += 4)
            {
                const v4f a = ld (zr + r), b = ld (zi + r), c = ld (pr_.data() + r), d = ld (pi_.data() + r);
                const v4f nr = a * c - b * d, ni = a * d + b * c;
                st (zr + r, nr);
                st (zi + r, ni);
                accL += ld (cl_.data() + r) * nr + ld (hl_.data() + r) * ni;
                accR += ld (cr_.data() + r) * nr + ld (hr_.data() + r) * ni;
            }
            const float f = (float) fade_;
            left[pos + i] += f * hsum (accL);
            right[pos + i] += f * hsum (accR);
            ++quietSamples_;
        }
        blockLeft_ -= m;
        pos += m;
        // The resonators are cleared once off and faded out, or 1.2 s (120 dB at the longest t60) after the last
        // clash.
        if (resonating_ && ((! on_ && fade_ <= 0.0) || (double) quietSamples_ > 3.0 * 0.4 * sr_))
        {
            zr_.fill (0.0f);
            zi_.fill (0.0f);
            resonating_ = false;
            quietSamples_ = 0;
        }
    }
}

} // namespace cymbalis
