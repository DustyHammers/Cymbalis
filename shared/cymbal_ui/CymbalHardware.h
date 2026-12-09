#pragma once

// Cymbal hardware: the felt, washer and wing nut on top of a cymbal's bell, or on the rides a
// plastic sleeve and a threaded rod (20" THIN FLAT RIDE since 2026-12-04, every ride since
// 2026-12-05; CymbalShape::hardware), and while the chain is on the sizzler in its place
// (2026-12-05) (docs/UI_SPEC.md section 11; the approved reference is
// docs/ui/wireframe_reference.py, bell_hardware, rod_and_sleeve and sizzler). Every preset but the
// hi-hat, which keeps its clutch and rod (CymbalModel.h). Drawing-only geometry,
// plain C++ (no JUCE, no OpenGL), apart from the cymbal's mesh: built once per cymbal, in the
// cymbal's frame, it tilts and spins with the cymbal when it is struck. CymbalView draws it; the
// shared wireframe renderer planned for the kit (Cymbalis + Tympanis) can draw it the same way,
// and stands or other hardware could be added beside it.
//
// Units: the cymbal's radius is 1, as everywhere in the wireframe; sizes are given in inches and
// divided by the cymbal's radius in inches, drawn at 75 % of the parts' true size
// (kBellHardwareScale, 2026-11-28). z is the height in the cymbal's frame.

#include "CymbalModel.h"

#include <array>
#include <vector>

namespace cymbalis::ui::wire
{

// The felt, washer and wing nut are drawn at 75 % of their true size: every size and offset
// (2026-11-28; at true size the stack covered much of the bell and made the cymbals look smaller
// than they are). The reference's BELL_HARDWARE_SCALE; the sizzler's too. The sizzle chain hangs
// from the sizzler's clip as drawn (ChainDrawing.cpp).
constexpr double kBellHardwareScale = 0.75;

struct CymbalHardware
{
    // Its lines (HardwareLine: both ends with z the height itself, the colour and width), in
    // drawing order: the felt (its two end circles, a ring at half height, its side lines and its
    // 70 fibres), the washer, the wing nut's boss, then its two wings.
    std::vector<HardwareLine> lines;
    // Its solid parts, each as points whose convex hull on screen is the part's silhouette: the
    // cymbal lines behind it are hidden to 0.08 (its own lines stay drawn, its back lines
    // included). The felt, washer and boss (both end circles, 49 points each) and each wing (its
    // front and back outlines).
    std::vector<std::vector<std::array<double, 3>>> solids;
};

// The felt, washer and wing nut on the bell top of a cymbal of radius `radiusInches` (its R),
// standing at height `bellTop` (the cymbal's height at the centre, in R).
CymbalHardware bellHardware (double radiusInches, double bellTop);

// The rod and sleeve (2026-12-04, 20" THIN FLAT RIDE; the reference's rod_and_sleeve), on the
// same bell top: a plastic sleeve 0.42" across from 0.05" below the surface to 0.35" above it, a
// threaded rod 0.31" across above it to 1.0" above the cymbal, drawn at kBellHardwareScale. Its
// lines: the sleeve (its two end circles, its side lines), the rod, then the thread's strokes;
// its solids: the sleeve (from the surface) and the rod.
CymbalHardware rodAndSleeve (double radiusInches, double bellTop);

// The sizzler (2026-12-05; the reference's sizzler), in place of the rod and sleeve while the
// chain is on (the six presets with a chain), on the same bell top: a round plastic housing 1.44"
// across and 0.55" tall on its felt (0.08" thick, 0.96 x the housing's radius), a ring at 0.86 x its
// radius round its top, a 0.25" hole through it, and the chain's clip on its side at 118 degrees (a
// box 0.22" wide from 0.95 x the housing's radius to 0.30" beyond its side, 0.10" to 0.40" above
// the felt), drawn at kBellHardwareScale. Its lines: the felt (its two end circles, its side
// lines), the housing, the ring, the hole, then the clip (its bottom and top outlines, its four
// upright edges); its solid: the housing from the bell top up.
CymbalHardware sizzler (double radiusInches, double bellTop);

// Where the chain starts on the sizzler: the clip's tip (x, y, z in the cymbal's frame), 0.30"
// beyond the housing's side at 118 degrees, halfway up the clip.
std::array<double, 3> sizzlerChainStart (double radiusInches, double bellTop);

// The sizzler's housing's radius as drawn (0.72" at kBellHardwareScale, in R): the chain reaches
// the surface at 1.9 x it.
double sizzlerRadius (double radiusInches);

// The hardware a shape has on its bell (CymbalShape::hardware): the felt stack or the rod and sleeve.
CymbalHardware hardwareFor (const CymbalShape& shape, double bellTop);

// A point of the hardware (x, y, z in the cymbal's frame) on screen, with the frame's spin, tilt
// and lift: as projectHardware, standing on the frame's lift.
void projectHardwarePoint (const Camera& cam, const Frame& f, double x, double y, double z, double& sx, double& sy) noexcept;

// A solid's silhouette on screen (design units), with the frame's spin, tilt and lift: the convex
// hull of its points, in order around.
void hardwareSilhouette (const Camera& cam, const Frame& f, const std::vector<std::array<double, 3>>& solid,
                         std::vector<std::array<float, 2>>& hull);

} // namespace cymbalis::ui::wire
