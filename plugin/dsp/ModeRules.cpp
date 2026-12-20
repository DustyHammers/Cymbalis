#include "ModeRules.h"

#include <algorithm>
#include <cmath>

namespace cymbalis
{

namespace
{
double clamp01(double x) noexcept { return std::min(std::max(x, 0.0), 1.0); }

// As FastEngine's numpyScalarPower (the strike's velocity law).
double power(double x, double p) noexcept
{
    if (p == 1.0) return x;
    if (p == 2.0) return x * x;
    if (p == 0.5) return std::sqrt(x);
    if (p == -1.0) return 1.0 / x;
    if (p == 0.0) return 1.0;
    return std::pow(x, p);
}

// FastEngine::velocityParticipation for one mode at velocity v.
double participation(const VelocityTable& t, size_t i, double v) noexcept
{
    const int nv = t.numVel;
    const double* norms = t.norms.data();
    const double* row = t.curves.data() + i * size_t(nv);
    if (v <= norms[0])
        return row[0] * (v / (norms[0] + 1e-9));
    if (v >= norms[nv - 1])
        return row[nv - 1];
    int idx = static_cast<int>(std::lower_bound(norms, norms + nv, v) - norms) - 1;
    idx = std::min(std::max(idx, 0), nv - 2);
    const double tt = (v - norms[idx]) / (norms[idx + 1] - norms[idx] + 1e-12);
    return row[idx] * (1.0 - tt) + row[idx + 1] * tt;
}

// The twins (doublets) take their parents' value.
void twinsFromParents(const BakeData& b, double* out) noexcept
{
    if (! b.twinsBuilt)
        return;
    const size_t nb = size_t(b.numBaseModes);
    for (size_t i = nb; i < size_t(b.numModes); ++i)
        out[i] = out[size_t(b.doublets.parent[i - nb])];
}

// Calls f(band, idx, m) for each band with modes, idx its m modes in rising frequency (most banks are sorted, but
// not every one: 18" CHINA LOW's china rule moves modes past their neighbours). The indices sit on the stack.
constexpr int kMaxBandModes = 4096;
template <class F>
void forEachBand(const double* freqHz, int n, F&& f)
{
    std::array<int, kMaxBandModes> idx;
    for (int band = 0; band < kExcitationBands; ++band)
    {
        int m = 0;
        for (int i = 0; i < n && m < kMaxBandModes; ++i)
            if (excitationBand(freqHz[i]) == band)
            {
                // Insertion in frequency order (a sorted bank appends).
                int k = m++;
                while (k > 0 && freqHz[idx[size_t(k - 1)]] > freqHz[i])
                {
                    idx[size_t(k)] = idx[size_t(k - 1)];
                    --k;
                }
                idx[size_t(k)] = i;
            }
        if (m > 0)
            f(band, idx.data(), m);
    }
}

// CLOSE PAIRS' scan of one band (idx its m modes in rising frequency): calls pair(i, j) for each neighbouring audible
// pair, i below j.
template <class F>
void scanPairs(const CymbalTuning& c, const double* freqHz, const double* ref, const int* idx, int m, F&& pair)
{
    double top = 0.0;
    for (int k = 0; k < m; ++k)
        top = std::max(top, ref[idx[k]]);
    if (! (top > 0.0))
        return;
    const double audible = top * std::pow(10.0, -kModeAudibleDb / 20.0);
    const double within = std::pow(10.0, c.modePairWithinDb / 20.0);
    int prev = -1;
    for (int k = 0; k < m; ++k)
    {
        const int i = idx[k];
        if (! (ref[i] > 0.0) || ref[i] < audible)
            continue;
        if (prev >= 0 && freqHz[i] - freqHz[prev] < c.modePairHz)
        {
            const double r = ref[i] > ref[prev] ? ref[i] / ref[prev] : ref[prev] / ref[i];
            if (r < within)
                pair(prev, i);
        }
        prev = i;
    }
}
} // namespace

bool hasModeRules(const CymbalTuning& c) noexcept
{
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
        if (c.modePairsDb[j] > 0.0 || c.modeFocusPct[j] != 0.0)
            return true;
    return false;
}

bool hasRingSpread(const CymbalTuning& c) noexcept
{
    for (double x : c.modeRingSpreadPct)
        if (x > 0.0)
            return true;
    return false;
}

bool sameModeRules(const CymbalTuning& a, const CymbalTuning& b) noexcept
{
    if (a.modePairsDb != b.modePairsDb || a.modeFocusPct != b.modeFocusPct)
        return false;
    for (double x : a.modePairsDb)
        if (x > 0.0)
            return a.modePairHz == b.modePairHz && a.modePairWithinDb == b.modePairWithinDb;
    return true;
}

bool sameRingSpread(const CymbalTuning& a, const CymbalTuning& b) noexcept
{
    return a.modeRingSpreadPct == b.modeRingSpreadPct;
}

int ruleModes(const BakeData& b) noexcept
{
    return b.twinsBuilt ? b.numBaseModes : b.numModes;
}

void slotReference(const BakeData& b, size_t slot, double* out) noexcept
{
    const SlotData& s = b.slots[slot];
    const size_t n = size_t(b.numModes);
    const double pos = clamp01(s.position);
    const double edgeFrac = clamp01(1.0 - pos / 0.5);
    // As strike(): an NPZ strike on the entry's own envelope data (a round-robin row on it anywhere, any other entry
    // off the edge), or on edge_npz (an edge strike).
    const EdgeNpz* z = nullptr;
    if (s.stack.ownData || ! (edgeFrac > 0.1))
    {
        if (s.envelopeNpz.present && s.envelopeNpz.useVelw)
            z = &s.envelopeNpz;
    }
    else if (b.edgeNpz.present && b.edgeNpz.useVelw)
        z = &b.edgeNpz;
    if (z != nullptr && ! z->velocities.empty())
    {
        const size_t rows = z->velocities.size();
        const size_t len = z->velw.size() / rows;
        const double* top = z->velw.data() + (rows - 1) * len;
        for (size_t i = 0; i < n; ++i)
            out[i] = i < len ? std::fabs(top[i]) : 0.0;
        twinsFromParents(b, out);
        return;
    }
    const OwnModes& own = s.ownModes;
    if (own.present)
    {
        std::fill(out, out + n, 0.0);
        const size_t m = own.index.size();
        const double* row = own.lnWeight.data() + (own.velocity.size() - 1) * m;
        for (size_t j = 0; j < m; ++j)
            out[size_t(own.index[j])] = std::exp(row[j]);
    }
    else
        std::copy(b.excNorm.begin(), b.excNorm.begin() + std::ptrdiff_t(n), out);
    const double bellFrac = clamp01((pos - 0.5) / 0.5);
    for (size_t i = 0; i < n; ++i)
    {
        double vp = s.hasBowVp ? participation(s.bowVp, i, 1.0) : 1.0; // hertz_vel_scale is 1 at velocity 1
        if (pos > 0.5 && s.hasBellVp)
            vp = (1.0 - bellFrac) * vp + bellFrac * participation(s.bellVp, i, 1.0);
        const double posW = pos <= 0.5 ? b.edgeWeight[i] + (pos / 0.5) * (1.0 - b.edgeWeight[i])
                                       : (1.0 - bellFrac) + bellFrac * b.bellWeight[i];
        out[i] = std::fabs(out[i] * power(vp, s.velGainPower) * posW);
    }
    twinsFromParents(b, out);
}

void knotReference(const BakeData& b, const HiHatKnot& k, bool free, double* out) noexcept
{
    const auto& w = free ? k.weightsFree : k.weights;
    const auto& env = free ? k.stickFree : k.stick;
    std::array<double, kExcitationBands> peak {};
    const size_t frames = size_t(std::max(k.frames, 1));
    for (size_t j = 0; j < size_t(kExcitationBands) && (j + 1) * frames <= env.size(); ++j)
        for (size_t f = 0; f < frames; ++f)
            peak[j] = std::max(peak[j], env[j * frames + f]);
    const size_t n = size_t(b.numModes);
    for (size_t i = 0; i < n; ++i)
        out[i] = i < w.size() ? std::fabs(w[i]) * peak[size_t(excitationBand(b.freqHz[i]))] : 0.0;
}

void modeRuleFactors(const CymbalTuning& c, const double* freqHz, const double* ref, int n, double* out) noexcept
{
    std::fill(out, out + n, 1.0);
    forEachBand(freqHz, n, [&](int band, const int* idx, int m) {
        // FOCUS: each amplitude a to a^e, e = 2^(F / 100), the band's energy kept; as a factor on a (from a / the
        // band's strongest, so nothing under- or overflows).
        const double focus = c.modeFocusPct[size_t(band)];
        if (focus != 0.0)
        {
            double top = 0.0;
            for (int k = 0; k < m; ++k)
                top = std::max(top, ref[idx[k]]);
            if (top > 0.0)
            {
                const double e = std::exp2(focus / 100.0);
                double before = 0.0, after = 0.0;
                for (int k = 0; k < m; ++k)
                    if (const double a = ref[idx[k]]; a > 0.0)
                    {
                        const double x = a / top;
                        const double y = std::pow(x, e);
                        before += x * x;
                        after += y * y;
                    }
                const double g = after > 0.0 ? std::sqrt(before / after) : 1.0;
                for (int k = 0; k < m; ++k)
                    if (const double a = ref[idx[k]]; a > 0.0)
                        out[idx[k]] = std::pow(a / top, e - 1.0) * g;
            }
        }
        // CLOSE PAIRS: the weaker of each pair (on a tie the higher), once even where it is the weaker of two pairs.
        const double cut = c.modePairsDb[size_t(band)];
        if (cut > 0.0)
        {
            const double g = std::pow(10.0, -cut / 20.0);
            int lastCut = -1;
            scanPairs(c, freqHz, ref, idx, m, [&](int i, int j) {
                const int weaker = ref[i] < ref[j] ? i : j;
                if (weaker != lastCut)
                {
                    out[weaker] *= g;
                    lastCut = weaker;
                }
            });
        }
    });
}

void modePairCounts(const CymbalTuning& c, const double* freqHz, const double* ref, int n,
                    std::array<int, kExcitationBands>& out) noexcept
{
    out.fill(0);
    forEachBand(freqHz, n, [&](int band, const int* idx, int m) {
        scanPairs(c, freqHz, ref, idx, m, [&](int, int) { ++out[size_t(band)]; });
    });
}

void slotRuleFactors(const BakeData& b, const CymbalTuning& c, size_t slot, double* out, double* scratch) noexcept
{
    slotReference(b, slot, scratch);
    modeRuleFactors(c, b.freqHz.data(), scratch, ruleModes(b), out);
    twinsFromParents(b, out);
}

size_t hatWeightsSize(const BakeData& b) noexcept
{
    return 2 * b.hihat.knots.size() * size_t(b.numModes);
}

void hatRuleWeights(const BakeData& b, const CymbalTuning& c, double* out, double* scratch) noexcept
{
    const size_t n = size_t(b.numModes), kn = b.hihat.knots.size();
    double* ref = scratch;
    double* factor = scratch + n;
    for (size_t k = 0; k < kn; ++k)
        for (int free = 0; free < 2; ++free)
        {
            const HiHatKnot& knot = b.hihat.knots[k];
            const auto& w = free != 0 ? knot.weightsFree : knot.weights;
            double* dst = out + (size_t(free) * kn + k) * n;
            if (w.size() < n)
            {
                std::fill(dst, dst + n, 0.0);
                continue;
            }
            knotReference(b, knot, free != 0, ref);
            modeRuleFactors(c, b.freqHz.data(), ref, ruleModes(b), factor);
            twinsFromParents(b, factor);
            for (size_t i = 0; i < n; ++i)
                dst[i] = w[i] * factor[i];
        }
}

void knotPairCounts(const BakeData& b, const CymbalTuning& c, const HiHatKnot& k, bool free, double* scratch,
                    std::array<int, kExcitationBands>& out) noexcept
{
    knotReference(b, k, free, scratch);
    modePairCounts(c, b.freqHz.data(), scratch, ruleModes(b), out);
}

void ringSpreadFactors(const BakeData& b, const CymbalTuning& c, double* out, double* scratch) noexcept
{
    const size_t n = size_t(b.numModes);
    const int nb = ruleModes(b);
    std::fill(out, out + n, 0.0);
    // Each set of reference amplitudes at unit energy, added in energy.
    auto add = [&] {
        double e = 0.0;
        for (int i = 0; i < nb; ++i)
            e += scratch[i] * scratch[i];
        if (e > 0.0)
            for (int i = 0; i < nb; ++i)
                out[i] += scratch[i] * scratch[i] / e;
    };
    if (b.hihat.present)
        for (const auto& k : b.hihat.knots)
        {
            knotReference(b, k, false, scratch);
            add();
        }
    else
        for (size_t s = 0; s < b.slots.size(); ++s)
        {
            slotReference(b, s, scratch);
            add();
        }
    forEachBand(b.freqHz.data(), nb, [&](int band, const int* idx, int m) {
        const double r = c.modeRingSpreadPct[size_t(band)];
        double top = 0.0;
        for (int k = 0; k < m; ++k)
            top = std::max(top, out[idx[k]]);
        for (int k = 0; k < m; ++k)
        {
            const int i = idx[k];
            double f = 1.0;
            if (r > 0.0 && top > 0.0)
            {
                const double below = out[i] > 0.0 ? 10.0 * std::log10(top / out[i]) : kModeAudibleDb; // energies: 10 log
                f = 1.0 - 0.75 * (r / 100.0) * std::min(1.0, below / kModeAudibleDb);
            }
            out[i] = f;
        }
    });
    twinsFromParents(b, out);
}

} // namespace cymbalis
