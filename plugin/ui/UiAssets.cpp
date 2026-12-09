#include "UiAssets.h"

#include <BinaryData.h>

#include <cstring>

namespace cymbalis::ui
{

namespace
{
const char* resource (const char* originalFilename, int& size)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == originalFilename)
            return BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

juce::Image image (const char* name)
{
    int size = 0;
    const char* data = resource (name, size);
    return data != nullptr ? juce::ImageCache::getFromMemory (data, size) : juce::Image();
}

// unitsPerEm / (hhea ascender - descender) of a TrueType/OpenType font, or 0 if the tables
// are missing.
float emPerHeightFromHhea (const char* data, int size)
{
    const auto* d = reinterpret_cast<const unsigned char*> (data);
    auto u16 = [d] (int o) { return (int) ((d[o] << 8) | d[o + 1]); };
    auto u32 = [d] (int o) { return ((juce::uint32) d[o] << 24) | ((juce::uint32) d[o + 1] << 16) | ((juce::uint32) d[o + 2] << 8) | d[o + 3]; };
    if (size < 12)
        return 0.0f;
    const int numTables = u16 (4);
    int head = -1, hhea = -1;
    for (int i = 0; i < numTables && 12 + 16 * i + 16 <= size; ++i)
    {
        const int rec = 12 + 16 * i;
        const auto off = (int) u32 (rec + 8);
        if (std::memcmp (d + rec, "head", 4) == 0) head = off;
        if (std::memcmp (d + rec, "hhea", 4) == 0) hhea = off;
    }
    if (head < 0 || hhea < 0 || head + 20 > size || hhea + 8 > size)
        return 0.0f;
    const int upem = u16 (head + 18);
    const int ascender = (int) (juce::int16) u16 (hhea + 4), descender = (int) (juce::int16) u16 (hhea + 6);
    return upem > 0 && ascender - descender > 0 ? (float) upem / (float) (ascender - descender) : 0.0f;
}

} // namespace

Assets::Assets()
{
    background = image ("CYMBALIS_Background_logo.png");

    // Calibri Light when resources/ui/calibril.ttf is in the build, Carlito Regular otherwise
    // (UI_SPEC section 1).
    int size = 0;
    const char* fontData = resource ("calibril.ttf", size);
    juce::Typeface::Ptr made;
    if (fontData != nullptr)
    {
        made = juce::Typeface::createSystemTypefaceFor (fontData, (size_t) size);
        isCalibriLight = made != nullptr;
    }
    if (made == nullptr && (fontData = resource ("Carlito-Regular.ttf", size)) != nullptr)
        made = juce::Typeface::createSystemTypefaceFor (fontData, (size_t) size);
    setTypeface (made, fontData, size); // and its em size per unit of height, measured

    if (const char* logoData = resource ("PinyonScript-Regular.ttf", size))
    {
        logoTypeface = juce::Typeface::createSystemTypefaceFor (logoData, (size_t) size);
        if (const float e = emPerHeightFromHhea (logoData, size); e > 0.0f)
            logoEmPerHeight = e;
    }
}

juce::Font Assets::logoFont (float sizePx) const
{
    juce::Font f = logoTypeface != nullptr ? juce::Font (logoTypeface) : juce::Font (sizePx);
    f.setHeight (sizePx / logoEmPerHeight);
    return f;
}

} // namespace cymbalis::ui
