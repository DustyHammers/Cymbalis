#pragma once

// The VELOCITY MAP's maths, shared by the drums (Modalis) and the cymbals (docs/VELOCITY_MAP.md). Plain
// C++17, no JUCE. Moved here from Modalis's plugin/VelocityMap.h (Modalis main 8b988e5) so that the drums'
// map and the cymbals' are one piece of code; test/velmap_test.cpp checks it bit for bit against that copy.
//
// A velocity map is a set of curves over the incoming velocity, saved with the session (not parameters).
// Each curve goes through its points smoothly: monotone cubic (Fritsch-Carlson), so a curve never
// overshoots past a point. Each has a point at either end of its x range (they move up and down only);
// the points in between are freely added.
//
//   evalVelCurve    a curve at x.
//   Range           a curve's settings: its x ends and its y limits. A velocity curve's x runs 1 .. 127;
//                   the hi-hat's PEDAL lane (the cymbal map) runs over the pedal CC, 0 .. 127.
//   sanitiseCurve   a curve tidied within its range: sorted, whole x, no two points at one x, a point at
//                   each end, y within its limits.
//   isIdentity, isFlat   the tests a lane needs for "standard".
//   sanitiseThreshold    a threshold (the drums' rim shot): 0 or below is off, else clamped to its range.
//   VelocityMap     the drums' map (strength, strike, rim shot), Modalis's API and results unchanged.
//
// The drums' map stays the drums': the cymbal map (step 2, docs/VELOCITY_MAP.md) has lanes of its own in the
// instrument layer, built on evalVelCurve, Range and sanitiseCurve with ranges of their own.

#include <algorithm>
#include <cmath>
#include <vector>

namespace velmap
{

// exactly equal (without -Wfloat-equal's complaint: these are stored values, compared as such)
inline bool sameValue (float a, float b) noexcept { return ! (a < b) && ! (b < a); }

struct VelPoint
{
    float x = 1, y = 0;
    bool operator== (const VelPoint& o) const noexcept { return sameValue (x, o.x) && sameValue (y, o.y); }
};

// The curve through pts (sorted by x, at least two) at x.
inline float evalVelCurve (const std::vector<VelPoint>& pts, float x) noexcept
{
    const size_t n = pts.size();
    if (n == 0) return 0;
    if (n == 1 || x <= pts.front().x) return pts.front().y;
    if (x >= pts.back().x) return pts.back().y;
    size_t i = 0;
    while (i + 2 < n && x > pts[i + 1].x) ++i;
    const auto slope = [&] (size_t k) { return (pts[k + 1].y - pts[k].y) / (pts[k + 1].x - pts[k].x); };
    // the tangent at point k: the end segments' slopes at the ends, flat at a turn, else the
    // harmonic mean of the two slopes
    const auto tangent = [&] (size_t k) {
        if (k == 0) return slope (0);
        if (k == n - 1) return slope (n - 2);
        const float a = slope (k - 1), b = slope (k);
        return a * b <= 0 ? 0.0f : 2.0f / (1.0f / a + 1.0f / b);
    };
    const float h = pts[i + 1].x - pts[i].x, t = (x - pts[i].x) / h, t2 = t * t, t3 = t2 * t;
    return (2 * t3 - 3 * t2 + 1) * pts[i].y + (t3 - 2 * t2 + t) * h * tangent (i)
         + (-2 * t3 + 3 * t2) * pts[i + 1].y + (t3 - t2) * h * tangent (i + 1);
}

// A curve's settings: x runs xLo .. xHi (whole numbers, a point at each end), y stays within yLo .. yHi.
// xLo < xHi and yLo <= yHi.
struct Range
{
    float xLo, xHi, yLo, yHi;
};

// The drums' two curves (VelocityMap below).
//   strength  the velocity struck with, x and y in velocity 1 .. 127.
//   strike    the offset from the Strike Position, -0.95 .. 0.95 (the knob's range is 0 .. 0.95).
inline constexpr Range kStrengthRange { 1.0f, 127.0f, 1.0f, 127.0f };
inline constexpr Range kStrikeRange { 1.0f, 127.0f, -0.95f, 0.95f };

// The curve tidied within its range: x rounded to a whole number, then clamped to xLo .. xHi; y clamped to
// yLo .. yHi; sorted by x (a stable sort); of two points at one x, the first kept; a missing end added with
// its neighbour's y (endY0 at xLo when the curve is empty, then endY1 at xHi when only one point is left).
// A y that is not finite becomes 0, whatever the range (Modalis's rule, kept: for a strength curve that is
// below its own range, and its tables clamp it to 1 .. 127 afterwards).
inline void sanitiseCurve (std::vector<VelPoint>& pts, const Range& r, float endY0, float endY1)
{
    for (auto& p : pts)
    {
        p.x = std::clamp (std::round (p.x), r.xLo, r.xHi);
        p.y = std::isfinite (p.y) ? std::clamp (p.y, r.yLo, r.yHi) : 0.0f;
    }
    std::stable_sort (pts.begin(), pts.end(), [] (const VelPoint& a, const VelPoint& b) { return a.x < b.x; });
    pts.erase (std::unique (pts.begin(), pts.end(), [] (const VelPoint& a, const VelPoint& b) { return sameValue (a.x, b.x); }), pts.end());
    if (pts.empty() || ! sameValue (pts.front().x, r.xLo)) pts.insert (pts.begin(), VelPoint { r.xLo, pts.empty() ? endY0 : pts.front().y });
    if (! sameValue (pts.back().x, r.xHi)) pts.push_back (VelPoint { r.xHi, pts.size() == 1 ? endY1 : pts.back().y });
}

// y = x at every point (a strength curve's standard).
inline bool isIdentity (const std::vector<VelPoint>& pts) noexcept
{
    return std::all_of (pts.begin(), pts.end(), [] (const VelPoint& p) { return sameValue (p.y, p.x); });
}

// y = value at every point (a strike curve's standard: 0).
inline bool isFlat (const std::vector<VelPoint>& pts, float value) noexcept
{
    return std::all_of (pts.begin(), pts.end(), [value] (const VelPoint& p) { return sameValue (p.y, value); });
}

// A threshold: 0 or below gives 0 (off); otherwise clamped to lo .. hi.
inline int sanitiseThreshold (int from, int lo = 1, int hi = 127) noexcept
{
    return from <= 0 ? 0 : std::clamp (from, lo, hi);
}

// A drum's VELOCITY MAP (Modalis, 2026-12-06): two curves over the incoming velocity and a rim-shot
// threshold, saved with the session (not parameters).
//
//   strength  the velocity the drum is struck with, before Velocity Sensitivity (which then shapes
//             it as it shapes any hit): x and y in velocity 1 .. 127. Standard: y = x.
//   strike    where the stick lands, as an offset from the drum's Strike Position (the knob moves
//             the whole curve; the sum stops at centre 0 and edge 0.95). Standard: 0 everywhere.
//   rimFrom   a head note at this velocity and up plays the drum's rim shot at that velocity;
//             0: off (standard). Replaces Rim Shots by Velocity's fixed 120.
//
// The same API and results as Modalis's tympanis::VelocityMap, so that Modalis can take this one in its
// place and change nothing else.
struct VelocityMap
{
    static constexpr float kStrikeMax = 0.95f; // the Strike Position's range, 0 .. 0.95

    std::vector<VelPoint> strength { { 1, 1 }, { 127, 127 } };
    std::vector<VelPoint> strike { { 1, 0 }, { 127, 0 } };
    int rimFrom = 0;

    bool strengthIsStandard() const noexcept { return isIdentity (strength); }
    bool strikeIsFlat() const noexcept { return isFlat (strike, 0.0f); }
    bool isStandard() const noexcept { return strengthIsStandard() && strikeIsFlat() && rimFrom == 0; }
    bool operator== (const VelocityMap& o) const noexcept { return strength == o.strength && strike == o.strike && rimFrom == o.rimFrom; }

    // Sorted, whole velocities, no two points at one velocity, the ends at 1 and 127, values in range.
    void sanitise()
    {
        sanitiseCurve (strength, kStrengthRange, 1.0f, 127.0f);
        sanitiseCurve (strike, kStrikeRange, 0.0f, 0.0f);
        rimFrom = sanitiseThreshold (rimFrom);
    }
};

} // namespace velmap
