#pragma once

// The cymbal page's controls (docs/UI_SPEC.md sections 3 and 6; docs/CYMBAL_PAGE.md), drawn in design
// units with the page's look (PageLook.h): the knob, the rows' note, stick and PEDAL boxes, the note
// box's menu and the popup panel (the stick and CC menus; Cymbalis's preset and channel menus too),
// and KnobGroup, the labelled knobs the rows column and the knob row are made of.

#include "CymbalPageModel.h"
#include "PageLook.h"
#include "SlotTable.h"

#include <array>
#include <functional>
#include <memory>
#include <vector>

namespace cymbalis::ui
{

// A knob, drawn in design units (UI_SPEC section 6, "The knob": knob A since 2026-12-19, faint rings, the
// arc and a white dot riding it): vertical drag, double-click resets to the default. Its position arc
// (UI_SPEC section 6): from 7 o'clock for a unipolar knob, from 12 o'clock to either side for a bipolar one
// (Pan). The component is the knob's 128 x 128 square plus a margin that holds the arc and the dot's glow
// (14 since 2026-12-19, 4 until then); only the knob's square takes the mouse.
//
// WIDTH inside PAN (UI_SPEC section 9, "WIDTH"; Modalis's design, its PR #124, mockup WIDTH_in_PAN E; the owner,
// 2026-12-27): with setWidth, a wedge inside the rings shows the width, and a drag that starts within kWidthReach + 2
// of the centre sets it (300 units the whole range, the knob's own sensitivity), a double-click there resets it to
// 100 %; outside the rings the knob is as ever.
class Knob final : public juce::Slider
{
public:
    explicit Knob (bool bipolar);
    void paint (juce::Graphics& g) override;
    bool hitTest (int x, int y) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;

    static constexpr int margin = 14;             // around the knob's square, for the arc and the dot's glow (to 77 from the centre)
    static constexpr int size = 128 + 2 * margin; // the component's width and height
    static constexpr float kWidthReach = 48.0f;   // the wedge's radius, the rings' edge (the outer ring 47)
    static constexpr float kWidthMax = 2.0f, kWidthDefault = 1.0f;

    // The width the wedge shows and a drag inside sets (0 .. 2): `get` reads it, `set` sets it, `dragging` says when
    // a drag inside starts and ends. Without it the knob has no wedge.
    void setWidth (std::function<float()> get, std::function<void (float)> set, std::function<void (bool)> dragging);
    bool hasWidth() const noexcept { return widthGet != nullptr; }
    float shownWidth() const noexcept { return widthShown; } // the width last drawn

private:
    bool insideRings (juce::Point<float> p) const;
    const bool bipolar;
    std::function<float()> widthGet;
    std::function<void (float)> widthSet;
    std::function<void (bool)> widthDragging;
    bool widthDrag = false;
    float widthFrom = kWidthDefault, pressY = 0.0f, widthShown = kWidthDefault;
};

// The MIDI NOTE box of one slot: vertical drag changes the note; a click opens the
// MIDI LEARN / RESET DEFAULT menu; it pulses LEARN while learning.
class NoteBox final : public juce::Component
{
public:
    explicit NoteBox (const Fonts& fonts);

    void setNote (int n);
    void setLearning (bool l, float pulse);
    void setOpen (bool shouldBeOpen);
    void setLit (bool l); // the hit display lights the row that played
    std::function<void (int)> onNoteDragged;
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;

private:
    const Fonts& fonts;
    int note = -1;
    bool learning = false;
    float pulse = 1.0f;
    bool open = false;
    bool lit = false;
    int dragStartNote = -1;
    bool dragged = false;
};

// A stick box (the ARTICULATION column; STICK ARTICULATION until 2026-12-19). Rows with a choice open a TIP / SHOULDER popup;
// the others show their fixed stick, or a dash, and do nothing.
class StickBox final : public juce::Component
{
public:
    explicit StickBox (const Fonts& fonts);

    void setStick (Stick s, bool selectable);
    void setOpen (bool shouldBeOpen);
    void setLit (bool l); // the hit display lights the row that played
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override;

private:
    const Fonts& fonts;
    Stick stick = Stick::none;
    bool selectable = false;
    bool open = false;
    bool lit = false;
};

// The PEDAL row's box (the hi-hat; UI_SPEC section 3), drawn like a stick box: the pedal's MIDI
// CC, "CC 1" to "CC 127". A click opens a grid of CC 1-127.
class PedalBox final : public juce::Component
{
public:
    explicit PedalBox (const Fonts& fonts);

    void setCc (int cc);
    void setOpen (bool shouldBeOpen);
    std::function<void()> onClick;

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override;

private:
    const Fonts& fonts;
    int cc = 1;
    bool open = false;
};

// The note box's menu: MIDI LEARN, RESET DEFAULT and NONE, then a scrollable list of every
// note, C-2 (0) to G8 (127), with its number. The current note is selected and in view.
class NoteMenu final : public juce::Component
{
public:
    NoteMenu (const Fonts& fonts, int currentNote);
    ~NoteMenu() override;

    enum Action { learn = 0, resetDefault = 1, none = 2 };
    std::function<void (int)> onAction; // Action
    std::function<void (int)> onNote;   // MIDI note

    void paint (juce::Graphics& g) override;
    void resized() override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent& e) override;

    // Layout, in design units (tools/cymbalis_uitest uses the same numbers).
    static constexpr int width = 170;
    static constexpr int inset = 8;       // border + padding
    static constexpr int actionHeight = 34;
    static constexpr int gap = 8;         // between the actions and the list
    static constexpr int rowHeight = 26;
    static constexpr int visibleRows = 10;
    static constexpr int rowsAboveCurrent = 4; // the current note is the 5th visible row
    static int height() { return 2 * inset + 3 * actionHeight + gap + visibleRows * rowHeight; }

private:
    class List;
    int actionAt (juce::Point<int> p) const;
    juce::Rectangle<int> actionBounds (int i) const;

    const Fonts& fonts;
    std::unique_ptr<List> list;
    juce::Viewport viewport;
    int hover = -1;
};

// A popup list or grid in the page's palette. Items are laid out in `columns` columns,
// row by row. It closes on a choice or on a click anywhere else. A list (one column) of more than
// `visibleRows` rows (0: no limit) shows that many and scrolls, with a scroll bar in the note menu's
// colours in its right padding (since 2026-12-19, the CYMBAL list: 15" RAVEN HIHATS made it eighteen
// names, 20" HEAVY EARTH RIDE nineteen on 2026-12-22, 14" THIN DARK HI HATS twenty on 2026-12-25); the chosen item is
// in view when it opens.
class PopupPanel final : public juce::Component
{
public:
    PopupPanel (const Fonts& fonts, juce::StringArray items, int selected, int columns, juce::Point<int> itemSize,
                int visibleRows = 0);
    ~PopupPanel() override;

    std::function<void (int)> onChoose; // index of the chosen item
    void setTextSize (float size) { textSize = size; } // the items' font size (0: the popups' common size)

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent& e) override;

    static constexpr int border = 2;
    static constexpr int padding = 6;
    static constexpr int scrollBarThickness = padding; // in the list's right padding: its items keep their width

    // A scrolling list's view (nullptr: the panel shows every item); for tools/cymbalis_uitest.
    juce::Viewport* scrollView() noexcept { return scroller != nullptr ? &viewport : nullptr; }

private:
    class Scroller;
    int itemAt (juce::Point<int> p) const;
    juce::Rectangle<int> itemBounds (int index) const;
    void paintItem (juce::Graphics& g, int index, juce::Rectangle<int> r) const;
    void setHover (int h);

    const Fonts& fonts;
    juce::StringArray items;
    int selected, columns;
    juce::Point<int> itemSize;
    float textSize = 0.0f;
    int hover = -1;
    std::unique_ptr<Scroller> scroller; // a scrolling list's items, in viewport
    juce::Viewport viewport;
};

// A group of the page (the rows column, the knob row; docs/CYMBAL_PAGE.md): a transparent component
// whose own clicks fall through to the owner's page (its children take theirs). Its drawing and its
// children's places are given in the 1536 x 1024 reference page's design units (UI_SPEC section 3),
// where its top left corner is frameOrigin(): it draws through a translation by -frameOrigin(), and
// its children sit at their page places less frameOrigin(). Placed at frameOrigin() (as Cymbalis
// places it), every coordinate it draws with is the one the page drew with before it was a group.
class PageGroup : public juce::Component
{
protected:
    explicit PageGroup (juce::Point<int> frameOrigin);
    // A page rectangle in this component's coordinates.
    juce::Rectangle<int> fromPage (juce::Rectangle<int> r) const { return r - frame; }
    // Called at the start of paint(): from there on, `g` draws in page units.
    void drawInPageUnits (juce::Graphics& g) const;

private:
    const juce::Point<int> frame;
};

// Labelled knobs (UI_SPEC section 6): each knob with its header over it; while a knob is dragged,
// its readout (its parameter's value as text) in the header's place. Each knob is attached to its
// parameter (CymbalPageModel::knobParameter) and returns to the parameter's default on a
// double-click.
class KnobGroup : public PageGroup, private juce::Slider::Listener
{
public:
    ~KnobGroup() override;

    struct Spec
    {
        CymbalPageModel::KnobId id;
        juce::Point<float> centre;   // page units
        const char* label;
        juce::Point<float> labelInk; // the header's ink top left, page units (x set by the group when centred)
        bool centred;                // the header centred on the knob
        float spacing;               // the header's letter spacing
        juce::Colour colour;
        bool bipolar;                // the arc from 12 o'clock (Pan)
    };

    Knob& knob (size_t i) { return *knobs[i]; }
    size_t numKnobs() const noexcept { return knobs.size(); }
    const Spec& spec (size_t i) const { return specs[i]; }

protected:
    KnobGroup (CymbalPageModel& model, const Fonts& fonts, juce::Point<int> frameOrigin, std::vector<Spec> specs);

    // The visible knobs' headers or readouts, in page units (after drawInPageUnits).
    void paintKnobHeaders (juce::Graphics& g) const;
    // The marks under knob i, drawn from its centre in page units (after drawInPageUnits), and only
    // while it shows (UI_SPEC section 6): a word at each end, each centred 73 units either side of the
    // knob, 77 below its centre (PAN's L and R; a Blend Position knob's end rows); or, with no words,
    // - and + (VELOCITY SENSITIVITY, LEVEL).
    void paintKnobEnds (juce::Graphics& g, size_t i, const char* left = nullptr, const char* right = nullptr) const;

    CymbalPageModel& model;
    const Fonts& fonts;

private:
    juce::Rectangle<int> labelArea (size_t i) const; // this component's coordinates

    void sliderValueChanged (juce::Slider*) override;
    void sliderDragStarted (juce::Slider*) override;
    void sliderDragEnded (juce::Slider*) override;

    std::vector<Spec> specs;
    std::vector<std::unique_ptr<Knob>> knobs;
    std::vector<std::unique_ptr<juce::SliderParameterAttachment>> attachments;
    int draggingKnob = -1;
    bool draggingWidth = false; // the dragged knob's drag is its WIDTH (PAN's header reads WIDTH n%)

public:
    // PAN's wedge redrawn if the model's width moved (the session loaded, the owner set it): from the owner's refresh.
    void refreshWidth();
};

// A short two-position slide in the style of Modalis's SNARES switch (its TUNING page's TuneRow, Format::onOff;
// since 2026-12-21, the JINGLES and SIZZLE panels): a rounded track 96 wide, bronze up to the thumb, the thumb at the
// left (OFF) or the right (ON), OFF and ON under its ends. A click flips it; a drag past the middle sets the side it
// ends on (onChange with the new side). Its component: the track's left end kThumb in, its centre line kThumb + 1
// down; 2 x kThumb + 97 wide, 40 high (the end words under it).
class SlideSwitch final : public juce::Component
{
public:
    static constexpr float kTrack = 96.0f, kThumb = 7.0f; // Modalis's switchWidth and kThumbRadius

    explicit SlideSwitch (const Fonts& f);
    void setOn (bool o);
    bool isOn() const noexcept { return on; }
    std::function<void (bool)> onChange;

    void paint (juce::Graphics& g) override;
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseDown (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override;

private:
    const Fonts& fonts;
    bool on = false;
};

} // namespace cymbalis::ui
