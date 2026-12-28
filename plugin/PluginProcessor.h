#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

#include "CymbalInstrument.h"
#if CYMBALIS_TUNING
 #include "BundleTuning.h"
#endif
#include "NoteMap.h"
#include "PresetLibrary.h"
#include "SessionState.h"
#include "SlotTable.h"

#include <array>
#include <atomic>
#include <memory>

// Cymbalis: the JUCE shell around the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): one
// cymbal (cymbalis::CymbalInstrument) playing one of the baked presets (compiled in, parsed at load into
// a cymbalis::PresetLibrary), its notes, sticks and pedal CC in a cymbalis::NoteMap. MIDI note-ons on the
// selected channel strike the slots whose notes they match, at their exact sample; on the hi-hat the
// pedal CC (on any channel) sets the openness at its sample. Choosing a preset loads its bake into the
// engine: the new engine state is built on this shell's loader thread and handed over without locks.
// Parameters: exactly the five of docs/UI_SPEC.md section 9; the preset is session state, like the MIDI
// channel and the pedal CC. Here: the parameters, the Volume and Pan stages, the MIDI parsing, the
// loader thread, the TUNING meters, the editor's size and page, and the session XML.
class CymbalisProcessor final : public juce::AudioProcessor
{
public:
    CymbalisProcessor();
    ~CymbalisProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    // ---- for the editor (message thread)
    juce::AudioProcessorValueTreeState& parameters() noexcept { return apvts; }

    // The current preset (cymbalis::kPresets), its display name and, if it failed to load,
    // why (that preset is then silent).
    int presetIndex() const noexcept { return instrument->presetIndex(); }
    void setPreset (int index) noexcept { instrument->setPreset (index); }
    juce::String presetName() const { return cymbalis::kPresets[(size_t) presetIndex()].name; }
    juce::String presetError() const;

    // What a row's stick box shows in the current preset (Stick::none: a dash) and whether
    // it opens the TIP / SHOULDER popup.
    cymbalis::Stick shownStick (int slot) const noexcept { return noteMap->shownStick (presetIndex(), slot); }
    bool stickSelectable (int slot) const noexcept { return noteMap->stickSelectable (presetIndex(), slot); }

    int midiChannel() const noexcept { return noteMap->midiChannel(); }
    void setMidiChannel (int newChannel) noexcept { noteMap->setMidiChannel (newChannel); }

    // Note of a slot in the current preset, -1 = unassigned. The cymbals share their notes; a
    // preset with notes of its own (the hi-hat) keeps its own (cymbalis::noteSet).
    int slotNote (int slot) const noexcept { return slotNote (presetIndex(), slot); }
    int slotNote (int preset, int slot) const noexcept { return noteMap->slotNote (preset, slot); }
    void setSlotNote (int slot, int note) noexcept { setSlotNote (presetIndex(), slot, note); }
    void setSlotNote (int preset, int slot, int note) noexcept { noteMap->setSlotNote (preset, slot, note); }

    // The hi-hat pedal's MIDI CC (1-127, default 1, the mod wheel), read on every MIDI channel
    // (the notes only on the selected one): its value / 127 is the hi-hat's openness, 0 closed.
    // Per instance, saved with the session; not a parameter.
    int pedalCc() const noexcept { return noteMap->pedalCc(); }
    void setPedalCc (int cc) noexcept { noteMap->setPedalCc (cc); }
    int chokeCc() const noexcept { return noteMap->chokeCc(); }
    void setChokeCc (int cc) noexcept { noteMap->setChokeCc (cc); }
    // The hi-hat's smoothed pedal openness (0 closed to 1 open, as the engine plays it) at the end
    // of the last block, for the editor's hats and pedal; unchanged while another preset plays.
    float pedalOpenness() const noexcept { return instrument->pedalOpenness(); }

    // The VELOCITY MAP (docs/VELOCITY_MAP.md): each preset's, saved with the session (velmap_<preset id>,
    // written only when not standard); not parameters. Set from the editor's window; plays from the next strike.
    cymbalis::CymbalVelocityMap velocityMap (int preset) const { return instrument->velocityMap (preset); }
    void setVelocityMap (int preset, const cymbalis::CymbalVelocityMap& m) { instrument->setVelocityMap (preset, m); }
    cymbalis::CymbalInstrument::StandardSwell standardSwell (int preset) const noexcept { return instrument->standardSwell (preset); }
    cymbalis::CymbalInstrument::StandardSwell standardSwell (int preset, int slot) const noexcept { return instrument->standardSwell (preset, slot); }

    // The sizzle chain (docs/PORT_MAP.md, "Sizzle chain"): on the presets whose bake has one
    // (20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE and 20"
    // MEDIUM NOVA RIDE), a switch per preset, kept for each and saved with the session
    // (chain_<preset id> 1, written only when on; none: off); not a parameter. It acts at once:
    // the sizzle fades in or out over 50 ms, the strikes from the next one are damped. The
    // chain's envelope at the end of the last block (1: a full hit's drive 0.5 s after it), for
    // the editor's drawing of the chain; 0 while it is off.
    bool presetHasChain (int preset) const noexcept { return instrument->presetHasChain (preset); }
    bool chainOn (int preset) const noexcept { return instrument->chainOn (preset); }
    void setChainOn (int preset, bool on) noexcept { instrument->setChainOn (preset, on); }
    float chainEnvelope() const noexcept { return instrument->chainEnvelope(); }
    // The jingle rings (docs/PORT_MAP.md, live-engine decision 45): on 14" HI HATS, 15" RAVEN HIHATS and 20" 13" 9"
    // PRIMAL STACK (its china and hats, ring 0 and 1), a switch per ring, kept for each and saved with the session
    // (jingles_<preset id>, on the stack jingles_<preset id>_<part id>, 1, written only when on; none: off); not a
    // parameter. It acts at once: the jingles fade in or out over 50 ms. Each ring's pairs' shakes at the end of the
    // last block, for the editor's drawing; 0 while it is off.
    bool presetHasJingles (int preset) const noexcept { return instrument->presetHasJingles (preset); }
    bool jinglesOn (int preset, int ring) const noexcept { return instrument->jinglesOn (preset, ring); }
    void setJinglesOn (int preset, int ring, bool on) noexcept { instrument->setJinglesOn (preset, ring, on); }
    float jingleShake (int ring, int pair) const noexcept { return instrument->jingleShake (ring, pair); }

    // The stick chosen for a slot (TIP or SHOULDER) in the current preset, where the preset
    // offers a choice on it (StickDisplay::choice). Each preset keeps its own choices. Not a
    // parameter.
    cymbalis::Stick slotStick (int slot) const noexcept { return slotStick (presetIndex(), slot); }
    cymbalis::Stick slotStick (int preset, int slot) const noexcept { return noteMap->slotStick (preset, slot); }
    void setSlotStick (int slot, cymbalis::Stick stick) noexcept { setSlotStick (presetIndex(), slot, stick); }
    void setSlotStick (int preset, int slot, cymbalis::Stick stick) noexcept { noteMap->setSlotStick (preset, slot, stick); }

    // MIDI learn: the next note-on on the selected channel is assigned to this slot.
    void startMidiLearn (int slot) noexcept { noteMap->startMidiLearn (slot); }
    void cancelMidiLearn() noexcept { noteMap->cancelMidiLearn(); }
    int midiLearnSlot() const noexcept { return noteMap->midiLearnSlot(); }

    // WIDTH (docs/UI_SPEC.md section 9, "WIDTH"; the owner, 2026-12-27): the cymbal's stereo image before Pan places it,
    // 0 (mono) .. 1 (as it plays: nothing is done) .. 2 (twice its side), in steps of 0.01. Saved with the session
    // (width, written when not 1), not a host parameter. Any thread; the audio thread smooths it over 20 ms.
    static constexpr float kDefaultWidth = 1.0f;
    float panWidth() const noexcept { return width.load(); }
    void setPanWidth (float w) noexcept;

    // Editor size saved with the session (0 x 0 = never set).
    juce::Point<int> editorSize() const noexcept { return { editorWidth.load(), editorHeight.load() }; }
    void setEditorSize (int w, int h) noexcept;

#if CYMBALIS_TUNING
    // The editor's open page, 0 CYMBAL or 1 TUNING (docs/UI_SPEC.md section 6): kept while the
    // plugin instance lives, so a new editor opens on it, and saved with the session
    // (editorPage). A lean build has no pages.
    int editorPage() const noexcept { return openPage.load(); }
    void setEditorPage (int page) noexcept { openPage.store (juce::jlimit (0, 1, page)); }
#endif

    // Hit display (docs/UI_SPEC.md section 10): one event per strike a note-on plays. The
    // audio thread only writes it into a preallocated single-producer, single-consumer FIFO
    // (cymbalis::HitFifo); when the FIFO is full, as when no editor reads it, the event is dropped.
    // The editor, the only reader, takes them on its timer.
    using HitEvent = cymbalis::HitEvent;
    static constexpr int hitFifoSize = cymbalis::HitFifo::capacity;
    bool popHit (HitEvent& e) noexcept { return instrument->popHit (e); }
    void clearHits() noexcept { instrument->clearHits(); } // the editor, when it opens: drops what waited without one

#if CYMBALIS_TUNING
    // ---- tuning code only (CYMBALIS_WITH_TUNING, docs/TUNING.md), message thread
    // The bake of a preset (null if it failed to load), its baked tuning values and the
    // current ones. setTuning applies every value live; a new ring length rebuilds the
    // cymbal through the preset-switch path.
    std::shared_ptr<const cymbalis::BakeData> presetBake (int preset) const { return library->preset (preset).bake; }
    cymbalis::Tuning tuning (int preset) const { return instrument->tuning (preset); }
    void setTuning (int preset, const cymbalis::Tuning& t) { instrument->setTuning (preset, t); }
    // The same per part of a preset made of parts (cymbalis::partCount; part 0 of any other preset
    // is the calls above). A new PITCH rebuilds that part alone.
    std::shared_ptr<const cymbalis::BakeData> presetBake (int preset, int part) const
    {
        const auto& parts = library->preset (preset).parts;
        return (size_t) part < parts.size() ? parts[(size_t) part].bake : nullptr;
    }
    cymbalis::Tuning tuning (int preset, int part) const { return instrument->tuning (preset, part); }
    void setTuning (int preset, int part, const cymbalis::Tuning& t) { instrument->setTuning (preset, part, t); }

    // Meters: the output after the Volume and Pan knobs (peak since the last read, RMS over about
    // 300 ms, clip latched until resetClip), and the last hit before the Volume knob (its row
    // and bake entry, velocity, and peak and RMS over its first 500 ms).
    struct Meters
    {
        float outPeak = 0.0f, outRms = 0.0f;
        bool clip = false;
        int hitRow = -1, hitEntry = -1;
        float hitVelocity = 0.0f, hitPeak = 0.0f, hitRms = 0.0f;
        bool hitComplete = false;
    };
    Meters readMeters() noexcept;
    void resetClip() noexcept { meterClip.store (false); }
    // When each band of the last strike of a bake entry peaked (ms after the strike, -1: no
    // energy there; FastEngine::onsetPeaksMs). False until the entry has been struck.
    bool onsetPeaks (int preset, int entry, std::array<float, cymbalis::kExcitationBands>& out) const noexcept
    {
        return instrument->onsetPeaks (preset, entry, out);
    }
    bool onsetPeaks (int preset, int part, int entry, std::array<float, cymbalis::kExcitationBands>& out) const noexcept
    {
        return instrument->onsetPeaks (preset, part, entry, out);
    }
#endif

    static constexpr const char* paramVelocitySensitivity = "velocity_sensitivity";
    static constexpr const char* paramVolumeDb = "volume_db";
    static constexpr const char* paramBlend1 = "blend_1";
    static constexpr const char* paramBlend2 = "blend_2";
    static constexpr const char* paramPan = "pan";

private:
    class Loader;

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();
    void loaderTick() { instrument->loaderTick(); } // the loader thread

    juce::AudioProcessorValueTreeState apvts;
    std::atomic<float>* velocitySensitivity = nullptr;
    std::atomic<float>* volumeDb = nullptr;
    std::atomic<float>* blend1 = nullptr;
    std::atomic<float>* blend2 = nullptr;
    std::atomic<float>* pan = nullptr;

    // The cymbal instrument layer (shared/cymbal): the presets, parsed once from the binary data; the
    // cymbal; its notes, sticks and pedal CC.
    std::shared_ptr<const cymbalis::PresetLibrary> library;
    std::unique_ptr<cymbalis::CymbalInstrument> instrument;
    std::unique_ptr<cymbalis::NoteMap> noteMap;
    // Calls the instrument's loaderTick every 10 ms: builds the next cymbal, frees retired ones.
    std::unique_ptr<Loader> loader;

    std::atomic<int> editorWidth { 0 }, editorHeight { 0 };
#if CYMBALIS_TUNING
    std::atomic<int> openPage { 0 }; // the editor's page (editorPage)
#endif

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> gain { 1.0f };
    juce::SmoothedValue<float> panPosition { 0.0f }; // linear: it runs through 0 to negative values
    std::atomic<float> width { kDefaultWidth };
    juce::SmoothedValue<float> widthAmount { kDefaultWidth }; // linear, as the pan

#if CYMBALIS_TUNING
    // Meters (written by the audio thread).
    void meterBlock (const float* left, const float* right, int n, bool afterVolume) noexcept;
    void startHitMeter (int row, int entry, double velocity, int at) noexcept;
    // Every strike the instrument plays starts the hit meter (audio thread).
    struct HitMeterStart final : cymbalis::StrikeObserver
    {
        explicit HitMeterStart (CymbalisProcessor& p) : owner (p) {}
        void struck (const cymbalis::StrikeReport& r) noexcept override { owner.startHitMeter (r.row, r.entry, r.velocity, r.sample); }
        CymbalisProcessor& owner;
    };
    HitMeterStart hitMeterStart { *this };
    std::atomic<float> meterPeak { 0.0f }, meterRms { 0.0f };
    std::atomic<bool> meterClip { false };
    double meterMs = 0.0; // mean square, smoothed (audio thread)
    std::atomic<int> hitRow { -1 }, hitEntry { -1 };
    std::atomic<float> hitVelocity { 0.0f }, hitPeakOut { 0.0f }, hitRmsOut { 0.0f };
    std::atomic<bool> hitComplete { false };
    int hitStart = 0;      // sample of the current block where the last hit began
    long hitLeft = 0;      // samples of its 500 ms still to measure
    long hitCount = 0;     // samples measured
    double hitSum = 0.0, hitMax = 0.0;
    // The tuning files in the plugin bundle (shared/cymbal_tuning/BundleTuning.h; docs/TUNING.md, "Tuning files in
    // the bundle"), read once here: each preset's tuning in a new instance and in a session without its own.
    cymbalis::bundle_tuning::Set bundleTuning;
    // The tuning of every preset that differs from its bake, as tuning files (Tuning elements), and
    // back: the session's tuning per preset (none: its bake's values).
    void writeTuningState (juce::XmlElement& session, const cymbalis::SessionState& state) const;
    static void readTuningState (const juce::XmlElement& session, const cymbalis::PresetLibrary& library, cymbalis::SessionState& state);
#endif

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (CymbalisProcessor)
};
