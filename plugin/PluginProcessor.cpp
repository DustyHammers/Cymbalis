#include "PluginProcessor.h"
#include "PackedBake.h"
#include "PluginEditor.h"

#include <BinaryData.h>

#include <cmath>

namespace
{
constexpr double kVelocityFloor = 100.0 / 127.0; // vf in UI_SPEC section 9
constexpr double kPresetFadeSeconds = 0.03;      // a ringing preset fades out over this after a switch
constexpr int kFadeChunk = 1024;                 // samples of the fading preset rendered at a time

const char* findResource (const char* originalFilename, int& size)
{
    for (int i = 0; i < BinaryData::namedResourceListSize; ++i)
        if (juce::String (BinaryData::originalFilenames[i]) == originalFilename)
            return BinaryData::getNamedResource (BinaryData::namedResourceList[i], size);
    size = 0;
    return nullptr;
}

juce::String percentText (float v) { return juce::String (juce::roundToInt (v * 100.0f)) + "%"; }

const juce::String middleDot = juce::String::fromUTF8 ("\xc2\xb7");

// Pan (UI_SPEC section 9): each input channel is placed at a position and panned at constant
// power, the left one at -1 + 2 max(p, 0), the right one at 1 + 2 min(p, 0). A channel at
// `pos` goes to the left output with cos((pos + 1) pi/4) and to the right with
// sin((pos + 1) pi/4), written as sines so that the ends are exactly 0 and 1. Gains: L to
// left, R to left, L to right, R to right.
void panGains (float p, float (&g)[4]) noexcept
{
    constexpr double quarterPi = 0.78539816339744831;
    const double posL = p > 0.0f ? -1.0 + 2.0 * p : -1.0;
    const double posR = p > 0.0f ? 1.0 : 1.0 + 2.0 * p;
    g[0] = (float) std::sin ((1.0 - posL) * quarterPi);
    g[1] = (float) std::sin ((1.0 - posR) * quarterPi);
    g[2] = (float) std::sin ((1.0 + posL) * quarterPi);
    g[3] = (float) std::sin ((1.0 + posR) * quarterPi);
}

// "C" at centre, else "L 35" / "R 35".
juce::String panText (float p)
{
    const int n = juce::roundToInt (std::abs (p) * 100.0f);
    return n == 0 ? juce::String ("C") : (p < 0.0f ? "L " : "R ") + juce::String (n);
}

float panFromText (const juce::String& text)
{
    const auto s = text.trim().toUpperCase();
    const float x = s.retainCharacters ("0123456789.").getFloatValue() / 100.0f;
    if (s.startsWith ("L"))
        return -x;
    if (s.startsWith ("R"))
        return x;
    return s.startsWith ("C") ? 0.0f : s.getFloatValue() / 100.0f;
}
} // namespace

// Builds the next cymbal and frees retired ones, off the audio thread. It polls: the audio
// thread only stores atomics and never wakes it (that would lock).
class CymbalisProcessor::Loader final : public juce::Thread
{
public:
    explicit Loader (CymbalisProcessor& p) : juce::Thread ("Cymbalis loader"), owner (p) {}
    void run() override
    {
        while (! threadShouldExit())
        {
            owner.loaderTick();
            wait (10);
        }
    }

private:
    CymbalisProcessor& owner;
};

CymbalisProcessor::CymbalisProcessor()
    : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "CymbalisParameters", createParameterLayout())
{
    velocitySensitivity = apvts.getRawParameterValue (paramVelocitySensitivity);
    volumeDb = apvts.getRawParameterValue (paramVolumeDb);
    blend1 = apvts.getRawParameterValue (paramBlend1);
    blend2 = apvts.getRawParameterValue (paramBlend2);
    pan = apvts.getRawParameterValue (paramPan);
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        for (int i = 0; i < cymbalis::kNumSlots; ++i)
            setSlotNote (k, i, cymbalis::defaultNote (k, i)); // the cymbals' shared notes, and the hi-hat's own
    for (size_t k = 0; k < sticks.size(); ++k)
        for (size_t i = 0; i < (size_t) cymbalis::kNumSlots; ++i)
            sticks[k][i].store ((int) cymbalis::kPresets[k].slots[i].defaultStick);
    parsePresets();
#if CYMBALIS_TUNING
    size_t maxGains = 0;
    for (size_t k = 0; k < presets.size(); ++k)
        if (presets[k].bake != nullptr)
        {
            tunings[k] = presets[k].bake->tuning;
            maxGains = std::max (maxGains, presets[k].bake->slots.size() * (size_t) presets[k].bake->numModes);
        }
    for (auto& m : tuningBuffers)
        m.modeGains.reserve (maxGains);
#endif
    // The cymbal: one engine, loaded with the first preset. Its clock starts here and carries
    // over to every preset loaded later; each preset's strike-phase sequence starts from its
    // own seed when it is loaded.
    current = buildCymbal (0, 0.0).release();
    loader = std::make_unique<Loader> (*this);
    loader->startThread();
}

CymbalisProcessor::~CymbalisProcessor()
{
    loader->stopThread (2000);
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete fading;
    delete current;
}


// Exactly the five parameters of docs/UI_SPEC.md section 9.
juce::AudioProcessorValueTreeState::ParameterLayout CymbalisProcessor::createParameterLayout()
{
    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> params;

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { paramVelocitySensitivity, 1 }, "Velocity Sensitivity", NormalisableRange<float> (0.0f, 1.0f), 1.0f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return percentText (v); })
            .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("0123456789.-").getFloatValue() / 100.0f; })));

    // Knob curve: dB = 6 - 66 (1 - p)^2 for knob position p, so 0 dB sits at p = 0.70.
    NormalisableRange<float> volumeRange (
        -60.0f, 6.0f,
        [] (float, float, float p) { return 6.0f - 66.0f * (1.0f - p) * (1.0f - p); },
        [] (float, float, float db) { return 1.0f - std::sqrt (jlimit (0.0f, 66.0f, 6.0f - db) / 66.0f); });
    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { paramVolumeDb, 1 }, "Volume", volumeRange, 0.0f,
        AudioParameterFloatAttributes()
            .withLabel ("dB")
            .withStringFromValueFunction ([] (float v, int) {
                const float r = std::abs (v) < 0.05f ? 0.0f : v; // "+0.0 dB", never "-0.0 dB"
                return (r >= 0.0f ? "+" : "") + String (r, 1) + " dB";
            })
            .withValueFromStringFunction ([] (const String& s) { return s.retainCharacters ("0123456789.-+").getFloatValue(); })));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { paramBlend1, 1 }, "Blend Position 1", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
            const int bow = roundToInt (v * 100.0f);
            return "BELL " + String (100 - bow) + " " + middleDot + " " + String (bow) + " BOW";
        })));

    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { paramBlend2, 1 }, "Blend Position 2", NormalisableRange<float> (0.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes().withStringFromValueFunction ([] (float v, int) {
            const int edge = roundToInt (v * 100.0f);
            return "BOW " + String (100 - edge) + " " + middleDot + " " + String (edge) + " EDGE";
        })));

    // Added after the first four (version hint 2).
    params.push_back (std::make_unique<AudioParameterFloat> (
        ParameterID { paramPan, 2 }, "Pan", NormalisableRange<float> (-1.0f, 1.0f), 0.0f,
        AudioParameterFloatAttributes()
            .withStringFromValueFunction ([] (float v, int) { return panText (v); })
            .withValueFromStringFunction ([] (const String& s) { return panFromText (s); })));

    return { params.begin(), params.end() };
}

// The baked presets are compiled in and parsed here: they are data. A preset that cannot be
// loaded stays silent and the editor shows its error.
void CymbalisProcessor::parsePresets()
{
    for (size_t k = 0; k < presets.size(); ++k)
    {
        const auto& info = cymbalis::kPresets[k];
        auto& preset = presets[k];
        try
        {
            // The bake's packed form (tools/pack_bake), which unpacks to the bake's JSON tree.
            int size = 0;
            const char* data = findResource (cymbalis::packed::resourceName (info.bakeFile).toRawUTF8(), size);
            if (data == nullptr)
                throw cymbalis::BakeError (std::string ("the ") + info.name + " preset is missing from the plugin");
            auto bake = cymbalis::loadBakeFromJson (cymbalis::packed::unpack (data, (size_t) size, info.name), info.name);
            auto entryFor = [&] (const char* name, bool mayBeMissing) {
                if (*name == 0)
                    return -1; // a silent row
                const int e = bake->slotIndex (name);
                if (e < 0 && ! mayBeMissing)
                    throw cymbalis::BakeError (std::string ("the ") + info.name + " preset has no " + name + " entry");
                return e; // -1: a row its bake may lack (PresetSlot::mayBeMissing) plays nothing
            };
            for (size_t s = 0; s < preset.entry.size(); ++s)
            {
                preset.entry[s][0] = entryFor (info.slots[s].tipEntry, info.slots[s].mayBeMissing);
                preset.entry[s][1] = entryFor (info.slots[s].shoulderEntry, info.slots[s].mayBeMissing);
            }
            // Doublets: the bake with its twins built, for a cymbal with DOUBLETS above 0 (built once, here).
            if (bake->doublets.present)
                preset.twinBake = cymbalis::bakeWithTwins (*bake);
            preset.bake = std::move (bake);
        }
        catch (const std::exception& e)
        {
            preset.bake.reset();
            preset.error = juce::String (e.what());
            if (preset.error.isEmpty())
                preset.error = "unknown error";
        }
    }
}

// The engine loaded with a preset's bake, prepared at sampleRate (if known). Allocates: never
// on the audio thread.
std::unique_ptr<CymbalisProcessor::Cymbal> CymbalisProcessor::buildCymbal (int preset, double sampleRate)
{
    auto c = std::make_unique<Cymbal>();
    c->preset = preset;
    const auto& bake = presets[(size_t) preset].bake;
    if (bake == nullptr)
        return c;
    try
    {
#if CYMBALIS_TUNING
        applyTuningToNewCymbal (*c); // with the preset's current tuning values
#else
        c->twins = presets[(size_t) preset].twinBake != nullptr && cymbalis::doubletsOn (*bake, bake->tuning);
        c->engine = std::make_unique<cymbalis::FastEngine> (c->twins ? presets[(size_t) preset].twinBake : bake);
#endif
        if (sampleRate > 0.0)
            c->engine->prepare (sampleRate);
    }
    catch (const std::exception& e)
    {
        c->engine.reset();
        if (! buildFailed[(size_t) preset].load())
        {
            buildError[(size_t) preset] = juce::String (e.what());
            buildFailed[(size_t) preset].store (true);
        }
    }
    return c;
}

// Loader thread: frees the cymbal the audio thread retired, and builds the chosen preset's
// cymbal at the prepared rate when it is not the newest one.
void CymbalisProcessor::loaderTick()
{
    delete retired.exchange (nullptr);
    const juce::ScopedLock sl (buildLock);
    const double rate = preparedRate.load();
    const int target = presetTarget.load();
#if CYMBALIS_TUNING
    // A new ring length rebuilds the cymbal, like a preset switch; so does DOUBLETS leaving or reaching 0
    // everywhere (the cymbal is built with its twin lanes, or without them).
    const auto targetTuning = tuning (target);
    const bool ringChanged = target == scheduledPreset.load()
                             && (! juce::exactlyEqual (targetTuning.cymbal.ringLength, scheduledRing)
                                 || wantsTwins (target, targetTuning) != scheduledTwins);
#else
    const bool ringChanged = false;
#endif
    if (rate <= 0.0 || (target == scheduledPreset.load() && ! ringChanged))
        return;
    auto c = buildCymbal (target, rate);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    scheduledRing = c->ring;
    scheduledTwins = c->twins;
#endif
    // A cymbal still pending was never taken by the audio thread: it is ours to free.
    delete pending.exchange (c.release());
}

juce::String CymbalisProcessor::presetError() const
{
    const int k = presetIndex();
    if (presets[(size_t) k].error.isNotEmpty())
        return presets[(size_t) k].error;
    return buildFailed[(size_t) k].load() ? buildError[(size_t) k] : juce::String();
}

void CymbalisProcessor::prepareToPlay (double sampleRate, int)
{
    setLatencySamples (0);
    // The audio thread is stopped here. The cymbal ends up loaded with the chosen preset and
    // prepared at this rate. A new rate stops the ring; the same rate again keeps it. The
    // clock continues either way.
    const juce::ScopedLock sl (buildLock);
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete fading;
    fading = nullptr;
    const int target = presetTarget.load();
#if CYMBALIS_TUNING
    const auto targetTuning = tuning (target);
    const bool ringChanged = current != nullptr
                             && (! juce::exactlyEqual (current->ring, targetTuning.cymbal.ringLength)
                                 || current->twins != wantsTwins (target, targetTuning));
#else
    const bool ringChanged = false;
#endif
    if (current == nullptr || current->preset != target || ringChanged)
    {
        auto c = buildCymbal (target, sampleRate);
        if (c->engine != nullptr && current != nullptr && current->engine != nullptr)
            c->engine->continueFrom (*current->engine); // also from a cymbal never prepared: time 0
        if (c->engine != nullptr)
            c->engine->setPedal (pedalValue / 127.0, true); // the hi-hat takes the pedal where it is
        delete current;
        current = c.release();
    }
    else if (current->engine != nullptr && ! juce::exactlyEqual (current->engine->sampleRate(), sampleRate))
        current->engine->prepare (sampleRate);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    scheduledRing = current->ring;
    scheduledTwins = current->twins;
#endif
    preparedRate.store (sampleRate);

    fadeLength = std::max (1, juce::roundToInt (kPresetFadeSeconds * sampleRate));
    fadePos = 0;
    fadeLeft.assign (kFadeChunk, 0.0f);
    fadeRight.assign (kFadeChunk, 0.0f);
    gain.reset (sampleRate, 0.02);
    gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (volumeDb->load(), -1000.0f));
    panPosition.reset (sampleRate, 0.02); // as the volume
    panPosition.setCurrentAndTargetValue (pan->load());
}

void CymbalisProcessor::releaseResources() {}

bool CymbalisProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    return layouts.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void CymbalisProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    for (int ch = 2; ch < buffer.getNumChannels(); ++ch)
        buffer.clear (ch, 0, n);
    if (buffer.getNumChannels() < 2)
    {
        buffer.clear();
        return;
    }
    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);

    // Preset switch: take the cymbal the loader built, if any. It continues the engine clock
    // (its strike phases start from its preset's seed) and plays from this block on. If the old cymbal is ringing it
    // fades out alongside for kPresetFadeSeconds; then the loader frees it. While a fade or a
    // free is outstanding the next switch waits. Nothing here allocates, frees or locks.
    bool newCymbal = false;
    if (fading == nullptr && retired.load() == nullptr)
    {
        Cymbal* next = pending.load();
        if (next != nullptr && pending.compare_exchange_strong (next, nullptr))
        {
            const double rate = preparedRate.load();
            if (next->engine != nullptr && ! juce::exactlyEqual (next->engine->sampleRate(), rate))
                retired.store (next); // built for another rate: the loader frees it and builds again
            else
            {
                if (next->engine != nullptr && current != nullptr && current->engine != nullptr)
                    next->engine->continueFrom (*current->engine);
                if (next->engine != nullptr)
                    next->engine->setPedal (pedalValue / 127.0, true); // the hi-hat takes the pedal where it is
                Cymbal* old = current;
                current = next;
                newCymbal = true;
                if (old != nullptr && old->engine != nullptr && old->engine->isPrepared() && ! old->engine->isSilent()
                    && ! fadeLeft.empty())
                {
                    fading = old;
                    fadePos = 0;
                }
                else if (old != nullptr)
                    retired.store (old);
            }
        }
    }
#if CYMBALIS_TUNING
    takeTuning (newCymbal);
#else
    juce::ignoreUnused (newCymbal);
#endif
    auto* engine = current != nullptr ? current->engine.get() : nullptr;
    const bool playing = engine != nullptr && engine->isPrepared();
    // The sizzle chain: the current preset's switch, every block (a new cymbal takes it at once).
    if (engine != nullptr && engine->hasChain())
        engine->setChain (chainSwitch[(size_t) current->preset].load());

    const int ch = channel.load();
    const double sens = velocitySensitivity->load();
    const double b1 = blend1->load();
    const double b2 = blend2->load();

    const int pedal = pedalController.load();
    int pos = 0;
    for (const auto meta : midi)
    {
        // Raw bytes, so a long (sysex) event never allocates. Only note-ons with a velocity
        // above 0 on the selected channel, and the pedal CC on any channel, count; note-off,
        // sustain and the rest are ignored.
        const juce::uint8* d = meta.data;
        if (meta.numBytes < 3)
            continue;
        if ((d[0] & 0xf0) == 0xb0)
        {
            // The hi-hat pedal, on every channel (a keyboard's mod wheel sends on its own
            // channel, often 1, whatever the pads' channel is): its openness from its sample on
            // (the engine smooths it).
            if ((d[1] & 0x7f) != pedal)
                continue;
            pedalValue = d[2] & 0x7f;
            if (playing && engine->isHiHat())
            {
                const int at = juce::jlimit (0, n, meta.samplePosition);
                if (at > pos)
                {
                    engine->process (left + pos, right + pos, at - pos);
                    pos = at;
                }
                engine->setPedal (pedalValue / 127.0);
            }
            continue;
        }
        if ((d[0] & 0xf0) != 0x90 || d[2] == 0 || (d[0] & 0x0f) + 1 != ch)
            continue;
        const int note = d[1] & 0x7f;
        int learning = learnSlot.load();
        if (learning >= 0 && learnSlot.compare_exchange_strong (learning, -1))
            setSlotNote (learning, note);
        if (! playing)
            continue;
        const double vIn = (d[2] & 0x7f) / 127.0;
        const double velocity = kVelocityFloor + sens * (vIn - kVelocityFloor);
        strikeSlots (*current, note, velocity, b1, b2, left, right, pos, juce::jlimit (0, n, meta.samplePosition));
    }
    if (playing)
    {
        if (pos < n)
            engine->process (left + pos, right + pos, n - pos);
        if (engine->isHiHat())
            pedalShown.store ((float) engine->pedalOpenness()); // for the editor's hats and pedal
        chainShown.store (engine->hasChain() && engine->chainOn() ? engine->chainEnvelope() : 0.0f); // the chain's drawing
    }
    else
    {
        buffer.clear (0, n);
        chainShown.store (0.0f);
    }

    if (fading != nullptr)
    {
        int done = 0;
        while (done < n && fadePos < fadeLength)
        {
            const int m = std::min ({ n - done, (int) fadeLeft.size(), fadeLength - fadePos });
            fading->engine->process (fadeLeft.data(), fadeRight.data(), m);
            for (int i = 0; i < m; ++i)
            {
                // raised cosine from 1 to 0
                const float g = 0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) (fadePos + i) / (float) fadeLength);
                left[done + i] += g * fadeLeft[(size_t) i];
                right[done + i] += g * fadeRight[(size_t) i];
            }
            done += m;
            fadePos += m;
        }
        if (fadePos >= fadeLength)
        {
            retired.store (fading); // freed by the loader
            fading = nullptr;
        }
    }

#if CYMBALIS_TUNING
    meterBlock (left, right, n, false);
#endif
    gain.setTargetValue (juce::Decibels::decibelsToGain (volumeDb->load(), -1000.0f));
    if (gain.isSmoothing())
    {
        for (int i = 0; i < n; ++i)
        {
            const float g = gain.getNextValue();
            left[i] *= g;
            right[i] *= g;
        }
    }
    else
    {
        buffer.applyGain (0, 0, n, gain.getTargetValue());
        buffer.applyGain (1, 0, n, gain.getTargetValue());
    }

    // Pan, the last stage, smoothed like the volume. At centre it does nothing.
    panPosition.setTargetValue (pan->load());
    if (panPosition.isSmoothing() || ! juce::exactlyEqual (panPosition.getTargetValue(), 0.0f))
    {
        float g[4];
        const bool smoothing = panPosition.isSmoothing();
        if (! smoothing)
            panGains (panPosition.getTargetValue(), g);
        for (int i = 0; i < n; ++i)
        {
            if (smoothing)
                panGains (panPosition.getNextValue(), g);
            const float l = left[i], r = right[i];
            left[i] = l * g[0] + r * g[1];
            right[i] = l * g[2] + r * g[3];
        }
    }
#if CYMBALIS_TUNING
    meterBlock (left, right, n, true);
#endif
}

// Strikes every slot whose note is `note`, at sample `at` of the block, after rendering the
// block up to there. A slot plays its preset's entry for the chosen stick where the slot
// table offers a choice (StickDisplay::choice), else its fixed entry; silent slots are skipped.
void CymbalisProcessor::strikeSlots (Cymbal& c, int note, double velocity, double b1, double b2, float* left,
                                     float* right, int& pos, int at)
{
    const auto& info = cymbalis::kPresets[(size_t) c.preset];
    const auto& preset = presets[(size_t) c.preset];
    const auto& noteRow = notes[(size_t) cymbalis::noteSet (c.preset)];
    for (size_t s = 0; s < cymbalis::kSlots.size(); ++s)
    {
        if (noteRow[s].load() != note)
            continue;
        const bool choice = info.slots[s].stick == cymbalis::StickDisplay::choice;
        const int stick = choice && sticks[(size_t) c.preset][s].load() == (int) cymbalis::Stick::shoulder ? 1 : 0;
        const int entry = preset.entry[s][(size_t) stick];
        if (entry < 0)
            continue;
        if (at > pos)
        {
            c.engine->process (left + pos, right + pos, at - pos);
            pos = at;
        }
        const double position = info.blendKnobs ? cymbalis::slotPosition (cymbalis::kSlots[s], b1, b2)
                                                : cymbalis::kSlots[s].basePosition;
        c.engine->strike (entry, velocity, position);
        // Hit display: the stick as the row's box shows it, the chosen one or its fixed one.
        const auto hitStick = choice || info.slots[s].stick != cymbalis::StickDisplay::shoulder ? (cymbalis::Stick) stick
                                                                                                  : cymbalis::Stick::shoulder;
        pushHit ((int) s, hitStick, position, velocity);
#if CYMBALIS_TUNING
        startHitMeter ((int) s, entry, velocity, at);
        if (entry < cymbalis::kMaxArticulations)
        {
            const auto& peaks = c.engine->onsetPeaksMs (entry);
            for (size_t j = 0; j < peaks.size(); ++j)
                peakMs[(size_t) c.preset][(size_t) entry][j].store (peaks[j], std::memory_order_relaxed);
            peakSet[(size_t) c.preset][(size_t) entry].store (true);
        }
#endif
    }
}

// Audio thread: the hit display's only work here. One small write into the preallocated
// FIFO (two atomics, no lock, no allocation, no message); a full FIFO drops the event.
void CymbalisProcessor::pushHit (int slot, cymbalis::Stick stick, double position, double velocity) noexcept
{
    const auto scope = hitFifo.write (1);
    if (scope.blockSize1 > 0)
        hitBuffer[(size_t) scope.startIndex1] = { (std::int8_t) slot, (std::int8_t) stick, slot == cymbalis::kRimSlot, (float) position,
                                                  (float) velocity };
}

// Message thread, the editor only.
bool CymbalisProcessor::popHit (HitEvent& e) noexcept
{
    const auto scope = hitFifo.read (1);
    if (scope.blockSize1 == 0)
        return false;
    e = hitBuffer[(size_t) scope.startIndex1];
    return true;
}

void CymbalisProcessor::clearHits() noexcept
{
    HitEvent e;
    while (popHit (e)) {}
}

void CymbalisProcessor::setPreset (int index) noexcept
{
    if (index >= 0 && index < cymbalis::kNumPresets)
        presetTarget.store (index);
}

cymbalis::Stick CymbalisProcessor::shownStick (int slot) const noexcept
{
    switch (cymbalis::kPresets[(size_t) presetIndex()].slots[(size_t) slot].stick)
    {
        case cymbalis::StickDisplay::choice: return slotStick (slot);
        case cymbalis::StickDisplay::tip: return cymbalis::Stick::tip;
        case cymbalis::StickDisplay::shoulder: return cymbalis::Stick::shoulder;
        case cymbalis::StickDisplay::dash: break;
    }
    return cymbalis::Stick::none;
}

bool CymbalisProcessor::stickSelectable (int slot) const noexcept
{
    return cymbalis::kPresets[(size_t) presetIndex()].slots[(size_t) slot].stick == cymbalis::StickDisplay::choice;
}

void CymbalisProcessor::setMidiChannel (int newChannel) noexcept
{
    channel.store (juce::jlimit (1, 16, newChannel));
}

void CymbalisProcessor::setSlotNote (int preset, int slot, int note) noexcept
{
    if (preset >= 0 && preset < cymbalis::kNumPresets && slot >= 0 && slot < cymbalis::kNumSlots)
        notes[(size_t) cymbalis::noteSet (preset)][(size_t) slot].store (juce::jlimit (-1, 127, note));
}

void CymbalisProcessor::setPedalCc (int cc) noexcept
{
    pedalController.store (juce::jlimit (1, 127, cc));
}

void CymbalisProcessor::setSlotStick (int preset, int slot, cymbalis::Stick stick) noexcept
{
    if (preset >= 0 && preset < cymbalis::kNumPresets && slot >= 0 && slot < cymbalis::kNumSlots
        && cymbalis::hasStickChoice (preset, slot) && stick != cymbalis::Stick::none)
        sticks[(size_t) preset][(size_t) slot].store ((int) stick);
}

// Session key of a row's stick in a preset: NOVA RIDE keeps the keys it had before the other
// presets had a choice (stick_BELL), the others name the preset (stick_stine_flat_ride_BELL).
static juce::String stickKey (int preset, int slot)
{
    return juce::String ("stick_") + (preset == 0 ? juce::String() : juce::String (cymbalis::kPresets[(size_t) preset].id) + "_")
           + cymbalis::kSlots[(size_t) slot].label;
}

// A preset a saved session may name that the plugin no longer has, and the one in its place
// (docs/PORT_MAP.md, "Stine Flat Ride"): such a session opens on the new preset with the old
// one's sticks and notes of its own, but not its tuning, which belonged to another cymbal (its
// Tuning element names the old preset, so readTuningState passes over it).
struct FormerPreset
{
    const char* id;  // the id sessions saved
    const char* now; // the id of the preset in its place
};
constexpr FormerPreset kFormerPresets[] = { { "smoke_flat_ride", "stine_flat_ride" } };

// The former id of a preset, or nullptr.
static const char* formerId (int preset)
{
    for (const auto& f : kFormerPresets)
        if (juce::String (f.now) == cymbalis::kPresets[(size_t) preset].id)
            return f.id;
    return nullptr;
}

// A session's value for `key`, or, where it has none, for the same key under the preset's former
// id (stick_smoke_flat_ride_BOW for stick_stine_flat_ride_BOW), or `fallback`.
static juce::String sessionValue (const juce::XmlElement& session, int preset, const juce::String& key, const juce::String& fallback)
{
    if (session.hasAttribute (key))
        return session.getStringAttribute (key);
    if (const char* old = formerId (preset))
    {
        const auto oldKey = key.replace (juce::String ("_") + cymbalis::kPresets[(size_t) preset].id + "_", juce::String ("_") + old + "_");
        if (oldKey != key && session.hasAttribute (oldKey))
            return session.getStringAttribute (oldKey);
    }
    return fallback;
}

void CymbalisProcessor::setEditorSize (int w, int h) noexcept
{
    editorWidth.store (w);
    editorHeight.store (h);
}

// Session key of a row's note in a preset: the cymbals' shared notes note_BELL ..., a preset
// with notes of its own names itself (note_hihat_BOW).
static juce::String noteKey (int preset, int slot)
{
    return juce::String ("note_") + (cymbalis::kPresets[(size_t) preset].ownNotes ? juce::String (cymbalis::kPresets[(size_t) preset].id) + "_" : juce::String())
           + cymbalis::kSlots[(size_t) slot].label;
}

bool CymbalisProcessor::presetHasChain (int preset) const noexcept
{
    const auto& b = presets[(size_t) preset].bake;
    return b != nullptr && b->chain.present;
}

// The parameters, plus the session settings that are not automatable: MIDI channel, pedal CC,
// note per slot (the cymbals' and the hi-hat's), stick per slot and preset, preset, editor
// size and the editor's page (UI_SPEC section 9).
void CymbalisProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    if (xml == nullptr)
        return;
    auto* session = xml->createNewChildElement ("Session");
    session->setAttribute ("preset", cymbalis::kPresets[(size_t) presetIndex()].id);
    session->setAttribute ("midiChannel", channel.load());
    session->setAttribute ("pedalCc", pedalController.load());
    for (int i = 0; i < cymbalis::kNumSlots; ++i)
        session->setAttribute (noteKey (0, i), slotNote (0, i));
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (cymbalis::kPresets[(size_t) k].ownNotes)
            for (int i = 0; i < cymbalis::kNumSlots; ++i)
                if (cymbalis::rowPlays (k, i))
                    session->setAttribute (noteKey (k, i), slotNote (k, i));
    for (int k = 0; k < cymbalis::kNumPresets; ++k) // every preset's, whatever preset plays
        for (int i = 0; i < cymbalis::kNumSlots; ++i)
            if (cymbalis::hasStickChoice (k, i))
                session->setAttribute (stickKey (k, i), cymbalis::stickName (slotStick (k, i)));
    for (int k = 0; k < cymbalis::kNumPresets; ++k) // the sizzle chain's switch, per preset that has one: only when on
        if (presetHasChain (k) && chainOn (k))
            session->setAttribute (juce::String ("chain_") + cymbalis::kPresets[(size_t) k].id, 1);
    session->setAttribute ("editorWidth", editorWidth.load());
    session->setAttribute ("editorHeight", editorHeight.load());
#if CYMBALIS_TUNING
    session->setAttribute ("editorPage", openPage.load());
    writeTuningState (*session);
#endif
    copyXmlToBinary (*xml, destData);
}

// Safe before prepareToPlay: it only sets parameters and atomics.
void CymbalisProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    if (auto* session = xml->getChildByName ("Session"))
    {
        setMidiChannel (session->getIntAttribute ("midiChannel", cymbalis::kDefaultMidiChannel));
        setPedalCc (session->getIntAttribute ("pedalCc", cymbalis::kDefaultPedalCc));
        for (int i = 0; i < cymbalis::kNumSlots; ++i)
            setSlotNote (0, i, session->getIntAttribute (noteKey (0, i), cymbalis::defaultNote (0, i)));
        // A preset with notes of its own: its rows' notes, its defaults where the session has none.
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            if (cymbalis::kPresets[(size_t) k].ownNotes)
                for (int i = 0; i < cymbalis::kNumSlots; ++i)
                    setSlotNote (k, i, sessionValue (*session, k, noteKey (k, i), juce::String (cymbalis::defaultNote (k, i))).getIntValue());
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            for (int i = 0; i < cymbalis::kNumSlots; ++i)
                if (cymbalis::hasStickChoice (k, i))
                {
                    const auto stick = sessionValue (*session, k, stickKey (k, i),
                                                     cymbalis::stickName (cymbalis::kPresets[(size_t) k].slots[(size_t) i].defaultStick));
                    setSlotStick (k, i, stick == "TIP" ? cymbalis::Stick::tip : cymbalis::Stick::shoulder);
                }
        for (int k = 0; k < cymbalis::kNumPresets; ++k) // none in the session: off
            if (presetHasChain (k))
                setChainOn (k, session->getIntAttribute (juce::String ("chain_") + cymbalis::kPresets[(size_t) k].id, 0) != 0);
        setEditorSize (session->getIntAttribute ("editorWidth", 0), session->getIntAttribute ("editorHeight", 0));
#if CYMBALIS_TUNING
        setEditorPage (session->getIntAttribute ("editorPage", 0)); // none: the CYMBAL page
#endif
        // A preset id the plugin does not know (DARK CRASH 18", id konstan, removed on 2026-12-05)
        // and no former preset maps: the first preset. Its sticks, chain switch and tuning in the
        // session belong to no preset here and are passed over; the shared notes are kept.
        auto id = session->getStringAttribute ("preset", cymbalis::kPresets[0].id);
        for (const auto& f : kFormerPresets)
            if (id == f.id)
                id = f.now;
        int preset = 0;
        for (int k = 0; k < cymbalis::kNumPresets; ++k)
            if (id == cymbalis::kPresets[(size_t) k].id)
                preset = k;
        setPreset (preset);
#if CYMBALIS_TUNING
        readTuningState (*session);
#endif
        xml->removeChildElement (session, true);
    }
    learnSlot.store (-1);
    auto state = juce::ValueTree::fromXml (*xml);
    // A session from before the Pan parameter has no entry for it: it loads at centre (the
    // state would otherwise keep the current pan).
    if (! state.getChildWithProperty ("id", paramPan).isValid())
        state.appendChild (juce::ValueTree ("PARAM", { { "id", paramPan }, { "value", 0.0f } }), nullptr);
    apvts.replaceState (state);
}

juce::AudioProcessorEditor* CymbalisProcessor::createEditor()
{
    return new CymbalisEditor (*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new CymbalisProcessor();
}
