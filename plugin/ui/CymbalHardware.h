#pragma once

// Cymbal hardware: the felt, washer and wing nut on top of a cymbal's bell, or on 20" THIN FLAT
// RIDE a plastic sleeve and a threaded rod (since 2026-12-04; CymbalShape::hardware) (docs/UI_SPEC.md
// section 11; the approved reference is docs/ui/wireframe_reference.py, bell_hardware and
// rod_and_sleeve). Every preset but the hi-hat, which keeps its clutch and rod (CymbalModel.h). Drawing-only geometry,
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
// than they are). The reference's BELL_HARDWARE_SCALE. The sizzle chain hangs from the washer as
// drawn (ChainDrawing.cpp).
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
