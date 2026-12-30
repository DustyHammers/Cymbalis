#include "VelocityMapWindow.h"

#include <algorithm>
#include <cmath>

namespace cymbalis::ui
{

namespace
{
const juce::String kDot = juce::String::fromUTF8 ("\xc2\xb7");
const juce::Colour kWindowFill { 0xff121110 };
const juce::Colour kGlow { 0xfff6e8c8 };
constexpr double kHitFadeS = 1.2;
constexpr float kVelocityFloor = 100.0f; // vf (UI_SPEC section 9), in velocity units

enum class Anchor
{
    left,
    centre,
    right
};
void drawAt (juce::Graphics& g, const juce::Font& f, const juce::String& text, float x, float y, juce::Colour c, Anchor anchor = Anchor::left)
{
    if (text.isEmpty())
        return;
    const auto b = inkBounds (f, text);
    const float left = anchor == Anchor::left ? x : (anchor == Anchor::centre ? x - b.getWidth() * 0.5f : x - b.getWidth());
    drawInkText (g, f, text, { left, y }, c);
}

} // namespace

// ---- MapButton

MapButton::MapButton (const Fonts& f) : fonts (f)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("VELOCITY MAP");
}

void MapButton::setOpen (bool o)
{
    if (o != open)
    {
        open = o;
        repaint();
    }
}

void MapButton::paint (juce::Graphics& g)
{
    drawBoxOutline (g, getLocalBounds(),
                    isMouseButtonDown() ? palette::openOutline : (isMouseOver() || open ? palette::bronze : palette::boxOutline));
    drawValue (g, fonts.font (kRowSize, 2.6f), open ? "VELOCITY MAP  <" : "VELOCITY MAP  >", getLocalBounds().toFloat(),
               open ? palette::openOutline : palette::label);
}

void MapButton::mouseUp (const juce::MouseEvent& e)
{
    repaint();
    if (e.mouseWasClicked() && onClick)
        onClick();
}

// ---- VelocityMapWindow

// VELOCITY SENSITIVITY's slider as Modalis's TUNING rows draw theirs (Modalis's editor, TuneRow::Look):
// a 4-unit track, the bronze fill from its left to the thumb, the round thumb (7 units), lit while held.
struct VelocityMapWindow::SensLook final : public juce::LookAndFeel_V4
{
    static constexpr float kThumbRadius = 7.0f;
    int getSliderThumbRadius (juce::Slider&) override { return (int) kThumbRadius; }
    void drawLinearSlider (juce::Graphics& g, int x, int, int width, int, float pos, float, float, const juce::Slider::SliderStyle,
                           juce::Slider& s) override
    {
        const float cy = 8.0f;
        g.setColour (palette::rowOutline);
        g.fillRoundedRectangle (juce::Rectangle<float> ((float) x, cy - 2.0f, (float) width, 4.0f), 2.0f);
        g.setColour (palette::bronze);
        g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom ((float) x, cy - 2.0f, std::max ((float) x, pos), cy + 2.0f), 2.0f);
        g.setColour (s.isMouseButtonDown() ? palette::label : palette::openOutline);
        g.fillEllipse (pos - kThumbRadius, cy - kThumbRadius, 2.0f * kThumbRadius, 2.0f * kThumbRadius);
    }
};

VelocityMapWindow::VelocityMapWindow (CymbalPageModel& m, const Fonts& f) : model (m), fonts (f), sensLook (std::make_unique<SensLook>())
{
    sensSlider.setSliderStyle (juce::Slider::LinearHorizontal);
    sensSlider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    sensSlider.setScrollWheelEnabled (false);
    sensSlider.setLookAndFeel (sensLook.get());
    sensSlider.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
    sensSlider.setTitle ("VELOCITY SENSITIVITY");
    auto& param = model.knobParameter (CymbalPageModel::KnobId::velocitySensitivity);
    sensAttachment = std::make_unique<juce::SliderParameterAttachment> (param, sensSlider, nullptr);
    sensSlider.setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
    const float r = SensLook::kThumbRadius, x0 = sensTrackLeft();
    sensSlider.setBounds (juce::roundToInt (x0 - r), (int) kSensTop + 1, juce::roundToInt (kSensTrackRight - x0 + 2.0f * r), 16);
    addAndMakeVisible (sensSlider);

    // The FOOT and SPLASH tabs' pedal values (the TUNING page's ranges, whole numbers as it shows them).
    using V = CymbalPageModel::PedalValue;
    struct Spec
    {
        V id;
        const char *label, *unit, *note;
        double lo, hi;
        int tab;
    };
    const Spec specs[] = {
        { V::footRearm, "FOOT RE-ARM", "%", "HOW FAR THE PEDAL LIFTS BEFORE THE NEXT FOOT", kHhFootRearmMin, kHhFootRearmMax, -2 },
        { V::footShut, "FOOT AT SHUT", "ms", "A SLOW CLOSE'S CHICK WAITS FOR THE SHUT, UP TO THIS (0: OFF)", 0.0, kHhFootShutMax, -2 },
        { V::splashWindow, "SPLASH WINDOW", "ms", "HOW SOON A REOPEN COUNTS AS A SPLASH", kHhSplashWindowMin, kHhSplashWindowMax, -3 },
        { V::splashReopen, "SPLASH REOPEN", "%", "HOW FAR THE PEDAL REOPENS FOR A SPLASH", kHhSplashReopenMin, kHhSplashReopenMax, -3 },
        { V::splashSoften, "SPLASH SOFTEN", "dB", "HOW SOFTLY A SLOW SPLASH SWELLS IN (0 dB: OFF)", kHhSplashSoftenMin, 0.0, -3 },
    };
    for (const auto& sp : specs)
    {
        auto row = std::make_unique<PedalRow>();
        row->id = sp.id;
        row->label = sp.label;
        row->unit = sp.unit;
        row->note = sp.note;
        row->lo = sp.lo;
        row->hi = sp.hi;
        row->tabSlot = sp.tab;
        row->negated = sp.id == V::splashSoften; // as the approved mockup: 0 dB (off) at the left, more softening to the right
        auto& sl = row->slider;
        sl.setSliderStyle (juce::Slider::LinearHorizontal);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        sl.setScrollWheelEnabled (false);
        sl.setLookAndFeel (sensLook.get());
        sl.setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
        sl.setTitle (sp.label);
        if (row->negated)
            sl.setRange (-sp.hi, -sp.lo, 1.0);
        else
            sl.setRange (sp.lo, sp.hi, 1.0);
        auto* rp = row.get();
        sl.onValueChange = [this, rp] {
            if (! syncing)
                model.setPedalValue (rp->id, rp->value());
            repaint();
        };
        addChildComponent (sl);
        pedalRows.push_back (std::move (row));
    }
}

VelocityMapWindow::~VelocityMapWindow()
{
    sensAttachment.reset();
    sensSlider.setLookAndFeel (nullptr);
    for (auto& r : pedalRows)
        r->slider.setLookAndFeel (nullptr);
}

// The pedal rows' sliders from the model (their values and their double-click: the baked value).
void VelocityMapWindow::syncPedalRows()
{
    const juce::ScopedValueSetter<bool> guard (syncing, true);
    for (auto& r : pedalRows)
        if (r->shown)
        {
            const double sign = r->negated ? -1.0 : 1.0;
            r->slider.setDoubleClickReturnValue (true, sign * model.pedalValueBaked (r->id));
            if (r->slider.getThumbBeingDragged() < 0 && ! juce::exactlyEqual (r->value(), model.pedalValue (r->id)))
                r->slider.setValue (sign * model.pedalValue (r->id), juce::dontSendNotification);
        }
}

// The slider starts 26 right of its label's ink.
float VelocityMapWindow::sensTrackLeft() const
{
    return kSensX0 + inkBounds (fonts.font (kRowSize, 2.6f), "VELOCITY SENSITIVITY").getWidth() + 26.0f;
}

bool VelocityMapWindow::sensChanged() const
{
    const auto& p = model.knobParameter (CymbalPageModel::KnobId::velocitySensitivity);
    return std::abs (p.getValue() - p.getDefaultValue()) > 1.0e-4f;
}

void VelocityMapWindow::resetSens()
{
    auto& p = model.knobParameter (CymbalPageModel::KnobId::velocitySensitivity);
    p.beginChangeGesture();
    p.setValueNotifyingHost (p.getDefaultValue());
    p.endChangeGesture();
}

// Modalis's TUNING row: a bronze mark at the left while the value isn't its default, the label, - and + under the
// slider's ends, the value in its box, and the reset arrow (bronze while the value isn't its default).
void VelocityMapWindow::paintSens (juce::Graphics& g)
{
    const float y = kSensTop;
    const bool changed = sensChanged();
    if (changed)
    {
        g.setColour (palette::bronze);
        g.fillRect (juce::Rectangle<float> (18.0f, y - 4.0f, 4.0f, 27.0f));
    }
    drawInkText (g, fonts.font (kRowSize, 2.6f), "VELOCITY SENSITIVITY", { kSensX0, y + 4.0f }, palette::label);
    g.setColour (palette::secondary);
    const float x0 = sensTrackLeft(), x1 = kSensTrackRight;
    g.fillRect (juce::Rectangle<float> (x0 - 5.5f, y + 27.0f, 11.0f, 1.0f)); // -
    g.fillRect (juce::Rectangle<float> (x1 - 5.0f, y + 26.5f, 10.0f, 1.0f)); // +
    g.fillRect (juce::Rectangle<float> (x1 - 0.5f, y + 22.5f, 1.0f, 9.0f));
    const auto box = sensBox();
    g.setColour (palette::popup);
    g.fillRect (box);
    drawBoxOutline (g, box, palette::rowOutline);
    const auto text = model.knobParameter (CymbalPageModel::KnobId::velocitySensitivity).getCurrentValueAsText();
    drawAt (g, fonts.font (kRowSize, 1.2f), text, (float) box.getRight() - 10.0f, y + 4.0f, palette::label, Anchor::right);
    const juce::Point<float> c (kSensResetX, y + 9.0f);
    const auto colour = changed ? palette::bronze : (sensResetOver ? palette::label : palette::secondary);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 8.0f, 8.0f, 0.0f, juce::degreesToRadians (-70.0f), juce::degreesToRadians (200.0f), true);
    g.setColour (colour);
    g.strokePath (arc, juce::PathStrokeType (2.0f));
    juce::Path tri;
    tri.addTriangle (c.x + 3.0f, c.y - 12.0f, c.x + 9.0f, c.y - 8.0f, c.x + 3.0f, c.y - 3.0f);
    g.fillPath (tri);
}

void VelocityMapWindow::visibilityChanged()
{
    if (isVisible())
    {
        refreshFromModel();
        startTimerHz (30);
    }
    else
        stopTimer();
}

void VelocityMapWindow::refreshFromModel()
{
    const int p = model.presetIndex();
    const bool presetChanged = p != preset;
    preset = p;
    if (drag == Drag::none)
        map = model.velocityMap();
    if (presetChanged)
    {
        sel = {};
        lit.clear();
        tab = 0;
        layout();
    }
    shownSwell = model.rowStandardSwell (slot());
    syncPedalRows();
    repaint();
}

// The drum window's lanes: HIT STRENGTH at 104, 180 high, and the row's lane at 326, 180 high, or a lane alone, 402
// high. The tabs choose the row (or PEDAL); where they don't fit right of the title they take a line under it and the
// lanes move 30 down (HIT STRENGTH and the row's lane 165 high each).
void VelocityMapWindow::layout()
{
    lanes.clear();
    areas.clear();
    tabNames.clear();
    tabSlot.clear();
    tabAreas.clear();
    if (preset < 0 || preset >= kNumPresets)
        return;
    for (int s = 0; s < kNumSlots; ++s)
        if (rowPlays (preset, s))
        {
            tabNames.push_back (rowLabel (preset, s));
            tabSlot.push_back (s);
        }
    if (mapHasPedal (preset))
    {
        tabNames.push_back ("PEDAL");
        tabSlot.push_back (-1);
        tabNames.push_back ("FOOT"); // since 2026-12-30
        tabSlot.push_back (-2);
        tabNames.push_back ("SPLASH");
        tabSlot.push_back (-3);
    }
    tab = juce::jlimit (0, juce::jmax (0, (int) tabSlot.size() - 1), tab);

    const auto headerFont = fonts.font (kRowSize, 2.6f), lineFont = fonts.font (kRowSize, 1.6f);
    float need = 0.0f;
    for (const auto& n : tabNames)
        need += inkBounds (headerFont, n).getWidth() + 26.0f;
    tabLine = need > (float) closeArea().getX() - 22.0f - kTabsLeft;
    shift = tabLine ? 30.0f : 0.0f;
    const float x = kPlotX, w = kPlotW, h2 = tabLine ? 165.0f : 180.0f;
    const juce::Rectangle<float> top { x, 104.0f + shift, w, h2 }, lower { x, 104.0f + shift + h2 + 42.0f, w, h2 },
        tall { x, 104.0f + shift, w, 402.0f - shift };
    const int s = slot();
    if (s == -2 || s == -3) // FOOT, SPLASH: the curve on top, the pedal values under it
    {
        lanes = { s == -2 ? Lane::foot : Lane::splash };
        areas = { top };
    }
    else if (s < 0 && ! tabSlot.empty())
    {
        lanes = { Lane::pedal };
        areas = { tall };
    }
    else if (s == kBell1MapSlot && mapHasBell1 (preset))
    {
        lanes = { Lane::strength, Lane::bell1 };
        areas = { top, lower };
    }
    else if (s == kBell2MapSlot && mapHasBell2 (preset))
    {
        lanes = { Lane::strength, Lane::bell2 };
        areas = { top, lower };
    }
    else if (s >= 0 && mapHasSwell (preset, s))
    {
        lanes = { Lane::strength, Lane::swell };
        areas = { top, lower };
    }
    else
    {
        lanes = { Lane::strength };
        areas = { tall };
    }

    // the chosen tab's pedal values under its curve, 60 apart, in VELOCITY SENSITIVITY's slider place across
    {
        const bool values = (s == -2 || s == -3) && model.hasPedalValues();
        float y = values ? top.getBottom() + 56.0f : 0.0f;
        const float r = SensLook::kThumbRadius, x0 = sensTrackLeft();
        for (auto& row : pedalRows)
        {
            row->shown = values && row->tabSlot == s;
            if (row->shown)
            {
                row->y = y;
                row->slider.setBounds (juce::roundToInt (x0 - r), (int) y + 1, juce::roundToInt (kSensTrackRight - x0 + 2.0f * r), 16);
                y += 60.0f;
            }
            row->slider.setVisible (row->shown);
        }
        syncPedalRows();
    }

    tabAreas.resize (tabNames.size());
    if (tabLine) // under the title, spread evenly from x 28 to 672
    {
        float total = 0.0f;
        for (const auto& n : tabNames)
            total += inkBounds (lineFont, n).getWidth() + 12.0f;
        const float gap = tabNames.size() > 1 ? juce::jmax (4.0f, (644.0f - total) / (float) (tabNames.size() - 1)) : 0.0f;
        float left = 28.0f;
        for (size_t k = 0; k < tabNames.size(); ++k)
        {
            const float tw = inkBounds (lineFont, tabNames[k]).getWidth();
            tabAreas[k] = juce::Rectangle<float> (left, 56.0f, tw + 12.0f, 30.0f).toNearestInt();
            left += tw + 12.0f + gap;
        }
    }
    else // right-aligned before the close
    {
        float right = (float) closeArea().getX() - 22.0f;
        for (int k = (int) tabNames.size() - 1; k >= 0; --k)
        {
            const float tw = inkBounds (headerFont, tabNames[(size_t) k]).getWidth();
            tabAreas[(size_t) k] = juce::Rectangle<float> (right - tw - 6.0f, 22.0f, tw + 12.0f, 30.0f).toNearestInt();
            right -= tw + 26.0f;
        }
    }
}

void VelocityMapWindow::choose (int t)
{
    if (t == tab)
        return;
    tab = t;
    sel = {};
    layout();
    shownSwell = model.rowStandardSwell (slot());
    repaint();
}

// A lane's points: HIT STRENGTH and EDGE SWELL are the chosen row's.
std::vector<velmap::VelPoint>& VelocityMapWindow::points (Lane l)
{
    const auto row = (size_t) juce::jmax (0, slot());
    const auto b = (size_t) juce::jmax (0, bow());
    if (l == Lane::foot || l == Lane::splash)
        return l == Lane::foot ? map.foot : map.splash;
    return l == Lane::strength ? map.strength[row] : l == Lane::bell1 ? map.bell1 : l == Lane::bell2 ? map.bell2 : l == Lane::swell ? map.swell[b] : map.pedal;
}
const std::vector<velmap::VelPoint>& VelocityMapWindow::points (Lane l) const
{
    if (l == Lane::foot || l == Lane::splash)
        return l == Lane::foot ? map.foot : map.splash;
    const auto row = (size_t) juce::jmax (0, slot());
    const auto b = (size_t) juce::jmax (0, bow());
    return l == Lane::strength ? map.strength[row] : l == Lane::bell1 ? map.bell1 : l == Lane::bell2 ? map.bell2 : l == Lane::swell ? map.swell[b] : map.pedal;
}

float VelocityMapWindow::xOf (int lane, float v) const
{
    const auto a = area (lane);
    return ccAxis (lane) ? a.getX() + v / 127.0f * a.getWidth() : a.getX() + (v - 1.0f) / 126.0f * a.getWidth();
}
float VelocityMapWindow::vAt (int lane, float x) const
{
    const auto a = area (lane);
    return ccAxis (lane) ? (x - a.getX()) / a.getWidth() * 127.0f : 1.0f + (x - a.getX()) / a.getWidth() * 126.0f;
}

float VelocityMapWindow::knob (CymbalPageModel::KnobId id) const
{
    auto& p = model.knobParameter (id);
    return p.convertFrom0to1 (p.getValue());
}
float VelocityMapWindow::sens() const { return knob (CymbalPageModel::KnobId::velocitySensitivity); }

// HIT STRENGTH as played: vf + s (y - vf), in velocity units. BELL: the knob plus the offset, 0 (BELL)
// .. 1 (BOW). EDGE SWELL: the share. PEDAL: the opening's CC.
float VelocityMapWindow::shown (Lane l, float y) const
{
    switch (l)
    {
        case Lane::strength:
            return (juce::jlimit (1.0f, 127.0f, kVelocityFloor + sens() * (y - kVelocityFloor)) - 1.0f) / 126.0f;
        case Lane::bell1:
        case Lane::bell2: return juce::jlimit (0.0f, 1.0f, knob (CymbalPageModel::KnobId::blendPosition1) + y);
        case Lane::swell: return juce::jlimit (0.0f, 1.0f, y);
        case Lane::pedal: return juce::jlimit (0.0f, 1.0f, y / 127.0f);
        case Lane::foot:
        case Lane::splash: return (juce::jlimit (1.0f, 127.0f, y) - 1.0f) / 126.0f; // no VELOCITY SENSITIVITY on the pedal
    }
    return 0.0f;
}

// A point's stored value for the mouse at f (0 .. 1 up its lane); unchanged where VELOCITY SENSITIVITY at 0
// flattens HIT STRENGTH.
float VelocityMapWindow::stored (Lane l, float f, float current) const
{
    f = juce::jlimit (0.0f, 1.0f, f);
    switch (l)
    {
        case Lane::strength:
        {
            const float s = sens();
            if (s < 0.005f)
                return current;
            return juce::jlimit (1.0f, 127.0f, kVelocityFloor + ((1.0f + f * 126.0f) - kVelocityFloor) / s);
        }
        case Lane::bell1:
        case Lane::bell2: return juce::jlimit (-1.0f, 1.0f, f - knob (CymbalPageModel::KnobId::blendPosition1));
        case Lane::swell: return f;
        case Lane::pedal: return f * 127.0f;
        case Lane::foot:
        case Lane::splash: return 1.0f + f * 126.0f;
    }
    return current;
}

// The chosen bow row's tuned swell at an incoming velocity, as the engine plays it (before HIT VARIATION): the share
// at the velocity the row's HIT STRENGTH and VELOCITY SENSITIVITY strike it with.
float VelocityMapWindow::standardShare (float vin) const
{
    const auto& sw = shownSwell;
    if (! (sw.amountPct > 0.0))
        return 0.0f;
    const float struck = juce::jlimit (1.0f, 127.0f, velmap::evalVelCurve (map.strength[(size_t) juce::jmax (0, slot())], vin));
    const double v = juce::jlimit (0.0, 1.0, (kVelocityFloor + sens() * (struck - kVelocityFloor)) / 127.0);
    if (! (v > sw.from))
        return 0.0f;
    const double x = juce::jlimit (0.0, 1.0, (v - sw.from) / (1.0 - sw.from));
    return (float) (sw.amountPct / 100.0 * x * x * (3.0 - 2.0 * x));
}

float VelocityMapWindow::curveShown (int lane, float v) const
{
    const Lane l = lanes[(size_t) lane];
    if (l == Lane::swell && ! swellEdited())
        return standardShare (v);
    return shown (l, velmap::evalVelCurve (points (l), v));
}

juce::Point<float> VelocityMapWindow::pointPos (int lane, int i) const
{
    const Lane l = lanes[(size_t) lane];
    const auto& q = points (l)[(size_t) i];
    return { xOf (lane, q.x), laneY (lane, shown (l, q.y)) };
}

VelocityMapWindow::Sel VelocityMapWindow::pointAt (juce::Point<float> m) const
{
    Sel best;
    float bestD = 10.0f;
    for (int lane = 0; lane < (int) lanes.size(); ++lane)
    {
        if (lanes[(size_t) lane] == Lane::swell && ! swellEdited())
            continue; // the tuned swell has no points until edited
        const int n = (int) points (lanes[(size_t) lane]).size();
        for (int i = 0; i < n; ++i)
            if (const float d = pointPos (lane, i).getDistanceFrom (m); d <= bestD)
            {
                bestD = d;
                best = { lane, i };
            }
    }
    return best;
}

// The tuned swell as points: 0 up to where it starts, then three points along it to 127 (the curve through them
// close to the smoothstep), so that editing starts from what plays.
void VelocityMapWindow::editSwell()
{
    if (swellEdited() || bow() < 0)
        return;
    int start = 1;
    while (start < 127 && standardShare ((float) (start + 1)) <= 0.0f)
        ++start;
    std::vector<velmap::VelPoint> pts { { 1.0f, 0.0f } };
    if (start >= 127)
        pts.push_back ({ 127.0f, 0.0f });
    else
    {
        if (start > 1)
            pts.push_back ({ (float) start, 0.0f });
        for (float t : { 0.33f, 0.67f })
        {
            const float x = std::round ((float) start + t * (127.0f - (float) start));
            if (x > pts.back().x && x < 127.0f)
                pts.push_back ({ x, standardShare (x) });
        }
        pts.push_back ({ 127.0f, standardShare (127.0f) });
    }
    map.swell[(size_t) bow()] = pts;
    map.swellEdited[(size_t) bow()] = true;
}

void VelocityMapWindow::push()
{
    model.setVelocityMap (map);
    map = model.velocityMap();
    if (sel.lane >= 0 && sel.index >= (int) points (lanes[(size_t) sel.lane]).size())
        sel = {};
    repaint();
}

void VelocityMapWindow::showHit (const HitEvent& e)
{
    if (! isVisible() || e.velocityIn < 0.0f)
        return;
    lit.push_back ({ juce::jlimit (1, 127, juce::roundToInt (e.velocityIn * 127.0f)), e.velocity, (int) e.slot, e.position, e.share,
                     juce::Time::getMillisecondCounterHiRes() });
    if (lit.size() > 16)
        lit.erase (lit.begin());
    repaint();
}

void VelocityMapWindow::timerCallback()
{
    if (model.presetIndex() != preset)
        refreshFromModel();
    bool again = false;
    if (! lit.empty())
    {
        const double now = juce::Time::getMillisecondCounterHiRes();
        lit.erase (std::remove_if (lit.begin(), lit.end(), [now] (const LitHit& h) { return now - h.startMs > kHitFadeS * 1000.0; }),
                   lit.end());
        again = true;
    }
    // a map loaded with a session, or a knob or the tuned swell moved
    if (drag == Drag::none && model.velocityMap() != map)
    {
        map = model.velocityMap();
        if (sel.lane >= 0 && sel.index >= (int) points (lanes[(size_t) sel.lane]).size())
            sel = {};
        again = true;
    }
    const float s = sens(), b1 = knob (CymbalPageModel::KnobId::blendPosition1), b2 = knob (CymbalPageModel::KnobId::blendPosition2);
    const auto sw = model.rowStandardSwell (slot());
    const auto same = [] (double a, double b) { return ! (a < b) && ! (b < a); };
    if (! same (s, shownSens) || ! same (b1, shownBlend1) || ! same (b2, shownBlend2) || ! same (sw.amountPct, shownSwell.amountPct)
        || ! same (sw.from, shownSwell.from))
    {
        shownSens = s;
        shownBlend1 = b1;
        shownBlend2 = b2;
        shownSwell = sw;
        again = true;
    }
    if (again)
        repaint();
    syncPedalRows(); // a session restored, or the TUNING page's values
}

// ---- mouse

void VelocityMapWindow::mouseMove (const juce::MouseEvent& e)
{
    const bool c = closeArea().contains (e.getPosition()), r = resetArea().contains (e.getPosition());
    const bool sr = sensResetArea().contains (e.position);
    if (sr != sensResetOver)
    {
        sensResetOver = sr;
        repaint();
    }
    bool pr = false;
    for (auto& row : pedalRows)
    {
        const bool over = row->shown && pedalResetArea (*row).contains (e.position);
        pr = pr || over;
        if (over != row->resetOver)
        {
            row->resetOver = over;
            repaint();
        }
    }
    int t = -1;
    for (int k = 0; k < (int) tabAreas.size(); ++k)
        if (tabAreas[(size_t) k].contains (e.getPosition()))
            t = k;
    if (c != closeOver || r != resetOver || t != tabOver)
    {
        closeOver = c;
        resetOver = r;
        tabOver = t;
        repaint();
    }
    setMouseCursor (c || r || sr || pr || t >= 0 || pointAt (e.position).lane >= 0 ? juce::MouseCursor::PointingHandCursor
                                                                               : juce::MouseCursor::NormalCursor);
}

void VelocityMapWindow::mouseExit (const juce::MouseEvent&)
{
    if (closeOver || resetOver || sensResetOver || tabOver >= 0)
    {
        closeOver = resetOver = sensResetOver = false;
        tabOver = -1;
        repaint();
    }
    for (auto& row : pedalRows)
        if (row->resetOver)
        {
            row->resetOver = false;
            repaint();
        }
}

void VelocityMapWindow::mouseDown (const juce::MouseEvent& e)
{
    drag = Drag::none;
    if (closeArea().contains (e.getPosition()))
    {
        drag = Drag::close;
        return;
    }
    for (int k = 0; k < (int) tabAreas.size(); ++k)
        if (tabAreas[(size_t) k].contains (e.getPosition()))
        {
            choose (k);
            drag = Drag::tab;
            return;
        }
    if (resetArea().contains (e.getPosition()))
    {
        drag = Drag::reset;
        resetDown = true;
        repaint();
        return;
    }
    if (sensResetArea().contains (e.position))
    {
        drag = Drag::sensReset;
        return;
    }
    for (int k = 0; k < (int) pedalRows.size(); ++k)
        if (pedalRows[(size_t) k]->shown && pedalResetArea (*pedalRows[(size_t) k]).contains (e.position))
        {
            drag = Drag::pedalReset;
            pedalResetDown = k;
            return;
        }
    sel = pointAt (e.position);
    if (sel.lane >= 0)
        drag = Drag::point;
    repaint();
}

void VelocityMapWindow::mouseDrag (const juce::MouseEvent& e)
{
    if (drag != Drag::point || sel.lane < 0)
        return;
    const Lane l = lanes[(size_t) sel.lane];
    auto& pts = points (l);
    auto& q = pts[(size_t) sel.index];
    if (sel.index > 0 && sel.index + 1 < (int) pts.size()) // the ends stay at their x
        q.x = (float) juce::jlimit ((int) pts[(size_t) sel.index - 1].x + 1, (int) pts[(size_t) sel.index + 1].x - 1,
                                    juce::roundToInt (vAt (sel.lane, e.position.x)));
    const auto a = area (sel.lane);
    q.y = stored (l, (a.getBottom() - e.position.y) / a.getHeight(), q.y);
    push();
}

void VelocityMapWindow::mouseUp (const juce::MouseEvent& e)
{
    if (drag == Drag::close && closeArea().contains (e.getPosition()) && onClose)
        onClose();
    else if (drag == Drag::reset)
    {
        resetDown = false;
        if (resetArea().contains (e.getPosition())) // the chosen tab's lanes back to standard
        {
            const CymbalVelocityMap standard;
            if (const int s = slot(); s >= 0)
            {
                map.strength[(size_t) s] = standard.strength[(size_t) s];
                if (s == kBell1MapSlot)
                    map.bell1 = standard.bell1;
                if (s == kBell2MapSlot)
                    map.bell2 = standard.bell2;
                if (const int b = bow(); b >= 0)
                {
                    map.swell[(size_t) b] = standard.swell[(size_t) b];
                    map.swellEdited[(size_t) b] = false;
                }
            }
            else if (s == -2)
                map.foot = standard.foot;
            else if (s == -3)
                map.splash = standard.splash;
            else
                map.pedal = standard.pedal;
            sel = {};
            push();
        }
        repaint();
    }
    else if (drag == Drag::sensReset && sensResetArea().contains (e.position) && e.mouseWasClicked())
        resetSens();
    else if (drag == Drag::pedalReset && pedalResetDown >= 0 && e.mouseWasClicked())
    {
        auto& row = *pedalRows[(size_t) pedalResetDown];
        if (pedalResetArea (row).contains (e.position)) // its baked value
            row.slider.setValue ((row.negated ? -1.0 : 1.0) * model.pedalValueBaked (row.id), juce::sendNotificationSync);
    }
    pedalResetDown = -1;
    drag = Drag::none;
}

void VelocityMapWindow::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto hit = pointAt (e.position);
    if (hit.lane >= 0)
    {
        auto& pts = points (lanes[(size_t) hit.lane]);
        if (hit.index > 0 && hit.index + 1 < (int) pts.size())
        {
            pts.erase (pts.begin() + hit.index);
            sel = {};
            push();
        }
        return;
    }
    for (int lane = 0; lane < (int) lanes.size(); ++lane)
        if (area (lane).contains (e.position))
        {
            const Lane l = lanes[(size_t) lane];
            if (l == Lane::swell)
                editSwell();
            auto& pts = points (l);
            const float lo = ccAxis (lane) ? 1.0f : 2.0f;
            const float v = (float) juce::jlimit ((int) lo, 126, juce::roundToInt (vAt (lane, e.position.x)));
            auto it = std::lower_bound (pts.begin(), pts.end(), v, [] (const velmap::VelPoint& q, float x) { return q.x < x; });
            if (it != pts.end() && velmap::sameValue (it->x, v))
            {
                push();
                return;
            }
            const auto a = area (lane);
            const float y = stored (l, (a.getBottom() - e.position.y) / a.getHeight(), velmap::evalVelCurve (pts, v));
            sel = { lane, (int) (pts.insert (it, { v, y }) - pts.begin()) };
            push();
            return;
        }
}

// ---- drawing

void VelocityMapWindow::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds();
    g.setColour (kWindowFill);
    g.fillRect (b);
    drawBoxOutline (g, b, palette::boxOutline);
    drawInkText (g, fonts.font (kHeaderSize, 3.3f), "VELOCITY MAP", { 34.0f, 30.0f }, palette::label);
    // the tabs: the chosen one lit and underlined, as the page's CYMBAL / TUNING
    {
        const auto tabFont = fonts.font (kRowSize, tabLine ? 1.6f : 2.6f);
        for (int k = 0; k < (int) tabAreas.size(); ++k)
        {
            const auto r = tabAreas[(size_t) k].toFloat();
            const bool on = k == tab;
            drawAt (g, tabFont, tabNames[(size_t) k], r.getCentreX(), r.getY() + 9.0f,
                    on ? palette::label : (k == tabOver ? palette::label.withAlpha (0.8f) : palette::secondary), Anchor::centre);
            if (on)
            {
                g.setColour (palette::bronze);
                g.fillRect (juce::Rectangle<float> (r.getX() + 4.0f, r.getY() + 28.0f, r.getWidth() - 8.0f, 1.5f));
            }
        }
    }
    {
        const auto c = closeArea().toFloat().getCentre();
        g.setColour (closeOver ? palette::openOutline : palette::label);
        g.drawLine (c.x - 7.0f, c.y - 7.0f, c.x + 7.0f, c.y + 7.0f, 1.5f);
        g.drawLine (c.x - 7.0f, c.y + 7.0f, c.x + 7.0f, c.y - 7.0f, 1.5f);
    }
    const auto endFont = fonts.font (kRowSize, 2.0f);
    for (int lane = 0; lane < (int) lanes.size(); ++lane)
        paintLane (g, lane);

    // each axis under the last lane that uses it
    for (int lane = 0; lane < (int) lanes.size(); ++lane)
    {
        const bool lastOfAxis = lane + 1 == (int) lanes.size() || ccAxis (lane + 1) != ccAxis (lane);
        if (! lastOfAxis)
            continue;
        const auto a = area (lane);
        if (ccAxis (lane))
            for (int v : { 0, 16, 32, 48, 64, 80, 96, 112, 127 })
                drawAt (g, endFont, juce::String (v), xOf (lane, (float) v), a.getBottom() + 14.0f, palette::secondary, Anchor::centre);
        else
            for (int v : { 1, 16, 32, 48, 64, 80, 96, 112, 127 })
                drawAt (g, endFont, juce::String (v), xOf (lane, (float) v), a.getBottom() + 14.0f, palette::secondary, Anchor::centre);
    }

    // the selected point's readout, on its lane's title row at the right (left of RESET on HIT STRENGTH's); RESET,
    // small, at HIT STRENGTH's title; VELOCITY SENSITIVITY under the lanes
    juce::String readout;
    if (sel.lane >= 0 && sel.lane < (int) lanes.size() && sel.index >= 0 && sel.index < (int) points (lanes[(size_t) sel.lane]).size())
    {
        const Lane l = lanes[(size_t) sel.lane];
        const auto& q = points (l)[(size_t) sel.index];
        const float f = shown (l, q.y);
        const juce::String at = juce::String (l == Lane::pedal ? "CC " : "VEL ") + juce::String (juce::roundToInt (q.x)) + "  " + kDot + "  ";
        if (l == Lane::strength || l == Lane::foot || l == Lane::splash)
            readout = at + "PLAYS AS " + juce::String (juce::roundToInt (1.0f + f * 126.0f));
        else if (l == Lane::bell1 || l == Lane::bell2)
            readout = at + juce::String (juce::roundToInt (f * 100.0f)) + "% TO BOW";
        else if (l == Lane::swell)
            readout = at + juce::String (juce::roundToInt (f * 100.0f)) + "% TO EDGE";
        else
            readout = at + juce::String (juce::roundToInt (f * 100.0f)) + "% OPEN";
    }
    if (readout.isNotEmpty())
    {
        const auto a = area (sel.lane);
        const float right = sel.lane == 0 ? (float) resetArea().getX() - 14.0f : a.getRight();
        drawAt (g, endFont, readout, right, a.getY() - 26.0f, palette::openOutline, Anchor::right);
    }
    drawBoxOutline (g, resetArea(), resetDown ? palette::openOutline : (resetOver ? palette::bronze : palette::boxOutline));
    drawValue (g, fonts.font (12.5f, 1.6f), "RESET", resetArea().toFloat(), palette::label);
    paintSens (g);
    for (const auto& row : pedalRows)
        if (row->shown)
            paintPedalRow (g, *row);
}

// A pedal value's row, as VELOCITY SENSITIVITY's (paintSens; its slider is the component): a bronze mark at the left
// while it isn't the baked value, the label, - and + under the slider's ends, the value in its box, the reset arrow
// (bronze while it isn't the baked value), and a line under it saying what it does.
void VelocityMapWindow::paintPedalRow (juce::Graphics& g, const PedalRow& r)
{
    const float y = r.y;
    const double v = r.value();
    const bool changed = ! juce::approximatelyEqual (v, model.pedalValueBaked (r.id));
    if (changed)
    {
        g.setColour (palette::bronze);
        g.fillRect (juce::Rectangle<float> (18.0f, y - 4.0f, 4.0f, 27.0f));
    }
    drawInkText (g, fonts.font (kRowSize, 2.6f), r.label, { kSensX0, y + 4.0f }, palette::label);
    g.setColour (palette::secondary);
    const float x0 = sensTrackLeft(), x1 = kSensTrackRight;
    g.fillRect (juce::Rectangle<float> (x0 - 5.5f, y + 27.0f, 11.0f, 1.0f)); // -
    g.fillRect (juce::Rectangle<float> (x1 - 5.0f, y + 26.5f, 10.0f, 1.0f)); // +
    g.fillRect (juce::Rectangle<float> (x1 - 0.5f, y + 22.5f, 1.0f, 9.0f));
    const juce::Rectangle<int> box { 540, (int) y - 3, 72, 24 };
    g.setColour (palette::popup);
    g.fillRect (box);
    drawBoxOutline (g, box, palette::rowOutline);
    const juce::String text = juce::String (juce::roundToInt (v)) + " " + r.unit;
    drawAt (g, fonts.font (kRowSize, 1.2f), text, (float) box.getRight() - 10.0f, y + 4.0f, palette::label, Anchor::right);
    const juce::Point<float> c (kSensResetX, y + 9.0f);
    const auto colour = changed ? palette::bronze : (r.resetOver ? palette::label : palette::secondary);
    juce::Path arc;
    arc.addCentredArc (c.x, c.y, 8.0f, 8.0f, 0.0f, juce::degreesToRadians (-70.0f), juce::degreesToRadians (200.0f), true);
    g.setColour (colour);
    g.strokePath (arc, juce::PathStrokeType (2.0f));
    juce::Path tri;
    tri.addTriangle (c.x + 3.0f, c.y - 12.0f, c.x + 9.0f, c.y - 8.0f, c.x + 3.0f, c.y - 3.0f);
    g.fillPath (tri);
    drawAt (g, fonts.font (kRowSize - 3.0f, 1.2f), r.note, kSensX0, y + 38.0f, palette::secondary);
}

void VelocityMapWindow::paintLane (juce::Graphics& g, int lane)
{
    const Lane l = lanes[(size_t) lane];
    const auto a = area (lane);
    const auto endFont = fonts.font (kRowSize, 2.0f);
    const bool bellLane = l == Lane::bell1 || l == Lane::bell2;
    // the bell lanes as the drum window's: STRIKE POSITION (the tab says which bell row)
    const bool pedalStrength = l == Lane::foot || l == Lane::splash; // FOOT, SPLASH: velocity in, struck with
    const bool strengthLike = l == Lane::strength || pedalStrength;
    const char* name = l == Lane::foot ? "FOOT STRENGTH" : l == Lane::splash ? "SPLASH STRENGTH" : l == Lane::strength ? "HIT STRENGTH" : bellLane ? "STRIKE POSITION" : l == Lane::swell ? "EDGE SWELL" : "PEDAL";
    const char* top = strengthLike ? "HARD" : bellLane ? "BOW" : l == Lane::swell ? "EDGE" : "OPEN";
    const char* bottom = strengthLike ? "SOFT" : bellLane ? "BELL" : l == Lane::swell ? "BOW" : "CLOSED";
    drawAt (g, fonts.font (kRowSize, 2.6f), name, a.getX(), a.getY() - 26.0f, palette::label);
    if (pedalStrength && sel.lane != lane) // what its x axis is: the FOOT's velocity (the splash takes its FOOT's); the readout's place
        drawAt (g, endFont, "IN: PEDAL CLOSING SPEED", (float) resetArea().getX() - 14.0f, a.getY() - 26.0f, palette::secondary, Anchor::right);

    g.setColour (palette::divider);
    for (int v = 16; v < 127; v += 16)
        g.fillRect (juce::Rectangle<float> (xOf (lane, (float) v), a.getY(), 1.0f, a.getHeight()));
    for (int i = 1; i < 4; ++i)
        g.fillRect (juce::Rectangle<float> (a.getX(), a.getY() + a.getHeight() * (float) i / 4.0f, a.getWidth(), 1.0f));
    drawBoxOutline (g, a.toNearestInt().expanded (1), palette::rowOutline);
    drawAt (g, endFont, top, a.getX() - 14.0f, a.getY() - 5.0f, palette::secondary, Anchor::right);
    drawAt (g, endFont, bottom, a.getX() - 14.0f, a.getBottom() - 8.0f, palette::secondary, Anchor::right);

    const float dashes[] = { 3.0f, 5.0f };
    g.setColour (palette::secondary.withAlpha (0.6f));
    if (strengthLike) // as played without the map
        g.drawDashedLine ({ xOf (lane, 1.0f), laneY (lane, shown (l, 1.0f)), xOf (lane, 127.0f), laneY (lane, shown (l, 127.0f)) },
                          dashes, 2, 1.0f);
    else if (l == Lane::pedal) // the standard: CC 0 open .. CC 127 closed (since 2026-12-28)
        g.drawDashedLine ({ a.getX(), a.getY(), a.getRight(), a.getBottom() }, dashes, 2, 1.0f);
    else if (bellLane) // the knob's place
    {
        const float y = laneY (lane, knob (CymbalPageModel::KnobId::blendPosition1));
        g.drawDashedLine ({ a.getX(), y, a.getRight(), y }, dashes, 2, 1.0f);
    }

    // the curve as played, through its points
    const float x0 = ccAxis (lane) ? 0.0f : 1.0f;
    juce::Path line, fill;
    fill.startNewSubPath (a.getX(), a.getBottom());
    for (int k = 0; k <= 254; ++k)
    {
        const float v = x0 + (float) k * 0.5f;
        if (v > 127.0f)
            break;
        const juce::Point<float> q (xOf (lane, v), laneY (lane, curveShown (lane, v)));
        if (k == 0)
            line.startNewSubPath (q);
        else
            line.lineTo (q);
        fill.lineTo (q);
    }
    fill.lineTo (a.getRight(), a.getBottom());
    fill.closeSubPath();
    g.setColour (palette::bronze.withAlpha (0.07f));
    g.fillPath (fill);
    g.setColour (palette::bronze);
    g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    // the points: the ends square, the others round; the selected one lit (none on the tuned swell)
    if (! (l == Lane::swell && ! swellEdited()))
    {
        const auto& pts = points (l);
        for (int i = 0; i < (int) pts.size(); ++i)
        {
            const auto q = pointPos (lane, i);
            const bool end = i == 0 || i + 1 == (int) pts.size();
            const auto c = (sel.lane == lane && sel.index == i) ? palette::openOutline : palette::bronze;
            const auto r = juce::Rectangle<float> (end ? 11.0f : 13.0f, end ? 11.0f : 13.0f).withCentre (q);
            g.setColour (kWindowFill);
            if (end)
                g.fillRect (r);
            else
                g.fillEllipse (r);
            g.setColour (c);
            if (end)
                g.drawRect (r, 2.0f);
            else
                g.drawEllipse (r.reduced (1.0f), 2.0f);
        }
    }

    // the hits' light, oldest first: at the incoming velocity, where the lane played it
    if (l == Lane::pedal || pedalStrength)
        return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (const auto& h : lit)
    {
        const float bright = (float) (1.0 - (now - h.startMs) / (kHitFadeS * 1000.0));
        if (bright <= 0.0f || h.row != slot()) // the chosen row's hits
            continue;
        float f = 0.0f;
        if (l == Lane::strength)
            f = (juce::jlimit (1.0f, 127.0f, h.played * 127.0f) - 1.0f) / 126.0f;
        else if (bellLane)
        {
            if (h.row != (l == Lane::bell1 ? kBell1MapSlot : kBell2MapSlot))
                continue;
            f = juce::jlimit (0.0f, 1.0f, (1.0f - h.position) * 2.0f); // position 1 - 0.5 blend
        }
        else if (l == Lane::swell)
        {
            if (rowSwell (preset, h.row, 1.0) <= 0.0)
                continue;
            f = curveShown (lane, (float) h.vin);
        }
        const float x = xOf (lane, (float) h.vin), y = laneY (lane, f);
        g.setGradientFill (juce::ColourGradient::vertical (kGlow.withAlpha (0.0f), a.getY(), kGlow.withAlpha (0.28f * bright), a.getBottom()));
        g.fillRect (juce::Rectangle<float> (x - 1.0f, a.getY(), 2.0f, a.getHeight()));
        for (const auto& [r, al] : { std::pair { 13.0f, 0.10f }, std::pair { 8.0f, 0.25f }, std::pair { 4.5f, 1.0f } })
        {
            g.setColour (kGlow.withAlpha (al * bright));
            g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre ({ x, y }));
        }
    }
}

} // namespace cymbalis::ui
