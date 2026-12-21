#include "JinglePanel.h"

#include "JingleDrawing.h"
#include "Jingles.h"

#include <cmath>

namespace cymbalis::ui
{

namespace
{
// Page units (UI_SPEC section 3): the header's ink top, the drawing's centre and scale (units per inch), the rows.
constexpr float kHeaderInkTop = 598.0f, kHeaderSpacing = 3.18f;
constexpr float kDrawingX = 200.0f, kDrawingY = 698.0f, kInch = 24.0f;
constexpr int kRowTop = 800, kRowStep = 48, kLabelX = 80, kSwitchX = 214, kRowH = 18;
constexpr float kLabelSpacing = 2.6f;
constexpr double kPi = 3.14159265358979323846;

juce::Colour steel (wire::Rgb c, bool lit)
{
    const float k = lit ? 0.78f : 0.4f; // a little darker than the ring on the cymbal; dimmer still while every ring is off
    return juce::Colour::fromFloatRGBA (c.r * k, c.g * k, c.b * k, 1.0f);
}
} // namespace

JinglePanel::Switch::Switch (const Fonts& f) : fonts (f) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void JinglePanel::Switch::setOn (bool o)
{
    if (o != on)
    {
        on = o;
        repaint();
    }
}

void JinglePanel::Switch::paint (juce::Graphics& g)
{
    const float x0 = kThumb, x1 = kThumb + kTrack, cy = kThumb + 1.0f;
    g.setColour (palette::rowOutline);
    g.fillRoundedRectangle (juce::Rectangle<float> (x0, cy - 2.0f, kTrack, 4.0f), 2.0f);
    const float pos = on ? x1 : x0;
    g.setColour (palette::bronze);
    g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (x0, cy - 2.0f, pos, cy + 2.0f), 2.0f);
    g.setColour (isMouseButtonDown() || isMouseOver() ? palette::label : palette::openOutline);
    g.fillEllipse (pos - kThumb, cy - kThumb, 2.0f * kThumb, 2.0f * kThumb);
    const auto ef = fonts.font (12.5f, 1.6f);
    drawInkText (g, ef, "OFF", { x0, cy + 10.0f }, on ? palette::secondary : palette::label);
    drawInkText (g, ef, "ON", { x1 - inkBounds (ef, "ON").getWidth(), cy + 10.0f }, on ? palette::label : palette::secondary);
}

void JinglePanel::Switch::mouseUp (const juce::MouseEvent& e)
{
    const bool to = e.mouseWasDraggedSinceMouseDown() ? e.position.x > kThumb + 0.5f * kTrack : ! on;
    repaint();
    if (to != on && onChange)
        onChange (to);
}

JinglePanel::JinglePanel (CymbalPageModel& m, const Fonts& f) : PageGroup (frameOrigin()), model (m), fonts (f)
{
    for (int r = 0; r < kMaxRings; ++r)
    {
        auto& sw = switches[(size_t) r];
        sw = std::make_unique<Switch> (fonts);
        // the track's left end at kSwitchX, its centre line on the row's middle; the end words under it
        sw->setBounds (fromPage ({ kSwitchX - (int) Switch::kThumb, kRowTop + r * kRowStep + kRowH / 2 - (int) Switch::kThumb - 1,
                                   (int) (Switch::kTrack + 2.0f * Switch::kThumb) + 1, 40 }));
        sw->onChange = [this, r] (bool o) {
            if (preset >= 0 && r < rings)
            {
                model.setJinglesOn (preset, r, o);
                update (preset);
            }
        };
        addChildComponent (*sw);
    }
}

JinglePanel::~JinglePanel() = default;

void JinglePanel::update (int p)
{
    bool changed = p != preset;
    preset = p;
    // Each ring's piece name (its part's piece), in ring order.
    int n = 0;
    for (int part = 0; part < partCount (p) && n < kMaxRings; ++part)
        if (jingleRing (p, part) == n)
        {
            const auto& info = kPresets[(size_t) p];
            const juce::String name = info.numParts > 0 ? info.pieces[(size_t) info.parts[(size_t) part].piece].name : info.name;
            changed = changed || names[(size_t) n] != name;
            names[(size_t) n] = name;
            ++n;
        }
    changed = changed || n != rings;
    rings = n;
    for (int r = 0; r < kMaxRings; ++r)
    {
        const bool shown = r < rings, o = shown && model.jinglesOn (p, r);
        changed = changed || o != on[(size_t) r];
        on[(size_t) r] = o;
        auto& sw = *switches[(size_t) r];
        sw.setVisible (shown);
        sw.setOn (o);
        sw.setTitle ("JINGLES " + names[(size_t) r]);
        sw.setDescription (o ? "ON" : "OFF");
    }
    if (changed)
        repaint();
}

void JinglePanel::paint (juce::Graphics& g)
{
    if (rings == 0)
        return;
    drawInPageUnits (g);
    const auto hf = fonts.font (kHeaderSize, kHeaderSpacing);
    drawInkText (g, hf, "JINGLES", { kDrawingX - 0.5f * inkBounds (hf, "JINGLES").getWidth(), kHeaderInkTop }, palette::label);

    // The ring from above (UI_SPEC section 11's sizes: 5" across, its band 0.44" wide, jingles 1.1" across), a pair at
    // the top and the rest every fifth of a turn, drawn as a wireframe (the owner, 2026-12-21: "darken the jingles a bit
    // and give more wireframe styling"): the band as rings across it and short spokes, each jingle as rings (its rim,
    // its cup, the rivet) and spokes, the lower jingle's rim peeking out below and right of its upper one.
    bool lit = false;
    for (int r = 0; r < rings; ++r)
        lit = lit || on[(size_t) r];
    const float R = 2.5f * kInch, hw = 0.22f * kInch, jr = 0.55f * kInch;
    const auto circle = [&] (float cx, float cy, float rad, float width) { g.drawEllipse (cx - rad, cy - rad, 2.0f * rad, 2.0f * rad, width); };
    g.setColour (steel (wire::jingleColour::ring, lit));
    for (int k = 0; k <= 3; ++k)
        circle (kDrawingX, kDrawingY, R - hw + 2.0f * hw * (float) k / 3.0f, k == 0 || k == 3 ? 1.0f : 0.6f);
    for (int k = 0; k < 72; ++k)
    {
        const float a = (float) (2.0 * kPi * k / 72.0), c = std::cos (a), sn = std::sin (a);
        g.drawLine (kDrawingX + (R - hw) * c, kDrawingY + (R - hw) * sn, kDrawingX + (R + hw) * c, kDrawingY + (R + hw) * sn, 0.5f);
    }
    const auto jingle = [&] (float x, float y, wire::Rgb rim, bool upper) {
        g.setColour (palette::background);
        g.fillEllipse (x - jr, y - jr, 2.0f * jr, 2.0f * jr);
        g.setColour (steel (rim, lit));
        circle (x, y, jr, 1.0f);
        if (! upper)
            return;
        for (const float f : { 0.78f, 0.6f })
            circle (x, y, f * jr, 0.5f);
        circle (x, y, 0.45f * jr, 0.9f); // the cup
        for (int k = 0; k < 16; ++k)
        {
            const float a = (float) (2.0 * kPi * k / 16.0), c = std::cos (a), sn = std::sin (a);
            g.drawLine (x + 0.45f * jr * c, y + 0.45f * jr * sn, x + jr * c, y + jr * sn, 0.5f);
        }
        circle (x, y, 0.22f * jr, 0.5f);
        g.setColour (steel (wire::jingleColour::rivet, lit));
        circle (x, y, std::max (1.4f, 0.12f * jr), 1.0f); // the rivet
    };
    for (int p = 0; p < wire::kJinglePairs; ++p)
    {
        const double th = 0.5 * kPi + 2.0 * kPi * p / wire::kJinglePairs;
        const float x = kDrawingX + R * (float) std::cos (th), y = kDrawingY - R * (float) std::sin (th);
        jingle (x + 1.5f, y + 1.5f, wire::jingleColour::lower, false);
        jingle (x, y, wire::jingleColour::upper, true);
    }

    // Each ring's row: its piece's name, then its switch (a child component).
    const auto lf = fonts.font (kRowSize, kLabelSpacing);
    for (int r = 0; r < rings; ++r)
        drawValueLeft (g, lf, names[(size_t) r], juce::Rectangle<float> ((float) kLabelX, (float) (kRowTop + r * kRowStep), 120.0f, (float) kRowH),
                       palette::secondary);
}

} // namespace cymbalis::ui
