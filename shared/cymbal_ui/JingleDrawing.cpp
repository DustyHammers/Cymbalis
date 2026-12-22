#include "JingleDrawing.h"

#include <algorithm>
#include <cmath>

namespace cymbalis::ui::wire
{

namespace
{
constexpr double kPi = 3.14159265358979323846;

std::uint64_t mix (std::uint64_t x) noexcept
{
    x += 0x9e3779b97f4a7c15ULL;
    x = (x ^ (x >> 30)) * 0xbf58476d1ce4e5b9ULL;
    x = (x ^ (x >> 27)) * 0x94d049bb133111ebULL;
    return x ^ (x >> 31);
}

double unit (std::uint64_t x) noexcept { return (double) (x >> 11) * (1.0 / 9007199254740992.0); }

// Pair p's smooth random value, 0 to 1, at `seconds` (value noise at its rate, steps joined by a smoothstep); `which`
// picks one of its independent streams (the lift, the tip's size, the tip's direction).
double noise (const JingleDrawing& d, int p, int which, double seconds) noexcept
{
    const double t = seconds * d.rateHz[(std::size_t) p] * (1.0 + 0.37 * which) + d.phase[(std::size_t) p] + 11.0 * which;
    const double k = std::floor (t), f = t - k;
    const auto at = [&] (double step) {
        const std::uint64_t a = 0x632be59bd9b4e019u, b = 0x9e3779b97f4a7c15u;
        return unit (mix (d.seed + a * (std::uint64_t) (p + 1 + 7 * which) + (std::uint64_t) (std::int64_t) step * b));
    };
    const double w = f * f * (3.0 - 2.0 * f);
    return at (k) + (at (k + 1.0) - at (k)) * w;
}
} // namespace

JingleDrawing jingleDrawing (const Geometry& g, double radiusInches, double angle)
{
    JingleDrawing d;
    const double inch = 1.0 / radiusInches;
    d.ringR = 2.5 * inch;      // 5" across
    d.halfWidth = 0.22 * inch; // its band 0.44" wide
    d.jingleR = 0.55 * inch;   // jingles 1.1" across
    d.gap = 0.10 * inch;
    d.maxLift = 0.10 * inch;
    d.maxTip = 0.05 * inch;
    // Resting on the cymbal: at the highest point of the surface under its outer edge, just above it.
    double top = 0.0;
    for (int k = 0; k < 72; ++k)
        top = std::max (top, g.surfaceHeight (d.ringR + d.halfWidth, 2.0 * kPi * k / 72.0));
    d.z = top + 0.03 * inch;
    d.seed = 0x4a494e474c455352ULL;
    for (int p = 0; p < kJinglePairs; ++p)
    {
        d.theta[(std::size_t) p] = angle + 2.0 * kPi * p / kJinglePairs;
        d.rateHz[(std::size_t) p] = 9.0 + 9.0 * unit (mix (d.seed + 31u * (std::uint64_t) p));
        d.phase[(std::size_t) p] = 100.0 * unit (mix (d.seed + 977u * (std::uint64_t) p + 5u));
    }
    return d;
}

void jingleScreen (const Camera& cam, const Frame& f, const JingleDrawing& d, const float* shakes, double seconds,
                   std::vector<JingleLine>& lines, std::vector<JinglePolygon>& polygons)
{
    lines.clear();
    polygons.clear();
    // A point in the cymbal's frame (x, y at rest, height z) on screen: spun, then on the tilt's plane and lifted, as
    // the hardware and the chain's beads are.
    const double spin = f.spinDeg * kPi / 180.0, cs = std::cos (spin), sn = std::sin (spin);
    const auto at = [&] (double x, double y, double z) {
        const double X = x * cs - y * sn, Y = x * sn + y * cs;
        const double Z = z + f.lift - 2.2 * (X * f.tiltX + Y * f.tiltY);
        double sx = 0.0, sy = 0.0;
        cam.project (X, Y, Z, sx, sy);
        return std::array<float, 2> { (float) sx, (float) sy };
    };
    const auto ring = [&] (int n, auto point, Rgb colour, float width, JinglePolygon* outline) {
        auto prev = point (0);
        if (outline != nullptr)
            outline->push_back (prev);
        for (int k = 1; k <= n; ++k)
        {
            const auto q = point (k % n);
            lines.push_back ({ prev[0], prev[1], q[0], q[1], colour, width });
            if (outline != nullptr && k < n)
                outline->push_back (q);
            prev = q;
        }
    };
    // The ring: its band in quads (convex), then its two edges.
    {
        const int n = kJingleRingSegments;
        const double ro = d.ringR + d.halfWidth, ri = d.ringR - d.halfWidth;
        for (int k = 0; k < n; ++k)
        {
            const double a0 = 2.0 * kPi * k / n, a1 = 2.0 * kPi * (k + 1) / n;
            polygons.push_back ({ at (ro * std::cos (a0), ro * std::sin (a0), d.z), at (ro * std::cos (a1), ro * std::sin (a1), d.z),
                                  at (ri * std::cos (a1), ri * std::sin (a1), d.z), at (ri * std::cos (a0), ri * std::sin (a0), d.z) });
        }
        for (const double r : { ro, ri })
            ring (n, [&] (int k) { const double a = 2.0 * kPi * k / n; return at (r * std::cos (a), r * std::sin (a), d.z); },
                  jingleColour::ring, 1.0f, nullptr);
    }
    // Each pair: the lower jingle on the ring, the upper one over it, lifted and tipped by its shake, its cup and rivet.
    for (int p = 0; p < kJinglePairs; ++p)
    {
        const double cx = d.ringR * std::cos (d.theta[(std::size_t) p]), cy = d.ringR * std::sin (d.theta[(std::size_t) p]);
        const double s = shakes != nullptr ? std::clamp ((double) shakes[p], 0.0, 1.5) : 0.0;
        const double lift = s > 0.0 ? d.maxLift * s * noise (d, p, 0, seconds) : 0.0;
        const double tip = s > 0.0 ? d.maxTip * s * noise (d, p, 1, seconds) : 0.0;
        const double dir = s > 0.0 ? 2.0 * kPi * noise (d, p, 2, seconds) : 0.0;
        const int n = kJingleSegments;
        const double zl = d.z + d.gap, zu = d.z + 2.0 * d.gap + lift;
        const auto disc = [&] (double r, double z, double tipBy) {
            return [&, r, z, tipBy] (int k) {
                const double a = 2.0 * kPi * k / n;
                return at (cx + r * std::cos (a), cy + r * std::sin (a), z + tipBy * std::cos (a - dir));
            };
        };
        polygons.emplace_back();
        ring (n, disc (d.jingleR, zl, 0.0), jingleColour::lower, 1.0f, &polygons.back());
        polygons.emplace_back();
        ring (n, disc (d.jingleR, zu, tip), jingleColour::upper, 1.2f, &polygons.back());
        ring (n / 2, disc (0.45 * d.jingleR, zu + 0.6 * d.gap, 0.45 * tip), jingleColour::upper, 1.0f, nullptr);
        ring (8, disc (0.13 * d.jingleR, zu + 0.9 * d.gap, 0.0), jingleColour::rivet, 1.5f, nullptr); // 0.07" across
    }
}

} // namespace cymbalis::ui::wire
