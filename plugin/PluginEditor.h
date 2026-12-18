#pragma once

#include "CymbalPage.h"
#include "CymbalisPageModel.h"
#include "VelocityMapWindow.h"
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

// Everything in design units, 1536 x 1024. The editor scales it with one transform. The cymbal page's
// groups (shared/cymbal_ui, docs/CYMBAL_PAGE.md) sit at their places on it (UI_SPEC section 3); the left
// column, the MIDI CHANNEL box, the TUNING page and the popup layer are Cymbalis's own.
class Content final : public juce::Component
{
public:
    explicit Content (CymbalisProcessor& p);
    ~Content() override;

    void paint (juce::Graphics& g) override;
    void mouseDown (const juce::MouseEvent& e) override;

    // Called by the editor's timer: the preset and the MIDI channel, and the cymbal page (its hits,
    // notes learnt on the audio thread, the LEARN pulse).
    void refresh();

    // Called by the editor when its size, and so this component's transform, changes: the
    // TUNING page's panel follows the page area on screen (UI_SPEC section 6).
    void editorResized();

private:
    void showPopup (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose);
    void closePopup();
    void openPresetMenu();
    void openChannelMenu();

    void paintLabels (juce::Graphics& g);
    void paintLines (juce::Graphics& g);
    void paintSpecLine (juce::Graphics& g); // the spec rows under the CYMBAL box

    // The pages (UI_SPEC section 6): with the tuning code, CYMBAL (0) and TUNING (1), chosen by
    // the tabs (showPage); without it, only the CYMBAL page.
    bool cymbalPage() const noexcept { return page == 0; }
    int page = 0;

    CymbalisProcessor& processor;
    Assets assets;
    // The cymbal page (shared/cymbal_ui, docs/CYMBAL_PAGE.md), bound to the processor's cymbal: the
    // wireframe cymbal (under every control) with its hits, the hi-hat's pedal, the rows column and
    // the knob row.
    CymbalisPageModel pageModel;
    CymbalPage cymbal;

    juce::Path logoPath; // the DHammers logo, in design units (paintLabels)

    DropdownBox presetBox, channelBox;
    // The VELOCITY MAP (docs/VELOCITY_MAP.md; UI_SPEC section 12): its button under the CYMBAL box's spec line,
    // and its window over the cymbal area (the cymbal hidden while it is open), on the CYMBAL page.
    std::unique_ptr<MapButton> mapButton;
    std::unique_ptr<VelocityMapWindow> mapWindow;
    bool mapOpen = false;
    void setMapOpen (bool open);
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

    // Popup: a transparent layer that closes it on any click outside, and the panel.
    std::unique_ptr<juce::Component> popupLayer;
    std::unique_ptr<juce::Component> popup;
    std::function<void()> popupClosed;

    int shownChannel = -1;
    int shownPreset = -1;
    juce::String shownError;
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
