#include "PluginEditor.h"
#include "ui/EditorSize.h"

#if CYMBALIS_TUNING
#include "tuning/TuningWindow.h"
#endif

#include <cmath>
#include <iterator>

namespace cymbalis::ui
{

namespace
{
// The preset names, one size smaller than the other values (2026-12-05), the same for every preset:
// the largest sizes at which the longest, 22" RAVEN MEDIUM-THIN RIDE, fits in the CYMBAL box (at
// its tightest letter spacing) and in its open list, margins as they are (docs/UI_SPEC.md section 4).
constexpr float kPresetNameSize = 16.1f; // the CYMBAL box (kHeaderSize elsewhere)
constexpr float kPresetRowSize = 14.7f;  // its list (kRowSize elsewhere)

// Row box tops (BELL, BOW, EDGE, BELL2, BOW2; the sixth, RIM, not on a five-row preset), UI_SPEC
// section 3.
constexpr std::array<int, kNumSlots> kRowTop { 140, 220, 300, 380, 460, 0 };
// A preset with the sixth row (20" THIN FLAT RIDE, since 2026-12-05): its six rows 64 apart in the
// five's space, RIM fourth: CENTER 140, BOW 204, EDGE 268, RIM 332, CENTER2 396, BOW2 460.
constexpr std::array<int, kNumSlots> kSixRowTop { 140, 204, 268, 396, 460, 332 };
// A row label's ink top below its box top (BELL's label at 148 for its box at 140); RIM's as BELL's.
constexpr std::array<float, kNumSlots> kRowLabelBelowTop { 8.0f, 8.0f, 7.0f, 7.0f, 8.0f, 8.0f };
constexpr std::array<float, kNumSlots> kRowLabelSpacing { 3.33f, 2.88f, 2.83f, 3.50f, 3.25f, 3.0f };
const juce::Rectangle<int> kStickBox (1265, 0, 99, 25);
const juce::Rectangle<int> kNoteBox (1424, 0, 66, 25);
// A row's box top in a preset: six rows where it has the sixth (rowPlays), else five.
int rowTop (int preset, int slot) noexcept
{
    return (rowPlays (preset, kRimSlot) ? kSixRowTop : kRowTop)[(size_t) slot];
}
// The hi-hat's PEDAL row (UI_SPEC section 3), below its five rows (BOW2 at y 460, since 2026-11-29):
// its label and its box, drawn like a row's label and stick box.
const juce::Rectangle<int> kPedalBox (1265, 540, 99, 25);
constexpr float kPedalLabelY = 547.0f;
constexpr float kPedalLabelSpacing = 3.0f;
constexpr int kPedalMenuLeft = 1196; // its grid's left: the right column's, clear of the cymbal area
const juce::Rectangle<int> kPresetBox (61, 371, 277, 62);
const juce::Rectangle<int> kChannelBox (1404, 30, 110, 36); // top right, above the column headers (y 98)
constexpr float kChannelLabelRight = 1384.0f; // MIDI CHANNEL ends here, on the box's line, to its left
constexpr float kKnobLabelTop = 784.0f;       // Velocity Sensitivity, Volume and Pan, centred on their knobs
// Where the cymbal page's groups sit (UI_SPEC section 3; docs/CYMBAL_PAGE.md): the cymbal area,
// inside the right column's divider (x 1188) and above the bottom row's (y 757), and the hi-hat's
// pedal in the left column.
const juce::Rectangle<int> kCymbalArea (400, 40, CymbalView::designWidth, CymbalView::designHeight);
const juce::Rectangle<int> kPedalArea (48, 594, HiHatPedal::designWidth, HiHatPedal::designHeight);
// The DHammers logo (UI_SPEC section 4): Pinyon Script at em size 48, its ink centred under
// the CYMBAL box, level with the bottom row's -/+ and L/R marks.
constexpr float kLogoSize = 48.0f;
const juce::Point<float> kLogoCentre (199.5f, 950.0f);
#if CYMBALIS_TUNING
// The tabs (UI_SPEC sections 3 and 6), as Tympanis's: the ink's top at y 258, from x 66, 42
// units apart, in the header font with 3.3 letter spacing; in the left column between the
// subtitle (ink to about y 205) and the CYMBAL label (y 348).
constexpr float kTabTop = 258.0f, kTabLeft = 66.0f, kTabGap = 42.0f, kTabSpacing = 3.3f;
// The TUNING page's area, clear of the subtitle (to about x 450): the panel is drawn in its
// rectangle on screen.
const juce::Rectangle<int> kTuningPageArea (460, 100, 1040, 900);
#endif

} // namespace

#if CYMBALIS_TUNING
// =====================================================================================
// Tuning code (CYMBALIS_WITH_TUNING): a page tab, CYMBAL or TUNING, as Tympanis's TabButton:
// the active one in the label colour with a bronze line under it, the other in the row-label
// colour (brighter under the pointer, a pointing hand). A click shows its page.
class Content::TabButton final : public juce::Component
{
public:
    TabButton (const Assets& a, const char* t) : assets (a), text (t)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setTitle (t);
    }
    std::function<void()> onClick;
    void setActive (bool a)
    {
        if (a == active)
            return;
        active = a;
        repaint();
    }
    // the ink's width
    float inkWidth() const { return inkBounds (assets.font (kHeaderSize, kTabSpacing), text).getWidth(); }

    void paint (juce::Graphics& g) override
    {
        const auto f = assets.font (kHeaderSize, kTabSpacing);
        const auto c = active ? palette::label : (isMouseOver() ? palette::openOutline.withMultipliedBrightness (0.8f) : palette::secondary);
        drawInkText (g, f, text, { 0.0f, 6.0f }, c);
        if (active)
        {
            g.setColour (palette::bronze);
            g.fillRect (juce::Rectangle<float> (0.0f, 6.0f + 25.0f, inkWidth(), 2.0f));
        }
    }
    void mouseEnter (const juce::MouseEvent&) override { repaint(); }
    void mouseExit (const juce::MouseEvent&) override { repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mouseWasClicked() && onClick)
            onClick();
    }

private:
    const Assets& assets;
    juce::String text;
    bool active = false;
};
#endif

// =====================================================================================
DropdownBox::DropdownBox (const Assets& a, juce::Point<float> arrowTopLeft, Align valueAlign)
    : assets (a), arrow (arrowTopLeft), align (valueAlign)
{
    setMouseCursor (juce::MouseCursor::PointingHandCursor);
}

void DropdownBox::setText (const juce::String& t)
{
    text = t;
    repaint();
}

void DropdownBox::setOpen (bool shouldBeOpen)
{
    open = shouldBeOpen;
    repaint();
}

void DropdownBox::paint (juce::Graphics& g)
{
    const auto outline = open ? palette::openOutline : (isMouseOver() ? palette::bronze : palette::boxOutline);
    drawBoxOutline (g, getLocalBounds(), outline);
    drawTriangle (g, arrow);
    auto area = getLocalBounds().toFloat();
    const float size = textSize > 0.0f ? textSize : kHeaderSize;
    auto font = assets.font (size, kBoxValueSpacing);
    if (align == Align::left)
    {
        drawValueLeft (g, font, text, area.withTrimmedLeft (kBoxValueLeft), palette::label);
        return;
    }
    // Centred in the box. A name too long for that is centred between the left edge and
    // the arrow instead, with tighter letter spacing until it fits.
    const float right = arrow.x - 10.0f;
    if (area.getCentreX() + inkBounds (font, text).getWidth() * 0.5f > right)
    {
        area = area.withLeft (kBoxValueLeft).withRight (right);
        for (float spacing = kBoxValueSpacing - 0.25f; spacing >= 0.5f && inkBounds (font, text).getWidth() > area.getWidth();
             spacing -= 0.25f)
            font = assets.font (size, spacing);
    }
    drawValue (g, font, text, area, palette::label);
}

void DropdownBox::mouseDown (const juce::MouseEvent&)
{
    if (onClick)
        onClick();
}

// =====================================================================================
namespace
{
// Catches clicks outside the popup and closes it.
class PopupLayer final : public juce::Component
{
public:
    explicit PopupLayer (std::function<void()> close) : onClose (std::move (close)) { setInterceptsMouseClicks (true, true); }
    void mouseDown (const juce::MouseEvent&) override
    {
        if (onClose)
            onClose();
    }

private:
    std::function<void()> onClose;
};
} // namespace

Content::Content (CymbalisProcessor& p)
    : processor (p),
      pageModel (
          p, *this,
          [this] (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose) {
              showPopup (std::move (panel), bounds, std::move (onClose));
          },
          [this] { closePopup(); }),
      knobSpecs { {
          // The bottom row: Velocity Sensitivity, Volume and Pan, 300 apart under the cymbal,
          // Volume under its centre (x 787). Their labels are centred in the constructor.
          { CymbalisProcessor::paramVelocitySensitivity, { 487.0f, 881.0f }, "VELOCITY SENSITIVITY", { 0.0f, kKnobLabelTop }, 3.09f, palette::knobLabel },
          { CymbalisProcessor::paramVolumeDb, { 787.0f, 881.0f }, "VOLUME", { 0.0f, kKnobLabelTop }, 3.40f, palette::knobLabel },
          { CymbalisProcessor::paramBlend1, { 1349.0f, 642.0f }, "BLEND POSITION 1", { 1269.0f, 545.0f }, 3.18f, palette::label },
          { CymbalisProcessor::paramBlend2, { 1350.0f, 881.0f }, "BLEND POSITION 2", { 1270.0f, 783.0f }, 2.98f, palette::label },
          { CymbalisProcessor::paramPan, { 1087.0f, 881.0f }, "PAN", { 0.0f, kKnobLabelTop }, 3.40f, palette::knobLabel },
      } },
      presetBox (assets, { 306.0f - (float) kPresetBox.getX(), 398.0f - (float) kPresetBox.getY() }),
      channelBox (assets, { 1484.0f - (float) kChannelBox.getX(), 44.0f - (float) kChannelBox.getY() }, DropdownBox::Align::left),
      pedalBox (assets)
{
    setSize (kDesignWidth, kDesignHeight);
    setOpaque (true);

    // The wireframe cymbal, behind every control, and the hits it moves with. Hits from before
    // the editor opened are not shown.
    processor.clearHits();
    cymbalView = std::make_unique<CymbalView> (assets, assets.background.isValid() ? assets.background.getClippedImage (kCymbalArea) : juce::Image());
    cymbalView->setBounds (kCymbalArea);
    addAndMakeVisible (*cymbalView);
    hitTracker = std::make_unique<HitTracker> (pageModel, *cymbalView);
    hitTracker->onRowLitChanged = [this] (int s) {
        const bool on = hitTracker->rowLit (s);
        noteBoxes[(size_t) s]->setLit (on);
        stickBoxes[(size_t) s]->setLit (on);
        repaint (rowLabelArea (s));
    };

    // The DHammers logo's outline, its ink centred on kLogoCentre.
    if (assets.logoTypeface != nullptr)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (assets.logoFont (kLogoSize), "DHammers", 0.0f, 0.0f);
        ga.createPath (logoPath);
        const auto ink = logoPath.getBounds();
        logoPath.applyTransform (juce::AffineTransform::translation (kLogoCentre.x - ink.getCentreX(), kLogoCentre.y - ink.getCentreY()));
    }

    // Velocity Sensitivity, Volume and Pan: each label centred on its knob.
    for (size_t i : { size_t (0), size_t (1), size_t (4) })
    {
        auto& spec = knobSpecs[i];
        spec.labelInk.x = spec.centre.x - inkBounds (assets.font (kHeaderSize, spec.spacing), spec.label).getWidth() * 0.5f;
    }

    for (size_t i = 0; i < knobs.size(); ++i)
    {
        auto& spec = knobSpecs[i];
        knobs[i] = std::make_unique<Knob> (juce::String (spec.paramId) == CymbalisProcessor::paramPan);
        // The knob's 128 x 128 square at its centre, and the arc's margin around it.
        const int s = Knob::size;
        knobs[i]->setBounds (juce::roundToInt (spec.centre.x) - s / 2, juce::roundToInt (spec.centre.y) - s / 2, s, s);
        attachments[i] = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (
            processor.parameters(), spec.paramId, *knobs[i]);
        if (auto* param = processor.parameters().getParameter (spec.paramId))
            knobs[i]->setDoubleClickReturnValue (true, param->convertFrom0to1 (param->getDefaultValue()));
        knobs[i]->addListener (this);
        addAndMakeVisible (*knobs[i]);
    }

    presetBox.setBounds (kPresetBox);
    presetBox.setTextSize (kPresetNameSize);
    presetBox.setText (processor.presetName());
    presetBox.onClick = [this] { openPresetMenu(); };
    addAndMakeVisible (presetBox);

    channelBox.setBounds (kChannelBox);
    channelBox.onClick = [this] { openChannelMenu(); };
    addAndMakeVisible (channelBox);

#if CYMBALIS_TUNING
    // The tabs, 42 units apart; the open page is the processor's (CYMBAL in a new instance).
    const char* tabNames[] = { "CYMBAL", "TUNING" };
    float tabX = kTabLeft;
    for (size_t i = 0; i < tabs.size(); ++i)
    {
        tabs[i] = std::make_unique<TabButton> (assets, tabNames[i]);
        const float w = tabs[i]->inkWidth();
        tabs[i]->setBounds (juce::roundToInt (tabX), juce::roundToInt (kTabTop) - 6, juce::roundToInt (w) + 2, 36);
        tabs[i]->onClick = [this, i] { showPage ((int) i); };
        addAndMakeVisible (*tabs[i]);
        tabX += w + kTabGap;
    }
#endif

    // The hi-hat's pedal and PEDAL row: shown on a preset with a pedal (refresh).
    pedal.setBounds (kPedalArea);
    addChildComponent (pedal);
    pedalBox.setBounds (kPedalBox);
    pedalBox.onClick = [this] { openPedalMenu(); };
    addChildComponent (pedalBox);

    for (int s = 0; s < kNumSlots; ++s)
    {
        auto box = std::make_unique<NoteBox> (assets);
        box->setBounds (kNoteBox.withY (rowTop (processor.presetIndex(), s))); // applyPage places it per preset
        box->onNoteDragged = [this, s] (int n) {
            processor.setSlotNote (s, n);
            refresh();
        };
        box->onClick = [this, s] { openNoteMenu (s); };
        addAndMakeVisible (*box);
        noteBoxes[(size_t) s] = std::move (box);
    }
    shownNotes.fill (-2);

    for (int s = 0; s < kNumSlots; ++s)
    {
        auto box = std::make_unique<StickBox> (assets);
        box->setBounds (kStickBox.withY (rowTop (processor.presetIndex(), s)));
        box->onClick = [this, s] { openStickMenu (s); };
        addAndMakeVisible (*box);
        stickBoxes[(size_t) s] = std::move (box);
    }
    shownSticks.fill (-2);

    addMouseListener (this, true); // a click anywhere cancels MIDI learn
    refresh();
#if CYMBALIS_TUNING
    showPage (processor.editorPage());
#endif
}

Content::~Content()
{
    hitTracker.reset(); // before the cymbal it feeds
#if CYMBALIS_TUNING
    tuningPanel.reset(); // the TUNING page's panel goes with the editor
#endif
    removeMouseListener (this);
    for (auto& k : knobs)
        k->removeListener (this);
}

void Content::refresh()
{
    // Both pages: the preset (the CYMBAL box; on the TUNING page the panel follows it by itself),
    // the hits (taken from the queue on both pages, so that it never fills; dropped while the
    // TUNING page shows) and the MIDI channel.
    const int preset = processor.presetIndex();
    if (preset != shownPreset || processor.presetError() != shownError)
    {
        shownPreset = preset;
        shownError = processor.presetError();
        presetBox.setText (processor.presetName());
        cymbalView->setPreset (preset, shownError);
        hitTracker->setGeometry (cymbalView->geometry());
        applyPage(); // the preset's rows, knobs and pedal
        shownOpening = -1.0f;
        repaint();
    }
    hitTracker->poll();
    const int ch = processor.midiChannel();
    if (ch != shownChannel)
    {
        shownChannel = ch;
        channelBox.setText (juce::String (ch));
    }
    // The rest is the CYMBAL page's: its notes, the hi-hat's opening and pedal CC, the sticks and
    // the MIDI learn pulse. While the TUNING page shows none of them is read or drawn; showPage
    // refreshes them when the CYMBAL page shows again.
    if (! cymbalPage())
        return;
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int n = processor.slotNote (s);
        if (n != shownNotes[(size_t) s])
        {
            shownNotes[(size_t) s] = n;
            noteBoxes[(size_t) s]->setNote (n);
        }
    }
    // The hi-hat's hats and pedal follow the pedal's smoothed opening, redrawn when it has moved
    // by 0.002 or more.
    if (kPresets[(size_t) preset].pedal)
    {
        const float o = juce::jlimit (0.0f, 1.0f, processor.pedalOpenness());
        if (shownOpening < 0.0f || std::abs (o - shownOpening) >= 0.002f)
        {
            shownOpening = o;
            cymbalView->setOpening (o);
            pedal.setOpening (o);
        }
    }
    // The sizzle chain (its presets, while it is on; UI_SPEC section 11): drawn on the cymbal, its
    // beads lifted with the sound's chain envelope, smoothed here: a rise at once, a fall with a
    // 60 ms release, at most 1.5.
    {
        const bool chainOn = processor.presetHasChain (preset) && processor.chainOn (preset);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float target = chainOn ? juce::jlimit (0.0f, 1.5f, processor.chainEnvelope()) : 0.0f;
        const float fall = chainEnvelope * (float) std::exp (-(now - chainReadMs) / 60.0);
        chainEnvelope = std::max (target, fall < 1.0e-3f ? 0.0f : fall);
        chainReadMs = now;
        cymbalView->setChain (chainOn, chainEnvelope);
    }
    const int cc = processor.pedalCc();
    if (cc != shownPedalCc)
    {
        shownPedalCc = cc;
        pedalBox.setCc (cc);
    }
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto stick = processor.shownStick (s);
        const bool selectable = processor.stickSelectable (s);
        const int key = (int) stick + 4 * (selectable ? 1 : 0);
        if (key != shownSticks[(size_t) s])
        {
            shownSticks[(size_t) s] = key;
            stickBoxes[(size_t) s]->setStick (stick, selectable);
        }
    }
    const int learn = processor.midiLearnSlot();
    if (learn != shownLearn)
    {
        shownLearn = learn;
        learnStartMs = juce::Time::getMillisecondCounterHiRes();
    }
    const double t = (juce::Time::getMillisecondCounterHiRes() - learnStartMs) * 0.001;
    const float pulse = 0.6f + 0.4f * (float) std::cos (juce::MathConstants<double>::twoPi * 1.25 * t);
    for (int s = 0; s < kNumSlots; ++s)
        noteBoxes[(size_t) s]->setLearning (s == learn, pulse);
}

// The open page's components, and the preset's: the CYMBAL page shows the cymbal, the rows the
// preset has (the hi-hat has two, 20" THIN FLAT RIDE six, placed by rowTop; the others' boxes are
// hidden), the knobs (the Blend Position
// knobs only where they move the rows: not on the hi-hat, where they are hidden and their
// parameters keep their values) and the pedal and its row where the preset has one. The
// TUNING page hides them all and shows the panel.
void Content::applyPage()
{
    const int preset = processor.presetIndex();
    const auto& info = kPresets[(size_t) preset];
    const bool cymbal = cymbalPage();
    cymbalView->setVisible (cymbal);
    for (int s = 0; s < kNumSlots; ++s)
    {
        noteBoxes[(size_t) s]->setBounds (kNoteBox.withY (rowTop (preset, s)));
        stickBoxes[(size_t) s]->setBounds (kStickBox.withY (rowTop (preset, s)));
        noteBoxes[(size_t) s]->setVisible (cymbal && rowPlays (preset, s));
        stickBoxes[(size_t) s]->setVisible (cymbal && rowPlays (preset, s));
    }
    for (size_t k = 0; k < knobs.size(); ++k)
        knobs[k]->setVisible (cymbal && ((k != 2 && k != 3) || info.blendKnobs));
    pedal.setVisible (cymbal && info.pedal);
    pedalBox.setVisible (cymbal && info.pedal);
#if CYMBALIS_TUNING
    if (tuningPanel != nullptr)
        tuningPanel->setVisible (! cymbal);
    for (size_t i = 0; i < tabs.size(); ++i)
        tabs[i]->setActive ((int) i == page);
#endif
}

void Content::editorResized()
{
#if CYMBALIS_TUNING
    layoutTuningPanel();
#endif
}

#if CYMBALIS_TUNING
// The TUNING or the CYMBAL page (UI_SPEC section 6). While the TUNING page shows, the cymbal
// and its OpenGL drawing stop, and the hits are taken from the processor and dropped; back on
// the CYMBAL page, the cymbal shows its state now (no hit replayed). While the CYMBAL page
// shows, the panel's timer stops (TuningPanel::visibilityChanged).
void Content::showPage (int pg)
{
    closePopup();
    page = juce::jlimit (0, 1, pg);
    processor.setEditorPage (page);
    if (! cymbalPage() && tuningPanel == nullptr)
    {
        tuningPanel = std::make_unique<tuning::TuningPanel> (processor, assets);
        addChildComponent (*tuningPanel);
        layoutTuningPanel();
    }
    hitTracker->setPaused (! cymbalPage()); // before the cymbal shows again: at rest
    if (cymbalPage())
        shownOpening = -1.0f; // the hats and the pedal at the pedal's opening now
    applyPage();
    if (cymbalPage())
        refresh(); // its notes, sticks, pedal and learn pulse as they are now (refresh skips them on TUNING)
    repaint();
}

// The panel keeps the size it had in the window: it is laid out and drawn at one pixel per
// pixel, in the page area's rectangle on screen (whole pixels), not scaled with the editor.
// Its transform takes it from there back into design units, so that this component's transform
// leaves it unscaled; its layout follows the rectangle's width.
//
// JUCE combines the two transforms in float. With the inverse of the design's scale alone the
// combination was not exactly a translation at 21 of 97 editor sizes from 960 to 1536 (a scale
// one float step from 1, and fractional offsets), which JUCE's software renderer draws on its
// transformed path. So the panel's scale is the float next to 1 / s whose product with s is
// exactly 1, and its offsets the floats that land exactly on the whole pixels: the combination
// is then exactly a translation by whole pixels. (On macOS, CoreGraphics combines them again
// in double precision; JUCE's text there depends only on each glyph's own transform.)
void Content::layoutTuningPanel()
{
    if (tuningPanel == nullptr)
        return;
    const auto t = getTransform(); // design units -> the editor's pixels
    const auto area = kTuningPageArea.toFloat();
    const auto tl = area.getTopLeft().transformedBy (t), br = area.getBottomRight().transformedBy (t);
    const int x = juce::roundToInt (tl.x), y = juce::roundToInt (tl.y);
    const int w = juce::roundToInt (br.x) - x, h = juce::roundToInt (br.y) - y;
    const float s = t.mat00;
    float p = 1.0f / s;
    for (const float c : { p, std::nextafter (p, 0.0f), std::nextafter (p, 2.0f * p) })
        if (juce::exactlyEqual (c * s, 1.0f))
        {
            p = c;
            break;
        }
    juce::AffineTransform panelTransform (p, 0.0f, ((float) x - t.mat02) / s, 0.0f, p, ((float) y - t.mat12) / s);
    for (int i = 0; i < 8; ++i)
    {
        const auto combined = panelTransform.followedBy (t);
        const bool xExact = juce::exactlyEqual (combined.mat02, (float) x), yExact = juce::exactlyEqual (combined.mat12, (float) y);
        if (xExact && yExact)
            break;
        if (! xExact)
            panelTransform.mat02 = std::nextafter (panelTransform.mat02, combined.mat02 < (float) x ? HUGE_VALF : -HUGE_VALF);
        if (! yExact)
            panelTransform.mat12 = std::nextafter (panelTransform.mat12, combined.mat12 < (float) y ? HUGE_VALF : -HUGE_VALF);
    }
    tuningPanel->setTransform (panelTransform);
    tuningPanel->setBounds (0, 0, juce::jmax (1, w), juce::jmax (1, h));
    tuningPanelArea = getLocalArea (tuningPanel.get(), tuningPanel->getLocalBounds()).reduced (1);
}
#endif

void Content::mouseDown (const juce::MouseEvent& e)
{
    const int learn = processor.midiLearnSlot();
    if (learn < 0 || popup != nullptr)
        return;
    if (e.eventComponent != noteBoxes[(size_t) learn].get())
    {
        processor.cancelMidiLearn();
        refresh();
    }
}

// The area of a knob's header, wide enough for its readout.
juce::Rectangle<int> Content::labelArea (int knob) const
{
    const auto& spec = knobSpecs[(size_t) knob];
    const auto b = inkBounds (assets.font (kHeaderSize, spec.spacing), spec.label);
    return juce::Rectangle<float> (spec.labelInk.x, spec.labelInk.y, b.getWidth(), b.getHeight())
        .expanded (140.0f, 12.0f)
        .toNearestInt();
}

void Content::sliderValueChanged (juce::Slider* s)
{
    if (draggingKnob >= 0 && knobs[(size_t) draggingKnob].get() == s)
        repaint (labelArea (draggingKnob));
}

void Content::sliderDragStarted (juce::Slider* s)
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (knobs[i].get() == s)
            draggingKnob = (int) i;
    if (draggingKnob >= 0)
        repaint (labelArea (draggingKnob));
}

void Content::sliderDragEnded (juce::Slider*)
{
    if (draggingKnob >= 0)
        repaint (labelArea (draggingKnob));
    draggingKnob = -1;
}

void Content::showPopup (std::unique_ptr<juce::Component> panel, juce::Rectangle<int> bounds, std::function<void()> onClose)
{
    // A popup never overlaps the cymbal area: it is drawn with OpenGL, on top of the other
    // components (UI_SPEC section 6). And it stays inside the window.
    jassert (! bounds.intersects (kCymbalArea) && getLocalBounds().contains (bounds));
    closePopup();
    popupClosed = std::move (onClose);
    popupLayer = std::make_unique<PopupLayer> ([this] { closePopup(); });
    popupLayer->setBounds (getLocalBounds());
    addAndMakeVisible (*popupLayer);
    popup = std::move (panel);
    popup->setBounds (bounds);
    addAndMakeVisible (*popup);
}

void Content::closePopup()
{
    if (popup == nullptr)
        return;
    // Deleting the panel from inside its own mouse callback is unsafe, so defer it.
    auto* p = popup.release();
    auto* l = popupLayer.release();
    p->setVisible (false);
    l->setVisible (false);
    juce::MessageManager::callAsync ([p, l] {
        delete p;
        delete l;
    });
    if (auto f = std::move (popupClosed))
        f();
    popupClosed = nullptr;
}

void Content::openPresetMenu()
{
    juce::StringArray names;
    for (const auto& preset : kPresets)
        names.add (preset.name);
    auto panel = std::make_unique<PopupPanel> (assets, names, processor.presetIndex(), 1,
                                               juce::Point<int> { kPresetBox.getWidth() - 2 * (PopupPanel::border + PopupPanel::padding), 40 });
    panel->setTextSize (kPresetRowSize);
    panel->onChoose = [this] (int i) {
        processor.setPreset (i);
        closePopup();
        refresh();
    };
    const auto b = kPresetBox.withY (kPresetBox.getBottom() + 4).withHeight (panel->getHeight());
    presetBox.setOpen (true);
    showPopup (std::move (panel), b, [this] { presetBox.setOpen (false); });
}

// A 4 x 4 grid of channels 1-16, below the box and right-aligned with it.
void Content::openChannelMenu()
{
    juce::StringArray items;
    for (int c = 1; c <= 16; ++c)
        items.add (juce::String (c));
    auto panel = std::make_unique<PopupPanel> (assets, items, processor.midiChannel() - 1, 4, juce::Point<int> { 61, 40 });
    panel->onChoose = [this] (int i) {
        processor.setMidiChannel (i + 1);
        closePopup();
        refresh();
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    const juce::Rectangle<int> b (kChannelBox.getRight() - w, kChannelBox.getBottom() + 3, w, h);
    channelBox.setOpen (true);
    showPopup (std::move (panel), b, [this] { channelBox.setOpen (false); });
}

// MIDI LEARN, RESET DEFAULT, NONE and the note list, right-aligned below the note box.
void Content::openNoteMenu (int slot)
{
    auto menu = std::make_unique<NoteMenu> (assets, processor.slotNote (slot));
    menu->onAction = [this, slot] (int action) {
        closePopup();
        if (action == NoteMenu::learn)
            processor.startMidiLearn (slot);
        else
        {
            processor.cancelMidiLearn();
            processor.setSlotNote (slot, action == NoteMenu::resetDefault ? defaultNote (processor.presetIndex(), slot) : -1);
        }
        refresh();
    };
    menu->onNote = [this, slot] (int note) {
        closePopup();
        processor.cancelMidiLearn();
        processor.setSlotNote (slot, note);
        refresh();
    };
    auto* box = noteBoxes[(size_t) slot].get();
    const int w = menu->getWidth(), h = menu->getHeight();
    const juce::Rectangle<int> b (box->getRight() - w, box->getBottom() + 3, w, h);
    box->setOpen (true);
    showPopup (std::move (menu), b, [box] { box->setOpen (false); });
}

// TIP / SHOULDER below the stick box.
void Content::openStickMenu (int slot)
{
    const int current = processor.slotStick (slot) == Stick::shoulder ? 1 : 0;
    auto panel = std::make_unique<PopupPanel> (assets, juce::StringArray { "TIP", "SHOULDER" }, current, 1,
                                               juce::Point<int> { 130, 32 });
    panel->onChoose = [this, slot] (int i) {
        closePopup();
        processor.setSlotStick (slot, i == 0 ? Stick::tip : Stick::shoulder);
        refresh();
    };
    auto* box = stickBoxes[(size_t) slot].get();
    const juce::Rectangle<int> b (box->getX(), box->getBottom() + 3, panel->getWidth(), panel->getHeight());
    box->setOpen (true);
    showPopup (std::move (panel), b, [box] { box->setOpen (false); });
}

// The pedal's CC, 1-127: a grid drawn like the MIDI CHANNEL box's, 8 a row (16 rows, the last
// short) of items 40 x 24, so that it fits the right column: from x 1196 (the rows' labels), just
// below the PEDAL box (336 x 400: y 568 to 968, to x 1532, over the hidden blend knobs' area), clear
// of the cymbal area.
void Content::openPedalMenu()
{
    juce::StringArray items;
    for (int c = 1; c <= 127; ++c)
        items.add (juce::String (c));
    auto panel = std::make_unique<PopupPanel> (assets, items, processor.pedalCc() - 1, 8, juce::Point<int> { 40, 24 });
    panel->onChoose = [this] (int i) {
        processor.setPedalCc (i + 1);
        closePopup();
        refresh();
    };
    const int w = panel->getWidth(), h = panel->getHeight();
    const juce::Rectangle<int> b (kPedalMenuLeft, kPedalBox.getBottom() + 3, w, h);
    pedalBox.setOpen (true);
    showPopup (std::move (panel), b, [this] { pedalBox.setOpen (false); });
}

void Content::paint (juce::Graphics& g)
{
#if CYMBALIS_TUNING
    // On the TUNING page, a repaint within the panel (its meters, its list) is the panel's alone:
    // it is opaque and drawn over this.
    if (! cymbalPage() && tuningPanel != nullptr && tuningPanelArea.contains (g.getClipBounds()))
        return;
#endif
    // The cymbal area is its own (opaque) component, CymbalView.
    g.fillAll (palette::background);
    g.setImageResamplingQuality (juce::Graphics::highResamplingQuality);
    if (assets.background.isValid())
        g.drawImage (assets.background, getLocalBounds().toFloat());
    if (cymbalPage())
        paintLines (g);
    paintLabels (g);
    if (cymbalPage())
        paintRows (g);
}

void Content::paintLines (juce::Graphics& g)
{
    g.setColour (palette::divider);
    g.fillRect (39, 757, 1161 - 39, 1); // above the bottom row
    g.fillRect (1188, 110, 1, 850 - 110);

    // - and + under Velocity Sensitivity and Volume, at fixed offsets from each knob
    g.setColour (palette::secondary);
    auto minus = [&g] (float x, float y) { g.fillRect (juce::Rectangle<float> (x, y, 11.0f, 1.0f)); };
    auto plus = [&g] (float cx, float cy) {
        g.fillRect (juce::Rectangle<float> (cx - 5.0f, cy - 0.5f, 10.0f, 1.0f));
        g.fillRect (juce::Rectangle<float> (cx - 0.5f, cy - 4.5f, 1.0f, 9.0f));
    };
    for (size_t i : { size_t (0), size_t (1) })
    {
        const auto c = knobSpecs[i].centre;
        minus (c.x - 81.0f, c.y + 81.0f);
        plus (c.x + 73.0f, c.y + 82.0f);
    }
}

void Content::paintLabels (juce::Graphics& g)
{
    const auto header = [this, &g] (const char* text, float x, float y, float spacing, juce::Colour c) {
        drawInkText (g, assets.font (kHeaderSize, spacing), text, { x, y }, c);
    };
    const auto small = [this, &g] (const char* text, float x, float y, float spacing) {
        drawInkText (g, assets.font (kRowSize, spacing), text, { x, y }, palette::secondary);
    };

    header ("CYMBAL", 160.0f, 348.0f, 3.45f, palette::label);
    // MIDI CHANNEL on its box's line, to the left: its ink ends at x 1384, centred on the box.
    const auto channelInk = inkBounds (assets.font (kHeaderSize, 3.11f), "MIDI CHANNEL");
    header ("MIDI CHANNEL", kChannelLabelRight - channelInk.getWidth(), kChannelBox.toFloat().getCentreY() - channelInk.getHeight() * 0.5f,
            3.11f, palette::label);
    if (cymbalPage())
    {
        header ("STICK ARTICULATION", 1201.0f, 98.0f, 3.29f, palette::label);
        header ("MIDI NOTE", 1424.0f, 98.0f, 3.00f, palette::label);
    }

    // Knob headers; while a knob is dragged its readout replaces its header. The Blend Position
    // knobs' with them (hidden on the hi-hat), and all of them with the CYMBAL page.
    const auto& preset = kPresets[(size_t) processor.presetIndex()];
    for (size_t i = 0; i < knobSpecs.size(); ++i)
    {
        if (! knobs[i]->isVisible())
            continue;
        const auto& spec = knobSpecs[i];
        const auto f = assets.font (kHeaderSize, spec.spacing);
        if ((int) i == draggingKnob)
        {
            const auto lb = inkBounds (f, spec.label);
            juce::String readout;
            if (auto* param = processor.parameters().getParameter (spec.paramId))
                readout = param->getCurrentValueAsText();
            drawInkTextCentred (g, f, readout, { spec.labelInk.x + lb.getWidth() * 0.5f, spec.labelInk.y + lb.getHeight() * 0.5f },
                                spec.colour);
        }
        else
            drawInkText (g, f, spec.label, spec.labelInk, spec.colour);
    }

    // BLEND POSITION 1 runs from the preset's bell rows (BELL; CENTER on 20" THIN FLAT RIDE) to BOW.
    if (preset.blendKnobs && cymbalPage())
    {
        small (preset.blend1Left, 1249.0f, 720.0f, 3.33f);
        small ("BOW", 1409.0f, 720.0f, 2.88f);
        small ("BOW", 1249.0f, 958.0f, 2.88f);
        small ("EDGE", 1409.0f, 958.0f, 2.83f);
    }

    // L and R under Pan, each centred 73 units either side of its knob.
    const auto rowFont = assets.font (kRowSize);
    const float panX = knobSpecs[4].centre.x;
    if (cymbalPage())
        for (auto [text, x] : { std::pair<const char*, float> { "L", panX - 73.0f }, { "R", panX + 73.0f } })
            drawInkText (g, rowFont, text, { x - inkBounds (rowFont, text).getWidth() * 0.5f, 958.0f }, palette::secondary);

    // The DHammers logo: a vertical gradient over its ink, top to bottom.
    if (! logoPath.isEmpty())
    {
        const auto ink = logoPath.getBounds();
        g.setGradientFill (juce::ColourGradient::vertical (palette::logoTop, ink.getY(), palette::logoBottom, ink.getBottom()));
        g.fillPath (logoPath);
    }
}

void Content::paintRows (juce::Graphics& g)
{
    // The preset's row labels (SlotTable.h), drawn like the row's own.
    const auto& preset = kPresets[(size_t) processor.presetIndex()];
    for (size_t s = 0; s < kSlots.size(); ++s)
    {
        if (! rowPlays (processor.presetIndex(), (int) s))
            continue; // a row the preset does not have
        const auto& ps = preset.slots[s];
        const float spacing = ps.label != nullptr ? ps.labelSpacing : kRowLabelSpacing[s];
        drawInkText (g, assets.font (kRowSize, spacing), rowLabel (processor.presetIndex(), (int) s),
                     { 1201.0f, (float) rowTop (processor.presetIndex(), (int) s) + kRowLabelBelowTop[s] },
                     hitTracker->rowLit ((int) s) ? palette::openOutline : palette::secondary);
    }
    // The hi-hat's PEDAL row, below its rows: its label, drawn like theirs (it plays no hit).
    if (preset.pedal)
        drawInkText (g, assets.font (kRowSize, kPedalLabelSpacing), "PEDAL", { 1201.0f, kPedalLabelY }, palette::secondary);
}

// A row's label, which the hit display lights.
juce::Rectangle<int> Content::rowLabelArea (int slot) const
{
    return { 1196, rowTop (processor.presetIndex(), slot) - 2, 68, 29 };
}

} // namespace cymbalis::ui

// =====================================================================================
CymbalisEditor::CymbalisEditor (CymbalisProcessor& p) : AudioProcessorEditor (&p), processorRef (p)
{
    using namespace cymbalis::ui;
    // Read the saved size first: setting the resize limits below already resizes the editor
    // (to the minimum), and resized() records every size as the session's editor size.
    int w = p.editorSize().x;

    content = std::make_unique<Content> (p);
    addAndMakeVisible (*content);

    // Resizable at a fixed 3:2, from 960 x 640 to 1536 x 1024 (UI_SPEC section 2).
    setResizable (true, true);
    setResizeLimits (kEditorMinWidth, kEditorMinHeight, kDesignWidth, kDesignHeight);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio ((double) kDesignWidth / (double) kDesignHeight);
    setLookAndFeel (&resizerLookAndFeel);

    // The saved size, or 1104 x 736, smaller where the primary display leaves no room for a
    // host's window around it (editorOpeningWidth; Kris, 2026-11-23).
    if (w < kEditorMinWidth)
    {
        juce::Rectangle<int> area (0, 0, kDesignWidth, kDesignHeight);
        if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
            area = d->userArea;
        w = editorOpeningWidth (area.getWidth(), area.getHeight(), kDesignWidth);
    }
    w = juce::jlimit (kEditorMinWidth, kDesignWidth, w);
    sizeIsSet = true;
    setSize (w, juce::roundToInt (w * (double) kDesignHeight / (double) kDesignWidth));
    startTimerHz (30);
}

CymbalisEditor::~CymbalisEditor()
{
    stopTimer();
    setLookAndFeel (nullptr);
}

void CymbalisEditor::paint (juce::Graphics& g)
{
    g.fillAll (cymbalis::ui::palette::background);
}

void CymbalisEditor::resized()
{
    // Everything is painted in design units and scaled with one transform. If a host gives
    // the editor a size that is not 3:2, the whole design still fits, centred.
    using namespace cymbalis::ui;
    const float scale = juce::jmin ((float) getWidth() / (float) kDesignWidth, (float) getHeight() / (float) kDesignHeight);
    content->setTransform (juce::AffineTransform::scale (scale).translated (
        ((float) getWidth() - scale * (float) kDesignWidth) * 0.5f, ((float) getHeight() - scale * (float) kDesignHeight) * 0.5f));
    content->setBounds (0, 0, kDesignWidth, kDesignHeight);
    content->editorResized();
    if (sizeIsSet)
        processorRef.setEditorSize (getWidth(), getHeight());
}

void CymbalisEditor::timerCallback()
{
    content->refresh();
}

void CymbalisEditor::ResizerLookAndFeel::drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver,
                                                            bool isMouseDragging)
{
    using namespace cymbalis::ui;
    g.setColour (isMouseDragging ? palette::openOutline : (isMouseOver ? palette::bronze : palette::boxOutline));
    const float s = (float) juce::jmin (w, h);
    for (float i = 0.3f; i < 1.0f; i += 0.3f)
        g.drawLine ((float) w - s * i, (float) h, (float) w, (float) h - s * i, 1.0f);
}
