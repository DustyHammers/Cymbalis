#pragma once
// The cymbal VELOCITY MAP's window (docs/VELOCITY_MAP.md, "The window"; docs/UI_SPEC.md section 12): the
// selected cymbal's map (cymbalis::CymbalVelocityMap), drawn and handled as Modalis's drum window, with the
// cymbal's own lanes, approved by the owner from the mockups of 2026-12-17:
//
//   POSITION         the preset's side profile, each hit a dot where it lands; a swelling bow hit's dot glides
//                    toward the edge as far as its share takes it (presets with the swell).
//   HIT STRENGTH     the velocity struck with, drawn as played through VELOCITY SENSITIVITY; the dotted diagonal
//                    is as played without the map.
//   BELL 1, BELL 2   where the BELL row (BELL 1) and the BELL2 row (BELL 2) land between BELL and BOW, each its
//                    own lane: BLEND POSITION 1 (the dashed line) plus the lane's offset.
//   EDGE SWELL       the share a bow hit hands to the edge at BLEND POSITION 2 at 100 %; until edited, the tuned
//                    swell, drawn through HIT STRENGTH and VELOCITY SENSITIVITY.
//   PEDAL            the pedal CC in -> the opening (14" HI HATS), on its own axis.
//
// Drag a point; double-click to add one or to remove one (the ends stay at their x, up and down only); RESET:
// the standard map. The owner places it (Cymbalis: 466,104, 700 x 636 over the cymbal; Modalis's CYMBAL tab: its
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

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void visibilityChanged() override;

    static constexpr float kPlotX = 150.0f, kPlotW = 530.0f;

private:
    enum class Lane
    {
        strength,
        bell1,
        bell2,
        swell,
        pedal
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
        reset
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
    juce::Rectangle<int> resetArea() const { return { (int) (kPlotX + kPlotW) - 132, getHeight() - 50, 132, 34 }; }
    void paintLane (juce::Graphics& g, int lane);
    void paintProfile (juce::Graphics& g);
    juce::Point<float> surface (float r) const;
    float heightAt (float r) const;

    CymbalPageModel& model;
    const Fonts& fonts;
    int preset = -1;
    CymbalVelocityMap map;
    std::vector<Lane> lanes;
    std::vector<juce::Rectangle<float>> areas;
    std::vector<std::pair<float, float>> profile; // (r / R, height / R), centre outwards
    juce::Rectangle<float> profileArea;
    Sel sel;
    Drag drag = Drag::none;
    std::vector<LitHit> lit;
    bool closeOver = false, resetOver = false, resetDown = false;
    float shownSens = -1.0f, shownBlend1 = -1.0f, shownBlend2 = -1.0f;
    CymbalInstrument::StandardSwell shownSwell;
};

} // namespace cymbalis::ui
