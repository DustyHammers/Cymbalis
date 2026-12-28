#include "CymbalPage.h"

#include <cmath>

namespace cymbalis::ui
{

CymbalPage::CymbalPage (CymbalPageModel& m, const Fonts& fonts, const juce::Image& cymbalBackdrop)
    : model (m), rowsColumn (m, fonts), knobRow (m, fonts), jinglePanel (m, fonts), sizzlePanel (m, fonts)
{
    // The wireframe cymbal, and the hits it moves with.
    model.clearHits();
    cymbalView = std::make_unique<CymbalView> (fonts, cymbalBackdrop);
    hitTracker = std::make_unique<HitTracker> (model, *cymbalView);
    hitTracker->onRowLitChanged = [this] (int s) { rowsColumn.setRowLit (s, hitTracker->rowLit (s)); };
    rowsColumn.rowLit = [this] (int s) { return hitTracker->rowLit (s); };
    rowsColumn.onChanged = [this] { refresh(); };
    shownNotes.fill (-2);
    shownSticks.fill (-2);
}

CymbalPage::~CymbalPage()
{
    hitTracker.reset(); // before the cymbal it feeds
}

void CymbalPage::refresh()
{
    const int preset = model.presetIndex();
    // The preset (or its load error) as it is now. While the page is hidden a change is left for
    // setShown to show: no cymbal is built for a page nobody sees.
    if (shown)
        showPreset (preset, model.presetError());
    hitTracker->poll();
    // The rest shows only on the page: while it is hidden none of it is read or drawn; setShown and
    // the owner's refresh bring it up to date when it shows again.
    if (! shown)
        return;
    rowsColumn.refreshWidth(); // PAN's WIDTH wedge, if the width moved
    for (int s = 0; s < kNumSlots; ++s)
    {
        const int n = model.slotNote (s);
        if (n != shownNotes[(size_t) s])
        {
            shownNotes[(size_t) s] = n;
            rowsColumn.noteBox (s).setNote (n);
        }
    }
    // The hi-hat's hats and pedal follow the pedal's smoothed opening, redrawn when it has moved
    // by 0.002 or more.
    if (kPresets[(size_t) preset].pedal)
    {
        const float o = juce::jlimit (0.0f, 1.0f, model.pedalOpenness());
        if (shownOpening < 0.0f || std::abs (o - shownOpening) >= 0.002f)
        {
            shownOpening = o;
            cymbalView->setOpening (o);
            pedalDrawing.setOpening (o);
        }
    }
    // The sizzle chain (its presets, while it is on; UI_SPEC section 11): drawn on the cymbal, its
    // beads lifted with the sound's chain envelope, smoothed here: a rise at once, a fall with a
    // 60 ms release, at most 1.5.
    {
        const bool chainOn = model.presetHasChain (preset) && model.chainOn (preset);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float target = chainOn ? juce::jlimit (0.0f, 1.5f, model.chainEnvelope()) : 0.0f;
        const float fall = chainEnvelope * (float) std::exp (-(now - chainReadMs) / 60.0);
        chainEnvelope = std::max (target, fall < 1.0e-3f ? 0.0f : fall);
        chainReadMs = now;
        cymbalView->setChain (chainOn, chainEnvelope);
        if (sizzlePanel.isVisible())
            sizzlePanel.update (preset); // its switch, set here or on the TUNING page
    }
    // The jingle rings (their presets, each while on; UI_SPEC section 11, "Jingle ring"): drawn on the cymbal, each
    // pair's upper jingle moved with the sound's shake of that pair, smoothed the same way.
    {
        const bool has = model.presetHasJingles (preset);
        const double now = juce::Time::getMillisecondCounterHiRes();
        const float keep = (float) std::exp (-(now - jingleReadMs) / 60.0);
        std::array<bool, CymbalView::kMaxJingleRings> ringOn {};
        for (int r = 0; r < CymbalView::kMaxJingleRings; ++r)
        {
            ringOn[(size_t) r] = has && model.jinglesOn (preset, r);
            for (int q = 0; q < wire::kJinglePairs; ++q)
            {
                auto& v = jingleShakes[(size_t) (r * wire::kJinglePairs + q)];
                const float target = ringOn[(size_t) r] ? juce::jlimit (0.0f, 1.5f, model.jingleShake (r, q)) : 0.0f;
                const float fall = v * keep;
                v = std::max (target, fall < 1.0e-3f ? 0.0f : fall);
            }
        }
        jingleReadMs = now;
        cymbalView->setJingles (ringOn.data(), jingleShakes.data());
        if (has)
            jinglePanel.update (preset); // its switches, set here or on the TUNING page
    }
    const int cc = model.pedalCc();
    if (cc != shownPedalCc)
    {
        shownPedalCc = cc;
        rowsColumn.pedalBox().setCc (cc);
    }
    const int chokeCc = model.chokeCc();
    if (chokeCc != shownChokeCc)
    {
        shownChokeCc = chokeCc;
        rowsColumn.chokeBox().setCc (chokeCc);
    }
    for (int s = 0; s < kNumSlots; ++s)
    {
        const auto stick = model.shownStick (s);
        const bool selectable = model.stickSelectable (s);
        const int key = (int) stick + 4 * (selectable ? 1 : 0);
        if (key != shownSticks[(size_t) s])
        {
            shownSticks[(size_t) s] = key;
            rowsColumn.stickBox (s).setStick (stick, selectable);
        }
    }
    const int learn = model.midiLearnSlot();
    if (learn != shownLearn)
    {
        shownLearn = learn;
        learnStartMs = juce::Time::getMillisecondCounterHiRes();
    }
    const double t = (juce::Time::getMillisecondCounterHiRes() - learnStartMs) * 0.001;
    const float pulse = 0.6f + 0.4f * (float) std::cos (juce::MathConstants<double>::twoPi * 1.25 * t);
    for (int s = 0; s < kNumSlots; ++s)
        rowsColumn.noteBox (s).setLearning (s == learn, pulse);
}

void CymbalPage::setShown (bool s)
{
    shown = s;
    hitTracker->setPaused (! shown || cymbalCovered); // before the cymbal shows again: at rest
    if (shown)
    {
        shownOpening = -1.0f; // the hats and the pedal at the pedal's opening now
        showPreset (model.presetIndex(), model.presetError()); // a change while it was hidden
    }
    applyVisibility();
}

// A new preset or load error: the cymbal (built the first time the preset shows, CymbalView), the
// hits on it, the preset's rows, knobs and pedal. Only while the page shows (refresh, setShown).
void CymbalPage::showPreset (int preset, const juce::String& error)
{
    if (preset == shownPreset && error == shownError)
        return;
    shownPreset = preset;
    shownError = error;
    cymbalView->setPreset (preset, shownError);
    hitTracker->setGeometry (cymbalView->geometry(), cymbalView->lowerGeometries());
    applyVisibility(); // the preset's rows, knobs and pedal
    shownOpening = -1.0f;
    rowsColumn.repaint();
    knobRow.repaint();
}

// The page's groups while it shows, and the preset's: the rows it has (RowsColumn::showPreset), its
// Blend Position knobs (KnobRow::showPreset) and the pedal where it has one.
void CymbalPage::applyVisibility()
{
    const int preset = model.presetIndex();
    cymbalView->setVisible (shown && ! cymbalCovered);
    rowsColumn.showPreset (preset);
    knobRow.showPreset (preset);
    rowsColumn.setVisible (shown);
    knobRow.setVisible (shown);
    pedalDrawing.setVisible (shown && kPresets[(size_t) preset].pedal);
    if (model.presetHasJingles (preset))
        jinglePanel.update (preset);
    jinglePanel.setVisible (shown && model.presetHasJingles (preset));
    const bool sizzle = sizzlePanelFor (preset) && model.presetHasChain (preset);
    if (sizzle)
        sizzlePanel.update (preset);
    sizzlePanel.setVisible (shown && sizzle);
}

void CymbalPage::setCymbalCovered (bool covered)
{
    if (covered == cymbalCovered)
        return;
    cymbalCovered = covered;
    cymbalView->setVisible (shown && ! cymbalCovered);
    hitTracker->setPaused (! shown || cymbalCovered);
}

void CymbalPage::clicked (const juce::Component* target)
{
    const int learn = model.midiLearnSlot();
    if (learn < 0)
        return;
    if (target != &rowsColumn.noteBox (learn))
    {
        model.cancelMidiLearn();
        refresh();
    }
}

} // namespace cymbalis::ui
