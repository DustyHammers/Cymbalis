#include "CymbalView.h"
#include "SlotTable.h"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace cymbalis::ui
{

using namespace juce::gl;

std::atomic<bool> CymbalView::openGLAllowed { true };

namespace
{
constexpr double kPi = 3.14159265358979323846;
constexpr float kGlowHalf = 9.0f;          // the glow's half width: 3 sigma, sigma 3 design units
constexpr float kGlowPerUnit = 0.0665f;    // its peak per unit of line width: 0.5 / (3 sqrt (2 pi))
constexpr double kStartTimeoutMs = 3000.0; // no OpenGL context started by then: the still drawing
constexpr int kTexWidth = 256;             // the mesh's vertex textures: vertex k at (k % 256, k / 256)

juce::String vec3Of (wire::Rgb c)
{
    return "vec3 (" + juce::String (c.r, 6) + ", " + juce::String (c.g, 6) + ", " + juce::String (c.b, 6) + ")";
}

// The colours and the reference's colour() (wire::bronze), for the shaders.
juce::String bronzeGlsl()
{
    using namespace wire::colour;
    return "const vec3 kDark = " + vec3Of (roseDark) + ", kLight = " + vec3Of (roseLight) + ", kLathe = " + vec3Of (lathe)
           + ", kGold = " + vec3Of (gold) + ", kCopper = " + vec3Of (copper) + ", kHot = " + vec3Of (hot) + ";\n"
           + R"(// The rose bronze's two ends scaled by the cymbal's roseK (CymbalShape::roseK; 1 but on NOVA RIDE):
// kDark + (kLight - kDark) p and kLight x 1.15 times uRoseK, the same as both ends times uRoseK, so
// that with uRoseK 1 every other preset's arithmetic is as before, times an exact 1.
uniform float uRoseK;
// The copper zones' colour: kCopper, or with uOwnCopper the shape's own, uCopper (PRIMAL STACK's
// pieces, wire::Geometry::copper). Chosen, not mixed: every other preset's arithmetic is as before.
uniform vec3 uCopper;
uniform float uOwnCopper;
vec3 copperColour() { return uOwnCopper > 0.5 ? uCopper : kCopper; }
// metal: 0 plain, 1 lathe, 2 gold, 3 tint, 4 copper (wire::Metal); dent: the dent light factor
vec3 bronze (float shade, float ytl, float metal, float factor, float dent, float glow)
{
    float light = clamp (((shade - 0.86) / 0.14) * 0.8 + 0.2 * ytl, 0.0, 1.0);
    vec3 c = (kDark + (kLight - kDark) * pow (0.25 + 0.75 * light, 1.4)) * uRoseK;
    if (metal > 3.5)
        c = min (copperColour() * factor * (0.95 + 0.55 * light), vec3 (1.0));
    else if (metal > 2.5)
        c = c * 0.15 + kGold * (0.62 + 0.38 * light) * factor;
    else if (metal > 1.5)
        c = c * 0.25 + kGold * (0.42 + 0.48 * light) * factor;
    else if (metal > 0.5)
        c = c * 0.55 + kLathe * (0.30 + 0.35 * light);
    c = dent > 1.0 ? c + (kLight * 1.15 * uRoseK - c) * min (dent - 1.0, 1.0) : c * dent;
    return c + (kHot - c) * glow;
}
)";
}

// The camera and the tilt and spin: a point at radius r, angle theta and height z, to design
// units on screen.
const char* const kProjectGlsl = R"(uniform vec2 uTilt;    // the wobble's tilt, Z -= 2.2 (X T0 + Y T1)
uniform float uSpin;   // radians
uniform float uLift;   // the cymbal raised by this (the hi-hat's top cymbal, with the pedal)
uniform vec3 uCam;     // sin and cos of the elevation, the perspective distance
uniform vec3 uCentre;  // the cymbal's centre on screen and its scale, design units
uniform vec2 uOrigin;  // this view's top-left, design units
uniform float uPx;     // pixels per design unit
uniform vec2 uY;       // the cymbal's top and bottom on screen, design units
vec2 project (float r, float theta, float z)
{
    float phi = theta + uSpin;
    float X = r * cos (phi), Y = r * sin (phi);
    float Z = z + uLift - 2.2 * (X * uTilt.x + Y * uTilt.y);
    float yv = Y * uCam.x - Z * uCam.y, zv = Y * uCam.y + Z * uCam.x;
    return uCentre.xy + uCentre.z * vec2 (X, yv) * (uCam.z / (uCam.z - zv));
}
float topToBottom (float sy) { return 1.0 - (sy - uY.x) / max (uY.y - uY.x, 1.0); }
)";

// A line segment as a quad in pixels, built in the vertex shader (no geometry shader): each
// segment is 4 vertices, each knowing both ends; `aCorner` is (0 at the first end or 1 at the
// second, -1 or 1 across). The quad reaches `across` either side of the line and `beyond` past
// its ends (so that the joints of a ring close).
const char* const kQuadGlsl = R"(uniform vec2 uViewPx;
in vec2 aCorner;
out vec3 vColour;
out float vAcross;
vec4 quadCorner (vec2 a, vec2 b, float across, float beyond)
{
    vec2 d = b - a;
    float len = length (d);
    vec2 dir = len > 1.0e-4 ? d / len : vec2 (1.0, 0.0);
    vec2 n = vec2 (-dir.y, dir.x) * across, e = dir * beyond;
    vec2 q = (aCorner.x < 0.5 ? a - e : b + e) + n * aCorner.y;
    vAcross = aCorner.y;
    return vec4 (q.x / uViewPx.x * 2.0 - 1.0, 1.0 - q.y / uViewPx.y * 2.0, 0.0, 1.0);
}
)";

// The mesh: each segment's ends are mesh vertices, read by index from two textures: uStatic
// (radius, angle, dent light factor) and uState (per frame: height, the smooth surface's slopes
// along and around, glow). Its colour from its ends' averaged light at its middle's metal (the
// reference's col()), or, with uPerVertex, the average of its ends' colours (the dented mesh).
// aMetal: each end's metal and factor. With uGlowGain above 0 it draws the segment's glow
// instead, only where the line is brighter than 150/255.
const char* const kMeshVertex = R"(in vec2 aEnds; // the ends' mesh vertex indices
in vec4 aMetal;
uniform sampler2D uStatic;
uniform sampler2D uState;
uniform float uPerVertex;
uniform float uGlowGain;
uniform float uHalf; // pixels either side of the line
uniform float uCap;  // pixels past its ends
struct End
{
    vec2 p;
    float shade, sy, glow, dent;
};
End meshEnd (float index)
{
    int k = int (index + 0.5);
    ivec2 at = ivec2 (k % kTexWidth, k / kTexWidth);
    vec4 v = texelFetch (uStatic, at, 0), s = texelFetch (uState, at, 0);
    float th = v.y, phi = th + uSpin;
    End e;
    vec2 q = project (v.x, th, s.x);
    // The normal from the height field, with the tilt's slope (the reference's shade).
    float dzr = s.y - 2.2 * (cos (phi) * uTilt.x + sin (phi) * uTilt.y);
    float dzt = s.z - 2.2 * (-sin (phi) * uTilt.x + cos (phi) * uTilt.y);
    float ny = -(dzr * sin (th) + dzt * cos (th));
    e.shade = clamp ((ny * -0.55 + 0.83) / sqrt (dzr * dzr + dzt * dzt + 1.0), 0.0, 1.0);
    e.p = (q - uOrigin) * uPx;
    e.sy = q.y;
    e.glow = s.w;
    e.dent = v.z;
    return e;
}
void main()
{
    End a = meshEnd (aEnds.x), b = meshEnd (aEnds.y);
    vec3 c;
    if (uPerVertex > 0.5)
        c = 0.5 * (bronze (a.shade, topToBottom (a.sy), aMetal.x, aMetal.y, a.dent, a.glow)
                   + bronze (b.shade, topToBottom (b.sy), aMetal.z, aMetal.w, b.dent, b.glow));
    else
        c = bronze (0.5 * (a.shade + b.shade), topToBottom (0.5 * (a.sy + b.sy)), aMetal.x, aMetal.y, 0.5 * (a.dent + b.dent),
                    0.5 * (a.glow + b.glow));
    if (uGlowGain > 0.0)
    {
        if (max (c.r, max (c.g, c.b)) <= 150.0 / 255.0)
        {
            vColour = vec3 (0.0);
            vAcross = 0.0;
            gl_Position = vec4 (2.0, 2.0, 2.0, 1.0); // outside: nothing drawn
            return;
        }
        c *= uGlowGain;
    }
    vColour = c;
    gl_Position = quadCorner (a.p, b.p, uHalf, uCap);
}
)";

// The surface lines: each segment's ends (radius, angle, height: the profile's, no flex; on
// SWISH with the dents) and its kind (wire::SurfaceKind), colour from the ends' average, then
// the dent light (wire::lineDent) from the ends' average dent light factor.
const char* const kSurfaceVertex = R"(in vec3 aA;
in vec3 aB;
in vec4 aKind;  // kind, its factor, the surface's metal and factor there
in vec2 aWidth; // design units; the dent light factor
vec3 colourAt (vec3 e, out vec2 p)
{
    vec2 s = project (e.x, e.y, e.z);
    float ytl = topToBottom (s.y);
    p = (s - uOrigin) * uPx;
    vec3 surface = bronze (0.9, ytl, aKind.z, aKind.w, 1.0, 0.0);
    if (aKind.x < 0.5)
        return surface * aKind.y; // hammer marks
    if (aKind.x < 1.5)
        return surface * (0.30 + 0.25 * ytl); // fine lathe
    if (aKind.x < 2.5)
        return kGold * (0.30 + 0.32 * ytl) * aKind.y; // bell grooves
    if (aKind.x < 3.5)
        return kGold * (0.55 + 0.40 * ytl) * aKind.y; // edge lines
    if (aKind.x < 4.5)
        return surface * (0.50 + 0.35 * ytl) * aKind.y; // gold lathing
    if (aKind.x < 5.5)
        return kGold * (0.50 + 0.35 * ytl) * aKind.y;   // the dented mesh's gold lathing
    return copperColour() * aKind.w * (0.45 + 0.35 * ytl) * aKind.y; // grooves in a copper zone (copperK)
}
void main()
{
    vec2 pa, pb;
    vec3 ca = colourAt (aA, pa), cb = colourAt (aB, pb), c = 0.5 * (ca + cb);
    float f = aWidth.y;
    vColour = f > 1.0 ? c + (kHot * 0.95 - c) * min (f - 1.0, 1.0) : c * f;
    gl_Position = quadCorner (pa, pb, 0.5 * aWidth.x * uPx, 0.5 * aWidth.x * uPx);
}
)";

// A line, or its glow: Gaussian across, sigma a third of the half width.
const char* const kLineFragment = R"(in vec3 vColour;
in float vAcross;
uniform float uGlowGain;
out vec4 fragColour;
void main()
{
    float k = uGlowGain > 0.0 ? exp (-4.5 * vAcross * vAcross) : 1.0;
    fragColour = vec4 (vColour * k, 1.0);
}
)";

// A texture over the whole view: the background (its top row first), or the lines' layer (an
// OpenGL framebuffer's, bottom row first: uFlip).
const char* const kBackgroundVertex = R"(in vec2 aPos; // 0 .. 1 from the top-left
uniform float uFlip;
out vec2 vUv;
void main()
{
    vUv = vec2 (aPos.x, uFlip > 0.5 ? 1.0 - aPos.y : aPos.y);
    gl_Position = vec4 (aPos.x * 2.0 - 1.0, 1.0 - aPos.y * 2.0, 0.0, 1.0);
}
)";
const char* const kBackgroundFragment = R"(in vec2 vUv;
uniform sampler2D uTexture;
out vec4 fragColour;
void main()
{
    fragColour = vec4 (texture (uTexture, vUv).rgb, 1.0);
}
)";

// The hi-hat's clutch and rod: lines whose ends are already on screen (design units), each with
// its colour and width.
const char* const kFlatVertex = R"(in vec2 aA;
in vec2 aB;
in vec4 aColour; // rgb, width in design units
uniform vec2 uOrigin;
uniform float uPx;
void main()
{
    vColour = aColour.rgb;
    gl_Position = quadCorner ((aA - uOrigin) * uPx, (aB - uOrigin) * uPx, 0.5 * aColour.w * uPx, 0.5 * aColour.w * uPx);
}
)";

// The hardware on the bell (wire::CymbalHardware: the felt stack or the rod and sleeve): lines in
// the cymbal's frame,
// each end's radius, angle and height, projected with the cymbal's tilt and spin; each with its
// colour and width.
const char* const kHardwareVertex = R"(in vec3 aA;
in vec3 aB;
in vec4 aColour; // rgb, width in design units
void main()
{
    vColour = aColour.rgb;
    vec2 a = (project (aA.x, aA.y, aA.z) - uOrigin) * uPx, b = (project (aB.x, aB.y, aB.z) - uOrigin) * uPx;
    gl_Position = quadCorner (a, b, 0.5 * aColour.w * uPx, 0.5 * aColour.w * uPx);
}
)";

// The sizzle chain (wire::ChainDrawing): each bead's centre at rest in the cymbal's frame (radius,
// angle, height) and its index; per frame only its lift up off the surface (uLifts). bead() gives
// its centre on screen and its radius there (design units), as project().
juce::String chainGlsl()
{
    return "uniform float uLifts[" + juce::String (wire::kMaxChainBeads) + "];\n" + R"(uniform float uBeadR; // the beads' radius, R
vec3 bead (vec4 b)
{
    float phi = b.y + uSpin;
    float X = b.x * cos (phi), Y = b.x * sin (phi);
    float Z = b.z + uLifts[int (b.w + 0.5)] + uLift - 2.2 * (X * uTilt.x + Y * uTilt.y);
    float yv = Y * uCam.x - Z * uCam.y, zv = Y * uCam.y + Z * uCam.x;
    float k = uCam.z / (uCam.z - zv);
    return vec3 (uCentre.xy + uCentre.z * vec2 (X, yv) * k, uCentre.z * uBeadR * k);
}
)";
}
// The chain's link wire: a line from each bead's centre to the next one's, 1 unit wide.
const char* const kChainLinkVertex = R"(in vec4 aA;
in vec4 aB;
uniform vec3 uColour;
void main()
{
    vColour = uColour;
    gl_Position = quadCorner ((bead (aA).xy - uOrigin) * uPx, (bead (aB).xy - uOrigin) * uPx, 0.5 * uPx, 0.5 * uPx);
}
)";
// A bead's outline: a circle at its radius, 1 unit wide, as line segments between the angles in
// aAngles.
const char* const kChainRingVertex = R"(in vec4 aBead;
in vec2 aAngles;
uniform vec3 uColour;
void main()
{
    vColour = uColour;
    vec3 c = bead (aBead);
    vec2 a = c.xy + c.z * vec2 (cos (aAngles.x), sin (aAngles.x)), b = c.xy + c.z * vec2 (cos (aAngles.y), sin (aAngles.y));
    gl_Position = quadCorner ((a - uOrigin) * uPx, (b - uOrigin) * uPx, 0.5 * uPx, 0.5 * uPx);
}
)";
// A bead's disc (what hides the lines behind it: its radius + uPad) or its highlight dot, as
// triangles: each point at aShape.zw bead radii from the centre plus aShape.y x (radius + uPad)
// toward the angle aShape.x. Drawn as the fill polygons are (kFillFragment): in one colour, or the
// texture under it.
const char* const kChainFillVertex = R"(in vec4 aBead;
in vec4 aShape;
uniform float uPad;
uniform vec2 uViewPx;
uniform float uFlip;
out vec2 vUv;
void main()
{
    vec3 c = bead (aBead);
    vec2 p = c.xy + c.z * aShape.zw + (c.z + uPad) * aShape.y * vec2 (cos (aShape.x), sin (aShape.x));
    vec2 q = (p - uOrigin) * uPx;
    vUv = q / uViewPx;
    if (uFlip > 0.5)
        vUv.y = 1.0 - vUv.y;
    gl_Position = vec4 (q.x / uViewPx.x * 2.0 - 1.0, 1.0 - q.y / uViewPx.y * 2.0, 0.0, 1.0);
}
)";

// A polygon on screen (design units), as a triangle fan: in one colour, or with uUseTexture the
// texture under it (the view's background, its top row first; with uFlip a layer's, bottom row
// first).
const char* const kFillVertex = R"(in vec2 aPos;
uniform vec2 uOrigin;
uniform float uPx;
uniform vec2 uViewPx;
uniform float uFlip;
out vec2 vUv;
void main()
{
    vec2 q = (aPos - uOrigin) * uPx;
    vUv = q / uViewPx;
    if (uFlip > 0.5)
        vUv.y = 1.0 - vUv.y;
    gl_Position = vec4 (q.x / uViewPx.x * 2.0 - 1.0, 1.0 - q.y / uViewPx.y * 2.0, 0.0, 1.0);
}
)";
const char* const kFillFragment = R"(in vec2 vUv;
uniform vec3 uColour;
uniform float uUseTexture;
uniform sampler2D uTexture;
out vec4 fragColour;
void main()
{
    fragColour = vec4 (uUseTexture > 0.5 ? texture (uTexture, vUv).rgb : uColour, 1.0);
}
)";

// A flash: the disc blurred (wire::flashProfile), drawn out to 3 radii.
const char* const kFlashVertex = R"(in vec2 aPos; // -1 .. 1
uniform vec2 uCentrePx;
uniform float uExtentPx;
uniform vec2 uViewPx;
out vec2 vLocal;
void main()
{
    vLocal = aPos;
    vec2 q = uCentrePx + aPos * uExtentPx;
    gl_Position = vec4 (q.x / uViewPx.x * 2.0 - 1.0, 1.0 - q.y / uViewPx.y * 2.0, 0.0, 1.0);
}
)";
const char* const kFlashFragment = R"(in vec2 vLocal;
uniform vec3 uColour;
uniform float uProfile[49]; // at 0, 1/16 .. 3 radii
out vec4 fragColour;
void main()
{
    float x = 48.0 * length (vLocal);
    int i = int (x);
    float k = i < 48 ? mix (uProfile[i], uProfile[i + 1], x - float (i)) : 0.0;
    fragColour = vec4 (uColour * k, 1.0);
}
)";

// A rim strike's flash (wire::Frame::rimStrip): a strip on screen along the rim, each vertex its
// position (design units) and aLine: across (design units from the r = 1.0 curve, along its
// normal), the r = 0.992 curve's offset on that normal, and the brightness.
const char* const kRimVertex = R"(in vec2 aPos;
in vec3 aLine;
uniform vec2 uOrigin;
uniform float uPx;
uniform vec2 uViewPx;
out vec3 vLine;
void main()
{
    vLine = aLine;
    vec2 q = (aPos - uOrigin) * uPx;
    gl_Position = vec4 (q.x / uViewPx.x * 2.0 - 1.0, 1.0 - q.y / uViewPx.y * 2.0, 0.0, 1.0);
}
)";
// The two lines across the strip, as the reference draws them into a layer: r = 1.0, then r = 0.992
// at uRim.w over it (where they overlap, the second shows), each covering a pixel by its share of
// it; the layer at uGain.x, plus its Gaussian blur (sigma uRim.z) at uGain.y, the blur taken across
// the lines (along them the brightness changes far more slowly than sigma).
const char* const kRimFragment = R"(in vec3 vLine;
uniform vec3 uColour;
uniform float uPixel; // design units per pixel
uniform vec4 uRim;    // the outer and inner lines' half widths, the blur's sigma (design units), the inner line's weight
uniform vec2 uGain;   // the lines' and the blur's
out vec4 fragColour;
// The share of the pixel at d covered by the band lo .. hi.
float cover (float lo, float hi, float d)
{
    return clamp ((min (hi, d + 0.5 * uPixel) - max (lo, d - 0.5 * uPixel)) / uPixel, 0.0, 1.0);
}
// erf (x), Abramowitz and Stegun 7.1.26 (error below 1.5e-7).
float erfApprox (float x)
{
    float t = 1.0 / (1.0 + 0.3275911 * abs (x));
    float y = 1.0 - ((((1.061405429 * t - 1.453152027) * t + 1.421413741) * t - 0.284496736) * t + 0.254829592) * t * exp (-x * x);
    return x < 0.0 ? -y : y;
}
// The band lo .. hi at 1, blurred, at d.
float blurred (float lo, float hi, float d)
{
    float s = 0.70710678 / uRim.z;
    return hi > lo ? 0.5 * (erfApprox ((hi - d) * s) - erfApprox ((lo - d) * s)) : 0.0;
}
void main()
{
    float d = vLine.x, c = vLine.y;
    float outer = cover (-uRim.x, uRim.x, d), inner = cover (c - uRim.y, c + uRim.y, d);
    float lines = outer * (1.0 - inner) + uRim.w * inner;
    float glow = blurred (-uRim.x, uRim.x, d) - blurred (max (-uRim.x, c - uRim.y), min (uRim.x, c + uRim.y), d)
                 + uRim.w * blurred (c - uRim.y, c + uRim.y, d);
    fragColour = vec4 (uColour * (vLine.z * (uGain.x * lines + uGain.y * glow)), 1.0);
}
)";

} // namespace

//==============================================================================
struct CymbalView::Gpu
{
    std::unique_ptr<juce::OpenGLShaderProgram> mesh, surface, back, flash, rim, flat, fill, hardware, chainLink, chainRing, chainFill;
    GLuint quadVao = 0, quadVbo = 0, flashVao = 0, flashVbo = 0;
    GLuint rimVao = 0, rimVbo = 0; // the rim strikes' flashes, uploaded each frame they show
    GLuint texture = 0;
    // The hi-hat's clutch and rod (flat: lines already on screen), and the polygons that hide
    // what is behind its top cymbal and its clutch and rod, or behind each of PRIMAL STACK's pieces
    // but the lowest (fill).
    GLuint flatVao = 0, flatVbo = 0, flatIndex = 0, fillVao = 0, fillVbo = 0;
    int flatSegments = 0;
    // The hardware on the bell (every preset but the hi-hat): its lines, uploaded
    // once per preset in the cymbal's frame (hardware: projected with the cymbal's tilt and spin);
    // its silhouettes on screen (fill), made again only when the cymbal's tilt or spin changes.
    GLuint bellVao = 0, bellVbo = 0, bellIndex = 0, bellFillVao = 0, bellFillVbo = 0;
    int bellSegments = 0;
    std::shared_ptr<const wire::CymbalHardware> bell;
    std::array<double, 3> bellPose { 0.0, 0.0, 0.0 }; // the tilt and spin its silhouettes were made with
    bool bellFansMade = false;
    std::vector<float> bellFans;
    std::vector<std::array<int, 2>> bellFanRanges;
    // The sizzle chain while it is on (its presets): its links, its beads' outlines (quads) and
    // its beads' discs and highlight dots (triangles), uploaded once per preset in the cymbal's
    // frame; per frame only each bead's lift (lifts, from the envelope).
    GLuint chainLinkVao = 0, chainLinkVbo = 0, chainLinkIndex = 0, chainRingVao = 0, chainRingVbo = 0, chainRingIndex = 0;
    GLuint chainFillVao = 0, chainFillVbo = 0;
    int chainLinks = 0, chainRingSegments = 0, chainDiscVertices = 0, chainDotVertices = 0;
    std::shared_ptr<const wire::ChainDrawing> chain;
    float chainEnvelope = 0.0f;
    std::array<float, wire::kMaxChainBeads> lifts {};
    // The jingle rings while they are on (their presets): their lines (flat quads) and silhouettes (fans), on screen,
    // made and uploaded each frame they are drawn (they move with the cymbal and their shakes).
    GLuint jingleVao = 0, jingleVbo = 0, jingleIndex = 0, jingleFillVao = 0, jingleFillVbo = 0;
    int jingleIndexSegments = 0;
    std::array<std::shared_ptr<const wire::JingleDrawing>, kMaxJingleRings> jingleRings;
    std::array<int, kMaxJingleRings> jingleRingPiece { -1, -1 };
    std::array<float, kMaxJingleRings * wire::kJinglePairs> jingleShakes {};
    std::vector<wire::JingleLine> jingleLines;
    std::vector<wire::JinglePolygon> jinglePolygons;
    std::vector<float> jingleQuads, jingleFans;
    std::vector<std::array<int, 2>> jingleFanRanges;
    // A layer of lines: multisampled (as the view's own framebuffer), then resolved into a
    // texture, at the view's size. ok is false if the driver refuses it.
    struct Layer
    {
        GLuint fbo = 0, samples = 0, resolveFbo = 0, texture = 0;
        int w = 0, h = 0;
        bool ok = false;

        // True when it is ready at w x h; `made` tells whether it was (re)made.
        bool prepare (int width, int height, bool& made)
        {
            made = false;
            if (width == w && height == h)
                return ok;
            release();
            made = true;
            w = width;
            h = height;
            GLint maxSamples = 0;
            glGetIntegerv (GL_MAX_SAMPLES, &maxSamples);
            glGenFramebuffers (1, &fbo);
            glGenRenderbuffers (1, &samples);
            glBindRenderbuffer (GL_RENDERBUFFER, samples);
            glRenderbufferStorageMultisample (GL_RENDERBUFFER, juce::jmin (4, (int) maxSamples), GL_RGBA8, w, h);
            glBindFramebuffer (GL_FRAMEBUFFER, fbo);
            glFramebufferRenderbuffer (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, samples);
            ok = glCheckFramebufferStatus (GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            glGenTextures (1, &texture);
            glBindTexture (GL_TEXTURE_2D, texture);
            glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glBindTexture (GL_TEXTURE_2D, 0);
            glGenFramebuffers (1, &resolveFbo);
            glBindFramebuffer (GL_FRAMEBUFFER, resolveFbo);
            glFramebufferTexture2D (GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
            ok = ok && glCheckFramebufferStatus (GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
            return ok;
        }

        // The multisampled lines into the texture.
        void resolve() const
        {
            glBindFramebuffer (GL_READ_FRAMEBUFFER, fbo);
            glBindFramebuffer (GL_DRAW_FRAMEBUFFER, resolveFbo);
            glBlitFramebuffer (0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        }

        void release()
        {
            for (auto* f : { &fbo, &resolveFbo })
                if (*f != 0)
                    glDeleteFramebuffers (1, f);
            if (samples != 0)
                glDeleteRenderbuffers (1, &samples);
            if (texture != 0)
                glDeleteTextures (1, &texture);
            fbo = samples = resolveFbo = texture = 0;
            w = h = 0;
            ok = false;
        }
    };
    Layer layer;
    // The hi-hat's bottom cymbal, which never moves: drawn once (and on a resize) into a layer of
    // its own, which each frame starts from.
    Layer lowerLayer;
    bool lowerDrawn = false;

    // One cymbal's buffers: the preset's cymbal (the hi-hat's top cymbal, PRIMAL STACK's bell), and
    // the pieces under it (the hi-hat's bottom cymbal; PRIMAL STACK's top hat, bottom hat and china).
    struct Part
    {
        GLuint meshVao = 0, meshVbo = 0, meshIndex = 0, staticTexture = 0, stateTexture = 0;
        GLuint surfaceVao = 0, surfaceVbo = 0, surfaceIndex = 0;
        std::shared_ptr<const wire::Geometry> geometry;
        int meshSegments = 0, thinMeshSegments = 0, surfaceSegments = 0;
        int textureRows = 0;
        wire::Frame frame;
        std::vector<float> disp, state;

        void create()
        {
            glGenVertexArrays (1, &meshVao);
            glGenVertexArrays (1, &surfaceVao);
            for (auto* b : { &meshVbo, &meshIndex, &surfaceVbo, &surfaceIndex })
                glGenBuffers (1, b);
            glGenTextures (1, &staticTexture);
            glGenTextures (1, &stateTexture);
        }

        void release()
        {
            for (auto* vao : { &meshVao, &surfaceVao })
                if (*vao != 0)
                    glDeleteVertexArrays (1, vao);
            for (auto* b : { &meshVbo, &meshIndex, &surfaceVbo, &surfaceIndex })
                if (*b != 0)
                    glDeleteBuffers (1, b);
            for (auto* t : { &staticTexture, &stateTexture })
                if (*t != 0)
                    glDeleteTextures (1, t);
            meshVao = surfaceVao = meshVbo = meshIndex = surfaceVbo = surfaceIndex = staticTexture = stateTexture = 0;
        }

        void upload (std::shared_ptr<const wire::Geometry> g)
        {
            geometry = std::move (g);
            if (geometry == nullptr)
                return;
            const auto& geo = *geometry;
            frame.resize (geo);
            disp.assign ((size_t) geo.numVertices(), 0.0f);
            textureRows = (geo.numVertices() + kTexWidth - 1) / kTexWidth;
            state.assign ((size_t) (textureRows * kTexWidth) * 4, 0.0f);
            constexpr float corners[4][2] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f } };

            // The mesh: per quad corner, the corner, its segment's two mesh vertices, and their metal.
            meshSegments = (int) geo.lineIndices.size() / 2;
            thinMeshSegments = geo.numThinIndices / 2;
            std::vector<float> quads;
            quads.reserve ((size_t) meshSegments * 32);
            for (int k = 0; k < meshSegments; ++k)
            {
                const float* metal = geo.segmentMetal.data() + 4 * k;
                for (const auto& c : corners)
                    for (float v : { c[0], c[1], (float) geo.lineIndices[(size_t) (2 * k)], (float) geo.lineIndices[(size_t) (2 * k + 1)],
                                     metal[0], metal[1], metal[2], metal[3] })
                        quads.push_back (v);
            }
            glBindVertexArray (meshVao);
            glBindBuffer (GL_ARRAY_BUFFER, meshVbo);
            glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (quads.size() * sizeof (float)), quads.data(), GL_STATIC_DRAW);
            const auto meshStride = (GLsizei) (8 * sizeof (float));
            glEnableVertexAttribArray (0);
            glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, meshStride, nullptr);
            glEnableVertexAttribArray (1);
            glVertexAttribPointer (1, 2, GL_FLOAT, GL_FALSE, meshStride, (const void*) (2 * sizeof (float)));
            glEnableVertexAttribArray (2);
            glVertexAttribPointer (2, 4, GL_FLOAT, GL_FALSE, meshStride, (const void*) (4 * sizeof (float)));
            uploadQuadIndices (meshIndex, meshSegments);

            // The mesh's vertices, one texel each: static (radius, angle, dent light factor), and
            // their state per frame.
            std::vector<float> fixed ((size_t) (textureRows * kTexWidth) * 4, 0.0f);
            for (size_t x = 0; x < (size_t) geo.numVertices(); ++x)
            {
                fixed[4 * x] = (float) geo.vertexR[x];
                fixed[4 * x + 1] = (float) geo.vertexTheta[x];
                fixed[4 * x + 2] = geo.vertexDent[x];
            }
            for (auto [vertexTexture, data] : { std::pair<GLuint, const float*> { staticTexture, fixed.data() }, { stateTexture, nullptr } })
            {
                glBindTexture (GL_TEXTURE_2D, vertexTexture);
                glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA32F, kTexWidth, textureRows, 0, GL_RGBA, GL_FLOAT, data);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
                glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            }
            glBindTexture (GL_TEXTURE_2D, 0);

            // The surface lines: per quad corner, the corner, both ends, the segment's kind, width and
            // dent light factor (its ends' average).
            surfaceSegments = (int) geo.surface.size() / 2;
            std::vector<float> lines;
            lines.reserve ((size_t) surfaceSegments * 56);
            for (int k = 0; k < surfaceSegments; ++k)
            {
                const auto& a = geo.surface[(size_t) (2 * k)];
                const auto& b = geo.surface[(size_t) (2 * k + 1)];
                for (const auto& c : corners)
                    for (float v : { c[0], c[1], a.r, a.theta, a.z, b.r, b.theta, b.z, a.kind, a.param, a.metal, a.factor, a.width,
                                     0.5f * (a.dent + b.dent) })
                        lines.push_back (v);
            }
            glBindVertexArray (surfaceVao);
            glBindBuffer (GL_ARRAY_BUFFER, surfaceVbo);
            glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (lines.size() * sizeof (float)), lines.data(), GL_STATIC_DRAW);
            const auto stride = (GLsizei) (14 * sizeof (float));
            glEnableVertexAttribArray (0);
            glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
            for (GLuint a = 1; a <= 3; ++a)
            {
                glEnableVertexAttribArray (a);
                glVertexAttribPointer (a, a < 3 ? 3 : 4, GL_FLOAT, GL_FALSE, stride, (const void*) ((size_t) (2 + 3 * (a - 1)) * sizeof (float)));
            }
            glEnableVertexAttribArray (4);
            glVertexAttribPointer (4, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (12 * sizeof (float)));
            uploadQuadIndices (surfaceIndex, surfaceSegments);
            glBindVertexArray (0);
        }

        // The cymbal at `nowMs` with the hits, raised by `lift`, into the state texture; on a stack,
        // as its piece `piece` (wire::evaluate).
        void evaluate (const wire::Hit* hits, int numHits, double nowMs, double lift, int piece = 0)
        {
            const auto& geo = *geometry;
            frame.lift = lift;
            wire::evaluate (geo, hits, numHits, nowMs, frame, disp, piece);
            for (size_t x = 0; x < (size_t) geo.numVertices(); ++x)
            {
                state[4 * x] = frame.height[x];
                state[4 * x + 1] = frame.dzr[x];
                state[4 * x + 2] = frame.dzt[x];
                state[4 * x + 3] = frame.glow[x];
            }
            glBindTexture (GL_TEXTURE_2D, stateTexture);
            glTexSubImage2D (GL_TEXTURE_2D, 0, 0, 0, kTexWidth, textureRows, GL_RGBA, GL_FLOAT, state.data());
            glBindTexture (GL_TEXTURE_2D, 0);
        }
    };
    // The cymbal (the hi-hat's top, PRIMAL STACK's bell), then the pieces under it (its lower, the
    // nearest first): parts[k] is piece k (wire::Hit::piece).
    std::array<Part, 5> parts;
    bool lowerEvaluated = false; // the bottom cymbal never moves: its state is set once
    // The top cymbal's lift, tilt and spin the clutch and rod were last uploaded with.
    std::array<double, 4> shownPose { -1.0, 0.0, 0.0, 0.0 };

    std::array<wire::Hit, wire::kMaxHits> hits {};
    int numHits = 0;
    float opening = 0.0f;
    // The hi-hat's or the stack's polygons this frame (fill): their points, and each fan's first point
    // and count.
    std::vector<float> fans;
    std::vector<std::array<int, 2>> fanRanges;
    std::vector<std::array<float, 2>> hull;

    static GLint at (const juce::OpenGLShaderProgram& p, const char* name)
    {
        return glGetUniformLocation (p.getProgramID(), name);
    }

    // A program from its shaders (GLSL 1.50, core profile), its attributes at the locations given.
    static std::unique_ptr<juce::OpenGLShaderProgram> build (juce::OpenGLContext& c, const juce::String& vertex, const juce::String& fragment,
                                                             std::initializer_list<const char*> attributes)
    {
        auto p = std::make_unique<juce::OpenGLShaderProgram> (c);
        const juce::String version = "#version 150\n";
        if (! p->addShader (version + vertex, GL_VERTEX_SHADER) || ! p->addShader (version + fragment, GL_FRAGMENT_SHADER))
        {
            DBG ("CymbalView: " << p->getLastError());
            return nullptr;
        }
        GLuint location = 0;
        for (auto* a : attributes)
            glBindAttribLocation (p->getProgramID(), location++, a);
        if (! p->link())
        {
            DBG ("CymbalView: " << p->getLastError());
            return nullptr;
        }
        return p;
    }

    // Two triangles per segment: its quad's corners 4q .. 4q + 3.
    static void uploadQuadIndices (GLuint buffer, int segments)
    {
        std::vector<std::uint32_t> ix;
        ix.reserve ((size_t) segments * 6);
        for (std::uint32_t q = 0; q < (std::uint32_t) segments; ++q)
            for (std::uint32_t c : { 0u, 1u, 2u, 2u, 1u, 3u })
                ix.push_back (4 * q + c);
        glBindBuffer (GL_ELEMENT_ARRAY_BUFFER, buffer);
        glBufferData (GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr) (ix.size() * sizeof (std::uint32_t)), ix.data(), GL_STATIC_DRAW);
    }

    // The clutch and rod on screen, standing on the top cymbal's bell top zb (raised with it),
    // tilted and spun with it, into the flat buffer: per quad corner, the corner, both ends, the
    // colour and width.
    void uploadHardware (const wire::Camera& cam, const wire::Frame& top, double zb)
    {
        const auto& hw = wire::hiHatHardware();
        constexpr float corners[4][2] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f } };
        std::vector<float> quads;
        quads.reserve (hw.lines.size() * 40);
        for (const auto& l : hw.lines)
        {
            double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
            wire::projectHardware (cam, top, zb, l.x0, l.y0, l.z0, ax, ay);
            wire::projectHardware (cam, top, zb, l.x1, l.y1, l.z1, bx, by);
            for (const auto& c : corners)
                for (float v : { c[0], c[1], (float) ax, (float) ay, (float) bx, (float) by, l.colour.r, l.colour.g, l.colour.b, l.width })
                    quads.push_back (v);
        }
        glBindVertexArray (flatVao);
        glBindBuffer (GL_ARRAY_BUFFER, flatVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (quads.size() * sizeof (float)), quads.data(), GL_DYNAMIC_DRAW);
        const auto stride = (GLsizei) (10 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (2 * sizeof (float)));
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (4 * sizeof (float)));
        glEnableVertexAttribArray (3);
        glVertexAttribPointer (3, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (6 * sizeof (float)));
        if (flatSegments != (int) hw.lines.size())
        {
            flatSegments = (int) hw.lines.size();
            uploadQuadIndices (flatIndex, flatSegments);
        }
        glBindVertexArray (0);
    }

    // The jingle rings on piece `piece` on screen with its frame and their shakes at `seconds`: their lines into the
    // jingle buffer as flat quads (per quad corner, the corner, both ends, the colour and width), their silhouettes
    // as triangle fans; returns the lines' count (0: no ring on that piece).
    int uploadJingles (const wire::Camera& cam, const wire::Frame& f, int piece, double seconds)
    {
        jingleQuads.clear();
        jingleFans.clear();
        jingleFanRanges.clear();
        int segmentsNow = 0;
        for (size_t r = 0; r < jingleRings.size(); ++r)
        {
            if (jingleRings[r] == nullptr || jingleRingPiece[r] != piece)
                continue;
            wire::jingleScreen (cam, f, *jingleRings[r], jingleShakes.data() + r * wire::kJinglePairs, seconds, jingleLines, jinglePolygons);
            constexpr float corners[4][2] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f } };
            for (const auto& l : jingleLines)
                for (const auto& c : corners)
                    for (float v : { c[0], c[1], l.x0, l.y0, l.x1, l.y1, l.colour.r, l.colour.g, l.colour.b, l.width })
                        jingleQuads.push_back (v);
            segmentsNow += (int) jingleLines.size();
            for (const auto& poly : jinglePolygons)
            {
                if (poly.size() < 3)
                    continue;
                const int first = (int) jingleFans.size() / 2;
                float cx = 0.0f, cy = 0.0f;
                for (const auto& q : poly)
                {
                    cx += q[0];
                    cy += q[1];
                }
                jingleFans.push_back (cx / (float) poly.size());
                jingleFans.push_back (cy / (float) poly.size());
                for (size_t k = 0; k <= poly.size(); ++k)
                {
                    jingleFans.push_back (poly[k % poly.size()][0]);
                    jingleFans.push_back (poly[k % poly.size()][1]);
                }
                jingleFanRanges.push_back ({ first, (int) jingleFans.size() / 2 - first });
            }
        }
        if (segmentsNow == 0)
            return 0;
        glBindVertexArray (jingleVao);
        glBindBuffer (GL_ARRAY_BUFFER, jingleVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (jingleQuads.size() * sizeof (float)), jingleQuads.data(), GL_STREAM_DRAW);
        const auto stride = (GLsizei) (10 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (2 * sizeof (float)));
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, stride, (const void*) (4 * sizeof (float)));
        glEnableVertexAttribArray (3);
        glVertexAttribPointer (3, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (6 * sizeof (float)));
        if (segmentsNow > jingleIndexSegments)
        {
            jingleIndexSegments = segmentsNow;
            uploadQuadIndices (jingleIndex, jingleIndexSegments);
        }
        glBindVertexArray (jingleFillVao);
        glBindBuffer (GL_ARRAY_BUFFER, jingleFillVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (jingleFans.size() * sizeof (float)), jingleFans.data(), GL_STREAM_DRAW);
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray (0);
        return segmentsNow;
    }

    // The bell's hardware lines, once per preset: per quad corner, the corner, both ends (radius,
    // angle, height in the cymbal's frame), the colour and width.
    void uploadBell (std::shared_ptr<const wire::CymbalHardware> next)
    {
        bell = std::move (next);
        bellFansMade = false;
        bellSegments = 0;
        if (bell == nullptr)
            return;
        constexpr float corners[4][2] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f } };
        const auto polar = [] (double x, double y) { return std::array<float, 2> { (float) std::hypot (x, y), (float) std::atan2 (y, x) }; };
        std::vector<float> quads;
        quads.reserve (bell->lines.size() * 48);
        for (const auto& l : bell->lines)
        {
            const auto a = polar (l.x0, l.y0), b = polar (l.x1, l.y1);
            for (const auto& c : corners)
                for (float v : { c[0], c[1], a[0], a[1], (float) l.z0, b[0], b[1], (float) l.z1, l.colour.r, l.colour.g, l.colour.b, l.width })
                    quads.push_back (v);
        }
        glBindVertexArray (bellVao);
        glBindBuffer (GL_ARRAY_BUFFER, bellVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (quads.size() * sizeof (float)), quads.data(), GL_STATIC_DRAW);
        const auto stride = (GLsizei) (12 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, stride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (2 * sizeof (float)));
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (2, 3, GL_FLOAT, GL_FALSE, stride, (const void*) (5 * sizeof (float)));
        glEnableVertexAttribArray (3);
        glVertexAttribPointer (3, 4, GL_FLOAT, GL_FALSE, stride, (const void*) (8 * sizeof (float)));
        bellSegments = (int) bell->lines.size();
        uploadQuadIndices (bellIndex, bellSegments);
        glBindVertexArray (0);
    }

    // The bell hardware's silhouettes on screen with the cymbal's frame, as triangle fans, when its
    // tilt or spin changed since they were made.
    void makeBellFans (const wire::Camera& cam, const wire::Frame& f)
    {
        const std::array<double, 3> pose { f.tiltX, f.tiltY, f.spinDeg };
        if (bell == nullptr || (bellFansMade && pose == bellPose))
            return;
        bellFans.clear();
        bellFanRanges.clear();
        for (const auto& solid : bell->solids)
        {
            wire::hardwareSilhouette (cam, f, solid, hull);
            if (hull.empty())
                continue;
            const int first = (int) bellFans.size() / 2;
            double cx = 0.0, cy = 0.0;
            for (const auto& q : hull)
            {
                cx += q[0];
                cy += q[1];
            }
            const double n = (double) juce::jmax ((size_t) 1, hull.size());
            bellFans.push_back ((float) (cx / n));
            bellFans.push_back ((float) (cy / n));
            for (size_t k = 0; k <= hull.size(); ++k)
            {
                bellFans.push_back (hull[k % hull.size()][0]);
                bellFans.push_back (hull[k % hull.size()][1]);
            }
            bellFanRanges.push_back ({ first, (int) bellFans.size() / 2 - first });
        }
        glBindVertexArray (bellFillVao);
        glBindBuffer (GL_ARRAY_BUFFER, bellFillVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (bellFans.size() * sizeof (float)), bellFans.data(), GL_DYNAMIC_DRAW);
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
        glBindVertexArray (0);
        bellPose = pose;
        bellFansMade = true;
    }

    // The sizzle chain, once per preset (or none): per link quad corner, the corner and both
    // beads (radius, angle, height, index); per outline quad corner, the corner, the bead and the
    // segment's two angles; per disc and dot triangle point, the bead and its shape (angle, scale,
    // offset: see kChainFillVertex), the discs first.
    void uploadChain (std::shared_ptr<const wire::ChainDrawing> next)
    {
        chain = std::move (next);
        chainLinks = chainRingSegments = chainDiscVertices = chainDotVertices = 0;
        if (chain == nullptr || chain->beads.empty())
            return;
        constexpr float corners[4][2] = { { 0.0f, -1.0f }, { 0.0f, 1.0f }, { 1.0f, -1.0f }, { 1.0f, 1.0f } };
        const auto& beads = chain->beads;
        const auto beadOf = [&beads] (size_t k) {
            return std::array<float, 4> { (float) beads[k].r, (float) beads[k].theta, (float) beads[k].z, (float) k };
        };
        std::vector<float> links;
        for (size_t k = 0; k + 1 < beads.size(); ++k)
            for (const auto& c : corners)
            {
                links.insert (links.end(), { c[0], c[1] });
                for (size_t e : { k, k + 1 })
                {
                    const auto b = beadOf (e);
                    links.insert (links.end(), b.begin(), b.end());
                }
            }
        chainLinks = (int) beads.size() - 1;
        glBindVertexArray (chainLinkVao);
        glBindBuffer (GL_ARRAY_BUFFER, chainLinkVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (links.size() * sizeof (float)), links.data(), GL_STATIC_DRAW);
        const auto linkStride = (GLsizei) (10 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, linkStride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, linkStride, (const void*) (2 * sizeof (float)));
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (2, 4, GL_FLOAT, GL_FALSE, linkStride, (const void*) (6 * sizeof (float)));
        uploadQuadIndices (chainLinkIndex, juce::jmax (1, chainLinks));

        constexpr int ring = wire::kChainRingSegments;
        const auto angle = [] (int s) { return (float) (2.0 * kPi * s / ring); };
        std::vector<float> rings;
        for (size_t k = 0; k < beads.size(); ++k)
            for (int s = 0; s < ring; ++s)
                for (const auto& c : corners)
                {
                    const auto b = beadOf (k);
                    rings.insert (rings.end(), { c[0], c[1], b[0], b[1], b[2], b[3], angle (s), angle (s + 1) });
                }
        chainRingSegments = (int) beads.size() * ring;
        glBindVertexArray (chainRingVao);
        glBindBuffer (GL_ARRAY_BUFFER, chainRingVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (rings.size() * sizeof (float)), rings.data(), GL_STATIC_DRAW);
        const auto ringStride = (GLsizei) (8 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, ringStride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, ringStride, (const void*) (2 * sizeof (float)));
        glEnableVertexAttribArray (2);
        glVertexAttribPointer (2, 2, GL_FLOAT, GL_FALSE, ringStride, (const void*) (6 * sizeof (float)));
        uploadQuadIndices (chainRingIndex, chainRingSegments);

        // Discs: a fan of `ring` triangles about each bead's centre; dots: 8 about the dot's.
        std::vector<float> fills;
        const auto fan = [&] (size_t k, int n, float scale, float off) {
            const auto b = beadOf (k);
            for (int s = 0; s < n; ++s)
                for (const auto& [a, sc] : { std::pair<float, float> { 0.0f, 0.0f }, { (float) (2.0 * kPi * s / n), scale },
                                             { (float) (2.0 * kPi * (s + 1) / n), scale } })
                    fills.insert (fills.end(), { b[0], b[1], b[2], b[3], a, sc, off, off });
        };
        for (size_t k = 0; k < beads.size(); ++k)
            fan (k, ring, 1.0f, 0.0f);
        chainDiscVertices = (int) beads.size() * ring * 3;
        for (size_t k = 0; k < beads.size(); ++k)
            fan (k, 8, (float) wire::kChainDotScale, (float) -wire::kChainDotOffset);
        chainDotVertices = (int) beads.size() * 8 * 3;
        glBindVertexArray (chainFillVao);
        glBindBuffer (GL_ARRAY_BUFFER, chainFillVbo);
        glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (fills.size() * sizeof (float)), fills.data(), GL_STATIC_DRAW);
        const auto fillStride = (GLsizei) (8 * sizeof (float));
        glEnableVertexAttribArray (0);
        glVertexAttribPointer (0, 4, GL_FLOAT, GL_FALSE, fillStride, nullptr);
        glEnableVertexAttribArray (1);
        glVertexAttribPointer (1, 4, GL_FLOAT, GL_FALSE, fillStride, (const void*) (4 * sizeof (float)));
        glBindVertexArray (0);
    }

    void release()
    {
        layer.release();
        lowerLayer.release();
        for (auto& part : parts)
            part.release();
        for (auto* vao : { &quadVao, &flashVao, &rimVao, &flatVao, &fillVao, &bellVao, &bellFillVao, &chainLinkVao, &chainRingVao, &chainFillVao,
                           &jingleVao, &jingleFillVao })
            if (*vao != 0)
                glDeleteVertexArrays (1, vao);
        for (auto* b : { &quadVbo, &flashVbo, &rimVbo, &flatVbo, &flatIndex, &fillVbo, &bellVbo, &bellIndex, &bellFillVbo, &chainLinkVbo,
                         &chainLinkIndex, &chainRingVbo, &chainRingIndex, &chainFillVbo, &jingleVbo, &jingleIndex, &jingleFillVbo })
            if (*b != 0)
                glDeleteBuffers (1, b);
        if (texture != 0)
            glDeleteTextures (1, &texture);
        mesh.reset();
        surface.reset();
        back.reset();
        flash.reset();
        rim.reset();
        flat.reset();
        fill.reset();
        hardware.reset();
        chainLink.reset();
        chainRing.reset();
        chainFill.reset();
        bell.reset();
        chain.reset();
        jingleRings = {};
    }
};

//==============================================================================
CymbalView::CymbalView (const Fonts& f, const juce::Image& backdrop) : fonts (f)
{
    setOpaque (true);
    setInterceptsMouseClicks (false, false);
    if (backdrop.isValid())
        background = backdrop.convertedToFormat (juce::Image::ARGB).createCopy();
    if (openGLAllowed.load())
        attachOpenGL();
}

CymbalView::~CymbalView()
{
    stopTimer();
    detachOpenGL();
}

void CymbalView::setOpenGLAllowed (bool allowed) noexcept
{
    openGLAllowed = allowed;
}

void CymbalView::attachOpenGL()
{
    if (attached)
        return;
    juce::OpenGLPixelFormat format;
    format.multisamplingLevel = 4; // antialiased lines
    context.setPixelFormat (format);
    context.setMultisamplingEnabled (true);
    context.setOpenGLVersionRequired (juce::OpenGLContext::openGL3_2);
    context.setComponentPaintingEnabled (false);
    context.setContinuousRepainting (false);
    context.setRenderer (this);
    context.attachTo (*this);
    attached = true;
    attachedMs = juce::Time::getMillisecondCounterHiRes();
    startTimer (250); // watches the context start
}

void CymbalView::detachOpenGL()
{
    if (! attached)
        return;
    context.detach(); // closes the context on its thread (openGLContextClosing) and waits
    attached = false;
    glActive = false;
    glStarted = false;
    glCreated = false;
}

// Message thread: OpenGL takes over once its context and shaders are ready. Until then the still
// drawing shows; it stays when the shaders fail, or when no context has started kStartTimeoutMs
// after the view shows (JUCE reports no failure to create one). Compiling the shaders may take
// longer than that, so a context that has started is waited for.
void CymbalView::timerCallback()
{
    if (! attached)
    {
        stopTimer();
        return;
    }
    if (glFailed.load())
    {
        detachOpenGL();
        stopTimer();
        repaint();
        return;
    }
    if (glCreated.load())
    {
        glActive = true;
        stopTimer();
        context.triggerRepaint();
        return;
    }
    if (! isShowing() || glStarted.load())
        attachedMs = juce::Time::getMillisecondCounterHiRes();
    else if (juce::Time::getMillisecondCounterHiRes() - attachedMs > kStartTimeoutMs)
    {
        glFailed = true;
        detachOpenGL();
        stopTimer();
        repaint();
    }
}

void CymbalView::visibilityChanged()
{
    if (! isVisible())
        stopTimer();
    else if (attached && ! glActive.load() && ! glFailed.load())
    {
        attachedMs = juce::Time::getMillisecondCounterHiRes();
        startTimer (250);
    }
}

void CymbalView::setPreset (int preset, const juce::String& loadError)
{
    if (preset != shownPreset)
    {
        shownPreset = preset;
        // Built the first time the preset is shown, then kept (`built`).
        auto& b = built[(size_t) preset];
        if (! b.done)
        {
            // A preset without a wireframe: nothing is drawn. The hi-hat: its top cymbal (the one
            // the hits strike) and its bottom cymbal; PRIMAL STACK: its bell, hats and china; a CHIME
            // STACK: its smaller chime and the larger one.
            const auto* shape = kPresets[(size_t) preset].shape;
            b.geometry = shape != nullptr ? std::make_shared<const wire::Geometry> (*shape) : nullptr;
            for (int k = 0; shape != nullptr && k < shape->numLower; ++k)
                b.lower[(size_t) k] = std::make_shared<const wire::Geometry> (*shape->lower[(size_t) k]);
            // Every preset but the hi-hat (which keeps its clutch and rod): the felt, washer and wing
            // nut on its bell top, or the shape's rod and sleeve (CymbalShape::hardware), at 75 %.
            b.hardware = b.geometry != nullptr && shape->hardware != Hardware::clutch
                             ? std::make_shared<const wire::CymbalHardware> (wire::hardwareFor (*shape, b.geometry->restHeight (0.0)))
                             : nullptr;
            b.done = true;
            ++numBuilt;
        }
        shownGeometry = b.geometry;
        shownLower = b.lower;
        shownHiHat = b.geometry != nullptr && b.geometry->shape.hardware == Hardware::clutch;
        shownHardware = b.hardware;
        // The sizzle chain and its sizzler: built when it is first switched on (setChain), off
        // until then.
        shownChain = nullptr;
        shownSizzler = nullptr;
        shownChainOn = false;
        shownEnvelope = 0.0f;
        // The jingle rings: built when first switched on (setJingles), off until then.
        shownRings = {};
        shownRingPiece = { -1, -1 };
        shownRingsBuilt = false;
        shownJinglesOn = false;
        shownRingOn = {};
        shownShakes.fill (0.0f);
        // On the hi-hat, its opening and wobble, for screen readers (and tools/cymbalis_uitest):
        // hiHatDescription, made when asked for.
        setTitle (shownHiHat ? "HI-HAT" : "");
    }
    error = loadError;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        pendingGeometry = shownGeometry;
        pendingLower = shownLower;
        pendingHardware = shownChainOn ? shownSizzler : shownHardware;
        pendingChain = shownChainOn ? shownChain : nullptr;
        pendingEnvelope = shownEnvelope;
        pendingRings = {};
        pendingRingPiece = { -1, -1 };
        pendingShakes.fill (0.0f);
        numPendingHits = 0;
    }
    {
        const juce::SpinLock::ScopedLockType sl (statsLock);
        counts.hits = 0;
    }
    // A load error is drawn with JUCE's drawing, over the background.
    if (error.isNotEmpty())
        detachOpenGL();
    else if (openGLAllowed.load() && ! glFailed.load())
        attachOpenGL();
    repaint();
    if (glActive.load())
        context.triggerRepaint();
}

void CymbalView::setOpening (float o)
{
    o = juce::jlimit (0.0f, 1.0f, o);
    if (juce::exactlyEqual (o, shownOpening))
        return;
    shownOpening = o;
    bool hitsMoving = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        pendingOpening = o;
        hitsMoving = numPendingHits > 0;
    }
    if (! shownHiHat)
        return; // only the hi-hat opens
    if (! glActive.load())
        repaint();
    else if (! hitsMoving)
        context.triggerRepaint(); // while hits move, their next frame (30 Hz) draws it
}

void CymbalView::setHits (const wire::Hit* hits, int count)
{
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        numPendingHits = juce::jlimit (0, wire::kMaxHits, count);
        std::copy (hits, hits + numPendingHits, pendingHits.begin());
    }
    {
        const juce::SpinLock::ScopedLockType sl (statsLock);
        ++counts.updates;
        counts.hits = juce::jlimit (0, wire::kMaxHits, count);
    }
    if (glActive.load())
        context.triggerRepaint();
}

void CymbalView::setChain (bool on, float envelope)
{
    envelope = on ? juce::jlimit (0.0f, 1.5f, envelope) : 0.0f;
    // Only on a cymbal with hardware on its bell (not the hi-hat, not without a wireframe): the
    // sizzler takes its place while the chain is on.
    on = on && shownHardware != nullptr && shownPreset >= 0 && kPresets[(size_t) shownPreset].shape != nullptr;
    const bool switched = on != shownChainOn;
    if (! switched && juce::exactlyEqual (envelope, 0.0f) && juce::exactlyEqual (shownEnvelope, 0.0f))
        return; // at rest: nothing to draw again
    if (on && shownChain == nullptr)
    {
        const double R = kPresets[(size_t) shownPreset].shape->R;
        shownChain = std::make_shared<const wire::ChainDrawing> (wire::chainDrawing (*shownGeometry, R));
        shownSizzler = std::make_shared<const wire::CymbalHardware> (wire::sizzler (R, shownGeometry->restHeight (0.0)));
    }
    shownChainOn = on;
    shownEnvelope = envelope;
    bool hitsMoving = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        pendingChain = on ? shownChain : nullptr;
        pendingHardware = on ? shownSizzler : shownHardware;
        pendingEnvelope = envelope;
        hitsMoving = numPendingHits > 0;
    }
    if (! glActive.load())
    {
        if (switched)
            repaint(); // the still drawing, with or without the chain at rest
    }
    else if (! hitsMoving)
        context.triggerRepaint(); // while hits move, their next frame (30 Hz) draws it
}

void CymbalView::setJingles (const bool* ringOn, const float* shakes)
{
    const bool drawable = shownGeometry != nullptr && shownPreset >= 0 && kPresets[(size_t) shownPreset].shape != nullptr;
    std::array<bool, kMaxJingleRings> onNow {};
    bool on = false;
    for (size_t r = 0; r < onNow.size(); ++r)
    {
        onNow[r] = drawable && ringOn != nullptr && ringOn[r];
        on = on || onNow[r];
    }
    std::array<float, kMaxJingleRings * wire::kJinglePairs> next {};
    if (shakes != nullptr)
        for (size_t k = 0; k < next.size(); ++k)
            next[k] = onNow[k / wire::kJinglePairs] ? juce::jlimit (0.0f, 1.5f, shakes[k]) : 0.0f;
    const bool switched = onNow != shownRingOn;
    const bool rest = std::all_of (next.begin(), next.end(), [] (float v) { return juce::exactlyEqual (v, 0.0f); });
    const bool wasRest = std::all_of (shownShakes.begin(), shownShakes.end(), [] (float v) { return juce::exactlyEqual (v, 0.0f); });
    if (! switched && rest && wasRest)
        return; // at rest: nothing to draw again
    if (on && ! shownRingsBuilt)
    {
        // The rings, around each one's bell: the hi-hat's on its top cymbal (its first pair toward the back); a
        // stack's ring 0 on its lowest piece and ring 1 on the piece under its top, turned a fifth so that no
        // jingle stands behind the hardware.
        const auto* shape = kPresets[(size_t) shownPreset].shape;
        constexpr double kBack = 1.5707963267948966, kFifth = 0.6283185307179586;
        if (shownHiHat)
        {
            shownRings[0] = std::make_shared<const wire::JingleDrawing> (wire::jingleDrawing (*shownGeometry, shape->R, kBack));
            shownRingPiece[0] = 0;
        }
        else if (shape->numLower > 0)
        {
            // PRIMAL STACK: ring 0 on its 20" china (under it the 22" china, which carries none), ring 1 on its top hat.
            int china = -1;
            for (int k = 0; k < shape->numLower; ++k)
                if (std::strcmp (shape->lower[(size_t) k]->key, "st_china") == 0)
                    china = k;
            if (china >= 0)
            {
                shownRings[0] = std::make_shared<const wire::JingleDrawing> (
                    wire::jingleDrawing (*shownLower[(size_t) china], shape->lower[(size_t) china]->R, kBack + kFifth));
                shownRingPiece[0] = china + 1;
            }
            if (china > 0)
            {
                shownRings[1] = std::make_shared<const wire::JingleDrawing> (
                    wire::jingleDrawing (*shownLower[0], shape->lower[0]->R, kBack + kFifth));
                shownRingPiece[1] = 1;
            }
        }
        shownRingsBuilt = true;
    }
    shownJinglesOn = on;
    shownRingOn = onNow;
    shownShakes = next;
    bool hitsMoving = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        for (size_t r = 0; r < pendingRings.size(); ++r)
            pendingRings[r] = onNow[r] ? shownRings[r] : nullptr;
        pendingRingPiece = shownRingPiece;
        pendingShakes = next;
        hitsMoving = numPendingHits > 0;
    }
    if (! glActive.load())
    {
        if (switched)
            repaint(); // the still drawing, with or without the rings at rest
    }
    else if (! hitsMoving)
        context.triggerRepaint(); // while hits move, their next frame (30 Hz) draws it
}

juce::String CymbalView::renderer() const
{
    const juce::SpinLock::ScopedLockType sl (statsLock);
    return glRenderer;
}

CymbalView::Stats CymbalView::stats() const noexcept
{
    const juce::SpinLock::ScopedLockType sl (statsLock);
    return counts;
}

void CymbalView::resetStats() noexcept
{
    const juce::SpinLock::ScopedLockType sl (statsLock);
    counts = { 0, 0.0, 0.0, 0, counts.hits, counts.wobble, counts.tiltDrawn, counts.tiltFull, counts.tiltBottom };
}

// The hi-hat's description, made when it is asked for: "open 0.504; wobble 0.578, top tilt
// 0.00123 of 0.00213, bottom tilt 0" (the last frame's).
juce::String CymbalView::hiHatDescription() const
{
    if (! shownHiHat)
        return {};
    const auto s = stats();
    return "open " + juce::String (shownOpening, 3) + "; wobble " + juce::String (s.wobble, 3) + ", top tilt " + juce::String (s.tiltDrawn, 6)
           + " of " + juce::String (s.tiltFull, 6) + ", bottom tilt " + juce::String (s.tiltBottom, 6);
}

class CymbalView::Accessibility final : public juce::AccessibilityHandler
{
public:
    explicit Accessibility (CymbalView& v) : juce::AccessibilityHandler (v, juce::AccessibilityRole::unspecified), view (v) {}
    juce::String getDescription() const override { return view.hiHatDescription(); }

private:
    CymbalView& view;
};

std::unique_ptr<juce::AccessibilityHandler> CymbalView::createAccessibilityHandler()
{
    return std::make_unique<Accessibility> (*this);
}

//==============================================================================
// Render thread.
void CymbalView::newOpenGLContextCreated()
{
    glStarted = true;
    {
        const juce::SpinLock::ScopedLockType sl (statsLock);
        glRenderer = juce::String::fromUTF8 ((const char*) glGetString (GL_RENDERER));
    }
    auto g = std::make_unique<Gpu>();
    const juce::String common = "const int kTexWidth = " + juce::String (kTexWidth) + ";\n" + bronzeGlsl() + kProjectGlsl + kQuadGlsl;
    g->mesh = Gpu::build (context, common + kMeshVertex, kLineFragment, { "aCorner", "aEnds", "aMetal" });
    g->surface = Gpu::build (context, common + kSurfaceVertex, kLineFragment, { "aCorner", "aA", "aB", "aKind", "aWidth" });
    g->back = Gpu::build (context, kBackgroundVertex, kBackgroundFragment, { "aPos" });
    g->flash = Gpu::build (context, kFlashVertex, kFlashFragment, { "aPos" });
    g->rim = Gpu::build (context, kRimVertex, kRimFragment, { "aPos", "aLine" });
    g->flat = Gpu::build (context, juce::String (kQuadGlsl) + kFlatVertex, kLineFragment, { "aCorner", "aA", "aB", "aColour" });
    g->fill = Gpu::build (context, kFillVertex, kFillFragment, { "aPos" });
    g->hardware = Gpu::build (context, juce::String (kProjectGlsl) + kQuadGlsl + kHardwareVertex, kLineFragment, { "aCorner", "aA", "aB", "aColour" });
    g->chainLink = Gpu::build (context, juce::String (kProjectGlsl) + kQuadGlsl + chainGlsl() + kChainLinkVertex, kLineFragment, { "aCorner", "aA", "aB" });
    g->chainRing = Gpu::build (context, juce::String (kProjectGlsl) + kQuadGlsl + chainGlsl() + kChainRingVertex, kLineFragment,
                               { "aCorner", "aBead", "aAngles" });
    g->chainFill = Gpu::build (context, juce::String (kProjectGlsl) + chainGlsl() + kChainFillVertex, kFillFragment, { "aBead", "aShape" });
    if (g->mesh == nullptr || g->surface == nullptr || g->back == nullptr || g->flash == nullptr || g->rim == nullptr || g->flat == nullptr
        || g->fill == nullptr
        || g->hardware == nullptr || g->chainLink == nullptr || g->chainRing == nullptr || g->chainFill == nullptr)
    {
        g->release();
        glFailed = true;
        return;
    }

    for (auto& part : g->parts)
        part.create();
    for (auto* vao : { &g->quadVao, &g->flashVao, &g->rimVao, &g->flatVao, &g->fillVao, &g->bellVao, &g->bellFillVao, &g->chainLinkVao,
                       &g->chainRingVao, &g->chainFillVao, &g->jingleVao, &g->jingleFillVao })
        glGenVertexArrays (1, vao);
    for (auto* b : { &g->quadVbo, &g->flashVbo, &g->rimVbo, &g->flatVbo, &g->flatIndex, &g->fillVbo, &g->bellVbo, &g->bellIndex, &g->bellFillVbo,
                     &g->chainLinkVbo, &g->chainLinkIndex, &g->chainRingVbo, &g->chainRingIndex, &g->chainFillVbo, &g->jingleVbo, &g->jingleIndex,
                     &g->jingleFillVbo })
        glGenBuffers (1, b);

    const float unit[] = { 0.0f, 0.0f, 1.0f, 0.0f, 0.0f, 1.0f, 1.0f, 1.0f };
    glBindVertexArray (g->quadVao);
    glBindBuffer (GL_ARRAY_BUFFER, g->quadVbo);
    glBufferData (GL_ARRAY_BUFFER, sizeof (unit), unit, GL_STATIC_DRAW);
    glEnableVertexAttribArray (0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    const float centred[] = { -1.0f, -1.0f, 1.0f, -1.0f, -1.0f, 1.0f, 1.0f, 1.0f };
    glBindVertexArray (g->flashVao);
    glBindBuffer (GL_ARRAY_BUFFER, g->flashVbo);
    glBufferData (GL_ARRAY_BUFFER, sizeof (centred), centred, GL_STATIC_DRAW);
    glEnableVertexAttribArray (0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
    glBindVertexArray (g->rimVao);
    glBindBuffer (GL_ARRAY_BUFFER, g->rimVbo);
    const auto rimStride = (GLsizei) (wire::kRimVertexFloats * sizeof (float));
    glEnableVertexAttribArray (0);
    glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, rimStride, nullptr);
    glEnableVertexAttribArray (1);
    glVertexAttribPointer (1, 3, GL_FLOAT, GL_FALSE, rimStride, (const void*) (2 * sizeof (float)));
    glBindVertexArray (0);
    g->flash->use();
    glUniform1fv (Gpu::at (*g->flash, "uProfile"), wire::kFlashProfileSize, wire::flashProfile().data());
    g->rim->use();
    glUniform3f (Gpu::at (*g->rim, "uColour"), wire::colour::flash.r, wire::colour::flash.g, wire::colour::flash.b);
    glUniform4f (Gpu::at (*g->rim, "uRim"), (float) (0.5 * wire::kRimOuterWidth), (float) (0.5 * wire::kRimInnerWidth),
                 (float) wire::kRimBlurSigma, (float) wire::kRimInnerWeight);
    glUniform2f (Gpu::at (*g->rim, "uGain"), (float) wire::kRimLineGain, (float) wire::kRimBlurGain);
    glUseProgram (0);

    // The area's part of the background, top row first.
    glGenTextures (1, &g->texture);
    glBindTexture (GL_TEXTURE_2D, g->texture);
    if (background.isValid())
    {
        const juce::Image::BitmapData data (background, juce::Image::BitmapData::readOnly);
        std::vector<std::uint8_t> rgba ((size_t) (background.getWidth() * background.getHeight() * 4));
        for (int y = 0; y < background.getHeight(); ++y)
            for (int x = 0; x < background.getWidth(); ++x)
            {
                const auto c = data.getPixelColour (x, y);
                auto* p = rgba.data() + 4 * (y * background.getWidth() + x);
                p[0] = c.getRed();
                p[1] = c.getGreen();
                p[2] = c.getBlue();
                p[3] = 255;
            }
        glPixelStorei (GL_UNPACK_ALIGNMENT, 1);
        glTexImage2D (GL_TEXTURE_2D, 0, GL_RGBA, background.getWidth(), background.getHeight(), 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
        glGenerateMipmap (GL_TEXTURE_2D);
    }
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri (GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture (GL_TEXTURE_2D, 0);

    gpu = std::move (g);
    glCreated = true;
}

void CymbalView::openGLContextClosing()
{
    if (gpu != nullptr)
        gpu->release();
    gpu.reset();
}

void CymbalView::renderOpenGL()
{
    if (gpu == nullptr)
        return;
    const double t0 = juce::Time::getMillisecondCounterHiRes();
    auto& g = *gpu;
    auto& top = g.parts[0];
    auto& bottom = g.parts[1];
    std::shared_ptr<const wire::Geometry> newGeometry;
    Lower newLower;
    std::shared_ptr<const wire::CymbalHardware> newHardware;
    std::shared_ptr<const wire::ChainDrawing> newChain;
    bool geometryChanged = false, chainChanged = false, hardwareChanged = false;
    {
        const juce::SpinLock::ScopedLockType sl (lock);
        if (pendingChain != g.chain)
        {
            newChain = pendingChain;
            chainChanged = true;
        }
        g.chainEnvelope = pendingEnvelope;
        g.jingleRings = pendingRings;
        g.jingleRingPiece = pendingRingPiece;
        g.jingleShakes = pendingShakes;
        bool lowerChanged = false;
        for (size_t k = 0; k < pendingLower.size(); ++k)
            lowerChanged = lowerChanged || pendingLower[k] != g.parts[k + 1].geometry;
        if (pendingGeometry != top.geometry || lowerChanged)
        {
            newGeometry = pendingGeometry;
            newLower = pendingLower;
            geometryChanged = true; // also to none (a preset without a wireframe)
        }
        // With the geometry, or alone when the chain switches (the sizzler or the rod and sleeve).
        if (geometryChanged || pendingHardware != g.bell)
        {
            newHardware = pendingHardware;
            hardwareChanged = true;
        }
        g.numHits = numPendingHits;
        std::copy (pendingHits.begin(), pendingHits.begin() + numPendingHits, g.hits.begin());
        g.opening = pendingOpening;
    }
    if (geometryChanged)
    {
        top.upload (std::move (newGeometry));
        for (size_t k = 0; k < newLower.size(); ++k)
            g.parts[k + 1].upload (std::move (newLower[k]));
        g.lowerEvaluated = false;
        g.lowerDrawn = false;
        g.shownPose[0] = -1.0;
    }
    if (hardwareChanged)
        g.uploadBell (std::move (newHardware));
    if (chainChanged)
        g.uploadChain (std::move (newChain));

    GLint viewport[4] = {}, target = 0;
    glGetIntegerv (GL_VIEWPORT, viewport);
    glGetIntegerv (GL_FRAMEBUFFER_BINDING, &target); // the view's framebuffer
    const float viewW = (float) viewport[2], viewH = (float) viewport[3];
    const float px = (float) context.getRenderingScale(); // physical pixels per design unit
    const auto origin = frameOrigin().toFloat();

    glDisable (GL_DEPTH_TEST);
    glDisable (GL_CULL_FACE);
    glDisable (GL_BLEND);
    glClearColor (0.0f, 0.0f, 0.0f, 1.0f);
    glClear (GL_COLOR_BUFFER_BIT);

    // A texture over the whole view.
    const auto drawTexture = [&] (GLuint texture, bool flip) {
        g.back->use();
        glActiveTexture (GL_TEXTURE0);
        glBindTexture (GL_TEXTURE_2D, texture);
        glUniform1i (Gpu::at (*g.back, "uTexture"), 0);
        glUniform1f (Gpu::at (*g.back, "uFlip"), flip ? 1.0f : 0.0f);
        glBindVertexArray (g.quadVao);
        glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
    };

    if (top.geometry == nullptr)
        drawTexture (g.texture, false);
    else
    {
        const auto& geo = *top.geometry;
        const bool hiHat = bottom.geometry != nullptr && geo.shape.hardware == Hardware::clutch;
        // PRIMAL STACK: its pieces (parts 0 .. numPieces - 1), each at its height on the stand.
        int numPieces = 1;
        while (numPieces < (int) g.parts.size() && g.parts[(size_t) numPieces].geometry != nullptr)
            ++numPieces;
        const bool stack = ! hiHat && numPieces > 1;
        // The hi-hat's top cymbal, its clutch and rod rise with the pedal's opening, and swing
        // with the hits by 0.15 + 0.85 x the opening (closed, the bottom cymbal holds the top one
        // still); the bottom cymbal stays, and never moves: its state is set once. Every other
        // cymbal at its height (CymbalShape::z: 0 but on the stack).
        const double nowMs = juce::Time::getMillisecondCounterHiRes();
        const double lift = hiHat ? (double) g.opening * wire::kHiHatMaxGap : geo.shape.z;
        top.frame.wobble = hiHat ? 0.15 + 0.85 * (double) g.opening : 1.0;
        top.evaluate (g.hits.data(), g.numHits, nowMs, lift);
        if (hiHat && ! g.lowerEvaluated)
        {
            bottom.evaluate (nullptr, 0, 0.0, -wire::kHiHatClosedGap); // its edge shows under the top's when closed
            g.lowerEvaluated = true;
        }
        // The stack's other pieces, each with every hit: its own hits flex and flash it, and all of
        // them wobble it, the whole stack as one (wire::evaluate).
        for (int k = 1; stack && k < numPieces; ++k)
        {
            auto& part = g.parts[(size_t) k];
            part.frame.wobble = 1.0;
            part.evaluate (g.hits.data(), g.numHits, nowMs, part.geometry->shape.z, k);
        }

        // The hi-hat's polygons, as triangle fans: the top cymbal's outline on screen (its rim, as
        // it moves), which hides the bottom cymbal; and the clutch and rod's silhouettes, which
        // hide the cymbal lines behind them. The clutch and rod's lines, when the opening changed.
        g.fans.clear();
        g.fanRanges.clear();
        const auto fan = [&g] (const auto& points, auto pointAt) {
                const int first = (int) g.fans.size() / 2;
                double cx = 0.0, cy = 0.0;
                for (size_t k = 0; k < points.size(); ++k)
                {
                    const auto q = pointAt (k);
                    cx += q[0];
                    cy += q[1];
                }
                const double n = (double) juce::jmax ((size_t) 1, points.size());
                g.fans.push_back ((float) (cx / n));
                g.fans.push_back ((float) (cy / n));
                for (size_t k = 0; k <= points.size(); ++k)
                {
                    const auto q = pointAt (k % points.size());
                    g.fans.push_back ((float) q[0]);
                    g.fans.push_back ((float) q[1]);
                }
                g.fanRanges.push_back ({ first, (int) g.fans.size() / 2 - first });
        };
        // A piece's outline on screen: its rim, as it moves.
        const auto rimFan = [&fan] (const Gpu::Part& part) {
            const auto& pg = *part.geometry;
            fan (pg.rimVertices, [&] (size_t k) {
                std::array<double, 2> q {};
                wire::projectVertex (pg, part.frame, pg.camera, (int) pg.rimVertices[k], q[0], q[1]);
                return q;
            });
        };
        const auto uploadFans = [&g] {
            glBindVertexArray (g.fillVao);
            glBindBuffer (GL_ARRAY_BUFFER, g.fillVbo);
            glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) (g.fans.size() * sizeof (float)), g.fans.data(), GL_STREAM_DRAW);
            glEnableVertexAttribArray (0);
            glVertexAttribPointer (0, 2, GL_FLOAT, GL_FALSE, 0, nullptr);
            glBindVertexArray (0);
        };
        if (hiHat)
        {
            rimFan (top);
            const double zb = geo.restHeight (0.0) + lift; // the top cymbal's bell top
            for (const auto& solid : wire::hiHatHardware().solids)
            {
                wire::silhouette (geo.camera, top.frame, solid, zb, g.hull);
                fan (g.hull, [&g] (size_t k) { return std::array<double, 2> { g.hull[k][0], g.hull[k][1] }; });
            }
            uploadFans();
            const std::array<double, 4> pose { lift, top.frame.tiltX, top.frame.tiltY, top.frame.spinDeg };
            if (pose != g.shownPose)
            {
                g.uploadHardware (geo.camera, top.frame, zb);
                g.shownPose = pose;
            }
        }
        // The stack: the outline of every piece but the lowest (fan k: piece k's), which hides the
        // pieces under it.
        if (stack)
        {
            for (int k = 0; k + 1 < numPieces; ++k)
                rimFan (g.parts[(size_t) k]);
            uploadFans();
        }
        // Every other preset: the hardware on the bell; its silhouettes made
        // again when the cymbal's tilt or spin changed.
        const bool bellHardware = ! hiHat && g.bell != nullptr && g.bellSegments > 0;
        if (bellHardware)
            g.makeBellFans (geo.camera, top.frame);
        // The sizzle chain while it is on: each bead's lift this frame, from the envelope.
        const bool chainShown = bellHardware && g.chain != nullptr && g.chainRingSegments > 0;
        if (chainShown)
            wire::chainLifts (*g.chain, (double) g.chainEnvelope, juce::Time::getMillisecondCounterHiRes() / 1000.0, g.lifts.data());

        // The uniforms a cymbal's lines share: its frame (tilt, spin, lift, top and bottom on
        // screen) and its camera.
        const auto common = [&] (const juce::OpenGLShaderProgram& p, const Gpu::Part& part) {
            const auto& f = part.frame;
            const auto& cam = part.geometry->camera;
            glUniform2f (Gpu::at (p, "uTilt"), (float) f.tiltX, (float) f.tiltY);
            glUniform1f (Gpu::at (p, "uSpin"), (float) (f.spinDeg * kPi / 180.0));
            glUniform1f (Gpu::at (p, "uLift"), (float) f.lift);
            glUniform3f (Gpu::at (p, "uCam"), (float) cam.sinE, (float) cam.cosE, (float) cam.distance);
            glUniform3f (Gpu::at (p, "uCentre"), (float) cam.cx, (float) cam.cy, (float) cam.scale);
            glUniform2f (Gpu::at (p, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (p, "uPx"), px);
            glUniform2f (Gpu::at (p, "uY"), (float) f.yTop, (float) f.yBottom);
            glUniform2f (Gpu::at (p, "uViewPx"), viewW, viewH);
        };
        // A cymbal's copper colour (wire::Geometry::copper; the shaders' copperColour()).
        const auto copper = [] (const juce::OpenGLShaderProgram& p, const Gpu::Part& part) {
            const auto& pg = *part.geometry;
            glUniform3f (Gpu::at (p, "uCopper"), pg.copper.r, pg.copper.g, pg.copper.b);
            glUniform1f (Gpu::at (p, "uOwnCopper"), pg.shape.hasCopperColour ? 1.0f : 0.0f);
        };
        // Segments first to first + count of a quad buffer: two triangles each.
        const auto segments = [] (int first, int count) {
            glDrawElements (GL_TRIANGLES, 6 * count, GL_UNSIGNED_INT, (const void*) ((size_t) first * 6 * sizeof (std::uint32_t)));
        };
        // A cymbal's mesh, 1 and 2 units wide; with a glow gain, its glow instead.
        const auto drawMesh = [&] (const Gpu::Part& part, float glowGain) {
            g.mesh->use();
            common (*g.mesh, part);
            glUniform1i (Gpu::at (*g.mesh, "uStatic"), 1);
            glUniform1i (Gpu::at (*g.mesh, "uState"), 2);
            glUniform1f (Gpu::at (*g.mesh, "uPerVertex"), part.geometry->perVertexColour ? 1.0f : 0.0f);
            glUniform1f (Gpu::at (*g.mesh, "uRoseK"), (float) part.geometry->shape.roseK);
            copper (*g.mesh, part);
            glActiveTexture (GL_TEXTURE1);
            glBindTexture (GL_TEXTURE_2D, part.staticTexture);
            glActiveTexture (GL_TEXTURE2);
            glBindTexture (GL_TEXTURE_2D, part.stateTexture);
            glActiveTexture (GL_TEXTURE0);
            glBindVertexArray (part.meshVao);
            for (const bool wide : { false, true })
            {
                const float width = wide ? 2.0f : 1.0f, gain = glowGain * width;
                glUniform1f (Gpu::at (*g.mesh, "uHalf"), (gain > 0.0f ? kGlowHalf : 0.5f * width) * px);
                glUniform1f (Gpu::at (*g.mesh, "uCap"), gain > 0.0f ? 0.0f : 0.5f * width * px);
                glUniform1f (Gpu::at (*g.mesh, "uGlowGain"), gain);
                if (wide)
                    segments (part.thinMeshSegments, part.meshSegments - part.thinMeshSegments);
                else
                    segments (0, part.thinMeshSegments);
            }
        };
        // A cymbal's surface lines in their order, each over those before it.
        const auto drawSurface = [&] (const Gpu::Part& part) {
            g.surface->use();
            common (*g.surface, part);
            glUniform1f (Gpu::at (*g.surface, "uGlowGain"), 0.0f);
            glUniform1f (Gpu::at (*g.surface, "uRoseK"), (float) part.geometry->shape.roseK);
            copper (*g.surface, part);
            glBindVertexArray (part.surfaceVao);
            segments (0, part.surfaceSegments);
        };

        // The bell hardware's lines (max, over what is there), projected with the cymbal's frame.
        const auto bellLines = [&] {
            g.hardware->use();
            common (*g.hardware, top);
            glUniform1f (Gpu::at (*g.hardware, "uGlowGain"), 0.0f);
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            glBindVertexArray (g.bellVao);
            segments (0, g.bellSegments);
        };
        // The bell hardware's silhouettes: mode 0 multiplies what is there by `keep` (in the
        // layer); mode 1 puts the view's background there; mode 2 lightens it with the lines'
        // layer (max).
        const auto bellFill = [&] (int mode, float keep) {
            g.fill->use();
            glUniform2f (Gpu::at (*g.fill, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (*g.fill, "uPx"), px);
            glUniform2f (Gpu::at (*g.fill, "uViewPx"), viewW, viewH);
            glUniform3f (Gpu::at (*g.fill, "uColour"), keep, keep, keep);
            glUniform1f (Gpu::at (*g.fill, "uUseTexture"), mode == 0 ? 0.0f : 1.0f);
            glUniform1f (Gpu::at (*g.fill, "uFlip"), mode == 2 ? 1.0f : 0.0f);
            glUniform1i (Gpu::at (*g.fill, "uTexture"), 0);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, mode == 2 ? g.layer.texture : g.texture);
            if (mode == 0)
            {
                glEnable (GL_BLEND);
                glBlendFunc (GL_ZERO, GL_SRC_COLOR);
                glBlendEquation (GL_FUNC_ADD);
            }
            else if (mode == 1)
                glDisable (GL_BLEND);
            else
            {
                glEnable (GL_BLEND);
                glBlendFunc (GL_ONE, GL_ONE);
                glBlendEquation (GL_MAX);
            }
            glBindVertexArray (g.bellFillVao);
            for (const auto& range : g.bellFanRanges)
                glDrawArrays (GL_TRIANGLE_FAN, range[0], range[1]);
            glBlendFunc (GL_ONE, GL_ONE);
        };

        // The sizzle chain's uniforms: the frame's and the camera's, its beads' radius and lifts.
        const auto chainCommon = [&] (const juce::OpenGLShaderProgram& p) {
            common (p, top);
            glUniform1f (Gpu::at (p, "uBeadR"), (float) g.chain->beadRadius);
            glUniform1fv (Gpu::at (p, "uLifts"), (GLsizei) g.chain->beads.size(), g.lifts.data());
        };
        // Its link wire (max, over what is there).
        const auto chainLinks = [&] {
            g.chainLink->use();
            chainCommon (*g.chainLink);
            glUniform1f (Gpu::at (*g.chainLink, "uGlowGain"), 0.0f);
            glUniform3f (Gpu::at (*g.chainLink, "uColour"), wire::chainColour::wire.r, wire::chainColour::wire.g, wire::chainColour::wire.b);
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            glBindVertexArray (g.chainLinkVao);
            segments (0, g.chainLinks);
        };
        // Its beads' discs, as bellFill's modes (0: what is there times `keep`, in the layer; 1:
        // the view's background; 2: lightened by the lines' layer).
        const auto chainDiscs = [&] (int mode, float keep) {
            g.chainFill->use();
            chainCommon (*g.chainFill);
            glUniform1f (Gpu::at (*g.chainFill, "uPad"), 0.5f);
            glUniform3f (Gpu::at (*g.chainFill, "uColour"), keep, keep, keep);
            glUniform1f (Gpu::at (*g.chainFill, "uUseTexture"), mode == 0 ? 0.0f : 1.0f);
            glUniform1f (Gpu::at (*g.chainFill, "uFlip"), mode == 2 ? 1.0f : 0.0f);
            glUniform1i (Gpu::at (*g.chainFill, "uTexture"), 0);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, mode == 2 ? g.layer.texture : g.texture);
            if (mode == 0)
            {
                glEnable (GL_BLEND);
                glBlendFunc (GL_ZERO, GL_SRC_COLOR);
                glBlendEquation (GL_FUNC_ADD);
            }
            else if (mode == 1)
                glDisable (GL_BLEND);
            else
            {
                glEnable (GL_BLEND);
                glBlendFunc (GL_ONE, GL_ONE);
                glBlendEquation (GL_MAX);
            }
            glBindVertexArray (g.chainFillVao);
            glDrawArrays (GL_TRIANGLES, 0, g.chainDiscVertices);
            glBlendFunc (GL_ONE, GL_ONE);
        };
        // Its beads: their outlines and highlight dots (max, over what is there).
        const auto chainBeads = [&] {
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            g.chainRing->use();
            chainCommon (*g.chainRing);
            glUniform1f (Gpu::at (*g.chainRing, "uGlowGain"), 0.0f);
            glUniform3f (Gpu::at (*g.chainRing, "uColour"), wire::chainColour::bead.r, wire::chainColour::bead.g, wire::chainColour::bead.b);
            glBindVertexArray (g.chainRingVao);
            segments (0, g.chainRingSegments);
            g.chainFill->use();
            chainCommon (*g.chainFill);
            glUniform1f (Gpu::at (*g.chainFill, "uPad"), 0.0f);
            glUniform3f (Gpu::at (*g.chainFill, "uColour"), wire::chainColour::highlight.r, wire::chainColour::highlight.g,
                         wire::chainColour::highlight.b);
            glUniform1f (Gpu::at (*g.chainFill, "uUseTexture"), 0.0f);
            glUniform1f (Gpu::at (*g.chainFill, "uFlip"), 0.0f);
            glBindVertexArray (g.chainFillVao);
            glDrawArrays (GL_TRIANGLES, g.chainDiscVertices, g.chainDotVertices);
        };

        // The lines' layer, as the reference draws it: the surface lines over one another in their
        // order, lightened (max) by the mesh; on the dented mesh, the surface lines over the mesh.
        // Then the layer lightens the background. (Without a layer, everything lightens the
        // background directly.)
        bool remade = false;
        const bool layered = g.layer.prepare (viewport[2], viewport[3], remade);
        if (layered)
        {
            glBindFramebuffer (GL_FRAMEBUFFER, g.layer.fbo);
            glViewport (0, 0, viewport[2], viewport[3]);
            glClear (GL_COLOR_BUFFER_BIT);
        }
        else
            drawTexture (g.texture, false);
        glBlendFunc (GL_ONE, GL_ONE);
        glBlendEquation (GL_MAX);
        const auto overwrite = [layered] {
            if (layered)
                glDisable (GL_BLEND);
            else
                glEnable (GL_BLEND);
        };
        // A cymbal standing on others (the hi-hat's, the stack's pieces): its mesh, its surface lines and
        // its glow, together (the reference blooms each cymbal as it draws it, so a cymbal over it
        // hides its glow too).
        const auto cymbal = [&] (const Gpu::Part& part) {
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            drawMesh (part, 0.0f);
            overwrite();
            drawSurface (part);
            glEnable (GL_BLEND);
            glBlendEquation (GL_FUNC_ADD);
            drawMesh (part, kGlowPerUnit);
        };
        // Hides what is under fan `fanIndex` (g.fans): multiplied by `keep` in the layer; without a
        // layer, the background there.
        const auto hide = [&] (size_t fanIndex, float keep) {
            g.fill->use();
            glUniform2f (Gpu::at (*g.fill, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (*g.fill, "uPx"), px);
            glUniform2f (Gpu::at (*g.fill, "uViewPx"), viewW, viewH);
            glUniform3f (Gpu::at (*g.fill, "uColour"), keep, keep, keep);
            glUniform1f (Gpu::at (*g.fill, "uUseTexture"), layered ? 0.0f : 1.0f);
            glUniform1f (Gpu::at (*g.fill, "uFlip"), 0.0f);
            glUniform1i (Gpu::at (*g.fill, "uTexture"), 0);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, g.texture);
            if (layered)
            {
                // multiplies what is there by `keep`
                glEnable (GL_BLEND);
                glBlendFunc (GL_ZERO, GL_SRC_COLOR);
                glBlendEquation (GL_FUNC_ADD);
            }
            else
                glDisable (GL_BLEND);
            glBindVertexArray (g.fillVao);
            const auto range = g.fanRanges[fanIndex];
            glDrawArrays (GL_TRIANGLE_FAN, range[0], range[1]);
            glBlendFunc (GL_ONE, GL_ONE);
        };
        // The jingle rings on piece `piece` (its frame), while they are on: their silhouettes hide the lines behind
        // them (multiplied by 0.08 in the layer; without a layer, the background there), then their lines over all
        // (max), as the hardware's are.
        const double jingleSeconds = juce::Time::getMillisecondCounterHiRes() / 1000.0;
        const auto jingles = [&] (int piece, const Gpu::Part& part) {
            if (part.geometry == nullptr)
                return;
            const int count = g.uploadJingles (part.geometry->camera, part.frame, piece, jingleSeconds);
            if (count == 0)
                return;
            g.fill->use();
            glUniform2f (Gpu::at (*g.fill, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (*g.fill, "uPx"), px);
            glUniform2f (Gpu::at (*g.fill, "uViewPx"), viewW, viewH);
            glUniform3f (Gpu::at (*g.fill, "uColour"), 0.08f, 0.08f, 0.08f);
            glUniform1f (Gpu::at (*g.fill, "uUseTexture"), layered ? 0.0f : 1.0f);
            glUniform1f (Gpu::at (*g.fill, "uFlip"), 0.0f);
            glUniform1i (Gpu::at (*g.fill, "uTexture"), 0);
            glActiveTexture (GL_TEXTURE0);
            glBindTexture (GL_TEXTURE_2D, g.texture);
            if (layered)
            {
                glEnable (GL_BLEND);
                glBlendFunc (GL_ZERO, GL_SRC_COLOR);
                glBlendEquation (GL_FUNC_ADD);
            }
            else
                glDisable (GL_BLEND);
            glBindVertexArray (g.jingleFillVao);
            for (const auto& range : g.jingleFanRanges)
                glDrawArrays (GL_TRIANGLE_FAN, range[0], range[1]);
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            g.flat->use();
            glUniform2f (Gpu::at (*g.flat, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (*g.flat, "uPx"), px);
            glUniform2f (Gpu::at (*g.flat, "uViewPx"), viewW, viewH);
            glUniform1f (Gpu::at (*g.flat, "uGlowGain"), 0.0f);
            glBindVertexArray (g.jingleVao);
            segments (0, count);
        };
        // A frame's flashes where its hits struck, added (round, and a rim strike's arc on the rim,
        // wire::Frame::rimStrip).
        const auto flashes = [&] (const wire::Frame& f) {
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_FUNC_ADD);
            if (f.numFlashes > 0)
            {
                g.flash->use();
                glBindVertexArray (g.flashVao);
                glUniform2f (Gpu::at (*g.flash, "uViewPx"), viewW, viewH);
                for (int k = 0; k < f.numFlashes; ++k)
                {
                    const auto& fl = f.flashes[(size_t) k];
                    glUniform2f (Gpu::at (*g.flash, "uCentrePx"), (fl.x - origin.x) * px, (fl.y - origin.y) * px);
                    glUniform1f (Gpu::at (*g.flash, "uExtentPx"), 3.0f * fl.radius * px);
                    glUniform3f (Gpu::at (*g.flash, "uColour"), wire::colour::flash.r * fl.intensity, wire::colour::flash.g * fl.intensity,
                                 wire::colour::flash.b * fl.intensity);
                    glDrawArrays (GL_TRIANGLE_STRIP, 0, 4);
                }
            }
            if (f.numRimArcs > 0)
            {
                g.rim->use();
                glBindVertexArray (g.rimVao);
                glBindBuffer (GL_ARRAY_BUFFER, g.rimVbo);
                glBufferData (GL_ARRAY_BUFFER, (GLsizeiptr) ((size_t) f.numRimArcs * wire::kRimStripFloats * sizeof (float)), f.rimStrip.data(),
                              GL_STREAM_DRAW);
                glUniform2f (Gpu::at (*g.rim, "uOrigin"), origin.x, origin.y);
                glUniform1f (Gpu::at (*g.rim, "uPx"), px);
                glUniform2f (Gpu::at (*g.rim, "uViewPx"), viewW, viewH);
                glUniform1f (Gpu::at (*g.rim, "uPixel"), 1.0f / px);
                for (int k = 0; k < f.numRimArcs; ++k)
                    glDrawArrays (GL_TRIANGLE_STRIP, k * wire::kRimStripVertices, wire::kRimStripVertices);
            }
        };
        if (! hiHat && ! stack)
        {
            if (geo.perVertexColour)
            {
                glEnable (GL_BLEND);
                drawMesh (top, 0.0f);
                overwrite();
                drawSurface (top);
            }
            else
            {
                overwrite();
                drawSurface (top);
                glEnable (GL_BLEND);
                drawMesh (top, 0.0f);
            }
            // The bell hardware, in the layer (as the hi-hat's clutch): its
            // silhouettes keep 0.08 of the lines behind them, then its own lines over all.
            if (bellHardware && layered)
            {
                bellFill (0, 0.08f);
                bellLines();
            }
            // The sizzle chain over them, in the layer too: its wire, then its beads, each hiding
            // the lines behind it (to 0.08, the wire within it included), with its outline and dot.
            if (chainShown && layered)
            {
                chainLinks();
                chainDiscs (0, 0.08f);
                chainBeads();
            }
        }
        else if (stack)
        {
            // PRIMAL STACK, as stack_draw: its pieces from the bottom up (the china, the bottom hat,
            // the top hat, the bell), each hiding the ones under it where it is in front of them (its
            // outline as it moves, to 0) before it is drawn, with its glow and its own hits' flashes
            // (a piece over them hides them too, as in the reference, which draws each piece's flash
            // with it); then the bell's hardware: its silhouettes keep 0.08 of the lines behind them,
            // and its own lines over all. Without a layer, what is hidden shows the background.
            for (int k = numPieces - 1; k >= 0; --k)
            {
                if (k < numPieces - 1)
                    hide ((size_t) k, 0.0f);
                cymbal (g.parts[(size_t) k]);
                flashes (g.parts[(size_t) k].frame);
                jingles (k, g.parts[(size_t) k]); // a jingle ring on it (PRIMAL STACK's china and top hat), hidden by those above
            }
            if (bellHardware && layered)
            {
                bellFill (0, 0.08f);
                bellLines();
            }
        }
        else
        {
            // The hi-hat, as hihat_draw: the bottom cymbal; hidden where the top cymbal is in
            // front of it; the top cymbal over it; the clutch and rod's silhouettes clearing the
            // lines behind them (to 0.08); then the clutch and rod. Each cymbal's glow goes with
            // it (the reference blooms each cymbal as it draws it), so it is hidden with it.
            // Without a layer, what is hidden shows the background instead.
            // The bottom cymbal never moves: drawn once into its own layer, which the lines'
            // layer starts from each frame.
            bool lowerRemade = false;
            if (layered && g.lowerLayer.prepare (viewport[2], viewport[3], lowerRemade))
            {
                if (lowerRemade || ! g.lowerDrawn)
                {
                    glBindFramebuffer (GL_FRAMEBUFFER, g.lowerLayer.fbo);
                    glClear (GL_COLOR_BUFFER_BIT);
                    cymbal (bottom);
                    g.lowerLayer.resolve();
                    g.lowerDrawn = true;
                    glBindFramebuffer (GL_FRAMEBUFFER, g.layer.fbo);
                }
                glDisable (GL_BLEND);
                drawTexture (g.lowerLayer.texture, true);
            }
            else
                cymbal (bottom);
            hide (0, 0.0f);
            cymbal (top);
            jingles (0, top); // the jingle ring on the top cymbal, under the clutch and rod
            for (size_t k = 1; k < g.fanRanges.size(); ++k)
                hide (k, 0.08f);
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            g.flat->use();
            glUniform2f (Gpu::at (*g.flat, "uOrigin"), origin.x, origin.y);
            glUniform1f (Gpu::at (*g.flat, "uPx"), px);
            glUniform2f (Gpu::at (*g.flat, "uViewPx"), viewW, viewH);
            glUniform1f (Gpu::at (*g.flat, "uGlowGain"), 0.0f);
            glBindVertexArray (g.flatVao);
            segments (0, g.flatSegments);
        }
        if (layered)
        {
            g.layer.resolve();
            glBindFramebuffer (GL_FRAMEBUFFER, (GLuint) target);
            glViewport (viewport[0], viewport[1], viewport[2], viewport[3]);
            glDisable (GL_BLEND);
            drawTexture (g.texture, false);
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_MAX);
            drawTexture (g.layer.texture, true);
        }

        // The glow around the bright mesh lines, added (the hi-hat's and the stack's went with their
        // cymbals).
        glEnable (GL_BLEND);
        glBlendFunc (GL_ONE, GL_ONE);
        glBlendEquation (GL_FUNC_ADD);
        if (! hiHat && ! stack)
            drawMesh (top, kGlowPerUnit);

        // The bell hardware hides the glow of the lines behind it too (the reference blooms the
        // cymbal before the hardware clears it): inside its silhouettes the view shows the
        // background lightened by the layer (its lines kept to 0.08 there, and the hardware's), as
        // before the glow. Without a layer, the background there, then the hardware's lines.
        if (bellHardware)
        {
            bellFill (1, 1.0f);
            if (layered)
                bellFill (2, 1.0f);
            else
                bellLines();
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_FUNC_ADD);
        }
        // The sizzle chain's beads hide the glow behind them too, as the hardware does. Without a
        // layer, its wire, the background inside its beads, then their outlines and dots.
        if (chainShown)
        {
            if (layered)
            {
                chainDiscs (1, 1.0f);
                chainDiscs (2, 1.0f);
            }
            else
            {
                chainLinks();
                chainDiscs (1, 1.0f);
                chainBeads();
            }
            glEnable (GL_BLEND);
            glBlendFunc (GL_ONE, GL_ONE);
            glBlendEquation (GL_FUNC_ADD);
        }

        // The flashes where the hits struck, added (the stack's went with its pieces).
        if (! stack)
            flashes (top.frame);
        glDisable (GL_BLEND);
    }
    glBindVertexArray (0);
    glUseProgram (0);

    const double ms = juce::Time::getMillisecondCounterHiRes() - t0;
    const juce::SpinLock::ScopedLockType sl (statsLock);
    if (top.geometry != nullptr)
    {
        const auto& f = top.frame;
        counts.wobble = f.wobble;
        counts.tiltDrawn = std::hypot (f.tiltX, f.tiltY);
        counts.tiltFull = f.wobble > 0.0 ? counts.tiltDrawn / f.wobble : 0.0;
        const bool hiHat = bottom.geometry != nullptr && top.geometry->shape.hardware == Hardware::clutch;
        counts.tiltBottom = hiHat ? std::hypot (bottom.frame.tiltX, bottom.frame.tiltY) : 0.0;
    }
    ++counts.frames;
    counts.totalMs += ms;
    counts.worstMs = std::max (counts.worstMs, ms);
}

//==============================================================================
// Without OpenGL: the cymbal at rest, drawn once per preset or size with JUCE's drawing.
void CymbalView::paint (juce::Graphics& g)
{
    if (glActive.load())
        return; // OpenGL draws this area
    const float scale = g.getInternalContext().getPhysicalPixelScaleFactor();
    if (error.isNotEmpty())
    {
        g.fillAll (palette::background);
        if (background.isValid())
            g.drawImageAt (background, 0, 0);
        const auto box = getLocalBounds().toFloat().reduced (60.0f, 200.0f);
        drawInkTextCentred (g, fonts.font (17.1f, 3.0f), "PRESET FAILED TO LOAD", { box.getCentreX(), box.getY() + 20.0f }, palette::label);
        g.setColour (palette::secondary);
        g.setFont (fonts.font (15.6f));
        g.drawFittedText (error, box.withTrimmedTop (60.0f).toNearestInt(), juce::Justification::centredTop, 12);
        return;
    }
    if (shownGeometry == nullptr)
        return;
    const float opening = shownHiHat ? shownOpening : 0.0f;
    const bool chain = shownChainOn && shownChain != nullptr;
    const auto jingles = shownRingsBuilt ? shownRingOn : decltype (shownRingOn) {};
    if (! still.isValid() || std::abs (scale - stillScale) > 1.0e-3f * scale || stillGeometry != shownGeometry.get()
        || ! juce::exactlyEqual (opening, stillOpening) || chain != stillChain || jingles != stillJingles)
    {
        still = renderStill (scale);
        stillScale = scale;
        stillGeometry = shownGeometry.get();
        stillOpening = opening;
        stillChain = chain;
        stillJingles = jingles;
    }
    g.drawImageTransformed (still, juce::AffineTransform::scale (1.0f / scale));
}

// The background, and the mesh and surface lines at rest lightening it (max), at `scale` pixels
// per design unit; on every preset but the hi-hat, the bell hardware's silhouettes
// clearing the lines behind them (to 0.08), and its lines lightening it all. The hi-hat as in
// renderOpenGL, at its opening: the bottom cymbal, hidden inside the top cymbal's outline, the top
// cymbal, the clutch and rod's silhouettes clearing the lines behind them (to 0.08), and the
// clutch and rod lightening it all. PRIMAL STACK's pieces from the bottom up, each at its height and
// hiding the ones under it inside its outline, then the hardware on its bell.
juce::Image CymbalView::renderStill (float scale) const
{
    const int w = juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), h = juce::jmax (1, juce::roundToInt ((float) getHeight() * scale));
    juce::Image image (juce::Image::ARGB, w, h, true);
    {
        juce::Graphics ig (image);
        ig.fillAll (palette::background);
        ig.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
        ig.addTransform (juce::AffineTransform::scale (scale));
        if (background.isValid())
            ig.drawImageAt (background, 0, 0);
    }
    const auto origin = frameOrigin().toDouble();
    const auto toColour = [] (wire::Rgb c) {
        const auto u8 = [] (float v) { return (juce::uint8) juce::jlimit (0, 255, juce::roundToInt (v * 255.0f)); };
        return juce::Colour (u8 (c.r), u8 (c.g), u8 (c.b));
    };
    const auto blackLayer = [w, h] {
        juce::Image i (juce::Image::ARGB, w, h, true);
        juce::Graphics (i).fillAll (juce::Colours::black);
        return i;
    };
    const bool hiHat = shownHiHat;
    const double lift = hiHat ? (double) shownOpening * wire::kHiHatMaxGap : 0.0;

    // A cymbal at rest, raised by `lift`: its mesh into `layer`; its surface lines over one another
    // in their order, over the mesh on the dented mesh, else into a layer of their own that the
    // mesh lightens (as in renderOpenGL).
    juce::Image layer = blackLayer(), surfaceLayer;
    const auto drawCymbal = [&] (const wire::Geometry& geo, double raise) {
        wire::Frame f;
        f.resize (geo);
        f.lift = raise;
        std::vector<float> disp ((size_t) geo.numVertices(), 0.0f);
        wire::evaluate (geo, nullptr, 0, 0.0, f, disp);
        const auto& cam = geo.camera;
        std::vector<juce::Point<float>> at ((size_t) geo.numVertices());
        std::vector<double> shade ((size_t) geo.numVertices());
        for (int x = 0; x < geo.numVertices(); ++x)
        {
            double sx = 0.0, sy = 0.0;
            wire::projectVertex (geo, f, cam, x, sx, sy);
            at[(size_t) x] = { (float) (sx - origin.x), (float) (sy - origin.y) };
            shade[(size_t) x] = wire::shadeAt (geo, f, x);
        }
        const auto ytl = [&f, &origin] (double y) { return 1.0 - (y + origin.y - f.yTop) / std::max (f.yBottom - f.yTop, 1.0); };
        {
            juce::Graphics lg (layer);
            lg.addTransform (juce::AffineTransform::scale (scale));
            for (int k = 0; k < (int) geo.lineIndices.size() / 2; ++k)
            {
                const auto a = geo.lineIndices[(size_t) (2 * k)], b = geo.lineIndices[(size_t) (2 * k + 1)];
                lg.setColour (toColour (wire::segmentColour (geo, f, k, shade[a], ytl (at[a].y), shade[b], ytl (at[b].y))));
                lg.drawLine ({ at[a], at[b] }, 2 * k < geo.numThinIndices ? 1.0f : 2.0f);
            }
        }
        if (! geo.perVertexColour && ! surfaceLayer.isValid())
            surfaceLayer = blackLayer();
        {
            juce::Graphics lg (geo.perVertexColour ? layer : surfaceLayer);
            lg.addTransform (juce::AffineTransform::scale (scale));
            for (size_t k = 0; k < geo.surface.size(); k += 2)
            {
                juce::Point<float> p[2];
                wire::Rgb c[2];
                for (size_t e = 0; e < 2; ++e)
                {
                    double sx = 0.0, sy = 0.0;
                    wire::projectSurface (geo.surface[k + e], f, cam, sx, sy);
                    p[e] = { (float) (sx - origin.x), (float) (sy - origin.y) };
                    c[e] = wire::surfaceColour (geo.surface[k + e], ytl (sy - origin.y), geo.shape.roseK, geo.copper);
                }
                const double dent = 0.5 * (geo.surface[k].dent + geo.surface[k + 1].dent);
                lg.setColour (toColour (wire::lineDent ({ 0.5f * (c[0].r + c[1].r), 0.5f * (c[0].g + c[1].g), 0.5f * (c[0].b + c[1].b) }, dent)));
                lg.drawLine ({ p[0], p[1] }, geo.surface[k].width);
            }
        }
    };
    // A polygon in design units, filled black at `opacity` over the layer (and the surface lines'
    // layer, where they have one of their own): what it hides keeps 1 - opacity of its light.
    const auto hide = [&] (const juce::Path& path, float opacity) {
        for (auto* lines : { &layer, &surfaceLayer })
        {
            if (! lines->isValid())
                continue;
            juce::Graphics lg (*lines);
            lg.addTransform (juce::AffineTransform::translation ((float) -origin.x, (float) -origin.y).scaled (scale));
            lg.setColour (juce::Colours::black.withAlpha (opacity));
            lg.fillPath (path);
        }
    };
    // A cymbal's outline at rest, raised by `raise`: its rim, which hides what is under it.
    const auto outline = [] (const wire::Geometry& geo, double raise) {
        wire::Frame f;
        f.resize (geo);
        f.lift = raise;
        std::vector<float> disp ((size_t) geo.numVertices(), 0.0f);
        wire::evaluate (geo, nullptr, 0, 0.0, f, disp);
        juce::Path rim;
        for (size_t k = 0; k < geo.rimVertices.size(); ++k)
        {
            double sx = 0.0, sy = 0.0;
            wire::projectVertex (geo, f, geo.camera, (int) geo.rimVertices[k], sx, sy);
            if (k == 0)
                rim.startNewSubPath ((float) sx, (float) sy);
            else
                rim.lineTo ((float) sx, (float) sy);
        }
        rim.closeSubPath();
        return rim;
    };
    // The jingle rings on piece `piece` (0: the top cymbal; k: lower piece k - 1) while they are on, at rest, raised by
    // `raise`: their silhouettes clear the lines under them (to 0.08), then their lines lighten the layer.
    const auto drawJingles = [&] (int piece, const wire::Geometry& geo, double raise) {
        if (! shownJinglesOn)
            return;
        for (size_t r = 0; r < shownRings.size(); ++r)
        {
            if (shownRings[r] == nullptr || shownRingPiece[r] != piece || ! shownRingOn[r])
                continue;
            wire::Frame f;
            f.lift = raise;
            std::vector<wire::JingleLine> lines;
            std::vector<wire::JinglePolygon> polygons;
            wire::jingleScreen (geo.camera, f, *shownRings[r], nullptr, 0.0, lines, polygons);
            juce::Path silhouettes;
            for (const auto& poly : polygons)
            {
                for (size_t k = 0; k < poly.size(); ++k)
                    k == 0 ? silhouettes.startNewSubPath (poly[k][0], poly[k][1]) : silhouettes.lineTo (poly[k][0], poly[k][1]);
                silhouettes.closeSubPath();
            }
            hide (silhouettes, 0.92f);
            juce::Graphics lg (layer);
            lg.addTransform (juce::AffineTransform::translation ((float) -origin.x, (float) -origin.y).scaled (scale));
            for (const auto& l : lines)
            {
                lg.setColour (toColour (l.colour));
                lg.drawLine (l.x0, l.y0, l.x1, l.y1, l.width);
            }
        }
    };
    juce::Image hardware;
    if (hiHat)
    {
        drawCymbal (*shownLower[0], -wire::kHiHatClosedGap);
        const auto& geo = *shownGeometry;
        hide (outline (geo, lift), 1.0f); // the top cymbal's outline: its rim, raised
        drawCymbal (geo, lift);
        drawJingles (0, geo, lift);
        const double zb = geo.restHeight (0.0) + lift;
        const wire::Frame atRest; // no tilt or spin
        std::vector<std::array<float, 2>> hull;
        for (const auto& solid : wire::hiHatHardware().solids)
        {
            wire::silhouette (geo.camera, atRest, solid, zb, hull);
            juce::Path p;
            for (size_t k = 0; k < hull.size(); ++k)
                k == 0 ? p.startNewSubPath (hull[k][0], hull[k][1]) : p.lineTo (hull[k][0], hull[k][1]);
            p.closeSubPath();
            hide (p, 0.92f);
        }
        hardware = blackLayer();
        juce::Graphics hg (hardware);
        hg.addTransform (juce::AffineTransform::translation ((float) -origin.x, (float) -origin.y).scaled (scale));
        for (const auto& l : wire::hiHatHardware().lines)
        {
            double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
            wire::projectHardware (geo.camera, atRest, zb, l.x0, l.y0, l.z0, ax, ay);
            wire::projectHardware (geo.camera, atRest, zb, l.x1, l.y1, l.z1, bx, by);
            hg.setColour (toColour (l.colour));
            hg.drawLine ((float) ax, (float) ay, (float) bx, (float) by, l.width);
        }
    }
    else
    {
        // A stack's pieces under its top piece, from the bottom up (PRIMAL STACK's china, bottom hat and
        // top hat under its bell; a CHIME STACK's larger chime under the smaller one), each at its height on
        // the stand and hiding the ones under it inside its outline.
        int numLower = 0;
        while (numLower < (int) shownLower.size() && shownLower[(size_t) numLower] != nullptr)
            ++numLower;
        for (int k = numLower - 1; k >= 0; --k)
        {
            const auto& piece = *shownLower[(size_t) k];
            if (k < numLower - 1)
                hide (outline (piece, piece.shape.z), 1.0f);
            drawCymbal (piece, piece.shape.z);
            drawJingles (k + 1, piece, piece.shape.z);
        }
        if (numLower > 0)
            hide (outline (*shownGeometry, shownGeometry->shape.z), 1.0f);
        drawCymbal (*shownGeometry, shownGeometry->shape.z); // at height 0 but on the stack
        // The bell's hardware: the sizzler while the chain is on, in place of the rod and sleeve.
        const auto& bellHardware = shownChainOn && shownSizzler != nullptr ? shownSizzler : shownHardware;
        if (bellHardware != nullptr)
        {
            // The bell hardware at rest: its silhouettes clear the lines behind
            // them (to 0.08), and its lines lighten it all.
            const auto& geo = *shownGeometry;
            wire::Frame atRest; // no tilt or spin; raised with the cymbal (the stack's bell)
            atRest.lift = geo.shape.z;
            std::vector<std::array<float, 2>> hull;
            for (const auto& solid : bellHardware->solids)
            {
                wire::hardwareSilhouette (geo.camera, atRest, solid, hull);
                juce::Path p;
                for (size_t k = 0; k < hull.size(); ++k)
                    k == 0 ? p.startNewSubPath (hull[k][0], hull[k][1]) : p.lineTo (hull[k][0], hull[k][1]);
                p.closeSubPath();
                hide (p, 0.92f);
            }
            hardware = blackLayer();
            juce::Graphics hg (hardware);
            hg.addTransform (juce::AffineTransform::translation ((float) -origin.x, (float) -origin.y).scaled (scale));
            for (const auto& l : bellHardware->lines)
            {
                double ax = 0.0, ay = 0.0, bx = 0.0, by = 0.0;
                wire::projectHardwarePoint (geo.camera, atRest, l.x0, l.y0, l.z0, ax, ay);
                wire::projectHardwarePoint (geo.camera, atRest, l.x1, l.y1, l.z1, bx, by);
                hg.setColour (toColour (l.colour));
                hg.drawLine ((float) ax, (float) ay, (float) bx, (float) by, l.width);
            }
            // The sizzle chain at rest, while it is on: its wire, then each bead hiding the lines
            // behind it (to 0.08; the wire within it too), its outline and its highlight dot.
            if (shownChainOn && shownChain != nullptr)
            {
                const auto& chain = *shownChain;
                std::vector<std::array<double, 3>> at (chain.beads.size());
                for (size_t k = 0; k < chain.beads.size(); ++k)
                    wire::projectBead (geo.camera, atRest, chain, k, 0.0, at[k][0], at[k][1], at[k][2]);
                hg.setColour (toColour (wire::chainColour::wire));
                for (size_t k = 0; k + 1 < at.size(); ++k)
                    hg.drawLine ((float) at[k][0], (float) at[k][1], (float) at[k + 1][0], (float) at[k + 1][1], 1.0f);
                for (const auto& b : at)
                {
                    juce::Path disc;
                    disc.addEllipse ((float) (b[0] - b[2] - 0.5), (float) (b[1] - b[2] - 0.5), (float) (2.0 * b[2] + 1.0), (float) (2.0 * b[2] + 1.0));
                    hide (disc, 0.92f);
                    hg.setColour (juce::Colours::black.withAlpha (0.92f));
                    hg.fillPath (disc);
                    hg.setColour (toColour (wire::chainColour::bead));
                    hg.drawEllipse ((float) (b[0] - b[2]), (float) (b[1] - b[2]), (float) (2.0 * b[2]), (float) (2.0 * b[2]), 1.0f);
                    const double d = wire::kChainDotScale * b[2];
                    hg.setColour (toColour (wire::chainColour::highlight));
                    hg.fillEllipse ((float) (b[0] - wire::kChainDotOffset * b[2] - d), (float) (b[1] - wire::kChainDotOffset * b[2] - d),
                                    (float) (2.0 * d), (float) (2.0 * d));
                }
            }
        }
    }

    // Lighten: the brighter of the background and the lines, per channel.
    juce::Image::BitmapData out (image, juce::Image::BitmapData::readWrite);
    const auto lighten = [&out] (const juce::Image& lines) {
        const juce::Image::BitmapData in (lines, juce::Image::BitmapData::readOnly);
        for (int y = 0; y < out.height; ++y)
            for (int x = 0; x < out.width; ++x)
            {
                const auto a = out.getPixelColour (x, y), b = in.getPixelColour (x, y);
                out.setPixelColour (x, y, juce::Colour (std::max (a.getRed(), b.getRed()), std::max (a.getGreen(), b.getGreen()),
                                                        std::max (a.getBlue(), b.getBlue())));
            }
    };
    lighten (layer);
    if (surfaceLayer.isValid())
        lighten (surfaceLayer);
    if (hardware.isValid())
        lighten (hardware);
    return image;
}

} // namespace cymbalis::ui
