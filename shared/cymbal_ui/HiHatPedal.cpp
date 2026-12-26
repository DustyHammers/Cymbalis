#include "HiHatPedal.h"

#include "HiHatPedalModel.h"
#include "PageLook.h"

#include <cmath>

namespace cymbalis::ui
{

namespace
{
const pedalmodel::View& view()
{
    static const pedalmodel::View v = pedalmodel::View::mockupB();
    return v;
}

// The drawing's bounds over every opening, in the model's view units (inches).
const pedalmodel::Bounds& allBounds()
{
    static const pedalmodel::Bounds b = pedalmodel::bounds (view());
    return b;
}

// The model's brightest grey (its chrome, 220 / 255) is drawn in the pedal's highlight colour, every other line in
// that colour scaled by its grey (palette::pedalHighlight: the old drawing's brightest lines).
constexpr double kBrightest = 220.0 / 255.0;
} // namespace

float HiHatPedal::closedMidY()
{
    static const float y = [] {
        double y0 = 1e9, y1 = -1e9;
        for (const auto& l : pedalmodel::lines (0.0, view()))
        {
            y0 = std::min ({ y0, l.y0, l.y1 });
            y1 = std::max ({ y1, l.y0, l.y1 });
        }
        return (float) (kInkLeft + (0.5 * (y0 + y1) - allBounds().y0) * kInch);
    }();
    return y;
}

HiHatPedal::HiHatPedal()
{
    setInterceptsMouseClicks (false, false);
    // Its opening, for screen readers (and tools/cymbalis_uitest).
    setTitle ("HI-HAT PEDAL");
    setDescription ("open " + juce::String (shown, 3));
    jassert ((allBounds().x1 - allBounds().x0) * kInch + 2.0 * kInkLeft <= designWidth + 0.5
             && (allBounds().y1 - allBounds().y0) * kInch + 2.0 * kInkLeft <= designHeight + 0.5);
}

void HiHatPedal::setOpening (float o)
{
    o = juce::jlimit (0.0f, 1.0f, o);
    if (juce::exactlyEqual (o, shown))
        return;
    shown = o;
    setDescription ("open " + juce::String (shown, 3));
    repaint();
}

void HiHatPedal::paint (juce::Graphics& g)
{
    const auto& b = allBounds();
    const auto x = [&b] (double v) { return (float) (kInkLeft + (v - b.x0) * kInch); };
    const auto y = [&b] (double v) { return (float) (kInkLeft + (v - b.y0) * kInch); };
    const auto hi = palette::pedalHighlight;
    for (const auto& l : pedalmodel::lines (shown, view()))
    {
        const float k = (float) std::min (1.0, l.grey / kBrightest);
        g.setColour (juce::Colour::fromFloatRGBA (hi.getFloatRed() * k, hi.getFloatGreen() * k, hi.getFloatBlue() * k, 1.0f));
        g.drawLine (x (l.x0), y (l.y0), x (l.x1), y (l.y1), (float) l.width);
    }
}

} // namespace cymbalis::ui
