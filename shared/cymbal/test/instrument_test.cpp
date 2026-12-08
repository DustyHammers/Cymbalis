// cymbalis_instrument_test — the cymbal instrument layer's own checks, without JUCE (docs/INSTRUMENT.md):
//
//   library    every preset loads from its packed bake (this test's packer, TestPacker.h), with the rows'
//              entries and the twin bakes of the bakes themselves; a missing or damaged packed bake is
//              that preset's error and leaves the others.
//   several    three cymbals sharing one library, each with its own playing (strikes through the note
//              map, the hi-hat's pedal, preset switches during a fade, the sizzle chain), give the same
//              bits together, block by block on one thread and with their blocks on the threads of a
//              dhpool job pool, as each alone.
//   notes      the note map: the channel, notes shared by two rows, MIDI learn, the pedal CC on any
//              channel, the sticks.
//   session    the saved state: settings through capture, toAttributes, fromAttributes and apply come
//              back the same; a former preset, an unknown preset and missing values take their
//              fall-backs.
//
//   cymbalis_instrument_test PRESETS_DIR     (resources/presets)
//
// In memory, nothing written; prints a line per check; exit status 1 on a failure.
#include "BakeUnpack.h"
#include "CymbalInstrument.h"
#include "NoteMap.h"
#include "PresetLibrary.h"
#include "SessionState.h"
#include "TestPacker.h"

#include "JobPool.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <map>
#include <memory>
#include <string>
#include <vector>

#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

using namespace cymbalis;

namespace
{
int failures = 0;

void check (bool ok, const std::string& what)
{
    std::printf ("  %s: %s\n", ok ? "ok" : "FAILED", what.c_str());
    if (! ok)
        ++failures;
}

// Flush to zero, as a plugin's audio thread runs (JUCE's ScopedNoDenormals); dhpool's workers take the
// caller's mode.
void flushDenormals()
{
#if defined(__aarch64__)
    std::uint64_t fpcr;
    asm volatile ("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile ("msr fpcr, %0" : : "r"(fpcr | (1ull << 24)));
#elif defined(__SSE__) || defined(__x86_64__)
    _mm_setcsr (_mm_getcsr() | 0x8040);
#endif
}

// The packed bakes, packed once from the JSON bakes.
std::map<std::string, std::vector<std::uint8_t>> packPresets (const std::string& dir)
{
    std::map<std::string, std::vector<std::uint8_t>> packs;
    for (const auto& p : kPresets)
        packs[packed::packName (p.bakeFile)] = test::pack (json::parseFile (dir + "/" + p.bakeFile));
    return packs;
}

PresetLibrary::PackedLookup lookupIn (const std::map<std::string, std::vector<std::uint8_t>>& packs)
{
    return [&packs] (const std::string& name, std::size_t& size) -> const void* {
        const auto it = packs.find (name);
        if (it == packs.end())
            return nullptr;
        size = it->second.size();
        return it->second.data();
    };
}

// ---------------------------------------------------------------------------------------------
void libraryChecks (const std::string& dir, const std::map<std::string, std::vector<std::uint8_t>>& packs,
                    const PresetLibrary& library)
{
    std::printf ("library\n");
    for (int k = 0; k < kNumPresets; ++k)
    {
        const auto& info = kPresets[(std::size_t) k];
        const auto& p = library.preset (k);
        bool ok = p.bake != nullptr && p.error.empty();
        if (ok)
        {
            const auto bake = loadBake (dir + "/" + info.bakeFile);
            ok = (p.twinBake != nullptr) == bake->doublets.present && p.bake->numModes == bake->numModes
                 && p.bake->slots.size() == bake->slots.size() && library.hasChain (k) == bake->chain.present;
            for (std::size_t s = 0; ok && s < (std::size_t) kNumSlots; ++s)
            {
                const auto& slot = info.slots[s];
                const int tip = *slot.tipEntry == 0 ? -1 : bake->slotIndex (slot.tipEntry);
                const int shoulder = *slot.shoulderEntry == 0 ? -1 : bake->slotIndex (slot.shoulderEntry);
                ok = p.entry[s][0] == tip && p.entry[s][1] == shoulder;
            }
        }
        check (ok, std::string (info.name) + " loads, its rows' entries and twin bake its bake's" + (p.error.empty() ? "" : " (" + p.error + ")"));
    }

    // A missing packed bake and a damaged one: those presets' errors; the others load.
    auto partial = packs;
    partial.erase (packed::packName (kPresets[2].bakeFile));
    auto& damaged = partial[packed::packName (kPresets[4].bakeFile)];
    damaged[24] ^= 1; // the payload checksum
    const auto lib = PresetLibrary::load (lookupIn (partial));
    check (lib->preset (2).bake == nullptr
               && lib->preset (2).error == std::string ("the ") + kPresets[2].name + " preset is missing from the plugin",
           "a missing packed bake: \"" + lib->preset (2).error + "\"");
    check (lib->preset (4).bake == nullptr
               && lib->preset (4).error == std::string (kPresets[4].name) + ": the packed preset fails its checksum",
           "a damaged packed bake: \"" + lib->preset (4).error + "\"");
    bool othersLoad = true;
    for (int k = 0; k < kNumPresets; ++k)
        if (k != 2 && k != 4)
            othersLoad = othersLoad && lib->preset (k).bake != nullptr;
    check (othersLoad, "the other presets load");
    // An instrument on that library plays nothing on the missing preset and says why.
    CymbalInstrument c (lib);
    c.setPreset (2);
    c.prepare (48000.0);
    std::vector<float> l (64), r (64);
    c.beginBlock (l.data(), r.data(), 64, {});
    check (! c.isPlaying() && c.presetError (2) == lib->preset (2).error, "an instrument on a missing preset is silent, with its error");
    c.endBlock();
}

// ---------------------------------------------------------------------------------------------
// One cymbal's scripted playing: block sizes, strikes through its note map, the pedal, preset
// switches and the chain.
struct Script
{
    int firstPreset;
    int secondPreset;
    int switchBlock;   // the second preset from here
    int switchBack;    // and the first again from here (during the fade: a block after)
    bool chain;        // the chain on from block 10
};

struct Player
{
    explicit Player (std::shared_ptr<const PresetLibrary> library, const Script& s) : instrument (std::move (library)), notes (instrument), script (s)
    {
        instrument.setPreset (script.firstPreset);
        instrument.prepare (48000.0);
        left.resize (4096);
        right.resize (4096);
    }

    static int blockSize (int block)
    {
        static constexpr int sizes[] = { 128, 37, 64, 256, 1, 128 };
        return sizes[block % 6];
    }

    // Before block `block`, off the audio thread: the settings, then the loader's tick.
    void settings (int block)
    {
        if (block == script.switchBlock)
            instrument.setPreset (script.secondPreset);
        if (block == script.switchBack)
            instrument.setPreset (script.firstPreset);
        if (block == 10 && script.chain)
            for (int k = 0; k < kNumPresets; ++k)
                instrument.setChainOn (k, true);
        instrument.loaderTick();
    }

    // Block `block` on the audio thread. Returns its hash.
    std::uint64_t render (int block)
    {
        const int n = blockSize (block);
        CymbalInstrument::BlockInputs in;
        in.velocitySensitivity = (block % 3) * 0.5;
        in.blend1 = (block % 7) / 6.0;
        in.blend2 = (block % 5) / 4.0;
        instrument.beginBlock (left.data(), right.data(), n, in);
        notes.beginBlock();
        if (block % 3 == 0)
        {
            const int preset = instrument.playingPreset();
            const int row = (block / 3) % kNumSlots;
            const int note = notes.slotNote (preset, row);
            if (note >= 0)
                notes.noteOn (16, note, 1 + (block * 37) % 127, (block * 13) % (n + 1));
        }
        if (block % 4 == 1)
            notes.controlChange (1, (block * 11) % 128, n / 2); // the pedal (the hi-hat only)
        instrument.endBlock();
        HitEvent e;
        while (instrument.popHit (e)) {}

        std::uint64_t h = 0xcbf29ce484222325ULL;
        for (int i = 0; i < n; ++i)
            for (float x : { left[(std::size_t) i], right[(std::size_t) i] })
            {
                peak = std::max (peak, std::abs (x));
                std::uint32_t u;
                std::memcpy (&u, &x, sizeof u);
                for (int b = 0; b < 4; ++b)
                {
                    h ^= (u >> (8 * b)) & 0xff;
                    h *= 0x100000001b3ULL;
                }
            }
        return h;
    }

    CymbalInstrument instrument;
    NoteMap notes;
    Script script;
    std::vector<float> left, right;
    float peak = 0.0f; // the loudest sample rendered
};

constexpr int kBlocks = 240;
const Script kScripts[3] = {
    { 0, 3, 60, 61, true },    // 20" MEDIUM NOVA RIDE, 22" SWISH and back during the fade, the chain on
    { 8, 8, -1, -1, false },   // 14" HI HATS with its pedal
    { 1, 7, 90, 150, true },   // 20" THIN FLAT RIDE with its chain, then 18" MEDIUM-THIN CRASH, then back
};

void severalChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("several\n");
    // Each alone.
    std::vector<std::uint64_t> alone[3];
    for (int k = 0; k < 3; ++k)
    {
        Player p (library, kScripts[k]);
        for (int b = 0; b < kBlocks; ++b)
        {
            p.settings (b);
            alone[k].push_back (p.render (b));
        }
        check (p.peak > 0.01f && p.peak < 4.0f, std::string ("alone, ") + kPresets[(std::size_t) kScripts[k].firstPreset].name
                                                    + " plays (peak " + std::to_string (p.peak) + ")");
    }
    // Together, on one thread.
    {
        std::vector<std::unique_ptr<Player>> players;
        for (const auto& s : kScripts)
            players.push_back (std::make_unique<Player> (library, s));
        bool same = true;
        for (int b = 0; b < kBlocks; ++b)
            for (int k = 0; k < 3; ++k)
            {
                players[(std::size_t) k]->settings (b);
                same = same && players[(std::size_t) k]->render (b) == alone[k][(std::size_t) b];
            }
        check (same, "three cymbals sharing one library, on one thread: each the same as alone, bit for bit");
    }
    // Together, their blocks on a job pool's threads (as Modalis renders its cymbals).
    for (int threads : { 2, 3 })
    {
        std::vector<std::unique_ptr<Player>> players;
        for (const auto& s : kScripts)
            players.push_back (std::make_unique<Player> (library, s));
        dhpool::JobPool pool;
        dhpool::JobPool::Options options;
        options.threads = threads;
        options.realtime = false;
        pool.prepare (options);
        struct Context
        {
            std::vector<std::unique_ptr<Player>>* players;
            int block;
            std::uint64_t hash[3];
        } ctx { &players, 0, {} };
        bool same = true;
        for (int b = 0; b < kBlocks; ++b)
        {
            ctx.block = b;
            for (auto& p : players)
                p->settings (b); // off the audio path, as a loader thread would
            pool.run (3, nullptr, [] (void* c, int job) {
                auto& x = *static_cast<Context*> (c);
                x.hash[job] = (*x.players)[(std::size_t) job]->render (x.block);
            }, &ctx);
            for (int k = 0; k < 3; ++k)
                same = same && ctx.hash[k] == alone[k][(std::size_t) b];
        }
        const auto stats = pool.stats();
        std::uint64_t workerJobs = 0;
        for (const auto& w : stats.workers)
            workerJobs += w.jobs;
        check (same, "three cymbals with their blocks on a job pool of " + std::to_string (threads)
                         + " threads (" + std::to_string (workerJobs) + " blocks on its workers): each the same as alone, bit for bit");
    }
}

// ---------------------------------------------------------------------------------------------
void noteChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("notes\n");
    CymbalInstrument c (library);
    NoteMap m (c);
    c.prepare (48000.0);
    std::vector<float> l (256), r (256);
    const auto hitsOf = [&] (auto&& midi) {
        c.loaderTick();
        c.beginBlock (l.data(), r.data(), 256, {});
        m.beginBlock();
        midi();
        c.endBlock();
        std::vector<HitEvent> hits;
        HitEvent e;
        while (c.popHit (e))
            hits.push_back (e);
        return hits;
    };
    check (m.midiChannel() == 16 && m.pedalCc() == 1 && m.slotNote (0, 0) == 60 && m.slotNote (0, 5) == 65,
           "defaults: channel 16, pedal CC 1, BELL 60, RIM 65");
    check (hitsOf ([&] { m.noteOn (15, 60, 100, 0); }).empty(), "a note on another channel strikes nothing");
    auto hits = hitsOf ([&] { m.noteOn (16, 62, 100, 10); });
    check (hits.size() == 1 && hits[0].slot == 1, "BOW's note strikes BOW");
    m.setSlotNote (0, 3, 62); // BELL2 on BOW's note
    hits = hitsOf ([&] { m.noteOn (16, 62, 127, 10); });
    check (hits.size() == 2 && hits[0].slot == 1 && hits[1].slot == 3, "a note on two rows strikes both, in row order");
    m.startMidiLearn (2);
    hits = hitsOf ([&] { m.noteOn (16, 70, 90, 0); });
    check (m.slotNote (0, 2) == 70 && m.midiLearnSlot() == -1 && hits.size() == 1 && hits[0].slot == 2,
           "MIDI learn takes the note for EDGE, which strikes at once");
    m.setSlotStick (0, 0, Stick::shoulder);
    m.setSlotStick (0, 2, Stick::tip); // EDGE has no choice: kept
    check (m.slotStick (0, 0) == Stick::shoulder && m.shownStick (0, 2) == Stick::shoulder && ! m.stickSelectable (0, 2),
           "sticks: a row with a choice takes it, EDGE keeps SHOULDER");
    hits = hitsOf ([&] { m.noteOn (16, 60, 100, 0); });
    check (hits.size() == 1 && hits[0].stick == (std::int8_t) Stick::shoulder, "BELL strikes with SHOULDER");
    m.setMidiChannel (99);
    m.setPedalCc (0);
    m.setSlotNote (0, 1, 200);
    check (m.midiChannel() == 16 && m.pedalCc() == 1 && m.slotNote (0, 1) == 127, "values kept in range");

    // The hi-hat: its own notes and the pedal on any channel.
    c.setPreset (8);
    c.loaderTick();
    hitsOf ([] {});
    check (c.playingPreset() == 8 && m.slotNote (8, 2) != m.slotNote (0, 2), "14\" HI HATS plays, with notes of its own");
    for (int i = 0; i < 40; ++i)
        hitsOf ([&] { m.controlChange (1, 127, 0); });
    const float open = c.pedalOpenness();
    for (int i = 0; i < 40; ++i)
        hitsOf ([&] { m.controlChange (7, 0, 0); });
    check (open > 0.9f && c.pedalOpenness() >= open, "the pedal CC opens the hats; another CC does not close them");
}

// ---------------------------------------------------------------------------------------------
void sessionChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("session\n");
    CymbalInstrument a (library);
    NoteMap am (a);
    a.setPreset (8);
    am.setMidiChannel (3);
    am.setPedalCc (4);
    am.setSlotNote (0, 1, 50);
    am.setSlotNote (8, 2, 44);
    am.setSlotStick (1, 0, Stick::shoulder);
    am.setSlotStick (5, 4, Stick::tip);
    a.setChainOn (1, true);
    a.setChainOn (8, true); // no chain on the hi-hat: not saved
#if CYMBALIS_TUNING
    auto t = a.tuning (3);
    t.cymbal.ringLength = 1.25;
    a.setTuning (3, t);
#endif
    const auto saved = session::capture (a, am);
    const auto attributes = session::toAttributes (saved);
    std::string chainKeys;
    for (const auto& x : attributes)
        if (x.name.rfind ("chain_", 0) == 0)
            chainKeys += x.name + " ";
    check (attributes.size() > 3 && attributes[0].name == "preset" && attributes[0].value == "hihat" && attributes[1].name == "midiChannel"
               && attributes[1].value == "3" && attributes[2].name == "pedalCc" && chainKeys == "chain_stine_flat_ride ",
           "attributes: preset, midiChannel, pedalCc first; a chain key only for a preset with a chain, on");

    CymbalInstrument b (library);
    NoteMap bm (b);
    auto loaded = session::fromAttributes (attributes);
#if CYMBALIS_TUNING
    loaded.tuning = saved.tuning;
#endif
    session::apply (loaded, b, bm);
    const auto again = session::capture (b, bm);
    bool same = session::toAttributes (again).size() == attributes.size();
    const auto againAttributes = session::toAttributes (again);
    for (std::size_t i = 0; same && i < attributes.size(); ++i)
        same = againAttributes[i].name == attributes[i].name && againAttributes[i].value == attributes[i].value;
#if CYMBALIS_TUNING
    same = same && b.tuning (3).cymbal.ringLength == 1.25 && b.tuning (0).cymbal.ringLength == library->preset (0).bake->tuning.cymbal.ringLength;
#endif
    check (same, "settings come back the same through capture, toAttributes, fromAttributes and apply");

    // A former preset: the preset in its place, with the old one's sticks.
    const auto former = session::fromAttributes ({ { "preset", "smoke_flat_ride" }, { "stick_smoke_flat_ride_BOW", "SHOULDER" } });
    check (former.preset == 1 && former.sticks[1][1] == Stick::shoulder && former.sticks[1][0] == kPresets[1].slots[0].defaultStick,
           "a former preset id opens its successor with the old one's sticks");
    // An unknown preset: the first, its chain switch passed over, the shared notes kept.
    const auto unknown = session::fromAttributes ({ { "preset", "konstan" }, { "chain_konstan", "1" }, { "note_BOW", "47" } });
    bool noChain = true;
    for (bool on : unknown.chainOn)
        noChain = noChain && ! on;
    check (unknown.preset == 0 && noChain && unknown.notes[0][1] == 47, "an unknown preset id opens the first preset, the shared notes kept");
    // Missing values: defaults; numbers read as ever (JUCE's getIntValue: white space, a minus sign, digits
    // up to the first other character, wrapping; no plus sign).
    const auto sparse = session::fromAttributes ({ { "midiChannel", " 5x" }, { "midiChannel", "9" }, { "note_BELL", "-1" } });
    check (sparse.preset == 0 && sparse.midiChannel == 5 && sparse.pedalCc == kDefaultPedalCc && sparse.notes[0][0] == -1
               && sparse.notes[0][1] == 62,
           "missing values take their defaults; the first of a name counts");
    const auto odd = session::fromAttributes ({ { "midiChannel", "+5" }, { "pedalCc", "\t\n4294967303" }, { "note_BELL", "-4294967297" } });
    check (odd.midiChannel == 0 && odd.pedalCc == 7 && odd.notes[0][0] == -1, "numbers read as JUCE reads them (no plus sign, wrapping)");
}
} // namespace

int main (int argc, char** argv)
{
    if (argc != 2)
    {
        std::fprintf (stderr, "usage: cymbalis_instrument_test PRESETS_DIR\n");
        return 2;
    }
    flushDenormals();
    const std::string dir = argv[1];
    const auto packs = packPresets (dir);
    const auto library = PresetLibrary::load (lookupIn (packs));
    libraryChecks (dir, packs, *library);
    severalChecks (library);
    noteChecks (library);
    sessionChecks (library);
    std::printf (failures == 0 ? "instrument test: every check passed\n" : "instrument test: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
