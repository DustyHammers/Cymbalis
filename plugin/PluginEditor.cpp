#include "PluginEditor.h"
#include "ui/EditorSize.h"
#include "CymbalSpec.h"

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
constexpr int kPresetMenuRows = 17;      // its list's rows in view (more scroll)

const juce::Rectangle<int> kPresetBox (61, 371, 277, 62);
// The spec line under it (paintSpecLine), in Modalis's drum page's measures.
// The VELOCITY MAP's button, at the box's bottom + 91 (as Modalis's TUNING  > under its drum spec rows), and its
// window over the cymbal area (the place and height of Modalis's drum window; 700 wide, clear of the subtitle).
const juce::Rectangle<int> kMapButton (61, 524, 277, 38);
const juce::Rectangle<int> kMapWindow (466, 104, 700, 636);
constexpr float kSpecTracking = 2.4f, kSpecMinTracking = 0.6f, kSpecPitch = 19.0f, kSpecGap = 91.0f, kSpecInset = 10.0f;
const juce::Rectangle<int> kChannelBox (1404, 30, 110, 36); // top right, above the column headers (y 98)
constexpr float kChannelLabelRight = 1384.0f; // MIDI CHANNEL ends here, on the box's line, to its left
// Where the cymbal page's groups sit (UI_SPEC section 3; docs/CYMBAL_PAGE.md): the cymbal area,
// left of x 1188 and above y 757, where the dividers were until 2026-12-19; the hi-hat's pedal in the
// left column; the rows column right of x 1188; the knob row below y 757.
// Each at its frame origin, the place on the reference page it is drawn for.
const juce::Rectangle<int> kCymbalArea (400, 40, CymbalView::designWidth, CymbalView::designHeight);
const juce::Rectangle<int> kPedalArea (59, HiHatPedal::kFrameTop, HiHatPedal::designWidth, HiHatPedal::designHeight);
const juce::Rectangle<int> kRowsArea (1192, 88, RowsColumn::designWidth, RowsColumn::designHeight);
const juce::Rectangle<int> kKnobRowArea (344, 760, KnobRow::designWidth, KnobRow::designHeight);
const juce::Rectangle<int> kJingleArea (44, 584, JinglePanel::designWidth, JinglePanel::designHeight);
const juce::Rectangle<int> kSizzleArea (44, 584, SizzlePanel::designWidth, SizzlePanel::designHeight);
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
      cymbal (pageModel, assets, assets.background.isValid() ? assets.background.getClippedImage (kCymbalArea) : juce::Image()),
      presetBox (assets, { 306.0f - (float) kPresetBox.getX(), 398.0f - (float) kPresetBox.getY() }),
      channelBox (assets, { 1484.0f - (float) kChannelBox.getX(), 44.0f - (float) kChannelBox.getY() }, DropdownBox::Align::left)
{
    setSize (kDesignWidth, kDesignHeight);
    setOpaque (true);

    // The cymbal page's groups at their places: the cymbal area (behind every control, with the
    // hits it moves with; hits from before the editor opened are not shown), the knob row, the rows
    // column and the hi-hat's pedal. Each sits at its frame origin, so it draws exactly as this page
    // did before it was shared. The page shows and hides them (refresh, showPage).
    jassert (kCymbalArea.getPosition() == CymbalView::frameOrigin() && kPedalArea.getPosition() == HiHatPedal::frameOrigin()
             && kRowsArea.getPosition() == RowsColumn::frameOrigin() && kKnobRowArea.getPosition() == KnobRow::frameOrigin());
    cymbal.cymbal().setBounds (kCymbalArea);
    addAndMakeVisible (cymbal.cymbal());
    cymbal.knobs().setBounds (kKnobRowArea);
    addAndMakeVisible (cymbal.knobs());
    cymbal.rows().setBounds (kRowsArea);
    addAndMakeVisible (cymbal.rows());

    // The DHammers logo's outline, its ink centred on kLogoCentre.
    if (assets.logoTypeface != nullptr)
    {
        juce::GlyphArrangement ga;
        ga.addLineOfText (assets.logoFont (kLogoSize), "DHammers", 0.0f, 0.0f);
        ga.createPath (logoPath);
        const auto ink = logoPath.getBounds();
        logoPath.applyTransform (juce::AffineTransform::translation (kLogoCentre.x - ink.getCentreX(), kLogoCentre.y - ink.getCentreY()));
    }

    presetBox.setBounds (kPresetBox);
    presetBox.setTextSize (kPresetNameSize);
    presetBox.setText (processor.presetName());
    presetBox.onClick = [this] { openPresetMenu(); };
    addAndMakeVisible (presetBox);

    channelBox.setBounds (kChannelBox);
    channelBox.onClick = [this] { openChannelMenu(); };
    addAndMakeVisible (channelBox);

    // The VELOCITY MAP: the button on both pages (on TUNING it opens the CYMBAL page with the window), the
    // window over the cymbal; each hit the page takes lights it.
    mapButton = std::make_unique<MapButton> (assets);
    mapButton->setBounds (kMapButton);
    mapButton->onClick = [this] { setMapOpen (! mapOpen); };
    addAndMakeVisible (*mapButton);
    mapWindow = std::make_unique<VelocityMapWindow> (pageModel, assets);
    mapWindow->setBounds (kMapWindow);
    mapWindow->onClose = [this] { setMapOpen (false); };
    addChildComponent (*mapWindow);
    pageModel.onHit = [this] (const cymbalis::HitEvent& e) { mapWindow->showHit (e); };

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

    // The hi-hat's pedal: shown on a preset with a pedal (the cymbal page).
    cymbal.pedal().setBounds (kPedalArea);
    addChildComponent (cymbal.pedal());
    // The JINGLES panel: shown on a preset with jingle rings (the cymbal page).
    jassert (kJingleArea.getPosition() == JinglePanel::frameOrigin());
    cymbal.jingles().setBounds (kJingleArea);
    addChildComponent (cymbal.jingles());
    // The SIZZLE panel: shown on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 22" RAVEN (the cymbal page).
    jassert (kSizzleArea.getPosition() == SizzlePanel::frameOrigin());
    cymbal.sizzle().setBounds (kSizzleArea);
    addChildComponent (cymbal.sizzle());

    addMouseListener (this, true); // a click anywhere cancels MIDI learn
#if CYMBALIS_TUNING
    if (processor.editorPage() != 0)
        cymbal.setShown (false); // opening on the TUNING page: no cymbal built until the CYMBAL page shows
#endif
    refresh();
#if CYMBALIS_TUNING
    showPage (processor.editorPage());
#endif
}

Content::~Content()
{
    pageModel.onHit = nullptr; // the window goes before the model
#if CYMBALIS_TUNING
    tuningPanel.reset(); // the TUNING page's panel goes with the editor
#endif
    removeMouseListener (this);
}

void Content::setMapOpen (bool open)
{
#if CYMBALIS_TUNING
    if (open && ! cymbalPage())
        showPage (0);
#endif
    closePopup();
    mapOpen = open;
    cymbal.setCymbalCovered (mapOpen);
    mapWindow->setVisible (mapOpen);
    mapButton->setOpen (mapOpen);
}

void Content::refresh()
{
    // Both pages: the preset (the CYMBAL box; on the TUNING page the panel follows it by itself),
    // the cymbal page (its hits are taken on both pages, so that the queue never fills, and dropped
    // while the TUNING page shows; the rest only on the CYMBAL page) and the MIDI channel.
    const int preset = processor.presetIndex();
    if (preset != shownPreset || processor.presetError() != shownError)
    {
        shownPreset = preset;
        shownError = processor.presetError();
        presetBox.setText (processor.presetName());
        repaint();
    }
    cymbal.refresh();
    const int ch = processor.midiChannel();
    if (ch != shownChannel)
    {
        shownChannel = ch;
        channelBox.setText (juce::String (ch));
    }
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
    if (! cymbalPage() && mapOpen)
        setMapOpen (false); // the window closes with its page
    if (! cymbalPage() && tuningPanel == nullptr)
    {
        tuningPanel = std::make_unique<tuning::TuningPanel> (processor, assets);
        addChildComponent (*tuningPanel);
        layoutTuningPanel();
    }
    // The cymbal page's groups; the TUNING page's panel; the tabs.
    cymbal.setShown (cymbalPage()); // the cymbal at rest, the hats and the pedal at the pedal's opening now
    if (tuningPanel != nullptr)
        tuningPanel->setVisible (! cymbalPage());
    for (size_t i = 0; i < tabs.size(); ++i)
        tabs[i]->setActive ((int) i == page);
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
    if (popup == nullptr)
        cymbal.clicked (e.eventComponent); // a click anywhere cancels MIDI learn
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
    // Rows of 32 units (40 until 2026-12-15): seventeen in view, ending at y 997, inside the page; more names scroll
    // (since 2026-12-19, eighteen with 15" RAVEN HIHATS; nineteen since 2026-12-22 with 20" HEAVY EARTH RIDE; twenty
    // since 2026-12-25 with 14" THIN DARK HI HATS; UI_SPEC section 6).
    auto panel = std::make_unique<PopupPanel> (assets, names, processor.presetIndex(), 1,
                                               juce::Point<int> { kPresetBox.getWidth() - 2 * (PopupPanel::border + PopupPanel::padding), 32 },
                                               kPresetMenuRows);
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
    // No dividers between the cymbal page's groups since 2026-12-19 (the owner, with the blend cross-section):
    // until then one above the bottom row (39,757 to 1161) and one left of the rows column (x 1188, 110 to 850).
    paintLabels (g);
}

// The spec line (UI_SPEC section 4; approved by the owner on 2026-12-17, option A): the preset's spec rows
// (CymbalSpec.h) under the CYMBAL box, as Modalis's drum page draws its drums' spec rows: the row font at
// tracking 2.4 in the secondary colour, each row centred on the box and inside it (10 in from either edge; a row
// still too wide closes its letters up, to 0.6 at most), the rows 19 apart, the block centred in the 91 units
// under the box (Modalis's box-to-TUNING  > gap). A preset without a spec draws nothing.
void Content::paintSpecLine (juce::Graphics& g)
{
    const auto rows = cymbalis::specRows (processor.presetIndex());
    if (rows.empty())
        return;
    const auto specFont = assets.font (kRowSize, kSpecTracking);
    const float midX = kPresetBox.toFloat().getCentreX(); // 199.5
    const float capH = inkBounds (specFont, "H").getHeight();
    const float block = (float) (rows.size() - 1) * kSpecPitch + capH;
    const float top = (float) kPresetBox.getBottom() + (kSpecGap - block) * 0.5f;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const auto text = juce::String::fromUTF8 (rows[i].c_str());
        auto font = specFont;
        for (float track = kSpecTracking; inkBounds (font, text).getWidth() > (float) kPresetBox.getWidth() - 2.0f * kSpecInset
                                          && track > kSpecMinTracking + 1.0e-4f;)
            font = assets.font (kRowSize, track -= 0.2f);
        drawInkText (g, font, text, { midX - inkBounds (font, text).getWidth() * 0.5f, top + (float) i * kSpecPitch }, palette::secondary);
    }
}

void Content::paintLabels (juce::Graphics& g)
{
    const auto header = [this, &g] (const char* text, float x, float y, float spacing, juce::Colour c) {
        drawInkText (g, assets.font (kHeaderSize, spacing), text, { x, y }, c);
    };

    header ("CYMBAL", 160.0f, 348.0f, 3.45f, palette::label);
    paintSpecLine (g);
    // MIDI CHANNEL on its box's line, to the left: its ink ends at x 1384, centred on the box.
    const auto channelInk = inkBounds (assets.font (kHeaderSize, 3.11f), "MIDI CHANNEL");
    header ("MIDI CHANNEL", kChannelLabelRight - channelInk.getWidth(), kChannelBox.toFloat().getCentreY() - channelInk.getHeight() * 0.5f,
            3.11f, palette::label);

    // The DHammers logo: a vertical gradient over its ink, top to bottom.
    if (! logoPath.isEmpty())
    {
        const auto ink = logoPath.getBounds();
        g.setGradientFill (juce::ColourGradient::vertical (palette::logoTop, ink.getY(), palette::logoBottom, ink.getBottom()));
        g.fillPath (logoPath);
    }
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
