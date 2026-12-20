#pragma once

// The jingle ring on the cymbal (docs/UI_SPEC.md section 11, "Jingle ring"; approved by the owner on 2026-12-20 from
// the project session's mockups): a thin steel ring, 5" across, resting around the bell, with five pairs of jingles
// riveted on it, each pair a lower jingle and a cupped upper one with a rivet through both; drawn while the ring is
// on. On 14" HI HATS on the top cymbal; on 20" 13" 9" PRIMAL STACK on its china and its top hat, each around its own
// bell, hidden by the pieces above it as they hide each other (the china's wholly, the hats' but its front). A
// drawing piece of its own, as ChainDrawing is: plain C++ (no JUCE, no OpenGL), built once per ring in the cymbal's
// frame, projected per frame with the cymbal's spin, tilt and lift; each pair's upper jingle lifts and tips a little
// with the sound's shake of that pair (JingleLayer: its clashes' strength, so a soft hit moves it slightly and a
// hard one more).
//
// Units: the cymbal's radius is 1; sizes in inches are divided by the cymbal's radius in inches.

#include "CymbalModel.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis::ui::wire
{

constexpr int kJinglePairs = 5;
constexpr int kJingleRingSegments = 48; // each edge of the ring
constexpr int kJingleSegments = 24;     // each jingle's outline

// Its colours (RGB): the ring's edges, the lower jingles, the upper jingles' outline and cup, the rivets.
namespace jingleColour
{
constexpr Rgb ring { 0x8e / 255.0f, 0x8a / 255.0f, 0x88 / 255.0f };      // #8E8A88
constexpr Rgb lower { 0x5f / 255.0f, 0x5d / 255.0f, 0x5c / 255.0f };     // #5F5D5C (the chain's wire)
constexpr Rgb upper { 0xae / 255.0f, 0xaa / 255.0f, 0xa8 / 255.0f };     // #AEAAA8 (the chain's beads)
constexpr Rgb rivet { 0xd0 / 255.0f, 0xcc / 255.0f, 0xca / 255.0f };     // #D0CCCA (the beads' highlight)
} // namespace jingleColour

struct JingleDrawing
{
    // In the cymbal's frame: the ring's centre line radius and half width, its height (resting on the cymbal at its
    // outer edge), each jingle's radius, the gap between a pair's jingles, each pair's angle.
    double ringR = 0.0, halfWidth = 0.0, z = 0.0, jingleR = 0.0, gap = 0.0;
    std::array<double, kJinglePairs> theta {};
    // The upper jingle's lift and tip at shake 1, and each pair's smooth random motion (rates, phases), seeded.
    double maxLift = 0.0, maxTip = 0.0;
    std::array<double, kJinglePairs> rateHz {}, phase {};
    std::uint64_t seed = 0;
};

// The ring on a cymbal of radius `radiusInches` (its R), around its bell, its first pair at `angle` (radians).
JingleDrawing jingleDrawing (const Geometry& g, double radiusInches, double angle);

// A line on screen (design units) and its colour and width; a convex polygon on screen (what hides the lines
// behind it).
struct JingleLine
{
    float x0, y0, x1, y1;
    Rgb colour;
    float width;
};
using JinglePolygon = std::vector<std::array<float, 2>>;

// The ring on screen with the frame's spin, tilt and lift, each pair's upper jingle moved by its shake (0 at rest)
// at `seconds`: its lines into `lines`, its silhouettes (the ring's band in quads, each jingle) into `polygons`
// (both cleared first; they keep their capacity).
void jingleScreen (const Camera& cam, const Frame& f, const JingleDrawing& d, const float* shakes, double seconds,
                   std::vector<JingleLine>& lines, std::vector<JinglePolygon>& polygons);

} // namespace cymbalis::ui::wire
