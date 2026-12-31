#pragma once

// Tuning code only (CYMBALIS_WITH_TUNING): the TUNING page's MODES view (docs/TUNING.md, "MODES view"; live-engine
// decision 52). Every mode of the shown part's bake, the modes that stand out of the ring, the pairs that beat, the
// modes stacked on one pitch, and a way to find a tone by ear while playing: a muted window swept across the whole
// range (SWEEP), a span or range muted or soloed, a mode muted, its level or ring changed. Mode edits are tuning
// values (whole cymbal, saved in tuning files); the audition (SWEEP, SOLO) never is.

#include "Tuning.h"
#include "Bake.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>
#include <memory>
#include <vector>

namespace cymbalis::tuning
{

class TuningLookAndFeel;

class ModesView final : public juce::Component
{
public:
    // Below this size the panel scrolls the view (the help lines go first, below 760 px high).
    static constexpr int kMinWidth = 920, kMinHeight = 690;
    explicit ModesView (TuningLookAndFeel& look);
    ~ModesView() override;

    // The shown part: its bake, its articulations (names, bake entries), and how to read and change its tuning.
    void setSource (std::shared_ptr<const BakeData> bake, const juce::StringArray& articulationNames,
                    const std::vector<size_t>& articulationEntries, std::function<Tuning()> get,
                    std::function<void (const std::function<void (Tuning&)>&)> change);
    // The tuning changed elsewhere (RESET ALL, LOAD...): read it again and redraw.
    void refresh();
    // Leaving the view, or the preset: the audition (SWEEP, SOLO) off.
    void stopAudition();

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseMove (const juce::MouseEvent& e) override;

private:
    enum class Audition { none, sweep, soloMode, soloRange };
    struct Pair
    {
        int a, b;
    };

    void analyse();                       // levels and marks for the articulation, velocity and view
    void openBand (int band);
    void selectMode (int mode);
    void edit (int mode, const std::function<void (ModeEdit&)>& change);
    // The same change on several modes at once (one tuning change); i is the mode's place in `modes`.
    void editMany (const std::vector<int>& modes, const std::function<void (ModeEdit&, size_t i)>& change);
    std::vector<int> targets() const; // what the MODE panel's buttons act on: the picked modes, else the selected one
    bool isPicked (int mode) const;
    void muteRange (double lo, double hi);
    void unmuteRange (int index);
    void setAudition (Audition kind, double lo, double hi);
    void sweepWindow (double& lo, double& hi) const;
    void stepSweep (int direction);
    const ModeEdit* editOf (int mode) const;
    void layoutButtons();
    double bandTop() const;                              // the opened band's loudest sounding level: the band's 0 dB
    int dotAt (juce::Point<float> p, bool inLane) const; // the mode whose dot (band or RING lane) is at p, or -1
    float ringY (double seconds) const;

    float stripX (double hz) const;
    double stripHz (float x) const;
    float bandX (double hz) const;
    double bandHz (float x) const;
    float levelY (double db) const;

    TuningLookAndFeel& look;
    std::shared_ptr<const BakeData> bake;
    std::vector<size_t> entries;
    std::function<Tuning()> getTuning;
    std::function<void (const std::function<void (Tuning&)>&)> changeTuning;
    Tuning tuning;

    // Per mode: its level (dB, as shown: at the hit or in the tail, every edit but its own mute), output factor,
    // the share of what the ear hears around it (0..1), whether it stands out, its band.
    std::vector<double> level, share;
    std::vector<char> stands, silent;
    std::vector<int> band;
    std::vector<Pair> beats;   // in the open band
    std::vector<Pair> stacked; // anywhere
    // RING lane and LONG RING: each mode's ring time (its T60 with every ring value, s), its ratio to the median of its
    // sounding neighbours within 1/4 octave, and whether it rings long (over 1.5x).
    std::vector<double> ringS, ringRatio;
    std::vector<char> longRing;
    int longCount = 0;
    double topLevel = 0.0;     // the loudest shown level
    int standCount = 0;

    int openedBand = 15;
    double shownLo = 0.0, shownHi = 1.0; // the opened band's range as drawn (Hz)
    int selected = -1;
    std::vector<int> picked; // the modes picked together (Shift-click, or a range dragged across the band); dragged as one
    bool inTail = true;
    bool markStands = true, markBeats = true, markStacked = true, markLong = true;
    double velocity = 1.0;

    Audition audition = Audition::none;
    double sweepCentre = 3000.0; // Hz: the sweep window's centre
    int sweepWidth = 0;          // 0: 1/3 octave, 1: 1/6 octave, 2: 100 Hz, 3: 25 Hz

    // A selection: across the strip (any span) or the band (a range); lo < hi when there is one.
    double selLo = 0.0, selHi = 0.0;
    bool dragging = false, dragOnStrip = false;
    float dragFrom = 0.0f;
    // Dragging a mode's dot: 1 its level (in the band), 2 its ring time (in the RING lane).
    int dragKind = 0, dragMode = -1;
    float dragStartY = 0.0f, dragStartValue = 0.0f;
    std::vector<int> dragModes;         // the modes a dot drag moves (the picked ones)
    std::vector<float> dragStartValues; // each one's level edit or ring factor when the drag began
    double dragTop = 0.0;  // the band's 0 dB, held while a level drag runs (so the dot stays under the mouse)
    juce::String dragText; // the value shown beside the dot while it moves
    bool pressDone = false; // the press was taken by mouseDown (a Shift-click): its release changes nothing

    juce::Rectangle<int> controls, strip, sweepRow, bandArea, plot, ringLane, panel, mutedRow, help;
    std::vector<std::pair<juce::Rectangle<int>, int>> chips; // the edit chips: a mode, or -1 - a muted range

    juce::ComboBox articulationBox, velocityBox, widthBox;
    juce::TextButton atHitButton { "AT THE HIT" }, inTailButton { "IN THE TAIL" };
    juce::TextButton longButton { "LONG RING" }, standsButton { "STANDS OUT" }, beatsButton { "BEATING" }, stackedButton { "STACKED" };
    juce::TextButton sweepOnButton { "ON" }, sweepOffButton { "OFF" }, sweepPrevButton { "<" }, sweepNextButton { ">" };
    juce::TextButton openBandButton { "OPEN BAND" }, bandPrevButton, bandNextButton;
    juce::TextButton muteRangeButton { "MUTE RANGE" }, soloRangeButton { "SOLO RANGE" };
    juce::TextButton levelDown { "-" }, levelUp { "+" }, ringDown { "-" }, ringUp { "+" };
    juce::TextButton muteButton { "MUTE" }, soloButton { "SOLO" }, resetButton { "RESET" }, resetAllButton { "RESET ALL" };
};

} // namespace cymbalis::tuning
