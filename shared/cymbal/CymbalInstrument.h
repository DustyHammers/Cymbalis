#pragma once

// The cymbal instrument: one cymbal engine (FastEngine) playing one preset of a shared PresetLibrary
// (docs/INSTRUMENT.md). Choosing a preset builds its cymbal off the audio thread, in loaderTick(),
// which the owner calls from a background thread of its own; the audio thread takes the new cymbal at
// the start of a block, without a lock, and fades the old one out over 30 ms if it rings. A block
// renders the cymbal into the owner's buffer, with strikes (a row at a velocity, at its sample) and
// the hi-hat's pedal placed at their samples.
//
// Threads: the owner drives everything. The instrument creates no thread and has nothing static or
// global: any number of instruments may share a library, each rendering on whatever thread calls it.
// One audio thread at a time runs a block (beginBlock ... endBlock); one background thread at a time
// calls loaderTick(); prepare() runs only while no block runs. Nothing on the audio thread allocates,
// frees or locks.
//
// Part of the cymbal instrument layer (shared/cymbal): plain C++, no JUCE.

#include "FastEngine.h"
#include "PresetLibrary.h"
#include "SlotTable.h"

#include <array>
#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace cymbalis
{

// One strike for a hit display (docs/UI_SPEC.md section 10).
struct HitEvent
{
    std::int8_t slot;   // row, 0..5 (kSlots)
    std::int8_t stick;  // Stick: TIP or SHOULDER, as the row's stick box shows it
    bool rim;           // a rim strike (the RIM row, kRimSlot): the hit display's rim zone
    float position;     // 0 edge, 0.5 bow, 1 bell, after the blend knobs
    float velocity;     // engine velocity, after Velocity Sensitivity
};

// The hit events, from the audio thread (the only writer) to one reader: a preallocated
// single-producer, single-consumer FIFO of 64 events, two atomic indices, no lock. When it is full,
// as when nothing reads it, a new event is dropped.
class HitFifo
{
public:
    static constexpr int capacity = 64;

    void push (const HitEvent& e) noexcept; // the audio thread
    bool pop (HitEvent& e) noexcept;        // the reader
    void clear() noexcept;                  // the reader: drops what waits

private:
    static constexpr int kSize = capacity + 1; // one place always free
    std::array<HitEvent, kSize> buffer {};
    std::atomic<int> readPos { 0 }, writePos { 0 };
};

// What the instrument reports for each strike it plays (Cymbalis's TUNING meters): its row, its bake
// entry, its engine velocity (after Velocity Sensitivity) and its sample in the block. On the audio
// thread, inside strikeRow(); the observer must not allocate, free or lock.
struct StrikeReport
{
    int row;
    int entry;
    double velocity;
    int sample;
};

class StrikeObserver
{
public:
    virtual ~StrikeObserver() = default;
    virtual void struck (const StrikeReport& report) noexcept = 0;
};

class CymbalInstrument
{
public:
    // A new instrument plays the library's first preset, built here (its engine not yet prepared).
    explicit CymbalInstrument (std::shared_ptr<const PresetLibrary> library);
    // The owner has stopped calling loaderTick() and the audio thread.
    ~CymbalInstrument();
    CymbalInstrument (const CymbalInstrument&) = delete;
    CymbalInstrument& operator= (const CymbalInstrument&) = delete;

    const PresetLibrary& library() const noexcept { return *presets; }

    // ---- any thread
    // The chosen preset (kPresets). The loader builds its cymbal; until then the last one plays.
    int presetIndex() const noexcept { return presetTarget.load(); }
    void setPreset (int index) noexcept;
    // Why a preset plays nothing: its load error (the library's), else its cymbal's build error, else
    // empty.
    std::string presetError (int preset) const;
    // The sizzle chain (docs/PORT_MAP.md, "Sizzle chain"): a switch per preset, which the cymbal of
    // that preset takes at every block. presetHasChain: whether its bake has one.
    bool presetHasChain (int preset) const noexcept { return presets->hasChain (preset); }
    bool chainOn (int preset) const noexcept;
    void setChainOn (int preset, bool on) noexcept;
    // The chain's envelope at the end of the last block (1: a full hit's drive 0.5 s after it), 0 while
    // it is off; the hi-hat's smoothed pedal openness there (0 closed to 1 open), unchanged while
    // another preset plays.
    float chainEnvelope() const noexcept { return chainShown.load(); }
    float pedalOpenness() const noexcept { return pedalShown.load(); }
    // Hit display: one event per strike (HitFifo). One reader.
    bool popHit (HitEvent& e) noexcept { return hits.pop (e); }
    void clearHits() noexcept { hits.clear(); }

    // ---- the owner's background thread (Cymbalis: its loader thread, every 10 ms)
    // Frees the cymbal the audio thread retired, and builds the chosen preset's cymbal (or, with
    // CYMBALIS_TUNING, a cymbal with a new ring length or DOUBLETS crossing 0) at the prepared rate.
    // Allocates and may take a while; never on the audio thread.
    void loaderTick();

    // ---- while no block runs (Cymbalis: prepareToPlay)
    // The cymbal is loaded with the chosen preset and prepared at this rate. A new rate stops the
    // ring; the same rate again keeps it. The engine clock continues either way. Allocates.
    void prepare (double sampleRate);
    double preparedRate() const noexcept { return rate.load(); }
    // The observer of every strike (nullptr: none). Set while no block runs.
    void setStrikeObserver (StrikeObserver* o) noexcept { observer = o; }

    // ---- the audio thread, one block at a time
    // The per-block inputs: Velocity Sensitivity (0..1) and the two Blend Position knobs (0..1).
    struct BlockInputs
    {
        double velocitySensitivity = 1.0;
        double blend1 = 0.0;
        double blend2 = 0.0;
    };
    // Starts a block of numSamples into left and right (the owner's buffer, written from sample 0):
    // takes a new cymbal if the loader built one, new tuning values, and the chain switch.
    void beginBlock (float* left, float* right, int numSamples, const BlockInputs& inputs) noexcept;
    // Whether a cymbal plays this block (built and prepared): without one, strikes and the pedal
    // do nothing and endBlock() writes silence (and the fade of a cymbal switched away from, if any).
    bool isPlaying() const noexcept { return playing; }
    // The preset of the cymbal playing this block.
    int playingPreset() const noexcept { return current != nullptr ? current->preset : -1; }
    // Strikes row `row` at incoming velocity `velocity` (0..1) at sample `sample` of the block
    // (clamped to it), after rendering the block up to there. The row plays its preset's entry for
    // the stick `chosen` where the preset offers a choice on it (StickDisplay::choice), else its
    // fixed entry; a silent row does nothing. The engine velocity follows the Velocity Sensitivity
    // law vf + s (v - vf), vf = 100/127 (docs/UI_SPEC.md section 9). Pushes a hit event and reports
    // the strike to the observer. Returns whether it struck.
    bool strikeRow (int row, Stick chosen, double velocity, int sample) noexcept;
    // The hi-hat's pedal (0 closed .. 127 open) from sample `sample` on (clamped to the block), after
    // rendering the block up to there; the engine smooths it. Kept for a cymbal that takes over (it
    // takes the pedal where it is); only the hi-hat plays it.
    void setPedal (int value, int sample) noexcept;
    // Renders the rest of the block and adds the fading cymbal, if any.
    void endBlock() noexcept;

#if CYMBALIS_TUNING
    // ---- tuning (CYMBALIS_TUNING, docs/TUNING.md), off the audio thread
    // A preset's current tuning values (its bake's until set). setTuning applies every value live,
    // through a triple buffer the audio thread reads at the start of a block; a new ring length,
    // or DOUBLETS leaving or reaching 0 everywhere, rebuilds the cymbal through the loader.
    Tuning tuning (int preset) const;
    void setTuning (int preset, const Tuning& t);
    // When each band of the last strike of a bake entry peaked (ms after the strike, -1: no energy
    // there; FastEngine::onsetPeaksMs). False until the entry has been struck.
    bool onsetPeaks (int preset, int entry, std::array<float, kExcitationBands>& out) const noexcept;
#endif

private:
    // The cymbal: the engine loaded with one preset's bake.
    struct Cymbal
    {
        int preset = 0;
        std::unique_ptr<FastEngine> engine; // null if the engine could not be built
        bool twins = false;                 // built from the twin bake (doublets)
#if CYMBALIS_TUNING
        double ring = 1.0; // ring length it was built with
#endif
    };

    std::unique_ptr<Cymbal> buildCymbal (int preset, double sampleRate);
    void renderTo (int at) noexcept; // the playing cymbal, up to sample `at` of the block

    const std::shared_ptr<const PresetLibrary> presets;

    std::array<std::atomic<bool>, kNumPresets> chainSwitch {}; // the sizzle chain, per preset
    std::atomic<float> chainShown { 0.0f };                    // its envelope (audio thread)
    std::atomic<int> presetTarget { 0 };                       // the chosen preset

    // Ownership of cymbals. The audio thread plays `current` and, for 30 ms after a switch, fades
    // out `fading`. The loader builds the next cymbal into `pending`, which the audio thread takes
    // at the start of a block, and frees what the audio thread puts in `retired`. Outside a fade
    // only one cymbal exists. prepare() (no block running) may touch all of them, under buildLock
    // against the loader.
    Cymbal* current = nullptr;
    Cymbal* fading = nullptr;
    std::atomic<Cymbal*> pending { nullptr };
    std::atomic<Cymbal*> retired { nullptr };
    std::atomic<int> scheduledPreset { 0 }; // preset of the newest cymbal (pending or current)
    std::atomic<double> rate { 0.0 };       // the prepared sample rate
    std::mutex buildLock;                   // loader and prepare() only, never the audio thread
    std::array<std::atomic<bool>, kNumPresets> buildFailed {};
    std::array<std::string, kNumPresets> buildError; // set before buildFailed

    int fadePos = 0, fadeLength = 1;
    std::vector<float> fadeLeft, fadeRight; // allocated in prepare()

    int pedalValue = 0;                     // audio thread: the pedal's last value (0 closed), for a new cymbal
    std::atomic<float> pedalShown { 0.0f }; // written by the audio thread (pedalOpenness)

    HitFifo hits;
    StrikeObserver* observer = nullptr;

    // The block being rendered (audio thread).
    float* blockLeft = nullptr;
    float* blockRight = nullptr;
    int blockSize = 0;
    int blockPos = 0; // rendered up to here
    BlockInputs inputs;
    FastEngine* engine = nullptr; // the playing cymbal's
    bool playing = false;

#if CYMBALIS_TUNING
    // Whether the preset's cymbal plays its twins with tuning t (its twin bake, doubletsOn).
    bool wantsTwins (int preset, const Tuning& t) const;
    void publishTuning (int preset, const Tuning& t); // under tuningLock
    void takeTuning (bool newCymbal) noexcept;        // audio thread
    void applyTuningToNewCymbal (Cymbal& c);          // loader / prepare()

    // Tuning state per preset, owned by the caller of setTuning; the loader reads it under the lock.
    mutable std::mutex tuningLock; // never the audio thread; taken after buildLock, never before it
    std::array<Tuning, kNumPresets> tunings {};
    double scheduledRing = 1.0;  // ring length of the newest cymbal (pending or current)
    bool scheduledTwins = false; // whether the newest cymbal has its twins (doublets)
    // Values for the audio thread, through a triple buffer (no lock, no allocation): the writer
    // fills `tuningBack` and swaps it with the middle; the audio thread takes the middle when it is
    // new.
    struct TuningMessage
    {
        int preset = -1;
        bool twins = false; // its per-mode tables are for the twin bake (doublets): only for a cymbal built from it
        Tuning tuning;
        std::vector<float> modeGains; // every slot's per-mode excitation gains, computed by the writer
        std::vector<double> velw;     // the NPZ velw table for EDGE VOICE FROM BOW (presets with NPZ edge data)
        bool velwValid = false;
        // The decay coefficients for its per-band ring lengths at the prepared rate, computed by the
        // writer when they changed (decayValid).
        FastEngine::DecaySet decay;
        bool decayValid = false;
        // Every mode's output gains for its stereo values, from the writer (gainsValid): the bake's
        // gains for the bake's own values, else computed.
        std::vector<double> gainL, gainR;
        bool gainsValid = false;
        // SPACED STEREO on: every mode's cos then sin of its half phase difference
        // (spacedStereoHalfAngles), from the writer (spacedValid).
        std::vector<double> spacedHalf;
        bool spacedValid = false;
    };
    // Per preset (writer): the decay coefficients for its latest per-band ring lengths at the
    // prepared rate, sent with every message once they differ from the bake (so a message that
    // overtakes another still carries them), and the contact force they use.
    struct WriterDecay
    {
        bool valid = false;
        bool twins = false; // computed for the twin bake (doublets)
        std::array<double, kExcitationBands> ringBand {};
        double ringLength = 0.0, rate = 0.0;
        FastEngine::DecaySet set;
        std::vector<double> force;
        int forceLen = 0;
        double forceRate = 0.0;
    };
    std::array<WriterDecay, kNumPresets> writerDecay;
    std::array<TuningMessage, 3> tuningBuffers {};
    int tuningBack = 0, tuningFront = 2; // writer's and audio thread's buffers
    std::atomic<int> tuningMiddle { 1 }; // index | kTuningNew
    static constexpr int kTuningNew = 4;

    // The last strike's band peaks per preset and entry (written by the audio thread; a reader may
    // see a mix of two strikes' values for a moment).
    std::array<std::array<std::array<std::atomic<float>, kExcitationBands>, kMaxArticulations>, kNumPresets> peakMs {};
    std::array<std::array<std::atomic<bool>, kMaxArticulations>, kNumPresets> peakSet {};
#endif
};

} // namespace cymbalis
