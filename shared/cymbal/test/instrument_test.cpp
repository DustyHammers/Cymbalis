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
constexpr int kStack = 9; // 20" 13" 9" PRIMAL STACK, a preset made of parts
constexpr int kNumScripts = 4;
const Script kScripts[kNumScripts] = {
    { 0, 3, 60, 61, true },        // 20" MEDIUM NOVA RIDE, 22" SWISH and back during the fade, the chain on
    { 8, 8, -1, -1, false },       // 14" HI HATS with its pedal
    { 1, 7, 90, 150, true },       // 20" THIN FLAT RIDE with its chain, then 18" MEDIUM-THIN CRASH, then back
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
        check (ok && peak > 0.01f && peak < 4.0f, "20\" 13\" 9\" PRIMAL STACK: each row strikes its part's entry at its own position, "
                                                  "with its fixed stick (peak " + std::to_string (peak) + ")");
    }
    // Three parts, one per piece (live-engine decision 42): CHINA's is part 0, HATS's part 1, CHIME's part 2.
    std::vector<int> chinaParts;
    for (int p = 0; p < info.numParts; ++p)
        if (info.parts[(std::size_t) p].piece == 0)
            chinaParts.push_back (p);
    check (info.numParts == 3 && info.parts[1].piece == 1 && info.parts[2].piece == 2 && chinaParts == std::vector<int> { 0 },
           "20\" 13\" 9\" PRIMAL STACK: three parts, one per piece; CHINA's parts are {0}");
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
                   && x.articulations[tip].levelDb == 1.5;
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
    same = same && b.tuning (3).cymbal.ringLength == 1.25 && b.tuning (0).cymbal.ringLength == library->preset (0).bake->tuning.cymbal.ringLength;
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
    stackChecks (library);
    sessionChecks (library);
    std::printf (failures == 0 ? "instrument test: every check passed\n" : "instrument test: %d FAILED\n", failures);
    return failures == 0 ? 0 : 1;
}
