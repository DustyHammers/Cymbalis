#pragma once

// The knob row (docs/UI_SPEC.md sections 3 and 6; docs/CYMBAL_PAGE.md), under the cymbal: since 2026-12-19
// BLEND POSITION 1 and 2 as one cross-section of the selected cymbal (the owner's choice from the project
// session's mockup PAGE 3), drawn from the profile its wireframe is built from (CymbalShape::profile). BLEND
// POSITION 1's travel is on the left half, from the bell rows' place (BELL; CENTER on 20" THIN FLAT RIDE) out
// to the bow; BLEND POSITION 2's on the right half, from the bow out to the edge. Each travel is lit gold up to
// a white dot, which is dragged along it; its header is centred over it and its end words under its ends. A
// Blend Position control is hidden on a preset without it (showPreset), its header and end words with it; the
// section is drawn while either shows. Two knobs until 2026-12-19 (and Velocity Sensitivity, at their left,
// until it became the VELOCITY MAP window's slider the same day).

#include "PageWidgets.h"

namespace cymbalis::ui
{

class KnobRow final : public PageGroup, private juce::Slider::Listener
{
public:
    KnobRow (CymbalPageModel& model, const Fonts& fonts);
    ~KnobRow() override;

    // Its size, design units, and its top left corner on the 1536 x 1024 reference page (UI_SPEC section 3),
    // where Cymbalis places it (PageGroup): x 344 .. 1184, y 760 .. 984, under the cymbal.
    static constexpr int designWidth = 840, designHeight = 224;
    static juce::Point<int> frameOrigin() { return { 344, 760 }; }

    // The section's place on the page (page units): its centre, the half width that is the cymbal's radius, the
    // rim's height, the headers' and the end words' ink tops, and the controls' band (where they take the mouse).
    static constexpr float kCentreX = 768.0f, kHalfWidth = 385.0f, kRimY = 905.0f;
    static constexpr float kHeaderTop = 790.0f, kEndTop = 958.0f, kBandTop = 818.0f, kBandBottom = 942.0f;
    // How much taller than true the section is drawn, so its shape reads.
    static constexpr float kHeightScale = 1.8f;

    // The preset's Blend Position controls: BLEND POSITION 1 where it moves the rows (blendKnobs), BLEND
    // POSITION 2 where it swells them or mixes the hi-hat's (blend2Shown). Hidden, their parameters keep their values.
    void showPreset (int preset);

    // BLEND POSITION 1 (0) and 2 (1): sliders attached to their parameters (a drag along the travel, a
    // double-click back to the default; the scroll wheel does nothing).
    static constexpr size_t numBlends = 2;
    juce::Slider& blend (size_t i);
    static CymbalPageModel::KnobId blendId (size_t i) noexcept;

    // A Blend Position control's travel on the page for a preset (page x, from its value 0 to its value 1): BLEND
    // POSITION 1 from the bell rows' radius to the bow's on the left half, BLEND POSITION 2 from the bow's to the
    // edge's on the right half (radiusFraction, UI_SPEC section 10). Empty for a preset without a shape.
    static juce::Range<float> travel (int preset, size_t i) noexcept;

    void paint (juce::Graphics& g) override;

private:
    class Blend;
    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;
    void paintSection (juce::Graphics& g) const;
    void paintStack (juce::Graphics& g) const;

    CymbalPageModel& model;
    const Fonts& fonts;
    int preset = -1;
    std::array<std::unique_ptr<Blend>, numBlends> blends;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> attachments;
    int dragging = -1;
};

} // namespace cymbalis::ui
