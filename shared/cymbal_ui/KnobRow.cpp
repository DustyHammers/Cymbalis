#include "KnobRow.h"

namespace cymbalis::ui
{

namespace
{
constexpr float kKnobLabelTop = 784.0f; // the headers' ink top, page units

// Velocity Sensitivity, Volume and Pan, 300 apart under the cymbal, Volume under its centre (x 787).
std::vector<KnobGroup::Spec> knobRow()
{
    using Id = CymbalPageModel::KnobId;
    return {
        { Id::velocitySensitivity, { 487.0f, 881.0f }, "VELOCITY SENSITIVITY", { 0.0f, kKnobLabelTop }, true, 3.09f, palette::knobLabel, false },
        { Id::volume, { 787.0f, 881.0f }, "VOLUME", { 0.0f, kKnobLabelTop }, true, 3.40f, palette::knobLabel, false },
        { Id::pan, { 1087.0f, 881.0f }, "PAN", { 0.0f, kKnobLabelTop }, true, 3.40f, palette::knobLabel, true },
    };
}
} // namespace

KnobRow::KnobRow (CymbalPageModel& m, const Fonts& f) : KnobGroup (m, f, frameOrigin(), knobRow()) {}

void KnobRow::paint (juce::Graphics& g)
{
    drawInPageUnits (g);

    // - and + under Velocity Sensitivity and Volume, at fixed offsets from each knob
    g.setColour (palette::secondary);
    auto minus = [&g] (float x, float y) { g.fillRect (juce::Rectangle<float> (x, y, 11.0f, 1.0f)); };
    auto plus = [&g] (float cx, float cy) {
        g.fillRect (juce::Rectangle<float> (cx - 5.0f, cy - 0.5f, 10.0f, 1.0f));
        g.fillRect (juce::Rectangle<float> (cx - 0.5f, cy - 4.5f, 1.0f, 9.0f));
    };
    for (size_t i : { size_t (0), size_t (1) })
    {
        const auto c = spec (i).centre;
        minus (c.x - 81.0f, c.y + 81.0f);
        plus (c.x + 73.0f, c.y + 82.0f);
    }

    paintKnobHeaders (g);

    // L and R under Pan, each centred 73 units either side of its knob.
    const auto rowFont = fonts.font (kRowSize);
    const float panX = spec (2).centre.x;
    for (auto [text, x] : { std::pair<const char*, float> { "L", panX - 73.0f }, { "R", panX + 73.0f } })
        drawInkText (g, rowFont, text, { x - inkBounds (rowFont, text).getWidth() * 0.5f, 958.0f }, palette::secondary);
}

} // namespace cymbalis::ui
