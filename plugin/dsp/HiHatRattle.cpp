#include "HiHatRattle.h"

#include <algorithm>
#include <cmath>

namespace cymbalis
{

namespace
{
constexpr double kTwoPi = 6.283185307179586476925286766559;
constexpr double kHalfCc = 0.5 / 127.0; // the template is kept within half a CC step of the openness it was made at
constexpr double kSilent = 1e-6;        // the voice stops once every mode is under 1e-6 of the last micro-hit's strength
} // namespace

void HiHatRattle::build(const BakeData& b)
{
    built_ = false;
    if (!b.hihat.present || !b.hihat.rattle.present)
        return;
    const auto& r = b.hihat.rattle;
    openness_ = r.openness;
    rate_s_ = r.ratePerS;
    decay_s_ = r.decayS;
    gain_s_ = r.gain;
    modes_ = r.modes;
    modeGain_ = r.modeGain;
    strengthMin_ = r.strengthMin;
    sets_ = r.phaseSets;
    seed_ = r.seed;
    freq_.resize(modes_.size());
    for (size_t k = 0; k < modes_.size(); ++k)
        freq_[k] = b.freqHz[size_t(modes_[k])];
    const size_t m = modes_.size();
    for (auto* v : {&zr_, &zi_, &stepR_, &stepI_, &tmpl_, &gl_, &gli_, &gr_, &gri_})
        v->assign(m, 0.0);
    cos_.assign(size_t(sets_) * m, 0.0);
    sin_.assign(size_t(sets_) * m, 0.0);
    pending_.assign(size_t(kMaxPending), Pending {});
    built_ = true;
    reset();
}

void HiHatRattle::prepare(double sampleRate)
{
    sr_ = sampleRate;
    decayFor_ = -1.0;
    reset();
}

void HiHatRattle::reset() noexcept
{
    if (!built_)
        return;
    // Its own stream from the data's seed; the fixed strike-phase sets drawn from it first.
    const uint64_t hi = seed_ * 0x9E3779B97F4A7C15ULL ^ 0x5241545445524154ULL; // "RATTLERAT"
    const uint64_t lo = seed_ ^ 0xD1B54A32D192ED03ULL;
    rng_ = Pcg64(Pcg64::make128(hi, lo), Pcg64::make128(0xA0761D6478BD642FULL, 0xE7037ED1A0B428DBULL | 1u));
    const size_t m = modes_.size();
    for (size_t i = 0; i < size_t(sets_) * m; ++i)
    {
        const double ph = kTwoPi * rng_.nextDouble();
        cos_[i] = std::cos(ph);
        sin_[i] = std::sin(ph);
    }
    std::fill(zr_.begin(), zr_.end(), 0.0);
    std::fill(zi_.begin(), zi_.end(), 0.0);
    count_ = 0;
    active_ = false;
    floor_ = 0.0;
    tmplOpen_ = -1.0;
    fired_ = dropped_ = 0;
}

double HiHatRattle::interp(const std::vector<double>& v, double o) const noexcept
{
    const size_t n = openness_.size();
    if (o <= openness_[0])
        return v[0];
    if (o >= openness_[n - 1])
        return v[n - 1];
    size_t j = 1;
    while (j < n - 1 && openness_[j] < o)
        ++j;
    const double t = (o - openness_[j - 1]) / (openness_[j] - openness_[j - 1]);
    return v[j - 1] + t * (v[j] - v[j - 1]);
}

void HiHatRattle::setOpenness(double o) noexcept
{
    if (!built_)
        return;
    rate_ = std::max(interp(rate_s_, o), 0.0);
    gain_ = std::max(interp(gain_s_, o), 0.0);
    decay_ = std::max(interp(decay_s_, o), 1e-4);
    if (decay_ != decayFor_ && sr_ > 0.0)
    {
        const double d = std::exp(-1.0 / (decay_ * sr_));
        for (size_t k = 0; k < modes_.size(); ++k)
        {
            const double w = kTwoPi * freq_[k] / sr_;
            stepR_[k] = d * std::cos(w);
            stepI_[k] = d * std::sin(w);
        }
        decayFor_ = decay_;
    }
}

bool HiHatRattle::templateStale(double o) const noexcept
{
    return tmplOpen_ < 0.0 || std::fabs(o - tmplOpen_) > kHalfCc;
}

void HiHatRattle::setTemplate(const double* coupling, double o) noexcept
{
    for (size_t k = 0; k < modes_.size(); ++k)
        tmpl_[k] = coupling[size_t(modes_[k])] * modeGain_[k];
    tmplOpen_ = o;
}

void HiHatRattle::setOutputGains(const double* gL, const double* gLi, const double* gR, const double* gRi) noexcept
{
    for (size_t k = 0; k < modes_.size(); ++k)
    {
        const size_t i = size_t(modes_[k]);
        gl_[k] = gL[i];
        gr_[k] = gR[i];
        gli_[k] = gLi != nullptr ? gLi[i] : 0.0;
        gri_[k] = gRi != nullptr ? gRi[i] : 0.0;
    }
}

void HiHatRattle::addStream(int64_t s0, int64_t s1, double e, double scale) noexcept
{
    if (!built_ || s1 <= s0 || !(e > 0.0) || !(rate_ > 0.0) || !(gain_ > 0.0) || sr_ <= 0.0)
        return;
    // Poisson count over the block (Knuth: few per block).
    const double lambda = rate_ * e * e * static_cast<double>(s1 - s0) / sr_;
    const double limit = std::exp(-lambda);
    int k = 0;
    for (double p = rng_.nextDouble(); p > limit && k < 64; p *= rng_.nextDouble())
        ++k;
    const double root = std::sqrt(e);
    for (int j = 0; j < k; ++j)
    {
        Pending p;
        p.at = s0 + static_cast<int64_t>(rng_.nextDouble() * static_cast<double>(s1 - s0));
        p.amp = root * (strengthMin_ + (1.0 - strengthMin_) * rng_.nextDouble()) * gain_ * scale;
        p.set = std::min(static_cast<int>(rng_.nextDouble() * sets_), sets_ - 1);
        if (count_ >= kMaxPending)
        {
            ++dropped_;
            continue;
        }
        // Kept in time order (a few at a time).
        int at = count_++;
        while (at > 0 && pending_[size_t(at - 1)].at > p.at)
        {
            pending_[size_t(at)] = pending_[size_t(at - 1)];
            --at;
        }
        pending_[size_t(at)] = p;
    }
}

void HiHatRattle::impulse(const Pending& p) noexcept
{
    const size_t m = modes_.size(), base = size_t(p.set) * m;
    for (size_t k = 0; k < m; ++k)
    {
        const double a = p.amp * tmpl_[k];
        zr_[k] += a * cos_[base + k];
        zi_[k] += a * sin_[base + k];
    }
    double t = 0.0;
    for (size_t k = 0; k < m; ++k)
        t = std::max(t, std::fabs(tmpl_[k]));
    floor_ = std::max(floor_, std::fabs(p.amp) * t * kSilent);
    active_ = true;
    ++fired_;
}

void HiHatRattle::process(float* left, float* right, int n, int64_t start) noexcept
{
    if (!built_ || (!active_ && count_ == 0))
        return;
    const size_t m = modes_.size();
    int used = 0, pos = 0;
    while (pos < n)
    {
        // The micro-hits due at this sample (those already past, at once).
        while (used < count_ && pending_[size_t(used)].at <= start + pos)
            impulse(pending_[size_t(used++)]);
        int end = n;
        if (used < count_)
            end = static_cast<int>(std::min<int64_t>(n, pending_[size_t(used)].at - start));
        if (active_)
            for (int s = pos; s < end; ++s)
            {
                double l = 0.0, r = 0.0;
                for (size_t k = 0; k < m; ++k)
                {
                    const double zr = zr_[k] * stepR_[k] - zi_[k] * stepI_[k];
                    const double zi = zr_[k] * stepI_[k] + zi_[k] * stepR_[k];
                    zr_[k] = zr;
                    zi_[k] = zi;
                    l += zr * gl_[k] - zi * gli_[k];
                    r += zr * gr_[k] - zi * gri_[k];
                }
                left[s] += static_cast<float>(l);
                right[s] += static_cast<float>(r);
            }
        pos = std::max(end, pos);
    }
    // Drop what was played.
    if (used > 0)
    {
        for (int i = used; i < count_; ++i)
            pending_[size_t(i - used)] = pending_[size_t(i)];
        count_ -= used;
    }
    // Silent once every mode is under the floor and nothing waits.
    if (active_)
    {
        double peak = 0.0;
        for (size_t k = 0; k < m; ++k)
            peak = std::max(peak, std::fabs(zr_[k]) + std::fabs(zi_[k]));
        if (count_ == 0 && peak < floor_)
        {
            std::fill(zr_.begin(), zr_.end(), 0.0);
            std::fill(zi_.begin(), zi_.end(), 0.0);
            active_ = false;
            floor_ = 0.0;
        }
    }
}

} // namespace cymbalis
