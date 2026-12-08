#include "CymbalInstrument.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <functional>
#include <utility>

namespace cymbalis
{

namespace
{
constexpr double kVelocityFloor = 100.0 / 127.0; // vf in UI_SPEC section 9
constexpr double kPresetFadeSeconds = 0.03;      // a ringing preset fades out over this after a switch
constexpr int kFadeChunk = 1024;                 // samples of the fading preset rendered at a time
constexpr float kPi = static_cast<float> (3.141592653589793238L);

// a == b: an exact comparison of two values that are copies of one another (a rate, a ring length).
bool same (double a, double b) noexcept
{
    return std::equal_to<double>() (a, b);
}

// Round to nearest, ties to even (the current rounding mode), as the plugin always rounded the fade
// length: the low 32 bits of value + 1.5 x 2^52.
int roundToNearest (double value) noexcept
{
    const double shifted = value + 6755399441055744.0;
    std::uint64_t bits;
    std::memcpy (&bits, &shifted, sizeof bits);
    return (int) (std::uint32_t) bits;
}

int clampToBlock (int sample, int size) noexcept
{
    return sample < 0 ? 0 : (size < sample ? size : sample);
}
} // namespace

// ---------------------------------------------------------------------------------------------
// HitFifo

void HitFifo::push (const HitEvent& e) noexcept
{
    const int w = writePos.load();
    const int r = readPos.load();
    const int freeSpace = w >= r ? kSize - (w - r) : r - w;
    if (freeSpace - 1 <= 0)
        return; // full: dropped
    buffer[(std::size_t) w] = e;
    writePos.store (w + 1 >= kSize ? w + 1 - kSize : w + 1);
}

bool HitFifo::pop (HitEvent& e) noexcept
{
    const int r = readPos.load();
    const int w = writePos.load();
    const int ready = w >= r ? w - r : kSize - (r - w);
    if (ready <= 0)
        return false;
    e = buffer[(std::size_t) r];
    readPos.store (r + 1 >= kSize ? r + 1 - kSize : r + 1);
    return true;
}

void HitFifo::clear() noexcept
{
    HitEvent e;
    while (pop (e)) {}
}

// ---------------------------------------------------------------------------------------------
// CymbalInstrument

CymbalInstrument::CymbalInstrument (std::shared_ptr<const PresetLibrary> library) : presets (std::move (library))
{
#if CYMBALIS_TUNING
    std::size_t maxGains = 0;
    for (std::size_t k = 0; k < (std::size_t) kNumPresets; ++k)
        if (const auto& bake = presets->preset ((int) k).bake)
        {
            tunings[k] = bake->tuning;
            maxGains = std::max (maxGains, bake->slots.size() * (std::size_t) bake->numModes);
        }
    for (auto& m : tuningBuffers)
        m.modeGains.reserve (maxGains);
#endif
    // The cymbal, loaded with the first preset. Its clock starts here and carries over to every
    // preset loaded later; each preset's strike-phase sequence starts from its own seed when it is
    // loaded.
    current = buildCymbal (0, 0.0).release();
}

CymbalInstrument::~CymbalInstrument()
{
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete fading;
    delete current;
}

void CymbalInstrument::setPreset (int index) noexcept
{
    if (index >= 0 && index < kNumPresets)
        presetTarget.store (index);
}

std::string CymbalInstrument::presetError (int preset) const
{
    if (preset < 0 || preset >= kNumPresets)
        return {};
    const auto& error = presets->preset (preset).error;
    if (! error.empty())
        return error;
    return buildFailed[(std::size_t) preset].load() ? buildError[(std::size_t) preset] : std::string();
}

bool CymbalInstrument::chainOn (int preset) const noexcept
{
    return preset >= 0 && preset < kNumPresets && chainSwitch[(std::size_t) preset].load();
}

void CymbalInstrument::setChainOn (int preset, bool on) noexcept
{
    if (preset >= 0 && preset < kNumPresets)
        chainSwitch[(std::size_t) preset].store (on);
}

// The engine loaded with a preset's bake, prepared at sampleRate (if known). Allocates: never on the
// audio thread.
std::unique_ptr<CymbalInstrument::Cymbal> CymbalInstrument::buildCymbal (int preset, double sampleRate)
{
    auto c = std::make_unique<Cymbal>();
    c->preset = preset;
    const auto& data = presets->preset (preset);
    const auto& bake = data.bake;
    if (bake == nullptr)
        return c;
    try
    {
#if CYMBALIS_TUNING
        applyTuningToNewCymbal (*c); // with the preset's current tuning values
#else
        c->twins = data.twinBake != nullptr && doubletsOn (*bake, bake->tuning);
        c->engine = std::make_unique<FastEngine> (c->twins ? data.twinBake : bake);
#endif
        if (sampleRate > 0.0)
            c->engine->prepare (sampleRate);
    }
    catch (const std::exception& e)
    {
        c->engine.reset();
        if (! buildFailed[(std::size_t) preset].load())
        {
            buildError[(std::size_t) preset] = e.what();
            buildFailed[(std::size_t) preset].store (true);
        }
    }
    return c;
}

void CymbalInstrument::loaderTick()
{
    delete retired.exchange (nullptr);
    const std::lock_guard<std::mutex> lock (buildLock);
    const double r = rate.load();
    const int target = presetTarget.load();
#if CYMBALIS_TUNING
    // A new ring length rebuilds the cymbal, like a preset switch; so does DOUBLETS leaving or reaching 0
    // everywhere (the cymbal is built with its twin lanes, or without them).
    const auto targetTuning = tuning (target);
    const bool ringChanged = target == scheduledPreset.load()
                             && (! same (targetTuning.cymbal.ringLength, scheduledRing)
                                 || wantsTwins (target, targetTuning) != scheduledTwins);
#else
    const bool ringChanged = false;
#endif
    if (r <= 0.0 || (target == scheduledPreset.load() && ! ringChanged))
        return;
    auto c = buildCymbal (target, r);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    scheduledRing = c->ring;
    scheduledTwins = c->twins;
#endif
    // A cymbal still pending was never taken by the audio thread: it is ours to free.
    delete pending.exchange (c.release());
}

void CymbalInstrument::prepare (double sampleRate)
{
    const std::lock_guard<std::mutex> lock (buildLock);
    delete pending.exchange (nullptr);
    delete retired.exchange (nullptr);
    delete fading;
    fading = nullptr;
    const int target = presetTarget.load();
#if CYMBALIS_TUNING
    const auto targetTuning = tuning (target);
    const bool ringChanged = current != nullptr
                             && (! same (current->ring, targetTuning.cymbal.ringLength)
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
    else if (current->engine != nullptr && ! same (current->engine->sampleRate(), sampleRate))
        current->engine->prepare (sampleRate);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    scheduledRing = current->ring;
    scheduledTwins = current->twins;
#endif
    rate.store (sampleRate);

    fadeLength = std::max (1, roundToNearest (kPresetFadeSeconds * sampleRate));
    fadePos = 0;
    fadeLeft.assign (kFadeChunk, 0.0f);
    fadeRight.assign (kFadeChunk, 0.0f);
}

void CymbalInstrument::beginBlock (float* left, float* right, int numSamples, const BlockInputs& in) noexcept
{
    blockLeft = left;
    blockRight = right;
    blockSize = numSamples;
    blockPos = 0;
    inputs = in;

    // Preset switch: take the cymbal the loader built, if any. It continues the engine clock (its
    // strike phases start from its preset's seed) and plays from this block on. If the old cymbal is
    // ringing it fades out alongside for kPresetFadeSeconds; then the loader frees it. While a fade or
    // a free is outstanding the next switch waits. Nothing here allocates, frees or locks.
    bool newCymbal = false;
    if (fading == nullptr && retired.load() == nullptr)
    {
        Cymbal* next = pending.load();
        if (next != nullptr && pending.compare_exchange_strong (next, nullptr))
        {
            const double r = rate.load();
            if (next->engine != nullptr && ! same (next->engine->sampleRate(), r))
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
    (void) newCymbal;
#endif
    engine = current != nullptr ? current->engine.get() : nullptr;
    playing = engine != nullptr && engine->isPrepared();
    // The sizzle chain: the current preset's switch, every block (a new cymbal takes it at once).
    if (engine != nullptr && engine->hasChain())
        engine->setChain (chainSwitch[(std::size_t) current->preset].load());
}

void CymbalInstrument::renderTo (int at) noexcept
{
    if (at > blockPos)
    {
        engine->process (blockLeft + blockPos, blockRight + blockPos, at - blockPos);
        blockPos = at;
    }
}

bool CymbalInstrument::strikeRow (int row, Stick chosen, double velocity, int sample) noexcept
{
    if (! playing || row < 0 || row >= kNumSlots)
        return false;
    const int preset = current->preset;
    const auto& info = kPresets[(std::size_t) preset];
    const auto s = (std::size_t) row;
    const bool choice = info.slots[s].stick == StickDisplay::choice;
    const int stick = choice && chosen == Stick::shoulder ? 1 : 0;
    const int entry = presets->preset (preset).entry[s][(std::size_t) stick];
    if (entry < 0)
        return false;
    const int at = clampToBlock (sample, blockSize);
    renderTo (at);
    // VELOCITY MAP for cymbals (a later task, Cymbalis_To_Dos.md): the incoming velocity will go
    // through the preset's velocity map here, before the Velocity Sensitivity law. Nothing here yet.
    const double vIn = velocity;
    const double engineVelocity = kVelocityFloor + inputs.velocitySensitivity * (vIn - kVelocityFloor);
    const double position = info.blendKnobs ? slotPosition (kSlots[s], inputs.blend1, inputs.blend2) : kSlots[s].basePosition;
    engine->strike (entry, engineVelocity, position);
    // Hit display: the stick as the row's box shows it, the chosen one or its fixed one.
    const auto hitStick = choice || info.slots[s].stick != StickDisplay::shoulder ? (Stick) stick : Stick::shoulder;
    hits.push ({ (std::int8_t) row, (std::int8_t) hitStick, row == kRimSlot, (float) position, (float) engineVelocity });
    if (observer != nullptr)
        observer->struck ({ row, entry, engineVelocity, at });
#if CYMBALIS_TUNING
    if (entry < kMaxArticulations)
    {
        const auto& peaks = engine->onsetPeaksMs (entry);
        for (std::size_t j = 0; j < peaks.size(); ++j)
            peakMs[(std::size_t) preset][(std::size_t) entry][j].store (peaks[j], std::memory_order_relaxed);
        peakSet[(std::size_t) preset][(std::size_t) entry].store (true);
    }
#endif
    return true;
}

void CymbalInstrument::setPedal (int value, int sample) noexcept
{
    pedalValue = std::clamp (value, 0, 127);
    if (playing && engine->isHiHat())
    {
        renderTo (clampToBlock (sample, blockSize));
        engine->setPedal (pedalValue / 127.0);
    }
}

void CymbalInstrument::endBlock() noexcept
{
    float* const left = blockLeft;
    float* const right = blockRight;
    const int n = blockSize;
    if (playing)
    {
        if (blockPos < n)
            engine->process (left + blockPos, right + blockPos, n - blockPos);
        if (engine->isHiHat())
            pedalShown.store ((float) engine->pedalOpenness()); // for a hi-hat's drawing
        chainShown.store (engine->hasChain() && engine->chainOn() ? engine->chainEnvelope() : 0.0f); // the chain's drawing
    }
    else
    {
        std::fill (left, left + n, 0.0f);
        std::fill (right, right + n, 0.0f);
        chainShown.store (0.0f);
    }
    blockPos = n;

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
                const float g = 0.5f + 0.5f * std::cos (kPi * (float) (fadePos + i) / (float) fadeLength);
                left[done + i] += g * fadeLeft[(std::size_t) i];
                right[done + i] += g * fadeRight[(std::size_t) i];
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
}

#if CYMBALIS_TUNING
// ---------------------------------------------------------------------------------------------
// Tuning (CYMBALIS_TUNING, docs/TUNING.md)

namespace
{
bool sameStereo (const CymbalTuning& a, const CymbalTuning& b)
{
    return a.panBands == b.panBands && a.widthBands == b.widthBands && same (a.stereoWidth, b.stereoWidth);
}

// Every mode's output gains for the stereo values of `t`, from the bake's pick vectors.
void stereoGainsFor (const BakeData& b, const Tuning& t, std::vector<double>& left, std::vector<double>& right)
{
    left.resize ((std::size_t) b.numModes);
    right.resize ((std::size_t) b.numModes);
    stereoGains (t.cymbal, b.pickL.data(), b.pickR.data(), b.freqHz.data(), b.numModes, left.data(), right.data());
}
} // namespace

bool CymbalInstrument::wantsTwins (int preset, const Tuning& t) const
{
    const auto& p = presets->preset (preset);
    return p.bake != nullptr && p.twinBake != nullptr && doubletsOn (*p.bake, t);
}

Tuning CymbalInstrument::tuning (int preset) const
{
    const std::lock_guard<std::mutex> lock (tuningLock);
    return tunings[(std::size_t) preset];
}

void CymbalInstrument::setTuning (int preset, const Tuning& t)
{
    if (preset < 0 || preset >= kNumPresets)
        return;
    const std::lock_guard<std::mutex> lock (tuningLock);
    tunings[(std::size_t) preset] = t;
    publishTuning (preset, t);
}

// Under tuningLock: the writer's buffer becomes the middle one. It carries the per-mode excitation
// gains of every slot, computed here, off the audio thread.
void CymbalInstrument::publishTuning (int preset, const Tuning& t)
{
    auto& m = tuningBuffers[(std::size_t) tuningBack];
    m.preset = preset;
    m.tuning = t;
    m.decayValid = false;
    m.gainsValid = false;
    m.velwValid = false;
    m.spacedValid = false;
    // Doublets: with DOUBLETS above 0 the cymbal is built from the twin bake, so its per-mode tables are.
    m.twins = wantsTwins (preset, t);
    if (const auto& bake = m.twins ? presets->preset (preset).twinBake : presets->preset (preset).bake)
    {
        const std::size_t n = (std::size_t) bake->numModes;
        m.modeGains.resize (bake->slots.size() * n);
        for (std::size_t s = 0; s < bake->slots.size(); ++s)
            excitationModeGains (t.articulations[s], bake->freqHz.data(), bake->numModes, m.modeGains.data() + s * n);
        // Stereo: every mode's output gains, here: the bake's for its own values, else computed.
        // Always sent, since the cymbal may run on a tuned copy of the bake with other gains.
        if (sameStereo (t.cymbal, bake->tuning.cymbal))
        {
            m.gainL = bake->gainL;
            m.gainR = bake->gainR;
        }
        else
            stereoGainsFor (*bake, t, m.gainL, m.gainR);
        m.gainsValid = true;
        // SPACED STEREO on: each mode's half phase difference for these width values, here.
        if (t.cymbal.spacedStereo)
        {
            m.spacedHalf.resize (2 * n);
            spacedStereoHalfAngles (t.cymbal, *bake, m.spacedHalf.data(), m.spacedHalf.data() + n);
            m.spacedValid = true;
        }
        // EDGE VOICE FROM BOW: the velw table for its value, here (at 0 % the bake's).
        if (bake->edgeNpz.present)
        {
            m.velw.resize (bake->edgeNpz.velw.size());
            edgeVoiceVelw (*bake, t.cymbal.edgeVoiceFromBow, m.velw.data());
            m.velwValid = true;
        }
        // Per-band ring lengths: every decay coefficient at the prepared rate, here, for the cymbal
        // to take at its next control point (computed when they change, then sent with every
        // message).
        const double r = rate.load();
        auto& w = writerDecay[(std::size_t) preset];
        if (r > 0.0 && (w.valid || t.cymbal.ringBand != bake->tuning.cymbal.ringBand))
        {
            if (! w.valid || w.twins != m.twins || w.ringBand != t.cymbal.ringBand || ! same (w.ringLength, t.cymbal.ringLength)
                || ! same (w.rate, r))
            {
                if (! same (w.forceRate, r) || w.twins != m.twins)
                {
                    w.force.clear();
                    w.forceLen = 0;
                    if (bake->params.contactPermode)
                        FastEngine::contactForce (*bake, bake->params, r, w.force, w.forceLen);
                    w.forceRate = r;
                }
                std::vector<double> rates (n);
                tunedT60 (t.cymbal, bake->pythonT60S.data(), bake->freqHz.data(), bake->numModes, rates.data());
                for (auto& x : rates)
                    x = -bake->log1000 / x;
                FastEngine::computeDecay (*bake, r, FastEngine::controlBlockFor (*bake, r),
                                          FastEngine::oscillatorWash (*bake, bake->params), rates.data(), w.force, w.forceLen,
                                          w.set);
                w.valid = true;
                w.twins = m.twins;
                w.ringBand = t.cymbal.ringBand;
                w.ringLength = t.cymbal.ringLength;
                w.rate = r;
            }
            m.decay = w.set;
            m.decayValid = true;
        }
    }
    tuningBack = tuningMiddle.exchange (tuningBack | kTuningNew) & 3;
}

// Audio thread, at the start of a block: new values go to the cymbal if they are for its preset. A
// cymbal that just took over gets the newest values seen for its preset (it was built with the
// values of its build time).
void CymbalInstrument::takeTuning (bool newCymbal) noexcept
{
    bool fresh = false;
    if ((tuningMiddle.load() & kTuningNew) != 0)
    {
        tuningFront = tuningMiddle.exchange (tuningFront) & 3;
        fresh = true;
    }
    const auto& m = tuningBuffers[(std::size_t) tuningFront];
    if ((fresh || newCymbal) && current != nullptr && current->engine != nullptr && m.preset == current->preset
        && m.twins == current->twins) // doublets: tables for the bake the cymbal was built from
        current->engine->setTuning (m.tuning, m.modeGains.data(), m.decayValid ? &m.decay : nullptr,
                                    m.gainsValid ? m.gainL.data() : nullptr, m.gainsValid ? m.gainR.data() : nullptr,
                                    m.velwValid ? m.velw.data() : nullptr, m.spacedValid ? m.spacedHalf.data() : nullptr);
}

// Loader thread or prepare(): a new cymbal starts with the current values of its preset. A ring
// length other than the bake's needs a bake with it (applyTuning), so the engine is built from a
// tuned copy of the bake.
void CymbalInstrument::applyTuningToNewCymbal (Cymbal& c)
{
    const auto& bake = presets->preset (c.preset).bake;
    if (bake == nullptr)
        return;
    const auto t = tuning (c.preset);
    c.ring = t.cymbal.ringLength;
    // Doublets: with an articulation's DOUBLETS above 0, the bake with its twin lanes; else the bake itself.
    c.twins = wantsTwins (c.preset, t);
    const auto& src = c.twins ? presets->preset (c.preset).twinBake : bake;
    if (! same (t.cymbal.ringLength, bake->tuning.cymbal.ringLength) || t.cymbal.ringBand != bake->tuning.cymbal.ringBand)
    {
        auto copy = std::make_shared<BakeData> (*src);
        applyTuning (*copy, t);
        c.engine = std::make_unique<FastEngine> (std::move (copy));
    }
    else
        c.engine = std::make_unique<FastEngine> (src);
    // Stereo values other than its bake's: their gains (a tuned copy has them already).
    std::vector<double> left, right;
    if (! sameStereo (t.cymbal, c.engine->bake().tuning.cymbal))
        stereoGainsFor (c.engine->bake(), t, left, right);
    // EDGE VOICE FROM BOW other than the bake's: its velw table (the engine has the bake's value's).
    std::vector<double> velw;
    if (bake->edgeNpz.present && ! same (t.cymbal.edgeVoiceFromBow, bake->tuning.cymbal.edgeVoiceFromBow))
    {
        velw.resize (src->edgeNpz.velw.size());
        edgeVoiceVelw (*src, t.cymbal.edgeVoiceFromBow, velw.data());
    }
    c.engine->setTuning (t, nullptr, nullptr, left.empty() ? nullptr : left.data(), right.empty() ? nullptr : right.data(),
                         velw.empty() ? nullptr : velw.data());
}

bool CymbalInstrument::onsetPeaks (int preset, int entry, std::array<float, kExcitationBands>& out) const noexcept
{
    if (preset < 0 || preset >= kNumPresets || entry < 0 || entry >= kMaxArticulations
        || ! peakSet[(std::size_t) preset][(std::size_t) entry].load())
        return false;
    for (std::size_t j = 0; j < out.size(); ++j)
        out[j] = peakMs[(std::size_t) preset][(std::size_t) entry][j].load (std::memory_order_relaxed);
    return true;
}
#endif

} // namespace cymbalis
