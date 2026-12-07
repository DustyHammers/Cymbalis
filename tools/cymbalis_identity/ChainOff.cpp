// ChainOff.cpp — cymbalis_chain_off: the sizzle chain cannot change the sound once it is off
// (docs/PORT_MAP.md, "Sizzle chain", "Off is off"; the owner, 2026-11-27). Every case renders an engine
// or a processor whose chain is switched as the case says against the same playing on one whose
// chain is never on, in lockstep, sample by sample. In memory; nothing is written to disk.
//
//   cymbalis_chain_off [--full] [--quiet]
//
// The playing: EDGE, BOW and BELL (20" THIN FLAT RIDE: CENTER) at velocities 0.3 to 1.0, with flams (a
// second strike 4-25 ms after the first) and rolls (6-10 strikes 35-60 ms apart), from a fixed seed. The
// dense roll: 32 EDGE strikes 60 ms apart at position 0.0, velocity 0.5 rising to 0.7; the engine keeps 24
// strikes apart (kMaxComponents), so from the 25th (1.44 s) every strike forces a merge.
//
// FastEngine (the chain's own code and the engine's use of it):
//   A  the chain toggled on and off 25 times at random samples (process() split there) while
//      nothing rings; the playing (chain off, from the end of the last 50 ms fade-out); silence;
//      toggled again; the playing again                   -> bit-identical throughout
//   B  the playing for 3 s with the chain on; off; until both engines report silence (the 140 dB
//      rule), then 2 s more (the right-channel high-pass's memory, which the silence test does
//      not include, dies away); the playing                -> bit-identical from the first strike
//                                                            after the silence
//   C  the playing with the chain off while its eight values change, each to both ends of its
//      range, every 0.4 s                                  -> bit-identical throughout
//   Fade window (from silence): on with nothing struck, then off one sample before an EDGE strike
//      at 1.0                                              -> bit-identical throughout
//   Fade window (ringing): the playing with the chain on, off one sample before an EDGE strike
//      at 1.0, against the same without it, both also with the sizzle muted -> the fading sizzle
//      the same with the strike as without (-120 dB re the peak: the rounding of taking the cymbal
//      away); from the fade's end no ring-out (left bit-identical, right within -90 dB; where
//      the right is above that, it must be the right-channel high-pass's own trace: bit-identical
//      with the high-pass off, and below -90 dB within 10 ms of the fade's end)
//   Switch step: the playing switched off (on) at 2 s while it rings, the sizzle muted, against
//      the same with no switch -> the largest sample-to-sample step from 2 ms before to 10 ms
//      after the switch at most 5 % over the no-switch one's (with the sizzle: reported)
//   D  the playing for 24 s, the chain on for its first 4 s -> in no 0.5 s window from the fade's
//      end does the difference, less the difference the strikes made while on make played by
//      themselves (the same engines playing only those), stand more than -45 dB re the playing
//      (docs/PORT_MAP.md, "Off is off": what is left is the engine's cymbal-wide behaviour and its
//      merges acting on those quieter strikes). Where a window is above -45 dB, the case passes if
//      the worst window is no higher than the engine's own residual, with no chain at all, for the
//      same playing with the strikes of the first 4 s changed by the size of the chain's damping:
//      every articulation's excitation bands from 4 kHz up 3 dB lower (the band control, the
//      first term's size), or every band's ring length divided by the chain's divisor with the gate
//      open, 1 + DAMPING (f / 4 kHz) ^ 1.5 + DAMPING at the band's centre (the ring control, since
//      the bounce damping of 2026-12-05), or each of those strikes made quieter, band by band, by what
//      the chain's extra decay with the gate open takes in the time from it to the switch,
//      8.686 x (DAMPING (f / 4 kHz) ^ 1.5 + DAMPING) x the band's median mode rate ln 1000 / T60 x
//      that time, in dB (the aged control, since the bounce damping: the envelope strikes keep what
//      their E lost, which ringing shorter does not model); the largest of the three, with 3.5 dB
//      for the aged control's band and gate approximations (22" RAVEN MEDIUM-THIN RIDE's residual stands up to 2.8 dB
//      over it; on the other five a control is within 0.5 dB). Each control is as long as the case, so they
//      run only as far as needed: the aged first, then the ring and the band ones while none is met.
//      A fourth control, every articulation 1 dB lower, is reported when none is. The task's own
//      criterion of 2026-11-27 (the
//      difference never rises at a strike made after the switch by more than 0.5 dB, over the
//      20 ms from the strike against the 20 ms before it) is reported, not checked
//   G  after B's second playing, the block at which each engine reports silence -> the same block
//   Dense B, G: the dense roll with the chain on, switched off at 1.65 s, on at 1.77 s and off at 1.89 s
//      (each while strikes are merged); until both engines report silence, then 2 s more; the roll
//      again                                               -> bit-identical from the first strike after
//                                                            the silence; silent at the same block after
//   Dense fade window: the roll with the chain on, off one sample before its 29th strike (merged) -> as
//      the fade window (ringing)
//   Dense step: the roll switched off (on) at 1.65 s, merged -> as the switch step
//   Dense D: the roll with the chain on, off at 1.65 s (merged); the roll again at 4 s and 8 s, 12 s in
//      all                                                 -> as D
//
// CymbalisProcessor (its per-block switch, preset switching, its session):
//   A  the switch toggled between blocks of random sizes (1 to the block size) while nothing
//      rings, the other presets' switches too; the playing (MIDI)  -> bit-identical throughout
//   C  the chain's values changed with setTuning while off, during the playing -> bit-identical
//   E1 chain on for X, the playing; to another chain preset Y and back; chain off; the playing
//                                                          -> bit-identical from the switch to Y
//   E2 chain on for X, the playing; to 18" MEDIUM-THIN CRASH (id crash18, no chain; DARK CRASH 18" until it
//      was removed on 2026-12-05), the playing; back to X with the chain off; the playing
//                                                          -> bit-identical from the switch to it
//   F1 chain on, saved, restored into a new processor, switched off; the playing -> bit-identical
//   F2 chain on, the playing; saved and restored into the same processor (ringing); off; until
//      both outputs are silent for 1 s; the playing        -> bit-identical from the first strike
//                                                            after the silence
//   F3 chain on, the playing, off, saved; restored into a new processor; the playing
//                                                          -> bit-identical throughout
// Preset switches go through prepareToPlay, which builds the new cymbal at once (as the loader
// thread does, then the audio thread takes it); so they are deterministic in both processors.
//
// Bit-identical: every sample's bits the same, except that a right-channel sample of +0 against -0
// counts as the same value; such samples are counted and reported. The right-channel high-pass's
// state can rest at -0 in one engine and +0 in the other after their different pasts (its memory
// of the last ring); a strike's first sample is exactly 0 under ZERO START, so the state's sign
// shows there, once (the first sample that is not 0 clears it).
//
// Without --full: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE, 48 kHz, 512-sample
// blocks, HIT VARIATION on, the bake's switches (every pull request). --full: the six presets with a
// chain, 44.1, 48 and 96 kHz, 64- and 512-sample blocks, HIT VARIATION on and off, with the bake's
// switches; and at 48 kHz, 512-sample blocks, HIT VARIATION on, again with ZERO START on, with MERGE
// FADE on and (on the presets with doublets) with DOUBLETS at 100 % on every articulation, each alone
// (--switches adds those to any set, --all-switches runs them at every configuration of the set).
// Exit status 1 if any case fails.

#include "PluginProcessor.h"
#include "SlotTable.h"

#include "Bake.h"
#include "ChainSettings.h"
#include "FastEngine.h"
#include "Tuning.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <random>
#include <string>
#include <thread>
#include <vector>

namespace
{
using cymbalis::BakeData;
using cymbalis::FastEngine;

// The playing: row 0 BELL (20" THIN FLAT RIDE: CENTER), 1 BOW, 2 EDGE.
struct Strike
{
    double t;
    int row;
    double v;
};

std::vector<Strike> playing (double t0, double seconds, std::uint32_t seed)
{
    std::mt19937 rng (seed);
    std::uniform_real_distribution<double> u (0.0, 1.0);
    const auto velocity = [&] { return 0.3 + 0.7 * u (rng); };
    const auto row = [&] { return std::min (2, int (3.0 * u (rng))); };
    std::vector<Strike> out;
    double t = t0;
    while (t < t0 + seconds)
    {
        const double r = u (rng);
        if (r < 0.12) // a roll on one row
        {
            const int n = 6 + int (5.0 * u (rng)), w = row();
            const double gap = 0.035 + 0.025 * u (rng);
            for (int k = 0; k < n && t < t0 + seconds; ++k, t += gap)
                out.push_back ({ t, w, velocity() });
            t += 0.1;
        }
        else if (r < 0.27) // a flam
        {
            const int a = row(), b = row();
            out.push_back ({ t, a, velocity() });
            out.push_back ({ t + 0.004 + 0.021 * u (rng), b, velocity() });
            t += 0.17 + 0.15 * u (rng);
        }
        else
        {
            out.push_back ({ t, row(), velocity() });
            t += 0.12 + 0.2 * u (rng);
        }
    }
    std::stable_sort (out.begin(), out.end(), [] (const Strike& a, const Strike& b) { return a.t < b.t; });
    return out;
}

bool sameBits (float a, float b)
{
    return std::memcmp (&a, &b, sizeof (float)) == 0;
}

// Sample-by-sample comparison from `from` on.
struct Compare
{
    std::int64_t from = 0, firstDiff = -1, diffs = 0;
    double maxDiff = 0.0;
    int firstCh = -1;                 // the first difference's channel (0 left, 1 right; -1 not given)
    float firstA = 0.0f, firstB = 0.0f; // and its two samples (test, reference)
    std::int64_t signedZeros = 0, firstSignedZero = -1; // right-channel +0 against -0: the same value
    void add (std::int64_t at, const float* a, const float* b, int n, int ch = -1)
    {
        for (int i = 0; i < n; ++i)
            if (at + i >= from && ! sameBits (a[i], b[i]))
            {
                if (ch == 1 && std::fpclassify (a[i]) == FP_ZERO && std::fpclassify (b[i]) == FP_ZERO)
                {
                    if (firstSignedZero < 0)
                        firstSignedZero = at + i;
                    ++signedZeros;
                    continue;
                }
                if (firstDiff < 0)
                {
                    firstDiff = at + i;
                    firstCh = ch;
                    firstA = a[i];
                    firstB = b[i];
                }
                ++diffs;
                maxDiff = std::max (maxDiff, std::fabs (double (a[i]) - double (b[i])));
            }
    }
    bool identical() const { return diffs == 0; }
    std::string text (double sr) const
    {
        if (identical() && signedZeros == 0)
            return "bit-identical";
        if (identical())
        {
            char buf[160];
            std::snprintf (buf, sizeof (buf), "bit-identical (%lld right sample%s +0 against -0, from %.4f s: the high-pass's state)",
                           (long long) signedZeros, signedZeros == 1 ? "" : "s", double (firstSignedZero) / sr);
            return buf;
        }
        char buf[240];
        std::snprintf (buf, sizeof (buf), "DIFFERS from %.4f s (%lld samples, largest %.3g; the first%s %a against %a)", double (firstDiff) / sr,
                       (long long) diffs, maxDiff, firstCh == 0 ? " left," : firstCh == 1 ? " right," : ",", double (firstA), double (firstB));
        return buf;
    }
};

// ---------------------------------------------------------------------------------------------
// FastEngine

struct Event
{
    std::int64_t at;
    enum Kind { strike, chainOn, chainOff, tuning } kind;
    int slot = 0;
    double v = 0.0;
    int tuningIndex = 0;
    double pos = -1.0; // a strike's position (0 edge, 0.5 bow, 1 bell); below 0: its slot's
};

struct EnginePair
{
    EnginePair (std::shared_ptr<const BakeData> b, double rate, int blockSize)
        : bake (std::move (b)), test (bake), ref (bake), sr (rate), block (blockSize)
    {
        test.prepare (sr);
        ref.prepare (sr);
        rows[0] = bake->slotIndex ("BELL") >= 0 ? bake->slotIndex ("BELL") : bake->slotIndex ("CENTER");
        rows[1] = bake->slotIndex ("BOW");
        rows[2] = bake->slotIndex ("EDGE");
        tunings.push_back (bake->tuning);
    }

    std::shared_ptr<const BakeData> bake;
    FastEngine test, ref;
    double sr;
    int block;
    int rows[3] {};
    std::vector<cymbalis::Tuning> tunings; // [0]: the bake's
    std::int64_t now = 0;
    Compare cmp { INT64_MAX };
    bool record = false;
    std::vector<float> recTest, recRef; // L then R interleaved per sample pair, while recording
    std::int64_t silent[2] = { -1, -1 };

    std::int64_t samples (double t) const { return std::int64_t (std::llround (t * sr)); }

    std::vector<Event> strikes (const std::vector<Strike>& p) const
    {
        std::vector<Event> out;
        for (const auto& s : p)
            out.push_back ({ samples (s.t), Event::strike, rows[s.row], s.v });
        return out;
    }

    void apply (FastEngine& e, const Event& ev)
    {
        switch (ev.kind)
        {
            case Event::strike: e.strike (ev.slot, ev.v, ev.pos >= 0.0 ? ev.pos : bake->slots[size_t (ev.slot)].position); break;
            case Event::chainOn: e.setChain (true); break;
            case Event::chainOff: e.setChain (false); break;
            case Event::tuning: e.setTuning (tunings[size_t (ev.tuningIndex)], nullptr); break;
        }
    }

    void span (FastEngine& e, const std::vector<Event>& ev, size_t& k, std::int64_t a, std::int64_t b, float* L, float* R)
    {
        std::int64_t pos = a;
        while (k < ev.size() && ev[k].at < b)
        {
            if (ev[k].at > pos)
            {
                e.process (L + (pos - a), R + (pos - a), int (ev[k].at - pos));
                pos = ev[k].at;
            }
            apply (e, ev[k]);
            ++k;
        }
        if (pos < b)
            e.process (L + (pos - a), R + (pos - a), int (b - pos));
    }

    // Host blocks on the grid of `block` samples from 0, each engine split at its own events.
    void run (std::vector<Event> testEv, std::vector<Event> refEv, std::int64_t until)
    {
        const auto byTime = [] (const Event& a, const Event& b) { return a.at < b.at; };
        std::stable_sort (testEv.begin(), testEv.end(), byTime);
        std::stable_sort (refEv.begin(), refEv.end(), byTime);
        size_t kt = 0, kr = 0;
        std::vector<float> tl (static_cast<size_t> (block)), tr (static_cast<size_t> (block)), rl (static_cast<size_t> (block)), rr (static_cast<size_t> (block));
        while (now < until)
        {
            const std::int64_t end = std::min (until, (now / block + 1) * block);
            const int n = int (end - now);
            std::fill (tl.begin(), tl.end(), 0.0f);
            std::fill (tr.begin(), tr.end(), 0.0f);
            std::fill (rl.begin(), rl.end(), 0.0f);
            std::fill (rr.begin(), rr.end(), 0.0f);
            span (test, testEv, kt, now, end, tl.data(), tr.data());
            span (ref, refEv, kr, now, end, rl.data(), rr.data());
            cmp.add (now, tl.data(), rl.data(), n, 0);
            cmp.add (now, tr.data(), rr.data(), n, 1);
            if (record)
                for (int i = 0; i < n; ++i)
                {
                    recTest.push_back (tl[size_t (i)]);
                    recTest.push_back (tr[size_t (i)]);
                    recRef.push_back (rl[size_t (i)]);
                    recRef.push_back (rr[size_t (i)]);
                }
            if (end % block == 0)
            {
                if (silent[0] < 0 && test.isSilent())
                    silent[0] = end;
                if (silent[1] < 0 && ref.isSilent())
                    silent[1] = end;
            }
            now = end;
        }
    }

    // Host blocks with no events until both engines report silence (at most `maxS` seconds);
    // then on to the next block boundary. False if they did not fall silent.
    bool runUntilSilent (double maxS)
    {
        silent[0] = silent[1] = -1;
        const std::int64_t limit = now + samples (maxS);
        while (now < limit && (silent[0] < 0 || silent[1] < 0))
            run ({}, {}, std::min (limit, (now / block + 1) * block));
        return silent[0] >= 0 && silent[1] >= 0;
    }
};

std::shared_ptr<const BakeData> withHitVariation (const std::shared_ptr<const BakeData>& b, bool on)
{
    auto copy = std::make_shared<BakeData> (*b);
    copy->tuning.cymbal.hitVariation = on;
    return copy;
}

// The switches a configuration runs with: the bake's own, or one of ZERO START, MERGE FADE, SPACED STEREO and
// DOUBLETS (100 % on every articulation) on.
enum Switch { bakeSwitches, zeroStartOn, mergeFadeOn, spacedOn, doublets100 };

const char* switchName (int sw)
{
    static const char* const names[] = { "bake's", "ZERO START", "MERGE FADE", "SPACED STEREO", "DOUBLETS 100 %" };
    return names[sw];
}

// A copy of the bake with the switch on. DOUBLETS: the bake with its twins built (bakeWithTwins), as the
// plugin builds the cymbal once an articulation's value is above 0.
std::shared_ptr<const BakeData> withSwitch (const std::shared_ptr<const BakeData>& b, int sw)
{
    if (sw == bakeSwitches)
        return b;
    auto copy = std::make_shared<BakeData> (*b);
    if (sw == zeroStartOn)
        copy->tuning.cymbal.zeroStart = true;
    else if (sw == mergeFadeOn)
        copy->tuning.cymbal.mergeFade = true;
    else if (sw == spacedOn)
        copy->tuning.cymbal.spacedStereo = true;
    else
    {
        for (size_t s = 0; s < copy->slots.size(); ++s)
        {
            copy->slots[s].articulation.doubletsPct = 100.0;
            if (s < copy->tuning.articulations.size())
                copy->tuning.articulations[s].doubletsPct = 100.0;
        }
        return cymbalis::bakeWithTwins (*copy);
    }
    return copy;
}

// The dense roll: 32 EDGE strikes 60 ms apart at position 0.0, velocity 0.5 rising to 0.7, from t0. The
// engine keeps 24 strikes apart (FastEngine::kMaxComponents), so from the 25th (t0 + 1.44 s) on every
// strike forces a merge. The chain is switched at kMergedS (after the 28th strike, four merges in), and
// again 0.12 and 0.24 s later, while strikes are merged.
constexpr int kRollStrikes = 32;
constexpr double kRollGapS = 0.06, kMergedS = 1.65;
static_assert (FastEngine::kMaxComponents == 24, "the dense roll's merge times assume a pool of 24");

std::vector<Event> roll (const EnginePair& e, double t0)
{
    std::vector<Event> out;
    for (int k = 0; k < kRollStrikes; ++k)
    {
        Event ev { e.samples (t0 + kRollGapS * double (k)), Event::strike, e.rows[2], 0.5 + 0.2 * double (k) / double (kRollStrikes - 1) };
        ev.pos = 0.0;
        out.push_back (ev);
    }
    return out;
}

using Playing = std::function<std::vector<Event> (const EnginePair&)>;

struct Result
{
    std::string name, text;
    bool pass;
};

// Case A: toggled while nothing rings.
Result engineA (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    EnginePair e (bake, sr, block);
    e.cmp.from = 0;
    std::mt19937 rng (11);
    const auto toggles = [&] (std::int64_t from, std::int64_t to) {
        std::vector<std::int64_t> at;
        std::uniform_int_distribution<std::int64_t> pick (from, to - 1);
        for (int k = 0; k < 25; ++k)
            at.push_back (pick (rng));
        std::sort (at.begin(), at.end());
        std::vector<Event> ev;
        for (size_t k = 0; k < at.size(); ++k)
            ev.push_back ({ at[k], k % 2 == 0 ? Event::chainOn : Event::chainOff });
        ev.push_back ({ to - 1, Event::chainOff }); // inside the phase: run() takes events before its end
        return ev;
    };
    // The playing starts once the last switch-off's 50 ms fade has ended (fadeEnd below).
    const double fadeEnd = cymbalis::SizzleChain::kFadeS + 0.01;
    auto t1 = toggles (0, e.samples (3.0));
    e.run (t1, {}, e.samples (3.0));
    const auto p1 = e.strikes (playing (3.0 + fadeEnd, 6.0, 101));
    e.run (p1, p1, e.samples (9.0 + fadeEnd));
    bool ok = e.runUntilSilent (240.0);
    const double t0 = double (e.now) / sr;
    auto t2 = toggles (e.now, e.now + e.samples (3.0));
    e.run (t2, {}, e.now + e.samples (3.0));
    const auto p2 = e.strikes (playing (t0 + 3.0 + fadeEnd, 6.0, 102));
    e.run (p2, p2, e.now + e.samples (6.0 + fadeEnd));
    ok = ok && e.cmp.identical();
    return { "A", e.cmp.text (sr), ok };
}

// A copy of the bake with the sizzle muted (SIZZLE LEVEL -400 dB): the same switching, damping and
// random draws, no sizzle to speak of.
std::shared_ptr<const BakeData> muted (const std::shared_ptr<const BakeData>& b)
{
    auto copy = std::make_shared<BakeData> (*b);
    copy->tuning.cymbal.chainLevelDb = -400.0;
    return copy;
}

// A copy of the bake with the right-channel high-pass off (a tuning value).
std::shared_ptr<const BakeData> noHighPass (const std::shared_ptr<const BakeData>& b)
{
    auto copy = std::make_shared<BakeData> (*b);
    copy->tuning.cymbal.highPassOn = false;
    return copy;
}

// The fade window (the owner, 2026-11-27: the envelope freezes at the switch). From silence: the chain
// on at 0.5 s with nothing struck, off one sample before an EDGE strike at 1.0 -> bit-identical to
// the never-on strike throughout. Ringing: the playing with the chain on for 1 s, off one sample
// before an EDGE strike at 1.0, against the same without that strike, each also with the sizzle
// muted -> the fading sizzle the same with the strike as without it (within the float rounding of
// taking the cymbal away, -120 dB re the peak), and from the fade's end (one host block later) no
// ring-out: the left channel bit-identical to the muted one's, the right within -90 dB (the
// right-channel high-pass's trace of the sizzle). Where the right is above that (the 120 Hz high-pass
// settles over a few ms, and at small blocks the check starts 1 block after the fade), the trace must
// be the high-pass's own: with the high-pass off the right is bit-identical from the fade's end too,
// and with it on the trace falls below -90 dB within 10 ms (about five of the 120 Hz high-pass's
// time constants). The dense fade window: the same while ringing, with the dense roll, off one sample
// before its 29th strike (merged). The strike: play's strikeIndex-th event (below 0: its last); the
// events from it on are left out of both.
constexpr double kFadeRightLimit = 3.2e-5; // -90 dB re the peak: the right channel after the fade

struct FadeFigures
{
    double peak = 0.0, inFade = 0.0, left = 0.0, right = 0.0, sizzle = 0.0, lastAbove = -1.0;
};

FadeFigures fadeFigures (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, int strikeIndex)
{
    // (T, R) the strike and none, on the bake; (Tm, Rm) the same with the sizzle muted.
    EnginePair a (bake, sr, block), m (muted (bake), sr, block);
    a.record = m.record = true;
    auto p = play (a);
    if (strikeIndex < 0)
        strikeIndex = int (p.size()) - 1;
    const Event strike = p[size_t (strikeIndex)];
    p.erase (p.begin() + strikeIndex, p.end());
    const std::int64_t at = strike.at;
    auto te = p, re = p;
    for (auto* ev : { &te, &re })
    {
        ev->push_back ({ 0, Event::chainOn });
        ev->push_back ({ at - 1, Event::chainOff });
    }
    te.push_back (strike);
    a.run (te, re, at + a.samples (1.0));
    m.run (te, re, at + m.samples (1.0));
    const std::int64_t end = at + a.samples (cymbalis::SizzleChain::kFadeS) + block;
    FadeFigures f;
    for (size_t i = 0; i < a.recTest.size(); ++i)
        f.peak = std::max (f.peak, double (std::fabs (a.recTest[i])));
    for (size_t i = 0; i < a.recTest.size(); ++i)
    {
        const std::int64_t n = std::int64_t (i / 2);
        if (n < at - 1)
            continue;
        const double sT = double (a.recTest[i]) - double (m.recTest[i]), sR = double (a.recRef[i]) - double (m.recRef[i]);
        if (n < end)
        {
            f.inFade = std::max (f.inFade, std::fabs (sT - sR));
            f.sizzle = std::max (f.sizzle, std::fabs (sR));
        }
        else
        {
            (i % 2 == 0 ? f.left : f.right) = std::max (i % 2 == 0 ? f.left : f.right, std::fabs (sT));
            if (i % 2 == 1 && std::fabs (sT) > kFadeRightLimit * f.peak)
                f.lastAbove = double (n - end) / sr;
        }
    }
    return f;
}

Result fadeRinging (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, int strikeIndex,
                    const char* name)
{
    const FadeFigures f = fadeFigures (bake, sr, block, play, strikeIndex);
    const auto db = [&] (double x) { return x > 0.0 ? 20.0 * std::log10 (x / f.peak) : -999.0; };
    bool ok = f.inFade <= 1e-6 * f.peak && f.left <= 0.0 && f.right <= kFadeRightLimit * f.peak;
    char buf[500];
    int len = std::snprintf (buf, sizeof (buf), "a strike 1 sample after switching off changes the fading sizzle (%.1f dB re the peak at most) by %.1f dB re the peak at most; after the fade: left %s, right within %.1f dB re the peak",
                             db (f.sizzle), db (f.inFade), f.left <= 0.0 ? "bit-identical" : "DIFFERS", db (f.right));
    if (! ok && f.inFade <= 1e-6 * f.peak && f.left <= 0.0)
    {
        // The right channel's trace: the high-pass's own (see above)?
        const FadeFigures off = fadeFigures (noHighPass (bake), sr, block, play, strikeIndex);
        ok = off.right <= 0.0 && off.left <= 0.0 && f.lastAbove < 0.010;
        std::snprintf (buf + len, sizeof (buf) - size_t (len), " (the 120 Hz high-pass's trace: below -90 dB %.1f ms after the fade; with the high-pass off, right %s)",
                       1000.0 * (f.lastAbove + double (block) / sr), off.right <= 0.0 && off.left <= 0.0 ? "bit-identical" : "DIFFERS");
    }
    return { name, buf, ok };
}

std::pair<Result, Result> engineFade (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    Result silence;
    {
        EnginePair e (bake, sr, block);
        e.cmp.from = 0;
        const std::int64_t at = e.samples (1.0);
        std::vector<Event> te { { e.samples (0.5), Event::chainOn }, { at - 1, Event::chainOff }, { at, Event::strike, e.rows[2], 1.0 } };
        std::vector<Event> re { { at, Event::strike, e.rows[2], 1.0 } };
        e.run (te, re, e.samples (2.0));
        silence = { "Fade window (from silence)", e.cmp.text (sr) + " (a strike 1 sample after switching off)", e.cmp.identical() };
    }
    // Ringing: the playing to 0.98 s, then an EDGE strike at 1.0 at 1.0 s.
    const Playing play = [] (const EnginePair& e) {
        auto p = e.strikes (playing (0.0, 1.0 - 0.02, 501));
        p.push_back ({ e.samples (1.0), Event::strike, e.rows[2], 1.0 });
        return p;
    };
    return { silence, fadeRinging (bake, sr, block, play, -1, "Fade window (ringing)") };
}

// The switch's step (the owner, 2026-11-27: no click when the damping follows the switch): the playing,
// switched at 2 s while it rings, against the same playing with no switch; the sizzle muted, so
// that what changes is the damping of every ringing strike. Off: on from the start, off at 2 s
// (against on throughout); on: off from the start, on at 2 s (against off throughout). The largest
// sample-to-sample step from 2 ms before the switch to 10 ms after it (the damping applies at the
// next control point, at most 2.9 ms later) -> at most 5 % (0.4 dB) over the no-switch playing's.
// With the sizzle (reported): the same against the same playing with no switch. The dense step: the
// same with the dense roll, switched at 1.65 s (merged).
Result stepCase (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, double switchS, const char* name)
{
    double ratio[2][2] {}; // [muted, with sizzle][off, on]
    for (int withSizzle = 0; withSizzle < 2; ++withSizzle)
        for (int dir = 0; dir < 2; ++dir)
        {
            EnginePair e (withSizzle ? bake : muted (bake), sr, block);
            e.record = true;
            const auto p = play (e);
            auto te = p, re = p;
            if (dir == 0)
            {
                te.push_back ({ 0, Event::chainOn });
                re.push_back ({ 0, Event::chainOn });
                te.push_back ({ e.samples (switchS), Event::chainOff });
            }
            else
                te.push_back ({ e.samples (switchS), Event::chainOn });
            e.run (te, re, e.samples (switchS + 0.1));
            const std::int64_t a = e.samples (switchS - 0.002), b = e.samples (switchS + 0.010);
            double st = 0.0, sr0 = 0.0;
            for (std::int64_t n = a; n < b; ++n)
                for (int c = 0; c < 2; ++c)
                {
                    const size_t k = size_t (2 * n + c), k0 = size_t (2 * (n - 1) + c);
                    st = std::max (st, std::fabs (double (e.recTest[k]) - double (e.recTest[k0])));
                    sr0 = std::max (sr0, std::fabs (double (e.recRef[k]) - double (e.recRef[k0])));
                }
            ratio[withSizzle][dir] = sr0 > 0.0 ? st / sr0 : 1.0;
        }
    const auto db = [] (double r) { return 20.0 * std::log10 (r); };
    const bool ok = ratio[0][0] <= 1.05 && ratio[0][1] <= 1.05;
    char buf[300];
    std::snprintf (buf, sizeof (buf), "largest step around the switch against the same playing with no switch, the damping alone: off %+.2f dB, on %+.2f dB; with the sizzle: off %+.2f dB, on %+.2f dB",
                   db (ratio[0][0]), db (ratio[0][1]), db (ratio[1][0]), db (ratio[1][1]));
    return { name, buf, ok };
}

Result engineStep (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    return stepCase (bake, sr, block, [] (const EnginePair& e) { return e.strikes (playing (0.0, 4.0, 601)); }, 2.0, "Switch step");
}

// Cases B and G: struck while on; silence; the playing.
std::pair<Result, Result> engineBG (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    EnginePair e (bake, sr, block);
    auto p1 = e.strikes (playing (0.0, 3.0, 201));
    auto t1 = p1;
    t1.push_back ({ 0, Event::chainOn });
    t1.push_back ({ e.samples (3.0) - 1, Event::chainOff }); // inside the phase: run() takes events before its end
    e.run (t1, p1, e.samples (3.0));
    bool silentFirst = e.runUntilSilent (240.0);
    // 2 s more: the right-channel high-pass's memory of the last ring is not part of the
    // engine's silence test, and the engine that fell silent last still holds a trace of it
    // (up to about 1e-8 at the first strike, as between any two engines with different pasts).
    e.run ({}, {}, e.now + e.samples (2.0));
    silentFirst = silentFirst && e.test.isSilent() && e.ref.isSilent();
    const double silenceS = double (e.now) / sr;
    e.cmp.from = e.now;
    const auto p2 = e.strikes (playing (silenceS, 6.0, 202));
    e.run (p2, p2, e.now + e.samples (6.0));
    const bool silentAfter = e.runUntilSilent (240.0);
    char buf[200];
    std::snprintf (buf, sizeof (buf), "%s (silent at %.2f s)", e.cmp.text (sr).c_str(), silenceS);
    Result b { "B", buf, silentFirst && e.cmp.identical() };
    std::snprintf (buf, sizeof (buf), "%s (test %.3f s, never-on %.3f s)", e.silent[0] == e.silent[1] ? "same block" : "DIFFERENT BLOCKS",
                   double (e.silent[0]) / sr, double (e.silent[1]) / sr);
    Result g { "G", buf, silentAfter && e.silent[0] == e.silent[1] };
    return { b, g };
}

// Case C: the chain's values changed while off.
Result engineC (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    EnginePair e (bake, sr, block);
    e.cmp.from = 0;
    for (const auto& k : cymbalis::chainKeys())
        for (const double v : { k.lo, k.hi })
        {
            auto t = bake->tuning;
            t.cymbal.*(k.member) = v;
            e.tunings.push_back (t);
        }
    const auto p = e.strikes (playing (0.0, 8.0, 301));
    auto te = p, re = p;
    for (int i = 1; i < (int) e.tunings.size(); ++i)
    {
        const std::int64_t at = e.samples (0.2 + 0.4 * (i - 1));
        te.push_back ({ at, Event::tuning, 0, 0.0, i });
        re.push_back ({ at, Event::tuning, 0, 0.0, 0 });
    }
    e.run (te, re, e.samples (8.0));
    return { "C", e.cmp.text (sr), e.cmp.identical() };
}

// A no-chain control not run (case D runs them only as far as needed).
constexpr double kNotRun = -999.0;

std::string controlText (double v)
{
    if (v <= kNotRun)
        return "not run";
    char b[32];
    std::snprintf (b, sizeof (b), "%.1f dB", v);
    return b;
}

// Case D: played through the switch-off.
struct DResult
{
    Result result, criterion;
    double worstRiseDb = -1e9, worstRiseAt = 0.0, largestRel = 0.0, largestAt = 0.0;
    std::vector<std::pair<double, double>> levels; // (time, difference re the signal, dB) per 0.5 s
    std::vector<double> excess; // per 0.5 s: dB the difference stands over the ring-out alone's
    double worstExcess = -1e9, worstExcessAt = 0.0;
    // The residual: the difference minus the ring-out alone's difference, per 0.5 s from the
    // fade's end, re the signal and re the ring-out's difference (dB).
    std::vector<double> residual;
    double worstResSig = -1e9, worstResSigAt = 0.0, worstResRing = -1e9, worstResRingAt = 0.0;
    // The no-chain controls, run only when the residual is above kResidualLimitDb: the same playing
    // without the chain, the strikes made before the switch 3 dB quieter above 4 kHz (the band
    // control), ringing as the chain's divisor with the gate open makes them (the ring control) or each
    // quieter per band by what the chain's extra decay takes by the switch (the aged control) -- the
    // check is the largest, plus kControlToleranceDb -- or 1 dB quieter (the level control, reported):
    // the engine's own residual.
    double bandControl = kNotRun, levelControl = kNotRun, ringControl = kNotRun, agedControl = kNotRun;
    bool controlled = false;
    int strikesAfter = 0, rises = 0;
};

// The residual's limit (the owner, 2026-11-27: from 50 ms after switching off, the only difference from
// a chain never on is that the strikes made while on are quieter, by what they lost, and decay at
// the normal rates): in no 0.5 s window from the fade's end may the difference, less the
// difference those strikes make played by themselves, stand more than this re the playing.
constexpr double kResidualLimitDb = -45.0;

// Above the limit, how far the residual may stand over the largest no-chain control: the aged control
// takes each band's median mode rate and the gate open throughout, which models the chain's loss to
// within this on the presets with a chain (22" RAVEN MEDIUM-THIN RIDE up to 2.8 dB under its residual, the other five within
// 0.5 dB; docs/PORT_MAP.md, "Sizzle chain", "Off is off", case D).
constexpr double kControlToleranceDb = 3.5;

// The engine itself does not superpose on today's data (docs/PORT_MAP.md, "Sizzle chain", "Off is
// off", case D): with no chain at all, changing the strikes made before the switch leaves a
// residual of its own after it (the merges, the skip test and the contact steps depend on what
// is ringing). The control measures it: the same playing, no chain, each of the test engine's
// strikes before switchS played with changed (its age at switchS, s), set just before it (back to the
// bake's tuning at switchS), against the bake's tuning throughout; the residual as in D, per 0.5 s
// window from `fromS`, worst re the playing.
double controlResidual (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, double switchS,
                        double totalS, double fromS, const std::function<cymbalis::Tuning (double)>& changed)
{
    EnginePair e (bake, sr, block), o (bake, sr, block);
    e.record = o.record = true;
    const auto ev = play (e);
    // Each strike before the switch: its own tuning, changed (its age at the switch, s), set just before it.
    std::vector<Event> tv, tvOn, rv, rvOn;
    for (const auto& x : ev)
    {
        const bool before = x.at < e.samples (switchS);
        if (before && x.kind == Event::strike)
        {
            const int index = int (e.tunings.size());
            const auto t = changed (switchS - double (x.at) / sr);
            e.tunings.push_back (t);
            o.tunings.push_back (t);
            tv.push_back ({ x.at, Event::tuning, 0, 0.0, index });
            tvOn.push_back ({ x.at, Event::tuning, 0, 0.0, index });
        }
        tv.push_back (x);
        rv.push_back (x);
        if (before)
        {
            tvOn.push_back (x);
            rvOn.push_back (x);
        }
    }
    for (auto* v : { &tv, &tvOn })
        v->push_back ({ e.samples (switchS), Event::tuning, 0, 0.0, 0 });
    e.run (tv, rv, e.samples (totalS));
    o.run (tvOn, rvOn, o.samples (totalS));
    const std::int64_t n = std::int64_t (e.recTest.size() / 2);
    double worst = -999.0;
    for (double t = switchS; t + 0.5 <= totalS + 1e-9; t += 0.5)
    {
        double r2 = 0.0, s2 = 0.0;
        for (std::int64_t i = e.samples (std::max (t, fromS)); i < e.samples (t + 0.5) && i < n; ++i)
            for (int c = 0; c < 2; ++c)
            {
                const size_t k = size_t (2 * i + c);
                const double x = (double (e.recTest[k]) - double (e.recRef[k])) - (double (o.recTest[k]) - double (o.recRef[k]));
                r2 += x * x;
                s2 += double (e.recRef[k]) * double (e.recRef[k]);
            }
        if (r2 > 0.0 && s2 > 0.0)
            worst = std::max (worst, 10.0 * std::log10 (r2 / s2));
    }
    return worst;
}

double controlResidual (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, double switchS,
                        double totalS, double fromS, const cymbalis::Tuning& changed)
{
    return controlResidual (bake, sr, block, play, switchS, totalS, fromS, [&] (double) { return changed; });
}

// D: the playing for 24 s, off at 4 s. Dense D: the dense roll, off at 1.65 s (merged), and the roll
// again at 4 and 8 s, 12 s in all.
DResult dCase (const std::shared_ptr<const BakeData>& bake, double sr, int block, const Playing& play, double switchS, double totalS,
               const char* name)
{
    EnginePair e (bake, sr, block);
    e.record = true;
    const auto ev = play (e);
    auto te = ev;
    te.push_back ({ 0, Event::chainOn });
    te.push_back ({ e.samples (switchS), Event::chainOff });
    e.run (te, ev, e.samples (totalS));

    // The ring-out alone: the same engines playing only the strikes made before the switch.
    EnginePair o (bake, sr, block);
    o.record = true;
    std::vector<Event> whileOn;
    for (const auto& x : ev)
        if (x.at < e.samples (switchS))
            whileOn.push_back (x);
    auto ote = whileOn;
    ote.push_back ({ 0, Event::chainOn });
    ote.push_back ({ o.samples (switchS), Event::chainOff });
    o.run (ote, whileOn, o.samples (totalS));

    DResult d;
    const size_t n = e.recTest.size() / 2;
    const auto rms = [&] (const std::vector<float>* a, const std::vector<float>* b, std::int64_t from, std::int64_t to) {
        double s = 0.0;
        from = std::max<std::int64_t> (from, 0);
        to = std::min<std::int64_t> (to, std::int64_t (n));
        for (std::int64_t i = from; i < to; ++i)
            for (int c = 0; c < 2; ++c)
            {
                const double x = double ((*a)[size_t (2 * i + c)]) - (b != nullptr ? double ((*b)[size_t (2 * i + c)]) : 0.0);
                s += x * x;
            }
        return to > from ? std::sqrt (s / double (2 * (to - from))) : 0.0;
    };
    const std::int64_t w = e.samples (0.02);
    for (const auto& s : ev)
    {
        if (s.kind != Event::strike || s.at < e.samples (switchS))
            continue;
        ++d.strikesAfter;
        const std::int64_t at = s.at;
        const double before = rms (&e.recTest, &e.recRef, at - w, at), after = rms (&e.recTest, &e.recRef, at, at + w);
        double rise = 0.0;
        if (after > 0.0)
            rise = before > 0.0 ? 20.0 * std::log10 (after / before) : 1e9;
        if (rise > 0.5)
            ++d.rises;
        if (rise > d.worstRiseDb)
        {
            d.worstRiseDb = rise;
            d.worstRiseAt = double (s.at) / sr;
        }
    }
    double peak = 0.0;
    for (float x : e.recRef)
        peak = std::max (peak, double (std::fabs (x)));
    for (size_t i = size_t (e.samples (switchS)) * 2; i < e.recTest.size(); ++i)
    {
        const double x = std::fabs (double (e.recTest[i]) - double (e.recRef[i]));
        if (peak > 0.0 && x / peak > d.largestRel)
        {
            d.largestRel = x / peak;
            d.largestAt = double (i / 2) / sr;
        }
    }
    const auto resRms = [&] (std::int64_t from, std::int64_t to) {
        double s2 = 0.0;
        from = std::max<std::int64_t> (from, 0);
        to = std::min<std::int64_t> (to, std::int64_t (n));
        for (std::int64_t i = from; i < to; ++i)
            for (int c = 0; c < 2; ++c)
            {
                const size_t k = size_t (2 * i + c);
                const double x = (double (e.recTest[k]) - double (e.recRef[k])) - (double (o.recTest[k]) - double (o.recRef[k]));
                s2 += x * x;
            }
        return to > from ? std::sqrt (s2 / double (2 * (to - from))) : 0.0;
    };
    const double fadeEndS = switchS + cymbalis::SizzleChain::kFadeS + double (block) / sr;
    for (double t = switchS; t + 0.5 <= totalS + 1e-9; t += 0.5)
    {
        const double ta = std::max (t, fadeEndS);
        const double res = resRms (e.samples (ta), e.samples (t + 0.5));
        const double sigR = rms (&e.recRef, nullptr, e.samples (ta), e.samples (t + 0.5));
        const double ringR = rms (&o.recTest, &o.recRef, o.samples (ta), o.samples (t + 0.5));
        const double rs = res > 0.0 && sigR > 0.0 ? 20.0 * std::log10 (res / sigR) : -999.0;
        const double rr = res > 0.0 && ringR > 0.0 ? 20.0 * std::log10 (res / ringR) : (res > 0.0 ? 999.0 : -999.0);
        d.residual.push_back (rs);
        if (rs > d.worstResSig) { d.worstResSig = rs; d.worstResSigAt = t; }
        if (res > 1e-6 && rr > d.worstResRing) { d.worstResRing = rr; d.worstResRingAt = t; }
        const double diff = rms (&e.recTest, &e.recRef, e.samples (t), e.samples (t + 0.5));
        const double sig = rms (&e.recRef, nullptr, e.samples (t), e.samples (t + 0.5));
        const double ring = rms (&o.recTest, &o.recRef, o.samples (t), o.samples (t + 0.5));
        d.levels.push_back ({ t, diff > 0.0 && sig > 0.0 ? 20.0 * std::log10 (diff / sig) : -999.0 });
        // The leak: what the difference stands over the ring-out alone, where it is above -120 dBFS.
        const double ex = diff > 1e-6 ? 20.0 * std::log10 (diff / std::max (ring, 1e-12)) : -999.0;
        d.excess.push_back (ex);
        if (ex > d.worstExcess)
        {
            d.worstExcess = ex;
            d.worstExcessAt = t;
        }
    }
    if (d.worstResSig > kResidualLimitDb)
    {
        // Above the limit: the engine's own residual for the same playing, with no chain.
        auto band = bake->tuning, level = bake->tuning;
        for (auto& a : band.articulations)
            for (int j = 0; j < cymbalis::kExcitationBands; ++j)
                if (cymbalis::excitationBandCentre (j) >= 4000.0)
                    a.bandDb[size_t (j)] -= 3.0;
        for (auto& a : level.articulations)
            a.levelDb -= 1.0;
        // The ring and aged controls take the chain's damping at the full share (s = 1), not each strike's
        // share by position (FastEngine::chainScale): case D's residual doesn't fall in proportion to the
        // share (22" RAVEN MEDIUM-THIN RIDE at 48 kHz / 512, the share 1, 0.5 and 0.05 everywhere: -37.4, -38.3 and -48.5 dB),
        // so controls scaled by it understate it (docs/PORT_MAP.md, "Sizzle chain", "Criteria changed").
        // The ring control: each band's T60 / (1 + DAMPING (f / 4 kHz) ^ 1.5 + DAMPING), the chain's
        // divisor with the gate open at the band's centre, for the strikes before the switch.
        auto ring = bake->tuning;
        const double damping = bake->tuning.cymbal.chainDamping;
        for (int j = 0; j < cymbalis::kExcitationBands; ++j)
            ring.cymbal.ringBand[size_t (j)] /= 1.0 + damping * std::pow (cymbalis::excitationBandCentre (j) / 4000.0, 1.5) + damping;
        // The aged control: each strike before the switch quieter in band j by what the chain's extra
        // decay with the gate open takes in its time to the switch, 8.686 (DAMPING (f_j / 4 kHz) ^ 1.5 +
        // DAMPING) x lambda_j x age dB (at most 120), lambda_j the median ln 1000 / T60 of the band's modes:
        // as the envelope strikes' E and the other strikes' faster ring lose it, kept after the switch.
        const size_t nm = bake->freqHz.size();
        std::vector<double> t60 (nm);
        cymbalis::tunedT60 (bake->tuning.cymbal, bake->pythonT60S.data(), bake->freqHz.data(), int (nm), t60.data());
        std::array<std::vector<double>, cymbalis::kExcitationBands> rates;
        for (size_t i = 0; i < nm; ++i)
            rates[size_t (cymbalis::excitationBand (bake->freqHz[i]))].push_back (bake->log1000 / t60[i]);
        std::array<double, cymbalis::kExcitationBands> dbPerS {};
        for (int j = 0; j < cymbalis::kExcitationBands; ++j)
        {
            auto& v = rates[size_t (j)];
            if (v.empty())
                continue;
            std::nth_element (v.begin(), v.begin() + std::ptrdiff_t (v.size() / 2), v.end());
            const double extra = damping * std::pow (cymbalis::excitationBandCentre (j) / 4000.0, 1.5) + damping;
            dbPerS[size_t (j)] = 20.0 / std::log (10.0) * extra * v[v.size() / 2];
        }
        const auto aged = [&] (double age) {
            auto t = bake->tuning;
            for (auto& a : t.articulations)
                for (int j = 0; j < cymbalis::kExcitationBands; ++j)
                    a.bandDb[size_t (j)] -= std::min (dbPerS[size_t (j)] * age, 120.0);
            return t;
        };
        // Run only as far as needed (each is as long as the case itself): the aged control, then the ring
        // and the band controls while none is met; the level control only when none is (kNotRun: not run).
        const auto met = [&] { return d.worstResSig <= std::max ({ d.bandControl, d.ringControl, d.agedControl }) + kControlToleranceDb; };
        d.agedControl = controlResidual (bake, sr, block, play, switchS, totalS, fadeEndS, aged);
        if (! met())
            d.ringControl = controlResidual (bake, sr, block, play, switchS, totalS, fadeEndS, ring);
        if (! met())
            d.bandControl = controlResidual (bake, sr, block, play, switchS, totalS, fadeEndS, band);
        if (! met())
            d.levelControl = controlResidual (bake, sr, block, play, switchS, totalS, fadeEndS, level);
        d.controlled = true;
    }
    char buf[700];
    std::snprintf (buf, sizeof (buf), "from the fade's end the difference, less what the strikes made while on make played by themselves, stands at most %.1f dB re the playing (at %.1f s; limit %.0f dB); the difference itself at most %.1f dB over theirs (at %.1f s, where above -120 dBFS); largest |difference| %.1f dB re the peak (at %.2f s)",
                   d.worstResSig, d.worstResSigAt, kResidualLimitDb, d.worstExcess, d.worstExcessAt, d.largestRel > 0.0 ? 20.0 * std::log10 (d.largestRel) : -999.0, d.largestAt);
    std::string text = buf;
    if (d.controlled)
    {
        std::snprintf (buf, sizeof (buf), "; above the limit, so against the engine's own residual with no chain (run as far as needed), the "
                                          "strikes before the switch each quieter by what the chain's extra decay takes by the switch: %s, ringing "
                                          "as the chain's divisor with the gate open makes them: %s, 3 dB quieter above 4 kHz: %s (the largest must "
                                          "not be exceeded by more than %.1f dB), 1 dB quieter: %s (reported)",
                       controlText (d.agedControl).c_str(), controlText (d.ringControl).c_str(), controlText (d.bandControl).c_str(),
                       kControlToleranceDb, controlText (d.levelControl).c_str());
        text += buf;
    }
    d.result = { name, text,
                 d.worstResSig <= kResidualLimitDb
                     || (d.controlled && d.worstResSig <= std::max ({ d.bandControl, d.ringControl, d.agedControl }) + kControlToleranceDb) };
    char rise[64];
    std::snprintf (rise, sizeof (rise), d.worstRiseDb > 1e8 ? "from silence" : "%.1f dB", d.worstRiseDb);
    std::snprintf (buf, sizeof (buf), "the task's 0.5 dB criterion: %d of %d strikes after the switch raise the difference by more (worst %s at %.2f s); reported, not checked (docs/PORT_MAP.md)",
                   d.rises, d.strikesAfter, rise, d.worstRiseAt);
    d.criterion = { std::string (name) + " (rise at a strike)", buf, true };
    return d;
}

DResult engineD (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    return dCase (bake, sr, block, [] (const EnginePair& e) { return e.strikes (playing (0.0, 24.0, 401)); }, 4.0, 24.0, "D");
}

// Dense B and G: the dense roll with the chain on, off at 1.65 s, on at 1.77 s, off at 1.89 s (merged);
// silence; the roll again.
std::pair<Result, Result> engineDenseBG (const std::shared_ptr<const BakeData>& bake, double sr, int block)
{
    EnginePair e (bake, sr, block);
    const auto r1 = roll (e, 0.0);
    auto t1 = r1;
    t1.push_back ({ 0, Event::chainOn });
    t1.push_back ({ e.samples (kMergedS), Event::chainOff });
    t1.push_back ({ e.samples (kMergedS + 0.12), Event::chainOn });
    t1.push_back ({ e.samples (kMergedS + 0.24), Event::chainOff });
    e.run (t1, r1, e.samples (2.0));
    bool silentFirst = e.runUntilSilent (240.0);
    e.run ({}, {}, e.now + e.samples (2.0)); // as B
    silentFirst = silentFirst && e.test.isSilent() && e.ref.isSilent();
    const double silenceS = double (e.now) / sr;
    e.cmp.from = e.now;
    const auto r2 = roll (e, silenceS);
    e.run (r2, r2, e.now + e.samples (2.0));
    const bool silentAfter = e.runUntilSilent (240.0);
    char buf[200];
    std::snprintf (buf, sizeof (buf), "%s (silent at %.2f s)", e.cmp.text (sr).c_str(), silenceS);
    Result b { "Dense B", buf, silentFirst && e.cmp.identical() };
    std::snprintf (buf, sizeof (buf), "%s (test %.3f s, never-on %.3f s)", e.silent[0] == e.silent[1] ? "same block" : "DIFFERENT BLOCKS",
                   double (e.silent[0]) / sr, double (e.silent[1]) / sr);
    Result g { "Dense G", buf, silentAfter && e.silent[0] == e.silent[1] };
    return { b, g };
}

// ---------------------------------------------------------------------------------------------
// CymbalisProcessor

struct ProcEvent
{
    std::int64_t at;
    enum Kind { noteOn, chainSwitch, otherSwitch } kind;
    int note = 0, velocity = 0;
    bool on = false;
    int preset = 0;
};

struct ProcPair
{
    ProcPair (double rate, int blockSize) : sr (rate), block (blockSize)
    {
        test = std::make_unique<CymbalisProcessor>();
        ref = std::make_unique<CymbalisProcessor>();
    }
    std::unique_ptr<CymbalisProcessor> test, ref;
    double sr;
    int block;
    std::int64_t now = 0;
    Compare cmp { INT64_MAX };
    bool randomBlocks = false;
    std::mt19937 rng { 5 };
    std::int64_t quietSince[2] = { 0, 0 };

    std::int64_t samples (double t) const { return std::int64_t (std::llround (t * sr)); }

    static void prepare (CymbalisProcessor& p, double rate, int blockSize) { p.prepareToPlay (rate, blockSize); }
    void prepareBoth()
    {
        prepare (*test, sr, block);
        prepare (*ref, sr, block);
    }
    // A preset switch, built at once by prepareToPlay in both.
    void setPreset (int k)
    {
        test->setPreset (k);
        ref->setPreset (k);
        prepareBoth();
    }
    // HIT VARIATION and the configuration's switch, in both (before prepareBoth, which builds the cymbal
    // with them: with its twins for DOUBLETS).
    void configure (int preset, bool hv, int sw)
    {
        for (auto* p : { test.get(), ref.get() })
        {
            auto t = p->tuning (preset);
            t.cymbal.hitVariation = hv;
            if (sw == zeroStartOn)
                t.cymbal.zeroStart = true;
            else if (sw == mergeFadeOn)
                t.cymbal.mergeFade = true;
            else if (sw == spacedOn)
                t.cymbal.spacedStereo = true;
            else if (const auto b = p->presetBake (preset); sw == doublets100 && b != nullptr && b->doublets.present)
                for (size_t k = 0; k < b->slots.size() && k < t.articulations.size(); ++k)
                    t.articulations[k].doubletsPct = 100.0;
            p->setTuning (preset, t);
        }
    }

    std::vector<ProcEvent> notes (int preset, const std::vector<Strike>& p) const
    {
        std::vector<ProcEvent> out;
        for (const auto& s : p)
            out.push_back ({ samples (s.t), ProcEvent::noteOn, test->slotNote (preset, s.row == 0 ? 0 : s.row == 1 ? 1 : 2),
                             std::clamp (int (std::lround (s.v * 127.0)), 1, 127) });
        return out;
    }

    void run (std::vector<ProcEvent> testEv, std::vector<ProcEvent> refEv, std::int64_t until)
    {
        const auto byTime = [] (const ProcEvent& a, const ProcEvent& b) { return a.at < b.at; };
        std::stable_sort (testEv.begin(), testEv.end(), byTime);
        std::stable_sort (refEv.begin(), refEv.end(), byTime);
        size_t kt = 0, kr = 0;
        juce::AudioBuffer<float> bt (2, block), br (2, block);
        std::uniform_int_distribution<int> size (1, block);
        while (now < until)
        {
            const int n = int (std::min<std::int64_t> (until - now, randomBlocks ? size (rng) : block));
            const std::int64_t end = now + n;
            const auto events = [&] (CymbalisProcessor& p, const std::vector<ProcEvent>& ev, size_t& k, juce::MidiBuffer& midi) {
                // The switches change between blocks: before this block, those due by its end.
                for (; k < ev.size() && ev[k].at < end; ++k)
                {
                    if (ev[k].kind == ProcEvent::noteOn)
                        midi.addEvent (juce::MidiMessage::noteOn (p.midiChannel(), ev[k].note, (juce::uint8) ev[k].velocity),
                                       int (std::max<std::int64_t> (0, ev[k].at - now)));
                    else
                        p.setChainOn (ev[k].kind == ProcEvent::chainSwitch ? p.presetIndex() : ev[k].preset, ev[k].on);
                }
            };
            juce::MidiBuffer mt, mr;
            events (*test, testEv, kt, mt);
            events (*ref, refEv, kr, mr);
            bt.setSize (2, n, false, false, true);
            br.setSize (2, n, false, false, true);
            bt.clear();
            br.clear();
            test->processBlock (bt, mt);
            ref->processBlock (br, mr);
            for (int c = 0; c < 2; ++c)
                cmp.add (now, bt.getReadPointer (c), br.getReadPointer (c), n, c);
            for (int w = 0; w < 2; ++w)
            {
                const auto& b = w == 0 ? bt : br;
                bool zero = true;
                for (int c = 0; c < 2 && zero; ++c)
                    for (int i = 0; i < n && zero; ++i)
                        zero = juce::exactlyEqual (b.getSample (c, i), 0.0f);
                if (! zero)
                    quietSince[w] = end;
            }
            now = end;
        }
    }
    // Until both outputs have been silent (exact zeros) for 1 s, at most `maxS` seconds.
    bool runUntilQuiet (double maxS)
    {
        const std::int64_t limit = now + samples (maxS), second = samples (1.0);
        while (now < limit && (now - quietSince[0] < second || now - quietSince[1] < second))
            run ({}, {}, std::min (limit, now + block));
        return now < limit;
    }
};

Result procA (int preset, double sr, int block, bool hv, int sw)
{
    ProcPair p (sr, block);
    p.test->setPreset (preset);
    p.ref->setPreset (preset);
    p.configure (preset, hv, sw);
    p.prepareBoth();
    p.cmp.from = 0;
    p.randomBlocks = true;
    std::mt19937 rng (21);
    std::uniform_int_distribution<std::int64_t> pick (0, p.samples (3.0) - 1);
    std::vector<ProcEvent> te;
    for (int k = 0; k < 40; ++k)
    {
        const bool other = k % 4 == 3; // another preset's switch now and then
        te.push_back ({ pick (rng), other ? ProcEvent::otherSwitch : ProcEvent::chainSwitch, 0, 0, k % 2 == 0, other ? (preset + 1) % cymbalis::kNumPresets : 0 });
    }
    std::sort (te.begin(), te.end(), [] (const ProcEvent& a, const ProcEvent& b) { return a.at < b.at; });
    te.push_back ({ p.samples (3.0) - 1, ProcEvent::chainSwitch, 0, 0, false }); // inside the phase
    p.run (te, {}, p.samples (3.0));
    const double fadeEnd = cymbalis::SizzleChain::kFadeS + 0.01; // the playing after the last fade-out
    const auto n = p.notes (preset, playing (3.0 + fadeEnd, 6.0, 501));
    p.run (n, n, p.samples (9.0 + fadeEnd));
    return { "A (processor)", p.cmp.text (sr), p.cmp.identical() };
}

Result procC (int preset, double sr, int block, bool hv, int sw)
{
    ProcPair p (sr, block);
    p.test->setPreset (preset);
    p.ref->setPreset (preset);
    p.configure (preset, hv, sw);
    p.prepareBoth();
    p.cmp.from = 0;
    const auto n = p.notes (preset, playing (0.0, 7.0, 601));
    // The chain's values to each end of their ranges, one every 0.4 s, between blocks.
    std::vector<cymbalis::Tuning> values;
    for (const auto& k : cymbalis::chainKeys())
        for (const double v : { k.lo, k.hi })
        {
            auto t = p.test->tuning (preset);
            t.cymbal.*(k.member) = v;
            values.push_back (t);
        }
    for (size_t i = 0; i < values.size(); ++i)
    {
        const std::int64_t at = p.samples (0.2 + 0.4 * double (i));
        std::vector<ProcEvent> due;
        for (const auto& e : n)
            if (e.at >= p.now && e.at < at)
                due.push_back (e);
        p.run (due, due, at);
        p.test->setTuning (preset, values[i]);
        p.ref->setTuning (preset, p.ref->tuning (preset)); // the same call with its own values
    }
    std::vector<ProcEvent> rest;
    for (const auto& e : n)
        if (e.at >= p.now)
            rest.push_back (e);
    p.run (rest, rest, p.samples (7.0));
    return { "C (processor)", p.cmp.text (sr), p.cmp.identical() };
}

Result procE (int preset, int other, double sr, int block, bool hv, int sw, const char* name)
{
    ProcPair p (sr, block);
    p.test->setPreset (preset);
    p.ref->setPreset (preset);
    for (const int k : { preset, other })
        p.configure (k, hv, sw);
    p.prepareBoth();
    p.test->setChainOn (preset, true);
    auto n1 = p.notes (preset, playing (0.0, 2.0, 701));
    p.run (n1, n1, p.samples (2.0));
    p.cmp.from = p.now; // from the switch to the other preset on
    p.setPreset (other);
    auto n2 = p.notes (other, playing (2.0, 1.0, 702));
    p.run (n2, n2, p.samples (3.0));
    p.setPreset (preset);
    p.test->setChainOn (preset, false);
    auto n3 = p.notes (preset, playing (3.0, 6.0, 703));
    p.run (n3, n3, p.samples (9.0));
    return { name, p.cmp.text (sr), p.cmp.identical() };
}

std::vector<Result> procF (int preset, double sr, int block, bool hv, int sw)
{
    std::vector<Result> out;
    const auto restoreInto = [&] (CymbalisProcessor& from, CymbalisProcessor& into) {
        juce::MemoryBlock state;
        from.getStateInformation (state);
        into.setStateInformation (state.getData(), (int) state.getSize());
    };
    // F1: saved with the chain on (nothing struck), restored into a new processor, switched off.
    {
        ProcPair p (sr, block);
        p.test->setPreset (preset);
        p.ref->setPreset (preset);
        p.configure (preset, hv, sw);
        p.prepareBoth();
        p.test->setChainOn (preset, true);
        ProcPair q (sr, block);
        restoreInto (*p.test, *q.test);
        restoreInto (*p.ref, *q.ref);
        q.prepareBoth();
        const bool restoredOn = q.test->chainOn (preset);
        q.test->setChainOn (preset, false);
        q.cmp.from = 0;
        const auto n = q.notes (preset, playing (0.0, 6.0, 801));
        q.run (n, n, q.samples (6.0));
        out.push_back ({ "F1 (session)", q.cmp.text (sr) + (restoredOn ? "" : " (the switch was not restored on)"), restoredOn && q.cmp.identical() });
    }
    // F2: on, struck, saved and restored into the same processor while it rings, off, silence.
    {
        ProcPair p (sr, block);
        p.test->setPreset (preset);
        p.ref->setPreset (preset);
        p.configure (preset, hv, sw);
        p.prepareBoth();
        p.test->setChainOn (preset, true);
        const auto n1 = p.notes (preset, playing (0.0, 3.0, 802));
        p.run (n1, n1, p.samples (3.0));
        restoreInto (*p.test, *p.test);
        restoreInto (*p.ref, *p.ref);
        const bool restoredOn = p.test->chainOn (preset);
        p.test->setChainOn (preset, false);
        const bool quiet = p.runUntilQuiet (240.0);
        p.cmp.from = p.now;
        const double t0 = double (p.now) / sr;
        const auto n2 = p.notes (preset, playing (t0, 6.0, 803));
        p.run (n2, n2, p.now + p.samples (6.0));
        char buf[200];
        std::snprintf (buf, sizeof (buf), "%s (silent from %.2f s)%s", p.cmp.text (sr).c_str(), t0 - 1.0, restoredOn ? "" : " (the switch was not restored on)");
        out.push_back ({ "F2 (session)", buf, quiet && restoredOn && p.cmp.identical() });
    }
    // F3: on, struck, off, saved; restored into a new processor.
    {
        ProcPair p (sr, block);
        p.test->setPreset (preset);
        p.ref->setPreset (preset);
        p.configure (preset, hv, sw);
        p.prepareBoth();
        p.test->setChainOn (preset, true);
        const auto n1 = p.notes (preset, playing (0.0, 3.0, 804));
        p.run (n1, n1, p.samples (3.0));
        p.test->setChainOn (preset, false);
        ProcPair q (sr, block);
        restoreInto (*p.test, *q.test);
        restoreInto (*p.ref, *q.ref);
        q.prepareBoth();
        q.cmp.from = 0;
        const auto n2 = q.notes (preset, playing (0.0, 6.0, 805));
        q.run (n2, n2, q.samples (6.0));
        out.push_back ({ "F3 (session)", q.cmp.text (sr), ! q.test->chainOn (preset) && q.cmp.identical() });
    }
    return out;
}

int presetIndex (const char* id)
{
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (std::string (cymbalis::kPresets[(size_t) k].id) == id)
            return k;
    return -1;
}

// One configuration's cases, as table rows, and case D's levels line; its case count and failures.
struct ConfigOutput
{
    std::vector<std::string> rows;
    std::string dLine;
    // Case D's and Dense D's worst residual and, where run, the no-chain controls (band, level).
    double dRes = 0.0, dBand = -999.0, dRing = -999.0, dAged = -999.0, dLevel = -999.0;
    double denseRes = 0.0, denseBand = -999.0, denseRing = -999.0, denseAged = -999.0, denseLevel = -999.0;
    bool dControlled = false, denseControlled = false;
    int cases = 0, failures = 0;
    double engineS = 0.0, processorS = 0.0;
};

struct Config
{
    const char* id;
    int preset, other;
    std::shared_ptr<const BakeData> bake;
    double sr;
    int block;
    bool hv;
    int sw;
};

ConfigOutput runConfig (const Config& c, int noChain, bool quiet)
{
    juce::ScopedNoDenormals noDenormals; // as processBlock does, for the engine-level cases too
    ConfigOutput out;
    const auto b = withHitVariation (withSwitch (c.bake, c.sw), c.hv);
    std::vector<Result> results;
    const auto t0 = std::chrono::steady_clock::now();
    results.push_back (engineA (b, c.sr, c.block));
    const auto bg = engineBG (b, c.sr, c.block);
    results.push_back (bg.first);
    results.push_back (bg.second);
    results.push_back (engineC (b, c.sr, c.block));
    const auto fade = engineFade (b, c.sr, c.block);
    results.push_back (fade.first);
    results.push_back (fade.second);
    results.push_back (engineStep (b, c.sr, c.block));
    const auto d = engineD (b, c.sr, c.block);
    results.push_back (d.result);
    results.push_back (d.criterion);
    // The dense roll, switched while strikes are merged.
    const auto dense = engineDenseBG (b, c.sr, c.block);
    results.push_back (dense.first);
    results.push_back (dense.second);
    const Playing rollAt0 = [] (const EnginePair& e) { return roll (e, 0.0); };
    results.push_back (fadeRinging (b, c.sr, c.block, rollAt0, 28, "Dense fade window"));
    results.push_back (stepCase (b, c.sr, c.block, rollAt0, kMergedS, "Dense step"));
    const auto dd = dCase (b, c.sr, c.block, [] (const EnginePair& e) {
        auto p = roll (e, 0.0);
        for (const double at : { 4.0, 8.0 })
            for (const auto& x : roll (e, at))
                p.push_back (x);
        return p;
    }, kMergedS, 12.0, "Dense D");
    results.push_back (dd.result);
    results.push_back (dd.criterion);
    const auto t1 = std::chrono::steady_clock::now();
    results.push_back (procA (c.preset, c.sr, c.block, c.hv, c.sw));
    results.push_back (procC (c.preset, c.sr, c.block, c.hv, c.sw));
    results.push_back (procE (c.preset, c.other, c.sr, c.block, c.hv, c.sw, "E1 (preset switch)"));
    const std::string e2 = std::string ("E2 (to ") + cymbalis::kPresets[(size_t) noChain].name + " and back)";
    results.push_back (procE (c.preset, noChain, c.sr, c.block, c.hv, c.sw, e2.c_str()));
    for (auto& f : procF (c.preset, c.sr, c.block, c.hv, c.sw))
        results.push_back (f);
    const auto t2 = std::chrono::steady_clock::now();
    out.engineS = std::chrono::duration<double> (t1 - t0).count();
    out.processorS = std::chrono::duration<double> (t2 - t1).count();
    char head[128];
    std::snprintf (head, sizeof (head), "| %s | %.1f kHz | %d | %s | %s | ", c.id, c.sr / 1000.0, c.block, c.hv ? "on" : "off", switchName (c.sw));
    for (const auto& r : results)
    {
        ++out.cases;
        out.failures += r.pass ? 0 : 1;
        if (! quiet || ! r.pass)
            out.rows.push_back (head + r.name + " | " + (r.pass ? "" : "FAILED: ") + r.text + " |");
    }
    out.dRes = d.worstResSig;
    out.dBand = d.bandControl;
    out.dRing = d.ringControl;
    out.dAged = d.agedControl;
    out.dLevel = d.levelControl;
    out.dControlled = d.controlled;
    out.denseRes = dd.worstResSig;
    out.denseBand = dd.bandControl;
    out.denseRing = dd.ringControl;
    out.denseAged = dd.agedControl;
    out.denseLevel = dd.levelControl;
    out.denseControlled = dd.controlled;
    out.dLine = std::string (c.id) + " " + std::to_string (int (c.sr)) + " Hz / " + std::to_string (c.block) + (c.hv ? ", HV on, " : ", HV off, ")
                + switchName (c.sw) + (c.sw == bakeSwitches ? " switches:" : ":");
    for (size_t w = 0; w < d.levels.size(); ++w)
    {
        const auto [t, db] = d.levels[w];
        if (std::fmod (t, 2.0) < 1e-9)
        {
            char buf[64];
            if (db < -998.0)
                std::snprintf (buf, sizeof (buf), " %.0fs none", t);
            else
                std::snprintf (buf, sizeof (buf), " %.0fs %.0f dB (%+.0f, %.0f)", t, db, std::max (d.excess[w], -99.0), std::max (d.residual[w], -199.0));
            out.dLine += buf;
        }
    }
    return out;
}
} // namespace

int main (int argc, char** argv)
{
    bool full = false, quiet = false, switches = false, allSwitches = false;
    std::vector<std::string> only;
    std::vector<double> onlyRates;
    std::vector<int> onlyBlocks;
    int threads = (int) std::max (1u, std::thread::hardware_concurrency());
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--full")
            full = switches = true;
        else if (a == "--switches")
            switches = true;
        else if (a == "--all-switches")
            switches = allSwitches = true;
        else if (a == "--quiet")
            quiet = true;
        else if (a == "--preset" && i + 1 < argc)
            only.push_back (argv[++i]);
        else if (a == "--rate" && i + 1 < argc)
            onlyRates.push_back (std::atof (argv[++i]));
        else if (a == "--block" && i + 1 < argc)
            onlyBlocks.push_back (std::atoi (argv[++i]));
        else if (a == "--threads" && i + 1 < argc)
            threads = std::max (1, std::atoi (argv[++i]));
        else
        {
            std::fprintf (stderr, "usage: cymbalis_chain_off [--full] [--switches | --all-switches] [--preset ID]... [--rate SR]... [--block N]... [--quiet] [--threads N]\n"
                                  "  --switches: also with ZERO START, MERGE FADE, SPACED STEREO and DOUBLETS 100 %% each on, at 48 kHz, 512-sample blocks,\n"
                                  "              HIT VARIATION on (--full does)\n"
                                  "  --all-switches: those at every configuration of the set\n"
                                  "  --preset: only these presets (of the six with a chain); --rate, --block: only these rates and block sizes\n");
            return 2;
        }
    }
    juce::ScopedJuceInitialiser_GUI gui;
    const auto started = std::chrono::steady_clock::now();

    std::vector<const char*> presets { "nova_ride", "stine_flat_ride", "hammered_thin_ride" };
    std::vector<double> rates { 48000.0 };
    std::vector<int> blocks { 512 };
    std::vector<bool> hvs { true };
    if (full)
    {
        presets = { "nova_ride", "stine_flat_ride", "hammered_thin_ride", "swish", "raven", "paperthin" };
        rates = { 44100.0, 48000.0, 96000.0 };
        blocks = { 64, 512 };
        hvs = { true, false };
    }
    if (! only.empty()) // these presets (of the six with a chain), at the set's rates, block sizes and HIT VARIATION
    {
        std::vector<const char*> kept;
        for (const char* id : { "nova_ride", "stine_flat_ride", "hammered_thin_ride", "swish", "raven", "paperthin" })
            if (std::find (only.begin(), only.end(), std::string (id)) != only.end())
                kept.push_back (id);
        presets = kept;
    }
    if (! onlyRates.empty())
        rates = onlyRates;
    if (! onlyBlocks.empty())
        blocks = onlyBlocks;
    CymbalisProcessor bakes; // the plugin's own compiled-in bakes
    const int noChain = presetIndex ("crash18"); // E2's preset without a chain
    int failures = 0, cases = 0, missing = 0; // missing: presets asked for whose bake has no chain block
    std::vector<Config> configs;
    for (const char* id : presets)
    {
        const int k = presetIndex (id);
        const auto bake = k >= 0 ? bakes.presetBake (k) : nullptr;
        if (bake == nullptr || ! bake->chain.present)
        {
            std::printf ("%s: NO BAKE WITH A CHAIN\n", id);
            ++missing;
            continue;
        }
        const int other = presetIndex (std::string (id) == "hammered_thin_ride" ? "stine_flat_ride" : "hammered_thin_ride");
        std::vector<int> sws { bakeSwitches };
        if (switches)
        {
            sws.push_back (zeroStartOn);
            sws.push_back (mergeFadeOn);
            sws.push_back (spacedOn);
            if (bake->doublets.present)
                sws.push_back (doublets100);
        }
        for (const int sw : sws)
            for (const double sr : rates)
                for (const int block : blocks)
                    for (const bool hv : hvs)
                        if (sw == bakeSwitches || allSwitches || (sr == 48000.0 && block == 512 && hv))
                            configs.push_back ({ id, k, other, bake, sr, block, hv, sw });
    }
    threads = std::max (1, std::min (threads, (int) configs.size()));
    std::printf ("The sizzle chain off: %s set (%zu presets, %zu rates, %zu block sizes, HIT VARIATION %s, %s: %zu configurations, %d at a "
                 "time); each case against the same playing with the chain never on.\n\n",
                 full ? "the full" : "the reduced", presets.size(), rates.size(), blocks.size(), full ? "on and off" : "on",
                 ! switches ? "the bake's switches"
                 : allSwitches ? "the bake's switches and each of ZERO START, MERGE FADE, SPACED STEREO and DOUBLETS 100 % (presets with doublets) on"
                               : "the bake's switches, and each of ZERO START, MERGE FADE, SPACED STEREO and DOUBLETS 100 % (presets with doublets) on at 48 kHz / 512, HIT VARIATION on",
                 configs.size(), threads);
    // The configurations on `threads` threads (each case has engines and processors of its own);
    // printed in order once all have run.
    std::vector<ConfigOutput> outputs (configs.size());
    std::atomic<size_t> next { 0 };
    std::vector<std::thread> pool;
    for (int t = 0; t < threads; ++t)
        pool.emplace_back ([&] {
            for (size_t i; (i = next.fetch_add (1)) < configs.size();)
            {
                outputs[i] = runConfig (configs[i], noChain, quiet);
                std::fprintf (stderr, "  %s %.0f Hz / %d, HIT VARIATION %s, %s: %d of %d passed (%.0f s engine, %.0f s processor)\n", configs[i].id,
                              configs[i].sr, configs[i].block, configs[i].hv ? "on" : "off", switchName (configs[i].sw),
                              outputs[i].cases - outputs[i].failures, outputs[i].cases, outputs[i].engineS, outputs[i].processorS);
            }
        });
    for (auto& t : pool)
        t.join();
    std::printf ("| Preset | Rate | Block | HIT VAR | Switches | Case | Result |\n|---|---|---|---|---|---|---|\n");
    double engineS = 0.0, processorS = 0.0;
    for (const auto& o : outputs)
    {
        for (const auto& r : o.rows)
            std::printf ("%s\n", r.c_str());
        cases += o.cases;
        failures += o.failures;
        engineS += o.engineS;
        processorS += o.processorS;
    }
    std::printf ("\nCase D: the difference (chain on for the first 4 s, then off) against the playing, per 0.5 s window, every 2 s "
                 "from the switch; in brackets, dB over the difference the strikes made while on make played by themselves, and the "
                 "residual (the difference less theirs, from the fade's end) re the playing:\n");
    for (const auto& o : outputs)
        std::printf ("- %s\n", o.dLine.c_str());
    // Case D and Dense D against the limit and, above it, the engine's own residual with no chain.
    std::printf ("\nCase D and Dense D: the worst residual from the fade's end re the playing (limit %.0f dB); above the limit, the "
                 "engine's own residual for the same playing with no chain, the strikes before the switch 3 dB quieter above 4 kHz, "
                 "ringing as the chain's divisor with the gate open makes them, and each quieter by what the chain's extra decay "
                 "takes by the switch (aged) (the check: the largest not exceeded by more than %.1f dB; run as far as needed, aged "
                 "first, then ring, then -3 dB above 4 kHz), and 1 dB quieter (reported, run only when none is met; —: not run):"
                 "\n\n| Preset | Rate | Block | HIT VAR | Switches | D | no chain, -3 dB above 4 kHz | no chain, ring | no chain, aged "
                 "| no chain, -1 dB | Dense D | no chain, -3 dB above 4 kHz | no chain, ring | no chain, aged | no chain, -1 dB |\n"
                 "|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|\n",
                 kResidualLimitDb, kControlToleranceDb);
    const auto ctl = [] (bool run, double v) {
        char b[32];
        if (run && v > kNotRun)
            std::snprintf (b, sizeof (b), "%.1f", v);
        else
            std::snprintf (b, sizeof (b), "—");
        return std::string (b);
    };
    for (size_t i = 0; i < configs.size(); ++i)
    {
        const auto& o = outputs[i];
        std::printf ("| %s | %.1f kHz | %d | %s | %s | %.1f | %s | %s | %s | %s | %.1f | %s | %s | %s | %s |\n", configs[i].id,
                     configs[i].sr / 1000.0, configs[i].block, configs[i].hv ? "on" : "off", switchName (configs[i].sw), o.dRes,
                     ctl (o.dControlled, o.dBand).c_str(), ctl (o.dControlled, o.dRing).c_str(), ctl (o.dControlled, o.dAged).c_str(),
                     ctl (o.dControlled, o.dLevel).c_str(), o.denseRes, ctl (o.denseControlled, o.denseBand).c_str(),
                     ctl (o.denseControlled, o.denseRing).c_str(), ctl (o.denseControlled, o.denseAged).c_str(),
                     ctl (o.denseControlled, o.denseLevel).c_str());
    }
    // Passed, by preset and by switch.
    std::map<std::string, std::array<int, 4>> byPreset; // configurations, cases, passed; [3] unused
    std::map<std::pair<std::string, int>, std::pair<int, int>> bySwitch; // cases, passed
    for (size_t i = 0; i < configs.size(); ++i)
    {
        auto& r = byPreset[configs[i].id];
        r[0] += 1;
        r[1] += outputs[i].cases;
        r[2] += outputs[i].cases - outputs[i].failures;
        auto& w = bySwitch[{ configs[i].id, configs[i].sw }];
        w.first += outputs[i].cases;
        w.second += outputs[i].cases - outputs[i].failures;
    }
    std::printf ("\nPassed, by preset:\n\n| Preset | Configurations | Cases | Passed | of them: bake's switches | ZERO START | MERGE FADE | SPACED STEREO | DOUBLETS 100 %% |\n"
                 "|---|---|---|---|---|---|---|---|---|\n");
    for (const char* id : presets)
    {
        const auto it = byPreset.find (id);
        if (it == byPreset.end())
            continue;
        std::printf ("| %s | %d | %d | %d |", id, it->second[0], it->second[1], it->second[2]);
        for (int sw = bakeSwitches; sw <= doublets100; ++sw)
        {
            const auto w = bySwitch.find ({ id, sw });
            if (w == bySwitch.end())
                std::printf (" — |");
            else
                std::printf (" %d of %d |", w->second.second, w->second.first);
        }
        std::printf ("\n");
    }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - started).count();
    std::printf ("\n%d of %d cases passed in %.0f s (on %d threads; %.0f s of engine cases and %.0f s of processor cases in all).\n", cases - failures,
                 cases, secs, threads, engineS, processorS);
    if (missing > 0)
        std::printf ("%d preset%s without a chain block: not checked, a failure.\n", missing, missing == 1 ? "" : "s");
    return failures == 0 && missing == 0 ? 0 : 1;
}
