#include "NoiseLayer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <cstring>

namespace cymbalis
{

namespace
{
constexpr double kPi = 3.14159265358979323846;
// The generator's seed (constants: a render repeats), expanded with splitmix64.
constexpr uint64_t kSeed = 0x6e6f6973656c6179ULL; // "noiselay"

uint64_t splitmix64(uint64_t& x) noexcept
{
    uint64_t z = (x += 0x9e3779b97f4a7c15ULL);
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ULL;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebULL;
    return z ^ (z >> 31);
}

uint64_t rotl(uint64_t x, int k) noexcept { return (x << k) | (x >> (64 - k)); }
typedef float v4f __attribute__((vector_size(16)));

uint32_t zigMag(int32_t h) noexcept { return static_cast<uint32_t>(h < 0 ? -static_cast<int64_t>(h) : h); }

constexpr int kStates = 2 * NoiseLayer::kSections;

// The Cholesky factor of a cascade's stationary state covariance P = A P A^T + B B^T (unit-power white
// input), the state z0, z1 of each section in turn, stepped as NoiseLayer::render steps it: A and B
// from one step of each unit state and of a unit input, P by the doubling iteration.
void stationaryCholesky(const double (&sos)[NoiseLayer::kSections][3], double* L36) noexcept
{
    auto step = [&](const double* z, double x, double* out) {
        double in = x;
        for (int k = 0; k < NoiseLayer::kSections; ++k)
        {
            const double y = sos[k][0] * in + z[2 * k];
            out[2 * k] = z[2 * k + 1] - sos[k][1] * y;
            out[2 * k + 1] = -sos[k][0] * in - sos[k][2] * y;
            in = y;
        }
    };
    double A[kStates][kStates], P[kStates][kStates], T[kStates][kStates], B[kStates];
    double e[kStates] = {}, col[kStates];
    for (int i = 0; i < kStates; ++i)
    {
        e[i] = 1.0;
        step(e, 0.0, col);
        e[i] = 0.0;
        for (int r = 0; r < kStates; ++r)
            A[r][i] = col[r];
    }
    step(e, 1.0, B);
    for (int r = 0; r < kStates; ++r)
        for (int c = 0; c < kStates; ++c)
            P[r][c] = B[r] * B[c];
    for (int it = 0; it < 64; ++it)
    {
        // P += A P A^T; A = A^2
        double AP[kStates][kStates];
        for (int r = 0; r < kStates; ++r)
            for (int c = 0; c < kStates; ++c)
            {
                double x = 0.0;
                for (int k = 0; k < kStates; ++k)
                    x += A[r][k] * P[k][c];
                AP[r][c] = x;
            }
        double change = 0.0, size = 0.0;
        for (int r = 0; r < kStates; ++r)
            for (int c = 0; c < kStates; ++c)
            {
                double x = 0.0;
                for (int k = 0; k < kStates; ++k)
                    x += AP[r][k] * A[c][k];
                P[r][c] += x;
                change = std::max(change, std::fabs(x));
                size = std::max(size, std::fabs(P[r][c]));
            }
        for (int r = 0; r < kStates; ++r)
            for (int c = 0; c < kStates; ++c)
            {
                double x = 0.0;
                for (int k = 0; k < kStates; ++k)
                    x += A[r][k] * A[k][c];
                T[r][c] = x;
            }
        std::memcpy(A, T, sizeof A);
        if (change <= 1e-15 * size)
            break;
    }
    // Cholesky, lower triangle; a pivot that rounds to 0 or below leaves its column 0.
    double Lf[kStates][kStates] = {};
    for (int j = 0; j < kStates; ++j)
    {
        double d = P[j][j];
        for (int k = 0; k < j; ++k)
            d -= Lf[j][k] * Lf[j][k];
        if (! (d > 1e-300))
            continue;
        Lf[j][j] = std::sqrt(d);
        for (int i = j + 1; i < kStates; ++i)
        {
            double x = P[i][j];
            for (int k = 0; k < j; ++k)
                x -= Lf[i][k] * Lf[j][k];
            Lf[i][j] = x / Lf[j][j];
        }
    }
    int n = 0;
    for (int r = 0; r < kStates; ++r)
        for (int c = 0; c <= r; ++c)
            L36[n++] = Lf[r][c];
}

// One section's magnitude at w (rad per sample) with b0 = 1.
double sectionGain(double a1, double a2, double w) noexcept
{
    const std::complex<double> e1 = std::polar(1.0, -w), e2 = std::polar(1.0, -2.0 * w);
    return std::abs((1.0 - e2) / (1.0 + a1 * e1 + a2 * e2));
}
} // namespace

void NoiseLayer::bandPass(double lo, double hi, double sr, double sos[kSections][3]) noexcept
{
    using C = std::complex<double>;
    // scipy.signal.butter(4, [lo, hi], btype='band', fs=sr): edges prewarped (fs = 2 after normalising),
    // the prototype's poles -exp(i pi m / 8), m = -3, -1, 1, 3, moved to the band (lp2bp_zpk: each pole p
    // x bw / 2 gives p bw / 2 +- sqrt((p bw / 2)^2 - wo^2)) and mapped with the bilinear transform
    // (bilinear_zpk). Its eight poles are four conjugate pairs and its zeros +1 (four) and -1 (four): four
    // sections (1 - z^-2) / (1 + a1 z^-1 + a2 z^-2). Two of the prototype's poles give all four pairs.
    const double w1 = 4.0 * std::tan(kPi * lo / sr), w2 = 4.0 * std::tan(kPi * hi / sr);
    const double bw = w2 - w1, wo2 = w1 * w2;
    const C proto[2] = { -std::polar(1.0, -3.0 * kPi / 8.0), -std::polar(1.0, -kPi / 8.0) };
    int s = 0;
    for (const C& p : proto)
    {
        const C pl = p * (bw / 2.0);
        const C r = std::sqrt(pl * pl - wo2);
        for (const C q : { pl + r, pl - r })
        {
            const C z = (4.0 + q) / (4.0 - q);
            sos[s][1] = -2.0 * z.real();
            sos[s][2] = std::norm(z);
            ++s;
        }
    }
    // Each section at unit gain at the band's centre, then all four scaled together to unit output
    // power: the impulse response's energy, run until what is left of it is negligible.
    const double wc = 2.0 * kPi * std::sqrt(lo * hi) / sr;
    for (int k = 0; k < kSections; ++k)
        sos[k][0] = 1.0 / sectionGain(sos[k][1], sos[k][2], wc);
    double z0[kSections] = {}, z1[kSections] = {};
    double energy = 0.0, recent = 0.0;
    const long maxLen = static_cast<long>(20.0 * sr);
    for (long n = 0; n < maxLen; ++n)
    {
        double x = n == 0 ? 1.0 : 0.0;
        for (int k = 0; k < kSections; ++k)
        {
            const double y = sos[k][0] * x + z0[k];
            z0[k] = -sos[k][1] * y + z1[k];
            z1[k] = -sos[k][0] * x - sos[k][2] * y;
            x = y;
        }
        energy += x * x;
        recent += x * x;
        if ((n + 1) % 4096 == 0)
        {
            if (recent < 1e-16 * energy)
                break;
            recent = 0.0;
        }
    }
    const double scale = std::pow(energy, -1.0 / (2.0 * kSections)); // energy^(-1/2) over four sections
    for (int k = 0; k < kSections; ++k)
        sos[k][0] *= scale;
}

bool NoiseLayer::bandPlays(const NoiseData& noise, int band, double sr) noexcept
{
    return noise.present && noise.bandOn[size_t(band)] && excitationBandEdge(band + 1) <= 0.45 * sr;
}

void NoiseLayer::setup(const BakeData& b)
{
    noise_ = b.noise.present ? &b.noise : nullptr;
    // The ziggurat's tables (Marsaglia & Tsang, "The ziggurat method for generating random variables",
    // 2000: RNOR with 128 strips).
    const double m1 = 2147483648.0;
    double dn = 3.442619855899, tn = dn;
    const double vn = 9.91256303526217e-3;
    const double q = vn / std::exp(-0.5 * dn * dn);
    kn_[0] = static_cast<uint32_t>((dn / q) * m1);
    kn_[1] = 0;
    wn_[0] = static_cast<float>(q / m1);
    wn_[127] = static_cast<float>(dn / m1);
    fn_[0] = 1.0f;
    fn_[127] = static_cast<float>(std::exp(-0.5 * dn * dn));
    for (int i = 126; i >= 1; --i)
    {
        dn = std::sqrt(-2.0 * std::log(vn / dn + std::exp(-0.5 * dn * dn)));
        kn_[size_t(i + 1)] = static_cast<uint32_t>((dn / tn) * m1);
        tn = dn;
        fn_[size_t(i)] = static_cast<float>(std::exp(-0.5 * dn * dn));
        wn_[size_t(i)] = static_cast<float>(dn / m1);
    }
}

void NoiseLayer::prepare(double sampleRate, int controlBlock)
{
    sr_ = sampleRate;
    K_ = std::max(1, controlBlock);
    bands_.clear();
    if (noise_ != nullptr)
        for (int j = 0; j < kExcitationBands; ++j)
            if (bandPlays(*noise_, j, sr_))
                bands_.push_back(j);
    nb_ = static_cast<int>(bands_.size());
    nbPad_ = (nb_ + 3) / 4 * 4;
    const size_t lanes = size_t(2 * nbPad_);
    b0_.assign(size_t(kSections) * lanes, 0.0f);
    a1_.assign(size_t(kSections) * lanes, 0.0f);
    a2_.assign(size_t(kSections) * lanes, 0.0f);
    z0_.assign(size_t(kSections) * lanes, 0.0f);
    z1_.assign(size_t(kSections) * lanes, 0.0f);
    in_.assign(size_t(kChunk) * lanes, 0.0f);
    amp_.assign(lanes, 0.0f);
    damp_.assign(lanes, 0.0f);
    ampNext_.assign(size_t(std::max(nb_, 1)), 0.0f);
    chol_.assign(size_t(nb_) * 36, 0.0);
    for (int i = 0; i < nb_; ++i)
    {
        const int j = bands_[size_t(i)];
        double sos[kSections][3];
        bandPass(excitationBandEdge(j), excitationBandEdge(j + 1), sr_, sos);
        for (int k = 0; k < kSections; ++k)
        {
            for (int c = 0; c < 3; ++c)
                sos[k][c] = static_cast<float>(sos[k][c]); // the coefficients render() uses
            for (const size_t lane : { size_t(i), size_t(nbPad_ + i) })
            {
                b0_[size_t(k) * lanes + lane] = static_cast<float>(sos[k][0]);
                a1_[size_t(k) * lanes + lane] = static_cast<float>(sos[k][1]);
                a2_[size_t(k) * lanes + lane] = static_cast<float>(sos[k][2]);
            }
        }
        stationaryCholesky(sos, chol_.data() + size_t(i) * 36);
    }
    uint64_t x = kSeed;
    for (auto& w : s_)
        w = splitmix64(x);
    hasPend_ = false;
    clear();
}

void NoiseLayer::clear() noexcept
{
    for (auto& s : strikes_)
        s.used = false;
    count_ = 0;
    segLeft_ = 0;
    clock_ = 0;
    clearFilters();
}

void NoiseLayer::clearFilters() noexcept
{
    std::fill(z0_.begin(), z0_.end(), 0.0f);
    std::fill(z1_.begin(), z1_.end(), 0.0f);
    std::fill(amp_.begin(), amp_.end(), 0.0f);
    std::fill(damp_.begin(), damp_.end(), 0.0f);
}

void NoiseLayer::warmStart() noexcept
{
    const size_t lanes = size_t(2 * nbPad_);
    for (int i = 0; i < nb_; ++i)
    {
        const double* L = chol_.data() + size_t(i) * 36;
        for (const size_t lane : { size_t(i), size_t(nbPad_ + i) })
        {
            double g[kStates], z[kStates];
            for (double& x : g)
                x = gauss();
            int n = 0;
            for (int r = 0; r < kStates; ++r)
            {
                double x = 0.0;
                for (int c = 0; c <= r; ++c)
                    x += L[n++] * g[c];
                z[r] = x;
            }
            for (int k = 0; k < kSections; ++k)
            {
                z0_[size_t(k) * lanes + lane] = static_cast<float>(z[2 * k]);
                z1_[size_t(k) * lanes + lane] = static_cast<float>(z[2 * k + 1]);
            }
        }
    }
}

inline uint64_t NoiseLayer::next64() noexcept
{
    // xoshiro256** (Blackman & Vigna).
    const uint64_t result = rotl(s_[1] * 5, 7) * 9;
    const uint64_t t = s_[1] << 17;
    s_[2] ^= s_[0];
    s_[3] ^= s_[1];
    s_[1] ^= s_[2];
    s_[0] ^= s_[3];
    s_[2] ^= t;
    s_[3] = rotl(s_[3], 45);
    return result;
}

inline int32_t NoiseLayer::next32() noexcept
{
    // The two halves of each 64-bit draw in turn, low first.
    if (hasPend_)
    {
        hasPend_ = false;
        return static_cast<int32_t>(pend_);
    }
    const uint64_t r = next64();
    pend_ = static_cast<uint32_t>(r >> 32);
    hasPend_ = true;
    return static_cast<int32_t>(static_cast<uint32_t>(r));
}

inline float NoiseLayer::gauss() noexcept
{
    // The ziggurat's fast path (a point inside its strip's rectangle: about 99 % of draws) inline, the rest in
    // gaussSlow().
    const int32_t hz = next32();
    const uint32_t iz = static_cast<uint32_t>(hz) & 127u;
    if (zigMag(hz) < kn_[iz])
        return static_cast<float>(hz) * wn_[iz];
    return gaussSlow(hz, iz);
}

float NoiseLayer::gaussSlow(int32_t hz, uint32_t iz) noexcept
{
    // RNOR's nfix: the tail beyond r, or a point under the curve of a strip's wedge.
    auto uni = [this]() noexcept { return (static_cast<double>(next64() >> 11) + 0.5) * (1.0 / 9007199254740992.0); };
    constexpr double r = 3.442620;
    for (;;)
    {
        const double x = static_cast<double>(hz) * wn_[iz];
        if (iz == 0)
        {
            double xt, yt;
            do
            {
                xt = -std::log(uni()) * (1.0 / r);
                yt = -std::log(uni());
            } while (yt + yt < xt * xt);
            return static_cast<float>(hz > 0 ? r + xt : -r - xt);
        }
        if (fn_[iz] + uni() * (fn_[iz - 1] - fn_[iz]) < std::exp(-0.5 * x * x))
            return static_cast<float>(x);
        hz = next32();
        iz = static_cast<uint32_t>(hz) & 127u;
        if (zigMag(hz) < kn_[iz])
            return static_cast<float>(hz) * wn_[iz];
    }
}

double NoiseLayer::strikePower(const Strike& s, int band, int64_t t) const noexcept
{
    const int j = bands_[size_t(band)];
    const double te = static_cast<double>(t - s.start) / sr_;
    if (te < 0.0)
        return 0.0;
    double p = 0.0;
    for (int e = 0; e < s.entries; ++e)
    {
        const NoiseCapture& c = *s.entry[size_t(e)].capture;
        const double g = c.gainPow[size_t(j)];
        if (g == 0.0)
            continue;
        const double f = te / c.frameS;
        const double fl = std::floor(f);
        const long i = static_cast<long>(fl);
        const long last = c.frames - 1;
        double d;
        if (i < last)
        {
            const double* row = c.dropped.data() + size_t(j) * size_t(c.frames);
            d = row[i] + (f - fl) * (row[i + 1] - row[i]);
        }
        else if (i == last && f == fl)
            d = c.dropped[size_t(j) * size_t(c.frames) + size_t(last)];
        else
            continue; // past the capture's last frame
        p += s.entry[size_t(e)].w * g * d;
    }
    return p * s.factor[size_t(j)];
}

double NoiseLayer::totalPower(const Strike& s, int64_t t) const noexcept
{
    double p = 0.0;
    for (int i = 0; i < nb_; ++i)
        p += strikePower(s, i, t);
    return p;
}

void NoiseLayer::amplitudes(int64_t t, float* amp) const noexcept
{
    // Per band, the sum over the strikes of factor x sum over their captures of w x dropped(t) x gain, each
    // capture's frame position worked out once.
    double p[kExcitationBands] = {};
    for (const auto& s : strikes_)
    {
        if (! s.used)
            continue;
        const double te = static_cast<double>(t - s.start) / sr_;
        if (te < 0.0)
            continue;
        double q[kExcitationBands] = {};
        for (int e = 0; e < s.entries; ++e)
        {
            const NoiseCapture& c = *s.entry[size_t(e)].capture;
            const double f = te / c.frameS;
            const double fl = std::floor(f);
            const long i = static_cast<long>(fl);
            const long last = c.frames - 1;
            if (i > last || (i == last && f != fl))
                continue; // past the capture's last frame
            const double frac = i < last ? f - fl : 0.0;
            const long i1 = i < last ? i + 1 : i;
            const double w = s.entry[size_t(e)].w;
            for (int b = 0; b < nb_; ++b)
            {
                const size_t j = size_t(bands_[size_t(b)]);
                const double g = c.gainPow[j];
                if (g == 0.0)
                    continue;
                const double* row = c.dropped.data() + j * size_t(c.frames);
                q[b] += w * g * (row[i] + frac * (row[i1] - row[i]));
            }
        }
        for (int b = 0; b < nb_; ++b)
            p[b] += q[b] * s.factor[size_t(bands_[size_t(b)])];
    }
    for (int b = 0; b < nb_; ++b)
        amp[b] = static_cast<float>(std::sqrt(p[b]));
}

void NoiseLayer::strike(const int* sets, const double* w, int numSets, double v,
                        const std::array<double, kExcitationBands>& factor) noexcept
{
    if (noise_ == nullptr || nb_ == 0 || numSets <= 0)
        return;
    Strike ns;
    ns.used = true;
    ns.start = clock_;
    ns.factor = factor;
    v = std::min(std::max(v, 0.0), 1.0);
    for (int k = 0; k < numSets && k < kMaxSets; ++k)
    {
        if (! (w[k] > 0.0))
            continue;
        const NoiseSet& set = noise_->sets[size_t(sets[k])];
        const auto& caps = set.captures;
        auto add = [&](const NoiseCapture& c, double cw) {
            if (cw > 0.0 && ns.entries < int(ns.entry.size()))
            {
                ns.entry[size_t(ns.entries++)] = { &c, w[k] * cw };
                ns.endS = std::max(ns.endS, (c.frames - 1) * c.frameS);
            }
        };
        // Between the two captures around v: linear in v, in energy; below the softest: the softest x
        // (v / its velocity)^2; above the loudest: the loudest.
        if (v <= caps.front().velocity)
            add(caps.front(), (v / caps.front().velocity) * (v / caps.front().velocity));
        else if (v >= caps.back().velocity)
            add(caps.back(), 1.0);
        else
        {
            size_t i = 1;
            while (v > caps[i].velocity)
                ++i;
            const double t = (v - caps[i - 1].velocity) / (caps[i].velocity - caps[i - 1].velocity);
            add(caps[i - 1], 1.0 - t);
            add(caps[i], t);
        }
    }
    if (ns.entries == 0)
        return;
    // The layer starting again from quiet: its filters in their stationary state.
    if (count_ == 0)
        warmStart();
    // A free place, or the strike whose power is lowest now.
    Strike* slot = nullptr;
    for (auto& s : strikes_)
        if (! s.used)
        {
            slot = &s;
            break;
        }
    if (slot == nullptr)
    {
        double lowest = 0.0;
        for (auto& s : strikes_)
        {
            const double p = totalPower(s, clock_);
            if (slot == nullptr || p < lowest)
            {
                slot = &s;
                lowest = p;
            }
        }
    }
    else
        ++count_;
    *slot = ns;
    // Its noise starts at this sample: the amplitudes now, with it, and the next control point from here.
    amplitudes(clock_, ampNext_.data());
    for (int i = 0; i < nb_; ++i)
    {
        amp_[size_t(i)] = amp_[size_t(nbPad_ + i)] = ampNext_[size_t(i)];
        damp_[size_t(i)] = damp_[size_t(nbPad_ + i)] = 0.0f;
    }
    segLeft_ = 0;
}

void NoiseLayer::nextControlPoint() noexcept
{
    // Strikes whose data has ended by now go; the rest ramp to their power at the next control point.
    for (auto& s : strikes_)
        if (s.used && static_cast<double>(clock_ - s.start) / sr_ > s.endS)
        {
            s.used = false;
            --count_;
        }
    if (count_ == 0)
        return;
    amplitudes(clock_ + K_, ampNext_.data());
    const float inv = 1.0f / static_cast<float>(K_);
    for (int i = 0; i < nb_; ++i)
    {
        const float d = (ampNext_[size_t(i)] - amp_[size_t(i)]) * inv;
        damp_[size_t(i)] = damp_[size_t(nbPad_ + i)] = d;
    }
    segLeft_ = K_;
}

int NoiseLayer::render(float* outL, float* outR, int n) noexcept
{
    // Per segment (to the next control point, or the end of the call): the white noise of every lane and sample
    // into in_ (sample-major), then each group of 4 lanes through its sections over the whole segment, its state
    // held in registers, then the lanes times their amplitudes summed into the two channels.
    const size_t lanes = size_t(2 * nbPad_);
    const size_t half = size_t(nbPad_);
    int done = 0;
    while (done < n && count_ > 0)
    {
        if (segLeft_ == 0)
        {
            nextControlPoint();
            if (count_ == 0)
            {
                clearFilters(); // quiet from here
                break;
            }
        }
        const int m = std::min(segLeft_, n - done);

        float* row = in_.data();
        for (int jj = 0; jj < m; ++jj, row += lanes)
            for (int i = 0; i < nb_; ++i)
            {
                row[size_t(i)] = gauss();
                row[half + size_t(i)] = gauss();
            }

        for (size_t g = 0; g < lanes; g += 4)
        {
            v4f b0[kSections], a1[kSections], a2[kSections], z0[kSections], z1[kSections];
            for (int k = 0; k < kSections; ++k)
            {
                const size_t at = size_t(k) * lanes + g;
                std::memcpy(&b0[k], b0_.data() + at, sizeof(v4f));
                std::memcpy(&a1[k], a1_.data() + at, sizeof(v4f));
                std::memcpy(&a2[k], a2_.data() + at, sizeof(v4f));
                std::memcpy(&z0[k], z0_.data() + at, sizeof(v4f));
                std::memcpy(&z1[k], z1_.data() + at, sizeof(v4f));
            }
            float* p = in_.data() + g;
            for (int jj = 0; jj < m; ++jj, p += lanes)
            {
                v4f x;
                std::memcpy(&x, p, sizeof(v4f));
                for (int k = 0; k < kSections; ++k)
                {
                    const v4f y = b0[k] * x + z0[k];
                    z0[k] = z1[k] - a1[k] * y;
                    z1[k] = -b0[k] * x - a2[k] * y;
                    x = y;
                }
                std::memcpy(p, &x, sizeof(v4f));
            }
            for (int k = 0; k < kSections; ++k)
            {
                const size_t at = size_t(k) * lanes + g;
                std::memcpy(z0_.data() + at, &z0[k], sizeof(v4f));
                std::memcpy(z1_.data() + at, &z1[k], sizeof(v4f));
            }
        }

        float* __restrict amp = amp_.data();
        const float* __restrict damp = damp_.data();
        row = in_.data();
        for (int jj = 0; jj < m; ++jj, row += lanes)
        {
            v4f accL = {}, accR = {};
            for (size_t l = 0; l < half; l += 4)
            {
                v4f xl, xr, al, ar;
                std::memcpy(&xl, row + l, sizeof(v4f));
                std::memcpy(&xr, row + half + l, sizeof(v4f));
                std::memcpy(&al, amp + l, sizeof(v4f));
                std::memcpy(&ar, amp + half + l, sizeof(v4f));
                accL += xl * al;
                accR += xr * ar;
            }
            outL[done + jj] = (accL[0] + accL[1]) + (accL[2] + accL[3]);
            outR[done + jj] = (accR[0] + accR[1]) + (accR[2] + accR[3]);
            for (size_t l = 0; l < lanes; ++l)
                amp[l] += damp[l];
        }
        segLeft_ -= m;
        clock_ += m;
        done += m;
    }
    return done;
}

} // namespace cymbalis
