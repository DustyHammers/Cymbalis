// CymbalPageTest: the cymbal page (shared/cymbal_ui, docs/CYMBAL_PAGE.md) with another owner. It builds
// the page's groups against a fake CymbalPageModel with fixed values, places them in a layout of its own
// (not Cymbalis's), and draws them off screen, on every preset: each group draws; the model's values
// reach the drawing (a note, a stick, the pedal's CC and opening, the sizzle chain, each knob's
// parameter); hits are read through popHit, handed to the cymbal and light their row; the rows' menus
// open in the owner's popup layer and draw; a click elsewhere ends MIDI learn; a hidden page drops its
// hits and builds no cymbal, and shown again it shows the preset and load error as a page shown
// throughout does; each preset's cymbal is built once. Nothing of Cymbalis's shell is compiled in (no
// processor, editor or binary data); the font is read from the file given.
//
//   CymbalPageTest FONT.ttf      (CI: resources/ui/Carlito-Regular.ttf)
//
// Prints one line per preset and per check; exits 1 if any check fails. Off screen, about two seconds;
// no images are written.

#include "CymbalPage.h"
#include "Jingles.h"
#include "VelocityMapWindow.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <deque>
#include <iterator>
#include <utility>

namespace
{

using namespace cymbalis;
using namespace cymbalis::ui;

// The selected cymbal, as another owner might hold it: fixed values, a hit queue, five parameters
// that belong to no processor, and a popup layer of its own.
class FakeCymbal final : public CymbalPageModel
{
public:
    explicit FakeCymbal (juce::Component& popupLayer) : layer (popupLayer)
    {
        for (int s = 0; s < kNumSlots; ++s)
            sticks[(size_t) s] = Stick::tip;
    }

    int preset = 0;
    juce::String error; // the preset's load error (none: it loaded)
    std::array<int, kNumSlots> notes { 51, 53, 59, 55, 57, 65 };
    std::array<Stick, kNumSlots> sticks {};
    int learn = -1;
    int cc = 4;
    float openness = 0.0f;
    bool chain = false;
    float envelope = 0.0f;
    std::deque<HitEvent> hits;

    int popped = 0, cleared = 0, learnCancelled = 0, popupsShown = 0, popupsClosed = 0;
    juce::Component* popup = nullptr; // the open one, in the layer
    juce::Rectangle<int> popupBounds; // in the layer's coordinates

    int presetIndex() const override { return preset; }
    juce::String presetName() const override { return kPresets[(size_t) preset].name; }
    juce::String presetError() const override { return error; }

    int slotNote (int slot) const override { return rowPlays (preset, slot) ? notes[(size_t) slot] : -1; }
    void setSlotNote (int slot, int note) override { notes[(size_t) slot] = note; }
    void startMidiLearn (int slot) override { learn = slot; }
    void cancelMidiLearn() override
    {
        learn = -1;
        ++learnCancelled;
    }
    int midiLearnSlot() const override { return learn; }
    Stick shownStick (int slot) const override { return rowPlays (preset, slot) ? sticks[(size_t) slot] : Stick::none; }
    bool stickSelectable (int slot) const override { return hasStickChoice (preset, slot); }
    Stick slotStick (int slot) const override { return sticks[(size_t) slot]; }
    void setSlotStick (int slot, Stick stick) override { sticks[(size_t) slot] = stick; }

    int pedalCc() const override { return cc; }
    void setPedalCc (int c) override { cc = c; }
    int choke = 1;
    int chokeCc() const override { return choke; }
    void setChokeCc (int c) override { choke = c; }
    float pedalOpenness() const override { return openness; }

    bool presetHasChain (int p) const override { return ! kPresets[(size_t) p].pedal; }
    bool chainOn (int) const override { return chain; }
    int chainSets = 0;
    void setChainOn (int, bool on) override
    {
        chain = on;
        ++chainSets;
    }
    float chainEnvelope() const override { return envelope; }

    std::array<std::array<bool, 2>, kNumPresets> jingles {};
    int jingleSets = 0;
    bool presetHasJingles (int p) const override { return cymbalis::presetHasJingles (p); }
    bool jinglesOn (int p, int ring) const override { return jingles[(size_t) p][(size_t) ring]; }
    void setJinglesOn (int p, int ring, bool on) override
    {
        jingles[(size_t) p][(size_t) ring] = on;
        ++jingleSets;
    }

    bool popHit (HitEvent& e) override
    {
        if (hits.empty())
            return false;
        e = hits.front();
        hits.pop_front();
        ++popped;
        return true;
    }
    void clearHits() override
    {
        hits.clear();
        ++cleared;
    }

    juce::RangedAudioParameter& knobParameter (KnobId knob) override
    {
        switch (knob)
        {
            case KnobId::velocitySensitivity: return velocity;
            case KnobId::volume: return volume;
            case KnobId::pan: return pan;
            case KnobId::blendPosition1: return blend1;
            case KnobId::blendPosition2: return blend2;
        }
        return velocity;
    }

    void showPopup (std::unique_ptr<juce::Component> p, const juce::Component& from, juce::Rectangle<int> bounds,
                    std::function<void()> onClose) override
    {
        closePopup();
        owned = std::move (p);
        popup = owned.get();
        popupBounds = layer.getLocalArea (&from, bounds);
        popup->setBounds (popupBounds);
        layer.addAndMakeVisible (*popup);
        whenClosed = std::move (onClose);
        ++popupsShown;
    }
    void closePopup() override
    {
        if (owned == nullptr)
            return;
        layer.removeChildComponent (owned.get());
        owned.reset();
        popup = nullptr;
        ++popupsClosed;
        if (auto f = std::exchange (whenClosed, nullptr))
            f();
    }

    // WIDTH inside PAN (session state, not a parameter)
    bool hasPanWidth() const override { return true; }
    float panWidth() const override { return width; }
    void setPanWidth (float w) override
    {
        width = w;
        ++widthSets;
    }
    float width = 1.0f;
    int widthSets = 0;

    juce::AudioParameterFloat velocity { juce::ParameterID { "vel", 1 }, "Velocity", 0.0f, 1.0f, 0.5f };
    juce::AudioParameterFloat volume { juce::ParameterID { "vol", 1 }, "Volume", -60.0f, 6.0f, 0.0f };
    juce::AudioParameterFloat pan { juce::ParameterID { "pan", 1 }, "Pan", -1.0f, 1.0f, 0.0f };
    juce::AudioParameterFloat blend1 { juce::ParameterID { "b1", 1 }, "Blend 1", 0.0f, 1.0f, 0.0f };
    juce::AudioParameterFloat blend2 { juce::ParameterID { "b2", 1 }, "Blend 2", 0.0f, 1.0f, 0.0f };

private:
    juce::Component& layer;
    std::unique_ptr<juce::Component> owned;
    std::function<void()> whenClosed;
};

int failures = 0;

// A mouse event on `c` at `p` (its coordinates), pressed at `down`.
juce::MouseEvent mouseAt (juce::Component& c, juce::Point<float> p, juce::Point<float> down, int clicks = 1)
{
    const auto now = juce::Time::getCurrentTime();
    return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, {}, juce::MouseInputSource::defaultPressure,
                             juce::MouseInputSource::defaultOrientation, juce::MouseInputSource::defaultRotation,
                             juce::MouseInputSource::defaultTiltX, juce::MouseInputSource::defaultTiltY, &c, &c, now, down, now, clicks,
                             p != down);
}

void check (bool ok, const juce::String& what)
{
    if (! ok)
        ++failures;
    std::printf ("  %s %s\n", ok ? "ok    " : "FAILED", what.toRawUTF8());
}

juce::Image draw (juce::Component& c)
{
    return c.createComponentSnapshot (c.getLocalBounds(), true, 1.0f);
}

// Pixels with any ink: alpha above zero, or (over an opaque backdrop) not the backdrop's colour.
int inkPixels (const juce::Image& image, juce::Colour backdrop = juce::Colours::transparentBlack)
{
    const juce::Image::BitmapData d (image, juce::Image::BitmapData::readOnly);
    int n = 0;
    for (int y = 0; y < d.height; ++y)
        for (int x = 0; x < d.width; ++x)
        {
            const auto c = d.getPixelColour (x, y);
            n += (backdrop.isTransparent() ? c.getAlpha() > 0 : c.getARGB() != backdrop.getARGB()) ? 1 : 0;
        }
    return n;
}

bool same (const juce::Image& a, const juce::Image& b)
{
    if (a.getBounds() != b.getBounds())
        return false;
    const juce::Image::BitmapData da (a, juce::Image::BitmapData::readOnly), db (b, juce::Image::BitmapData::readOnly);
    for (int y = 0; y < da.height; ++y)
        if (std::memcmp (da.getLinePointer (y), db.getLinePointer (y), (size_t) (da.width * da.pixelStride)) != 0)
            return false;
    return true;
}

// The owner's layout: the cymbal top left, the knob row under it, the rows column to the right, the
// pedal under the knob row, on `page`.
void place (CymbalPage& cymbalPage, juce::Component& page)
{
    auto& view = cymbalPage.cymbal();
    auto& rows = cymbalPage.rows();
    auto& knobs = cymbalPage.knobs();
    auto& pedal = cymbalPage.pedal();
    auto& jingles = cymbalPage.jingles();
    auto& sizzle = cymbalPage.sizzle();
    view.setBounds (0, 0, CymbalView::designWidth, CymbalView::designHeight);
    knobs.setBounds (0, view.getBottom(), KnobRow::designWidth, KnobRow::designHeight);
    rows.setBounds (knobs.getRight(), 0, RowsColumn::designWidth, RowsColumn::designHeight);
    pedal.setBounds (0, knobs.getBottom(), HiHatPedal::designWidth, HiHatPedal::designHeight);
    jingles.setBounds (pedal.getRight(), knobs.getBottom(), JinglePanel::designWidth, JinglePanel::designHeight);
    page.setSize (rows.getRight(), std::max (pedal.getBottom(), jingles.getBottom()));
    for (auto* c : { (juce::Component*) &view, (juce::Component*) &knobs, (juce::Component*) &rows })
        page.addAndMakeVisible (c);
    page.addChildComponent (pedal);
    page.addChildComponent (jingles);
    sizzle.setBounds (jingles.getBounds());
    page.addChildComponent (sizzle);
}

// Two pages' groups show alike and draw alike, pixel for pixel.
bool sameGroups (CymbalPage& a, CymbalPage& b)
{
    if (a.cymbal().isVisible() != b.cymbal().isVisible() || a.rows().isVisible() != b.rows().isVisible()
        || a.knobs().isVisible() != b.knobs().isVisible() || a.pedal().isVisible() != b.pedal().isVisible())
        return false;
    return same (draw (a.cymbal()), draw (b.cymbal())) && same (draw (a.rows()), draw (b.rows()))
           && same (draw (a.knobs()), draw (b.knobs())) && (! a.pedal().isVisible() || same (draw (a.pedal()), draw (b.pedal())));
}

int run (const juce::File& fontFile)
{
    juce::MemoryBlock fontData;
    if (! fontFile.loadFileAsData (fontData) || fontData.getSize() == 0)
    {
        std::fprintf (stderr, "cannot read %s\n", fontFile.getFullPathName().toRawUTF8());
        return 2;
    }
    Fonts fonts;
    fonts.setTypeface (juce::Typeface::createSystemTypefaceFor (fontData.getData(), fontData.getSize()),
                       static_cast<const char*> (fontData.getData()), (int) fontData.getSize());
    check (fonts.typeface != nullptr, "the owner's typeface is made from " + fontFile.getFileName());

    CymbalView::setOpenGLAllowed (false); // its still drawing, off screen

    // The owner's page, in a layout of its own: the cymbal top left, the knob row under it, the rows
    // column to the right, the pedal under the knob row; and a popup layer over all of it.
    juce::Component page, layer;
    const juce::Colour backdropColour (0xff202020);
    juce::Image backdrop (juce::Image::ARGB, CymbalView::designWidth, CymbalView::designHeight, true);
    backdrop.clear (backdrop.getBounds(), backdropColour);

    FakeCymbal model (layer);
    model.hits.push_back ({ 0, 0, false, 1.0f, 1.0f }); // from before the page: dropped (clearHits)
    CymbalPage cymbalPage (model, fonts, backdrop);
    check (model.cleared == 1 && model.hits.empty(), "hits from before the page are dropped");

    auto& view = cymbalPage.cymbal();
    auto& rows = cymbalPage.rows();
    auto& knobs = cymbalPage.knobs();
    auto& pedal = cymbalPage.pedal();
    place (cymbalPage, page);
    layer.setBounds (page.getLocalBounds());
    page.addAndMakeVisible (layer);
    layer.setInterceptsMouseClicks (false, true);

    std::printf ("Cymbal page with a fake owner (%d x %d page; groups %d x %d, %d x %d, %d x %d, %d x %d)\n",
                 page.getWidth(), page.getHeight(), CymbalView::designWidth, CymbalView::designHeight,
                 RowsColumn::designWidth, RowsColumn::designHeight, KnobRow::designWidth, KnobRow::designHeight,
                 HiHatPedal::designWidth, HiHatPedal::designHeight);

    // Every preset: each group draws, the preset's knobs and pedal show or hide.
    for (int p = 0; p < kNumPresets; ++p)
    {
        model.preset = p;
        cymbalPage.refresh();
        const bool hasPedal = kPresets[(size_t) p].pedal;
        const int cymbalInk = inkPixels (draw (view), backdropColour);
        const int rowsInk = inkPixels (draw (rows));
        const int knobsInk = inkPixels (draw (knobs));
        const int pedalInk = hasPedal ? inkPixels (draw (pedal)) : 0;
        std::printf ("%s: ink pixels: cymbal %d, rows %d, knobs %d, pedal %d\n", kPresets[(size_t) p].name, cymbalInk, rowsInk,
                     knobsInk, pedalInk);
        // the knob row draws where the preset has a Blend Position knob (since 2026-12-19 it holds only those)
        const bool anyBlend = kPresets[(size_t) p].blendKnobs || blend2Shown (p);
        check (cymbalInk > 5000 && rowsInk > 2000 && (! anyBlend || knobsInk > 2000) && (! hasPedal || pedalInk > 500), "every group draws");
        check (view.isVisible() && rows.isVisible() && knobs.isVisible() && pedal.isVisible() == hasPedal,
               hasPedal ? "the pedal shows" : "the pedal is hidden");
        // A stack without Blend Position controls draws its pieces' cross-section in the knob row instead (2026-12-21).
        const auto* shape = kPresets[(size_t) p].shape;
        if (! anyBlend && shape != nullptr && shape->numLower > 0 && ! hasPedal)
            check (knobsInk > 1500, "a stack's cross-section draws in the knob row (" + juce::String (knobsInk) + " ink pixels)");
        // The JINGLES panel shows on a preset with jingle rings only, with a switch per ring.
        auto& jingles = cymbalPage.jingles();
        const bool hasRings = cymbalis::presetHasJingles (p);
        check (jingles.isVisible() == hasRings && (! hasRings || (jingles.numRings() == jingleRingCount (p) && inkPixels (draw (jingles)) > 2000)),
               hasRings ? "the JINGLES panel shows, a switch per ring" : "the JINGLES panel is hidden");
        // The SIZZLE panel: on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 22" RAVEN only (2026-12-21),
        // and 21" MEDIUM TURK RIDE (2026-12-30).
        const juce::String id = kPresets[(size_t) p].id;
        const bool sizzleHere = id == "nova_ride" || id == "stine_flat_ride" || id == "raven"
                             || id == "medium_turk_ride_21";
        auto& sizzle = cymbalPage.sizzle();
        check (sizzle.isVisible() == sizzleHere && (! sizzleHere || inkPixels (draw (sizzle)) > 1500),
               sizzleHere ? "the SIZZLE panel shows" : "the SIZZLE panel is hidden");
        // The knob row's Blend Position knobs show with the preset; the rows column's LEVEL and PAN on every one.
        const bool blend1Shown = kPresets[(size_t) p].blendKnobs, blend2Shown = cymbalis::blend2Shown (p);
        check (knobs.blend (0).isVisible() == blend1Shown,
               blend1Shown ? "BLEND POSITION 1 shows in the knob row" : "BLEND POSITION 1 is hidden in the knob row");
        check (knobs.blend (1).isVisible() == blend2Shown,
               blend2Shown ? "BLEND POSITION 2 shows in the knob row (EDGE SWELL)" : "BLEND POSITION 2 is hidden in the knob row");
        check (rows.knob (0).isVisible() && rows.knob (1).isVisible(), "LEVEL and PAN show");
    }

    // The model's values reach the drawing.
    std::printf ("The model's values\n");
    model.preset = 0;
    cymbalPage.refresh();
    {
        auto& box = rows.noteBox (0);
        const auto before = draw (box);
        model.notes[0] = 72;
        cymbalPage.refresh();
        check (! same (before, draw (box)), "a row's note is drawn from slotNote");
    }
    {
        int slot = 0;
        while (slot < kNumSlots && ! hasStickChoice (0, slot))
            ++slot;
        auto& box = rows.stickBox (slot);
        const auto before = draw (box);
        model.sticks[(size_t) slot] = Stick::shoulder;
        cymbalPage.refresh();
        check (! same (before, draw (box)), "a row's stick is drawn from shownStick");
    }
    {
        const auto before = draw (view);
        model.chain = true;
        model.envelope = 0.5f;
        cymbalPage.refresh();
        check (! same (before, draw (view)), "the sizzle chain is drawn while chainOn");
        model.chain = false;
        cymbalPage.refresh();
    }
    {
        // The JINGLES panel: each switch sets its own ring, and the panel follows the model (the TUNING page's switch).
        int stack = -1;
        for (int p = 0; p < kNumPresets; ++p)
            if (jingleRingCount (p) == 2)
                stack = p;
        check (stack >= 0, "a preset with two jingle rings");
        if (stack >= 0)
        {
            model.preset = stack;
            cymbalPage.refresh();
            auto& jingles = cymbalPage.jingles();
            const auto before = draw (jingles);
            auto& china = jingles.ringSwitch (0);
            china.onChange (true);
            check (model.jingles[(size_t) stack][0] && ! model.jingles[(size_t) stack][1] && model.jingleSets == 1 && china.isOn()
                       && ! jingles.ringSwitch (1).isOn() && ! same (before, draw (jingles)),
                   "the first ring's switch turns that ring on alone, and is drawn on");
            model.jingles[(size_t) stack][1] = true; // set elsewhere (the TUNING page)
            cymbalPage.refresh();
            check (jingles.ringSwitch (1).isOn(), "a switch follows its ring's state set elsewhere");
            model.jingles[(size_t) stack] = { false, false };
            cymbalPage.refresh();
            check (! china.isOn() && same (before, draw (jingles)), "both off, the panel is drawn as before");
        }
    }
    {
        // The SIZZLE panel's switch sets the preset's chain, and follows it when it is set elsewhere (the TUNING page).
        int nova = -1;
        for (int p = 0; p < kNumPresets; ++p)
            if (juce::String (kPresets[(size_t) p].id) == "nova_ride")
                nova = p;
        model.preset = nova;
        model.chain = false;
        cymbalPage.refresh();
        auto& sizzle = cymbalPage.sizzle();
        const auto off = draw (sizzle);
        sizzle.chainSwitch().onChange (true);
        check (model.chain && model.chainSets == 1 && sizzle.chainSwitch().isOn() && ! same (off, draw (sizzle)),
               "the SIZZLE switch turns the chain on, and the drawing lights");
        model.chain = false; // switched off elsewhere
        cymbalPage.refresh();
        check (! sizzle.chainSwitch().isOn() && same (off, draw (sizzle)), "the SIZZLE switch follows the chain switched off elsewhere");
    }
    {
        // The controls follow their parameters: the knob row's Blend Position 1 and 2 (the cross-section's two
        // controls since 2026-12-19), the rows column's Volume (its header LEVEL) and Pan (KnobRow.cpp,
        // RowsColumn.cpp); Velocity Sensitivity is the VELOCITY MAP window's slider since 2026-12-19 (below).
        using K = CymbalPageModel::KnobId;
        check (KnobRow::blendId (0) == K::blendPosition1 && KnobRow::blendId (1) == K::blendPosition2,
               "the knob row's controls are Blend Position 1 and 2");
        check (rows.numKnobs() == 2 && rows.spec (0).id == K::volume && rows.spec (1).id == K::pan, "the rows column's knobs are Volume and Pan");
        check (juce::String (rows.spec (0).label) == "LEVEL" && juce::String (rows.spec (1).label) == "PAN",
               "the Volume knob's header reads LEVEL, Pan's PAN");
        model.preset = 0; // a preset with both Blend Position controls
        cymbalPage.refresh();
        const std::pair<juce::Slider*, K> attached[] { { &knobs.blend (0), K::blendPosition1 }, { &knobs.blend (1), K::blendPosition2 },
                                                       { &rows.knob (0), K::volume }, { &rows.knob (1), K::pan } };
        for (const auto& [knob, id] : attached)
        {
            auto& param = model.knobParameter (id);
            const auto before = draw (*knob);
            param.setValueNotifyingHost (0.75f);
            check (std::abs (knob->getValue() - (double) param.convertFrom0to1 (0.75f)) < 1.0e-9 && ! same (before, draw (*knob)),
                   "the " + param.getName (32) + " control follows its parameter");
        }
    }
    {
        // WIDTH inside PAN (docs/UI_SPEC.md section 9): the wedge follows the model's width; a drag inside the rings sets
        // it, not Pan, and PAN's header reads WIDTH n% meanwhile; a double-click there resets it to 100 %; a drag
        // outside the rings leaves it.
        auto& panKnob = rows.knob (1);
        auto& pan = model.knobParameter (CymbalPageModel::KnobId::pan);
        pan.setValueNotifyingHost (0.5f);
        check (panKnob.hasWidth() && ! rows.knob (0).hasWidth(), "PAN carries WIDTH, LEVEL does not");
        model.width = 1.0f;
        const auto at100 = draw (panKnob);
        model.width = 2.0f;
        const auto at200 = draw (panKnob);
        model.width = 0.0f;
        const auto at0 = draw (panKnob);
        check (! same (at100, at200) && ! same (at100, at0) && ! same (at0, at200), "the wedge is drawn from panWidth (0 %, 100 %, 200 %)");
        model.width = 1.0f;
        const auto c = panKnob.getLocalBounds().toFloat().getCentre();
        const float panBefore = pan.getValue();
        const auto rowsIdle = draw (rows);
        panKnob.mouseDown (mouseAt (panKnob, c, c));
        panKnob.mouseDrag (mouseAt (panKnob, c.translated (0.0f, -75.0f), c));
        const auto rowsDragging = draw (rows);
        check (std::abs (model.width - 1.5f) < 1.0e-6f && juce::exactlyEqual (pan.getValue(), panBefore),
               "a drag up 75 inside the rings sets WIDTH 150 % (300 units the range) and leaves Pan");
        panKnob.mouseDrag (mouseAt (panKnob, c.translated (0.0f, 400.0f), c));
        check (juce::exactlyEqual (model.width, 0.0f), "WIDTH stops at 0 %");
        panKnob.mouseUp (mouseAt (panKnob, c.translated (0.0f, 400.0f), c));
        const auto rowsAfter = draw (rows);
        check (! same (rowsIdle, rowsDragging) && ! same (rowsDragging, rowsAfter), "PAN's header reads WIDTH while it is dragged, PAN after");
        panKnob.mouseDoubleClick (mouseAt (panKnob, c.translated (10.0f, 10.0f), c.translated (10.0f, 10.0f), 2));
        check (juce::exactlyEqual (model.width, 1.0f), "a double-click inside the rings resets WIDTH to 100 %");
        const int setsBefore = model.widthSets;
        const auto outside = c.translated (0.0f, 58.0f); // in the knob's square, outside the rings
        panKnob.mouseDown (mouseAt (panKnob, outside, outside));
        panKnob.mouseDrag (mouseAt (panKnob, outside.translated (0.0f, -40.0f), outside));
        panKnob.mouseUp (mouseAt (panKnob, outside.translated (0.0f, -40.0f), outside));
        check (model.widthSets == setsBefore && juce::exactlyEqual (model.width, 1.0f), "a drag outside the rings leaves WIDTH");
        pan.setValueNotifyingHost (pan.getDefaultValue());
    }
    {
        // The VELOCITY MAP window's VELOCITY SENSITIVITY slider follows its parameter, and moves it.
        using K = CymbalPageModel::KnobId;
        VelocityMapWindow window (model, fonts);
        window.setBounds (0, 0, 700, 636);
        juce::Slider* slider = nullptr;
        for (auto* c : window.getChildren()) // by its title: the hi-hats' FOOT and SPLASH tabs have sliders too (since 2026-12-30)
            if (auto* s = dynamic_cast<juce::Slider*> (c); s != nullptr && s->getTitle() == "VELOCITY SENSITIVITY")
                slider = s;
        check (slider != nullptr && slider->getTitle() == "VELOCITY SENSITIVITY", "the VELOCITY MAP window has the VELOCITY SENSITIVITY slider");
        if (slider != nullptr)
        {
            auto& param = model.knobParameter (K::velocitySensitivity);
            param.setValueNotifyingHost (0.25f);
            check (std::abs (slider->getValue() - (double) param.convertFrom0to1 (0.25f)) < 1.0e-9, "the slider follows Velocity Sensitivity");
            slider->setValue (param.convertFrom0to1 (0.6f), juce::sendNotificationSync);
            check (std::abs (param.getValue() - 0.6f) < 1.0e-6f, "the slider moves Velocity Sensitivity");
            param.setValueNotifyingHost (param.getDefaultValue());
        }
    }
    {
        // The hi-hat: its pedal's CC and its opening.
        model.preset = kNumPresets - 1;
        while (model.preset > 0 && ! kPresets[(size_t) model.preset].pedal)
            --model.preset;
        cymbalPage.refresh();
        const auto boxBefore = draw (rows.pedalBox());
        const auto viewBefore = draw (view);
        const auto pedalBefore = draw (pedal);
        model.cc = 11;
        model.openness = 1.0f;
        cymbalPage.refresh();
        check (! same (boxBefore, draw (rows.pedalBox())), "the PEDAL box is drawn from pedalCc");
        check (! same (viewBefore, draw (view)) && ! same (pedalBefore, draw (pedal)), "the hats and the pedal follow pedalOpenness");
    }
    {
        // The CHOKE row (decision 46): its CC box on every preset with a choke, the PEDAL box on the hats only, and
        // never both; drawn from chokeCc, one row step below the last row.
        bool ok = true;
        std::string wrong;
        for (int p = 0; p < kNumPresets; ++p)
        {
            model.preset = p;
            cymbalPage.refresh();
            const bool choke = rows.chokeBox().isVisible(), pedal = rows.pedalBox().isVisible();
            if (choke != presetHasChoke (p) || pedal != kPresets[(size_t) p].pedal || (choke && pedal))
            {
                ok = false;
                wrong += std::string (kPresets[(size_t) p].id) + " ";
            }
        }
        check (ok, "the CHOKE box on each preset with a choke, the PEDAL box on the hats, never both (" + wrong + ")");
        model.preset = 0;
        while (model.preset < kNumPresets - 1 && std::string (kPresets[(size_t) model.preset].id) != "crash18")
            ++model.preset;
        cymbalPage.refresh();
        const auto boxBefore = draw (rows.chokeBox());
        model.choke = 74;
        cymbalPage.refresh();
        check (! same (boxBefore, draw (rows.chokeBox())), "the CHOKE box is drawn from chokeCc");
        rows.chokeBox().onClick();
        check (model.popup != nullptr && layer.getLocalBounds().contains (model.popupBounds) && inkPixels (draw (*model.popup)) > 1000,
               "the CHOKE grid opens in the owner's layer, inside its page, and draws");
        model.closePopup();
        model.choke = 1;
        model.popupsShown = model.popupsClosed = 0; // the menus below count from here
        cymbalPage.refresh();
    }

    // Hits: read through popHit, handed to the cymbal (which OpenGL draws; the still drawing here is
    // the cymbal at rest), their row lit.
    std::printf ("Hits\n");
    model.preset = 0;
    cymbalPage.refresh();
    {
        view.resetStats();
        const auto rowsBefore = draw (rows);
        model.hits.push_back ({ 1, (std::int8_t) Stick::tip, false, 0.5f, 0.9f });
        cymbalPage.refresh();
        check (model.popped == 1 && model.hits.empty(), "a hit is taken through popHit");
        check (view.stats().updates >= 1 && view.stats().hits == 1, "it is handed to the cymbal");
        check (rows.rowLit && rows.rowLit (1) && ! rows.rowLit (0) && ! same (rowsBefore, draw (rows)), "its row is lit");
    }

    // Menus open in the owner's popup layer and draw.
    std::printf ("Menus\n");
    {
        rows.noteBox (0).onClick();
        check (model.popupsShown == 1 && model.popup != nullptr && layer.getLocalBounds().contains (model.popupBounds),
               "the note menu opens in the owner's layer, inside its page");
        check (model.popup != nullptr && inkPixels (draw (*model.popup)) > 1000, "the note menu draws");
        model.closePopup();
        int slot = 0;
        while (slot < kNumSlots && ! hasStickChoice (0, slot))
            ++slot;
        rows.stickBox (slot).onClick();
        check (model.popupsShown == 2 && model.popup != nullptr && layer.getLocalBounds().contains (model.popupBounds),
               "the stick popup opens in the owner's layer, inside its page");
        check (model.popup != nullptr && inkPixels (draw (*model.popup)) > 200, "the stick popup draws");
        model.closePopup();
        model.preset = kNumPresets - 1;
        while (model.preset > 0 && ! kPresets[(size_t) model.preset].pedal)
            --model.preset;
        cymbalPage.refresh();
        rows.pedalBox().onClick();
        check (model.popupsShown == 3 && model.popup != nullptr && layer.getLocalBounds().contains (model.popupBounds),
               "the PEDAL grid opens in the owner's layer, inside its page");
        check (model.popup != nullptr && inkPixels (draw (*model.popup)) > 1000, "the PEDAL grid draws");
        model.closePopup();
        check (model.popupsClosed == 3 && model.popup == nullptr, "closePopup closes each");
    }

    // MIDI learn: a click on the learning row's note box keeps it, a click elsewhere ends it.
    std::printf ("MIDI learn\n");
    model.preset = 0;
    model.learn = 2;
    cymbalPage.refresh();
    cymbalPage.clicked (&rows.noteBox (2));
    check (model.learn == 2 && model.learnCancelled == 0, "a click on the learning row's note box keeps learning");
    cymbalPage.clicked (&page);
    check (model.learn == -1 && model.learnCancelled == 1, "a click elsewhere ends it");

    // Hidden (another page of the owner's): the groups hide, hits are taken and dropped.
    std::printf ("Hidden\n");
    cymbalPage.setShown (false);
    check (! view.isVisible() && ! rows.isVisible() && ! knobs.isVisible() && ! pedal.isVisible(), "every group hides");
    const int poppedBefore = model.popped;
    model.hits.push_back ({ 2, (std::int8_t) Stick::tip, false, 0.0f, 0.9f });
    cymbalPage.refresh();
    check (model.popped == poppedBefore + 1 && ! rows.rowLit (2), "a hit is taken and dropped");
    cymbalPage.setShown (true);
    cymbalPage.refresh();
    check (view.isVisible() && rows.isVisible() && knobs.isVisible(), "shown again");

    // A page hidden before its first refresh (the owner shows another page) builds no cymbal while
    // the preset changes; shown again it shows the preset, and its load error, as a page shown
    // throughout does (a second page on the same model, refreshed after every change). Each preset's
    // cymbal is built once: shown a second time, nothing is built.
    std::printf ("Hidden while the preset changes\n");
    {
        juce::Component shownPage, hiddenPage;
        CymbalPage throughout (model, fonts, backdrop), hidden (model, fonts, backdrop);
        place (throughout, shownPage);
        place (hidden, hiddenPage);
        hidden.setShown (false);
        const auto both = [&] {
            throughout.refresh();
            hidden.refresh();
        };
        for (int p = kNumPresets - 1; p >= 0; --p)
        {
            model.preset = p;
            both();
        }
        model.preset = 2;
        both();
        check (hidden.cymbal().presetsBuilt() == 0 && throughout.cymbal().presetsBuilt() == kNumPresets,
               "a hidden page builds no cymbal while its preset changes (" + juce::String (kNumPresets + 1) + " changes; the page shown throughout built "
                   + juce::String (throughout.cymbal().presetsBuilt()) + ")");
        hidden.setShown (true);
        hidden.refresh();
        check (hidden.cymbal().presetsBuilt() == 1, "shown, it builds the last preset's cymbal only");
        check (sameGroups (hidden, throughout), "it shows the last preset as the page shown throughout does");

        hidden.setShown (false);
        model.preset = kNumPresets - 1;
        model.error = "TEST: the preset failed to load";
        both();
        check (hidden.cymbal().presetsBuilt() == 1, "hidden, a load error builds nothing");
        hidden.setShown (true);
        hidden.refresh();
        check (sameGroups (hidden, throughout), "shown, it shows the preset's load error as the page shown throughout does");
        model.error = {};
        both();
        check (sameGroups (hidden, throughout), "and the preset once the error has gone");

        for (int p = 0; p < kNumPresets; ++p)
        {
            model.preset = p;
            both();
        }
        const int built = hidden.cymbal().presetsBuilt();
        bool alike = true;
        for (int p = kNumPresets - 1; p >= 0; --p)
        {
            model.preset = p;
            both();
            alike = alike && sameGroups (hidden, throughout);
        }
        check (built == kNumPresets && hidden.cymbal().presetsBuilt() == built && throughout.cymbal().presetsBuilt() == kNumPresets,
               "each preset's cymbal is built once: shown a second time, nothing is built");
        check (alike, "shown a second time, each preset draws as on the page shown throughout");
        model.preset = 0;
    }

    std::printf (failures == 0 ? "All checks passed.\n" : "%d check(s) FAILED.\n", failures);
    return failures == 0 ? 0 : 1;
}

} // namespace

int main (int argc, char* argv[])
{
    if (argc != 2)
    {
        std::fprintf (stderr, "usage: CymbalPageTest FONT.ttf\n");
        return 2;
    }
    juce::ScopedJuceInitialiser_GUI gui;
    return run (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
}
