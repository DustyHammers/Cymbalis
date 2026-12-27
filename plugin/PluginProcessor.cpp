#include "PluginProcessor.h"
#include "PluginEditor.h"

#include "DhBundle.h"

#include <cmath>
#include <string>
#include <vector>

namespace
{
// Any object of the plugin's own code: where dhbundle looks for the bundle that holds it.
const char bundleAnchor = 0;

// The folder of the packed presets (tools/pack_bake; docs/BUILDS.md, "Packed presets in the bundle"): kept once
// in the plugin bundle's resources, Contents/Resources/presets, since 2026-12-26 (compiled into the code until
// then, once per architecture), found from the plugin's own code. A tool that compiles the processor in, not in
// a plugin bundle, reads the build's folder (CYMBALIS_TOOL_PACK_DIR, set by CMake for those tools only).
std::string packFolder()
{
#ifdef CYMBALIS_TOOL_PACK_DIR
    return CYMBALIS_TOOL_PACK_DIR;
#else
    const std::string resources = dhbundle::resourcesFolderOf (&bundleAnchor);
    return resources.empty() ? std::string() : resources + "/presets";
#endif
}

#if CYMBALIS_TUNING
// The folder of the tuning files that override the bakes (docs/TUNING.md, "Tuning files in the bundle"):
// Contents/Resources/tuning in the plugin bundle. A tool that compiles the processor in reads none (an empty folder),
// so it plays the bakes as they are.
std::string tuningFolder()
{
 #ifdef CYMBALIS_TOOL_PACK_DIR
    return {};
 #else
    const std::string resources = dhbundle::resourcesFolderOf (&bundleAnchor);
    return resources.empty() ? std::string() : resources + "/" + cymbalis::bundle_tuning::kFolderName;
 #endif
}

// Every preset's tuning file in that folder, read against the library (BundleTuning.h).
cymbalis::bundle_tuning::Set readBundleTuning (const cymbalis::PresetLibrary& library)
{
    const std::string folder = tuningFolder();
    if (folder.empty())
        return {};
    dhbundle::FileFolder files (folder);
    return cymbalis::bundle_tuning::read ([&files] (const std::string& name, std::size_t& size) { return files.find (name, size); }, library);
}
#endif

// Every preset, parsed from its packed bake in that folder. A pack that is missing (or a folder that is) leaves
// its preset silent, with its error, as a damaged one does; the others load.
std::shared_ptr<const cymbalis::PresetLibrary> loadPresets()
{
    dhbundle::FileFolder folder (packFolder());
    return cymbalis::PresetLibrary::load ([&folder] (const std::string& packName, std::size_t& size) { return folder.find (packName, size); });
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

// Builds the next cymbal and frees retired ones (the instrument's loaderTick), off the audio thread.
// It polls: the audio thread only stores atomics and never wakes it (that would lock).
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
      apvts (*this, nullptr, "CymbalisParameters", createParameterLayout()),
      // The baked presets are packed files in the plugin bundle, parsed here: they are data. A preset that
      // cannot be loaded stays silent and the editor shows its error.
      library (loadPresets()),
      // The cymbal: one engine, loaded with the first preset. Its clock starts here and carries over
      // to every preset loaded later; each preset's strike-phase sequence starts from its own seed
      // when it is loaded.
      instrument (std::make_unique<cymbalis::CymbalInstrument> (library)),
      noteMap (std::make_unique<cymbalis::NoteMap> (*instrument))
{
    velocitySensitivity = apvts.getRawParameterValue (paramVelocitySensitivity);
    volumeDb = apvts.getRawParameterValue (paramVolumeDb);
    blend1 = apvts.getRawParameterValue (paramBlend1);
    blend2 = apvts.getRawParameterValue (paramBlend2);
    pan = apvts.getRawParameterValue (paramPan);
#if CYMBALIS_TUNING
    instrument->setStrikeObserver (&hitMeterStart);
    // The bundle's tuning files: every preset with one plays its tuning from the start (a session may set its own).
    bundleTuning = readBundleTuning (*library);
    cymbalis::bundle_tuning::applyTo (bundleTuning, *instrument);
#endif
    loader = std::make_unique<Loader> (*this);
    loader->startThread();
}

CymbalisProcessor::~CymbalisProcessor()
{
    loader->stopThread (2000);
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

juce::String CymbalisProcessor::presetError() const
{
    return juce::String (instrument->presetError (presetIndex()).c_str());
}

void CymbalisProcessor::prepareToPlay (double sampleRate, int)
{
    setLatencySamples (0);
    // The audio thread is stopped here. The cymbal ends up loaded with the chosen preset and
    // prepared at this rate. A new rate stops the ring; the same rate again keeps it. The
    // clock continues either way.
    instrument->prepare (sampleRate);
    gain.reset (sampleRate, 0.02);
    gain.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (volumeDb->load(), -1000.0f));
    panPosition.reset (sampleRate, 0.02); // as the volume
    panPosition.setCurrentAndTargetValue (pan->load());
    widthAmount.reset (sampleRate, 0.02);
    widthAmount.setCurrentAndTargetValue (width.load());
}

void CymbalisProcessor::setPanWidth (float w) noexcept
{
    width.store (juce::jlimit (0.0f, 2.0f, (float) juce::roundToInt (w * 100.0f) / 100.0f));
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

    // The cymbal renders into the buffer: a preset switch, new tuning values and the sizzle chain's
    // switch are taken here, the strikes and the pedal placed at their samples, and a cymbal switched
    // away from fades out alongside for 30 ms (cymbalis::CymbalInstrument). Nothing here allocates,
    // frees or locks.
    instrument->beginBlock (left, right, n, { (double) velocitySensitivity->load(), (double) blend1->load(), (double) blend2->load() });
    noteMap->beginBlock();
    for (const auto meta : midi)
    {
        // Raw bytes, so a long (sysex) event never allocates. Only note-ons with a velocity
        // above 0 (on the selected channel: the note map), and control changes (the pedal CC on
        // any channel) count; note-off, sustain and the rest are ignored.
        const juce::uint8* d = meta.data;
        if (meta.numBytes < 3)
            continue;
        if ((d[0] & 0xf0) == 0xb0)
            noteMap->controlChange (d[1] & 0x7f, d[2] & 0x7f, meta.samplePosition);
        else if ((d[0] & 0xf0) == 0x90 && d[2] != 0)
            noteMap->noteOn ((d[0] & 0x0f) + 1, d[1] & 0x7f, d[2] & 0x7f, meta.samplePosition);
    }
    // No cymbal playing: silence, cleared through the buffer as ever (so the Volume knob's steady
    // gain below then leaves the buffer alone, a fade included).
    if (! instrument->isPlaying())
        buffer.clear (0, n);
    instrument->endBlock();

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

    // WIDTH, before Pan places the cymbal (docs/UI_SPEC.md section 9): the middle (L + R) / 2 as it is, the side
    // (L - R) / 2 times the width, smoothed like the pan. At 1 it does nothing (the same bits as before it); at 0 the
    // two channels are the same bits.
    widthAmount.setTargetValue (width.load());
    if (widthAmount.isSmoothing() || ! juce::exactlyEqual (widthAmount.getTargetValue(), kDefaultWidth))
    {
        const bool smoothing = widthAmount.isSmoothing();
        const float steady = widthAmount.getTargetValue();
        for (int i = 0; i < n; ++i)
        {
            const float w = smoothing ? widthAmount.getNextValue() : steady;
            const float mid = (left[i] + right[i]) * 0.5f, side = (left[i] - right[i]) * 0.5f * w;
            left[i] = mid + side;
            right[i] = mid - side;
        }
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

void CymbalisProcessor::setEditorSize (int w, int h) noexcept
{
    editorWidth.store (w);
    editorHeight.store (h);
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
    // The instrument's settings (cymbalis::session): preset, midiChannel, pedalCc, note_..., stick_...,
    // chain_..., in that order; then the editor's.
    const auto settings = cymbalis::session::capture (*instrument, *noteMap);
    for (const auto& a : cymbalis::session::toAttributes (settings))
        session->setAttribute (juce::Identifier (a.name.c_str()), juce::String (a.value.c_str()));
    if (! juce::exactlyEqual (width.load(), kDefaultWidth))
        session->setAttribute ("width", juce::String (width.load(), 2)); // WIDTH, only when not 100 %
    session->setAttribute ("editorWidth", editorWidth.load());
    session->setAttribute ("editorHeight", editorHeight.load());
#if CYMBALIS_TUNING
    session->setAttribute ("editorPage", openPage.load());
    writeTuningState (*session, settings);
#endif
    copyXmlToBinary (*xml, destData);
}

// Safe before prepareToPlay: it only sets parameters and atomics.
void CymbalisProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;
    // WIDTH: a session without it (from before it, or at 100 %) loads at 100 %.
    const auto* savedSession = xml->getChildByName ("Session");
    setPanWidth (savedSession != nullptr ? (float) savedSession->getDoubleAttribute ("width", kDefaultWidth) : kDefaultWidth);
    if (auto* session = xml->getChildByName ("Session"))
    {
        // The instrument's settings, with their fall-backs (cymbalis::session::fromAttributes: a
        // missing value takes its default, a former preset id its successor, an unknown preset id
        // the first preset).
        cymbalis::SessionAttributes attributes;
        attributes.reserve ((size_t) session->getNumAttributes());
        for (int i = 0; i < session->getNumAttributes(); ++i)
            attributes.push_back ({ session->getAttributeName (i).toStdString(), session->getAttributeValue (i).toStdString() });
        auto settings = cymbalis::session::fromAttributes (attributes);
#if CYMBALIS_TUNING
        readTuningState (*session, *library, settings);
        // A preset the session has no tuning for takes its bundle tuning file's, if it has one, not its bake's.
        cymbalis::bundle_tuning::fillMissing (bundleTuning, settings);
#endif
        cymbalis::session::apply (settings, *instrument, *noteMap);
        setEditorSize (session->getIntAttribute ("editorWidth", 0), session->getIntAttribute ("editorHeight", 0));
#if CYMBALIS_TUNING
        setEditorPage (session->getIntAttribute ("editorPage", 0)); // none: the CYMBAL page
#endif
        xml->removeChildElement (session, true);
    }
    noteMap->cancelMidiLearn();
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
