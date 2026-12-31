#pragma once

// The cymbal instrument: one cymbal engine (FastEngine) playing one preset of a shared PresetLibrary
// (docs/INSTRUMENT.md), or, for a preset made of parts (20" 13" 9" PRIMAL STACK; docs/PORT_MAP.md,
// live-engine decision 41), an engine per part, all rendered into the same block. Choosing a preset
// builds its cymbal (all its parts) off the audio thread, in loaderTick(), which the owner calls from a
// background thread of its own; the audio thread takes the new cymbal at the start of a block, without a
// lock, and fades the old one out over 30 ms if it rings. A block renders the cymbal into the owner's
// buffer, with strikes (a row at a velocity, at its sample) and the hi-hat's pedal placed at their
// samples; a row strikes its part's engine.
//
// Threads: the owner drives everything. The instrument creates no thread and has nothing static or
// global: any number of instruments may share a library, each rendering on whatever thread calls it.
// One audio thread at a time runs a block (beginBlock ... endBlock); one background thread at a time
// calls loaderTick(); prepare() runs only while no block runs. Nothing on the audio thread allocates,
// frees or locks.
//
// Part of the cymbal instrument layer (shared/cymbal): plain C++, no JUCE.

#include "CymbalVelocityMap.h"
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
    // For the VELOCITY MAP's window (docs/VELOCITY_MAP.md): the incoming velocity (0 .. 1; -1: not given) and
    // the share a swelling bow hit handed to the edge (0 .. 1, before HIT VARIATION; 0: none).
    float velocityIn = -1.0f;
    float share = 0.0f;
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
// entry, its engine velocity (after Velocity Sensitivity), its sample in the block and its part (0 on a
// preset with one bake; the entry is in that part's bake). On the audio thread, inside strikeRow(); the
// observer must not allocate, free or lock.
struct StrikeReport
{
    int row;
    int entry;
    double velocity;
    int sample;
    int part = 0;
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
    // The jingle rings (Jingles.h; docs/PORT_MAP.md, live-engine decision 45): a switch per ring (a preset's parts with
    // a ring, in part order: the hats' one; PRIMAL STACK's china 0 and hats 1), which its part takes at every block.
    // presetHasJingles: whether its parts carry one. jingleShake: ring `ring`'s pair `pair`'s shake at the end of the
    // last block (JingleLayer::shake), 0 while off or another preset plays.
    static constexpr int kMaxJingleRings = 2;
    bool presetHasJingles (int preset) const noexcept { return presets->hasJingles (preset); }
    bool jinglesOn (int preset, int ring) const noexcept;
    void setJinglesOn (int preset, int ring, bool on) noexcept;
    float jingleShake (int ring, int pair) const noexcept;
    float pedalOpenness() const noexcept { return pedalShown.load(); }
    // Hit display: one event per strike (HitFifo). One reader.
    bool popHit (HitEvent& e) noexcept { return hits.pop (e); }
    void clearHits() noexcept { hits.clear(); }

    // ---- the owner's background thread (Cymbalis: its loader thread, every 10 ms)
    // Frees the cymbal the audio thread retired, and builds the chosen preset's cymbal (or, with
    // CYMBALIS_TUNING, a cymbal with a new ring length or DOUBLETS crossing 0) at the prepared rate. On a
    // preset made of parts it builds only the parts whose ring length, DOUBLETS or PITCH changed; the
    // audio thread takes them into the playing cymbal, fading their old engines out, and the other parts
    // ring on. Allocates and may take a while; never on the audio thread.
    void loaderTick();

    // ---- while no block runs (Cymbalis: prepareToPlay)
    // The cymbal is loaded with the chosen preset and prepared at this rate. A new rate stops the
    // ring; the same rate again keeps it. The engine clock continues either way. Allocates.
    void prepare (double sampleRate);
    double preparedRate() const noexcept { return rate.load(); }
    // The observer of every strike (nullptr: none). Set while no block runs.
    void setStrikeObserver (StrikeObserver* o) noexcept { observer = o; }

    // ---- the audio thread, one block at a time
    // The per-block inputs: Velocity Sensitivity (0..1) and the two Blend Position knobs (0..1): BLEND
    // POSITION 1 moves the bell rows (rowPosition), BLEND POSITION 2 swells the bow rows (rowSwell).
    struct BlockInputs
    {
        double velocitySensitivity = 1.0;
        double blend1 = 0.0;
        double blend2 = 0.0;
    };
    // Starts a block of numSamples into left and right (the owner's buffer, written from sample 0):
    // takes a new cymbal (or new parts) if the loader built one, new tuning values, and the chain switch.
    void beginBlock (float* left, float* right, int numSamples, const BlockInputs& inputs) noexcept;
    // Whether a cymbal plays this block (built and prepared): without one, strikes and the pedal
    // do nothing and endBlock() writes silence (and the fade of a cymbal switched away from, if any).
    bool isPlaying() const noexcept { return playing; }
    // The preset of the cymbal playing this block.
    int playingPreset() const noexcept { return current != nullptr ? current->preset : -1; }
    // Strikes row `row` at incoming velocity `velocity` (0..1) at sample `sample` of the block
    // (clamped to it), after rendering the block up to there. The row plays its preset's entry for
    // the stick `chosen` where the preset offers a choice on it (StickDisplay::choice), else its
    // fixed entry, on its part's engine, at its position (rowPosition), a bow row with BLEND POSITION 2 as
    // its EDGE SWELL scale (rowSwell); a silent row does nothing. The
    // engine velocity follows the Velocity Sensitivity law vf + s (v - vf), vf = 100/127
    // (docs/UI_SPEC.md section 9). Pushes a hit event and reports the strike to the observer. Returns
    // whether it struck.
    bool strikeRow (int row, Stick chosen, double velocity, int sample) noexcept;
    // The hi-hat's pedal CC (127 closed .. 0 open, kPedalClosedCc; since 2026-12-28, as hi-hat controller pedals
    // and trigger modules send it; 0 closed until then) from sample `sample` on (clamped to the block), after
    // rendering the block up to there; the engine smooths it. Kept for a cymbal that takes over (it
    // takes the pedal where it is); only the hi-hat plays it.
    void setPedal (int value, int sample) noexcept;
    // The CHOKE (decision 46): the hand, from a MIDI CC (0 lifts it .. 127, its firmest) from sample `sample` on,
    // after rendering the block up to there; every part of a preset with a CHOKE row takes it (presetHasChoke).
    // Kept for the same preset's cymbal rebuilt (it takes the hand where it is); a switch to another preset clears
    // it, so a cymbal never starts choked by a CC sent for the one before (with the pedal's CC 1, say).
    void setChoke (int value, int sample) noexcept;
    int chokeValueNow() const noexcept { return chokeValue; } // audio thread, for tests
    // Renders the rest of the block and adds the fading cymbal, if any.
    void endBlock() noexcept;
    // Tests only (the stack's reference check): every round-robin strike of the playing cymbal's parts
    // plays capture k from now on (FastEngine::forceCapture; -1: they pick again). Between blocks.
    void forceCapture (int k) noexcept;
    // Tests only (the stack's reference check): the noise layer of the playing cymbal's parts off (their
    // strikes play the modes alone) or on, each part's noise stream restarted as sequence k (0: as built), so
    // that strikes on new cymbals have noise of their own (FastEngine::setStackNoise, seedStackNoise). Between
    // blocks; parts without noise ignore it.
    void testStackNoise (bool on, std::uint64_t k) noexcept;

    // ---- the VELOCITY MAP (CymbalVelocityMap.h; docs/VELOCITY_MAP.md), off the audio thread
    // Each preset's map (standard until set). setVelocityMap tidies the map and hands it to the audio thread
    // through per-velocity tables (lock-free; a strike reads one value per lane); a standard lane is skipped,
    // so a standard map plays bit for bit as before the map existed.
    CymbalVelocityMap velocityMap (int preset) const;
    void setVelocityMap (int preset, const CymbalVelocityMap& map);
    // The preset's tuned EDGE SWELL on its BOW row (amount in %, from velocity), as the standard EDGE SWELL
    // lane shows it: the bake's, then the TUNING page's (CYMBALIS_TUNING). Amount 0 where it has none.
    // standardSwell (preset, slot): the same for a bow row (slot 1 BOW, 4 BOW2; its tip's articulation), since each
    // bow row has its own EDGE SWELL lane (2026-12-27); any other row has none.
    struct StandardSwell
    {
        double amountPct = 0.0, from = 0.4;
    };
    StandardSwell standardSwell (int preset) const noexcept;
    StandardSwell standardSwell (int preset, int slot) const noexcept;

#if CYMBALIS_TUNING
    // ---- tuning (CYMBALIS_TUNING, docs/TUNING.md), off the audio thread
    // A preset's current tuning values (its bake's until set), per part: tuning (preset) and
    // setTuning (preset, t) are part 0's, the preset's only part unless it is made of parts. setTuning
    // applies every value live, through a triple buffer the audio thread reads at the start of a block (a
    // message carries every part of the preset); a new ring length, DOUBLETS leaving or reaching 0
    // everywhere, or a stack part's new PITCH rebuilds the cymbal (a stack: only those parts) through the
    // loader.
    Tuning tuning (int preset) const { return tuning (preset, 0); }
    Tuning tuning (int preset, int part) const;
    void setTuning (int preset, const Tuning& t) { setTuning (preset, 0, t); }
    void setTuning (int preset, int part, const Tuning& t);
    // When each band of the last strike of a bake entry peaked (ms after the strike, -1: no energy
    // there; FastEngine::onsetPeaksMs), of part 0, or of a part. False until the entry has been struck.
    bool onsetPeaks (int preset, int entry, std::array<float, kExcitationBands>& out) const noexcept
    {
        return onsetPeaks (preset, 0, entry, out);
    }
    bool onsetPeaks (int preset, int part, int entry, std::array<float, kExcitationBands>& out) const noexcept;
#endif

private:
    // A part of a cymbal: an engine loaded with the part's bake.
    struct Part
    {
        std::unique_ptr<FastEngine> engine; // null if the engine could not be built (or, in new parts, an unchanged part)
        bool twins = false;                 // built from the twin bake (doublets)
#if CYMBALIS_TUNING
        double ring = 1.0;  // ring length it was built with
        double pitch = 0.0; // PITCH it was built at (a stack part; 0 for any other)
#endif
    };
    // The cymbal: its parts (partCount; one for a preset with one bake), each with its engine. All are
    // built or none: a part that fails leaves the cymbal without engines. `replaces`: 0 for a whole cymbal;
    // else new parts for the playing cymbal of the same preset (bit p: part p), the others empty.
    struct Cymbal
    {
        int preset = 0;
        int numParts = 1;
        unsigned replaces = 0;
        std::array<Part, kMaxParts> parts;
        FastEngine* engine() const noexcept { return parts[0].engine.get(); }
    };
    static constexpr unsigned kAllParts = (1u << kMaxParts) - 1;

    // The cymbal of a preset with the parts in `parts` built (all: a whole cymbal), prepared at sampleRate
    // (if known).
    std::unique_ptr<Cymbal> buildCymbal (int preset, double sampleRate, unsigned parts = kAllParts);
    void buildPart (Cymbal& c, int part);
    static FastEngine* clockOf (const Cymbal* c) noexcept; // the engine whose clock a new cymbal continues
    static bool ringing (const Cymbal& c) noexcept;        // whether any of its prepared engines rings
    void renderTo (int at) noexcept;                       // the playing cymbal, up to sample `at` of the block
    void addPart (FastEngine& e, int from, int to) noexcept; // a part after the first, added into the block

    const std::shared_ptr<const PresetLibrary> presets;

    std::array<std::atomic<bool>, kNumPresets> chainSwitch {}; // the sizzle chain, per preset
    std::atomic<float> chainShown { 0.0f };                    // its envelope (audio thread)
    std::array<std::array<std::atomic<bool>, kMaxJingleRings>, kNumPresets> jingleSwitch {}; // the jingle rings, per preset and ring
    std::array<std::atomic<float>, kMaxJingleRings * JingleLayer::kPairs> jingleShown {}; // its shakes (audio thread)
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
    std::vector<float> fadeLeft, fadeRight; // allocated in prepare(); also the scratch of parts after the first

    int pedalValue = kPedalClosedCc;        // audio thread: the pedal's last CC value (127 closed), for a new cymbal
    int chokeValue = 0;                     // audio thread: the CHOKE's last CC value (0: no hand); 0 again on a switch to another preset
    void applyChoke() noexcept;             // the playing cymbal's parts to chokeValue
    double pedalOpening (int preset) const noexcept; // pedalValue through the preset's PEDAL lane, 0 .. 1

    // The VELOCITY MAP's tables, per preset (setVelocityMap writes, strikeRow and the pedal read): whether each
    // lane is standard, and its value at each whole velocity (strength 0 .. 1 as struck; the BELL 1 and BELL 2 offsets; the
    // swell share; the pedal's CC 0 .. 127).
    struct MapTables
    {
        std::array<std::atomic<bool>, kNumSlots> strengthStandard; // per row
        std::atomic<bool> bell1Flat { true }, bell2Flat { true }, pedalStandard { true };
        std::array<std::atomic<bool>, 2> swellEdited;              // per bow row (CymbalVelocityMap::swellIndex)
        std::array<std::array<std::atomic<float>, 128>, kNumSlots> strength;
        std::array<std::array<std::atomic<float>, 128>, 2> swell;
        std::array<std::atomic<float>, 128> bell1, bell2, pedal;
        PedalStrengthTables pedalStrength; // FOOT and SPLASH (the hi-hats), read by their engine (FastEngine::setPedalStrength)
    };
    std::unique_ptr<std::array<MapTables, kNumPresets>> mapTables;
    mutable std::mutex mapLock; // the maps below, message thread
    std::array<CymbalVelocityMap, kNumPresets> maps;
    std::array<std::array<std::atomic<double>, 2>, kNumPresets> swellAmount, swellFrom; // standardSwell, per bow row
    void noteSwellTuning (int preset, const Tuning& t) noexcept;
    std::atomic<float> pedalShown { 0.0f }; // written by the audio thread (pedalOpenness)

    HitFifo hits;
    StrikeObserver* observer = nullptr;

    // The block being rendered (audio thread).
    float* blockLeft = nullptr;
    float* blockRight = nullptr;
    int blockSize = 0;
    int blockPos = 0; // rendered up to here
    BlockInputs inputs;
    FastEngine* engine = nullptr; // the playing cymbal's (its part 0's)
    bool playing = false;

#if CYMBALIS_TUNING
    // Whether a part of the preset's cymbal plays its twins with tuning t (its twin bake, doubletsOn).
    bool wantsTwins (int preset, int part, const Tuning& t) const;
    // Whether a part's engine, built with this ring length, twins and PITCH, needs rebuilding for tuning t.
    bool needsRebuild (int preset, int part, double ring, bool twins, double pitch, const Tuning& t) const;
    void publishTuning (int preset);              // under tuningLock: every part of the preset
    void takeTuning (bool newCymbal) noexcept;    // audio thread
    void applyTuningToNewPart (Cymbal& c, int part); // loader / prepare()
    // A stack part's bake at a PITCH other than its library bake's (PresetLibrary::atPitch), kept per part
    // (the newest only): the loader builds it, the writer reads it for its per-mode tables. Loader and
    // prepare() only (under buildLock); takes tuningLock.
    std::shared_ptr<const BakeData> bakeAtPitch (int preset, int part, double semitones);

    // Tuning state per preset and part, owned by the caller of setTuning; the loader reads it under the lock.
    mutable std::mutex tuningLock; // never the audio thread; taken after buildLock, never before it
    std::array<std::array<Tuning, kMaxParts>, kNumPresets> tunings {};
    // Per part of the newest cymbal (pending or current, or the parts pending): the ring length it was built
    // with, whether it has its twins (doublets), and its PITCH.
    std::array<double, kMaxParts> scheduledRing {};
    std::array<bool, kMaxParts> scheduledTwins {};
    std::array<double, kMaxParts> scheduledPitch {};
    // The newest stack part bakes at another pitch (under tuningLock): per preset and part, and its pitch.
    struct Pitched
    {
        std::shared_ptr<const BakeData> bake;
        double pitch = 0.0;
    };
    std::array<std::array<Pitched, kMaxParts>, kNumPresets> pitched {};
    // Values for the audio thread, through a triple buffer (no lock, no allocation): the writer
    // fills `tuningBack` and swaps it with the middle; the audio thread takes the middle when it is
    // new.
    // A part's values (TuningMessage::parts).
    struct PartMessage
    {
        bool valid = false; // false: none for this part (no bake, or a PITCH whose bake the loader has yet to build)
        bool twins = false; // its per-mode tables are for the twin bake (doublets): only for an engine built from it
        double pitch = 0.0; // its per-mode tables are for the bake at this PITCH: only for an engine built at it
        Tuning tuning;
        std::vector<float> modeGains; // every slot's per-mode excitation gains, computed by the writer
        std::vector<double> velw;     // the NPZ velw tables for EDGE VOICE FROM BOW (presets with NPZ edge data; voiceTables)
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
    struct TuningMessage
    {
        int preset = -1;
        std::array<PartMessage, kMaxParts> parts; // every part of the preset (partCount)
    };
    // Per preset (writer): the decay coefficients for its latest per-band ring lengths at the
    // prepared rate, sent with every message once they differ from the bake (so a message that
    // overtakes another still carries them), and the contact force they use.
    struct WriterDecay
    {
        bool valid = false;
        bool twins = false; // computed for the twin bake (doublets)
        double pitch = 0.0; // computed for the bake at this PITCH (a stack part)
        std::array<double, kExcitationBands> ringBand {};
        CymbalTuning ringEdits; // the MODES view's ring edits computed for (decision 52)
        double ringLength = 0.0, rate = 0.0;
        FastEngine::DecaySet set;
        std::vector<double> force;
        int forceLen = 0;
        double forceRate = 0.0;
    };
    std::array<std::array<WriterDecay, kMaxParts>, kNumPresets> writerDecay;
    std::array<TuningMessage, 3> tuningBuffers {};
    int tuningBack = 0, tuningFront = 2; // writer's and audio thread's buffers
    std::atomic<int> tuningMiddle { 1 }; // index | kTuningNew
    static constexpr int kTuningNew = 4;

    // The last strike's band peaks per preset, part and entry (written by the audio thread; a reader may
    // see a mix of two strikes' values for a moment).
    using PeakBands = std::array<std::atomic<float>, kExcitationBands>;
    std::array<std::array<std::array<PeakBands, kMaxArticulations>, kMaxParts>, kNumPresets> peakMs {};
    std::array<std::array<std::array<std::atomic<bool>, kMaxArticulations>, kMaxParts>, kNumPresets> peakSet {};
#endif
};

} // namespace cymbalis
