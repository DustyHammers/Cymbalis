#include "KnobRow.h"

namespace cymbalis::ui
{

namespace
{
constexpr float kKnobLabelTop = 784.0f; // the headers' ink top, page units

// The two Blend Position knobs, 300 apart under the cymbal, BLEND POSITION 1 under its centre (x 787).
// Since 2026-12-17 the Blend Position knobs are here, in the places Volume and Pan had, which are in the
// rows column. Velocity Sensitivity (x 487 until 2026-12-19) is a slider in the VELOCITY MAP window.
std::vector<KnobGroup::Spec> knobRow()
{
    using Id = CymbalPageModel::KnobId;
    return {
        { Id::blendPosition1, { 787.0f, 881.0f }, "BLEND POSITION 1", { 0.0f, kKnobLabelTop }, true, 3.18f, palette::knobLabel, false },
        { Id::blendPosition2, { 1087.0f, 881.0f }, "BLEND POSITION 2", { 0.0f, kKnobLabelTop }, true, 2.98f, palette::knobLabel, false },
    };
}
} // namespace

KnobRow::KnobRow (CymbalPageModel& m, const Fonts& f) : KnobGroup (m, f, frameOrigin(), knobRow()) {}

void KnobRow::showPreset (int preset)
{
    knob (0).setVisible (kPresets[(size_t) preset].blendKnobs); // BLEND POSITION 1
    knob (1).setVisible (swellKnob (preset)); // BLEND POSITION 2 (EDGE SWELL)
}

void KnobRow::paint (juce::Graphics& g)
{
    drawInPageUnits (g);

    paintKnobHeaders (g);

    // Each Blend Position knob's end rows under it, while it shows: BLEND POSITION 1 from the preset's
    // bell rows (BELL; CENTER on 20" THIN FLAT RIDE) to BOW, BLEND POSITION 2 from BOW to EDGE.
    paintKnobEnds (g, 0, kPresets[(size_t) model.presetIndex()].blend1Left, "BOW");
    paintKnobEnds (g, 1, "BOW", "EDGE");
}

} // namespace cymbalis::ui
