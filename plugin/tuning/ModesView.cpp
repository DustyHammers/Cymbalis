#include "ModesView.h"
#include "TuningWindow.h"
#include "PageLook.h"

#include <algorithm>
#include <cmath>

namespace cymbalis::tuning
{
namespace
{
constexpr double kLoHz = 60.0, kHiHz = 16000.0;
constexpr double kTailS = 1.75;       // IN THE TAIL: a mode's level this long after the hit (the middle of 1-2.5 s)
constexpr double kStandsShare = 0.1;  // STANDS OUT: more than a tenth of what the ear hears around its pitch
constexpr double kStandsRange = 25.0; // and within this many dB of the loudest mode shown
constexpr double kBeatHz = 20.0, kBeatDb = 3.0, kBeatTop = 12.0; // BEATING: neighbours this close, both this near the band's top
constexpr double kStackHz = 1.5;      // STACKED: two modes this close
constexpr double kPlotDb = 48.0;      // the band plot's range under its strongest mode
constexpr double kLongRatio = 1.5, kLongOctave = 0.25; // LONG RING: over 1.5x the median ring of its neighbours within 1/4 octave
constexpr double kRingLo = 0.3, kRingHi = 30.0;        // the RING lane's range (s, log)
const juce::Colour kRing { 0xffb2adaa }; // the palette's pedalHighlight: ring marks
const juce::Colour kOrange { 0xffd98a4e }, kGold { 0xffe3c27f }, kBronzeLine { 0xff9c7c4e }, kBeat { 0xffc0714b }, kStack { 0xffc04b4b };

// A band as shown: its edges (excitationBand's), the lowest from 20 Hz and the highest to 20 kHz (they take every mode below
// or above).
double bandLo (int j) { return j <= 0 ? 20.0 : excitationBandEdge (j); }
double bandHi (int j) { return j >= kExcitationBands - 1 ? 20000.0 : excitationBandEdge (j + 1); }
// Zwicker's critical bandwidth (Hz) at f.
double criticalBandwidth (double f) { return 25.0 + 75.0 * std::pow (1.0 + 1.4 * (f / 1000.0) * (f / 1000.0), 0.69); }

// A strike's coupling per mode, estimated from the bake: exc_norm x position weight x velocity participation ^
// vel_gain_power (the engine's per-mode coupling at the entry's base position), without onsets or envelopes.
double vpAt (const VelocityTable& t, size_t mode, double v)
{
    if (t.numVel <= 0 || t.norms.empty())
        return 1.0;
    const double* row = t.curves.data() + mode * (size_t) t.numVel;
    if (v <= t.norms.front())
        return row[0] * v / (t.norms.front() + 1e-9);
    for (int i = 1; i < t.numVel; ++i)
        if (v <= t.norms[(size_t) i])
        {
            const double u = (v - t.norms[(size_t) i - 1]) / std::max (t.norms[(size_t) i] - t.norms[(size_t) i - 1], 1e-9);
            return row[i - 1] + u * (row[i] - row[i - 1]);
        }
    return row[t.numVel - 1];
}

ModeEdit newEdit (int mode, double hz)
{
    ModeEdit m;
    m.mode = (std::int16_t) mode;
    m.hz = (float) hz;
    return m;
}

juce::String hzText (double hz)
{
    if (hz < 1000.0)
        return juce::String ((int) std::lround (hz));
    const double k = std::round (hz / 100.0) / 10.0;
    return (std::abs (k - std::round (k)) < 0.05 ? juce::String ((int) std::lround (k)) : juce::String (k, 1)) + "k";
}
} // namespace

ModesView::ModesView (TuningLookAndFeel& l) : look (l)
{
    setInterceptsMouseClicks (true, true);
    for (double v : { 0.3, 0.5, 0.7, 0.85, 1.0 })
        velocityBox.addItem (juce::String (v, 2), (int) std::lround (v * 100.0));
    velocityBox.setSelectedId (100, juce::dontSendNotification);
    velocityBox.onChange = [this] {
        velocity = velocityBox.getSelectedId() / 100.0;
        analyse();
    };
    widthBox.addItemList ({ "1/3 oct", "1/6 oct", "100 Hz", "25 Hz" }, 1);
    widthBox.setSelectedId (1, juce::dontSendNotification);
    widthBox.onChange = [this] {
        sweepWidth = widthBox.getSelectedId() - 1;
        if (audition == Audition::sweep)
            stepSweep (0);
        repaint();
    };
    articulationBox.onChange = [this] { analyse(); };
    for (auto* c : { &articulationBox, &velocityBox, &widthBox })
        addAndMakeVisible (*c);

    auto radio = [this] (juce::TextButton& b, int group) {
        b.setClickingTogglesState (true);
        b.setRadioGroupId (group);
        b.setColour (juce::TextButton::buttonOnColourId, ui::palette::bronze);
        addAndMakeVisible (b);
    };
    radio (atHitButton, 101);
    radio (inTailButton, 101);
    inTailButton.setToggleState (true, juce::dontSendNotification);
    atHitButton.onClick = [this] { inTail = false; analyse(); };
    inTailButton.onClick = [this] { inTail = true; analyse(); };
    radio (sweepOnButton, 102);
    radio (sweepOffButton, 102);
    sweepOffButton.setToggleState (true, juce::dontSendNotification);
    sweepOnButton.onClick = [this] {
        if (audition != Audition::sweep)
            stepSweep (0);
    };
    sweepOffButton.onClick = [this] {
        if (audition == Audition::sweep)
            setAudition (Audition::none, 0.0, 0.0);
    };
    for (auto* b : { &longButton, &standsButton, &beatsButton, &stackedButton })
    {
        b->setClickingTogglesState (true);
        b->setToggleState (true, juce::dontSendNotification);
        b->setColour (juce::TextButton::buttonOnColourId, ui::palette::bronze);
        addAndMakeVisible (*b);
    }
    longButton.onClick = [this] { markLong = longButton.getToggleState(); repaint(); };
    standsButton.onClick = [this] { markStands = standsButton.getToggleState(); repaint(); };
    beatsButton.onClick = [this] { markBeats = beatsButton.getToggleState(); repaint(); };
    stackedButton.onClick = [this] { markStacked = stackedButton.getToggleState(); repaint(); };

    sweepPrevButton.onClick = [this] { stepSweep (-1); };
    sweepNextButton.onClick = [this] { stepSweep (1); };
    openBandButton.onClick = [this] { openBand (excitationBand (sweepCentre)); };
    bandPrevButton.onClick = [this] { openBand (openedBand - 1); };
    bandNextButton.onClick = [this] { openBand (openedBand + 1); };
    muteRangeButton.onClick = [this] {
        if (selHi > selLo)
            muteRange (selLo, selHi);
    };
    soloRangeButton.onClick = [this] {
        if (audition == Audition::soloRange)
            setAudition (Audition::none, 0.0, 0.0);
        else if (selHi > selLo)
            setAudition (Audition::soloRange, selLo, selHi);
    };
    levelDown.onClick = [this] { editMany (targets(), [] (ModeEdit& m, size_t) { m.gainDb = std::max (m.gainDb - 1.0f, -60.0f); }); };
    levelUp.onClick = [this] { editMany (targets(), [] (ModeEdit& m, size_t) { m.gainDb = std::min (m.gainDb + 1.0f, 24.0f); }); };
    ringDown.onClick = [this] { editMany (targets(), [] (ModeEdit& m, size_t) { m.ring = std::max (std::round (m.ring / 1.25f * 10000.0f) / 10000.0f, 0.05f); }); };
    ringUp.onClick = [this] { editMany (targets(), [] (ModeEdit& m, size_t) { m.ring = std::min (std::round (m.ring * 1.25f * 10000.0f) / 10000.0f, 8.0f); }); };
    muteButton.onClick = [this] {
        // Several picked: all muted, unless all are already (then all back).
        const auto ts = targets();
        bool allMuted = ! ts.empty();
        for (int k : ts)
            allMuted = allMuted && editOf (k) != nullptr && editOf (k)->muted;
        editMany (ts, [allMuted] (ModeEdit& m, size_t) { m.muted = ! allMuted; });
    };
    soloButton.onClick = [this] {
        if (audition == Audition::soloMode)
            setAudition (Audition::none, 0.0, 0.0);
        else if (selected >= 0 && bake != nullptr)
        {
            const double f = bake->freqHz[(size_t) selected];
            setAudition (Audition::soloMode, f - 0.01, f + 0.01);
        }
    };
    resetButton.onClick = [this] { editMany (targets(), [] (ModeEdit& m, size_t) { m = newEdit (m.mode, m.hz); }); };
    resetAllButton.onClick = [this] {
        if (changeTuning)
            changeTuning ([] (Tuning& t) {
                t.cymbal.modeEditCount = 0;
                t.cymbal.mutedRangeCount = 0;
            });
        refresh();
    };
    for (auto* b : { &sweepPrevButton, &sweepNextButton, &openBandButton, &bandPrevButton, &bandNextButton, &muteRangeButton,
                     &soloRangeButton, &levelDown, &levelUp, &ringDown, &ringUp, &muteButton, &soloButton, &resetButton,
                     &resetAllButton })
        addAndMakeVisible (*b);
}

ModesView::~ModesView() = default;

void ModesView::setSource (std::shared_ptr<const BakeData> b, const juce::StringArray& names, const std::vector<size_t>& ents,
                           std::function<Tuning()> get, std::function<void (const std::function<void (Tuning&)>&)> change)
{
    const bool same = b == bake;
    bake = std::move (b);
    entries = ents;
    getTuning = std::move (get);
    changeTuning = std::move (change);
    const int keep = articulationBox.getSelectedItemIndex();
    articulationBox.clear (juce::dontSendNotification);
    for (int i = 0; i < names.size(); ++i)
        articulationBox.addItem (names[i], i + 1);
    articulationBox.setSelectedItemIndex (same && keep >= 0 && keep < names.size() ? keep : 0, juce::dontSendNotification);
    if (! same)
    {
        selected = -1;
        selLo = selHi = 0.0;
        audition = Audition::none;
        sweepOffButton.setToggleState (true, juce::dontSendNotification);
    }
    refresh();
}

void ModesView::refresh()
{
    if (getTuning)
        tuning = getTuning();
    if (audition != Audition::none && ! (tuning.cymbal.auditionHiHz > tuning.cymbal.auditionLoHz))
    {
        // The audition went with the tuning (a tuning file loaded, RESET ALL): the view shows none.
        audition = Audition::none;
        sweepOnButton.setToggleState (false, juce::dontSendNotification);
        sweepOffButton.setToggleState (true, juce::dontSendNotification);
        soloButton.setToggleState (false, juce::dontSendNotification);
        soloRangeButton.setToggleState (false, juce::dontSendNotification);
    }
    analyse();
}

void ModesView::stopAudition()
{
    if (audition != Audition::none)
        setAudition (Audition::none, 0.0, 0.0);
}

const ModeEdit* ModesView::editOf (int mode) const
{
    for (int e = 0; e < tuning.cymbal.modeEditCount; ++e)
        if (tuning.cymbal.modeEdits[(size_t) e].mode == mode)
            return &tuning.cymbal.modeEdits[(size_t) e];
    return nullptr;
}

void ModesView::analyse()
{
    if (bake == nullptr)
        return;
    const BakeData& b = *bake;
    const size_t n = (size_t) b.numModes;
    level.assign (n, -300.0);
    share.assign (n, 0.0);
    stands.assign (n, 0);
    silent.assign (n, 0);
    band.assign (n, 0);
    const int ai = articulationBox.getSelectedItemIndex();
    const size_t s = ai >= 0 && ai < (int) entries.size() ? entries[(size_t) ai] : 0;
    if (s >= b.slots.size())
        return;
    const SlotData& slot = b.slots[s];
    const double p = slot.position;
    std::vector<float> bandGain (n, 1.0f);
    excitationModeGains (tuning.articulations[s], b.freqHz.data(), b.numModes, bandGain.data());
    std::vector<double> t60 (n);
    tunedT60 (tuning.cymbal, b.pythonT60S.data(), b.freqHz.data(), b.numModes, t60.data());
    ringS = t60;
    // The output gains of the tuning as it is, but with no mode or range muted and no audition: a muted mode keeps its place.
    CymbalTuning shownOut = tuning.cymbal;
    shownOut.auditionLoHz = shownOut.auditionHiHz = 0.0;
    shownOut.mutedRangeCount = 0;
    for (int e = 0; e < shownOut.modeEditCount; ++e)
        shownOut.modeEdits[(size_t) e].muted = false;
    std::vector<double> gl (n, 1.0), gr (n, 0.0);
    if (b.pickL.size() == n && b.pickR.size() == n)
        stereoGains (shownOut, b.pickL.data(), b.pickR.data(), b.freqHz.data(), b.numModes, gl.data(), gr.data());
    const double bellFrac = juce::jlimit (0.0, 1.0, (p - 0.5) / 0.5);
    topLevel = -300.0;
    for (size_t k = 0; k < n; ++k)
    {
        band[k] = excitationBand (b.freqHz[k]);
        const double ew = k < b.edgeWeight.size() ? b.edgeWeight[k] : 1.0, bw = k < b.bellWeight.size() ? b.bellWeight[k] : 1.0;
        const double pw = p <= 0.5 ? ew + (p / 0.5) * (1.0 - ew) : (1.0 - bellFrac) + bellFrac * bw;
        double vel = slot.hasBowVp ? vpAt (slot.bowVp, k, velocity) : 1.0;
        if (p > 0.5 && slot.hasBellVp)
            vel = (1.0 - bellFrac) * vel + bellFrac * vpAt (slot.bellVp, k, velocity);
        double a = b.excNorm[k] * std::pow (std::max (vel, 0.0), slot.velGainPower) * std::max (pw, 0.0) * bandGain[k];
        a *= std::sqrt (gl[k] * gl[k] + gr[k] * gr[k]);
        const ModeEdit* e = editOf ((int) k);
        silent[k] = (e != nullptr && e->muted) || inMutedRange (tuning.cymbal, b.freqHz[k]) || a <= 0.0 ? 1 : 0;
        if (a <= 0.0)
            continue;
        level[k] = 20.0 * std::log10 (a) - (inTail ? 60.0 * kTailS / std::max (t60[k], 1e-3) : 0.0);
        if (! silent[k])
            topLevel = std::max (topLevel, level[k]);
    }
    // STANDS OUT: a mode's share of the power within a critical band around it (the sounding modes).
    std::vector<size_t> order;
    for (size_t k = 0; k < n; ++k)
        if (! silent[k] && level[k] > topLevel - 90.0)
            order.push_back (k);
    std::sort (order.begin(), order.end(), [&] (size_t x, size_t y) { return b.freqHz[x] < b.freqHz[y]; });
    std::vector<double> pw (order.size());
    for (size_t i = 0; i < order.size(); ++i)
        pw[i] = std::pow (10.0, level[order[i]] / 10.0);
    standCount = 0;
    size_t lo = 0, hi = 0;
    double sum = 0.0;
    for (size_t i = 0; i < order.size(); ++i)
    {
        const double f = b.freqHz[order[i]], half = criticalBandwidth (f) / 2.0;
        while (hi < order.size() && b.freqHz[order[hi]] <= f + half)
            sum += pw[hi++];
        while (lo < hi && b.freqHz[order[lo]] < f - half)
            sum -= pw[lo++];
        const size_t k = order[i];
        share[k] = sum > 0.0 ? pw[i] / sum : 0.0;
        if (f > 500.0 && share[k] > kStandsShare && level[k] > topLevel - kStandsRange)
        {
            stands[k] = 1;
            ++standCount;
        }
    }
    // LONG RING: a sounding mode above 500 Hz, within 60 dB of the loudest, ringing over 1.5x the median of its sounding
    // neighbours within 1/4 octave (at least three of them).
    longRing.assign (n, 0);
    ringRatio.assign (n, 1.0);
    longCount = 0;
    {
        std::vector<double> lf (order.size()), nb;
        for (size_t i = 0; i < order.size(); ++i)
            lf[i] = std::log2 (b.freqHz[order[i]]);
        size_t from = 0;
        for (size_t i = 0; i < order.size(); ++i)
        {
            while (lf[from] < lf[i] - kLongOctave)
                ++from;
            const size_t k = order[i];
            if (b.freqHz[k] < 500.0 || level[k] < topLevel - 60.0)
                continue;
            nb.clear();
            for (size_t j = from; j < order.size() && lf[j] <= lf[i] + kLongOctave; ++j)
                if (j != i)
                    nb.push_back (ringS[order[j]]);
            if (nb.size() < 3)
                continue;
            std::nth_element (nb.begin(), nb.begin() + (long) (nb.size() / 2), nb.end());
            ringRatio[k] = ringS[k] / std::max (nb[nb.size() / 2], 1e-3);
            if (ringRatio[k] > kLongRatio)
            {
                longRing[k] = 1;
                ++longCount;
            }
        }
    }
    // STACKED: two sounding modes on one pitch.
    stacked.clear();
    for (size_t i = 1; i < order.size(); ++i)
        if (b.freqHz[order[i]] - b.freqHz[order[i - 1]] < kStackHz)
            stacked.push_back ({ (int) order[i - 1], (int) order[i] });
    openBand (openedBand);
}

void ModesView::openBand (int j)
{
    openedBand = juce::jlimit (0, kExcitationBands - 1, j);
    // The band's edges; the lowest and highest bands (every mode below or above) end a little past their modes.
    shownLo = bandLo (openedBand);
    shownHi = bandHi (openedBand);
    if (bake != nullptr && (openedBand == 0 || openedBand == kExcitationBands - 1))
    {
        double lo = 1e9, hi = 0.0;
        for (size_t k = 0; k < band.size(); ++k)
            if (band[k] == openedBand)
            {
                lo = std::min (lo, bake->freqHz[k]);
                hi = std::max (hi, bake->freqHz[k]);
            }
        if (hi > 0.0)
        {
            if (openedBand == 0)
                shownLo = std::max (20.0, lo * 0.95);
            else
                shownHi = std::min (20000.0, hi * 1.03);
        }
    }
    if (selected >= 0 && selected < (int) band.size() && band[(size_t) selected] != openedBand)
        selected = -1;
    picked.erase (std::remove_if (picked.begin(), picked.end(),
                                  [this] (int k) { return k < 0 || k >= (int) band.size() || band[(size_t) k] != openedBand; }),
                  picked.end());
    beats.clear();
    if (bake != nullptr && ! level.empty())
    {
        std::vector<size_t> in;
        double top = -300.0;
        for (size_t k = 0; k < level.size(); ++k)
            if (band[k] == openedBand && ! silent[k] && level[k] > -299.0)
            {
                in.push_back (k);
                top = std::max (top, level[k]);
            }
        std::sort (in.begin(), in.end(), [&] (size_t x, size_t y) { return bake->freqHz[x] < bake->freqHz[y]; });
        std::vector<size_t> strong;
        for (size_t k : in)
            if (level[k] > top - kBeatTop)
                strong.push_back (k);
        for (size_t i = 1; i < strong.size(); ++i)
            if (bake->freqHz[strong[i]] - bake->freqHz[strong[i - 1]] < kBeatHz && std::abs (level[strong[i]] - level[strong[i - 1]]) < kBeatDb)
                beats.push_back ({ (int) strong[i - 1], (int) strong[i] });
    }
    bandPrevButton.setButtonText ("< " + hzText (bandLo (std::max (openedBand - 1, 0))));
    bandNextButton.setButtonText (hzText (bandLo (std::min (openedBand + 1, 21))) + " >");
    layoutButtons();
    repaint();
}

void ModesView::selectMode (int mode)
{
    selected = mode;
    picked.clear();
    if (mode >= 0)
        picked.push_back (mode);
    layoutButtons();
    repaint();
}

void ModesView::edit (int mode, const std::function<void (ModeEdit&)>& change)
{
    editMany ({ mode }, [&change] (ModeEdit& m, size_t) { change (m); });
}

void ModesView::editMany (const std::vector<int>& modes, const std::function<void (ModeEdit&, size_t i)>& change)
{
    if (modes.empty() || bake == nullptr || ! changeTuning)
        return;
    changeTuning ([&] (Tuning& t) {
        auto& c = t.cymbal;
        for (size_t i = 0; i < modes.size(); ++i)
        {
            const int mode = modes[i];
            if (mode < 0 || mode >= bake->numModes)
                continue;
            int at = 0;
            while (at < c.modeEditCount && c.modeEdits[(size_t) at].mode < mode)
                ++at;
            const bool found = at < c.modeEditCount && c.modeEdits[(size_t) at].mode == mode;
            ModeEdit m = found ? c.modeEdits[(size_t) at] : newEdit (mode, bake->freqHz[(size_t) mode]);
            change (m, i);
            const bool neutral = ! m.muted && m.gainDb == 0.0f && m.ring == 1.0f;
            if (found && neutral) // back to the preset's: dropped
            {
                for (int e = at; e + 1 < c.modeEditCount; ++e)
                    c.modeEdits[(size_t) e] = c.modeEdits[(size_t) e + 1];
                --c.modeEditCount;
            }
            else if (found)
                c.modeEdits[(size_t) at] = m;
            else if (! neutral && c.modeEditCount < kMaxModeEdits) // past 64 edited modes a new one is not taken
            {
                for (int e = c.modeEditCount; e > at; --e)
                    c.modeEdits[(size_t) e] = c.modeEdits[(size_t) e - 1];
                c.modeEdits[(size_t) at] = m;
                ++c.modeEditCount;
            }
        }
    });
    refresh();
}

std::vector<int> ModesView::targets() const
{
    if (picked.size() > 1)
        return picked;
    return selected >= 0 ? std::vector<int> { selected } : std::vector<int> {};
}

bool ModesView::isPicked (int mode) const
{
    return std::find (picked.begin(), picked.end(), mode) != picked.end();
}

void ModesView::muteRange (double lo, double hi)
{
    if (bake == nullptr || ! changeTuning || tuning.cymbal.mutedRangeCount >= kMaxMutedRanges)
        return;
    changeTuning ([&] (Tuning& t) {
        auto& c = t.cymbal;
        if (c.mutedRangeCount < kMaxMutedRanges)
            c.mutedRanges[(size_t) c.mutedRangeCount++] = { (float) (std::round (lo * 10.0) / 10.0), (float) (std::round (hi * 10.0) / 10.0) };
    });
    selLo = selHi = 0.0;
    refresh();
}

void ModesView::unmuteRange (int index)
{
    if (! changeTuning || index < 0 || index >= tuning.cymbal.mutedRangeCount)
        return;
    changeTuning ([&] (Tuning& t) {
        auto& c = t.cymbal;
        for (int e = index; e + 1 < c.mutedRangeCount; ++e)
            c.mutedRanges[(size_t) e] = c.mutedRanges[(size_t) e + 1];
        --c.mutedRangeCount;
    });
    refresh();
}

void ModesView::setAudition (Audition kind, double lo, double hi)
{
    audition = kind;
    if (changeTuning)
        changeTuning ([&] (Tuning& t) {
            t.cymbal.auditionLoHz = kind == Audition::none ? 0.0 : lo;
            t.cymbal.auditionHiHz = kind == Audition::none ? 0.0 : hi;
            t.cymbal.auditionSolo = kind == Audition::soloMode || kind == Audition::soloRange;
        });
    sweepOnButton.setToggleState (kind == Audition::sweep, juce::dontSendNotification);
    sweepOffButton.setToggleState (kind != Audition::sweep, juce::dontSendNotification);
    soloButton.setToggleState (kind == Audition::soloMode, juce::dontSendNotification);
    soloRangeButton.setToggleState (kind == Audition::soloRange, juce::dontSendNotification);
    refresh();
}

void ModesView::sweepWindow (double& lo, double& hi) const
{
    switch (sweepWidth)
    {
        case 0: lo = sweepCentre * std::pow (2.0, -1.0 / 6.0); hi = sweepCentre * std::pow (2.0, 1.0 / 6.0); break;
        case 1: lo = sweepCentre * std::pow (2.0, -1.0 / 12.0); hi = sweepCentre * std::pow (2.0, 1.0 / 12.0); break;
        case 2: lo = sweepCentre - 50.0; hi = sweepCentre + 50.0; break;
        default: lo = sweepCentre - 12.5; hi = sweepCentre + 12.5; break;
    }
}

void ModesView::stepSweep (int direction)
{
    // One step: the window's own width (an octave a third, or 100 Hz or 25 Hz), across 60 Hz to 16 kHz.
    double lo = 0.0, hi = 0.0;
    sweepWindow (lo, hi);
    if (direction != 0)
        sweepCentre = sweepWidth < 2 ? sweepCentre * (direction > 0 ? hi / lo : lo / hi) : sweepCentre + direction * (hi - lo);
    sweepCentre = juce::jlimit (kLoHz, kHiHz, sweepCentre);
    sweepWindow (lo, hi);
    // The window stays within 60 Hz .. 16 kHz.
    const bool octaves = sweepWidth < 2;
    if (hi > kHiHz)
        sweepCentre = octaves ? sweepCentre * kHiHz / hi : sweepCentre - (hi - kHiHz);
    else if (lo < kLoHz)
        sweepCentre = octaves ? sweepCentre * kLoHz / lo : sweepCentre + (kLoHz - lo);
    sweepWindow (lo, hi);
    setAudition (Audition::sweep, lo, hi);
}

// ---------------------------------------------------------------------------------------------------------------
// Layout and drawing

void ModesView::resized()
{
    auto r = getLocalBounds().reduced (8, 0);
    controls = r.removeFromTop (40);
    r.removeFromTop (4);
    auto stripBlock = r.removeFromTop (92);
    strip = stripBlock.withTrimmedTop (26).withTrimmedBottom (16).withTrimmedLeft (32).withTrimmedRight (10);
    sweepRow = r.removeFromTop (36);
    r.removeFromTop (8);
    help = r.removeFromBottom (getHeight() >= 760 ? 90 : 0); // the help lines where there is room
    mutedRow = r.removeFromBottom (56);
    bandArea = r;
    panel = bandArea.removeFromRight (juce::jmin (290, bandArea.getWidth() / 3)).withTrimmedLeft (16);
    plot = bandArea.withTrimmedTop (64).withTrimmedBottom (54).withTrimmedLeft (44).withTrimmedRight (12);
    ringLane = plot.removeFromBottom (96).withTrimmedTop (26); // RING: each mode's ring time, under the band

    auto c = controls.reduced (0, 6);
    const auto label = [&] (int w) { c.removeFromLeft (w); };
    label (78);
    articulationBox.setBounds (c.removeFromLeft (140));
    c.removeFromLeft (14);
    label (48);
    velocityBox.setBounds (c.removeFromLeft (70));
    c.removeFromLeft (14);
    label (40);
    atHitButton.setBounds (c.removeFromLeft (96));
    c.removeFromLeft (4);
    inTailButton.setBounds (c.removeFromLeft (96));
    stackedButton.setBounds (c.removeFromRight (78));
    c.removeFromRight (4);
    beatsButton.setBounds (c.removeFromRight (78));
    c.removeFromRight (4);
    standsButton.setBounds (c.removeFromRight (98));
    c.removeFromRight (4);
    longButton.setBounds (c.removeFromRight (92));

    auto w = sweepRow.reduced (0, 4);
    w.removeFromLeft (60);
    sweepOnButton.setBounds (w.removeFromLeft (52));
    w.removeFromLeft (4);
    sweepOffButton.setBounds (w.removeFromLeft (52));
    w.removeFromLeft (16);
    w.removeFromLeft (46);
    widthBox.setBounds (w.removeFromLeft (100));
    w.removeFromLeft (14);
    sweepPrevButton.setBounds (w.removeFromLeft (36));
    w.removeFromLeft (230); // the window's text box
    sweepNextButton.setBounds (w.removeFromLeft (36));
    w.removeFromLeft (14);
    openBandButton.setBounds (w.removeFromLeft (104));

    resetAllButton.setBounds (mutedRow.getRight() - 96, mutedRow.getY() + 26, 96, 26);
    layoutButtons();
}

void ModesView::layoutButtons()
{
    if (bandArea.isEmpty())
        return;
    bandNextButton.setBounds (bandArea.getRight() - 88, bandArea.getY() + 4, 86, 26);
    bandPrevButton.setBounds (bandArea.getRight() - 178, bandArea.getY() + 4, 86, 26);
    muteRangeButton.setBounds (bandArea.getX(), ringLane.getBottom() + 24, 116, 26);
    soloRangeButton.setBounds (bandArea.getX() + 122, ringLane.getBottom() + 24, 116, 26);
    const int px = panel.getX();
    int y = panel.getY() + 34;
    const int box = panel.getWidth() - 80;
    levelDown.setBounds (px + box + 6, y + 70, 34, 24);
    levelUp.setBounds (px + box + 44, y + 70, 34, 24);
    ringDown.setBounds (px + box + 6, y + 120, 34, 24);
    ringUp.setBounds (px + box + 44, y + 120, 34, 24);
    const int by = panel.getBottom() - 30;
    const int bw = (panel.getWidth() - 12) / 3;
    muteButton.setBounds (px, by, bw, 26);
    soloButton.setBounds (px + bw + 6, by, bw, 26);
    resetButton.setBounds (px + 2 * (bw + 6), by, bw, 26);
    const bool has = selected >= 0;
    for (auto* b : { &levelDown, &levelUp, &ringDown, &ringUp, &muteButton, &soloButton, &resetButton })
        b->setVisible (has);
    bool allMuted = has;
    for (int k : targets())
        allMuted = allMuted && editOf (k) != nullptr && editOf (k)->muted;
    muteButton.setButtonText (allMuted ? "UNMUTE" : "MUTE");
    soloButton.setEnabled (picked.size() <= 1); // SOLO plays one mode alone
    muteRangeButton.setEnabled (selHi > selLo);
    soloRangeButton.setEnabled (selHi > selLo || audition == Audition::soloRange);
}

float ModesView::stripX (double hz) const
{
    return (float) strip.getX() + (float) ((std::log (hz) - std::log (kLoHz)) / (std::log (kHiHz) - std::log (kLoHz))) * (float) strip.getWidth();
}
double ModesView::stripHz (float x) const
{
    return kLoHz * std::pow (kHiHz / kLoHz, juce::jlimit (0.0, 1.0, (double) (x - (float) strip.getX()) / std::max (strip.getWidth(), 1)));
}
float ModesView::bandX (double hz) const
{
    const double lo = shownLo, hi = shownHi;
    return (float) plot.getX() + (float) ((hz - lo) / (hi - lo)) * (float) plot.getWidth();
}
double ModesView::bandHz (float x) const
{
    const double lo = shownLo, hi = shownHi;
    return lo + juce::jlimit (0.0, 1.0, (double) (x - (float) plot.getX()) / std::max (plot.getWidth(), 1)) * (hi - lo);
}
float ModesView::levelY (double db) const
{
    return (float) plot.getBottom() - (float) ((db + kPlotDb) / (kPlotDb + 8.0)) * (float) plot.getHeight();
}

float ModesView::ringY (double seconds) const
{
    const double t = std::log (juce::jlimit (kRingLo, kRingHi, seconds) / kRingLo) / std::log (kRingHi / kRingLo);
    return (float) ringLane.getBottom() - (float) t * (float) ringLane.getHeight();
}

double ModesView::bandTop() const
{
    if (dragKind == 1)
        return dragTop;
    double top = -300.0;
    for (size_t k = 0; k < level.size(); ++k)
        if (band[k] == openedBand && level[k] > -299.0 && ! silent[k])
            top = std::max (top, level[k]);
    return top < -299.0 ? topLevel : top;
}

int ModesView::dotAt (juce::Point<float> p, bool inLane) const
{
    if (bake == nullptr || level.empty())
        return -1;
    const double top = bandTop();
    int best = -1;
    float bestD = 1e9f;
    for (size_t k = 0; k < level.size(); ++k)
    {
        if (band[k] != openedBand || level[k] <= -299.0)
            continue;
        const float x = bandX (bake->freqHz[k]);
        const float y = inLane ? ringY (ringS[k]) : levelY (std::max (level[k] - top, -kPlotDb));
        const float dx = std::abs (x - p.x), dy = std::abs (y - p.y);
        if (dx <= 6.0f && dy <= 8.0f && dx + dy < bestD)
        {
            bestD = dx + dy;
            best = (int) k;
        }
    }
    return best;
}

void ModesView::paint (juce::Graphics& g)
{
    using namespace ui::palette;
    g.fillAll (background);
    if (bake == nullptr || level.empty())
        return;
    const BakeData& b = *bake;
    const size_t n = (size_t) b.numModes;
    auto text = [&] (const juce::String& s, int x, int y, int w, float size, juce::Colour c, juce::Justification j = juce::Justification::centredLeft) {
        g.setColour (c);
        g.setFont (look.font (size));
        g.drawText (s, x, y, w, 20, j);
    };
    // Controls' labels.
    const int cy = controls.getY() + 10;
    text ("Articulation", controls.getX(), cy, 76, 14.5f, label);
    text ("Hit at", articulationBox.getRight() + 14, cy, 46, 14.5f, label);
    text ("Show", velocityBox.getRight() + 14, cy, 40, 14.5f, label);
    text ("Mark", longButton.getX() - 44, cy, 40, 14.5f, label);
    g.setColour (divider);
    g.drawHorizontalLine (controls.getBottom() + 2, (float) getX(), (float) getRight());

    // ALL MODES.
    int sounding = 0;
    for (size_t k = 0; k < n; ++k)
        sounding += level[k] > topLevel - 60.0 && ! silent[k] ? 1 : 0;
    text ("ALL MODES  .  " + juce::String (sounding), controls.getX(), strip.getY() - 26, 180, 14.5f, label);
    text (juce::String (standCount) + " stand out  .  " + juce::String (longCount) + " ring long  .  " + juce::String ((int) stacked.size()) + " stacked  .  click a band to open it  .  drag across to mute any span",
          controls.getX() + 170, strip.getY() - 26, 700, 14.5f, bronze);
    const float y1 = (float) strip.getBottom(), h = (float) strip.getHeight();
    g.setColour (juce::Colour (0xffb08a55).withAlpha (0.12f));
    g.fillRect (juce::Rectangle<float>::leftTopRightBottom (stripX (std::max (shownLo, kLoHz)), (float) strip.getY() - 6, stripX (std::min (shownHi, kHiHz)), y1 + 4));
    std::vector<size_t> byLevel (n);
    for (size_t k = 0; k < n; ++k)
        byLevel[k] = k;
    std::sort (byLevel.begin(), byLevel.end(), [&] (size_t x, size_t y) { return level[x] < level[y]; });
    for (size_t k : byLevel)
    {
        if (level[k] < topLevel - 60.0 || b.freqHz[k] < kLoHz || b.freqHz[k] > kHiHz)
            continue;
        const float x = stripX (b.freqHz[k]), top = y1 - (float) ((level[k] - (topLevel - 60.0)) / 60.0) * h;
        const bool inBand = band[k] == openedBand;
        g.setColour ((inBand ? kGold : kBronzeLine).withAlpha (silent[k] ? 0.2f : inBand ? 0.9f : 0.45f));
        g.drawVerticalLine ((int) x, top, y1);
        if (markStands && stands[k])
        {
            juce::Path tri;
            tri.addTriangle (x, top - 4, x - 3.5f, top - 10, x + 3.5f, top - 10);
            g.setColour (kOrange);
            g.fillPath (tri);
        }
    }
    if (markStacked)
        for (const auto& pr : stacked)
        {
            const float x = stripX (b.freqHz[(size_t) pr.a]);
            g.setColour (kStack);
            g.fillRect (x - 1.5f, y1 + 2, 3.0f, 6.0f);
        }
    if (markLong)
        for (size_t k = 0; k < n; ++k)
            if (longRing[k] && ! silent[k] && b.freqHz[k] >= kLoHz && b.freqHz[k] <= kHiHz)
            {
                const float x = stripX (b.freqHz[k]), top = y1 - (float) ((level[k] - (topLevel - 60.0)) / 60.0) * h;
                g.setColour (kRing);
                g.fillEllipse (x - 2.5f, top - 13.0f, 5.0f, 5.0f);
            }
    for (int e = 0; e < tuning.cymbal.mutedRangeCount; ++e)
    {
        const auto& m = tuning.cymbal.mutedRanges[(size_t) e];
        g.setColour (kStack.withAlpha (0.16f));
        g.fillRect (juce::Rectangle<float>::leftTopRightBottom (stripX (std::max ((double) m.loHz, kLoHz)), (float) strip.getY() - 4,
                                                                 stripX (std::min ((double) m.hiHz, kHiHz)) + 1, y1));
    }
    g.setColour (juce::Colour (0xff4a4034));
    g.drawHorizontalLine ((int) y1, (float) strip.getX(), (float) strip.getRight());
    for (double f : { 100.0, 200.0, 400.0, 800.0, 1600.0, 3200.0, 6400.0, 12800.0 })
        text (hzText (f), (int) stripX (f) - 20, (int) y1 + 4, 40, 10.5f, secondary, juce::Justification::centred);
    // The audition on the strip; a selection across it.
    if (audition != Audition::none || selHi > selLo)
    {
        const bool aud = audition != Audition::none;
        const double lo = aud ? tuning.cymbal.auditionLoHz : selLo, hi = aud ? tuning.cymbal.auditionHiHz : selHi;
        auto box = juce::Rectangle<float>::leftTopRightBottom (stripX (std::max (lo, kLoHz)) - 1, (float) strip.getY() - 8, stripX (std::min (hi, kHiHz)) + 1, y1 + 4);
        g.setColour (kOrange.withAlpha (0.18f));
        g.fillRect (box);
        g.setColour (kOrange.withAlpha (0.9f));
        g.drawRect (box, 1.2f);
    }

    // SWEEP.
    const int sy = sweepRow.getY() + 8;
    text ("SWEEP", sweepRow.getX(), sy, 60, 14.5f, label);
    text ("Width", sweepOffButton.getRight() + 16, sy, 46, 14.5f, label);
    {
        auto box = juce::Rectangle<int> (sweepPrevButton.getRight() + 6, sweepRow.getY() + 4, 218, sweepRow.getHeight() - 8);
        g.setColour (popup);
        g.fillRect (box);
        g.setColour (audition == Audition::sweep ? kOrange : rowOutline);
        g.drawRect (box);
        double lo = 0.0, hi = 0.0;
        sweepWindow (lo, hi);
        text (juce::String (juce::roundToInt (lo)) + " - " + juce::String (juce::roundToInt (hi)) + " Hz" + (audition == Audition::sweep ? "  .  muted" : ""), box.getX(), box.getY() + 4, box.getWidth(), 14.0f,
              audition == Audition::sweep ? kOrange : label, juce::Justification::centred);
    }
    g.setColour (divider);
    g.drawHorizontalLine (sweepRow.getBottom() + 4, (float) getX(), (float) getRight());

    // The band.
    const double lo = shownLo, hi = shownHi;
    std::vector<size_t> in;
    double top = -300.0;
    int standsIn = 0;
    for (size_t k = 0; k < n; ++k)
        if (band[k] == openedBand && level[k] > -299.0)
        {
            in.push_back (k);
            if (! silent[k])
                top = std::max (top, level[k]);
            standsIn += stands[k];
        }
    top = bandTop();
    text ("BAND  " + juce::String (lo / 1000.0, 2) + " - " + juce::String (hi / 1000.0, 2) + " kHz", bandArea.getX(), bandArea.getY() + 8, 220, 14.5f, label);
    text (juce::String ((int) in.size()) + " modes  .  " + juce::String (standsIn) + " stand out  .  " + juce::String ((int) beats.size()) + " pairs beating",
          bandArea.getX(), bandArea.getY() + 30, 340, 13.5f, bronze);
    const auto yOf = [&] (double db) { return levelY (std::max (db - top, -kPlotDb)); };
    for (int k = 0; k < 5; ++k)
    {
        const float yy = levelY (-12.0 * k);
        g.setColour (juce::Colour (0xff262321));
        g.drawHorizontalLine ((int) yy, (float) plot.getX(), (float) plot.getRight());
        text (juce::String (-12 * k), plot.getX() - 40, (int) yy - 10, 34, 10.5f, secondary, juce::Justification::centredRight);
    }
    text ("dB", plot.getX() - 40, (int) levelY (0.0) - 30, 34, 10.5f, secondary, juce::Justification::centredRight);
    double step = 10.0;
    for (double st : { 10.0, 20.0, 50.0, 100.0, 200.0, 500.0, 1000.0, 2000.0 })
        if ((hi - lo) / st <= 9.0)
        {
            step = st;
            break;
        }
    for (double f = std::ceil (lo / step) * step; f < hi; f += step)
        text (juce::String ((int) f), (int) bandX (f) - 24, plot.getBottom() + 4, 48, 10.5f, secondary, juce::Justification::centred);
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (plot.getX() - 8, plot.getY() - 60, plot.getWidth() + 16, plot.getHeight() + 70);
    // The audition or the selection in the band.
    {
        const bool aud = audition != Audition::none && audition != Audition::soloMode;
        const double a = aud ? tuning.cymbal.auditionLoHz : selLo, z = aud ? tuning.cymbal.auditionHiHz : selHi;
        if (z > a && z > lo && a < hi)
        {
            auto box = juce::Rectangle<float>::leftTopRightBottom (bandX (std::max (a, lo)), (float) plot.getY() - 18, bandX (std::min (z, hi)), (float) plot.getBottom());
            g.setColour ((aud ? kOrange : juce::Colour (0xffb08a55)).withAlpha (0.10f));
            g.fillRect (box);
            g.setColour ((aud ? kOrange : juce::Colour (0xffb08a55)).withAlpha (0.7f));
            g.drawRect (box, 1.0f);
            const juce::String what = audition == Audition::sweep ? "SWEEP  " : audition == Audition::soloRange ? "SOLO  " : "";
            text (what + juce::String (juce::roundToInt (a)) + "-" + juce::String (juce::roundToInt (z)) + " Hz" + (audition == Audition::sweep ? "  .  muted" : ""),
                  juce::jlimit (plot.getX(), plot.getRight() - 220, (int) box.getCentreX() - 110), (int) box.getY() - 20, 220, 11.0f, aud ? kOrange : bronze, juce::Justification::centred);
        }
    }
    for (size_t k : in)
    {
        const float x = bandX (b.freqHz[k]), y = yOf (level[k]);
        const bool faint = level[k] <= top - 24.0;
        const ModeEdit* e = editOf ((int) k);
        if (silent[k])
        {
            g.setColour (juce::Colour (0xff8b7a62).withAlpha (0.8f));
            const float dash[] = { 2.0f, 3.0f };
            g.drawDashedLine (juce::Line<float> (x, (float) plot.getBottom(), x, y + 4), dash, 2);
            g.drawEllipse (x - 3.6f, y - 3.6f, 7.2f, 7.2f, 1.0f);
            continue;
        }
        g.setColour ((int) k == selected || isPicked ((int) k) ? kGold : kBronzeLine.withAlpha (faint ? 0.35f : 1.0f));
        g.drawLine (x, (float) plot.getBottom(), x, y, faint ? 0.9f : 1.5f);
        if ((int) k == selected || isPicked ((int) k))
        {
            g.setColour (juce::Colours::white);
            g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
            g.setColour (juce::Colour (0x38f6e8c8));
            g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
        }
        else if (! faint)
        {
            g.setColour (juce::Colour (0xffc9a66b));
            g.fillEllipse (x - 3.0f, y - 3.0f, 6.0f, 6.0f);
        }
        if (e != nullptr && (e->gainDb != 0.0f || e->ring != 1.0f))
            text ((e->gainDb != 0.0f ? juce::String (e->gainDb, 1) + " dB" : juce::String()) + (e->ring != 1.0f ? " x" + juce::String (e->ring, 2) : juce::String()),
                  (int) x + 8, (int) y - 36, 90, 10.5f, kGold);
        if (markStands && stands[k])
        {
            g.setColour (kOrange);
            g.drawEllipse (x - 7.5f, y - 7.5f, 15.0f, 15.0f, 1.4f);
            text (juce::String ((int) std::lround (share[k] * 100.0)) + " %", (int) x + 8, (int) y - 22, 40, 11.0f, kOrange);
        }
    }
    if (markBeats)
        for (const auto& pr : beats)
        {
            const float xa = bandX (b.freqHz[(size_t) pr.a]), xb = bandX (b.freqHz[(size_t) pr.b]);
            const float ya = yOf (level[(size_t) pr.a]), yb = yOf (level[(size_t) pr.b]), yt = std::min (ya, yb) - 12.0f;
            juce::Path arc;
            arc.startNewSubPath (xa, ya - 7);
            arc.cubicTo (xa, yt - 10, xb, yt - 10, xb, yb - 7);
            g.setColour (kBeat.withAlpha (0.85f));
            g.strokePath (arc, juce::PathStrokeType (1.2f));
            const double rate = b.freqHz[(size_t) pr.b] - b.freqHz[(size_t) pr.a];
            text (rate < 10.0 ? juce::String (rate, 1) : juce::String (juce::roundToInt (rate)), (int) ((xa + xb) / 2) - 20, (int) yt - 30, 40, 10.5f, kBeat, juce::Justification::centred);
        }
    if (markStacked)
        for (const auto& pr : stacked)
            if (band[(size_t) pr.a] == openedBand)
            {
                const float x = bandX (b.freqHz[(size_t) pr.a]);
                g.setColour (kStack);
                g.fillRect (x - 2.0f, (float) plot.getBottom() + 1, 4.0f, 7.0f);
            }
    }
    // LONG RING brackets on the band, and the RING lane: each mode's ring time.
    {
        juce::Graphics::ScopedSaveState clip (g);
        g.reduceClipRegion (plot.getX() - 48, plot.getY() - 60, plot.getWidth() + 56, ringLane.getBottom() - plot.getY() + 70);
        if (markLong)
            for (size_t k : in)
                if (longRing[k] && ! silent[k])
                {
                    const float x = bandX (b.freqHz[k]), y = yOf (level[k]);
                    g.setColour (kRing);
                    g.drawLine (x - 6, y - 12, x + 6, y - 12, 2.0f);
                    g.drawLine (x - 6, y - 15, x - 6, y - 9, 1.5f);
                    g.drawLine (x + 6, y - 15, x + 6, y - 9, 1.5f);
                }
        text ("RING", plot.getX() - 44, ringLane.getY() - 24, 60, 11.5f, label);
        for (double sec : { 0.3, 1.0, 3.0, 10.0, 30.0 })
        {
            g.setColour (juce::Colour (0xff262321));
            g.drawHorizontalLine ((int) ringY (sec), (float) plot.getX(), (float) plot.getRight());
            text (sec < 1.0 ? juce::String ("0.3 s") : juce::String ((int) sec) + " s", plot.getX() - 40, (int) ringY (sec) - 10, 34, 10.5f, secondary,
                  juce::Justification::centredRight);
        }
        for (size_t k : in)
        {
            const float x = bandX (b.freqHz[k]), y = ringY (ringS[k]);
            const bool faint = level[k] <= top - 24.0;
            const bool lng = markLong && longRing[k] && ! silent[k];
            if ((int) k == selected || isPicked ((int) k))
            {
                g.setColour (juce::Colour (0x38f6e8c8));
                g.fillEllipse (x - 7.0f, y - 7.0f, 14.0f, 14.0f);
            }
            g.setColour ((int) k == selected || isPicked ((int) k) ? juce::Colours::white
                         : silent[k]         ? juce::Colour (0xff8b7a62).withAlpha (0.5f)
                         : lng               ? kRing
                                             : juce::Colour (0xffc9a66b).withAlpha (faint ? 0.3f : 0.85f));
            g.fillEllipse (x - 2.5f, y - 2.5f, 5.0f, 5.0f);
            if (lng)
                text ("x" + juce::String (ringRatio[k], 1), (int) x + 5, (int) y - 16, 40, 10.5f, kRing);
        }
        if (dragKind != 0 && dragMode >= 0 && dragMode < (int) n && dragText.isNotEmpty())
        {
            const float x = bandX (b.freqHz[(size_t) dragMode]);
            const float y = dragKind == 1 ? yOf (level[(size_t) dragMode]) : ringY (ringS[(size_t) dragMode]);
            const int w = (int) look.font (12.5f).getStringWidthFloat (dragText) + 14;
            const int bx = juce::jlimit (plot.getX(), plot.getRight() - w, (int) x + 10);
            g.setColour (popup);
            g.fillRect (bx, (int) y - 11, w, 20);
            g.setColour (boxOutline);
            g.drawRect (bx, (int) y - 11, w, 20);
            text (dragText, bx + 7, (int) y - 11, w, 12.5f, label);
        }
    }
    text ("drag across the band to choose a range; drag a dot up or down to change it", soloRangeButton.getRight() + 12, soloRangeButton.getY() + 3, 440, 12.5f, secondary);

    // MODE panel.
    g.setColour (divider);
    g.drawVerticalLine (panel.getX() - 10, (float) bandArea.getY(), (float) mutedRow.getY());
    const int px = panel.getX();
    int y = panel.getY() + 8;
    text ("MODE", px, y, 100, 14.5f, label);
    y += 26;
    if (selected >= 0)
    {
        const ModeEdit* e = editOf (selected);
        const int box = panel.getWidth() - 80;
        auto value = [&] (const juce::String& name, const juce::String& v, int yy, bool full) {
            text (name, px, yy, 200, 13.5f, secondary);
            auto r = juce::Rectangle<int> (px, yy + 20, full ? panel.getWidth() : box, 24);
            g.setColour (popup);
            g.fillRect (r);
            g.setColour (rowOutline);
            g.drawRect (r);
            text (v, r.getX() + 8, r.getY() + 2, r.getWidth() - 10, 14.0f, label);
        };
        if (picked.size() > 1)
        {
            double lo = 1e9, hi = 0.0;
            for (int k : picked)
            {
                lo = std::min (lo, b.freqHz[(size_t) k]);
                hi = std::max (hi, b.freqHz[(size_t) k]);
            }
            value (juce::String ((int) picked.size()) + " modes picked", juce::String (lo, 1) + " - " + juce::String (hi, 1) + " Hz", y, true);
            value ("Level", "each its own: - / + moves all", y + 50, false);
            value ("Ring", "each its own: - / + moves all", y + 100, false);
            text ("Shift-click adds or takes out a mode.", px, y + 154, panel.getWidth(), 12.5f, secondary);
            text ("Last picked: " + juce::String (b.freqHz[(size_t) selected], 1) + " Hz, ring " + juce::String (ringS[(size_t) selected], 2) + " s", px, y + 176,
                  panel.getWidth(), 13.5f, label);
        }
        else
        {
        value ("Frequency", juce::String (b.freqHz[(size_t) selected], 1) + " Hz", y, true);
        // Level: the mode's own level edit only (what Level -/+ and a drag in the band change, saved and played);
        // 0.0 dB is the preset's. What is heard of it, in the view chosen, is the read-only line under Ring.
        const float editDb = e != nullptr ? e->gainDb : 0.0f;
        value ("Level", (editDb > 0.0f ? "+" : "") + juce::String (editDb, 1) + " dB" + (editDb == 0.0f ? juce::String ("  (preset's)") : juce::String()), y + 50, false);
        std::vector<double> t60 (n);
        tunedT60 (tuning.cymbal, b.pythonT60S.data(), b.freqHz.data(), b.numModes, t60.data());
        value ("Ring", juce::String (t60[(size_t) selected], 2) + " s" + (e != nullptr && e->ring != 1.0f ? "  (x" + juce::String (e->ring, 2) + ")" : juce::String()), y + 100, false);
        int yy = y + 154;
        text ("Heard", px, yy, 200, 13.5f, secondary);
        text (silent[(size_t) selected] ? juce::String ("nothing: muted")
                                        : juce::String (level[(size_t) selected] - topLevel, 1) + " dB " + (inTail ? "in the tail" : "at the hit") + ", against the loudest mode",
              px, yy + 18, panel.getWidth(), 14.0f, label);
        yy += 44;
        text ("Stands out", px, yy, 200, 13.5f, secondary);
        text (juce::String ((int) std::lround (share[(size_t) selected] * 100.0)) + " % of what you hear around it", px, yy + 18, panel.getWidth(), 14.0f, stands[(size_t) selected] ? kOrange : label);
        yy += 44;
        text ("Beats with", px, yy, 200, 13.5f, secondary);
        yy += 18;
        int shown = 0;
        for (const auto& pr : beats)
            if (pr.a == selected || pr.b == selected)
            {
                const int o = pr.a == selected ? pr.b : pr.a;
                text (juce::String (b.freqHz[(size_t) o], 1) + " Hz  .  " + juce::String (juce::roundToInt (std::abs (b.freqHz[(size_t) o] - b.freqHz[(size_t) selected]))) + " Hz apart", px, yy, panel.getWidth(), 14.0f, kBeat);
                yy += 18;
                ++shown;
            }
        if (shown == 0)
            text ("none", px, yy, 200, 14.0f, secondary);
        }
    }
    else
        text ("click a mode in the band", px, y, panel.getWidth(), 13.5f, secondary);

    // Edits and the audition.
    g.setColour (divider);
    g.drawHorizontalLine (mutedRow.getY(), (float) getX(), (float) getRight());
    text ("EDITED  .  " + juce::String (tuning.cymbal.modeEditCount) + (tuning.cymbal.modeEditCount == 1 ? " mode" : " modes")
              + (tuning.cymbal.mutedRangeCount > 0 ? "  .  " + juce::String (tuning.cymbal.mutedRangeCount) + (tuning.cymbal.mutedRangeCount == 1 ? " range muted" : " ranges muted") : juce::String()), mutedRow.getX(), mutedRow.getY() + 4, 240, 14.5f, label);
    chips.clear();
    int x = mutedRow.getX();
    const int chipY = mutedRow.getY() + 26;
    if (audition != Audition::none)
    {
        const juce::String s = (audition == Audition::sweep ? "SWEEP  " : "SOLO  ") + juce::String (juce::roundToInt (tuning.cymbal.auditionLoHz)) + "-" + juce::String (juce::roundToInt (tuning.cymbal.auditionHiHz)) + " Hz  (while on)";
        const int w = (int) look.font (13.5f).getStringWidthFloat (s) + 20;
        g.setColour (popup);
        g.fillRect (x, chipY, w, 24);
        g.setColour (kOrange);
        g.drawRect (x, chipY, w, 24);
        text (s, x + 10, chipY + 2, w, 13.5f, kOrange);
        x += w + 10;
    }
    for (int e = 0; e < tuning.cymbal.mutedRangeCount; ++e)
    {
        const MutedRange& m = tuning.cymbal.mutedRanges[(size_t) e];
        const juce::String s = juce::String (juce::roundToInt (m.loHz)) + "-" + juce::String (juce::roundToInt (m.hiHz)) + " Hz muted   x";
        const int w = (int) look.font (13.5f).getStringWidthFloat (s) + 20;
        if (x + w > resetAllButton.getX() - 10)
            break;
        g.setColour (popup);
        g.fillRect (x, chipY, w, 24);
        g.setColour (kStack.withAlpha (0.8f));
        g.drawRect (x, chipY, w, 24);
        text (s, x + 10, chipY + 2, w, 13.5f, label);
        chips.push_back ({ { x, chipY, w, 24 }, -1 - e }); // a range: click to unmute it
        x += w + 10;
    }
    for (int e = 0; e < tuning.cymbal.modeEditCount; ++e)
    {
        const ModeEdit& m = tuning.cymbal.modeEdits[(size_t) e];
        const juce::String s = juce::String (m.hz, 1) + " Hz  " + (m.muted ? juce::String ("muted") : (m.gainDb != 0.0f ? juce::String (m.gainDb, 1) + " dB " : juce::String()) + (m.ring != 1.0f ? "x" + juce::String (m.ring, 2) : juce::String()));
        const int w = (int) look.font (13.5f).getStringWidthFloat (s) + 20;
        if (x + w > resetAllButton.getX() - 10)
        {
            text ("+ " + juce::String (tuning.cymbal.modeEditCount - e) + " more", x, chipY + 2, 90, 13.5f, secondary);
            break;
        }
        g.setColour (popup);
        g.fillRect (x, chipY, w, 24);
        g.setColour (rowOutline);
        g.drawRect (x, chipY, w, 24);
        text (s, x + 10, chipY + 2, w, 13.5f, label);
        chips.push_back ({ { x, chipY, w, 24 }, m.mode });
        x += w + 10;
    }
    const juce::StringArray lines {
        "Find a tone: SWEEP on, keep playing and step the window with < > until the tone goes; narrow the width, OPEN BAND, then MUTE or lower that mode.",
        "Or drag across ALL MODES (any span) or across the band, then MUTE RANGE (kept) or SOLO RANGE (while on). Click a mode chip to show it, a range chip to unmute it.",
        "Orange: modes carrying more than a tenth of what the ear hears around their pitch (IN THE TAIL: 1.75 s after a hit at \"Hit at\"; estimated from the data).",
        "Arcs: pairs that beat.  Red: one pitch.  Silver: rings over 1.5x its neighbours.  Drag a dot: level or ring (Option: fine); Shift-click picks more; double-click resets."
    };
    for (int i = 0; i < lines.size() && help.getHeight() > 0; ++i)
        text (lines[i], help.getX(), help.getY() + 2 + i * 20, help.getWidth(), 13.0f, secondary);
}

void ModesView::mouseDown (const juce::MouseEvent& e)
{
    const auto pos = e.position;
    dragging = false;
    pressDone = false;
    dragOnStrip = strip.expanded (0, 8).contains (pos.toInt());
    dragFrom = pos.x;
    for (const auto& c : chips)
        if (c.first.contains (pos.toInt()))
        {
            if (c.second < 0)
            {
                unmuteRange (-1 - c.second);
                return;
            }
            openBand (band[(size_t) c.second]);
            selectMode (c.second);
            dragOnStrip = false;
            return;
        }
    // A mode's dot: its level (band) or its ring time (RING lane), dragged up or down.
    int k = dotAt (pos, false), kind = 1;
    if (k < 0)
    {
        k = dotAt (pos, true);
        kind = 2;
    }
    if (k >= 0 && e.mods.isShiftDown())
    {
        // Shift-click: the mode added to the picked ones, or taken out.
        if (isPicked (k))
        {
            picked.erase (std::find (picked.begin(), picked.end(), k));
            if (selected == k)
                selected = picked.empty() ? -1 : picked.back();
        }
        else
        {
            if (picked.empty() && selected >= 0)
                picked.push_back (selected);
            picked.push_back (k);
            selected = k;
        }
        pressDone = true;
        layoutButtons();
        repaint();
        return;
    }
    if (k >= 0)
    {
        if (! isPicked (k))
            selectMode (k);
        else
            selected = k;
        dragTop = bandTop();
        dragKind = kind;
        dragMode = k;
        dragStartY = pos.y;
        dragModes = picked;
        dragStartValues.clear();
        for (int d : dragModes)
        {
            const ModeEdit* m = editOf (d);
            dragStartValues.push_back (kind == 1 ? (m != nullptr ? m->gainDb : 0.0f) : (m != nullptr ? m->ring : 1.0f));
        }
        dragStartValue = kind == 1 ? (editOf (k) != nullptr ? editOf (k)->gainDb : 0.0f) : (editOf (k) != nullptr ? editOf (k)->ring : 1.0f);
        dragText = {};
        selLo = selHi = 0.0;
        layoutButtons();
    }
}

void ModesView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragKind != 0)
    {
        const bool fineKey = e.mods.isAltDown(); // Option on the Mac: a quarter as far
        const float fine = fineKey ? 0.25f : 1.0f;
        const juce::String many = dragModes.size() > 1 ? juce::String ((int) dragModes.size()) + " modes  " : juce::String();
        const float dy = dragStartY - e.position.y; // up: more
        if (dragKind == 1)
        {
            // Level: the band's dB scale under the mouse, in 0.5 dB steps (0.1 with Shift).
            const float dbPerPx = (float) (kPlotDb + 8.0) / (float) std::max (plot.getHeight(), 1);
            const float snap = fineKey ? 0.1f : 0.5f;
            const float delta = std::round (dy * dbPerPx * fine / snap) * snap; // every picked mode moves by the same dB
            editMany (dragModes, [this, delta] (ModeEdit& m, size_t i) { m.gainDb = juce::jlimit (-60.0f, 24.0f, dragStartValues[i] + delta); });
            const float db = juce::jlimit (-60.0f, 24.0f, dragStartValue + delta);
            dragText = dragModes.size() > 1 ? many + (delta > 0.0f ? "+" : "") + juce::String (delta, 1) + " dB"
                                            : (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
        }
        else
        {
            // Ring time: the RING lane's log scale under the mouse.
            const double f = std::exp ((double) (dy * fine) / std::max (ringLane.getHeight(), 1) * std::log (kRingHi / kRingLo));
            // Every picked mode's ring times the same factor.
            editMany (dragModes, [this, f] (ModeEdit& m, size_t i) {
                m.ring = juce::jlimit (0.05f, 8.0f, (float) (std::round (dragStartValues[i] * f * 10000.0) / 10000.0));
            });
            const float r = juce::jlimit (0.05f, 8.0f, (float) (std::round (dragStartValue * f * 10000.0) / 10000.0));
            dragText = dragModes.size() > 1 ? many + "ring x" + juce::String (f, 2)
                                            : juce::String (ringS[(size_t) dragMode], 2) + " s  (x" + juce::String (r, 2) + ")";
        }
        repaint();
        return;
    }
    const bool onPlot = plot.expanded (0, 20).contains (e.getMouseDownPosition());
    if (! dragOnStrip && ! onPlot)
        return;
    if (std::abs (e.position.x - dragFrom) < 4.0f && ! dragging)
        return;
    dragging = true;
    const double a = dragOnStrip ? stripHz (dragFrom) : bandHz (dragFrom), z = dragOnStrip ? stripHz (e.position.x) : bandHz (e.position.x);
    selLo = std::min (a, z);
    selHi = std::max (a, z);
    layoutButtons();
    repaint();
}

void ModesView::mouseUp (const juce::MouseEvent& e)
{
    if (dragKind != 0)
    {
        // A click on a picked dot without moving it: that mode alone is chosen.
        const bool moved = dragText.isNotEmpty();
        const int clicked = dragMode;
        dragKind = 0;
        dragMode = -1;
        dragText = {};
        dragModes.clear();
        if (! moved && picked.size() > 1)
            selectMode (clicked);
        refresh();
        return;
    }
    if (pressDone)
        return;
    if (dragging && ! dragOnStrip && selHi > selLo && bake != nullptr && ! level.empty())
    {
        // A range dragged across the band: its modes picked, to drag or change together (the range stays for MUTE RANGE).
        picked.clear();
        for (size_t k = 0; k < level.size(); ++k)
            if (band[k] == openedBand && level[k] > -299.0 && bake->freqHz[k] >= selLo && bake->freqHz[k] <= selHi)
                picked.push_back ((int) k);
        selected = picked.empty() ? -1 : picked.front();
        layoutButtons();
        repaint();
        return;
    }
    if (dragging || bake == nullptr || level.empty())
        return;
    const auto pos = e.position;
    if (dragOnStrip)
    {
        openBand (excitationBand (stripHz (pos.x)));
        selLo = selHi = 0.0;
        layoutButtons();
        return;
    }
    if (plot.expanded (6, 20).contains (pos.toInt()))
    {
        // The nearest mode of the band to the click (within 8 px across).
        int best = -1;
        float bestD = 8.0f;
        for (size_t k = 0; k < level.size(); ++k)
            if (band[k] == openedBand && level[k] > -299.0)
            {
                const float d = std::abs (bandX (bake->freqHz[k]) - pos.x);
                if (d < bestD)
                {
                    bestD = d;
                    best = (int) k;
                }
            }
        selLo = selHi = 0.0;
        selectMode (best);
    }
}

void ModesView::mouseDoubleClick (const juce::MouseEvent& e)
{
    // A dot double-clicked: that value back to the preset's (level in the band, ring time in the RING lane).
    if (const int k = dotAt (e.position, false); k >= 0)
        edit (k, [] (ModeEdit& m) { m.gainDb = 0.0f; });
    else if (const int r = dotAt (e.position, true); r >= 0)
        edit (r, [] (ModeEdit& m) { m.ring = 1.0f; });
}

void ModesView::mouseMove (const juce::MouseEvent& e)
{
    const bool overDot = dotAt (e.position, false) >= 0 || dotAt (e.position, true) >= 0;
    setMouseCursor (overDot ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
}

} // namespace cymbalis::tuning
