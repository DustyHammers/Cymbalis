#pragma once

// The hi-hat's pedal as a wireframe model (no JUCE): a remote (cable) pedal, the model Modalis draws on its KIT page
// (plugin/ui/CymbalWire.cpp, drawHiHatPedal; the owner, 2026-12-15, his photos of a remote pedal), transcribed with
// its sizes and lines, and drawn here from one fixed view: from the pedal's right, 8 degrees up and turned 39 degrees
// toward its heel, without perspective (the owner, 2026-12-25, mockup B). HiHatPedal draws it on the cymbal page.
//
// The model's frame: inches, x across the pedal (+ to its right), f along it (+ toward its front, away from the
// drummer), z up from the floor.

#include <algorithm>
#include <cmath>
#include <utility>
#include <vector>

namespace cymbalis::ui::pedalmodel
{

struct V3
{
    double x = 0, y = 0, z = 0;
};
inline V3 operator+ (V3 a, V3 b) { return { a.x + b.x, a.y + b.y, a.z + b.z }; }
inline V3 operator- (V3 a, V3 b) { return { a.x - b.x, a.y - b.y, a.z - b.z }; }
inline V3 operator* (double s, V3 a) { return { s * a.x, s * a.y, s * a.z }; }
inline double dot (V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross (V3 a, V3 b) { return { a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x }; }
inline V3 normalised (V3 a)
{
    const double n = std::sqrt (dot (a, a));
    return n > 0 ? (1.0 / n) * a : a;
}

// A line of the drawing in view units (x right, y down; one unit an inch at kInch), its grey 0-1 (the model's
// chrome, 220 / 255 at its brightest) and its width.
struct Line
{
    double x0, y0, x1, y1, grey, width;
};

// The view: the camera's right and up vectors (Modalis's Camera::orbit about the pedal at elevation 8 degrees and
// azimuth 51 in the model's frame: from its right, turned 39 degrees toward its heel; orthographic, so only these two
// matter). Mockup B was drawn this way: Modalis's snapshot tool, elevation 8, azimuth 285 from the default kit's pedal.
struct View
{
    V3 r, u;
    static View mockupB()
    {
        constexpr double kPi = 3.14159265358979323846;
        const double e = 8.0 * kPi / 180.0, a = 51.0 * kPi / 180.0;
        const V3 back { std::sin (a) * std::cos (e), -std::cos (a) * std::cos (e), std::sin (e) }; // target to camera
        const V3 f = normalised (-1.0 * back);
        View v;
        v.r = normalised (cross (f, { 0, 0, 1 }));
        v.u = cross (v.r, f);
        return v;
    }
};

// The pedal's lines at an opening (0 closed, 1 open: the toe 8 degrees up closed, 17 open), in view units of one
// inch (x = p . r, y = -(p . u)).
inline std::vector<Line> lines (double opening, const View& view)
{
    constexpr double kPi = 3.14159265358979323846;
    std::vector<Line> out;
    opening = std::clamp (opening, 0.0, 1.0);
    // the model's greys (Modalis's chrome 220, its darker 156)
    const double alu = 220.0 / 255.0, chromeD = 156.0 / 255.0;
    const double dim = chromeD * 0.8, dark = chromeD * 0.45;
    const V3 F { 0, 1, 0 }, Z { 0, 0, 1 };
    const V3 X = cross (F, Z);
    const auto P = [&] (double x, double f, double z) { return x * X + f * F + z * Z; };
    const auto seg = [&] (V3 p, V3 q, double c, double wd = 1.0) {
        out.push_back ({ dot (p, view.r), -dot (p, view.u), dot (q, view.r), -dot (q, view.u), std::min (1.0, c), wd });
    };
    const auto path = [&] (const std::vector<V3>& pts, double c, bool closed = false) {
        for (size_t i = 0; i + 1 < pts.size(); ++i)
            seg (pts[i], pts[i + 1], c);
        if (closed && pts.size() > 2)
            seg (pts.back(), pts.front(), c);
    };
    const auto arc = [&] (V3 c, V3 e1, V3 e2, double rr, double col, double t0, double t1, int n = 24) {
        std::vector<V3> pts;
        for (int i = 0; i <= n; ++i)
        {
            const double t = t0 + (t1 - t0) * i / n;
            pts.push_back (c + (rr * std::cos (t)) * e1 + (rr * std::sin (t)) * e2);
        }
        path (pts, col);
    };
    const auto circle = [&] (V3 c, V3 e1, V3 e2, double rr, double col, int n = 24) { arc (c, e1, e2, rr, col, 0, 2 * kPi, n); };
    const auto cylinder = [&] (V3 c0, V3 ax, V3 e1, V3 e2, double len, double rr, double col, int n = 20) {
        circle (c0, e1, e2, rr, col, n);
        circle (c0 + len * ax, e1, e2, rr, col, n);
        for (int k = 0; k < 4; ++k)
        {
            const double t = 2 * kPi * (k + 0.5) / 4;
            const V3 e = rr * std::cos (t) * e1 + (rr * std::sin (t)) * e2;
            seg (c0 + e, c0 + len * ax + e, col * 0.8);
        }
    };
    const auto slab = [&] (const std::vector<std::pair<double, double>>& pts, double z, double th, double topc, double side) {
        std::vector<V3> t, b;
        for (const auto& [x, f] : pts)
        {
            t.push_back (P (x, f, z));
            b.push_back (P (x, f, z - th));
        }
        path (t, topc, true);
        path (b, side, true);
        for (size_t i = 0; i < t.size(); ++i)
            seg (t[i], b[i], side);
    };
    // The footboard hinged at the base plate's back edge; at the front, low on the plate, the pulley's housing: a
    // crank on its axle, a short straight link up to the board's tongue; the cable wound on the pulley, out forward
    // under a guide wheel in its swivel bracket, turned up into its block and ferrule.
    const double heelF = -16.2, toeF = -2.6, heelZ = 0.85, bwHeel = 1.85, bwToe = 1.75;
    const double ang = (8.0 + 9.0 * opening) * kPi / 180.0;
    const double toeZ = heelZ + (toeF - heelF) * std::tan (ang);
    // the base plate, out to just past the heel hinge, a tab at the front for the guide wheel's bracket
    slab ({ { -2.3, 0.2 }, { 2.3, 0.2 }, { 2.5, -0.1 }, { 2.5, -4.0 }, { 2.1, heelF - 0.1 }, { 1.85, heelF - 0.4 }, { -1.85, heelF - 0.4 },
            { -2.1, heelF - 0.1 }, { -2.5, -4.0 }, { -2.5, -0.1 } },
          0.35, 0.35, alu * 0.75, dim * 0.7);
    slab ({ { -0.15, 0.2 }, { 0.95, 0.2 }, { 0.95, 2.35 }, { -0.15, 2.35 } }, 0.3, 0.25, dim, dark);
    // the heel: the hinge block, rod, end caps
    slab ({ { -bwHeel + 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF + 0.45 }, { bwHeel - 0.1, heelF - 0.3 }, { -bwHeel + 0.1, heelF - 0.3 } }, 0.62,
          0.27, dim, dark);
    seg (P (-bwHeel - 0.05, heelF, heelZ - 0.15), P (bwHeel + 0.05, heelF, heelZ - 0.15), dim);
    for (double sd : { -1.0, 1.0 })
    {
        const double cx0 = sd < 0 ? -bwHeel - 0.38 : bwHeel + 0.05;
        cylinder (P (cx0, heelF, heelZ - 0.15), X, F, Z, 0.33, 0.3, alu, 14);
        circle (P (sd < 0 ? cx0 : cx0 + 0.33, heelF, heelZ - 0.15), F, Z, 0.11, dim, 8);
    }
    // the footboard: wide at the heel, a curved step on its left to a tongue on the right, 0.3" thick
    const auto board = [&] (double x, double f) {
        const double t = (f - heelF) / (toeF - heelF);
        return P (x, f, heelZ + t * (toeZ - heelZ));
    };
    const double notchF = toeF - 2.4;
    const std::vector<std::pair<double, double>> outline {
        { -bwHeel + 0.15, heelF - 0.25 }, { -bwHeel, heelF - 0.1 }, { -1.6, notchF }, { -0.9, notchF + 0.08 }, { -0.1, notchF + 0.3 },
        { 0.55, notchF + 0.6 }, { 0.95, notchF + 1.1 }, { 0.95, toeF - 0.1 }, { 1.05, toeF }, { bwToe - 0.1, toeF }, { bwToe, toeF - 0.1 },
        { bwHeel, heelF - 0.1 }, { bwHeel - 0.15, heelF - 0.25 } };
    std::vector<V3> topv, bot;
    for (const auto& [x, f] : outline)
    {
        topv.push_back (board (x, f));
        bot.push_back (board (x, f) + V3 { 0, 0, -0.3 });
    }
    path (topv, alu, true);
    path (bot, dim * 0.75, true);
    for (size_t i = 0; i < topv.size(); ++i)
        seg (topv[i], bot[i], dim * 0.75);
    const V3 along = normalised (board (0, toeF) - board (0, heelF));
    for (double x : { -0.75, 0.75 })
        circle (board (x, heelF + 0.35), X, along, 0.14, dim, 10);
    seg (board (0.0, heelF + 1.4), board (0.0, notchF - 0.6), dim * 0.45);

    // the pulley's housing: its axle across, 1.4" up, 1.3" behind the plate's front; two cheeks on the plate
    const double aF = -1.3, aZ = 1.4, crankR = 1.0, linkL = 2.6, pulR = 0.95;
    const double cheekX[2] = { -0.75, 0.9 };
    for (double cx : cheekX)
        for (int side = 0; side < 2; ++side)
        {
            const double x = cx + 0.2 * side;
            std::vector<V3> pts { P (x, aF + 0.95, 0.35), P (x, aF + 0.95, aZ) };
            for (int i = 0; i <= 12; ++i)
            {
                const double t = kPi * i / 12;
                pts.push_back (P (x, aF, aZ) + 0.95 * std::cos (t) * F + (0.95 * std::sin (t)) * Z);
            }
            pts.push_back (P (x, aF - 0.95, 0.35));
            path (pts, side == 0 ? dim : dim * 0.8, true);
        }
    cylinder (P (-0.95, aF, aZ), X, F, Z, 2.3, 0.22, alu, 12); // the axle, its ends past the cheeks
    circle (P (-0.95, aF, aZ), F, Z, 0.1, dim, 6);
    // the linkage: the toe pivot under the tongue's end (on a clevis), the crank's pin where a link of linkL from it
    // meets a circle of crankR round the axle (the crank's turn sets the pulley's)
    const double linkX = 1.38, crankX = 1.15;
    const V3 Tp = board (linkX, toeF - 0.25) - 0.45 * Z;
    const double tf = dot (Tp, F), tz = dot (Tp, Z);
    const double dF = tf - aF, dZ = tz - aZ, d = std::max (1e-6, std::hypot (dF, dZ));
    const double aa = (crankR * crankR - linkL * linkL + d * d) / (2 * d), hh = std::sqrt (std::max (0.0, crankR * crankR - aa * aa));
    const double mF = aF + aa * dF / d, mZ = aZ + aa * dZ / d;
    const double cF = mF - hh * dZ / d, cZ = mZ + hh * dF / d; // the pin on the side away from the plate
    const double crankAng = std::atan2 (cZ - aZ, cF - aF);
    const V3 Cp = P (crankX, cF, cZ);
    for (double x : { linkX - 0.16, linkX + 0.16 }) // the clevis under the tongue
        path ({ board (x, toeF - 0.7), board (x, toeF - 0.7) - 0.6 * Z, Tp + (x - linkX) * X - 0.2 * along, board (x, toeF - 0.05) }, alu * 0.9);
    {
        // the link: a straight bar 0.35" wide with its two eyes
        const V3 T = Tp, C = P (linkX, cF, cZ);
        const V3 ln = normalised (cross (X, C - T));
        for (double o : { -0.17, 0.17 })
            seg (T + o * ln, C + o * ln, alu);
        circle (T, F, Z, 0.2, alu, 12);
        circle (C, F, Z, 0.2, alu, 12);
        circle (T + 0.08 * X, F, Z, 0.09, dim, 6);
        circle (C + 0.08 * X, F, Z, 0.09, dim, 6);
    }
    {
        // the crank: a bar from its boss on the axle to the pin
        const V3 A = P (crankX, aF, aZ);
        const V3 cd = normalised (Cp - A), cn = cross (X, cd);
        for (double x : { crankX - 0.09, crankX + 0.09 })
        {
            seg (A + (x - crankX) * X + 0.4 * cn, Cp + (x - crankX) * X + 0.22 * cn, alu);
            seg (A + (x - crankX) * X - 0.4 * cn, Cp + (x - crankX) * X - 0.22 * cn, alu);
            arc (A + (x - crankX) * X, cd, cn, 0.4, alu, kPi / 2, 3 * kPi / 2, 10);
            arc (Cp + (x - crankX) * X, cd, cn, 0.22, alu, -kPi / 2, kPi / 2, 8);
        }
    }
    // the pulley between the cheeks: a drum with a flange each side and a cut sector (where the cable's end is held),
    // turning with the crank
    const double cutA0 = crankAng + 0.6, cutA1 = crankAng + 1.7;
    for (double x : { -0.35, 0.55 })
    {
        arc (P (x, aF, aZ), F, Z, pulR, alu, cutA1, cutA0 + 2 * kPi, 40);
        for (double t : { cutA0, cutA1 })
            seg (P (x, aF, aZ) + pulR * std::cos (t) * F + (pulR * std::sin (t)) * Z,
                 P (x, aF, aZ) + 0.45 * std::cos (t) * F + (0.45 * std::sin (t)) * Z, dim);
        arc (P (x, aF, aZ), F, Z, 0.45, dim, cutA0, cutA1, 8);
    }
    circle (P (0.1, aF, aZ), F, Z, 0.8, dim * 0.8, 32); // the groove
    // the cable (steel, thin): wound round the pulley's underside from its anchor to the bottom, then forward to the
    // guide wheel's underside, round its front, and up into the block
    const double steel = chromeD * 0.95;
    const double cx = 0.1, gF = 1.3, gR = 0.65, gZ = aZ - 0.8 + gR; // the guide wheel in line with the groove's bottom
    {
        std::vector<V3> c;
        const double a0 = cutA1 - 2 * kPi < -kPi / 2 - 0.2 ? cutA1 - 2 * kPi : -kPi / 2 - 1.2;
        for (int i = 0; i <= 16; ++i)
        {
            const double t = a0 + (-kPi / 2 - a0) * i / 16;
            c.push_back (P (cx, aF, aZ) + 0.8 * std::cos (t) * F + (0.8 * std::sin (t)) * Z);
        }
        for (int i = 0; i <= 12; ++i)
        {
            const double t = -kPi / 2 + (kPi / 2) * i / 12;
            c.push_back (P (cx, gF, gZ) + gR * std::cos (t) * F + (gR * std::sin (t)) * Z);
        }
        c.push_back (P (cx, gF + gR, gZ + 1.4));
        path (c, steel);
    }
    // the guide wheel (its groove and hub) and its bracket: two cheeks on a swivel block on the front tab
    for (double x : { cx - 0.15, cx + 0.15 })
        circle (P (x, gF, gZ), F, Z, gR + 0.08, alu, 28);
    circle (P (cx, gF, gZ), F, Z, 0.18, dim, 10);
    for (double x : { cx - 0.32, cx + 0.32 })
        path ({ P (x, gF - 0.9, 0.55), P (x, gF - 0.9, gZ + 0.25), P (x, gF - 0.2, gZ + 0.25), P (x, gF + 0.1, gZ - 0.1), P (x, gF + 0.1, 0.55) }, dim, true);
    cylinder (P (cx, gF - 0.4, 0.3), Z, F, X, 0.25, 0.45, dim, 16); // the swivel
    // the cable's block: up from the wheel's front, the cable through it, the threaded ferrule on top
    const double bF0 = gF + 0.2, bF1 = gF + 1.05, bZ0 = gZ - 0.1, bZ1 = gZ + 1.35;
    {
        const std::vector<std::pair<double, double>> blk { { cx - 0.35, bF0 }, { cx + 0.35, bF0 }, { cx + 0.35, bF1 }, { cx - 0.35, bF1 } };
        std::vector<V3> t, b;
        for (const auto& [x, f] : blk)
        {
            t.push_back (P (x, f, bZ1));
            b.push_back (P (x, f, bZ0));
        }
        path (t, alu, true);
        path (b, dim, true);
        for (size_t i = 0; i < t.size(); ++i)
            seg (t[i], b[i], dim);
    }
    const V3 exit0 = P (cx, gF + gR, bZ1);
    for (int k = 0; k < 6; ++k) // the ferrule's hex nut
    {
        const double t0 = 2 * kPi * k / 6, t1 = 2 * kPi * (k + 1) / 6;
        const V3 e0 = 0.24 * std::cos (t0) * F + (0.24 * std::sin (t0)) * X, e1 = 0.24 * std::cos (t1) * F + (0.24 * std::sin (t1)) * X;
        seg (exit0 + e0, exit0 + e1, dim);
        seg (exit0 + 0.3 * Z + e0, exit0 + 0.3 * Z + e1, dim);
        seg (exit0 + e0, exit0 + 0.3 * Z + e0, dim * 0.8);
    }
    cylinder (exit0 + 0.3 * Z, Z, F, X, 0.45, 0.16, alu, 12); // the ferrule's thread
    return out;
}

// The drawing's bounds in view units, over every opening (closed and fully open: the toe rises between them).
struct Bounds
{
    double x0, y0, x1, y1;
};
inline Bounds bounds (const View& view)
{
    Bounds b { 1e9, 1e9, -1e9, -1e9 };
    for (double o : { 0.0, 0.25, 0.5, 0.75, 1.0 })
        for (const auto& l : lines (o, view))
        {
            b.x0 = std::min ({ b.x0, l.x0, l.x1 });
            b.x1 = std::max ({ b.x1, l.x0, l.x1 });
            b.y0 = std::min ({ b.y0, l.y0, l.y1 });
            b.y1 = std::max ({ b.y1, l.y0, l.y1 });
        }
    return b;
}

} // namespace cymbalis::ui::pedalmodel
