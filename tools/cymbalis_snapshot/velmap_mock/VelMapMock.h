// MOCKUP ONLY, on the branch mockup/cymbal-velocity-map, never merged (project session, 2026-12-15): a mockup of the cymbals' VELOCITY MAP window, option A with the
// hi-hat's PEDAL curve, drawn with Cymbalis's page look and Modalis's map window's drawing (PluginEditor.cpp,
// VelocityMapWindow) so it reads as the same window. Static: example curves, no processor. Never committed.
#pragma once
#include "ui/UiAssets.h"
#include "ModalisVelocityMap.h"
#include <cmath>
#include <functional>
#include <vector>

namespace velmock
{
using namespace cymbalis::ui;
using tympanis::VelPoint;
using tympanis::evalVelCurve;

inline const juce::String kDot = juce::String::fromUTF8 ("\xc2\xb7");

enum class Anchor { left, centre, right };
inline void drawAt (juce::Graphics& g, const juce::Font& f, const juce::String& text, float x, float y, juce::Colour c,
                    Anchor anchor = Anchor::left)
{
    if (text.isEmpty()) return;
    const auto b = inkBounds (f, text);
    const float left = anchor == Anchor::left ? x : (anchor == Anchor::centre ? x - b.getWidth() * 0.5f : x - b.getWidth());
    drawInkText (g, f, text, { left, y }, c);
}
inline void outline (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c, int t = 2) { g.setColour (c); g.drawRect (r, t); }

// The left column's button (Modalis's FooterButton): VELOCITY MAP  > / <, lit while its window is open.
class Button final : public juce::Component
{
public:
    Button (const Fonts& f, juce::String t, bool l) : fonts (f), text (std::move (t)), lit (l) {}
    void paint (juce::Graphics& g) override
    {
        outline (g, getLocalBounds(), lit ? palette::bronze : palette::boxOutline);
        drawValue (g, fonts.font (kRowSize, 2.6f), text, getLocalBounds().toFloat(), lit ? palette::openOutline : palette::label);
    }
private:
    const Fonts& fonts;
    juce::String text;
    bool lit;
};

struct Lane
{
    juce::String name, top, bottom;   // HIT STRENGTH, HARD, SOFT
    juce::Rectangle<float> area;
    bool ccAxis = false;              // the PEDAL lane: CC 0 .. 127 in, its own axis under it
    bool diagonal = false;            // the dotted "as played" line
    std::vector<VelPoint> pts;        // in the lane's own value, 0 .. 1 (bottom .. top)
    float knob = -1.0f;               // a blend lane: its knob's place, drawn as a faint line (-1: none)
    juce::String knobName;
    std::vector<std::pair<float, float>> glows; // lit hits: (x value, y 0..1), newest last
    int selected = -1;
    bool edgeFrom = false;            // the EDGE FROM threshold runs through this lane
};

class Window final : public juce::Component
{
public:
    Window (const Fonts& f, juce::String presetName) : fonts (f), preset (std::move (presetName)) {}
    std::vector<Lane> lanes;
    int edgeFrom = 0;                 // 0: off (parked), else BOW notes at this velocity and up play EDGE
    bool hasEdgeFrom = false;
    juce::String readout;
    juce::String velocityAxisLabel = "VELOCITY IN";

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds();
        g.setColour (juce::Colour (0xff121110));
        g.fillRect (b);
        outline (g, b, palette::boxOutline, 1);
        drawInkText (g, fonts.font (kHeaderSize, 3.3f), "VELOCITY MAP", { 34.0f, 30.0f }, palette::label);
        drawInkText (g, fonts.font (kRowSize, 2.4f), preset, { 238.0f, 31.0f }, palette::secondary);
        {
            const juce::Point<float> c ((float) getWidth() - 40.0f, 37.0f);
            g.setColour (palette::label);
            g.drawLine (c.x - 7.0f, c.y - 7.0f, c.x + 7.0f, c.y + 7.0f, 1.5f);
            g.drawLine (c.x - 7.0f, c.y + 7.0f, c.x + 7.0f, c.y - 7.0f, 1.5f);
        }
        const auto endFont = fonts.font (kRowSize, 2.0f);
        for (auto& l : lanes)
            paintLane (g, l);

        // EDGE FROM through the lanes it applies to (the BOW row's notes)
        if (hasEdgeFrom)
        {
            juce::Rectangle<float> top, bottom;
            for (auto& l : lanes)
                if (l.edgeFrom) { if (top.isEmpty()) top = l.area; bottom = l.area; }
            const float tx = edgeFrom > 0 ? X (top, (float) edgeFrom) : top.getRight();
            juce::Path h;
            h.addTriangle (tx - 8.0f, top.getY() - 13.0f, tx + 8.0f, top.getY() - 13.0f, tx, top.getY() - 1.0f);
            if (edgeFrom > 0)
            {
                const float dashes[] = { 6.0f, 5.0f };
                g.setColour (palette::bronze);
                g.drawDashedLine ({ tx, top.getY(), tx, bottom.getBottom() }, dashes, 2, 1.5f);
                g.fillPath (h);
                labelAt (g, endFont, "EDGE " + juce::String (edgeFrom) + "+", tx, top.getY() - 38.0f, palette::label);
            }
            else
            {
                g.setColour (palette::secondary);
                g.fillPath (h);
                labelAt (g, endFont, "EDGE OFF", tx, top.getY() - 38.0f, palette::secondary);
            }
        }

        // each axis under the last lane that uses it
        for (size_t i = 0; i < lanes.size(); ++i)
        {
            const bool lastOfAxis = i + 1 == lanes.size() || lanes[i + 1].ccAxis != lanes[i].ccAxis;
            if (! lastOfAxis) continue;
            const auto& a = lanes[i].area;
            if (lanes[i].ccAxis)
                for (int v : { 0, 16, 32, 48, 64, 80, 96, 112, 127 })
                    drawAt (g, endFont, juce::String (v), Xcc (a, (float) v), a.getBottom() + 14.0f, palette::secondary, Anchor::centre);
            else
                for (int v : { 1, 16, 32, 48, 64, 80, 96, 112, 127 })
                    drawAt (g, endFont, juce::String (v), X (a, (float) v), a.getBottom() + 14.0f, palette::secondary, Anchor::centre);
            drawAt (g, endFont, lanes[i].ccAxis ? "PEDAL CC IN" : velocityAxisLabel, a.getCentreX(), a.getBottom() + 42.0f,
                    palette::secondary, Anchor::centre);
        }

        const float ry = (float) getHeight() - 44.0f;
        drawAt (g, endFont, readout.isEmpty() ? juce::String ("DOUBLE-CLICK TO ADD A POINT") : readout, kPlotX, ry,
                readout.isEmpty() ? palette::secondary : palette::openOutline);
        const juce::Rectangle<int> reset ((int) (kPlotX + kPlotW) - 132, getHeight() - 58, 132, 34);
        outline (g, reset, palette::boxOutline);
        drawValue (g, fonts.font (kRowSize, 2.6f), "RESET", reset.toFloat(), palette::label);
    }

    static constexpr float kPlotX = 150.0f, kPlotW = 530.0f;

private:
    const Fonts& fonts;
    juce::String preset;
    // the threshold's label, centred over its handle but kept inside the window
    void labelAt (juce::Graphics& g, const juce::Font& f, const juce::String& t, float x, float y, juce::Colour c)
    {
        const float w = inkBounds (f, t).getWidth();
        drawAt (g, f, t, juce::jmin (x - w * 0.5f, (float) getWidth() - 20.0f - w), y, c);
    }

    static float X (juce::Rectangle<float> a, float vel) { return a.getX() + (vel - 1.0f) / 126.0f * a.getWidth(); }
    static float Xcc (juce::Rectangle<float> a, float cc) { return a.getX() + cc / 127.0f * a.getWidth(); }
    static float xOf (const Lane& l, float v) { return l.ccAxis ? Xcc (l.area, v) : X (l.area, v); }
    static float yOf (const Lane& l, float f) { return l.area.getBottom() - f * l.area.getHeight(); }

    void paintLane (juce::Graphics& g, const Lane& l)
    {
        const auto a = l.area;
        const auto endFont = fonts.font (kRowSize, 2.0f);
        drawAt (g, fonts.font (kRowSize, 2.6f), l.name, a.getX(), a.getY() - 26.0f, palette::label);
        if (l.knobName.isNotEmpty())
            drawAt (g, endFont, l.knobName, a.getRight(), a.getY() - 24.0f, palette::secondary, Anchor::right);
        g.setColour (palette::divider);
        for (int v = 16; v < 127; v += 16)
            g.fillRect (juce::Rectangle<float> (xOf (l, (float) v), a.getY(), 1.0f, a.getHeight()));
        for (int i = 1; i < 4; ++i)
            g.fillRect (juce::Rectangle<float> (a.getX(), a.getY() + a.getHeight() * (float) i / 4.0f, a.getWidth(), 1.0f));
        outline (g, a.toNearestInt().expanded (1), palette::rowOutline, 1);
        drawAt (g, endFont, l.top, a.getX() - 14.0f, a.getY() - 5.0f, palette::secondary, Anchor::right);
        drawAt (g, endFont, l.bottom, a.getX() - 14.0f, a.getBottom() - 8.0f, palette::secondary, Anchor::right);

        if (l.edgeFrom && hasEdgeFrom && edgeFrom > 0)
        {
            const float tx = X (a, (float) edgeFrom);
            g.setColour (palette::bronze.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (tx, a.getY(), a.getRight() - tx, a.getHeight()));
        }
        if (l.diagonal)
        {
            const float dashes[] = { 3.0f, 5.0f };
            g.setColour (palette::secondary.withAlpha (0.6f));
            g.drawDashedLine ({ a.getX(), a.getBottom(), a.getRight(), a.getY() }, dashes, 2, 1.0f);
        }
        if (l.knob >= 0.0f)
        {
            const float dashes[] = { 3.0f, 5.0f };
            g.setColour (palette::secondary.withAlpha (0.6f));
            g.drawDashedLine ({ a.getX(), yOf (l, l.knob), a.getRight(), yOf (l, l.knob) }, dashes, 2, 1.0f);
        }

        const float x0 = l.ccAxis ? 0.0f : 1.0f;
        juce::Path line, fill;
        fill.startNewSubPath (a.getX(), a.getBottom());
        for (int k = 0; k <= 254; ++k)
        {
            const float v = x0 + (float) k * 0.5f;
            if (v > 127.0f) break;
            const juce::Point<float> q (xOf (l, v), yOf (l, juce::jlimit (0.0f, 1.0f, evalVelCurve (l.pts, v))));
            if (k == 0) line.startNewSubPath (q); else line.lineTo (q);
            fill.lineTo (q);
        }
        fill.lineTo (a.getRight(), a.getBottom());
        fill.closeSubPath();
        g.setColour (palette::bronze.withAlpha (0.07f));
        g.fillPath (fill);
        g.setColour (palette::bronze);
        g.strokePath (line, juce::PathStrokeType (2.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (int i = 0; i < (int) l.pts.size(); ++i)
        {
            const juce::Point<float> q (xOf (l, l.pts[(size_t) i].x), yOf (l, l.pts[(size_t) i].y));
            const bool end = i == 0 || i + 1 == (int) l.pts.size();
            const auto c = l.selected == i ? palette::openOutline : palette::bronze;
            const auto r = juce::Rectangle<float> (end ? 11.0f : 13.0f, end ? 11.0f : 13.0f).withCentre (q);
            g.setColour (juce::Colour (0xff121110));
            if (end) g.fillRect (r); else g.fillEllipse (r);
            g.setColour (c);
            if (end) g.drawRect (r, 2.0f); else g.drawEllipse (r.reduced (1.0f), 2.0f);
        }
        // lit hits (or the pedal's place now), oldest first
        const juce::Colour glow (0xfff6e8c8);
        for (size_t i = 0; i < l.glows.size(); ++i)
        {
            const float bright = 0.35f + 0.65f * (float) (i + 1) / (float) l.glows.size();
            const float x = xOf (l, l.glows[i].first), y = yOf (l, l.glows[i].second);
            g.setGradientFill (juce::ColourGradient::vertical (glow.withAlpha (0.0f), a.getY(), glow.withAlpha (0.28f * bright), a.getBottom()));
            g.fillRect (juce::Rectangle<float> (x - 1.0f, a.getY(), 2.0f, a.getHeight()));
            for (const auto& [r, al] : { std::pair { 13.0f, 0.10f }, std::pair { 8.0f, 0.25f }, std::pair { 4.5f, 1.0f } })
            {
                g.setColour (glow.withAlpha (al * bright));
                g.fillEllipse (juce::Rectangle<float> (2 * r, 2 * r).withCentre ({ x, y }));
            }
        }
    }
};
} // namespace velmock
