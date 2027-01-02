#pragma once

// The shape of each preset's wireframe cymbal (docs/UI_SPEC.md section 11), copied from the
// CYMBALS table of the approved reference, docs/ui/wireframe_reference.py: shapes, lathe zones
// and hammering approved by Kris on 2026-10-27; NOVA RIDE, HAMMERED THIN RIDE and SMOKE FLAT
// RIDE changed on 2026-10-28 (gold lathing measured from the photos, Nova's new bell and bow,
// Hammered's dents, Smoke's lighter gold), SWISH the same day (round 3: gold lathing, a
// copper bell and band, shallow dents in three zones), 22" RAVEN MEDIUM-THIN RIDE (round 4: measured lathing,
// power-hammer dents along a spiral) and the new KONSTAN CRASH 18" (fully lathed, shallow
// hand-hammered dents; DARK CRASH 18" from 2026-11-29; removed with its preset on 2026-12-05, the
// reference keeps it as history). 20" THIN FLAT RIDE's own drawing (kStineShape,
// with a rod and sleeve on the bell) in the place of SMOKE FLAT RIDE's, 2026-12-04. Data only: the mesh,
// the surface lines and the motion are built from it in CymbalModel.

#include <array>

namespace cymbalis::ui
{

// The surface texture on the bow.
enum class Hammer
{
    none,   // lathed only
    scale,  // rows of fish-scale arcs
    spiral, // scale-shaped marks along an Archimedean spiral
    dimple, // large irregular dents
    radial  // short radial strokes
};

// What stands on the bell (2026-12-04; the reference's `hardware`): the felt, washer and wing nut
// (bell_hardware, every preset's but the hi-hat's), or a plastic sleeve with a threaded rod
// (rod_and_sleeve: every ride since 2026-12-05, 20" THIN FLAT RIDE since 2026-12-04). CymbalHardware
// builds either (wire::hardwareFor). The hi-hat's top cymbal has its clutch and rod (since 2026-12-12
// marked here, Hardware::clutch, as it was by its `lower` cymbal until then): it rises with the
// pedal's opening.
enum class Hardware
{
    feltStack, // the felt, washer and wing nut
    rodSleeve, // the sleeve and the threaded rod
    clutch     // the hi-hat's clutch and rod (CymbalModel's hiHatHardware), on its top cymbal
};

struct ProfilePoint
{
    double r, z; // radius and height, inches
};

struct Zone
{
    double from, to; // fractions of R
};

// A gold zone: gold metal with lathe lines every goldStep; strength dims it (the reference's
// optional third value, gold_k).
struct GoldZone
{
    double from, to, strength;
    double step = 0.0; // its lathe lines' spacing where > 0, else the shape's goldStep (2026-12-24, 20" MEDIUM NOVA RIDE)
};

// A copper zone: its bounds and its own copper level (copper zone (a, b, k), 2026-12-05); k 0 takes
// the shape's copperK.
struct CopperZone
{
    double from, to, k = 0.0;
};

// A zone of dents packed at random without overlap (the reference's dent_zones, SWISH): from,
// to (fractions of R), how many to place, the range of a (along) and of b/a, and a depth scale.
struct DentZone
{
    double from, to;
    int count;
    double aMin, aMax, ratioMin, ratioMax, depthScale;
    double dark = 0.0; // how dark its dents are drawn, 0 .. 1: crust left in them, not lathed away (18" THIN DARK CRASH)
};

// Power-hammer dents along a spiral (the reference's dent_spiral, 22" RAVEN MEDIUM-THIN RIDE). From r = zone.from,
// angle 0, while r < zone.to: the size factor k runs linearly from k0 to k1 across the zone; the
// step along the spiral is spacing x k / max(r, 0.05); each step places a dent (unless U < skip) at
// angle + U(-1, 1) x jitterAlong x step and radius + U(-1, 1) x jitterAcross x pitch x k, its
// a = this->a x k x g and b = this->b x k x g (g = U(sizeMin, sizeMax)), its a axis along the
// radius (rotation its angle + U(-1, 1) x rot), its depth 0.0042 (a / 0.03)^0.7 x
// U(1 - depthVar, 1 + depthVar); then the angle grows by step x U(1 - stepVar, 1 + stepVar) and r
// by pitch x k x step / 2 pi.
struct DentSpiral
{
    double from, to;   // zone, fractions of R
    double k0, k1;     // size factor at its inner and outer radius
    double a, b;       // half axes at k = 1: along the radius, across
    double spacing, pitch;
    double jitterAlong, jitterAcross;
    double sizeMin, sizeMax;
    double rot, skip, stepVar, depthVar;
};

// The hammering pressed into the mesh as dents (the reference's Cymbal2, its approved defaults;
// SWISH and 22" RAVEN MEDIUM-THIN RIDE set their own depth, contrast, ring step and dents).
struct Dents
{
    int radial = 197;        // radial samples from 0.02 to 1.0, 0.005 R apart
    int around = 480;        // samples around
    int ringStep = 4;        // rings on every ringStep-th radial sample, the bell ring and the rim
    int spokeEvery = 12;     // a spoke on every 12th sample around: 40 spokes
    double depth = 2.4;      // dent_depth
    double size = 2.0;       // dent_size: the large dents' size factor ('dimple')
    int smallDents = 110;    // small dents in the gaps ('dimple')
    double contrast = 5.0;   // dent_contrast: f = clip(1 + contrast * dshade, 0.25, 1.9)
    double simplify = 0.25;  // Douglas-Peucker tolerance, design units
    std::array<DentZone, 5> zones {}; // dent_zones (five since 2026-12-30, 21" MEDIUM TURK RIDE): when there are any, they replace the hammering
    int numZones = 0;
    bool hasSpiral = false;  // dent_spiral: it replaces the hammering and the zones
    DentSpiral spiral {};
    bool linesFollowDents = false; // the lathe and edge lines follow the dents (lines_follow_dents)
    bool zonesWithSpiral = false; // the zones are placed as well as the spiral (18" THIN DARK CRASH)
};

// Each photo's mean brightness by radius, measured 2026-10-28 from resources/ui/<photo>.png:
// 200 values, 0.005 R steps from the centre (the reference's NOVA_PHOTO_LUM and so on). They
// shade the gold lathing.
inline constexpr std::array<double, 200> kNovaPhotoLum { {
    4.7, 5.1, 6.1, 6.9, 7.7, 60.5, 121.6, 110.4, 112.0, 109.3, 110.9, 111.9, 108.7, 107.5,
    117.0, 92.3, 98.7, 97.3, 95.5, 95.1, 93.8, 94.1, 93.4, 92.3, 93.8, 92.6, 93.7, 91.8,
    92.4, 89.3, 91.6, 92.1, 93.9, 92.9, 96.1, 99.1, 101.5, 104.0, 106.7, 110.1, 112.7, 116.4,
    123.9, 118.9, 102.3, 97.4, 96.7, 97.1, 98.7, 98.6, 98.0, 101.7, 100.2, 101.5, 103.2, 102.8,
    103.0, 105.6, 105.7, 105.2, 108.0, 108.3, 108.5, 109.8, 110.7, 110.4, 110.0, 111.2, 114.5, 115.2,
    128.3, 108.1, 77.0, 79.6, 80.5, 109.5, 120.5, 115.0, 119.5, 94.6, 64.8, 62.6, 60.5, 58.4,
    57.0, 56.1, 55.0, 54.9, 54.8, 55.0, 55.0, 55.6, 55.7, 55.7, 55.6, 55.3, 54.8, 55.4,
    54.7, 54.9, 55.7, 56.0, 56.2, 56.3, 56.6, 57.0, 57.5, 57.9, 58.8, 59.4, 59.7, 60.4,
    60.5, 61.5, 62.2, 63.0, 63.4, 64.3, 65.3, 65.3, 65.5, 66.6, 67.9, 68.6, 69.7, 70.2,
    71.0, 72.5, 73.0, 72.8, 73.8, 74.2, 75.9, 76.2, 78.5, 80.6, 80.6, 81.8, 82.7, 83.9,
    83.2, 83.0, 82.4, 81.8, 81.5, 80.8, 81.0, 82.3, 83.2, 82.3, 82.3, 82.7, 83.6, 82.7,
    83.7, 82.9, 84.1, 83.1, 83.9, 83.6, 83.9, 83.0, 82.4, 81.7, 81.1, 81.1, 80.5, 80.2,
    78.8, 78.5, 77.6, 76.7, 76.6, 76.0, 75.6, 73.9, 73.1, 71.4, 73.0, 72.6, 72.1, 71.3,
    72.6, 71.3, 71.3, 69.7, 69.4, 68.6, 68.6, 67.9, 67.7, 67.6, 73.4, 93.1, 93.8, 92.2,
    91.5, 89.9, 87.3, 90.4,
} };

inline constexpr std::array<double, 200> kHammeredPhotoLum { {
    0.0, 0.0, 0.0, 0.0, 0.0, 83.2, 81.7, 77.1, 79.7, 76.9, 76.9, 76.2, 79.3, 76.0,
    81.8, 77.0, 66.3, 72.0, 71.3, 68.9, 70.3, 66.7, 67.7, 72.4, 70.2, 63.4, 65.0, 62.7,
    64.5, 64.6, 65.1, 64.5, 65.8, 66.5, 69.8, 68.5, 73.5, 76.0, 76.8, 78.6, 79.7, 84.0,
    80.3, 78.7, 77.7, 77.9, 78.5, 80.1, 80.4, 78.2, 78.6, 78.9, 77.2, 77.6, 76.1, 72.7,
    73.6, 72.7, 73.7, 73.1, 71.9, 71.3, 76.6, 77.1, 76.5, 77.4, 75.8, 73.3, 71.6, 71.8,
    72.4, 73.3, 75.2, 72.7, 73.7, 72.1, 71.6, 70.4, 71.9, 73.4, 71.5, 67.3, 62.9, 59.8,
    56.2, 52.6, 54.8, 55.2, 54.5, 55.9, 55.1, 55.8, 54.9, 52.9, 53.6, 52.6, 53.1, 52.7,
    51.1, 52.2, 50.7, 50.7, 51.9, 51.2, 53.6, 54.7, 54.7, 54.6, 54.2, 54.4, 55.3, 54.3,
    55.1, 55.2, 55.3, 54.9, 54.5, 55.9, 56.3, 55.9, 55.2, 55.6, 55.3, 55.8, 56.0, 57.4,
    57.0, 56.6, 57.5, 57.5, 57.4, 57.6, 57.6, 56.7, 56.6, 57.4, 59.3, 58.7, 58.9, 60.0,
    59.3, 59.5, 59.5, 60.1, 58.8, 57.8, 57.0, 57.2, 56.7, 56.7, 56.8, 57.8, 57.9, 58.2,
    59.2, 59.0, 59.2, 61.7, 62.6, 63.2, 63.7, 63.6, 64.6, 63.3, 63.8, 64.6, 62.9, 62.1,
    61.9, 60.4, 60.5, 60.3, 58.6, 57.9, 57.5, 56.7, 57.8, 57.9, 57.9, 58.3, 60.8, 64.2,
    65.2, 66.5, 67.4, 70.8, 70.5, 70.0, 69.7, 69.8, 69.8, 69.4, 68.9, 67.6, 66.8, 66.4,
    66.5, 66.7, 63.8, 68.0,
} };

// SWISH's from Kris's new photo of 2026-10-28 (left and right radii; the reference's
// SWISH_PHOTO_LUM), not from resources/ui/Swish.png.
inline constexpr std::array<double, 200> kSwishPhotoLum { {
    83.9, 85.2, 85.7, 89.1, 85.2, 71.3, 66.8, 73.0, 69.6, 68.4, 61.0, 62.6, 67.2, 65.9,
    61.9, 61.0, 66.8, 75.4, 75.4, 73.7, 68.6, 66.7, 70.7, 72.5, 72.5, 74.3, 75.8, 76.5,
    77.5, 84.6, 89.1, 90.4, 91.1, 90.1, 96.8, 93.6, 94.9, 102.8, 119.7, 118.6, 118.2, 121.1,
    118.2, 121.4, 121.3, 119.3, 117.1, 116.3, 116.2, 116.6, 118.5, 115.6, 119.1, 117.6, 118.2, 117.8,
    116.6, 118.9, 116.9, 117.6, 117.8, 117.2, 115.4, 116.9, 115.0, 114.9, 114.2, 114.6, 116.4, 114.9,
    117.6, 117.5, 117.7, 115.8, 116.5, 116.0, 117.7, 119.6, 121.0, 120.0, 120.4, 120.2, 119.1, 120.3,
    119.9, 119.6, 120.1, 120.8, 121.5, 120.2, 120.9, 118.6, 117.9, 119.4, 121.4, 120.0, 118.0, 116.2,
    115.6, 116.2, 114.6, 117.9, 114.8, 99.2, 73.9, 68.5, 68.7, 67.3, 70.2, 72.0, 67.8, 64.8,
    66.0, 66.9, 69.4, 67.0, 69.5, 72.5, 73.1, 74.4, 71.5, 72.6, 72.7, 72.7, 69.6, 71.8,
    70.8, 69.4, 69.0, 69.2, 69.3, 75.9, 67.8, 70.3, 68.8, 64.2, 69.4, 67.0, 64.6, 64.1,
    69.6, 74.5, 73.6, 68.1, 67.3, 69.5, 71.5, 72.9, 82.6, 97.5, 108.9, 109.0, 107.2, 107.8,
    108.1, 105.8, 105.1, 107.1, 106.5, 106.8, 107.5, 111.5, 118.2, 115.4, 117.9, 122.4, 127.1, 133.6,
    132.4, 130.0, 126.4, 122.1, 119.5, 120.6, 120.5, 119.7, 117.7, 121.3, 125.2, 134.1, 128.0, 133.8,
    127.2, 128.9, 131.4, 130.7, 129.9, 124.9, 122.7, 118.4, 122.8, 122.9, 126.4, 120.6, 118.5, 115.8,
    114.3, 115.3, 127.6, 56.2,
} };

// 22" RAVEN MEDIUM-THIN RIDE's from Raven.png (rim 353.75 px = 10"), remapped to the wireframe: the photo's bell (edge
// 2.85") scaled onto the wireframe's smaller bell (edge 2.2"), the bow and edge kept (the
// reference's RAVEN_PHOTO_LUM, used as it is).
inline constexpr std::array<double, 200> kRavenPhotoLum { {
    33.6, 32.7, 35.9, 45.0, 51.5, 50.5, 44.5, 48.2, 81.6, 93.9, 101.9, 114.0, 114.1, 107.3,
    95.2, 94.3, 88.0, 90.9, 85.7, 83.3, 86.1, 86.2, 74.9, 95.0, 76.9, 85.6, 78.8, 84.6,
    83.0, 79.6, 88.8, 69.8, 75.7, 77.9, 108.7, 111.8, 110.7, 110.0, 108.2, 109.3, 111.5, 110.5,
    112.6, 114.3, 87.5, 79.0, 70.4, 64.8, 59.8, 54.8, 49.7, 44.7, 42.6, 43.4, 44.3, 45.1,
    45.9, 46.7, 47.5, 48.2, 50.5, 54.1, 55.7, 55.4, 55.2, 55.9, 55.8, 56.6, 57.0, 56.7,
    56.1, 56.0, 55.7, 56.3, 56.3, 56.0, 55.6, 54.7, 54.9, 56.7, 58.1, 58.3, 57.6, 56.8,
    56.9, 57.0, 56.9, 57.4, 57.3, 57.6, 56.9, 56.2, 56.9, 57.0, 58.2, 59.4, 59.7, 60.8,
    60.3, 60.4, 60.7, 61.3, 62.1, 62.1, 62.2, 63.1, 62.9, 63.7, 64.0, 64.7, 65.4, 65.6,
    64.9, 64.7, 64.5, 64.6, 63.8, 64.8, 64.5, 65.0, 66.1, 66.9, 66.5, 67.5, 68.5, 69.6,
    70.5, 70.8, 71.3, 72.0, 71.6, 70.8, 70.8, 71.8, 72.0, 73.1, 74.5, 74.8, 74.6, 75.1,
    74.9, 75.5, 76.8, 77.3, 77.2, 78.0, 77.5, 76.4, 74.9, 74.1, 73.7, 73.7, 74.0, 75.3,
    76.7, 77.7, 78.4, 79.1, 79.3, 79.9, 79.7, 78.8, 77.8, 77.9, 77.4, 76.8, 76.8, 76.6,
    76.2, 75.8, 75.9, 75.7, 75.9, 75.9, 74.5, 73.0, 72.4, 73.2, 73.5, 72.5, 71.8, 71.4,
    71.8, 72.3, 72.3, 72.9, 74.1, 74.8, 74.6, 81.3, 122.3, 107.5, 94.0, 85.2, 71.9, 99.3,
    130.5, 141.3, 140.9, 140.4,
} };

// A row's hit display on a stack of pieces (2026-12-12, 20" 13" 9" PRIMAL STACK; the reference's
// STACK_ROWS, STACK_POS and STACK_MOT): the piece it strikes (0 the shape itself, k its lower[k - 1]),
// as an edge or a bow hit (the zone's flex: the reference's art), where (a fraction of that piece's R),
// and the wobble each of its hits gives the whole stack: tilt amplitude, settling time tau (s), sway
// frequency (Hz) and spin (degrees), each times the velocity.
// A raw, buried finish (2026-12-22, 20" HEAVY EARTH RIDE, approved by the owner from the project session's mockups,
// option C3): unlathed and unhammered, the bronze mesh with patches of patina where a fixed value noise over the plate
// (two octaves) passes patchFrom, in the shape's copper colour (copperColour) at patchBase + patchGain x (noise -
// patchFrom); light and dark mottling over the whole plate outside the bell (each vertex's light factor 1 + mottle x
// (2 x noise - 1), a second noise, clipped 0.25 .. 1.9); and the bell worn bright, gold at bellShine x (0.55 .. 1.0),
// fading into the bow over bellFade (fractions of R). On the plain (undented) mesh only.
struct RawFinish
{
    bool on = false;
    double patchFrom = 0.52, patchBase = 0.55, patchGain = 1.1;
    double mottle = 0.0;
    double bellShine = 0.0, bellFade = 0.04;
    // 2026-12-22, revision 2 (approved from the project session's mockup V3): the mottling's darkest light factor;
    // where tan > 0, the bow between the patches light brown (tint metal at tan x (0.85 + 0.3 n), n the patches'
    // noise), except where a second noise is above roseFrom, where the plain rose bronze stays.
    double mottleFloor = 0.25;
    double tan = 0.0;
    double roseFrom = 2.0;
};

struct StackRow
{
    int piece = 0;
    bool edge = false;
    double radius = 0.0;
    double amplitude = 0.0, tau = 1.0, frequency = 0.0, spin = 0.0;
};

struct CymbalShape
{
    const char* key;   // the reference's key
    double R;          // radius, inches
    double bell;       // bell radius, fraction of R (also the hit display's bell zone)
    std::array<ProfilePoint, 15> profile; // from the centre to the rim; heights between them PCHIP
    int numProfile;
    std::array<Zone, 2> lathe;     // drawn in the lathed colour
    int numLathe;
    std::array<Zone, 3> fineLathe; // fine lathe rings every 0.012 R
    int numFineLathe;
    Hammer hammer;
    Zone hammerZone;
    bool hasBellGrooves = false;   // deep lathe grooves on the bell (RAVEN)
    Zone bellGrooves {};

    // 2026-10-28
    std::array<GoldZone, 4> gold {}; // gold zones, with lathe lines every goldStep
    int numGold = 0;
    Zone tint {};                    // gold metal without lathe lines
    bool hasTint = false;
    std::array<double, 2> goldLines {}; // extra edge lines
    int numGoldLines = 0;
    bool zoneEdges = true;           // edge lines at the gold zones' bounds
    double goldStep = 0.012;         // lathe line spacing in the gold zones
    std::array<CopperZone, 4> copper {}; // copper patina (four since 2026-12-30, 21" MEDIUM TURK RIDE) (replaces the bronze or gold colour; dented mesh)
    int numCopper = 0;
    const std::array<double, 200>* photoLum = nullptr; // the photo's brightness by radius
    int lumSmooth = 9;               // its moving-average window
    double lumGamma = 1.0;           // the normalised brightness raised to this power, before the clip (lum_gamma)
    bool bellLine = true;            // the bell ring 2 units wide (else 1, like the other rings)
    bool dented = false;             // the hammering pressed into the mesh (Dents)
    Dents dents {};

    // 2026-11-20 (14" HI HATS)
    // The camera's centre and scale, design units per radius (the reference's cx, cy, scale):
    // 787, 400, 345 for the cymbals, 787, 430, 201.25 (345 x 7 / 12, the reference's HIHAT_SCALE;
    // 270 until 2026-12-05) for the hi-hat (hihat_draw).
    double cx = 787.0, cy = 400.0, scale = 345.0;
    // Bell down (the hi-hat's bottom cymbal, the reference's _hh_make with invert): its heights
    // and dents mirrored, below z 0.
    bool inverted = false;
    // 2026-11-21 (EXTRA PAPER THIN 24"): the copper colour scaled by copperK (copper_k; 1: as
    // SWISH's); the bright zone-edge rings drawn exactly edgeLines (edge_lines) when hasEdgeLines,
    // in place of every gold zone's edges and the goldLines.
    double copperK = 1.0;
    bool hasEdgeLines = false;
    std::array<double, 3> edgeLines {}; // three since 2026-12-12 (PRIMAL STACK's china)
    int numEdgeLines = 0;
    // 2026-11-22 (16" THIN CRASH): drawn at drawScale x the common on-screen radius (draw_scale), the
    // camera distance in radii divided by it, so the cymbal is drawn smaller in the same place, seen
    // from the same camera (Camera; the reference's Cymbal2.__init__). Since 2026-12-05 every
    // cymbal at its true size against the others: R / 12 (kTrueSize), 24" at the common radius.
    // The hi-hat keeps 1 (its own scale, above).
    double drawScale = 1.0;
    // The pieces under this one on its stand (the hi-hat's hihat_draw, 2026-11-20; a stack of them,
    // PRIMAL STACK's stack_draw, 2026-12-12), the nearest first: each drawn before the ones above it
    // and hidden where those are in front of it. The hi-hat: its bottom cymbal, under its top cymbal
    // (this shape, which rises with the pedal and carries the clutch and rod). PRIMAL STACK: the top
    // hat, the bottom hat and the china, under its bell (this shape). None for a single cymbal.
    std::array<const CymbalShape*, 4> lower {};
    int numLower = 0;
    // 2026-12-12 (PRIMAL STACK): the piece's height on the stand, fractions of its R (the reference's
    // _hh_make z_off): the whole piece raised by it (wire::Frame::lift). 0 on every other shape (the
    // hi-hat's top cymbal is raised by the pedal's opening instead).
    double z = 0.0;
    // 2026-11-27 (NOVA RIDE): the rose bronze's two ends (colour::roseDark and roseLight) scaled by
    // roseK (rose_k) wherever they are used: the mesh and hammering, the rose share of the gold, tint
    // and lathe colours, the dent highlight (wire::bronze, and the shaders' uRoseK). 1: every other
    // preset.
    double roseK = 1.0;
    // 2026-12-04 (20" THIN FLAT RIDE): what stands on the bell. The felt stack: every other preset
    // (the hi-hat's top cymbal its clutch and rod, Hardware::clutch).
    Hardware hardware = Hardware::feltStack;
    // 2026-12-12 (PRIMAL STACK): the copper zones' own colour (copper_colour, RGB 0 .. 255) in place of
    // COPPER (wire::colour::copper, SWISH's), where hasCopperColour. Every other shape keeps COPPER.
    bool hasCopperColour = false;
    std::array<int, 3> copperColour {};
    // 2026-12-12 (PRIMAL STACK): each row's hit display on the stack (StackRow), where hasStackRows;
    // indexed by the row (slot). Every other shape strikes its one cymbal at the row's position
    // (wire::makeHit).
    bool hasStackRows = false;
    std::array<StackRow, 6> stackRows {};
    // 2026-12-22 (20" HEAVY EARTH RIDE): a raw finish, where raw.on (RawFinish below).
    RawFinish raw {};
    // 2026-12-22 (20" HEAVY EARTH RIDE, revision 2): where bowRings > 0, the bow's rings evenly spaced, bowRings of them
    // from the bell to the rim (else the standard layout, Geometry::buildMesh); where edgeWall > 0, the edge's thickness
    // drawn, a second rim edgeWall (fraction of R) below the rim, joined to it by short lines; the cross-section under
    // the Blend Position controls drawn sectionThickness times as thick (KnobRow).
    int bowRings = 0;
    double edgeWall = 0.0;
    double sectionThickness = 1.0;
    // 2026-12-24 (20" MEDIUM NOVA RIDE): where goldLum > 0, every gold zone drawn at this brightness, in place of the
    // photo table's (Geometry::lum); where numSectionProfile > 0, the cross-section under the Blend Position controls
    // drawn from sectionProfile in place of profile (KnobRow), the wireframe keeping profile.
    double goldLum = 0.0;
    std::array<ProfilePoint, 18> sectionProfile {};
    int numSectionProfile = 0;
    // 2027-01-01 (the hats' cross-sections, all on 14" MEDIUM-THIN HI HATS' top): where sectionBell > 0, the bell's edge
    // (fraction of R) the cross-section's Blend Position controls are placed by (KnobRow, wire::radiusFraction), in place
    // of bell, which the wireframe and the hits keep. 0: bell.
    double sectionBell = 0.0;
    // 2026-12-30 (21" MEDIUM TURK RIDE, approved by the owner from the project session's mockups): where patinaMottle > 0, on
    // the dented mesh, the copper zones' light mottled at random, large blotches and smaller ones: each vertex's light
    // factor times clip (1 + patinaMottle x (2 n - 1), patinaFloor, 1.9), n a fixed value noise over the plate (three
    // octaves; the same on every build). 0: every other shape.
    double patinaMottle = 0.0, patinaFloor = 0.08;
};

// Every cymbal at its true size against the others (2026-12-05, approved from the project
// session's mockup UI_mockup_sizes_rods.png): drawn at R / 12 of the common on-screen radius, so
// 24" EXTRA PAPER-THIN RIDE keeps it and the others are smaller (22" 0.917, 20" 0.833, 18" 0.75,
// 16" 0.667). The reference's draw_scale = R / 12.
constexpr double kTrueSize (double radiusInches) { return radiusInches / 12.0; }

// NOVA RIDE (2026-10-28): a bell like Raven's (its edge at 2.2"), a longer, shallower bow down to
// the flat ring; gold lathing measured from Nova.png: one lathed area from the hole to 3.55",
// a narrow ring 3.73-3.97", a band at the rim from 9.58". Scale hammering drawn on the bow.
// Since 2026-12-24 (approved by the owner from the project session's mockups, after his photos of the bell and of
// the cymbal side on): the flat's gold to 3.53", the band 3.53-3.80" unlathed (the bow's metal, hammered like it),
// one solid light band 3.80-3.97", fewer lathe lines (every 0.036 R), all of them one light gold; the cross-section
// less steep at the bow (its own profile; the wireframe's profile unchanged).
inline constexpr CymbalShape kNovaShape = [] {
    CymbalShape s {};
    s.key = "nova";
    s.R = 10.0;
    s.bell = 0.22;
    s.profile = { { { 0.0, 0.90 }, { 0.5, 0.88 }, { 1.3, 0.74 }, { 1.8, 0.53 }, { 2.05, 0.41 }, { 2.25, 0.35 },
                    { 2.45, 0.33 }, { 4.1, 0.33 }, { 5.0, 0.40 }, { 6.0, 0.55 }, { 7.0, 0.71 }, { 7.85, 0.80 },
                    { 8.45, 0.75 }, { 9.2, 0.45 }, { 10.0, 0.0 } } };
    s.numProfile = 15;
    s.hammer = Hammer::scale;
    s.hammerZone = { 0.355, 0.925 }; // 0.43-0.925 until 2026-12-24: the bow's hammering now in to the flat's edge
    // 2026-12-24: the flat's gold to 0.353, the unlathed band 0.353-0.380 (the bow's metal and hammering), one solid
    // light band 0.380-0.397 (lathe lines every 0.003); until then 0.025-0.355 and 0.373-0.397, lines every 0.006
    s.gold = { { { 0.025, 0.353, 1.0 }, { 0.380, 0.397, 1.0, 0.003 }, { 0.958, 1.0, 1.0 } } };
    s.numGold = 3;
    s.goldStep = 0.036; // 0.006 until 2026-12-24
    s.goldLum = 1.12;   // one light gold throughout since 2026-12-24 (kNovaPhotoLum's brightness by radius until then)
    // the cross-section's own profile since 2026-12-24 (the owner's side-profile outline of the cymbal, its bow; the bell
    // and the flat ring the wireframe's), the wireframe keeping profile
    s.sectionProfile = { { { 0.0, 0.90 }, { 0.5, 0.88 }, { 1.3, 0.74 }, { 1.8, 0.53 }, { 2.05, 0.41 }, { 2.25, 0.35 },
                           { 2.45, 0.33 }, { 4.3, 0.33 }, { 5.0, 0.40 }, { 5.5, 0.495 }, { 6.0, 0.553 }, { 6.6, 0.59 },
                           { 7.1, 0.59 }, { 7.75, 0.558 }, { 8.5, 0.47 }, { 9.0, 0.37 }, { 9.5, 0.232 }, { 10.0, 0.0 } } };
    s.numSectionProfile = 18;
    s.bellLine = false;
    s.roseK = 0.62; // 2026-11-27: a darker rose bronze, #452E24 to #8A6D5D
    s.hardware = Hardware::rodSleeve; // every ride since 2026-12-05
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// 20" PAPER-THIN RIDE (HAMMERED THIN RIDE until 2026-12-04; a 20" paper-thin ride): a rounded bell,
// a low, gently falling bow with large irregular hammer dents pressed into the mesh (2026-10-28);
// gold lathing measured from its photo: one area from the hole to 4.05", a band at the rim from
// 9.0". Since 2026-12-04 (approved from the project session's mockups, Cymbal_UI_final_mockup.png;
// the reference's hammered): a flatter bell, its top 1.06" (1.50" before); a dark band 0.205-0.230 R
// (copper, copperK 0.28) with the gold split around it; edge lines only at 0.405 and 0.90 (the
// zones' bounds before); the rim band at full brightness (0.6 before). The bell radius 0.19 (the
// hit display's bell zone), the dents and the photo table are unchanged.
inline constexpr CymbalShape kHammeredShape = [] {
    CymbalShape s {};
    s.key = "hammered";
    s.R = 10.0;
    s.bell = 0.19;
    s.profile = { { { 0.0, 1.06 }, { 0.6, 1.055 }, { 1.0, 1.03 }, { 1.3, 0.98 }, { 1.55, 0.91 }, { 1.75, 0.83 },
                    { 1.9, 0.76 }, { 2.0, 0.72 }, { 2.3, 0.68 }, { 4.0, 0.58 }, { 5.5, 0.48 }, { 7.5, 0.30 },
                    { 9.3, 0.10 }, { 10.0, 0.0 } } };
    s.numProfile = 14;
    s.hammer = Hammer::dimple;
    s.hammerZone = { 0.43, 0.92 };
    s.gold = { { { 0.025, 0.205, 1.0 }, { 0.230, 0.405, 1.0 }, { 0.90, 1.0, 1.0 } } };
    s.numGold = 3;
    s.copper = { { { 0.205, 0.230 } } }; // the dark band
    s.numCopper = 1;
    s.copperK = 0.28;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.405, 0.90 } };
    s.numEdgeLines = 2;
    s.goldStep = 0.006;
    s.photoLum = &kHammeredPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.hardware = Hardware::rodSleeve; // every ride since 2026-12-05
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();


// SWISH (22" china, round 3, 2026-10-28, from Kris's new photos): a squat copper bell (its edge
// at 2.1", its top 1.85"), a straight bow sloping down, the outer flange turned up. Gold lathing
// 2.1-5.7" and 8.2" to the rim, a hammered copper band 5.7-8.2"; the hammering pressed into the
// mesh in three packed zones, shallow, the lathe lines following the dents. Drawn the same size
// as the 20" cymbals.
inline constexpr CymbalShape kSwishShape = [] {
    CymbalShape s {};
    s.key = "swish";
    s.R = 11.0;
    s.bell = 0.19;
    s.profile = { { { 0.0, 1.85 }, { 0.6, 1.81 }, { 1.2, 1.63 }, { 1.6, 1.33 }, { 1.9, 1.02 }, { 2.1, 0.86 },
                    { 2.3, 0.79 }, { 4.5, 0.66 }, { 7.0, 0.42 }, { 8.4, 0.24 }, { 8.75, 0.22 }, { 9.4, 0.30 },
                    { 10.2, 0.50 }, { 11.0, 0.78 } } };
    s.numProfile = 14;
    s.hammer = Hammer::none;
    s.gold = { { { 0.19, 0.52, 1.0 }, { 0.745, 1.0, 1.0 } } };
    s.numGold = 2;
    s.goldStep = 0.014;
    s.copper = { { { 0.0, 0.19 }, { 0.52, 0.745 } } };
    s.numCopper = 2;
    s.photoLum = &kSwishPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.depth = 1.5;
    s.dents.contrast = 6.0;
    s.dents.ringStep = 5;
    s.dents.zones = { { { 0.04, 0.185, 60, 0.017, 0.024, 0.6, 0.95, 1.0 },    // the bell
                        { 0.525, 0.74, 400, 0.019, 0.027, 0.55, 0.95, 1.0 },  // the copper band
                        { 0.83, 0.985, 160, 0.022, 0.034, 0.45, 0.8, 0.8 } } }; // near the rim
    s.dents.numZones = 3;
    s.dents.linesFollowDents = true;
    s.hardware = Hardware::rodSleeve; // every ride since 2026-12-05
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// 22" RAVEN MEDIUM-THIN RIDE (20" dry ride; round 4, 2026-10-28): a small bell, a moderately high bow. Lathing
// measured from Raven.png, the bell's zones scaled onto the wireframe's smaller bell: a dark ring
// at the hole, a smooth gold lathed ring, deep wavy lathe grooves, a smooth lathed flange to the
// bell's edge; at the rim a narrow bright lathed ring, a dark groove and a lathed band. The bow is
// power-hammered: shallow dents pressed into the mesh along a regular spiral, running along the
// radius and growing toward the edge.
inline constexpr CymbalShape kRavenShape = [] {
    CymbalShape s {};
    s.key = "raven";
    // 22" since 2026-12-05: R 11 (10 until then), the profile's radii x 1.1, its heights as they
    // were; its dents and lathing in units of R as before.
    s.R = 11.0;
    s.bell = 0.22;
    s.profile = { { { 0.0, 1.22 }, { 0.55, 1.20 }, { 1.43, 1.06 }, { 2.035, 0.86 }, { 2.31, 0.76 }, { 2.53, 0.73 },
                    { 5.5, 0.58 }, { 7.7, 0.40 }, { 9.9, 0.14 }, { 11.0, 0.0 } } };
    s.numProfile = 10;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.235, 0.935 };
    s.hasBellGrooves = true;
    s.bellGrooves = { 0.073, 0.166 };
    s.gold = { { { 0.039, 0.073, 1.0 }, { 0.170, 0.22, 1.0 }, { 0.945, 0.965, 1.0 }, { 0.975, 1.0, 1.0 } } };
    s.numGold = 4;
    s.goldStep = 0.006;
    s.photoLum = &kRavenPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 4;
    s.dents.depth = 1.2;
    s.dents.contrast = 12.0;
    s.dents.hasSpiral = true;
    s.dents.spiral = { 0.24, 0.93, 0.6, 1.5, 0.032, 0.018, 0.05, 0.065, 0.06, 0.04, 0.95, 1.05, 0.05, 0.0, 0.02, 0.05 };
    s.hardware = Hardware::rodSleeve; // every ride since 2026-12-05
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// EXTRA PAPER THIN 24" (2026-11-21, approved by Kris from the project session's mockups, round 2;
// the reference's paperthin, from his photos): conical, a small defined bell (its edge 2.4", its top
// 2.6" above the rim), the bow a nearly straight cone to the rim; lathed all over in an even gold
// (a flat brightness table); hand-hammered in sparse, deep dents pressed into the mesh (a few on the
// bell, more towards the edge), the lathe lines following them; at the edge two dark patina bands
// (copper, darker than SWISH's) with a thin bright lathed ring between them.
inline constexpr std::array<double, 200> kPaperThinPhotoLum = [] {
    std::array<double, 200> a {};
    for (std::size_t k = 4; k < a.size(); ++k)
        a[k] = 100.0;
    return a;
}();

inline constexpr CymbalShape kPaperThinShape = [] {
    CymbalShape s {};
    s.key = "paperthin";
    s.R = 12.0;
    s.bell = 0.20;
    s.profile = { { { 0.0, 2.60 }, { 0.5, 2.50 }, { 1.0, 2.31 }, { 1.5, 2.11 }, { 2.0, 1.94 }, { 2.6, 1.79 }, { 3.2, 1.70 },
                    { 4.8, 1.45 }, { 6.6, 1.15 }, { 8.4, 0.78 }, { 10.2, 0.37 }, { 11.4, 0.12 }, { 12.0, 0.0 } } };
    s.numProfile = 13;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.04, 0.94 };
    s.gold = { { { 0.02, 0.945, 1.0 }, { 0.975, 0.982, 1.0 } } };
    s.numGold = 2;
    s.zoneEdges = false;
    s.goldStep = 0.022;
    s.copper = { { { 0.945, 0.975 }, { 0.982, 1.0 } } }; // the two dark patina bands
    s.numCopper = 2;
    s.copperK = 0.6;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.9785 } }; // the thin bright ring between them
    s.numEdgeLines = 1;
    s.photoLum = &kPaperThinPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 5;
    s.dents.depth = 2.6;
    s.dents.contrast = 12.0;
    s.dents.zones = { { { 0.05, 0.18, 25, 0.014, 0.020, 0.55, 0.9, 0.8 },      // a few on the bell
                        { 0.22, 0.60, 120, 0.020, 0.030, 0.5, 0.85, 1.0 },
                        { 0.60, 0.93, 170, 0.024, 0.036, 0.45, 0.8, 1.0 } } };
    s.dents.numZones = 3;
    s.dents.linesFollowDents = true;
    s.hardware = Hardware::rodSleeve; // every ride since 2026-12-05
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// 16" THIN CRASH (2026-11-22, approved by Kris from the project session's mockups, round 2; the
// reference's azcrash, from his photos): a medium bell (its edge 2.0" and 0.88" high, its top 1.6"
// above the rim), a gently falling bow; drawn at its true size (drawScale 0.8, 16/20 of the
// common radius; 8 / 12 since 2026-12-05, as every preset). Lathed all over in an even light gold (the flat brightness table), a few faint,
// shallow dents in the bow, the lathe lines following them; a wide band of deep lathe grooves from
// 5.8" to 7.3" in dark bronze (a copper zone, copperK 0.5), its grooves drawn in the band's colour
// (SurfaceKind::copperGroove); no zone-edge rings (edgeLines set and empty).
inline constexpr CymbalShape kAzCrashShape = [] {
    CymbalShape s {};
    s.key = "azcrash";
    s.R = 8.0;
    s.bell = 0.25;
    s.profile = { { { 0.0, 1.60 }, { 0.5, 1.56 }, { 1.0, 1.42 }, { 1.5, 1.14 }, { 2.0, 0.88 }, { 2.6, 0.78 }, { 4.0, 0.60 },
                    { 5.5, 0.40 }, { 7.0, 0.17 }, { 8.0, 0.0 } } };
    s.numProfile = 10;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.28, 0.70 };
    s.hasBellGrooves = true;
    s.bellGrooves = { 0.725, 0.915 }; // the groove band (not on the bell here)
    s.gold = { { { 0.02, 0.725, 1.0 }, { 0.915, 1.0, 1.0 } } };
    s.numGold = 2;
    s.zoneEdges = false;
    s.goldStep = 0.02;
    s.copper = { { { 0.725, 0.915 } } }; // the groove band, dark bronze
    s.numCopper = 1;
    s.copperK = 0.5;
    s.hasEdgeLines = true; // edge_lines []: no zone-edge rings at all
    s.numEdgeLines = 0;
    s.photoLum = &kPaperThinPhotoLum; // the same flat table: 0 for the first four entries, then 100
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 5;
    s.dents.depth = 0.7;
    s.dents.contrast = 4.0;
    s.dents.zones = { { { 0.28, 0.70, 90, 0.012, 0.018, 0.55, 0.9, 0.7 } } }; // a few faint marks in the bow
    s.dents.numZones = 1;
    s.dents.linesFollowDents = true;
    s.drawScale = kTrueSize (s.R); // true size: 8 / 12 since 2026-12-05 (0.8 until then)
    return s;
}();

// 18" MEDIUM-THIN CRASH (2026-11-29, approved from the project session's mockup CRASH18_ui_mockup.png; the
// reference's crash18, from the photos 1678_hole_big, 1678_stamp_big and 1678_top_big; an 18"
// crash): a bell to 2.55" (its edge
// 0.72" high, its top 1.6" above the rim), a gently falling bow; drawn at the common radius
// (drawScale 1; its true size, 9 / 12, since 2026-12-05). The bell darkened, hammered and unlathed (a copper zone, copperK 0.35, with the
// first dent zone), the hole's own bright ring at 0.081 R and a bright ring at the bell's edge,
// 0.285 R (edgeLines, drawn as the zone-edge rings; no other zone edges, no bell line), a dark
// groove outside it (the second copper zone, 0.292-0.302 R); the bow lathed all over in an even
// gold (the flat brightness table) and hand-hammered all over (the second dent zone), the lathe
// lines following the dents.
inline constexpr CymbalShape kCrash18Shape = [] {
    CymbalShape s {};
    s.key = "crash18";
    s.R = 9.0;
    s.bell = 0.28;
    s.profile = { { { 0.0, 1.60 }, { 0.5, 1.56 }, { 1.2, 1.38 }, { 1.8, 1.06 }, { 2.3, 0.80 }, { 2.55, 0.72 }, { 3.5, 0.60 },
                    { 5.5, 0.38 }, { 7.5, 0.16 }, { 9.0, 0.0 } } };
    s.numProfile = 10;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.30, 0.97 };
    s.gold = { { { 0.302, 1.0, 1.0 } } }; // the bow, lathed all over
    s.numGold = 1;
    s.zoneEdges = false;
    s.goldStep = 0.022;
    s.copper = { { { 0.02, 0.278 }, { 0.292, 0.302 } } }; // the darkened bell; the groove outside its ring
    s.numCopper = 2;
    s.copperK = 0.35;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.081, 0.285 } }; // the ring around the hole; the bright ring at the bell's edge
    s.numEdgeLines = 2;
    s.photoLum = &kPaperThinPhotoLum; // the same flat table: 0 for the first four entries, then 100
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 5;
    s.dents.depth = 1.4;
    s.dents.contrast = 8.0;
    s.dents.zones = { { { 0.10, 0.27, 70, 0.014, 0.020, 0.55, 0.9, 0.9 },      // the hammered bell
                        { 0.31, 0.97, 420, 0.018, 0.030, 0.45, 0.85, 1.0 } } }; // the bow
    s.dents.numZones = 2;
    s.dents.linesFollowDents = true;
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// 18" THIN DARK CRASH (2026-12-15, approved from the project session's mockup, from the owner's reference
// photo of an 18" crash): 18" MEDIUM-THIN CRASH's profile and bell; lathed all over, bell included, in wide
// lathe lines; large, even dimples in regular rows (the spiral), small hammering between them; small dents
// left dark (crust not lathed away) at random over the bow, thickest in a ring near the edge, none on the bell.
inline constexpr CymbalShape kThinDarkCrash18Shape = [] {
    CymbalShape s {};
    s.key = "thin_dark_crash_18";
    s.R = 9.0;
    s.bell = 0.28; // as 18" MEDIUM-THIN CRASH's
    s.profile = { { { 0.0, 1.60 }, { 0.5, 1.56 }, { 1.2, 1.38 }, { 1.8, 1.06 }, { 2.3, 0.80 }, { 2.55, 0.72 }, { 3.5, 0.60 },
                    { 5.5, 0.38 }, { 7.5, 0.16 }, { 9.0, 0.0 } } }; // 18" MEDIUM-THIN CRASH's profile
    s.numProfile = 10;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.05, 0.97 };
    s.gold = { { { 0.02, 1.0, 1.0 } } }; // lathed all over, bell too
    s.numGold = 1;
    s.zoneEdges = false;
    s.goldStep = 0.034;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.285 } }; // the bell's edge, as 18" MEDIUM-THIN CRASH's
    s.numEdgeLines = 1;
    s.photoLum = &kPaperThinPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 4;
    s.dents.depth = 1.4;
    s.dents.contrast = 10.0;
    s.dents.hasSpiral = true; // large, even dimples in regular rows
    s.dents.spiral = { 0.34, 0.90, 1.0, 1.15, 0.055, 0.036, 0.115, 0.105, 0.10, 0.10, 0.92, 1.08, 0.12, 0.0, 0.05, 0.12 };
    s.dents.zonesWithSpiral = true;
    s.dents.zones = { { { 0.74, 0.96, 85, 0.010, 0.026, 0.45, 0.9, 0.7, 0.95 },  // the dark marks, mostly near the edge
                        { 0.42, 0.74, 22, 0.009, 0.020, 0.45, 0.9, 0.6, 0.95 },  // a few further in; none on the bell
                        { 0.34, 0.95, 120, 0.012, 0.018, 0.55, 0.9, 0.6, 0.0 } } }; // small hammering between them
    s.dents.numZones = 3;
    s.dents.linesFollowDents = true;
    s.drawScale = kTrueSize (s.R);
    return s;
}();

// 20" THIN FLAT RIDE (2026-12-04, approved from the project session's mockups,
// Cymbal_UI_final_mockup.png; the reference's stine; drawn with SMOKE FLAT RIDE's shape from
// 2026-11-23 until then): SMOKE's profile, radius and centre zone (no bell, a very low profile),
// lathed in an even gold (the flat brightness table) from the hole to the edge band and
// hand-hammered there in small dents pressed into the mesh, the lathe lines following them; at the
// edge three dark patina bands (copper, copperK 0.6) with two narrow gold rings between them, a
// bright edge line in each; the rim zone (0.970-1.0 R) at its own copper level 0.33, the same dark
// brown as the edge band (2026-12-05, STINE_rim_band_mockup.png). A plastic sleeve and a threaded rod on the bell (Hardware::rodSleeve)
// in place of the felt stack.
inline constexpr CymbalShape kStineShape = [] {
    CymbalShape s {};
    s.key = "stine";
    s.R = 10.0;
    s.bell = 0.16;
    s.profile = { { { 0.0, 0.42 }, { 1.0, 0.39 }, { 3.0, 0.31 }, { 6.0, 0.19 }, { 8.8, 0.07 }, { 9.4, 0.04 },
                    { 10.0, 0.0 } } };
    s.numProfile = 7;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.03, 0.855 };
    s.gold = { { { 0.02, 0.858, 1.0 }, { 0.877, 0.893, 1.0 }, { 0.957, 0.970, 1.0 } } };
    s.numGold = 3;
    s.zoneEdges = false;
    s.goldStep = 0.022;
    s.copper = { { { 0.858, 0.877 }, { 0.893, 0.957 }, { 0.970, 1.0, 0.33 } } }; // the three dark bands at the edge; the rim darker
    s.numCopper = 3;
    s.copperK = 0.6;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.885, 0.9635 } }; // in the two gold rings
    s.numEdgeLines = 2;
    s.photoLum = &kPaperThinPhotoLum; // the same flat table: 0 for the first four entries, then 100
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 3;
    s.dents.depth = 0.9; // 1.8 until 2026-12-07 (STINE_dents_mockup.png, option B)
    s.dents.contrast = 11.0;
    s.dents.zones = { { { 0.045, 0.85, 560, 0.016, 0.022, 0.85, 1.0, 1.0 } } }; // small, nearly round
    s.dents.numZones = 1;
    s.dents.linesFollowDents = true;
    s.hardware = Hardware::rodSleeve;
    s.drawScale = kTrueSize (s.R); // true size, 2026-12-05
    return s;
}();

// 14" MEDIUM-THIN HI HATS' top cymbal's profile (P1, from the owner's photo of a top hat; its preset below): a bell 1.7"
// across its radius (0.243 R), a dome 0.6" high, the bow falling 0.6" to the rim nearly straight. Every hats preset's
// cross-section under the Blend Position controls since 2027-01-01 (the owner: "all hi hats should match medium thin's
// cross-section"): 14" MEDIUM TURK HI HATS' (kHiHatTopShape) and PRIMAL STACK's 13" hats' (scaled to 13"); their
// wireframes keep their own profiles.
inline constexpr std::array<ProfilePoint, 13> kMediumThinHiHatTopProfile { {
    { 0.0, 1.22 }, { 0.4, 1.20 }, { 0.8, 1.13 }, { 1.15, 1.00 }, { 1.45, 0.83 }, { 1.62, 0.68 }, { 1.7, 0.62 },
    { 2.3, 0.55 }, { 3.5, 0.42 }, { 4.7, 0.29 }, { 5.8, 0.16 }, { 6.5, 0.07 }, { 7.0, 0.0 },
} };

// 14" HI HATS (2026-11-20, approved by Kris from mockups; the reference's hihat_draw): 14" hats, R 7",
// both on one profile (a bell to 2.6", its top 1.1"), drawn at centre 787,430 and 201.25 design
// units per radius (345 x 7 / 12: 14" at its true size against the others since 2026-12-05; 270
// until then). No photo tables. Hammered in dents in the mesh, the lathe lines following them.
inline constexpr std::array<ProfilePoint, 10> kHiHatProfile { {
    { 0.0, 1.10 }, { 0.5, 1.07 }, { 1.2, 0.95 }, { 1.9, 0.72 }, { 2.4, 0.52 }, { 2.6, 0.47 }, { 3.0, 0.44 }, { 4.5, 0.30 },
    { 6.0, 0.12 }, { 7.0, 0.0 },
} };

inline constexpr CymbalShape kHiHatShapeBase = [] {
    CymbalShape s {};
    s.R = 7.0;
    s.bell = 0.37;
    for (std::size_t k = 0; k < kHiHatProfile.size(); ++k)
        s.profile[k] = kHiHatProfile[k];
    s.numProfile = (int) kHiHatProfile.size();
    s.hammer = Hammer::none;
    s.hammerZone = { 0.0, 0.0 };
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 5;
    s.dents.linesFollowDents = true;
    s.cx = 787.0;
    s.cy = 430.0;
    s.scale = 345.0 * 7.0 / 12.0; // the reference's HIHAT_SCALE (270 until 2026-12-05)
    return s;
}();

// The bottom cymbal ('hh_bottom', from Kris's photo Hi_Hat_bottom), bell down: lathed all over
// with the hammering showing through (gold lathing every 0.03 R through the dents, no zone edge
// lines), an unlathed band at the rim (0.93-1.0 R); shallow dents.
inline constexpr CymbalShape kHiHatBottomShape = [] {
    CymbalShape s = kHiHatShapeBase;
    s.key = "hh_bottom";
    s.gold = { { { 0.03, 0.93, 1.0 } } };
    s.numGold = 1;
    s.goldStep = 0.03;
    s.zoneEdges = false;
    s.dents.depth = 1.2;
    s.dents.contrast = 6.0;
    s.dents.zones = { { { 0.10, 0.92, 500, 0.022, 0.034, 0.5, 0.9, 0.8 } } };
    s.dents.numZones = 1;
    s.inverted = true;
    return s;
}();

// The top cymbal ('hh_top', from Kris's photo Hi_hat_top, rim 457 px): a lathed disc around the
// hole to 0.15 R, a lathed ring at the bell's edge (0.355-0.385 R), lathed rings at 0.80-0.82 and
// 0.85-0.93 R, an unlathed dark band to the rim; heavy hammering on the bell and the bow. It
// rises with the pedal and carries the clutch and rod (CymbalModel's hiHatHardware); the bottom
// cymbal is drawn under it.
inline constexpr CymbalShape kHiHatTopShape = [] {
    CymbalShape s = kHiHatShapeBase;
    s.key = "hh_top";
    s.gold = { { { 0.03, 0.15, 1.0 }, { 0.355, 0.385, 1.0 }, { 0.80, 0.82, 1.0 }, { 0.85, 0.93, 1.0 } } };
    s.numGold = 4;
    s.goldStep = 0.012;
    s.dents.depth = 2.6;
    s.dents.contrast = 9.0;
    s.dents.zones = { { { 0.16, 0.35, 90, 0.022, 0.030, 0.6, 0.95, 1.0 },     // the bell
                        { 0.40, 0.79, 420, 0.028, 0.042, 0.55, 0.95, 1.1 } } }; // the bow
    s.dents.numZones = 2;
    s.lower = { { &kHiHatBottomShape } };
    s.numLower = 1;
    s.hardware = Hardware::clutch;
    // its cross-section the medium-thin top's, the Blend Positions placed by that bell (2027-01-01)
    for (std::size_t k = 0; k < kMediumThinHiHatTopProfile.size(); ++k)
        s.sectionProfile[k] = kMediumThinHiHatTopProfile[k];
    s.numSectionProfile = (int) kMediumThinHiHatTopProfile.size();
    s.sectionBell = 1.7 / 7.0;
    return s;
}();

// 15" RAVEN HIHATS (2026-12-19, approved by the owner from the project session's mockups, option A revised): 15" hats,
// R 7.5", both on one profile (the 14" hats' scaled to 15", its bell edge at 2.5", 0.333 R, its top 1.18"), drawn at
// centre 787,430 and 345 x 7.5 / 12 design units per radius (its true size against the others). No photo tables.
// Power-hammered as 22" RAVEN MEDIUM-THIN RIDE: shallow dents along a spiral, the same hammer, so its dents and their
// spacing are RAVEN's in inches (RAVEN's fractions of R x 11 / 7.5).
inline constexpr std::array<ProfilePoint, 10> kRavenHiHatProfile { {
    { 0.0, 1.18 }, { 0.48, 1.15 }, { 1.15, 1.02 }, { 1.83, 0.77 }, { 2.31, 0.56 }, { 2.5, 0.50 }, { 2.93, 0.47 }, { 4.6, 0.32 },
    { 6.37, 0.13 }, { 7.5, 0.0 },
} };
inline constexpr CymbalShape kRavenHiHatShapeBase = [] {
    CymbalShape s {};
    s.R = 7.5;
    s.bell = 0.333;
    for (std::size_t k = 0; k < kRavenHiHatProfile.size(); ++k)
        s.profile[k] = kRavenHiHatProfile[k];
    s.numProfile = (int) kRavenHiHatProfile.size();
    s.hammer = Hammer::none;
    s.hammerZone = { 0.0, 0.0 };
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 4;
    s.cx = 787.0;
    s.cy = 430.0;
    s.scale = 345.0 * 7.5 / 12.0;
    return s;
}();
// The bottom cymbal ('raven_hh_bottom'), bell down: lathed all over with the hammering showing through (gold lathing
// every 0.03 R, no zone edge lines), an unlathed dark ring at the hole (to 0.075 R) and a narrow dark band at the rim
// (0.975-1.0 R).
inline constexpr CymbalShape kRavenHiHatBottomShape = [] {
    CymbalShape s = kRavenHiHatShapeBase;
    s.key = "raven_hh_bottom";
    s.gold = { { { 0.075, 0.975, 1.0 } } };
    s.numGold = 1;
    s.goldStep = 0.03;
    s.zoneEdges = false;
    s.dents.depth = 1.0;
    s.dents.contrast = 10.0;
    s.dents.hasSpiral = true;
    s.dents.spiral = { 0.36, 0.93, 0.6, 1.3, 0.0469, 0.0264, 0.0733, 0.0953, 0.06, 0.04, 0.95, 1.05, 0.05, 0.0, 0.02, 0.05 };
    s.inverted = true;
    return s;
}();
// The top cymbal ('raven_hh_top'): unlathed (TURK TOP) in a darker rose bronze, as NOVA RIDE's, but for its bell, lathed
// from the hole to its edge (lathe lines every 0.02 R), and a narrow bright lathed ring near the rim (0.925-0.94 R);
// the rim itself as dark as the bow. It rises with the pedal and carries the clutch and rod; the bottom cymbal is
// drawn under it.
inline constexpr CymbalShape kRavenHiHatTopShape = [] {
    CymbalShape s = kRavenHiHatShapeBase;
    s.key = "raven_hh_top";
    s.gold = { { { 0.03, 0.333, 1.0 }, { 0.925, 0.94, 1.0 } } };
    s.numGold = 2;
    s.goldStep = 0.02;
    s.roseK = 0.62;
    s.dents.depth = 1.2;
    s.dents.contrast = 12.0;
    s.dents.hasSpiral = true;
    s.dents.spiral = { 0.36, 0.92, 0.6, 1.3, 0.0469, 0.0264, 0.0733, 0.0953, 0.06, 0.04, 0.95, 1.05, 0.05, 0.0, 0.02, 0.05 };
    s.lower = { { &kRavenHiHatBottomShape } };
    s.numLower = 1;
    s.hardware = Hardware::clutch;
    return s;
}();

// 14" THIN DARK HI HATS (2026-12-25, approved by the owner from the project session's mockup, option B): 14" HI HATS'
// shape (its profile, size, place and scale, the top cymbal rising with the pedal on the clutch and rod, the bottom one
// bell down) in 18" CHINA LOW's finish: lathed all over in an even light gold (lathe lines every 0.014 R, the paper-thin
// photo's brightness, as 18" CHINA LOW), no rings, no hammering.
inline constexpr CymbalShape thinDarkHiHat (const char* key, bool top, const CymbalShape* lower)
{
    CymbalShape s = kHiHatShapeBase;
    s.key = key;
    s.gold = { { { 0.0, 1.0, 1.0 } } };
    s.numGold = 1;
    s.zoneEdges = false;
    s.goldStep = 0.014;
    s.hasEdgeLines = true; // edge_lines []: no rings at all
    s.numEdgeLines = 0;
    s.photoLum = &kPaperThinPhotoLum;
    s.dented = false;
    s.inverted = ! top;
    if (top)
    {
        s.lower = { { lower } };
        s.numLower = 1;
        s.hardware = Hardware::clutch;
    }
    return s;
}
inline constexpr CymbalShape kThinDarkHiHatBottomShape = thinDarkHiHat ("thin_dark_hh_bottom", false, nullptr);
inline constexpr CymbalShape kThinDarkHiHatTopShape = thinDarkHiHat ("thin_dark_hh_top", true, &kThinDarkHiHatBottomShape);

// 14" MEDIUM-THIN HI HATS (2026-12-29, approved by the owner from the project session's mockups: P1 and the even
// lathing): 14" THIN DARK HI HATS' finish (18" CHINA LOW's even light gold, no rings, no hammering), its lathing evenly
// spaced: the mesh's bow rings evenly spaced about every 0.042 R (bowRings), and a lathe line halfway between each two
// rings, on the bell and on the bow, so rings and lathe lines alternate at one spacing. The top cymbal's own profile,
// from the owner's photo of a top hat: a bell 1.7" across its radius (0.243 R), a dome 0.6" high, the bow falling 0.6"
// to the rim nearly straight; the bottom cymbal 14" HI HATS' profile. The cross-section under the Blend Position
// controls follows the top's profile (kMediumThinHiHatTopProfile, above 14" HI HATS: every hats preset's cross-section).
// 14" MEDIUM-THIN HI HATS' top cymbal in the wireframe since 2027-01-01 (the owner: the bell "slightly larger in the 3d
// drawings", 2.3" of the mockup's 2.0" and 2.3"): P1 with its bell widened from 1.7" to 2.3" across its radius (the bell's
// points' radii times 2.3 / 1.7, the dome's heights kept), the bow's points' radii mapped linearly from 1.7"-7" onto
// 2.3"-7" (their heights kept). The cross-section under the Blend Position controls keeps P1 and its 1.7" bell.
inline constexpr std::array<ProfilePoint, 13> kMediumThinHiHatWireProfile { {
    { 0.0, 1.22 }, { 0.541, 1.2 }, { 1.082, 1.13 }, { 1.556, 1.0 }, { 1.962, 0.83 }, { 2.192, 0.68 }, { 2.3, 0.62 },
    { 2.832, 0.55 }, { 3.896, 0.42 }, { 4.96, 0.29 }, { 5.936, 0.16 }, { 6.557, 0.07 }, { 7.0, 0.0 },
} };

inline constexpr CymbalShape mediumThinHiHat (const char* key, bool top, const CymbalShape* lower)
{
    CymbalShape s = kHiHatShapeBase;
    s.key = key;
    if (top)
    {
        // the wireframe on the 2.3" bell, the cross-section on P1 and its 1.7" bell (2027-01-01)
        for (std::size_t k = 0; k < kMediumThinHiHatTopProfile.size(); ++k)
        {
            s.profile[k] = kMediumThinHiHatWireProfile[k];
            s.sectionProfile[k] = kMediumThinHiHatTopProfile[k];
        }
        s.numProfile = (int) kMediumThinHiHatWireProfile.size();
        s.numSectionProfile = (int) kMediumThinHiHatTopProfile.size();
        s.bell = 2.3 / 7.0;
        s.sectionBell = 1.7 / 7.0;
    }
    // The bell's rings are the mesh's standard ones (Geometry::buildMesh: linspace (0.03, bell, max (4, bell / 0.04))).
    const double b = s.bell;
    const int nb = (int) (b / 0.04) > 4 ? (int) (b / 0.04) : 4;
    const double sb = (b - 0.03) / (nb - 1);
    s.bowRings = (int) ((1.0 - b) / 0.042 + 0.5);
    const double sw = (1.0 - b) / s.bowRings;
    s.gold = { { { 0.03 + sb / 2.0, b, 1.0, sb }, { b + sw / 2.0, 1.0, 1.0, sw } } };
    s.numGold = 2;
    s.zoneEdges = false;
    s.goldStep = sw;
    s.hasEdgeLines = true; // edge_lines []: no rings at all
    s.numEdgeLines = 0;
    s.photoLum = &kPaperThinPhotoLum;
    s.dented = false;
    s.inverted = ! top;
    if (top)
    {
        s.lower = { { lower } };
        s.numLower = 1;
        s.hardware = Hardware::clutch;
    }
    return s;
}
inline constexpr CymbalShape kMediumThinHiHatBottomShape = mediumThinHiHat ("medium_thin_hh_bottom", false, nullptr);
inline constexpr CymbalShape kMediumThinHiHatTopShape = mediumThinHiHat ("medium_thin_hh_top", true, &kMediumThinHiHatBottomShape);

// 20" 13" 9" PRIMAL STACK (2026-12-12, approved by the owner from the project session's mockups
// STACK_drawing_mockup.png, STACK_20in_B_page.png and STACK_hits_mockup.mp4; the reference's
// stack_draw): four pieces on one stand (five since 2026-12-21: a 22" china upside down under the 20", its
// flange down, the owner's "2" larger china underneath ... with its lip opposite making a stack", its flange lathed;
// the name 22" 20" 13" 9" PRIMAL STACK), from the bottom up a 20" china, a pair of 13" hats closed on
// it (the bottom hat bell down onto the china, the top hat bell up, their rims together) and a 9" bell
// upside down on the hats, its centre resting on the top hat's bell, with felts of 0.12" between them
// (kStackGap); the felt, washer and wing nut on the bell hold it all. Raw, unlathed and hand-hammered:
// no gold, no lathe lines, the flat brightness table; each piece's copper zones in colour B
// (kStackCopper), a greyer, darker raw bronze than SWISH's copper. Every piece at its true size, seen
// from the hi-hat's camera (787, 430; scale 345). Each piece is drawn over the ones under it and hides
// them where it is in front (CymbalView).
inline constexpr std::array<int, 3> kStackCopper { { 0x80, 0x68, 0x58 } }; // colour B (the reference's BGR 88, 104, 128)
constexpr double kStackGap = 0.12;                                       // the felt between two pieces, inches

// What every piece shares: unlathed, the flat table, dents in the mesh with the lines following them,
// colour B, true size, the stack's camera.
constexpr CymbalShape stackPiece (CymbalShape s)
{
    s.hammer = Hammer::none;
    s.hammerZone = { 0.0, 0.0 };
    s.zoneEdges = false;
    s.photoLum = &kPaperThinPhotoLum; // the same flat table: 0 for the first four entries, then 100
    s.bellLine = false;
    s.dented = true;
    s.dents.linesFollowDents = true;
    s.hasEdgeLines = true;
    s.hasCopperColour = true;
    s.copperColour = kStackCopper;
    s.drawScale = kTrueSize (s.R);
    s.cx = 787.0;
    s.cy = 430.0;
    s.scale = 345.0;
    return s;
}

// The chinas: 18" CHINA LOW's bow and flange (kChina18LowShape's points, at R 9) scaled to the piece's radius (radii
// and heights x R / 9), with a smaller bell, rounded over (the owner, 2026-12-21: "more similar to china 18"", then
// "slightly more rounded over ... smaller overall": 1.45" across and 0.90" high at R 9, 18" CHINA LOW's squared bell
// 1.9" and 1.06"; 22" SWISH's profile, x 10 / 11, until then); the bell and bow darkest, the 20"'s turned-up flange a
// lighter raw bronze, the 22"'s lathed bronze, darkened, with light hammering (the owner: "more of a lathed bronze",
// then "darken the lip a little more and some light hammering").
// The 20" ('st_china') bell up, its flange up; under it the 22" ('st_china_22', since 2026-12-21: "a 2" larger china
// underneath ... with its lip opposite making a stack") upside down, its flange down, its bow a felt under the 20"'s.
inline constexpr std::array<ProfilePoint, 15> kStackChinaProfile18 { { { 0.0, 0.90 }, { 0.45, 0.89 }, { 0.80, 0.85 }, { 1.05, 0.78 },
                                                                     { 1.25, 0.70 }, { 1.45, 0.63 }, { 1.70, 0.575 }, { 2.80, 0.50 },
                                                                     { 4.50, 0.43 }, { 6.40, 0.30 }, { 7.30, 0.22 }, { 7.80, 0.20 },
                                                                     { 8.30, 0.28 }, { 8.70, 0.42 }, { 9.00, 0.58 } } };
constexpr double kStackChinaLow = 0.20; // the 18" profile's lowest height (its bow over the flange), inches at R 9
constexpr CymbalShape stackChina (double R, bool under)
{
    CymbalShape s {};
    s.key = under ? "st_china_22" : "st_china";
    s.R = R;
    s.bell = 0.16;
    const double k = R / 9.0;
    s.numProfile = (int) kStackChinaProfile18.size();
    for (int i = 0; i < s.numProfile; ++i)
        s.profile[(std::size_t) i] = { kStackChinaProfile18[(std::size_t) i].r * k, kStackChinaProfile18[(std::size_t) i].z * k };
    s.goldStep = 0.02;
    s.copper = { { { 0.0, 0.16, 0.30 }, { 0.16, 0.78, 0.33 }, { 0.78, 1.0, 0.55 } } };
    s.numCopper = under ? 2 : 3;
    s.copperK = 0.35;
    if (under) // the flange lathed, a darker gold with lathe lines, lightly hammered (its own zone below), no copper
    {
        s.gold = { { { 0.78, 1.0, 0.5 } } };
        s.numGold = 1;
        s.goldStep = 0.012;
    }
    s.edgeLines = { { 0.16, 0.78, 0.985 } };
    s.numEdgeLines = 3;
    s.dents.ringStep = 5;
    s.dents.depth = 1.6;
    s.dents.contrast = 8.0;
    s.dents.zones = { { { 0.04, 0.15, 50, 0.016, 0.024, 0.6, 0.95, 1.0 },
                        { 0.18, 0.77, 520, 0.018, 0.028, 0.5, 0.9, 1.0 },
                        { 0.80, 0.98, 160, 0.020, 0.030, 0.45, 0.8, 0.7 } } };
    if (under) // the flange's light hammering: fewer, smaller and shallower dents than the 20"'s raw flange
        s.dents.zones[2] = { 0.80, 0.98, 110, 0.014, 0.022, 0.5, 0.85, 0.45 };
    s.dents.numZones = 3;
    // The 22" upside down, its highest point (its bow's lowest, flipped) a felt under the 20"'s lowest.
    s.inverted = under;
    s.z = under ? (kStackChinaLow * 10.0 / 9.0 - kStackGap + kStackChinaLow * R / 9.0) / R : 0.0;
    return stackPiece (s);
}
inline constexpr CymbalShape kStackChinaShape = stackChina (10.0, false);
inline constexpr CymbalShape kStackChina22Shape = stackChina (11.0, true);

// The 13" hats: the hi-hat's profile x 6.5 / 7; the bell's copper darker on the top hat than on the
// bottom one, the bow the same. The bottom hat bell down ('st_hh_bot'), the top hat bell up
// ('st_hh_top'), their rims together at kStackZHats: the china's bell top, a felt and a hat's height.
constexpr double kStackHatR = 6.5;
constexpr double kStackHatHeight = kHiHatProfile[0].z * kStackHatR / 7.0;                        // a hat's bell top, inches
constexpr double kStackZHats = kStackHatHeight + kStackGap + kStackChinaShape.profile[0].z;      // STACK_Z_HATS, inches
constexpr double kStackBellHeight = 1.45;                                                          // the bell's height at its centre
constexpr double kStackZBell = kStackZHats + kStackHatHeight + kStackGap + kStackBellHeight;      // STACK_Z_BELL, inches
constexpr CymbalShape stackHat (bool top)
{
    CymbalShape s {};
    s.key = top ? "st_hh_top" : "st_hh_bot";
    s.R = kStackHatR;
    s.bell = 0.37;
    s.numProfile = (int) kHiHatProfile.size();
    for (std::size_t i = 0; i < kHiHatProfile.size(); ++i)
        s.profile[i] = { kHiHatProfile[i].r * kStackHatR / 7.0, kHiHatProfile[i].z * kStackHatR / 7.0 };
    s.goldStep = 0.03;
    s.copper = { { { 0.0, 0.37, top ? 0.50 : 0.40 }, { 0.37, 1.0, 0.38 } } };
    s.numCopper = 2;
    s.copperK = 0.38;
    s.edgeLines = { { 0.37, 0.985 } };
    s.numEdgeLines = 2;
    s.dents.ringStep = 5;
    s.dents.depth = 2.4;
    s.dents.contrast = 10.0;
    s.dents.zones = { { { 0.06, 0.35, 70, 0.024, 0.034, 0.6, 0.95, 1.0 },
                        { 0.40, 0.95, 330, 0.030, 0.046, 0.55, 0.95, 1.1 } } };
    s.dents.numZones = 2;
    s.inverted = ! top;
    // in PRIMAL STACK's cross-section, the medium-thin top's profile scaled to 13" (2027-01-01; the stand's heights kept)
    for (std::size_t i = 0; i < kMediumThinHiHatTopProfile.size(); ++i)
        s.sectionProfile[i] = { kMediumThinHiHatTopProfile[i].r * kStackHatR / 7.0, kMediumThinHiHatTopProfile[i].z * kStackHatR / 7.0 };
    s.numSectionProfile = (int) kMediumThinHiHatTopProfile.size();
    s.z = kStackZHats / kStackHatR;
    return stackPiece (s);
}
inline constexpr CymbalShape kStackHatBottomShape = stackHat (false);
inline constexpr CymbalShape kStackHatTopShape = stackHat (true);

// The 9" bell ('st_bell'), upside down: a deep bowl to about 2.5" out, then a nearly flat flange; the
// bowl dark and hammered, the flange a lighter raw bronze. Its rim a felt and its own height above the
// top hat's bell top (the reference's STACK_Z_BELL). The preset's shape: the felt, washer and wing nut
// on it, the hats and the china under it, and the rows' hit display.
inline constexpr CymbalShape kStackBellShape = [] {
    CymbalShape s {};
    s.key = "st_bell";
    s.R = 4.5;
    s.bell = 0.57;
    s.profile = { { { 0.0, kStackBellHeight }, { 0.5, 1.42 }, { 1.0, 1.30 }, { 1.5, 1.05 }, { 1.9, 0.72 }, { 2.2, 0.42 }, { 2.45, 0.20 },
                    { 2.65, 0.11 }, { 3.5, 0.05 }, { 4.5, 0.0 } } };
    s.numProfile = 10;
    s.goldStep = 0.03;
    s.copper = { { { 0.0, 0.57, 0.28 }, { 0.57, 1.0, 0.62 } } };
    s.numCopper = 2;
    s.copperK = 0.4;
    s.edgeLines = { { 0.57, 0.985 } };
    s.numEdgeLines = 2;
    s.dents.ringStep = 4;
    s.dents.depth = 1.8;
    s.dents.contrast = 9.0;
    s.dents.zones = { { { 0.08, 0.55, 110, 0.030, 0.042, 0.6, 0.95, 1.0 } } };
    s.dents.numZones = 1;
    s.inverted = true;
    s.z = kStackZBell / s.R;
    s.lower = { { &kStackHatTopShape, &kStackHatBottomShape, &kStackChinaShape, &kStackChina22Shape } };
    s.numLower = 4;
    // Each row on its piece (1 the top hat, 3 the china, 0 this bell; the bottom hat is never struck):
    // TIP at the bow left showing, EDGE at the edge (STACK_POS); and its wobble of the whole stack
    // (STACK_MOT), most on CHINA EDGE but less than other presets' edges (kMotion's edge: 0.025, 1.3,
    // 1.4, 0.15).
    s.hasStackRows = true;
    s.stackRows = { { { 3, false, 0.76, 0.003, 0.4, 2.0, 0.0 },     // CHINA TIP
                      { 3, true, 0.97, 0.010, 0.9, 1.4, 0.05 },     // CHINA EDGE
                      { 1, false, 0.70, 0.0015, 0.3, 2.2, 0.0 },    // HATS TIP
                      { 1, true, 0.97, 0.004, 0.5, 1.8, 0.02 },     // HATS EDGE
                      { 0, false, 0.78, 0.001, 0.3, 2.4, 0.0 },     // CHIME TIP
                      { 0, true, 0.97, 0.002, 0.4, 2.0, 0.0 } } }; // CHIME EDGE
    return stackPiece (s);
}();

// 9" 6" CHIME STACK and 10" 7" CHIME STACK (2026-12-13, approved by the owner from the project session's
// mockups CHIME_STACKS_mockup.png, option A: true size, as every preset; the reference's chime_stack):
// two chimes on one stand, the larger bell up ('cs_9', 'cs_10'), the smaller upside down on it
// ('cs_6', 'cs_7'), bell to bell, its centre a felt (kStackGap) above the larger one's. Every chime is
// PRIMAL STACK's 9" chime (kStackBellShape) with its profile's radii and heights x d / 9, at its true
// size, in colour B, seen from PRIMAL STACK's camera; its dents, edge lines and copperK as the 9" chime's.
// The smaller chime's bowl a touch lighter (its underside, as PRIMAL STACK's bell). The felt, washer and
// wing nut on the smaller chime hold it all.
constexpr double chimeHeight (double diameter) { return kStackBellHeight * diameter / 9.0; } // its centre height, inches
constexpr CymbalShape chimeStackChime (double diameter, bool flipped, double z)
{
    CymbalShape s {};
    s.R = diameter / 2.0;
    s.bell = kStackBellShape.bell;
    const double k = diameter / 9.0;
    s.numProfile = kStackBellShape.numProfile;
    for (int i = 0; i < s.numProfile; ++i)
        s.profile[(std::size_t) i] = { kStackBellShape.profile[(std::size_t) i].r * k, kStackBellShape.profile[(std::size_t) i].z * k };
    s.goldStep = kStackBellShape.goldStep;
    s.copper = { { { 0.0, 0.57, flipped ? 0.34 : 0.28 }, { 0.57, 1.0, 0.62 } } };
    s.numCopper = 2;
    s.copperK = kStackBellShape.copperK;
    s.edgeLines = kStackBellShape.edgeLines;
    s.numEdgeLines = kStackBellShape.numEdgeLines;
    s.dents = kStackBellShape.dents;
    s.inverted = flipped;
    s.z = z / s.R;
    return stackPiece (s);
}
// The larger chime: bell up, its rim at z 0.
constexpr CymbalShape chimeStackLarge (double diameter, const char* key)
{
    CymbalShape s = chimeStackChime (diameter, false, 0.0);
    s.key = key;
    return s;
}
// The smaller chime: the preset's shape, the larger chime under it, its rim at the larger chime's centre
// height, a felt and its own centre height (bell down); each row on its chime (0 this one,
// 1 the larger), TIP on the flange and EDGE at the edge, with PRIMAL STACK's CHIME TIP and CHIME EDGE
// wobble for the whole stack.
constexpr CymbalShape chimeStackSmall (double diameter, const CymbalShape& large, const char* key)
{
    const double largeDiameter = 2.0 * large.R;
    CymbalShape s = chimeStackChime (diameter, true, chimeHeight (largeDiameter) + kStackGap + chimeHeight (diameter));
    s.key = key;
    s.lower = { { &large } };
    s.numLower = 1;
    s.hasStackRows = true;
    s.stackRows = { { { 1, false, 0.78, 0.001, 0.3, 2.4, 0.0 },     // the larger chime's TIP
                      { 1, true, 0.97, 0.002, 0.4, 2.0, 0.0 },      // its EDGE
                      { 0, false, 0.78, 0.001, 0.3, 2.4, 0.0 },     // the smaller chime's TIP
                      { 0, true, 0.97, 0.002, 0.4, 2.0, 0.0 } } }; // its EDGE
    return s;
}

// SPLASHES (mockup, 2026-12-15, from the owner's photos of hand-hammered splashes): a large raw bell (matte,
// unlathed, a light grey-brown, to 0.40 R, a tall dome), a dark patina bow covered in dense small hammer
// marks out to the edge, no lathing, a slightly lighter thin edge. No makers' logos. True size (R / 12).
inline constexpr std::array<int, 3> kSplashCopper { { 0x9a, 0x80, 0x66 } }; // a warm grey-brown
constexpr CymbalShape splashShape (double diameter, const char* key, double bellK, double bowK)
{
    CymbalShape s {};
    s.key = key;
    s.R = diameter / 2.0;
    s.bell = 0.40;
    const double R = s.R;
    s.profile = { { { 0.0, 0.29 * R }, { 0.10 * R, 0.285 * R }, { 0.20 * R, 0.262 * R }, { 0.28 * R, 0.218 * R },
                    { 0.35 * R, 0.162 * R }, { 0.40 * R, 0.127 * R }, { 0.46 * R, 0.107 * R }, { 0.60 * R, 0.080 * R },
                    { 0.80 * R, 0.045 * R }, { R, 0.0 } } };
    s.numProfile = 10;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.0, 0.0 };
    s.zoneEdges = false;
    s.goldStep = 0.02;
    s.copper = { { { 0.0, 0.40, bellK }, { 0.40, 0.965, bowK }, { 0.965, 1.0, bowK * 1.5 } } };
    s.numCopper = 3;
    s.copperK = 0.35;
    s.hasEdgeLines = true;
    s.edgeLines = { { 0.40, 0.985 } };
    s.numEdgeLines = 2;
    s.photoLum = &kPaperThinPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.ringStep = 5;
    s.dents.depth = 1.4;
    s.dents.contrast = 8.0;
    s.dents.zones = { { { 0.08, 0.37, 24, 0.020, 0.030, 0.6, 0.95, 0.35 },
                        { 0.42, 0.955, 620, 0.022, 0.034, 0.55, 0.95, 1.0 } } };
    s.dents.numZones = 2;
    s.dents.linesFollowDents = true;
    s.hasCopperColour = true;
    s.copperColour = kSplashCopper;
    s.drawScale = kTrueSize (s.R);
    return s;
}
inline constexpr CymbalShape kSplash10Shape = splashShape (10.0, "splash_10", 0.80, 0.30);
inline constexpr CymbalShape kSplash8Shape = splashShape (8.0, "splash_8", 0.80, 0.30);
inline constexpr CymbalShape kSplash6Shape = splashShape (6.0, "splash_6", 0.80, 0.30);

inline constexpr CymbalShape kChimeStack9Shape = chimeStackLarge (9.0, "cs_9");
inline constexpr CymbalShape kChimeStack96Shape = chimeStackSmall (6.0, kChimeStack9Shape, "cs_6");
inline constexpr CymbalShape kChimeStack10Shape = chimeStackLarge (10.0, "cs_10");
inline constexpr CymbalShape kChimeStack107Shape = chimeStackSmall (7.0, kChimeStack10Shape, "cs_7");


// 18" CHINA LOW (MOCKUP C1, 2026-12-15): fully lathed in an even light gold; a short, squared-off bell sloping into the
// bow; a narrow profile, the bow lower over the lip than 22" SWISH's, the lip turned up to 0.58" at the rim; no rings.
inline constexpr CymbalShape kChina18LowShape = [] {
    CymbalShape s {};
    s.key = "china_18_low";
    s.R = 9.0;
    s.bell = 0.17;
    s.profile = { { { 0.0, 1.06 }, { 1.15, 1.05 }, { 1.30, 1.00 }, { 1.45, 0.89 }, { 1.65, 0.76 }, { 1.90, 0.66 },
                    { 2.25, 0.59 }, { 2.80, 0.53 }, { 4.50, 0.43 }, { 6.40, 0.30 }, { 7.30, 0.22 }, { 7.80, 0.20 },
                    { 8.30, 0.28 }, { 8.70, 0.42 }, { 9.00, 0.58 } } };
    s.numProfile = 15;
    s.hammer = Hammer::none;
    s.gold = { { { 0.0, 1.0, 1.0 } } };
    s.numGold = 1;
    s.zoneEdges = false;
    s.goldStep = 0.014;
    s.hasEdgeLines = true; // edge_lines []: no rings at all
    s.numEdgeLines = 0;
    s.photoLum = &kPaperThinPhotoLum;
    s.bellLine = false;
    s.dented = false;
    s.drawScale = kTrueSize (s.R);
    return s;
}();

// 20" HEAVY EARTH RIDE (2026-12-22, approved by the owner from the project session's mockups: bell profile 1, finish
// C3; docs/UI_SPEC.md, "20\" HEAVY EARTH RIDE"): a heavy 20" ride, raw: unlathed, no hammering, buried for its patina.
// A tall, smooth, rounded-conical bell (its edge at 2.85", 0.28 R) flaring into a heavy bow, umbrella-shaped (higher at
// the bell, curving down to the edge; profile U2, 2026-12-22); nine evenly spaced bow rings, the edge's thickness shown
// (edgeWall) and a thicker cross-section; the bronze mesh light brown with the original rose browns, a few darker oxide
// green patches (#4C6A52) and light mottling, the bell worn bright gold (RawFinish; mockup V3).
// 21" MEDIUM TURK RIDE (2026-12-30, approved by the owner from the project session's mockups, from his photo of the cymbal):
// unlathed, a dark copper patina mottled at random and hammered at random (dents of varied size and shape, a few slightly
// larger on the outer bow), three thin lathed bands (mid bow, outer bow, rim), the lower part of the bell lathed (fewer
// lathe lines) and its top unlathed and hammered. 20" HEAVY EARTH RIDE's profile, its radii x 1.05.
inline constexpr CymbalShape kMediumTurkRideShape = [] {
    CymbalShape s {};
    s.key = "medium_turk_ride_21";
    s.R = 10.5;
    s.bell = 0.28;
    s.profile = { { { 0.0, 1.55 }, { 0.53, 1.53 }, { 1.26, 1.41 }, { 1.89, 1.22 }, { 2.42, 1.01 }, { 2.78, 0.88 },
                    { 2.99, 0.84 }, { 3.36, 0.81 }, { 5.25, 0.72 }, { 7.35, 0.54 }, { 9.24, 0.28 }, { 10.5, 0.0 } } };
    s.numProfile = 12;
    s.hammer = Hammer::none;
    s.gold = { { { 0.125, 0.28, 1.0, 0.018 }, { 0.51, 0.53, 1.0 }, { 0.848, 0.862, 1.0 }, { 0.981, 1.0, 1.0 } } };
    s.numGold = 4;
    s.goldStep = 0.006;
    s.copper = { { { 0.0, 0.125 }, { 0.28, 0.51 }, { 0.53, 0.848 }, { 0.862, 0.981 } } };
    s.numCopper = 4;
    s.copperK = 0.7;
    s.goldLum = 1.0;
    s.bellLine = false;
    s.dented = true;
    s.dents.depth = 1.5;
    s.dents.contrast = 7.0;
    s.dents.ringStep = 5;
    s.dents.zones = { { { 0.56, 0.83, 32, 0.030, 0.042, 0.5, 0.95, 1.15 },    // a few slightly larger, placed first (outer bow)
                        { 0.035, 0.12, 34, 0.014, 0.027, 0.45, 0.95, 0.9 },    // the bell's top
                        { 0.29, 0.50, 210, 0.014, 0.038, 0.4, 0.95, 1.0 },     // the inner bow
                        { 0.535, 0.843, 400, 0.015, 0.033, 0.4, 0.95, 1.0 },   // the outer bow
                        { 0.866, 0.976, 150, 0.015, 0.032, 0.4, 0.9, 0.85 } } }; // near the rim
    s.dents.numZones = 5;
    s.dents.linesFollowDents = true;
    s.patinaMottle = 1.6;
    s.patinaFloor = 0.08;
    s.hardware = Hardware::rodSleeve; // every ride
    s.drawScale = kTrueSize (s.R);    // true size
    return s;
}();

// 24" MEDIUM SWISH (2027-01-01, approved by the owner from the project session's mockups, revision 3, drawn by the plugin's
// own code in a scratch build, from his photo of a hand-hammered swish): 18" CHINA LOW's colouring, lathed all over in an
// even light gold, no rings; 18" CHINA LOW's squared-off bell shape at 1.80" across (its own 1.53" x 1.176, heights too),
// its bow and flange 18" CHINA LOW's profile scaled to 24" (radii and heights x 4/3). Hand hammered, the lathe lines
// following the dents: dents of nearly one size and shape placed at random (more even than 21" MEDIUM TURK RIDE's, not in
// a spiral like 22" RAVEN MEDIUM-THIN RIDE's) on the bow and on the flange, a little smaller there; the bell unhammered,
// and a plain band about 1" wide (about 9.4-10.4") just inside where the flange turns up. The rod and sleeve, as 22" SWISH.
inline constexpr CymbalShape kMediumSwish24Shape = [] {
    CymbalShape s {};
    s.key = "medium_swish_24";
    s.R = 12.0;
    s.bell = 0.15;
    s.profile = { { { 0.0, 1.37 }, { 1.35, 1.36 }, { 1.53, 1.30 }, { 1.71, 1.17 }, { 1.94, 1.02 }, { 2.23, 0.90 },
                    { 2.65, 0.83 }, { 3.00, 0.79 }, { 6.00, 0.57 }, { 8.53, 0.40 }, { 9.73, 0.29 }, { 10.40, 0.27 },
                    { 11.07, 0.37 }, { 11.60, 0.56 }, { 12.00, 0.77 } } };
    s.numProfile = 15;
    s.hammer = Hammer::none;
    s.gold = { { { 0.0, 1.0, 1.0 } } };
    s.numGold = 1;
    s.zoneEdges = false;
    s.goldStep = 0.014;
    s.hasEdgeLines = true; // edge_lines []: no rings at all
    s.numEdgeLines = 0;
    s.photoLum = &kPaperThinPhotoLum;
    s.bellLine = false;
    s.dented = true;
    s.dents.depth = 1.5;
    s.dents.contrast = 6.5;
    s.dents.ringStep = 5;
    s.dents.zones = { { { 0.165, 0.50, 300, 0.018, 0.026, 0.6, 0.9, 1.0 },      // the inner bow (the bell unhammered)
                        { 0.50, 0.765, 440, 0.018, 0.026, 0.6, 0.9, 1.0 },     // the outer bow, to 9.2"
                        { 0.875, 0.985, 300, 0.015, 0.020, 0.6, 0.9, 0.9 } } }; // the flange (about 9.4-10.4" plain)
    s.dents.numZones = 3;
    s.dents.linesFollowDents = true;
    s.hardware = Hardware::rodSleeve; // as 22" SWISH
    s.drawScale = kTrueSize (s.R);    // true size
    return s;
}();

inline constexpr CymbalShape kHeavyEarthRideShape = [] {
    CymbalShape s {};
    s.key = "heavy_earth_ride";
    s.R = 10.0;
    s.bell = 0.28;
    s.profile = { { { 0.0, 1.60 }, { 0.5, 1.58 }, { 1.2, 1.46 }, { 1.8, 1.28 }, { 2.3, 1.08 }, { 2.65, 0.94 },
                    { 2.85, 0.90 }, { 3.2, 0.87 }, { 5.0, 0.79 }, { 7.0, 0.60 }, { 8.8, 0.32 }, { 10.0, 0.0 } } };
    s.numProfile = 12;
    s.hammer = Hammer::none;
    s.hammerZone = { 0.30, 0.935 };
    s.bellLine = false;
    s.hasCopperColour = true;
    s.copperColour = { { 76, 106, 82 } };
    s.raw = { true, 0.66, 0.85, 1.0, 0.3, 1.2, 0.04, 0.85, 1.2, 0.36 };
    s.bowRings = 9;
    s.edgeWall = 0.01;
    s.sectionThickness = 1.2;
    s.hardware = Hardware::rodSleeve; // every ride
    s.drawScale = kTrueSize (s.R);    // true size
    return s;
}();

} // namespace cymbalis::ui
