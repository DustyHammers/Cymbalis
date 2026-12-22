#include "SizzlePanel.h"

#include "ChainDrawing.h"
#include "JingleDrawing.h"
#include "SlotTable.h"

#include <cmath>
#include <cstring>

namespace cymbalis::ui
{

namespace
{
// Page units (UI_SPEC section 3): the header's ink top, the sizzler's centre and sizes, the strand, the switch.
constexpr float kHeaderInkTop = 598.0f, kHeaderSpacing = 3.18f, kHeaderX = 200.0f;
constexpr float kSizzlerX = 96.0f, kSizzlerY = 676.0f, kHousing = 22.0f, kRing = 18.5f, kHole = 4.0f;
constexpr double kClipAngle = -28.0 * 3.14159265358979323846 / 180.0; // the clip, up and right of the housing
constexpr float kBead = 4.6f, kBeadStep = 9.5f;
constexpr int kSwitchX = 152, kSwitchMid = 809; // the track's left end (centred on x 200), its centre line
constexpr double kPi = 3.14159265358979323846;

juce::Colour shade (wire::Rgb c, float k) { return juce::Colour::fromFloatRGBA (c.r * k, c.g * k, c.b * k, 1.0f); }

// The strand's path from the clip's tip: out and round, flattened (the mockup's sweep), t 0 .. 1.
juce::Point<float> strandAt (double t)
{
    const double r = 31.0 + 175.0 * t, a = kClipAngle + 1.05 * t;
    return { kSizzlerX + (float) (r * std::cos (a)), kSizzlerY + (float) (r * std::sin (a) * 0.62 + 8.0 * t) };
}
} // namespace

bool sizzlePanelFor (int preset) noexcept
{
    if (preset < 0 || preset >= kNumPresets)
        return false;
    for (const char* id : kSizzlePanelPresets)
        if (std::strcmp (kPresets[(size_t) preset].id, id) == 0)
            return true;
    return false;
}

SizzlePanel::SizzlePanel (CymbalPageModel& m, const Fonts& f) : PageGroup (frameOrigin()), model (m), fonts (f)
{
    slide = std::make_unique<SlideSwitch> (fonts);
    slide->setBounds (fromPage ({ kSwitchX - (int) SlideSwitch::kThumb, kSwitchMid - (int) SlideSwitch::kThumb - 1,
                                  (int) (SlideSwitch::kTrack + 2.0f * SlideSwitch::kThumb) + 1, 40 }));
    slide->setTitle ("SIZZLE");
    slide->onChange = [this] (bool o) {
        if (preset >= 0)
        {
            model.setChainOn (preset, o);
            update (preset);
        }
    };
    addAndMakeVisible (*slide);

    // The beads, kBeadStep apart along the path (20 of them).
    beads.push_back (strandAt (0.0));
    for (double t = 0.0; t < 1.0;)
    {
        t += 0.0005;
        const auto p = strandAt (t);
        if (p.getDistanceFrom (beads.back()) >= kBeadStep)
            beads.push_back (p);
    }
}

SizzlePanel::~SizzlePanel() = default;

void SizzlePanel::update (int p)
{
    const bool o = model.presetHasChain (p) && model.chainOn (p);
    const bool changed = p != preset || o != on;
    preset = p;
    on = o;
    slide->setOn (o);
    slide->setDescription (o ? "ON" : "OFF");
    if (changed)
        repaint();
}

void SizzlePanel::paint (juce::Graphics& g)
{
    drawInPageUnits (g);
    const auto hf = fonts.font (kHeaderSize, kHeaderSpacing);
    drawInkText (g, hf, "SIZZLE", { kHeaderX - 0.5f * inkBounds (hf, "SIZZLE").getWidth(), kHeaderInkTop }, palette::label);

    // A wireframe, darker than the chain on the cymbal; dimmer still while the chain is off.
    const float k = on ? 0.78f : 0.4f;
    const auto steel = shade (wire::jingleColour::ring, k), steelDim = shade (wire::jingleColour::ring, k * 0.6f),
               spoke = shade (wire::jingleColour::ring, k * 0.45f);
    const auto circle = [&] (float x, float y, float r, float w) { g.drawEllipse (x - r, y - r, 2.0f * r, 2.0f * r, w); };

    // The sizzler from above: its housing, the ring round its top, spokes in to its hole, and the clip.
    g.setColour (palette::background);
    g.fillEllipse (kSizzlerX - kHousing, kSizzlerY - kHousing, 2.0f * kHousing, 2.0f * kHousing);
    g.setColour (steel);
    circle (kSizzlerX, kSizzlerY, kHousing, 1.1f);
    g.setColour (steelDim);
    circle (kSizzlerX, kSizzlerY, kRing, 0.7f);
    g.setColour (spoke);
    for (int i = 0; i < 12; ++i)
    {
        const float a = (float) (2.0 * kPi * i / 12.0);
        g.drawLine (kSizzlerX + kHole * std::cos (a), kSizzlerY + kHole * std::sin (a), kSizzlerX + kRing * std::cos (a),
                    kSizzlerY + kRing * std::sin (a), 0.5f);
    }
    g.setColour (steel);
    circle (kSizzlerX, kSizzlerY, kHole, 1.0f);
    {
        juce::Path clip;
        clip.addRectangle (-2.0f, -5.0f, 11.0f, 10.0f);
        clip.applyTransform (juce::AffineTransform::rotation ((float) kClipAngle)
                                 .translated (kSizzlerX + kHousing * (float) std::cos (kClipAngle), kSizzlerY + kHousing * (float) std::sin (kClipAngle)));
        g.strokePath (clip, juce::PathStrokeType (1.0f));
    }

    // The strand: the link wire through the beads, then each bead as a wire sphere (its outline, equator and meridian).
    juce::Path link;
    link.startNewSubPath (beads.front());
    for (size_t i = 1; i < beads.size(); ++i)
        link.lineTo (beads[i]);
    g.setColour (shade (wire::chainColour::wire, k));
    g.strokePath (link, juce::PathStrokeType (1.0f));
    const auto bead = shade (wire::chainColour::bead, k);
    for (const auto& b : beads)
    {
        g.setColour (palette::background);
        g.fillEllipse (b.x - kBead, b.y - kBead, 2.0f * kBead, 2.0f * kBead);
        g.setColour (bead);
        circle (b.x, b.y, kBead, 0.9f);
        g.drawEllipse (b.x - kBead, b.y - 0.38f * kBead, 2.0f * kBead, 0.76f * kBead, 0.6f);
        g.drawEllipse (b.x - 0.38f * kBead, b.y - kBead, 0.76f * kBead, 2.0f * kBead, 0.6f);
    }
}

} // namespace cymbalis::ui
