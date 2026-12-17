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

// The knob (UI_SPEC section 6, "The knob"), in design units around the component's centre c,
// lit from the top left. The light stays put as the knob turns: the body, the rim and the
// pointer's shadow offset do not rotate; only the pointer does. Drawn at the screen's
// resolution under the editor's transform, so it is sharp at every size; nothing is cached.
constexpr float kKnobRadius = 50.0f;
constexpr float kKnobRimRadius = 49.9f;
constexpr float kKnobRimWidth = 1.8f;
constexpr float kKnobLight = 35.36f; // the gradients run from c + (-35.36, -35.36) to c + (35.36, 35.36)
constexpr float kKnobRimStops[] = { 0.0f, 0.06f, 0.14f, 0.5f, 0.8f, 1.0f }; // palette::knobRim
constexpr float kPointerFrom = 28.0f; // the pointer runs from c + 28 u to c + 45 u
constexpr float kPointerTo = 45.0f;
constexpr float kPointerWidth = 2.0f;
constexpr float kPointerShadowOffset = 1.3f; // right and down, in screen directions
constexpr float kPointerShadowWidth = 1.6f;
static_assert (std::size (kKnobRimStops) == std::size (palette::knobRim));

void strokeSegment (juce::Graphics& g, juce::Point<float> from, juce::Point<float> to, float width, juce::Colour colour)
{
    juce::Path segment;
    segment.startNewSubPath (from);
    segment.lineTo (to);
    g.setColour (colour);
    g.strokePath (segment, juce::PathStrokeType (width, juce::PathStrokeType::mitered, juce::PathStrokeType::butt));
}

// The body, the rim, the pointer's shadow and the pointer, at position p (0-1): the pointer at
// a = -150 + 300 p degrees clockwise from 12 o'clock.
void paintKnob (juce::Graphics& g, juce::Point<float> c, float p)
{
    const juce::Point<float> light (c.x - kKnobLight, c.y - kKnobLight), dark (c.x + kKnobLight, c.y + kKnobLight);
    g.setGradientFill (juce::ColourGradient (palette::knobBodyLight, light, palette::knobBodyDark, dark, false));
    g.fillEllipse (c.x - kKnobRadius, c.y - kKnobRadius, 2.0f * kKnobRadius, 2.0f * kKnobRadius);

    constexpr size_t last = std::size (kKnobRimStops) - 1;
    juce::ColourGradient rim (palette::knobRim[0], light, palette::knobRim[last], dark, false);
    for (size_t i = 1; i < last; ++i)
        rim.addColour (kKnobRimStops[i], palette::knobRim[i]);
    g.setGradientFill (rim);
    g.drawEllipse (c.x - kKnobRimRadius, c.y - kKnobRimRadius, 2.0f * kKnobRimRadius, 2.0f * kKnobRimRadius, kKnobRimWidth);

    const float a = -kArcSweep + 2.0f * kArcSweep * p;
    const auto from = onCircle (c, kPointerFrom, a), to = onCircle (c, kPointerTo, a);
    const juce::Point<float> shadow (kPointerShadowOffset, kPointerShadowOffset);
    strokeSegment (g, from + shadow, to + shadow, kPointerShadowWidth, palette::knobPointerShadow);
    strokeSegment (g, from, to, kPointerWidth, palette::knobPointer);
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
    paintKnob (g, c, p);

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
PopupPanel::PopupPanel (const Fonts& f, juce::StringArray i, int sel, int cols, juce::Point<int> size)
    : fonts (f), items (std::move (i)), selected (sel), columns (juce::jmax (1, cols)), itemSize (size)
{
    const int rows = (items.size() + columns - 1) / columns;
    setSize (columns * itemSize.x + 2 * (border + padding), rows * itemSize.y + 2 * (border + padding));
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

juce::Rectangle<int> PopupPanel::itemBounds (int index) const
{
    const int inset = border + padding;
    return { inset + (index % columns) * itemSize.x, inset + (index / columns) * itemSize.y, itemSize.x, itemSize.y };
}

int PopupPanel::itemAt (juce::Point<int> p) const
{
    for (int i = 0; i < items.size(); ++i)
        if (itemBounds (i).contains (p))
            return i;
    return -1;
}

void PopupPanel::paint (juce::Graphics& g)
{
    g.fillAll (palette::popup);
    drawBoxOutline (g, getLocalBounds(), palette::boxOutline);
    const auto f = fonts.font (textSize > 0.0f ? textSize : kRowSize, kPopupSpacing);
    for (int i = 0; i < items.size(); ++i)
    {
        const auto r = itemBounds (i);
        if (i == hover)
        {
            g.setColour (palette::bronze);
            g.drawRect (r.reduced (2), 1);
        }
        const bool bright = selected < 0 || i == selected || i == hover;
        drawValue (g, f, items[i], r.toFloat(), bright ? palette::label : palette::secondary);
    }
}

void PopupPanel::mouseMove (const juce::MouseEvent& e)
{
    const int h = itemAt (e.getPosition());
    if (h != hover)
    {
        hover = h;
        repaint();
    }
}

void PopupPanel::mouseExit (const juce::MouseEvent&)
{
    hover = -1;
    repaint();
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
        addAndMakeVisible (*knob);
        knobs.push_back (std::move (knob));
    }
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
            const auto readout = model.knobParameter (s.id).getCurrentValueAsText();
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

} // namespace cymbalis::ui
