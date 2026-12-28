#include "PageWidgets.h"

#include <cmath>
#include <iterator>

namespace cymbalis::ui
{

// =====================================================================================
namespace
{
// The position arc (UI_SPEC section 6): radius to the middle of the line, line width, and
// the sweep, the knob's own range, in degrees each side of 12 o'clock.
constexpr float kArcRadius = 63.0f;
constexpr float kArcWidth = 2.5f;
constexpr float kArcSweep = 150.0f;

juce::Point<float> onCircle (juce::Point<float> c, float radius, float degrees)
{
    const float a = juce::degreesToRadians (degrees); // clockwise from 12 o'clock
    return { c.x + radius * std::sin (a), c.y - radius * std::cos (a) };
}

// The arc from `from` to `to` (degrees clockwise from 12 o'clock, in either order), with butt
// ends, its colour changing along it: `colourAt` (an angle) for each step of at most 1
// degree. The line is the arc's outline, as a clip, filled step by step; each step reaches
// half a step into the next, which is drawn over it, and the first and last reach past the
// ends, so the clip alone draws the line's edges and ends: no seams between steps.
template <typename ColourAt>
void paintArc (juce::Graphics& g, juce::Point<float> c, float from, float to, ColourAt colourAt)
{
    const float lo = std::min (from, to), hi = std::max (from, to);
    if (hi - lo < 1.0e-3f)
        return;
    juce::Path arc, line;
    arc.addCentredArc (c.x, c.y, kArcRadius, kArcRadius, 0.0f, juce::degreesToRadians (lo), juce::degreesToRadians (hi), true);
    juce::PathStrokeType (kArcWidth, juce::PathStrokeType::curved, juce::PathStrokeType::butt).createStrokedPath (line, arc);
    juce::Graphics::ScopedSaveState state (g);
    g.reduceClipRegion (line);
    const int steps = std::max (1, (int) std::ceil (hi - lo));
    const float step = (hi - lo) / (float) steps;
    const float reach = kArcRadius + kArcWidth; // past the line's outer edge
    for (int i = 0; i < steps; ++i)
    {
        const float a0 = i == 0 ? lo - 1.0f : lo + step * (float) i;
        const float a1 = i == steps - 1 ? hi + 1.0f : lo + step * ((float) i + 1.5f);
        juce::Path wedge;
        wedge.startNewSubPath (c);
        wedge.lineTo (onCircle (c, reach, a0));
        wedge.lineTo (onCircle (c, reach, a1));
        wedge.closeSubPath();
        g.setColour (colourAt (lo + step * ((float) i + 0.5f)));
        g.fillPath (wedge);
    }
}

// The knob (UI_SPEC section 6, "The knob"; knob A, the owner's choice from the project session's mockups,
// 2026-12-19): no body and no pointer; four faint lathe rings, the position arc around them is the knob, and a
// white dot with a warm glow rides the arc at the knob's position. Drawn at the screen's resolution under the
// editor's transform; nothing is cached. Until 2026-12-19 a shaded body, a rim and a pointer line.
constexpr float kRingFirst = 20.0f, kRingStep = 9.0f, kRingWidth = 0.7f; // radii 20, 29, 38, 47
constexpr float kDotRadius = 5.0f;
const juce::Colour kDotGlow { 0xfff6e8c8 };
const juce::Colour kDot { 0xfff7f4ee };

void strokeSegment (juce::Graphics& g, juce::Point<float> from, juce::Point<float> to, float width, juce::Colour colour)
{
    juce::Path segment;
    segment.startNewSubPath (from);
    segment.lineTo (to);
    g.setColour (colour);
    g.strokePath (segment, juce::PathStrokeType (width, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
}

// The rings, dim bronze, a little brighter outwards.
void paintKnob (juce::Graphics& g, juce::Point<float> c)
{
    for (int i = 0; i < 4; ++i)
    {
        const float r = kRingFirst + kRingStep * (float) i;
        g.setColour (palette::bronze.withAlpha (0.18f + 0.04f * (float) i));
        g.drawEllipse (c.x - r, c.y - r, 2.0f * r, 2.0f * r, kRingWidth);
    }
}

// The white dot on the arc at angle a (degrees clockwise from 12 o'clock), over two glow discs.
void paintDot (juce::Graphics& g, juce::Point<float> c, float a)
{
    const auto q = onCircle (c, kArcRadius, a);
    for (const auto& [r, alpha] : { std::pair { kDotRadius * 2.8f, 0.08f }, std::pair { kDotRadius * 1.8f, 0.22f } })
    {
        g.setColour (kDotGlow.withAlpha (alpha));
        g.fillEllipse (juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (q));
    }
    g.setColour (kDot);
    g.fillEllipse (juce::Rectangle<float> (2.0f * kDotRadius, 2.0f * kDotRadius).withCentre (q));
}
} // namespace

Knob::Knob (bool isBipolar) : bipolar (isBipolar)
{
    setSliderStyle (juce::Slider::RotaryVerticalDrag);
    setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    setMouseDragSensitivity (300);
    setScrollWheelEnabled (false); // only a drag (or double-click, or the host) changes a value
}

bool Knob::hitTest (int x, int y)
{
    return getLocalBounds().reduced (margin).contains (x, y); // the knob's 128 x 128 square, not the arc's margin
}

void Knob::paint (juce::Graphics& g)
{
    // p: the knob's position 0-1, which turns the pointer and lights the arc.
    const float p = (float) juce::jlimit (0.0, 1.0, valueToProportionOfLength (getValue()));
    const auto c = getLocalBounds().toFloat().getCentre();
    paintKnob (g, c);

    // The arc: the track over the whole sweep, then the lit part. Unipolar: from 7 o'clock
    // by p, dark bronze at 7 o'clock to bright gold at 5 o'clock. Bipolar: from 12 o'clock to
    // the knob's side, dark bronze at the centre to bright gold at either end.
    paintArc (g, c, -kArcSweep, kArcSweep, [] (float) { return palette::arcTrack; });
    const auto gold = [] (float t) { return palette::arcDark.interpolatedWith (palette::arcBright, juce::jlimit (0.0f, 1.0f, t)); };
    if (bipolar)
        paintArc (g, c, 0.0f, 2.0f * kArcSweep * (p - 0.5f), [&gold] (float a) { return gold (std::abs (a) / kArcSweep); });
    else
        paintArc (g, c, -kArcSweep, -kArcSweep + 2.0f * kArcSweep * p,
                  [&gold] (float a) { return gold ((a + kArcSweep) / (2.0f * kArcSweep)); });
    // the dot at the knob's position, on the arc (12 o'clock at Pan's centre)
    paintDot (g, c, -kArcSweep + 2.0f * kArcSweep * p);

    // WIDTH (mockup WIDTH_in_PAN E, Modalis's): a wedge from the centre to the rings' edge, centred where the knob
    // stands, its half-angle 45 degrees x the width (100 %: a quarter of the circle; 200 %: a half moon); filled from
    // 5 % at the centre to 42 % at its edge in the arc's bright gold, outlined at 55 %; at 0 % (mono) a line.
    if (widthGet == nullptr)
        return;
    widthShown = juce::jlimit (0.0f, kWidthMax, widthGet());
    const float towards = -kArcSweep + 2.0f * kArcSweep * p, half = 45.0f * widthShown;
    if (half < 1.0f)
    {
        g.setColour (palette::arcBright.withAlpha (0.85f));
        g.drawLine (juce::Line<float> (c, onCircle (c, kWidthReach, towards)), 2.0f);
        return;
    }
    juce::Path wedge;
    wedge.startNewSubPath (c);
    wedge.addCentredArc (c.x, c.y, kWidthReach, kWidthReach, 0.0f, juce::degreesToRadians (towards - half),
                         juce::degreesToRadians (towards + half), false);
    wedge.closeSubPath();
    g.setGradientFill (juce::ColourGradient (palette::arcBright.withAlpha (0.05f), c, palette::arcBright.withAlpha (0.42f),
                                             c.translated (kWidthReach, 0.0f), true));
    g.fillPath (wedge);
    g.setColour (palette::arcBright.withAlpha (0.55f));
    g.strokePath (wedge, juce::PathStrokeType (1.0f, juce::PathStrokeType::mitered));
}

void Knob::setWidth (std::function<float()> get, std::function<void (float)> set, std::function<void (bool)> dragging)
{
    widthGet = std::move (get);
    widthSet = std::move (set);
    widthDragging = std::move (dragging);
    repaint();
}

bool Knob::insideRings (juce::Point<float> p) const
{
    return widthGet != nullptr && p.getDistanceFrom (getLocalBounds().toFloat().getCentre()) <= kWidthReach + 2.0f;
}

void Knob::mouseDown (const juce::MouseEvent& e)
{
    widthDrag = insideRings (e.position);
    if (! widthDrag)
    {
        juce::Slider::mouseDown (e);
        return;
    }
    widthFrom = juce::jlimit (0.0f, kWidthMax, widthGet());
    pressY = e.position.y;
    if (widthDragging)
        widthDragging (true);
}

void Knob::mouseDrag (const juce::MouseEvent& e)
{
    if (! widthDrag)
    {
        juce::Slider::mouseDrag (e);
        return;
    }
    widthSet (juce::jlimit (0.0f, kWidthMax, widthFrom + (pressY - e.position.y) / 300.0f * kWidthMax));
    repaint();
}

void Knob::mouseUp (const juce::MouseEvent& e)
{
    if (! widthDrag)
    {
        juce::Slider::mouseUp (e);
        return;
    }
    widthDrag = false;
    if (widthDragging)
        widthDragging (false);
    repaint();
}

void Knob::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! insideRings (e.position))
    {
        juce::Slider::mouseDoubleClick (e);
        return;
    }
    widthSet (kWidthDefault);
    repaint();
}

// =====================================================================================
NoteBox::NoteBox (const Fonts& f) : fonts (f)
{
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void NoteBox::setNote (int n)
{
    note = n;
    repaint();
}

void NoteBox::setLearning (bool l, float p)
{
    if (l != learning || (l && std::abs (p - pulse) > 0.01f))
    {
        learning = l;
        pulse = p;
        repaint();
    }
}

void NoteBox::setOpen (bool shouldBeOpen)
{
    open = shouldBeOpen;
    repaint();
}

void NoteBox::setLit (bool l)
{
    if (l != lit)
    {
        lit = l;
        repaint();
    }
}

void NoteBox::paint (juce::Graphics& g)
{
    const auto outline = open ? palette::openOutline : (isMouseOver() || lit ? palette::bronze : palette::rowOutline);
    drawBoxOutline (g, getLocalBounds(), outline);
    const auto area = getLocalBounds().toFloat();
    const auto f = fonts.font (kRowSize, kNoteValueSpacing);
    if (learning)
    {
        drawValue (g, f, "LEARN", area, palette::label.withMultipliedAlpha (pulse));
        return;
    }
    if (note < 0)
    {
        drawValue (g, f, emDash, area, palette::secondary);
        return;
    }
    // Name in the value colour, number in the secondary colour, on one baseline.
    const juce::String name = noteName (note), number (note);
    const auto bn = inkBounds (f, name), bm = inkBounds (f, number);
    const float gap = 6.0f;
    const float x0 = area.getCentreX() - (bn.getWidth() + gap + bm.getWidth()) * 0.5f;
    const float base = capBaseline (f, area);
    drawInkText (g, f, name, { x0, base + bn.getY() }, palette::label);
    drawInkText (g, f, number, { x0 + bn.getWidth() + gap, base + bm.getY() }, palette::secondary);
}

void NoteBox::mouseDown (const juce::MouseEvent&)
{
    dragStartNote = note;
    dragged = false;
}

// Vertical drag: one semitone per 8 design units, up is higher. Below 0 is unassigned.
void NoteBox::mouseDrag (const juce::MouseEvent& e)
{
    const int dy = e.getDistanceFromDragStartY();
    if (! dragged && std::abs (dy) < 4)
        return;
    dragged = true;
    const int start = dragStartNote < 0 ? 60 : dragStartNote;
    const int n = juce::jlimit (-1, 127, start - dy / 8);
    if (n != note && onNoteDragged)
        onNoteDragged (n);
}

void NoteBox::mouseUp (const juce::MouseEvent&)
{
    if (! dragged && onClick)
        onClick();
}

// =====================================================================================
StickBox::StickBox (const Fonts& f) : fonts (f) {}

void StickBox::setStick (Stick s, bool canChoose)
{
    stick = s;
    selectable = canChoose;
    setMouseCursor (selectable ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
    repaint();
}

void StickBox::setOpen (bool shouldBeOpen)
{
    open = shouldBeOpen;
    repaint();
}

void StickBox::setLit (bool l)
{
    if (l != lit)
    {
        lit = l;
        repaint();
    }
}

void StickBox::paint (juce::Graphics& g)
{
    auto outline = lit ? palette::bronze : palette::rowOutline;
    if (selectable)
        outline = open ? palette::openOutline : (isMouseOver() || lit ? palette::bronze : palette::rowOutline);
    drawBoxOutline (g, getLocalBounds(), outline);
    const auto f = fonts.font (kRowSize, kStickValueSpacing);
    if (stick == Stick::none)
        drawValue (g, f, emDash, getLocalBounds().toFloat(), palette::secondary);
    else
        drawValue (g, f, stickName (stick), getLocalBounds().toFloat(), palette::label);
}

void StickBox::mouseUp (const juce::MouseEvent& e)
{
    if (selectable && onClick && e.mouseWasClicked())
        onClick();
}

// =====================================================================================
PedalBox::PedalBox (const Fonts& f) : fonts (f)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    setTitle ("PEDAL CC"); // with its value, for screen readers (and tools/cymbalis_uitest)
    setDescription ("CC " + juce::String (cc));
}

void PedalBox::setCc (int c)
{
    cc = c;
    setDescription ("CC " + juce::String (cc));
    repaint();
}

void PedalBox::setOpen (bool shouldBeOpen)
{
    open = shouldBeOpen;
    repaint();
}

void PedalBox::paint (juce::Graphics& g)
{
    drawBoxOutline (g, getLocalBounds(), open ? palette::openOutline : (isMouseOver() ? palette::bronze : palette::rowOutline));
    drawValue (g, fonts.font (kRowSize, kStickValueSpacing), "CC " + juce::String (cc), getLocalBounds().toFloat(), palette::label);
}

void PedalBox::mouseUp (const juce::MouseEvent& e)
{
    if (onClick && e.mouseWasClicked())
        onClick();
}

// =====================================================================================
// The scrolling part of the note menu: one row per MIDI note.
class NoteMenu::List final : public juce::Component
{
public:
    List (const Fonts& f, int current) : fonts (f), currentNote (current)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    }

    std::function<void (int)> onNote;

    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        const int first = juce::jmax (0, clip.getY() / rowHeight);
        const int last = juce::jmin (127, clip.getBottom() / rowHeight);
        const auto f = fonts.font (kRowSize, kNoteValueSpacing);
        for (int n = first; n <= last; ++n)
        {
            const auto r = rowBounds (n);
            if (n == currentNote)
            {
                g.setColour (palette::openOutline);
                g.drawRect (r.reduced (2, 1), 1);
            }
            else if (n == hover)
            {
                g.setColour (palette::bronze);
                g.drawRect (r.reduced (2, 1), 1);
            }
            // Name in the value colour, number in the secondary colour, as in the note box.
            const juce::String name = noteName (n), number (n);
            const auto area = r.toFloat();
            const float base = capBaseline (f, area);
            const auto bn = inkBounds (f, name), bm = inkBounds (f, number);
            drawInkText (g, f, name, { area.getX() + 14.0f, base + bn.getY() }, palette::label);
            drawInkText (g, f, number, { area.getRight() - 14.0f - bm.getWidth(), base + bm.getY() }, palette::secondary);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.y / rowHeight); }
    void mouseExit (const juce::MouseEvent&) override { setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int n = e.y / rowHeight;
        if (e.mouseWasClicked() && n >= 0 && n <= 127 && onNote)
            onNote (n);
    }

    juce::Rectangle<int> rowBounds (int n) const { return { 0, n * rowHeight, getWidth(), rowHeight }; }

private:
    void setHover (int h)
    {
        if (h == hover)
            return;
        if (hover >= 0) repaint (rowBounds (hover));
        hover = h;
        if (hover >= 0) repaint (rowBounds (hover));
    }

    const Fonts& fonts;
    int currentNote;
    int hover = -1;
};

namespace
{
const char* const kNoteActions[] = { "MIDI LEARN", "RESET DEFAULT", "NONE" };
}

NoteMenu::NoteMenu (const Fonts& f, int currentNote) : fonts (f)
{
    list = std::make_unique<List> (fonts, currentNote);
    list->onNote = [this] (int n) {
        if (onNote)
            onNote (n);
    };
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (8);
    viewport.setSingleStepSizes (rowHeight, rowHeight);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, palette::bronze);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, palette::popup);
    viewport.setViewedComponent (list.get(), false);
    addAndMakeVisible (viewport);
    setSize (width, height());
    const int first = juce::jlimit (0, 128 - visibleRows, (currentNote < 0 ? 60 : currentNote) - rowsAboveCurrent);
    viewport.setViewPosition (0, first * rowHeight);
}

NoteMenu::~NoteMenu() = default;

juce::Rectangle<int> NoteMenu::actionBounds (int i) const
{
    return { inset, inset + i * actionHeight, width - 2 * inset, actionHeight };
}

int NoteMenu::actionAt (juce::Point<int> p) const
{
    for (int i = 0; i < 3; ++i)
        if (actionBounds (i).contains (p))
            return i;
    return -1;
}

void NoteMenu::resized()
{
    const int top = inset + 3 * actionHeight + gap;
    viewport.setBounds (inset, top, width - 2 * inset, visibleRows * rowHeight);
    list->setSize (viewport.getMaximumVisibleWidth(), 128 * rowHeight);
}

void NoteMenu::paint (juce::Graphics& g)
{
    g.fillAll (palette::popup);
    drawBoxOutline (g, getLocalBounds(), palette::boxOutline);
    const auto f = fonts.font (kRowSize, kPopupSpacing);
    for (int i = 0; i < 3; ++i)
    {
        const auto r = actionBounds (i);
        if (i == hover)
        {
            g.setColour (palette::bronze);
            g.drawRect (r.reduced (2), 1);
        }
        drawValue (g, f, kNoteActions[i], r.toFloat(), palette::label);
    }
    g.setColour (palette::divider);
    g.fillRect (inset, inset + 3 * actionHeight + gap / 2, width - 2 * inset, 1);
}

void NoteMenu::mouseMove (const juce::MouseEvent& e)
{
    const int h = actionAt (e.getPosition());
    if (h != hover)
    {
        hover = h;
        repaint();
    }
}

void NoteMenu::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
}

void NoteMenu::mouseUp (const juce::MouseEvent& e)
{
    const int i = actionAt (e.getPosition());
    if (i >= 0 && onAction)
        onAction (i);
}

// =====================================================================================
// A scrolling list's items, one column, in the panel's viewport.
class PopupPanel::Scroller final : public juce::Component
{
public:
    explicit Scroller (PopupPanel& p) : panel (p) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    juce::Rectangle<int> rowBounds (int i) const { return { 0, i * panel.itemSize.y, getWidth(), panel.itemSize.y }; }
    void paint (juce::Graphics& g) override
    {
        const auto clip = g.getClipBounds();
        const int first = juce::jmax (0, clip.getY() / panel.itemSize.y);
        const int last = juce::jmin (panel.items.size() - 1, clip.getBottom() / panel.itemSize.y);
        for (int i = first; i <= last; ++i)
            panel.paintItem (g, i, rowBounds (i));
    }
    void mouseMove (const juce::MouseEvent& e) override { panel.setHover (rowAt (e.y)); }
    void mouseExit (const juce::MouseEvent&) override { panel.setHover (-1); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const int i = rowAt (e.y);
        if (e.mouseWasClicked() && i >= 0 && panel.onChoose)
            panel.onChoose (i);
    }

private:
    int rowAt (int y) const { return y >= 0 && y / panel.itemSize.y < panel.items.size() ? y / panel.itemSize.y : -1; }
    PopupPanel& panel;
};

PopupPanel::PopupPanel (const Fonts& f, juce::StringArray i, int sel, int cols, juce::Point<int> size, int visibleRows)
    : fonts (f), items (std::move (i)), selected (sel), columns (juce::jmax (1, cols)), itemSize (size)
{
    const int rows = (items.size() + columns - 1) / columns;
    const int inset = border + padding;
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
    if (columns == 1 && visibleRows > 0 && rows > visibleRows)
    {
        // A scrolling list: visibleRows rows in view, the scroll bar in the right padding (the items keep their width),
        // a row per wheel step; the chosen item the last row in view where it is below the first rows.
        setSize (itemSize.x + 2 * inset, visibleRows * itemSize.y + 2 * inset);
        scroller = std::make_unique<Scroller> (*this);
        viewport.setScrollBarsShown (true, false);
        viewport.setScrollBarThickness (scrollBarThickness);
        viewport.setSingleStepSizes (itemSize.y, itemSize.y);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, palette::bronze);
        viewport.getVerticalScrollBar().setColour (juce::ScrollBar::trackColourId, palette::popup);
        viewport.setViewedComponent (scroller.get(), false);
        viewport.setBounds (inset, inset, itemSize.x + scrollBarThickness, visibleRows * itemSize.y);
        scroller->setSize (viewport.getMaximumVisibleWidth(), rows * itemSize.y);
        addAndMakeVisible (viewport);
        viewport.setViewPosition (0, juce::jlimit (0, rows - visibleRows, selected - visibleRows + 1) * itemSize.y);
        return;
    }
    setSize (columns * itemSize.x + 2 * inset, rows * itemSize.y + 2 * inset);
}

PopupPanel::~PopupPanel() = default;

juce::Rectangle<int> PopupPanel::itemBounds (int index) const
{
    const int inset = border + padding;
    return { inset + (index % columns) * itemSize.x, inset + (index / columns) * itemSize.y, itemSize.x, itemSize.y };
}

int PopupPanel::itemAt (juce::Point<int> p) const
{
    if (scroller != nullptr) // the list's own clicks are the scroller's
        return -1;
    for (int i = 0; i < items.size(); ++i)
        if (itemBounds (i).contains (p))
            return i;
    return -1;
}

void PopupPanel::paintItem (juce::Graphics& g, int i, juce::Rectangle<int> r) const
{
    const auto f = fonts.font (textSize > 0.0f ? textSize : kRowSize, kPopupSpacing);
    if (i == hover)
    {
        g.setColour (palette::bronze);
        g.drawRect (r.reduced (2), 1);
    }
    const bool bright = selected < 0 || i == selected || i == hover;
    drawValue (g, f, items[i], r.toFloat(), bright ? palette::label : palette::secondary);
}

void PopupPanel::paint (juce::Graphics& g)
{
    g.fillAll (palette::popup);
    drawBoxOutline (g, getLocalBounds(), palette::boxOutline);
    if (scroller != nullptr)
        return;
    for (int i = 0; i < items.size(); ++i)
        paintItem (g, i, itemBounds (i));
}

void PopupPanel::setHover (int h)
{
    if (h == hover)
        return;
    hover = h;
    repaint();
    if (scroller != nullptr)
        scroller->repaint();
}

void PopupPanel::mouseMove (const juce::MouseEvent& e)
{
    setHover (itemAt (e.getPosition()));
}

void PopupPanel::mouseExit (const juce::MouseEvent&)
{
    setHover (-1);
}

void PopupPanel::mouseUp (const juce::MouseEvent& e)
{
    const int i = itemAt (e.getPosition());
    if (i >= 0 && onChoose)
        onChoose (i);
}


// =====================================================================================
PageGroup::PageGroup (juce::Point<int> frameOrigin) : frame (frameOrigin)
{
    setInterceptsMouseClicks (false, true); // a click between its children is the owner's page's
}

void PageGroup::drawInPageUnits (juce::Graphics& g) const
{
    g.addTransform (juce::AffineTransform::translation ((float) -frame.x, (float) -frame.y));
}

// =====================================================================================
KnobGroup::KnobGroup (CymbalPageModel& m, const Fonts& f, juce::Point<int> frameOrigin, std::vector<Spec> s)
    : PageGroup (frameOrigin), model (m), fonts (f), specs (std::move (s))
{
    for (auto& spec : specs)
    {
        // A centred header: its ink centred on the knob.
        if (spec.centred)
            spec.labelInk.x = spec.centre.x - inkBounds (fonts.font (kHeaderSize, spec.spacing), spec.label).getWidth() * 0.5f;

        auto knob = std::make_unique<Knob> (spec.bipolar);
        // The knob's 128 x 128 square at its centre, and the arc's margin around it.
        const int size = Knob::size;
        knob->setBounds (fromPage ({ juce::roundToInt (spec.centre.x) - size / 2, juce::roundToInt (spec.centre.y) - size / 2, size, size }));
        auto& param = model.knobParameter (spec.id);
        attachments.push_back (std::make_unique<juce::SliderParameterAttachment> (param, *knob, nullptr));
        knob->setDoubleClickReturnValue (true, param.convertFrom0to1 (param.getDefaultValue()));
        knob->addListener (this);
        // PAN carries the cymbal's WIDTH where the owner has it (CymbalPageModel::hasPanWidth); its header reads
        // WIDTH n% while it is dragged, as a dragged knob's reads its value.
        if (spec.id == CymbalPageModel::KnobId::pan && model.hasPanWidth())
        {
            const auto index = (int) knobs.size();
            knob->setWidth ([this] { return model.panWidth(); },
                            [this, index] (float w)
                            {
                                model.setPanWidth (w);
                                if (draggingKnob == index)
                                    repaint (labelArea ((size_t) index));
                            },
                            [this, index] (bool on)
                            {
                                draggingKnob = on ? index : -1;
                                draggingWidth = on;
                                repaint (labelArea ((size_t) index));
                            });
        }
        addAndMakeVisible (*knob);
        knobs.push_back (std::move (knob));
    }
}

void KnobGroup::refreshWidth()
{
    for (auto& k : knobs)
        if (k->hasWidth() && k->isVisible() && ! juce::exactlyEqual (k->shownWidth(), juce::jlimit (0.0f, Knob::kWidthMax, model.panWidth())))
            k->repaint();
}

KnobGroup::~KnobGroup()
{
    for (auto& k : knobs)
        k->removeListener (this);
}

// While a knob is dragged its readout replaces its header; a hidden knob has neither.
void KnobGroup::paintKnobHeaders (juce::Graphics& g) const
{
    for (size_t i = 0; i < specs.size(); ++i)
    {
        if (! knobs[i]->isVisible())
            continue;
        const auto& s = specs[i];
        const auto f = fonts.font (kHeaderSize, s.spacing);
        if ((int) i == draggingKnob)
        {
            const auto lb = inkBounds (f, s.label);
            const auto readout = draggingWidth ? "WIDTH " + juce::String (juce::roundToInt (model.panWidth() * 100.0f)) + "%"
                                               : model.knobParameter (s.id).getCurrentValueAsText();
            drawInkTextCentred (g, f, readout, { s.labelInk.x + lb.getWidth() * 0.5f, s.labelInk.y + lb.getHeight() * 0.5f }, s.colour);
        }
        else
            drawInkText (g, f, s.label, s.labelInk, s.colour);
    }
}

// - a bar 11 x 1 under the knob's left, + centred under its right; or the two words, each ink centred
// on its x.
void KnobGroup::paintKnobEnds (juce::Graphics& g, size_t i, const char* left, const char* right) const
{
    if (! knobs[i]->isVisible())
        return;
    const auto c = specs[i].centre;
    if (left == nullptr || right == nullptr)
    {
        g.setColour (palette::secondary);
        g.fillRect (juce::Rectangle<float> (c.x - 81.0f, c.y + 81.0f, 11.0f, 1.0f));
        const float px = c.x + 73.0f, py = c.y + 82.0f;
        g.fillRect (juce::Rectangle<float> (px - 5.0f, py - 0.5f, 10.0f, 1.0f));
        g.fillRect (juce::Rectangle<float> (px - 0.5f, py - 4.5f, 1.0f, 9.0f));
        return;
    }
    const auto f = fonts.font (kRowSize);
    for (auto [text, x] : { std::pair<const char*, float> { left, c.x - 73.0f }, { right, c.x + 73.0f } })
        drawInkText (g, f, text, { x - inkBounds (f, text).getWidth() * 0.5f, c.y + 77.0f }, palette::secondary);
}

// The area of a knob's header, wide enough for its readout.
juce::Rectangle<int> KnobGroup::labelArea (size_t i) const
{
    const auto& s = specs[i];
    const auto b = inkBounds (fonts.font (kHeaderSize, s.spacing), s.label);
    return fromPage (juce::Rectangle<float> (s.labelInk.x, s.labelInk.y, b.getWidth(), b.getHeight())
                         .expanded (140.0f, 12.0f)
                         .toNearestInt());
}

void KnobGroup::sliderValueChanged (juce::Slider* s)
{
    if (draggingKnob >= 0 && knobs[(size_t) draggingKnob].get() == s)
        repaint (labelArea ((size_t) draggingKnob));
}

void KnobGroup::sliderDragStarted (juce::Slider* s)
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (knobs[i].get() == s)
            draggingKnob = (int) i;
    if (draggingKnob >= 0)
        repaint (labelArea ((size_t) draggingKnob));
}

void KnobGroup::sliderDragEnded (juce::Slider*)
{
    if (draggingKnob >= 0)
        repaint (labelArea ((size_t) draggingKnob));
    draggingKnob = -1;
}

// ---- SlideSwitch ----

SlideSwitch::SlideSwitch (const Fonts& f) : fonts (f) { setMouseCursor (juce::MouseCursor::PointingHandCursor); }

void SlideSwitch::setOn (bool o)
{
    if (o != on)
    {
        on = o;
        repaint();
    }
}

void SlideSwitch::paint (juce::Graphics& g)
{
    const float x0 = kThumb, x1 = kThumb + kTrack, cy = kThumb + 1.0f;
    g.setColour (palette::rowOutline);
    g.fillRoundedRectangle (juce::Rectangle<float> (x0, cy - 2.0f, kTrack, 4.0f), 2.0f);
    const float pos = on ? x1 : x0;
    g.setColour (palette::bronze);
    g.fillRoundedRectangle (juce::Rectangle<float>::leftTopRightBottom (x0, cy - 2.0f, pos, cy + 2.0f), 2.0f);
    g.setColour (isMouseButtonDown() || isMouseOver() ? palette::label : palette::openOutline);
    g.fillEllipse (pos - kThumb, cy - kThumb, 2.0f * kThumb, 2.0f * kThumb);
    const auto ef = fonts.font (12.5f, 1.6f);
    drawInkText (g, ef, "OFF", { x0, cy + 10.0f }, on ? palette::secondary : palette::label);
    drawInkText (g, ef, "ON", { x1 - inkBounds (ef, "ON").getWidth(), cy + 10.0f }, on ? palette::label : palette::secondary);
}

void SlideSwitch::mouseUp (const juce::MouseEvent& e)
{
    const bool to = e.mouseWasDraggedSinceMouseDown() ? e.position.x > kThumb + 0.5f * kTrack : ! on;
    repaint();
    if (to != on && onChange)
        onChange (to);
}

} // namespace cymbalis::ui
