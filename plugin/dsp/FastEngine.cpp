#include "FastEngine.h"
#include "EngineProfile.h"
#include "VecMath.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <complex>
#include <cstring>
#include <limits>

namespace cymbalis
{

namespace
{
// 128-bit vectors (GCC/Clang vector extension): NEON on arm64, SSE on x86_64. No AVX.
typedef float v4f __attribute__((vector_size(16)));
typedef double v2d __attribute__((vector_size(16)));
typedef int32_t v4i __attribute__((vector_size(16)));

inline v4f ld(const float* p) noexcept
{
    v4f v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

inline void st(float* p, v4f v) noexcept { std::memcpy(p, &v, sizeof v); }

inline v4f splat(float x) noexcept { return v4f {x, x, x, x}; }

inline v4f select(v4i mask, v4f a, v4f b) noexcept { return (v4f) (((v4i) a & mask) | ((v4i) b & ~mask)); }
inline v4f vclamp01(v4f x) noexcept
{
    const v4f zero = splat(0.0f), one = splat(1.0f);
    return select(x < zero, zero, select(x > one, one, x));
}

inline v2d ld2(const double* p) noexcept
{
    v2d v;
    std::memcpy(&v, p, sizeof v);
    return v;
}

inline void st2(double* p, v2d v) noexcept { std::memcpy(p, &v, sizeof v); }

constexpr int kGroup = 16;            // nPad_ is a multiple of this (and of every kernel group)
constexpr double kHpCutoffHz = 120.0; // render() line 703: _hp(out[:,1], 120), 2nd-order Butterworth
constexpr int kDropEvery = 4;         // control blocks between checks for quiet modes and components
constexpr double kSmallAngle = 0.05;  // the series below are used for wander steps under this (rad)
constexpr double kSettled = 1e-6;     // an onset envelope below this (times its largest gain) is over
constexpr double kWashDampFloor = 0.3; // line 1129: wash_damp = max(0.3, ...)
constexpr double kScaleSmoothS = 0.02;  // one-pole smoothing of the LF and MF scales
constexpr double kOutputGainSmoothS = 0.02; // one-pole smoothing of the output gain
constexpr double kHpRampS = 0.02;       // a change of the right-channel high-pass moves over this
constexpr double kLfoSeriesMax = 0.25;  // cosSinSeries() is exact in double below this (rad)
constexpr int kCascadeMaxSpread = 6;   // the energy cascade's farthest target band
// Share of the moved energy of a target band d bands above the source (halving per band),
// before normalising over the targets there are.
constexpr double kCascadeShare[kCascadeMaxSpread + 1] = {0.0, 1.0, 0.5, 0.25, 0.125, 0.0625, 0.03125};

// Vectors of 4 modes per kernel group: enough independent oscillators to hide the
// multiply latency without running out of registers (16 SSE registers, 32 NEON).
#if defined(__aarch64__) || defined(__arm64__)
constexpr int kVecPerGroup = 2;
#else
constexpr int kVecPerGroup = 1;
#endif

double clamp01(double x) { return std::min(std::max(x, 0.0), 1.0); }
constexpr double kLn10 = 2.302585092994045684; // ln 10

int roundUp(int x, int m) { return (x + m - 1) / m * m; }

// Same as Engine.cpp: np.interp for a scalar x, and numpy `arr ** p` for a scalar exponent.
double numpyInterp(double x, const double* xp, const double* fp, int len, int stride)
{
    if (x > xp[len - 1]) return fp[(len - 1) * stride];
    if (x < xp[0]) return fp[0];
    const int j = static_cast<int>(std::upper_bound(xp, xp + len, x) - xp) - 1;
    if (j == len - 1) return fp[j * stride];
    if (xp[j] == x) return fp[j * stride];
    const double slope = (fp[(j + 1) * stride] - fp[j * stride]) / (xp[j + 1] - xp[j]);
    return slope * (x - xp[j]) + fp[j * stride];
}

double numpyScalarPower(double x, double p)
{
    if (p == 1.0) return x;
    if (p == 2.0) return x * x;
    if (p == 0.5) return std::sqrt(x);
    if (p == -1.0) return 1.0 / x;
    if (p == 0.0) return 1.0;
    return std::pow(x, p);
}

// Bilinear-transform Butterworth high-pass, order 2, as scipy butter(2, fc/(SR/2), 'high').
void butterworthHighPass2(double fc, double sr, double& b0, double& b1, double& b2, double& a1, double& a2)
{
    const double k = std::tan(3.14159265358979323846 * fc / sr);
    const double norm = 1.0 / (1.0 + std::sqrt(2.0) * k + k * k);
    b0 = norm;
    b1 = -2.0 * norm;
    b2 = norm;
    a1 = 2.0 * (k * k - 1.0) * norm;
    a2 = (1.0 - std::sqrt(2.0) * k + k * k) * norm;
}

// Bilinear-transform Butterworth band-pass, order 2, as scipy butter(2, [lo, hi] / (SR/2),
// 'band') (dsp_filters._bp): the analog prototype's poles moved to the band (lp2bp_zpk) and
// mapped with the bilinear transform at prewarped edges (bilinear_zpk). Its four poles are
// two conjugate pairs and its zeros +1, +1, -1, -1, so it is two sections
// b0 (1 - z^-2) / (1 + a1 z^-1 + a2 z^-2), the whole gain in the first. Does not allocate.
void butterworthBandPass2(double lo, double hi, double sr, double b0[2], double a1[2], double a2[2]) noexcept
{
    using C = std::complex<double>;
    const double pi = 3.14159265358979323846;
    const double w1 = 4.0 * std::tan(pi * lo / sr), w2 = 4.0 * std::tan(pi * hi / sr);
    const double bw = w2 - w1, wo2 = w1 * w2;
    const C pl = C(-std::sqrt(0.5), std::sqrt(0.5)) * (bw / 2.0); // prototype pole x bw / 2
    const C r = std::sqrt(pl * pl - wo2);
    const C P[2] = {pl + r, pl - r}; // the other two are their conjugates
    double den = 1.0;
    for (const C& q : P)
        den *= std::norm(4.0 - q);
    const double k = bw * bw * 16.0 / den;
    for (int s = 0; s < 2; ++s)
    {
        const C z = (4.0 + P[s]) / (4.0 - P[s]);
        a1[s] = -2.0 * z.real();
        a2[s] = std::norm(z);
        b0[s] = s == 0 ? k : 1.0;
    }
}

// (r + i im)^m by squaring.
void complexPower(double r, double im, int64_t m, double& outR, double& outI)
{
    double ar = 1.0, ai = 0.0;
    while (m > 0)
    {
        if (m & 1)
        {
            const double t = ar * r - ai * im;
            ai = ar * im + ai * r;
            ar = t;
        }
        const double t = r * r - im * im;
        im = 2.0 * r * im;
        r = t;
        m >>= 1;
    }
    outR = ar;
    outI = ai;
}

// complexPower for n modes with the same m, two modes per vector (the same operations).
void complexPowerArray(const double* r, const double* im, int64_t m, double* outR, double* outI, int n)
{
    int i = 0;
    for (; i + 2 <= n; i += 2)
    {
        v2d br = ld2(r + i), bi = ld2(im + i), ar = {1.0, 1.0}, ai = {0.0, 0.0};
        for (int64_t e = m; e > 0; e >>= 1)
        {
            if (e & 1)
            {
                const v2d t = ar * br - ai * bi;
                ai = ar * bi + ai * br;
                ar = t;
            }
            const v2d t = br * br - bi * bi;
            bi = 2.0 * br * bi;
            br = t;
        }
        st2(outR + i, ar);
        st2(outI + i, ai);
    }
    for (; i < n; ++i)
        complexPower(r[i], im[i], m, outR[i], outI[i]);
}

// cos and sin of a small angle by their series to x^11 (error below 1e-16 for |x| <= 0.25).
inline void cosSinSeries(double x, double& c, double& s) noexcept
{
    const double x2 = x * x;
    c = 1.0 - x2 * (0.5 - x2 * (1.0 / 24.0 - x2 * (1.0 / 720.0 - x2 * (1.0 / 40320.0 - x2 * (1.0 / 3628800.0)))));
    s = x * (1.0 - x2 * (1.0 / 6.0 - x2 * (1.0 / 120.0 - x2 * (1.0 / 5040.0 - x2 * (1.0 / 362880.0 - x2 * (1.0 / 39916800.0))))));
}

// cos and sin of x: the series for |x| <= 0.25, std::cos / std::sin above that.
inline void cosSin(double x, double& c, double& s) noexcept
{
    if (std::fabs(x) <= kLfoSeriesMax)
        cosSinSeries(x, c, s);
    else
    {
        c = std::cos(x);
        s = std::sin(x);
    }
}

// hypot(x, y) < t, with hypot only where it can decide: x^2 + y^2 against t^2 carries a
// relative error of a few 1e-16, so outside t^2 (1 +- 1e-12) it gives hypot's answer.
struct BelowHypot
{
    explicit BelowHypot(double t) noexcept : t(t), lo(t * t * (1.0 - 1e-12)), hi(t * t * (1.0 + 1e-12)), squares(t > 1e-150) {}
    bool operator()(double x, double y) const noexcept
    {
        if (squares)
        {
            const double r2 = x * x + y * y;
            if (r2 < lo)
                return true;
            if (r2 > hi)
                return false;
        }
        return std::hypot(x, y) < t;
    }
    double t, lo, hi;
    bool squares; // t^2 is a normal number
};

// The ramp of lines 896-901: min(1, bf + (1 - bf) * te / pt), then max(., 0).
inline double ramp(double bf, double te, double invPt) noexcept
{
    return std::max(std::min(1.0, bf + (1.0 - bf) * te * invPt), 0.0);
}
} // namespace

// Defined here rather than in the header: it compares a double with 0, which the plugin's
// warning flags report in every file that includes the header.
inline bool FastEngine::wanderSteps(size_t k) const noexcept
{
    return actPos_[k] >= 0 || (wanderAll_ && wC_[k] != 0.0);
}

FastEngine::FastEngine(std::shared_ptr<const BakeData> bake)
    : bake_(std::move(bake)), n_(bake_->numModes), params_(bake_->params)
{
    const BakeData& b = *bake_;
    const EngineParams& p = params_;
    if (p.contactPermode && (p.tipTau0 != p.shldTau0 || p.tipTauMax != p.shldTauMax))
        throw BakeError("FastEngine: the contact length depends on the strike position (tip and shoulder taus "
                        "differ); only a position-independent contact is implemented");

    // The 44.1 kHz high-pass of the bake must be what butterworthHighPass2 computes.
    {
        double b0, b1, b2, a1, a2;
        butterworthHighPass2(kHpCutoffHz, b.sampleRate, b0, b1, b2, a1, a2);
        const double mine[6] = {b0, b1, b2, 1.0, a1, a2};
        for (int i = 0; i < 6; ++i)
            if (std::fabs(mine[i] - b.hpSos[i]) > 1e-12)
                throw BakeError("FastEngine: the bake's high-pass is not a 2nd-order 120 Hz Butterworth");
    }

    const size_t n = size_t(n_);
    nPad_ = roundUp(n_, kGroup);
    const size_t np = size_t(nPad_);
    // Doublets: twin lanes after the bake's modes (bakeWithTwins); none without them.
    nBase_ = b.twinsBuilt ? b.numBaseModes : n_;
    if (b.twinsBuilt && b.hihat.present)
        throw BakeError("FastEngine: the hi-hat takes no doublets");
    zr_.assign(n, 0.0);
    zi_.assign(n, 0.0);
    omega_.resize(n);
    cosLp_.resize(n);
    negLambda_.resize(n);
    for (size_t i = 0; i < n; ++i)
    {
        omega_[i] = b.twoPi * b.oscFreqHz(i); // a twin's oscillator at its parent's frequency + its split
        cosLp_[i] = std::cos(b.lfoPhase[i]);
        negLambda_[i] = -b.log1000 / b.t60S[i];
    }
    scratchBandScale_.assign(size_t(std::max(b.velTiltBands, 1)), 1.0);

    // Per-slot and NPZ values the tuning can change (docs/TUNING.md), and the output gain.
    for (const auto& slot : b.slots)
    {
        slotTrim_.push_back(slot.levelTrim);
        slotCurve_.push_back(slot.articulation);
    }
    // Each slot's excitation band gains, per mode.
    excGain_.assign(b.slots.size() * n, 1.0f);
    excGainOn_.assign(b.slots.size(), 0);
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (hasBandGains(b.slots[s].articulation))
        {
            excitationModeGains(b.slots[s].articulation, b.freqHz.data(), n_, excGain_.data() + s * n);
            excGainOn_[s] = 1;
        }
    // Each mode's band and each slot's onset shift (delay, speed per band).
    modeBand_.resize(n);
    for (size_t i = 0; i < n; ++i)
        modeBand_[i] = static_cast<uint8_t>(excitationBand(b.freqHz[i]));
    onsetShiftOn_.assign(b.slots.size(), 0);
    shiftLayers_.assign(b.slots.size(), 0);
    attackLayers_.assign(b.slots.size(), 0);
    for (size_t s = 0; s < b.slots.size(); ++s)
    {
        onsetShiftOn_[s] = hasOnsetShift(b.slots[s].articulation) ? 1 : 0;
        shiftLayers_[s] = hasShiftLayers(b.slots[s].articulation) ? 1 : 0;
        attackLayers_[s] = hasAttackLayers(b.slots[s].articulation) ? 1 : 0;
    }
#if CYMBALIS_TUNING
    onsetPeakMs_.assign(b.slots.size(), {});
    for (auto& a : onsetPeakMs_)
        a.fill(-1.0f);
#endif
    // Each slot's attack band gains, and each mode's distance from 1 kHz in log frequency.
    for (size_t i = 0; i < n; ++i)
        bandHasModes_[modeBand_[i]] = true;
    attackGm1_.assign(b.slots.size() * size_t(kExcitationBands), 0.0);
    attackGm1Max_.assign(b.slots.size(), 0.0);
    attackTauS_.assign(b.slots.size(), 0.08);
    attackOn_.assign(b.slots.size(), 0);
    for (size_t s = 0; s < b.slots.size(); ++s)
        computeAttack(s);
    logF1k_.resize(n);
    for (size_t i = 0; i < n; ++i)
        logF1k_[i] = std::log(b.freqHz[i] / 1000.0);
    ringBandNow_ = b.tuning.cymbal.ringBand;
    ringLengthBuilt_ = b.tuning.cymbal.ringLength;
    hitVar_ = b.tuning.cymbal.hitVariation;
    zeroStart_ = b.tuning.cymbal.zeroStart;
    mergeFade_ = b.tuning.cymbal.mergeFade;
    hitPosSpread_ = b.tuning.cymbal.hitPositionSpread;
    hitVelSpread_ = b.tuning.cymbal.hitVelocitySpreadPct * 0.01;
    hhTipOpenLevel_ = b.tuning.cymbal.hhTipOpenLevel * 0.01;
    hhTipOpenTickDb_ = b.tuning.cymbal.hhTipOpenTickDb;
    hhRingFloor_ = b.tuning.cymbal.hhRingFloor * 0.01;
    hhFreeRing_ = b.tuning.cymbal.hhFreeRing;
    hhTipModesDb_ = b.tuning.cymbal.hhTipModesDb;
    hhMaxOpen_ = b.tuning.cymbal.hhMaxOpen * 0.01;
    hhSplashWindowS_ = b.tuning.cymbal.hhSplashWindowMs * 1e-3;
    hhSplashReopen_ = b.tuning.cymbal.hhSplashReopen * 0.01;
    {
        // HIT VARIATION's stream: two outputs of a copy of the render stream (the strike
        // phases are not touched), mixed with constants, as its state.
        Pcg64 g = b.renderStream;
        const uint64_t hi = g.nextU64() ^ 0x4849545641524941ULL, lo = g.nextU64() ^ 0x9E3779B97F4A7C15ULL;
        hitRng_ = Pcg64(Pcg64::make128(hi, lo), Pcg64::make128(0xDA3E39CB94B95BDBULL, 0x5851F42D4C957F2DULL | 1u));
    }
    remapExp_ = b.edgeNpz.remapExponent;
    envWindowS_ = b.edgeNpz.onsetS;
    frameRestart_ = b.edgeNpz.frameDecayRestart;
    outGain_ = outGainTarget_ = std::pow(10.0, b.outputGainDb / 20.0);

    // LF and MF accumulators: each mode's weight in their scales (lines 391-405), from the
    // bake where it has them. The LF scale applies in both modes:
    // lf + (1 - lf) sigmoid = 1 + (lf - 1)(1 - sigmoid).
    lfOn_ = p.lfDepth > 0.0;
    mfOn_ = p.mfDepth > 0.0;
    lfW_.assign(n, 0.0);
    mfW_.assign(n, 0.0);
    if (! b.lfSigmoid.empty())
        for (size_t i = 0; i < n; ++i)
            lfW_[i] = 1.0 - b.lfSigmoid[i];
    else
        computeLfWeights();
    if (! b.mfBandpass.empty())
        mfW_ = b.mfBandpass;
    else
        computeMfWeights();
    // Wander (lines 864-867): D / lr = (drift x wander_depth / lfoUnit) x (depth scale /
    // (wander_rate_hz x rate scale)).
    lfoUnit_.assign(n, 0.0);
    if (p.wanderRateHz > 0.0)
        for (size_t i = 0; i < n; ++i)
            lfoUnit_[i] = b.lfoRateHz[i] / p.wanderRateHz;
    wC_.assign(n, 0.0);
    W_.assign(n, 0.0);
    cW_ = cosLp_; // at t = 0 the LFO phase is lfoPhase and the wander phase 0, as in Python
    wanderAll_ = false; // until the first strike
    computeWanderTables();
    tauRate_ = p.wanderRateHz;
    contactRot_ = lfOn_ || mfOn_ || wanderOn_;
    // Output gains: the bake's (the pick vectors, or its stereo gains).
    gainL_ = b.gainL.size() == n ? b.gainL : b.pickL;
    gainR_ = b.gainR.size() == n ? b.gainR : b.pickR;
    for (auto* v : {&pendL_, &pendR_, &rampL_, &rampR_})
        v->assign(n, 0.0);
    hpOn_ = b.tuning.cymbal.highPassOn;
    hpHz_ = b.tuning.cymbal.highPassHz;
    hpMix_ = hpOn_ ? 1.0 : 0.0;
    cuLr_ = gainL_;
    cuRr_ = gainR_;
    cuLi_.assign(n, 0.0);
    cuRi_.assign(n, 0.0);
    // The shared oscillator's decay (see oscillatorWash).
    oscWash_ = oscillatorWash(b, p);

    // hertz_vel_scale's reference spectrum: 1 / H(f, tau_ref) = sqrt(1 + (pi f tau_ref)^2).
    hertzRef_.resize(n);
    computeHertzRef();

    const EdgeNpz& z = b.edgeNpz;
    if (z.present)
    {
        remapTable_.resize(z.velocities.size());
        computeRemapTable();
        // EDGE VOICE FROM BOW: the velw table at the bake's value (its own at 0 %).
        velw_.resize(z.velw.size());
        edgeVoiceVelw(b, b.tuning.cymbal.edgeVoiceFromBow, velw_.data());
        voicePercent_ = b.tuning.cymbal.edgeVoiceFromBow;
    }
    // The edge tail (decision 29): the bake's block, on its edge data (the loader refuses it on the hi-hat).
    tailOn_ = z.present && b.edgeTail.present && ! b.hihat.present;
    if (tailOn_)
    {
        const EdgeTailData& d = b.edgeTail;
        if (d.lnGain.size() != size_t(d.numRows) * size_t(d.numSnaps) * n || d.numRows != static_cast<int>(z.velocities.size()))
            throw BakeError("FastEngine: the edge tail does not match the edge data");
        if (z.numBands > kMaxEnvBandsTwins)
            throw BakeError("FastEngine: the edge tail takes at most " + std::to_string(kMaxEnvBandsTwins) + " envelope bands");
        tailNV_ = d.numRows;
        tailNS_ = d.numSnaps;
        tailStart_ = d.startS;
        tailT_ = d.timesS;
        tailLn_.assign(d.lnGain.begin(), d.lnGain.end());
        // The largest ln gain from each snapshot on, per row and mode (tailBound).
        tailSufMax_.assign(tailLn_.size(), 0.0f);
        for (int v = 0; v < tailNV_; ++v)
            for (size_t k = 0; k < n; ++k)
            {
                float m = -1e30f;
                for (int i = tailNS_ - 1; i >= 0; --i)
                {
                    const size_t at = (size_t(v) * size_t(tailNS_) + size_t(i)) * n + k;
                    m = std::max(m, tailLn_[at]);
                    tailSufMax_[at] = m;
                }
            }
        tailA_.assign(n, 0.0);
        tailB_.assign(n, 0.0);
        for (auto& v : tailOut_)
            v.assign(roundUp(n_, kGroup), 1.0f);
    }
    envBake_ = z.present;
    envOn_ = z.present && z.envelopeActive;
    if (envBake_)
    {
        // An envelope strike's level follows its band envelope, not the T60 decay, so the
        // shared oscillator must not decay (oscillatorWash): every component carries its
        // whole decay.
        bandStart_.assign(size_t(z.numBands), 0);
        bandEnd_.assign(size_t(z.numBands), 0);
        for (int k = 0; k < nBase_; ++k) // the bake's modes (twins take their parent's band: copyToTwins)
        {
            const int band = z.bandIndex[size_t(k)];
            if (k > 0 && band < z.bandIndex[size_t(k - 1)])
                throw BakeError("FastEngine: the NPZ envelope bands must rise with the mode index");
            if (k == 0 || band != z.bandIndex[size_t(k - 1)])
                bandStart_[size_t(band)] = k;
            bandEnd_[size_t(band)] = k + 1;
        }
        bandVal0_.assign(size_t(z.numBands), 0.0);
        bandVal1_.assign(size_t(z.numBands), 0.0);
        envPeakS_.assign(size_t(z.numBands), 0.0);
        // The onset-shift band of each envelope band: that of its middle mode (602 and Bettis:
        // the same one-third octaves, to about 0.1 %; Swish: 20 bands of its own, 100 Hz-10 kHz).
        npzShiftBand_.assign(size_t(z.numBands), 0);
        for (int band = 0; band < z.numBands; ++band)
        {
            const size_t bs = size_t(band);
            npzShiftBand_[bs] = bandEnd_[bs] > bandStart_[bs]
                                    ? modeBand_[size_t((bandStart_[bs] + bandEnd_[bs] - 1) / 2)]
                                    : static_cast<uint8_t>(std::min(band, kExcitationBands - 1));
        }
        envRingInv_.assign(size_t(z.numBands), 1.0);
        envRingKeepS_ = std::max(b.tuning.cymbal.edgeRingKeepMs, 0.0) * 1e-3;
        computeEnvRing();
    }
    envBands_ = z.present ? z.numBands : 0;
    // Each slot's own envelope data (decision 25): its velocities remapped by its own exponent.
    // The loader has checked that it shares edge_npz's bands and frame grid (the layout above).
    slotNpz_.assign(b.slots.size(), nullptr);
    slotRemap_.assign(b.slots.size(), {});
    for (size_t s = 0; s < b.slots.size(); ++s)
    {
        const EdgeNpz& sz = b.slots[s].envelopeNpz;
        if (! sz.present)
            continue;
        if (! envBake_ || sz.bandIndex != z.bandIndex || sz.frameDecayPeriodS != z.frameDecayPeriodS)
            throw BakeError("FastEngine: slot " + b.slots[s].name + "'s envelope data must share edge_npz's bands and frame grid");
        slotNpz_[s] = &sz;
        auto& table = slotRemap_[s];
        table.resize(sz.velocities.size());
        const double v0 = sz.velocities.front(), v1 = sz.velocities.back();
        for (size_t k = 0; k < table.size(); ++k)
        {
            const double u = (sz.velocities[k] - v0) / (v1 - v0);
            table[k] = sz.remapExponent == 0.5 ? std::sqrt(u) : std::pow(u, sz.remapExponent);
        }
    }
    hihat_ = b.hihat.present;
    if (hihat_)
        setupHiHat();
    if (p.contactPermode)
    {
        contactPool_.resize(kMaxContacts);
        for (auto& c : contactPool_)
        {
            c.cr.assign(n, 0.0);
            c.ci.assign(n, 0.0);
        }
    }
    // The pool's own slots, then (not the hi-hat's) MERGE FADE's spares, which the pool never chooses.
    poolSlots_ = hihat_ ? kMaxPool : kMaxComponents;
    components_.resize(hihat_ ? kMaxPool : kMaxComponents + kFadeSpares);
    for (auto& c : components_)
    {
        for (auto* v : {&c.Br, &c.Bi, &c.D, &c.dmul, &c.invDmul, &c.gm1, &c.rsl})
            v->assign(np, 0.0f);
        c.rc0.assign(np, 1.0f);
        for (auto* v : {&c.epsK, &c.pt})
            v->assign(np, 0.0);
        if (envBake_)
        {
            for (auto* v : {&c.Er, &c.Ei, &c.fd, &c.em0, &c.em1, &c.emax})
                v->assign(np, 0.0f);
            c.envRingInv.assign(size_t(envBands_), 1.0);
        }
        if (envBake_ && ! hihat_) // SHARED BLOOM
        {
            for (auto* v : {&c.bA, &c.bP, &c.bOwn0, &c.bOwnPk})
                v->assign(size_t(envBands_), 0.0f);
            c.bO.assign(np, 1.0f);
        }
        if (tailOn_) // the edge tail (decision 29)
        {
            for (auto* v : {&c.tailP, &c.tailHold, &c.tailR})
                v->assign(np, 1.0f);
            c.tailPeak.assign(size_t(envBands_), 0.0f);
            for (auto* tc : {&c.tcOwn, &c.tcShared})
            {
                for (auto* v : {&tc->a, &tc->b, &tc->ra, &tc->rb})
                    v->assign(np, 1.0);
                tc->g.assign(np, 1.0f);
                for (auto* v : {&tc->te, &tc->rate, &tc->d})
                    v->assign(size_t(envBands_), 0.0);
                tc->seg.assign(size_t(envBands_), -1);
                tc->dseg.assign(size_t(envBands_), -1);
            }
        }
        if (hihat_)
            c.hhEnv.assign(size_t(kExcitationBands) * size_t(b.hihat.maxFrames + 1), 0.0f);
    }

    // SHARED BLOOM (docs/TUNING.md, "Shared bloom"): its tables, for a bake with edge data.
    bloomReady_ = envBake_ && ! hihat_;
    if (bloomReady_)
        bloomTables();
    bloomOn_ = bloomReady_ && b.tuning.cymbal.edgeSharedBloom;

    actIdx_.assign(np, 0);
    actPos_.assign(n, -1);
    wanderSmall_.assign(np, 1);
    for (auto* v : {&yr_, &yi_, &sr32_, &si32_, &ar_, &ai_, &dar_, &dai_, &pl32_, &pr32_, &dpl32_, &dpr32_})
        v->assign(np, 0.0f);
    for (auto* v : {&Yr_, &Yi_, &cr_, &ci_, &qr_, &qi_, &phiW0_, &phiW_, &dW_, &gBound_})
        v->assign(np, 0.0);
    for (auto* v : {&A0r_, &A0i_, &A1r_, &A1i_, &dropW_, &dropE_, &rotR_, &rotI_, &sumR_, &sumI_})
        v->assign(np, 0.0f);
    // Energy cascade: each mode's share weight (exc_norm), the BOW articulation (its
    // threshold reference), the block gains, and the settings of the bake's tuning.
    cascW_.assign(np, 0.0f);
    modeE_.assign(np, 0.0);
    for (size_t i = 0; i < n; ++i)
        cascW_[i] = static_cast<float>(std::max(b.excNorm[i], 0.0));
    cascSlot_ = -1;
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (b.slots[s].id == "bow")
            cascSlot_ = static_cast<int>(s);
    if (cascSlot_ < 0) // no BOW: the articulation struck nearest the bow position
    {
        cascSlot_ = 0;
        for (size_t s = 1; s < b.slots.size(); ++s)
            if (std::fabs(b.slots[s].position - 0.5) < std::fabs(b.slots[size_t(cascSlot_)].position - 0.5))
                cascSlot_ = static_cast<int>(s);
    }
    blkG_.assign(np, 1.0f);
    injR_.assign(np, 0.0f);
    injI_.assign(np, 0.0f);
    oscG_.assign(np, 1.0);
    setMechanisms(b.tuning.cymbal);
    kinks_.resize(np);
    accL_.assign(size_t(kMaxControlBlock) * 4, 0.0f);
    accR_.assign(size_t(kMaxControlBlock) * 4, 0.0f);
    scratchPhase_.resize(n);
    scratchVel_.resize(n);
    scratchBellVel_.resize(n);
    scratchPosW_.resize(n);
    scratchPkT_.resize(n);
    phaseCos_.resize(n);
    phaseSin_.resize(n);
    zsCos_.resize(n);
    zsSin_.resize(n);
    for (auto* v : {&vmArg_, &vmArg2_, &vmExp_, &vmSin_, &vmCos_, &vmSin2_, &vmCos2_})
        v->resize(n);
    rng_ = b.renderStream; // the strike-phase sequence starts from this preset's seed
    aheadDone_ = 0;
    if (! b.addedModes.empty())
    {
        // Added modes (Bake.h): the own modes draw first, in their order, from rng_; the added
        // ones after them from addRng_: two outputs of a copy of the render stream after the two
        // hitRng_ takes, mixed with constants of its own.
        ownModes_ = b.numOwnModes;
        isAdded_.assign(n, 0);
        for (int k : b.addedModes)
            isAdded_[size_t(k)] = 1;
        drawIdx_.clear();
        for (int k = 0; k < nBase_; ++k) // twins draw from twinRng_
            if (isAdded_[size_t(k)] == 0)
                drawIdx_.push_back(k);
        for (int k : b.addedModes)
            drawIdx_.push_back(k);
        Pcg64 g = b.renderStream;
        g.nextU64();
        g.nextU64();
        const uint64_t hi = g.nextU64() ^ 0x4144444544204D4FULL, lo = g.nextU64() ^ 0xC2B2AE3D27D4EB4FULL;
        addRng_ = Pcg64(Pcg64::make128(hi, lo), Pcg64::make128(0x9E6C63D0676A9A99ULL, 0x2545F4914F6CDD1DULL | 1u));
        for (auto* v : {&drawPhase_, &drawSin_, &drawCos_})
            v->resize(n);
    }
    if (b.twinsBuilt)
    {
        // Doublets (FastEngine.h): each twin's parent and ratio, the parents' twins, and the twins' phase
        // stream: two outputs of a copy of the render stream after hitRng_'s and addRng_'s takes, mixed
        // with constants of its own (rng_ and addRng_ are not touched).
        const size_t nt = size_t(n_ - nBase_);
        if (envBake_ && envBands_ > kMaxEnvBandsTwins)
            throw BakeError("FastEngine: too many envelope bands for doublets");
        twinParent_ = b.doublets.parent;
        twinRatio_ = b.doublets.ratio;
        twinOf_.assign(size_t(nBase_), -1);
        for (size_t t = 0; t < nt; ++t)
            twinOf_[size_t(twinParent_[t])] = static_cast<int>(t);
        for (auto* v : {&twinC_, &twinS_, &twinM_})
            v->assign(nt, 0.0);
        // The twins draw in order of rising frequency, from a stream seeded as the added modes' stream
        // (addRng_) would be: the approved test bakes built each twin as an added mode, inserted at its
        // frequency, so they drew these phases. It is a stream of its own (the bake's modes keep every draw
        // of rng_ and addRng_); a bake that also has added modes takes other constants for it.
        twinDrawOrder_.resize(nt);
        for (size_t t = 0; t < nt; ++t)
            twinDrawOrder_[t] = static_cast<int>(t);
        std::stable_sort(twinDrawOrder_.begin(), twinDrawOrder_.end(), [&](int x, int y) {
            return b.oscFreqHz(size_t(nBase_ + x)) < b.oscFreqHz(size_t(nBase_ + y));
        });
        Pcg64 g = b.renderStream;
        g.nextU64();
        g.nextU64();
        if (b.addedModes.empty())
        {
            const uint64_t hi = g.nextU64() ^ 0x4144444544204D4FULL, lo = g.nextU64() ^ 0xC2B2AE3D27D4EB4FULL;
            twinRng_ = Pcg64(Pcg64::make128(hi, lo), Pcg64::make128(0x9E6C63D0676A9A99ULL, 0x2545F4914F6CDD1DULL | 1u));
        }
        else
        {
            g.nextU64();
            g.nextU64();
            const uint64_t hi = g.nextU64() ^ 0x444F55424C455453ULL, lo = g.nextU64() ^ 0x165667B19E3779F9ULL;
            twinRng_ = Pcg64(Pcg64::make128(hi, lo), Pcg64::make128(0x14057B7EF767814FULL, 0x5851F42D4C957F2DULL | 1u));
        }
        // The cascade's weights at k = 0: the bake's modes' own, none for the twins.
        cascWEff_ = cascW_;
        for (size_t t = 0; t < nt; ++t)
            cascWEff_[size_t(nBase_) + t] = 0.0f;
        cascWK_ = 0.0;
    }
}

// About 2.8 ms between control points at every supported rate. With NPZ edge data (a band
// envelope, or one the tuning can switch on), a whole number of blocks per 20 ms frame of the
// in-frame decay (line 889), so its restarts fall on control points: 7 x 126 at 44.1 kHz,
// 8 x 120 at 48 kHz, 7 x 252 at 88.2 kHz, 8 x 240 at 96 kHz.
int FastEngine::controlBlockFor(const BakeData& b, double sampleRate, int* frameBlocks) noexcept
{
    int K = sampleRate > 50000.0 ? 256 : 128;
    if (b.edgeNpz.present)
    {
        const double frame = b.edgeNpz.frameDecayPeriodS * sampleRate;
        const int blocks = std::max(1, static_cast<int>(std::lround(frame / K)));
        K = std::min(kMaxControlBlock, std::max(16, static_cast<int>(std::lround(frame / blocks))));
        if (frameBlocks != nullptr)
            *frameBlocks = blocks;
    }
    return K;
}

// The shared oscillator's decay: T60 / the smallest wash_damp a strike with a velocity in
// 0..1 can have, so every strike's own decay relative to it is >= 0 (it only falls). With
// NPZ edge data (a band envelope, or one the tuning can switch on) it has none: every strike
// carries its whole decay.
double FastEngine::oscillatorWash(const BakeData& b, const EngineParams& p) noexcept
{
    if (b.edgeNpz.present || b.hihat.present) // the hi-hat's strikes follow their envelopes too
        return 0.0;
    return std::max(kWashDampFloor, 1.0 + p.velLenTilt * ((p.velLenTilt >= 0.0 ? 0.0 : 1.0) - p.velLenTiltRef));
}

// Contact force (_apply_strike lines 1073-1091). The taus and sigmas are samples at the
// bake's rate (44.1 kHz); here they are converted to samples at the host rate, so the
// contact keeps its duration in seconds. At 44.1 kHz this is Python's matrix. Stored
// sample-major (len x numModes) so each contact sample reads one contiguous row.
void FastEngine::contactForce(const BakeData& b, const EngineParams& p, double sampleRate, std::vector<double>& force,
                              int& len)
{
    const size_t n = size_t(b.numModes);
    const double ratio = sampleRate / b.sampleRate;
    const double tau0 = p.tipTau0, tauM = p.tipTauMax; // position-independent (checked)
    const double fMax = *std::max_element(b.freqHz.begin(), b.freqHz.end());
    std::vector<double> tau(n), sig(n);
    double sigMax = -1.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double fNorm = std::sqrt(b.freqHz[i] / (fMax + 1e-9));
        const double t44 = tauM - (tauM - tau0) * fNorm;
        const double s44 = std::max(t44 * p.sigmaRatio, 1.0);
        tau[i] = t44 * ratio;
        sig[i] = s44 * ratio;
        sigMax = std::max(sigMax, s44);
    }
    len = static_cast<int>(tauM * ratio + 3.0 * sigMax * ratio) + 1;
    const size_t L = size_t(len);
    force.assign(L * n, 0.0);
    std::vector<double> row(L);
    for (size_t i = 0; i < n; ++i)
    {
        double sum = 0.0;
        for (size_t k = 0; k < L; ++k)
        {
            const double x = (static_cast<double>(k) - tau[i]) / sig[i];
            row[k] = std::exp(-0.5 * (x * x));
            sum += row[k];
        }
        const double denom = sum + 1e-9;
        for (size_t k = 0; k < L; ++k)
            force[k * n + i] = row[k] / denom;
    }
}

// Every decay coefficient of every mode at a rate and control block, from its decay rate
// -ln(1000) / T60: the undamped per-sample step (contact phase), the shared oscillator's
// per-sample and per-block steps (decay T60 / oscWash) and the contact's response
// H = sum_j f_j step^(len - j), the state a unit coupling leaves at the end of a contact.
// Allocates only when `out` does not have the bake's sizes.
void FastEngine::computeDecay(const BakeData& b, double sampleRate, int K, double oscWash, const double* negLambda,
                              const std::vector<double>& force, int contactLen, DecaySet& out)
{
    const size_t n = size_t(b.numModes), np = size_t(roundUp(b.numModes, kGroup));
    for (auto* v : {&out.negLambda, &out.stepR, &out.stepI, &out.oscR, &out.oscI, &out.PKr, &out.PKi, &out.Hr, &out.Hi})
        if (v->size() != n)
            v->resize(n);
    for (auto* v : {&out.H32r, &out.H32i})
        if (v->size() != np)
            v->assign(np, 0.0f);
    out.sampleRate = sampleRate;
    out.controlBlock = K;
    for (size_t i = 0; i < n; ++i)
    {
        const double omega = b.twoPi * b.oscFreqHz(i);
        const double c1 = std::cos(omega / sampleRate), s1 = std::sin(omega / sampleRate);
        const double e = std::exp(negLambda[i] / sampleRate);
        out.negLambda[i] = negLambda[i];
        out.stepR[i] = c1 * e;
        out.stepI[i] = s1 * e;
        const double eo = std::exp(negLambda[i] * oscWash / sampleRate);
        out.oscR[i] = c1 * eo;
        out.oscI[i] = s1 * eo;
        const double eK = std::exp(negLambda[i] * oscWash * K / sampleRate);
        out.PKr[i] = std::cos(omega * K / sampleRate) * eK;
        out.PKi[i] = std::sin(omega * K / sampleRate) * eK;
        double hr = 0.0, hi = 0.0;
        for (size_t k = 0; k < size_t(contactLen); ++k)
        {
            hr += force[k * n + i];
            const double t = hr * out.stepR[i] - hi * out.stepI[i];
            hi = hr * out.stepI[i] + hi * out.stepR[i];
            hr = t;
        }
        out.Hr[i] = hr;
        out.Hi[i] = hi;
        out.H32r[i] = static_cast<float>(hr);
        out.H32i[i] = static_cast<float>(hi);
    }
}

// The coefficients of `d` become the engine's (vectors swapped: no allocation); `d` holds
// the previous ones.
void FastEngine::takeDecay(DecaySet& d) noexcept
{
    std::swap(negLambda_, d.negLambda);
    std::swap(stepR_, d.stepR);
    std::swap(stepI_, d.stepI);
    std::swap(oscR_, d.oscR);
    std::swap(oscI_, d.oscI);
    std::swap(PKr_, d.PKr);
    std::swap(PKi_, d.PKi);
    std::swap(Hr_, d.Hr);
    std::swap(Hi_, d.Hi);
    std::swap(H32r_, d.H32r);
    std::swap(H32i_, d.H32i);
}

void FastEngine::prepare(double sampleRate)
{
    const BakeData& b = *bake_;
    const EngineParams& p = params_;
    if (sr_ > 0.0)
    {
        timeBase_ += static_cast<double>(clock_) / sr_;
        clock_ = 0;
    }
    sr_ = sampleRate;
    K_ = controlBlockFor(b, sr_, &frameBlocks_);
    tailStep_ = static_cast<double>(K_) / sr_; // the edge tail's runs advance by one control block

    // A per-band ring length set live (Tuning window) and not yet taken over: its decay rates,
    // the rest is computed here for this rate.
    if (decayPending_)
    {
        std::copy(pendDecay_.negLambda.begin(), pendDecay_.negLambda.end(), negLambda_.begin());
        decayPending_ = false;
    }
    // Contact force (_apply_strike lines 1073-1091) and every decay coefficient at the host rate.
    if (p.contactPermode)
        contactForce(b, p, sr_, force_, contactLen_);
    else
    {
        force_.clear();
        contactLen_ = 0;
    }
    DecaySet d;
    computeDecay(b, sr_, K_, oscWash_, negLambda_.data(), force_, contactLen_, d);
    pendDecay_ = d; // preallocated for live changes (the same sizes)
    takeDecay(d);
    clearBlockGains();
    cascComp_ = -1;
    cascAct_.fill(0.0);
    dampX_.fill(0.0);
    rhoAny_ = false;
    updateMechanisms(); // its coefficients at this rate, and its threshold with this H

    highPassTargets(hpHz_, hpCoef_);
    hpRampLeft_ = 0;
    hpMix_ = hpOn_ ? 1.0 : 0.0;
    outGainCoef_ = 1.0 - std::exp(-1.0 / (kOutputGainSmoothS * sr_));
    // Stick click: room for the longest burst the tuning allows, per voice.
    stickMaxLen_ = static_cast<int>(kStickLenMaxMs * 0.001 * sr_) + 1;
    stickNoise_.assign(size_t(kStickVoices) * size_t(stickMaxLen_), 0.0f);
    for (size_t v = 0; v < stick_.size(); ++v)
    {
        stick_[v] = StickVoice {};
        stick_[v].noise = stickNoise_.data() + v * size_t(stickMaxLen_);
    }
    stickActive_ = 0;

    // Silence: no ringing, no running contact, no components, a fresh (silent) segment.
    std::fill(zr_.begin(), zr_.end(), 0.0);
    std::fill(zi_.begin(), zi_.end(), 0.0);
    for (auto& c : components_)
    {
        c.used = false;
        c.bloomJoined = c.bPlain = false;
        c.fadeOut = c.fadeIn = false;
    }
    fadeAt_ = -1;
    bloomEnd_ = -1.0; // SHARED BLOOM: none running, none asked for
    bloomPendingT_ = -1.0;
    bloomSlot_ = -1;
    bloomEsT0_ = bloomEsT1_ = -1.0;
    activeContacts_ = 0;
    hpZ0_ = hpZ1_ = 0.0;
    splashUntil_ = -1.0; // the hi-hat's foot splash: nothing rings to splash after
    // Nothing rings: new output gains apply at once.
    gainRamp_ = false;
    if (gainPending_)
    {
        gainL_ = pendL_;
        gainR_ = pendR_;
        gainPending_ = false;
    }
    sampleNow_ = 0;
    baseSample_ = 0;
    startFreePhase();
}

double FastEngine::timeSeconds() const noexcept
{
    return sr_ > 0.0 ? timeBase_ + static_cast<double>(clock_) / sr_ : timeBase_;
}

int FastEngine::activeComponents() const noexcept
{
    int count = 0;
    for (const auto& c : components_)
        count += c.used ? 1 : 0;
    return count;
}

void FastEngine::process(float* left, float* right, int numSamples) noexcept
{
    if (!hihat_)
    {
        processSpan(left, right, numSamples);
        return;
    }
    // HI-HAT: the span up to the sample where the pedal fires FOOT (or SPLASH), the strike, the
    // rest. The smoothed openness moves monotonically within a pedal segment, so it falls below
    // footClosedBelow, or rises to the splash's reopen level, at most once in it, at a time
    // solved for exactly.
    const HiHatData& h = bake_->hihat;
    int done = 0;
    while (done < numSamples)
    {
        int m = numSamples - done;
        bool fire = false, splash = false;
        if (isPrepared() && hhFootSlot_ >= 0)
        {
            const double t = timeSeconds();
            const double o = pedalAt(t);
            if (o >= h.footRearmAbove)
                footArmed_ = true;
            const PedalSegment& s = pedal_[size_t(pedalHead_)];
            if (footArmed_ && s.target < h.footClosedBelow)
            {
                if (o < h.footClosedBelow)
                {
                    m = 0;
                    fire = true;
                }
                else
                {
                    const double tc = s.t0 + h.pedalSmoothS * std::log((s.o0 - s.target) / (h.footClosedBelow - s.target));
                    const double k = std::ceil((tc - t) * sr_ - 1e-9); // the first sample at or after it
                    if (k < static_cast<double>(m))
                    {
                        m = std::max(0, static_cast<int>(k));
                        fire = true;
                    }
                }
            }
            // The foot splash: armed after a FOOT until its time + SPLASH WINDOW, it is struck where
            // the smoothed openness reaches SPLASH REOPEN within that time (at once if it is there).
            if (splashUntil_ >= 0.0)
            {
                if (t > splashUntil_)
                    splashUntil_ = -1.0;
                else
                {
                    double k = -1.0;
                    if (o >= splashReopen_)
                        k = 0.0;
                    else if (s.target > splashReopen_)
                    {
                        const double tc = s.t0 + h.pedalSmoothS * std::log((s.o0 - s.target) / (splashReopen_ - s.target));
                        if (tc <= splashUntil_)
                            k = std::max(0.0, std::ceil((tc - t) * sr_ - 1e-9));
                    }
                    if (k >= 0.0 && k < static_cast<double>(m))
                    {
                        m = static_cast<int>(k);
                        fire = false;
                        splash = true;
                    }
                }
            }
        }
        if (m > 0)
        {
            processSpan(left + done, right + done, m);
            done += m;
        }
        if (fire)
            footStrike();
        else if (splash)
            splashStrike();
    }
    if (isPrepared() && pedalAt(timeSeconds()) >= h.footRearmAbove)
        footArmed_ = true;
}

void FastEngine::processSpan(float* left, float* right, int numSamples) noexcept
{
    if (numSamples <= 0) return;
    if (!isPrepared())
    {
        std::fill(left, left + numSamples, 0.0f);
        std::fill(right, right + numSamples, 0.0f);
        return;
    }
    sampleNow_ = static_cast<int64_t>(clock_);
    if (aheadDone_ < n_ || !(rng_ == aheadFrom_) || (! drawIdx_.empty() && !(addRng_ == aheadAddFrom_)))
        drawPhasesAhead((n_ + 3) / 4);
    int pos = 0;
    while (pos < numSamples)
    {
        if (activeContacts_ > 0)
        {
            CYM_PROF_BEGIN(contactSample);
            renderContactSample(left + pos, right + pos);
            CYM_PROF_END(contactSample);
            ++pos;
        }
        else
        {
            renderFree(left + pos, right + pos, numSamples - pos);
            pos = numSamples;
        }
    }

    // Stick clicks, into both channels (lines 1210-1211), before the high-pass as in render().
    if (stickActive_ > 0)
    {
        CYM_PROF_BEGIN(stickRender);
        renderStick(left, right, numSamples);
        CYM_PROF_END(stickRender);
    }
    CYM_PROF_BEGIN(highPass);

    // Right-channel high-pass (render() line 703; its on/off and frequency are tuning values),
    // direct form II transposed, in double.
    if (hpRampLeft_ == 0 && hpMix_ == 1.0)
    {
        const double b0 = hpCoef_[0], b1 = hpCoef_[1], b2 = hpCoef_[2], a1 = hpCoef_[3], a2 = hpCoef_[4];
        double z0 = hpZ0_, z1 = hpZ1_;
        for (int j = 0; j < numSamples; ++j)
        {
            const double x = right[j];
            const double y = b0 * x + z0;
            z0 = b1 * x - a1 * y + z1;
            z1 = b2 * x - a2 * y;
            right[j] = static_cast<float>(y);
        }
        hpZ0_ = z0;
        hpZ1_ = z1;
    }
    else if (hpRampLeft_ > 0 || hpMix_ != 0.0)
    {
        // Moving to new settings: the coefficients and the share of the filtered signal
        // change linearly, sample by sample (a linear path between two stable 2nd-order
        // high-passes stays stable and keeps the zeros at DC).
        double z0 = hpZ0_, z1 = hpZ1_;
        for (int j = 0; j < numSamples; ++j)
        {
            if (hpRampLeft_ > 0)
            {
                if (--hpRampLeft_ == 0)
                {
                    std::copy(hpTarget_, hpTarget_ + 5, hpCoef_);
                    hpMix_ = hpOn_ ? 1.0 : 0.0;
                }
                else
                {
                    for (int i = 0; i < 5; ++i)
                        hpCoef_[i] += hpStep_[i];
                    hpMix_ += hpMixStep_;
                }
            }
            const double x = right[j];
            const double y = hpCoef_[0] * x + z0;
            z0 = hpCoef_[1] * x - hpCoef_[3] * y + z1;
            z1 = hpCoef_[2] * x - hpCoef_[4] * y;
            right[j] = static_cast<float>(x + hpMix_ * (y - x));
        }
        hpZ0_ = z0;
        hpZ1_ = z1;
    }
    else
        hpZ0_ = hpZ1_ = 0.0; // off: the right channel as it is; the filter starts clear when switched on

    // Output gain of the preset (docs/TUNING.md), smoothed when it changes.
    if (outGain_ != 1.0 || outGainTarget_ != 1.0)
    {
        double g = outGain_;
        if (std::fabs(outGainTarget_ - g) <= 1e-7 * outGainTarget_)
        {
            g = outGainTarget_;
            const float gf = static_cast<float>(g);
            for (int j = 0; j < numSamples; ++j)
            {
                left[j] *= gf;
                right[j] *= gf;
            }
        }
        else
            for (int j = 0; j < numSamples; ++j)
            {
                g += (outGainTarget_ - g) * outGainCoef_;
                left[j] = static_cast<float>(left[j] * g);
                right[j] = static_cast<float>(right[j] * g);
            }
        outGain_ = g;
    }
    CYM_PROF_END(highPass);
    clock_ += static_cast<uint64_t>(numSamples);
}

// Contact phase, one sample, as Engine::renderContactSample, with the host-rate force and
// step: the whole state (every component and the running injections) without the strikes'
// own factors (PORT_MAP f.4, as in Python), but with the cymbal-wide LF/MF gain and wander
// phase of the latest strike, so that neither steps at a contact (PORT_MAP, live-engine
// decision 6).
void FastEngine::renderContactSample(float* left, float* right) noexcept
{
    const int n = n_;
    double* __restrict zr = zr_.data();
    double* __restrict zi = zi_.data();
    for (int c = 0; c < activeContacts_; ++c)
    {
        const Contact& ct = contactPool_[size_t(c)];
        const double* __restrict force = force_.data() + size_t(ct.k) * size_t(n);
        const double* __restrict cr = ct.cr.data();
        const double* __restrict ci = ct.ci.data();
        for (int i = 0; i < n; ++i)
        {
            zr[i] += force[i] * cr[i];
            zi[i] += force[i] * ci[i];
        }
    }
    // Output Re(state x u) . pick (u = gain x exp(i W), 1 without the cymbal-wide factors),
    // then one undamped step. Partial sums in two 2-lane vectors.
    if (contactRot_)
    {
        renderContactRotated(left, right);
        return;
    }
    const double* __restrict pickL = gainL_.data();
    const double* __restrict pickR = gainR_.data();
    const double* __restrict mr = stepR_.data();
    const double* __restrict mi = stepI_.data();
    v2d al0 = {0.0, 0.0}, al1 = {0.0, 0.0}, ar0 = {0.0, 0.0}, ar1 = {0.0, 0.0};
    int i = 0;
    for (; i + 4 <= nBase_; i += 4) // the bake's modes; the scalar loop takes the rest, then the twins
    {
        const v2d r0 = ld2(zr + i), r1 = ld2(zr + i + 2);
        const v2d m0 = ld2(zi + i), m1 = ld2(zi + i + 2);
        al0 += r0 * ld2(pickL + i);
        al1 += r1 * ld2(pickL + i + 2);
        ar0 += r0 * ld2(pickR + i);
        ar1 += r1 * ld2(pickR + i + 2);
        const v2d sr0 = ld2(mr + i), sr1 = ld2(mr + i + 2);
        const v2d si0 = ld2(mi + i), si1 = ld2(mi + i + 2);
        st2(zr + i, r0 * sr0 - m0 * si0);
        st2(zr + i + 2, r1 * sr1 - m1 * si1);
        st2(zi + i, r0 * si0 + m0 * sr0);
        st2(zi + i + 2, r1 * si1 + m1 * sr1);
    }
    double sl[4] = {al0[0], al0[1], al1[0], al1[1]};
    double sr[4] = {ar0[0], ar0[1], ar1[0], ar1[1]};
    for (; i < n; ++i)
    {
        sl[0] += zr[i] * pickL[i];
        sr[0] += zr[i] * pickR[i];
        const double r = zr[i] * mr[i] - zi[i] * mi[i];
        zi[i] = zr[i] * mi[i] + zi[i] * mr[i];
        zr[i] = r;
    }
    left[0] = static_cast<float>((sl[0] + sl[1]) + (sl[2] + sl[3]));
    right[0] = static_cast<float>((sr[0] + sr[1]) + (sr[2] + sr[3]));
    endContactSample();
}

// The same with the cymbal-wide factor u: out = Re(z) Re(u) pick - Im(z) Im(u) pick.
void FastEngine::renderContactRotated(float* left, float* right) noexcept
{
    const int n = n_;
    double* __restrict zr = zr_.data();
    double* __restrict zi = zi_.data();
    const double* __restrict lr = cuLr_.data();
    const double* __restrict li = cuLi_.data();
    const double* __restrict rr = cuRr_.data();
    const double* __restrict ri = cuRi_.data();
    const double* __restrict mr = stepR_.data();
    const double* __restrict mi = stepI_.data();
    v2d al0 = {0.0, 0.0}, al1 = {0.0, 0.0}, ar0 = {0.0, 0.0}, ar1 = {0.0, 0.0};
    int i = 0;
    for (; i + 4 <= nBase_; i += 4) // the bake's modes; the scalar loop takes the rest, then the twins
    {
        const v2d r0 = ld2(zr + i), r1 = ld2(zr + i + 2);
        const v2d m0 = ld2(zi + i), m1 = ld2(zi + i + 2);
        al0 += r0 * ld2(lr + i) - m0 * ld2(li + i);
        al1 += r1 * ld2(lr + i + 2) - m1 * ld2(li + i + 2);
        ar0 += r0 * ld2(rr + i) - m0 * ld2(ri + i);
        ar1 += r1 * ld2(rr + i + 2) - m1 * ld2(ri + i + 2);
        const v2d sr0 = ld2(mr + i), sr1 = ld2(mr + i + 2);
        const v2d si0 = ld2(mi + i), si1 = ld2(mi + i + 2);
        st2(zr + i, r0 * sr0 - m0 * si0);
        st2(zr + i + 2, r1 * sr1 - m1 * si1);
        st2(zi + i, r0 * si0 + m0 * sr0);
        st2(zi + i + 2, r1 * si1 + m1 * sr1);
    }
    double sl[4] = {al0[0], al0[1], al1[0], al1[1]};
    double sr[4] = {ar0[0], ar0[1], ar1[0], ar1[1]};
    for (; i < n; ++i)
    {
        sl[0] += zr[i] * lr[i] - zi[i] * li[i];
        sr[0] += zr[i] * rr[i] - zi[i] * ri[i];
        const double r = zr[i] * mr[i] - zi[i] * mi[i];
        zi[i] = zr[i] * mi[i] + zi[i] * mr[i];
        zr[i] = r;
    }
    left[0] = static_cast<float>((sl[0] + sl[1]) + (sl[2] + sl[3]));
    right[0] = static_cast<float>((sr[0] + sr[1]) + (sr[2] + sr[3]));
    endContactSample();
}

// After a contact sample: the contacts move on; the free phase starts when all have ended.
void FastEngine::endContactSample() noexcept
{
    int kept = 0;
    for (int c = 0; c < activeContacts_; ++c)
    {
        Contact& ct = contactPool_[size_t(c)];
        if (++ct.k < contactLen_)
        {
            if (kept != c) std::swap(contactPool_[size_t(kept)], ct);
            ++kept;
        }
    }
    activeContacts_ = kept;
    ++sampleNow_;
    if (activeContacts_ == 0)
    {
        CYM_PROF_BEGIN(freeStart);
        startFreePhase();
        CYM_PROF_END(freeStart);
    }
}

// Free ring. The control grid starts at the first free-phase sample, so the output does
// not depend on how the host splits it into blocks.
void FastEngine::renderFree(float* left, float* right, int n) noexcept
{
    int pos = 0;
    while (pos < n)
    {
        const int j = static_cast<int>(freePos_ % K_);
        if (j == 0)
        {
            if (gainRamp_)
                endGainRamp();
            if (decayPending_)
                applyDecay();
            beginControlBlock();
        }
        const int m = std::min(K_ - j, n - pos);
        CYM_PROF_BEGIN(kernel);
        std::fill(accL_.begin(), accL_.begin() + 4 * m, 0.0f);
        std::fill(accR_.begin(), accR_.begin() + 4 * m, 0.0f);
        if (nAct_ > 0)
        {
            if (gainRamp_)
                kernel<kVecPerGroup, true>(m);
            else
                kernel<kVecPerGroup, false>(m);
        }
        for (int k = 0; k < m; ++k)
        {
            const float* a = accL_.data() + 4 * k;
            const float* c = accR_.data() + 4 * k;
            left[pos + k] = (a[0] + a[1]) + (a[2] + a[3]);
            right[pos + k] = (c[0] + c[1]) + (c[2] + c[3]);
        }
        CYM_PROF_END(kernel);
        if (nKinks_ > 0)
        {
            CYM_PROF_BEGIN(kinks);
            renderKinks(left + pos, right + pos, j, m);
            CYM_PROF_END(kinks);
        }
        freePos_ += m;
        sampleNow_ += m;
        pos += m;
    }
}

// m samples of every ringing mode. Lanes are modes; G vectors (4G modes) per group. Per
// mode and sample: out = Re(y * a);  L += out * gainL;  R += out * gainR;  y *= s;  a += da.
// y is the shared oscillator (frequency, undamped decay, wander), a the components' sum.
// With Ramp (a block after new output gains) the gains also move by their step per sample.
template <int G, bool Ramp>
void FastEngine::kernel(int m) noexcept
{
    const int groups = (nAct_ + 4 * G - 1) / (4 * G);
    float* accL = accL_.data();
    float* accR = accR_.data();
    for (int g = 0; g < groups; ++g)
    {
        const size_t o = size_t(g) * 4 * G;
        v4f yr[G], yi[G], sr[G], si[G], ar[G], ai[G], dr[G], di[G], pl[G], pr[G];
        [[maybe_unused]] v4f dpl[G], dpr[G];
        for (int q = 0; q < G; ++q)
        {
            const size_t k = o + size_t(4 * q);
            yr[q] = ld(&yr_[k]);
            yi[q] = ld(&yi_[k]);
            sr[q] = ld(&sr32_[k]);
            si[q] = ld(&si32_[k]);
            ar[q] = ld(&ar_[k]);
            ai[q] = ld(&ai_[k]);
            dr[q] = ld(&dar_[k]);
            di[q] = ld(&dai_[k]);
            pl[q] = ld(&pl32_[k]);
            pr[q] = ld(&pr32_[k]);
            if constexpr (Ramp)
            {
                dpl[q] = ld(&dpl32_[k]);
                dpr[q] = ld(&dpr32_[k]);
            }
        }
        for (int j = 0; j < m; ++j)
        {
            v4f out = yr[0] * ar[0] - yi[0] * ai[0];
            v4f al = out * pl[0];
            v4f aR = out * pr[0];
            for (int q = 1; q < G; ++q)
            {
                out = yr[q] * ar[q] - yi[q] * ai[q];
                al += out * pl[q];
                aR += out * pr[q];
            }
            st(accL + 4 * j, ld(accL + 4 * j) + al);
            st(accR + 4 * j, ld(accR + 4 * j) + aR);
            for (int q = 0; q < G; ++q)
            {
                const v4f t = yr[q] * sr[q] - yi[q] * si[q];
                yi[q] = yr[q] * si[q] + yi[q] * sr[q];
                yr[q] = t;
                ar[q] += dr[q];
                ai[q] += di[q];
                if constexpr (Ramp)
                {
                    pl[q] += dpl[q];
                    pr[q] += dpr[q];
                }
            }
        }
        for (int q = 0; q < G; ++q)
        {
            const size_t k = o + size_t(4 * q);
            st(&yr_[k], yr[q]);
            st(&yi_[k], yi[q]);
            st(&ar_[k], ar[q]);
            st(&ai_[k], ai[q]);
            if constexpr (Ramp)
            {
                st(&pl32_[k], pl[q]);
                st(&pr32_[k], pr[q]);
            }
        }
    }
}

// A component-mode whose ramp reaches 1 inside the current block: oscillator x amplitude at
// the block start, for renderKinks(), which steps it with the shared oscillator's step
// times the component's own decay per sample.
void FastEngine::addKink(const Component& c, int mode, double d0, double te0) noexcept
{
    const size_t k = size_t(mode);
    const int a = actPos_[k];
    if (a < 0 || nKinks_ >= static_cast<int>(kinks_.size()))
        return; // a silent mode holds nothing
    const size_t sa = size_t(a);
    const double mr = c.Br[k] * d0, mi = c.Bi[k] * d0;
    const double yr = yr_[sa], yi = yi_[sa];
    KinkMode& km = kinks_[size_t(nKinks_++)];
    km.yr = yr * mr - yi * mi;
    km.yi = yr * mi + yi * mr;
    km.sa = a;
    km.dps = 1.0 + (static_cast<double>(c.dmul[k]) - 1.0) / static_cast<double>(K_);
    km.pl = pl32_[sa];
    km.pr = pr32_[sa];
    km.dpl = gainRamp_ ? dpl32_[sa] : 0.0;
    km.dpr = gainRamp_ ? dpr32_[sa] : 0.0;
    km.gm1 = c.onsetOn ? c.gm1[k] : 0.0;
    km.pt = c.pt[k];
    km.te0 = te0;
    km.env0 = c.env0;
    km.env1 = c.env1;
    km.g0 = modeGain(k, blkLf0_, blkMf0_);
    km.g1 = modeGain(k, blkLf1_, blkMf1_);
    if (c.rhoOn) // its re-hit damping
    {
        km.g0 *= static_cast<double>(c.rho0);
        km.g1 *= static_cast<double>(c.rho1);
    }
}

// The component-modes whose ramp corner lies in this block, samples j0 .. j0+m of the
// block, with the ramp evaluated per sample (lines 896-901) and the onset envelope
// interpolated.
void FastEngine::renderKinks(float* left, float* right, int j0, int m) noexcept
{
    const double bf = params_.birthFrac;
    const double invK = 1.0 / static_cast<double>(K_);
    for (int q = 0; q < nKinks_; ++q)
    {
        KinkMode& km = kinks_[size_t(q)];
        double yr = km.yr, yi = km.yi;
        const double invPt = 1.0 / km.pt;
        const double sr = static_cast<double>(sr32_[size_t(km.sa)]) * km.dps;
        const double si = static_cast<double>(si32_[size_t(km.sa)]) * km.dps;
        for (int j = 0; j < m; ++j)
        {
            const int jb = j0 + j;
            const double te = km.te0 + static_cast<double>(jb) / sr_;
            double g = ramp(bf, te, invPt);
            if (km.gm1 != 0.0)
                g *= 1.0 + km.gm1 * (km.env0 + (km.env1 - km.env0) * (static_cast<double>(jb) * invK));
            g *= km.g0 + (km.g1 - km.g0) * (static_cast<double>(jb) * invK);
            left[j] += static_cast<float>(yr * (km.pl + km.dpl * static_cast<double>(jb)) * g);
            right[j] += static_cast<float>(yr * (km.pr + km.dpr * static_cast<double>(jb)) * g);
            const double t = yr * sr - yi * si;
            yi = yr * si + yi * sr;
            yr = t;
        }
        km.yr = yr;
        km.yi = yi;
    }
}

// Every kDropEvery blocks: modes whose total amplitude bound is below the skip threshold
// stop being rendered (their components are cleared: what is left is below the threshold, 140
// dB under a full hit), and components that are below it in every mode are released.
void FastEngine::dropQuietModes() noexcept
{
    const double thr2 = segThreshold_ * segThreshold_;
    // Per mode: |oscillator|^2 x (bound of the output gains)^2, zero for silent modes.
    std::fill(dropW_.begin(), dropW_.end(), 0.0f);
    std::fill(dropE_.begin(), dropE_.end(), 0.0f);
    for (int r = 0; r < nAct_; ++r)
    {
        const size_t s = size_t(r);
        dropW_[size_t(actIdx_[s])] =
            static_cast<float>((Yr_[s] * Yr_[s] + Yi_[s] * Yi_[s]) * (gBound_[s] * gBound_[s]));
    }
    // Per component: |B D|^2 summed into each mode's energy; released if below everywhere.
    int nUsed = 0;
    const v4f t2 = splat(static_cast<float>(thr2));
    float* __restrict E = dropE_.data();
    const float* __restrict W = dropW_.data();
    for (auto& c : components_)
    {
        if (!c.used || c.pending || c.fadeOut) // MERGE FADE's spares: the merged component counts for them
            continue;
        ++nUsed;
        const float* __restrict D = c.D.data();
        const float* __restrict Br = c.Br.data();
        const float* __restrict Bi = c.Bi.data();
        v4i alive = {0, 0, 0, 0};
        for (int o = 0; o < nPad_; o += 4)
        {
            const v4f d = ld(D + o), r = ld(Br + o), m = ld(Bi + o);
            v4f ce = (r * r + m * m) * (d * d);
            if (c.envOn) // and what its band envelope can still give it
            {
                const v4f er = ld(c.Er.data() + o), ei = ld(c.Ei.data() + o), mx = ld(c.emax.data() + o);
                ce += (er * er + ei * ei) * (mx * mx);
            }
            st(E + o, ld(E + o) + ce);
            alive |= (ce * ld(W + o) >= t2);
        }
        if (!(alive[0] | alive[1] | alive[2] | alive[3]))
            c.used = false;
    }

    int w = 0;
    for (int r = 0; r < nAct_; ++r)
    {
        const size_t s = size_t(r);
        const size_t k = size_t(actIdx_[s]);
        // |sum B D G| <= sqrt(nUsed * sum |B D|^2) * gBound (Cauchy-Schwarz)
        if (double(nUsed) * double(E[k]) * double(W[k]) < thr2)
        {
            for (auto& c : components_)
                if (c.used && !c.pending)
                {
                    c.Br[k] = c.Bi[k] = 0.0f;
                    if (c.envOn)
                        c.Er[k] = c.Ei[k] = 0.0f;
                }
            actPos_[k] = -1;
            continue;
        }
        if (w != r)
        {
            const size_t d = size_t(w);
            actIdx_[d] = actIdx_[s];
            for (auto* v : {&Yr_, &Yi_, &gBound_})
                (*v)[d] = (*v)[s];
            pl32_[d] = pl32_[s];
            pr32_[d] = pr32_[s];
        }
        actPos_[k] = w;
        ++w;
    }
    const int end = std::min(nPad_, roundUp(nAct_, kGroup));
    for (int k = w; k < end; ++k)
    {
        const size_t s = size_t(k);
        yr_[s] = yi_[s] = sr32_[s] = si32_[s] = 0.0f;
        ar_[s] = ai_[s] = dar_[s] = dai_[s] = pl32_[s] = pr32_[s] = 0.0f;
    }
    nAct_ = w;
}

// Control point at the start of a block. The cymbal-wide LF/MF scales and the wander rate
// are evaluated here. The shared oscillator of each ringing mode gets its step for the
// block (frequency and undamped decay, times the wander phase increment spread over the
// block) and its double-precision anchor for the next block. Then the components are summed
// into each mode's amplitude at both ends of the block, times the LF/MF gain there.
void FastEngine::beginControlBlock() noexcept
{
    CYM_PROF_BEGIN(controlBlock);
    const BakeData& b = *bake_;
    const double invK = 1.0 / static_cast<double>(K_);
    const int64_t blk = freePos_ / K_;
    const double t0 = segTBase_ + static_cast<double>(blk * K_) / sr_;
    const double t1 = segTBase_ + static_cast<double>((blk + 1) * K_) / sr_;

    if (blkGainOn_ || injOn_)
    {
        CYM_PROF_BEGIN(blockCommit);
        commitBlockGains();
        CYM_PROF_END(blockCommit);
    }
    if (cascOn_)
    {
        CYM_PROF_BEGIN(blockRenorm);
        renormOscillators();
        CYM_PROF_END(blockRenorm);
    }
    if (blk % kDropEvery == 0)
    {
        CYM_PROF_BEGIN(blockDrop);
        dropQuietModes();
        CYM_PROF_END(blockDrop);
    }
    CYM_PROF_BEGIN(blockWander);
    if (gainPending_)
        startGainRamp();
    const int na = nAct_;
    const int* idx = actIdx_.data();

    applyPendingWander(t0);

    // LF and MF scales at the block's ends: the accumulators' targets at t0, smoothed.
    const bool scales = lfOn_ || mfOn_ || lfSm_ != 1.0 || mfSm_ != 1.0;
    if (scales)
    {
        smoothScalesTo(t0);
        blkLf0_ = lfSm_;
        blkMf0_ = mfSm_;
        smoothScalesTo(t1, t0);
        blkLf1_ = lfSm_;
        blkMf1_ = mfSm_;
        blkT0_ = t0;
        blkT1_ = t1;
    }

    // Wander rate for this block: wander_rate_hz x the rate scale (the LF boost follows the
    // decaying accumulator); the LFO time moves on at the previous rate up to t0.
    bool newRate = false;
    double gW = 0.0, rate = 1.0;
    if (wanderOn_)
    {
        rate = params_.wanderRateHz * wanderRate(t0);
        tauRef_ += tauRate_ * (t0 - tauRefTime_);
        tauRefTime_ = t0;
        tauRate_ = rate;
        newRate = rate != blkRate_;
        blkRate_ = rate;
        gW = wanderScale_ / rate;
    }
    CYM_PROF_END(blockWander);

    // Shared oscillator. The wander phase first, for every mode that steps (ringing or not).
    CYM_PROF_BEGIN(blockOscillators);
    if (wanderOn_)
        stepWander(b.twoPi * rate * static_cast<double>(K_) / sr_, gW, newRate);
    {
        double* __restrict Yr = Yr_.data();
        double* __restrict Yi = Yi_.data();
        const double* __restrict dW = dW_.data();
        float* __restrict yr = yr_.data();
        float* __restrict yi = yi_.data();
        float* __restrict s32r = sr32_.data();
        float* __restrict s32i = si32_.data();
        for (int a = 0; a < na; ++a)
        {
            const size_t k = size_t(idx[a]);
            const double d = wanderOn_ ? dW[k] : 0.0;
            double c1, s1, cK, sK;
            if (wanderSmall_[k])
            {
                // exp(i d / K) for the per-sample step (|d/K| < 0.002), exp(i d) for the anchor.
                const double x = d * invK, x2 = x * x;
                c1 = 1.0 - 0.5 * x2;
                s1 = x - x * x2 * (1.0 / 6.0);
                const double d2 = d * d;
                cK = 1.0 - d2 * (0.5 - d2 * (1.0 / 24.0 - d2 * (1.0 / 720.0)));
                sK = d * (1.0 - d2 * (1.0 / 6.0 - d2 * (1.0 / 120.0 - d2 * (1.0 / 5040.0))));
            }
            else
            {
                c1 = std::cos(d * invK);
                s1 = std::sin(d * invK);
                cK = std::cos(d);
                sK = std::sin(d);
            }
            s32r[a] = static_cast<float>(oscR_[k] * c1 - oscI_[k] * s1);
            s32i[a] = static_cast<float>(oscR_[k] * s1 + oscI_[k] * c1);
            const double y0r = Yr[a], y0i = Yi[a];
            yr[a] = static_cast<float>(y0r);
            yi[a] = static_cast<float>(y0i);
            const double pr = y0r * PKr_[k] - y0i * PKi_[k];
            const double pi = y0r * PKi_[k] + y0i * PKr_[k];
            Yr[a] = pr * cK - pi * sK;
            Yi[a] = pr * sK + pi * cK;
        }
    }
    CYM_PROF_END(blockOscillators);

    // Components: each mode's amplitude at both ends of the block.
    CYM_PROF_BEGIN(blockSum);
    sumComponents(t0, t1);
    CYM_PROF_END(blockSum);
    if (cascOn_ || dampOn_)
    {
        CYM_PROF_BEGIN(blockBands);
        bandBlock();
        CYM_PROF_END(blockBands);
    }
    CYM_PROF_BEGIN(blockGains);

    // Cymbal-wide LF/MF gains at the block's ends (lines 914-919), then the per-sample increment.
    for (int a = 0; a < na; ++a)
    {
        const size_t s = size_t(a);
        const size_t k = size_t(idx[a]);
        const double g0 = scales ? modeGain(k, blkLf0_, blkMf0_) : 1.0;
        const double g1 = scales ? modeGain(k, blkLf1_, blkMf1_) : 1.0;
        const double r0 = A0r_[k] * g0, i0 = A0i_[k] * g0;
        ar_[s] = static_cast<float>(r0);
        ai_[s] = static_cast<float>(i0);
        dar_[s] = static_cast<float>((A1r_[k] * g1 - r0) * invK);
        dai_[s] = static_cast<float>((A1i_[k] * g1 - i0) * invK);
    }
    CYM_PROF_END(blockGains);
    CYM_PROF_END(controlBlock);
}

// Accumulator value at t: decayed with tau since its last strike; 0 before the first.
double FastEngine::Accumulator::at(double t, double tau) const noexcept
{
    return started ? s0 * std::exp(-std::max(t - t0, 0.0) / tau) : 0.0;
}

// The part its scale follows: everything but the latest strike's own contribution, which
// Python adds after taking that strike's scale (lines 656-665).
double FastEngine::Accumulator::forScale(double t, double tau) const noexcept
{
    return started ? (s0 - latest) * std::exp(-std::max(t - t0, 0.0) / tau) : 0.0;
}

// A strike adds `amount` at t (render() lines 665 and 687).
void FastEngine::Accumulator::add(double t, double tau, double amount) noexcept
{
    s0 = at(t, tau) + amount;
    latest = amount;
    t0 = t;
    started = true;
}

// One control block of wander for modes 0..n-1, every one stepping: stepWander's arithmetic,
// in a loop with nothing to test. Kept scalar on clang (the plugin's compiler, both slices): with
// FMA (arm64) its vector loop fuses the other product of cr qr - ci qi than the scalar code the
// ringing modes took before decision 32, which moves a wander phase by a rounding step and a lone
// strike's samples with it (docs/PORT_MAP.md, live-engine decision 32, "Cost").
static void stepWanderAll(int n, double gW, const double* __restrict wC, const double* __restrict qr,
                          const double* __restrict qi, double* __restrict cr, double* __restrict ci,
                          double* __restrict phiW0, double* __restrict phiW, double* __restrict dW) noexcept
{
#if defined(__clang__)
#pragma clang loop vectorize(disable)
#endif
    for (int k = 0; k < n; ++k)
    {
        const double cn = cr[k] * qr[k] - ci[k] * qi[k];
        const double sn = cr[k] * qi[k] + ci[k] * qr[k];
        const double d = wC[k] * gW * (cn - cr[k]);
        cr[k] = cn;
        ci[k] = sn;
        phiW0[k] = phiW[k];
        phiW[k] += d;
        dW[k] = d;
    }
}

// One control block of wander for every mode wanderSteps() names (ringing, and from the first
// strike on every mode with wander, docs/PORT_MAP.md, live-engine decision 32), all through the
// same arithmetic: the LFO phasor moves to the next control point, and the wander phase changes
// by wC (depth / rate) x the change of cos(LFO phase) (line 867, integrated); dW_ holds that
// change for the ringing modes' oscillators.
void FastEngine::stepWander(double qScale, double gW, bool newRate) noexcept
{
    double* __restrict cr = cr_.data();
    double* __restrict ci = ci_.data();
    double* __restrict qr = qr_.data();
    double* __restrict qi = qi_.data();
    double* __restrict phiW0 = phiW0_.data();
    double* __restrict phiW = phiW_.data();
    double* __restrict dW = dW_.data();
    const double* __restrict wC = wC_.data();
    const double* __restrict lfoUnit = lfoUnit_.data();
    // From the first strike on, when every mode has wander, every mode steps: the same
    // arithmetic in loops without tests. A new rate whose largest LFO step stays in the
    // series' range (rounding keeps the order, so then every mode's does) takes the series.
    if (wanderAll_ && wanderEvery_)
    {
        if (newRate)
        {
            if (lfoUnitMax_ * std::fabs(qScale) <= kLfoSeriesMax)
                for (int i = 0; i < n_; ++i)
                    cosSinSeries(lfoUnit[i] * qScale, qr[i], qi[i]);
            else
                for (int i = 0; i < n_; ++i)
                    cosSin(lfoUnit[i] * qScale, qr[i], qi[i]);
        }
        stepWanderAll(n_, gW, wC, qr, qi, cr, ci, phiW0, phiW, dW);
        return;
    }
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        if (! wanderSteps(k))
            continue;
        if (newRate)
            cosSin(lfoUnit[k] * qScale, qr[k], qi[k]);
        const double cn = cr[k] * qr[k] - ci[k] * qi[k];
        const double sn = cr[k] * qi[k] + ci[k] * qr[k];
        const double d = wC[k] * gW * (cn - cr[k]);
        cr[k] = cn;
        ci[k] = sn;
        phiW0[k] = phiW[k];
        phiW[k] += d;
        dW[k] = d;
    }
}

// Per mode, for the segment's depth scale: |d W / dt| <= 2 pi |drift x depth| x depth scale, so
// this bounds its wander phase step per block; under kSmallAngle its oscillator step takes the
// series (decision 32: decided per mode; it was one decision for the whole cymbal, by its
// largest drift, and the refits' depths sent every mode to std::cos and std::sin).
void FastEngine::updateWanderSmall() noexcept
{
    const BakeData& b = *bake_;
    const double scale = std::fabs(wanderScale_) * static_cast<double>(K_) / sr_;
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        const double driftDepth = wC_[k] != 0.0 ? std::fabs(b.driftHz[k] * params_.wanderDepth) : 0.0;
        wanderSmall_[k] = b.twoPi * driftDepth * scale < kSmallAngle;
    }
}

// Wander rate scale at t: the latest strike's (edge_wander_rate), or the LF accumulator's
// boost if that is larger (line 670), following the accumulator as it decays.
double FastEngine::wanderRate(double t) const noexcept
{
    const EngineParams& p = params_;
    double r = edgeRateScale_;
    if (lfOn_ && p.lfWanderRateBoost > 0.0)
        r = std::max(r, 1.0 + lfAcc_.at(t, p.lfTau) * p.lfWanderRateBoost);
    return r;
}

// The smoothed LF and MF scales move to time t towards the accumulators' targets at
// tTarget (lines 656-659 and 678-681: boost up to max_scale above 1, else suppress down to
// min_scale).
void FastEngine::smoothScalesTo(double t, double tTarget) noexcept
{
    const EngineParams& p = params_;
    if (!(t > smTime_))
        return;
    const double a = std::exp(-(t - smTime_) / kScaleSmoothS);
    // An accumulator that is off (depth 0) has the target 1.
    double lfTarget = 1.0, mfTarget = 1.0;
    if (lfOn_)
    {
        const double S = lfAcc_.forScale(tTarget, p.lfTau);
        lfTarget = p.lfMax > 1.0 ? std::min(1.0 + S * p.lfDepth, p.lfMax) : std::max(1.0 - S * p.lfDepth, p.lfMin);
    }
    if (mfOn_)
    {
        const double S = mfAcc_.forScale(tTarget, p.mfTau);
        mfTarget = p.mfMax > 1.0 ? std::min(1.0 + S * p.mfDepth, p.mfMax) : std::max(1.0 - S * p.mfDepth, p.mfMin);
    }
    lfSm_ = lfTarget + (lfSm_ - lfTarget) * a;
    mfSm_ = mfTarget + (mfSm_ - mfTarget) * a;
    smTime_ = t;
}

// At a strike at time t, before anything of the strike is added: the LF/MF scales there,
// each mode's wander phase there (as stepped up to now, ringing or not: inside the current
// control block, the linear interpolation the oscillator makes; during a contact phase and
// before the first strike, the closed form since the latest strike), and from them the contact
// phase's output factor.
void FastEngine::cymbalWideAtStrike(double t) noexcept
{
    const BakeData& b = *bake_;
    const size_t n = size_t(n_);
    const bool inBlock = freeStarted_ && blkT1_ > blkT0_ && t >= blkT0_ && t <= blkT1_;
    if (lfOn_ || mfOn_)
    {
        if (inBlock && smTime_ >= t)
        {
            const double f = (t - blkT0_) / (blkT1_ - blkT0_);
            lfSm_ = blkLf0_ + (blkLf1_ - blkLf0_) * f;
            mfSm_ = blkMf0_ + (blkMf1_ - blkMf0_) * f;
            smTime_ = t;
        }
        else
            smoothScalesTo(t);
    }
    if (wanderOn_)
    {
        const double tau = tauRef_ + tauRate_ * (t - tauRefTime_);
        const double g = wanderScale_ / tauRate_;
        const int j = static_cast<int>(freePos_ % K_);
        const double frac = j == 0 ? 1.0 : static_cast<double>(j) / static_cast<double>(K_);
        for (size_t k = 0; k < n; ++k)
            vmArg_[k] = b.twoPi * lfoUnit_[k] * tau + b.lfoPhase[k];
        vecmath::sinCosArray(vmArg_.data(), vmSin_.data(), vmCos_.data(), n_);
        for (size_t k = 0; k < n; ++k)
        {
            if (wC_[k] == 0.0)
                continue;
            const double c = vmCos_[k];
            if (freeStarted_ && wanderSteps(k))
                W_[k] = phiW0_[k] + (phiW_[k] - phiW0_[k]) * frac;
            else
                W_[k] += wC_[k] * g * (c - cW_[k]);
            cW_[k] = c;
        }
        tauRef_ = tau;
        tauRefTime_ = t;
    }
    applyPendingWander(t);
    if (contactRot_)
    {
        vecmath::sinCosArray(W_.data(), vmSin_.data(), vmCos_.data(), n_);
        for (size_t k = 0; k < n; ++k)
        {
            const double gain = modeGain(k, lfSm_, mfSm_);
            const double ur = W_[k] != 0.0 ? gain * vmCos_[k] : gain;
            const double ui = W_[k] != 0.0 ? gain * vmSin_[k] : 0.0;
            cuLr_[k] = ur * gainL_[k];
            cuLi_[k] = ui * gainL_[k];
            cuRr_[k] = ur * gainR_[k];
            cuRi_[k] = ui * gainR_[k];
        }
    }
}

// Every mode's amplitude at t0 and t1 (A0, A1, mode order): the components summed four
// modes per vector over every mode (silent modes hold zero). Settled components only
// decay; the others also carry their onset gains and, from the edge, their onset ramp.
void FastEngine::sumComponents(double t0, double t1) noexcept
{
    // SHARED BLOOM: the merge asked for at a strike, at the first control point it is due.
    if (bloomPendingT_ >= 0.0 && t0 >= bloomPendingT_)
    {
        bloomPendingT_ = -1.0;
        CYM_PROF_BEGIN(bloomMerge);
        bloomMergeNow(t0);
        CYM_PROF_END(bloomMerge);
    }
    int nS = 0, nO = 0, nR = 0, nE = 0, nJ = 0;
    bool rho = false;
    for (auto& c : components_)
    {
        if (!c.used || c.pending)
            continue;
        // Re-hit damping: the ramp's gain at the block's ends. A finished ramp goes into the
        // amplitudes (its gain there is its end value, so nothing changes).
        if (c.rhoOn)
        {
            if (c.rhoT0 >= 0.0 && t0 >= c.rhoT0 + c.rhoT)
            {
                const v4f g = splat(static_cast<float>(c.rhoB));
                for (int o = 0; o < nPad_; o += 4)
                {
                    st(c.Br.data() + o, ld(c.Br.data() + o) * g);
                    st(c.Bi.data() + o, ld(c.Bi.data() + o) * g);
                    if (c.envOn)
                    {
                        st(c.Er.data() + o, ld(c.Er.data() + o) * g);
                        st(c.Ei.data() + o, ld(c.Ei.data() + o) * g);
                    }
                }
                c.rhoOn = false;
                c.rho0 = c.rho1 = 1.0f;
            }
            else
            {
                c.rho0 = static_cast<float>(rhoAt(c, t0));
                c.rho1 = static_cast<float>(rhoAt(c, t1));
                rho = true;
            }
        }
        // After its onset window an envelope strike rings with its own decaying amplitude
        // (line 881: past onset, normal T60). A hi-hat strike ends with its envelope (its end
        // fade has reached 0), or once the pedal has choked it below -120 dB.
        if (c.envOn && t0 - c.tStrike >= c.envWindow)
        {
            if (hihat_)
            {
                c.used = false;
                continue;
            }
            // SHARED BLOOM (rule 8): a joined strike rings on from what it plays here.
            if (c.bloomJoined)
                bloomLeave(c, t0);
            else // every other envelope strike too: its ring continues from what it plays here
                envelopeHandOver(c, t0);
            c.envOn = false;
        }
        if (!c.settled)
        {
            const double te0 = t0 - c.tStrike, te1 = t1 - c.tStrike;
            c.env0 = c.onsetOn ? std::exp(-std::max(te0, 0.0) / c.onsetTau) : 0.0;
            c.env1 = c.onsetOn ? std::exp(-std::max(te1, 0.0) / c.onsetTau) : 0.0;
            if ((!c.onsetOn || c.env0 * c.gm1Max < kSettled) && (!c.rampOn || te0 >= c.ptMax) && !c.envOn)
                c.settled = true;
        }
        if (c.envOn && c.bloomJoined && ! c.frameRestart)
            joinList_[size_t(nJ++)] = &c;
        else if (c.envOn)
            envList_[size_t(nE++)] = &c;
        else if (c.settled)
            settledList_[size_t(nS++)] = &c;
        else if (c.rampOn)
            rampList_[size_t(nR++)] = &c;
        else
            onsetList_[size_t(nO++)] = &c;
    }
    // Envelope strikes: the in-frame decay restarts on a frame boundary; the band
    // envelope at both ends of the block, per mode.
    double openNow = -1.0;  // hi-hat: the pedal's openness at t0, once a strike needs it
    bool rateDone = false;  //   and the band rates there
    for (int q = 0; q < nE; ++q)
    {
        Component& c = *envList_[size_t(q)];
        if (c.frameRestart && c.frameBlocksLeft <= 0)
        {
            std::fill(c.fd.begin(), c.fd.end(), 1.0f);
            c.frameBlocksLeft = frameBlocks_;
        }
        if (hihat_)
        {
            // What the pedal does to it over this block (HiHat.level_step), then each band's
            // envelope times its gain. A TIP or EDGE strike fades out over the end fade before
            // kHiHatMaxRingS.
            double blend = 0.0;
            const PedalStep step = hiHatPedalStep(c, t0, t1, openNow, rateDone, blend);
            const double dt = t1 - t0;
            double fade0 = 1.0, fade1 = 1.0;
            if (c.hhOpens)
            {
                const double fadeS = bake_->hihat.endFadeS;
                fade0 = clamp01((kHiHatMaxRingS - (t0 - c.tStrike)) / fadeS);
                fade1 = clamp01((kHiHatMaxRingS - (t1 - c.tStrike)) / fadeS);
            }
            double level = 0.0, gain = 0.0;
            for (int band = 0; band < kExcitationBands; ++band)
            {
                const size_t bs = size_t(band);
                if (bandEnd_[bs] <= bandStart_[bs])
                    continue;
                double te0 = t0 - c.tStrike, te1 = t1 - c.tStrike;
                if (c.hhSplash) // its envelope from its FOOT's time
                {
                    te0 += c.hhEnvT0;
                    te1 += c.hhEnvT0;
                }
                if (c.envShift)
                {
                    te0 = (te0 - static_cast<double>(c.envDelay[bs])) * static_cast<double>(c.envSpeed[bs]);
                    te1 = (te1 - static_cast<double>(c.envDelay[bs])) * static_cast<double>(c.envSpeed[bs]);
                }
                if (c.envRing)
                {
                    te0 = ringTime(c, band, te0);
                    te1 = ringTime(c, band, te1);
                }
                double v0 = hiHatEnvelopeAt(c, band, te0), v1 = hiHatEnvelopeAt(c, band, te1);
                // The gain at the block's end. Not opened up: the choke's extra decay on the
                // envelope. Opened up, the band's level is a state of its own: it takes the log
                // step `slope` (v1 g1 = v0 g0 exp(slope)) from the envelope's own, s, clamped to
                // +-kHiHatStepMax dt (s_c), so the envelope's dropouts cannot move it; where
                // either end of the step is at the floor (under kHiHatFloor of the strike's
                // peak, or 0), s_c = -rate(o_s) dt, as past the end of its captured envelope.
                // Opening, s_c blended to the pedal's rate at its openness now, never above s_c
                // where it rises (a captured bloom) nor 0 where it falls; closing, s_c blended to
                // the rate at its highest opening by w_ref, less the choke's extra decay;
                // otherwise s_c. The band never above its peak.
                const double g0 = c.hhGain[bs];
                double g1 = g0;
                if (c.hhOpened)
                {
                    const double m = kHiHatStepMax * dt;
                    const bool ends = v0 > 0.0 && v1 > 0.0;
                    const double s = ends ? std::log(v1 / v0) : 0.0;
                    const double sc = v0 < kHiHatFloor || v1 < kHiHatFloor ? -c.hhRate0[bs] * dt : std::min(std::max(s, -m), m);
                    double slope = sc;
                    if (step == PedalStep::opening)
                        slope = std::min((1.0 - blend) * sc - blend * std::max(hhRateNowRaw_[bs], c.hhRingFloor * hhRateMedianNow_) * dt,
                                         std::max(sc, 0.0));
                    else if (step == PedalStep::closing)
                        slope = (1.0 - blend) * sc - blend * c.hhRateRef[bs] * dt - c.hhExtra[bs] * dt;
                    if (ends)
                        g1 = g0 * std::exp(slope - s);
                    else if (v1 > 0.0)
                        g1 = v0 * g0 * std::exp(slope) / v1;
                }
                else if (step == PedalStep::closing)
                    g1 = c.hhExtra[bs] > 0.0 ? g0 * std::exp(-c.hhExtra[bs] * dt) : g0;
                if (c.hhOpens && v1 * g1 > c.hhPeak[bs])
                    g1 = c.hhPeak[bs] / v1;
                c.hhGain1[bs] = g1;
                c.hhLogRate[bs] = g1 != g0 && dt > 0.0 && g0 > 0.0 && g1 > 0.0 ? std::log(g1 / g0) / dt : 0.0;
                v0 *= g0 * fade0;
                v1 *= g1 * fade1;
                gain = std::max(gain, g1);
                level = std::max(level, v1);
                std::fill(c.em0.begin() + bandStart_[bs], c.em0.begin() + bandEnd_[bs], static_cast<float>(v0));
                std::fill(c.em1.begin() + bandStart_[bs], c.em1.begin() + bandEnd_[bs], static_cast<float>(v1));
            }
            c.hhLevel = level * c.hhScale;
            // It ends at the next control point once every band is 120 dB under the strike's peak
            // (FOOT: once the choke has taken 120 dB off every band).
            if (c.hhOpens ? level < 1e-6 : (c.hhChoke && gain < 1e-6))
                c.envWindow = std::min(c.envWindow, t1 - c.tStrike);
            continue;
        }
        if (c.bloomJoined) // SHARED BLOOM
        {
            bloomBlock(c, t0, t1);
            continue;
        }
        envelopeModes(c, t0, c.em0.data());
        envelopeModes(c, t1, c.em1.data());
        if (c.tailOn && c.tcOwn.bound) // the edge tail: the level bound comes down as its gains move on
            tailBound(c);
    }
    for (int q = 0; q < nJ; ++q)
        bloomBlock(*joinList_[size_t(q)], t0, t1);
    nJoin_ = nJ;
    rhoAny_ = rho;
    nKinks_ = 0;
    if (fadeAt_ >= 0)
    {
        // MERGE FADE (a test): over fadeBlocks_ blocks from the first after the merge, the pair as it was (the
        // spares) fades out and the merged component in, linearly, the kernel's own interpolation within each block.
        if (fadeAt_ == 0)
        {
            fadeStartSample_ = sampleNow_;
            ++fadesStarted_;
        }
        const double n = static_cast<double>(fadeBlocks_);
        fadeIn0_ = static_cast<float>(static_cast<double>(fadeAt_) / n);
        fadeIn1_ = static_cast<float>(static_cast<double>(fadeAt_ + 1) / n);
        fadeOut0_ = 1.0f - fadeIn0_;
        fadeOut1_ = 1.0f - fadeIn1_;
        if (rhoAny_)
            sumBlock<true, true>(t0, t1, nS, nO, nR, nE);
        else
            sumBlock<false, true>(t0, t1, nS, nO, nR, nE);
        if (++fadeAt_ >= fadeBlocks_)
        {
            for (auto& c : components_)
            {
                if (c.fadeOut)
                    c.used = false;
                c.fadeOut = c.fadeIn = false;
            }
            fadeAt_ = -1;
        }
    }
    else if (rhoAny_)
        sumBlock<true, false>(t0, t1, nS, nO, nR, nE);
    else
        sumBlock<false, false>(t0, t1, nS, nO, nR, nE);
    for (int q = 0; q < nE; ++q)
        --envList_[size_t(q)]->frameBlocksLeft;

}

// A component's re-hit damping gain at time t: smoothstep from rhoA to rhoB over rhoT from
// rhoT0 (rhoA before the ramp starts).
double FastEngine::rhoAt(const Component& c, double t) const noexcept
{
    if (c.rhoT0 < 0.0)
        return c.rhoA;
    const double x = std::min(std::max((t - c.rhoT0) / c.rhoT, 0.0), 1.0);
    return c.rhoA + (c.rhoB - c.rhoA) * (x * x * (3.0 - 2.0 * x));
}

// The components summed into each mode's amplitude at both ends of the block (A0, A1, mode
// order), four modes per vector over every mode (silent modes hold zero). Rho: some
// component has a re-hit damping ramp; each component's contribution is then scaled by its
// gain at the block's ends (1 without a ramp).
// MERGE FADE (a test): an unfinished fade ends at once, as a merge does without it: the spares go and the merged
// component plays alone.
void FastEngine::cancelFade() noexcept
{
    for (auto& c : components_)
    {
        if (c.fadeOut)
            c.used = false;
        c.fadeOut = c.fadeIn = false;
    }
    fadeAt_ = -1;
    ++fadesCancelled_;
}

// Fade (MERGE FADE's blocks): a spare's contribution (fadeOut) is weighted by fadeOut0_ and fadeOut1_ at the block's
// ends, the merged component's (fadeIn) by fadeIn0_ and fadeIn1_; a spare's ramp corner is not rendered per sample.
template <bool Rho, bool Fade>
void FastEngine::sumBlock(double t0, double t1, int nS, int nO, int nR, int nE) noexcept
{
    float* __restrict a0rP = A0r_.data();
    float* __restrict a0iP = A0i_.data();
    float* __restrict a1rP = A1r_.data();
    float* __restrict a1iP = A1i_.data();
    const v4f one = splat(1.0f);
    const int np = nPad_;
    for (int o = 0; o < np; o += 8)
    {
        v4f a0r[2] = {}, a0i[2] = {}, a1r[2] = {}, a1i[2] = {};
        for (int q = 0; q < nS; ++q)
        {
            Component& c = *settledList_[size_t(q)];
            [[maybe_unused]] const v4f q0 = splat(c.rho0), q1 = splat(c.rho1);
            [[maybe_unused]] v4f w0 = one, w1 = one;
            if constexpr (Fade)
            {
                if (c.fadeOut)
                {
                    w0 = splat(fadeOut0_);
                    w1 = splat(fadeOut1_);
                }
                else if (c.fadeIn)
                {
                    w0 = splat(fadeIn0_);
                    w1 = splat(fadeIn1_);
                }
            }
            float* D = c.D.data() + o;
            const float* dm = c.dmul.data() + o;
            const float* br = c.Br.data() + o;
            const float* bi = c.Bi.data() + o;
            for (int h = 0; h < 2; ++h)
            {
                const v4f d0 = ld(D + 4 * h), d1 = d0 * ld(dm + 4 * h);
                st(D + 4 * h, d1);
                v4f x0 = d0, x1 = d1;
                if constexpr (Rho)
                {
                    x0 *= q0;
                    x1 *= q1;
                }
                if constexpr (Fade)
                {
                    x0 *= w0;
                    x1 *= w1;
                }
                const v4f r = ld(br + 4 * h), m = ld(bi + 4 * h);
                a0r[h] += r * x0;
                a0i[h] += m * x0;
                a1r[h] += r * x1;
                a1i[h] += m * x1;
            }
        }
        for (int q = 0; q < nO; ++q)
        {
            Component& c = *onsetList_[size_t(q)];
            [[maybe_unused]] const v4f q0 = splat(c.rho0), q1 = splat(c.rho1);
            [[maybe_unused]] v4f w0 = one, w1 = one;
            if constexpr (Fade)
            {
                if (c.fadeOut)
                {
                    w0 = splat(fadeOut0_);
                    w1 = splat(fadeOut1_);
                }
                else if (c.fadeIn)
                {
                    w0 = splat(fadeIn0_);
                    w1 = splat(fadeIn1_);
                }
            }
            const v4f e0 = splat(static_cast<float>(c.env0)), e1 = splat(static_cast<float>(c.env1));
            float* D = c.D.data() + o;
            const float* dm = c.dmul.data() + o;
            const float* br = c.Br.data() + o;
            const float* bi = c.Bi.data() + o;
            const float* gm = c.gm1.data() + o;
            for (int h = 0; h < 2; ++h)
            {
                const v4f d0 = ld(D + 4 * h), d1 = d0 * ld(dm + 4 * h);
                st(D + 4 * h, d1);
                const v4f g = ld(gm + 4 * h);
                v4f x0 = d0 * (one + g * e0), x1 = d1 * (one + g * e1);
                if constexpr (Rho)
                {
                    x0 *= q0;
                    x1 *= q1;
                }
                if constexpr (Fade)
                {
                    x0 *= w0;
                    x1 *= w1;
                }
                const v4f r = ld(br + 4 * h), m = ld(bi + 4 * h);
                a0r[h] += r * x0;
                a0i[h] += m * x0;
                a1r[h] += r * x1;
                a1i[h] += m * x1;
            }
        }
        for (int q = 0; q < nR; ++q)
        {
            Component& c = *rampList_[size_t(q)];
            [[maybe_unused]] const v4f q0 = splat(c.rho0), q1 = splat(c.rho1);
            [[maybe_unused]] v4f w0 = one, w1 = one;
            if constexpr (Fade)
            {
                if (c.fadeOut)
                {
                    w0 = splat(fadeOut0_);
                    w1 = splat(fadeOut1_);
                }
                else if (c.fadeIn)
                {
                    w0 = splat(fadeIn0_);
                    w1 = splat(fadeIn1_);
                }
            }
            // env0/env1 are 0 without onset gains, so the gain factor is then 1.
            const v4f e0 = splat(static_cast<float>(c.env0)), e1 = splat(static_cast<float>(c.env1));
            const v4f te0 = splat(static_cast<float>(t0 - c.tStrike));
            const v4f te1 = splat(static_cast<float>(t1 - c.tStrike));
            float* D = c.D.data() + o;
            const float* dm = c.dmul.data() + o;
            const float* br = c.Br.data() + o;
            const float* bi = c.Bi.data() + o;
            const float* gm = c.gm1.data() + o;
            const float* rc = c.rc0.data() + o;
            const float* rs = c.rsl.data() + o;
            for (int h = 0; h < 2; ++h)
            {
                const v4f d0 = ld(D + 4 * h), d1 = d0 * ld(dm + 4 * h);
                st(D + 4 * h, d1);
                const v4f g = ld(gm + 4 * h);
                const v4f c0 = ld(rc + 4 * h), sl = ld(rs + 4 * h);
                const v4f l0 = c0 + sl * te0, l1 = c0 + sl * te1;
                // The ramp reaches 1 inside this block (te0 < pt < te1): those
                // component-modes are rendered per sample in renderKinks().
                const v4i kink = (l0 < one) & (l1 > one);
                const v4f r0 = vclamp01(l0), r1 = vclamp01(l1);
                v4f x0 = d0 * (one + g * e0) * r0, x1 = d1 * (one + g * e1) * r1;
                if constexpr (Rho)
                {
                    x0 *= q0;
                    x1 *= q1;
                }
                if constexpr (Fade)
                {
                    x0 *= w0;
                    x1 *= w1;
                }
                if ((kink[0] | kink[1] | kink[2] | kink[3]) && ! (Fade && c.fadeOut))
                {
                    for (int l = 0; l < 4; ++l)
                        if (kink[l])
                            addKink(c, o + 4 * h + l, d0[l], t0 - c.tStrike);
                    x0 = (v4f) ((v4i) x0 & ~kink);
                    x1 = (v4f) ((v4i) x1 & ~kink);
                }
                const v4f r = ld(br + 4 * h), m = ld(bi + 4 * h);
                a0r[h] += r * x0;
                a0i[h] += m * x0;
                a1r[h] += r * x1;
                a1i[h] += m * x1;
            }
        }
        for (int q = 0; q < nE; ++q)
        {
            // |coupling| x band envelope x in-frame decay (x onset gains): lines 886-894.
            // D keeps stepping for the ring after the window.
            Component& c = *envList_[size_t(q)];
            [[maybe_unused]] const v4f q0 = splat(c.rho0), q1 = splat(c.rho1);
            [[maybe_unused]] v4f w0 = one, w1 = one;
            if constexpr (Fade)
            {
                if (c.fadeOut)
                {
                    w0 = splat(fadeOut0_);
                    w1 = splat(fadeOut1_);
                }
                else if (c.fadeIn)
                {
                    w0 = splat(fadeIn0_);
                    w1 = splat(fadeIn1_);
                }
            }
            const v4f e0 = splat(static_cast<float>(c.env0)), e1 = splat(static_cast<float>(c.env1));
            float* D = c.D.data() + o;
            float* F = c.fd.data() + o;
            const float* dm = c.dmul.data() + o;
            const float* er = c.Er.data() + o;
            const float* ei = c.Ei.data() + o;
            const float* gm = c.gm1.data() + o;
            const float* m0 = c.em0.data() + o;
            const float* m1 = c.em1.data() + o;
            // Without the frame restart the in-frame decay is off: F stays 1.
            const v4f fstep = splat(c.frameRestart ? 1.0f : 0.0f);
            for (int h = 0; h < 2; ++h)
            {
                const v4f step = ld(dm + 4 * h);
                st(D + 4 * h, ld(D + 4 * h) * step);
                const v4f f0 = ld(F + 4 * h), f1 = f0 * (fstep * step + (one - fstep));
                st(F + 4 * h, f1);
                const v4f g = ld(gm + 4 * h);
                v4f x0 = ld(m0 + 4 * h) * f0 * (one + g * e0);
                v4f x1 = ld(m1 + 4 * h) * f1 * (one + g * e1);
                if constexpr (Rho)
                {
                    x0 *= q0;
                    x1 *= q1;
                }
                if constexpr (Fade)
                {
                    x0 *= w0;
                    x1 *= w1;
                }
                const v4f r = ld(er + 4 * h), m = ld(ei + 4 * h);
                a0r[h] += r * x0;
                a0i[h] += m * x0;
                a1r[h] += r * x1;
                a1i[h] += m * x1;
            }
        }
        for (int q = 0; q < nJoin_; ++q)
        {
            // SHARED BLOOM, a joined strike without an in-frame decay: |coupling| x its level in
            // the bloom (x onset gains).
            Component& c = *joinList_[size_t(q)];
            [[maybe_unused]] const v4f q0 = splat(c.rho0), q1 = splat(c.rho1);
            const v4f e0 = splat(static_cast<float>(c.env0)), e1 = splat(static_cast<float>(c.env1));
            const float* er = c.Er.data() + o;
            const float* ei = c.Ei.data() + o;
            const float* gm = c.gm1.data() + o;
            const float* m0 = c.em0.data() + o;
            const float* m1 = c.em1.data() + o;
            for (int h = 0; h < 2; ++h)
            {
                const v4f g = ld(gm + 4 * h);
                v4f x0 = ld(m0 + 4 * h) * (one + g * e0);
                v4f x1 = ld(m1 + 4 * h) * (one + g * e1);
                if constexpr (Rho)
                {
                    x0 *= q0;
                    x1 *= q1;
                }
                const v4f r = ld(er + 4 * h), m = ld(ei + 4 * h);
                a0r[h] += r * x0;
                a0i[h] += m * x0;
                a1r[h] += r * x1;
                a1i[h] += m * x1;
            }
        }
        for (int h = 0; h < 2; ++h)
        {
            st(a0rP + o + 4 * h, a0r[h]);
            st(a0iP + o + 4 * h, a0i[h]);
            st(a1rP + o + 4 * h, a1r[h]);
            st(a1iP + o + 4 * h, a1i[h]);
        }
    }
}

// At a strike during the free phase: every component's amplitude is brought to this
// sample (its own decay and the shared oscillator's rotation and decay since the segment's
// reference time), and the whole state is their sum. That is where the contact phase
// starts. Modes that are not ringing hold zero in every component.
void FastEngine::rebaseComponents() noexcept
{
    const int j = static_cast<int>(freePos_ % K_);
    // D holds each component's decay at the next control point. Inside a block that is the
    // block's end, and the value here lies between it and the block's start (D / dmul), as
    // the rendering interpolates it.
    const float frac = static_cast<float>(j) / static_cast<float>(K_);
    bloomRebJ_ = j;
    bloomRebFrac_ = frac;
    const double d = static_cast<double>(freePos_) / sr_;
    // The shared oscillator's rotation and decay since the reference time (no wander).
    std::fill(rotR_.begin(), rotR_.end(), 0.0f);
    std::fill(rotI_.begin(), rotI_.end(), 0.0f);
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(actIdx_[size_t(a)]);
        vmArg_[size_t(a)] = negLambda_[s] * oscWash_ * d;
        vmArg2_[size_t(a)] = omega_[s] * d;
    }
    vecmath::expArray(vmArg_.data(), vmExp_.data(), nAct_);
    vecmath::sinCosArray(vmArg2_.data(), vmSin_.data(), vmCos_.data(), nAct_);
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(actIdx_[size_t(a)]);
        const double e = vmExp_[size_t(a)];
        rotR_[s] = static_cast<float>(vmCos_[size_t(a)] * e);
        rotI_[s] = static_cast<float>(vmSin_[size_t(a)] * e);
    }
    // The energy cascade's changes: this block's, the part rendered so far (all of it at a
    // control point, where they belong to the block that ends there), and the gains of the
    // earlier blocks of the segment.
    if (blkGainOn_ || oscGainOn_ || injOn_)
    {
        const double w = j == 0 ? 1.0 : static_cast<double>(j) / static_cast<double>(K_);
        for (int a = 0; a < nAct_; ++a)
        {
            const size_t s = size_t(actIdx_[size_t(a)]);
            const double g = oscG_[s] * (1.0 + (static_cast<double>(blkG_[s]) - 1.0) * w);
            rotR_[s] = static_cast<float>(rotR_[s] * g);
            rotI_[s] = static_cast<float>(rotI_[s] * g);
        }
        if (injOn_ && cascComp_ >= 0 && components_[size_t(cascComp_)].cascade)
        {
            Component& c = components_[size_t(cascComp_)];
            const float wf = static_cast<float>(w);
            for (int k = 0; k < n_; ++k)
            {
                c.Br[size_t(k)] += injR_[size_t(k)] * wf;
                c.Bi[size_t(k)] += injI_[size_t(k)] * wf;
            }
        }
        clearBlockGains();
    }
    std::fill(sumR_.begin(), sumR_.end(), 0.0f);
    std::fill(sumI_.begin(), sumI_.end(), 0.0f);
    const v4f fr = splat(frac);
    for (auto& c : components_)
    {
        if (!c.used || c.pending)
            continue;
        // Re-hit damping: its gain here, as rendered, goes into the amplitudes; the rest of its
        // ramp continues relative to it.
        float rr = 1.0f;
        if (c.rhoOn)
        {
            rr = j == 0 ? c.rho1 : c.rho0 + (c.rho1 - c.rho0) * frac;
            if (! (rr > 0.0f))
                rr = 0.0f;
            c.rhoA = rr > 0.0f ? c.rhoA / rr : 1.0;
            c.rhoB = rr > 0.0f ? c.rhoB / rr : 1.0;
            c.rho0 = c.rho1 = 1.0f;
        }
        const v4f rv = splat(rr);
        float* __restrict Br = c.Br.data();
        float* __restrict Bi = c.Bi.data();
        const float* __restrict D = c.D.data();
        const float* __restrict inv = c.invDmul.data();
        // An NPZ envelope strike (not the hi-hat's) adds what it plays, below, not its B D (the
        // ring it plays after its window); its own state is brought here as every component's.
        const bool envShare = c.envOn && ! hihat_;
        for (int o = 0; o < nPad_; o += 4)
        {
            v4f dt = ld(D + o);
            if (j != 0)
            {
                const v4f d0 = dt * ld(inv + o);
                dt = d0 + (dt - d0) * fr;
            }
            if (c.rhoOn)
                dt *= rv;
            const v4f br = ld(Br + o) * dt, bi = ld(Bi + o) * dt;
            const v4f ur = ld(rotR_.data() + o), ui = ld(rotI_.data() + o);
            const v4f nr = br * ur - bi * ui, ni = br * ui + bi * ur;
            st(Br + o, nr);
            st(Bi + o, ni);
            if (! envShare)
            {
                st(sumR_.data() + o, ld(sumR_.data() + o) + nr);
                st(sumI_.data() + o, ld(sumI_.data() + o) + ni);
            }
        }
        // An envelope strike's |coupling| only turns with the oscillator (it has no decay).
        if (c.envOn)
            multiplyAmplitudes(c.Er.data(), c.Ei.data(), rotR_.data(), rotI_.data());
        if (c.envOn && c.rhoOn)
            for (int o = 0; o < nPad_; o += 4)
            {
                st(c.Er.data() + o, ld(c.Er.data() + o) * rv);
                st(c.Ei.data() + o, ld(c.Ei.data() + o) * rv);
            }
        if (envShare)
            addEnvelopeShare(c, j, frac);
    }
    for (int k = 0; k < n_; ++k)
    {
        zr_[size_t(k)] = sumR_[size_t(k)];
        zi_[size_t(k)] = sumI_[size_t(k)];
    }
    baseSample_ = sampleNow_;
}

// An NPZ envelope strike's share of the state at a rebase (docs/PORT_MAP.md, live-engine
// decision "An envelope strike keeps its ring when another strike follows"): what it plays here,
// its coupling E (turned to this sample) x band envelope x in-frame decay x onset gain, as
// sumBlock gives it: x0 = em0 f0 (1 + gm1 env0) at the block's start and x1 = em1 f1 (1 + gm1 env1)
// at its end, linear between them as the kernel renders it; x1 at a control point. With no block
// since the free phase started at this sample, the envelope here (the next block's start).
void FastEngine::addEnvelopeShare(Component& c, int j, float frac) noexcept
{
    if (j == 0 && freePos_ == 0)
    {
        const double t = segTBase_;
        envelopeModes(c, t, c.em1.data());
        c.env1 = c.onsetOn ? std::exp(-std::max(t - c.tStrike, 0.0) / c.onsetTau) : 0.0;
    }
    const v4f one = splat(1.0f), fr = splat(frac);
    const v4f e0 = splat(static_cast<float>(c.env0)), e1 = splat(static_cast<float>(c.env1));
    // fd holds the in-frame decay at the block's end; at its start, before the block's step.
    const v4f fstep = splat(c.frameRestart ? 1.0f : 0.0f);
    const float* __restrict er = c.Er.data();
    const float* __restrict ei = c.Ei.data();
    const float* __restrict gm = c.gm1.data();
    const float* __restrict f = c.fd.data();
    const float* __restrict inv = c.invDmul.data();
    const float* __restrict m0 = c.em0.data();
    const float* __restrict m1 = c.em1.data();
    for (int o = 0; o < nPad_; o += 4)
    {
        const v4f g = ld(gm + o), f1 = ld(f + o);
        v4f x = ld(m1 + o) * f1 * (one + g * e1);
        if (j != 0)
        {
            const v4f f0 = f1 * (fstep * ld(inv + o) + (one - fstep));
            const v4f x0 = ld(m0 + o) * f0 * (one + g * e0);
            x = x0 + (x - x0) * fr;
        }
        st(sumR_.data() + o, ld(sumR_.data() + o) + ld(er + o) * x);
        st(sumI_.data() + o, ld(sumI_.data() + o) + ld(ei + o) * x);
    }
}

// B *= u per mode (complex), four modes per vector.
void FastEngine::multiplyAmplitudes(Component& c, const float* ur, const float* ui) noexcept
{
    multiplyAmplitudes(c.Br.data(), c.Bi.data(), ur, ui);
}

void FastEngine::multiplyAmplitudes(float* __restrict Br, float* __restrict Bi, const float* ur, const float* ui) noexcept
{
    for (int o = 0; o < nPad_; o += 4)
    {
        const v4f br = ld(Br + o), bi = ld(Bi + o), r = ld(ur + o), m = ld(ui + o);
        st(Br + o, br * r - bi * m);
        st(Bi + o, br * m + bi * r);
    }
}

// Own decay of one mode of a component over a control block, relative to the shared
// oscillator: exp(-ln1000 * eps * K / (T60 * SR)), eps = wash_damp - 0.3 >= 0.
void FastEngine::setDecay(Component& c, int mode) noexcept
{
    const size_t s = size_t(mode);
    const double dm = std::exp(negLambda_[s] * c.epsK[s] * static_cast<double>(K_) / sr_);
    c.dmul[s] = static_cast<float>(dm);
    c.invDmul[s] = static_cast<float>(1.0 / dm);
}

void FastEngine::setDecayAll(Component& c) noexcept
{
    const size_t n = size_t(n_);
    for (size_t s = 0; s < n; ++s)
        vmArg_[s] = negLambda_[s] * c.epsK[s] * static_cast<double>(K_) / sr_;
    vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
    for (size_t s = 0; s < n; ++s)
    {
        const double dm = vmExp_[s];
        c.dmul[s] = static_cast<float>(dm);
        c.invDmul[s] = static_cast<float>(1.0 / dm);
    }
}

// Adds `from` into `into`; both refer to the same sample. The decay becomes the
// energy-weighted mean per mode. dropEnvelopes: what is left of both onset envelopes is
// dropped (used only when no settled pair exists).
void FastEngine::mergeComponents(Component& into, Component& from, bool dropEnvelopes) noexcept
{
    CYM_PROF_BEGIN(merge);
    double eInto = 0.0, eFrom = 0.0;
    for (int k = 0; k < n_; ++k)
    {
        const size_t s = size_t(k);
        const double ar = into.Br[s], ai = into.Bi[s], br = from.Br[s], bi = from.Bi[s];
        const double ea = ar * ar + ai * ai;
        const double eb = br * br + bi * bi;
        if (ea + eb > 0.0)
            into.epsK[s] = (ea * into.epsK[s] + eb * from.epsK[s]) / (ea + eb);
        into.Br[s] = static_cast<float>(ar + br);
        into.Bi[s] = static_cast<float>(ai + bi);
        eInto += ea;
        eFrom += eb;
    }
    setDecayAll(into);
    if (eInto + eFrom > 0.0)
        into.eps = (eInto * into.eps + eFrom * from.eps) / (eInto + eFrom);
    into.order = std::max(into.order, from.order);
    into.cascade = false;
    // Re-hit damping: what is left of either ramp, weighted by energy (merges happen where
    // both ramps are at 1: at a strike, or between components without one).
    if (into.rhoOn || from.rhoOn)
    {
        const double ra = into.rhoOn ? into.rhoB : 1.0, rb = from.rhoOn ? from.rhoB : 1.0;
        if (! into.rhoOn)
        {
            into.rhoT0 = from.rhoT0;
            into.rhoT = from.rhoT;
        }
        into.rhoB = eInto + eFrom > 0.0 ? (eInto * ra + eFrom * rb) / (eInto + eFrom) : ra;
        into.rhoA = 1.0;
        into.rhoOn = true;
        into.rho0 = into.rho1 = 1.0f;
    }
    if (dropEnvelopes)
    {
        into.onsetOn = into.rampOn = into.envOn = false;
        into.settled = true;
        into.bloomJoined = into.bPlain = false;
        into.tailOn = false;
    }
    from.used = false;
    CYM_PROF_END(merge);
}

// A free component slot. When the pool is full, the two settled components with the
// closest decay are merged; failing that, the two oldest are merged.
FastEngine::Component& FastEngine::allocateComponent() noexcept
{
    if (hihat_)
        return allocateHiHat();
    // The pool's own slots only (MERGE FADE's spares follow them and are never chosen).
    Component* const pool = components_.data();
    const int slots = poolSlots_;
    for (int i = 0; i < slots; ++i)
        if (!pool[i].used)
            return pool[i];
    CYM_PROF_COUNT(poolFull);
    Component* a = nullptr;
    Component* b = nullptr;
    double best = 1e300;
    for (int i = 0; i < slots; ++i)
        for (int j = i + 1; j < slots; ++j)
        {
            Component& x = pool[i];
            Component& y = pool[j];
            if (x.settled && y.settled && !x.pending && !y.pending && std::fabs(x.eps - y.eps) < best)
            {
                best = std::fabs(x.eps - y.eps);
                a = &x;
                b = &y;
            }
        }
    bool dropEnvelopes = false;
    if (a == nullptr)
    {
        dropEnvelopes = true;
        for (int i = 0; i < slots; ++i)
        {
            Component& x = pool[i];
            if (x.pending)
                continue;
            if (a == nullptr || x.order < a->order)
            {
                b = a;
                a = &x;
            }
            else if (b == nullptr || x.order < b->order)
                b = &x;
        }
    }
    if (a == nullptr || b == nullptr)
    {
        // Every slot holds a contact that is still running (kMaxComponents strikes within
        // one contact length): reuse the oldest; its strike joins the new one.
        Component* oldest = &pool[0];
        for (int i = 0; i < slots; ++i)
            if (pool[i].order < oldest->order)
                oldest = &pool[i];
        oldest->used = false;
        CYM_PROF_COUNT(reuseOldest);
        ++reusedOldest_;
        return *oldest;
    }
    // SHARED BLOOM (rule 9): two strikes joined to the running bloom merge without leaving it.
    // Otherwise a joined strike leaves the bloom first, ringing on from what it plays.
    if (dropEnvelopes && bloomInBloom(*a) && bloomInBloom(*b))
    {
        CYM_PROF_BEGIN(bloomPair);
        bloomMergePair(*a, *b);
        CYM_PROF_END(bloomPair);
        return *b;
    }
    if (dropEnvelopes && (a->bloomJoined || b->bloomJoined))
    {
        const double tRef = timeBase_ + static_cast<double>(baseSample_) / sr_;
        for (Component* x : {a, b})
            if (x->bloomJoined)
                bloomLeave(*x, tRef);
    }
    if (dropEnvelopes)
        CYM_PROF_COUNT(mergeOldest);
    else
        CYM_PROF_COUNT(mergeSettled);
    // MERGE FADE (a test): the pair as it was goes into the spares, which play it into the start of the next
    // control block while the merged component plays into its end (sumBlock<, true>); the merge is today's.
    const bool fade = dropEnvelopes && mergeFade_ && fadeAt_ < 0;
    if (fade)
    {
        Component& s0 = components_[size_t(slots)];
        Component& s1 = components_[size_t(slots + 1)];
        s0 = *a; // equal sizes: the vectors are copied in place, nothing is allocated
        s1 = *b;
        s0.fadeOut = s1.fadeOut = true;
        s0.fadeIn = s1.fadeIn = false;
    }
    // A forced merge drops the pair's envelopes (live-engine decision 31): an envelope strike of the pair that
    // is not joined to the bloom is first handed over at what it plays here, as at its window's end, so the
    // merge adds the rings it plays rather than its own free ring (the tones its envelope had silenced).
    if (dropEnvelopes && ((a->envOn && ! a->bloomJoined) || (b->envOn && ! b->bloomJoined)))
    {
        const double tRef = timeBase_ + static_cast<double>(baseSample_) / sr_;
        for (Component* x : {a, b})
            if (x->envOn && ! x->bloomJoined)
            {
                envelopeHandOver(*x, tRef);
                x->envOn = false;
            }
    }
    // Keep the newer one's identity in `into` so the freed slot is the other.
    mergeComponents(*a, *b, dropEnvelopes);
    if (fade)
    {
        a->fadeIn = true;
        fadeAt_ = 0;
    }
    return *b;
}

void FastEngine::velocityParticipation(const VelocityTable& t, double v, double* out) const noexcept
{
    const int nv = t.numVel;
    const double* norms = t.norms.data();
    const double* curves = t.curves.data();
    if (v <= norms[0])
    {
        const double s = v / (norms[0] + 1e-9);
        for (int i = 0; i < n_; ++i)
            out[i] = curves[size_t(i) * size_t(nv)] * s;
    }
    else if (v >= norms[nv - 1])
    {
        for (int i = 0; i < n_; ++i)
            out[i] = curves[size_t(i) * size_t(nv) + size_t(nv - 1)];
    }
    else
    {
        int idx = static_cast<int>(std::lower_bound(norms, norms + nv, v) - norms) - 1;
        idx = std::min(std::max(idx, 0), nv - 2);
        const double tt = (v - norms[idx]) / (norms[idx + 1] - norms[idx] + 1e-12);
        for (int i = 0; i < n_; ++i)
        {
            const double* row = curves + size_t(i) * size_t(nv);
            out[i] = row[idx] * (1.0 - tt) + row[idx + 1] * tt;
        }
    }
}

// One strike, as Engine::applyStrike, with the position given by the caller. Its coupling,
// wash_damp and onset envelopes become a new component; the accumulators, wander scales and
// MF state stay cymbal-wide.
// hertz_velocity.py hertz_vel_scale(): v^2 x H(f, tau(v)) / H(f, tau_ref) per mode, with
// H(f, tau) = 1 / sqrt(1 + (pi f tau)^2), tau(v) = tau_ref v^-0.2, v clipped to 1e-4..1.
void FastEngine::hertzVelocity(double velocity, double* out) const noexcept
{
    const BakeData& b = *bake_;
    const double v = std::min(std::max(velocity, 1e-4), 1.0);
    const double tauV = (params_.tauRefMs * 1e-3) * std::pow(1.0 / v, 0.2);
    const double amplitude = std::pow(v, 2.0);
    const double k = 3.14159265358979323846 * tauV;
    for (int i = 0; i < n_; ++i)
    {
        const double x = k * b.freqHz[size_t(i)];
        out[i] = amplitude * (hertzRef_[size_t(i)] / std::sqrt(1.0 + x * x));
    }
}

// Lines 1047-1057: the NPZ velw row for this velocity, peak-normalised. The velocity is
// remapped through sqrt (the remap exponent, 0.5 unless tuned) of its 0..1 position among
// the captured velocities, so the rows in between are reached more gradually; below the
// softest capture its row is used. Python
// adds the lowest captured velocity to the remapped value a second time (line 1051), which
// shifts every strike toward the louder captures and never reaches the softest; the plugin
// does not (PORT_MAP, "602 and Bettis").
void FastEngine::npzCoupling(const EdgeNpz& z, const double* velw, const double* remapTable, double remapExp, double velocity,
                             double* out) const noexcept
{
    npzCouplingOf(z, n_, velw, remapTable, remapExp, velocity, out);
}

// Lines 540-573: the band envelope of an edge strike, interpolated between the NPZ
// velocities, peak-normalised and times the per-band RMS correction.
void FastEngine::startEnvelope(Component& c, double velocity) noexcept
{
    const EdgeNpz& z = *c.npz; // edge_npz or the slot's own (decision 25)
    const int nv = static_cast<int>(z.velocities.size());
    if (velocity <= z.velocities.front())
    {
        c.envV0 = 0;
        c.envVt = 0.0;
    }
    else if (velocity >= z.velocities.back())
    {
        c.envV0 = nv - 2;
        c.envVt = 1.0;
    }
    else
    {
        int j = static_cast<int>(std::upper_bound(z.velocities.begin(), z.velocities.end(), velocity) -
                                 z.velocities.begin()) - 1;
        j = std::min(std::max(j, 0), nv - 2);
        c.envV0 = j;
        c.envVt = (velocity - z.velocities[size_t(j)]) / (z.velocities[size_t(j) + 1] - z.velocities[size_t(j)]);
    }
    const int nf = z.numFrames, nb = z.numBands;
    const double* r0 = z.envelopes.data() + size_t(c.envV0) * size_t(nf) * size_t(nb);
    const double* r1 = r0 + size_t(nf) * size_t(nb);
    double peak = 0.0;
    for (int i = 0; i < nf * nb; ++i)
        peak = std::max(peak, r0[i] + (r1[i] - r0[i]) * c.envVt);
    c.envScale = peak > 1e-12 ? 1.0 / peak : 1.0;
    for (int band = 0; band < nb; ++band)
    {
        double m = 0.0;
        int kPeak = 0;
        for (int k = 0; k < nf; ++k)
        {
            const size_t at = size_t(k) * size_t(nb) + size_t(band);
            const double x = r0[at] + (r1[at] - r0[at]) * c.envVt;
            if (x > m)
            {
                m = x;
                kPeak = k;
            }
        }
        envPeakS_[size_t(band)] = kPeak * z.frameDurS;
        m *= c.envScale * (z.rmsCorrection.empty() ? 1.0 : z.rmsCorrection[size_t(band)]);
        std::fill(c.emax.begin() + bandStart_[size_t(band)], c.emax.begin() + bandEnd_[size_t(band)],
                  static_cast<float>(m));
    }
    // The edge tail (decision 29): on edge_npz only (not a slot's own envelope data); its bound in emax.
    c.tailOn = tailOn_ && c.npz == &bake_->edgeNpz;
    if (c.tailOn)
        tailStrike(c, velocity);
    if (! twinParent_.empty()) // twins: their parent's band
        copyToTwins(c.emax.data());
    std::copy(c.Br.begin(), c.Br.end(), c.Er.begin());
    std::copy(c.Bi.begin(), c.Bi.end(), c.Ei.begin());
    std::fill(c.fd.begin(), c.fd.end(), 1.0f);
    c.frameBlocksLeft = c.frameRestart ? frameBlocks_ : INT_MAX;
}

// An NPZ envelope strike's contact injection scaled per mode by the level its free phase starts
// at, at the end of its contact (the hand-over): band envelope (through the onset shift and the
// ring length, as sumComponents reads it) x in-frame decay (as restartFrames sets it) x onset gain.
// Without it the contact plays the coupling at full level and the free phase drops to the
// envelope's first frame, 8-26 dB lower on NOVA: a step at the hand-over.
void FastEngine::contactAtEnvelope(const Component& c, Contact& ct) noexcept
{
    std::array<double, kMaxEnvBandsTwins> bandE {}; // each band's envelope here, for the twins
    const double te = static_cast<double>(contactLen_) / sr_;
    // The edge tail (decision 29) at the hand-over, as sumComponents reads it there (1 unless an onset shift
    // takes a band's envelope time past start_s within the contact).
    const float* tg = c.tailOn ? tailAt(c, c.tcOwn, c.tStrike + te, false, 0) : nullptr;
    const double onset = c.onsetOn ? std::exp(-te / c.onsetTau) : 0.0;
    if (c.frameRestart)
    {
        const double phase = std::fmod(te, c.npz->frameDecayPeriodS);
        for (int k = 0; k < n_; ++k)
            vmArg_[size_t(k)] = negLambda_[size_t(k)] * c.epsK[size_t(k)] * phase;
        vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
    }
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        double t = te;
        if (c.envShift)
        {
            const size_t j = npzShiftBand_[bs];
            t = (t - static_cast<double>(c.envDelay[j])) * static_cast<double>(c.envSpeed[j]);
        }
        if (c.envRing)
            t = ringTime(c, band, t);
        const double e = envelopeAt(c, band, t);
        if (! twinParent_.empty())
            bandE[bs] = e;
        for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
        {
            const size_t i = size_t(k);
            double g = e * (1.0 + static_cast<double>(c.gm1[i]) * onset);
            if (tg != nullptr)
                g *= static_cast<double>(tg[k]);
            if (c.frameRestart)
                g *= vmExp_[i];
            ct.cr[i] *= g;
            ct.ci[i] *= g;
        }
    }
    // Twins (doublets): as their parent, in their parent's band.
    for (size_t t = 0; t < twinParent_.size(); ++t)
    {
        const size_t i = size_t(nBase_) + t;
        const int band = c.npz->bandIndex[i];
        if (bandEnd_[size_t(band)] <= bandStart_[size_t(band)])
            continue;
        double g = bandE[size_t(band)] * (1.0 + static_cast<double>(c.gm1[i]) * onset);
        if (tg != nullptr) // and its parent's tail gain
            g *= static_cast<double>(tg[twinParent_[t]]);
        if (c.frameRestart)
            g *= vmExp_[i];
        ct.cr[i] *= g;
        ct.ci[i] *= g;
    }
}

// The band envelope of one band at te seconds after the strike (lines 560-567: frame
// values interpolated linearly, held after the last frame).
double FastEngine::envelopeAt(const Component& c, int band, double te) const noexcept
{
    if (hihat_)
        return hiHatEnvelopeAt(c, band, te);
    const EdgeNpz& z = *c.npz; // edge_npz or the slot's own (decision 25)
    const int nf = z.numFrames, nb = z.numBands;
    const double kf = std::min(std::max(te / z.frameDurS, 0.0), static_cast<double>(nf - 1));
    const int k0 = static_cast<int>(kf);
    const int k1 = std::min(k0 + 1, nf - 1);
    const double fr = kf - k0;
    const double* r0 = z.envelopes.data() + size_t(c.envV0) * size_t(nf) * size_t(nb);
    const double* r1 = r0 + size_t(nf) * size_t(nb);
    auto at = [&](int k) {
        const size_t i = size_t(k) * size_t(nb) + size_t(band);
        return r0[i] + (r1[i] - r0[i]) * c.envVt;
    };
    const double corr = z.rmsCorrection.empty() ? 1.0 : z.rmsCorrection[size_t(band)];
    return (at(k0) * (1.0 - fr) + at(k1) * fr) * c.envScale * corr;
}

// An NPZ envelope strike's band envelope at time t, per mode, into em (modes in no band are
// left as they are).
void FastEngine::envelopeModes(const Component& c, double t, float* em, bool tail) const noexcept
{
    if (c.bloomJoined) // SHARED BLOOM: its level in the shared bloom
    {
        bloomModesAt(c, t, em, tail);
        return;
    }
    // The edge tail (decision 29): each mode's level x its gain at its band's envelope time (twins: their
    // parent's), the gains moved on with the levels (tailBand). At a block's start the run is already there
    // (the last block's end): its gains as they are.
    const bool withTail = tail && c.tailOn;
    Component::TailRun& r = c.tcOwn;
    const bool known = withTail && r.gen == 0 && r.t >= 0.0;
    const bool at = known && t == r.t;
    const bool step = known && std::fabs((t - r.t) - tailStep_) <= 1e-9;
    bool any = false;
    const int nb = envBands_;
    for (int band = 0; band < nb; ++band)
    {
        const size_t bs = size_t(band);
        const int k0 = bandStart_[bs], k1 = bandEnd_[bs];
        if (k1 <= k0)
            continue;
        // With an onset shift the band envelope is read at (t - delay) x speed; before the
        // delay it holds its first frame (envelopeAt clamps at 0).
        double te = t - c.tStrike, rate = 1.0;
        if (c.envShift)
        {
            const size_t j = npzShiftBand_[bs];
            te = (te - static_cast<double>(c.envDelay[j])) * static_cast<double>(c.envSpeed[j]);
            rate = static_cast<double>(c.envSpeed[j]);
        }
        // Then the ring length scales the time after the kept onset (ringTime).
        if (c.envRing)
        {
            const double inv = c.envRingInv[bs];
            if (inv != 1.0 && te > c.envKeep)
                rate *= inv;
            te = ringTime(c, band, te);
        }
        const float level = static_cast<float>(envelopeAt(c, band, te));
        if (! withTail)
            std::fill(em + k0, em + k1, level);
        else if (at)
        {
            const float* __restrict g = r.g.data();
            for (int k = k0; k < k1; ++k)
                em[k] = level * g[k];
        }
        else
            any |= tailBand<true>(c, r, band, te, rate, known, step, level, em);
    }
    if (withTail && ! at)
    {
        r.t = t;
        r.gen = 0;
        r.any = any;
    }
    if (! twinParent_.empty()) // twins: their parent's band
        copyToTwins(em);
}

// The edge tail (docs/PORT_MAP.md, live-engine decision 29). At an edge_npz strike: the velw rows its
// coupling mixes and the weight of the second (tailRows), each mode's share of the second row's weight
// (tailP), its gain held after the last snapshot (tailHold) and its level bound grown by the largest
// gain it can reach in those two rows (as the scratch test did).
void FastEngine::tailRows(const EdgeNpz& z, const double* remapTable, double remapExp, double velocity, int& j,
                          double& w) noexcept
{
    const int nv = static_cast<int>(z.velocities.size());
    const double u = clamp01((velocity - z.velocities.front()) / (z.velocities.back() - z.velocities.front()));
    const double x = remapExp == 0.5 ? std::sqrt(u) : std::pow(u, remapExp);
    const double mapped = numpyInterp(x, remapTable, z.velocities.data(), nv, 1);
    j = static_cast<int>(std::upper_bound(z.velocities.begin(), z.velocities.end(), mapped) - z.velocities.begin()) - 1;
    j = std::min(std::max(j, 0), nv - 2);
    w = clamp01((mapped - z.velocities[size_t(j)]) / (z.velocities[size_t(j) + 1] - z.velocities[size_t(j)]));
}

void FastEngine::tailStrike(Component& c, double velocity) noexcept
{
    for (auto* tc : {&c.tcOwn, &c.tcShared}) // a reused slot: nothing of its last strike
    {
        tc->t = -1.0;
        tc->any = tc->bound = false;
        std::fill(tc->g.begin(), tc->g.end(), 1.0f);
        std::fill(tc->seg.begin(), tc->seg.end(), -1);
        std::fill(tc->dseg.begin(), tc->dseg.end(), -1);
    }
    for (int band = 0; band < envBands_; ++band) // the envelope's peaks, before the tail's bound (tailBound)
        if (bandEnd_[size_t(band)] > bandStart_[size_t(band)])
            c.tailPeak[size_t(band)] = c.emax[size_t(bandStart_[size_t(band)])];
    const EdgeNpz& z = bake_->edgeNpz;
    tailRows(z, remapTable_.data(), remapExp_, velocity, c.tailJ, c.tailW);
    const size_t n = size_t(n_), ns = size_t(tailNS_);
    const int j1 = std::min(c.tailJ + 1, tailNV_ - 1);
    const double* v0 = velw_.data() + size_t(c.tailJ) * n;
    const double* v1 = velw_.data() + size_t(j1) * n;
    const float* last0 = tailLn_.data() + (size_t(c.tailJ) * ns + ns - 1) * n;
    const float* last1 = tailLn_.data() + (size_t(j1) * ns + ns - 1) * n;
    double* a = tailA_.data();
    double* b = tailB_.data();
    for (int k = 0; k < nBase_; ++k)
    {
        a[k] = last0[k];
        b[k] = last1[k];
    }
    vecmath::expArray(a, a, nBase_);
    vecmath::expArray(b, b, nBase_);
    for (int k = 0; k < nBase_; ++k)
    {
        const double a0 = (1.0 - c.tailW) * v0[k], a1 = c.tailW * v1[k], den = a0 + a1;
        const double p = den > 1e-30 ? a1 / den : -1.0;
        c.tailP[size_t(k)] = static_cast<float>(p);
        c.tailHold[size_t(k)] = p < 0.0 ? 1.0f : static_cast<float>((1.0 - p) * a[k] + p * b[k]);
    }
    tailMax(c, a);
    for (int k = 0; k < nBase_; ++k)
        c.emax[size_t(k)] *= static_cast<float>(a[k]);
}

// The largest gain each of a tail strike's modes can reach (its two rows, every snapshot; at least 1), into out.
void FastEngine::tailMax(const Component& c, double* out) const noexcept
{
    const size_t n = size_t(n_), ns = size_t(tailNS_);
    const int j1 = std::min(c.tailJ + 1, tailNV_ - 1);
    for (int k = 0; k < nBase_; ++k)
    {
        float mx = 0.0f;
        for (const int v : {c.tailJ, j1})
            for (size_t s = 0; s < ns; ++s)
                mx = std::max(mx, tailLn_[(size_t(v) * ns + s) * n + size_t(k)]);
        out[k] = mx;
    }
    vecmath::expArray(out, out, nBase_);
}

// A tail strike's gains per mode (the bake's modes) at engine time t, into out: 1 up to start_s, then
// (1 - p) e^L_j + p e^L_j+1, each row's L moving linearly in the band's envelope time from 0 at start_s to its
// first snapshot and between snapshots, held after the last (tailHold). Between two snapshots L is linear in
// envelope time and the envelope time in engine time, so from one control block to the next each row's e^L
// changes by a fixed ratio per mode: the run keeps e^L of both rows and multiplies it by that ratio. It is
// seeded with exp (as an exact evaluation) wherever the time does not advance by one control block at the
// band's current rate: at start_s, at a snapshot, the onset delay or the kept onset, after a new control grid
// (a strike), at a new time base of the shared bloom (gen), and after any other jump.
const float* FastEngine::tailAt(const Component& c, Component::TailRun& r, double t, bool shared, uint64_t gen) const noexcept
{
    if (r.t >= 0.0 && r.gen == gen && t == r.t) // a block's start: the last block's end
        return r.any ? r.g.data() : nullptr;
    std::array<double, kMaxEnvBandsTwins> te, rate;
    if (shared)
        tailSharedTimes(t, te.data(), rate.data());
    else
        tailOwnTimes(c, t, te.data(), rate.data());
    const bool known = r.gen == gen && r.t >= 0.0;
    const bool step = known && std::fabs((t - r.t) - tailStep_) <= 1e-9;
    bool any = false;
    for (int band = 0; band < envBands_; ++band)
        if (bandEnd_[size_t(band)] > bandStart_[size_t(band)])
            any |= tailBand<false>(c, r, band, te[size_t(band)], rate[size_t(band)], known, step, 0.0f, nullptr);
    r.t = t;
    r.gen = gen;
    r.any = any;
    return any ? r.g.data() : nullptr;
}

// One band of a tail run moved to envelope time x (rate: envelope seconds per engine second there; known: the
// run has a time on this time base; step: one control block after it): its gains into the run's g and, WithEm,
// level x gain into em. False before start_s (gain 1).
template <bool WithEm>
bool FastEngine::tailBand(const Component& c, Component::TailRun& r, int band, double x, double rate, bool known,
                          bool step, float level, float* __restrict em) const noexcept
{
    const size_t bs = size_t(band);
    const int k0 = bandStart_[bs], k1 = bandEnd_[bs];
    float* __restrict g = r.g.data();
    if (! (x > tailStart_))
    {
        if (r.seg[bs] != -1)
        {
            std::fill(g + k0, g + k1, 1.0f);
            r.seg[bs] = -1;
            r.bound = true;
        }
        if constexpr (WithEm)
            std::fill(em + k0, em + k1, level);
        return false;
    }
    const size_t n = size_t(n_), ns = size_t(tailNS_);
    if (x >= tailT_.back())
    {
        if (r.seg[bs] != -2)
        {
            std::copy(c.tailHold.data() + k0, c.tailHold.data() + k1, g + k0);
            r.seg[bs] = -2;
            r.bound = true;
        }
        if constexpr (WithEm)
            for (int k = k0; k < k1; ++k)
                em[k] = level * g[k];
        return true;
    }
    // The snapshot interval: 0 from start_s to the first snapshot, s from snapshot s - 1 to s.
    int seg = 0;
    while (size_t(seg) + 1 < ns && x > tailT_[size_t(seg)])
        ++seg;
    if (known && r.seg[bs] == seg && x == r.te[bs]) // as it is
    {
        if constexpr (WithEm)
            for (int k = k0; k < k1; ++k)
                em[k] = level * g[k];
        return true;
    }
    const float* r0 = tailLn_.data() + size_t(c.tailJ) * ns * n;
    const float* r1 = tailLn_.data() + size_t(std::min(c.tailJ + 1, tailNV_ - 1)) * ns * n;
    const double lo = seg == 0 ? tailStart_ : tailT_[size_t(seg) - 1], span = tailT_[size_t(seg)] - lo;
    const float* a0 = seg == 0 ? nullptr : r0 + (size_t(seg) - 1) * n; // L at the interval's start (0 at start_s)
    const float* a1 = r0 + size_t(seg) * n;                            // ... and end
    const float* b0 = seg == 0 ? nullptr : r1 + (size_t(seg) - 1) * n;
    const float* b1 = r1 + size_t(seg) * n;
    double* __restrict A = r.a.data();
    double* __restrict B = r.b.data();
    const float* __restrict p = c.tailP.data();
    if (step && r.seg[bs] == seg && rate > 0.0 && rate == r.rate[bs])
    {
        const double D = rate * tailStep_;
        double* __restrict ra = r.ra.data();
        double* __restrict rb = r.rb.data();
        if (r.dseg[bs] != seg || r.d[bs] != D)
        {
            // The ratios for this interval and step: e^(slope D), slope = dL / d(envelope time); 1 where
            // the mode's gain is 1 (its mix is 0).
            for (int k = k0; k < k1; ++k)
            {
                const bool one = p[k] < 0.0f;
                ra[k] = one ? 0.0 : (static_cast<double>(a1[k]) - (a0 != nullptr ? static_cast<double>(a0[k]) : 0.0)) / span * D;
                rb[k] = one ? 0.0 : (static_cast<double>(b1[k]) - (b0 != nullptr ? static_cast<double>(b0[k]) : 0.0)) / span * D;
            }
            vecmath::expArray(ra + k0, ra + k0, k1 - k0);
            vecmath::expArray(rb + k0, rb + k0, k1 - k0);
            r.dseg[bs] = seg;
            r.d[bs] = D;
        }
        for (int k = k0; k < k1; ++k)
        {
            A[k] *= ra[k];
            B[k] *= rb[k];
            const float gk = static_cast<float>(A[k] + B[k]);
            g[k] = gk;
            if constexpr (WithEm)
                em[k] = level * gk;
        }
    }
    else
    {
        // Seed: each row's term exactly at x.
        const double f = (x - lo) / span;
        for (int k = k0; k < k1; ++k)
        {
            const double xa = a0 != nullptr ? static_cast<double>(a0[k]) : 0.0;
            const double xb = b0 != nullptr ? static_cast<double>(b0[k]) : 0.0;
            A[k] = xa + (static_cast<double>(a1[k]) - xa) * f;
            B[k] = xb + (static_cast<double>(b1[k]) - xb) * f;
        }
        vecmath::expArray(A + k0, A + k0, k1 - k0);
        vecmath::expArray(B + k0, B + k0, k1 - k0);
        for (int k = k0; k < k1; ++k)
        {
            const double q = p[k];
            A[k] = q < 0.0 ? 1.0 : (1.0 - q) * A[k];
            B[k] = q < 0.0 ? 0.0 : q * B[k];
            const float gk = static_cast<float>(A[k] + B[k]);
            g[k] = gk;
            if constexpr (WithEm)
                em[k] = level * gk;
        }
        if (r.seg[bs] != seg)
            r.bound = true;
    }
    r.seg[bs] = seg;
    r.te[bs] = x;
    r.rate[bs] = rate;
    return true;
}

// A strike's level bound (emax) as its own gains move on (not while it is joined to the shared bloom, whose
// time can go back): per band its envelope's peak x the largest gain its modes can still reach, from the
// current snapshot interval on (1 included before the first snapshot; the held gain after the last). Called
// when a band changes interval. It only comes down as the time goes on; at the strike it is the largest over
// every snapshot (tailStrike), as before start_s (a time set back there, by RING LENGTH, takes it up again).
void FastEngine::tailBound(Component& c) noexcept
{
    const Component::TailRun& r = c.tcOwn;
    const size_t n = size_t(n_), ns = size_t(tailNS_);
    const int j1 = std::min(c.tailJ + 1, tailNV_ - 1);
    double* m = tailA_.data();
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        const int k0 = bandStart_[bs], k1 = bandEnd_[bs];
        const int seg = r.seg[bs] == -1 ? 0 : r.seg[bs]; // before start_s: as the first interval
        if (k1 <= k0)
            continue;
        const float pk = c.tailPeak[bs];
        if (seg == -2)
        {
            for (int k = k0; k < k1; ++k)
                c.emax[size_t(k)] = pk * c.tailHold[size_t(k)];
            continue;
        }
        const size_t i0 = seg == 0 ? 0 : size_t(seg) - 1;
        const float* s0 = tailSufMax_.data() + (size_t(c.tailJ) * ns + i0) * n;
        const float* s1 = tailSufMax_.data() + (size_t(j1) * ns + i0) * n;
        for (int k = k0; k < k1; ++k)
            m[k] = std::max({ static_cast<double>(s0[k]), static_cast<double>(s1[k]), seg == 0 ? 0.0 : -1e30 });
        vecmath::expArray(m + k0, m + k0, k1 - k0);
        for (int k = k0; k < k1; ++k)
            c.emax[size_t(k)] = pk * static_cast<float>(m[k]); // as tailStrike rounds it
    }
    if (! twinParent_.empty()) // twins: their parent's band
        copyToTwins(c.emax.data());
    c.tcOwn.bound = false;
}

// The hand-over at an envelope strike's window end (docs/PORT_MAP.md, live-engine decision 30), and in a forced
// merge before the pair is merged (decision 31): the ring it is handed to continues from what each mode plays at
// t, as sumBlock would play it there: its coupling E x the band level (the envelope, with the edge tail's gain)
// x the in-frame decay. B takes that with D = 1, so each mode keeps its amplitude and phase, a mode at 0 stays
// at 0, and from here the ring decays at the mode's own rate (dmul), as after the window before. The onset
// gains (1 + gm1 env) stay outside B on both sides of t (long over at the window's end). As bloomLeave does for
// a strike leaving the shared bloom (rule 8). Every mode, twins included, from its own level; once per strike,
// nothing allocated.
void FastEngine::envelopeHandOver(Component& c, double t) noexcept
{
    envelopeModes(c, t, c.em0.data()); // the level at t (as this block's start would have it)
    for (int k = 0; k < n_; ++k)
    {
        const size_t i = size_t(k);
        const float g = c.em0[i] * c.fd[i];
        c.Br[i] = c.Er[i] * g;
        c.Bi[i] = c.Ei[i] * g;
        c.D[i] = 1.0f;
    }
}

// A tail strike's own envelope time per band at engine time t, as envelopeModes (and, joined, bloomOwn up
// to its own window) reads it, and its rate there (envelope seconds per engine second).
void FastEngine::tailOwnTimes(const Component& c, double t, double* te, double* rate) const noexcept
{
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        double x = t - c.tStrike, v = 1.0;
        if (c.bloomJoined && x > c.bOwnWin)
        {
            x = c.bOwnWin;
            v = 0.0;
        }
        if (c.envShift)
        {
            const size_t j = npzShiftBand_[bs];
            x = (x - static_cast<double>(c.envDelay[j])) * static_cast<double>(c.envSpeed[j]);
            v *= static_cast<double>(c.envSpeed[j]);
        }
        if (c.envRing)
        {
            const double inv = c.envRingInv[bs];
            if (inv != 1.0 && x > c.envKeep)
                v *= inv;
            x = ringTime(c, band, x);
        }
        te[bs] = x;
        rate[bs] = v;
    }
}

// The shared bloom's envelope time per band at engine time t, as bloomShared reads it (held past its
// window), and its rate there.
void FastEngine::tailSharedTimes(double t, double* te, double* rate) const noexcept
{
    const double tau0 = t - bloomT0_;
    const bool held = tau0 > bloomWindow_;
    const double tau = held ? bloomWindow_ : tau0;
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        te[bs] = bloomTau(band, tau);
        double v = held ? 0.0 : 1.0;
        double x = tau;
        if (bloomShift_)
        {
            const size_t j = npzShiftBand_[bs];
            x = (x - static_cast<double>(bloomDelay_[j])) * static_cast<double>(bloomSpeed_[j]);
            v *= static_cast<double>(bloomSpeed_[j]);
        }
        if (bloomRing_ && bloomRingInv_[bs] != 1.0 && x > bloomKeep_)
            v *= bloomRingInv_[bs];
        rate[bs] = v;
    }
}

// The ring length on a band envelope (docs/TUNING.md, "Ring length"): the envelope time te
// is kept up to the kept onset k and scaled by 1 / the band's ring factor x after it,
// k + (te - k) / x, so the envelope after k runs x times as long. At x = 1: te.
double FastEngine::ringTime(const Component& c, int band, double te) const noexcept
{
    const double inv = c.envRingInv[size_t(band)];
    if (inv == 1.0 || te <= c.envKeep)
        return te;
    return c.envKeep + (te - c.envKeep) * inv;
}

// Each envelope band's ring factor: the ring length x the per-band ring length of its
// onset-shift band (that of its middle mode). A strike takes them (envRingOn_), and its window
// is the Window times the largest factor of a band with modes, within 1 .. 2.
void FastEngine::computeEnvRing() noexcept
{
    envRingOn_ = false;
    double xMax = 1.0;
    for (size_t band = 0; band < envRingInv_.size(); ++band)
    {
        const double x = ringLengthBuilt_ * ringBandNow_[npzShiftBand_[band]];
        envRingInv_[band] = 1.0 / x;
        if (x != 1.0 && bandEnd_[band] > bandStart_[band])
        {
            envRingOn_ = true;
            xMax = std::max(xMax, x);
        }
    }
    envWindowStretch_ = std::min(xMax, 2.0);
}

// The in-frame decay (line 892: exp(-ln1000 (t mod 20 ms) / T60)) at `elapsed` seconds
// after the strike, and the control blocks until it next restarts, rounded to a block.
void FastEngine::restartFrames(Component& c, double elapsed) noexcept
{
    if (! c.frameRestart)
    {
        std::fill(c.fd.begin(), c.fd.end(), 1.0f);
        c.frameBlocksLeft = INT_MAX;
        return;
    }
    const double period = c.npz->frameDecayPeriodS;
    const double phase = std::fmod(std::max(elapsed, 0.0), period);
    int left = static_cast<int>(std::lround((period - phase) * sr_ / static_cast<double>(K_)));
    if (left <= 0)
    {
        std::fill(c.fd.begin(), c.fd.end(), 1.0f);
        c.frameBlocksLeft = frameBlocks_;
        return;
    }
    c.frameBlocksLeft = std::min(left, frameBlocks_);
    for (int k = 0; k < n_; ++k)
        vmArg_[size_t(k)] = negLambda_[size_t(k)] * c.epsK[size_t(k)] * phase;
    vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
    for (int k = 0; k < n_; ++k)
        c.fd[size_t(k)] = static_cast<float>(vmExp_[size_t(k)]);
}

// LF weight of every mode, 1 - sigmoid at lf_cutoff_hz.
void FastEngine::computeLfWeights() noexcept
{
    const BakeData& b = *bake_;
    for (int i = 0; i < n_; ++i)
        lfW_[size_t(i)] = 1.0 - lfSigmoid(b.freqHz[size_t(i)], params_.lfCutoffHz);
}

// MF weight of every mode, the band-pass from mf_lo_hz to mf_hi_hz.
void FastEngine::computeMfWeights() noexcept
{
    const BakeData& b = *bake_;
    for (int i = 0; i < n_; ++i)
        mfW_[size_t(i)] = mfBandpass(b.freqHz[size_t(i)], params_.mfLoHz, params_.mfHiHz);
}

// Each mode's wander amplitude per unit of (depth scale / rate) and whether any mode wanders.
void FastEngine::computeWanderTables() noexcept
{
    const BakeData& b = *bake_;
    maxDriftDepth_ = 0.0;
    lfoUnitMax_ = 0.0;
    wanderEvery_ = true;
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        lfoUnitMax_ = std::max(lfoUnitMax_, lfoUnit_[k]);
        wC_[k] = 0.0;
        if (params_.wanderDepth != 0.0 && params_.wanderRateHz > 0.0 && b.driftHz[k] != 0.0 && lfoUnit_[k] > 0.0)
        {
            wC_[k] = -(b.driftHz[k] * params_.wanderDepth) / lfoUnit_[k];
            maxDriftDepth_ = std::max(maxDriftDepth_, std::fabs(b.driftHz[k] * params_.wanderDepth));
        }
        wanderEvery_ = wanderEvery_ && wC_[k] != 0.0;
    }
    wanderOn_ = maxDriftDepth_ > 0.0;
}

// hertz_vel_scale's reference spectrum: 1 / H(f, tau_ref) = sqrt(1 + (pi f tau_ref)^2).
void FastEngine::computeHertzRef() noexcept
{
    const BakeData& b = *bake_;
    for (int i = 0; i < n_; ++i)
    {
        const double x = 3.14159265358979323846 * b.freqHz[size_t(i)] * (params_.tauRefMs * 1e-3);
        hertzRef_[size_t(i)] = std::sqrt(1.0 + x * x);
    }
}

// Line 1049: the NPZ velocities normalised to 0..1, raised to the remap exponent (sqrt).
void FastEngine::computeRemapTable() noexcept
{
    const EdgeNpz& z = bake_->edgeNpz;
    const double v0 = z.velocities.front(), v1 = z.velocities.back();
    for (size_t k = 0; k < remapTable_.size(); ++k)
    {
        const double u = (z.velocities[k] - v0) / (v1 - v0);
        remapTable_[k] = remapExp_ == 0.5 ? std::sqrt(u) : std::pow(u, remapExp_);
    }
}

// A wander change from setTuning, at time t (a control point, a strike or the start of a
// free phase): the LFO time continues at the old rate up to t and at the new one after it,
// and the wander phase keeps its value, so neither jumps. Every mode that steps (ringing or
// not, decision 32) takes its stepped phase.
void FastEngine::applyPendingWander(double t) noexcept
{
    if (! wanderPending_)
        return;
    wanderPending_ = false;
    const BakeData& b = *bake_;
    const bool wasOn = wanderOn_;
    if (wasOn && freeStarted_)
        for (int i = 0; i < n_; ++i) // the stepping modes' wander phase, at t
            if (wanderSteps(size_t(i)))
                W_[size_t(i)] = phiW_[size_t(i)];
    tauRef_ += tauRate_ * (t - tauRefTime_);
    tauRefTime_ = t;
    params_.wanderDepth = pendingWanderDepth_;
    params_.wanderRateHz = pendingWanderRateHz_;
    computeWanderTables();
    tauRate_ = params_.wanderRateHz * wanderRate(t);
    blkRate_ = -1.0; // the LFO steps follow the new rate from the next control point
    contactRot_ = contactRot_ || wanderOn_;
    if (! freeStarted_)
        return;
    updateWanderSmall();
    if (wanderOn_ && ! wasOn)
        for (int i = 0; i < n_; ++i) // the stepping modes' LFO phasors start here
        {
            const size_t k = size_t(i);
            if (! wanderSteps(k))
                continue;
            const double arg = b.twoPi * lfoUnit_[k] * tauRef_ + b.lfoPhase[k];
            cr_[k] = std::cos(arg);
            ci_[k] = std::sin(arg);
            cW_[k] = cr_[k];
        }
}

// The drop bound of every ringing mode's output gains, for the current LF/MF settings.
void FastEngine::updateGainBounds() noexcept
{
    const double lfHi = std::max({1.0, params_.lfMax, lfSm_});
    const double mfHi = std::max({1.0, params_.mfMax, mfSm_});
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(a), k = size_t(actIdx_[s]);
        gBound_[s] = modeGain(k, lfHi, mfHi) * std::max(1.0, 1.0 + segGm1Max_) * outputBound(k);
    }
}

double FastEngine::outputBound(size_t k) const noexcept
{
    const double g = std::max(std::fabs(gainL_[k]), std::fabs(gainR_[k]));
    return gainRamp_ ? std::max({g, std::fabs(rampL_[k]), std::fabs(rampR_[k])}) : g;
}

// A control point of the free phase after a ramp block: the gains are the ramp's target,
// exactly (the float copies were stepped towards them).
void FastEngine::endGainRamp() noexcept
{
    std::swap(gainL_, rampL_);
    std::swap(gainR_, rampR_);
    gainRamp_ = false;
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(a), k = size_t(actIdx_[s]);
        pl32_[s] = static_cast<float>(gainL_[k]);
        pr32_[s] = static_cast<float>(gainR_[k]);
    }
    std::fill(dpl32_.begin(), dpl32_.end(), 0.0f);
    std::fill(dpr32_.begin(), dpr32_.end(), 0.0f);
    updateGainBounds();
}

// New output gains at a control point of the free phase: over this block every ringing
// mode's gains go linearly from the gains in use to the new ones.
void FastEngine::startGainRamp() noexcept
{
    std::swap(rampL_, pendL_);
    std::swap(rampR_, pendR_);
    gainPending_ = false;
    gainRamp_ = true;
    const float invK = 1.0f / static_cast<float>(K_);
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(a), k = size_t(actIdx_[s]);
        dpl32_[s] = (static_cast<float>(rampL_[k]) - pl32_[s]) * invK;
        dpr32_[s] = (static_cast<float>(rampR_[k]) - pr32_[s]) * invK;
    }
    updateGainBounds();
}

// A strike inside a ramp block: the gains stay where the ramp is (the contact phase plays
// them), and the rest of the change waits for the next control point of the free phase.
void FastEngine::interruptGainRamp() noexcept
{
    // How far the block has gone: all of it when its last sample is rendered (the next
    // control point is not reached yet).
    const int64_t j = freePos_ % K_;
    const double f = j == 0 ? 1.0 : static_cast<double>(j) / static_cast<double>(K_);
    for (size_t k = 0; k < size_t(n_); ++k)
    {
        gainL_[k] += (rampL_[k] - gainL_[k]) * f;
        gainR_[k] += (rampR_[k] - gainR_[k]) * f;
    }
    if (! gainPending_)
    {
        std::swap(pendL_, rampL_);
        std::swap(pendR_, rampR_);
        gainPending_ = true;
    }
    gainRamp_ = false;
    std::fill(dpl32_.begin(), dpl32_.end(), 0.0f);
    std::fill(dpr32_.begin(), dpr32_.end(), 0.0f);
}

void FastEngine::highPassTargets(double hz, double* coef) const noexcept
{
    butterworthHighPass2(hz, sr_, coef[0], coef[1], coef[2], coef[3], coef[4]);
}

void FastEngine::startHighPassRamp() noexcept
{
    highPassTargets(hpHz_, hpTarget_);
    const int n = std::max(1, static_cast<int>(std::lround(kHpRampS * sr_)));
    for (int i = 0; i < 5; ++i)
        hpStep_[i] = (hpTarget_[i] - hpCoef_[i]) / n;
    hpMixStep_ = ((hpOn_ ? 1.0 : 0.0) - hpMix_) / n;
    hpRampLeft_ = n;
}

// A slot's attack band gains (docs/TUNING.md), from its articulation's values: per band the
// gain - 1 (0 within 1e-3 of 0 dB, as Python's onset gains, line 438), the largest |gain - 1|
// over the bands with modes, and the attack time constant (ms x 0.001, as line 435).
void FastEngine::computeAttack(size_t slot) noexcept
{
    const ArticulationTuning& a = slotCurve_[slot];
    double* gm1 = attackGm1_.data() + slot * size_t(kExcitationBands);
    double largest = 0.0;
    for (int j = 0; j < kExcitationBands; ++j)
    {
        const double g = std::pow(10.0, a.attackDb[size_t(j)] / 20.0);
        gm1[j] = std::fabs(g - 1.0) > 1e-3 ? g - 1.0 : 0.0;
        if (bandHasModes_[size_t(j)])
            largest = std::max(largest, std::fabs(gm1[j]));
    }
    attackGm1Max_[slot] = largest;
    attackOn_[slot] = largest > 0.0 ? 1 : 0;
    attackTauS_[slot] = std::max(a.attackMs, 0.1) * 0.001;
}

// The whole-cymbal mechanisms' settings (docs/TUNING.md: energy cascade, loud-band damping,
// re-hit damping), from a tuning: amount 0 switches each off.
void FastEngine::setMechanisms(const CymbalTuning& c) noexcept
{
    auto band = [](double x) {
        return static_cast<int>(std::min<long>(std::max<long>(std::lround(x), 0), kExcitationBands - 1));
    };
    cascAmount_ = std::min(std::max(c.cascadeAmount, 0.0), 1.0);
    cascThrDb_ = c.cascadeThresholdDb;
    cascSpeedS_ = std::max(c.cascadeSpeedMs, 0.1) * 1e-3;
    cascReleaseS_ = std::max(c.cascadeReleaseMs, 0.1) * 1e-3;
    cascSpread_ = static_cast<int>(std::min<long>(std::max<long>(std::lround(c.cascadeSpread), 1), kCascadeMaxSpread));
    cascLo_ = band(c.cascadeLowBand);
    cascHi_ = band(c.cascadeHighBand);
    dampAmount_ = std::max(c.loudDampAmount, 0.0);
    dampThrDb_ = c.loudDampThresholdDb;
    dampTilt_ = std::min(std::max(c.loudDampTilt, -1.0), 1.0);
    rehitAmount_ = std::min(std::max(c.rehitDampAmount, 0.0), 1.0);
    rehitTimeS_ = std::max(c.rehitDampTimeMs, 1.0) * 1e-3;
    for (size_t s = 0; s < rehitW_.size(); ++s)
        rehitW_[s] = std::max(c.rehitWeight[s], 0.0);
    updateMechanisms();
}

// Their coefficients at the prepared rate and control block, and the band thresholds.
void FastEngine::updateMechanisms() noexcept
{
    cascOn_ = cascAmount_ > 0.0;
    if (! cascOn_)
        cascAct_.fill(0.0);
    dampOn_ = dampAmount_ > 0.0;
    if (! dampOn_)
        dampX_.fill(0.0);
    rehitOn_ = rehitAmount_ > 0.0;
    // Tilt: weight 1 - tilt at the lowest band, 1 + tilt at the highest, linear in between.
    for (int j = 0; j < kExcitationBands; ++j)
        dampTiltW_[size_t(j)] =
            1.0 + dampTilt_ * (static_cast<double>(j) - 0.5 * (kExcitationBands - 1)) / (0.5 * (kExcitationBands - 1));
    if (sr_ <= 0.0)
        return;
    const double dt = static_cast<double>(K_) / sr_;
    cascAtk_ = 1.0 - std::exp(-dt / cascSpeedS_);
    cascRel_ = 1.0 - std::exp(-dt / cascReleaseS_);
    dampCoef_ = 1.0 - std::exp(-dt / kScaleSmoothS);
    if (cascOn_ || dampOn_)
        computeBandRef();
}

// The thresholds' reference: each band's energy after a velocity-1 strike of the BOW
// articulation at its position, as that strike's contact leaves it (|coupling x H|^2 summed
// over the band's modes), with the articulation's calibration, level and band gains as they
// are now. Does not allocate.
void FastEngine::computeBandRef() noexcept
{
    const BakeData& b = *bake_;
    const size_t slot = size_t(cascSlot_);
    const SlotData& s = b.slots[slot];
    const size_t n = size_t(n_);
    if (hihat_)
    {
        // The hi-hat's reference: a closed TIP strike at velocity 1 at its peak, each band's
        // level x its modes' weights (unit norm per band), with the slot's calibration, level
        // and band gains as they are now.
        const HiHatKnot& k = b.hihat.knots[size_t(b.hihat.closed[0][2])];
        const double calib = s.calibScalar * slotTrim_[slot];
        const float* exc = excGainOn_[slot] != 0 ? excGain_.data() + slot * n : nullptr;
        bandRef_.fill(0.0);
        for (size_t i = 0; i < n; ++i)
        {
            double m = k.weights[i] * hhRefPeak_[modeBand_[i]] * calib;
            if (exc != nullptr)
                m *= static_cast<double>(exc[i]);
            bandRef_[modeBand_[i]] += m * m;
        }
        const double thr = std::pow(10.0, cascThrDb_ / 10.0), dthr = std::pow(10.0, dampThrDb_ / 10.0);
        for (int j = 0; j < kExcitationBands; ++j)
        {
            cascThr_[size_t(j)] = bandRef_[size_t(j)] * thr;
            dampThr_[size_t(j)] = bandRef_[size_t(j)] * dthr;
        }
        return;
    }
    if (s.hasBowVp)
        velocityParticipation(s.bowVp, 1.0, scratchVel_.data());
    else
        hertzVelocity(1.0, scratchVel_.data());
    // The strike's position weights and velocity blend (as strike() at velocity 1).
    const double pos = clamp01(s.position);
    const double edgeFrac = clamp01(1.0 - pos / 0.5);
    for (size_t i = 0; i < n; ++i)
        scratchPosW_[i] = pos <= 0.5 ? b.edgeWeight[i] + (pos / 0.5) * (1.0 - b.edgeWeight[i])
                                     : (1.0 - clamp01((pos - 0.5) / 0.5)) + clamp01((pos - 0.5) / 0.5) * b.bellWeight[i];
    if (pos > 0.5 && s.hasBellVp)
    {
        const double bellFracV = clamp01((pos - 0.5) / 0.5);
        velocityParticipation(s.bellVp, 1.0, scratchBellVel_.data());
        for (size_t i = 0; i < n; ++i)
            scratchVel_[i] = (1.0 - bellFracV) * scratchVel_[i] + bellFracV * scratchBellVel_[i];
    }
    const double boost = s.edgeLevelBoost > 1.0 && edgeFrac > 0.0 ? 1.0 + (s.edgeLevelBoost - 1.0) * edgeFrac : 1.0;
    const double calib = s.calibScalar * slotTrim_[slot] * boost; // the velocity curve is 0 dB at 1
    const float* exc = excGainOn_[slot] != 0 ? excGain_.data() + slot * n : nullptr;
    const bool contact = params_.contactPermode && Hr_.size() == n;
    bandRef_.fill(0.0);
    for (size_t i = 0; i < size_t(nBase_); ++i) // the bake's modes (the twins keep their parents' energy)
    {
        double m = b.excNorm[i] * numpyScalarPower(scratchVel_[i], s.velGainPower) * scratchPosW_[i] * calib;
        if (exc != nullptr)
            m *= static_cast<double>(exc[i]);
        const double h2 = contact ? Hr_[i] * Hr_[i] + Hi_[i] * Hi_[i] : 1.0;
        bandRef_[modeBand_[i]] += m * m * h2;
    }
    const double thr = std::pow(10.0, cascThrDb_ / 10.0), dthr = std::pow(10.0, dampThrDb_ / 10.0);
    for (int j = 0; j < kExcitationBands; ++j)
    {
        cascThr_[size_t(j)] = bandRef_[size_t(j)] * thr;
        dampThr_[size_t(j)] = bandRef_[size_t(j)] * dthr;
    }
}

// Re-hit damping, at a strike (after the re-anchoring, so every ramp is at 1 here): each
// strike already ringing is scaled to 1 - amount x velocity x the struck articulation's
// weight (at least 0) over the ramp time, as a smoothstep from the start of the free phase,
// and what is left of an earlier ramp is carried into it. The struck component and strikes
// still in their contact are not scaled. Off (and no ramp running): nothing changes.
void FastEngine::startRehit(const Component& struck, int slot, double velocity) noexcept
{
    const double s =
        rehitOn_ ? std::max(0.0, 1.0 - rehitAmount_ * clamp01(velocity) * rehitW_[size_t(slot) % rehitW_.size()]) : 1.0;
    for (auto& c : components_)
    {
        if (! c.used || c.pending || &c == &struck || (! c.rhoOn && s >= 1.0))
            continue;
        const double rest = c.rhoOn ? c.rhoB : 1.0;
        c.rhoOn = true;
        c.rhoA = 1.0;
        c.rhoB = rest * s;
        c.rhoT0 = -1.0;
        c.rhoT = rehitTimeS_;
        c.rho0 = c.rho1 = 1.0f;
    }
}

// Loud-band damping and the energy cascade, at a control point, once the components are
// summed: A1 holds each mode's amplitude at the block's end relative to the shared
// oscillator, Y the oscillator there. Each band's ringing energy (all strikes, before the
// cymbal-wide LF/MF scales) is sum |Y A1|^2 over its ringing modes.
//
// Loud-band damping: x, how far the band is above its threshold (0 at it, 1 at 20 dB
// above, capped), smoothed (20 ms); its modes decay faster by the gain
// exp(-ln(1000) / T60 x amount x tilt weight x x x block) per block.
//
// Energy cascade:
//   - A band's activation follows 1 while it is above its threshold and 0 below it, one-pole
//     with the attack time (SPEED) or the release time.
//   - A band between the lowest and highest band gives the fraction
//     1 - exp(-amount x activation x block / SPEED) of its energy (after the damping) to the
//     bands up to SPREAD above it (within the highest band, ringing): halving per band,
//     normalised. Its modes are scaled by sqrt(1 - fraction).
//   - A target band's energy goes to its ringing modes in proportion to exc_norm, into the
//     cascade component: added in phase with what that component already holds in the
//     mode (a new mode takes a phase from the engine's random sequence), so the moved energy
//     arrives exactly. It decays with the mode's T60. Its interference with what else rings
//     in the mode averages out over a band's modes, as when strikes add.
//
// Both scale the source modes through the shared oscillator's gain at the block's end (so
// every strike in them alike) and this block's end amplitude carries every change (the next
// control point puts it into the state), so nothing steps. Without a free component for the
// moved energy nothing moves in this block. Does not allocate.
void FastEngine::bandBlock() noexcept
{
    const int na = nAct_;
    const int* idx = actIdx_.data();
    const double dt = static_cast<double>(K_) / sr_;
    const float* cascW = twinParent_.empty() ? cascW_.data() : cascWEff_.data(); // doublets: split with the twins
    std::array<double, kExcitationBands> energy {}, weight {}, out {}, in {};
    for (int a = 0; a < na; ++a)
    {
        const size_t s = size_t(a), k = size_t(idx[a]);
        const double ar = A1r_[k], ai = A1i_[k];
        modeE_[s] = (Yr_[s] * Yr_[s] + Yi_[s] * Yi_[s]) * (ar * ar + ai * ai);
        energy[modeBand_[k]] += modeE_[s];
        weight[modeBand_[k]] += static_cast<double>(cascW[k]);
    }
    // A ringing mode's gain over this block: the oscillator's anchor at the block's end,
    // this block's end amplitude, and the gain the next control point commits.
    auto gain = [&](size_t s, size_t k, double g) {
        Yr_[s] *= g;
        Yi_[s] *= g;
        A1r_[k] = static_cast<float>(A1r_[k] * g);
        A1i_[k] = static_cast<float>(A1i_[k] * g);
        blkG_[k] = static_cast<float>(blkG_[k] * g);
        blkGainOn_ = true;
    };
    bool gains = false;

    if (dampOn_)
    {
        bool any = false;
        for (int j = 0; j < kExcitationBands; ++j)
        {
            const size_t b = size_t(j);
            double x = 0.0;
            if (energy[b] > dampThr_[b])
                x = dampThr_[b] > 0.0 ? std::min(10.0 * std::log10(energy[b] / dampThr_[b]) / 20.0, 1.0) : 1.0;
            dampX_[b] += (x - dampX_[b]) * dampCoef_;
            if (dampX_[b] < 1e-9)
                dampX_[b] = 0.0;
            any = any || dampX_[b] > 0.0;
        }
        if (any)
        {
            const double f = dampAmount_ * dt;
            energy.fill(0.0);
            for (int a = 0; a < na; ++a)
            {
                const size_t s = size_t(a), k = size_t(idx[a]), b = modeBand_[k];
                const double w = std::max(dampTiltW_[b], 0.0) * dampX_[b];
                if (w > 0.0)
                {
                    const double g = std::exp(negLambda_[k] * f * w);
                    gain(s, k, g);
                    modeE_[s] *= g * g;
                    gains = true;
                }
                energy[b] += modeE_[s];
            }
        }
    }

    bool moves = false;
    if (cascOn_)
        for (int j = cascLo_; j <= cascHi_; ++j)
        {
            const size_t b = size_t(j);
            const double target = energy[b] > cascThr_[b] ? 1.0 : 0.0;
            double& act = cascAct_[b];
            act += (target - act) * (target > act ? cascAtk_ : cascRel_);
            if (act < 1e-9)
            {
                act = 0.0;
                continue;
            }
            if (! (energy[b] > 0.0))
                continue;
            double shares = 0.0;
            for (int d = 1; d <= cascSpread_ && j + d <= cascHi_; ++d)
                if (weight[size_t(j + d)] > 0.0)
                    shares += kCascadeShare[d];
            if (! (shares > 0.0))
                continue;
            const double f = 1.0 - std::exp(-cascAmount_ * act * dt / cascSpeedS_);
            const double moved = f * energy[b];
            out[b] = f;
            for (int d = 1; d <= cascSpread_ && j + d <= cascHi_; ++d)
                if (weight[size_t(j + d)] > 0.0)
                    in[size_t(j + d)] += moved * kCascadeShare[d] / shares;
            moves = true;
        }
    Component* casc = moves ? cascadeComponent() : nullptr;
    if (casc != nullptr)
        // Sources.
        for (int a = 0; a < na; ++a)
        {
            const size_t s = size_t(a), k = size_t(idx[a]);
            const double f = out[modeBand_[k]];
            if (f > 0.0)
            {
                gain(s, k, std::sqrt(1.0 - f));
                gains = true;
            }
        }
    // Component-modes rendered per sample in this block (onset ramps) end with the gain.
    if (gains)
        for (int q = 0; q < nKinks_; ++q)
        {
            KinkMode& km = kinks_[size_t(q)];
            km.g1 *= static_cast<double>(blkG_[size_t(idx[km.sa])]);
        }
    if (casc == nullptr)
        return;
    // Targets: the cascade component's amplitude in each mode, raised by the mode's share.
    const double twoPi = bake_->twoPi;
    for (int a = 0; a < na; ++a)
    {
        const size_t s = size_t(a), k = size_t(idx[a]);
        const size_t band = modeBand_[k];
        if (! (in[band] > 0.0) || cascW[k] <= 0.0f)
            continue;
        const double y2 = Yr_[s] * Yr_[s] + Yi_[s] * Yi_[s];
        const double d = casc->D[k];
        if (! (y2 > 0.0) || ! (d > 0.0))
            continue;
        const double add = in[band] * static_cast<double>(cascW[k]) / weight[band] / y2; // relative to the oscillator
        const double br = casc->Br[k], bi = casc->Bi[k];
        const double m2 = (br * br + bi * bi) * d * d;
        double dr, di;
        if (m2 > 0.0)
        {
            const double r = std::sqrt(1.0 + add / m2) - 1.0;
            dr = br * r;
            di = bi * r;
        }
        else
        {
            const double phi = int(k) >= nBase_ ? twinRng_.uniform(0.0, twoPi) // a twin (doublets)
                               : isAdded_.empty() || isAdded_[k] == 0 ? rng_.uniform(0.0, twoPi) : addRng_.uniform(0.0, twoPi);
            const double m = std::sqrt(add) / d;
            dr = m * std::cos(phi);
            di = m * std::sin(phi);
        }
        injR_[k] = static_cast<float>(injR_[k] + dr);
        injI_[k] = static_cast<float>(injI_[k] + di);
        injOn_ = true;
        const double g = blkG_[k]; // this block's end amplitude is at the end gain
        A1r_[k] = static_cast<float>(A1r_[k] + g * dr * d);
        A1i_[k] = static_cast<float>(A1i_[k] + g * di * d);
    }
}

// The cascade component, or a new one (empty, decaying with each mode's T60). Without a free
// slot two settled strikes merge (as allocateComponent does at a strike), their own decay
// taken into their amplitudes first so that both refer to the next control point. nullptr
// when none can be freed. Does not allocate.
FastEngine::Component* FastEngine::cascadeComponent() noexcept
{
    if (cascComp_ >= 0)
    {
        Component& c = components_[size_t(cascComp_)];
        if (c.used && c.cascade)
            return &c;
        cascComp_ = -1;
    }
    // The pool's own slots only (MERGE FADE's spares are never chosen), and never a fading pair's merge.
    Component* const pool = components_.data();
    const int slots = poolSlots_;
    Component* slot = nullptr;
    for (int i = 0; i < slots; ++i)
        if (! pool[i].used)
        {
            slot = &pool[i];
            break;
        }
    if (slot == nullptr)
    {
        Component* a = nullptr;
        Component* b = nullptr;
        double best = 1e300;
        for (int i = 0; i < slots; ++i)
            for (int j = i + 1; j < slots; ++j)
            {
                Component& x = pool[i];
                Component& y = pool[j];
                if (x.settled && y.settled && ! x.pending && ! y.pending && ! x.rhoOn && ! y.rhoOn && ! x.fadeIn && ! y.fadeIn &&
                    std::fabs(x.eps - y.eps) < best)
                {
                    best = std::fabs(x.eps - y.eps);
                    a = &x;
                    b = &y;
                }
            }
        if (a == nullptr)
            return nullptr;
        for (Component* x : {a, b})
            for (int o = 0; o < nPad_; o += 4)
            {
                const v4f dk = ld(x->D.data() + o);
                st(x->Br.data() + o, ld(x->Br.data() + o) * dk);
                st(x->Bi.data() + o, ld(x->Bi.data() + o) * dk);
                st(x->D.data() + o, splat(1.0f));
            }
        mergeComponents(*a, *b, false);
        slot = b;
    }
    Component& c = *slot;
    c.used = true;
    c.pending = false;
    c.cascade = true;
    c.rhoOn = false;
    c.rho0 = c.rho1 = 1.0f;
    c.order = ++componentOrder_;
    c.contactStart = sampleNow_;
    c.tStrike = timeBase_ + static_cast<double>(sampleNow_) / sr_;
    c.onsetOn = c.rampOn = c.envOn = c.envShift = c.envRing = false;
    c.npz = nullptr;
    c.settled = true;
    c.eps = std::max(1.0 - oscWash_, 0.0); // wash_damp 1: the mode's own T60
    std::fill(c.epsK.begin(), c.epsK.end(), c.eps);
    std::fill(c.Br.begin(), c.Br.end(), 0.0f);
    std::fill(c.Bi.begin(), c.Bi.end(), 0.0f);
    std::fill(c.D.begin(), c.D.end(), 1.0f);
    setDecayAll(c);
    cascComp_ = static_cast<int>(slot - components_.data());
    return slot;
}

// At a control point: the previous block's cascade changes go into the state. Its gains join
// the segment's product (which a strike's rebase applies); its additions go into the cascade
// component.
void FastEngine::commitBlockGains() noexcept
{
    if (blkGainOn_)
    {
        for (int k = 0; k < n_; ++k)
            if (blkG_[size_t(k)] != 1.0f)
            {
                oscG_[size_t(k)] *= static_cast<double>(blkG_[size_t(k)]);
                blkG_[size_t(k)] = 1.0f;
            }
        blkGainOn_ = false;
        oscGainOn_ = true;
    }
    if (injOn_)
    {
        if (cascComp_ >= 0 && components_[size_t(cascComp_)].used && components_[size_t(cascComp_)].cascade)
        {
            Component& c = components_[size_t(cascComp_)];
            for (int o = 0; o < nPad_; o += 4)
            {
                st(c.Br.data() + o, ld(c.Br.data() + o) + ld(injR_.data() + o));
                st(c.Bi.data() + o, ld(c.Bi.data() + o) + ld(injI_.data() + o));
            }
        }
        std::fill(injR_.begin(), injR_.end(), 0.0f);
        std::fill(injI_.begin(), injI_.end(), 0.0f);
        injOn_ = false;
    }
}

// Energy cascade: a ringing mode can go on receiving energy while its shared oscillator
// falls far below 1 (its own decay over a long segment, the cascade's gains), and so can the
// cascade component's own decay (D). The component's amplitude, relative to both, would then
// outgrow float. Where the oscillator is below 1e-3 its magnitude moves into every
// component's amplitude in that mode and the oscillator returns to 1; where the cascade
// component's D is below 1e-3 it moves into that component's amplitude and D returns to 1.
// What rings does not change. The segment's gain product follows (a strike's re-anchoring
// uses it). At a control point, before the block starts.
void FastEngine::renormOscillators() noexcept
{
    Component* casc = cascComp_ >= 0 && components_[size_t(cascComp_)].used && components_[size_t(cascComp_)].cascade
                          ? &components_[size_t(cascComp_)]
                          : nullptr;
    for (int a = 0; a < nAct_; ++a)
    {
        const size_t s = size_t(a);
        if (casc != nullptr)
        {
            const size_t k = size_t(actIdx_[s]);
            const float d = casc->D[k];
            if (d < 1e-3f)
            {
                casc->Br[k] *= d;
                casc->Bi[k] *= d;
                casc->D[k] = 1.0f;
            }
        }
        const double y2 = Yr_[s] * Yr_[s] + Yi_[s] * Yi_[s];
        if (! (y2 < 1e-6) || ! (y2 > 0.0))
            continue;
        const double g = std::sqrt(y2);
        const size_t k = size_t(actIdx_[s]);
        Yr_[s] /= g;
        Yi_[s] /= g;
        oscG_[k] /= g;
        oscGainOn_ = true;
        const float gf = static_cast<float>(g);
        for (auto& c : components_)
            if (c.used && ! c.pending)
            {
                c.Br[k] *= gf;
                c.Bi[k] *= gf;
                if (c.envOn)
                {
                    c.Er[k] *= gf;
                    c.Ei[k] *= gf;
                }
            }
    }
}

// No cascade changes pending and no gains in the segment (a new segment, or silence).
void FastEngine::clearBlockGains() noexcept
{
    if (blkGainOn_)
        std::fill(blkG_.begin(), blkG_.end(), 1.0f);
    if (oscGainOn_)
        std::fill(oscG_.begin(), oscG_.end(), 1.0);
    if (injOn_)
    {
        std::fill(injR_.begin(), injR_.end(), 0.0f);
        std::fill(injI_.begin(), injI_.end(), 0.0f);
    }
    blkGainOn_ = oscGainOn_ = injOn_ = false;
}

#if CYMBALIS_TUNING
void FastEngine::setTuning(const Tuning& t, const float* modeGains, const DecaySet* decay, const double* gainL,
                           const double* gainR, const double* velw, const double* bloomCoupling) noexcept
{
    const CymbalTuning& c = t.cymbal;
    const size_t n = size_t(n_);
    // Per strike.
    for (size_t s = 0; s < slotTrim_.size() && s < size_t(t.numArticulations); ++s)
    {
        slotTrim_[s] = std::pow(10.0, t.articulations[s].levelDb / 20.0);
        slotCurve_[s] = t.articulations[s];
        float* row = excGain_.data() + s * n;
        if (modeGains != nullptr)
            std::copy(modeGains + s * n, modeGains + (s + 1) * n, row);
        else
            excitationModeGains(t.articulations[s], bake_->freqHz.data(), n_, row);
        excGainOn_[s] = hasBandGains(t.articulations[s]) ? 1 : 0;
        onsetShiftOn_[s] = hasOnsetShift(t.articulations[s]) ? 1 : 0;
        shiftLayers_[s] = hasShiftLayers(t.articulations[s]) ? 1 : 0;
        attackLayers_[s] = hasAttackLayers(t.articulations[s]) ? 1 : 0;
        computeAttack(s);
    }
    // Per-band ring lengths: the new coefficients wait for the next control point
    // (applyDecay). A change of the ring length itself rebuilds the engine (applyTuning), and
    // the new engine has both.
    if (c.ringBand != ringBandNow_ && c.ringLength == ringLengthBuilt_)
    {
        ringBandNow_ = c.ringBand;
        if (envBake_)
            computeEnvRing(); // envelope strikes: from the next strike
        // Each mode's decay rate -ln(1000) / T60 with the new factors.
        auto rates = [&](double* out) {
            tunedT60(c, bake_->pythonT60S.data(), bake_->freqHz.data(), n_, out);
            for (size_t i = 0; i < n; ++i)
                out[i] = -bake_->log1000 / out[i];
        };
        if (sr_ <= 0.0)
            rates(negLambda_.data()); // not prepared: prepare() computes the rest
        else if (decay != nullptr && decay->sampleRate == sr_ && decay->controlBlock == K_ &&
                 decay->negLambda.size() == n && decay->H32r.size() == pendDecay_.H32r.size())
        {
            auto copy = [](const auto& from, auto& to) { std::copy(from.begin(), from.end(), to.begin()); };
            copy(decay->negLambda, pendDecay_.negLambda);
            copy(decay->stepR, pendDecay_.stepR);
            copy(decay->stepI, pendDecay_.stepI);
            copy(decay->oscR, pendDecay_.oscR);
            copy(decay->oscI, pendDecay_.oscI);
            copy(decay->PKr, pendDecay_.PKr);
            copy(decay->PKi, pendDecay_.PKi);
            copy(decay->Hr, pendDecay_.Hr);
            copy(decay->Hi, pendDecay_.Hi);
            copy(decay->H32r, pendDecay_.H32r);
            copy(decay->H32i, pendDecay_.H32i);
            decayPending_ = true;
        }
        else
        {
            // Not computed for this rate: here (no allocation, the sizes are prepare()'s).
            rates(pendDecay_.negLambda.data());
            computeDecay(*bake_, sr_, K_, oscWash_, pendDecay_.negLambda.data(), force_, contactLen_, pendDecay_);
            decayPending_ = true;
        }
    }
    if (c.edgeRemapExponent != remapExp_ && c.edgeRemapExponent > 0.0)
    {
        remapExp_ = c.edgeRemapExponent;
        if (! remapTable_.empty())
            computeRemapTable();
    }
    if (c.tauRefMs != params_.tauRefMs && c.tauRefMs > 0.0)
    {
        params_.tauRefMs = c.tauRefMs;
        computeHertzRef();
    }
    envWindowS_ = c.edgeEnvWindowS;
    envRingKeepS_ = std::max(c.edgeRingKeepMs, 0.0) * 1e-3; // from the next strike
    frameRestart_ = c.frameDecayRestart;
    envOn_ = envBake_ && c.edgeEnvelope; // from the next strike
    hitVar_ = c.hitVariation;               // HIT VARIATION, from the next strike
    zeroStart_ = c.zeroStart;               // ZERO START (a test), from the next strike
    mergeFade_ = c.mergeFade;               // MERGE FADE (a test), from the next merge
    hitPosSpread_ = c.hitPositionSpread;
    hitVelSpread_ = c.hitVelocitySpreadPct * 0.01;
    hhTipOpenLevel_ = c.hhTipOpenLevel * 0.01; // the hi-hat's tip and ring floor, from the next strike
    hhTipOpenTickDb_ = c.hhTipOpenTickDb;
    hhRingFloor_ = c.hhRingFloor * 0.01;
    hhFreeRing_ = c.hhFreeRing; // FREE RING and TIP MODES from the next strike
    hhTipModesDb_ = c.hhTipModesDb;
    hhSplashWindowS_ = c.hhSplashWindowMs * 1e-3; // SPLASH WINDOW and REOPEN from the next FOOT
    hhSplashReopen_ = c.hhSplashReopen * 0.01;
    if (c.hhMaxOpen * 0.01 != hhMaxOpen_)
    {
        // MAX OPEN: the pedal moves to where it asks for at the new scale.
        hhMaxOpen_ = c.hhMaxOpen * 0.01;
        if (hihat_)
            setPedal(pedalRaw_);
    }
    // EDGE VOICE FROM BOW: the table computed off the audio thread for this value, from the
    // next strike (a strike takes its coupling at the strike).
    if (velw != nullptr && ! velw_.empty() && c.edgeVoiceFromBow != voicePercent_)
    {
        std::copy(velw, velw + velw_.size(), velw_.begin());
        voicePercent_ = c.edgeVoiceFromBow;
    }
    params_.edgeWanderDepth = c.edgeWanderDepth;
    params_.edgeWanderRate = c.edgeWanderRate;
    // SHARED BLOOM: from the next strike; off, a merge asked for is dropped (strikes already in a
    // bloom finish it). Its coupling table for these values, while it is on (only a merge reads
    // it, and every hand-over carries it): from the writer, else computed here.
    bloomOn_ = bloomReady_ && c.edgeSharedBloom;
    if (! bloomOn_)
        bloomPendingT_ = -1.0;
    if (bloomOn_)
    {
        // The edge tail's part (decision 29): the coarse pass's table again when it changed.
        const bool tailNew = bloomTailG_ > 0 && (bloomCoupling == nullptr ||
                                                 ! std::equal(bloomCoup_.begin() + std::ptrdiff_t(bloomCoupN_), bloomCoup_.end(),
                                                              bloomCoupling + bloomCoupN_));
        if (bloomCoupling != nullptr)
            std::copy(bloomCoupling, bloomCoupling + bloomCoup_.size(), bloomCoup_.begin());
        else
            bloomCouplingInto(*bake_, t, velw_.data(), bloomCoup_.data(), bloomScrD_.data(), bloomScrF_.data());
        for (size_t k = 0; k < bloomCoupN_; ++k)
            bloomCoupLin_[k] = std::exp(bloomCoup_[k]);
        if (tailNew)
            bloomTailFold();
    }

    // LF and MF accumulators (their scales are smoothed towards the new targets).
    const bool lfCut = c.lfCutoffHz != params_.lfCutoffHz;
    const bool mfBand = c.mfLoHz != params_.mfLoHz || c.mfHiHz != params_.mfHiHz;
    params_.lfDepth = c.lfDepth;
    params_.lfTau = c.lfTau;
    params_.lfMin = c.lfMin;
    params_.lfMax = c.lfMax;
    params_.lfCutoffHz = c.lfCutoffHz;
    params_.lfWBow = c.lfWBow;
    params_.lfWEdge = c.lfWEdge;
    params_.lfWBell = c.lfWBell;
    params_.lfWanderRateBoost = c.lfWanderRateBoost;
    params_.mfDepth = c.mfDepth;
    params_.mfTau = c.mfTau;
    params_.mfMin = c.mfMin;
    params_.mfMax = c.mfMax;
    params_.mfWBow = c.mfWBow;
    params_.mfWEdge = c.mfWEdge;
    params_.mfWBell = c.mfWBell;
    params_.mfLoHz = c.mfLoHz;
    params_.mfHiHz = c.mfHiHz;
    lfOn_ = params_.lfDepth > 0.0;
    mfOn_ = params_.mfDepth > 0.0;
    if (lfCut)
        computeLfWeights();
    if (mfBand)
        computeMfWeights();
    contactRot_ = contactRot_ || lfOn_ || mfOn_;
    if (freeStarted_)
        updateGainBounds();

    // Wander depth and rate: at the next control point.
    if (c.wanderDepth != params_.wanderDepth || c.wanderRateHz != params_.wanderRateHz)
    {
        wanderPending_ = true;
        pendingWanderDepth_ = c.wanderDepth;
        pendingWanderRateHz_ = c.wanderRateHz;
    }

    outGainTarget_ = std::pow(10.0, c.outputGainDb / 20.0);

    // Output gains (stereo): new ones go to the next control point of the free phase and are
    // ramped over its block; while nothing rings they apply at once.
    {
        const double* L = gainL != nullptr ? gainL : bake_->gainL.data();
        const double* R = gainR != nullptr ? gainR : bake_->gainR.data();
        const auto& toL = gainPending_ ? pendL_ : gainRamp_ ? rampL_ : gainL_;
        const auto& toR = gainPending_ ? pendR_ : gainRamp_ ? rampR_ : gainR_;
        if (! std::equal(toL.begin(), toL.end(), L) || ! std::equal(toR.begin(), toR.end(), R))
        {
            if (! isPrepared() || isSilent())
            {
                std::copy(L, L + n, gainL_.begin());
                std::copy(R, R + n, gainR_.begin());
                gainPending_ = gainRamp_ = false;
                std::fill(dpl32_.begin(), dpl32_.end(), 0.0f);
                std::fill(dpr32_.begin(), dpr32_.end(), 0.0f);
            }
            else
            {
                std::copy(L, L + n, pendL_.begin());
                std::copy(R, R + n, pendR_.begin());
                gainPending_ = true;
            }
        }
    }
    // Right-channel high-pass: to the new settings over kHpRampS.
    if (c.highPassOn != hpOn_ || c.highPassHz != hpHz_)
    {
        hpOn_ = c.highPassOn;
        hpHz_ = c.highPassHz;
        if (isPrepared())
            startHighPassRamp();
        else
            hpMix_ = hpOn_ ? 1.0 : 0.0; // prepare() computes the coefficients
    }

    // Energy cascade and loud-band damping from the next control point, re-hit damping from
    // the next strike. Their thresholds follow the BOW articulation's values set above.
    setMechanisms(c);
}
#endif

void FastEngine::continueFrom(const FastEngine& previous) noexcept
{
    timeBase_ = previous.timeSeconds();
    clock_ = 0;
    sampleNow_ = 0;
    baseSample_ = 0;
}

bool FastEngine::isSilent() const noexcept
{
    if (nAct_ != 0 || activeContacts_ != 0 || stickActive_ != 0)
        return false;
    for (const auto& c : components_)
        if (c.used)
            return false;
    return true;
}


// Draws up to `count` more of the next strike's phases (from where rng_ is now, starting over
// if rng_ has moved since) and evaluates their cos and sin, as strike() would.
bool FastEngine::twinFactors(double k) noexcept
{
    if (twinParent_.empty() || ! (k > 0.0))
        return false;
    for (size_t t = 0; t < twinRatio_.size(); ++t)
    {
        const double r = std::min(twinRatio_[t] * k / 100.0, 1.0);
        const double norm = 1.0 / std::sqrt(1.0 + r * r);
        twinC_[t] = norm;
        twinS_[t] = r * norm;
    }
    return true;
}

// The cascade's weights (cascWEff_) at DOUBLETS k: each parent keeps 1 / (1 + r_k^2) of its weight and its
// twin takes r_k^2 / (1 + r_k^2) (energy shares); at k = 0 the bake's modes' own and none for the twins.
void FastEngine::setCascadeTwins(double k) noexcept
{
    if (twinParent_.empty() || k == cascWK_)
        return;
    cascWK_ = k;
    std::copy(cascW_.begin(), cascW_.begin() + nBase_, cascWEff_.begin());
    for (size_t t = 0; t < twinParent_.size(); ++t)
    {
        const size_t p = size_t(twinParent_[t]), i = size_t(nBase_) + t;
        if (k > 0.0)
        {
            const double r = std::min(twinRatio_[t] * k / 100.0, 1.0);
            const double c2 = 1.0 / (1.0 + r * r);
            cascWEff_[p] = static_cast<float>(static_cast<double>(cascW_[p]) * c2);
            cascWEff_[i] = static_cast<float>(static_cast<double>(cascW_[p]) * r * r * c2);
        }
        else
            cascWEff_[i] = 0.0f;
    }
}

void FastEngine::drawPhasesAhead(int count) noexcept
{
    if (! drawIdx_.empty())
    {
        // With added modes: in draw order (the own modes, then the added ones), each phase to
        // its mode.
        if (!(rng_ == aheadFrom_) || !(addRng_ == aheadAddFrom_) || aheadDone_ == 0)
        {
            aheadFrom_ = rng_;
            aheadRng_ = rng_;
            aheadAddFrom_ = addRng_;
            aheadAddRng_ = addRng_;
            aheadDone_ = 0;
        }
        const BakeData& b = *bake_;
        const double range = b.phaseHigh - b.phaseLow;
        const int end = std::min(nBase_, aheadDone_ + count); // the bake's modes (twins: twinRng_ at the strike)
        for (int i = aheadDone_; i < end; ++i)
            drawPhase_[size_t(i)] = (i < ownModes_ ? aheadRng_ : aheadAddRng_).uniform(b.phaseLow, range);
        vecmath::sinCosArray(drawPhase_.data() + aheadDone_, drawSin_.data() + aheadDone_, drawCos_.data() + aheadDone_,
                             end - aheadDone_);
        for (int i = aheadDone_; i < end; ++i)
        {
            const size_t k = size_t(drawIdx_[size_t(i)]);
            scratchPhase_[k] = drawPhase_[size_t(i)];
            phaseSin_[k] = drawSin_[size_t(i)];
            phaseCos_[k] = drawCos_[size_t(i)];
        }
        aheadDone_ = end;
        return;
    }
    if (!(rng_ == aheadFrom_) || aheadDone_ == 0)
    {
        aheadFrom_ = rng_;
        aheadRng_ = rng_;
        aheadDone_ = 0;
    }
    const BakeData& b = *bake_;
    const double range = b.phaseHigh - b.phaseLow;
    const int end = std::min(nBase_, aheadDone_ + count); // the bake's modes (twins: twinRng_ at the strike)
    for (int i = aheadDone_; i < end; ++i)
        scratchPhase_[size_t(i)] = aheadRng_.uniform(b.phaseLow, range);
    vecmath::sinCosArray(scratchPhase_.data() + aheadDone_, phaseSin_.data() + aheadDone_,
                         phaseCos_.data() + aheadDone_, end - aheadDone_);
    aheadDone_ = end;
}

double FastEngine::drawPhase(int draw) noexcept
{
    const BakeData& b = *bake_;
    return (draw < ownModes_ ? rng_ : addRng_).uniform(b.phaseLow, b.phaseHigh - b.phaseLow);
}

// HIT VARIATION (docs/TUNING.md): this strike's position p moves to p + U(-s, s), mirrored at
// 0 and 1 (below 0: -p'; above 1: 2 - p') and kept on its side of 0.45, the edge fraction's 0.1
// (p >= 0.45: at least 0.45; below: under it), so a bow strike never takes the edge's paths nor
// the reverse. Its velocity v becomes v (1 + U(-d, d)), at most 1. Two draws from hitRng_.
void FastEngine::varyHit(double& position, double& velocity) noexcept
{
    const double du = 2.0 * hitRng_.nextDouble() - 1.0;
    const double dv = 2.0 * hitRng_.nextDouble() - 1.0;
    double q = position + du * hitPosSpread_;
    if (q < 0.0)
        q = -q;
    if (q > 1.0)
        q = 2.0 - q;
    position = position >= 0.45 ? std::max(q, 0.45) : std::min(q, std::nextafter(0.45, 0.0));
    if (velocity > 0.0)
        velocity = std::min(velocity * (1.0 + dv * hitVelSpread_), 1.0);
}

// ZERO START (docs/TUNING.md; a test, docs/PORT_MAP.md "ZERO START"): this strike's phase of every mode, in
// phaseCos_ and phaseSin_, moved to where the mode's output at the strike sample is zero, so the strike never makes
// the output jump. A strike's coupling c reaches the output at its first sample as Re(c u) per mode: in the contact
// phase u = gain x exp(i W) (renderContactRotated; 1 without the cymbal-wide factors, where W is 0), in a free start
// at the strike the oscillator starts at exp(i W) and every factor on the components is real (ramp, onset gains,
// band envelope, LF/MF gain, re-hit damping, output gains); W is the mode's wander phase there, which
// cymbalWideAtStrike has just brought to the strike. Re(c exp(i W)) = 0 at phase s pi/2 - W: (cos, sin) = s (sin W,
// cos W). The polarity s is the side the drawn phase's sine is on, so every stream draws as before and each mode's
// sign still varies from strike to strike. Called after the strike's phases are drawn (the NPZ second set too) and
// cymbalWideAtStrike, before its coupling.
void FastEngine::zeroStartPhases() noexcept
{
    const size_t n = size_t(n_);
    vecmath::sinCosArray(W_.data(), zsSin_.data(), zsCos_.data(), n_);
    for (size_t i = 0; i < n; ++i)
    {
        const double s = phaseSin_[i] < 0.0 ? -1.0 : 1.0;
        if (W_[i] == 0.0)
        {
            phaseCos_[i] = 0.0; // exactly: the mode's real part, the whole of its output, starts at 0
            phaseSin_[i] = s;
        }
        else
        {
            phaseCos_[i] = s * zsSin_[i];
            phaseSin_[i] = s * zsCos_[i];
        }
    }
}

void FastEngine::strike(int slotIndex, double velocity, double position) noexcept
{
    if (!isPrepared() || slotIndex < 0 || slotIndex >= numSlots()) return;
    if (hihat_)
    {
        strikeHiHat(slotIndex, velocity, position);
        return;
    }
    if (fadeAt_ >= 0)
        cancelFade(); // MERGE FADE: a strike before the fade has run its course ends it (as without it)
    CYM_PROF_BEGIN(strike);
    if (hitVar_)
        varyHit(position, velocity); // every use of the strike's position and velocity below takes these
    const SlotData& s = bake_->slots[size_t(slotIndex)];
    const BakeData& b = *bake_;
    const EngineParams& p = params_;
    const size_t n = size_t(n_);
    sampleNow_ = static_cast<int64_t>(clock_);

    CYM_PROF_BEGIN(strikeRebase);
    if (gainRamp_)
        interruptGainRamp();
    if (freeStarted_)
        rebaseComponents();
    CYM_PROF_END(strikeRebase);
    const double strikeTime = timeSeconds();
    CYM_PROF_BEGIN(strikeCymbalWide);
    cymbalWideAtStrike(strikeTime);
    wanderAll_ = true; // from here on every mode's wander phase steps (decision 32)
    CYM_PROF_END(strikeCymbalWide);
    // SHARED BLOOM (with EDGE ONSET ENVELOPE on): what rings before this strike adds its own.
    const bool bloomAt = bloomOn_ && envOn_;
    double bloomNow = 0.0;
    if (bloomAt)
        for (int band = 0; band < envBands_; ++band)
            for (int k = bandStart_[size_t(band)]; k < bandEnd_[size_t(band)]; ++k)
                bloomNow += zr_[size_t(k)] * zr_[size_t(k)] + zi_[size_t(k)] * zi_[size_t(k)];

    CYM_PROF_BEGIN(strikePhases);
    const double range = b.phaseHigh - b.phaseLow;
    drawPhasesAhead(n_); // the rest of them, if they are still the next in the sequence
    rng_ = aheadRng_;
    if (! drawIdx_.empty())
        addRng_ = aheadAddRng_;
    aheadDone_ = 0;
    // Doublets: this articulation's twin factors (none at 0 %), the twins' phases from their own stream,
    // and the cascade's weights at its value.
    const double twinK = slotCurve_[size_t(slotIndex)].doubletsPct;
    const bool twins = twinFactors(twinK);
    const size_t nb = size_t(nBase_);
    // Every strike draws the twins' phases (by rising frequency, as the test bakes' added modes drew them),
    // so their sequence does not depend on which strikes play them; at 0 % they carry nothing.
    auto drawTwinPhases = [&] {
        const size_t nt = twinParent_.size();
        for (size_t d = 0; d < nt; ++d)
            scratchPhase_[nb + size_t(twinDrawOrder_[d])] = twinRng_.uniform(b.phaseLow, range);
        vecmath::sinCosArray(scratchPhase_.data() + nb, phaseSin_.data() + nb, phaseCos_.data() + nb, static_cast<int>(nt));
    };
    if (! twinParent_.empty())
        drawTwinPhases();
    if (! twinParent_.empty())
        setCascadeTwins(twinK);
    CYM_PROF_END(strikePhases);

    CYM_PROF_BEGIN(strikeVelocity);
    const double v = clamp01(velocity);
    if (s.hasBowVp)
        velocityParticipation(s.bowVp, v, scratchVel_.data());
    else
        hertzVelocity(velocity, scratchVel_.data()); // line 979
    CYM_PROF_END(strikeVelocity);

    CYM_PROF_BEGIN(strikePosition);
    const double pos = clamp01(position);
    const double edgeFrac = clamp01(1.0 - pos / 0.5);
    if (pos <= 0.5)
    {
        const double tBlend = pos / 0.5;
        for (size_t i = 0; i < n; ++i)
            scratchPosW_[i] = b.edgeWeight[i] + tBlend * (1.0 - b.edgeWeight[i]);
    }
    else
    {
        const double bellFrac = clamp01((pos - 0.5) / 0.5);
        for (size_t i = 0; i < n; ++i)
            scratchPosW_[i] = (1.0 - bellFrac) * 1.0 + bellFrac * b.bellWeight[i];
    }
    if (pos > 0.5 && s.hasBellVp)
    {
        CYM_PROF_BEGIN(strikeVelocity); // the bell blend, counted with the velocity law
        const double bellFracV = clamp01((pos - 0.5) / 0.5);
        velocityParticipation(s.bellVp, v, scratchBellVel_.data());
        for (size_t i = 0; i < n; ++i)
            scratchVel_[i] = (1.0 - bellFracV) * scratchVel_[i] + bellFracV * scratchBellVel_[i];
        CYM_PROF_END(strikeVelocity);
    }
    if (s.edgeLevelBoost > 1.0 && edgeFrac > 0.0)
    {
        const double g = 1.0 + (s.edgeLevelBoost - 1.0) * velocity * edgeFrac;
        for (size_t i = 0; i < n; ++i)
            scratchPosW_[i] = scratchPosW_[i] * g;
    }
    CYM_PROF_END(strikePosition);

    // The slot's calibration level, its level trim and its velocity curve (docs/TUNING.md)
    // scale its own strike.
    const double curveDb = velocityCurveDb(slotCurve_[size_t(slotIndex)], velocity);
    const double calib =
        s.calibScalar * slotTrim_[size_t(slotIndex)] * (curveDb != 0.0 ? std::pow(10.0, curveDb / 20.0) : 1.0);
    CYM_PROF_BEGIN(strikeAlloc);
    Component& comp = allocateComponent();
    comp.used = true;
    comp.cascade = false;
    comp.rhoOn = false;
    comp.rho0 = comp.rho1 = 1.0f;
    comp.fadeIn = comp.fadeOut = false;
    CYM_PROF_END(strikeAlloc);
    CYM_PROF_BEGIN(strikeRehit);
    startRehit(comp, slotIndex, velocity);
    CYM_PROF_END(strikeRehit);
    comp.order = ++componentOrder_;
    comp.contactStart = sampleNow_;
    CYM_PROF_BEGIN(strikeContact);
    Contact* contact = nullptr;
    if (p.contactPermode)
    {
        if (activeContacts_ == kMaxContacts)
        {
            CYM_PROF_COUNT(contactFlush);
            // Pool full: the oldest contact's remaining force goes in at once.
            Contact& old = contactPool_[0];
            const size_t len = size_t(contactLen_);
            for (size_t i = 0; i < n; ++i)
            {
                double rest = 0.0;
                for (size_t k = size_t(old.k); k < len; ++k)
                    rest += force_[k * n + i];
                zr_[i] += rest * old.cr[i];
                zi_[i] += rest * old.ci[i];
            }
            std::rotate(contactPool_.begin(), contactPool_.begin() + 1, contactPool_.begin() + activeContacts_);
            --activeContacts_;
        }
        contact = &contactPool_[size_t(activeContacts_++)];
        contact->k = 0;
    }
    comp.pending = contact != nullptr;
    CYM_PROF_END(strikeContact);
    // Lines 1043-1061: an edge strike of a preset with NPZ data takes its coupling from the
    // velw tables, with a second set of random phases (Python draws both). Decision 25: a strike
    // that is not an edge strike (edge fraction 0.1 or less) on a slot with its own envelope
    // data does exactly the same with that data; the edge's data stays the edge strikes'.
    const EdgeNpz* slotZ = edgeFrac > 0.1 ? nullptr : slotNpz_[size_t(slotIndex)];
    const bool npzEdge = b.edgeNpz.present && edgeFrac > 0.1 && b.edgeNpz.useVelw;
    const bool npzSlot = slotZ != nullptr && slotZ->useVelw;
    double npzLevel = 0.0;
    if (npzEdge || npzSlot)
    {
        CYM_PROF_BEGIN(strikeNpz);
        if (npzEdge)
            npzCoupling(b.edgeNpz, velw_.data(), remapTable_.data(), remapExp_, velocity, scratchBellVel_.data());
        else
            npzCoupling(*slotZ, slotZ->velw.data(), slotRemap_[size_t(slotIndex)].data(), slotZ->remapExponent, velocity,
                        scratchBellVel_.data());
        npzLevel = numpyScalarPower(velocity, (npzEdge ? b.edgeNpz : *slotZ).levelVelGainPower);
        // A slot's level per velocity (decision 25), on top of the level law at the same velocity.
        if (npzSlot && ! slotZ->levelTableV.empty())
        {
            const auto& tv = slotZ->levelTableV;
            const auto& td = slotZ->levelTableDb;
            double db = td.front();
            if (velocity >= tv.back())
                db = td.back();
            else if (velocity > tv.front())
            {
                size_t k = 1;
                while (velocity > tv[k])
                    ++k;
                db = td[k - 1] + (td[k] - td[k - 1]) * (velocity - tv[k - 1]) / (tv[k] - tv[k - 1]);
            }
            npzLevel *= std::pow(10.0, db / 20.0);
        }
        if (drawIdx_.empty())
            for (size_t i = 0; i < nb; ++i)
                scratchPhase_[i] = rng_.uniform(b.phaseLow, range);
        else // the own modes from rng_, then the added ones from addRng_ (drawPhasesAhead)
            for (int d = 0; d < nBase_; ++d)
                scratchPhase_[size_t(drawIdx_[size_t(d)])] = drawPhase(d);
        vecmath::sinCosArray(scratchPhase_.data(), phaseSin_.data(), phaseCos_.data(), nBase_);
        if (! twinParent_.empty()) // the twins' second set, from their own stream
            drawTwinPhases();
        CYM_PROF_END(strikeNpz);
    }
    if (zeroStart_)
        zeroStartPhases(); // ZERO START (a test): every path's phases, the NPZ second set too
    CYM_PROF_BEGIN(strikeCoupling);
    // This articulation's excitation band gains (docs/TUNING.md) scale the energy the strike
    // puts into each mode, whatever the coupling path.
    const float* excGain = excGainOn_[size_t(slotIndex)] != 0 ? excGain_.data() + size_t(slotIndex) * n : nullptr;
    // Brightness vs velocity (docs/TUNING.md; live-engine decision 26): a tilt per octave around
    // 1 kHz, as a gain per mode (brightnessGainLn: below velocity 0.3 the tilt beyond its 0.3
    // value only cuts).
    const bool tilt = brightnessGainLn(slotCurve_[size_t(slotIndex)], velocity, logF1k_.data(), n_, vmArg_.data());
    if (tilt)
        vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
    for (size_t i = 0; i < nb; ++i) // the bake's modes
    {
        double m = npzEdge || npzSlot ? scratchBellVel_[i] * npzLevel
                                      : (b.excNorm[i] * numpyScalarPower(scratchVel_[i], s.velGainPower)) * scratchPosW_[i];
        if (excGain != nullptr)
            m *= static_cast<double>(excGain[i]);
        if (tilt)
            m *= vmExp_[i];
        if (twins) // a parent keeps 1 / sqrt(1 + r_k^2) of it; its twin takes r_k / sqrt(1 + r_k^2) of it (below)
            if (const int tw = twinOf_[i]; tw >= 0)
            {
                twinM_[size_t(tw)] = m;
                m *= twinC_[size_t(tw)];
            }
        const double cr = (m * phaseCos_[i]) * calib;
        const double ci = (m * phaseSin_[i]) * calib;
        comp.Br[i] = static_cast<float>(cr); // the coupling until its contact ends (startFreePhase)
        comp.Bi[i] = static_cast<float>(ci);
        if (contact != nullptr)
        {
            contact->cr[i] = cr;
            contact->ci[i] = ci;
        }
        else
        {
            zr_[i] += cr; // line 1065: instantaneous injection
            zi_[i] += ci;
        }
    }
    // The twins (doublets): their parent's magnitude times r_k / sqrt(1 + r_k^2), with phases of their own;
    // nothing at 0 %.
    for (size_t t = 0; t < twinParent_.size(); ++t)
    {
        const size_t i = nb + t;
        const double m = twins ? twinM_[t] * twinS_[t] : 0.0;
        const double cr = (m * phaseCos_[i]) * calib;
        const double ci = (m * phaseSin_[i]) * calib;
        comp.Br[i] = static_cast<float>(cr);
        comp.Bi[i] = static_cast<float>(ci);
        if (contact != nullptr)
        {
            contact->cr[i] = cr;
            contact->ci[i] = ci;
        }
        else
        {
            zr_[i] += cr;
            zi_[i] += ci;
        }
    }
    CYM_PROF_END(strikeCoupling);
    // Lines 1114-1125: this strike sets the wander depth and rate scales. The wander phase is
    // integrated, so the change does not make it jump.
    wanderScale_ = 1.0 + velocity * edgeFrac * p.edgeWanderDepth;
    edgeRateScale_ = std::max(1.0 + velocity * edgeFrac * p.edgeWanderRate, 0.1);

    // Lines 1127-1130: this strike's velocity-dependent decay, T60 / wash_damp. It applies
    // to this strike's energy only, relative to the shared oscillator's T60 / 0.3.
    CYM_PROF_BEGIN(strikeDecay);
    const double washDamp = std::max(kWashDampFloor, 1.0 + p.velLenTilt * (velocity - p.velLenTiltRef));
    comp.eps = std::max(washDamp - oscWash_, 0.0); // 0 only for a velocity outside 0..1
    for (size_t i = 0; i < n; ++i)
        comp.epsK[i] = comp.eps;
    if (!comp.pending)
        setDecayAll(comp); // without a contact phase the decay starts now
    CYM_PROF_END(strikeDecay);

    ++strikesApplied_;
    lastSlot_ = slotIndex;
    const double rawPos = position;
    comp.tStrike = strikeTime;

    // render() lines 621-650: this strike's onset ramp (pk_t blended by edge_frac, with the
    // velocity tilt); its attack band gains below.
    comp.rampOn = false;
    comp.onsetOn = false;
    comp.ptMax = 0.0;
    comp.gm1Max = 0.0;
    // Lines 690-694 and 869-894: with an NPZ band envelope an edge strike's level follows
    // the envelope for its onset window, and the onset ramp does not apply (line 896).
    comp.envOn = envOn_ && edgeFrac > 0.1;
    comp.envWindow = envWindowS_;
    comp.frameRestart = frameRestart_;
    comp.npz = comp.envOn ? &b.edgeNpz : nullptr;
    comp.tailOn = false; // the edge tail: startEnvelope, on edge_npz
    // Decision 25: on a slot with its own envelope data, its band envelope, window and
    // frame-decay restart (the edge's Tuning values act on the edge's data only).
    if (slotZ != nullptr && slotZ->envelopeActive)
    {
        comp.envOn = true;
        comp.envWindow = slotZ->onsetS;
        comp.frameRestart = slotZ->frameDecayRestart;
        comp.npz = slotZ;
    }
    // The ring length on its envelope, kept with the strike (a later change applies from the
    // next strike); a factor above 1 lengthens the window with it (docs/TUNING.md).
    comp.envRing = comp.envOn && envRingOn_;
    if (comp.envOn)
    {
        CYM_PROF_BEGIN(strikeEnvelope);
        startEnvelope(comp, velocity);
        if (comp.envRing)
        {
            std::copy(envRingInv_.begin(), envRingInv_.end(), comp.envRingInv.begin());
            comp.envKeep = envRingKeepS_;
            comp.envWindow = comp.envWindow * envWindowStretch_;
        }
        CYM_PROF_END(strikeEnvelope);
    }
    CYM_PROF_BEGIN(strikeOnsetShift);
    // This articulation's onset shift (docs/TUNING.md), kept with the strike: a later change
    // applies from the next strike.
    const ArticulationTuning& art = slotCurve_[size_t(slotIndex)];
    const bool shift = onsetShiftOn_[size_t(slotIndex)] != 0;
    // Its velocity layers: with SOFT and HARD layers that differ, each band's delay and speed
    // at this strike's velocity; else the articulation's own values.
    const double* dly = art.delayMs.data();
    const double* spd = art.speed.data();
    if (shift && shiftLayers_[size_t(slotIndex)] != 0)
    {
        layeredShift(art, onsetLayerT(velocity), strikeDelay_.data(), strikeSpeed_.data());
        dly = strikeDelay_.data();
        spd = strikeSpeed_.data();
    }
    comp.envShift = comp.envOn && shift;
    if (comp.envShift)
        for (size_t j = 0; j < size_t(kExcitationBands); ++j)
        {
            comp.envDelay[j] = static_cast<float>(dly[j] * 1e-3);
            comp.envSpeed[j] = static_cast<float>(spd[j]);
        }
    CYM_PROF_END(strikeOnsetShift);
    CYM_PROF_BEGIN(strikeRamp);
    if (p.bandEnvOnset)
    {
        const double ef = clamp01(1.0 - rawPos / 0.5);
        if (!b.pkTEdgeByVel.empty())
        {
            // Bettis format (lines 628-631): the edge pk_t interpolated by velocity per mode.
            const int nv = static_cast<int>(b.pkTEdgeVelocities.size());
            for (size_t i = 0; i < n; ++i)
                scratchPkT_[i] = ef * numpyInterp(velocity, b.pkTEdgeVelocities.data(), b.pkTEdgeByVel.data() + i,
                                                  nv, n_) +
                                 (1.0 - ef) * b.pkTBow[i];
        }
        else
            for (size_t i = 0; i < n; ++i)
                scratchPkT_[i] = ef * b.pkTEdge[i] + (1.0 - ef) * b.pkTBow[i];
        if (p.velTilt && ef > 1e-3)
        {
            const int nv = static_cast<int>(b.velTiltVelocities.size());
            const int nb = b.velTiltBands;
            for (int band = 0; band < nb; ++band)
            {
                const double frac =
                    numpyInterp(velocity, b.velTiltVelocities.data(), b.velTiltFractions.data() + band, nv, nb);
                const double ref = b.velTiltReference[size_t(band)];
                const double ratio = ref > 1e-9 ? frac / ref : 1.0;
                scratchBandScale_[size_t(band)] = 1.0 / std::sqrt(std::max(ratio, 0.01));
            }
            for (size_t i = 0; i < n; ++i)
            {
                double sm = scratchBandScale_[size_t(b.velTiltModeBand[i])];
                sm = 1.0 + ef * (sm - 1.0);
                scratchPkT_[i] = scratchPkT_[i] * sm;
            }
        }
        // Lines 848-851: the onset ramp runs for strikes towards the edge. The articulation's
        // onset shift moves each mode's peak time to peak / speed + delay, never below 0. A
        // strike without a ramp has peak time 0, so there a delay brings the band in over
        // the delay and the speed has nothing to act on.
        const bool baseRamp = ef > 0.1 && !comp.envOn;
        comp.rampOn = baseRamp || (shift && !comp.envOn);
        if (comp.rampOn)
            for (size_t i = 0; i < n; ++i)
            {
                // ramp = clamp(bf + (1 - bf) * te / pt, 0, 1) (lines 896-901); 1 without a peak time
                double pt = baseRamp && scratchPkT_[i] > 0.001 ? scratchPkT_[i] : 0.0;
                if (shift)
                {
                    const size_t j = modeBand_[i];
                    pt = pt / spd[j] + dly[j] * 1e-3;
                    pt = pt > 0.001 ? pt : 0.0;
                }
                comp.pt[i] = pt;
                comp.rc0[i] = pt > 0.0 ? static_cast<float>(p.birthFrac) : 1.0f;
                comp.rsl[i] = pt > 0.0 ? static_cast<float>((1.0 - p.birthFrac) / pt) : 0.0f;
                comp.ptMax = std::max(comp.ptMax, pt);
            }
        if (comp.rampOn && !baseRamp && comp.ptMax <= 0.0)
            comp.rampOn = false; // the shift leaves every peak at 0: no ramp
    }
    CYM_PROF_END(strikeRamp);
    CYM_PROF_BEGIN(strikeAttack);
    // Attack band gains (docs/TUNING.md): this articulation's gain per band at the strike,
    // fading to 0 dB with its attack time (lines 902-913: Nova's onset gains are these). As
    // in Python they do not apply to a bow or bell strike blended to the edge (edge fraction
    // 0.9 or more); an edge articulation's apply at the edge.
    {
        const size_t slot = size_t(slotIndex);
        const double ef = clamp01(1.0 - rawPos / 0.5);
        // Its velocity layers: with SOFT and HARD layers that differ, each band's gain at this
        // strike's velocity (as computeAttack); else the slot's.
        const double* gm1 = attackGm1_.data() + slot * size_t(kExcitationBands);
        double gm1Max = attackGm1Max_[slot];
        bool on = attackOn_[slot] != 0;
        if (attackLayers_[slot] != 0)
        {
            layeredAttack(art, onsetLayerT(velocity), strikeAttackDb_.data());
            gm1Max = 0.0;
            for (size_t j = 0; j < size_t(kExcitationBands); ++j)
            {
                const double g = std::pow(10.0, strikeAttackDb_[j] / 20.0);
                strikeGm1_[j] = std::fabs(g - 1.0) > 1e-3 ? g - 1.0 : 0.0;
                if (bandHasModes_[j])
                    gm1Max = std::max(gm1Max, std::fabs(strikeGm1_[j]));
            }
            gm1 = strikeGm1_.data();
            on = gm1Max > 0.0;
        }
        comp.onsetOn = on && (ef < 0.9 || s.position <= 0.25);
        if (comp.onsetOn)
        {
            comp.onsetTau = attackTauS_[slot];
            for (size_t i = 0; i < n; ++i)
                comp.gm1[i] = static_cast<float>(gm1[modeBand_[i]]);
            comp.gm1Max = gm1Max;
        }
    }
    CYM_PROF_END(strikeAttack);
    // An NPZ envelope strike with a contact phase plays its contact at its envelope level, as its
    // free phase will play it (docs/PORT_MAP.md, "An envelope strike's contact plays at its
    // envelope level"); its own coupling (Br, Bi) stays as it is.
    comp.bloomJoined = comp.bPlain = false;
    if (bloomAt)
    {
        CYM_PROF_BEGIN(bloomStrike);
        bloomStrike(comp, slotIndex, strikeTime, rawPos, bloomNow);
        CYM_PROF_END(bloomStrike);
    }
    if (comp.envOn && contact != nullptr)
        contactAtEnvelope(comp, *contact);
    comp.settled = !comp.rampOn && !comp.onsetOn && !comp.envOn;
#if CYMBALIS_TUNING
    CYM_PROF_BEGIN(strikeOnsetPeaks);
    onsetPeaks(comp, slotIndex);
    CYM_PROF_END(strikeOnsetPeaks);
#endif
    CYM_PROF_BEGIN(strikeAccum);

    // render() lines 652-688: the LF and MF accumulators. This strike's contribution is
    // added after its scale is taken, as in Python: until the next strike the scales follow
    // the accumulators without it, decaying continuously (forScale). The wander-rate boost
    // follows all of S (line 670).
    if (lfOn_)
        lfAcc_.add(strikeTime, p.lfTau,
                   velocity * (rawPos <= 0.25 ? p.lfWEdge : (rawPos >= 0.75 ? p.lfWBell : p.lfWBow)));
    if (mfOn_)
        mfAcc_.add(strikeTime, p.mfTau,
                   velocity * (rawPos <= 0.25 ? p.mfWEdge : (rawPos >= 0.75 ? p.mfWBell : p.mfWBow)));
    // The LFO time runs at the new rate from here (line 670 with the new accumulator value).
    if (wanderOn_)
        tauRate_ = params_.wanderRateHz * wanderRate(strikeTime);
    CYM_PROF_END(strikeAccum);

    // render() line 620: the stick click follows the strike (its noise after the strike's
    // phases in the random sequence), at the strike's level.
    CYM_PROF_BEGIN(strikeStick);
    startStick(slotIndex, velocity, rawPos, calib);
    CYM_PROF_END(strikeStick);

    freeStarted_ = false;
    freePos_ = 0;
    if (activeContacts_ == 0)
    {
        CYM_PROF_BEGIN(strikeFreeStart);
        startFreePhase();
        CYM_PROF_END(strikeFreeStart);
    }
    CYM_PROF_END(strike);
}

// The stick click of a strike (_add_transient lines 1194-1211): a noise burst of the
// articulation's length, standard normal values from the strike-phase random sequence
// (Box-Muller, two uniforms per pair) times exp(-k / decay), through the band-pass, times
// stick_gain x the position weight x velocity^1.7 and the strike's level (calibration, trim,
// velocity curve; Python scales the whole output by the calibration). Python runs at the bake's
// rate; the noise is scaled by sqrt(rate / bake rate) so the filtered burst keeps its level
// at every rate. With all voices busy the oldest is replaced. Does not allocate.
void FastEngine::startStick(int slot, double velocity, double position, double level) noexcept
{
    const ArticulationTuning& a = slotCurve_[size_t(slot)];
    if (! (a.stickGain > 0.0) || stickMaxLen_ <= 0)
        return;
    const double bowFrac = clamp01(1.0 - std::fabs(position - 0.5) / 0.5);
    const double bellFrac = clamp01((position - 0.5) / 0.5);
    const double edgeFrac = clamp01(1.0 - position / 0.5);
    const double w = bowFrac * a.stickBowWeight + bellFrac * a.stickBellWeight + edgeFrac * a.stickEdgeWeight;
    if (! (w > 1e-6))
        return;
    const double lenMs = std::min(std::max(a.stickLenMs, kStickLenMinMs), kStickLenMaxMs);
    const int len = std::min(static_cast<int>(lenMs * 0.001 * sr_), stickMaxLen_);
    if (len <= 0)
        return;
    StickVoice* v = nullptr;
    for (auto& x : stick_)
        if (! x.on)
        {
            v = &x;
            break;
        }
    if (v == nullptr)
    {
        v = &stick_[0];
        for (auto& x : stick_)
            if (x.order < v->order)
                v = &x;
        --stickActive_;
    }
    const double decay = std::max(a.stickDecayMs, kStickDecayMinMs) * 0.001 * sr_;
    const double step = std::exp(-1.0 / decay);
    const double scale = std::sqrt(sr_ / bake_->sampleRate);
    double env = scale;
    for (int k = 0; k < len; k += 2)
    {
        const double u1 = 1.0 - rng_.nextDouble(); // (0, 1]
        const double u2 = rng_.nextDouble();
        const double r = std::sqrt(-2.0 * std::log(u1));
        const double th = bake_->twoPi * u2;
        v->noise[k] = static_cast<float>(r * std::cos(th) * env);
        env *= step;
        if (k + 1 < len)
        {
            v->noise[k + 1] = static_cast<float>(r * std::sin(th) * env);
            env *= step;
        }
    }
    const double nyq = 0.5 * sr_;
    const double lo = std::min(std::max(a.stickLoHz, 20.0), 0.9 * nyq);
    const double hi = std::min(std::max(a.stickHiHz, lo * 1.01), 0.95 * nyq);
    butterworthBandPass2(lo, hi, sr_, v->b0, v->a1, v->a2);
    v->s1[0] = v->s1[1] = v->s2[0] = v->s2[1] = 0.0;
    v->k = 0;
    v->len = len;
    v->g = a.stickGain * w * std::pow(std::max(velocity, 0.0), 1.7) * level;
    v->order = ++stickOrder_;
    v->on = true;
    ++stickActive_;
}

#if CYMBALIS_TUNING
// When each band of a strike peaks (onsetPeaksMs), from its onset state just after the strike:
// per mode, with a band envelope when its envelope band peaks, read at (t - delay) x speed
// with the onset shift; with an onset ramp its peak time; else 0. Per band the mean over its
// modes weighted by |coupling|^2 (Br, Bi hold the coupling until the contact ends).
void FastEngine::onsetPeaks(const Component& c, int slot) noexcept
{
    std::array<double, kExcitationBands> sum {}, w {};
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        const double e = double(c.Br[k]) * c.Br[k] + double(c.Bi[k]) * c.Bi[k];
        if (! (e > 0.0))
            continue;
        double t = 0.0;
        if (c.envOn)
        {
            const size_t band = size_t(envBandOf(i));
            t = envPeakS_[band];
            // The ring length's time scale, undone: read at k + (te - k) / x, so it peaks at
            // te = k + (peak - k) x.
            if (c.envRing && c.envRingInv[band] != 1.0 && t > c.envKeep)
                t = c.envKeep + (t - c.envKeep) / c.envRingInv[band];
            if (c.envShift)
            {
                const size_t j = npzShiftBand_[band];
                t = std::max(0.0, static_cast<double>(c.envDelay[j]) + t / static_cast<double>(c.envSpeed[j]));
            }
        }
        else if (c.rampOn)
            t = c.pt[k];
        sum[modeBand_[k]] += e * t;
        w[modeBand_[k]] += e;
    }
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
        onsetPeakMs_[size_t(slot)][j] = w[j] > 0.0 ? static_cast<float>(1000.0 * sum[j] / w[j]) : -1.0f;
}
#endif

// The running stick clicks into both channels. A voice stops once its burst is over and its
// filter state has rung down below 1e-9 (in units of the noise), or a second after the burst.
void FastEngine::renderStick(float* left, float* right, int n) noexcept
{
    for (auto& v : stick_)
    {
        if (! v.on)
            continue;
        const double b00 = v.b0[0], b01 = v.b0[1], a10 = v.a1[0], a11 = v.a1[1], a20 = v.a2[0], a21 = v.a2[1];
        double s10 = v.s1[0], s20 = v.s2[0], s11 = v.s1[1], s21 = v.s2[1];
        int k = v.k;
        for (int j = 0; j < n; ++j, ++k)
        {
            const double x = k < v.len ? static_cast<double>(v.noise[k]) : 0.0;
            const double y0 = b00 * x + s10;
            s10 = s20 - a10 * y0;
            s20 = -b00 * x - a20 * y0;
            const double y1 = b01 * y0 + s11;
            s11 = s21 - a11 * y1;
            s21 = -b01 * y0 - a21 * y1;
            const float out = static_cast<float>(v.g * y1);
            left[j] += out;
            right[j] += out;
        }
        v.k = k;
        v.s1[0] = s10;
        v.s2[0] = s20;
        v.s1[1] = s11;
        v.s2[1] = s21;
        const double rest = std::fabs(s10) + std::fabs(s20) + std::fabs(s11) + std::fabs(s21);
        if (k >= v.len && (rest < 1e-9 || static_cast<double>(k - v.len) > sr_))
        {
            v.on = false;
            --stickActive_;
        }
    }
}

// Per-band ring lengths changed (setTuning), at a control point of the free phase: every
// strike is brought to this sample with the old decay and the segment starts again here, as
// at a strike without a contact, so the new decay applies from this sample on without a step.
void FastEngine::applyDecay() noexcept
{
    const double t = timeBase_ + static_cast<double>(sampleNow_) / sr_;
    rebaseComponents();
    cymbalWideAtStrike(t);
    takeDecay(pendDecay_);
    decayPending_ = false;
    // Each ringing strike's own decay with the new T60 (silent modes hold nothing).
    for (auto& c : components_)
        if (c.used && ! c.pending)
            for (int a = 0; a < nAct_; ++a)
                setDecay(c, actIdx_[size_t(a)]);
    // The cascade component can take energy in any mode later: all of them.
    if (cascComp_ >= 0 && components_[size_t(cascComp_)].used && components_[size_t(cascComp_)].cascade)
        for (int k = 0; k < n_; ++k)
            setDecay(components_[size_t(cascComp_)], k);
    if (cascOn_)
        computeBandRef();
    freeStarted_ = false;
    startFreePhase(true);
}

// Start of the free phase: the components take their amplitudes at this sample (finished
// contacts become components), the modes at or above the skip threshold (as Engine) get
// their shared oscillator, and the segment's cymbal-wide factors are set.
void FastEngine::startFreePhase(bool sameGrid) noexcept
{
    const BakeData& b = *bake_;
    const EngineParams& p = params_;
    // The skip threshold: 140 dB below a velocity-1.0 hit on the last slot struck (its
    // skip_threshold.rel x calibration x trim; docs/PORT_MAP.md, "One silence rule: 140 dB below
    // a full hit"), or, for a bake without the factor, Python's amp_skip_threshold x level.
    double threshold = b.ampSkipThreshold;
    if (lastSlot_ >= 0)
    {
        const SlotData& s = b.slots[size_t(lastSlot_)];
        threshold = (s.skipThresholdRel > 0.0 ? s.skipThresholdRel : b.ampSkipThreshold) * s.calibScalar *
                    slotTrim_[size_t(lastSlot_)];
    }
    const int64_t m = sampleNow_ - baseSample_; // contact samples since the components' base

    // NPZ envelope strikes already ringing before this segment's strikes (not the hi-hat's): the
    // skip test below keeps every mode one of them can still give (docs/PORT_MAP.md, "An
    // envelope strike keeps its ring when another strike follows"): those that have had a free
    // start of their own (order up to freeOrder_), not this segment's new strikes, with or
    // without a contact.
    std::array<const Component*, kMaxPool> envOld {};
    int nEnvOld = 0;
    if (! hihat_)
        for (const auto& c : components_)
            if (c.used && !c.pending && c.envOn && c.order <= freeOrder_ && !c.fadeOut)
                envOld[size_t(nEnvOld++)] = &c;

    // Older components step (undamped, as the contact phase did) to this sample; new ones
    // take their contact's response (coupling x H x step^extra, extra: samples since the
    // contact ended); then every component's own decay restarts here.
    CYM_PROF_BEGIN(freeStartRotate);
    bool older = false;
    for (const auto& c : components_)
        older = older || (c.used && !c.pending);
    if (m > 0 && older)
    {
        complexPowerArray(stepR_.data(), stepI_.data(), m, vmCos_.data(), vmSin_.data(), n_);
        for (int k = 0; k < n_; ++k)
        {
            rotR_[size_t(k)] = static_cast<float>(vmCos_[size_t(k)]);
            rotI_[size_t(k)] = static_cast<float>(vmSin_[size_t(k)]);
        }
        for (auto& c : components_)
            if (c.used && !c.pending)
            {
                multiplyAmplitudes(c, rotR_.data(), rotI_.data());
                if (c.envOn)
                    multiplyAmplitudes(c.Er.data(), c.Ei.data(), rotR_.data(), rotI_.data());
            }
    }
    CYM_PROF_END(freeStartRotate);
    CYM_PROF_BEGIN(freeStartPending);
    for (auto& c : components_)
    {
        if (!c.used || !c.pending)
            continue;
        const int64_t extra = std::max<int64_t>(0, sampleNow_ - (c.contactStart + contactLen_));
        if (extra == 0)
        {
            multiplyAmplitudes(c, H32r_.data(), H32i_.data());
            continue;
        }
        complexPowerArray(stepR_.data(), stepI_.data(), extra, vmCos_.data(), vmSin_.data(), n_);
        for (int k = 0; k < n_; ++k)
        {
            const size_t s = size_t(k);
            const double er = vmCos_[s], ei = vmSin_[s];
            const double hr = Hr_[s] * er - Hi_[s] * ei, hi = Hr_[s] * ei + Hi_[s] * er;
            const double cr = c.Br[s], ci = c.Bi[s];
            c.Br[s] = static_cast<float>(cr * hr - ci * hi);
            c.Bi[s] = static_cast<float>(cr * hi + ci * hr);
        }
    }
    CYM_PROF_END(freeStartPending);
    CYM_PROF_BEGIN(freeStartDecay);
    const double tFree = timeBase_ + static_cast<double>(sampleNow_) / sr_;
    for (auto& c : components_)
    {
        if (!c.used)
            continue;
        if (c.pending)
        {
            setDecayAll(c);
            c.pending = false;
            if (c.envOn) // the envelope scales what the contact left
            {
                std::copy(c.Br.begin(), c.Br.end(), c.Er.begin());
                std::copy(c.Bi.begin(), c.Bi.end(), c.Ei.begin());
            }
        }
        std::fill(c.D.begin(), c.D.end(), 1.0f);
        if (c.envOn && ! sameGrid) // the new control grid starts here: find this strike's frame phase on it
            restartFrames(c, tFree - c.tStrike);
        if (c.rhoOn && c.rhoT0 < 0.0) // a re-hit damping ramp starts with the free phase
            c.rhoT0 = tFree;
    }
    baseSample_ = sampleNow_;
    CYM_PROF_END(freeStartDecay);
    CYM_PROF_BEGIN(freeStartModes);

    segThreshold_ = threshold;
    const double tBase = timeBase_ + static_cast<double>(sampleNow_) / sr_;
    segTBase_ = tBase;
    applyPendingWander(tBase);
    double gm1Max = 0.0;
    for (const auto& c : components_)
        if (c.used && c.onsetOn)
            gm1Max = std::max(gm1Max, c.gm1Max);
    segGm1Max_ = gm1Max;
    // Wander: the LFO time here, and the depth / rate since the latest strike, which the
    // wander phase is integrated with up to here. The first block sets the LFO steps.
    const double tau = wanderOn_ ? tauRef_ + tauRate_ * (tBase - tauRefTime_) : 0.0;
    const double gW = wanderOn_ ? wanderScale_ / tauRate_ : 0.0;
    blkRate_ = -1.0;
    // The largest LF/MF scales the segment can reach (for the drop bound).
    const double lfHi = lfOn_ ? std::max({1.0, p.lfMax, lfSm_}) : 1.0;
    const double mfHi = mfOn_ ? std::max({1.0, p.mfMax, mfSm_}) : 1.0;

    const int oldAct = nAct_;
    int a = 0;
    std::fill(actPos_.begin(), actPos_.end(), -1);
    const BelowHypot below(threshold);
    // Per mode, two at a time: the LFO phase's cos and sin here (vmCos_, vmSin_) and the
    // wander phase W's (vmCos2_, vmSin2_), W in vmArg2_.
    if (wanderOn_)
    {
        for (int i = 0; i < n_; ++i)
            vmArg_[size_t(i)] = b.twoPi * lfoUnit_[size_t(i)] * tau + b.lfoPhase[size_t(i)];
        vecmath::sinCosArray(vmArg_.data(), vmSin_.data(), vmCos_.data(), n_);
    }
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        vmArg2_[k] = wanderOn_ && wC_[k] != 0.0 ? W_[k] + wC_[k] * gW * (vmCos_[k] - cW_[k]) : W_[k];
    }
    vecmath::sinCosArray(vmArg2_.data(), vmSin2_.data(), vmCos2_.data(), n_);
    // Every mode's wander state starts here, ringing or not (decision 32): the LFO phasor at the
    // LFO phase, the wander phase at W (with no wander: unchanged; the phasor stays at 1). The
    // first block sets the LFO steps.
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        const bool wanders = wanderOn_ && wC_[k] != 0.0;
        cr_[k] = wanders ? vmCos_[k] : 1.0;
        ci_[k] = wanders ? vmSin_[k] : 0.0;
        phiW0_[k] = phiW_[k] = vmArg2_[k];
        qr_[k] = 1.0;
        qi_[k] = 0.0;
    }
    // What an envelope strike can still give a mode, as dropQuietModes counts it: |B|^2 (its ring
    // after its window; D is 1 here) + |E|^2 x emax^2 (its band envelope's peak).
    const double thr2 = threshold * threshold;
    const auto envKeeps = [&](size_t k) {
        for (int q = 0; q < nEnvOld; ++q)
        {
            const Component& c = *envOld[size_t(q)];
            const double br = c.Br[k], bi = c.Bi[k], er = c.Er[k], ei = c.Ei[k], mx = c.emax[k];
            if (br * br + bi * bi + (er * er + ei * ei) * (mx * mx) >= thr2)
                return true;
        }
        return false;
    };
    for (int i = 0; i < n_; ++i)
    {
        const size_t k = size_t(i);
        if (below(zr_[k], zi_[k]) && ! envKeeps(k))
        {
            // Below the skip threshold for this segment (as Engine): what it holds is dropped.
            for (auto& c : components_)
                if (c.used)
                {
                    c.Br[k] = c.Bi[k] = 0.0f;
                    if (c.envOn)
                        c.Er[k] = c.Ei[k] = 0.0f;
                }
            continue;
        }
        const size_t d = size_t(a);
        actIdx_[d] = i;
        actPos_[k] = a;

        // LFO wander (lines 864-867), integrated: the wander phase continues from the latest
        // strike. No wander: the phase stays where it is (0 unless the tuning switched wander off).
        double rotR = 1.0, rotI = 0.0;
        if ((wanderOn_ && wC_[k] != 0.0) || W_[k] != 0.0)
        {
            rotR = vmCos2_[k];
            rotI = vmSin2_[k];
        }
        // The shared oscillator starts at the wander phase; the components carry the amplitude.
        Yr_[d] = rotR;
        Yi_[d] = rotI;
        pl32_[d] = static_cast<float>(gainL_[k]);
        pr32_[d] = static_cast<float>(gainR_[k]);
        gBound_[d] = modeGain(k, lfHi, mfHi) * std::max(1.0, 1.0 + gm1Max) * outputBound(k);
        ++a;
    }
    const int end = std::min(nPad_, roundUp(std::max(oldAct, a), kGroup));
    for (int k = a; k < end; ++k)
    {
        const size_t s = size_t(k);
        yr_[s] = yi_[s] = sr32_[s] = si32_[s] = 0.0f;
        ar_[s] = ai_[s] = dar_[s] = dai_[s] = pl32_[s] = pr32_[s] = 0.0f;
    }
    nAct_ = a;
    nKinks_ = 0;
    freeOrder_ = componentOrder_;
    updateWanderSmall();
    freeStarted_ = true;
    freePos_ = 0;
    freeStartSample_ = sampleNow_;
    CYM_PROF_END(freeStartModes);
}

// ===================================================================================
// HI-HAT (docs/PORT_MAP.md, "Hi-hat"; docs/hihat_reference.py, the approved reference)

// Constructor only (allocates): the envelope bands are the 22 one-third-octave bands (each
// mode's own, rising with the mode index, as the loader checks), each slot's articulation, the
// knots' envelopes and the band rates in log, and the strike scratch.
void FastEngine::setupHiHat()
{
    const BakeData& b = *bake_;
    const HiHatData& h = b.hihat;
    const size_t nb = size_t(kExcitationBands);
    envBake_ = true; // every hi-hat strike is an envelope strike (Er, Ei, em0, em1, emax)
    envOn_ = false;  // (the NPZ edge strikes' switch)
    envBands_ = kExcitationBands;
    bandStart_.assign(nb, 0);
    bandEnd_.assign(nb, 0);
    for (int k = 0; k < n_; ++k)
    {
        const int band = modeBand_[size_t(k)];
        if (k == 0 || band != modeBand_[size_t(k - 1)])
            bandStart_[size_t(band)] = k;
        bandEnd_[size_t(band)] = k + 1;
    }
    bandVal0_.assign(nb, 0.0);
    bandVal1_.assign(nb, 0.0);
    envPeakS_.assign(nb, 0.0);
    npzShiftBand_.resize(nb);
    for (size_t j = 0; j < nb; ++j)
        npzShiftBand_[j] = static_cast<uint8_t>(j); // each envelope band is its own onset-shift band
    envRingInv_.assign(nb, 1.0);
    envRingKeepS_ = std::max(b.tuning.cymbal.edgeRingKeepMs, 0.0) * 1e-3;
    computeEnvRing();

    hhArt_.assign(b.slots.size(), -1);
    hhBell_.assign(b.slots.size(), 0);
    hhBellRow_.assign(h.bellGains.empty() ? 0 : size_t(n_), 0.0);
    for (size_t s = 0; s < b.slots.size(); ++s)
    {
        const std::string& id = b.slots[s].id;
        // TIP and the entries that strike as it does (BELL, BELL_SHOULDER, BOW_SHOULDER) take the TIP path.
        hhArt_[s] = hiHatTipPath(id) ? 0 : id == "edge" ? 1 : id == "foot" ? 2 : id == "splash" ? 3 : -1;
        hhBell_[s] = hiHatBellGains(id) && ! h.bellGains.empty() ? 1 : 0;
        if (id == "foot")
            hhFootSlot_ = static_cast<int>(s);
        if (id == "splash" && ! h.splash.empty())
            hhSplashSlot_ = static_cast<int>(s);
    }
    auto lnOf = [](const std::vector<double>& x) {
        std::vector<double> out(x.size());
        for (size_t i = 0; i < x.size(); ++i)
            out[i] = std::log(std::max(x[i], 1e-9)); // _pad: at least 1e-9
        return out;
    };
    hhLnStick_.clear();
    hhLnRaw_.clear();
    hhLnStickFree_.clear();
    for (const auto& k : h.knots)
    {
        hhLnStick_.push_back(lnOf(k.stick));
        hhLnRaw_.push_back(k.raw.empty() ? std::vector<double>() : lnOf(k.raw));
        hhLnStickFree_.push_back(k.stickFree.empty() ? std::vector<double>() : lnOf(k.stickFree));
    }
    hhWTip_.assign(size_t(n_), 0.0);
    hhWEdge_.assign(size_t(n_), 0.0);
    hhWMod_.assign(size_t(n_), 0.0);
    hhWLo_.assign(size_t(n_), 0.0);
    hhWHi_.assign(size_t(n_), 0.0);
    hhLnRate_.resize(h.rates.size());
    for (size_t i = 0; i < h.rates.size(); ++i)
        hhLnRate_[i] = std::log(h.rates[i]);
    hhLog_.assign(nb * size_t(h.maxFrames), 0.0);
    hhExp_.assign(nb * size_t(h.maxFrames), 0.0);
    const HiHatKnot& tip = h.knots[size_t(h.closed[0][2])];
    for (size_t j = 0; j < nb; ++j)
        hhRefPeak_[j] = *std::max_element(tip.stick.begin() + long(j) * tip.frames, tip.stick.begin() + long(j + 1) * tip.frames);
    // Closed until the pedal moves.
    pedal_[0] = PedalSegment {};
    pedalHead_ = 0;
    pedalCount_ = 1;
}

// HiHat.closed_level: the closed knots' level per band (dB) at velocity v, linear between
// 0.3, 0.6 and 1.0 and extrapolated with the nearest two outside.
void FastEngine::hiHatClosedLevel(int articulation, double v, double* out) const noexcept
{
    const HiHatData& h = bake_->hihat;
    const auto& l0 = h.knots[size_t(h.closed[articulation][0])].levelDb;
    const auto& l1 = h.knots[size_t(h.closed[articulation][1])].levelDb;
    const auto& l2 = h.knots[size_t(h.closed[articulation][2])].levelDb;
    const double v0 = h.closedVelocity[0], v1 = h.closedVelocity[1], v2 = h.closedVelocity[2];
    for (size_t b = 0; b < size_t(kExcitationBands); ++b)
    {
        if (v < v0)
            out[b] = l0[b] + (v - v0) * (l1[b] - l0[b]) / (v1 - v0);
        else if (v > v2)
            out[b] = l2[b] + (v - v2) * (l2[b] - l1[b]) / (v2 - v1);
        else if (v <= v1)
            out[b] = l0[b] + (v - v0) * (l1[b] - l0[b]) / (v1 - v0);
        else
            out[b] = l1[b] + (v - v1) * (l2[b] - l1[b]) / (v2 - v1);
    }
}

// HiHat.envelope: a strike's band envelopes (into c.hhEnv, divided by their peak, the end
// fade's zero after the last frame) and mode weights (into scratchVel_), for articulation 0
// TIP, 1 EDGE, 2 FOOT at openness o and velocity v. Every knot's envelope is padded to the
// longest of those taken with 1e-9, and they are interpolated in log; each mode's weight is the
// two knots' blended in energy with the envelope's share a of the upper one,
// sqrt((1 - a) w_lo^2 + a w_hi^2): each band's weight energy goes linearly from one knot's to the
// other's (the nearer knot's weights alone changed the spectrum in one step halfway, heard as a
// jump in pitch). Returns the peak. Does not allocate.
double FastEngine::hiHatEnvelope(Component& c, int art, double o, double v) noexcept
{
    const HiHatData& h = bake_->hihat;
    const size_t n = size_t(n_), nb = size_t(kExcitationBands);
    struct Term
    {
        const double* ln = nullptr;
        int frames = 0;
        double coef = 0.0;
    };
    std::array<Term, 4> terms {};
    int nTerms = 0, frames = 1;
    std::array<double, kExcitationBands> constant {}; // per band, added to the log envelope
    double* w = scratchVel_.data();
    std::fill(w, w + n, 0.0);
    auto addTerm = [&](const std::vector<double>& ln, int knotFrames, double coef) {
        if (coef == 0.0)
            return;
        terms[size_t(nTerms++)] = Term { ln.data(), knotFrames, coef };
        frames = std::max(frames, knotFrames);
    };
    auto addWeights = [&](const std::vector<double>& x, double coef) {
        if (coef != 0.0)
            for (size_t i = 0; i < n; ++i)
                w[i] += coef * x[i];
    };
    double lv[kExcitationBands], lk[kExcitationBands], lc[kExcitationBands];
    // The closed knots' mode weights of articulation a at v, interpolated over velocity as closed()
    // does (TIP MODES).
    auto closedWeights = [&](int a, double* out) {
        const double* vs = h.closedVelocity;
        int i0 = 0, i1 = 0;
        double t = 0.0;
        if (v <= vs[0])
            i0 = i1 = 0;
        else if (v >= vs[2])
            i0 = i1 = 2;
        else
        {
            i0 = v < vs[1] ? 0 : 1;
            i1 = i0 + 1;
            t = (v - vs[i0]) / (vs[i1] - vs[i0]);
        }
        const auto& w0 = h.knots[size_t(h.closed[a][i0])].weights;
        const auto& w1 = h.knots[size_t(h.closed[a][i1])].weights;
        for (size_t m = 0; m < n; ++m)
            out[m] = (1.0 - t) * w0[m] + t * w1[m];
    };
    // HiHat._closed(a, v): between the two closed knots around v in log, or the nearest one
    // moved by the closed level law outside 0.3 .. 1.0; with weight `share` in the strike's
    // envelope and `wshare` in its mode weights.
    auto closed = [&](int a, double share, double wshare, bool raw) {
        const double* vs = h.closedVelocity;
        int i0 = 0, i1 = 0;
        double t = 0.0;
        if (v <= vs[0])
            i0 = i1 = 0;
        else if (v >= vs[2])
            i0 = i1 = 2;
        else
        {
            i0 = v < vs[1] ? 0 : 1;
            i1 = i0 + 1;
            t = (v - vs[i0]) / (vs[i1] - vs[i0]);
        }
        const int k0 = h.closed[a][i0], k1 = h.closed[a][i1];
        addWeights(h.knots[size_t(k0)].weights, wshare * (1.0 - t));
        addWeights(h.knots[size_t(k1)].weights, wshare * t);
        const auto& ln0 = raw ? hhLnRaw_[size_t(k0)] : hhLnStick_[size_t(k0)];
        const auto& ln1 = raw ? hhLnRaw_[size_t(k1)] : hhLnStick_[size_t(k1)];
        addTerm(ln0, h.knots[size_t(k0)].frames, share * (1.0 - t));
        addTerm(ln1, h.knots[size_t(k1)].frames, share * t);
        if (t == 0.0 && v != vs[i0])
        {
            hiHatClosedLevel(a, v, lc);
            const auto& l = h.knots[size_t(k0)].levelDb;
            for (size_t b = 0; b < nb; ++b)
                constant[b] += share * (lc[b] - l[b]) * (kLn10 / 20.0);
        }
    };
    hhWeightLo_ = hhWeightHi_ = 0; // the closed side's mode weights, unless open knots' are taken below
    hhWeightShare_ = 0.0;
    if (art == 3)
    {
        // SPLASH: the splash knot nearest v, its own envelope (SPEAR's rise kept) and weights,
        // moved from its velocity to v by the closed EDGE's level change per band, as an open
        // knot is moved.
        int best = h.splash[0];
        for (const int k : h.splash)
            if (std::fabs(h.knots[size_t(k)].velocity - v) < std::fabs(h.knots[size_t(best)].velocity - v))
                best = k;
        const HiHatKnot& knot = h.knots[size_t(best)];
        addTerm(hhLnRaw_[size_t(best)], knot.frames, 1.0);
        addWeights(knot.weights, 1.0);
        hiHatClosedLevel(1, v, lv);
        hiHatClosedLevel(1, knot.velocity, lk);
        for (size_t b = 0; b < nb; ++b)
            constant[b] += (lv[b] - lk[b]) * (kLn10 / 20.0);
    }
    else if (art == 2)
        closed(1, 1.0, 1.0, true); // FOOT: the closed EDGE's own rise
    else if (o <= 0.0)
        closed(art, 1.0, 1.0, false);
    else
    {
        // The knots: closed (openness 0), then the open EDGE knots; the two around o.
        const int nOpen = static_cast<int>(h.open.size());
        auto xAt = [&](int i) { return i == 0 ? 0.0 : h.knots[size_t(h.open[size_t(i - 1)])].openness; };
        int j = 0;
        while (j < nOpen && xAt(j + 1) < o) // searchsorted(xs, o) - 1, within 0 .. len - 2
            ++j;
        j = std::min(j, nOpen - 1);
        const double a = (o - xAt(j)) / (xAt(j + 1) - xAt(j));
        bool haveEdgeLevel = false;
        // An open knot with weight `share` in the envelope; its mode weights copied into `dst`
        // unless that is null. FREE RING: the knot that has a free version (the fully open one)
        // plays it, its smoothed envelope and free weights.
        auto openKnot = [&](int i, double share, double* dst) {
            if (share == 0.0)
                return;
            const int k = h.open[size_t(i - 1)];
            const HiHatKnot& knot = h.knots[size_t(k)];
            const bool freeRing = hhFreeRing_ && !knot.weightsFree.empty();
            const std::vector<double>& knotWeights = freeRing ? knot.weightsFree : knot.weights;
            addTerm(freeRing ? hhLnStickFree_[size_t(k)] : hhLnStick_[size_t(k)], knot.frames, share);
            // Moved from its own velocity to v by the closed EDGE's level change.
            if (!haveEdgeLevel)
            {
                hiHatClosedLevel(1, v, lv);
                haveEdgeLevel = true;
            }
            hiHatClosedLevel(1, knot.velocity, lk);
            for (size_t b = 0; b < nb; ++b)
                constant[b] += share * (lv[b] - lk[b]) * (kLn10 / 20.0);
            if (art == 0)
            {
                // The tip at an opening (there is no open tip capture): the EDGE's envelope
                // there with the knot's own modes, times the closed tip/edge level difference at
                // v smoothed to its straight-line fit over the 22 bands (least squares on the
                // band index): per band the difference jumps by up to 13 dB, which over a long
                // open ring sounds like a comb filter. TIP OPEN LEVEL takes value x the knot's
                // openness of it off.
                double lt[kExcitationBands], d[kExcitationBands];
                hiHatClosedLevel(0, v, lt);
                const double mb = 0.5 * static_cast<double>(nb - 1);
                double md = 0.0;
                for (size_t b = 0; b < nb; ++b)
                {
                    d[b] = lt[b] - lv[b];
                    md += d[b];
                }
                md /= static_cast<double>(nb);
                double sxy = 0.0, sxx = 0.0;
                for (size_t b = 0; b < nb; ++b)
                {
                    const double x = static_cast<double>(b) - mb;
                    sxy += x * (d[b] - md);
                    sxx += x * x;
                }
                const double slope = sxy / sxx;
                const double keep = 1.0 - hhTipOpenLevel_ * knot.openness;
                for (size_t b = 0; b < nb; ++b)
                    constant[b] += share * keep * (md + slope * (static_cast<double>(b) - mb)) * (kLn10 / 20.0);
                // TIP MODES: the knot's weights lean towards the modes a tip strike favours, per mode
                // r = (w_tip + 0.001) / (w_edge + 0.001) of the closed TIP's and EDGE's weights at v,
                // clamped to +-value dB; each band back to the knot's own norm in it.
                if (hhTipModesDb_ > 0.0 && dst != nullptr)
                {
                    closedWeights(0, hhWTip_.data());
                    closedWeights(1, hhWEdge_.data());
                    const double hi = std::pow(10.0, hhTipModesDb_ / 20.0), lo = 1.0 / hi;
                    for (size_t m = 0; m < n; ++m)
                        hhWMod_[m] = knotWeights[m] * std::min(std::max((hhWTip_[m] + 0.001) / (hhWEdge_[m] + 0.001), lo), hi);
                    for (size_t b = 0; b < nb; ++b)
                    {
                        double n0 = 0.0, n1 = 0.0;
                        for (int m = bandStart_[b]; m < bandEnd_[b]; ++m)
                        {
                            n0 += knotWeights[size_t(m)] * knotWeights[size_t(m)];
                            n1 += hhWMod_[size_t(m)] * hhWMod_[size_t(m)];
                        }
                        if (n1 > 0.0)
                        {
                            const double g = std::sqrt(n0 / n1);
                            for (int m = bandStart_[b]; m < bandEnd_[b]; ++m)
                                hhWMod_[size_t(m)] *= g;
                        }
                    }
                    std::copy(hhWMod_.begin(), hhWMod_.end(), dst);
                    return;
                }
            }
            if (dst != nullptr)
                std::copy(knotWeights.begin(), knotWeights.end(), dst);
        };
        // The envelope between the two knots, and the mode weights blended in energy with the
        // same share. Between closed and the first open knot the closed side's are the closed
        // knots' at v. At a knot (a = 1) its own weights alone, as they are.
        const double aw = std::min(std::max(a, 0.0), 1.0);
        if (aw >= 1.0)
        {
            if (j == 0)
                closed(art, 1.0 - a, 0.0, false);
            else
                openKnot(j, 1.0 - a, nullptr);
            openKnot(j + 1, a, w);
        }
        else
        {
            double* lo = hhWLo_.data();
            double* hi = hhWHi_.data();
            if (j == 0)
            {
                closed(art, 1.0 - a, 0.0, false);
                closedWeights(art, lo);
            }
            else
                openKnot(j, 1.0 - a, lo);
            openKnot(j + 1, a, hi);
            for (size_t m = 0; m < n; ++m)
                w[m] = std::sqrt((1.0 - aw) * lo[m] * lo[m] + aw * hi[m] * hi[m]);
        }
        hhWeightLo_ = j;
        hhWeightHi_ = j + 1;
        hhWeightShare_ = aw;
    }

    // The log envelope, bands x frames, then its exp.
    const size_t nf = size_t(frames);
    const double lnPad = std::log(1e-9);
    for (size_t b = 0; b < nb; ++b)
    {
        double* L = hhLog_.data() + b * nf;
        std::fill(L, L + nf, constant[b]);
        for (int q = 0; q < nTerms; ++q)
        {
            const Term& tm = terms[size_t(q)];
            const double* x = tm.ln + b * size_t(tm.frames);
            const size_t m = std::min(nf, size_t(tm.frames));
            for (size_t k = 0; k < m; ++k)
                L[k] += tm.coef * x[k];
            for (size_t k = m; k < nf; ++k)
                L[k] += tm.coef * lnPad;
        }
    }
    vecmath::expArray(hhLog_.data(), hhExp_.data(), static_cast<int>(nb * nf));
    const double peak = std::max(*std::max_element(hhExp_.begin(), hhExp_.begin() + long(nb * nf)), 1e-30);
    const size_t stride = size_t(h.maxFrames + 1);
    const double inv = 1.0 / peak;
    for (size_t b = 0; b < nb; ++b)
    {
        const double* e = hhExp_.data() + b * nf;
        float* out = c.hhEnv.data() + b * stride;
        double m = 0.0;
        size_t kPeak = 0;
        for (size_t k = 0; k < nf; ++k)
        {
            out[k] = static_cast<float>(e[k] * inv);
            if (e[k] > m)
            {
                m = e[k];
                kPeak = k;
            }
        }
        out[nf] = 0.0f; // the end fade reaches 0 one frame after the last
        c.hhPeak[b] = m * inv;
        envPeakS_[b] = static_cast<double>(kPeak) * h.frameS;
        std::fill(c.emax.begin() + bandStart_[b], c.emax.begin() + bandEnd_[b], static_cast<float>(m * inv));
    }
    c.hhFrames = frames + 1;
    return peak;
}

// A hi-hat strike's band envelope at te seconds after it: its frames interpolated linearly,
// the first before 0, 0 from the end fade's zero on. A TIP or EDGE strike (hhOpens) instead
// rings on from its last frame at its openness's band rate (HiHat.level_step: past its captured
// envelope, s_env = -rate(o_strike) dt).
double FastEngine::hiHatEnvelopeAt(const Component& c, int band, double te) const noexcept
{
    const double kf = std::max(te / bake_->hihat.frameS, 0.0);
    const int last = c.hhFrames - 1;
    if (c.hhOpens && kf >= static_cast<double>(last - 1))
    {
        const float* e = c.hhEnv.data() + size_t(band) * size_t(bake_->hihat.maxFrames + 1);
        return e[last - 1] * std::exp(-c.hhRate0[size_t(band)] * (kf - static_cast<double>(last - 1)) * bake_->hihat.frameS);
    }
    if (kf >= static_cast<double>(last))
        return 0.0;
    const int k0 = static_cast<int>(kf);
    const double fr = kf - k0;
    const float* e = c.hhEnv.data() + size_t(band) * size_t(bake_->hihat.maxFrames + 1);
    return e[k0] * (1.0 - fr) + e[k0 + 1] * fr;
}

// HiHat.rate: each band's decay rate (amplitude, 1/s) at openness o, interpolated in log
// between the rate knots (held beyond them); with floor > 0 (RING FLOOR, a fraction), each at
// least floor x the median of the 22 there (hiHatRateMedian). FOOT's choke keeps the raw rates
// (floor 0).
void FastEngine::hiHatRate(double o, double* out, double floor) const noexcept
{
    const HiHatData& h = bake_->hihat;
    const int nr = static_cast<int>(h.rateOpenness.size());
    int j = 0;
    double a = 0.0;
    if (o >= h.rateOpenness[size_t(nr - 1)])
    {
        j = nr - 2;
        a = 1.0;
    }
    else if (o > h.rateOpenness[0])
    {
        while (j < nr - 2 && h.rateOpenness[size_t(j + 1)] <= o)
            ++j;
        a = (o - h.rateOpenness[size_t(j)]) / (h.rateOpenness[size_t(j + 1)] - h.rateOpenness[size_t(j)]);
    }
    const double* r0 = hhLnRate_.data() + size_t(j) * size_t(kExcitationBands);
    const double* r1 = r0 + kExcitationBands;
    for (size_t b = 0; b < size_t(kExcitationBands); ++b)
        out[b] = std::exp(r0[b] + a * (r1[b] - r0[b]));
    if (floor > 0.0)
    {
        const double least = floor * hiHatRateMedian(out);
        for (size_t b = 0; b < size_t(kExcitationBands); ++b)
            out[b] = std::max(out[b], least);
    }
}

// The median of the 22 band rates (the mean of the 11th and 12th smallest): the band rates'
// floor (HiHat.rate) is RING FLOOR x it, so no band rings on much longer than the hats as a whole.
double FastEngine::hiHatRateMedian(const double* rates) noexcept
{
    std::array<double, kExcitationBands> s {};
    std::copy(rates, rates + kExcitationBands, s.begin());
    const auto mid = s.begin() + kExcitationBands / 2;
    std::nth_element(s.begin(), mid, s.end());
    return 0.5 * (*mid + *std::max_element(s.begin(), mid));
}

// What the pedal does to a hi-hat strike over the block t0 .. t1 (HiHat.level_step), with the
// pedal's openness o at t0 (computed once per block: openNow < 0, not yet) and o_s the strike's:
// first its gain at t0, from the rate its log last changed at; then
// - closing, the choke (HiHat.choke_rate). A strike that has not opened up: o < o_s, per band the
//   extra rate max(rate(o), CHOKE_RATE (o_s - o) / o_s) - rate(o_s), never negative. Opened up,
//   it closes from the highest opening, o_ref: o < o_ref - kHiHatOpenEps (opening back up while
//   still under it too), the extra rate max(rate(o), CHOKE_RATE (o_ref - o) / o_ref) -
//   rate(o_ref), never negative, and the blend weight w_ref = min(1, (o_ref - o_s) /
//   kHiHatOpenBlend);
// - opening (o > o_s + kHiHatOpenEps, TIP and EDGE, from kHiHatOpenAfterS after the strike): the
//   blend weight w = min(1, (o - o_s) / kHiHatOpenBlend), and the band rates at o;
//   the control loop takes each band's log step from its envelope's own towards -rate(o) dt.
//   From its first opening block on the strike has opened up (hhOpened): on every block after,
//   whatever the step, the control loop follows its band levels with a step of their own. o_ref
//   (hhOpenRef, from o_s) rises to o, with the band rates there (hhRateRef);
// - otherwise none.
// The band rates at o are computed once per block (rateDone), raw, with their median: each strike
// floors them at its own RING FLOOR x the median (FOOT's is 0: the raw rates).
FastEngine::PedalStep FastEngine::hiHatPedalStep(Component& c, double t0, double t1, double& openNow, bool& rateDone,
                                                 double& blend) noexcept
{
    const HiHatData& h = bake_->hihat;
    const size_t nb = size_t(kExcitationBands);
    if (t0 == c.hhT1)
        c.hhGain = c.hhGain1;
    else
        for (size_t b = 0; b < nb; ++b)
            if (c.hhLogRate[b] != 0.0)
                c.hhGain[b] *= std::exp(c.hhLogRate[b] * (t0 - c.hhChokeT));
    c.hhChokeT = t0;
    c.hhT1 = t1;
    if (!c.hhChoke && !c.hhOpens)
        return PedalStep::none;
    if (openNow < 0.0)
        openNow = pedalAt(t0);
    const auto rates = [&] {
        if (!rateDone)
        {
            hiHatRate(openNow, hhRateNowRaw_.data(), 0.0);
            hhRateMedianNow_ = hiHatRateMedian(hhRateNowRaw_.data());
            rateDone = true;
        }
    };
    const auto rateNow = [&](size_t b) { return std::max(hhRateNowRaw_[b], c.hhRingFloor * hhRateMedianNow_); };
    if (c.hhSplash)
    {
        // SPLASH, in place of the choke and the opening rule: per band the extra rate
        // max(rate(o), CHOKE_RATE (o_max - o) / o_max) - rate(1), never negative, o_max the highest
        // openness since its strike. Closing chokes it as any open hit; resting part-way open it
        // dies at least as fast as an open hit there; fully open it plays as captured.
        c.hhOMax = std::max(c.hhOMax, openNow);
        rates();
        const double closing = h.chokeRate * (c.hhOMax - openNow) / std::max(c.hhOMax, 1e-6);
        bool any = false;
        for (size_t b = 0; b < nb; ++b)
        {
            c.hhExtra[b] = std::max(std::max(rateNow(b), closing) - c.hhRate0[b], 0.0);
            any = any || c.hhExtra[b] > 0.0;
        }
        return any ? PedalStep::closing : PedalStep::none;
    }
    if (c.hhOpened)
    {
        if (openNow < c.hhOpenRef - kHiHatOpenEps)
        {
            rates();
            const double closing = h.chokeRate * (c.hhOpenRef - openNow) / c.hhOpenRef;
            for (size_t b = 0; b < nb; ++b)
                c.hhExtra[b] = std::max(std::max(rateNow(b), closing) - c.hhRateRef[b], 0.0);
            blend = std::min(1.0, (c.hhOpenRef - c.hhOpen) / kHiHatOpenBlend);
            return PedalStep::closing;
        }
    }
    else if (c.hhChoke && openNow < c.hhOpen)
    {
        rates();
        const double closing = h.chokeRate * (c.hhOpen - openNow) / std::max(c.hhOpen, 1e-6);
        bool any = false;
        for (size_t b = 0; b < nb; ++b)
        {
            c.hhExtra[b] = std::max(std::max(rateNow(b), closing) - c.hhRate0[b], 0.0);
            any = any || c.hhExtra[b] > 0.0;
        }
        return any ? PedalStep::closing : PedalStep::none;
    }
    c.hhExtra.fill(0.0);
    if (c.hhOpens && openNow > c.hhOpen + kHiHatOpenEps && t0 - c.tStrike >= kHiHatOpenAfterS)
    {
        rates();
        blend = std::min(1.0, (openNow - c.hhOpen) / kHiHatOpenBlend);
        c.hhOpened = true;
        if (openNow > c.hhOpenRef)
        {
            c.hhOpenRef = openNow;
            for (size_t b = 0; b < nb; ++b)
                c.hhRateRef[b] = rateNow(b);
        }
        return PedalStep::opening;
    }
    return PedalStep::none;
}

// A free component slot for a hi-hat strike; with the pool full, the quietest strike's (its
// loudest band now, with its level) is taken: hi-hat strikes are never merged.
FastEngine::Component& FastEngine::allocateHiHat() noexcept
{
    Component* quietest = nullptr;
    for (auto& c : components_)
    {
        if (!c.used)
            return c;
        if (!c.cascade && (quietest == nullptr || c.hhLevel < quietest->hhLevel))
            quietest = &c;
    }
    CYM_PROF_COUNT(poolFull);
    if (quietest == nullptr)
        quietest = &components_[0];
    quietest->used = false;
    return *quietest;
}

// The pedal's smoothed openness at time t: the latest segment starting at or before t (the
// oldest kept one before them all).
double FastEngine::pedalAt(double t) const noexcept
{
    int idx = pedalHead_;
    for (int k = 1; k < pedalCount_ && pedal_[size_t(idx)].t0 > t; ++k)
        idx = (idx + kPedalSegments - 1) % kPedalSegments;
    const PedalSegment& s = pedal_[size_t(idx)];
    const double dt = std::max(t - s.t0, 0.0);
    return s.target + (s.o0 - s.target) * std::exp(-dt / bake_->hihat.pedalSmoothS);
}

void FastEngine::setPedal(double openness, bool immediate) noexcept
{
    if (!hihat_)
        return;
    // MAX OPEN: the openness the pedal reaches at its top, from the next pedal value.
    pedalRaw_ = clamp01(openness);
    const double target = pedalRaw_ * hhMaxOpen_;
    const double t = timeSeconds();
    const double now = pedalAt(t);
    // Within a segment the openness moves monotonically, so it peaked at one of its ends.
    if (now >= bake_->hihat.footRearmAbove)
        footArmed_ = true;
    pedalHead_ = (pedalHead_ + 1) % kPedalSegments;
    pedalCount_ = std::min(pedalCount_ + 1, kPedalSegments);
    pedal_[size_t(pedalHead_)] = PedalSegment { t, immediate ? target : now, target };
    if (immediate)
    {
        footArmed_ = target >= bake_->hihat.footRearmAbove;
        footTapLow_ = false;
        return;
    }
    // The fast tap: armed, a CC under footClosedBelow and then a later CC back up before the
    // smoothed openness got under it (a tap shorter than the smoothing, which it never reaches)
    // fires FOOT at the later CC's sample. A FOOT the smoothed openness fires is unchanged.
    if (footArmed_ && isPrepared() && hhFootSlot_ >= 0)
    {
        if (target < bake_->hihat.footClosedBelow)
            footTapLow_ = true;
        else if (footTapLow_)
            footStrike();
    }
}

// FOOT, fired by the pedal (process): its velocity from how fast the pedal closed, the
// openness drop per second over the last footWindowS, / footFullSpeed, within the bounds.
void FastEngine::footStrike() noexcept
{
    const HiHatData& h = bake_->hihat;
    const double t = timeSeconds();
    const double speed = std::max(0.0, (pedalAt(t - h.footWindowS) - pedalAt(t)) / h.footWindowS);
    const double v = std::min(std::max(speed / h.footFullSpeed, h.footMinVelocity), 1.0);
    footArmed_ = false;
    footTapLow_ = false;
    ++footStrikes_;
    lastFootTime_ = t;
    lastFootVelocity_ = v;
    strike(hhFootSlot_, v, bake_->slots[size_t(hhFootSlot_)].position);
    // The foot splash is armed until t + SPLASH WINDOW (the window and the reopen level as they
    // are now).
    if (hhSplashSlot_ >= 0)
    {
        splashUntil_ = t + hhSplashWindowS_;
        splashFootTime_ = t;
        splashVelocity_ = v;
        splashReopen_ = hhSplashReopen_;
    }
}

// The foot splash (process): one per FOOT, at the FOOT's velocity (HIT VARIATION applies as on
// every strike); its envelope starts at the FOOT's time.
void FastEngine::splashStrike() noexcept
{
    splashUntil_ = -1.0;
    ++splashStrikes_;
    lastSplashTime_ = timeSeconds();
    splashFootNext_ = splashFootTime_;
    strike(hhSplashSlot_, splashVelocity_, bake_->slots[size_t(hhSplashSlot_)].position);
    splashFootNext_ = -1.0;
}

// A hi-hat strike (strike() on a hi-hat bake): the knots at the pedal's openness now and the
// strike's velocity give its envelopes and weights; each mode's coupling is its weight x the
// envelope's peak, with this strike's phase, the slot's calibration, level and velocity curve,
// band gains and brightness; it follows its envelope (normalised to its peak) from the strike
// to the envelope's end, choked by the pedal. Its attack band gains, onset shift, stick click,
// re-hit damping and the LF/MF accumulators and wander apply as on every preset; HIT
// VARIATION varies its velocity only. No contact, no onset ramp. Does not allocate.
void FastEngine::strikeHiHat(int slotIndex, double velocity, double position) noexcept
{
    CYM_PROF_BEGIN(strike);
    if (hitVar_)
    {
        double p = position; // two draws as on every preset; the position spread does not apply
        varyHit(p, velocity);
    }
    const BakeData& b = *bake_;
    const HiHatData& h = b.hihat;
    const SlotData& s = b.slots[size_t(slotIndex)];
    const size_t n = size_t(n_);
    sampleNow_ = static_cast<int64_t>(clock_);
    if (gainRamp_)
        interruptGainRamp();
    if (freeStarted_)
        rebaseComponents();
    const double strikeTime = timeSeconds();
    cymbalWideAtStrike(strikeTime);
    wanderAll_ = true; // from here on every mode's wander phase steps (decision 32)
    drawPhasesAhead(n_);
    rng_ = aheadRng_;
    aheadDone_ = 0;

    const int art = std::max<int>(hhArt_[size_t(slotIndex)], 0);
    const double v = clamp01(velocity);
    const double open = pedalAt(strikeTime);
    const double curveDb = velocityCurveDb(slotCurve_[size_t(slotIndex)], velocity);
    const double calib =
        s.calibScalar * slotTrim_[size_t(slotIndex)] * (curveDb != 0.0 ? std::pow(10.0, curveDb / 20.0) : 1.0);
    Component& comp = allocateComponent();
    comp.used = true;
    comp.cascade = false;
    comp.rhoOn = false;
    comp.rho0 = comp.rho1 = 1.0f;
    startRehit(comp, slotIndex, velocity);
    comp.order = ++componentOrder_;
    comp.contactStart = sampleNow_;
    comp.pending = false;
    const double peak = hiHatEnvelope(comp, art, art == 2 ? 0.0 : open, v);

    // BELL and BELL_SHOULDER: each mode's gain from the inferred bell's rows of the two knots whose
    // mode weights the strike blended (docs/PORT_MAP.md, "Hi-hat"), linear with the same share. On
    // the closed side, the closed rows linear in v between 0.3, 0.6 and 1.0 (clamped outside), as
    // the closed weights are; open, the open knot's row.
    const double* bellGain = nullptr;
    if (hhBell_[size_t(slotIndex)] != 0)
    {
        auto closedRow = [&]() {
            const double* vs = h.closedVelocity;
            int i0 = 0, i1 = 0;
            double t = 0.0;
            if (v <= vs[0])
                i0 = i1 = 0;
            else if (v >= vs[2])
                i0 = i1 = 2;
            else
            {
                i0 = v < vs[1] ? 0 : 1;
                i1 = i0 + 1;
                t = (v - vs[i0]) / (vs[i1] - vs[i0]);
            }
            const double* g0 = h.bellGains.data() + size_t(h.bellClosedRow[i0]) * n;
            const double* g1 = h.bellGains.data() + size_t(h.bellClosedRow[i1]) * n;
            for (size_t i = 0; i < n; ++i)
                hhBellRow_[i] = (1.0 - t) * g0[i] + t * g1[i];
            return hhBellRow_.data();
        };
        auto row = [&](int side) {
            return side == 0 ? closedRow() : h.bellGains.data() + size_t(h.bellOpenRow[size_t(side - 1)]) * n;
        };
        const double sh = hhWeightShare_;
        if (sh <= 0.0)
            bellGain = row(hhWeightLo_);
        else if (sh >= 1.0)
            bellGain = row(hhWeightHi_);
        else
        {
            const double* g0 = row(hhWeightLo_); // may be hhBellRow_ itself: blended in place
            const double* g1 = row(hhWeightHi_);
            for (size_t i = 0; i < n; ++i)
                hhBellRow_[i] = (1.0 - sh) * g0[i] + sh * g1[i];
            bellGain = hhBellRow_.data();
        }
    }

    // Coupling: weight x peak, with the band gains, brightness and bell gains, the phase and the level.
    if (zeroStart_)
        zeroStartPhases(); // ZERO START (a test): the hi-hat's strikes, FOOT and SPLASH included
    const float* excGain = excGainOn_[size_t(slotIndex)] != 0 ? excGain_.data() + size_t(slotIndex) * n : nullptr;
    const bool tilt = brightnessGainLn(slotCurve_[size_t(slotIndex)], velocity, logF1k_.data(), n_, vmArg_.data());
    if (tilt)
        vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
    for (size_t i = 0; i < n; ++i)
    {
        double m = scratchVel_[i] * peak;
        if (excGain != nullptr)
            m *= static_cast<double>(excGain[i]);
        if (tilt)
            m *= vmExp_[i];
        if (bellGain != nullptr)
            m *= bellGain[i];
        const double cr = (m * phaseCos_[i]) * calib;
        const double ci = (m * phaseSin_[i]) * calib;
        comp.Br[i] = comp.Er[i] = static_cast<float>(cr); // Br: its level for the skip threshold (no decay)
        comp.Bi[i] = comp.Ei[i] = static_cast<float>(ci);
        zr_[i] += cr;
        zi_[i] += ci;
    }
    comp.hhScale = peak * calib;
    comp.hhLevel = comp.hhScale;
    wanderScale_ = 1.0 + velocity * clamp01(1.0 - position / 0.5) * params_.edgeWanderDepth;
    edgeRateScale_ = std::max(1.0 + velocity * clamp01(1.0 - position / 0.5) * params_.edgeWanderRate, 0.1);
    comp.eps = 0.0; // its envelope is its whole decay
    std::fill(comp.epsK.begin(), comp.epsK.end(), 0.0);
    setDecayAll(comp);
    ++strikesApplied_;
    lastSlot_ = slotIndex;
    comp.tStrike = strikeTime;

    // Its envelope, with the articulation's onset shift and the ring length, to its end.
    comp.rampOn = false;
    comp.envOn = true;
    comp.frameRestart = false;
    std::fill(comp.fd.begin(), comp.fd.end(), 1.0f);
    comp.frameBlocksLeft = INT_MAX;
    const ArticulationTuning& at = slotCurve_[size_t(slotIndex)];
    const bool shift = onsetShiftOn_[size_t(slotIndex)] != 0;
    const double* dly = at.delayMs.data();
    const double* spd = at.speed.data();
    if (shift && shiftLayers_[size_t(slotIndex)] != 0)
    {
        layeredShift(at, onsetLayerT(velocity), strikeDelay_.data(), strikeSpeed_.data());
        dly = strikeDelay_.data();
        spd = strikeSpeed_.data();
    }
    comp.envShift = shift;
    comp.envRing = envRingOn_;
    if (comp.envRing)
    {
        std::copy(envRingInv_.begin(), envRingInv_.end(), comp.envRingInv.begin());
        comp.envKeep = envRingKeepS_;
    }
    // It ends when every band's envelope time reaches the end fade's zero (FOOT); a TIP or EDGE
    // strike rings on past its envelope (hiHatEnvelopeAt) to -120 dB, or ends at kHiHatMaxRingS.
    const double end = static_cast<double>(comp.hhFrames - 1) * h.frameS;
    comp.envWindow = 0.0;
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
    {
        if (comp.envShift)
        {
            comp.envDelay[j] = static_cast<float>(dly[j] * 1e-3);
            comp.envSpeed[j] = static_cast<float>(spd[j]);
        }
        if (bandEnd_[j] <= bandStart_[j])
            continue;
        double u = end; // envelope time at the end
        if (comp.envRing && comp.envRingInv[j] != 1.0 && end > comp.envKeep)
            u = comp.envKeep + (end - comp.envKeep) / comp.envRingInv[j];
        if (comp.envShift)
            u = u / static_cast<double>(comp.envSpeed[j]) + static_cast<double>(comp.envDelay[j]);
        comp.envWindow = std::max(comp.envWindow, u);
    }
    comp.hhOpens = art != 2; // TIP, EDGE and SPLASH ring on past their envelopes
    if (comp.hhOpens)
        comp.envWindow = kHiHatMaxRingS;
    // SPLASH: its envelope from its FOOT's time (struck by the pedal), else from its own.
    comp.hhSplash = art == 3;
    comp.hhEnvT0 = comp.hhSplash && splashFootNext_ >= 0.0 ? std::max(strikeTime - splashFootNext_, 0.0) : 0.0;

    // Attack band gains, as on every preset (the hi-hat's articulations all take them).
    {
        const size_t slot = size_t(slotIndex);
        const double* gm1 = attackGm1_.data() + slot * size_t(kExcitationBands);
        double gm1Max = attackGm1Max_[slot];
        bool on = attackOn_[slot] != 0;
        if (attackLayers_[slot] != 0)
        {
            layeredAttack(at, onsetLayerT(velocity), strikeAttackDb_.data());
            gm1Max = 0.0;
            for (size_t j = 0; j < size_t(kExcitationBands); ++j)
            {
                const double g = std::pow(10.0, strikeAttackDb_[j] / 20.0);
                strikeGm1_[j] = std::fabs(g - 1.0) > 1e-3 ? g - 1.0 : 0.0;
                if (bandHasModes_[j])
                    gm1Max = std::max(gm1Max, std::fabs(strikeGm1_[j]));
            }
            gm1 = strikeGm1_.data();
            on = gm1Max > 0.0;
        }
        comp.onsetOn = on;
        comp.gm1Max = 0.0;
        if (on)
        {
            comp.onsetTau = attackTauS_[slot];
            for (size_t i = 0; i < n; ++i)
                comp.gm1[i] = static_cast<float>(gm1[modeBand_[i]]);
            comp.gm1Max = gm1Max;
        }
    }
    comp.settled = false;
    comp.ptMax = 0.0;

    // The pedal: a strike more open than the pedal later is damped further (the choke); a TIP or
    // EDGE strike less open than the pedal later opens up (HiHat.level_step).
    // SPLASH is struck as fully open (its capture ends with the foot up), its rates at 1; its own
    // choke follows the highest openness since its strike (hhOMax).
    const double oStrike = comp.hhSplash ? 1.0 : open;
    comp.hhOMax = open;
    comp.hhOpen = oStrike;
    comp.hhOpened = false;
    comp.hhOpenRef = oStrike;
    comp.hhRingFloor = comp.hhOpens ? hhRingFloor_ : 0.0;
    comp.hhChoke = oStrike > 0.0;
    comp.hhChokeT = strikeTime;
    comp.hhT1 = -1.0;
    comp.hhGain.fill(1.0);
    comp.hhGain1.fill(1.0);
    comp.hhExtra.fill(0.0);
    comp.hhLogRate.fill(0.0);
    if (comp.hhChoke || comp.hhOpens)
        hiHatRate(oStrike, comp.hhRate0.data(), comp.hhRingFloor);
    comp.hhRateRef = comp.hhRate0;
#if CYMBALIS_TUNING
    onsetPeaks(comp, slotIndex);
#endif
    if (lfOn_)
        lfAcc_.add(strikeTime, params_.lfTau,
                   velocity * (position <= 0.25 ? params_.lfWEdge : (position >= 0.75 ? params_.lfWBell : params_.lfWBow)));
    if (mfOn_)
        mfAcc_.add(strikeTime, params_.mfTau,
                   velocity * (position <= 0.25 ? params_.mfWEdge : (position >= 0.75 ? params_.mfWBell : params_.mfWBow)));
    if (wanderOn_)
        tauRate_ = params_.wanderRateHz * wanderRate(strikeTime);
    // TIP OPEN TICK: the TIP's stick click raised by value x its openness (dB).
    const double tick = art == 0 && open > 0.0 && hhTipOpenTickDb_ != 0.0 ? std::pow(10.0, hhTipOpenTickDb_ * open / 20.0) : 1.0;
    startStick(slotIndex, velocity, position, calib * tick);
    freeStarted_ = false;
    freePos_ = 0;
    startFreePhase();
    CYM_PROF_END(strike);
}

// ===================================================================================
// SHARED BLOOM (docs/TUNING.md, "Shared bloom"; docs/PORT_MAP.md, live-engine decision 28). The
// recorded edge band envelopes as one bloom state for the whole cymbal: a strike on a silent
// cymbal plays as without it (an edge strike records a fresh bloom); a strike on a ringing one
// keeps its own onset, and at the first control point 60 ms after the latest strike the cymbal is
// located on the single-strike edge trajectories T_b(v, tau) = sum |coupling(v)|^2 env_b(v, tau)^2
// from its band energies above 1 kHz. The strikes' rim drive decides how far back the bloom goes;
// each band's explained share then follows the shared trajectory and the rest carries on as it
// would have, both anchored so that every level is continuous at the merge.

// An NPZ strike's coupling (npzCoupling) for n modes.
void FastEngine::npzCouplingOf(const EdgeNpz& z, int n, const double* velw, const double* remapTable, double remapExp,
                               double velocity, double* out) noexcept
{
    const int nv = static_cast<int>(z.velocities.size());
    const double v0 = z.velocities.front(), v1 = z.velocities.back();
    const double u = clamp01((velocity - v0) / (v1 - v0));
    const double x = remapExp == 0.5 ? std::sqrt(u) : std::pow(u, remapExp);
    const double mapped = numpyInterp(x, remapTable, z.velocities.data(), nv, 1);
    double peak = 0.0;
    for (int i = 0; i < n; ++i)
    {
        out[i] = numpyInterp(mapped, z.velocities.data(), velw + i, nv, n);
        peak = std::max(peak, out[i]);
    }
    if (z.normalize && peak > 1e-12)
        for (int i = 0; i < n; ++i)
            out[i] = out[i] / peak;
}

// The coupling part of T_b, per slot, grid velocity and envelope band (bloomCouplingTable).
// Scratch: dscr 4 n + the NPZ velocities, fscr n. Does not allocate.
void FastEngine::bloomCouplingInto(const BakeData& b, const Tuning& t, const double* velw, double* out, double* dscr,
                                   float* fscr) noexcept
{
    const EdgeNpz& z = b.edgeNpz;
    const int n = b.numModes, nv = static_cast<int>(z.velocities.size()), nb = z.numBands;
    const int slots = static_cast<int>(b.slots.size());
    double* cpl = dscr;
    double* lnF = dscr + n;
    double* arg = dscr + 2 * n;
    double* ex = dscr + 3 * n;
    double* remap = dscr + 4 * n;
    // As the engine: the tuning's remap exponent where it sets one, else the bake's.
    const double rx = t.cymbal.edgeRemapExponent > 0.0 ? t.cymbal.edgeRemapExponent : z.remapExponent;
    const double v0 = z.velocities.front(), v1 = z.velocities.back();
    for (int k = 0; k < nv; ++k)
    {
        const double u = (z.velocities[size_t(k)] - v0) / (v1 - v0);
        remap[k] = rx == 0.5 ? std::sqrt(u) : std::pow(u, rx);
    }
    for (int i = 0; i < n; ++i)
        lnF[i] = std::log(b.freqHz[size_t(i)] / 1000.0);
    std::fill(out, out + size_t(slots) * size_t(kBloomVel) * size_t(nb), 0.0);
    for (int s = 0; s < slots && s < kMaxArticulations; ++s)
    {
        const ArticulationTuning& a = t.articulations[size_t(s)];
        const bool exc = hasBandGains(a);
        if (exc)
            excitationModeGains(a, b.freqHz.data(), n, fscr);
        const double trim = std::pow(10.0, a.levelDb / 20.0);
        for (int iv = 0; iv < kBloomVel; ++iv)
        {
            const double v = v0 + (v1 - v0) * iv / (kBloomVel - 1);
            npzCouplingOf(z, n, velw, remap, rx, v, cpl);
            const double lvl = numpyScalarPower(v, z.levelVelGainPower);
            const double curveDb = velocityCurveDb(a, v);
            const double calib = b.slots[size_t(s)].calibScalar * trim * (curveDb != 0.0 ? std::pow(10.0, curveDb / 20.0) : 1.0);
            const bool tilt = brightnessGainLn(a, v, lnF, n, arg);
            if (tilt)
                vecmath::expArray(arg, ex, n);
            double* row = out + (size_t(s) * size_t(kBloomVel) + size_t(iv)) * size_t(nb);
            // The bake's own modes: with DOUBLETS a strike splits each parent's coupling between it
            // and its twin with the pair's energy kept, so a twin lane (a copy of its parent's
            // values in a twin bake) adds nothing to the band's sum.
            const int nOwn = b.twinsBuilt ? b.numBaseModes : n;
            for (int i = 0; i < nOwn; ++i)
            {
                double m = cpl[i] * lvl;
                if (exc)
                    m *= static_cast<double>(fscr[i]);
                if (tilt)
                    m *= ex[i];
                const double c = m * calib;
                row[z.bandIndex[size_t(i)]] += c * c;
            }
        }
    }
    for (size_t k = 0; k < size_t(slots) * size_t(kBloomVel) * size_t(nb); ++k)
        out[k] = out[k] > 0.0 ? std::log(out[k]) : -1000.0;
    // The edge tail (docs/PORT_MAP.md, decision 29), while the bloom is on: per grid velocity, envelope band
    // and tail grid time, ln of the band's mean squared tail gain weighted by |coupling|^2, each grid velocity
    // with its own row mix (the bake's modes; the same for every slot: a slot's excitation gains and
    // brightness tilt barely change across one band). T_b = coupling part x envelope^2 x this.
    if (b.edgeTail.present)
    {
        const EdgeTailData& d = b.edgeTail;
        const int G = tailGridSize(d);
        double* tail = out + size_t(slots) * size_t(kBloomVel) * size_t(nb);
        std::fill(tail, tail + size_t(kBloomVel) * size_t(nb) * size_t(G), 0.0);
        if (! t.cymbal.edgeSharedBloom || nb > kMaxEnvBandsTwins)
            return;
        const int nOwn = b.twinsBuilt ? b.numBaseModes : n;
        const size_t ns = size_t(d.numSnaps), nn = size_t(n);
        double* p = lnF; // scratch: each mode's share of the second row, then the gains' exponents
        double* A = arg;
        double* B = ex;
        std::array<double, kMaxEnvBandsTwins> wsum {}, num {};
        for (int iv = 0; iv < kBloomVel; ++iv)
        {
            const double v = v0 + (v1 - v0) * iv / (kBloomVel - 1);
            npzCouplingOf(z, n, velw, remap, rx, v, cpl);
            int j = 0;
            double w = 0.0;
            tailRows(z, remap, rx, v, j, w);
            const int j1 = std::min(j + 1, nv - 1);
            std::fill(wsum.begin(), wsum.end(), 0.0);
            for (int i = 0; i < nOwn; ++i)
            {
                const double a0 = (1.0 - w) * velw[size_t(j) * nn + size_t(i)], a1 = w * velw[size_t(j1) * nn + size_t(i)];
                p[i] = a0 + a1 > 1e-30 ? a1 / (a0 + a1) : -1.0;
                wsum[size_t(z.bandIndex[size_t(i)])] += cpl[i] * cpl[i];
            }
            const double* r0 = d.lnGain.data() + size_t(j) * ns * nn;
            const double* r1 = d.lnGain.data() + size_t(j1) * ns * nn;
            for (int gi = 1; gi < G; ++gi)
            {
                const double te = tailGridTime(d, gi);
                if (te <= d.timesS[0])
                {
                    const double x = (te - d.startS) / (d.timesS[0] - d.startS);
                    for (int i = 0; i < nOwn; ++i)
                    {
                        A[i] = r0[i] * x;
                        B[i] = r1[i] * x;
                    }
                }
                else
                {
                    size_t s = 0;
                    while (s + 1 < ns && d.timesS[s + 1] < te)
                        ++s;
                    const double f = s + 1 < ns ? (te - d.timesS[s]) / (d.timesS[s + 1] - d.timesS[s]) : 0.0;
                    const size_t s1 = std::min(s + 1, ns - 1);
                    for (int i = 0; i < nOwn; ++i)
                    {
                        const double x0 = r0[s * nn + size_t(i)], x1 = r1[s * nn + size_t(i)];
                        A[i] = x0 + (r0[s1 * nn + size_t(i)] - x0) * f;
                        B[i] = x1 + (r1[s1 * nn + size_t(i)] - x1) * f;
                    }
                }
                vecmath::expArray(A, A, nOwn);
                vecmath::expArray(B, B, nOwn);
                std::fill(num.begin(), num.end(), 0.0);
                for (int i = 0; i < nOwn; ++i)
                {
                    const double g = p[i] < 0.0 ? 1.0 : (1.0 - p[i]) * A[i] + p[i] * B[i];
                    num[size_t(z.bandIndex[size_t(i)])] += cpl[i] * cpl[i] * g * g;
                }
                for (int band = 0; band < nb; ++band)
                    tail[(size_t(iv) * size_t(nb) + size_t(band)) * size_t(G) + size_t(gi)] =
                        wsum[size_t(band)] > 0.0 && num[size_t(band)] > 0.0 ? std::log(num[size_t(band)] / wsum[size_t(band)]) : 0.0;
            }
        }
    }
}

// The edge tail's grid (decision 29): start_s, then each snapshot interval in equal steps of at most kTailGridS.
int FastEngine::tailGridSize(const EdgeTailData& d) noexcept
{
    int g = 1;
    double lo = d.startS;
    for (const double hi : d.timesS)
    {
        g += std::max(1, static_cast<int>(std::ceil((hi - lo) / kTailGridS - 1e-9)));
        lo = hi;
    }
    return g;
}

double FastEngine::tailGridTime(const EdgeTailData& d, int i) noexcept
{
    double lo = d.startS;
    int base = 0;
    for (const double hi : d.timesS)
    {
        const int m = std::max(1, static_cast<int>(std::ceil((hi - lo) / kTailGridS - 1e-9)));
        if (i <= base + m)
            return lo + (hi - lo) * (i - base) / m;
        base += m;
        lo = hi;
    }
    return lo;
}

int FastEngine::tailGridCell(const EdgeTailData& d, double te, double& frac) noexcept
{
    double lo = d.startS;
    int base = 0;
    for (const double hi : d.timesS)
    {
        const int m = std::max(1, static_cast<int>(std::ceil((hi - lo) / kTailGridS - 1e-9)));
        if (te <= hi)
        {
            const double u = (te - lo) / (hi - lo) * m;
            const int i = std::min(std::max(static_cast<int>(u), 0), m - 1);
            frac = u - i;
            return base + i;
        }
        base += m;
        lo = hi;
    }
    frac = 1.0;
    return base - 1;
}

// SHARED BLOOM's tail part (bloomCouplingInto) at grid velocity vi, band and envelope time te (0 up to start_s,
// held after the last snapshot, linear between grid times).
double FastEngine::tailLnF(int vi, int band, double te) const noexcept
{
    if (bloomTailG_ == 0 || ! (te > tailStart_))
        return 0.0;
    const int G = bloomTailG_;
    const double* f = bloomCoup_.data() + bloomCoupN_ + (size_t(vi) * size_t(envBands_) + size_t(band)) * size_t(G);
    if (te >= tailT_.back())
        return f[G - 1];
    double fr = 0.0;
    const int i = tailGridCell(bake_->edgeTail, te, fr);
    return f[i] + (f[i + 1] - f[i]) * fr;
}

// The coarse pass's table with the tail part (decision 29): bloomLog_ = bloomLogEnv_ + its ln F at each frame.
void FastEngine::bloomTailFold() noexcept
{
    if (bloomTailG_ == 0)
        return;
    const EdgeNpz& z = bake_->edgeNpz;
    const int nf = bloomFrames_, nc = (kBloomVel - 1) / kBloomCoarse + 1;
    const size_t nfit = bloomFit_.size();
    for (int c = 0; c < nc; ++c)
        for (size_t fb = 0; fb < nfit; ++fb)
        {
            const size_t row = (size_t(c) * nfit + fb) * size_t(nf);
            for (int k = 0; k < nf; ++k)
                bloomLog_[row + size_t(k)] = bloomLogEnv_[row + size_t(k)] +
                                             static_cast<float>(tailLnF(c * kBloomCoarse, bloomFit_[fb], k * z.frameDurS));
        }
}

void FastEngine::bloomCouplingTable(const BakeData& b, const Tuning& t, const double* velw, std::vector<double>& out)
{
    if (! b.edgeNpz.present || b.hihat.present)
    {
        out.clear();
        return;
    }
    const size_t n = size_t(b.numModes);
    std::vector<double> ownVelw;
    if (velw == nullptr)
    {
        ownVelw.resize(b.edgeNpz.velw.size());
        edgeVoiceVelw(b, t.cymbal.edgeVoiceFromBow, ownVelw.data());
        velw = ownVelw.data();
    }
    std::vector<double> dscr(4 * n + b.edgeNpz.velocities.size() + 8);
    std::vector<float> fscr(n);
    const size_t tail = b.edgeTail.present ? size_t(kBloomVel) * size_t(b.edgeNpz.numBands) * size_t(tailGridSize(b.edgeTail)) : 0;
    out.assign(b.slots.size() * size_t(kBloomVel) * size_t(b.edgeNpz.numBands) + tail, 0.0); // + the edge tail's part
    bloomCouplingInto(b, t, velw, out.data(), dscr.data(), fscr.data());
}

// Constructor (allocates): the grid velocities' envelope rows, scale and band peaks, the bands the
// bloom acts on, the coarse pass's log table, the coupling part for the bake's tuning, scratch.
void FastEngine::bloomTables()
{
    const BakeData& b = *bake_;
    const EdgeNpz& z = b.edgeNpz;
    const int nb = z.numBands, nf = z.numFrames, nv = static_cast<int>(z.velocities.size());
    bloomFrames_ = nf;
    bloomVel_.assign(size_t(kBloomVel), 0.0);
    bloomVt_.assign(size_t(kBloomVel), 0.0);
    bloomScale_.assign(size_t(kBloomVel), 1.0);
    bloomV0_.assign(size_t(kBloomVel), 0);
    bloomPk_.assign(size_t(kBloomVel) * size_t(nb), 0.0);
    const double vLo = z.velocities.front(), vHi = z.velocities.back();
    for (int iv = 0; iv < kBloomVel; ++iv)
    {
        const double v = vLo + (vHi - vLo) * iv / (kBloomVel - 1);
        bloomVel_[size_t(iv)] = v;
        // As startEnvelope: the rows either side of v, the weight of the second, 1 / the peak.
        int V0 = 0;
        double Vt = 0.0;
        if (v <= z.velocities.front())
            V0 = 0;
        else if (v >= z.velocities.back())
        {
            V0 = nv - 2;
            Vt = 1.0;
        }
        else
        {
            int j = static_cast<int>(std::upper_bound(z.velocities.begin(), z.velocities.end(), v) - z.velocities.begin()) - 1;
            j = std::min(std::max(j, 0), nv - 2);
            V0 = j;
            Vt = (v - z.velocities[size_t(j)]) / (z.velocities[size_t(j) + 1] - z.velocities[size_t(j)]);
        }
        bloomV0_[size_t(iv)] = V0;
        bloomVt_[size_t(iv)] = Vt;
        const double* r0 = z.envelopes.data() + size_t(V0) * size_t(nf) * size_t(nb);
        const double* r1 = r0 + size_t(nf) * size_t(nb);
        double peak = 0.0;
        for (int i = 0; i < nf * nb; ++i)
            peak = std::max(peak, r0[i] + (r1[i] - r0[i]) * Vt);
        bloomScale_[size_t(iv)] = peak > 1e-12 ? 1.0 / peak : 1.0;
        for (int band = 0; band < nb; ++band)
        {
            double m = 0.0;
            for (int k = 0; k < nf; ++k)
            {
                const size_t at = size_t(k) * size_t(nb) + size_t(band);
                m = std::max(m, r0[at] + (r1[at] - r0[at]) * Vt);
            }
            const double corr = z.rmsCorrection.empty() ? 1.0 : z.rmsCorrection[size_t(band)];
            bloomPk_[size_t(iv) * size_t(nb) + size_t(band)] = m * bloomScale_[size_t(iv)] * corr;
        }
    }
    bloomBandOn_.assign(size_t(nb), 0);
    bloomFit_.clear();
    for (int band = 0; band < nb; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] > bandStart_[bs] && b.freqHz[size_t((bandStart_[bs] + bandEnd_[bs] - 1) / 2)] >= kBloomLoHz)
        {
            bloomBandOn_[bs] = 1;
            bloomFit_.push_back(band);
        }
    }
    // DOUBLETS' twin lanes by their parent's band (the twin bake's band index; none without twins).
    bloomTwinOff_.assign(size_t(nb) + 1, 0);
    bloomTwinIdx_.clear();
    for (int i = nBase_; i < n_; ++i)
    {
        const int band = z.bandIndex[size_t(i)];
        if (band >= 0 && band < nb && bandEnd_[size_t(band)] > bandStart_[size_t(band)])
            ++bloomTwinOff_[size_t(band) + 1];
    }
    for (int band = 0; band < nb; ++band)
        bloomTwinOff_[size_t(band) + 1] += bloomTwinOff_[size_t(band)];
    bloomTwinIdx_.assign(size_t(bloomTwinOff_[size_t(nb)]), 0);
    {
        std::vector<int> fill(bloomTwinOff_.begin(), bloomTwinOff_.end() - 1);
        for (int i = nBase_; i < n_; ++i)
        {
            const int band = z.bandIndex[size_t(i)];
            if (band >= 0 && band < nb && bandEnd_[size_t(band)] > bandStart_[size_t(band)])
                bloomTwinIdx_[size_t(fill[size_t(band)]++)] = i;
        }
    }
    const int nc = (kBloomVel - 1) / kBloomCoarse + 1;
    const size_t nfit = bloomFit_.size();
    bloomLog_.assign(size_t(nc) * nfit * size_t(nf), 0.0f);
    for (int c = 0; c < nc; ++c)
    {
        const int iv = c * kBloomCoarse;
        for (size_t fb = 0; fb < nfit; ++fb)
        {
            const int band = bloomFit_[fb];
            float* row = bloomLog_.data() + (size_t(c) * nfit + fb) * size_t(nf);
            for (int k = 0; k < nf; ++k)
            {
                const double x = bloomEnvGrid(iv, band, k * z.frameDurS);
                row[k] = static_cast<float>(2.0 * std::log(std::max(x, 1e-150)));
            }
        }
    }
    // The coarse pass's steps: every frame up to the longest window the tuning allows (Window up
    // to 30 s, times the ring length's stretch up to 2), past the data's end too (its last frame
    // held, as envelopeAt reads it).
    bloomSteps_ = std::max(nf, static_cast<int>(std::ceil(60.0 / z.frameDurS))) + 2;
    bloomIdx_.assign(nfit * size_t(bloomSteps_), 0);
    bloomFr_.assign(nfit * size_t(bloomSteps_), 0.0f);
    for (auto* v : {&bloomM_, &bloomW2_, &bloomEsh_, &bloomLam_, &bloomEs0_, &bloomEs1_, &bloomLnM_})
        v->assign(size_t(nb), 0.0);
    bloomErr_.assign(size_t(bloomSteps_), 0.0f);
    bloomEm_.assign(size_t(nPad_), 0.0f);
    bloomEm2_.assign(size_t(nPad_), 0.0f);
    bloomRingInv_.assign(size_t(nb), 1.0);
    bloomScrD_.assign(4 * size_t(n_) + z.velocities.size() + 8, 0.0);
    bloomScrF_.assign(size_t(n_), 0.0f);
    // The coupling part, then (the edge tail, decision 29) its tail part, and the coarse pass's table with it.
    bloomCoupN_ = b.slots.size() * size_t(kBloomVel) * size_t(nb);
    bloomTailG_ = tailOn_ ? tailGridSize(b.edgeTail) : 0;
    bloomCoup_.assign(bloomCoupN_ + size_t(kBloomVel) * size_t(nb) * size_t(bloomTailG_), 0.0);
    bloomCouplingInto(b, b.tuning, velw_.data(), bloomCoup_.data(), bloomScrD_.data(), bloomScrF_.data());
    bloomCoupLin_.resize(bloomCoupN_);
    for (size_t k = 0; k < bloomCoupN_; ++k)
        bloomCoupLin_[k] = std::exp(bloomCoup_[k]);
    if (bloomTailG_ > 0)
    {
        bloomLogEnv_ = bloomLog_;
        bloomTailFold();
    }
}

// A grid velocity's band envelope at envelope time te (as envelopeAt reads a strike's).
double FastEngine::bloomEnvGrid(int vi, int band, double te) const noexcept
{
    const EdgeNpz& z = bake_->edgeNpz;
    const int nf = z.numFrames, nb = z.numBands;
    const double kf = std::min(std::max(te / z.frameDurS, 0.0), static_cast<double>(nf - 1));
    const int k0 = static_cast<int>(kf);
    const int k1 = std::min(k0 + 1, nf - 1);
    const double fr = kf - k0;
    const double Vt = bloomVt_[size_t(vi)];
    const double* r0 = z.envelopes.data() + size_t(bloomV0_[size_t(vi)]) * size_t(nf) * size_t(nb);
    const double* r1 = r0 + size_t(nf) * size_t(nb);
    auto at = [&](int k) {
        const size_t i = size_t(k) * size_t(nb) + size_t(band);
        return r0[i] + (r1[i] - r0[i]) * Vt;
    };
    const double corr = z.rmsCorrection.empty() ? 1.0 : z.rmsCorrection[size_t(band)];
    return (at(k0) * (1.0 - fr) + at(k1) * fr) * bloomScale_[size_t(vi)] * corr;
}

// Bloom time to envelope time: the onset shift and the ring length of the edge strike that set
// the bloom, as a strike's own envelope reads them.
double FastEngine::bloomTau(int band, double tau) const noexcept
{
    const size_t bs = size_t(band);
    double te = tau;
    if (bloomShift_)
    {
        const size_t j = npzShiftBand_[bs];
        te = (te - static_cast<double>(bloomDelay_[j])) * static_cast<double>(bloomSpeed_[j]);
    }
    if (bloomRing_ && bloomRingInv_[bs] != 1.0 && te > bloomKeep_)
        te = bloomKeep_ + (te - bloomKeep_) * bloomRingInv_[bs];
    return te;
}

// The shared envelope of a band at engine time t; past the bloom's window it rings on from its
// last value at the band's mean decay rate.
double FastEngine::bloomShared(int band, double t) const noexcept
{
    const double tau = t - bloomT0_;
    if (tau <= bloomWindow_)
        return bloomEnvGrid(bloomVi_, band, bloomTau(band, tau));
    return bloomEnvGrid(bloomVi_, band, bloomTau(band, bloomWindow_)) * std::exp(bloomLam_[size_t(band)] * (tau - bloomWindow_));
}

// What carries on as before in a band of a joined strike (not bPlain), relative to its value at
// the merge: its own envelope (held at its window's end and rung on from there at the band's mean
// decay), or, with bOwn0 0, a plain ring at that decay from the merge.
double FastEngine::bloomOwn(const Component& c, int band, double t) const noexcept
{
    const size_t bs = size_t(band);
    const double lam = bloomLam_[bs];
    if (! (c.bOwn0[bs] > 0.0f))
        return std::exp(lam * (t - c.bTm));
    double teo = t - c.tStrike;
    const double over = teo - c.bOwnWin;
    if (over > 0.0)
        teo = c.bOwnWin;
    if (c.envShift)
    {
        const size_t j = npzShiftBand_[bs];
        teo = (teo - static_cast<double>(c.envDelay[j])) * static_cast<double>(c.envSpeed[j]);
    }
    if (c.envRing)
        teo = ringTime(c, band, teo);
    return envelopeAt(c, band, teo) * (over > 0.0 ? std::exp(lam * over) : 1.0) / static_cast<double>(c.bOwn0[bs]);
}

// A joined strike's level per mode at t: em = sqrt((bA es)^2 + (bP own)^2).
void FastEngine::bloomModesAt(const Component& c, double t, float* em, bool tail) const noexcept
{
    // The edge tail (decision 29), a joined edge strike in its own envelope: per mode its shared part at
    // the bloom's envelope time, its own part at its own, each relative to the latest merge.
    const bool tl = tail && c.tailOn && ! c.bPlain;
    const float* gs = nullptr;
    const float* go = nullptr;
    const double glide = tl ? std::exp(-std::max(t - c.bTm, 0.0) / kTailGlideS) : 0.0;
    if (tl)
    {
        gs = tailAt(c, c.tcShared, t, true, bloomGen_);
        go = tailAt(c, c.tcOwn, t, false, 0);
    }
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        const double a = static_cast<double>(c.bA[bs]) * bloomShared(band, t);
        const double P = static_cast<double>(c.bP[bs]);
        if (! c.bPlain)
        {
            const double p = P * bloomOwn(c, band, t);
            if (tl)
            {
                for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
                {
                    const double x = a * (gs != nullptr ? gs[k] : 1.0f), y = p * (go != nullptr ? go[k] : 1.0f);
                    const double r = 1.0 + (static_cast<double>(c.tailR[size_t(k)]) - 1.0) * glide;
                    em[k] = static_cast<float>(r * std::sqrt(x * x + y * y));
                }
                continue;
            }
            std::fill(em + bandStart_[bs], em + bandEnd_[bs], static_cast<float>(std::sqrt(a * a + p * p)));
            continue;
        }
        if (c.bOT == t)
        {
            const float a2 = static_cast<float>(a * a), Pf = static_cast<float>(P);
            const float* __restrict bo = c.bO.data();
            for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
            {
                const float p = Pf * bo[k];
                em[k] = std::sqrt(a2 + p * p);
            }
            continue;
        }
        for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
        {
            const size_t i = size_t(k);
            const double p = P * std::exp(negLambda_[i] * c.epsK[i] * (t - c.bTm));
            em[k] = static_cast<float>(std::sqrt(a * a + p * p));
        }
    }
    if (bloomTwinIdx_.empty())
        return;
    // DOUBLETS' twins, in their parent's band: its level (shared part and own envelope); a plain
    // ring's own part per twin, at its own decay.
    if (! c.bPlain)
    {
        copyToTwins(em);
        return;
    }
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        if (bloomTwinOff_[bs] == bloomTwinOff_[bs + 1])
            continue;
        const double a = static_cast<double>(c.bA[bs]) * bloomShared(band, t);
        const double P = static_cast<double>(c.bP[bs]);
        for (int o = bloomTwinOff_[bs]; o < bloomTwinOff_[bs + 1]; ++o)
        {
            const size_t i = size_t(bloomTwinIdx_[size_t(o)]);
            const double own = c.bOT == t ? static_cast<double>(c.bO[i]) : std::exp(negLambda_[i] * c.epsK[i] * (t - c.bTm));
            const double p = P * own;
            em[i] = static_cast<float>(std::sqrt(a * a + p * p));
        }
    }
}

// The shared envelope of every band at a block's ends, once per block.
void FastEngine::bloomEsCache(double t0, double t1) noexcept
{
    if (bloomEsT0_ == t0 && bloomEsT1_ == t1)
        return;
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        bloomEs0_[bs] = bloomShared(band, t0);
        bloomEs1_[bs] = bloomShared(band, t1);
    }
    bloomEsT0_ = t0;
    bloomEsT1_ = t1;
}

// A joined strike's levels at a block's ends (em0, em1). A plain ring's own part steps by its
// per-block decay (dmul), from its value at the block's start (bO, at bOT).
void FastEngine::bloomBlock(Component& c, double t0, double t1) noexcept
{
    bloomEsCache(t0, t1);
    if (! c.bPlain)
    {
        // The edge tail (decision 29): as bloomModesAt, at both ends.
        const float* gs0 = nullptr;
        const float* gs1 = nullptr;
        const float* go0 = nullptr;
        const float* go1 = nullptr;
        double glide0 = 0.0, glide1 = 0.0;
        if (c.tailOn)
        {
            glide0 = std::exp(-std::max(t0 - c.bTm, 0.0) / kTailGlideS);
            glide1 = std::exp(-std::max(t1 - c.bTm, 0.0) / kTailGlideS);
            // (a run advances in time order: each part's block start, kept, then its end)
            if (const float* g = tailAt(c, c.tcShared, t0, true, bloomGen_))
                gs0 = static_cast<const float*>(std::memcpy(tailOut_[0].data(), g, sizeof(float) * size_t(nBase_)));
            gs1 = tailAt(c, c.tcShared, t1, true, bloomGen_);
            if (const float* g = tailAt(c, c.tcOwn, t0, false, 0))
                go0 = static_cast<const float*>(std::memcpy(tailOut_[1].data(), g, sizeof(float) * size_t(nBase_)));
            go1 = tailAt(c, c.tcOwn, t1, false, 0);
        }
        // Its own part at the block's start is the last block's end value (bO per band, at bOT).
        const bool same = c.bOT == t0;
        for (int band = 0; band < envBands_; ++band)
        {
            const size_t bs = size_t(band);
            if (bandEnd_[bs] <= bandStart_[bs])
                continue;
            const double A = c.bA[bs], P = c.bP[bs];
            const double a0 = A * bloomEs0_[bs], a1 = A * bloomEs1_[bs];
            const double o0 = same ? static_cast<double>(c.bO[bs]) : bloomOwn(c, band, t0), o1 = bloomOwn(c, band, t1);
            c.bO[bs] = static_cast<float>(o1);
            const double p0 = P * o0, p1 = P * o1;
            if (c.tailOn)
            {
                for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
                {
                    const double R = static_cast<double>(c.tailR[size_t(k)]) - 1.0;
                    const double x0 = a0 * (gs0 != nullptr ? gs0[k] : 1.0f), y0 = p0 * (go0 != nullptr ? go0[k] : 1.0f);
                    const double x1 = a1 * (gs1 != nullptr ? gs1[k] : 1.0f), y1 = p1 * (go1 != nullptr ? go1[k] : 1.0f);
                    c.em0[size_t(k)] = static_cast<float>((1.0 + R * glide0) * std::sqrt(x0 * x0 + y0 * y0));
                    c.em1[size_t(k)] = static_cast<float>((1.0 + R * glide1) * std::sqrt(x1 * x1 + y1 * y1));
                }
                continue;
            }
            std::fill(c.em0.begin() + bandStart_[bs], c.em0.begin() + bandEnd_[bs], static_cast<float>(std::sqrt(a0 * a0 + p0 * p0)));
            std::fill(c.em1.begin() + bandStart_[bs], c.em1.begin() + bandEnd_[bs], static_cast<float>(std::sqrt(a1 * a1 + p1 * p1)));
        }
        if (! bloomTwinIdx_.empty()) // twins: their parent's band
        {
            copyToTwins(c.em0.data());
            copyToTwins(c.em1.data());
        }
        c.bOT = t1;
        return;
    }
    if (c.bOT != t0)
    {
        // A new control grid (a strike): its own ring here, once.
        for (int k = 0; k < n_; ++k)
            vmArg_[size_t(k)] = negLambda_[size_t(k)] * c.epsK[size_t(k)] * (t0 - c.bTm);
        vecmath::expArray(vmArg_.data(), vmExp_.data(), n_);
        for (int k = 0; k < n_; ++k)
            c.bO[size_t(k)] = static_cast<float>(vmExp_[size_t(k)]);
    }
    for (int band = 0; band < envBands_; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        const float A = c.bA[bs], P = c.bP[bs];
        const float a0 = A * static_cast<float>(bloomEs0_[bs]), a1 = A * static_cast<float>(bloomEs1_[bs]);
        const float a02 = a0 * a0, a12 = a1 * a1;
        float* __restrict bo = c.bO.data();
        float* __restrict m0 = c.em0.data();
        float* __restrict m1 = c.em1.data();
        const float* __restrict dm = c.dmul.data();
        auto lane = [&](int k) {
            const float o0 = bo[k], o1 = o0 * dm[k];
            const float p0 = P * o0, p1 = P * o1;
            m0[k] = std::sqrt(a02 + p0 * p0);
            m1[k] = std::sqrt(a12 + p1 * p1);
            bo[k] = o1;
        };
        for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
            lane(k);
        for (int o = bloomTwinOff_[bs]; o < bloomTwinOff_[bs + 1]; ++o) // DOUBLETS' twins
            lane(bloomTwinIdx_[size_t(o)]);
    }
    c.bOT = t1;
}

// The search's distance at grid velocity vi and bloom time tau: over the fit bands, the squared
// difference of ln M_b (bloomLnM_; NaN: left out) and ln T_b, T_b floored at lnFloor.
double FastEngine::bloomErr(int vi, double tau, double lnFloor) const noexcept
{
    const size_t nb = size_t(envBands_);
    const double* coup = bloomCoupLin_.data() + (size_t(bloomSlot_) * size_t(kBloomVel) + size_t(vi)) * nb;
    const double floorLin = std::exp(lnFloor);
    double err = 0.0;
    for (int band : bloomFit_)
    {
        const double lnM = bloomLnM_[size_t(band)];
        if (std::isnan(lnM))
            continue;
        const double te = bloomTau(band, tau);
        const double e = bloomEnvGrid(vi, band, te);
        const double tb = coup[size_t(band)] * e * e;
        const double d = lnM - std::log(std::max(bloomTailG_ > 0 ? tb * std::exp(tailLnF(vi, band, te)) : tb, floorLin)); // with the edge tail
        err += d * d;
    }
    return err;
}

// Rim drive of a strike position, relative to the edge strike point: plate mode shapes of the
// CRASH 18" plate model (modes 1-16 kHz, |shape at the strike x shape at the rim|^2 summed),
// position 0 = 5 mm in from the rim, 0.5 = 140 mm (bow), 1 = 45 mm (bell); every 0.05, linear
// between. Used for every preset.
double FastEngine::bloomRimDrive(double position) noexcept
{
    static constexpr double R[21] = {1.0000, 0.4827, 0.3460, 0.2855, 0.2444, 0.2158, 0.1933,
                                     0.1741, 0.1571, 0.1427, 0.1319, 0.1202, 0.1105, 0.1015,
                                     0.0955, 0.0897, 0.0850, 0.0724, 0.0365, 0.0264, 0.0254};
    const double x = clamp01(position) * 20.0;
    const int i = std::min(static_cast<int>(x), 19);
    return R[i] + (R[i + 1] - R[i]) * (x - i);
}

// At a strike, after its set-up (its coupling in Br/Bi, its envelope settings): rule 1, a strike
// on a silent cymbal (ringing more than 30 dB under the strike's own band energy) plays as without
// the bloom, and an edge strike records a fresh bloom; else the strike asks for a merge 60 ms on
// (pushing on one already asked for), if it is an edge strike or a bloom is running.
void FastEngine::bloomStrike(const Component& comp, int slot, double t, double position, double eNow) noexcept
{
    const BakeData& b = *bake_;
    const bool edge = comp.envOn && comp.npz == &b.edgeNpz;
    if (edge)
        envelopeModes(comp, t, bloomEm_.data());
    double eNew = 0.0;
    auto addNew = [&](size_t i) {
        const double g = edge ? static_cast<double>(bloomEm_[i]) : 1.0;
        eNew += (static_cast<double>(comp.Br[i]) * comp.Br[i] + static_cast<double>(comp.Bi[i]) * comp.Bi[i]) * g * g;
    };
    for (int band = 0; band < envBands_; ++band)
        for (int k = bandStart_[size_t(band)]; k < bandEnd_[size_t(band)]; ++k)
            addNew(size_t(k));
    for (const int i : bloomTwinIdx_) // DOUBLETS' twins (their parent's band)
        addNew(size_t(i));
    const bool active = t < bloomEnd_, pending = bloomPendingT_ >= 0.0;
    auto take = [&] {
        ++bloomGen_; // the edge tail's shared gains (their time base)
        bloomWindow_ = comp.envWindow;
        bloomSlot_ = slot;
        bloomShift_ = comp.envShift;
        bloomDelay_ = comp.envDelay;
        bloomSpeed_ = comp.envSpeed;
        bloomRing_ = comp.envRing;
        bloomKeep_ = comp.envKeep;
        if (comp.envRing)
            std::copy(comp.envRingInv.begin(), comp.envRingInv.end(), bloomRingInv_.begin());
    };
    if (eNow < 1e-3 * eNew)
    {
        // A silent cymbal: as without the bloom. What is left of an earlier bloom rings on as it
        // plays now, and a merge asked for before is dropped.
        bloomPendingT_ = -1.0;
        if (edge)
        {
            const double tRef = timeBase_ + static_cast<double>(baseSample_) / sr_;
            for (auto& c : components_)
                if (c.used && c.bloomJoined && &c != &comp)
                    bloomLeave(c, tRef);
            bloomT0_ = t;
            bloomEnd_ = t + comp.envWindow;
            take();
        }
        return;
    }
    if (! edge && ! active && ! pending)
        return; // a bow or bell strike with no bloom running: as without it
    if (edge)
        take();
    if (bloomSlot_ < 0)
        return;
    if (! pending)
    {
        bloomPendingEdge_ = false;
        bloomPendingR_ = 0.0;
    }
    bloomPendingEdge_ = bloomPendingEdge_ || edge;
    bloomPendingR_ = std::max(bloomPendingR_, bloomRimDrive(position));
    bloomPendingT_ = t + kBloomOnsetS;
}

// Whether a strike is joined to a bloom that is still running.
bool FastEngine::bloomInBloom(const Component& c) const noexcept
{
    return c.used && c.bloomJoined && c.envOn && timeBase_ + static_cast<double>(sampleNow_) / sr_ < bloomEnd_;
}

// A joined strike leaves the bloom (rule 8, its windows have ended; or a fresh bloom on a silent
// cymbal): from t (its amplitudes' reference time) it rings on from what it plays there, at its
// own decay, its onset gains (if any) still applied as before.
void FastEngine::bloomLeave(Component& c, double t) noexcept
{
    bloomModesAt(c, t, bloomEm_.data());
    for (int k = 0; k < n_; ++k)
    {
        const size_t i = size_t(k);
        const float g = bloomEm_[i] * c.fd[i];
        c.Br[i] = c.Er[i] * g;
        c.Bi[i] = c.Ei[i] * g;
        c.D[i] = 1.0f;
    }
    c.bloomJoined = false;
    c.bPlain = false;
    c.envOn = false;
    c.settled = false;
}

// The merge (rules 3-7), at the control point t: the cymbal's band energies, the nearest state on
// the trajectories (coarse to fine), how far back the rim drive takes the bloom, each band's
// explained share, and every ringing strike joined to it with its level continuous at t.
void FastEngine::bloomMergeNow(double t) noexcept
{
    const BakeData& b = *bake_;
    const EdgeNpz& z = b.edgeNpz;
    const int nb = envBands_;
    // Rule 3: the cymbal's band energy, every strike's played level summed incoherently: at an
    // envelope strike its in-frame decay as the last block ended (before a frame restart due at
    // this control point), as the scratch test measured it. Its band envelope here goes into its
    // em0 (the block's start, which this block's sum sets again after the merge): the level it
    // has before the bloom moves.
    std::fill(bloomM_.begin(), bloomM_.end(), 0.0);
    for (auto& c : components_)
    {
        if (! c.used || c.pending || c.cascade || c.fadeOut) // MERGE FADE's spares: the merged strike stands for them
            continue;
        const double te = t - c.tStrike;
        const float onset = c.onsetOn ? static_cast<float>(std::exp(-std::max(te, 0.0) / c.onsetTau)) : 0.0f;
        const double rho = c.rhoOn ? rhoAt(c, t) : 1.0;
        const float* __restrict gm = c.gm1.data();
        if (c.envOn)
        {
            envelopeModes(c, t, c.em0.data());
            if (c.tailOn) // the edge tail: each band's level without it, for the split (tailR is rewritten there)
                envelopeModes(c, t, c.tailR.data(), false);
            const float* __restrict er = c.Er.data();
            const float* __restrict ei = c.Ei.data();
            const float* __restrict em = c.em0.data();
            const float* __restrict fd = c.fd.data();
            for (int band = 0; band < nb; ++band)
            {
                float e = 0.0f;
                for (int k = bandStart_[size_t(band)]; k < bandEnd_[size_t(band)]; ++k)
                {
                    const float g = em[k] * fd[k] * (1.0f + gm[k] * onset);
                    e += (er[k] * er[k] + ei[k] * ei[k]) * (g * g);
                }
                for (int o = bloomTwinOff_[size_t(band)]; o < bloomTwinOff_[size_t(band) + 1]; ++o) // twins
                {
                    const int k = bloomTwinIdx_[size_t(o)];
                    const float g = em[k] * fd[k] * (1.0f + gm[k] * onset);
                    e += (er[k] * er[k] + ei[k] * ei[k]) * (g * g);
                }
                bloomM_[size_t(band)] += static_cast<double>(e) * rho * rho;
            }
        }
        else
        {
            const float* __restrict br = c.Br.data();
            const float* __restrict bi = c.Bi.data();
            const float* __restrict D = c.D.data();
            const float* __restrict rc = c.rc0.data();
            const float* __restrict rs = c.rsl.data();
            const float tf = static_cast<float>(te);
            const bool ramp = c.rampOn;
            for (int band = 0; band < nb; ++band)
            {
                float e = 0.0f;
                auto add = [&](int k) {
                    float g = D[k] * (1.0f + gm[k] * onset);
                    if (ramp)
                    {
                        const float r = rc[k] + rs[k] * tf;
                        g *= r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
                    }
                    e += (br[k] * br[k] + bi[k] * bi[k]) * (g * g);
                };
                for (int k = bandStart_[size_t(band)]; k < bandEnd_[size_t(band)]; ++k)
                    add(k);
                for (int o = bloomTwinOff_[size_t(band)]; o < bloomTwinOff_[size_t(band) + 1]; ++o) // twins
                    add(bloomTwinIdx_[size_t(o)]);
                bloomM_[size_t(band)] += static_cast<double>(e) * rho * rho;
            }
        }
    }
    double eSum = 0.0, mMax = 0.0;
    for (int band = 0; band < nb; ++band)
    {
        eSum += bloomM_[size_t(band)];
        mMax = std::max(mMax, bloomM_[size_t(band)]);
    }
    if (! (eSum > 0.0) || bloomSlot_ < 0)
        return;
    const double nan = std::numeric_limits<double>::quiet_NaN();
    for (int band = 0; band < nb; ++band)
        bloomLnM_[size_t(band)] = bloomBandOn_[size_t(band)] != 0 && bloomM_[size_t(band)] >= 1e-9 * mMax
                                      ? std::log(bloomM_[size_t(band)]) : nan;
    const double lnFloor = std::log(1e-30 * mMax);

    // Rule 3: the nearest state anywhere on the trajectories. A coarse pass (every 3rd grid
    // velocity, every 20 ms frame, from the log table), then the best coarse points refined on
    // the full grid at 5 ms.
    const double frame = z.frameDurS;
    const double tMax = std::max(bloomWindow_ - 0.05, 0.05);
    const int J = std::max(0, std::min(static_cast<int>(tMax / frame + 1e-9), bloomSteps_ - 1));
    const size_t nfit = bloomFit_.size();
    const int nf = bloomFrames_;
    const bool warp = bloomShift_ || bloomRing_;
    if (warp)
        for (size_t fb = 0; fb < nfit; ++fb)
            for (int j = 0; j <= J; ++j)
            {
                const double kf = std::min(std::max(bloomTau(bloomFit_[fb], j * frame) / frame, 0.0), static_cast<double>(nf - 1));
                const int k0 = static_cast<int>(kf);
                bloomIdx_[fb * size_t(bloomSteps_) + size_t(j)] = k0;
                bloomFr_[fb * size_t(bloomSteps_) + size_t(j)] = static_cast<float>(kf - k0);
            }
    const int nc = (kBloomVel - 1) / kBloomCoarse + 1;
    const double* coupLn = bloomCoup_.data() + size_t(bloomSlot_) * size_t(kBloomVel) * size_t(nb);
    struct Cand
    {
        double err;
        int iv, j;
    };
    std::array<Cand, (kBloomVel - 1) / kBloomCoarse + 1> best {};
    float* __restrict err = bloomErr_.data();
    const float flF = static_cast<float>(lnFloor);
    // One coarse velocity's distance at every step, in float (a pass the compiler vectorises).
    auto coarseErr = [&](int c, int iv) {
        std::fill(err, err + J + 1, 0.0f);
        const int jd = std::min(J + 1, nf); // steps inside the data; after it its last frame holds
        for (size_t fb = 0; fb < nfit; ++fb)
        {
            const int band = bloomFit_[fb];
            const double lnM = bloomLnM_[size_t(band)];
            if (std::isnan(lnM))
                continue;
            const float lm = static_cast<float>(lnM);
            const float cl = static_cast<float>(coupLn[size_t(iv) * size_t(nb) + size_t(band)]);
            const float* __restrict row = bloomLog_.data() + (size_t(c) * nfit + fb) * size_t(nf);
            if (! warp)
            {
                for (int j = 0; j < jd; ++j)
                {
                    const float v = cl + row[j];
                    const float d = lm - (v > flF ? v : flF);
                    err[j] += d * d;
                }
                const float v = cl + row[nf - 1];
                const float d = lm - (v > flF ? v : flF);
                for (int j = jd; j <= J; ++j)
                    err[j] += d * d;
            }
            else
            {
                const int* __restrict idx = bloomIdx_.data() + fb * size_t(bloomSteps_);
                const float* __restrict fr = bloomFr_.data() + fb * size_t(bloomSteps_);
                for (int j = 0; j <= J; ++j)
                {
                    const int k0 = idx[j], k1 = std::min(k0 + 1, nf - 1);
                    const float v = cl + row[k0] + (row[k1] - row[k0]) * fr[j];
                    const float d = lm - (v > flF ? v : flF);
                    err[j] += d * d;
                }
            }
        }
    };
    for (int c = 0; c < nc; ++c)
    {
        const int iv = c * kBloomCoarse;
        coarseErr(c, iv);
        int jb = 0;
        for (int j = 1; j <= J; ++j)
            if (err[j] < err[jb])
                jb = j;
        best[size_t(c)] = {static_cast<double>(err[jb]), iv, jb};
    }
    // Refine the best three coarse velocities, and at the best one its best frame at least 100 ms
    // from its best (a level can match the bloom's rise and its decay).
    std::array<Cand, 4> refine {};
    int nr = 0;
    {
        std::array<Cand, (kBloomVel - 1) / kBloomCoarse + 1> sorted = best;
        std::sort(sorted.begin(), sorted.begin() + nc, [](const Cand& a, const Cand& b) { return a.err < b.err; });
        for (int r = 0; r < std::min(3, nc); ++r)
            refine[size_t(nr++)] = sorted[size_t(r)];
        // the second basin of the best coarse velocity: its errors again
        coarseErr(sorted[0].iv / kBloomCoarse, sorted[0].iv);
        const int far = static_cast<int>(0.1 / frame + 0.5);
        int jb = -1;
        for (int j = 0; j <= J; ++j)
            if (std::abs(j - sorted[0].j) > far && (jb < 0 || err[j] < err[jb]))
                jb = j;
        if (jb >= 0)
            refine[size_t(nr++)] = {static_cast<double>(err[jb]), sorted[0].iv, jb};
    }
    double bestErr = std::numeric_limits<double>::infinity(), tauFit = 0.0;
    int ivBest = refine[0].iv;
    for (int r = 0; r < nr; ++r)
    {
        const double tc = refine[size_t(r)].j * frame;
        for (int iv = std::max(0, refine[size_t(r)].iv - (kBloomCoarse - 1));
             iv <= std::min(kBloomVel - 1, refine[size_t(r)].iv + (kBloomCoarse - 1)); ++iv)
            for (int s = -4; s <= 4; ++s)
            {
                const double tau = std::round((tc + s * kBloomStepS) / kBloomStepS) * kBloomStepS;
                if (tau < 0.0 || tau > tMax + 1e-9)
                    continue;
                const double e = bloomErr(iv, tau, lnFloor);
                if (e < bestErr)
                {
                    bestErr = e;
                    ivBest = iv;
                    tauFit = tau;
                }
            }
    }
    // Rule 4: the rim drive decides how far back the bloom goes, from its current phase (with
    // none running, from the window's end) towards the nearest state; then the best velocity there.
    const bool active = t < bloomEnd_;
    const double tCur = active ? std::max(0.0, t - bloomT0_) : tMax;
    const double tAim = tauFit < tCur ? tCur - bloomPendingR_ * (tCur - tauFit) : tauFit;
    const double tauBest = std::min(std::max(std::round(tAim / kBloomStepS) * kBloomStepS, 0.0), tMax);
    bestErr = std::numeric_limits<double>::infinity();
    for (int iv = 0; iv < kBloomVel; ++iv)
    {
        const double e = bloomErr(iv, tauBest, lnFloor);
        if (e < bestErr)
        {
            bestErr = e;
            ivBest = iv;
        }
    }
    bloomVi_ = ivBest;
    bloomT0_ = t - tauBest;
    bloomEnd_ = bloomT0_ + bloomWindow_;
    bloomEsT0_ = bloomEsT1_ = -1.0;
    ++bloomGen_;
    ++bloomMerges_;

    // Rule 5: per band the shared envelope now and the explained share w^2 = min(1, T_b / M_b)
    // (rule 6: 0 below 1 kHz); each band's mean decay rate (past a window).
    const double* coupLin = bloomCoupLin_.data() + (size_t(bloomSlot_) * size_t(kBloomVel) + size_t(ivBest)) * size_t(nb);
    for (int band = 0; band < nb; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        const double teb = bloomTau(band, tauBest);
        const double esh = bloomEnvGrid(ivBest, band, teb);
        bloomEsh_[bs] = esh;
        const double m = bloomM_[bs];
        const double tb = coupLin[bs] * esh * esh * (bloomTailG_ > 0 ? std::exp(tailLnF(ivBest, band, teb)) : 1.0); // with the edge tail
        bloomW2_[bs] = bloomBandOn_[bs] == 0 ? 0.0 : (m > 0.0 ? std::min(1.0, tb / m) : 1.0);
        double lam = 0.0;
        for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
            lam += negLambda_[size_t(k)];
        bloomLam_[bs] = lam / static_cast<double>(bandEnd_[bs] - bandStart_[bs]);
    }

    // Rule 7: who joins. Every ringing strike but the cascade component, a slot following its own
    // envelope (decision 25) and a strike still in its onset ramp (it joins at a later merge).
    for (auto& c : components_)
    {
        if (! c.used || c.pending || c.cascade || c.fadeOut) // MERGE FADE's spares: the merged strike stands for them
            continue;
        if (c.envOn && c.npz != &z)
            continue;
        const double te = t - c.tStrike;
        if (c.rampOn && te < c.ptMax)
            continue;
        if (! c.envOn || c.bPlain)
        {
            // A plain ring (a bow strike, an edge strike past its window, a strike that joined
            // from one): what it plays now becomes its coupling, per mode (its onset gains stay
            // as they were and keep fading); from here its own part is a plain ring at its own
            // decay, and a joined one's level here is 1.
            {
                float* __restrict er = c.Er.data();
                float* __restrict ei = c.Ei.data();
                if (c.envOn)
                {
                    const float* __restrict em = c.em0.data();
                    for (int k = 0; k < n_; ++k)
                    {
                        er[k] *= em[k];
                        ei[k] *= em[k];
                    }
                }
                else
                {
                    const float* __restrict br = c.Br.data();
                    const float* __restrict bi = c.Bi.data();
                    const float* __restrict D = c.D.data();
                    const float* __restrict rc = c.rc0.data();
                    const float* __restrict rs = c.rsl.data();
                    const float tf = static_cast<float>(te);
                    const bool ramp = c.rampOn;
                    for (int k = 0; k < n_; ++k)
                    {
                        float g = D[k];
                        if (ramp)
                        {
                            const float r = rc[k] + rs[k] * tf;
                            g *= r < 0.0f ? 0.0f : (r > 1.0f ? 1.0f : r);
                        }
                        er[k] = br[k] * g;
                        ei[k] = bi[k] * g;
                    }
                }
                std::fill(c.bO.begin(), c.bO.end(), 1.0f);
            }
            std::fill(c.fd.begin(), c.fd.end(), 1.0f);
            c.envOn = true;
            c.npz = &z;
            c.tailOn = false; // the edge tail: what it plays here is in E (decision 29)
            c.frameRestart = false;
            c.frameBlocksLeft = INT_MAX;
            c.rampOn = false;
            c.envShift = false;
            c.envRing = false;
            c.bPlain = true;
            c.bOT = t;
            c.bOwnWin = 0.0;
            for (int band = 0; band < nb; ++band)
            {
                c.bOwn0[size_t(band)] = 0.0f;
                c.bOwnPk[size_t(band)] = 1.0f;
            }
        }
        // An edge strike in its own envelope, or one already joined: its level per band now.
        const bool plain = c.bPlain;
        if (! plain)
        {
            const bool first = ! c.bloomJoined;
            if (first)
            {
                c.bOwnWin = c.envWindow;
                for (int band = 0; band < nb; ++band)
                    if (bandEnd_[size_t(band)] > bandStart_[size_t(band)])
                        c.bOwnPk[size_t(band)] = c.emax[size_t(bandStart_[size_t(band)])];
            }
            // Its own envelope's value here as bloomOwn reads it (one formula for both). In a fit
            // band where it is under 3 % of its peak, its own part rings on plainly from here.
            for (int band = 0; band < nb; ++band)
            {
                const size_t bs = size_t(band);
                if (bandEnd_[bs] <= bandStart_[bs])
                    continue;
                c.bOwn0[bs] = 1.0f;
                const double lam = bloomLam_[bs];
                double teo = te;
                const double over = teo - c.bOwnWin;
                if (over > 0.0)
                    teo = c.bOwnWin;
                if (c.envShift)
                {
                    const size_t j = npzShiftBand_[bs];
                    teo = (teo - static_cast<double>(c.envDelay[j])) * static_cast<double>(c.envSpeed[j]);
                }
                if (c.envRing)
                    teo = ringTime(c, band, teo);
                const double raw = envelopeAt(c, band, teo) * (over > 0.0 ? std::exp(lam * over) : 1.0);
                const double floor = bloomBandOn_[bs] != 0 ? kBloomFloor * static_cast<double>(c.bOwnPk[bs]) : 0.0;
                c.bOwn0[bs] = raw > floor && raw > 1e-30 ? static_cast<float>(raw) : 0.0f;
            }
        }
        // Rule 5: split each band. em^2 = (A es)^2 + (P own)^2 with A es = cur q and P own = cur
        // sqrt(1 - q^2) here, q = w es / max(es, 3 % of the band's trajectory peak).
        const double* pk = bloomPk_.data() + size_t(ivBest) * size_t(nb);
        bool tailHere = false;
        const float* gsHere = nullptr;
        const float* goHere = nullptr;
        for (int band = 0; band < nb; ++band)
        {
            const size_t bs = size_t(band);
            if (bandEnd_[bs] <= bandStart_[bs])
                continue;
            // (the edge tail: its band's level without it, the modes' gains below)
            const double cur = plain ? 1.0 : static_cast<double>((c.tailOn ? c.tailR : c.em0)[size_t(bandStart_[bs])]);
            const double esh = bloomEsh_[bs];
            const double den = std::max(esh, kBloomFloor * pk[bs]);
            const double w = std::sqrt(bloomW2_[bs]);
            const double q = den > 1e-30 ? w * esh / den : 0.0;
            const double A = den > 1e-30 ? cur * w / den : 0.0;
            const double P = cur * std::sqrt(std::max(0.0, 1.0 - q * q));
            c.bA[bs] = static_cast<float>(A);
            c.bP[bs] = static_cast<float>(P);
            // The bound for dropping quiet modes: the shared part's peak and the own part's.
            const double ownMax = plain || ! (c.bOwn0[bs] > 0.0f) ? 1.0 : static_cast<double>(c.bOwnPk[bs]) / c.bOwn0[bs];
            std::fill(c.emax.begin() + bandStart_[bs], c.emax.begin() + bandEnd_[bs], static_cast<float>(A * pk[bs] + P * ownMax));
            if (c.tailOn)
            {
                // The edge tail (decision 29): the shared part takes its gain at the bloom's envelope time, the own
                // part at its own; each mode's level here over what that gives, R, keeps it continuous and glides
                // to 1 (kTailGlideS). Its bound grows by its largest gain and by R.
                if (! tailHere)
                {
                    gsHere = tailAt(c, c.tcShared, t, true, bloomGen_);
                    c.bloomJoined = true; // its own times as joined (bloomOwn)
                    goHere = tailAt(c, c.tcOwn, t, false, 0);
                    tailMax(c, tailB_.data());
                    tailHere = true;
                }
                const double* mx = tailB_.data();
                const double ownK = plain || ! (c.bOwn0[bs] > 0.0f) ? 1.0 : static_cast<double>(c.bOwnPk[bs]) / c.bOwn0[bs];
                const double xs = cur * q, xo = P; // the two parts here, band level (own part's value here: 1)
                for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
                {
                    const size_t i = size_t(k);
                    const double x = xs * (gsHere != nullptr ? gsHere[k] : 1.0f), y = xo * (goHere != nullptr ? goHere[k] : 1.0f);
                    const double target = std::sqrt(x * x + y * y);
                    const double R = target > 1e-30 ? static_cast<double>(c.em0[i]) / target : 1.0;
                    c.tailR[i] = static_cast<float>(R);
                    c.emax[i] = static_cast<float>(mx[k] * std::max(1.0, R) * (A * pk[bs] + P * ownK));
                }
            }
        }
        if (! twinParent_.empty()) // twins: their parent's band
            copyToTwins(c.emax.data());
        c.bloomJoined = true;
        c.bTm = t;
        c.settled = false;
        // What it rings after leaving is built when it leaves (bloomLeave): B holds nothing
        // meanwhile, so the bound for dropping quiet modes is what it plays (E x emax).
        std::fill(c.Br.begin(), c.Br.end(), 0.0f);
        std::fill(c.Bi.begin(), c.Bi.end(), 0.0f);
        c.envWindow = std::max(bloomEnd_ - c.tStrike, plain ? 0.0 : c.bOwnWin);
        if (! plain)
            c.bOT = -1.0; // its own part's per-band cache (bloomBlock) starts again
    }
}

// Rule 9: the pool is full and the two oldest strikes are joined to the running bloom. They merge
// without leaving it: the merged strike plays their sum at their reference time (as the state
// holds it), follows the shared trajectory with the shared part of their power per band and rings
// on plainly, per mode at their energy-weighted decay, with the rest. Its level is continuous.
void FastEngine::bloomMergePair(Component& into, Component& from) noexcept
{
    const double tRef = timeBase_ + static_cast<double>(baseSample_) / sr_;
    const int nb = envBands_;
    const int j = bloomRebJ_;
    const float frac = bloomRebFrac_;
    std::fill(bloomM_.begin(), bloomM_.end(), 0.0);   // power per band
    std::fill(bloomW2_.begin(), bloomW2_.end(), 0.0); // shared power per band
    double eInto = 0.0, eFrom = 0.0;
    // Each one's played amplitude per mode at tRef: E x what the state took for it (as
    // addEnvelopeShare) while the free phase runs, else its level at tRef.
    auto played = [&](Component& c, float* u, float* share) {
        bloomModesAt(c, tRef, bloomEm2_.data());
        const double e1 = c.env1, e0 = c.env0;
        // The edge tail (decision 29): a joined edge strike's shared part per mode carries its gain there.
        const float* gs = nullptr;
        const bool tl = c.tailOn && ! c.bPlain;
        const double glide = tl ? std::exp(-std::max(tRef - c.bTm, 0.0) / kTailGlideS) : 0.0;
        if (tl)
        {
            gs = tailAt(c, c.tcShared, tRef, true, bloomGen_);
        }
        for (int band = 0; band < nb; ++band)
        {
            const size_t bs = size_t(band);
            if (bandEnd_[bs] <= bandStart_[bs])
                continue;
            const double a = static_cast<double>(c.bA[bs]) * bloomShared(band, tRef);
            auto lane = [&](int k) {
                const size_t i = size_t(k);
                double x;
                if (freeStarted_)
                {
                    const double f1 = c.fd[i];
                    x = c.em1[i] * f1 * (1.0 + c.gm1[i] * e1);
                    if (j != 0)
                    {
                        const double f0 = c.frameRestart ? f1 / c.dmul[i] : f1;
                        const double x0 = c.em0[i] * f0 * (1.0 + c.gm1[i] * e0);
                        x = x0 + (x - x0) * frac;
                    }
                }
                else
                {
                    const double onset = c.onsetOn ? std::exp(-std::max(tRef - c.tStrike, 0.0) / c.onsetTau) : 0.0;
                    x = bloomEm2_[i] * c.fd[i] * (1.0 + c.gm1[i] * onset);
                }
                u[i] = static_cast<float>(x);
                const double em = bloomEm2_[i];
                // (a twin: its parent's tail factor)
                const size_t pk = k < nBase_ ? i : size_t(twinParent_[size_t(k - nBase_)]);
                const double as = tl ? a * (gs != nullptr ? gs[pk] : 1.0f) * (1.0 + (static_cast<double>(c.tailR[pk]) - 1.0) * glide) : a;
                share[i] = em > 1e-30 ? static_cast<float>(std::min(1.0, (as * as) / (em * em))) : 0.0f;
            };
            for (int k = bandStart_[bs]; k < bandEnd_[bs]; ++k)
                lane(k);
            for (int o = bloomTwinOff_[bs]; o < bloomTwinOff_[bs + 1]; ++o) // DOUBLETS' twins
                lane(bloomTwinIdx_[size_t(o)]);
        }
    };
    float* ui = bloomEm_.data();
    // into's amplitudes and shares first (scratch: Br/Bi are unused while joined)
    played(into, ui, into.Br.data());
    for (int k = 0; k < n_; ++k)
    {
        const size_t i = size_t(k);
        into.Er[i] *= ui[i];
        into.Ei[i] *= ui[i];
    }
    played(from, ui, from.Br.data());
    for (int k = 0; k < n_; ++k)
    {
        const size_t i = size_t(k);
        from.Er[i] *= ui[i];
        from.Ei[i] *= ui[i];
    }
    auto sum = [&](int band, int k) {
        const size_t i = size_t(k);
        const double ea = static_cast<double>(into.Er[i]) * into.Er[i] + static_cast<double>(into.Ei[i]) * into.Ei[i];
        const double eb = static_cast<double>(from.Er[i]) * from.Er[i] + static_cast<double>(from.Ei[i]) * from.Ei[i];
        bloomM_[size_t(band)] += ea + eb;
        bloomW2_[size_t(band)] += ea * into.Br[i] + eb * from.Br[i];
        if (ea + eb > 0.0)
            into.epsK[i] = (ea * into.epsK[i] + eb * from.epsK[i]) / (ea + eb);
        eInto += ea;
        eFrom += eb;
        into.Er[i] += from.Er[i];
        into.Ei[i] += from.Ei[i];
    };
    for (int band = 0; band < nb; ++band)
    {
        for (int k = bandStart_[size_t(band)]; k < bandEnd_[size_t(band)]; ++k)
            sum(band, k);
        for (int o = bloomTwinOff_[size_t(band)]; o < bloomTwinOff_[size_t(band) + 1]; ++o) // DOUBLETS' twins
            sum(band, bloomTwinIdx_[size_t(o)]);
    }
    setDecayAll(into);
    if (eInto + eFrom > 0.0)
        into.eps = (eInto * into.eps + eFrom * from.eps) / (eInto + eFrom);
    // Re-hit damping: as mergeComponents.
    if (into.rhoOn || from.rhoOn)
    {
        const double ra = into.rhoOn ? into.rhoB : 1.0, rb = from.rhoOn ? from.rhoB : 1.0;
        if (! into.rhoOn)
        {
            into.rhoT0 = from.rhoT0;
            into.rhoT = from.rhoT;
        }
        into.rhoB = eInto + eFrom > 0.0 ? (eInto * ra + eFrom * rb) / (eInto + eFrom) : ra;
        into.rhoA = 1.0;
        into.rhoOn = true;
        into.rho0 = into.rho1 = 1.0f;
    }
    const double* pk = bloomPk_.data() + size_t(bloomVi_) * size_t(nb);
    for (int band = 0; band < nb; ++band)
    {
        const size_t bs = size_t(band);
        if (bandEnd_[bs] <= bandStart_[bs])
            continue;
        const double sigma = bloomM_[bs] > 0.0 ? std::min(1.0, bloomW2_[bs] / bloomM_[bs]) : 0.0;
        const double es = bloomShared(band, tRef);
        const double den = std::max(es, kBloomFloor * pk[bs]);
        const double A = den > 1e-30 ? std::sqrt(sigma) / den : 0.0;
        const double q = A * es;
        const double P = std::sqrt(std::max(0.0, 1.0 - q * q));
        into.bA[bs] = static_cast<float>(A);
        into.bP[bs] = static_cast<float>(P);
        into.bOwn0[bs] = 0.0f;
        into.bOwnPk[bs] = 1.0f;
        std::fill(into.emax.begin() + bandStart_[bs], into.emax.begin() + bandEnd_[bs], static_cast<float>(A * pk[bs] + P));
    }
    if (! twinParent_.empty()) // twins: their parent's band
        copyToTwins(into.emax.data());
    std::fill(into.Br.begin(), into.Br.end(), 0.0f);
    std::fill(into.Bi.begin(), into.Bi.end(), 0.0f);
    std::fill(into.D.begin(), into.D.end(), 1.0f);
    std::fill(into.fd.begin(), into.fd.end(), 1.0f);
    std::fill(into.bO.begin(), into.bO.end(), 1.0f);
    into.frameRestart = false;
    into.frameBlocksLeft = INT_MAX;
    into.onsetOn = into.rampOn = into.envShift = into.envRing = false;
    into.bPlain = true;
    into.bloomJoined = true;
    into.tailOn = false; // the edge tail: what it plays here is in E (decision 29)
    into.bTm = into.bOT = tRef;
    into.bOwnWin = 0.0;
    into.order = std::max(into.order, from.order);
    into.cascade = false;
    into.settled = false;
    into.envWindow = bloomEnd_ - into.tStrike;
    from.used = false;
    from.bloomJoined = from.bPlain = false;
    ++bloomPairMerges_;
}

} // namespace cymbalis
