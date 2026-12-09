#pragma once

#include "CymbalisPageModel.h"
#include "HiHatPedal.h"
#include "HitDisplay.h"
#include "PageWidgets.h"
#include "PluginProcessor.h"
#include "ui/UiAssets.h"

#include <array>
#include <functional>
#include <memory>

#if CYMBALIS_TUNING
namespace cymbalis::tuning
{
class TuningPanel;
}
#endif

namespace cymbalis::ui
{

// The CYMBAL and MIDI CHANNEL boxes: value text, dropdown arrow, hover and open outlines.
class DropdownBox final : public juce::Component
{
public:
    enum class Align
    {
        centre, // the CYMBAL box
        left    // the MIDI CHANNEL box
    };
    DropdownBox (const Assets& assets, juce::Point<float> arrowTopLeft, Align valueAlign = Align::centre);

    void setText (const juce::String& t);
    void setOpen (bool shouldBeOpen);
    void setTextSize (float size) { textSize = size; } // the value's font size (0: the boxes' common size)
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;

private:
    const Assets& assets;
    juce::Point<float> arrow; // in this component's coordinates
    Align align;
    juce::String text;
    float textSize = 0.0f;
    bool open = false;
};

// Everything in design units, 1536 x 1024. The editor scales it with one transform.
class Content final : public juce::Component, private juce::Slider::Listener
{
public:
    explicit Content (CymbalisProcessor& p);
    ~Content() override;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;

    // Called by the editor's timer: picks up notes learnt on the audio thread and pulses LEARN.
    void refresh();

    // Called by the editor when its size, and so this component's transform, changes: the
    // TUNING page's panel follows the page area on screen (UI_SPEC section 6).
    void editorResized();

private:
    struct KnobSpec
    {
        const char* paramId;
        juce::Point<float> centre;
        const char* label;
        juce::Point<float> labelInk;
        float spacing;
        juce::Colour colour;
    };

    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;

    juce::Rectangle<int> labelArea (int knob) const;
    void showPopup (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose);
    void closePopup();
    void openPresetMenu();
    void openChannelMenu();
    void openNoteMenu (int slot);
    void openStickMenu (int slot);
    void openPedalMenu();

    void paintLabels (juce::Graphics& g);
    void paintRows (juce::Graphics& g);
    void paintLines (juce::Graphics& g);
    juce::Rectangle<int> rowLabelArea (int slot) const;

    // The pages (UI_SPEC section 6): with the tuning code, CYMBAL (0) and TUNING (1), chosen by
    // the tabs; without it, only the CYMBAL page. applyPage() shows the open page's components
    // (those of the preset) and hides the other's.
    bool cymbalPage() const noexcept { return page == 0; }
    void applyPage();
    int page = 0;

    CymbalisProcessor& processor;
    Assets assets;
    // The cymbal page's view of the processor (shared/cymbal_ui, docs/CYMBAL_PAGE.md).
    CymbalisPageModel pageModel;

    // The wireframe cymbal (under every control), and the hits it moves with.
    std::unique_ptr<CymbalView> cymbalView;
    std::unique_ptr<HitTracker> hitTracker;

    std::array<KnobSpec, 5> knobSpecs;
    juce::Path logoPath; // the DHammers logo, in design units (paintLabels)
    std::array<std::unique_ptr<Knob>, 5> knobs;
    std::array<std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment>, 5> attachments;
    int draggingKnob = -1;

    DropdownBox presetBox, channelBox;
#if CYMBALIS_TUNING
    // The CYMBAL and TUNING tabs (left column), and the TUNING page's panel: made when the page
    // first opens, kept until the editor closes, and drawn at one pixel per pixel in the page
    // area's rectangle on screen (layoutTuningPanel), not scaled with the editor.
    class TabButton;
    std::array<std::unique_ptr<TabButton>, 2> tabs;
    std::unique_ptr<tuning::TuningPanel> tuningPanel;
    juce::Rectangle<int> tuningPanelArea; // the panel's area in design units, rounded inwards
    void showPage (int page);
    void layoutTuningPanel();
#endif
    std::array<std::unique_ptr<NoteBox>, kNumSlots> noteBoxes;
    std::array<std::unique_ptr<StickBox>, kNumSlots> stickBoxes;
    // The hi-hat's pedal (left column) and its PEDAL row, shown on a preset with a pedal.
    HiHatPedal pedal;
    PedalBox pedalBox;

    // Popup: a transparent layer that closes it on any click outside, and the panel.
    std::unique_ptr<juce::Component> popupLayer;
    std::unique_ptr<juce::Component> popup;
    std::function<void()> popupClosed;

    std::array<int, kNumSlots> shownNotes {};
    std::array<int, kNumSlots> shownSticks {};
    int shownChannel = -1;
    int shownPreset = -1;
    int shownPedalCc = -1;
    float shownOpening = -1.0f; // the pedal's opening the hats and the pedal show
    // The sizzle chain's envelope as the cymbal shows it (smoothed: a rise at once, a fall with a
    // 60 ms release, at most 1.5), and when it was last read.
    float chainEnvelope = 0.0f;
    double chainReadMs = 0.0;
    juce::String shownError;
    int shownLearn = -1;
    double learnStartMs = 0.0;
};

} // namespace cymbalis::ui

class CymbalisEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit CymbalisEditor (CymbalisProcessor&);
    ~CymbalisEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    class ResizerLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        void drawCornerResizer (juce::Graphics&, int w, int h, bool isMouseOver, bool isMouseDragging) override;
    };

    CymbalisProcessor& processorRef;
    ResizerLookAndFeel resizerLookAndFeel;
    bool sizeIsSet = false; // the constructor has chosen the opening size
    std::unique_ptr<cymbalis::ui::Content> content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CymbalisEditor)
};
