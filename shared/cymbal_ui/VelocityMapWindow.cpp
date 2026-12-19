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

// VELOCITY SENSITIVITY's slider as Modalis's TUNING rows draw theirs (Modalis plugin/PluginEditor.cpp, TuneRow::Look):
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
}

VelocityMapWindow::~VelocityMapWindow()
{
    sensAttachment.reset();
    sensSlider.setLookAndFeel (nullptr);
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
        layout();
    }
    shownSwell = model.standardSwell();
    repaint();
}

// The drum window's lanes: HIT STRENGTH at 104, 180 high, and the lower lane at 326, 180 high (or HIT STRENGTH
// alone, 402 high). Where the preset has more than one lane besides HIT STRENGTH, tabs in the header choose the
// lower one: BELL 1, BELL 2 and EDGE SWELL.
void VelocityMapWindow::layout()
{
    lanes.clear();
    areas.clear();
    tabs.clear();
    tabAreas.clear();
    if (preset < 0 || preset >= kNumPresets)
        return;
    const float x = kPlotX, w = kPlotW;
    const juce::Rectangle<float> top { x, 104.0f, w, 180.0f }, lower { x, 326.0f, w, 180.0f };
    if (mapHasSwell (preset))
    {
        if (mapHasBell1 (preset))
            tabs.push_back ((int) Lane::bell1);
        if (mapHasBell2 (preset))
            tabs.push_back ((int) Lane::bell2);
        tabs.push_back ((int) Lane::swell);
        tab = juce::jlimit (0, (int) tabs.size() - 1, tab);
        lanes = { Lane::strength, (Lane) tabs[(size_t) tab] };
        areas = { top, lower };
        if (tabs.size() < 2) // one lane besides HIT STRENGTH: no tabs
            tabs.clear();
        // the tabs, right-aligned before the close
        const auto tabFont = fonts.font (kRowSize, 2.6f);
        float right = (float) closeArea().getX() - 22.0f;
        tabAreas.resize (tabs.size());
        for (int k = (int) tabs.size() - 1; k >= 0; --k)
        {
            const char* name = tabs[(size_t) k] == (int) Lane::bell1 ? "BELL 1" : tabs[(size_t) k] == (int) Lane::bell2 ? "BELL 2" : "EDGE SWELL";
            const float tw = inkBounds (tabFont, name).getWidth();
            tabAreas[(size_t) k] = juce::Rectangle<float> (right - tw - 6.0f, 22.0f, tw + 12.0f, 30.0f).toNearestInt();
            right -= tw + 30.0f;
        }
    }
    else if (mapHasPedal (preset))
    {
        lanes = { Lane::strength, Lane::pedal };
        areas = { top, lower.withY (346.0f) }; // 20 lower: HIT STRENGTH's velocity numbers sit between them
    }
    else
    {
        lanes = { Lane::strength };
        areas = { { x, 104.0f, w, 402.0f } };
    }
}

void VelocityMapWindow::choose (int t)
{
    if (t == tab)
        return;
    tab = t;
    sel = {};
    layout();
    repaint();
}

std::vector<velmap::VelPoint>& VelocityMapWindow::points (Lane l)
{
    return l == Lane::strength ? map.strength : l == Lane::bell1 ? map.bell1 : l == Lane::bell2 ? map.bell2 : l == Lane::swell ? map.swell : map.pedal;
}
const std::vector<velmap::VelPoint>& VelocityMapWindow::points (Lane l) const
{
    return l == Lane::strength ? map.strength : l == Lane::bell1 ? map.bell1 : l == Lane::bell2 ? map.bell2 : l == Lane::swell ? map.swell : map.pedal;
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
    }
    return current;
}

// The tuned swell at an incoming velocity, as the engine plays it (before HIT VARIATION): the share at the
// velocity HIT STRENGTH and VELOCITY SENSITIVITY strike it with.
float VelocityMapWindow::standardShare (float vin) const
{
    const auto& sw = shownSwell;
    if (! (sw.amountPct > 0.0))
        return 0.0f;
    const float struck = juce::jlimit (1.0f, 127.0f, velmap::evalVelCurve (map.strength, vin));
    const double v = juce::jlimit (0.0, 1.0, (kVelocityFloor + sens() * (struck - kVelocityFloor)) / 127.0);
    if (! (v > sw.from))
        return 0.0f;
    const double x = juce::jlimit (0.0, 1.0, (v - sw.from) / (1.0 - sw.from));
    return (float) (sw.amountPct / 100.0 * x * x * (3.0 - 2.0 * x));
}

float VelocityMapWindow::curveShown (int lane, float v) const
{
    const Lane l = lanes[(size_t) lane];
    if (l == Lane::swell && ! map.swellEdited)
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
        if (lanes[(size_t) lane] == Lane::swell && ! map.swellEdited)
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
    if (map.swellEdited)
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
    map.swell = pts;
    map.swellEdited = true;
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
    const auto sw = model.standardSwell();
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
    setMouseCursor (c || r || sr || t >= 0 || pointAt (e.position).lane >= 0 ? juce::MouseCursor::PointingHandCursor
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
        if (resetArea().contains (e.getPosition()))
        {
            map = CymbalVelocityMap {};
            sel = {};
            push();
        }
        repaint();
    }
    else if (drag == Drag::sensReset && sensResetArea().contains (e.position) && e.mouseWasClicked())
        resetSens();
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
    if (tabs.empty())
    {
        if (preset >= 0 && preset < kNumPresets)
            drawInkText (g, fonts.font (kRowSize, 2.4f), kPresets[(size_t) preset].name, { 238.0f, 31.0f }, palette::secondary);
    }
    else // the lower lane's tabs: the chosen one lit and underlined, as the page's CYMBAL / TUNING
    {
        const auto tabFont = fonts.font (kRowSize, 2.6f);
        for (int k = 0; k < (int) tabs.size(); ++k)
        {
            const auto r = tabAreas[(size_t) k].toFloat();
            const char* name = tabs[(size_t) k] == (int) Lane::bell1 ? "BELL 1" : tabs[(size_t) k] == (int) Lane::bell2 ? "BELL 2" : "EDGE SWELL";
            const bool on = k == tab;
            drawAt (g, tabFont, name, r.getCentreX(), 31.0f, on ? palette::label : (k == tabOver ? palette::label.withAlpha (0.8f) : palette::secondary),
                    Anchor::centre);
            if (on)
            {
                g.setColour (palette::bronze);
                g.fillRect (juce::Rectangle<float> (r.getX() + 4.0f, 50.0f, r.getWidth() - 8.0f, 1.5f));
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
        if (l == Lane::strength)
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
}

void VelocityMapWindow::paintLane (juce::Graphics& g, int lane)
{
    const Lane l = lanes[(size_t) lane];
    const auto a = area (lane);
    const auto endFont = fonts.font (kRowSize, 2.0f);
    const bool bellLane = l == Lane::bell1 || l == Lane::bell2;
    // the bell lanes as the drum window's: STRIKE POSITION (the tab says which bell row)
    const char* name = l == Lane::strength ? "HIT STRENGTH" : bellLane ? "STRIKE POSITION" : l == Lane::swell ? "EDGE SWELL" : "PEDAL";
    const char* top = l == Lane::strength ? "HARD" : bellLane ? "BOW" : l == Lane::swell ? "EDGE" : "OPEN";
    const char* bottom = l == Lane::strength ? "SOFT" : bellLane ? "BELL" : l == Lane::swell ? "BOW" : "CLOSED";
    drawAt (g, fonts.font (kRowSize, 2.6f), name, a.getX(), a.getY() - 26.0f, palette::label);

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
    if (l == Lane::strength) // as played without the map
        g.drawDashedLine ({ xOf (lane, 1.0f), laneY (lane, shown (l, 1.0f)), xOf (lane, 127.0f), laneY (lane, shown (l, 127.0f)) },
                          dashes, 2, 1.0f);
    else if (l == Lane::pedal)
        g.drawDashedLine ({ a.getX(), a.getBottom(), a.getRight(), a.getY() }, dashes, 2, 1.0f);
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
    if (! (l == Lane::swell && ! map.swellEdited))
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
    if (l == Lane::pedal)
        return;
    const double now = juce::Time::getMillisecondCounterHiRes();
    for (const auto& h : lit)
    {
        const float bright = (float) (1.0 - (now - h.startMs) / (kHitFadeS * 1000.0));
        if (bright <= 0.0f)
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
