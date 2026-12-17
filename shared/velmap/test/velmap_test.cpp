// velmap_test — the shared VELOCITY MAP maths (shared/velmap/VelocityMap.h, docs/VELOCITY_MAP.md) against
// Modalis's own copy (test/modalis_VelocityMap_8b988e5.h: Modalis plugin/VelocityMap.h at 8b988e5), comparing
// float bits, not values:
//
//   curves      evalVelCurve on 10,000 maps' strength and strike curves (2 to 16 points, tidied by Modalis's
//               sanitise: random, rising, the drums' standard curves, flat, steep steps between neighbouring
//               velocities, turns, the range's limits, untidy points tidied) at every x from 0 to 128 in steps
//               of 0.25 and at 100 random x; and on empty and one-point curves.
//   sanitise    10,000 untidy maps (empty curves, single points, unsorted points, duplicate x, x off the ends,
//               fractional x that round onto one another, y NaN, infinite and out of range, rimFrom -5, 0, 1,
//               64, 127, 300 and others) tidied by both: the same points and the same rimFrom.
//   predicates  strengthIsStandard, strikeIsFlat, isStandard and operator== on every map of the sanitise check,
//               untidy and tidied, and on a copy with one point nudged by one ulp; the defaults and kStrikeMax.
//   ranges      the ranges are settings (new behaviour, checked by value): the PEDAL range (0, 127, 0, 127)
//               keeps a point at x 0 and adds its ends at 0 and 127, its standard curve is the identity; a share
//               range (1, 127, 0, 1) clamps y to 0 .. 1; a threshold with a range of its own.
//
//   velmap_test
//
// One fixed seed; in memory; prints a line per check; exit status 1 on a failure.
#include "VelocityMap.h"
#include "modalis_VelocityMap_8b988e5.h"

#include <algorithm>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <limits>
#include <string>
#include <vector>

namespace
{
int failures = 0;

void check (bool ok, const std::string& what)
{
    std::printf ("  %s: %s\n", ok ? "ok" : "FAILED", what.c_str());
    if (! ok)
        ++failures;
}

constexpr float kInf = std::numeric_limits<float>::infinity();
constexpr float kNaN = std::numeric_limits<float>::quiet_NaN();

std::uint32_t bits (float f)
{
    std::uint32_t u;
    std::memcpy (&u, &f, sizeof u);
    return u;
}

// splitmix64: the same numbers on every platform and standard library (std's distributions are not).
struct Rng
{
    std::uint64_t s;
    std::uint64_t next()
    {
        std::uint64_t z = (s += 0x9e3779b97f4a7c15ull);
        z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
        z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
        return z ^ (z >> 31);
    }
    int below (int n) { return (int) (next() % (std::uint64_t) n); }
    int between (int lo, int hi) { return lo + below (hi - lo + 1); }
    bool chance (int percent) { return below (100) < percent; }
    float unit() { return (float) (next() >> 40) * (1.0f / 16777216.0f); } // 0 .. 1, 24 bits
    float range (float lo, float hi) { return lo + (hi - lo) * unit(); }
};

using MPoint = tympanis::VelPoint;
using MMap = tympanis::VelocityMap;
using SPoint = velmap::VelPoint;
using SMap = velmap::VelocityMap;

std::vector<SPoint> shared (const std::vector<MPoint>& pts)
{
    std::vector<SPoint> out;
    for (const auto& p : pts)
        out.push_back ({ p.x, p.y });
    return out;
}

SMap shared (const MMap& m)
{
    SMap s;
    s.strength = shared (m.strength);
    s.strike = shared (m.strike);
    s.rimFrom = m.rimFrom;
    return s;
}

template <typename A, typename B>
bool samePoints (const std::vector<A>& a, const std::vector<B>& b)
{
    if (a.size() != b.size())
        return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (bits (a[i].x) != bits (b[i].x) || bits (a[i].y) != bits (b[i].y))
            return false;
    return true;
}

std::string curveText (const std::vector<MPoint>& pts)
{
    std::string t;
    for (const auto& p : pts)
    {
        char buf[64];
        std::snprintf (buf, sizeof buf, "%s%.9g:%.9g", t.empty() ? "" : " ", (double) p.x, (double) p.y);
        t += buf;
    }
    return t;
}

std::string count (long long n)
{
    std::string s = std::to_string (n);
    for (int i = (int) s.size() - 3; i > 0; i -= 3)
        s.insert ((size_t) i, ",");
    return s;
}

// ---------------------------------------------------------------------------------------------
// curves: evalVelCurve on tidied curves

enum CurveKind
{
    kRandom,
    kRising,
    kStandard,
    kFlat,
    kSteepStep,
    kTurns,
    kLimits,
    kTidied,
    kNumKinds
};
const char* const kKindNames[kNumKinds] = { "random", "rising", "standard", "flat", "steep step", "turns", "at the limits", "untidy, tidied" };

// n distinct whole velocities: 1, 127 and n - 2 between.
std::vector<float> wholeXs (Rng& rng, int n)
{
    std::vector<float> xs { 1.0f, 127.0f };
    while ((int) xs.size() < n)
    {
        const float x = (float) rng.between (2, 126);
        if (std::find (xs.begin(), xs.end(), x) == xs.end())
            xs.push_back (x);
    }
    return xs;
}

void shuffle (Rng& rng, std::vector<MPoint>& pts)
{
    for (size_t i = pts.size(); i > 1; --i)
        std::swap (pts[i - 1], pts[(size_t) rng.below ((int) i)]);
}

float randomY (Rng& rng, const velmap::Range& r);
std::vector<MPoint> untidyCurve (Rng& rng, const velmap::Range& r, int maxPoints);

// A curve of the kind over the range, shuffled, before Modalis's sanitise. strength: the kStandard curve is
// y = x (the strength curve's standard), else 0 (the strike curve's).
std::vector<MPoint> curveOfKind (Rng& rng, CurveKind kind, const velmap::Range& r, bool strength)
{
    std::vector<MPoint> pts;
    const int n = rng.between (2, 16);
    const auto xs = wholeXs (rng, n);
    switch (kind)
    {
        case kRandom:
            for (float x : xs)
                pts.push_back ({ x, rng.range (r.yLo, r.yHi) });
            break;
        case kRising:
        {
            std::vector<float> ys;
            for (int i = 0; i < n; ++i)
                ys.push_back (rng.range (r.yLo, r.yHi));
            std::sort (ys.begin(), ys.end());
            auto sortedXs = xs;
            std::sort (sortedXs.begin(), sortedXs.end());
            for (int i = 0; i < n; ++i)
                pts.push_back ({ sortedXs[(size_t) i], ys[(size_t) i] });
            break;
        }
        case kStandard:
            // the drums' standard curve, with points of its own on it at times
            for (float x : (rng.chance (50) ? std::vector<float> { 1.0f, 127.0f } : xs))
                pts.push_back ({ x, strength ? x : 0.0f });
            break;
        case kFlat:
        {
            const float y = rng.chance (30) ? (rng.chance (50) ? r.yLo : r.yHi) : rng.range (r.yLo, r.yHi);
            for (float x : xs)
                pts.push_back ({ x, y });
            break;
        }
        case kSteepStep:
        {
            // from the bottom to the top (or back) between two neighbouring velocities, flat or random either side
            const float k = (float) rng.between (1, 126);
            const bool up = rng.chance (50);
            const bool flatSides = rng.chance (50);
            const float lo = up ? r.yLo : r.yHi, hi = up ? r.yHi : r.yLo;
            pts.push_back ({ k, lo });
            pts.push_back ({ k + 1, hi });
            for (float x : xs)
                if (x < k)
                    pts.push_back ({ x, flatSides ? lo : rng.range (r.yLo, r.yHi) });
                else if (x > k + 1)
                    pts.push_back ({ x, flatSides ? hi : rng.range (r.yLo, r.yHi) });
            while (pts.size() > 16)
                pts.pop_back(); // points between, never an end: xs starts 1, 127
            break;
        }
        case kTurns:
        {
            // up and down in turn: the tangent is flat at every turn
            auto sortedXs = xs;
            std::sort (sortedXs.begin(), sortedXs.end());
            const float mid = 0.5f * (r.yLo + r.yHi);
            bool high = rng.chance (50);
            for (float x : sortedXs)
            {
                pts.push_back ({ x, high ? rng.range (mid, r.yHi) : rng.range (r.yLo, mid) });
                high = ! high;
            }
            break;
        }
        case kLimits:
            for (float x : xs)
            {
                const int k = rng.below (3);
                pts.push_back ({ x, k == 0 ? r.yLo : k == 1 ? r.yHi : 0.5f * (r.yLo + r.yHi) });
            }
            break;
        case kTidied:
        case kNumKinds:
            pts = untidyCurve (rng, r, 14); // with the ends added, 16 at most
            break;
    }
    if (kind != kTidied)
        shuffle (rng, pts);
    return pts;
}

void curveChecks (Rng& rng)
{
    std::printf ("curves\n");
    constexpr int kMaps = 10000;
    long long values = 0, wrong = 0;
    int printed = 0;
    size_t fewest = 1000, most = 0;
    int kinds[2][kNumKinds] = {};
    std::vector<float> grid;
    for (int k = 0; k <= 512; ++k)
        grid.push_back ((float) k * 0.25f);

    for (int m = 0; m < kMaps; ++m)
    {
        MMap map;
        const auto ks = (CurveKind) rng.below (kNumKinds), kk = (CurveKind) rng.below (kNumKinds);
        map.strength = curveOfKind (rng, ks, velmap::kStrengthRange, true);
        map.strike = curveOfKind (rng, kk, velmap::kStrikeRange, false);
        map.sanitise(); // Modalis's
        ++kinds[0][ks];
        ++kinds[1][kk];
        const std::vector<MPoint>* curves[2] = { &map.strength, &map.strike };
        for (int c = 0; c < 2; ++c)
        {
            const auto& mp = *curves[c];
            const auto sp = shared (mp);
            fewest = std::min (fewest, mp.size());
            most = std::max (most, mp.size());
            auto xs = grid;
            for (int i = 0; i < 100; ++i)
                xs.push_back (rng.range (0.0f, 128.0f));
            for (float x : xs)
            {
                const float a = tympanis::evalVelCurve (mp, x), b = velmap::evalVelCurve (sp, x);
                ++values;
                if (bits (a) != bits (b))
                {
                    ++wrong;
                    if (printed++ < 5)
                        std::printf ("    map %d %s at x %.9g: Modalis %.9g, shared %.9g (%s)\n", m, c == 0 ? "strength" : "strike",
                                     (double) x, (double) a, (double) b, curveText (mp).c_str());
                }
            }
        }
    }
    std::string mix;
    for (int k = 0; k < kNumKinds; ++k)
        mix += std::string (k ? ", " : "") + kKindNames[k] + " " + count (kinds[0][k]) + "/" + count (kinds[1][k]);
    std::printf ("    %s maps, strength/strike curves of each kind: %s\n", count (kMaps).c_str(), mix.c_str());
    std::printf ("    %zu to %zu points; each curve at 513 x (0 to 128 in steps of 0.25) and 100 random x\n", fewest, most);
    check (wrong == 0 && fewest >= 2 && most <= 16,
           "evalVelCurve, " + count (values) + " values, the same float bits as Modalis's" + (wrong ? " (" + count (wrong) + " differ)" : ""));

    // empty and one-point curves (not tidied): 0, and the point's y whatever x, NaN and infinities included
    long long few = 0, fewWrong = 0;
    for (int i = 0; i < 2000; ++i)
    {
        std::vector<MPoint> mp;
        if (i % 4 != 0)
            mp.push_back ({ rng.range (-10.0f, 140.0f), randomY (rng, i % 2 ? velmap::kStrengthRange : velmap::kStrikeRange) });
        const auto sp = shared (mp);
        for (int k = 0; k < 20; ++k)
        {
            const float x = rng.range (-10.0f, 140.0f);
            ++few;
            fewWrong += bits (tympanis::evalVelCurve (mp, x)) != bits (velmap::evalVelCurve (sp, x));
        }
    }
    check (fewWrong == 0, "evalVelCurve on empty and one-point curves, " + count (few) + " values, the same bits");
}

// ---------------------------------------------------------------------------------------------
// sanitise: untidy maps

float randomY (Rng& rng, const velmap::Range& r)
{
    const int k = rng.below (100);
    const float span = r.yHi - r.yLo;
    if (k < 50) return rng.range (r.yLo, r.yHi);
    if (k < 58) return rng.chance (50) ? r.yLo : r.yHi;
    if (k < 64) return std::round (rng.range (r.yLo, r.yHi));
    if (k < 70) return r.yLo - rng.range (0.0f, 2.0f) * span;               // below the range
    if (k < 76) return r.yHi + rng.range (0.0f, 2.0f) * span;               // above it
    if (k < 79) return rng.chance (50) ? -1e30f : 1e30f;
    if (k < 85) return kNaN;
    if (k < 89) return kInf;
    if (k < 93) return -kInf;
    if (k < 96) return -0.0f;
    const float limit = rng.chance (50) ? r.yLo : r.yHi; // (one draw per statement: the same maps on every compiler)
    return std::nextafter (limit, rng.chance (50) ? kInf : -kInf); // one ulp off a limit
}

float xBelow (Rng& rng)
{
    static const float xs[] = { 0.5f, 0.4f, 0.0f, -0.0f, -0.5f, -1.0f, -3.0f, -1e6f, -kInf, 0.999f };
    return rng.chance (70) ? xs[rng.below (10)] : rng.range (-20.0f, 1.0f);
}

float xAbove (Rng& rng)
{
    static const float xs[] = { 127.4f, 127.5f, 127.0001f, 128.0f, 130.0f, 300.0f, 1e9f, kInf };
    return rng.chance (70) ? xs[rng.below (8)] : rng.range (127.0f, 160.0f);
}

std::vector<MPoint> untidyCurve (Rng& rng, const velmap::Range& r, int maxPoints)
{
    std::vector<MPoint> pts;
    const int shape = rng.below (100);
    if (shape < 8)
        return pts; // empty
    if (shape < 20)
    {
        // one point
        static const float xs[] = { 1.0f, 127.0f, 64.0f, 1.4f, 126.6f, 0.4f, 127.5f, 2.5f };
        const int k = rng.below (10);
        pts.push_back ({ k < 8 ? xs[k] : k == 8 ? xBelow (rng) : xAbove (rng), randomY (rng, r) });
        return pts;
    }
    const int n = rng.between (2, std::max (2, maxPoints));
    for (int i = 0; i < n; ++i)
    {
        float x;
        const int k = rng.below (100);
        if (k < 40)
            x = (float) rng.between (1, 127);
        else if (k < 52)
            x = (float) rng.between (1, 126) + rng.unit();                          // fractional
        else if (k < 56)
        {
            x = (float) rng.between (1, 126);
            x += rng.chance (50) ? 0.5f : -0.5f; // half way: rounds away from 0
        }
        else if (k < 63 && ! pts.empty())
            x = pts[(size_t) rng.below ((int) pts.size())].x;                       // a duplicate
        else if (k < 72 && ! pts.empty())
        {
            x = std::round (pts[(size_t) rng.below ((int) pts.size())].x); // rounds onto another
            x += rng.range (-0.5f, 0.49f);
        }
        else if (k < 81)
            x = xBelow (rng);
        else if (k < 90)
            x = xAbove (rng);
        else
            x = rng.range (-5.0f, 135.0f);
        pts.push_back ({ x, randomY (rng, r) });
    }
    if (rng.chance (25))
        std::stable_sort (pts.begin(), pts.end(), [] (const MPoint& a, const MPoint& b) { return a.x < b.x; });
    return pts;
}

int randomRimFrom (Rng& rng)
{
    static const int listed[] = { -5, 0, 1, 64, 127, 300 };
    const int k = rng.below (100);
    if (k < 60) return listed[rng.below (6)];
    if (k < 95) return rng.between (-1000, 1000);
    return rng.chance (50) ? INT_MIN : INT_MAX;
}

// A map whose tidied form is often standard, or one step from it: the drums' standard curves with
// points of their own on them, at times untidy (unsorted, a duplicate, an end missing or off its x).
MMap nearlyStandardMap (Rng& rng)
{
    MMap m;
    m.strength.clear();
    m.strike.clear();
    const int n = rng.between (2, 10);
    const auto xs = wholeXs (rng, n);
    for (float x : xs)
        if (! (rng.chance (10)))
            m.strength.push_back ({ x, x });
    for (float x : xs)
        if (! (rng.chance (10)))
            m.strike.push_back ({ x, rng.chance (20) ? -0.0f : 0.0f });
    if (rng.chance (20))
        m.strength.push_back ({ -3.0f, -3.0f }); // off the end, clamped to 1 then kept or dropped
    if (rng.chance (20) && ! m.strength.empty())
        m.strength.push_back (m.strength[(size_t) rng.below ((int) m.strength.size())]);
    if (rng.chance (15))
        m.strike.push_back ({ (float) rng.between (1, 127), rng.range (-0.95f, 0.95f) });
    shuffle (rng, m.strength);
    shuffle (rng, m.strike);
    m.rimFrom = rng.chance (80) ? 0 : randomRimFrom (rng);
    return m;
}

struct Cover
{
    long long emptyCurve = 0, single = 0, singleAt1 = 0, singleAt127 = 0, unsorted = 0, duplicateX = 0, xBelow1 = 0,
              xAbove127 = 0, roundTogether = 0, yNaN = 0, yInf = 0, yOut = 0;
    long long rim[6] = {};
};

void cover (Cover& c, const std::vector<MPoint>& pts, const velmap::Range& r)
{
    c.emptyCurve += pts.empty();
    if (pts.size() == 1)
    {
        ++c.single;
        c.singleAt1 += pts[0].x == 1.0f;
        c.singleAt127 += pts[0].x == 127.0f;
    }
    bool unsorted = false, dup = false, together = false, below = false, above = false, nan = false, inf = false, out = false;
    for (size_t i = 0; i < pts.size(); ++i)
    {
        const auto& p = pts[i];
        if (i + 1 < pts.size() && pts[i + 1].x < p.x) unsorted = true;
        for (size_t j = i + 1; j < pts.size(); ++j)
        {
            if (pts[j].x == p.x) dup = true;
            else if (std::round (pts[j].x) == std::round (p.x) && std::isfinite (p.x)
                     && (std::round (p.x) != p.x || std::round (pts[j].x) != pts[j].x)) together = true;
        }
        below |= p.x < 1.0f;
        above |= p.x > 127.0f;
        nan |= std::isnan (p.y);
        inf |= std::isinf (p.y);
        out |= std::isfinite (p.y) && (p.y < r.yLo || p.y > r.yHi);
    }
    c.unsorted += unsorted;
    c.duplicateX += dup;
    c.roundTogether += together;
    c.xBelow1 += below;
    c.xAbove127 += above;
    c.yNaN += nan;
    c.yInf += inf;
    c.yOut += out;
}

struct MapPair
{
    MMap raw, tidy;
};

std::vector<MapPair> sanitiseChecks (Rng& rng)
{
    std::printf ("sanitise\n");
    constexpr int kMaps = 10000;
    std::vector<MapPair> maps;
    Cover cv;
    long long wrong = 0, points = 0;
    int printed = 0;
    for (int m = 0; m < kMaps; ++m)
    {
        MMap raw;
        if (rng.chance (15))
            raw = nearlyStandardMap (rng);
        else
        {
            raw.strength = untidyCurve (rng, velmap::kStrengthRange, 20);
            raw.strike = untidyCurve (rng, velmap::kStrikeRange, 20);
            raw.rimFrom = randomRimFrom (rng);
        }
        cover (cv, raw.strength, velmap::kStrengthRange);
        cover (cv, raw.strike, velmap::kStrikeRange);
        static const int listed[] = { -5, 0, 1, 64, 127, 300 };
        for (int k = 0; k < 6; ++k)
            cv.rim[k] += raw.rimFrom == listed[k];

        MMap tidyM = raw;
        tidyM.sanitise(); // Modalis's
        SMap tidyS = shared (raw);
        tidyS.sanitise(); // the shared one
        points += (long long) (tidyM.strength.size() + tidyM.strike.size());
        const bool same = samePoints (tidyM.strength, tidyS.strength) && samePoints (tidyM.strike, tidyS.strike)
                       && tidyM.rimFrom == tidyS.rimFrom;
        if (! same)
        {
            ++wrong;
            if (printed++ < 5)
                std::printf ("    map %d: strength %s / strike %s / rimFrom %d: Modalis gives %s / %s / %d\n", m,
                             curveText (raw.strength).c_str(), curveText (raw.strike).c_str(), raw.rimFrom,
                             curveText (tidyM.strength).c_str(), curveText (tidyM.strike).c_str(), tidyM.rimFrom);
        }
        maps.push_back ({ raw, tidyM });
    }
    std::printf ("    %s maps (%s curves): empty %s, one point %s (at 1: %s, at 127: %s), unsorted %s, duplicate x %s,\n"
                 "    x below 1 %s, x above 127 %s, fractional x rounding onto one another %s,\n"
                 "    y NaN %s, y infinite %s, y finite and out of range %s;\n"
                 "    rimFrom -5: %s, 0: %s, 1: %s, 64: %s, 127: %s, 300: %s\n",
                 count (kMaps).c_str(), count (2 * kMaps).c_str(), count (cv.emptyCurve).c_str(), count (cv.single).c_str(),
                 count (cv.singleAt1).c_str(), count (cv.singleAt127).c_str(), count (cv.unsorted).c_str(),
                 count (cv.duplicateX).c_str(), count (cv.xBelow1).c_str(), count (cv.xAbove127).c_str(),
                 count (cv.roundTogether).c_str(), count (cv.yNaN).c_str(), count (cv.yInf).c_str(), count (cv.yOut).c_str(),
                 count (cv.rim[0]).c_str(), count (cv.rim[1]).c_str(), count (cv.rim[2]).c_str(), count (cv.rim[3]).c_str(),
                 count (cv.rim[4]).c_str(), count (cv.rim[5]).c_str());
    bool covered = cv.emptyCurve && cv.singleAt1 && cv.singleAt127 && cv.unsorted && cv.duplicateX && cv.xBelow1 && cv.xAbove127
                && cv.roundTogether && cv.yNaN && cv.yInf && cv.yOut;
    for (long long r : cv.rim)
        covered = covered && r > 0;
    check (covered, "every listed kind of untidy map is among them");
    check (wrong == 0, "sanitise: the same points (" + count (points) + ", x and y bits) and the same rimFrom as Modalis's on every map"
                           + (wrong ? " (" + count (wrong) + " maps differ)" : ""));
    return maps;
}

// ---------------------------------------------------------------------------------------------
// predicates

struct Answers
{
    bool strength, strike, standard;
};

Answers answers (const MMap& m) { return { m.strengthIsStandard(), m.strikeIsFlat(), m.isStandard() }; }
Answers answers (const SMap& m) { return { m.strengthIsStandard(), m.strikeIsFlat(), m.isStandard() }; }
bool same (const Answers& a, const Answers& b) { return a.strength == b.strength && a.strike == b.strike && a.standard == b.standard; }

// One point of the map one ulp up or down (x or y), the same in both copies. Returns whether a value moved.
bool nudge (Rng& rng, MMap& m, SMap& s)
{
    const bool inStrength = m.strike.empty() || (! m.strength.empty() && rng.chance (50));
    auto& mp = inStrength ? m.strength : m.strike;
    auto& sp = inStrength ? s.strength : s.strike;
    if (mp.empty())
        return false;
    const size_t i = (size_t) rng.below ((int) mp.size());
    const bool onX = rng.chance (30);
    const float to = rng.chance (50) ? kInf : -kInf;
    float& mv = onX ? mp[i].x : mp[i].y;
    float& sv = onX ? sp[i].x : sp[i].y;
    const float before = mv;
    mv = sv = std::nextafter (before, to);
    return bits (mv) != bits (before);
}

void predicateChecks (Rng& rng, const std::vector<MapPair>& maps)
{
    std::printf ("predicates\n");
    long long cases = 0, wrong = 0, eqWrong = 0, nudgedWrong = 0, movedButEqual = 0;
    long long trueStrength = 0, trueStrike = 0, trueStandard = 0, nudgedTidy = 0;
    for (const auto& pair : maps)
    {
        const MMap* forms[2] = { &pair.raw, &pair.tidy };
        const SMap sRaw = shared (pair.raw), sTidy = shared (pair.tidy);
        const SMap* sforms[2] = { &sRaw, &sTidy };
        for (int f = 0; f < 2; ++f)
        {
            const MMap& m = *forms[f];
            const SMap& s = *sforms[f];
            const auto am = answers (m);
            ++cases;
            wrong += ! same (am, answers (s));
            if (f == 1)
            {
                trueStrength += am.strength;
                trueStrike += am.strike;
                trueStandard += am.standard;
            }
            eqWrong += (m == m) != (s == s);
            eqWrong += (m == *forms[1 - f]) != (s == *sforms[1 - f]);

            MMap mn = m;
            SMap sn = s;
            const bool moved = nudge (rng, mn, sn);
            ++cases;
            wrong += ! same (answers (mn), answers (sn));
            nudgedWrong += (m == mn) != (s == sn) || (mn == m) != (sn == s);
            if (f == 1 && moved)
            {
                ++nudgedTidy;
                movedButEqual += (s == sn);
            }
        }
    }
    std::printf ("    %s maps, untidy and tidied, each also with one point nudged by one ulp: %s cases;\n"
                 "    tidied: strengthIsStandard true on %s, strikeIsFlat on %s, isStandard on %s\n",
                 count ((long long) maps.size()).c_str(), count (cases).c_str(), count (trueStrength).c_str(),
                 count (trueStrike).c_str(), count (trueStandard).c_str());
    check (wrong == 0 && trueStrength > 0 && trueStrike > 0 && trueStandard > 0,
           "strengthIsStandard, strikeIsFlat and isStandard as Modalis's on every case");
    check (eqWrong == 0 && nudgedWrong == 0, "operator== as Modalis's: a map with itself, untidy with tidied, and with its nudged copy");
    check (movedButEqual == 0 && nudgedTidy > 0,
           "a tidied map is not equal to its copy one ulp off (" + count (nudgedTidy) + " copies)");

    const MMap dm;
    const SMap ds;
    check (samePoints (dm.strength, ds.strength) && samePoints (dm.strike, ds.strike) && dm.rimFrom == ds.rimFrom
               && ds.isStandard() && ds == shared (dm),
           "the defaults as Modalis's: strength 1:1 127:127, strike 1:0 127:0, rimFrom 0 (standard)");
    check (bits (SMap::kStrikeMax) == bits (MMap::kStrikeMax) && bits (velmap::kStrikeRange.yHi) == bits (MMap::kStrikeMax)
               && bits (velmap::kStrikeRange.yLo) == bits (-MMap::kStrikeMax),
           "kStrikeMax as Modalis's (0.95), and the strike range's y limits -kStrikeMax .. kStrikeMax");
    check (velmap::kStrengthRange.xLo == 1.0f && velmap::kStrengthRange.xHi == 127.0f && velmap::kStrengthRange.yLo == 1.0f
               && velmap::kStrengthRange.yHi == 127.0f && velmap::kStrikeRange.xLo == 1.0f && velmap::kStrikeRange.xHi == 127.0f,
           "the named ranges: strength (1, 127, 1, 127), strike (1, 127, -0.95, 0.95)");
}

// ---------------------------------------------------------------------------------------------
// ranges: new behaviour, by value

bool isCurve (const std::vector<SPoint>& pts, const std::vector<SPoint>& want)
{
    return samePoints (pts, want);
}

std::string text (const std::vector<SPoint>& pts)
{
    std::vector<MPoint> m;
    for (const auto& p : pts)
        m.push_back ({ p.x, p.y });
    return curveText (m);
}

void rangeChecks()
{
    std::printf ("ranges\n");
    const velmap::Range pedal { 0.0f, 127.0f, 0.0f, 127.0f };
    const velmap::Range share { 1.0f, 127.0f, 0.0f, 1.0f };

    std::vector<SPoint> a { { 64, 80 }, { 0, 10 } };
    velmap::sanitiseCurve (a, pedal, 0.0f, 127.0f);
    check (isCurve (a, { { 0, 10 }, { 64, 80 }, { 127, 80 } }),
           "PEDAL range: a point at x 0 kept, the end at 127 added with its neighbour's y (" + text (a) + ")");

    std::vector<SPoint> b { { 64, 80 } };
    velmap::sanitiseCurve (b, pedal, 0.0f, 127.0f);
    check (isCurve (b, { { 0, 80 }, { 64, 80 }, { 127, 80 } }), "PEDAL range: one point, the ends added at 0 and 127 (" + text (b) + ")");

    std::vector<SPoint> c;
    velmap::sanitiseCurve (c, pedal, 0.0f, 127.0f);
    bool straight = true;
    for (int cc = 0; cc <= 127; ++cc)
        straight = straight && std::fabs (velmap::evalVelCurve (c, (float) cc) - (float) cc) <= 1e-3f;
    check (isCurve (c, { { 0, 0 }, { 127, 127 } }) && velmap::isIdentity (c) && straight,
           "PEDAL range: the standard curve, empty tidied, is 0:0 127:127, isIdentity holds and it plays CC 0 .. 127 straight (within 0.001)");

    std::vector<SPoint> d { { 130, 200 }, { -3, 5 }, { 0.4f, 7 }, { 63.5f, -4 }, { 64.4f, 9 } };
    velmap::sanitiseCurve (d, pedal, 0.0f, 127.0f);
    check (isCurve (d, { { 0, 5 }, { 64, 0 }, { 127, 127 } }),
           "PEDAL range: x clamped to 0 .. 127 after rounding, the first of two at one x kept, y clamped (" + text (d) + ")");

    std::vector<SPoint> e { { 0, 10 }, { 64, 80 } };
    velmap::sanitiseCurve (e, velmap::kStrengthRange, 1.0f, 127.0f);
    check (isCurve (e, { { 1, 10 }, { 64, 80 }, { 127, 80 } }), "the strength range moves the same point at x 0 to 1 (" + text (e) + ")");

    std::vector<SPoint> f { { 1, -0.5f }, { 32, 0.3f }, { 64, 1.7f }, { 96, kNaN }, { 100, kInf }, { 110, -kInf }, { 127, 0.5f } };
    velmap::sanitiseCurve (f, share, 0.0f, 0.0f);
    check (isCurve (f, { { 1, 0 }, { 32, 0.3f }, { 64, 1 }, { 96, 0 }, { 100, 0 }, { 110, 0 }, { 127, 0.5f } }),
           "a share range (1, 127, 0, 1) clamps y to 0 .. 1; NaN and both infinities 0, as every range (" + text (f) + ")");

    std::vector<SPoint> g;
    velmap::sanitiseCurve (g, share, 1.0f, 1.0f);
    check (velmap::isFlat (g, 1.0f) && ! velmap::isFlat (g, 0.0f) && ! velmap::isIdentity (g), "a share range's empty curve with ends at 1 is flat at 1");

    check (velmap::sanitiseThreshold (-5) == 0 && velmap::sanitiseThreshold (0) == 0 && velmap::sanitiseThreshold (1) == 1
               && velmap::sanitiseThreshold (64) == 64 && velmap::sanitiseThreshold (127) == 127 && velmap::sanitiseThreshold (300) == 127,
           "sanitiseThreshold: -5 0, 0 0, 1 1, 64 64, 127 127, 300 127");
    check (velmap::sanitiseThreshold (5, 10, 100) == 10 && velmap::sanitiseThreshold (0, 10, 100) == 0
               && velmap::sanitiseThreshold (-1, 10, 100) == 0 && velmap::sanitiseThreshold (50, 10, 100) == 50
               && velmap::sanitiseThreshold (200, 10, 100) == 100,
           "sanitiseThreshold with a range of its own (10 .. 100): 5 10, 0 0, -1 0, 50 50, 200 100");
}
} // namespace

int main()
{
    Rng rng { 0x5EED2026121701ull };
    curveChecks (rng);
    const auto maps = sanitiseChecks (rng);
    predicateChecks (rng, maps);
    rangeChecks();
    std::printf (failures == 0 ? "velmap test: every check passed\n" : "velmap test: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
