#pragma once
// The cymbal VELOCITY MAP's window (docs/VELOCITY_MAP.md section 8; docs/UI_SPEC.md section 12): the selected
// cymbal's map (cymbalis::CymbalVelocityMap), drawn and handled as Modalis's drum window: HIT STRENGTH in its top
// lane, the cymbal's other lane in its lower one, each 180 high (HIT STRENGTH alone 402). Where a preset has more
// than one other lane, tabs in the header choose it (owner, 2026-12-17: option 2, the tabs):
//
//   HIT STRENGTH     the velocity struck with, drawn as played through VELOCITY SENSITIVITY; the dotted diagonal
//                    is as played without the map.
//   BELL 1, BELL 2   (tabs; the lane titled STRIKE POSITION, as the drums') where the BELL row and the BELL2 row
//                    land between BELL and BOW: BLEND POSITION 1 (the dashed line; it moves both) plus the offset.
//   EDGE SWELL       the share a bow hit hands to the edge at BLEND POSITION 2 at 100 %; until edited, the tuned
//                    swell, drawn through HIT STRENGTH and VELOCITY SENSITIVITY, without points.
//   PEDAL            the pedal CC in -> the opening (14" HI HATS), on its own axis.
//   FOOT, SPLASH     (the hi-hats, since 2026-12-30) the pedal's FOOT velocity (how fast it closes) -> the velocity the
//                    FOOT, and the splash after it, is struck with; under each curve its pedal values as sliders
//                    (FOOT RE-ARM, FOOT AT SHUT; SPLASH WINDOW, SPLASH REOPEN, SPLASH SOFTEN), the TUNING page's.
//
// Drag a point; double-click to add one or to remove one (the ends stay at their x, up and down only); RESET (small,
// at HIT STRENGTH's title): the standard map. The selected point's readout stands on its lane's title row, at the
// right. Under the lanes, VELOCITY SENSITIVITY (the host parameter, CymbalPageModel::KnobId::velocitySensitivity) as a
// slider in Modalis's TUNING row style: its label, the slider, its value in a box and the reset arrow (owner,
// 2026-12-19; on the page as a knob until then). The plots are centred in the window (since 2026-12-19; 65 to the
// right until then). The owner places it (Cymbalis: 466,104, 700 x 636 over the cymbal; Modalis's CYMBAL tab: its
// drum window's 420,104, 740 x 636), opens it with its VELOCITY MAP  > button (MapButton) and passes it the hits.
#include "CymbalPageModel.h"
#include "PageLook.h"
#include <functional>
#include <vector>

namespace cymbalis::ui
{

// The left column's button: VELOCITY MAP  >, lit (and  <) while its window is open. Modalis's FooterButton's look.
class MapButton final : public juce::Component
{
public:
    explicit MapButton (const Fonts& fonts);
    std::function<void()> onClick;
    void setOpen (bool open);
    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override;

private:
    const Fonts& fonts;
    bool open = false;
};

class VelocityMapWindow final : public juce::Component, private juce::Timer
{
public:
    VelocityMapWindow (CymbalPageModel& model, const Fonts& fonts);
    ~VelocityMapWindow() override;

    std::function<void()> onClose;

    // The model's current preset and its map, read again (on opening, and when the preset changes).
    void refreshFromModel();
    // A hit of the selected cymbal (the owner's hit queue): lit where it played, fading over 1.2 s.
    void showHit (const HitEvent& e);
    // The lower lane's tab (0 the first), where the preset has tabs.
    void choose (int t);

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void visibilityChanged() override;
    void resized() override { layout(); }

    static constexpr float kPlotX = 85.0f, kPlotW = 530.0f;
    // The tabs fit in the header from here (right of VELOCITY MAP); otherwise they take a line of their own.
    static constexpr float kTabsLeft = 250.0f;
    // VELOCITY SENSITIVITY's row (window units): its top (the label's ink 4 below it), the slider's right end, the
    // value box and the reset arrow's centre, as Modalis's TUNING rows place theirs.
    static constexpr float kSensTop = 576.0f, kSensX0 = 34.0f, kSensTrackRight = 524.0f, kSensResetX = 646.0f;

private:
    enum class Lane
    {
        strength,
        bell1,
        bell2,
        swell,
        pedal,
        foot,
        splash
    };
    struct Sel
    {
        int lane = -1, index = -1; // lane: an index into lanes
    };
    enum class Drag
    {
        none,
        point,
        close,
        reset,
        tab,
        sensReset,
        pedalReset
    };
    struct LitHit
    {
        int vin;          // incoming velocity, 1 .. 127
        float played;     // struck with, 0 .. 1
        int row;
        float position;   // where it landed (0 edge .. 1 bell)
        float share;      // what it handed to the edge (0 .. 1)
        double startMs;
    };

    void timerCallback() override;
    void layout();
    std::vector<velmap::VelPoint>& points (Lane l);
    const std::vector<velmap::VelPoint>& points (Lane l) const;
    juce::Rectangle<float> area (int lane) const { return areas[(size_t) lane]; }
    bool ccAxis (int lane) const { return lanes[(size_t) lane] == Lane::pedal; }
    float xOf (int lane, float v) const;
    float vAt (int lane, float x) const;
    // a lane's value (as stored) shown 0 .. 1 bottom to top, and back for the mouse
    float shown (Lane l, float y) const;
    float stored (Lane l, float f, float current) const;
    float laneY (int lane, float f) const { return area (lane).getBottom() - juce::jlimit (0.0f, 1.0f, f) * area (lane).getHeight(); }
    float sens() const;
    float knob (CymbalPageModel::KnobId id) const;
    float standardShare (float vin) const; // the tuned swell at an incoming velocity, as played
    float curveShown (int lane, float v) const;
    juce::Point<float> pointPos (int lane, int i) const;
    Sel pointAt (juce::Point<float> m) const;
    void editSwell(); // the standard EDGE SWELL lane becomes points that follow it
    void push();
    juce::Rectangle<int> closeArea() const { return { getWidth() - 56, 21, 32, 32 }; }
    juce::Rectangle<int> resetArea() const { return { (int) (kPlotX + kPlotW) - 58, 74 + (int) shift, 58, 20 }; }
    juce::Rectangle<int> sensBox() const { return { 540, (int) kSensTop - 3, 72, 24 }; }
    juce::Rectangle<float> sensResetArea() const { return { kSensResetX - 13.0f, kSensTop - 5.0f, 26.0f, 28.0f }; }
    float sensTrackLeft() const;
    bool sensChanged() const;
    void resetSens();
    void paintSens (juce::Graphics& g);
    void paintLane (juce::Graphics& g, int lane);

    // The FOOT and SPLASH tabs' sliders (the model's pedal values), in VELOCITY SENSITIVITY's row look, under the curve.
    struct PedalRow
    {
        CymbalPageModel::PedalValue id;
        const char* label;
        const char* unit;
        const char* note;
        double lo, hi;
        int tabSlot; // -2 FOOT, -3 SPLASH
        bool negated = false; // SPLASH SOFTEN: the slider runs 0 .. 40 (more softening to the right), the value -40 .. 0 dB
        double value() const { return negated ? -slider.getValue() : slider.getValue(); }
        juce::Slider slider;
        float y = 0.0f;
        bool shown = false, resetOver = false;
    };
    std::vector<std::unique_ptr<PedalRow>> pedalRows;
    bool syncing = false; // the sliders set from the model, not by the mouse
    void syncPedalRows();
    void paintPedalRow (juce::Graphics& g, const PedalRow& r);
    juce::Rectangle<float> pedalResetArea (const PedalRow& r) const { return { kSensResetX - 13.0f, r.y - 5.0f, 26.0f, 28.0f }; }
    int pedalResetDown = -1;

    CymbalPageModel& model;
    const Fonts& fonts;
    int preset = -1;
    CymbalVelocityMap map;
    std::vector<Lane> lanes;
    std::vector<juce::Rectangle<float>> areas;
    // The tabs (since 2026-12-27): one per row the preset plays, by its label, then PEDAL on the hi-hats. A row's tab
    // shows its HIT STRENGTH and the lane that belongs to it (BELL: STRIKE POSITION, BELL 1; BELL2: BELL 2; BOW, BOW2:
    // EDGE SWELL); PEDAL its lane alone. In the header right of the title, or, where they don't fit (the stacks' two-
    // word rows), on a line of their own under it, the lanes 30 lower. The choice is kept while the window is open.
    std::vector<juce::String> tabNames;
    std::vector<int> tabSlot; // the row's slot, -1 for PEDAL
    std::vector<juce::Rectangle<int>> tabAreas;
    int tab = 0, tabOver = -1;
    bool tabLine = false;
    float shift = 0.0f;
    int slot() const noexcept { return tab >= 0 && tab < (int) tabSlot.size() ? tabSlot[(size_t) tab] : -1; }
    int bow() const noexcept { return CymbalVelocityMap::swellIndex (slot()); } // the row's EDGE SWELL, -1: none
    bool swellEdited() const noexcept { return bow() >= 0 && map.swellEdited[(size_t) bow()]; }
    Sel sel;
    Drag drag = Drag::none;
    std::vector<LitHit> lit;
    bool closeOver = false, resetOver = false, resetDown = false;
    float shownSens = -1.0f, shownBlend1 = -1.0f, shownBlend2 = -1.0f;
    // VELOCITY SENSITIVITY's slider (Modalis's TuneRow look) and its parameter attachment
    struct SensLook;
    std::unique_ptr<SensLook> sensLook;
    juce::Slider sensSlider;
    std::unique_ptr<juce::SliderParameterAttachment> sensAttachment;
    bool sensResetOver = false;
    CymbalInstrument::StandardSwell shownSwell;
};

} // namespace cymbalis::ui
