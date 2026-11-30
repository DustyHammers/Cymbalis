// cymbalis_trims — level trims measured with FastEngine, the plugin's own engine.
//
//   cymbalis_trims --bake BAKE.json [--reference NOVA_BAKE.json] [--velocity V] [--window S]
//                  [--spear-target SLOT=DB ...] [--peak-limit P] [--peak-hits N] [--same-as SLOT=SOURCE ...]
//                  [--json TRIMS.json]
//
// For every slot of the bake (one per overlay: each row and stick choice of the plugin
// plays one of them), a fresh engine with no level trim plays one strike of velocity V
// (default 0.9) at the slot's base position at t = 0. The RMS of the first S seconds
// (default 1; both channels, i.e. the mean level) is compared with the same strike on BOW
// (tip): the bake's own bow_tip slot or, with --reference, the bow_tip slot of that bake
// (Nova Ride), so every preset is matched to the same level. The trim puts the slot at its
// target level relative to BOW (tip): trim = target + 20 log10(RMS(BOW tip) / RMS(slot)).
// The target is 0 dB unless --spear-target gives the level the slot's SPEAR captures have
// relative to the cymbal's bow.
//
// With --peak-limit, a slot with a SPEAR target goes no higher than the trim at which one
// strike of velocity V peaks at P before the Volume knob; slots without one are matched to
// BOW (tip) and never capped. Each strike draws its own random phases, so its peak varies
// from hit to hit: the peak of one hit is the 99th percentile of the peaks (first second,
// both channels) of N hits (default 1024), each with the next phase draw of the preset's
// sequence, as the plugin plays them. --peak-hits 1 uses the first hit after loading.
//
// A trim is the level at the slot's own position, so HIT VARIATION (docs/TUNING.md) is
// switched off while measuring: every strike plays at the slot's position and velocity V.
//
// --same-as SLOT=SOURCE gives SLOT the trim of SOURCE (a slot without --same-as), so that it
// keeps its level relative to SOURCE: the hi-hat's TIP and FOOT keep their captured level
// relative to EDGE. Its strike is measured all the same (its level vs BOW is reported). On the
// hi-hat every strike is closed (the pedal at rest).
//
// --no-level-table measures with every slot's envelope level per velocity off ("level_db_by_velocity",
// docs/PORT_MAP.md, live-engine decision 25): NOVA RIDE's BOW2 trim, which that table was fitted on.
//
// The trims are printed and, with --json, written for tools/set_level_trims.py, which stores
// them in the bake. The audio is only measured in memory; nothing is written but the JSON.
//
//   cymbalis_trims --bake BAKE.json --skip-thresholds [--peak-hits N] [--json SKIP.json]
//
// The skip threshold instead (docs/PORT_MAP.md, "One silence rule: 140 dB below a full hit"):
// per slot, the peak of a velocity-1.0 hit at the slot's base position (the median of the peaks
// of N hits, default 16, each with the next phase draw; first second, both channels; HIT
// VARIATION off, no trim) against the slot's level (its calibration; a trim scales both alike),
// and the factor that puts FastEngine's skip threshold 140 dB below that peak:
// skip_threshold_rel = 10^((peak dB re level - 140) / 20), the threshold being
// skip_threshold_rel x calibration x trim. With --json, written for tools/set_skip_thresholds.py,
// which stores the factors in the bake.
//
//   cymbalis_trims --noise-gains BAKE.json
//
// The noise layer's calibration (docs/PORT_MAP.md, live-engine decision 27), after
// tools/add_noise_data.py: for every set of the bake's noise block and every capture velocity v_c, a
// lone strike on the set's home slot at its base position and v_c (HIT VARIATION off, the home
// articulation's band gains at 0 dB and its brightness at 0, the output gain at 0 dB, everything else
// as the bake has it, its tuning block included), at 44.1 kHz. Its power P_b per band over the first
// 300 ms, mono (the mean of the two channels' powers), counting only the FFT bins within the band's edges,
// gives the capture's gain in band b:
//     gain_db_b = 10 log10(P_b / (calib(v_c)^2 x kept_ref_b)) + C_b,
// calib(v_c) being the factor FastEngine::strike gives the home slot at v_c (calibration scalar x
// level trim x velocity curve) and C_b the share of unit-power noise from the layer's band filter
// (NoiseLayer::bandPass) that falls outside the band's edges, in dB (-10 log10 of the share inside).
// A band gets no gain (null) when its upper edge is not above the block's fmin_hz, it lies above
// 0.45 x the rate, its kept_ref is 0, or the render's band power is more than 60 dB under its loudest
// band. The gains are written into the bake's noise block in place, and nothing else: the bake read
// back must be the same as before, number for number, everywhere but the noise block's gain_db.
// Re-run it after any change to the bake's tuning block or trims; it only reads the modal sound.
#include "Bake.h"
#include "FastEngine.h"
#include "NoiseLayer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
constexpr const char* kReferenceOverlay = "bow_tip"; // Nova BOW (tip)
constexpr double kReferencePosition = 0.5;
constexpr double kPeakSeconds = 1.0;    // a hit's peak falls well inside its first second
constexpr double kPeakPercentile = 0.99;
constexpr double kSkipBelowFullHitDb = 140.0; // the silence rule (Kris, 2026-11-25)
constexpr int kSkipHits = 16;

// Renders seconds of the strike just made; returns the sum of squares of the first
// rmsSamples samples (both channels) and puts the peak of all of it in *peak.
double renderStrike(cymbalis::FastEngine& engine, double seconds, long rmsSamples, double* peak)
{
    const long total = std::lround(seconds * engine.sampleRate());
    constexpr int block = 512;
    std::vector<float> L(block), R(block);
    double sum = 0.0, top = 0.0;
    for (long start = 0; start < total; start += block)
    {
        const int n = static_cast<int>(std::min<long>(block, total - start));
        engine.process(L.data(), R.data(), n);
        for (int i = 0; i < n; ++i)
        {
            if (start + i < rmsSamples)
                sum += double(L[size_t(i)]) * L[size_t(i)] + double(R[size_t(i)]) * R[size_t(i)];
            top = std::max({top, std::fabs(double(L[size_t(i)])), std::fabs(double(R[size_t(i)]))});
        }
    }
    *peak = top;
    return sum;
}

// RMS of the first windowSeconds of the first strike after loading; its peak (over the
// window or the first second, whichever is longer) goes to *peak.
double strikeRms(const std::shared_ptr<const cymbalis::BakeData>& bake, int slot, double sampleRate, double velocity,
                 double windowSeconds, double* peak)
{
    cymbalis::FastEngine engine(bake);
    engine.prepare(sampleRate);
    engine.strike(slot, velocity, bake->slots[size_t(slot)].position);
    const long total = std::lround(windowSeconds * sampleRate);
    return std::sqrt(renderStrike(engine, std::max(windowSeconds, kPeakSeconds), total, peak) / (2.0 * double(total)));
}

// Peak of one hit: the given percentile (default the 99th) of the peaks of `hits` hits, each
// with the next phase draw (prepare() stops the ringing and keeps the random sequence). With
// hits = 1 it is the first hit's peak.
double hitPeak(const std::shared_ptr<const cymbalis::BakeData>& bake, int slot, double sampleRate, double velocity,
               int hits, double percentile = kPeakPercentile)
{
    cymbalis::FastEngine engine(bake);
    std::vector<double> peaks(static_cast<size_t>(hits));
    for (auto& p : peaks)
    {
        engine.prepare(sampleRate);
        engine.strike(slot, velocity, bake->slots[size_t(slot)].position);
        renderStrike(engine, kPeakSeconds, 0, &p);
    }
    std::sort(peaks.begin(), peaks.end());
    const int k = std::max(0, static_cast<int>(std::ceil(percentile * hits)) - 1);
    return peaks[size_t(k)];
}

// --skip-thresholds: per slot, the median peak of a velocity-1.0 hit against the slot's level,
// and the skip threshold factor 140 dB below it.
int skipThresholds(const std::shared_ptr<const cymbalis::BakeData>& bake, int hits, const std::string& jsonPath)
{
    const double sr = bake->sampleRate;
    const int numSlots = static_cast<int>(bake->slots.size());
    std::vector<double> ratioDb(static_cast<size_t>(numSlots)), rel(static_cast<size_t>(numSlots));
    std::printf("Velocity 1.0, peak of one hit: median of %d hits (first %.1f s, both channels), no trim, HIT VARIATION "
                "off; skip threshold %.0f dB below it\n\n| Slot | Position | Level (calibration) | Full-hit peak | "
                "Peak re level (dB) | skip_threshold_rel | Was (amp_skip_threshold) re peak (dB) |\n|---|---|---|---|---|---|---|\n",
                hits, kPeakSeconds, kSkipBelowFullHitDb);
    for (int k = 0; k < numSlots; ++k)
    {
        const auto& s = bake->slots[size_t(k)];
        const double peak = hitPeak(bake, k, sr, 1.0, hits, 0.5);
        const double level = s.calibScalar;
        ratioDb[size_t(k)] = 20.0 * std::log10(peak / level);
        rel[size_t(k)] = std::pow(10.0, (ratioDb[size_t(k)] - kSkipBelowFullHitDb) / 20.0);
        std::printf("| %s | %.2f | %.6g | %.6g | %+.2f | %.4g | %.1f |\n", s.name.c_str(), s.position, level, peak,
                    ratioDb[size_t(k)], rel[size_t(k)], 20.0 * std::log10(bake->ampSkipThreshold * level / peak));
    }
    if (!jsonPath.empty())
    {
        std::FILE* f = std::fopen(jsonPath.c_str(), "w");
        if (f == nullptr)
            throw std::runtime_error("cannot write " + jsonPath);
        std::fprintf(f, "{\n  \"measured_by\": \"tools/cymbalis_trims --skip-thresholds (FastEngine)\",\n");
        std::fprintf(f, "  \"sample_rate\": %.17g,\n  \"velocity\": 1.0,\n  \"peak_hits\": %d,\n"
                        "  \"peak_statistic\": \"median\",\n  \"peak_window_s\": %.17g,\n  \"below_full_hit_db\": %.17g,\n",
                     sr, hits, kPeakSeconds, kSkipBelowFullHitDb);
        std::fprintf(f, "  \"slots\": {\n");
        for (int k = 0; k < numSlots; ++k)
            std::fprintf(f, "    \"%s\": {\"position\": %.17g, \"full_hit_peak_db_re_level\": %.17g, \"skip_threshold_rel\": %.17g}%s\n",
                         bake->slots[size_t(k)].name.c_str(), bake->slots[size_t(k)].position, ratioDb[size_t(k)],
                         rel[size_t(k)], k + 1 < numSlots ? "," : "");
        std::fprintf(f, "  }\n}\n");
        std::fclose(f);
    }
    return 0;
}

// --noise-gains -------------------------------------------------------------------------------------

constexpr double kNoiseRate = 44100.0;
constexpr double kNoiseWindowS = 0.3;
constexpr double kNoiseFloorDb = 60.0;
constexpr double kNoiseTopRate = 0.45; // bands above this x the rate get no noise
constexpr int kFftSize = 16384;        // >= 300 ms at 44.1 kHz (13230 samples), zero-padded

// In-place radix-2 FFT of n (a power of 2) complex values.
void fft(std::vector<std::complex<double>>& a)
{
    const size_t n = a.size();
    for (size_t i = 1, j = 0; i < n; ++i)
    {
        size_t bit = n >> 1;
        for (; j & bit; bit >>= 1)
            j ^= bit;
        j ^= bit;
        if (i < j)
            std::swap(a[i], a[j]);
    }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const double ang = -2.0 * 3.14159265358979323846 / static_cast<double>(len);
        for (size_t i = 0; i < n; i += len)
            for (size_t k = 0; k < len / 2; ++k)
            {
                const std::complex<double> w = std::polar(1.0, ang * static_cast<double>(k));
                const auto u = a[i + k], v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
            }
    }
}

// Mean-square power per band (FFT bins within its edges) of the first `count` samples of x.
std::array<double, cymbalis::kExcitationBands> bandPowers(const std::vector<double>& x, size_t count, double sr)
{
    std::vector<std::complex<double>> a(size_t(kFftSize), 0.0);
    for (size_t i = 0; i < count && i < a.size(); ++i)
        a[i] = x[i];
    fft(a);
    std::array<double, cymbalis::kExcitationBands> p {};
    const double norm = 2.0 / (double(kFftSize) * double(count)); // one side of the spectrum, mean square
    for (int k = 1; k < kFftSize / 2; ++k)
    {
        const double f = double(k) * sr / double(kFftSize);
        for (int j = 0; j < cymbalis::kExcitationBands; ++j)
            if (f >= cymbalis::excitationBandEdge(j) && f < cymbalis::excitationBandEdge(j + 1))
                p[size_t(j)] += std::norm(a[size_t(k)]) * norm;
    }
    return p;
}

// C_b in dB: -10 log10 of the share of the band filter's output power (unit-power white input) within
// the band's edges, from its frequency response on a fine grid.
double outsideShareDb(int band, double sr)
{
    double sos[cymbalis::NoiseLayer::kSections][3];
    const double lo = cymbalis::excitationBandEdge(band), hi = cymbalis::excitationBandEdge(band + 1);
    cymbalis::NoiseLayer::bandPass(lo, hi, sr, sos);
    constexpr int grid = 1 << 20;
    double total = 0.0, inside = 0.0;
    for (int i = 0; i < grid; ++i)
    {
        const double f = (double(i) + 0.5) * (sr / 2.0) / double(grid);
        const double w = 2.0 * 3.14159265358979323846 * f / sr;
        const std::complex<double> e1 = std::polar(1.0, -w), e2 = std::polar(1.0, -2.0 * w);
        double h2 = 1.0;
        for (const auto& s : sos)
            h2 *= std::norm(s[0] * (1.0 - e2) / (1.0 + s[1] * e1 + s[2] * e2));
        total += h2;
        if (f >= lo && f < hi)
            inside += h2;
    }
    return -10.0 * std::log10(inside / total);
}

// Python's repr of a number rounded to 0.001 (the shortest round-trip form of a 3-decimal value), as
// tools/bake_preset.py's writer prints it.
std::string pyNumber(double x)
{
    char buf[64];
    std::snprintf(buf, sizeof buf, "%.3f", std::round(x * 1000.0) / 1000.0 + 0.0);
    std::string s = buf;
    while (s.size() > 2 && s.back() == '0' && s[s.size() - 2] != '.')
        s.pop_back();
    if (s == "-0.0")
        s = "0.0";
    return s;
}

bool sameBits(const cymbalis::json::Value& a, const cymbalis::json::Value& b)
{
    using T = cymbalis::json::Value::Type;
    if (a.type() != b.type())
        return false;
    switch (a.type())
    {
        case T::Null: return true;
        case T::Bool: return a.boolean() == b.boolean();
        case T::Number:
        {
            const double x = a.number(), y = b.number();
            return std::memcmp(&x, &y, sizeof x) == 0;
        }
        case T::String: return a.string() == b.string();
        case T::Array:
            if (a.array().size() != b.array().size())
                return false;
            for (size_t i = 0; i < a.array().size(); ++i)
                if (! sameBits(a.array()[i], b.array()[i]))
                    return false;
            return true;
        case T::Object:
            if (a.object().size() != b.object().size())
                return false;
            for (size_t i = 0; i < a.object().size(); ++i)
                if (a.object()[i].first != b.object()[i].first || ! sameBits(a.object()[i].second, b.object()[i].second))
                    return false;
            return true;
    }
    return false;
}

// The noise block of `v` with every capture's gain_db set to null (to compare the rest).
bool sameNoiseButGains(const cymbalis::json::Value& a, const cymbalis::json::Value& b)
{
    using cymbalis::json::Value;
    auto strip = [](const Value& n) {
        std::vector<std::pair<std::string, Value>> top;
        for (const auto& [k, v] : n.object())
        {
            if (k != "sets")
            {
                top.emplace_back(k, v);
                continue;
            }
            std::vector<std::pair<std::string, Value>> sets;
            for (const auto& [sk, sv] : v.object())
            {
                std::vector<std::pair<std::string, Value>> set;
                for (const auto& [ck, cv] : sv.object())
                {
                    if (ck != "captures")
                    {
                        set.emplace_back(ck, cv);
                        continue;
                    }
                    std::vector<Value> caps;
                    for (const auto& c : cv.array())
                    {
                        std::vector<std::pair<std::string, Value>> cap;
                        for (const auto& [kk, vv] : c.object())
                            cap.emplace_back(kk, kk == "gain_db" ? Value::makeNull() : vv);
                        caps.push_back(Value::makeObject(std::move(cap)));
                    }
                    set.emplace_back(ck, Value::makeArray(std::move(caps)));
                }
                sets.emplace_back(sk, Value::makeObject(std::move(set)));
            }
            top.emplace_back(k, Value::makeObject(std::move(sets)));
        }
        return Value::makeObject(std::move(top));
    };
    return sameBits(strip(a), strip(b));
}

int noiseGains(const std::string& path)
{
    using namespace cymbalis;
    std::string text;
    {
        std::ifstream in(path, std::ios::binary);
        if (! in)
            throw std::runtime_error("cannot read " + path);
        std::ostringstream ss;
        ss << in.rdbuf();
        text = ss.str();
    }
    const auto loaded = loadBakeFromText(text, path);
    if (! loaded->noise.present)
        throw std::runtime_error(path + " has no noise block (tools/add_noise_data.py writes it)");
    // The bake as calibrated: HIT VARIATION off, band gains 0 dB, brightness 0, output gain 0 dB, no
    // noise layer (only the modes are measured).
    auto bake = std::make_shared<BakeData>(*loaded);
    bake->tuning.cymbal.hitVariation = false;
    bake->outputGainDb = 0.0;
    for (auto& s : bake->slots)
    {
        s.articulation.bandDb.fill(0.0);
        s.articulation.brightnessDbOct = 0.0;
        s.articulation.noisePct = 0.0;
    }
    const NoiseData& nz = loaded->noise;
    std::array<double, kExcitationBands> cb {};
    std::printf("C_b (dB, the share of the band filter's unit-power output outside the band's edges, at %.0f Hz; "
                "the project session measured +3.7 dB for its filters):\n",
                kNoiseRate);
    for (int j = 0; j < kExcitationBands; ++j)
    {
        cb[size_t(j)] = outsideShareDb(j, kNoiseRate);
        std::printf("  band %2d  %7.1f-%7.1f Hz  C_b %+.2f dB\n", j, excitationBandEdge(j), excitationBandEdge(j + 1), cb[size_t(j)]);
    }
    const size_t count = static_cast<size_t>(std::lround(kNoiseWindowS * kNoiseRate));
    std::vector<std::string> gainText;
    std::printf("\n| Set | Home | Capture | Velocity | calib | Bands with a gain | Gain range (dB) | No noise (band: why) |\n"
                "|---|---|---|---|---|---|---|---|\n");
    for (const auto& set : nz.sets)
    {
        const SlotData& home = bake->slots[size_t(set.home)];
        for (const auto& c : set.captures)
        {
            FastEngine engine(bake);
            engine.prepare(kNoiseRate);
            engine.strike(set.home, c.velocity, home.position);
            std::vector<float> L(count), R(count);
            engine.process(L.data(), R.data(), static_cast<int>(count));
            std::vector<double> l(count), r(count);
            for (size_t i = 0; i < count; ++i)
            {
                l[i] = L[i];
                r[i] = R[i];
            }
            // Mono: the mean of the two channels' powers (the project session's levels; for the modes the
            // same as its figures for main's engine).
            const auto pl = bandPowers(l, count, kNoiseRate), pr = bandPowers(r, count, kNoiseRate);
            std::array<double, kExcitationBands> p {};
            for (int j = 0; j < kExcitationBands; ++j)
                p[size_t(j)] = 0.5 * (pl[size_t(j)] + pr[size_t(j)]);
            const double calib = home.calibScalar * home.levelTrim *
                                 std::pow(10.0, velocityCurveDb(home.articulation, c.velocity) / 20.0);
            double loudest = 0.0;
            for (double x : p)
                loudest = std::max(loudest, x);
            std::string arr = "[", none;
            int with = 0;
            double gmin = 1e300, gmax = -1e300;
            for (int j = 0; j < kExcitationBands; ++j)
            {
                const char* why = nullptr;
                if (! (excitationBandEdge(j + 1) > nz.fminHz))
                    why = "below fmin";
                else if (excitationBandEdge(j + 1) > kNoiseTopRate * kNoiseRate)
                    why = "above 0.45 x rate";
                else if (! (c.keptRef[size_t(j)] > 0.0))
                    why = "kept_ref 0";
                else if (! (p[size_t(j)] > loudest * std::pow(10.0, -kNoiseFloorDb / 10.0)))
                    why = "render 60 dB under its loudest band";
                if (j > 0)
                    arr += ",";
                if (why != nullptr)
                {
                    arr += "null";
                    if (std::strcmp(why, "below fmin") != 0)
                        none += (none.empty() ? "" : "; ") + std::to_string(j) + ": " + why;
                    continue;
                }
                const double g = 10.0 * std::log10(p[size_t(j)] / (calib * calib * c.keptRef[size_t(j)])) + cb[size_t(j)];
                arr += pyNumber(g);
                ++with;
                gmin = std::min(gmin, g);
                gmax = std::max(gmax, g);
            }
            arr += "]";
            gainText.push_back(arr);
            std::printf("| %s | %s | %s | %.3f | %.5g | %d | %+.1f to %+.1f | 0-4: below fmin%s%s |\n", set.name.c_str(),
                        set.homeSlot.c_str(), c.name.c_str(), c.velocity, calib, with, gmin, gmax, none.empty() ? "" : "; ",
                        none.c_str());
        }
    }

    // In place: the k-th "gain_db" line of the noise block takes the k-th capture's gains.
    const std::string start = "\n  \"noise\": {\n";
    const size_t at = text.find(start);
    if (at == std::string::npos)
        throw std::runtime_error(path + ": no top-level noise block in the text (written by tools/add_noise_data.py?)");
    std::string out = text.substr(0, at);
    size_t pos = at, k = 0;
    const std::string key = "\"gain_db\": ";
    for (;;)
    {
        const size_t g = text.find(key, pos);
        if (g == std::string::npos)
            break;
        const size_t eol = text.find('\n', g);
        if (k >= gainText.size())
            throw std::runtime_error(path + ": more gain_db entries in the noise block than captures");
        out += text.substr(pos, g + key.size() - pos) + gainText[k++];
        pos = eol;
    }
    out += text.substr(pos);
    if (k != gainText.size())
        throw std::runtime_error(path + ": the noise block has " + std::to_string(k) + " gain_db entries for " +
                                 std::to_string(gainText.size()) + " captures");
    // Nothing else changes.
    const auto before = json::parse(text), after = json::parse(out);
    if (before.object().size() != after.object().size())
        throw std::runtime_error("refusing to write: the bake's keys would change");
    for (size_t i = 0; i < before.object().size(); ++i)
    {
        const auto& [kb, vb] = before.object()[i];
        const auto& [ka, va] = after.object()[i];
        if (kb != ka || (kb == "noise" ? ! sameNoiseButGains(vb, va) : ! sameBits(vb, va)))
            throw std::runtime_error("refusing to write: " + kb + " would change");
    }
    loadBakeFromText(out, path); // and it loads
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (! f)
        throw std::runtime_error("cannot write " + path);
    f << out;
    std::printf("\n%s: gain_db written for %zu captures; everything else unchanged\n", path.c_str(), gainText.size());
    return 0;
}
} // namespace

int main(int argc, char** argv)
{
    std::string bakePath, jsonPath, referencePath;
    double velocity = 0.9, windowSeconds = 1.0, peakLimit = 0.0;
    int peakHits = 1024;
    bool skipMode = false, peakHitsGiven = false, noLevelTable = false;
    std::map<std::string, double> targets;
    std::map<std::string, std::string> sameAs;
    bool usage = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--bake" && i + 1 < argc) bakePath = argv[++i];
        else if (a == "--json" && i + 1 < argc) jsonPath = argv[++i];
        else if (a == "--reference" && i + 1 < argc) referencePath = argv[++i];
        else if (a == "--velocity" && i + 1 < argc) velocity = std::stod(argv[++i]);
        else if (a == "--window" && i + 1 < argc) windowSeconds = std::stod(argv[++i]);
        else if (a == "--peak-limit" && i + 1 < argc) peakLimit = std::stod(argv[++i]);
        else if (a == "--peak-hits" && i + 1 < argc)
        {
            peakHits = std::stoi(argv[++i]);
            peakHitsGiven = true;
        }
        else if (a == "--skip-thresholds") skipMode = true;
        else if (a == "--noise-gains" && i + 1 < argc)
        {
            try
            {
                return noiseGains(argv[++i]);
            }
            catch (const std::exception& e)
            {
                std::fprintf(stderr, "cymbalis_trims: %s\n", e.what());
                return 1;
            }
        }
        else if (a == "--no-level-table") noLevelTable = true;
        else if (a == "--spear-target" && i + 1 < argc)
        {
            const std::string t = argv[++i];
            const auto eq = t.find('=');
            if (eq == std::string::npos || eq == 0) usage = true;
            else targets[t.substr(0, eq)] = std::stod(t.substr(eq + 1));
        }
        else if (a == "--same-as" && i + 1 < argc)
        {
            const std::string t = argv[++i];
            const auto eq = t.find('=');
            if (eq == std::string::npos || eq == 0 || eq + 1 == t.size()) usage = true;
            else sameAs[t.substr(0, eq)] = t.substr(eq + 1);
        }
        else usage = true;
    }
    if (usage || bakePath.empty() || !(velocity > 0.0) || !(windowSeconds > 0.0) || peakLimit < 0.0 || peakHits < 1)
    {
        std::fprintf(stderr, "usage: cymbalis_trims --bake BAKE.json [--reference NOVA_BAKE.json] [--velocity V] "
                             "[--window S] [--spear-target SLOT=DB ...] [--peak-limit P] [--peak-hits N] "
                             "[--same-as SLOT=SOURCE ...] [--no-level-table] [--json TRIMS.json]\n"
                             "       cymbalis_trims --bake BAKE.json --skip-thresholds [--peak-hits N] [--json SKIP.json]\n"
                             "       cymbalis_trims --noise-gains BAKE.json\n");
        return 2;
    }
    try
    {
        // Measure without the trims the bakes may already hold, and without HIT VARIATION.
        auto untrimmed = [noLevelTable](const std::string& path) {
            auto b = std::make_shared<cymbalis::BakeData>(*cymbalis::loadBake(path));
            for (auto& s : b->slots)
            {
                s.levelTrim = 1.0;
                if (noLevelTable) // a slot's envelope level per velocity off (NOVA's BOW2 trim, decision 25)
                {
                    s.envelopeNpz.levelTableV.clear();
                    s.envelopeNpz.levelTableDb.clear();
                }
            }
            b->tuning.cymbal.hitVariation = false;
            return b;
        };
        auto bake = untrimmed(bakePath);
        if (skipMode)
            return skipThresholds(bake, peakHitsGiven ? peakHits : kSkipHits, jsonPath);
        auto refBake = referencePath.empty() ? bake : untrimmed(referencePath);
        const double sr = bake->sampleRate;
        const int numSlots = static_cast<int>(bake->slots.size());
        for (const auto& t : targets)
            if (bake->slotIndex(t.first) < 0)
                throw std::runtime_error("--spear-target names a slot the bake does not have: " + t.first);
        for (const auto& t : sameAs)
            if (bake->slotIndex(t.first) < 0 || bake->slotIndex(t.second) < 0 || sameAs.count(t.second) != 0 ||
                targets.count(t.first) != 0)
                throw std::runtime_error("--same-as " + t.first + "=" + t.second +
                                         ": both slots must exist, the source must have its own trim, and the slot no SPEAR target");

        int ref = -1;
        for (int k = 0; k < static_cast<int>(refBake->slots.size()); ++k)
            if (refBake->slots[size_t(k)].overlay == kReferenceOverlay &&
                refBake->slots[size_t(k)].position == kReferencePosition)
                ref = k;
        if (ref < 0)
            throw std::runtime_error(std::string("the reference bake has no ") + kReferenceOverlay +
                                     " slot at position 0.5");

        struct Result
        {
            double rms = 0.0, firstPeak = 0.0, peak = 0.0; // peaks without trim
            bool hasTarget = false, capped = false;
            double target = 0.0, targetGainDb = 0.0, gainDb = 0.0, levelDb = 0.0;
        };
        std::vector<Result> res(static_cast<size_t>(numSlots));
        double refPeak = 0.0;
        const double refRms = strikeRms(refBake, ref, refBake->sampleRate, velocity, windowSeconds, &refPeak);
        const bool measurePeaks = peakLimit > 0.0;
        for (int k = 0; k < numSlots; ++k)
        {
            const auto& s = bake->slots[size_t(k)];
            auto& r = res[size_t(k)];
            r.rms = strikeRms(bake, k, sr, velocity, windowSeconds, &r.firstPeak);
            r.peak = measurePeaks ? hitPeak(bake, k, sr, velocity, peakHits) : r.firstPeak;
            if (const auto t = targets.find(s.name); t != targets.end())
            {
                r.hasTarget = true;
                r.target = t->second;
            }
            r.targetGainDb = r.target + 20.0 * std::log10(refRms / r.rms);
            r.gainDb = r.targetGainDb;
            if (measurePeaks && r.hasTarget)
            {
                // Rounded down to 0.01 dB so that the stored trim stays within the limit.
                const double capDb = std::floor(100.0 * 20.0 * std::log10(peakLimit / r.peak)) / 100.0;
                if (capDb < r.targetGainDb)
                {
                    r.capped = true;
                    r.gainDb = capDb;
                }
            }
            r.levelDb = r.capped ? r.gainDb + 20.0 * std::log10(r.rms / refRms) : r.target;
        }
        // --same-as: the source's trim, and the level vs BOW that gives.
        for (const auto& t : sameAs)
        {
            auto& r = res[size_t(bake->slotIndex(t.first))];
            r.gainDb = res[size_t(bake->slotIndex(t.second))].gainDb;
            r.capped = false;
            r.levelDb = r.gainDb + 20.0 * std::log10(r.rms / refRms);
        }
        const std::string refName =
            (referencePath.empty() ? std::string() : std::string("Nova ")) + refBake->slots[size_t(ref)].name;
        auto gain = [](double db) { return std::pow(10.0, db / 20.0); };
        const std::string peakName = measurePeaks && peakHits > 1
                                         ? "99th percentile of " + std::to_string(peakHits) + " hits"
                                         : std::string("first hit");

        std::printf("Velocity %.2f, RMS of the first %.3f s, relative to %s (RMS %.6g)", velocity, windowSeconds,
                    refName.c_str(), refRms);
        if (measurePeaks)
            std::printf("; SPEAR targets capped at a peak of %.3g (%s, first %.1f s)", peakLimit, peakName.c_str(),
                        kPeakSeconds);
        std::printf("\n\n| Slot | Overlay | Position | RMS | SPEAR target (dB) | Trim (dB) | Level vs BOW (dB) | "
                    "Peak with trim (%s) | Capped |\n|---|---|---|---|---|---|---|---|---|\n",
                    peakName.c_str());
        for (int k = 0; k < numSlots; ++k)
        {
            const auto& s = bake->slots[size_t(k)];
            const auto& r = res[size_t(k)];
            char target[32] = "-";
            if (r.hasTarget)
                std::snprintf(target, sizeof target, "%+.2f", r.target);
            std::printf("| %s | %s | %.2f | %.6g | %s | %+.2f | %+.2f | %.3f | %s |\n", s.name.c_str(),
                        s.overlay.empty() ? "none" : s.overlay.c_str(), s.position, r.rms, target, r.gainDb, r.levelDb,
                        r.peak * gain(r.gainDb), r.capped ? "yes" : "no");
        }

        if (!jsonPath.empty())
        {
            std::FILE* f = std::fopen(jsonPath.c_str(), "w");
            if (f == nullptr)
                throw std::runtime_error("cannot write " + jsonPath);
            std::fprintf(f, "{\n  \"measured_by\": \"tools/cymbalis_trims (FastEngine)\",\n");
            std::fprintf(f, "  \"sample_rate\": %.17g,\n  \"velocity\": %.17g,\n  \"strike_time_s\": 0.0,\n", sr, velocity);
            std::fprintf(f, "  \"window_s\": %.17g,\n  \"reference_slot\": \"%s\",\n  \"reference_rms\": %.17g,\n",
                         windowSeconds, refName.c_str(), refRms);
            if (measurePeaks)
                std::fprintf(f, "  \"peak_limit\": %.17g,\n  \"peak_hits\": %d,\n  \"peak_percentile\": %.17g,\n"
                                "  \"peak_window_s\": %.17g,\n",
                             peakLimit, peakHits, 100.0 * kPeakPercentile, kPeakSeconds);
            std::fprintf(f, "  \"slots\": {\n");
            for (int k = 0; k < numSlots; ++k)
            {
                const auto& s = bake->slots[size_t(k)];
                const auto& r = res[size_t(k)];
                std::fprintf(f, "    \"%s\": {\"position\": %.17g, \"rms\": %.17g, \"gain_db\": %.17g, \"level_db\": %.17g",
                             s.name.c_str(), s.position, r.rms, r.gainDb, r.levelDb);
                if (!targets.empty() && sameAs.count(s.name) == 0)
                    std::fprintf(f, ", \"spear_target_db\": %.17g", r.target);
                if (const auto same = sameAs.find(s.name); same != sameAs.end())
                    std::fprintf(f, ", \"same_as\": \"%s\"", same->second.c_str());
                if (measurePeaks)
                    std::fprintf(f, ", \"peak\": %.17g, \"first_hit_peak\": %.17g", r.peak * gain(r.gainDb),
                                 r.firstPeak * gain(r.gainDb));
                if (measurePeaks && r.hasTarget)
                {
                    std::fprintf(f, ", \"capped\": %s", r.capped ? "true" : "false");
                    if (r.capped)
                    {
                        char reason[400];
                        std::snprintf(reason, sizeof reason,
                                      "At its SPEAR target (%+.1f dB vs BOW, trim %+.2f dB) one velocity-%.1f hit would "
                                      "peak at %.2f (%s) before the Volume knob, above the %.2f limit; capped to the "
                                      "largest trim that keeps that peak at %.2f.",
                                      r.target, r.targetGainDb, velocity, r.peak * gain(r.targetGainDb),
                                      peakName.c_str(), peakLimit, peakLimit);
                        std::fprintf(f, ", \"uncapped_gain_db\": %.17g, \"capped_level_db\": %.17g, \"cap_reason\": \"%s\"",
                                     r.targetGainDb, r.levelDb, reason);
                    }
                }
                std::fprintf(f, "}%s\n", k + 1 < numSlots ? "," : "");
            }
            std::fprintf(f, "  }\n}\n");
            std::fclose(f);
        }
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "cymbalis_trims: %s\n", e.what());
        return 1;
    }
}
