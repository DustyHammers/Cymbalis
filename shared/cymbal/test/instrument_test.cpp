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
//   stack      20" 13" 9" PRIMAL STACK, a preset made of parts (three, one per piece): each row strikes its
//              part's entry; a CHINA PITCH change leaves HATS and CHIME bit for bit the same.
//   session    the saved state: settings through capture, toAttributes, fromAttributes and apply come
//              back the same; a former preset, an unknown preset and missing values take their
//              fall-backs; PRIMAL STACK's tuning saved with its five former parts loads into its three.
//   velocity range  VELOCITY RANGE (docs/TUNING.md), single hits on five strike paths (a recorded edge, a bank strike,
//              RIM, the hi-hat, a stack part): 9 dB gives +9.0 dB at velocity 1.0 and +4.5 at 0.7, and the same bits
//              at 0.4 and 0.3.
//   delta      a part delta (plugin/dsp/PartDelta.h, 9" 6" CHIME STACK's chime_9): the library resolves it
//              against its base's packed bake, which it asks for by name, also for atPitch; a missing base
//              is that preset's error; a delta that breaks a rule is refused with its reason.
//   derive     the 6", 7" and 10" chimes, part deltas with the chime rule: derived at load as the table in
//              docs/PORT_MAP.md says (lowest mode, own modes, modes above 20 kHz, each mode's Q kept), the
//              same through the library as through loadBake, atPitch derives first; a bad rule is refused.
//   splashes   10" SPLASH, 8" SPLASH and 6" SPLASH, whole presets whose bakes are part deltas of 16" THIN CRASH's
//              with the splash rule: each resolves to its full bake in presets/ (the rule's arrays within 64 units
//              in the last place), loads through the library, plays, and tunes on its own; a re-tune of the
//              crash leaves it as it was, a re-bake of the crash is refused (the lock).
//   china      18" CHINA LOW, a whole preset whose bake is a part delta of 22" SWISH's with the china rule: the same.
//   raven hats 15" RAVEN HIHATS, a whole preset, since 2026-12-25 a full hi-hat bake of its own (from 14" THIN DARK HI
//              HATS' data); the hats rule checked as before on its earlier delta of 14" HI HATS' (presets/, kept): the
//              14" hats' modes as they are; its rows playing.
//
//   cymbalis_instrument_test PRESETS_DIR     (resources/presets)
//
// In memory, nothing written; prints a line per check; exit status 1 on a failure.
#include "BakeUnpack.h"
#include "CymbalInstrument.h"
#include "CymbalSpec.h"
#include "Jingles.h"
#include "NoteMap.h"
#include "PartDelta.h"
#include "PresetLibrary.h"
#include "SessionState.h"
#include "TestPacker.h"

#include "JobPool.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

#if defined(__SSE__) || defined(__x86_64__)
#include <xmmintrin.h>
#endif

using namespace cymbalis;

namespace
{
int failures = 0;

// A preset's index from its id: the tests name presets by id, so the list's order may change (20" HEAVY EARTH RIDE
// moved to the other 20" rides, 2026-12-22).
constexpr int presetAt (const char* id)
{
    for (int k = 0; k < kNumPresets; ++k)
    {
        const char* a = kPresets[(std::size_t) k].id;
        const char* b = id;
        while (*a != 0 && *a == *b)
            ++a, ++b;
        if (*a == *b)
            return k;
    }
    return -1;
}
constexpr int kHats = presetAt ("hihat"), kRavenHats = presetAt ("raven_hihats_15"), kDarkHats = presetAt ("thin_dark_hihats_14");
constexpr int kMediumHats = presetAt ("medium_thin_hihats_14"), kTurkHats = presetAt ("medium_turk_hihats_14");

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
    for (int k = 0; k < kNumPresets; ++k)
        for (int part = 0; part < partCount (k); ++part)
        {
            const std::string file = partBakeFile (k, part);
            packs[packed::packName (file)] = test::pack (json::parseFile (dir + "/" + file));
        }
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
        bool ok = p.bake != nullptr && p.error.empty() && p.bake == p.parts[0].bake && p.twinBake == p.parts[0].twinBake;
        std::vector<std::shared_ptr<const BakeData>> bakes;
        for (int part = 0; ok && part < partCount (k); ++part)
        {
            const auto& d = p.parts[(std::size_t) part];
            const auto bake = loadBake (dir + "/" + partBakeFile (k, part));
            ok = d.bake != nullptr && (d.twinBake != nullptr) == bake->doublets.present && d.bake->numModes == bake->numModes
                 && d.bake->slots.size() == bake->slots.size() && d.packed.empty() != bake->stack.present;
            bakes.push_back (bake);
        }
        ok = ok && library.hasChain (k) == bakes[0]->chain.present;
        for (std::size_t s = 0; ok && s < (std::size_t) kNumSlots; ++s)
        {
            const auto& slot = info.slots[s];
            const auto& bake = bakes[(std::size_t) rowPart (k, (int) s)];
            const int tip = *slot.tipEntry == 0 ? -1 : bake->slotIndex (slot.tipEntry);
            const int shoulder = *slot.shoulderEntry == 0 ? -1 : bake->slotIndex (slot.shoulderEntry);
            ok = p.entry[s][0] == tip && p.entry[s][1] == shoulder;
        }
        check (ok, std::string (info.name) + " loads, its rows' entries (in their parts) and twin bakes its bakes'"
                       + (p.error.empty() ? "" : " (" + p.error + ")"));
    }

    // A missing packed bake and a damaged one (22" RAVEN MEDIUM-THIN RIDE's, which no other preset's bake builds on):
    // those presets' errors; the others load.
    constexpr int kDamaged = presetAt ("raven");
    auto partial = packs;
    partial.erase (packed::packName (kPresets[2].bakeFile));
    auto& damaged = partial[packed::packName (kPresets[kDamaged].bakeFile)];
    damaged[24] ^= 1; // the payload checksum
    const auto lib = PresetLibrary::load (lookupIn (partial));
    check (lib->preset (2).bake == nullptr
               && lib->preset (2).error == std::string ("the ") + kPresets[2].name + " preset is missing from the plugin",
           "a missing packed bake: \"" + lib->preset (2).error + "\"");
    check (lib->preset (kDamaged).bake == nullptr
               && lib->preset (kDamaged).error == std::string (kPresets[kDamaged].name) + ": the packed preset fails its checksum",
           "a damaged packed bake: \"" + lib->preset (kDamaged).error + "\"");
    bool othersLoad = true;
    for (int k = 0; k < kNumPresets; ++k)
        if (k != 2 && k != kDamaged)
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
            notes.controlChange (kDefaultPedalCc, (block * 11) % 128, n / 2); // the pedal (the hi-hat only)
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
constexpr int kStack = presetAt ("primal_stack"); // 20" 13" 9" PRIMAL STACK, a preset made of parts
constexpr int kNumScripts = 4;
const Script kScripts[kNumScripts] = {
    { 0, presetAt ("swish"), 60, 61, true },     // 20" MEDIUM NOVA RIDE, 22" SWISH and back during the fade, the chain on
    { kHats, kHats, -1, -1, false },             // 14" HI HATS with its pedal
    { 1, presetAt ("crash18"), 90, 150, true },  // 20" THIN FLAT RIDE with its chain, then 18" MEDIUM-THIN CRASH, then back
    { kStack, 2, 120, 180, false } // 20" 13" 9" PRIMAL STACK, its three parts, then 20" PAPER-THIN RIDE, then back
};

void severalChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("several\n");
    // Each alone.
    std::vector<std::uint64_t> alone[kNumScripts];
    for (int k = 0; k < kNumScripts; ++k)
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
            for (int k = 0; k < kNumScripts; ++k)
            {
                players[(std::size_t) k]->settings (b);
                same = same && players[(std::size_t) k]->render (b) == alone[k][(std::size_t) b];
            }
        check (same, "four cymbals sharing one library, on one thread: each the same as alone, bit for bit");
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
            std::uint64_t hash[kNumScripts];
        } ctx { &players, 0, {} };
        bool same = true;
        for (int b = 0; b < kBlocks; ++b)
        {
            ctx.block = b;
            for (auto& p : players)
                p->settings (b); // off the audio path, as a loader thread would
            pool.run (kNumScripts, nullptr, [] (void* c, int job) {
                auto& x = *static_cast<Context*> (c);
                x.hash[job] = (*x.players)[(std::size_t) job]->render (x.block);
            }, &ctx);
            for (int k = 0; k < kNumScripts; ++k)
                same = same && ctx.hash[k] == alone[k][(std::size_t) b];
        }
        const auto stats = pool.stats();
        std::uint64_t workerJobs = 0;
        for (const auto& w : stats.workers)
            workerJobs += w.jobs;
        check (same, "four cymbals with their blocks on a job pool of " + std::to_string (threads)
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
    check (m.midiChannel() == 16 && m.pedalCc() == 4 && m.chokeCc() == 1 && m.slotNote (0, 0) == 60 && m.slotNote (0, 5) == 65,
           "defaults: channel 16, pedal CC 4, CHOKE CC 1, BELL 60, RIM 65");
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
    c.setPreset (kHats);
    c.loaderTick();
    hitsOf ([] {});
    check (c.playingPreset() == kHats && m.slotNote (kHats, 2) != m.slotNote (0, 2), "14\" HI HATS plays, with notes of its own");
    {
        const int before = m.slotNote (kRavenHats, 2);
        m.setSlotNote (kHats, 2, 44);
        const bool apart = m.slotNote (kRavenHats, 2) == before && before == 46 && m.slotNote (kRavenHats, 1) == 42 && m.slotNote (kRavenHats, 0) == 53;
        m.setSlotNote (kHats, 2, 46);
        check (apart && noteSet (kRavenHats) == 2,
               "15\" RAVEN HIHATS has notes of its own too, 14\" HI HATS' defaults, apart from 14\" HI HATS' (EDGE 46 kept when theirs moves)");
    }
    {
        // 14" THIN DARK HI HATS (2026-12-25): note set 3, 14" HI HATS' defaults, apart from both other hi-hats'.
        const int before = m.slotNote (kDarkHats, 2);
        m.setSlotNote (kHats, 2, 44);
        m.setSlotNote (kRavenHats, 2, 45);
        const bool apart = m.slotNote (kDarkHats, 2) == before && before == 46 && m.slotNote (kDarkHats, 1) == 42 && m.slotNote (kDarkHats, 0) == 53;
        m.setSlotNote (kHats, 2, 46);
        m.setSlotNote (kRavenHats, 2, 46);
        check (apart && noteSet (kDarkHats) == 3,
               "14\" THIN DARK HI HATS has notes of its own (set 3), 14\" HI HATS' defaults, apart from the other hi-hats' (EDGE 46 kept when theirs move)");
    }
    {
        // 14" MEDIUM-THIN HI HATS (2026-12-29): note set 4, 14" HI HATS' defaults, apart from the three other hi-hats'.
        const int before = m.slotNote (kMediumHats, 2);
        m.setSlotNote (kHats, 2, 44);
        m.setSlotNote (kRavenHats, 2, 45);
        m.setSlotNote (kDarkHats, 2, 47);
        const bool apart = m.slotNote (kMediumHats, 2) == before && before == 46 && m.slotNote (kMediumHats, 1) == 42 && m.slotNote (kMediumHats, 0) == 53;
        m.setSlotNote (kHats, 2, 46);
        m.setSlotNote (kRavenHats, 2, 46);
        m.setSlotNote (kDarkHats, 2, 46);
        check (apart && noteSet (kMediumHats) == 4,
               "14\" MEDIUM-THIN HI HATS has notes of its own (set 4), 14\" HI HATS' defaults, apart from the other hi-hats' (EDGE 46 kept when theirs move)");
    }
    {
        // 14" MEDIUM TURK HI HATS (2026-12-30): note set 5, 14" HI HATS' defaults, apart from the four other hi-hats'.
        const int before = m.slotNote (kTurkHats, 2);
        m.setSlotNote (kHats, 2, 44);
        m.setSlotNote (kRavenHats, 2, 45);
        m.setSlotNote (kDarkHats, 2, 47);
        m.setSlotNote (kMediumHats, 2, 48);
        const bool apart = m.slotNote (kTurkHats, 2) == before && before == 46 && m.slotNote (kTurkHats, 1) == 42 && m.slotNote (kTurkHats, 0) == 53;
        m.setSlotNote (kHats, 2, 46);
        m.setSlotNote (kRavenHats, 2, 46);
        m.setSlotNote (kDarkHats, 2, 46);
        m.setSlotNote (kMediumHats, 2, 46);
        check (apart && noteSet (kTurkHats) == 5 && kNumNoteSets == 6,
               "14\" MEDIUM TURK HI HATS has notes of its own (set 5), 14\" HI HATS' defaults, apart from the other hi-hats' (EDGE 46 kept when theirs move)");
    }
    for (int i = 0; i < 40; ++i)
        hitsOf ([&] { m.controlChange (1, 0, 0); }); // fully open (CC 0; CC 127 closed since 2026-12-28)
    const float open = c.pedalOpenness();
    for (int i = 0; i < 40; ++i)
        hitsOf ([&] { m.controlChange (7, kPedalClosedCc, 0); });
    check (open > 0.9f && c.pedalOpenness() >= open, "the pedal CC opens the hats; another CC does not close them");
}

// ---------------------------------------------------------------------------------------------
// A preset made of parts: every row strikes its part, at its position; a change of PITCH (CYMBALIS_TUNING)
// rebuilds only that piece's parts, the others playing on bit for bit.
struct StackObserver : StrikeObserver
{
    std::vector<StrikeReport> reports;
    void struck (const StrikeReport& r) noexcept override
    {
        if (reports.size() < reports.capacity())
            reports.push_back (r);
    }
};

void stackChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("stack\n");
    const auto& info = kPresets[(std::size_t) kStack];
    {
        CymbalInstrument c (library);
        StackObserver o;
        o.reports.reserve (16);
        c.setStrikeObserver (&o);
        c.setPreset (kStack);
        c.prepare (48000.0);
        std::vector<float> l (512), r (512);
        std::vector<HitEvent> hits;
        float peak = 0.0f;
        for (int row = 0; row < kNumSlots; ++row)
        {
            c.loaderTick();
            CymbalInstrument::BlockInputs in;
            in.blend1 = 0.7; // no blend knobs on the stack: its rows strike at their own positions
            in.blend2 = 0.3;
            c.beginBlock (l.data(), r.data(), 512, in);
            c.strikeRow (row, Stick::tip, 1.0, 100);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e))
                hits.push_back (e);
            for (int i = 0; i < 512; ++i)
                peak = std::max ({ peak, std::abs (l[(std::size_t) i]), std::abs (r[(std::size_t) i]) });
        }
        bool ok = o.reports.size() == (std::size_t) kNumSlots && hits.size() == (std::size_t) kNumSlots;
        for (int row = 0; ok && row < kNumSlots; ++row)
        {
            const auto& rep = o.reports[(std::size_t) row];
            const auto& slot = info.slots[(std::size_t) row];
            const auto& bake = library->preset (kStack).parts[(std::size_t) slot.part].bake;
            ok = rep.row == row && rep.part == slot.part && rep.entry == bake->slotIndex (slot.tipEntry)
                 && hits[(std::size_t) row].slot == row && ! hits[(std::size_t) row].rim
                 && hits[(std::size_t) row].position == (float) slot.position
                 && hits[(std::size_t) row].stick == (std::int8_t) (slot.stick == StickDisplay::tip ? Stick::tip : Stick::shoulder);
        }
        check (ok && peak > 0.01f && peak < 4.0f, "22\" 20\" 13\" 9\" PRIMAL STACK: each row strikes its part's entry at its own position, "
                                                  "with its fixed stick (peak " + std::to_string (peak) + ")");
    }
    // Three parts, one per piece (live-engine decision 42): CHINA's is part 0, HATS's part 1, CHIME's part 2.
    std::vector<int> chinaParts;
    for (int p = 0; p < info.numParts; ++p)
        if (info.parts[(std::size_t) p].piece == 0)
            chinaParts.push_back (p);
    check (info.numParts == 3 && info.parts[1].piece == 1 && info.parts[2].piece == 2 && chinaParts == std::vector<int> { 0 },
           "22\" 20\" 13\" 9\" PRIMAL STACK: three parts, one per piece; CHINA's parts are {0}");
#if CYMBALIS_TUNING
    // The same playing (HATS and CHIME rows, CHINA silent) with and without CHINA's PITCH moved from -6 to 0 at
    // block 20: the same output, bit for bit (CHINA's part is rebuilt, the others ring on), until CHINA TIP
    // is struck at block 60, which then plays at its new pitch.
    const auto play = [&] (bool movePitch) {
        CymbalInstrument c (library);
        c.setPreset (kStack);
        c.prepare (48000.0);
        std::vector<float> l (256), r (256);
        std::vector<std::uint64_t> hashes;
        for (int b = 0; b < 80; ++b)
        {
            if (b == 20 && movePitch)
                for (int part : chinaParts) // CHINA's part, china
                {
                    auto t = c.tuning (kStack, part);
                    t.cymbal.pitchSemitones = 0.0;
                    c.setTuning (kStack, part, t);
                }
            c.loaderTick();
            c.beginBlock (l.data(), r.data(), 256, {});
            if (b < 60 && b % 10 == 0)
                c.strikeRow (2 + (b / 10) % 4, Stick::tip, 0.9, (b * 7) % 256); // HATS TIP .. CHIME EDGE
            if (b == 60)
                c.strikeRow (0, Stick::tip, 0.9, 10); // CHINA TIP
            c.endBlock();
            std::uint64_t h = 0xcbf29ce484222325ULL;
            for (int i = 0; i < 256; ++i)
                for (float x : { l[(std::size_t) i], r[(std::size_t) i] })
                {
                    std::uint32_t u;
                    std::memcpy (&u, &x, sizeof u);
                    h = (h ^ u) * 0x100000001b3ULL;
                }
            hashes.push_back (h);
        }
        return hashes;
    };
    const auto still = play (false);
    const auto moved = play (true);
    bool before = true, after = true;
    for (std::size_t i = 0; i < still.size(); ++i)
        (i < 60 ? before : after) = (i < 60 ? before : after) && still[i] == moved[i];
    check (before && ! after, "a CHINA PITCH change while HATS and CHIME play: their output bit for bit the same; CHINA "
                              "struck later plays at its new pitch");
    // CHINA struck after its PITCH moved plays the bake at 0 (its modes 2^(6/12) higher than at -6).
    {
        CymbalInstrument c (library);
        c.setPreset (kStack);
        c.prepare (48000.0);
        auto t = c.tuning (kStack, 0);
        t.cymbal.pitchSemitones = 0.0;
        c.setTuning (kStack, 0, t);
        std::vector<float> l (256), r (256);
        for (int i = 0; i < 4; ++i)
        {
            c.loaderTick();
            c.beginBlock (l.data(), r.data(), 256, {});
            c.endBlock();
        }
        const auto base = library->preset (kStack).parts[0].bake;
        const auto at0 = library->atPitch (kStack, 0, 0.0);
        check (base->stack.builtPitch == -6.0 && at0->stack.builtPitch == 0.0
                   && std::abs (at0->freqHz[0] / base->freqHz[0] - std::pow (2.0, 0.5)) < 1e-12,
               "CHINA's part at PITCH 0: its bake built at 0, its modes a half octave above -6");
    }
#endif
}

// ---------------------------------------------------------------------------------------------
#if CYMBALIS_TUNING
// A session saved when 20" 13" 9" PRIMAL STACK had five parts (before live-engine decision 42): a Tuning
// element for china_tip, china_edge, hats_tip, hats_edge and chime. The owner reads each former part's element
// against the bake of the part in its place, its row's articulation under the id that row has now
// (session::formerArticulationIds: the TIP parts' edge as tip), as it reads a tuning file written with the five
// parts; session::fromFormerParts makes the part's tuning. Here the values as read, with the TIP part's whole
// values apart from the EDGE part's: the part takes the EDGE part's whole values and both rows' own values.
void formerPartChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    using session::formerPart;
    using session::formerParts;
    const auto& lib = library->preset (kStack);
    const auto china = formerParts (kStack, 0), hats = formerParts (kStack, 1);
    auto is = [] (const session::FormerPart& f, const char* id, const char* now, const char* nowEntry, bool whole) {
        return std::string (f.id) == id && std::string (f.now) == now && std::string (f.entry) == "EDGE"
               && std::string (f.nowEntry) == nowEntry && f.whole == whole;
    };
    bool table = china.size() == 2 && hats.size() == 2 && formerParts (kStack, 2).empty() && formerParts (0, 0).empty()
                 && is (china[0], "china_tip", "china", "TIP", false) && is (china[1], "china_edge", "china", "EDGE", true)
                 && is (hats[0], "hats_tip", "hats", "TIP", false) && is (hats[1], "hats_edge", "hats", "EDGE", true)
                 && formerPart (kStack, "hats_tip") != nullptr && formerPart (kStack, "chime") == nullptr
                 && formerPart (kStack, "china") == nullptr && formerPart (0, "china_tip") == nullptr;
    for (int piece = 0; piece < 2 && table; ++piece)
    {
        const auto& f = piece == 0 ? china : hats;
        const auto tipIds = session::formerArticulationIds (*lib.parts[(std::size_t) piece].bake, f[0]);
        const auto edgeIds = session::formerArticulationIds (*lib.parts[(std::size_t) piece].bake, f[1]);
        table = tipIds.first == "edge" && tipIds.second == "tip" && edgeIds.first == "edge" && edgeIds.second == "edge";
    }
    check (table, "PRIMAL STACK's former parts: china_tip and china_edge in china, hats_tip and hats_edge in hats; "
                  "the TIP parts' edge articulation read as tip");

    bool merged = true, applied = true, partial = true;
    for (int piece = 0; piece < 2; ++piece)
    {
        const auto& bake = *lib.parts[(std::size_t) piece].bake;
        const auto& f = piece == 0 ? china : hats;
        const auto tip = (std::size_t) bake.slotIndex ("TIP"), edge = (std::size_t) bake.slotIndex ("EDGE");
        Tuning edgeRead = bake.tuning; // the EDGE part's element as read
        edgeRead.cymbal.pitchSemitones = -3.0;
        edgeRead.cymbal.noiseLevelDb = -4.5;
        edgeRead.cymbal.outputGainDb = -9.0;
        edgeRead.cymbal.rehitWeight[edge] = 0.4;
        edgeRead.articulations[edge].vel06Db = 1.25;
        edgeRead.articulations[edge].velRangeDb = 4.5;
        Tuning tipRead = bake.tuning; // the TIP part's, its edge articulation read as tip
        tipRead.cymbal.pitchSemitones = -3.0;
        tipRead.cymbal.noiseLevelDb = -4.5;
        tipRead.cymbal.outputGainDb = -8.0; // apart from the EDGE part's: the EDGE part's counts
        tipRead.cymbal.rehitWeight[tip] = 0.8;
        tipRead.articulations[tip].vel06Db = -2.5;
        tipRead.articulations[tip].levelDb = 1.5;
        const auto t = session::fromFormerParts (bake, { { f[0], tipRead }, { f[1], edgeRead } });
        const auto expect = [&] (const Tuning& x) {
            return x.cymbal.pitchSemitones == -3.0 && x.cymbal.noiseLevelDb == -4.5 && x.cymbal.outputGainDb == -9.0
                   && x.cymbal.rehitWeight[edge] == 0.4 && x.cymbal.rehitWeight[tip] == 0.8 && x.articulations[edge].vel06Db == 1.25
                   && x.articulations[edge].levelDb == bake.tuning.articulations[edge].levelDb && x.articulations[tip].vel06Db == -2.5
                   && x.articulations[tip].levelDb == 1.5 && x.articulations[edge].velRangeDb == 4.5;
        };
        merged = merged && t && expect (*t);
        // Through the saved state into an instrument, as a session loads.
        CymbalInstrument c (library);
        NoteMap m (c);
        auto state = session::fromAttributes ({ { "preset", "primal_stack" } });
        state.tuning[(std::size_t) kStack][(std::size_t) piece] = t;
        session::apply (state, c, m);
        applied = applied && expect (c.tuning (kStack, piece)) && c.tuning (kStack, 2).cymbal.pitchSemitones == lib.parts[2].bake->tuning.cymbal.pitchSemitones;
        // One former part alone: the other's values stay the bake's; none: no tuning.
        const auto edgeOnly = session::fromFormerParts (bake, { { f[1], edgeRead } });
        const auto tipOnly = session::fromFormerParts (bake, { { f[0], tipRead } });
        partial = partial && edgeOnly && edgeOnly->cymbal.outputGainDb == -9.0 && edgeOnly->articulations[edge].vel06Db == 1.25
                  && edgeOnly->articulations[tip].vel06Db == bake.tuning.articulations[tip].vel06Db
                  && edgeOnly->cymbal.rehitWeight[tip] == bake.tuning.cymbal.rehitWeight[tip] && tipOnly
                  && tipOnly->cymbal.outputGainDb == bake.tuning.cymbal.outputGainDb && tipOnly->articulations[tip].levelDb == 1.5
                  && tipOnly->cymbal.rehitWeight[tip] == 0.8 && ! session::fromFormerParts (bake, {});
    }
    check (merged, "a session with PRIMAL STACK's five parts: china and hats take the EDGE parts' whole values and each row's "
                   "values (TIP from the TIP part's edge, EDGE from the EDGE part's)");
    check (applied, "... and load into the three-part preset with the same values");
    check (partial, "... a former part not saved leaves its values at the bake's; none saved, no tuning");
}
#endif

// ---------------------------------------------------------------------------------------------
void sessionChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("session\n");
    CymbalInstrument a (library);
    NoteMap am (a);
    a.setPreset (kHats);
    am.setMidiChannel (3);
    am.setPedalCc (4);
    am.setSlotNote (0, 1, 50);
    am.setSlotNote (kHats, 2, 44);
    am.setSlotStick (1, 0, Stick::shoulder);
    am.setSlotStick (presetAt ("paperthin"), 4, Stick::tip);
    a.setChainOn (1, true);
    a.setChainOn (kHats, true); // no chain on the hi-hat: not saved
#if CYMBALIS_TUNING
    auto t = a.tuning (presetAt ("swish"));
    t.cymbal.ringLength = 1.25;
    t.articulations[0].velRangeDb = 7.5; // VELOCITY RANGE
    a.setTuning (presetAt ("swish"), t);
    auto hats = a.tuning (kStack, 1); // HATS's part
    hats.cymbal.pitchSemitones = -2.0;
    hats.cymbal.noiseLevelDb = -6.0;
    a.setTuning (kStack, 1, hats);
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
    same = same && b.tuning (presetAt ("swish")).cymbal.ringLength == 1.25 && b.tuning (0).cymbal.ringLength == library->preset (0).bake->tuning.cymbal.ringLength
           && b.tuning (presetAt ("swish")).articulations[0].velRangeDb == 7.5 && b.tuning (presetAt ("swish")).articulations[1].velRangeDb == 0.0;
    same = same && b.tuning (kStack, 1).cymbal.pitchSemitones == -2.0 && b.tuning (kStack, 1).cymbal.noiseLevelDb == -6.0
           && b.tuning (kStack, 2).cymbal.pitchSemitones == 0.0 && b.tuning (kStack, 0).cymbal.pitchSemitones == -6.0;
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
#if CYMBALIS_TUNING
    formerPartChecks (library);
#endif
}

// ---------------------------------------------------------------------------------------------
// `object` with `key`'s value replaced (or added).
json::Value with (const json::Value& object, const std::string& key, json::Value value)
{
    auto members = object.object();
    bool found = false;
    for (auto& m : members)
        if (m.first == key)
        {
            m.second = value;
            found = true;
        }
    if (! found)
        members.emplace_back (key, std::move (value));
    return json::Value::makeObject (std::move (members));
}

std::string fmt (const char* f, double a)
{
    char buf[64];
    std::snprintf (buf, sizeof buf, f, a);
    return buf;
}

int presetIndex (const char* id)
{
    for (int k = 0; k < kNumPresets; ++k)
        if (std::string (kPresets[(std::size_t) k].id) == id)
            return k;
    return -1;
}

// The cymbal categories (SlotTable.h; Modalis's kit types, moved to Cymbalis 2026-12-17).
void categoryChecks()
{
    std::printf ("categories\n");
    const char* names[] = { "RIDE", "CRASH", "HI HAT", "MULTI", "CHINA", "SPLASH" };
    bool namesOk = kNumCymbalCategories == 6;
    for (int c = 0; c < kNumCymbalCategories; ++c)
        namesOk = namesOk && std::string (kCymbalCategoryNames[(std::size_t) c]) == names[c]
                  && std::string (categoryName ((CymbalCategory) c)) == names[c];
    check (namesOk, "six categories, named RIDE, CRASH, HI HAT, MULTI, CHINA, SPLASH, in that order");
    const std::pair<const char*, CymbalCategory> want[] = {
        { "nova_ride", CymbalCategory::ride },        { "stine_flat_ride", CymbalCategory::ride },
        { "hammered_thin_ride", CymbalCategory::ride }, { "swish", CymbalCategory::china },
        { "raven", CymbalCategory::ride },            { "paperthin", CymbalCategory::ride },
        { "azcrash", CymbalCategory::crash },         { "crash18", CymbalCategory::crash },
        { "hihat", CymbalCategory::hiHat },           { "raven_hihats_15", CymbalCategory::hiHat },
        { "thin_dark_hihats_14", CymbalCategory::hiHat }, { "primal_stack", CymbalCategory::multi },
        { "chime_stack_9_6", CymbalCategory::multi }, { "chime_stack_10_7", CymbalCategory::multi },
        { "splash_10", CymbalCategory::splash },      { "splash_8", CymbalCategory::splash },
        { "splash_6", CymbalCategory::splash },       { "china_18_low", CymbalCategory::china },
        { "thin_dark_crash_18", CymbalCategory::crash }, { "heavy_earth_ride", CymbalCategory::ride },
        { "medium_thin_hihats_14", CymbalCategory::hiHat }, { "medium_turk_hihats_14", CymbalCategory::hiHat },
    };
    bool every = (int) std::size (want) == kNumPresets;
    for (const auto& [id, category] : want)
        every = every && presetIndex (id) >= 0 && presetCategory (presetIndex (id)) == category;
    check (every, "every preset's category, preset by preset (18\" THIN DARK CRASH a CRASH, 20\" HEAVY EARTH RIDE a RIDE, 14\" THIN DARK HI HATS, 14\" MEDIUM-THIN HI HATS and 14\" MEDIUM TURK HI HATS HI HATS)");
    check (presetCategory (-1) == CymbalCategory::ride && presetCategory (kNumPresets) == CymbalCategory::ride,
           "an index out of range is a RIDE, as Modalis's");
}

// The spec line's rows (CymbalSpec.h; the owner's three specs of 2026-12-17, 15" RAVEN HIHATS's of 2026-12-19, 20" HEAVY EARTH
// RIDE's of 2026-12-22 and 14" MEDIUM-THIN HI HATS' of 2026-12-29, the others none yet).
void specChecks()
{
    std::printf ("spec line\n");
    const std::string dot = "  \xc2\xb7  ";
    const std::map<std::string, std::vector<std::string>> want {
        { "nova_ride", { "B20" + dot + "2169 G", "TURK TOP / LATHED BOTTOM" } },
        { "stine_flat_ride", { "B20" + dot + "1844 G", "HAND HAMMERED", "LATHED TOP / BOTTOM" } },
        { "hammered_thin_ride", { "B20" + dot + "1587 G", "HAND HAMMERED", "LATHED TOP / BOTTOM" } },
        { "raven_hihats_15", { "B20" + dot + "1198 G TOP / 1264 G BOTTOM", "TURK TOP / LATHED BOTTOM" } },
        { "heavy_earth_ride", { "B20" + dot + "3150 G", "RAW" } },
        { "medium_thin_hihats_14", { "B20" + dot + "938 G TOP / 1220 G BOTTOM", "LATHED TOP / LATHED BOTTOM" } },
    };
    bool ok = true;
    for (int k = 0; k < kNumPresets; ++k)
    {
        const auto it = want.find (kPresets[(std::size_t) k].id);
        ok = ok && specRows (k) == (it != want.end() ? it->second : std::vector<std::string> {});
    }
    check (ok, "20\" MEDIUM NOVA RIDE, 20\" THIN FLAT RIDE, 20\" PAPER-THIN RIDE, 15\" RAVEN HIHATS (both weights), 20\" HEAVY EARTH RIDE and 14\" MEDIUM-THIN HI HATS (both weights) give their spec rows, every other preset none");
    check (specRows (-1).empty() && specRows (kNumPresets).empty(), "an index out of range gives none");
}

void deltaChecks (const std::string& dir, const std::map<std::string, std::vector<std::uint8_t>>& packs,
                  const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("delta\n");
    const int k96 = presetIndex ("chime_stack_9_6"), k107 = presetIndex ("chime_stack_10_7"), kPrimal = presetIndex ("primal_stack");
    const std::string file = "chime_stack_9_6_chime_9.bake.json", baseFile = "primal_stack_chime.bake.json";
    const auto deltaTree = json::parseFile (dir + "/" + file);
    const auto baseTree = json::parseFile (dir + "/" + baseFile);
    check (k96 >= 0 && k107 >= 0 && kPrimal >= 0 && delta::isDelta (deltaTree) && delta::baseFile (deltaTree, file) == baseFile
               && partBakeFile (k96, 0) == file,
           "9\" 6\" CHIME STACK's chime_9 is a part delta of " + baseFile + ", PRIMAL STACK's chime");
    if (k96 < 0 || k107 < 0 || kPrimal < 0)
        return;

    // Resolved: the base with the 9" chime's own geometry, rows and skip thresholds; its modes the base's.
    const auto resolved = delta::resolve (deltaTree, baseTree, file);
    const auto& slots = resolved.at ("slots").array();
    check (resolved.at ("geometry").at ("diameter_in").number() == 9.0 && slots.at (3).at ("stack_row").at ("label").string() == "9\" TIP"
               && json::equal (resolved.at ("shared"), baseTree.at ("shared")) && json::equal (resolved.at ("tuning"), baseTree.at ("tuning"))
               && ! json::equal (slots.at (0).at ("skip_threshold"), baseTree.at ("slots").array().at (0).at ("skip_threshold")),
           "resolved: the base's tree with the delta's geometry, stack rows and skip thresholds");

    // The library: the part from its delta and the base's packed bake, as loadBake makes it from the folder.
    const auto& part = library->preset (k96).parts[0];
    const auto fromFolder = loadBake (dir + "/" + file);
    check (part.bake != nullptr && part.basePacked != nullptr && part.bake->numModes == fromFolder->numModes
               && part.bake->freqHz == fromFolder->freqHz && part.bake->geometry.diameterIn == 9.0
               && part.bake->slots.size() == fromFolder->slots.size(),
           "the library resolves the delta against the base's packed bake, as loadBake against the base in its folder");
    const auto at0 = library->atPitch (k96, 0, 0.0), at3 = library->atPitch (k96, 0, 3.0);
    check (at0->freqHz == fromFolder->freqHz && at3->stack.builtPitch == 3.0
               && std::abs (at3->freqHz[0] / at0->freqHz[0] - std::pow (2.0, 0.25)) < 1e-12,
           "atPitch on the delta part: resolved first, then the pitch rule");

    // Without the base's packed bake: the three presets that need it fail, with their reasons; the others load.
    auto partial = packs;
    partial.erase (packed::packName (baseFile));
    const auto lib = PresetLibrary::load (lookupIn (partial));
    bool others = true;
    for (int k = 0; k < kNumPresets; ++k)
        if (k != k96 && k != k107 && k != kPrimal)
            others = others && lib->preset (k).bake != nullptr;
    check (lib->preset (k96).bake == nullptr
               && lib->preset (k96).error == std::string (kPresets[(std::size_t) k96].name) + " (chime_9): its base bake " + baseFile
                                                 + " is missing from the plugin"
               && lib->preset (k107).bake == nullptr
               && lib->preset (k107).error == std::string (kPresets[(std::size_t) k107].name) + " (chime_10): its base bake " + baseFile
                                                  + " is missing from the plugin"
               && lib->preset (kPrimal).bake == nullptr && others,
           "the base missing: \"" + lib->preset (k96).error + "\", \"" + lib->preset (k107).error + "\"; the other presets load");

    // Refused, each with its reason.
    const auto& base = deltaTree.at ("base");
    const auto& entries = deltaTree.at ("entries");
    struct Case
    {
        const char* what;
        json::Value delta;
        std::string says;
    };
    const auto v2 = with (deltaTree, "format_version", json::Value::makeNumber (2));
    // The delta in format version 1: its entries without their EDGE SWELL loudness tables, which only version 2 holds.
    std::vector<std::pair<std::string, json::Value>> v1Entries;
    for (const auto& e : entries.object())
    {
        std::vector<std::pair<std::string, json::Value>> keep;
        for (const auto& m : e.second.object())
            if (m.first != "loudness_db_by_velocity")
                keep.push_back (m);
        v1Entries.emplace_back (e.first, json::Value::makeObject (std::move (keep)));
    }
    const auto v1 = with (with (deltaTree, "format_version", json::Value::makeNumber (1)), "entries",
                          json::Value::makeObject (std::move (v1Entries)));
    const auto& entries1 = v1.at ("entries");
    check (delta::resolve (v1, baseTree, file).isObject(), "the delta without its loudness tables resolves in format version 1");
    const Case cases[] = {
        { "another format version", with (deltaTree, "format_version", json::Value::makeNumber (3)), "format_version 3" },
        { "a base in a folder", with (deltaTree, "base", with (base, "file", json::Value::makeString ("../" + baseFile))), "no folder" },
        { "another base's modes", with (deltaTree, "base", with (base, "n_modes", json::Value::makeNumber (1599))), "1599 modes" },
        { "another base's frequencies",
          with (deltaTree, "base", with (base, "freq_hz_fnv1a64", json::Value::makeString ("0x0000000000000001"))), "checksum" },
        { "a value outside the delta's", with (deltaTree, "extra", json::Value::makeNumber (1)), "not 'extra'" },
        { "a top-level value it may not replace",
          with (deltaTree, "replace", with (deltaTree.at ("replace"), "shared", baseTree.at ("shared"))), "in replace, not 'shared'" },
        { "an entry value it may not replace",
          with (deltaTree, "entries", with (entries, "CTIP", with (entries.at ("CTIP"), "params", json::Value::makeObject ({})))),
          "in entry CTIP, not 'params'" },
        { "an entry the base lacks", with (deltaTree, "entries", with (entries, "NOPE", json::Value::makeObject ({}))), "no entry NOPE" },
        { "a removed value in version 1", with (v1, "replace", with (v1.at ("replace"), "tuning", json::Value::makeNull())),
          "format_version 1 cannot hold replace.tuning null" },
        { "a tunable value in version 1",
          with (v1, "entries", with (entries1, "CTIP", with (entries1.at ("CTIP"), "level_trim", json::Value::makeNumber (0.5)))),
          "format_version 1 cannot hold entry CTIP's level_trim" },
        { "a loudness table in version 1",
          with (v1, "entries", with (entries1, "CTIP", entries.at ("CTIP"))),
          "format_version 1 cannot hold entry CTIP's loudness_db_by_velocity" },
        { "a lock in version 1", with (v1, "base", with (base, "lock_fnv1a64", json::Value::makeString (delta::lock (baseTree)))),
          "format_version 1 cannot hold a lock" },
        { "a removed value it may not remove", with (v2, "replace", with (deltaTree.at ("replace"), "geometry", json::Value::makeNull())),
          "cannot remove" },
        { "a removed entry value it may not remove",
          with (v2, "entries", with (entries, "CTIP", with (entries.at ("CTIP"), "stack_row", json::Value::makeNull()))), "cannot remove" },
        { "a lock that does not match", with (v2, "base", with (base, "lock_fnv1a64", json::Value::makeString ("0x0000000000000001"))),
          "Rebuild " + file + " on purpose" },
    };
    for (const auto& c : cases)
    {
        std::string error;
        try
        {
            delta::resolve (c.delta, baseTree, file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        check (error.find (c.says) != std::string::npos, std::string ("refused: ") + c.what + ": \"" + error + "\"");
    }
    // Format version 2: null removes a value ("none"), an entry carries tunable values, the lock on the base.
    const auto lockValue = delta::lock (baseTree);
    const auto ctip2 = with (with (entries.at ("CTIP"), "level_trim", json::Value::makeNumber (0.5)), "skip_threshold", json::Value::makeNull());
    const auto delta2 = with (with (with (v2, "replace", with (deltaTree.at ("replace"), "tuning", json::Value::makeNull())), "entries",
                                     with (entries, "CTIP", ctip2)),
                               "base", with (base, "lock_fnv1a64", json::Value::makeString (lockValue)));
    const auto resolved2 = delta::resolve (delta2, baseTree, file);
    const auto slot = [] (const json::Value& bake, const char* entry) {
        for (const auto& s : bake.at ("slots").array())
            if (s.at ("name").string() == entry)
                return s;
        return json::Value::makeNull();
    };
    const auto ctip = slot (resolved2, "CTIP"), ctipBefore = slot (resolved, "CTIP");
    bool othersSame = true;
    for (const auto& s : resolved.at ("slots").array())
        if (s.at ("name").string() != "CTIP")
            othersSame = othersSame && json::equal (slot (resolved2, s.at ("name").string().c_str()), s);
    check (resolved2.find ("tuning") == nullptr && ctip.find ("skip_threshold") == nullptr && ctip.at ("level_trim").number() == 0.5
               && json::equal (ctip.at ("stack_row"), ctipBefore.at ("stack_row")) && othersSame
               && json::equal (resolved2.at ("shared"), resolved.at ("shared")) && json::equal (resolved2.at ("geometry"), resolved.at ("geometry")),
           "format_version 2: replace.tuning null removes the tuning block, an entry's null removes its value, an entry carries "
           "level_trim; the rest as version 1 resolves it");
    // The lock covers what a delta builds on, not what it may replace or an entry may carry: a re-tune of the base keeps it.
    auto retuned = with (baseTree, "tuning", json::Value::makeObject ({ { "output_gain_db", json::Value::makeNumber (-3.0) } }));
    {
        auto slots = baseTree.at ("slots").array();
        slots[0] = with (with (slots[0], "calib_scalar", json::Value::makeNumber (0.25)), "level_trim", json::Value::makeNumber (2.0));
        retuned = with (with (retuned, "slots", json::Value::makeArray (std::move (slots))), "notes", json::Value::makeString ("re-tuned"));
    }
    const auto refit = with (baseTree, "sample_rate", json::Value::makeNumber (baseTree.at ("sample_rate").number() + 1.0));
    std::string refused;
    try
    {
        delta::resolve (delta2, refit, file);
    }
    catch (const BakeError& e)
    {
        refused = e.what();
    }
    check (lockValue.size() == 18 && lockValue.rfind ("0x", 0) == 0 && delta::lock (retuned) == lockValue && delta::lock (refit) != lockValue
               && json::equal (delta::resolve (delta2, retuned, file).at ("shared"), resolved2.at ("shared"))
               && refused.find ("Rebuild " + file + " on purpose") != std::string::npos,
           "the lock " + lockValue + ": a re-tune of the base (tuning, notes, an entry's tunable values) keeps it; a refit "
           "(sample_rate) changes it and the delta is refused: \"" + refused + "\"");

    std::string chain, alone;
    try
    {
        delta::resolve (deltaTree, deltaTree, file);
    }
    catch (const BakeError& e)
    {
        chain = e.what();
    }
    try
    {
        loadBakeFromJson (deltaTree, file);
    }
    catch (const BakeError& e)
    {
        alone = e.what();
    }
    check (chain.find ("no chains of deltas") != std::string::npos, "refused: a delta of a delta: \"" + chain + "\"");
    check (alone.find ("part delta") != std::string::npos, "refused: a delta loaded without its base: \"" + alone + "\"");
}

// The 6", 7" and 10" chimes: part deltas of PRIMAL STACK's chime bake that carry the chime rule (`derive`), which the
// loader applies (docs/PORT_MAP.md, "CHIME STACKS").
void deriveChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("derive\n");
    const std::string baseFile = "primal_stack_chime.bake.json";
    const auto baseTree = json::parseFile (dir + "/" + baseFile);
    const auto base = loadBake (dir + "/" + baseFile);
    // The table in docs/PORT_MAP.md, "CHIME STACKS": each chime's lowest bank mode, its own modes and its modes
    // above 20 kHz (unexcited).
    struct Derived
    {
        const char* preset;
        int part;
        const char* file;
        double diameter, lowestHz;
        std::size_t ctip, cedge;
        int unexcited;
    };
    const Derived derived[] = {
        { "chime_stack_9_6", 1, "chime_stack_9_6_chime_6.bake.json", 6.0, 265.2, 251, 424, 219 },
        { "chime_stack_10_7", 0, "chime_stack_10_7_chime_10.bake.json", 10.0, 95.6, 329, 457, 0 },
        { "chime_stack_10_7", 1, "chime_stack_10_7_chime_7.bake.json", 7.0, 194.9, 298, 457, 94 },
    };
    for (const auto& c : derived)
    {
        const int k = presetIndex (c.preset);
        const auto tree = json::parseFile (dir + "/" + c.file);
        const auto* rule = tree.find ("derive");
        check (k >= 0 && partBakeFile (k, c.part) == std::string (c.file) && delta::isDelta (tree) && delta::baseFile (tree, c.file) == baseFile
                   && rule != nullptr && rule->at ("rule").string() == "chime-size" && rule->at ("diameter_in").number() == c.diameter
                   && rule->at ("reference_diameter_in").number() == 9.0,
               std::string (c.file) + ": a part delta of " + baseFile + " with the chime rule, " + fmt ("%g\"", c.diameter));
        if (k < 0)
            continue;
        const auto& part = library->preset (k).parts[(std::size_t) c.part];
        const auto fromFolder = loadBake (dir + "/" + c.file);
        check (part.bake != nullptr && part.basePacked != nullptr && part.bake->freqHz == fromFolder->freqHz
                   && part.bake->t60S == fromFolder->t60S && part.bake->excNorm == fromFolder->excNorm,
               std::string (c.file) + ": the library derives it from the base's packed bake as loadBake from the folder");
        if (part.bake == nullptr)
            continue;
        const auto& b = *part.bake;
        bool q = b.numModes == base->numModes, rising = true;
        int unexcited = 0;
        for (std::size_t i = 0; i < b.freqHz.size() && q; ++i)
        {
            const double f = b.freqHz[i], q0 = base->pythonT60S[i] * base->freqHz[i];
            q = std::abs (b.pythonT60S[i] * f - q0) <= 1e-12 * q0;
            rising = rising && (i == 0 || f > b.freqHz[i - 1]);
            unexcited += int (b.excNorm[i] == 0.0 && base->excNorm[i] != 0.0 && f > 20000.0);
        }
        std::size_t ctip = 0, cedge = 0;
        for (const auto& s : b.slots)
        {
            if (s.name == "CTIP")
                ctip = s.ownModes.index.size();
            if (s.name == "CEDGE")
                cedge = s.ownModes.index.size();
        }
        check (q && rising && std::abs (b.freqHz[0] - c.lowestHz) < 0.05 && ctip == c.ctip && cedge == c.cedge && unexcited == c.unexcited
                   && b.geometry.diameterIn == c.diameter,
               std::string (c.file) + ": " + fmt ("lowest mode %.1f Hz", b.freqHz[0]) + ", own modes " + std::to_string (ctip) + " / "
                   + std::to_string (cedge) + ", " + std::to_string (unexcited) + " above 20 kHz unexcited, every mode's T60 x f kept");
        const auto at0 = library->atPitch (k, c.part, 0.0), at3 = library->atPitch (k, c.part, 3.0);
        check (at0->freqHz == b.freqHz && at3->stack.builtPitch == 3.0 && std::abs (at3->freqHz[0] / b.freqHz[0] - std::pow (2.0, 0.25)) < 1e-12,
               std::string (c.file) + ": atPitch derives first, then the pitch rule");
    }

    // Refused, each with its reason.
    const std::string file = derived[0].file;
    const auto tree = json::parseFile (dir + "/" + file);
    const auto& rule = tree.at ("derive");
    struct Case
    {
        const char* what;
        json::Value delta;
        json::Value base;
        const char* says;
    };
    const Case cases[] = {
        { "another rule", with (tree, "derive", with (rule, "rule", json::Value::makeString ("bell-size"))), baseTree, "knows the rule" },
        { "a diameter of 0", with (tree, "derive", with (rule, "diameter_in", json::Value::makeNumber (0))), baseTree, "above 0" },
        { "a value the rule does not take", with (tree, "derive", with (rule, "density", json::Value::makeNumber (8600))), baseTree,
          "in derive, not 'density'" },
        { "a base with doublets", tree, with (baseTree, "doublets", json::Value::makeObject ({ { "twins", json::Value::makeArray ({}) } })),
          "has a doublets block" },
    };
    for (const auto& c : cases)
    {
        std::string error;
        try
        {
            delta::resolve (c.delta, c.base, file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        check (error.find (c.says) != std::string::npos, std::string ("refused: ") + c.what + ": \"" + error + "\"");
    }
}

// ---------------------------------------------------------------------------------------------
// How many doubles apart x and y are; -1 for a different sign or a value that is not finite (unless equal).
long long ulpsApart (double x, double y)
{
    if (x == y)
        return 0;
    if (! std::isfinite (x) || ! std::isfinite (y))
        return -1;
    std::int64_t ix, iy;
    std::memcpy (&ix, &x, sizeof ix);
    std::memcpy (&iy, &y, sizeof iy);
    if ((ix < 0) != (iy < 0))
        return -1;
    return ix > iy ? ix - iy : iy - ix;
}

// A resolved bake without its EDGE SWELL data: each entry's loudness table and the six swell values in its tuning block
// (an articulation that holds nothing else goes with them), which the presets/ bakes the owner approved predate (docs/TUNING.md, "EDGE SWELL").
json::Value withoutSwell (const json::Value& bake)
{
    const auto drop = [] (const json::Value& object, bool (*gone) (const std::string&))
    {
        std::vector<std::pair<std::string, json::Value>> keep;
        for (const auto& m : object.object())
            if (! gone (m.first))
                keep.push_back (m);
        return json::Value::makeObject (std::move (keep));
    };
    std::vector<json::Value> slots;
    for (const auto& slot : bake.at ("slots").array())
        slots.push_back (drop (slot, [] (const std::string& k) { return k == "loudness_db_by_velocity"; }));
    auto out = with (bake, "slots", json::Value::makeArray (std::move (slots)));
    if (const auto* tuning = bake.find ("tuning"); tuning != nullptr && tuning->isObject())
        if (const auto* arts = tuning->find ("articulations"); arts != nullptr && arts->isObject())
        {
            std::vector<std::pair<std::string, json::Value>> kept;
            for (const auto& [name, values] : arts->object())
            {
                auto rest = drop (values, [] (const std::string& k) { return k.rfind ("swell_", 0) == 0; });
                if (! rest.object().empty() || values.object().empty()) // an articulation that held only the swell values goes
                    kept.emplace_back (name, std::move (rest));
            }
            out = with (out, "tuning", with (*tuning, "articulations", json::Value::makeObject (std::move (kept))));
        }
    return out;
}

// a against b, every number bit for bit and the keys in order, but for the splash rule's eight arrays (computed with
// log, exp and pow; the hats rule's knots' envelopes and weights too, up to 4096), whose values may differ by up
// to 64 units in the last place (their checksums then differ too),
// and each entry's skip_threshold (measured after the full bake). The first difference's path, or empty; `worst`
// gets the largest difference in the eight arrays.
std::string splashCompare (const json::Value& a, const json::Value& b, const std::string& where, long long& worst)
{
    static const char* const loose[] = { "shared.t60_s", "shared.exc_norm", "shared.edge_weight", "shared.bell_weight",
                                         "shared.mode_step_re", "shared.mode_step_im", "edge_npz.velw", "edge_npz.envelopes" };
    // The hats rule's: each hi-hat knot's envelopes and weights (15" RAVEN HIHATS).
    static const char* const knotLoose[] = { "].stick", "].raw", "].stick_free", "].weights", "].weights_free" };
    const auto knotArray = [&] {
        if (where.rfind ("hihat.knots[", 0) != 0)
            return false;
        for (const char* k : knotLoose)
            if (where.size() >= std::strlen (k) && where.compare (where.size() - std::strlen (k), std::string::npos, k) == 0)
                return true;
        return false;
    };
    if ((std::find (std::begin (loose), std::end (loose), where) != std::end (loose) || knotArray()) && a.isObject() && b.isObject())
    {
        const auto& x = a.at ("data").array();
        const auto& y = b.at ("data").array();
        if (! json::equal (a.at ("shape"), b.at ("shape")) || x.size() != y.size())
            return where + " (shape)";
        // The hats rule's knot arrays 4096 (about 1e-12 relative): its smoothing sums dozens of dB values and pow amplifies
        // their last bits, most near a band's floor (macOS's libm gave 65 units there, Linux's 0); the others 64.
        const long long limit = knotArray() ? 4096 : 64;
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const long long n = ulpsApart (x[i].number(), y[i].number());
            if (n < 0 || n > limit)
                return where + ".data[" + std::to_string (i) + "] (more than " + std::to_string (limit) + " units in the last place)";
            worst = std::max (worst, n);
        }
        return {};
    }
    if (a.type() != b.type())
        return where + " (type)";
    if (a.isObject())
    {
        const auto& x = a.object();
        const auto& y = b.object();
        if (x.size() != y.size())
            return where + " (keys)";
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            if (x[i].first != y[i].first)
                return where + " (keys)";
            if (x[i].first == "skip_threshold" && where.rfind ("slots[", 0) == 0)
                continue;
            const auto d = splashCompare (x[i].second, y[i].second, where.empty() ? x[i].first : where + "." + x[i].first, worst);
            if (! d.empty())
                return d;
        }
        return {};
    }
    if (a.isArray())
    {
        const auto& x = a.array();
        const auto& y = b.array();
        if (x.size() != y.size())
            return where + " (length)";
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const auto d = splashCompare (x[i], y[i], where + "[" + std::to_string (i) + "]", worst);
            if (! d.empty())
                return d;
        }
        return {};
    }
    if (a.isNumber())
        return ulpsApart (a.number(), b.number()) == 0 && std::signbit (a.number()) == std::signbit (b.number()) ? std::string() : where;
    return json::equal (a, b) ? std::string() : where;
}

// 10" SPLASH, 8" SPLASH and 6" SPLASH (docs/PORT_MAP.md, "SPLASHES"): each a whole preset whose bake is a part delta of
// 16" THIN CRASH's with the splash rule, its own tuning block and every entry's own values, and a lock on the crash.
void splashChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("splashes\n");
    const std::string baseFile = "azcrash.bake.json";
    const auto baseTree = json::parseFile (dir + "/" + baseFile);
    const int crash = presetIndex ("azcrash");
    const char* const ids[] = { "splash_10", "splash_8", "splash_6" };
    const double diameters[] = { 10.0, 8.0, 6.0 };
    for (int n = 0; n < 3; ++n)
    {
        const std::string id = ids[n], file = id + ".bake.json";
        const int k = presetIndex (ids[n]);
        const auto tree = json::parseFile (dir + "/" + file);
        const auto* rule = tree.find ("derive");
        const auto* lock = tree.at ("base").find ("lock_fnv1a64");
        bool rows = k >= 0;
        for (int s = 0; rows && s < kNumSlots; ++s)
        {
            const auto& slot = kPresets[(std::size_t) k].slots[(std::size_t) s];
            rows = s == 1 || s == 2 ? std::string (slot.tipEntry) == (s == 1 ? "BOW" : "EDGE") && slot.tipEntry == std::string (slot.shoulderEntry)
                                    : ! rowPlays (k, s);
        }
        check (k >= 0 && crash >= 0 && partCount (k) == 1 && kPresets[(std::size_t) k].numParts == 0 && partBakeFile (k, 0) == file && rows
                   && ! kPresets[(std::size_t) k].blendKnobs && delta::isDelta (tree) && delta::baseFile (tree, file) == baseFile
                   && tree.at ("format_version").number() == 2.0 && rule != nullptr && rule->at ("rule").string() == "splash"
                   && lock != nullptr && lock->string() == delta::lock (baseTree),
               file + ": a whole preset, two rows (BOW, EDGE), a part delta of " + baseFile + " (format_version 2) with the splash rule and "
                   + "the crash's lock " + (lock != nullptr ? lock->string() : std::string ("(none)")));
        if (k < 0 || crash < 0)
            continue;

        // Resolved, against the full bake the owner approved (presets/, locked): every value the same, the rule's eight arrays
        // within 64 units in the last place, the entries' skip thresholds measured since, EDGE SWELL's tables and values aside.
        const auto resolved = delta::resolve (tree, baseTree, file);
        const auto full = json::parseFile (dir + "/../../presets/" + id + "/base/" + file);
        long long worst = 0;
        const auto diff = splashCompare (withoutSwell (resolved), full, "", worst);
        check (diff.empty(), file + ": resolves to presets/" + id + "/base/" + file + ", the rule's arrays within "
                                 + std::to_string (worst) + " units in the last place, every other value bit for bit, EDGE SWELL's "
                                 + "tables and values aside" + (diff.empty() ? "" : " (differs at " + diff + ")"));
        bool own = true;
        for (const auto& slot : resolved.at ("slots").array())
            for (const char* key : { "calib_scalar", "level_trim", "skip_threshold" })
                own = own && slot.find (key) != nullptr;
        own = own && tree.at ("entries").object().size() == resolved.at ("slots").array().size();
        for (const auto& [name, entry] : tree.at ("entries").object())
            for (const char* key : { "calib_scalar", "level_trim", "skip_threshold", "excitation_band_gains_db", "onset_shift", "attack_band_gains" })
                own = own && entry.find (key) != nullptr;
        check (own && tree.at ("replace").find ("tuning") != nullptr && tree.at ("replace").find ("notes") != nullptr,
               file + ": its replace holds the tuning block and the notes, its entries every tunable value (or null)");

        // The library: the preset from its delta and the crash's packed bake, as loadBake makes it from the folder.
        const auto& p = library->preset (k);
        const auto fromFolder = loadBake (dir + "/" + file);
        check (p.bake != nullptr && p.error.empty() && p.bake->freqHz == fromFolder->freqHz
                   && p.bake->t60S == fromFolder->t60S && p.bake->excNorm == fromFolder->excNorm && p.bake->numModes == 900
                   && p.bake->geometry.diameterIn == diameters[n]
                   && p.bake->tuning.cymbal.outputGainDb == resolved.at ("tuning").at ("cymbal").at ("output_gain_db").number()
                   && p.bake->tuning.cymbal.outputGainDb != library->preset (crash).bake->tuning.cymbal.outputGainDb,
               file + ": the library resolves it from the crash's packed bake as loadBake from the folder, 900 modes, "
                   + fmt ("%g\"", diameters[n]) + fmt (", OUTPUT GAIN %+.2f dB", p.bake->tuning.cymbal.outputGainDb));
        if (p.bake == nullptr)
            continue;

        // It plays: BOW and EDGE through the note map, as any preset.
        {
            CymbalInstrument c (library);
            NoteMap notes (c);
            c.setPreset (k);
            c.prepare (48000.0);
            std::vector<float> l (256), r (256);
            float peak[2] = {};
            for (int row = 1; row <= 2; ++row)
                for (int b = 0; b < 188; ++b) // a second each
                {
                    c.beginBlock (l.data(), r.data(), 256, {});
                    notes.beginBlock();
                    if (b == 0)
                        notes.noteOn (16, notes.slotNote (k, row), 100, 0);
                    c.endBlock();
                    HitEvent e;
                    while (c.popHit (e)) {}
                    for (int i = 0; i < 256; ++i)
                        peak[row - 1] = std::max ({ peak[row - 1], std::abs (l[(std::size_t) i]), std::abs (r[(std::size_t) i]) });
                }
            check (peak[0] > 0.005f && peak[1] > peak[0] && peak[1] < 1.0f,
                   file + ": BOW and EDGE play through the note map (peaks " + fmt ("%.3f", peak[0]) + fmt (" and %.3f)", peak[1]));
        }

        // It tunes on its own: a splash's values never reach the crash, nor the crash's the splash.
        {
            CymbalInstrument c (library);
            c.setPreset (k);
            c.prepare (48000.0);
            const int edge = p.bake->slotIndex ("EDGE");
            const auto crashBefore = c.tuning (crash);
            auto t = c.tuning (k);
            const bool fromBake = t.cymbal.outputGainDb == p.bake->tuning.cymbal.outputGainDb;
            t.cymbal.outputGainDb += 2.0;
            t.articulations[(std::size_t) edge].levelDb = 1.5;
            c.setTuning (k, t);
            const auto crashAfter = c.tuning (crash);
            auto tc = crashAfter;
            tc.cymbal.outputGainDb -= 4.0;
            c.setTuning (crash, tc);
            const auto mine = c.tuning (k);
            check (fromBake && crashAfter.cymbal.outputGainDb == crashBefore.cymbal.outputGainDb
                       && crashAfter.articulations[(std::size_t) edge].levelDb == crashBefore.articulations[(std::size_t) edge].levelDb
                       && mine.cymbal.outputGainDb == t.cymbal.outputGainDb && mine.articulations[(std::size_t) edge].levelDb == 1.5,
                   file + ": its tuning starts at its own bake's and tunes on its own (the crash's never moves with it, nor it with the crash's)");
        }

        // A re-tune of the crash's bake (its tuning block, notes and every entry's tunable values) never reaches the splash:
        // the same tree, the lock kept. A refit or re-bake of the crash is refused, naming the splash.
        const auto& crashTuning = baseTree.at ("tuning");
        auto retuned = with (baseTree, "tuning", with (crashTuning, "cymbal", with (crashTuning.at ("cymbal"), "output_gain_db",
                                                                                     json::Value::makeNumber (-3.0))));
        retuned = with (retuned, "notes", json::Value::makeString ("re-tuned"));
        std::vector<json::Value> slots;
        for (const auto& slot : baseTree.at ("slots").array())
            slots.push_back (with (with (slot, "calib_scalar", json::Value::makeNumber (0.5)), "level_trim",
                                   with (slot.at ("level_trim"), "gain_db", json::Value::makeNumber (2.0))));
        retuned = with (retuned, "slots", json::Value::makeArray (slots));
        bool same = false;
        try
        {
            same = json::equal (delta::resolve (tree, retuned, file), resolved);
        }
        catch (const BakeError&) {}
        check (same, file + ": a re-tune of the crash (its tuning block, notes, every entry's calibration and level trim) leaves it as it was");
        std::string error;
        try
        {
            delta::resolve (tree, with (baseTree, "sample_rate", json::Value::makeNumber (48000.0)), file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        check (error.find ("Rebuild " + file + " on purpose") != std::string::npos,
               file + ": a re-bake of the crash is refused: \"" + error.substr (0, 120) + "...\"");
    }
}

// 18" CHINA LOW (docs/PORT_MAP.md, "18\" CHINA LOW"): a whole preset whose bake is a part delta of 22" SWISH's with the
// china rule, its own tuning block (its EDGE with VELOCITY RANGE +9 dB) and every entry's own values, and a lock on SWISH.
void chinaChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("china\n");
    const std::string baseFile = "swish.bake.json", id = "china_18_low", file = id + ".bake.json";
    const auto baseTree = json::parseFile (dir + "/" + baseFile);
    const int swish = presetIndex ("swish");
    const int k = presetIndex (id.c_str());
    const auto tree = json::parseFile (dir + "/" + file);
    const auto* rule = tree.find ("derive");
    const auto* lock = tree.at ("base").find ("lock_fnv1a64");
    bool rows = k >= 0 && swish >= 0;
    for (int s = 0; rows && s < kNumSlots; ++s)
    {
        const auto& mine = kPresets[(std::size_t) k].slots[(std::size_t) s];
        const auto& theirs = kPresets[(std::size_t) swish].slots[(std::size_t) s];
        rows = std::string (mine.tipEntry) == theirs.tipEntry && std::string (mine.shoulderEntry) == theirs.shoulderEntry
               && mine.stick == theirs.stick && mine.defaultStick == theirs.defaultStick;
    }
    rows = rows && kPresets[(std::size_t) k].blendKnobs == kPresets[(std::size_t) swish].blendKnobs
           && std::string (kPresets[(std::size_t) k].blend1Left) == kPresets[(std::size_t) swish].blend1Left;
    check (rows && partCount (k) == 1 && kPresets[(std::size_t) k].numParts == 0 && partBakeFile (k, 0) == file
               && delta::isDelta (tree) && delta::baseFile (tree, file) == baseFile && tree.at ("format_version").number() == 2.0
               && rule != nullptr && rule->at ("rule").string() == "china" && lock != nullptr && lock->string() == delta::lock (baseTree),
           file + ": a whole preset with SWISH's five rows, entries, sticks and blend knobs, a part delta of " + baseFile
               + " (format_version 2) with the china rule and SWISH's lock " + (lock != nullptr ? lock->string() : std::string ("(none)")));
    if (k < 0 || swish < 0)
        return;

    // Resolved, against the full bake the owner approved (presets/, locked): every value the same, the rule's eight arrays
    // within 64 units in the last place, the entries' skip thresholds measured since, EDGE SWELL's tables and values aside.
    // The notes are the delta's own: the full bake's, with the owner's name left out.
    const auto resolved = delta::resolve (tree, baseTree, file);
    const auto full = json::parseFile (dir + "/../../presets/" + id + "/base/" + file);
    long long worst = 0;
    const auto diff = splashCompare (withoutSwell (resolved), with (full, "notes", tree.at ("replace").at ("notes")), "", worst);
    check (diff.empty() && resolved.find ("chain") == nullptr && baseTree.find ("chain") != nullptr,
           file + ": resolves to presets/" + id + "/base/" + file + ", the rule's arrays within " + std::to_string (worst)
               + " units in the last place, every other value bit for bit, EDGE SWELL's tables and values aside, SWISH's sizzle "
               + "chain removed" + (diff.empty() ? "" : " (differs at " + diff + ")"));
    bool own = tree.at ("entries").object().size() == resolved.at ("slots").array().size();
    for (const auto& [name, entry] : tree.at ("entries").object())
        for (const char* key : { "calib_scalar", "level_trim", "skip_threshold", "excitation_band_gains_db", "onset_shift", "attack_band_gains" })
            own = own && entry.find (key) != nullptr;
    for (const char* key : { "preset", "notes", "tuning", "geometry" })
        own = own && tree.at ("replace").find (key) != nullptr;
    check (own, file + ": its replace holds the preset, notes, tuning block and geometry, its entries every tunable value (or null)");

    // The library: the preset from its delta and SWISH's packed bake, as loadBake makes it from the folder.
    const auto& p = library->preset (k);
    const auto fromFolder = loadBake (dir + "/" + file);
    check (p.bake != nullptr && p.error.empty() && p.bake->freqHz == fromFolder->freqHz && p.bake->t60S == fromFolder->t60S
               && p.bake->excNorm == fromFolder->excNorm && p.bake->numModes == 900 && p.bake->geometry.diameterIn == 18.0
               && ! p.bake->chain.present && library->preset (swish).bake->chain.present
               && p.bake->tuning.cymbal.outputGainDb == resolved.at ("tuning").at ("cymbal").at ("output_gain_db").number(),
           file + ": the library resolves it from SWISH's packed bake as loadBake from the folder, 900 modes, 18\", no sizzle chain"
               + (p.bake != nullptr ? fmt (", OUTPUT GAIN %+.2f dB", p.bake->tuning.cymbal.outputGainDb) : std::string()));
    if (p.bake == nullptr)
        return;
    const int edge = p.bake->slotIndex ("EDGE");
    bool range = edge >= 0;
    for (int a = 0; range && a < (int) p.bake->slots.size(); ++a)
        range = p.bake->tuning.articulations[(std::size_t) a].velRangeDb == (a == edge ? 9.0 : 0.0);
    check (range, file + ": VELOCITY RANGE +9 dB on its EDGE, 0 on every other entry");

    // It plays: its five rows through the note map, as SWISH.
    {
        CymbalInstrument c (library);
        NoteMap notes (c);
        c.setPreset (k);
        c.prepare (48000.0);
        std::vector<float> l (256), r (256);
        float peak[5] = {};
        for (int row = 0; row < 5; ++row)
            for (int b = 0; b < 188; ++b) // a second each
            {
                c.beginBlock (l.data(), r.data(), 256, {});
                notes.beginBlock();
                if (b == 0)
                    notes.noteOn (16, notes.slotNote (k, row), 100, 0);
                c.endBlock();
                HitEvent e;
                while (c.popHit (e)) {}
                for (int i = 0; i < 256; ++i)
                    peak[row] = std::max ({ peak[row], std::abs (l[(std::size_t) i]), std::abs (r[(std::size_t) i]) });
            }
        bool ok = true;
        std::string text;
        for (float x : peak)
        {
            ok = ok && x > 0.005f && x < 1.0f;
            text += fmt (" %.3f", x);
        }
        check (ok, file + ": BELL, BOW, EDGE, BELL2 and BOW2 play through the note map (peaks" + text + ")");
    }

    // It tunes on its own: the china's values never reach SWISH, nor SWISH's the china.
    {
        CymbalInstrument c (library);
        c.setPreset (k);
        c.prepare (48000.0);
        const auto swishBefore = c.tuning (swish);
        auto t = c.tuning (k);
        const bool fromBake = t.cymbal.outputGainDb == p.bake->tuning.cymbal.outputGainDb && t.articulations[(std::size_t) edge].velRangeDb == 9.0;
        t.cymbal.outputGainDb += 2.0;
        t.articulations[(std::size_t) edge].levelDb = 1.5;
        t.articulations[(std::size_t) edge].velRangeDb = 12.0;
        c.setTuning (k, t);
        const auto swishAfter = c.tuning (swish);
        auto ts = swishAfter;
        ts.cymbal.outputGainDb -= 4.0;
        c.setTuning (swish, ts);
        const auto mine = c.tuning (k);
        check (fromBake && swishAfter.cymbal.outputGainDb == swishBefore.cymbal.outputGainDb
                   && swishAfter.articulations[(std::size_t) edge].levelDb == swishBefore.articulations[(std::size_t) edge].levelDb
                   && swishAfter.articulations[(std::size_t) edge].velRangeDb == 0.0 && mine.cymbal.outputGainDb == t.cymbal.outputGainDb
                   && mine.articulations[(std::size_t) edge].levelDb == 1.5 && mine.articulations[(std::size_t) edge].velRangeDb == 12.0,
               file + ": its tuning starts at its own bake's and tunes on its own (SWISH's never moves with it, nor it with SWISH's)");
    }

    // A re-tune of SWISH's bake (its tuning block, notes and every entry's tunable values) never reaches the china: the same
    // tree, the lock kept. A refit or re-bake of SWISH is refused, naming the china.
    const auto& swishTuning = baseTree.at ("tuning");
    auto retuned = with (baseTree, "tuning", with (swishTuning, "cymbal", with (swishTuning.at ("cymbal"), "output_gain_db",
                                                                                 json::Value::makeNumber (-3.0))));
    retuned = with (retuned, "notes", json::Value::makeString ("re-tuned"));
    std::vector<json::Value> slots;
    for (const auto& slot : baseTree.at ("slots").array())
        slots.push_back (with (with (slot, "calib_scalar", json::Value::makeNumber (0.5)), "level_trim",
                               with (slot.at ("level_trim"), "gain_db", json::Value::makeNumber (2.0))));
    retuned = with (retuned, "slots", json::Value::makeArray (slots));
    bool same = false;
    try
    {
        same = json::equal (delta::resolve (tree, retuned, file), resolved);
    }
    catch (const BakeError&) {}
    check (same, file + ": a re-tune of SWISH (its tuning block, notes, every entry's calibration and level trim) leaves it as it was");
    const auto refused = [&] (const json::Value& d, const json::Value& b) {
        std::string error;
        try
        {
            delta::resolve (d, b, file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        return error;
    };
    const auto rebake = refused (tree, with (baseTree, "sample_rate", json::Value::makeNumber (48000.0)));
    check (rebake.find ("Rebuild " + file + " on purpose") != std::string::npos,
           file + ": a re-bake of SWISH is refused: \"" + rebake.substr (0, 120) + "...\"");

    // The china rule refuses a base it cannot derive from, and rule data it does not know (the delta without its lock, so that
    // the rule itself is reached), each with its reason.
    std::vector<std::pair<std::string, json::Value>> unlockedBase;
    for (const auto& m : tree.at ("base").object())
        if (m.first != "lock_fnv1a64")
            unlockedBase.push_back (m);
    const auto unlocked = with (tree, "base", json::Value::makeObject (unlockedBase));
    std::vector<std::pair<std::string, json::Value>> noEdge;
    for (const auto& m : baseTree.object())
        if (m.first != "edge_npz")
            noEdge.push_back (m);
    const auto& explode = rule->at ("explode");
    struct Case
    {
        const char* what;
        json::Value delta;
        json::Value base;
        const char* says;
    };
    const Case cases[] = {
        { "a base with doublets", unlocked, with (baseTree, "doublets", json::Value::makeObject ({ { "twins", json::Value::makeArray ({}) } })),
          "has a doublets block" },
        { "a base with a hi-hat block", unlocked, with (baseTree, "hihat", json::Value::makeObject ({})), "has a hihat block" },
        { "a base with added modes", unlocked, with (baseTree, "added_modes", json::Value::makeObject ({})), "has a added_modes block" },
        { "a base without its recorded edge", unlocked, json::Value::makeObject (noEdge), "recorded edge (edge_npz and edge_tail)" },
        { "a value the rule does not take", with (unlocked, "derive", with (*rule, "density", json::Value::makeNumber (8600))), baseTree,
          "in derive, not 'density'" },
        { "an explosive edge from velocity 1", with (unlocked, "derive", with (*rule, "explode", with (explode, "v_from", json::Value::makeNumber (1.0)))),
          baseTree, "v_from must be below 1" },
    };
    for (const auto& c : cases)
    {
        const auto error = refused (c.delta, c.base);
        check (error.find (c.says) != std::string::npos, file + ": the china rule refuses " + c.what + ": \"" + error + "\"");
    }
}

// 15" RAVEN HIHATS (docs/PORT_MAP.md, "15\" RAVEN HIHATS"): a whole preset, its rows and notes 14" HI HATS'. Since
// 2026-12-25 its bake is a full hi-hat bake of its own, made from 14" THIN DARK HI HATS' data (1471 modes, 15"); until then
// a part delta of 14" HI HATS' with the hats rule (a re-voice of its knots, its modes as they are), its own tuning block
// (OUTPUT GAIN, TIP OPEN TICK) and every entry's own values (ATTACK GAIN on the stick rows), and a lock on 14" HI HATS.
// That delta is kept for the hats rule's checks (presets/raven_hihats_15/delta/), which run on it as before.
// a against b, every number bit for bit and the keys in order, but for the arrays the hats-voice rule computes (with log,
// exp, pow, log10, cos and sin), whose values may differ by up to 4096 units in the last place. The first difference's
// path, or empty; `worst` gets the largest difference in them.
std::string hatsVoiceCompare (const json::Value& a, const json::Value& b, const std::string& where, long long& worst)
{
    static const char* const loose[] = { "shared.freq_hz", "shared.t60_s", "shared.exc_norm", "shared.mode_step_re", "shared.mode_step_im",
                                         "hihat.rate_knots.rates", "hihat.bell.gains" };
    static const char* const knotLoose[] = { "].stick", "].raw", "].stick_free", "].weights", "].weights_free", "].level_db" };
    const auto knotArray = [&] {
        if (where.rfind ("hihat.knots[", 0) != 0)
            return false;
        for (const char* k : knotLoose)
            if (where.size() >= std::strlen (k) && where.compare (where.size() - std::strlen (k), std::string::npos, k) == 0)
                return true;
        return false;
    };
    if ((std::find (std::begin (loose), std::end (loose), where) != std::end (loose) || knotArray()) && a.isObject() && b.isObject())
    {
        const auto& x = a.at ("data").array();
        const auto& y = b.at ("data").array();
        if (! json::equal (a.at ("shape"), b.at ("shape")) || x.size() != y.size())
            return where + " (shape)";
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const long long n = ulpsApart (x[i].number(), y[i].number());
            if (n < 0 || n > 4096)
                return where + ".data[" + std::to_string (i) + "] (more than 4096 units in the last place)";
            worst = std::max (worst, n);
        }
        return {};
    }
    if (a.type() != b.type())
        return where + " (type)";
    if (a.isObject())
    {
        const auto& x = a.object();
        const auto& y = b.object();
        if (x.size() != y.size())
            return where + " (keys)";
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            if (x[i].first != y[i].first)
                return where + " (keys)";
            const auto d = hatsVoiceCompare (x[i].second, y[i].second, where.empty() ? x[i].first : where + "." + x[i].first, worst);
            if (! d.empty())
                return d;
        }
        return {};
    }
    if (a.isArray())
    {
        const auto& x = a.array();
        const auto& y = b.array();
        if (x.size() != y.size())
            return where + " (length)";
        for (std::size_t i = 0; i < x.size(); ++i)
        {
            const auto d = hatsVoiceCompare (x[i], y[i], where + "[" + std::to_string (i) + "]", worst);
            if (! d.empty())
                return d;
        }
        return {};
    }
    return json::equal (a, b) ? std::string() : where;
}

void ravenHatsChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("15\" raven hihats\n");
    const std::string baseFile = "hihat.bake.json", id = "raven_hihats_15", file = id + ".bake.json";
    const auto baseTree = json::parseFile (dir + "/" + baseFile);
    const int hats = presetIndex ("hihat");
    const int k = presetIndex (id.c_str());
    const auto tree = json::parseFile (dir + "/../../presets/" + id + "/delta/" + file); // the hats rule's delta (until 2026-12-25)
    const auto ownTree = json::parseFile (dir + "/" + file); // the compiled-in delta of 14" THIN DARK HI HATS (the hats-voice rule)
    const std::string darkFile = "thin_dark_hihats_14.bake.json";
    const auto darkTree = json::parseFile (dir + "/" + darkFile);
    const int dark = presetIndex ("thin_dark_hihats_14");
    const auto* rule = tree.find ("derive");
    const auto* lock = tree.at ("base").find ("lock_fnv1a64");
    const auto* voice = ownTree.find ("derive");
    const auto* darkLock = ownTree.find ("base") != nullptr ? ownTree.at ("base").find ("lock_fnv1a64") : nullptr;
    bool rows = k == hats + 1 && hats >= 0;
    for (int s = 0; rows && s < kNumSlots; ++s)
    {
        const auto& mine = kPresets[(std::size_t) k].slots[(std::size_t) s];
        const auto& theirs = kPresets[(std::size_t) hats].slots[(std::size_t) s];
        rows = std::string (mine.tipEntry) == theirs.tipEntry && std::string (mine.shoulderEntry) == theirs.shoulderEntry
               && mine.stick == theirs.stick && mine.defaultStick == theirs.defaultStick && mine.defaultNote == theirs.defaultNote;
    }
    const auto& me = kPresets[(std::size_t) std::max (k, 0)];
    const auto& them = kPresets[(std::size_t) std::max (hats, 0)];
    rows = rows && me.pedal && me.ownNotes == them.ownNotes && me.blendKnobs == them.blendKnobs && hatBlend (k)
           && presetCategory (k) == CymbalCategory::hiHat;
    check (rows && partCount (k) == 1 && me.numParts == 0 && partBakeFile (k, 0) == file,
           file + ": a whole preset right after 14\" HI HATS, a HI HAT with its five rows, entries, sticks, notes, pedal and "
               + "Blend Position controls");
    check (delta::isDelta (ownTree) && delta::baseFile (ownTree, file) == darkFile && ownTree.at ("format_version").number() == 2.0
               && voice != nullptr && voice->at ("rule").string() == "hats-voice" && darkLock != nullptr && darkLock->string() == delta::lock (darkTree),
           file + ": a delta of " + darkFile + " by the hats-voice rule (format_version 2, since 2026-12-25), 14\" THIN DARK HI HATS' lock "
               + (darkLock != nullptr ? darkLock->string() : std::string ("(none)")));
    check (delta::isDelta (tree) && delta::baseFile (tree, file) == baseFile && tree.at ("format_version").number() == 2.0 && rule != nullptr
               && rule->at ("rule").string() == "hats" && lock != nullptr && lock->string() == delta::lock (baseTree),
           "presets/" + id + "/delta/" + file + ": the hats rule's delta of " + baseFile + " (format_version 2), 14\" HI HATS' lock "
               + (lock != nullptr ? lock->string() : std::string ("(none)")));
    if (k < 0 || hats < 0 || dark < 0 || voice == nullptr)
        return;

    // Resolved against 14" THIN DARK HI HATS, against its full bake (presets/, locked): every value the same, the rule's
    // arrays within 4096 units in the last place.
    const auto voiced = delta::resolve (ownTree, darkTree, file);
    {
        // Its tuning block as approved, with the pedal's values every hi-hat has had since 2026-12-28 (the owner, with the
        // FD-9 on a trigger module: SPLASH WINDOW 50 ms, SPLASH REOPEN 50 %, FOOT RE-ARM 30 %; docs/PORT_MAP.md, "Hi-hat").
        const auto approved = json::parseFile (dir + "/../../presets/" + id + "/dark/" + file);
        auto cymbal = approved.at ("tuning").at ("cymbal");
        for (const auto& [key, value] : { std::pair<const char*, double> { "hh_splash_window_ms", 50.0 }, { "hh_splash_reopen", 50.0 },
                                          { "hh_foot_rearm", 30.0 } })
            cymbal = with (cymbal, key, json::Value::makeNumber (value));
        const auto full = with (approved, "tuning", with (approved.at ("tuning"), "cymbal", cymbal));
        long long worst = 0;
        const auto diff = hatsVoiceCompare (voiced, full, "", worst);
        check (diff.empty() && voiced.at ("n_modes").number() == 1471.0 && darkTree.at ("n_modes").number() == 2042.0,
               file + ": resolves to presets/" + id + "/dark/" + file + " (its pedal values since 2026-12-28), 1471 of the dark hats' 2042 modes, the rule's arrays within "
                   + std::to_string (worst) + " units in the last place, every other value bit for bit"
                   + (diff.empty() ? "" : " (differs at " + diff + ")"));
        bool own = ownTree.at ("entries").object().size() == voiced.at ("slots").array().size();
        for (const auto& [name, entry] : ownTree.at ("entries").object())
            for (const char* key : { "calib_scalar", "level_trim", "skip_threshold", "excitation_band_gains_db", "onset_shift", "attack_band_gains",
                                     "loudness_db_by_velocity" })
                own = own && entry.find (key) != nullptr;
        for (const char* key : { "preset", "notes", "tuning", "geometry" })
            own = own && ownTree.at ("replace").find (key) != nullptr;
        check (own, file + ": its replace holds the preset, notes, tuning block and geometry, its entries every tunable value, skip "
                          + "threshold and loudness table (or null): no re-tune of the dark hats reaches it");
    }

    // The hats rule's delta of 14" HI HATS (until 2026-12-25), resolved against the full bake the owner approved (presets/, locked): every value the same, the rule's arrays within
    // 4096 units in the last place, the entries' skip thresholds and loudness tables measured since.
    const auto resolved = delta::resolve (tree, baseTree, file);
    const auto full = json::parseFile (dir + "/../../presets/" + id + "/base/" + file);
    long long worst = 0;
    const auto diff = splashCompare (withoutSwell (resolved), withoutSwell (full), "", worst);
    const bool bank = json::equal (resolved.at ("shared"), baseTree.at ("shared"))
                      && json::equal (resolved.at ("hihat").at ("mode_band"), baseTree.at ("hihat").at ("mode_band"));
    check (diff.empty() && bank, file + ": resolves to presets/" + id + "/base/" + file + ", the rule's arrays within "
                                     + std::to_string (worst) + " units in the last place, every other value bit for bit; the "
                                     + "14\" hats' modes, frequencies and bands as they are" + (diff.empty() ? "" : " (differs at " + diff + ")"));
    bool own = tree.at ("entries").object().size() == resolved.at ("slots").array().size();
    for (const auto& [name, entry] : tree.at ("entries").object())
        for (const char* key : { "calib_scalar", "level_trim", "skip_threshold", "excitation_band_gains_db", "onset_shift", "attack_band_gains" })
            own = own && entry.find (key) != nullptr;
    for (const char* key : { "preset", "notes", "tuning", "geometry" })
        own = own && tree.at ("replace").find (key) != nullptr;
    check (own, file + ": its replace holds the preset, notes, tuning block and geometry, its entries every tunable value (or null)");

    // The library: the preset from its packed delta, resolved against the dark hats' packed bake, as loadBake makes it from
    // the folder.
    const auto& p = library->preset (k);
    const auto fromFolder = loadBake (dir + "/" + file);
    const auto& theirs = library->preset (dark);
    check (p.bake != nullptr && p.error.empty() && p.bake->freqHz == fromFolder->freqHz && p.bake->t60S == fromFolder->t60S
               && p.bake->numModes == 1471 && p.bake->geometry.diameterIn == 15.0 && p.bake->hihat.present && theirs.bake != nullptr
               && p.bake->freqHz != theirs.bake->freqHz && p.bake->tuning.cymbal.outputGainDb == -11.0,
           file + ": the library resolves it as loadBake does from the folder, 1471 modes, 15\", its hi-hat block, frequencies "
               + "of its own" + (p.bake != nullptr ? fmt (", OUTPUT GAIN %+.2f dB", p.bake->tuning.cymbal.outputGainDb) : std::string()));
    if (p.bake == nullptr)
        return;

    // It plays: its five rows through the note map.
    {
        CymbalInstrument c (library);
        NoteMap notes (c);
        c.setPreset (k);
        c.prepare (48000.0);
        std::vector<float> l (256), r (256);
        float peak[5] = {};
        for (int row = 0; row < 5; ++row)
            for (int b = 0; b < 188; ++b) // a second each
            {
                c.beginBlock (l.data(), r.data(), 256, {});
                notes.beginBlock();
                if (b == 0)
                    notes.noteOn (16, notes.slotNote (k, row), 100, 0);
                c.endBlock();
                HitEvent e;
                while (c.popHit (e)) {}
                for (int i = 0; i < 256; ++i)
                    peak[row] = std::max ({ peak[row], std::abs (l[(std::size_t) i]), std::abs (r[(std::size_t) i]) });
            }
        bool ok = true;
        std::string text;
        for (int row = 0; row < 5; ++row)
        {
            ok = ok && peak[row] > 0.005f && peak[row] < 1.0f;
            text += fmt (" %.3f", peak[row]);
        }
        check (ok, file + ": BELL, BOW, EDGE, BELL2 and BOW2 play through the note map (peaks" + text + ")");
    }

    // It tunes on its own: its values never reach 14" THIN DARK HI HATS, its base, nor theirs it.
    {
        CymbalInstrument c (library);
        c.setPreset (k);
        c.prepare (48000.0);
        const auto hatsBefore = c.tuning (dark);
        auto t = c.tuning (k);
        const bool fromBake = t.cymbal.outputGainDb == -11.0 && t.cymbal.hhTipOpenTickDb == 4.0 && hatsBefore.cymbal.hhTipOpenTickDb == 4.0;
        t.cymbal.outputGainDb += 2.0;
        t.cymbal.hhTipOpenTickDb = 2.0;
        c.setTuning (k, t);
        const auto hatsAfter = c.tuning (dark);
        auto th = hatsAfter;
        th.cymbal.outputGainDb -= 4.0;
        c.setTuning (dark, th);
        const auto mine = c.tuning (k);
        check (fromBake && hatsAfter.cymbal.outputGainDb == hatsBefore.cymbal.outputGainDb && hatsAfter.cymbal.hhTipOpenTickDb == 4.0
                   && mine.cymbal.outputGainDb == t.cymbal.outputGainDb && mine.cymbal.hhTipOpenTickDb == 2.0,
               file + ": its tuning starts at its own (OUTPUT GAIN -11 dB, TIP OPEN TICK 4 dB) and tunes on its own "
                   + "(14\" THIN DARK HI HATS' never moves with it, nor it with 14\" THIN DARK HI HATS')");
    }

    // A re-tune of the dark hats' bake (its tuning block, notes and every entry's tunable values) never reaches it: the same
    // tree, the lock kept. A refit or re-bake of the dark hats is refused, naming it.
    {
        const auto& darkTuning = darkTree.at ("tuning");
        auto darkRetuned = with (darkTree, "tuning", with (darkTuning, "cymbal", with (darkTuning.at ("cymbal"), "output_gain_db",
                                                                                       json::Value::makeNumber (-3.0))));
        darkRetuned = with (darkRetuned, "notes", json::Value::makeString ("re-tuned"));
        std::vector<json::Value> darkSlots;
        for (const auto& slot : darkTree.at ("slots").array())
            darkSlots.push_back (with (with (slot, "calib_scalar", json::Value::makeNumber (0.5)), "level_trim",
                                       with (slot.at ("level_trim"), "gain_db", json::Value::makeNumber (2.0))));
        darkRetuned = with (darkRetuned, "slots", json::Value::makeArray (darkSlots));
        bool unchanged = false;
        try
        {
            unchanged = json::equal (delta::resolve (ownTree, darkRetuned, file), voiced);
        }
        catch (const BakeError&) {}
        check (unchanged, file + ": a re-tune of 14\" THIN DARK HI HATS (its tuning block, notes, every entry's calibration and level "
                                 + "trim) leaves it as it was");
        std::string error;
        try
        {
            delta::resolve (ownTree, with (darkTree, "sample_rate", json::Value::makeNumber (48000.0)), file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        check (error.find ("Rebuild " + file + " on purpose") != std::string::npos,
               file + ": a re-bake of 14\" THIN DARK HI HATS is refused: \"" + error.substr (0, 120) + "...\"");
    }

    // A re-tune of 14" HI HATS' bake (its tuning block, notes and every entry's tunable values) never reaches it: the same
    // tree, the lock kept. A refit or re-bake of 14" HI HATS is refused, naming it.
    const auto& hatsTuning = baseTree.at ("tuning");
    auto retuned = with (baseTree, "tuning", with (hatsTuning, "cymbal", with (hatsTuning.at ("cymbal"), "output_gain_db",
                                                                               json::Value::makeNumber (-3.0))));
    retuned = with (retuned, "notes", json::Value::makeString ("re-tuned"));
    std::vector<json::Value> slots;
    for (const auto& slot : baseTree.at ("slots").array())
        slots.push_back (with (with (slot, "calib_scalar", json::Value::makeNumber (0.5)), "level_trim",
                               with (slot.at ("level_trim"), "gain_db", json::Value::makeNumber (2.0))));
    retuned = with (retuned, "slots", json::Value::makeArray (slots));
    bool same = false;
    try
    {
        same = json::equal (delta::resolve (tree, retuned, file), resolved);
    }
    catch (const BakeError&) {}
    check (same, file + ": a re-tune of 14\" HI HATS (its tuning block, notes, every entry's calibration and level trim) leaves it as it was");
    const auto refused = [&] (const json::Value& d, const json::Value& b) {
        std::string error;
        try
        {
            delta::resolve (d, b, file);
        }
        catch (const BakeError& e)
        {
            error = e.what();
        }
        return error;
    };
    const auto rebake = refused (tree, with (baseTree, "sample_rate", json::Value::makeNumber (48000.0)));
    check (rebake.find ("Rebuild " + file + " on purpose") != std::string::npos,
           file + ": a re-bake of 14\" HI HATS is refused: \"" + rebake.substr (0, 120) + "...\"");

    // The hats rule refuses a base it cannot derive from, and rule data it does not know (the delta without its lock, so that
    // the rule itself is reached), each with its reason.
    std::vector<std::pair<std::string, json::Value>> unlockedBase;
    for (const auto& m : tree.at ("base").object())
        if (m.first != "lock_fnv1a64")
            unlockedBase.push_back (m);
    const auto unlocked = with (tree, "base", json::Value::makeObject (unlockedBase));
    std::vector<std::pair<std::string, json::Value>> noHats;
    for (const auto& m : baseTree.object())
        if (m.first != "hihat")
            noHats.push_back (m);
    struct Case
    {
        const char* what;
        json::Value delta;
        json::Value base;
        const char* says;
    };
    const Case cases[] = {
        { "a base with doublets", unlocked, with (baseTree, "doublets", json::Value::makeObject ({ { "twins", json::Value::makeArray ({}) } })),
          "has a doublets block" },
        { "a base without its hi-hat block", unlocked, json::Value::makeObject (noHats), "hihat block" },
        { "a value the rule does not take", with (unlocked, "derive", with (*rule, "density", json::Value::makeNumber (8600))), baseTree,
          "in derive, not 'density'" },
        { "a flattened range upside down", with (unlocked, "derive", with (*rule, "flatten_to_hz", json::Value::makeNumber (200))), baseTree,
          "flatten_to_hz must be above its flatten_from_hz" },
        { "a flatten exponent of 0", with (unlocked, "derive", with (*rule, "flatten_exponent", json::Value::makeNumber (0))), baseTree,
          "flatten_exponent must be a number above 0" },
        { "band gains for 21 bands", with (unlocked, "derive", with (*rule, "band_gains_db", json::Value::makeArray (std::vector<json::Value> (21, json::Value::makeNumber (0.0))))),
          baseTree, "band_gains_db must be 22 numbers" },
    };
    for (const auto& c : cases)
    {
        const auto error = refused (c.delta, c.base);
        check (error.find (c.says) != std::string::npos, file + ": the hats rule refuses " + c.what + ": \"" + error + "\"");
    }

    // The hats-voice rule refuses a base it cannot derive from, and rule data it does not know (unlocked), each with its reason.
    std::vector<std::pair<std::string, json::Value>> unlockedDarkBase;
    for (const auto& m : ownTree.at ("base").object())
        if (m.first != "lock_fnv1a64")
            unlockedDarkBase.push_back (m);
    const auto unlockedVoice = with (ownTree, "base", json::Value::makeObject (unlockedDarkBase));
    std::vector<json::Value> rawless = darkTree.at ("hihat").at ("knots").array();
    rawless[6] = with (rawless[6], "raw", json::Value());
    const auto noRaw = with (darkTree, "hihat", with (darkTree.at ("hihat"), "knots", json::Value::makeArray (rawless)));
    const auto withModeId = with (darkTree, "shared", with (darkTree.at ("shared"), "mode_id", darkTree.at ("shared").at ("freq_hz")));
    const Case voiceCases[] = {
        { "a base without an open knot's raw envelope", unlockedVoice, noRaw, "--raw-all" },
        { "a base with a shared array it would not make", unlockedVoice, withModeId, "has shared.mode_id" },
        { "a value the rule does not take", with (unlockedVoice, "derive", with (*voice, "density", json::Value::makeNumber (8600))), darkTree,
          "in derive, not 'density'" },
        { "a keep fraction above 1", with (unlockedVoice, "derive", with (*voice, "keep_fraction", json::Value::makeNumber (1.5))), darkTree,
          "keep_fraction at most 1" },
        { "a frequency scale of 0", with (unlockedVoice, "derive", with (*voice, "freq_scale", json::Value::makeNumber (0))), darkTree,
          "freq_scale must be a number above 0" },
        { "a stretch for 21 bands", with (unlockedVoice, "derive", with (*voice, "open_stretch", json::Value::makeArray (std::vector<json::Value> (21, json::Value::makeNumber (1.0))))),
          darkTree, "open_stretch must be 22 numbers" },
    };
    for (const auto& c : voiceCases)
    {
        const auto error = refused (c.delta, c.base);
        check (error.find (c.says) != std::string::npos, file + ": the hats-voice rule refuses " + c.what + ": \"" + error + "\"");
    }
}
} // namespace

#if CYMBALIS_TUNING
// ---------------------------------------------------------------------------------------------
// VELOCITY RANGE (docs/TUNING.md): R x smoothstep((v - 0.4) / 0.6) dB on top of the velocity curve, on every strike
// path. Single hits, the first 0.5 s at 48 kHz (RMS of both channels), R = 9 dB against R = 0, HIT VARIATION off in
// both: +9.0 dB at velocity 1.0 and +4.5 at 0.7; at 0.4 and 0.3 the same bits.
void velocityRangeChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("velocity range\n");
    struct Case
    {
        const char* id;
        int row;
        const char* name;
    };
    const Case cases[] = { { "nova_ride", 2, "20\" MEDIUM NOVA RIDE EDGE (a recorded edge)" },
                           { "swish", 1, "22\" SWISH BOW" },
                           { "stine_flat_ride", 5, "20\" THIN FLAT RIDE RIM" },
                           { "hihat", 1, "14\" HI HATS TIP" },
                           { "primal_stack", 1, "22\" 20\" 13\" 9\" PRIMAL STACK CHINA EDGE (its noise layer off: it follows the row gain)" } };
    constexpr int kBlock = 240, kBlocks = 100; // 0.5 s at 48 kHz
    for (const auto& x : cases)
    {
        const int k = presetIndex (x.id);
        const auto render = [&] (double range, double v) {
            CymbalInstrument c (library);
            c.setPreset (k);
            for (int part = 0; part < partCount (k); ++part)
            {
                auto t = c.tuning (k, part);
                t.cymbal.hitVariation = false;
                for (auto& a : t.articulations)
                    a.velRangeDb = range;
                c.setTuning (k, part, t);
            }
            c.prepare (48000.0);
            c.testStackNoise (false, 0); // parts without noise ignore it
            std::vector<float> l ((std::size_t) kBlock), r ((std::size_t) kBlock), out;
            for (int b = 0; b < kBlocks; ++b)
            {
                c.beginBlock (l.data(), r.data(), kBlock, {});
                if (b == 0)
                    c.strikeRow (x.row, Stick::tip, v, 0);
                c.endBlock();
                HitEvent e;
                while (c.popHit (e)) {}
                out.insert (out.end(), l.begin(), l.end());
                out.insert (out.end(), r.begin(), r.end());
            }
            return out;
        };
        const auto rms = [] (const std::vector<float>& y) {
            double sum = 0.0;
            for (float s : y)
                sum += (double) s * s;
            return std::sqrt (sum / (double) y.size());
        };
        std::string text;
        bool ok = k >= 0;
        for (double v : { 1.0, 0.7, 0.4, 0.3 })
        {
            const auto flat = render (0.0, v), raised = render (9.0, v);
            const double db = 20.0 * std::log10 (rms (raised) / rms (flat));
            const double want = v >= 1.0 ? 9.0 : v >= 0.7 ? 4.5 : 0.0;
            ok = ok && rms (flat) > 0.0 && (want == 0.0 ? raised == flat : std::abs (db - want) < 0.05);
            text += fmt (" %.1f:", v) + (want == 0.0 && raised == flat ? std::string (" same bits") : fmt (" %+.3f dB", db));
        }
        check (ok, std::string (x.name) + ": VELOCITY RANGE 9 dB against 0 at velocity" + text);
    }
}
#endif

// EDGE SWELL (docs/TUNING.md, "EDGE SWELL"; live-engine decision 43): every entry of every bake has its loudness table;
// the swell's values on the bow articulations the BOW and BOW2 rows play on a preset with the knob, and nowhere else;
// BLEND POSITION 2 hands a bow row over to the edge from the join on, and changes nothing where it may not.
void swellChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("swell\n");
    int entries = 0;
    std::string missing;
    for (int k = 0; k < kNumPresets; ++k)
        for (int part = 0; part < partCount (k); ++part)
        {
            const auto& b = library->preset (k).parts[(std::size_t) part].bake;
            if (b == nullptr)
            {
                missing += std::string (" ") + kPresets[(std::size_t) k].id + " (not loaded)";
                continue;
            }
            for (const auto& slot : b->slots)
            {
                ++entries;
                if (slot.loudnessDb.size() != 10)
                    missing += std::string (" ") + kPresets[(std::size_t) k].id + "/" + slot.name;
            }
        }
    check (missing.empty(), "a loudness table (10 velocities) on every entry of every bake, " + std::to_string (entries) + " entries"
                                + (missing.empty() ? "" : ": none on" + missing));

    // The values: amount 100, from 0.40, start 15 ms, end 90 ms, level +5.75 dB, cap 1.00 on the entries the bow rows
    // play, on the presets with the knob; amount 0 on every other entry.
    std::string withD, wrong;
    for (int k = 0; k < kNumPresets; ++k)
        for (int part = 0; part < partCount (k); ++part)
        {
            const auto& b = library->preset (k).parts[(std::size_t) part].bake;
            if (b == nullptr)
                continue;
            std::vector<bool> bowRow (b->slots.size(), false);
            if (swellKnob (k))
                for (int row = 0; row < kNumSlots; ++row)
                    for (int stick = 0; stick < 2; ++stick)
                    {
                        const int e = library->preset (k).entry[(std::size_t) row][(std::size_t) stick];
                        if (e >= 0 && rowSwell (k, row, 1.0) > 0.0 && swellHasTables (*b, (std::size_t) e))
                            bowRow[(std::size_t) e] = true;
                    }
            for (std::size_t e = 0; e < b->slots.size(); ++e)
            {
                const auto& a = b->tuning.articulations[e];
                const std::string name = std::string (kPresets[(std::size_t) k].id) + "/" + b->slots[e].name;
                if (bowRow[e])
                {
                    const bool d = a.swellAmountPct == 100.0 && a.swellFrom == 0.40 && a.swellStartMs == 15.0 && a.swellEndMs == 90.0
                                   && a.swellLevelDb == 5.75 && a.swellEdgeCap == 1.0;
                    if (d)
                        withD += (withD.empty() ? "" : ", ") + name;
                    else
                        wrong += " " + name + fmt (" (amount %.0f)", a.swellAmountPct);
                }
                else if (a.swellAmountPct != 0.0)
                    wrong += " " + name + fmt (" has amount %.0f", a.swellAmountPct);
            }
        }
    std::printf ("  the swell's values on: %s\n", withD.c_str());
    check (wrong.empty() && ! withD.empty(), "the swell's values on the entries the BOW and BOW2 rows play where the knob shows, "
                                                  "no amount elsewhere" + (wrong.empty() ? "" : ":" + wrong));

    // The instrument: a row struck with BLEND POSITION 2 at `blend2`, 0.5 s at 48 kHz (blocks of 240, L then R).
    constexpr int kBlock = 240, kBlocks = 100;
    const auto render = [&] (int k, int row, double v, double blend2, double blend1 = 0.0) {
        CymbalInstrument c (library);
        c.setPreset (k);
        c.prepare (48000.0);
        std::vector<float> l ((std::size_t) kBlock), r ((std::size_t) kBlock), out;
        CymbalInstrument::BlockInputs in;
        in.blend2 = blend2;
        in.blend1 = blend1;
        for (int b = 0; b < kBlocks; ++b)
        {
            c.beginBlock (l.data(), r.data(), kBlock, in);
            if (b == 0)
                c.strikeRow (row, Stick::tip, v, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
            out.insert (out.end(), l.begin(), l.end());
            out.insert (out.end(), r.begin(), r.end());
        }
        return out;
    };
    // The first block (L and R) where a and b differ, or -1.
    const auto firstBlock = [&] (const std::vector<float>& a, const std::vector<float>& b) {
        for (std::size_t i = 0; i < a.size() && i < b.size(); ++i)
            if (std::memcmp (&a[i], &b[i], sizeof (float)) != 0)
                return (int) (i / (2 * kBlock));
        return a.size() == b.size() ? -1 : 0;
    };
    const int tdc = presetIndex ("thin_dark_crash_18"), splash = presetIndex ("splash_8"), hihat = presetIndex ("hihat");
    if (tdc < 0 || splash < 0 || hihat < 0)
    {
        check (false, "18\" THIN DARK CRASH, 8\" SPLASH and 14\" HI HATS in the preset list");
        return;
    }
    // The join: start 15 ms after the hit, 720 samples at 48 kHz, the third block's end: the first three blocks the same.
    for (const auto& [k, row, label] : { std::tuple<int, int, const char*> { tdc, 1, "18\" THIN DARK CRASH BOW" },
                                         std::tuple<int, int, const char*> { tdc, 4, "18\" THIN DARK CRASH BOW2 (BOW_SHOULDER)" },
                                         std::tuple<int, int, const char*> { splash, 1, "8\" SPLASH BOW" } })
    {
        const auto plain = render (k, row, 1.0, 0.0), swell = render (k, row, 1.0, 1.0);
        const int first = firstBlock (plain, swell);
        check (first == 3, std::string (label) + " at 1.0 with BLEND POSITION 2 at 1: bit for bit up to the join (720 samples), "
                               + "then the swell (first block that differs " + std::to_string (first) + ", of 240 samples)");
    }
    // Where it does nothing: velocity at or below `from`, the bell and edge rows, the hi-hat.
    check (firstBlock (render (tdc, 1, 0.4, 0.0), render (tdc, 1, 0.4, 1.0)) < 0,
           "18\" THIN DARK CRASH BOW at 0.4 (= from): BLEND POSITION 2 at 1 changes nothing, bit for bit");
    check (firstBlock (render (tdc, 0, 1.0, 0.0), render (tdc, 0, 1.0, 1.0)) < 0 && firstBlock (render (tdc, 2, 1.0, 0.0), render (tdc, 2, 1.0, 1.0)) < 0,
           "18\" THIN DARK CRASH BELL and EDGE: BLEND POSITION 2 at 1 changes nothing, bit for bit");
    // The hi-hat's blends (decision 44): BLEND POSITION 2 mixes the bow rows from TIP to EDGE, BLEND POSITION 1 fades
    // the bell rows to the plain tip; at the far end each row plays its neighbour's strike, and at 0 as before.
    const auto same = [&] (const std::vector<float>& a, const std::vector<float>& b) { return firstBlock (a, b) < 0; };
    for (const double v : { 0.3, 0.8 })
    {
        const auto vs = fmt (" at %.1f", v);
        const auto bow = render (hihat, 1, v, 0.0), edge = render (hihat, 2, v, 0.0), bell = render (hihat, 0, v, 0.0);
        // At 1 the bow row plays the EDGE capture as the EDGE row does; it keeps its own stick click, attack and
        // build-up weights, so it matches the EDGE row's level from 20 ms on, not its samples.
        const auto mixed = render (hihat, 1, v, 1.0);
        const auto level = [&] (const std::vector<float>& x, int b0, int b1) {
            double e2 = 0.0;
            for (std::size_t j = (std::size_t) (b0 * 2 * kBlock); j < (std::size_t) (b1 * 2 * kBlock); ++j)
                e2 += (double) x[j] * x[j];
            return 10.0 * std::log10 (e2 + 1e-30);
        };
        double late = 0.0;
        for (const auto [b0, b1] : { std::pair { 4, 20 }, std::pair { 20, 50 }, std::pair { 50, 100 } })
            late = std::max (late, std::abs (level (mixed, b0, b1) - level (edge, b0, b1)));
        const double early = level (mixed, 0, 4) - level (edge, 0, 4);
        check (late < 0.05 && std::abs (early) < 1.5 && ! same (render (hihat, 1, v, 0.5), bow) && ! same (render (hihat, 1, v, 0.5), edge),
               "14\" HI HATS BOW" + vs + ": BLEND POSITION 2 at 1 at the EDGE row's level from 20 ms on" + fmt (" (within %.3f dB; ", late)
                   + fmt ("first 20 ms %+.2f dB), at 0.5 neither row", early));
        check (same (render (hihat, 0, v, 0.0, 1.0), bow) && ! same (render (hihat, 0, v, 0.0, 0.5), bell),
               "14\" HI HATS BELL" + vs + ": BLEND POSITION 1 at 1 plays the BOW row (TIP) bit for bit, at 0.5 not the bell");
        check (same (render (hihat, 0, v, 1.0), bell) && same (render (hihat, 2, v, 1.0, 1.0), edge),
               "14\" HI HATS" + vs + ": BLEND POSITION 2 leaves BELL, and both leave EDGE, bit for bit");
    }
}

// The cymbal VELOCITY MAP (CymbalVelocityMap.h): each lane against the strike it stands for, the saved text, and
// a standard map bit for bit.
void velocityMapChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("velocity map\n");
    constexpr int kBlock = 240, kBlocks = 60;
    struct Strike
    {
        int row;
        double v;
        double blend1 = 0.0, blend2 = 0.0;
        int pedal = -1; // set before the strike (-1: not)
    };
    std::vector<HitEvent> lastHits;
    const auto render = [&] (int k, const CymbalVelocityMap* map, const Strike& st) {
        CymbalInstrument c (library);
        c.setPreset (k);
        if (map != nullptr)
            c.setVelocityMap (k, *map);
        c.prepare (48000.0);
        std::vector<float> l ((std::size_t) kBlock), r ((std::size_t) kBlock), out;
        CymbalInstrument::BlockInputs in;
        in.blend1 = st.blend1;
        in.blend2 = st.blend2;
        lastHits.clear();
        for (int b = 0; b < kBlocks; ++b)
        {
            c.beginBlock (l.data(), r.data(), kBlock, in);
            if (b == 0 && st.pedal >= 0)
                c.setPedal (st.pedal, 0);
            if (b == 2)
                c.strikeRow (st.row, Stick::tip, st.v, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e))
                lastHits.push_back (e);
            out.insert (out.end(), l.begin(), l.end());
            out.insert (out.end(), r.begin(), r.end());
        }
        return out;
    };
    const auto same = [] (const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
    };
    const int nova = presetIndex ("nova_ride"), tdc = presetIndex ("thin_dark_crash_18"), hihat = presetIndex ("hihat"),
              splash = presetIndex ("splash_8");
    if (nova < 0 || tdc < 0 || hihat < 0 || splash < 0)
    {
        check (false, "the presets the map's checks play");
        return;
    }

    // Lanes per preset.
    check (mapHasBell1 (nova) && mapHasBell2 (nova) && mapHasSwell (nova) && ! mapHasPedal (nova) && mapHasSwell (splash)
               && ! mapHasBell1 (splash) && ! mapHasBell2 (splash) && mapHasPedal (hihat) && ! mapHasBell1 (hihat)
               && ! mapHasBell2 (hihat) && ! mapHasSwell (hihat),
           "lanes: 20\" MEDIUM NOVA RIDE BELL 1, BELL 2 and EDGE SWELL, 8\" SPLASH EDGE SWELL, 14\" HI HATS PEDAL");

    // A standard map, set or not: bit for bit.
    {
        const CymbalVelocityMap standard;
        bool ok = standard.isStandard();
        for (const Strike& st : { Strike { 0, 0.5 }, Strike { 3, 0.8, 0.6 }, Strike { 1, 0.9, 0.0, 1.0 } })
            ok = ok && same (render (nova, nullptr, st), render (nova, &standard, st));
        ok = ok && same (render (hihat, nullptr, Strike { 1, 0.7, 0.0, 0.0, 64 }), render (hihat, &standard, Strike { 1, 0.7, 0.0, 0.0, 64 }));
        check (ok, "a standard map plays bit for bit as no map (BELL, BELL2 with BLEND POSITION 1, a swelling BOW, the hats with the pedal)");
    }
    // HIT STRENGTH: every velocity struck as 127 = a strike at 1.0; each row its own (since 2026-12-27).
    {
        CymbalVelocityMap m;
        m.strength[1] = { { 1.0f, 127.0f }, { 127.0f, 127.0f } };
        check (same (render (nova, &m, Strike { 1, 10.0 / 127.0 }), render (nova, nullptr, Strike { 1, 1.0 })),
               "the BOW row's HIT STRENGTH flat at 127: velocity 10 plays bit for bit as velocity 127");
        check (same (render (nova, &m, Strike { 2, 10.0 / 127.0 }), render (nova, nullptr, Strike { 2, 10.0 / 127.0 }))
                   && same (render (nova, &m, Strike { 0, 10.0 / 127.0 }), render (nova, nullptr, Strike { 0, 10.0 / 127.0 })),
               "the BOW row's HIT STRENGTH leaves the EDGE and BELL rows as they are, bit for bit");
        CymbalVelocityMap edge;
        edge.strength[2] = { { 1.0f, 127.0f }, { 127.0f, 127.0f } };
        check (same (render (nova, &edge, Strike { 2, 10.0 / 127.0 }), render (nova, nullptr, Strike { 2, 1.0 }))
                   && same (render (nova, &edge, Strike { 1, 10.0 / 127.0 }), render (nova, nullptr, Strike { 1, 10.0 / 127.0 })),
               "the EDGE row's HIT STRENGTH plays EDGE at velocity 10 as 127, and leaves BOW as it is");
        render (nova, &m, Strike { 1, 10.0 / 127.0 });
        check (! lastHits.empty() && std::abs (lastHits.back().velocityIn - 10.0f / 127.0f) < 1e-6f
                   && std::abs (lastHits.back().velocity - 1.0f) < 1e-6f,
               "the hit carries its incoming velocity (10) and the velocity it was struck with (127)");
    }
    // BELL 1 and BELL 2: +1 with the knob at 0 = the knob at 1, each on its own row only.
    {
        CymbalVelocityMap one, two;
        one.bell1 = { { 1.0f, 1.0f }, { 127.0f, 1.0f } };
        two.bell2 = { { 1.0f, 1.0f }, { 127.0f, 1.0f } };
        check (same (render (nova, &one, Strike { 0, 0.7, 0.0 }), render (nova, nullptr, Strike { 0, 0.7, 1.0 }))
                   && same (render (nova, &one, Strike { 3, 0.7, 0.0 }), render (nova, nullptr, Strike { 3, 0.7, 0.0 })),
               "BELL 1 at +1 with BLEND POSITION 1 at 0 plays BELL as the knob at 1, and leaves BELL2 as it is");
        check (same (render (nova, &two, Strike { 3, 0.7, 0.0 }), render (nova, nullptr, Strike { 3, 0.7, 1.0 }))
                   && same (render (nova, &two, Strike { 0, 0.7, 0.0 }), render (nova, nullptr, Strike { 0, 0.7, 0.0 })),
               "BELL 2 at +1 with BLEND POSITION 1 at 0 plays BELL2 as the knob at 1, and leaves BELL as it is");
        check (same (render (nova, &one, Strike { 1, 0.7, 0.0 }), render (nova, nullptr, Strike { 1, 0.7, 0.0 })),
               "the bell lanes leave the BOW row as it is");
    }
    // EDGE SWELL edited: the share itself, x BLEND POSITION 2; each bow row its own (since 2026-12-27).
    {
        CymbalVelocityMap m;
        m.swellEdited[0] = true;
        m.swell[0] = { { 1.0f, 0.5f }, { 127.0f, 0.5f } };
        const auto edited = render (tdc, &m, Strike { 1, 0.3, 0.0, 1.0 });
        const float share = lastHits.empty() ? -1.0f : lastHits.back().share;
        const auto plain = render (tdc, nullptr, Strike { 1, 0.3, 0.0, 1.0 }); // 0.3 < from: no swell as tuned
        check (! same (edited, plain) && std::abs (share - 0.5f) < 1e-6f,
               "EDGE SWELL edited to 50 % swells a BOW hit at 0.3 (below the tuned from), with the share 0.5");
        const auto off = render (tdc, &m, Strike { 1, 0.3, 0.0, 0.0 });
        check (same (off, render (tdc, nullptr, Strike { 1, 0.3 })), "with BLEND POSITION 2 at 0 the edited lane does nothing, bit for bit");
        check (same (render (tdc, &m, Strike { 4, 0.3, 0.0, 1.0 }), render (tdc, nullptr, Strike { 4, 0.3, 0.0, 1.0 })),
               "the BOW row's edited EDGE SWELL leaves the BOW2 row on its tuned swell, bit for bit");
        CymbalVelocityMap zero;
        zero.swellEdited[0] = true; // flat at 0
        check (same (render (tdc, &zero, Strike { 1, 1.0, 0.0, 1.0 }), render (tdc, nullptr, Strike { 1, 1.0 })),
               "EDGE SWELL edited flat at 0: a BOW hit at 1.0 plays without the swell, bit for bit");
    }
    // PEDAL: CC 64 read as fully open = the pedal at CC 0 (since 2026-12-28 CC 127 is closed, 0 open).
    {
        CymbalVelocityMap m;
        m.pedal = { { 0.0f, 127.0f }, { 64.0f, 127.0f }, { 127.0f, 0.0f } };
        check (same (render (hihat, &m, Strike { 1, 0.7, 0.0, 0.0, 64 }), render (hihat, nullptr, Strike { 1, 0.7, 0.0, 0.0, 0 })),
               "PEDAL: CC 64 mapped fully open plays the hats as the pedal at CC 0 (open)");
        CymbalVelocityMap s;
        check (s.pedalIsStandard() && s.isStandard() && same (render (hihat, nullptr, Strike { 1, 0.7, 0.0, 0.0, kPedalClosedCc }),
                                                            render (hihat, nullptr, Strike { 1, 0.7 })),
               "PEDAL: the standard lane falls (CC 0 open, CC 127 closed); the hats start closed, as at CC 127, bit for bit");
    }
    // The saved text, and the session.
    {
        CymbalVelocityMap m;
        m.strength[0] = { { 1.0f, 6.0f }, { 48.0f, 70.25f }, { 127.0f, 127.0f } };
        m.strength[2] = { { 1.0f, 1.0f }, { 72.0f, 50.0f }, { 127.0f, 127.0f } };
        m.bell1 = { { 1.0f, -0.25f }, { 127.0f, 0.5f } };
        m.bell2 = { { 1.0f, 0.0f }, { 64.0f, 0.125f }, { 127.0f, 0.25f } };
        m.swellEdited[1] = true;
        m.swell[1] = { { 1.0f, 0.0f }, { 76.0f, 0.3f }, { 127.0f, 1.0f } };
        m.pedal = { { 0.0f, 0.0f }, { 96.0f, 88.9f }, { 127.0f, 127.0f } };
        m.sanitise();
        const auto text = velocitymap::toText (m);
        check (velocitymap::fromText (text) == m, "a map through its saved text comes back the same: " + text);
        check (velocitymap::toText (CymbalVelocityMap {}).empty(), "a standard map saves nothing");
        // A map saved before 2026-12-27 (one HIT STRENGTH and one EDGE SWELL for every row): each given to every row
        // it served, so the session plays as it did.
        const auto old = velocitymap::fromText ("strength=1:6 48:70.25 127:127;swell=1:0 76:0.3 127:1");
        bool everyRow = old.swellEdited[0] && old.swellEdited[1] && old.swell[0] == old.swell[1] && old.bell1IsFlat();
        for (int s = 0; s < kNumSlots; ++s)
            everyRow = everyRow && old.strength[(std::size_t) s] == m.strength[0];
        check (everyRow, "a map saved with one HIT STRENGTH and one EDGE SWELL reads back with them on every row and both bow rows");

        SessionState st;
        st.velocityMaps[(std::size_t) nova] = m;
        const auto attrs = session::toAttributes (st);
        int named = 0;
        for (const auto& a : attrs)
            named += a.name.rfind ("velmap_", 0) == 0 ? 1 : 0;
        const auto back = session::fromAttributes (attrs);
        bool others = true;
        for (int k = 0; k < kNumPresets; ++k)
            others = others && (k == nova || back.velocityMaps[(std::size_t) k].isStandard());
        check (named == 1 && back.velocityMaps[(std::size_t) nova] == m && others,
               "the session saves one velmap_ value (the preset with a map) and reads it back; the others standard");
        bool none = true;
        for (const auto& a : session::toAttributes (SessionState {}))
            none = none && a.name.rfind ("velmap_", 0) != 0;
        check (none,
               "a session with standard maps has no velmap_ value (as before the map)");
    }
}

// The jingle ring (Jingles.h; docs/PORT_MAP.md, live-engine decision 45): its parts, off is off, its values while off,
// on (clashes, shakes, the same twice), the session's switch.
int presetIndexOf (const char* id)
{
    for (int k = 0; k < kNumPresets; ++k)
        if (std::string (kPresets[(std::size_t) k].id) == id)
            return k;
    return -1;
}

void jingleChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("jingles\n");
    const int hats = presetIndexOf ("hihat"), raven = presetIndexOf ("raven_hihats_15"), nova = presetIndexOf ("nova_ride");
    {
        bool ok = hats >= 0 && raven >= 0;
        std::string with;
        for (int k = 0; k < kNumPresets; ++k)
        {
            if (library->hasJingles (k))
                with += std::string (kPresets[(std::size_t) k].id) + " ";
            for (int p = 0; p < partCount (k); ++p)
                if (const auto& b = library->preset (k).parts[(std::size_t) p].bake)
                    ok = ok && b->jingle.present == jingleSpec (k, p).present;
        }
        const auto& stack = library->preset (kStack);
        ok = ok && stack.parts[0].bake->jingle.present && stack.parts[1].bake->jingle.present && ! stack.parts[2].bake->jingle.present;
        ok = ok && jingleRing (kStack, 0) == 0 && jingleRing (kStack, 1) == 1 && jingleRing (kStack, 2) == -1 && jingleRingCount (kStack) == 2
             && jingleRing (hats, 0) == -1 && jingleRingCount (raven) == 0 && jingleSpecForBake ("hihat.bake.json").present;
        check (ok && with == "primal_stack ",
               "rings on PRIMAL STACK's china and hats only, none on its chime or the hi-hats (" + with + ")");
    }
    // A playing: the hats fully open (or the stack), EDGE hard, TIP soft, a roll; `on` the switch's state per block
    // (by block index), `values` new jingle values at block 12 while it is off.
    struct Out
    {
        std::vector<float> l, r;
        float shakeOn = 0.0f, shakeAfter = 0.0f;
    };
    const auto play = [&] (int preset, auto on, bool values) {
        CymbalInstrument c (library);
        c.setPreset (preset);
        c.prepare (48000.0);
        Out o;
        constexpr int n = 256, blocks = 600;
        o.l.assign ((std::size_t) (n * blocks), 0.0f);
        o.r.assign ((std::size_t) (n * blocks), 0.0f);
        const bool hiHat = kPresets[(std::size_t) preset].pedal;
        const int edge = hiHat ? 2 : 1, tip = hiHat ? 1 : 0; // the hats' TIP and EDGE rows; the stack's CHINA TIP and EDGE
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            for (int ring = 0; ring < jingleRingCount (preset); ++ring)
                c.setJinglesOn (preset, ring, on (b));
#if CYMBALIS_TUNING
            if (values && b == 12)
                for (int p = 0; p < partCount (preset); ++p)
                {
                    auto t = c.tuning (preset, p);
                    for (const auto& k : jingleKeys())
                        t.cymbal.*(k.member) = k.lo;
                    t.cymbal.jingleDamping = 1.0;
                    c.setTuning (preset, p, t);
                }
#else
            (void) values;
#endif
            c.beginBlock (o.l.data() + b * n, o.r.data() + b * n, n, {});
            if (hiHat && b == 1)
                c.setPedal (0, 0); // fully open (CC 0 since 2026-12-28)
            if (b == 40)
                c.strikeRow (edge, Stick::shoulder, 0.95, 17);
            if (b == 200)
                c.strikeRow (tip, Stick::tip, 0.4, 3);
            if (b >= 300 && b < 330 && b % 3 == 0)
                c.strikeRow (b % 2 == 0 ? edge : tip, Stick::tip, 0.6, 50);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
            if (b == 60)
                o.shakeOn = c.jingleShake (0, 0) + c.jingleShake (0, 1) + c.jingleShake (0, 2) + c.jingleShake (0, 3) + c.jingleShake (0, 4);
            if (b == 599)
                o.shakeAfter = c.jingleShake (0, 0);
        }
        return o;
    };
    for (const int preset : { kStack })
    {
        const std::string name = kPresets[(std::size_t) preset].name;
        const auto never = play (preset, [] (int) { return false; }, false);
        // Off is off: switched on and off while nothing rings (back off from block 8, long before the first strike).
        const auto toggled = play (preset, [] (int b) { return b >= 2 && b < 8; }, false);
        check (never.l == toggled.l && never.r == toggled.r, name + ": the ring switched on and off while silent changes nothing");
#if CYMBALIS_TUNING
        const auto moved = play (preset, [] (int) { return false; }, true);
        check (never.l == moved.l && never.r == moved.r, name + ": the ring's values changed while it is off change nothing");
#endif
        const auto on = play (preset, [] (int b) { return b >= 2; }, false);
        const auto again = play (preset, [] (int b) { return b >= 2; }, false);
        bool finite = true;
        double diff = 0.0, high = 0.0;
        for (std::size_t i = 0; i < on.l.size(); ++i)
        {
            finite = finite && std::isfinite (on.l[i]) && std::isfinite (on.r[i]);
            diff = std::max (diff, (double) std::abs (on.l[i] - never.l[i]));
            high = std::max (high, (double) std::abs (on.l[i]));
        }
        check (finite && diff > 1e-4 && high < 4.0 && on.l == again.l && on.r == again.r,
               name + ": on, the jingles play (largest difference " + std::to_string (diff) + ", peak " + std::to_string (high)
                   + "), the same twice");
        const auto offLate = play (preset, [] (int b) { return b >= 2 && b < 450; }, false);
        check (on.shakeOn > 0.0f && never.shakeOn == 0.0f && offLate.shakeAfter == 0.0f,
               name + ": a hard hit shakes the ring's jingles (" + std::to_string (on.shakeOn) + "), none while off, none once "
                   "switched off");
    }
    // The stack's two rings are independent: the china's on alone rings on CHINA EDGE and leaves HATS EDGE as never on.
    {
        const auto alone = [&] (int row, bool chinaOn) {
            CymbalInstrument c (library);
            c.setPreset (kStack);
            c.prepare (48000.0);
            constexpr int n = 256, blocks = 200;
            std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
            for (int b = 0; b < blocks; ++b)
            {
                c.loaderTick();
                c.setJinglesOn (kStack, 0, chinaOn);
                c.setJinglesOn (kStack, 1, false);
                c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
                if (b == 20)
                    c.strikeRow (row, Stick::tip, 0.95, 9);
                c.endBlock();
                HitEvent e;
                while (c.popHit (e)) {}
            }
            return l;
        };
        check (alone (1, true) != alone (1, false) && alone (3, true) == alone (3, false),
               "22\" 20\" 13\" 9\" PRIMAL STACK: the china's ring on alone rings with CHINA EDGE, HATS EDGE as with both off");
    }
    // The session: a jingles_ value only for a ring of a preset with rings, and only while on.
    {
        CymbalInstrument a (library);
        NoteMap m (a);
        a.setJinglesOn (hats, 0, true);   // no ring: not saved
        a.setJinglesOn (kStack, 1, true); // the stack's hats ring
        a.setJinglesOn (nova, 0, true);   // no ring: not saved
        const auto attributes = session::toAttributes (session::capture (a, m));
        std::string keys;
        for (const auto& x : attributes)
            if (x.name.rfind ("jingles_", 0) == 0)
                keys += x.name + " ";
        const auto back = session::fromAttributes (attributes);
        CymbalInstrument b (library);
        NoteMap mb (b);
        session::apply (back, b, mb);
        check (keys == "jingles_primal_stack_hats " && b.jinglesOn (kStack, 1) && ! b.jinglesOn (kStack, 0) && ! b.jinglesOn (hats, 0)
                   && ! b.jinglesOn (raven, 0),
               "the session saves each ring's switch, only while on (" + keys + "), and restores it");
    }
}

// 14" MEDIUM-THIN HI HATS (2026-12-29): a whole hi-hat preset, the twenty-first (the last until 2026-12-30), with 14" HI HATS' rows, notes, pedal and Blend
// Position controls; its bake's knots (open TIP and EDGE knots at six openings, three velocities each, FOOT knots of its
// own, a tail on every knot) and its 20 s ring: fully open, a TIP hit still rings at 9-10 s, where 14" HI HATS' (8 s)
// has ended; the pedal closing fires FOOT on its own knots.
void mediumHatsChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("14\" medium-thin hi hats\n");
    const int k = presetIndex ("medium_thin_hihats_14"), hats = presetIndex ("hihat");
    bool rows = k == 20 && hats >= 0;
    for (int s = 0; rows && s < kNumSlots; ++s)
    {
        const auto& mine = kPresets[(std::size_t) k].slots[(std::size_t) s];
        const auto& theirs = kPresets[(std::size_t) hats].slots[(std::size_t) s];
        rows = std::string (mine.tipEntry) == theirs.tipEntry && std::string (mine.shoulderEntry) == theirs.shoulderEntry
               && mine.stick == theirs.stick && mine.defaultStick == theirs.defaultStick && mine.defaultNote == theirs.defaultNote;
    }
    if (k < 0)
    {
        check (false, "14\" MEDIUM-THIN HI HATS is in the preset table");
        return;
    }
    const auto& me = kPresets[(std::size_t) k];
    const auto& them = kPresets[(std::size_t) hats];
    check (rows && me.pedal && me.ownNotes == them.ownNotes && me.blendKnobs == them.blendKnobs && hatBlend (k)
               && presetCategory (k) == CymbalCategory::hiHat && partCount (k) == 1 && partBakeFile (k, 0) == "medium_thin_hihats_14.bake.json",
           "a whole preset, the twenty-first, a HI HAT with 14\" HI HATS' five rows, entries, sticks, notes, pedal and Blend Position controls");

    const auto tree = json::parseFile (dir + "/medium_thin_hihats_14.bake.json");
    const auto& h = tree.at ("hihat");
    int openTip = 0, openEdge = 0, foot = 0, splash = 0, tails = 0, knots = 0;
    for (const auto& kn : h.at ("knots").array())
    {
        const std::string art = kn.at ("articulation").string();
        const bool open = kn.at ("openness").number() > 0.0;
        openTip += art == "tip" && open;
        openEdge += art == "edge" && open;
        foot += art == "foot";
        splash += art == "splash";
        tails += kn.find ("tail_rate") != nullptr;
        ++knots;
    }
    check (knots == 48 && openTip == 18 && openEdge == 18 && foot == 3 && splash == 3 && tails == knots
               && h.at ("max_ring_s").number() == 20.0 && tree.at ("n_modes").number() == 1946.0,
           "its bake: 1946 modes, 48 knots (18 open TIP, 18 open EDGE, 3 FOOT, 3 SPLASH), a tail on every knot, max_ring_s 20");

    // Fully open (CC 0), a TIP hit at 0.8: its level 9-10 s after, against 14" HI HATS' (ended at 8 s).
    const auto ringAt = [&] (int preset) {
        CymbalInstrument c (library);
        c.setPreset (preset);
        c.prepare (48000.0);
        constexpr int n = 256, blocks = 1900;
        std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
            if (b == 0)
                c.setPedal (0, 0); // fully open (CC 0)
            if (b == 40)
                c.strikeRow (1, Stick::tip, 0.8, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
        }
        double peak = 0.0, late = 0.0;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            const double x = std::abs ((double) l[i]);
            peak = std::max (peak, x);
            if (i >= (std::size_t) (48000 * 9 + 40 * n) && i < (std::size_t) (48000 * 10 + 40 * n))
                late = std::max (late, x);
        }
        return 20.0 * std::log10 (late / std::max (peak, 1e-30) + 1e-30);
    };
    const double mine = ringAt (k), theirs = ringAt (hats);
    check (mine > -110.0 && mine < -40.0 && theirs < -200.0,
           "fully open, a TIP hit rings on at 9-10 s (" + std::to_string (mine) + " dB re its peak; 14\" HI HATS' "
               + std::to_string (theirs) + " dB, ended at 8 s)");

    // The pedal closing from half open in 50 ms fires FOOT, which sounds.
    {
        CymbalInstrument c (library);
        c.setPreset (k);
        c.prepare (48000.0);
        constexpr int n = 256, blocks = 300;
        std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
        double before = 0.0, after = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
            if (b == 0)
                c.setPedal (64, 0); // half open
            if (b >= 100 && b < 110)
                c.setPedal (64 + (b - 99) * 63 / 10, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
            for (int i = 0; b < 100 && i < n; ++i)
                before = std::max (before, std::abs ((double) l[(std::size_t) (b * n + i)]));
            if (b >= 110 && b < 140)
                for (int i = 0; i < n; ++i)
                    after = std::max (after, std::abs ((double) l[(std::size_t) (b * n + i)]));
        }
        check (before == 0.0 && after > 1e-4, "the pedal closing fires FOOT, and it sounds (peak " + std::to_string (after) + ", silent before)");
    }
}

// 14" MEDIUM TURK HI HATS (2026-12-30): a whole hi-hat preset, the last, with 14" HI HATS' rows, notes, pedal, Blend Position
// controls and wireframe, and no spec line; its bake's knots (open EDGE knots at six openings, three velocities each, no
// open TIP knots, FOOT knots of its own, a tail on every knot) and its 20 s ring: fully open, a TIP hit still rings at
// 9-10 s, where 14" HI HATS' (8 s) has ended; the pedal closing fires FOOT on its own knots.
void turkHatsChecks (const std::string& dir, const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("14\" medium turk hi hats\n");
    const int k = presetIndex ("medium_turk_hihats_14"), hats = presetIndex ("hihat");
    if (k < 0 || hats < 0)
    {
        check (false, "14\" MEDIUM TURK HI HATS is in the preset table");
        return;
    }
    bool rows = k == kNumPresets - 1;
    for (int s = 0; rows && s < kNumSlots; ++s)
    {
        const auto& mine = kPresets[(std::size_t) k].slots[(std::size_t) s];
        const auto& theirs = kPresets[(std::size_t) hats].slots[(std::size_t) s];
        rows = std::string (mine.tipEntry) == theirs.tipEntry && std::string (mine.shoulderEntry) == theirs.shoulderEntry
               && mine.stick == theirs.stick && mine.defaultStick == theirs.defaultStick && mine.defaultNote == theirs.defaultNote;
    }
    const auto& me = kPresets[(std::size_t) k];
    const auto& them = kPresets[(std::size_t) hats];
    check (rows && me.pedal && me.ownNotes == them.ownNotes && me.blendKnobs == them.blendKnobs && hatBlend (k)
               && me.shape == them.shape && std::string (me.name) == "14\" MEDIUM TURK HI HATS" && specRows (k).empty()
               && presetCategory (k) == CymbalCategory::hiHat && partCount (k) == 1 && partBakeFile (k, 0) == "medium_turk_hihats_14.bake.json",
           "a whole preset, the last, a HI HAT with 14\" HI HATS' five rows, entries, sticks, notes, pedal, Blend Position controls and wireframe; no spec line");

    const auto tree = json::parseFile (dir + "/medium_turk_hihats_14.bake.json");
    const auto& h = tree.at ("hihat");
    int closed = 0, openTip = 0, openEdge = 0, foot = 0, splash = 0, tails = 0, knots = 0;
    for (const auto& kn : h.at ("knots").array())
    {
        const std::string art = kn.at ("articulation").string();
        const bool open = kn.at ("openness").number() > 0.0;
        closed += (art == "tip" || art == "edge") && ! open;
        openTip += art == "tip" && open;
        openEdge += art == "edge" && open;
        foot += art == "foot";
        splash += art == "splash";
        tails += kn.find ("tail_rate") != nullptr;
        ++knots;
    }
    check (knots == 30 && closed == 6 && openTip == 0 && openEdge == 18 && foot == 3 && splash == 3 && tails == knots
               && h.at ("max_ring_s").number() == 20.0 && tree.at ("n_modes").number() == 1973.0,
           "its bake: 1973 modes, 30 knots (6 closed, 18 open EDGE, no open TIP, 3 FOOT, 3 SPLASH), a tail on every knot, max_ring_s 20");

    // Fully open (CC 0), a TIP hit at 0.8: its level 9-10 s after, against 14" HI HATS' (ended at 8 s).
    const auto ringAt = [&] (int preset) {
        CymbalInstrument c (library);
        c.setPreset (preset);
        c.prepare (48000.0);
        constexpr int n = 256, blocks = 1900;
        std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
            if (b == 0)
                c.setPedal (0, 0); // fully open (CC 0)
            if (b == 40)
                c.strikeRow (1, Stick::tip, 0.8, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
        }
        double peak = 0.0, late = 0.0;
        for (std::size_t i = 0; i < l.size(); ++i)
        {
            const double x = std::abs ((double) l[i]);
            peak = std::max (peak, x);
            if (i >= (std::size_t) (48000 * 9 + 40 * n) && i < (std::size_t) (48000 * 10 + 40 * n))
                late = std::max (late, x);
        }
        return 20.0 * std::log10 (late / std::max (peak, 1e-30) + 1e-30);
    };
    const double mine = ringAt (k), theirs = ringAt (hats);
    check (mine > -110.0 && mine < -40.0 && theirs < -200.0,
           "fully open, a TIP hit rings on at 9-10 s (" + std::to_string (mine) + " dB re its peak; 14\" HI HATS' "
               + std::to_string (theirs) + " dB, ended at 8 s)");

    // The pedal closing from half open in 50 ms fires FOOT, which sounds.
    {
        CymbalInstrument c (library);
        c.setPreset (k);
        c.prepare (48000.0);
        constexpr int n = 256, blocks = 300;
        std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
        double before = 0.0, after = 0.0;
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
            if (b == 0)
                c.setPedal (64, 0); // half open
            if (b >= 100 && b < 110)
                c.setPedal (64 + (b - 99) * 63 / 10, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
            for (int i = 0; b < 100 && i < n; ++i)
                before = std::max (before, std::abs ((double) l[(std::size_t) (b * n + i)]));
            if (b >= 110 && b < 140)
                for (int i = 0; i < n; ++i)
                    after = std::max (after, std::abs ((double) l[(std::size_t) (b * n + i)]));
        }
        check (before == 0.0 && after > 1e-4, "the pedal closing fires FOOT, and it sounds (peak " + std::to_string (after) + ", silent before)");
    }
}

// The hi-hats' FOOT and SPLASH lanes and their pedal values (since 2026-12-30): the VELOCITY MAP's FOOT STRENGTH and
// SPLASH STRENGTH curves, standard bit for bit; FOOT AT SHUT and SPLASH SOFTEN as tuning values, at their defaults bit
// for bit, at 0 as before decisions 49 and 48.
void pedalMapChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("foot and splash lanes\n");
    const int k = presetIndex ("medium_thin_hihats_14");
    if (k < 0)
    {
        check (false, "14\" MEDIUM-THIN HI HATS is in the preset table");
        return;
    }
    constexpr int n = 240;
    // The pedal open (CC 0) for 40 blocks, closed slowly (CC 0 -> 127 over `closeBlocks` blocks), then, with `reopen`, open
    // again at once (a splash) 10 blocks (50 ms) after it shut. The output, and the block where the close ended.
    struct Played
    {
        std::vector<float> out;
        int shutBlock = 0;
    };
    const auto play = [&] (const CymbalVelocityMap* map, const Tuning* t, int closeBlocks, bool reopen) {
        CymbalInstrument c (library);
        c.setPreset (k);
        if (map != nullptr)
            c.setVelocityMap (k, *map);
        if (t != nullptr)
            c.setTuning (k, *t);
        c.prepare (48000.0);
        Played p;
        std::vector<float> l ((std::size_t) n), r ((std::size_t) n);
        const int start = 40, shut = start + closeBlocks, blocks = shut + 200;
        p.shutBlock = shut;
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            c.beginBlock (l.data(), r.data(), n, {});
            if (b == 0)
                c.setPedal (0, 0);
            if (b > start && b <= shut)
                c.setPedal ((b - start) * 127 / closeBlocks, 0);
            if (reopen && b == shut + 10)
                c.setPedal (0, 0);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
            p.out.insert (p.out.end(), l.begin(), l.end());
        }
        return p;
    };
    const auto same = [] (const std::vector<float>& a, const std::vector<float>& b) {
        return a.size() == b.size() && std::memcmp (a.data(), b.data(), a.size() * sizeof (float)) == 0;
    };
    const auto peak = [] (const std::vector<float>& x, std::size_t from, std::size_t to) {
        double m = 0.0;
        for (std::size_t i = from; i < std::min (to, x.size()); ++i)
            m = std::max (m, std::abs ((double) x[i]));
        return m;
    };
    const auto firstAbove = [] (const std::vector<float>& x, double level) {
        for (std::size_t i = 0; i < x.size(); ++i)
            if (std::abs ((double) x[i]) > level)
                return (long) i;
        return -1L;
    };

    check (mapHasPedal (k) && CymbalVelocityMap {}.footIsStandard() && CymbalVelocityMap {}.splashIsStandard(),
           "the hats' map has the FOOT and SPLASH lanes, standard by default");
    const auto plain = play (nullptr, nullptr, 30, true);
    const CymbalVelocityMap standard;
    check (same (plain.out, play (&standard, nullptr, 30, true).out),
           "a standard map plays a slow close and its splash bit for bit as no map");

    // FOOT STRENGTH: flat at 127 a slow close's FOOT louder, flat at 1 softer; the splash after it unchanged where the
    // FOOT ends (its own lane).
    {
        CymbalVelocityMap loud, soft;
        loud.foot = { { 1.0f, 127.0f }, { 127.0f, 127.0f } };
        soft.foot = { { 1.0f, 1.0f }, { 127.0f, 1.0f } };
        const auto a = play (nullptr, nullptr, 30, false).out, b = play (&loud, nullptr, 30, false).out, c = play (&soft, nullptr, 30, false).out;
        const double pa = peak (a, 0, a.size()), pb = peak (b, 0, b.size()), pc = peak (c, 0, c.size());
        check (pa > 0.0 && pb > 1.5 * pa && pc < pa / 1.5,
               "FOOT STRENGTH flat at 127 plays a slow close's FOOT louder (peak " + std::to_string (pb) + " against " + std::to_string (pa)
                   + "), flat at 1 softer (" + std::to_string (pc) + ")");
    }
    // SPLASH STRENGTH: flat at 1, the splash softer; everything before it bit for bit.
    {
        CymbalVelocityMap m;
        m.splash = { { 1.0f, 1.0f }, { 127.0f, 1.0f } };
        const auto b = play (&m, nullptr, 30, true);
        const std::size_t reopenAt = (std::size_t) (b.shutBlock + 10) * (std::size_t) n;
        const bool before = std::memcmp (plain.out.data(), b.out.data(), reopenAt * sizeof (float)) == 0;
        const double pa = peak (plain.out, reopenAt, plain.out.size()), pb = peak (b.out, reopenAt, b.out.size());
        check (before && pb < pa, "SPLASH STRENGTH flat at 1: the FOOT bit for bit, the splash softer (peak after the reopen "
                                      + std::to_string (pb) + " against " + std::to_string (pa) + ")");
        CymbalVelocityMap f;
        f.foot = { { 1.0f, 127.0f }, { 127.0f, 127.0f } };
        const auto text = velocitymap::toText (f) + ";" + velocitymap::toText (m);
        const auto back = velocitymap::fromText (text);
        check (back.foot == f.foot && back.splash == m.splash && ! back.isStandard() && text.find ("foot=") != std::string::npos
                   && text.find ("splash=") != std::string::npos,
               "the FOOT and SPLASH lanes through the saved text: " + text);
    }
    // FOOT AT SHUT and SPLASH SOFTEN: their defaults bit for bit; at 0 a slow close's FOOT sounds sooner, and its splash
    // plays without the swell.
    {
        CymbalInstrument probe (library);
        Tuning t = probe.tuning (k);
        check (t.cymbal.hhFootShutMs == 40.0 && t.cymbal.hhSplashSoftenDb == -30.0,
               "FOOT AT SHUT 40 ms and SPLASH SOFTEN -30 dB by default (decisions 49 and 48's values)");
        check (same (plain.out, play (nullptr, &t, 30, true).out), "the default values set as tuning play bit for bit");
        Tuning off = t;
        off.cymbal.hhFootShutMs = 0.0;
        const auto a = play (nullptr, nullptr, 30, false).out, b = play (nullptr, &off, 30, false).out;
        const long ta = firstAbove (a, 1e-4), tb = firstAbove (b, 1e-4);
        check (ta > 0 && tb > 0 && tb < ta, "FOOT AT SHUT 0: a slow close's FOOT sounds sooner (" + std::to_string (tb) + " against "
                                              + std::to_string (ta) + " samples)");
        Tuning soft = t;
        soft.cymbal.hhSplashSoftenDb = 0.0;
        const auto c = play (nullptr, &soft, 30, true);
        const std::size_t reopenAt = (std::size_t) (c.shutBlock + 10) * (std::size_t) n;
        check (std::memcmp (plain.out.data(), c.out.data(), reopenAt * sizeof (float)) == 0 && ! same (plain.out, c.out),
               "SPLASH SOFTEN 0 dB: the FOOT bit for bit, the slow close's splash without the swell");
    }
}

// The CHOKE (decision 46): its presets, the CC through the note map (any channel, its own CC), the hand chokes what
// rings and lifts at 0, every part of a preset with parts takes it, a preset without one ignores it, and the session
// keeps its CC only when changed.
void chokeChecks (const std::shared_ptr<const PresetLibrary>& library)
{
    std::printf ("choke\n");
    {
        std::string without;
        for (int k = 0; k < kNumPresets; ++k)
            if (! presetHasChoke (k))
                without += std::string (kPresets[(std::size_t) k].id) + " ";
        check (without == "hihat raven_hihats_15 thin_dark_hihats_14 primal_stack medium_thin_hihats_14 medium_turk_hihats_14 ",
               "a CHOKE row on every preset but the hi-hats and PRIMAL STACK (without: " + without + ")");
    }
    // An EDGE hit at 0.6, then the CC (on MIDI channel 3, not the notes' 16) at `cc` from block 60 (0.32 s) to `lift`.
    const auto play = [&] (int preset, int ccNumber, int cc, int lift, int row) {
        CymbalInstrument c (library);
        c.setPreset (preset);
        c.prepare (48000.0);
        NoteMap m (c);
        m.setChokeCc (ccNumber);
        constexpr int n = 256, blocks = 500;
        std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
        for (int b = 0; b < blocks; ++b)
        {
            c.loaderTick();
            m.beginBlock();
            c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
            if (b == 10)
                c.strikeRow (row, Stick::shoulder, 0.6, 0);
            if (b == 60)
                m.controlChange (ccNumber, cc, 5);
            if (b == lift)
                m.controlChange (ccNumber, 0, 9);
            c.endBlock();
            HitEvent e;
            while (c.popHit (e)) {}
        }
        return l;
    };
    const auto level = [] (const std::vector<float>& x, int from, int to) {
        double e = 0.0;
        for (int i = from * 256; i < to * 256; ++i)
            e += double (x[(std::size_t) i]) * x[(std::size_t) i];
        return 10.0 * std::log10 (e / ((to - from) * 256) + 1e-30);
    };
    const int crash = presetIndexOf ("crash18"), hats = presetIndexOf ("hihat"), chimes = presetIndexOf ("chime_stack_10_7");
    const auto none = play (crash, 1, 0, -1, 2), soft = play (crash, 1, 1, -1, 2), firm = play (crash, 1, 127, -1, 2);
    const double at = level (none, 50, 60);
    const double dNone = level (none, 200, 220) - at, dSoft = level (soft, 200, 220) - at, dFirm = level (firm, 200, 220) - at;
    check (none == play (crash, 1, 0, 100, 2) && level (none, 0, 60) == level (firm, 0, 60), "CC 0 is no hand, and nothing changes before the CC");
    check (dFirm < dSoft - 10.0 && dSoft < dNone - 10.0,
           "the hand chokes, firmer at a higher CC: 0.8 s after it, " + std::to_string (dNone) + " / " + std::to_string (dSoft) + " / "
               + std::to_string (dFirm) + " dB (none / CC 1 / CC 127)");
    const auto lifted = play (crash, 1, 127, 100, 2);
    check (level (lifted, 300, 320) > level (firm, 300, 320) + 20.0, "back at 0 the hand lifts and what is left rings on");
    check (play (crash, 4, 127, -1, 2) == firm && play (crash, 1, 0, -1, 2) == none, "its own CC (here CC 4)");
    // The hats ignore it (no CHOKE; played with the choke on CC 7, clear of their pedal).
    check (play (hats, 7, 127, -1, 2) == play (hats, 7, 0, -1, 2), "14\" HI HATS: no choke");
    // A preset with parts: every part takes it.
    check (level (play (chimes, 1, 127, -1, 1), 200, 220) < level (play (chimes, 1, 0, -1, 1), 200, 220) - 10.0, "a chime stack's parts choke");
    // A switch to another preset clears the hand: held at 127 on the crash, the next preset plays unchoked (as with
    // no CC at all), and the CC still chokes it once it moves again.
    {
        const auto playSwitched = [&] (bool chokeFirst, int chokeAfter) {
            CymbalInstrument c (library);
            c.setPreset (crash);
            c.prepare (48000.0);
            NoteMap m (c);
            constexpr int n = 256, blocks = 400;
            std::vector<float> l ((std::size_t) (n * blocks)), r ((std::size_t) (n * blocks));
            for (int b = 0; b < blocks; ++b)
            {
                if (b == 20)
                    c.setPreset (presetIndexOf ("nova_ride"));
                c.loaderTick();
                m.beginBlock();
                c.beginBlock (l.data() + b * n, r.data() + b * n, n, {});
                if (b == 5 && chokeFirst)
                    m.controlChange (1, 127, 0);
                if (b == 150)
                    c.strikeRow (2, Stick::shoulder, 0.6, 0);
                if (b == 200 && chokeAfter > 0)
                    m.controlChange (1, chokeAfter, 0);
                c.endBlock();
                HitEvent e;
                while (c.popHit (e)) {}
            }
            return l;
        };
        const auto open = playSwitched (false, 0), held = playSwitched (true, 0), again = playSwitched (true, 127);
        check (level (held, 150, 400) == level (open, 150, 400) && level (again, 300, 320) < level (open, 300, 320) - 10.0,
               "a switch to another preset clears the hand; the CC chokes it again once it moves");
    }
    // The session: chokeCc only when changed, and restored.
    {
        CymbalInstrument a (library);
        NoteMap m (a);
        auto attributes = session::toAttributes (session::capture (a, m));
        bool saved = false;
        for (const auto& x : attributes)
            saved = saved || x.name == "chokeCc";
        m.setChokeCc (11);
        attributes = session::toAttributes (session::capture (a, m));
        std::string value;
        for (const auto& x : attributes)
            if (x.name == "chokeCc")
                value = x.value;
        CymbalInstrument b (library);
        NoteMap mb (b);
        session::apply (session::fromAttributes (attributes), b, mb);
        check (! saved && value == "11" && mb.chokeCc() == 11, "the session saves the CHOKE's CC only when changed (" + value + "), and restores it");
    }
}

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
    stackChecks (library);
    sessionChecks (library);
#if CYMBALIS_TUNING
    velocityRangeChecks (library);
#endif
    deltaChecks (dir, packs, library);
    deriveChecks (dir, library);
    splashChecks (dir, library);
    chinaChecks (dir, library);
    ravenHatsChecks (dir, library);
    mediumHatsChecks (dir, library);
    turkHatsChecks (dir, library);
    pedalMapChecks (library);
    swellChecks (library);
    categoryChecks();
    specChecks();
    velocityMapChecks (library);
    jingleChecks (library);
    chokeChecks (library);
    std::printf (failures == 0 ? "instrument test: every check passed\n" : "instrument test: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
