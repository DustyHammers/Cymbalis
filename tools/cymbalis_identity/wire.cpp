// tools/cymbalis_identity/wire.cpp — the wireframe cymbal's colours from the CPU path
// (wire::bronze, wire::segmentColour, wire::surfaceColour: what the still drawing uses, and what
// the shaders do on the GPU), compiled once with REF's model and once with the working tree's
// (wire.sh copies each to a ui/ folder: shared/cymbal_ui, or plugin/ui before 2026-12-08). Plain
// C++, no JUCE.
//
//   wire dump DIR
//       Every shape in CymbalShapes.h: at rest and in four frames after three hits (bow, edge and
//       bell, one with the cymbal raised and its wobble halved), each mesh segment's colour and each
//       surface vertex's colour (ytl from its own screen height, as the still drawing), then
//       bronze() over a grid of its inputs (shade, ytl, every metal, factor, dent light and glow)
//       with the shape's roseK. Raw floats, one file per shape: DIR/NN_key.bin.
//
//   wire compare REF_DIR DIR
//       Per shape: every shape but 20" MEDIUM NOVA RIDE and the redrawn ones bit for bit as REF; on
//       those (NOVA's roseK 0.62; since 2026-12-04 20" THIN FLAT RIDE's own shape and 20" PAPER-THIN
//       RIDE's new drawing), how many colours differ; a shape REF does not have (18" MEDIUM-THIN CRASH against a REF from before it, 20" THIN FLAT
//       RIDE's against one from before 2026-12-04, PRIMAL STACK's four pieces against one from before
//       2026-12-12, the CHIME STACKS' four chimes against one from before 2026-12-13, the three SPLASHES
//       against one from before 2026-12-15, 18" CHINA LOW, 18" THIN DARK CRASH and 20" HEAVY EARTH RIDE against
//       ones from before them) is named, its rose ends checked. And each shape's two rose ends from bronze(): the light end at full light,
//       the dark end solved from bronze() at no light, each to 8 bits, against the expected hex
//       (20" MEDIUM NOVA RIDE and 15" RAVEN HIHATS' top cymbal #452E24 and #8A6D5D, every other shape #704A3A and #DEB096); and its
//       copper colour (wire::Geometry::copper) to 8 bits: PRIMAL STACK's pieces and the CHIME STACKS'
//       chimes colour B #806858, the SPLASHES their grey-brown #9A8066, 20" HEAVY EARTH RIDE its patina's #4C6A52,
//       every other shape (18" CHINA LOW's and 18" THIN DARK CRASH's included) COPPER #C46E42. Exit status 1
//       if one fails.
//
// REF's model may predate CymbalShape::roseK and bronze()'s roseK, or a shape's own copper colour
// (wire::Geometry::copper, bronze()'s and surfaceColour()'s copperColour): the calls below fall back
// to REF's own signatures (roseK 1, COPPER) where it has none. Each colour is taken with the shape's
// copper, as the still drawing and the shaders do.

#include "ui/CymbalModel.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iterator>
#include <string>
#include <vector>

namespace
{
using namespace cymbalis::ui;

struct Named
{
    const CymbalShape* shape;
    const char* name;
    // Drawn differently on purpose (since 2026-12-04: 20" THIN FLAT RIDE's own shape, 20" PAPER-THIN RIDE's new
    // drawing; since 2026-12-21: PRIMAL STACK's 20" china's bell): its colours are counted against REF, not required
    // bit for bit, as 20" MEDIUM NOVA RIDE's.
    bool redrawn = false;
    // One of PRIMAL STACK's pieces (2026-12-12) or a CHIME STACK's chimes (2026-12-13): its copper colour B.
    bool stack = false;
    // One of the SPLASHES (2026-12-15): its copper colour kSplashCopper.
    bool splash = false;
    // NOVA's darker rose bronze, roseK 0.62 (15" RAVEN HIHATS' top cymbal, 2026-12-19).
    bool darkRose = false;
    // When a redrawn shape was redrawn (its note in the report).
    const char* redrawnOn = "2026-12-04";
    // 20" HEAVY EARTH RIDE (2026-12-22): its patina's darker oxide green #4C6A52 as its copper colour (#686246 in its
    // first drawing).
    bool earth = false;
};
const Named kShapes[] = {
    { &kNovaShape, "20\" MEDIUM NOVA RIDE" },
    { &kHammeredShape, "20\" PAPER-THIN RIDE", true },
#ifndef WIRE_REF_WITHOUT_STINE // REF from before 2026-12-04 (wire.sh): 20" THIN FLAT RIDE drawn with SMOKE's shape
    { &kStineShape, "20\" THIN FLAT RIDE", true },
#else
    { &kSmokeShape, "20\" THIN FLAT RIDE (SMOKE's shape)" },
#endif
    { &kSwishShape, "22\" SWISH" },
    { &kRavenShape, "22\" RAVEN MEDIUM-THIN RIDE" },
    { &kPaperThinShape, "24\" EXTRA PAPER-THIN RIDE" },
    { &kAzCrashShape, "16\" THIN CRASH" },
    { &kHiHatTopShape, "14\" HI HATS top" },
    { &kHiHatBottomShape, "14\" HI HATS bottom" },
#ifndef WIRE_REF_WITHOUT_CRASH18 // REF from before CRASH 18" (wire.sh): a new shape, last, so the others keep their files
    { &kCrash18Shape, "18\" MEDIUM-THIN CRASH" },
#endif
#ifndef WIRE_REF_WITHOUT_STACK // REF from before 2026-12-12 (wire.sh): PRIMAL STACK's pieces, new, last
    { &kStackChinaShape, "PRIMAL STACK china", true, true, false, false, "2026-12-21" }, // its smaller, rounded bell
    { &kStackHatBottomShape, "PRIMAL STACK bottom hat", false, true },
    { &kStackHatTopShape, "PRIMAL STACK top hat", false, true },
    { &kStackBellShape, "PRIMAL STACK bell", false, true },
#endif
#ifndef WIRE_REF_WITHOUT_CHIME_STACKS // REF from before 2026-12-13 (wire.sh): the CHIME STACKS' chimes, new, last
    { &kChimeStack9Shape, "9\" 6\" CHIME STACK 9\"", false, true },
    { &kChimeStack96Shape, "9\" 6\" CHIME STACK 6\"", false, true },
    { &kChimeStack10Shape, "10\" 7\" CHIME STACK 10\"", false, true },
    { &kChimeStack107Shape, "10\" 7\" CHIME STACK 7\"", false, true },
#endif
#ifndef WIRE_REF_WITHOUT_SPLASHES // REF from before 2026-12-15 (wire.sh): the SPLASHES, new, last
    { &kSplash10Shape, "10\" SPLASH", false, false, true },
    { &kSplash8Shape, "8\" SPLASH", false, false, true },
    { &kSplash6Shape, "6\" SPLASH", false, false, true },
#endif
#ifndef WIRE_REF_WITHOUT_CHINA18 // REF from before 18" CHINA LOW (2026-12-15; wire.sh): new, last
    { &kChina18LowShape, "18\" CHINA LOW" },
#endif
#ifndef WIRE_REF_WITHOUT_THIN_DARK_CRASH18 // REF from before 18" THIN DARK CRASH (2026-12-16; wire.sh): new, last
    { &kThinDarkCrash18Shape, "18\" THIN DARK CRASH" },
#endif
#ifndef WIRE_REF_WITHOUT_RAVEN_HIHATS15 // REF from before 15" RAVEN HIHATS (2026-12-19; wire.sh): new, last
    { &kRavenHiHatTopShape, "15\" RAVEN HIHATS top", false, false, false, true },
    { &kRavenHiHatBottomShape, "15\" RAVEN HIHATS bottom" },
#endif
#ifndef WIRE_REF_WITHOUT_STACK_CHINA22 // REF from before the PRIMAL STACK's 22" china (2026-12-21; wire.sh): new, last
    { &kStackChina22Shape, "PRIMAL STACK 22\" china", false, true },
#endif
#ifndef WIRE_REF_WITHOUT_HEAVY_EARTH_RIDE // REF from before 20" HEAVY EARTH RIDE (2026-12-22; wire.sh): new, last
    { &kHeavyEarthRideShape, "20\" HEAVY EARTH RIDE", false, false, false, false, "2026-12-22", true },
#endif
#ifndef WIRE_REF_WITHOUT_THIN_DARK_HIHATS14 // REF from before 14" THIN DARK HI HATS (2026-12-25; wire.sh): new, last
    { &kThinDarkHiHatTopShape, "14\" THIN DARK HI HATS top" },
    { &kThinDarkHiHatBottomShape, "14\" THIN DARK HI HATS bottom" },
#endif
#ifndef WIRE_REF_WITHOUT_MEDIUM_THIN_HIHATS14 // REF from before 14" MEDIUM-THIN HI HATS (2026-12-29; wire.sh): new, last
    { &kMediumThinHiHatTopShape, "14\" MEDIUM-THIN HI HATS top" },
    { &kMediumThinHiHatBottomShape, "14\" MEDIUM-THIN HI HATS bottom" },
#endif
#ifndef WIRE_REF_WITHOUT_MEDIUM_TURK_RIDE21 // REF from before 21" MEDIUM TURK RIDE (2026-12-30; wire.sh): new, last
    { &kMediumTurkRideShape, "21\" MEDIUM TURK RIDE" },
#endif
#ifndef WIRE_REF_WITHOUT_MEDIUM_SWISH24 // REF from before 24" MEDIUM SWISH (2027-01-01; wire.sh): new, last
    { &kMediumSwish24Shape, "24\" MEDIUM SWISH" },
#endif
};

// The shape's roseK, or 1 where the model has none.
template <class S>
auto roseOf (const S& s, int) -> decltype (double (s.roseK))
{
    return s.roseK;
}
template <class S>
double roseOf (const S&, long)
{
    return 1.0;
}

// bronze() with roseK, or without it (roseK 1) where the model has none.
template <class M>
auto bronzeK (double shade, double ytl, M metal, double factor, double dent, double glow, double k, int)
    -> decltype (wire::bronze (shade, ytl, metal, factor, dent, glow, k))
{
    return wire::bronze (shade, ytl, metal, factor, dent, glow, k);
}
template <class M>
wire::Rgb bronzeK (double shade, double ytl, M metal, double factor, double dent, double glow, double, long)
{
    return wire::bronze (shade, ytl, metal, factor, dent, glow);
}

// The geometry's copper colour, or COPPER where the model has none.
template <class G>
auto copperIn (const G& g, int) -> decltype (wire::Rgb (g.copper))
{
    return g.copper;
}
template <class G>
wire::Rgb copperIn (const G&, long)
{
    return wire::colour::copper;
}

// bronze() with roseK and the shape's copper, or as bronzeK() where the model takes no copper.
template <class M>
auto bronzeC (double shade, double ytl, M metal, double factor, double dent, double glow, double k, wire::Rgb c, int)
    -> decltype (wire::bronze (shade, ytl, metal, factor, dent, glow, k, c))
{
    return wire::bronze (shade, ytl, metal, factor, dent, glow, k, c);
}
template <class M>
wire::Rgb bronzeC (double shade, double ytl, M metal, double factor, double dent, double glow, double k, wire::Rgb, long)
{
    return bronzeK (shade, ytl, metal, factor, dent, glow, k, 0);
}

// surfaceColour() with roseK, or without it.
template <class V>
auto surfaceK (const V& v, double ytl, double k, int) -> decltype (wire::surfaceColour (v, ytl, k))
{
    return wire::surfaceColour (v, ytl, k);
}
template <class V>
wire::Rgb surfaceK (const V& v, double ytl, double, long)
{
    return wire::surfaceColour (v, ytl);
}

// surfaceColour() with roseK and the shape's copper, or as surfaceK() where the model takes no copper.
template <class V>
auto surfaceC (const V& v, double ytl, double k, wire::Rgb c, int) -> decltype (wire::surfaceColour (v, ytl, k, c))
{
    return wire::surfaceColour (v, ytl, k, c);
}
template <class V>
wire::Rgb surfaceC (const V& v, double ytl, double k, wire::Rgb, long)
{
    return surfaceK (v, ytl, k, 0);
}

std::string fileOf (const std::string& dir, size_t i)
{
    char n[8];
    std::snprintf (n, sizeof (n), "%02zu", i);
    return dir + "/" + n + "_" + kShapes[i].shape->key + ".bin";
}

void put (std::vector<float>& out, wire::Rgb c)
{
    out.push_back (c.r);
    out.push_back (c.g);
    out.push_back (c.b);
}

std::vector<float> colours (const CymbalShape& shape)
{
    const double k = roseOf (shape, 0);
    const wire::Geometry g (shape);
    const wire::Rgb c = copperIn (g, 0);
    std::vector<float> out;
    wire::Frame f;
    f.resize (g);
    std::vector<float> disp ((size_t) g.numVertices(), 0.0f);
    std::vector<wire::Hit> hits;
    hits.push_back (wire::makeHit (g, 0.0, 0.5, 0.9, false, 0.7));   // bow
    hits.push_back (wire::makeHit (g, 40.0, 0.0, 1.0, true, 2.4));   // edge
    hits.push_back (wire::makeHit (g, 90.0, 1.0, 0.6, false, 4.0));  // bell
    struct At
    {
        int numHits;
        double nowMs, lift, wobble;
    };
    const At frames[] = { { 0, 0.0, 0.0, 1.0 }, { 1, 30.0, 0.0, 1.0 }, { 3, 150.0, 0.0, 1.0 }, { 3, 400.0, 0.03, 0.5 }, { 3, 1500.0, 0.0, 1.0 } };
    std::vector<double> shade ((size_t) g.numVertices()), ytl ((size_t) g.numVertices());
    for (const auto& at : frames)
    {
        f.lift = at.lift;
        f.wobble = at.wobble;
        wire::evaluate (g, at.numHits > 0 ? hits.data() : nullptr, at.numHits, at.nowMs, f, disp);
        const auto ytlOf = [&f] (double sy) { return 1.0 - (sy - f.yTop) / std::max (f.yBottom - f.yTop, 1.0); };
        for (int x = 0; x < g.numVertices(); ++x)
        {
            double sx = 0.0, sy = 0.0;
            wire::projectVertex (g, f, g.camera, x, sx, sy);
            shade[(size_t) x] = wire::shadeAt (g, f, x);
            ytl[(size_t) x] = ytlOf (sy);
        }
        for (int s = 0; s < (int) g.lineIndices.size() / 2; ++s)
        {
            const auto a = g.lineIndices[(size_t) (2 * s)], b = g.lineIndices[(size_t) (2 * s + 1)];
            put (out, wire::segmentColour (g, f, s, shade[a], ytl[a], shade[b], ytl[b]));
        }
        for (const auto& v : g.surface)
        {
            double sx = 0.0, sy = 0.0;
            wire::projectSurface (v, f, g.camera, sx, sy);
            put (out, surfaceC (v, ytlOf (sy), k, c, 0));
        }
    }
    for (double sh : { 0.0, 0.5, 0.86, 0.9, 0.93, 0.97, 1.0 })
        for (double y : { 0.0, 0.3, 0.7, 1.0 })
            for (int m = 0; m <= 4; ++m)
                for (double factor : { 0.3, 0.8, 1.0, 1.15 })
                    for (double dent : { 0.25, 0.7, 1.0, 1.3, 1.9, 2.5 })
                        for (double glow : { 0.0, 0.4, 1.0 })
                            put (out, bronzeC (sh, y, (wire::Metal) m, factor, dent, glow, k, c, 0));
    return out;
}

int dump (const std::string& dir)
{
    for (size_t i = 0; i < std::size (kShapes); ++i)
    {
        const auto c = colours (*kShapes[i].shape);
        std::ofstream o (fileOf (dir, i), std::ios::binary);
        o.write (reinterpret_cast<const char*> (c.data()), (std::streamsize) (c.size() * sizeof (float)));
        if (! o)
        {
            std::fprintf (stderr, "wire: cannot write %s\n", fileOf (dir, i).c_str());
            return 2;
        }
    }
    return 0;
}

std::vector<float> load (const std::string& path)
{
    std::ifstream in (path, std::ios::binary | std::ios::ate);
    if (! in)
        return {};
    std::vector<float> v ((size_t) in.tellg() / sizeof (float));
    in.seekg (0);
    in.read (reinterpret_cast<char*> (v.data()), (std::streamsize) (v.size() * sizeof (float)));
    return v;
}

// A colour channel to 8 bits.
int byteOf (double c)
{
    return (int) std::lround (c * 255.0);
}

int compare (const std::string& refDir, const std::string& dir)
{
    bool ok = true;
    for (size_t i = 0; i < std::size (kShapes); ++i)
    {
        const auto& shape = *kShapes[i].shape;
        const double k = roseOf (shape, 0);
        const auto a = load (fileOf (refDir, i)), b = load (fileOf (dir, i));
        size_t differ = 0;
        double largest = 0.0;
        for (size_t j = 0; j < std::min (a.size(), b.size()); ++j)
            if (std::memcmp (&a[j], &b[j], sizeof (float)) != 0)
            {
                ++differ;
                largest = std::max (largest, (double) std::abs (a[j] - b[j]));
            }
        const size_t n = b.size();
        // Its two rose ends from bronze(): plain metal, no dent, no glow.
        const wire::Rgb bright = bronzeK (2.0, 1.0, wire::Metal::plain, 1.0, 1.0, 0.0, k, 0); // full light: base 1
        const wire::Rgb low = bronzeK (0.0, 0.0, wire::Metal::plain, 1.0, 1.0, 0.0, k, 0);    // no light: base 0.25^1.4
        const double b0 = std::pow (0.25, 1.4);
        const auto darkOf = [b0] (float c, float l) { return ((double) c - (double) l * b0) / (1.0 - b0); };
        const int got[6] = { byteOf (darkOf (low.r, bright.r)), byteOf (darkOf (low.g, bright.g)), byteOf (darkOf (low.b, bright.b)),
                             byteOf (bright.r), byteOf (bright.g), byteOf (bright.b) };
        // 20" MEDIUM NOVA RIDE's darker rose bronze (2026-11-27), and 15" RAVEN HIHATS' top cymbal's, the same (2026-12-19);
        // every other shape as REF, bit for bit.
        const bool nova = kShapes[i].shape == &kNovaShape || kShapes[i].darkRose;
        const int want[6] = { nova ? 0x45 : 0x70, nova ? 0x2e : 0x4a, nova ? 0x24 : 0x3a, nova ? 0x8a : 0xde, nova ? 0x6d : 0xb0, nova ? 0x5d : 0x96 };
        // Its copper colour: the stacks' pieces colour B, the splashes their grey-brown, 20" HEAVY EARTH RIDE its patina's
        // olive-brown, every other shape COPPER.
        const wire::Rgb copper = copperIn (wire::Geometry (shape), 0);
        const int gotCopper[3] = { byteOf (copper.r), byteOf (copper.g), byteOf (copper.b) };
        const int wantCopper[3] = { kShapes[i].earth ? 0x4c : kShapes[i].splash ? 0x9a : kShapes[i].stack ? 0x80 : 0xc4,
                                    kShapes[i].earth ? 0x6a : kShapes[i].splash ? 0x80 : kShapes[i].stack ? 0x68 : 0x6e,
                                    kShapes[i].earth ? 0x52 : kShapes[i].splash ? 0x66 : kShapes[i].stack ? 0x58 : 0x42 };
        const bool endsOk = std::memcmp (got, want, sizeof (got)) == 0 && std::memcmp (gotCopper, wantCopper, sizeof (gotCopper)) == 0;
        std::printf ("%-34s roseK %g: rose ends #%02X%02X%02X, #%02X%02X%02X, copper #%02X%02X%02X (%s); ", kShapes[i].name, k, got[0], got[1],
                     got[2], got[3], got[4], got[5], gotCopper[0], gotCopper[1], gotCopper[2], endsOk ? "as expected" : "FAILED");
        if (a.empty() && n != 0)
        {
            std::printf ("new in the working tree, not in REF (%zu colours)\n", n / 3);
            ok = ok && endsOk;
            continue;
        }
        if (kShapes[i].redrawn && a.size() != b.size() && n != 0)
            // A redrawn shape's mesh and lines can keep a different number of segments.
            std::printf ("%zu colours against REF's %zu (its %s drawing)\n", n / 3, a.size() / 3, kShapes[i].redrawnOn);
        else if (a.size() != b.size() || n == 0)
        {
            std::printf ("FAILED: %zu colours against REF's %zu\n", n / 3, a.size() / 3);
            ok = false;
        }
        else if (! nova && ! kShapes[i].redrawn)
        {
            std::printf ("%s (%zu colours)\n", differ == 0 ? "bit for bit as REF" : "FAILED: not bit for bit as REF", n / 3);
            if (differ != 0)
                std::printf ("    %zu of %zu channels differ, largest by %.3g\n", differ, n, largest);
            ok = ok && differ == 0;
        }
        else
            std::printf ("%zu of %zu channels differ from REF (%s%s%s), largest by %.3f\n", differ, n,
                         nova ? "the darker rose bronze" : "its ", nova ? "" : kShapes[i].redrawnOn, nova ? "" : " drawing", largest);
        ok = ok && endsOk;
    }
    std::printf ("\n%s\n", ok ? "Wireframe colours checks passed." : "A wireframe colours check FAILED.");
    return ok ? 0 : 1;
}
} // namespace

int main (int argc, char** argv)
{
    if (argc == 3 && std::string (argv[1]) == "dump")
        return dump (argv[2]);
    if (argc == 4 && std::string (argv[1]) == "compare")
        return compare (argv[2], argv[3]);
    std::fprintf (stderr, "usage: wire dump DIR | wire compare REF_DIR DIR\n");
    return 2;
}
