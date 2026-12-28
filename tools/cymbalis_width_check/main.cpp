// cymbalis_width_check: WIDTH, the cymbal's stereo image before Pan (docs/UI_SPEC.md section 9, "WIDTH"), on the
// processor itself, in memory. Two processors play the same strikes, one at 100 % (the reference) and one at the
// width under test, block by block; the test's output is checked against the reference's, sample by sample:
//   - 0 %, 50 %, 160 %, 200 %: the middle (L + R) / 2 the reference's, the side (L - R) / 2 the reference's times the
//     width (within 1e-7); at 0 % the two channels equal at every sample;
//   - 100 %: the same bits as the reference (the stage does nothing);
//   - a move from 100 % to 0 % while it plays: smoothed (no channel jumps more than the reference's largest step
//     plus 10 %), and from 20 ms after it the two channels equal;
//   - the session: a width saved (width="1.60") comes back in a new processor; 100 % saves none; a session without
//     one loads at 100 %.
// On 20" MEDIUM NOVA RIDE and 14" HI HATS at 48 kHz, 512-sample blocks. Exit status 1 on a failure. CI runs it on
// every build.
#include "PluginProcessor.h"

#include <juce_audio_processors/juce_audio_processors.h>

#include <cmath>
#include <cstdio>
#include <memory>

namespace
{
int failures = 0;

void check (bool ok, const juce::String& what)
{
    std::printf ("  %s %s\n", ok ? "ok  " : "FAIL", what.toRawUTF8());
    if (! ok)
        ++failures;
}

constexpr double kRate = 48000.0;
constexpr int kBlock = 512;

std::unique_ptr<CymbalisProcessor> make (int preset)
{
    auto p = std::make_unique<CymbalisProcessor>();
    p->setPreset (preset);
    p->setPlayConfigDetails (0, 2, kRate, kBlock);
    p->prepareToPlay (kRate, kBlock); // builds the preset at once
    return p;
}

// The playing: the first three rows' notes at velocities 60 .. 127, 0.25 s apart, for `blocks` blocks.
juce::MidiBuffer strikes (CymbalisProcessor& p, int block)
{
    juce::MidiBuffer midi;
    const int every = (int) (0.25 * kRate);
    const int from = block * kBlock, to = from + kBlock;
    for (int at = (from + every - 1) / every * every; at < to; at += every)
    {
        const int k = at / every;
        midi.addEvent (juce::MidiMessage::noteOn (p.midiChannel(), p.slotNote (k % 3), (juce::uint8) (60 + (k * 23) % 68)), at - from);
    }
    return midi;
}

struct Result
{
    double midErr = 0.0, sideErr = 0.0, maxStep[2] = { 0.0, 0.0 }, refStep = 0.0;
    bool sameBits = true, equalAfter = true;
    float peak = 0.0f;
};

// Plays both for `blocks` blocks; `change` (if any) sets the test's width before block `at`.
Result play (CymbalisProcessor& test, CymbalisProcessor& ref, float w, int blocks, int at = -1, float to = 1.0f)
{
    Result r;
    juce::AudioBuffer<float> bt (2, kBlock), br (2, kBlock);
    float lastT[2] = { 0.0f, 0.0f }, lastR[2] = { 0.0f, 0.0f };
    const int settled = at >= 0 ? at * kBlock + (int) (0.02 * kRate) + 1 : -1;
    for (int b = 0; b < blocks; ++b)
    {
        if (b == at)
        {
            test.setPanWidth (to);
            w = to;
        }
        auto mt = strikes (test, b), mr = strikes (ref, b);
        bt.clear();
        br.clear();
        test.processBlock (bt, mt);
        ref.processBlock (br, mr);
        for (int i = 0; i < kBlock; ++i)
        {
            const float tl = bt.getSample (0, i), tr = bt.getSample (1, i), rl = br.getSample (0, i), rr = br.getSample (1, i);
            r.peak = std::max (r.peak, std::max (std::abs (rl), std::abs (rr)));
            r.sameBits = r.sameBits && std::memcmp (&tl, &rl, sizeof (float)) == 0 && std::memcmp (&tr, &rr, sizeof (float)) == 0;
            if (at < 0)
            {
                r.midErr = std::max (r.midErr, std::abs (0.5 * ((double) tl + tr) - 0.5 * ((double) rl + rr)));
                r.sideErr = std::max (r.sideErr, std::abs (0.5 * ((double) tl - tr) - w * 0.5 * ((double) rl - rr)));
            }
            if (settled >= 0 && b * kBlock + i >= settled)
                r.equalAfter = r.equalAfter && juce::exactlyEqual (tl, tr);
            const float t[2] = { tl, tr }, rf[2] = { rl, rr };
            for (int c = 0; c < 2; ++c)
            {
                r.maxStep[c] = std::max (r.maxStep[c], (double) std::abs (t[c] - lastT[c]));
                r.refStep = std::max (r.refStep, (double) std::abs (rf[c] - lastR[c]));
                lastT[c] = t[c];
                lastR[c] = rf[c];
            }
        }
    }
    return r;
}

juce::String savedWidth (CymbalisProcessor& p)
{
    juce::MemoryBlock state;
    p.getStateInformation (state);
    auto xml = juce::AudioProcessor::getXmlFromBinary (state.getData(), (int) state.getSize());
    const auto* session = xml != nullptr ? xml->getChildByName ("Session") : nullptr;
    return session != nullptr ? session->getStringAttribute ("width") : juce::String ("(no session)");
}

void checkPreset (int preset)
{
    std::printf ("%s\n", cymbalis::kPresets[(size_t) preset].name);
    const int blocks = (int) (2.0 * kRate / kBlock);
    for (const float w : { 0.0f, 0.5f, 1.0f, 1.6f, 2.0f })
    {
        auto ref = make (preset);
        auto test = make (preset);
        test->setPanWidth (w);
        test->prepareToPlay (kRate, kBlock); // the width taken at once
        const auto r = play (*test, *ref, w, blocks);
        const juce::String pct = juce::String (juce::roundToInt (w * 100.0f)) + " %";
        if (juce::exactlyEqual (w, 1.0f))
            check (r.sameBits && r.peak > 1.0e-4f, "WIDTH 100 %: the same bits as the reference (peak " + juce::String (r.peak, 3) + ")");
        else
        {
            check (r.peak > 1.0e-4f && r.midErr < 1.0e-7 && r.sideErr < 1.0e-7,
                   "WIDTH " + pct + ": the middle the reference's (" + juce::String (r.midErr, 10) + "), the side times "
                       + juce::String (w, 2) + " (" + juce::String (r.sideErr, 10) + ")");
        }
        if (juce::exactlyEqual (w, 0.0f))
        {
            auto ref2 = make (preset);
            auto test2 = make (preset);
            const auto m = play (*test2, *ref2, 1.0f, blocks, blocks / 2, 0.0f);
            check (m.equalAfter, "WIDTH 100 % -> 0 % while it plays: the channels equal from 20 ms after");
            const double step = std::max (m.maxStep[0], m.maxStep[1]);
            check (step <= m.refStep * 1.1, "... smoothed: the largest step " + juce::String (step, 4) + ", the reference's "
                                                + juce::String (m.refStep, 4));
        }
    }
}

void checkSession()
{
    std::printf ("the session\n");
    CymbalisProcessor a;
    check (savedWidth (a).isEmpty(), "a new processor at 100 % saves no width");
    a.setPanWidth (1.6f);
    check (savedWidth (a) == "1.60", "WIDTH 160 % saves width=\"" + savedWidth (a) + "\"");
    juce::MemoryBlock state;
    a.getStateInformation (state);
    CymbalisProcessor b;
    b.setStateInformation (state.getData(), (int) state.getSize());
    check (juce::exactlyEqual (b.panWidth(), 1.6f), "it comes back in a new processor: " + juce::String (b.panWidth(), 2));
    CymbalisProcessor fresh;
    juce::MemoryBlock plain;
    fresh.getStateInformation (plain);
    b.setStateInformation (plain.getData(), (int) plain.getSize());
    check (juce::exactlyEqual (b.panWidth(), 1.0f), "a session without a width loads at 100 %");
    b.setPanWidth (3.0f);
    const float high = b.panWidth();
    b.setPanWidth (-1.0f);
    check (juce::exactlyEqual (high, 2.0f) && juce::exactlyEqual (b.panWidth(), 0.0f), "WIDTH is kept within 0 .. 200 %");
}
} // namespace

int main()
{
    juce::ScopedJuceInitialiser_GUI juce;
    int hats = -1;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (cymbalis::kPresets[(size_t) k].pedal)
            hats = k;
    checkPreset (0);
    if (hats >= 0)
        checkPreset (hats);
    checkSession();
    std::printf (failures == 0 ? "width check: every check passed\n" : "width check: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
