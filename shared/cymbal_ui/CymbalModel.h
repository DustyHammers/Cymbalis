#pragma once

// The wireframe cymbal's model (docs/UI_SPEC.md section 11; the approved reference is
// docs/ui/wireframe_reference.py): the mesh and surface lines of a preset's shape, the camera,
// the colours, and the motion of the cymbal after hits. Plain C++, no JUCE: CymbalView draws it
// with OpenGL, or still with JUCE's drawing where OpenGL is not available.
//
// Units: the cymbal's radius is 1 (heights too are fractions of R); the screen is in design
// units of the 1536 x 1024 artwork.

#include "CymbalShapes.h"

#include <array>
#include <cstdint>
#include <vector>

namespace cymbalis::ui::wire
{

constexpr int kSamples = 80;   // samples around each ring
constexpr int kSpokeStep = 2;  // a spoke on every second sample: 40 spokes
constexpr int kModes = 21;     // plate modes m = 0 .. 6, n = 0 .. 2
constexpr int kMaxHits = 16;
constexpr double kHitLifeMs = 6000.0; // a hit moves the cymbal for 6 s

// Mode k = 3 m + n, with z the n-th zero of J_m.
struct Mode
{
    int m, n;
    double z;
};
const std::array<Mode, kModes>& modes();

// J_m(x) as (1/pi) times the integral over 0 .. pi of cos(m t - x sin t), a 64-point midpoint sum.
double besselJ (int m, double x);

// The camera of the reference's project(): elevation 38 degrees, perspective distance 5 radii,
// and the shape's centre and scale (CymbalShape::cx, cy, scale: 787,400 and 345 design units per
// radius for the cymbals, 787,430 and 201.25 for the hi-hat).
struct Camera
{
    static constexpr double elevationDeg = 38.0;
    double cx = 787.0, cy = 400.0, scale = 345.0;
    double distance = 5.0; // the perspective distance, radii: 5 / CymbalShape::drawScale
    double sinE, cosE;
    Camera();
    explicit Camera (const CymbalShape& shape);
    // Screen position (design units) of the point X, Y, Z.
    void project (double X, double Y, double Z, double& sx, double& sy) const noexcept;
};

// Colours, RGB 0 .. 1.
struct Rgb
{
    float r, g, b;
};
namespace colour
{
constexpr Rgb roseDark { 0x70 / 255.0f, 0x4a / 255.0f, 0x3a / 255.0f };
constexpr Rgb roseLight { 0xde / 255.0f, 0xb0 / 255.0f, 0x96 / 255.0f };
constexpr Rgb lathe { 0xcd / 255.0f, 0xa0 / 255.0f, 0x6e / 255.0f };
constexpr Rgb gold { 0xec / 255.0f, 0xc8 / 255.0f, 0x8c / 255.0f };
constexpr Rgb hot { 0xff / 255.0f, 0xee / 255.0f, 0xd7 / 255.0f };
constexpr Rgb copper { 0xc4 / 255.0f, 0x6e / 255.0f, 0x42 / 255.0f };
constexpr Rgb flash { 0xff / 255.0f, 0xf5 / 255.0f, 0xe6 / 255.0f };
} // namespace colour

// What a line is made of at its radius (the reference's colour() zones, in its order): copper
// patina (SWISH, Cymbal2's copper_mask, over all else), a tint zone (gold metal, no lathe lines),
// a gold zone (gold lathing), a lathe zone, or plain bronze.
enum class Metal : std::uint8_t
{
    plain = 0,
    lathe = 1,
    gold = 2,
    tint = 3,
    copper = 4
};

// The colour of a line (the reference's colour(), and Cymbal2's dent light): the light from its
// shade (the normal against the light) and ytl (1 at the cymbal's top on screen, 0 at its
// bottom); its metal, `factor` being lum(r) x the zone's strength for gold, lum(r) for tint and
// copperK for copper (min (COPPER x copperK x (0.95 + 0.55 light), 1), replaces the bronze); the dent light factor
// `dent` (1: no dent); the glow g that mixes it toward HOT; and the shape's roseK (CymbalShape::roseK),
// which scales ROSE_DARK and ROSE_LIGHT wherever they are used.
// copperColour is the copper zones' colour: COPPER, or the shape's own (CymbalShape::copperColour, PRIMAL
// STACK's pieces; Geometry::copper).
Rgb bronze (double shade, double ytl, Metal metal, double factor, double dent = 1.0, double glow = 0.0, double roseK = 1.0,
            Rgb copperColour = colour::copper) noexcept;

enum class Zone : std::uint8_t
{
    bell,
    bow,
    edge,
    rim // a rim strike (20" THIN FLAT RIDE's RIM row, 2026-12-05): see makeHit and Frame::rimStrip
};

// A surface line vertex (pairs are segments). They follow the cymbal's tilt and spin, not its
// flex, at the profile's height + 0.0015 (with shape.dents.linesFollowDents plus the dent there,
// and they take the dent light: see lineDent). In the reference they are drawn in order into a
// layer of their own, each over those before it (where they cross, the later one shows).
enum class SurfaceKind : std::uint8_t
{
    hammer = 0,    // the surface colour x param (0.8; 1.0 for the spiral)
    lathe = 1,     // the surface colour x (0.30 + 0.25 ytl)
    groove = 2,    // GOLD x (0.30 + 0.32 ytl) x param (the groove's intensity); 2 units
    edge = 3,      // GOLD x (0.55 + 0.40 ytl) x param (the zone's strength); 2 units
    goldLathe = 4, // the surface colour x (0.50 + 0.35 ytl) x param (lum(r))
    goldLine = 5,  // GOLD x (0.50 + 0.35 ytl) x param (lum(r) x strength): the dented mesh's lathing
    copperGroove = 6 // a groove in a copper zone: COPPER x factor (copperK) x (0.45 + 0.35 ytl) x param; 2 units
};
struct SurfaceVertex
{
    float r, theta, z;
    float kind, param;
    float metal, factor; // the surface's Metal and factor there (see bronze)
    float width;         // design units: 1, or 2 for grooves and edge lines
    float dent = 1.0f;   // the dent light factor f there (1: none)
};

// A surface line segment's colour c on the dents (Cymbal2 with lines_follow_dents), f being its
// ends' average dent light factor: c + (HOT x 0.95 - c) x min (f - 1, 1) where f > 1, else c x f.
Rgb lineDent (Rgb c, double f) noexcept;

// Everything about a preset's cymbal that does not move: built once per preset.
class Geometry
{
public:
    explicit Geometry (const CymbalShape& shape);

    const CymbalShape& shape;
    double bell;
    Camera camera; // the shape's
    // Its copper zones' colour (see bronze): COPPER, or the shape's own where it has one.
    Rgb copper;
    // 1, or -1 for a cymbal bell down (CymbalShape::inverted): its heights and dents mirrored.
    double zSign = 1.0;

    // The profile's height at radius fraction r (clipped to 0 .. 1): PCHIP through the points,
    // and its slope.
    double height (double r) const noexcept;
    double slope (double r) const noexcept;
    // The smooth surface as drawn, zSign x height (r).
    double restHeight (double r) const noexcept { return zSign * height (r); }
    // The surface at rest at radius r and angle theta, with the dented mesh's dents there (the
    // same dents as its vertices; none on a smooth mesh): zSign x (height (r) + the dents). For
    // drawing pieces that lie on the surface (the sizzle chain, ChainDrawing.h).
    double surfaceHeight (double r, double theta) const noexcept;
    // The photo's brightness at r (the reference's lum(): the table smoothed, divided by its 98th
    // percentile over entries 5 .. 79, raised to shape.lumGamma, clipped to 0.3 .. 1.15); 1
    // without a table.
    double lum (double r) const noexcept;
    // The metal at r, and its factor (see bronze).
    Metal metalAt (double r, double& factor) const noexcept;

    // The mesh: its vertices (radius, angle, rest height: the profile's, plus the dents; the
    // dent light factor f), and its line segments as vertex index pairs, the 1-unit lines first,
    // then the 2-unit lines (the rim, and the bell ring where shape.bellLine). Each segment's
    // metal and factor at its first and second end (segmentMetal[4 k ..]).
    std::vector<double> vertexR, vertexTheta, vertexZ;
    std::vector<float> vertexDent;
    int numVertices() const noexcept { return (int) vertexR.size(); }
    std::vector<std::uint32_t> lineIndices;
    int numThinIndices = 0;
    // The rim's vertices in order around (the hi-hat's top cymbal hides the bottom one inside it).
    std::vector<std::uint32_t> rimVertices;
    std::vector<float> segmentMetal;
    // How a segment is coloured: from its ends' averaged light at its middle's metal (the
    // reference's Cymbal), or as the average of its two ends' colours (Cymbal2, dented).
    bool perVertexColour = false;

    // The ring mesh (not dented): rings x kSamples vertices, vertex i * kSamples + j at rings[i],
    // 2 pi j / kSamples.
    std::vector<double> rings;
    int numRings = 0;
    int bellRing = 0; // the ring nearest the bell radius
    // The edge's wall (CymbalShape::edgeWall): the last ring, at the rim's radius and edgeWall below it, its slopes the
    // rim's; -1: none, the last ring is the rim.
    int wallRing = -1;
    std::vector<double> ringHeight; // the profile's height at each ring
    std::vector<double> ringStiff;  // how much each ring flexes: clip((r - (bell - 0.1)) / 0.15, 0.12, 1)

    // The dented mesh (shape.dented): a fine grid of shape.dents.radial radii from 0.02 to 1 by
    // shape.dents.around angles; each vertex is one of its samples (vertexFine: radial index,
    // angle index), only those the simplified lines keep.
    std::vector<double> fineR;
    std::vector<double> fineStiff, fineStiffSlope, fineSlope; // stiffness, its slope, the profile's slope
    std::vector<std::uint16_t> vertexRadial, vertexAngle;
    int numDents = 0;
    int segmentsBeforeSimplifying = 0;
    double buildMs = 0.0; // how long this geometry took to build, milliseconds

    // Surface lines as vertex pairs, in the reference's drawing order (each over those before it):
    // the hammer marks, grooves, edge lines, fine lathe and gold lathing (_build_texture); on the
    // dented mesh grooves, fine lathe, gold lathing and edge lines (Cymbal2._lines), all over the
    // mesh there.
    std::vector<SurfaceVertex> surface;

    // Per mode: its normalisation (the largest |J_m(z r)| for r in 0 .. 1), and J_m(z r) / that
    // at every ring (radial[k * numRings + i]); for the dented mesh at every fine radius, with
    // its slope along r (fineRadial, fineRadialSlope[k * fineR.size() + i]).
    std::array<double, kModes> norm {};
    std::vector<float> radial, fineRadial, fineRadialSlope;
    // cos and sin of m theta_j for m = 0 .. 6 and the samples around (kSamples, or
    // shape.dents.around when dented): cosM[m * around + j].
    std::vector<float> cosM, sinM;
    int around = kSamples;

private:
    std::vector<double> px, py, pd; // PCHIP knots (r / R, z / R) and slopes
    // The dented mesh's dents (centre x, y; axes a along and b across; rotation; depth, with
    // Dents::depth), for surfaceHeight.
    struct DentShape
    {
        double x, y, a, b, rot, depth;
    };
    std::vector<DentShape> dentShapes;
    std::array<double, 200> lumTable {};
    bool hasLum = false;
    // The dented mesh's dents and dent light factor at rest on the whole fine grid (radial i x
    // around j), for surface lines that follow the dents; freed once those are built.
    std::vector<double> gridDz, gridDent;
    void buildLum();
    void buildMesh();
    void buildDentedMesh();
    void buildSurface();
    void followDents (const SurfaceVertex& ring);
    void buildModes();
    double strengthAt (double r) const noexcept;
};

// The wobble a hit gives the cymbal (the reference's MOT): the tilt's amplitude, its settling time tau
// (s), its sway frequency (Hz) and the spin (degrees), each times the velocity.
struct Motion
{
    double amplitude, tau, frequency, spin;
};

// A strike, as the cymbal shows it.
struct Hit
{
    double startMs = 0.0;
    float velocity = 0.0f; // engine velocity 0 .. 1
    bool shoulder = false;
    Zone zone = Zone::bow;
    float angle = 0.0f;  // radians, clockwise on screen from 3 o'clock (the reference's 45 degrees +- 12)
    float radius = 0.0f; // fraction of R, of its piece's
    std::array<float, kModes> weight {}; // each mode's share, the largest 1
    // 2026-12-12 (PRIMAL STACK): the piece it strikes (0: the shape itself; k: its lower[k - 1]), which
    // alone it flexes and flashes on (evaluate); and, where ownMotion, the wobble it gives the whole
    // stack (CymbalShape::stackRows) in place of its zone's. 0 and its zone's on every other preset.
    std::uint8_t piece = 0;
    bool ownMotion = false;
    Motion motion {};
};

// Radius fraction of a strike position p (0 edge, 0.5 bow, 1 bell; UI_SPEC section 10):
// 1.0 -> 0.6 bell, 0.5 -> (bell + 0.95) / 2, 0.0 -> 0.97, linear between them.
double radiusFraction (double position, double bell) noexcept;

// A rim strike's flex (the reference's RIM_FLEX_R, RIM_FLEX): an edge hit's weights taken at this
// radius (every mode is zero at r = 1.0), times this.
constexpr double kRimFlexRadius = 0.975;
constexpr double kRimFlex = 0.3;

// A hit at position p, velocity v and angle (radians), its zone and mode weights (set_hits). A rim
// strike (`rim`) ignores the position: zone rim, radius 1.0, the edge preference's weights at
// kRimFlexRadius, each times kRimFlex.
Hit makeHit (const Geometry& g, double startMs, double position, double velocity, bool shoulder, double angle,
             bool rim = false);
// A hit on a stack's piece g (2026-12-12, PRIMAL STACK; the reference's stack_draw): at `radius` (a
// fraction of the piece's R) as an edge or a bow hit (the zone's preference and flex), its weights as
// makeHit's; then the caller sets its piece and its own wobble.
Hit makeHitAt (const Geometry& g, double startMs, double radius, bool edge, double velocity, bool shoulder, double angle);

// The flash duration of a hit, T = 0.25 + 0.25 v seconds.
inline double flashSeconds (double velocity) noexcept { return 0.25 + 0.25 * velocity; }

// The flash's shape, as the reference draws it: a filled disc of its radius blurred with a
// Gaussian of sigma 0.6 x the radius (0.75 at the centre, nothing left by 3 radii). As sigma
// follows the radius, the shape is the same at every radius: its brightness at u / 16 radii
// from the centre, u = 0 .. 48.
constexpr int kFlashProfileSize = 49;
const std::array<float, kFlashProfileSize>& flashProfile();

// A rim strike's flash (the reference's rim_flash): no round flash; the outermost rim lights in an
// arc of +-40 degrees around where it struck (kRimArcPoints angles), at the cymbal's rest position:
// along r = 1.0 (3 units wide) and r = 0.992 (2 units wide, at 0.45), each at
// exp(-(dtheta / 11 deg)^2 / 2) of the flash colour, drawn at 0.8 with its Gaussian blur (sigma 3
// units) added at 1.6, the whole x (0.4 + 0.6 v) (1 - age / T)^2.
//
// It is drawn as a strip on screen along the r = 1.0 curve, kRimStripHalf units either side of it:
// per angle two vertices (across -kRimStripHalf, then +kRimStripHalf), each of kRimVertexFloats
// floats: x, y (design units), across (design units from the r = 1.0 curve, along its normal on
// screen), the r = 0.992 curve's offset on that normal (design units), and the brightness there
// (the intensity x exp(...)). The fragment shader makes the two lines and their blur from these.
constexpr int kRimArcPoints = 121;
constexpr double kRimArcSpanDeg = 40.0, kRimArcSigmaDeg = 11.0;
constexpr double kRimInnerRadius = 0.992, kRimInnerWeight = 0.45;
constexpr double kRimOuterWidth = 3.0, kRimInnerWidth = 2.0, kRimBlurSigma = 3.0; // design units
constexpr double kRimLineGain = 0.8, kRimBlurGain = 1.6;
constexpr double kRimStripHalf = 16.0; // design units: past 4 blur sigmas beyond either line
constexpr int kRimVertexFloats = 5;
constexpr int kRimStripVertices = 2 * kRimArcPoints;
constexpr int kRimStripFloats = kRimStripVertices * kRimVertexFloats;

// The cymbal at one moment: per mesh vertex its height (rest height and flex), the slope of the
// smooth surface (profile and flex, no dents) along the radius and around (1/r d/dtheta) and its
// glow; the tilt and spin; the top and bottom of the cymbal on screen; and the flashes (round, or a
// rim strike's arc).
struct Frame
{
    std::vector<float> height, dzr, dzt, glow;
    std::vector<float> coef; // the dented mesh's flex per radius and m (scratch)
    double tiltX = 0.0, tiltY = 0.0, spinDeg = 0.0;
    // A vertical offset of the whole cymbal, fractions of R (the hi-hat's top cymbal, raised by
    // the pedal's opening). Set by the caller; evaluate keeps it.
    double lift = 0.0;
    // The share of the hits' wobble (tilt and spin) the cymbal shows: 1, or on the hi-hat's top
    // cymbal 0.15 + 0.85 o with o the pedal's opening at this frame. Set by the caller; evaluate
    // keeps it.
    double wobble = 1.0;
    double yTop = 0.0, yBottom = 1.0;
    struct Flash
    {
        float x, y;      // design units
        float radius;    // design units
        float intensity; // 0 .. 1, times the flash colour
    };
    std::array<Flash, kMaxHits> flashes {};
    int numFlashes = 0;
    // The rim strikes' flashes (see kRimArcPoints): numRimArcs strips of kRimStripFloats floats
    // each, sized for kMaxHits by resize.
    std::vector<float> rimStrip;
    int numRimArcs = 0;
    bool moving = false; // some hit is younger than kHitLifeMs

    void resize (const Geometry& g);
};

// Evaluates the cymbal at nowMs with the hits (modal, wobble and flashes of the reference).
// `scratch` holds the flex; it and `out` are sized by Frame::resize first, so this allocates
// nothing. On a stack of pieces (PRIMAL STACK) g is piece `piece` (Hit::piece): only that piece's
// hits flex and flash it, and every hit wobbles it (one wobble for the whole stack).
void evaluate (const Geometry& g, const Hit* hits, int numHits, double nowMs, Frame& out,
               std::vector<float>& scratch, int piece = 0) noexcept;

// The light per vertex (the reference's shade, of the smooth surface), from the frame's slopes
// and tilt: used by the still drawing; the OpenGL path does the same in its vertex shader.
double shadeAt (const Geometry& g, const Frame& f, int vertex) noexcept;
// Screen position of mesh vertex `vertex`, with the frame's tilt and spin.
void projectVertex (const Geometry& g, const Frame& f, const Camera& cam, int vertex, double& sx, double& sy) noexcept;
// The colour of mesh segment `k` (the vertex pair lineIndices[2k], [2k + 1]), given each end's
// shade and ytl.
Rgb segmentColour (const Geometry& g, const Frame& f, int k, double shadeA, double ytlA, double shadeB, double ytlB) noexcept;
// Screen position of a surface vertex, with the frame's tilt and spin.
void projectSurface (const SurfaceVertex& v, const Frame& f, const Camera& cam, double& sx, double& sy) noexcept;
// The colour of a surface vertex at ytl, on a shape whose rose bronze is scaled by roseK
// (CymbalShape::roseK) and whose copper is copperColour (Geometry::copper).
Rgb surfaceColour (const SurfaceVertex& v, double ytl, double roseK, Rgb copperColour = colour::copper) noexcept;

//==============================================================================
// The hi-hat (the reference's hihat_draw, UI_SPEC section 11): its top cymbal rises with the
// pedal's smoothed opening o, by o x 0.7" (kHiHatMaxGap R); the bottom cymbal stays. The clutch and
// rod sit on the top cymbal's axis, above its bell top zb (its height at the centre, raised with
// it), and rise with it.
constexpr double kHiHatMaxGap = 0.7 / 7.0;
// The hats closed: the bottom cymbal sits this far under the top one's rest (0.15" on 14" hats, in the hats' radii),
// so its edge still shows under the top cymbal's; the top cymbal rises by kHiHatMaxGap from its rest (the owner,
// 2027-01-01, from renders at 0, 0.15" and 0.3"; until then both rims met and the top hid the bottom when closed).
constexpr double kHiHatClosedGap = 0.15 / 7.0;

// A line of the clutch or rod, its ends in the cymbal's frame (z above zb), its colour and width
// (design units).
struct HardwareLine
{
    double x0, y0, z0, x1, y1, z1;
    Rgb colour;
    float width;
};
// A solid part, a vertical cylinder on the axis from z0 to z1 above zb: the cymbal lines behind
// its silhouette are cleared.
struct HardwareSolid
{
    double z0, z1, r;
};
struct HiHatHardware
{
    std::vector<HardwareLine> lines;     // the rod, the upper felt, the clutch body, the top nut, the locking screw
    std::array<HardwareSolid, 4> solids; // the felt, the body, the nut, the rod
};
const HiHatHardware& hiHatHardware();

// A point of the clutch or rod (x, y, z above zb) on screen, with the top cymbal's frame: its spin
// and tilt (the clutch and rod tilt and spin with the top cymbal; zb includes the lift).
void projectHardware (const Camera& cam, const Frame& top, double zb, double x, double y, double z, double& sx, double& sy) noexcept;
// A solid's silhouette on screen (design units): the convex hull of its end circles (49 points
// each, the reference's sil_cyl), its points in order around, the solid standing on zb, with the
// top cymbal's spin and tilt.
void silhouette (const Camera& cam, const Frame& top, const HardwareSolid& s, double zb, std::vector<std::array<float, 2>>& hull);

} // namespace cymbalis::ui::wire
