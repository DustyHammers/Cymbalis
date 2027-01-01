#include "KnobRow.h"

#include "CymbalModel.h"

#include <cmath>

namespace cymbalis::ui
{

namespace
{
// The section's colours: its hatching, the stand's rod at its centre, a control's unlit travel, the dot's glow.
const juce::Colour kHatch { 0xff42372c };
const juce::Colour kRod { 0xff4a4034 };
const juce::Colour kTrack { 0xff685742 };
const juce::Colour kGlowWarm { 0xfff6e8c8 };
const juce::Colour kDot { 0xfff7f4ee };
constexpr float kThumb = 10.0f;  // the controls' margin either side of a travel (the slider's thumb radius)
constexpr float kDotRadius = 5.0f;
constexpr int kHatchLines = 68;  // the section's hatching, every R / 68
constexpr double kMaxHeight = 72.0; // the section's top at most this far above the rim (page units), under the headers

// The headers, as the knobs had them (UI_SPEC section 4).
constexpr const char* kLabels[] { "BLEND POSITION 1", "BLEND POSITION 2" };
constexpr float kSpacing[] { 3.18f, 2.98f };

// A shape's profile (CymbalShape::profile, or its sectionProfile where it has one; heights in fractions of R against
// the radius in fractions of R), as the wireframe interpolates it: PCHIP with scipy's slopes (Geometry's).
struct Profile
{
    std::vector<double> x, y, d;
    float scale = 0.0f; // page units per height (a fraction of R): see the constructor's end
    float thick = 1.0f; // the section's thickness factor (CymbalShape::sectionThickness)

    explicit Profile (const CymbalShape& s) : thick ((float) s.sectionThickness)
    {
        // the shape's own cross-section profile where it has one (20" MEDIUM NOVA RIDE since 2026-12-24), else its profile
        const bool own = s.numSectionProfile > 0;
        for (int k = 0; k < (own ? s.numSectionProfile : s.numProfile); ++k)
        {
            const ProfilePoint& q = own ? s.sectionProfile[(size_t) k] : s.profile[(size_t) k];
            x.push_back (q.r / s.R);
            y.push_back (q.z / s.R);
        }
        const size_t n = x.size();
        d.assign (n, 0.0);
        if (n < 2)
            return;
        std::vector<double> h (n - 1), m (n - 1);
        for (size_t k = 0; k + 1 < n; ++k)
        {
            h[k] = x[k + 1] - x[k];
            m[k] = (y[k + 1] - y[k]) / h[k];
        }
        if (n == 2)
        {
            d[0] = d[1] = m[0];
            return;
        }
        const auto sign = [] (double v) { return (v > 0.0) - (v < 0.0); };
        for (size_t k = 1; k + 1 < n; ++k)
        {
            if (sign (m[k]) != sign (m[k - 1]) || sign (m[k]) == 0 || sign (m[k - 1]) == 0)
                continue;
            const double w1 = 2.0 * h[k] + h[k - 1], w2 = h[k] + 2.0 * h[k - 1];
            d[k] = (w1 + w2) / (w1 / m[k - 1] + w2 / m[k]);
        }
        const auto edge = [&sign] (double h0, double h1, double m0, double m1) {
            double e = ((2.0 * h0 + h1) * m0 - h0 * m1) / (h0 + h1);
            if (sign (e) != sign (m0))
                e = 0.0;
            else if (sign (m0) != sign (m1) && std::abs (e) > std::abs (3.0 * m0))
                e = 3.0 * m0;
            return e;
        };
        d[0] = edge (h[0], h[1], m[0], m[1]);
        d[n - 1] = edge (h[n - 2], h[n - 3], m[n - 2], m[n - 3]);
        // KnobRow::kHeightScale times true, but the section no taller than kMaxHeight (a splash's tall bell)
        double top = 0.0;
        for (int k = 0; k <= 200; ++k)
            top = std::max (top, height (k / 200.0));
        scale = KnobRow::kHeightScale * KnobRow::kHalfWidth;
        if (top * scale > kMaxHeight)
            scale = (float) (kMaxHeight / top);
    }

    double height (double r) const noexcept
    {
        if (x.size() < 2)
            return 0.0;
        const double v = juce::jlimit (0.0, 1.0, r);
        size_t k = 0;
        while (k + 2 < x.size() && v > x[k + 1])
            ++k;
        const double hk = x[k + 1] - x[k], t = (v - x[k]) / hk, t2 = t * t, t3 = t2 * t;
        return y[k] * (2.0 * t3 - 3.0 * t2 + 1.0) + hk * d[k] * (t3 - 2.0 * t2 + t) + y[k + 1] * (-2.0 * t3 + 3.0 * t2)
               + hk * d[k + 1] * (t3 - t2);
    }
};

const CymbalShape* shapeOf (int preset) noexcept
{
    return preset >= 0 && preset < kNumPresets ? kPresets[(size_t) preset].shape : nullptr;
}

// Page coordinates of the section: x at radius fraction rf on a side (-1 left, +1 right), the top surface's
// height there, and the section's thickness as drawn (thicker at the bell; times the shape's sectionThickness, 1 but on
// 20" HEAVY EARTH RIDE).
// The bell's edge the Blend Position controls are placed by: the shape's sectionBell where it has one, else its bell.
double sectionBell (const CymbalShape& s) noexcept { return s.sectionBell > 0.0 ? s.sectionBell : s.bell; }
float sectionX (double rf, float side) noexcept { return KnobRow::kCentreX + side * (float) rf * KnobRow::kHalfWidth; }
float topY (const Profile& p, double rf) noexcept { return KnobRow::kRimY - p.scale * (float) p.height (rf); }
float thickness (const Profile& p, double rf) noexcept { return p.thick * (7.0f - 4.5f * (float) rf); }

// A control's strike position at its value q (0 .. 1) and the side it is drawn on: BLEND POSITION 1 from the bell
// (1.0) to the bow (0.5) on the left, BLEND POSITION 2 from the bow (0.5) to the edge (0.0) on the right.
double positionAt (size_t i, double q) noexcept { return i == 0 ? 1.0 - 0.5 * q : 0.5 - 0.5 * q; }
float sideOf (size_t i) noexcept { return i == 0 ? -1.0f : 1.0f; }

struct BlendLook final : public juce::LookAndFeel_V4
{
    int getSliderThumbRadius (juce::Slider&) override { return (int) kThumb; }
};
BlendLook& blendLook()
{
    static BlendLook look;
    return look;
}
} // namespace

// ---- a Blend Position control: a slider over its travel, drawn as the travel lit up to the dot

class KnobRow::Blend final : public juce::Slider
{
public:
    Blend (size_t index) : i (index)
    {
        setSliderStyle (juce::Slider::LinearHorizontal);
        setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        setScrollWheelEnabled (false); // only a drag (or double-click, or the host) changes a value
        setLookAndFeel (&blendLook());
        setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        setTitle (i == 0 ? "Blend Position 1" : "Blend Position 2");
    }
    ~Blend() override { setLookAndFeel (nullptr); }

    // Its travel for the preset: bounds over it in the group (the band, kThumb either side).
    void place (int p, juce::Point<int> groupOrigin)
    {
        preset = p;
        const auto t = travel (p, i);
        const juce::Rectangle<float> page (t.getStart() - kThumb, kBandTop, t.getLength() + 2.0f * kThumb, kBandBottom - kBandTop);
        pageOrigin = page.getPosition();
        setBounds (page.toNearestInt() - groupOrigin);
        repaint();
    }

    // BLEND POSITION 1 runs from the bell, inside, out to the bow: a drag to the left raises it.
    double proportionOfLengthToValue (double proportion) override
    {
        return juce::Slider::proportionOfLengthToValue (i == 0 ? 1.0 - proportion : proportion);
    }
    double valueToProportionOfLength (double value) override
    {
        const double q = juce::Slider::valueToProportionOfLength (value);
        return i == 0 ? 1.0 - q : q;
    }

    void paint (juce::Graphics& g) override
    {
        const auto* s = shapeOf (preset);
        if (s == nullptr)
            return;
        g.addTransform (juce::AffineTransform::translation (-pageOrigin.x, -pageOrigin.y));
        const Profile prof (*s);
        const double range = getMaximum() - getMinimum();
        const double q = range > 0.0 ? juce::jlimit (0.0, 1.0, (getValue() - getMinimum()) / range) : 0.0;
        const float side = sideOf (i);
        const auto at = [&] (double v) {
            const double rf = wire::radiusFraction (positionAt (i, v), sectionBell (*s));
            return juce::Point<float> (sectionX (rf, side), topY (prof, rf));
        };
        // the whole travel unlit, then lit from its start to the dot, dark bronze to bright gold
        constexpr int n = 120;
        juce::Path track;
        for (int k = 0; k <= n; ++k)
        {
            const auto pt = at ((double) k / n);
            k == 0 ? track.startNewSubPath (pt) : track.lineTo (pt);
        }
        g.setColour (kTrack);
        g.strokePath (track, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const int lit = juce::roundToInt (q * n);
        for (int k = 0; k < lit; ++k)
        {
            const float t = (float) k / n;
            g.setColour (palette::arcDark.interpolatedWith (palette::arcBright, 0.45f + 0.55f * t));
            g.drawLine ({ at ((double) k / n), at ((double) (k + 1) / n) }, 3.0f);
        }
        // the white dot, with a warm glow
        const auto dot = at (q);
        for (const auto& [r, a] : { std::pair { kDotRadius * 2.8f, 0.08f }, std::pair { kDotRadius * 1.8f, 0.22f } })
        {
            g.setColour (kGlowWarm.withAlpha (a));
            g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (dot));
        }
        g.setColour (isMouseButtonDown() ? juce::Colours::white : kDot);
        g.fillEllipse (juce::Rectangle<float> (2.0f * kDotRadius, 2.0f * kDotRadius).withCentre (dot));
    }

private:
    const size_t i;
    int preset = -1;
    juce::Point<float> pageOrigin;
};

// ---- the row

KnobRow::KnobRow (CymbalPageModel& m, const Fonts& f) : PageGroup (frameOrigin()), model (m), fonts (f)
{
    for (size_t i = 0; i < numBlends; ++i)
    {
        blends[i] = std::make_unique<Blend> (i);
        auto& param = model.knobParameter (blendId (i));
        attachments.push_back (std::make_unique<juce::SliderParameterAttachment> (param, *blends[i], nullptr));
        blends[i]->setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
        blends[i]->addListener (this);
        addChildComponent (*blends[i]);
    }
}

KnobRow::~KnobRow()
{
    for (auto& b : blends)
        b->removeListener (this);
    attachments.clear();
}

juce::Slider& KnobRow::blend (size_t i)
{
    return *blends[i];
}

CymbalPageModel::KnobId KnobRow::blendId (size_t i) noexcept
{
    return i == 0 ? CymbalPageModel::KnobId::blendPosition1 : CymbalPageModel::KnobId::blendPosition2;
}

juce::Range<float> KnobRow::travel (int preset, size_t i) noexcept
{
    const auto* s = shapeOf (preset);
    if (s == nullptr)
        return {};
    const float a = sectionX (wire::radiusFraction (positionAt (i, 0.0), sectionBell (*s)), sideOf (i));
    const float b = sectionX (wire::radiusFraction (positionAt (i, 1.0), sectionBell (*s)), sideOf (i));
    return { std::min (a, b), std::max (a, b) };
}

void KnobRow::showPreset (int p)
{
    preset = p;
    const bool hasShape = shapeOf (p) != nullptr;
    blends[0]->setVisible (hasShape && kPresets[(size_t) p].blendKnobs); // BLEND POSITION 1
    blends[1]->setVisible (hasShape && blend2Shown (p));                 // BLEND POSITION 2 (EDGE SWELL, the hats' mix)
    for (size_t i = 0; i < numBlends; ++i)
        blends[i]->place (p, frameOrigin());
    repaint();
}

// The section: both halves, hatched between the top surface and the bottom one, the rim closed, the stand's rod
// at the centre.
void KnobRow::paintSection (juce::Graphics& g) const
{
    const auto* s = shapeOf (preset);
    if (s == nullptr)
        return;
    const Profile prof (*s);
    constexpr int n = 200;
    for (const float side : { -1.0f, 1.0f })
    {
        g.setColour (kHatch);
        for (int k = 0; k < kHatchLines; ++k)
        {
            const double rf = (double) k / kHatchLines;
            const float x = sectionX (rf, side), y = topY (prof, rf);
            g.drawLine (x, y + 0.8f, x, y + thickness (prof, rf) - 0.8f, 0.8f);
        }
        juce::Path top, bottom;
        for (int k = 0; k <= n; ++k)
        {
            const double rf = (double) k / n;
            const juce::Point<float> a (sectionX (rf, side), topY (prof, rf)), b (a.x, a.y + thickness (prof, rf));
            k == 0 ? top.startNewSubPath (a) : top.lineTo (a);
            k == 0 ? bottom.startNewSubPath (b) : bottom.lineTo (b);
        }
        g.setColour (palette::rowOutline);
        g.strokePath (bottom, juce::PathStrokeType (1.0f));
        g.setColour (palette::bronze);
        g.strokePath (top, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const float xr = sectionX (1.0, side), yr = topY (prof, 1.0);
        g.drawLine (xr, yr, xr, yr + thickness (prof, 1.0), 1.2f);
    }
    const float y0 = topY (prof, 0.0);
    g.setColour (kRod);
    g.drawLine (kCentreX, y0 - 20.0f, kCentreX, y0 + thickness (prof, 0.0) + 16.0f, 1.2f);
}

// A stack without Blend Position controls (20" 13" 9" PRIMAL STACK; the chime stacks): its pieces in section as they
// sit on the stand (CymbalShape::lower, z, inverted), at their true sizes and heights against each other, the largest's
// radius the section's half width unless the stack is too tall for the row; each piece hatched as a single cymbal's
// section, with no rod or line through the centre. No headers, travels or end words.
void KnobRow::paintStack (juce::Graphics& g) const
{
    const auto* s = shapeOf (preset);
    if (s == nullptr || s->numLower == 0)
        return;
    std::vector<const CymbalShape*> pieces { s };
    for (int k = 0; k < s->numLower; ++k)
        pieces.push_back (s->lower[(size_t) k]);
    struct Cut
    {
        const CymbalShape* shape;
        Profile prof;
        // the surface's height in inches at radius r inches (the profile on the piece's height, down if inverted)
        double z (double r) const noexcept
        {
            const double h = shape->R * prof.height (r / shape->R), base = shape->z * shape->R;
            return shape->inverted ? base - h : base + h;
        }
    };
    std::vector<Cut> cuts;
    double rMax = 0.0, zLo = 1.0e9, zHi = -1.0e9;
    for (const auto* p : pieces)
    {
        cuts.push_back ({ p, Profile (*p) });
        rMax = std::max (rMax, p->R);
        for (int k = 0; k <= 100; ++k)
        {
            const double z = cuts.back().z (p->R * k / 100.0);
            zLo = std::min (zLo, z);
            zHi = std::max (zHi, z);
        }
    }
    // The lowest point's place, the most the stack may rise, and the largest scale: a 20" cymbal's across the section
    // (the owner, 2026-12-21: the chime stacks "scaled down"; they had filled the row's height), so every stack is
    // drawn at most at PRIMAL STACK's 20" china's scale.
    constexpr float kBottom = 968.0f, kTallest = 190.0f, kMostPerInch = kHalfWidth / 10.0f;
    const float unit = (float) std::min ({ (double) kHalfWidth / rMax, (double) kTallest / std::max (1.0e-6, zHi - zLo), (double) kMostPerInch }); // per inch
    const auto px = [&] (double r, float side) { return kCentreX + side * (float) r * unit; };
    const auto py = [&] (double z) { return kBottom - (float) (z - zLo) * unit; };
    constexpr int n = 160;
    for (const auto& c : cuts)
    {
        const double R = c.shape->R;
        const auto t = [&] (double rf) { return (3.5f - 2.0f * (float) rf) * (float) (0.5 + 0.5 * R / rMax); };
        for (const float side : { -1.0f, 1.0f })
        {
            g.setColour (kHatch);
            const int lines = juce::roundToInt (kHatchLines * R / rMax);
            for (int k = 1; k < lines; ++k) // none at the centre
            {
                const double rf = (double) k / lines;
                const float x = px (rf * R, side), y = py (c.z (rf * R));
                g.drawLine (x, y + 0.6f, x, y + t (rf) - 0.6f, 0.8f);
            }
            juce::Path top, bottom;
            for (int k = 0; k <= n; ++k)
            {
                const double rf = (double) k / n;
                const juce::Point<float> a (px (rf * R, side), py (c.z (rf * R))), b (a.x, a.y + t (rf));
                k == 0 ? top.startNewSubPath (a) : top.lineTo (a);
                k == 0 ? bottom.startNewSubPath (b) : bottom.lineTo (b);
            }
            g.setColour (palette::rowOutline);
            g.strokePath (bottom, juce::PathStrokeType (1.0f));
            g.setColour (palette::bronze);
            g.strokePath (top, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const float xr = px (R, side), yr = py (c.z (R));
            g.drawLine (xr, yr, xr, yr + t (1.0), 1.2f);
        }
    }
    // No rod or centre line through a stack's section (the owner, 2026-12-21).
}

void KnobRow::paint (juce::Graphics& g)
{
    if (! blends[0]->isVisible() && ! blends[1]->isVisible())
    {
        if (const auto* s = shapeOf (preset); s != nullptr && s->numLower > 0 && ! kPresets[(size_t) preset].pedal)
        {
            drawInPageUnits (g);
            paintStack (g);
        }
        return;
    }
    drawInPageUnits (g);
    paintSection (g);
    const auto* s = shapeOf (preset);
    const Profile prof (*s);
    const auto endFont = fonts.font (kRowSize);
    for (size_t i = 0; i < numBlends; ++i)
    {
        if (! blends[i]->isVisible())
            continue;
        const auto t = travel (preset, i);
        // the header, or the readout while the control is dragged, centred over the travel
        const auto hf = fonts.font (kHeaderSize, kSpacing[i]);
        const juce::String text = (int) i == dragging ? model.knobParameter (blendId (i)).getCurrentValueAsText() : juce::String (kLabels[i]);
        drawInkText (g, hf, text, { t.getStart() + 0.5f * t.getLength() - 0.5f * inkBounds (hf, text).getWidth(), kHeaderTop }, palette::knobLabel);
        // a tick under the section at each end of the travel, and the end words under them: BLEND POSITION 1 the
        // bell rows' name (BELL; CENTER on 20" THIN FLAT RIDE) at its start and BOW, BLEND POSITION 2 BOW and EDGE
        const char* words[2] { i == 0 ? kPresets[(size_t) preset].blend1Left : "BOW", i == 0 ? "BOW" : "EDGE" };
        for (int e = 0; e < 2; ++e)
        {
            const double rf = wire::radiusFraction (positionAt (i, (double) e), sectionBell (*s));
            const float x = sectionX (rf, sideOf (i)), yb = topY (prof, rf) + thickness (prof, rf);
            g.setColour (palette::secondary);
            g.drawLine (x, yb + 5.0f, x, yb + 12.0f, 1.0f);
            drawInkText (g, endFont, words[e], { x - 0.5f * inkBounds (endFont, words[e]).getWidth(), kEndTop }, palette::secondary);
        }
    }
}

void KnobRow::sliderValueChanged (juce::Slider* s)
{
    if (dragging >= 0 && blends[(size_t) dragging].get() == s)
        repaint();
}

void KnobRow::sliderDragStarted (juce::Slider* s)
{
    for (size_t i = 0; i < numBlends; ++i)
        if (blends[i].get() == s)
            dragging = (int) i;
    repaint();
}

void KnobRow::sliderDragEnded (juce::Slider*)
{
    dragging = -1;
    repaint();
}

} // namespace cymbalis::ui
