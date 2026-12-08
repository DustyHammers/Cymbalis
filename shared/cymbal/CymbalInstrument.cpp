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
        c->twins = data.twinBake != nullptr && doubletsOn (*bake, bake->tuning);
        c->engine = std::make_unique<FastEngine> (c->twins ? data.twinBake : bake);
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
    const bool ringChanged = false;
    if (r <= 0.0 || (target == scheduledPreset.load() && ! ringChanged))
        return;
    auto c = buildCymbal (target, r);
    scheduledPreset.store (target);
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
    const bool ringChanged = false;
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
    (void) newCymbal;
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


} // namespace cymbalis
