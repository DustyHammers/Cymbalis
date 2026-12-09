#include "PageLook.h"

#include <cstring>

namespace cymbalis::ui
{

namespace
{
// Cap height of a TrueType/OpenType font in em units (OS/2 sCapHeight / head unitsPerEm),
// or 0 if the tables are missing.
float capHeightInEm (const char* data, int size)
{
    const auto* d = reinterpret_cast<const unsigned char*> (data);
    auto u16 = [d] (int o) { return (int) ((d[o] << 8) | d[o + 1]); };
    auto u32 = [d] (int o) { return ((juce::uint32) d[o] << 24) | ((juce::uint32) d[o + 1] << 16) | ((juce::uint32) d[o + 2] << 8) | d[o + 3]; };
    if (size < 12)
        return 0.0f;
    const int numTables = u16 (4);
    int head = -1, os2 = -1;
    for (int i = 0; i < numTables && 12 + 16 * i + 16 <= size; ++i)
    {
        const int rec = 12 + 16 * i;
        const auto off = (int) u32 (rec + 8);
        if (std::memcmp (d + rec, "head", 4) == 0) head = off;
        if (std::memcmp (d + rec, "OS/2", 4) == 0) os2 = off;
    }
    if (head < 0 || os2 < 0 || head + 20 > size || os2 + 90 > size || u16 (os2) < 2)
        return 0.0f;
    const int upem = u16 (head + 18);
    const int cap = (int) (juce::int16) u16 (os2 + 88);
    return upem > 0 && cap > 0 ? (float) cap / (float) upem : 0.0f;
}

juce::GlyphArrangement arrange (const juce::Font& font, const juce::String& text)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (font, text, 0.0f, 0.0f);
    return ga;
}
} // namespace

const juce::String emDash = juce::String::fromUTF8 ("\xe2\x80\x94");

void Fonts::setTypeface (juce::Typeface::Ptr made, const char* fontData, int size)
{
    typeface = std::move (made);
    if (typeface != nullptr && fontData != nullptr)
    {
        const float cap = capHeightInEm (fontData, size);
        juce::Font probe (typeface);
        probe.setHeight (100.0f);
        const float ink = inkBounds (probe, "H").getHeight();
        if (cap > 0.0f && ink > 0.0f)
            emPerHeight = ink / (100.0f * cap);
    }
}

// The spec's sizes are em sizes in design units (measured with Carlito).
juce::Font Fonts::font (float sizePx, float spacingPx) const
{
    juce::Font f = typeface != nullptr ? juce::Font (typeface) : juce::Font (sizePx);
    f.setHeight (sizePx / emPerHeight);
    if (spacingPx != 0.0f)
        f.setExtraKerningFactor (spacingPx / f.getHeight());
    return f;
}

juce::Rectangle<float> inkBounds (const juce::Font& font, const juce::String& text)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    return p.getBounds();
}

void drawInkText (juce::Graphics& g, const juce::Font& font, const juce::String& text, juce::Point<float> inkTopLeft,
                  juce::Colour colour)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    const auto b = p.getBounds();
    g.setColour (colour);
    g.fillPath (p, juce::AffineTransform::translation (inkTopLeft.x - b.getX(), inkTopLeft.y - b.getY()));
}

void drawInkTextCentred (juce::Graphics& g, const juce::Font& font, const juce::String& text,
                         juce::Point<float> centre, juce::Colour colour)
{
    juce::Path p;
    arrange (font, text).createPath (p);
    const auto b = p.getBounds();
    g.setColour (colour);
    g.fillPath (p, juce::AffineTransform::translation (centre.x - b.getCentreX(), centre.y - b.getCentreY()));
}

float capBaseline (const juce::Font& f, juce::Rectangle<float> area)
{
    const auto h = inkBounds (f, "H");
    return area.getCentreY() + h.getHeight() * 0.5f;
}

void drawValue (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area,
                juce::Colour c)
{
    const auto b = inkBounds (f, text);
    drawInkText (g, f, text, { area.getCentreX() - b.getWidth() * 0.5f, capBaseline (f, area) + b.getY() }, c);
}

void drawValueLeft (juce::Graphics& g, const juce::Font& f, const juce::String& text, juce::Rectangle<float> area,
                    juce::Colour c)
{
    drawInkText (g, f, text, { area.getX(), capBaseline (f, area) + inkBounds (f, text).getY() }, c);
}

void drawTriangle (juce::Graphics& g, juce::Point<float> topLeft)
{
    juce::Path p;
    p.addTriangle (topLeft, topLeft.translated (13.0f, 0.0f), topLeft.translated (6.5f, 9.0f));
    g.setColour (palette::arrow);
    g.fillPath (p);
}

void drawBoxOutline (juce::Graphics& g, juce::Rectangle<int> r, juce::Colour c)
{
    g.setColour (c);
    g.drawRect (r, 2);
}

juce::String noteName (int note)
{
    if (note < 0 || note > 127)
        return {};
    static const char* names[] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    return juce::String (names[note % 12]) + juce::String (note / 12 - 2);
}

} // namespace cymbalis::ui
