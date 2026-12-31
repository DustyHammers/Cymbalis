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
        for (std::size_t p = 0; p < (std::size_t) partCount ((int) k); ++p)
            if (const auto& bake = presets->preset ((int) k).parts[p].bake)
            {
                tunings[k][p] = bake->tuning;
                maxGains = std::max (maxGains, bake->slots.size() * (std::size_t) bake->numModes);
            }
    for (auto& m : tuningBuffers)
        for (auto& part : m.parts)
            part.modeGains.reserve (maxGains);
#endif
    // The cymbal, loaded with the first preset. Its clock starts here and carries over to every
    // preset loaded later; each preset's strike-phase sequence starts from its own seed when it is
    // loaded.
    current = buildCymbal (0, 0.0).release();

    // The VELOCITY MAP: every preset standard; each preset's tuned swell from its bake.
    mapTables = std::make_unique<std::array<MapTables, kNumPresets>>();
    for (auto& t : *mapTables)
    {
        for (int v = 0; v < 128; ++v)
        {
            for (auto& row : t.strength)
                row[(std::size_t) v].store ((float) v / 127.0f);
            for (auto& bow : t.swell)
                bow[(std::size_t) v].store (0.0f);
            t.bell1[(std::size_t) v].store (0.0f);
            t.bell2[(std::size_t) v].store (0.0f);
            t.pedal[(std::size_t) v].store ((float) (kPedalClosedCc - v)); // the standard PEDAL lane: 127 closed
            t.pedalStrength.foot[(std::size_t) v].store ((float) v / 127.0f);
            t.pedalStrength.splash[(std::size_t) v].store ((float) v / 127.0f);
        }
        for (auto& b : t.strengthStandard)
            b.store (true);
        for (auto& b : t.swellEdited)
            b.store (false);
    }
    for (int k = 0; k < kNumPresets; ++k)
    {
        for (int i = 0; i < 2; ++i)
        {
            swellAmount[(std::size_t) k][(std::size_t) i].store (0.0);
            swellFrom[(std::size_t) k][(std::size_t) i].store (0.4);
        }
        if (const auto& bake = presets->preset (k).parts[0].bake)
            noteSwellTuning (k, bake->tuning);
    }
}

// The bow rows' swell values in a preset's tuning (standardSwell): each row's tip's articulation.
void CymbalInstrument::noteSwellTuning (int preset, const Tuning& t) noexcept
{
    if (! mapHasSwell (preset))
        return;
    for (int i = 0; i < 2; ++i)
    {
        const int entry = presets->preset (preset).entry[(std::size_t) CymbalVelocityMap::kSwellSlots[i]][0];
        if (entry < 0 || entry >= t.numArticulations)
            continue;
        swellAmount[(std::size_t) preset][(std::size_t) i].store (t.articulations[(std::size_t) entry].swellAmountPct);
        swellFrom[(std::size_t) preset][(std::size_t) i].store (t.articulations[(std::size_t) entry].swellFrom);
    }
}

CymbalInstrument::StandardSwell CymbalInstrument::standardSwell (int preset) const noexcept
{
    return standardSwell (preset, CymbalVelocityMap::kSwellSlots[0]);
}

CymbalInstrument::StandardSwell CymbalInstrument::standardSwell (int preset, int slot) const noexcept
{
    const int i = CymbalVelocityMap::swellIndex (slot);
    if (preset < 0 || preset >= kNumPresets || i < 0)
        return {};
    return { swellAmount[(std::size_t) preset][(std::size_t) i].load(), swellFrom[(std::size_t) preset][(std::size_t) i].load() };
}

CymbalVelocityMap CymbalInstrument::velocityMap (int preset) const
{
    if (preset < 0 || preset >= kNumPresets)
        return {};
    const std::lock_guard<std::mutex> lock (mapLock);
    return maps[(std::size_t) preset];
}

void CymbalInstrument::setVelocityMap (int preset, const CymbalVelocityMap& map)
{
    if (preset < 0 || preset >= kNumPresets)
        return;
    CymbalVelocityMap m = map;
    m.sanitise();
    auto& t = (*mapTables)[(std::size_t) preset];
    for (int v = 1; v < 128; ++v)
    {
        const float x = (float) v;
        for (int r = 0; r < kNumSlots; ++r)
            t.strength[(std::size_t) r][(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.strength[(std::size_t) r], x), 1.0f, 127.0f) / 127.0f);
        for (int i = 0; i < 2; ++i)
            t.swell[(std::size_t) i][(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.swell[(std::size_t) i], x), 0.0f, 1.0f));
        t.bell1[(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.bell1, x), -1.0f, 1.0f));
        t.bell2[(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.bell2, x), -1.0f, 1.0f));
    }
    for (int v = 0; v < 128; ++v)
    {
        t.pedal[(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.pedal, (float) v), 0.0f, 127.0f));
        // FOOT and SPLASH: at FOOT velocity v (0 .. 127; below 1, the curve's value at 1), struck with 0 .. 1
        const float x = (float) std::max (v, 1);
        t.pedalStrength.foot[(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.foot, x), 1.0f, 127.0f) / 127.0f);
        t.pedalStrength.splash[(std::size_t) v].store (std::clamp (velmap::evalVelCurve (m.splash, x), 1.0f, 127.0f) / 127.0f);
    }
    t.pedalStrength.footStandard.store (m.footIsStandard());
    t.pedalStrength.splashStandard.store (m.splashIsStandard());
    for (int r = 0; r < kNumSlots; ++r)
        t.strengthStandard[(std::size_t) r].store (m.strengthIsStandard (r));
    for (int i = 0; i < 2; ++i)
        t.swellEdited[(std::size_t) i].store (m.swellEdited[(std::size_t) i]);
    t.bell1Flat.store (m.bell1IsFlat());
    t.bell2Flat.store (m.bell2IsFlat());
    t.pedalStandard.store (m.pedalIsStandard());
    const std::lock_guard<std::mutex> lock (mapLock);
    maps[(std::size_t) preset] = std::move (m);
}

double CymbalInstrument::pedalOpening (int preset) const noexcept
{
    const auto& t = (*mapTables)[(std::size_t) preset];
    if (t.pedalStandard.load (std::memory_order_relaxed))
        return (kPedalClosedCc - pedalValue) / 127.0; // CC 127 closed, 0 open
    return t.pedal[(std::size_t) pedalValue].load (std::memory_order_relaxed) / 127.0;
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

bool CymbalInstrument::jinglesOn (int preset, int ring) const noexcept
{
    return preset >= 0 && preset < kNumPresets && ring >= 0 && ring < kMaxJingleRings
           && jingleSwitch[(std::size_t) preset][(std::size_t) ring].load();
}

void CymbalInstrument::setJinglesOn (int preset, int ring, bool on) noexcept
{
    if (preset >= 0 && preset < kNumPresets && ring >= 0 && ring < kMaxJingleRings)
        jingleSwitch[(std::size_t) preset][(std::size_t) ring].store (on);
}

float CymbalInstrument::jingleShake (int ring, int pair) const noexcept
{
    if (ring < 0 || ring >= kMaxJingleRings || pair < 0 || pair >= JingleLayer::kPairs)
        return 0.0f;
    return jingleShown[(std::size_t) (ring * JingleLayer::kPairs + pair)].load();
}

// The engines loaded with a preset's bakes (the parts in `parts`), prepared at sampleRate (if known).
// Allocates: never on the audio thread.
std::unique_ptr<CymbalInstrument::Cymbal> CymbalInstrument::buildCymbal (int preset, double sampleRate, unsigned parts)
{
    auto c = std::make_unique<Cymbal>();
    c->preset = preset;
    c->numParts = partCount (preset);
    if (presets->preset (preset).bake == nullptr)
        return c;
    try
    {
        for (int p = 0; p < c->numParts; ++p)
            if ((parts & (1u << p)) != 0)
            {
                buildPart (*c, p);
                if (sampleRate > 0.0)
                    c->parts[(std::size_t) p].engine->prepare (sampleRate);
            }
    }
    catch (const std::exception& e)
    {
        for (auto& part : c->parts)
            part.engine.reset();
        if (! buildFailed[(std::size_t) preset].load())
        {
            buildError[(std::size_t) preset] = e.what();
            buildFailed[(std::size_t) preset].store (true);
        }
    }
    return c;
}

void CymbalInstrument::buildPart (Cymbal& c, int part)
{
#if CYMBALIS_TUNING
    applyTuningToNewPart (c, part); // with the part's current tuning values
#else
    const auto& data = presets->preset (c.preset).parts[(std::size_t) part];
    auto& p = c.parts[(std::size_t) part];
    p.twins = data.twinBake != nullptr && doubletsOn (*data.bake, data.bake->tuning);
    p.engine = std::make_unique<FastEngine> (p.twins ? data.twinBake : data.bake);
#endif
    // The hi-hats' FOOT and SPLASH lanes (the VELOCITY MAP), read by the engine when its pedal fires a FOOT.
    auto& built = c.parts[(std::size_t) part];
    if (mapTables != nullptr && mapHasPedal (c.preset) && built.engine != nullptr)
        built.engine->setPedalStrength (&(*mapTables)[(std::size_t) c.preset].pedalStrength);
}

FastEngine* CymbalInstrument::clockOf (const Cymbal* c) noexcept
{
    if (c != nullptr)
        for (const auto& p : c->parts)
            if (p.engine != nullptr)
                return p.engine.get();
    return nullptr;
}

bool CymbalInstrument::ringing (const Cymbal& c) noexcept
{
    for (const auto& p : c.parts)
        if (p.engine != nullptr && p.engine->isPrepared() && ! p.engine->isSilent())
            return true;
    return false;
}

void CymbalInstrument::loaderTick()
{
    delete retired.exchange (nullptr);
    const std::lock_guard<std::mutex> lock (buildLock);
    const double r = rate.load();
    const int target = presetTarget.load();
    if (r <= 0.0)
        return;
    unsigned changed = kAllParts;
    if (target == scheduledPreset.load())
    {
        changed = 0;
#if CYMBALIS_TUNING
        // A new ring length rebuilds the cymbal, like a preset switch; so does DOUBLETS leaving or reaching 0
        // everywhere (the cymbal is built with its twin lanes, or without them), and a stack part's new PITCH.
        for (int p = 0; p < partCount (target); ++p)
            if (needsRebuild (target, p, scheduledRing[(std::size_t) p], scheduledTwins[(std::size_t) p],
                              scheduledPitch[(std::size_t) p], tuning (target, p)))
                changed |= 1u << p;
#endif
        if (changed == 0)
            return;
        // A preset made of parts: only the parts that changed, once the audio thread has taken what waits.
        if (partCount (target) > 1)
        {
            if (pending.load() != nullptr)
                return;
            auto c = buildCymbal (target, r, changed);
            c->replaces = changed;
            bool built = true;
            for (int p = 0; p < c->numParts; ++p)
                if ((changed & (1u << p)) != 0)
                {
#if CYMBALIS_TUNING
                    scheduledRing[(std::size_t) p] = c->parts[(std::size_t) p].ring;
                    scheduledTwins[(std::size_t) p] = c->parts[(std::size_t) p].twins;
                    scheduledPitch[(std::size_t) p] = c->parts[(std::size_t) p].pitch;
#endif
                    built = built && c->parts[(std::size_t) p].engine != nullptr;
                }
            if (built) // a part that failed: the playing ones play on (presetError says why)
                pending.store (c.release());
            return;
        }
    }
    auto c = buildCymbal (target, r);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    for (std::size_t p = 0; p < (std::size_t) kMaxParts; ++p)
    {
        scheduledRing[p] = c->parts[p].ring;
        scheduledTwins[p] = c->parts[p].twins;
        scheduledPitch[p] = c->parts[p].pitch;
    }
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
    bool ringChanged = false;
#if CYMBALIS_TUNING
    if (current != nullptr && current->preset == target)
        for (int p = 0; p < current->numParts; ++p)
        {
            const auto& part = current->parts[(std::size_t) p];
            ringChanged = ringChanged || needsRebuild (target, p, part.ring, part.twins, part.pitch, tuning (target, p));
        }
#endif
    if (current == nullptr || current->preset != target || ringChanged)
    {
        auto c = buildCymbal (target, sampleRate);
        if (FastEngine* clock = clockOf (current))
            for (auto& p : c->parts)
                if (p.engine != nullptr)
                    p.engine->continueFrom (*clock); // also from a cymbal never prepared: time 0
        for (auto& p : c->parts)
            if (p.engine != nullptr)
                p.engine->setPedal (pedalOpening (c->preset), true); // the hi-hat takes the pedal where it is
        delete current;
        current = c.release();
    }
    else
        for (auto& p : current->parts)
            if (p.engine != nullptr && ! same (p.engine->sampleRate(), sampleRate))
                p.engine->prepare (sampleRate);
    scheduledPreset.store (target);
#if CYMBALIS_TUNING
    for (std::size_t p = 0; p < (std::size_t) kMaxParts; ++p)
    {
        scheduledRing[p] = current->parts[p].ring;
        scheduledTwins[p] = current->parts[p].twins;
        scheduledPitch[p] = current->parts[p].pitch;
    }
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
    // a free is outstanding the next switch waits. New parts for the playing cymbal (a preset made of
    // parts) take their parts' places the same way, the old parts fading out. Nothing here allocates,
    // frees or locks.
    bool newCymbal = false;
    if (fading == nullptr && retired.load() == nullptr)
    {
        Cymbal* next = pending.load();
        if (next != nullptr && pending.compare_exchange_strong (next, nullptr))
        {
            const double r = rate.load();
            if (next->replaces != 0)
            {
                bool fits = current != nullptr && current->preset == next->preset;
                for (int p = 0; p < next->numParts && fits; ++p)
                    if ((next->replaces & (1u << p)) != 0)
                        fits = next->parts[(std::size_t) p].engine != nullptr && same (next->parts[(std::size_t) p].engine->sampleRate(), r);
                if (! fits)
                {
                    retired.store (next);       // not for this cymbal or rate: the loader frees it
                    scheduledPreset.store (-1); // and builds the whole cymbal again
                }
                else
                {
                    for (int p = 0; p < next->numParts; ++p)
                        if ((next->replaces & (1u << p)) != 0)
                        {
                            auto& now = current->parts[(std::size_t) p];
                            auto& part = next->parts[(std::size_t) p];
                            if (now.engine != nullptr)
                                part.engine->continueFrom (*now.engine);
                            part.engine->setPedal (pedalOpening (next->preset), true);
                            std::swap (now, part); // `next` now holds the old part
                        }
                    newCymbal = true;
                    if (ringing (*next) && ! fadeLeft.empty())
                    {
                        fading = next;
                        fadePos = 0;
                    }
                    else
                        retired.store (next);
                }
            }
            else if (next->engine() != nullptr && ! same (next->engine()->sampleRate(), r))
                retired.store (next); // built for another rate: the loader frees it and builds again
            else
            {
                if (FastEngine* clock = clockOf (current))
                    for (auto& p : next->parts)
                        if (p.engine != nullptr)
                            p.engine->continueFrom (*clock);
                for (auto& p : next->parts)
                    if (p.engine != nullptr)
                        p.engine->setPedal (pedalOpening (next->preset), true); // the hi-hat takes the pedal where it is
                Cymbal* old = current;
                if (old == nullptr || old->preset != next->preset)
                    chokeValue = 0; // the CHOKE (decision 46): another preset starts without the hand, until its CC moves
                current = next;
                newCymbal = true;
                if (old != nullptr && ringing (*old) && ! fadeLeft.empty())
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
    engine = current != nullptr ? current->engine() : nullptr;
    playing = engine != nullptr && engine->isPrepared();
    applyChoke(); // the CHOKE: a cymbal rebuilt for the same preset takes the hand where it is (another preset: none)
    // The sizzle chain: the current preset's switch, every block (a new cymbal takes it at once).
    if (engine != nullptr && engine->hasChain())
        engine->setChain (chainSwitch[(std::size_t) current->preset].load());
    // The jingle rings: the same, each part with a ring its own switch.
    if (current != nullptr)
    {
        int ring = 0;
        for (int p = 0; p < current->numParts && ring < kMaxJingleRings; ++p)
            if (FastEngine* e = current->parts[(std::size_t) p].engine.get(); e != nullptr && e->hasJingles())
                e->setJingles (jingleSwitch[(std::size_t) current->preset][(std::size_t) ring++].load());
    }
}

// A part after the first: rendered in chunks into the scratch buffers and added into the block.
void CymbalInstrument::addPart (FastEngine& e, int from, int to) noexcept
{
    while (from < to)
    {
        const int m = std::min (to - from, (int) fadeLeft.size());
        e.process (fadeLeft.data(), fadeRight.data(), m);
        for (int i = 0; i < m; ++i)
        {
            blockLeft[from + i] += fadeLeft[(std::size_t) i];
            blockRight[from + i] += fadeRight[(std::size_t) i];
        }
        from += m;
    }
}

void CymbalInstrument::renderTo (int at) noexcept
{
    if (at > blockPos)
    {
        engine->process (blockLeft + blockPos, blockRight + blockPos, at - blockPos);
        for (int p = 1; p < current->numParts; ++p)
            if (FastEngine* e = current->parts[(std::size_t) p].engine.get(); e != nullptr && e->isPrepared())
                addPart (*e, blockPos, at);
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
    const int part = rowPart (preset, row);
    FastEngine* const e = current->parts[(std::size_t) part].engine.get();
    if (e == nullptr)
        return false;
    const int at = clampToBlock (sample, blockSize);
    renderTo (at);
    // The VELOCITY MAP (CymbalVelocityMap.h; docs/VELOCITY_MAP.md), at the incoming velocity's whole value: the row's
    // HIT STRENGTH before the Velocity Sensitivity law, the BELL 1 lane's offset to BLEND POSITION 1 on the BELL row and
    // the BELL 2 lane's on the BELL2 row, a bow row's own EDGE SWELL share. A standard lane is skipped: the strike as
    // before the map existed.
    const auto& map = (*mapTables)[(std::size_t) preset];
    const auto vIdx = (std::size_t) std::clamp ((int) std::lround (velocity * 127.0), 1, 127);
    double vIn = velocity;
    if (! map.strengthStandard[(std::size_t) row].load (std::memory_order_relaxed))
        vIn = map.strength[(std::size_t) row][vIdx].load (std::memory_order_relaxed);
    const double engineVelocity = kVelocityFloor + inputs.velocitySensitivity * (vIn - kVelocityFloor);
    double blend1 = inputs.blend1;
    if (row == kBell1MapSlot && ! map.bell1Flat.load (std::memory_order_relaxed) && bellLaneMoves (preset, row))
        blend1 = std::clamp (blend1 + (double) map.bell1[vIdx].load (std::memory_order_relaxed), 0.0, 1.0);
    else if (row == kBell2MapSlot && ! map.bell2Flat.load (std::memory_order_relaxed) && bellLaneMoves (preset, row))
        blend1 = std::clamp (blend1 + (double) map.bell2[vIdx].load (std::memory_order_relaxed), 0.0, 1.0);
    const double position = rowPosition (preset, row, blend1);
    // EDGE SWELL: a bow row carries BLEND POSITION 2 as its swell scale (rowSwell); the engine finds the
    // EDGE entry and the loudness tables itself. 0 plays the strike as before. An edited EDGE SWELL lane
    // gives the share itself, the knob scaling it.
    const double swell = rowSwell (preset, row, inputs.blend2);
    double share = 0.0;
    const int bow = CymbalVelocityMap::swellIndex (row);
    if (swell > 0.0 && bow >= 0 && map.swellEdited[(std::size_t) bow].load (std::memory_order_relaxed))
    {
        share = swell * (double) map.swell[(std::size_t) bow][vIdx].load (std::memory_order_relaxed);
        if (share > 0.0)
            e->strikeShare (entry, engineVelocity, position, share);
        else
            e->strike (entry, engineVelocity, position);
    }
    else if (swell > 0.0)
    {
        e->strike (entry, engineVelocity, position, swell);
        share = e->swellShareAt (entry, swell, engineVelocity);
    }
    else
        e->strike (entry, engineVelocity, position);
    // Hit display: the stick as the row's box shows it, the chosen one or its fixed one. The rim zone for
    // the rim strike's row (a preset with one bake; a preset made of parts plays other rows there).
    const auto hitStick = choice || info.slots[s].stick != StickDisplay::shoulder ? (Stick) stick : Stick::shoulder;
    hits.push ({ (std::int8_t) row, (std::int8_t) hitStick, row == kRimSlot && info.numParts == 0, (float) position,
                 (float) engineVelocity, (float) velocity, (float) share });
    if (observer != nullptr)
        observer->struck ({ row, entry, engineVelocity, at, part });
#if CYMBALIS_TUNING
    if (entry < kMaxArticulations)
    {
        const auto& peaks = e->onsetPeaksMs (entry);
        for (std::size_t j = 0; j < peaks.size(); ++j)
            peakMs[(std::size_t) preset][(std::size_t) part][(std::size_t) entry][j].store (peaks[j], std::memory_order_relaxed);
        peakSet[(std::size_t) preset][(std::size_t) part][(std::size_t) entry].store (true);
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
        engine->setPedal (pedalOpening (current->preset));
    }
}

void CymbalInstrument::setChoke (int value, int sample) noexcept
{
    chokeValue = std::clamp (value, 0, 127);
    if (playing && current != nullptr && presetHasChoke (current->preset))
    {
        renderTo (clampToBlock (sample, blockSize));
        applyChoke();
    }
}

void CymbalInstrument::applyChoke() noexcept
{
    if (current == nullptr || ! presetHasChoke (current->preset))
        return;
    for (int p = 0; p < current->numParts; ++p)
        if (FastEngine* e = current->parts[(std::size_t) p].engine.get(); e != nullptr && e->hasChoke())
            e->setChoke (chokeValue);
}

void CymbalInstrument::endBlock() noexcept
{
    float* const left = blockLeft;
    float* const right = blockRight;
    const int n = blockSize;
    if (playing)
    {
        renderTo (n);
        if (engine->isHiHat())
            pedalShown.store ((float) engine->pedalOpenness()); // for a hi-hat's drawing
        chainShown.store (engine->hasChain() && engine->chainOn() ? engine->chainEnvelope() : 0.0f); // the chain's drawing
        // The jingle rings' shakes, for their drawing: ring by ring in part order.
        int ring = 0;
        for (int p = 0; p < current->numParts && ring < kMaxJingleRings; ++p)
            if (const FastEngine* e = current->parts[(std::size_t) p].engine.get(); e != nullptr && e->hasJingles())
            {
                for (int q = 0; q < JingleLayer::kPairs; ++q)
                    jingleShown[(std::size_t) (ring * JingleLayer::kPairs + q)].store (e->jinglesOn() ? e->jingleShake (q) : 0.0f);
                ++ring;
            }
        for (; ring < kMaxJingleRings; ++ring)
            for (int q = 0; q < JingleLayer::kPairs; ++q)
                jingleShown[(std::size_t) (ring * JingleLayer::kPairs + q)].store (0.0f);
    }
    else
    {
        std::fill (left, left + n, 0.0f);
        std::fill (right, right + n, 0.0f);
        chainShown.store (0.0f);
        for (auto& v : jingleShown)
            v.store (0.0f);
    }
    blockPos = n;

    if (fading != nullptr)
    {
        // Each of its engines (a whole cymbal's, or the old parts of a cymbal that took new ones), over the
        // same stretch of the fade.
        const int end = fadePos + std::min (n, fadeLength - fadePos);
        for (auto& part : fading->parts)
        {
            if (part.engine == nullptr || ! part.engine->isPrepared())
                continue;
            int done = 0;
            int pos = fadePos;
            while (done < n && pos < fadeLength)
            {
                const int m = std::min ({ n - done, (int) fadeLeft.size(), fadeLength - pos });
                part.engine->process (fadeLeft.data(), fadeRight.data(), m);
                for (int i = 0; i < m; ++i)
                {
                    // raised cosine from 1 to 0
                    const float g = 0.5f + 0.5f * std::cos (kPi * (float) (pos + i) / (float) fadeLength);
                    left[done + i] += g * fadeLeft[(std::size_t) i];
                    right[done + i] += g * fadeRight[(std::size_t) i];
                }
                done += m;
                pos += m;
            }
        }
        fadePos = end;
        if (fadePos >= fadeLength)
        {
            retired.store (fading); // freed by the loader
            fading = nullptr;
        }
    }
}

void CymbalInstrument::forceCapture (int k) noexcept
{
    if (current != nullptr)
        for (auto& p : current->parts)
            if (p.engine != nullptr)
                p.engine->forceCapture (k);
}

void CymbalInstrument::testStackNoise (bool on, std::uint64_t k) noexcept
{
    if (current != nullptr)
        for (auto& p : current->parts)
            if (p.engine != nullptr)
            {
                p.engine->setStackNoise (on);
                p.engine->seedStackNoise (k);
            }
}

#if CYMBALIS_TUNING
// ---------------------------------------------------------------------------------------------
// Tuning (CYMBALIS_TUNING, docs/TUNING.md)

namespace
{
bool sameStereo (const CymbalTuning& a, const CymbalTuning& b)
{
    return a.panBands == b.panBands && a.widthBands == b.widthBands && same (a.stereoWidth, b.stereoWidth)
           && sameModeOutput (a, b); // the MODES view's levels, mutes and audition (decision 52)
}

// Every mode's output gains for the stereo values of `t`, from the bake's pick vectors.
void stereoGainsFor (const BakeData& b, const Tuning& t, std::vector<double>& left, std::vector<double>& right)
{
    left.resize ((std::size_t) b.numModes);
    right.resize ((std::size_t) b.numModes);
    stereoGains (t.cymbal, b.pickL.data(), b.pickR.data(), b.freqHz.data(), b.numModes, left.data(), right.data());
}
} // namespace

bool CymbalInstrument::wantsTwins (int preset, int part, const Tuning& t) const
{
    const auto& p = presets->preset (preset).parts[(std::size_t) part];
    return p.bake != nullptr && p.twinBake != nullptr && doubletsOn (*p.bake, t);
}

bool CymbalInstrument::needsRebuild (int preset, int part, double ring, bool twins, double pitch, const Tuning& t) const
{
    return ! same (t.cymbal.ringLength, ring) || wantsTwins (preset, part, t) != twins || ! same (t.cymbal.pitchSemitones, pitch);
}

Tuning CymbalInstrument::tuning (int preset, int part) const
{
    const std::lock_guard<std::mutex> lock (tuningLock);
    return tunings[(std::size_t) preset][(std::size_t) part];
}

void CymbalInstrument::setTuning (int preset, int part, const Tuning& t)
{
    if (preset < 0 || preset >= kNumPresets || part < 0 || part >= partCount (preset))
        return;
    const std::lock_guard<std::mutex> lock (tuningLock);
    tunings[(std::size_t) preset][(std::size_t) part] = t;
    publishTuning (preset);
    if (part == 0)
        noteSwellTuning (preset, t);
}

std::shared_ptr<const BakeData> CymbalInstrument::bakeAtPitch (int preset, int part, double semitones)
{
    {
        const std::lock_guard<std::mutex> lock (tuningLock);
        const auto& p = pitched[(std::size_t) preset][(std::size_t) part];
        if (p.bake != nullptr && same (p.pitch, semitones))
            return p.bake;
    }
    auto bake = presets->atPitch (preset, part, semitones); // slow: outside the lock
    const std::lock_guard<std::mutex> lock (tuningLock);
    pitched[(std::size_t) preset][(std::size_t) part] = { bake, semitones };
    return bake;
}

// Under tuningLock: the writer's buffer becomes the middle one. It carries every part's per-mode
// excitation gains of every slot, computed here, off the audio thread.
void CymbalInstrument::publishTuning (int preset)
{
    auto& m = tuningBuffers[(std::size_t) tuningBack];
    m.preset = preset;
    for (int part = 0; part < kMaxParts; ++part)
    {
        auto& mp = m.parts[(std::size_t) part];
        mp.valid = false;
        mp.decayValid = false;
        mp.gainsValid = false;
        mp.velwValid = false;
        mp.spacedValid = false;
        if (part >= partCount (preset))
            continue;
        const auto& t = tunings[(std::size_t) preset][(std::size_t) part];
        const auto& data = presets->preset (preset).parts[(std::size_t) part];
        mp.tuning = t;
        mp.pitch = t.cymbal.pitchSemitones;
        // Doublets: with DOUBLETS above 0 the cymbal is built from the twin bake, so its per-mode tables are.
        mp.twins = wantsTwins (preset, part, t);
        std::shared_ptr<const BakeData> bake = mp.twins ? data.twinBake : data.bake;
        // A stack part at another PITCH: the tables of its bake at that pitch, once the loader has built it
        // (until then none: the part, rebuilt at its new pitch, starts with these values).
        if (bake != nullptr && bake->stack.present && ! same (mp.pitch, bake->stack.builtPitch))
        {
            const auto& p = pitched[(std::size_t) preset][(std::size_t) part];
            bake = p.bake != nullptr && same (p.pitch, mp.pitch) ? p.bake : nullptr;
        }
        if (bake == nullptr)
            continue;
        mp.valid = true;
        const std::size_t n = (std::size_t) bake->numModes;
        mp.modeGains.resize (bake->slots.size() * n);
        for (std::size_t s = 0; s < bake->slots.size(); ++s)
            excitationModeGains (t.articulations[s], bake->freqHz.data(), bake->numModes, mp.modeGains.data() + s * n);
        // Stereo: every mode's output gains, here: the bake's for its own values, else computed.
        // Always sent, since the cymbal may run on a tuned copy of the bake with other gains.
        if (sameStereo (t.cymbal, bake->tuning.cymbal))
        {
            mp.gainL = bake->gainL;
            mp.gainR = bake->gainR;
        }
        else
            stereoGainsFor (*bake, t, mp.gainL, mp.gainR);
        mp.gainsValid = true;
        // SPACED STEREO on: each mode's half phase difference for these width values, here.
        if (t.cymbal.spacedStereo)
        {
            mp.spacedHalf.resize (2 * n);
            spacedStereoHalfAngles (t.cymbal, *bake, mp.spacedHalf.data(), mp.spacedHalf.data() + n);
            mp.spacedValid = true;
        }
        // EDGE VOICE FROM BOW: the velw tables for its value, here (at 0 % the bake's): edge_npz's and the
        // round-robin rows' own data's (decision 42).
        if (bake->edgeNpz.present)
        {
            mp.velw.resize (voiceTablesSize (*bake));
            voiceTables (*bake, t.cymbal.edgeVoiceFromBow, mp.velw.data());
            mp.velwValid = true;
        }
        // Per-band ring lengths: every decay coefficient at the prepared rate, here, for the cymbal
        // to take at its next control point (computed when they change, then sent with every
        // message).
        const double r = rate.load();
        auto& w = writerDecay[(std::size_t) preset][(std::size_t) part];
        if (r > 0.0 && (w.valid || t.cymbal.ringBand != bake->tuning.cymbal.ringBand || ! sameModeRings (t.cymbal, bake->tuning.cymbal)))
        {
            if (! w.valid || w.twins != mp.twins || ! same (w.pitch, mp.pitch) || w.ringBand != t.cymbal.ringBand
                || ! sameModeRings (w.ringEdits, t.cymbal) || ! same (w.ringLength, t.cymbal.ringLength) || ! same (w.rate, r))
            {
                if (! same (w.forceRate, r) || w.twins != mp.twins || ! same (w.pitch, mp.pitch))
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
                w.twins = mp.twins;
                w.pitch = mp.pitch;
                w.ringBand = t.cymbal.ringBand;
                w.ringEdits.modeEdits = t.cymbal.modeEdits;
                w.ringEdits.modeEditCount = t.cymbal.modeEditCount;
                w.ringLength = t.cymbal.ringLength;
                w.rate = r;
            }
            mp.decay = w.set;
            mp.decayValid = true;
        }
    }
    tuningBack = tuningMiddle.exchange (tuningBack | kTuningNew) & 3;
}

// Audio thread, at the start of a block: new values go to the cymbal's parts if they are for its preset. A
// cymbal (or a part) that just took over gets the newest values seen for its preset (it was built with
// the values of its build time).
void CymbalInstrument::takeTuning (bool newCymbal) noexcept
{
    bool fresh = false;
    if ((tuningMiddle.load() & kTuningNew) != 0)
    {
        tuningFront = tuningMiddle.exchange (tuningFront) & 3;
        fresh = true;
    }
    const auto& m = tuningBuffers[(std::size_t) tuningFront];
    if (! (fresh || newCymbal) || current == nullptr || m.preset != current->preset)
        return;
    for (int p = 0; p < current->numParts; ++p)
    {
        const auto& mp = m.parts[(std::size_t) p];
        auto& part = current->parts[(std::size_t) p];
        // Doublets and PITCH: tables for the bake the part was built from.
        if (mp.valid && part.engine != nullptr && mp.twins == part.twins && same (mp.pitch, part.pitch))
            part.engine->setTuning (mp.tuning, mp.modeGains.data(), mp.decayValid ? &mp.decay : nullptr,
                                    mp.gainsValid ? mp.gainL.data() : nullptr, mp.gainsValid ? mp.gainR.data() : nullptr,
                                    mp.velwValid ? mp.velw.data() : nullptr, mp.spacedValid ? mp.spacedHalf.data() : nullptr);
    }
}

// Loader thread or prepare(): a new part starts with the current values of its preset's part. A ring
// length other than the bake's needs a bake with it (applyTuning), so the engine is built from a
// tuned copy of the bake; a stack part's PITCH other than its library bake's, from its bake at that
// pitch (bakeAtPitch).
void CymbalInstrument::applyTuningToNewPart (Cymbal& c, int part)
{
    const auto& data = presets->preset (c.preset).parts[(std::size_t) part];
    const auto& bake = data.bake;
    if (bake == nullptr)
        return;
    auto& cp = c.parts[(std::size_t) part];
    const auto t = tuning (c.preset, part);
    cp.ring = t.cymbal.ringLength;
    cp.pitch = t.cymbal.pitchSemitones;
    // Doublets: with an articulation's DOUBLETS above 0, the bake with its twin lanes; else the bake itself.
    cp.twins = wantsTwins (c.preset, part, t);
    std::shared_ptr<const BakeData> src = cp.twins ? data.twinBake : bake;
    if (bake->stack.present && ! same (cp.pitch, bake->stack.builtPitch))
        src = bakeAtPitch (c.preset, part, cp.pitch);
    if (! same (t.cymbal.ringLength, bake->tuning.cymbal.ringLength) || t.cymbal.ringBand != bake->tuning.cymbal.ringBand
        || ! sameModeRings (t.cymbal, bake->tuning.cymbal))
    {
        auto copy = std::make_shared<BakeData> (*src);
        applyTuning (*copy, t);
        cp.engine = std::make_unique<FastEngine> (std::move (copy));
    }
    else
        cp.engine = std::make_unique<FastEngine> (src);
    // Stereo values other than its bake's: their gains (a tuned copy has them already).
    std::vector<double> left, right;
    if (! sameStereo (t.cymbal, cp.engine->bake().tuning.cymbal))
        stereoGainsFor (cp.engine->bake(), t, left, right);
    // EDGE VOICE FROM BOW other than the bake's: its velw tables (the engine has the bake's value's).
    std::vector<double> velw;
    if (bake->edgeNpz.present && ! same (t.cymbal.edgeVoiceFromBow, bake->tuning.cymbal.edgeVoiceFromBow))
    {
        velw.resize (voiceTablesSize (*src));
        voiceTables (*src, t.cymbal.edgeVoiceFromBow, velw.data());
    }
    cp.engine->setTuning (t, nullptr, nullptr, left.empty() ? nullptr : left.data(), right.empty() ? nullptr : right.data(),
                          velw.empty() ? nullptr : velw.data());
}

bool CymbalInstrument::onsetPeaks (int preset, int part, int entry, std::array<float, kExcitationBands>& out) const noexcept
{
    if (preset < 0 || preset >= kNumPresets || part < 0 || part >= kMaxParts || entry < 0 || entry >= kMaxArticulations
        || ! peakSet[(std::size_t) preset][(std::size_t) part][(std::size_t) entry].load())
        return false;
    for (std::size_t j = 0; j < out.size(); ++j)
        out[j] = peakMs[(std::size_t) preset][(std::size_t) part][(std::size_t) entry][j].load (std::memory_order_relaxed);
    return true;
}
#endif

} // namespace cymbalis
