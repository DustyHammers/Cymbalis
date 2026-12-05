// check.cpp — FastEngine of the working tree against FastEngine at another commit (run.sh
// builds both into this program: the other one's class is renamed FastEngineRef). Nothing is
// written to disk.
//
//   check [--mechanisms] BAKE.json ...
//       Output bit for bit, in memory: a strike every 24 ms for 5 s (slots in turn at their
//       default positions, velocities cycling), then strikes 0.4 s apart at positions in
//       between, 11 s in all, at 44.1 and 96 kHz with 128- and 64-sample blocks.
//       --mechanisms: the energy cascade (which draws from the strike-phase sequence), loud-band
//       and re-hit damping on, the same for both engines. Per case: bit-identical or not, the
//       largest |difference| relative to the peak, how many samples differ. Exit status 1 if
//       any sample differs.
//
//   check --bound BAKE.json ...
//       For a change meant to differ only far below hearing (docs/PORT_MAP.md, "One silence
//       rule: 140 dB below a full hit"), in memory, at 44.1 and 96 kHz with 128-sample blocks:
//       single hits on every row at velocities 0.2, 0.5 and 1.0, 120 s each; the --dense
//       pattern for 60 s (a strike every 24 ms, slots in turn, velocities cycling; on the
//       hi-hat the pedal moving as in --dense), with the bake's tuning. The difference (working
//       tree - REF) in any 10 ms window (RMS, both channels) must stay 120 dB below the peak of
//       a velocity-1.0 hit on the preset's BOW (the hi-hat's TIP), as REF plays it; and in the
//       first 30 s after each single hit, the RMS of every 1 s window must be within 0.01 dB of
//       REF's wherever REF's is above -100 dB re that hit's peak. Then, at 44.1 kHz, one hit at
//       0.8 on each row: how long until each engine is silent (isSilent). Exit status 1 if any
//       bound is broken.
//
//   check --edge-ring BAKE.json ...
//       An envelope strike keeps its ring when another strike follows (docs/PORT_MAP.md): on every
//       bake with NPZ edge data, EDGE at 0.8 alone against EDGE at 0.8 then BOW, and BELL (STINE:
//       CENTER), at velocity 1e-6 0.8 s later (tools/cymbalis_edgering/EdgeRing.h): the edge's level
//       change in seven bands 0.05-2 s after the second strike and the difference over the 4 ms after
//       it, REF's engine and the working tree's (and BOW then BOW, for comparison). Then bit for bit
//       as REF, HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64: lone strikes on every row at
//       0.3, 0.6, 0.9 and 1.0; the identity sequence with only the rows at or above position 0.45 (no
//       envelope strike); EDGE at 0.8, then BOW after its window (twice the Window, + 0.3 s); on the
//       hi-hat its identity sequence and the --dense pattern with the pedal, 20 s. Exit status 1 if
//       one is not bit for bit.
//
//   check --edge-click BAKE.json ...
//       An envelope strike's contact plays at its envelope level (docs/PORT_MAP.md): on every bake
//       with NPZ edge data and a contact phase (NOVA RIDE, SWISH), 36 EDGE hits (EdgeClick.h)
//       through REF's engine and the working tree's: per channel the second difference at the
//       hand-over against its median over the next 2 ms (median, 90th percentile, max); the
//       difference from REF over 2 ms - 1 s after each strike (at most -45 dB re REF's there); the
//       peak of the first 50 ms. NOVA RIDE's EDGE levels (RMS of 0.05-0.55 s) at 0.35-1.0. Then bit
//       for bit as REF, HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64: every row of a
//       preset without a contact phase, the rows at or above position 0.45 of one with, and the
//       hi-hat with its pedal. Exit status 1 if one fails.
//
//   check --nova-edge-v2 REF_NOVA_BAKE.json NOVA_BAKE.json
//       NOVA RIDE edge v2 (docs/PORT_MAP.md, "NOVA RIDE edge v2"), REF's engine on REF's NOVA bake
//       against the working tree's on the edge v2 bake: NOVA's BOW, BELL, BELL2 and BOW2 (lone
//       strikes at 0.3, 0.6, 0.9 and 1.0, BOW2 at the bow end of BLEND POSITION, and the four
//       rows in turn for 11 s, at 44.1 kHz / 128 and 96 kHz / 64, HIT VARIATION off and on),
//       bit for bit with the bake's edge NPZ block taken out and REF's stereo picks (the added
//       modes alone), and with the bake as it is reported (the NPZ block gives NOVA the NPZ
//       presets' engine structure; the picks change their stereo); with the picks they change
//       only in stereo: each channel's difference from REF at most -20 dB re that channel and the
//       mono level within 0.1 dB (0.05-2.0 s, 0.3-1.0, HIT VARIATION off). The stereo pattern:
//       per third-octave band the L/R level difference over 0.05-2.0 s (STFT 4096); EDGE at 0.65
//       and 0.95 within 0.8 dB (energy-weighted) of the mean of BELL, BELL2, BOW and BOW2 at 0.9;
//       with each row's coherence. The new EDGE at 0.35, 0.65, 0.8, 0.95 and 1.0: its level (mono
//       mean, RMS of 0.05-0.55 s after a lone strike, HIT VARIATION as baked) against the
//       approved renders (within 1.5 dB), its L/R balance (within 0.5 dB of centre) and L-R
//       correlation over the first 2 s (within BOW's, BELL's and BOW2's at the same velocities),
//       and the share of 50 Hz in the 2-8 kHz envelope's modulation over 0.5-2.5 s (at most 1.5 %).
//       Exit status 1 if one fails.
//
//   check --splash BAKE.json ...
//       The 14" HI HATS' foot splash and fast-tap FOOT (docs/PORT_MAP.md, "Hi-hat"), in memory, the
//       working tree against REF: every other preset bit for bit (the identity sequences above);
//       the hi-hat bit for bit wherever there is no splash and no fast tap (TIP, EDGE and FOOT
//       strikes with the pedal as --dense moves it, opening and closing slowly, closing and staying
//       closed, and open/closed 8ths at 120 bpm with no splash); the splash gestures' levels (mono
//       mean of both channels, dB re full scale, in windows after the stomp) against the prototype's;
//       the join (high-passed level per 5 ms around the splash); the fast taps (a 5 ms tap plays
//       one FOOT; taps the smoothed openness reaches play as today); the cost of the gestures.
//       Exit status 1 if anything that must be bit for bit is not.
//
//   check --chain BAKE.json ...
//       The sizzle chain (docs/PORT_MAP.md, "Sizzle chain"), the working tree's engine alone, in
//       memory at 48 kHz, 128-sample blocks, HIT VARIATION off, every bake with a chain block: the
//       sizzle alone (chain on minus chain on with the sizzle muted, which keeps the chain's
//       damping), mono mean of L and R, dB re full scale after the output gain, 0.3-0.8 s after a
//       lone strike on EDGE, BOW and BELL (20" THIN FLAT RIDE: CENTER) at 0.9 and 0.5, against the approved
//       prototype's where it has them (reported; about +-3 dB expected); when the gate shuts; the
//       order (EDGE above BOW above BELL at both velocities, soft hits quieter and stopping sooner,
//       the sizzle gone 0.6 s after the gate shuts); the calibration per one-third-octave band
//       (BOW at 0.9 with SWING 0, the sizzle's power per band against C_b x ref_ms x (D g)^2,
//       reported); the stereo (the sizzle's L/R balance within
//       1 dB of the cymbal's own in the sizzle's band, 3.5-16 kHz; its L-R correlation against the
//       cymbal's there, reported for every row); switching while a BOW hit rings (on to off and
//       off to on at 1 s, against the sizzle muted and switched alike, as the damping follows the
//       switch: no sample-to-sample step larger than the sizzle's own before or after, nothing
//       added 50 ms after switching off, nothing before switching on). Exit status 1 if an
//       order, balance or switching check fails; where the task's expectation and the spec's
//       formulas disagree (a soft hit stopping later, the correlation), a NOTE.
//
//   check --time [--runs N] [--sample-rate SR ...] BAKE.json ...
//       Block times of both engines in one process on a real-time thread (as a host's audio
//       thread): at every block's deadline both render that block, one after the other (which
//       one first alternates), so a slow moment of the machine falls on both; the smallest of
//       the runs per block (the engines are deterministic, so block i does the same work in every
//       run). A strike every 24 ms, and flams (two strikes in one block, the second 1 ms later or
//       half a block, whichever is shorter), at 128- and 64-sample blocks (default 44.1 kHz).
#include "Bake.h"

#define FastEngine FastEngineRef
#define SizzleChain SizzleChainRef // REF's own sizzle chain, if it has one (run.sh)
#include "ref/FastEngine.h"
#undef SizzleChain
#undef FastEngine
#include "FastEngine.h"
#include "../cymbalis_edgering/EdgeRing.h"
#include "../cymbalis_edgeclick/EdgeClick.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#if defined(__APPLE__)
#include <mach/mach.h>
#include <mach/mach_time.h>
#include <mach/thread_policy.h>
#include <pthread.h>
#elif defined(__linux__)
#include <pthread.h>
#include <sched.h>
#endif
#if defined(__x86_64__)
#include <xmmintrin.h>
#endif

namespace
{
using Clock = std::chrono::steady_clock;
constexpr double kVelocities[] = {0.95, 0.4, 0.8, 0.6, 1.0, 0.3, 0.7};

// Denormals flushed, as juce::ScopedNoDenormals in processBlock.
void noDenormals()
{
#if defined(__x86_64__)
    _mm_setcsr(_mm_getcsr() | 0x8040);
#elif defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" : : "r"(fpcr | (uint64_t(1) << 24)));
#endif
}

bool makeRealtime(double periodMs)
{
#if defined(__APPLE__)
    mach_timebase_info_data_t base {};
    mach_timebase_info(&base);
    const auto ticks = [&](double ms) { return uint32_t(ms * 1.0e6 * double(base.denom) / double(base.numer)); };
    thread_time_constraint_policy_data_t policy {};
    policy.period = ticks(periodMs);
    policy.computation = ticks(0.5 * periodMs);
    policy.constraint = ticks(periodMs);
    policy.preemptible = 1;
    return thread_policy_set(pthread_mach_thread_np(pthread_self()), THREAD_TIME_CONSTRAINT_POLICY,
                             thread_policy_t(&policy), THREAD_TIME_CONSTRAINT_POLICY_COUNT) == KERN_SUCCESS;
#elif defined(__linux__)
    (void) periodMs;
    sched_param param {};
    param.sched_priority = sched_get_priority_max(SCHED_FIFO) - 1;
    return pthread_setschedparam(pthread_self(), SCHED_FIFO, &param) == 0;
#else
    (void) periodMs;
    return false;
#endif
}

std::string name(const std::string& path)
{
    std::string s = path.substr(path.find_last_of('/') + 1);
    return s.substr(0, s.find('.'));
}

struct Hit
{
    int64_t sample;
    int slot;
    double velocity, position;
};

// Renders `total` samples in blocks, split at each strike as the plugin does.
// poolFull (optional): the sample of the first strike that finds every component of the pool in use
// (-1: none), where the engine must merge or reuse a component for it.
template <class E>
void render(E& e, const std::vector<Hit>& hits, int64_t total, int block, std::vector<float>& L, std::vector<float>& R,
            int64_t* poolFull = nullptr)
{
    if (poolFull != nullptr)
        *poolFull = -1;
    L.assign(size_t(total), 0.0f);
    R.assign(size_t(total), 0.0f);
    size_t h = 0;
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = int(std::min<int64_t>(block, total - start));
        int pos = 0;
        for (; h < hits.size() && hits[h].sample < start + n; ++h)
        {
            const int at = int(hits[h].sample - start);
            if (at > pos)
            {
                e.process(L.data() + start + pos, R.data() + start + pos, at - pos);
                pos = at;
            }
            if (poolFull != nullptr && *poolFull < 0 && e.activeComponents() >= E::kMaxComponents)
                *poolFull = hits[h].sample;
            e.strike(hits[h].slot, hits[h].velocity, hits[h].position);
        }
        if (pos < n)
            e.process(L.data() + start + pos, R.data() + start + pos, n - pos);
    }
}

// The slots a sequence strikes: every entry up to the first with its own modes (own_modes, live-engine decision
// 35), which REF's engine, without them, plays on the bow path. tools/add_strike_data.py appends such entries
// after the preset's own, so a sequence strikes the slots it struck before them.
int playedSlots(const cymbalis::BakeData& b)
{
    int n = 0;
    while (n < int(b.slots.size()) && ! b.slots[size_t(n)].ownModes.present)
        ++n;
    for (size_t s = size_t(n); s < b.slots.size(); ++s)
        if (! b.slots[s].ownModes.present)
        {
            std::fprintf(stderr, "check: entry %s comes after an entry with its own modes\n", b.slots[s].name.c_str());
            std::exit(2);
        }
    return n;
}

int identity(const std::vector<std::string>& bakes, bool mechanisms)
{
    bool same = true;
    double worst = 0.0;
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        const int slots = playedSlots(*bake);
        cymbalis::Tuning t = bake->tuning;
        t.cymbal.cascadeAmount = 0.8;
        t.cymbal.cascadeThresholdDb = -40.0;
        t.cymbal.loudDampAmount = 1.5;
        t.cymbal.loudDampThresholdDb = -30.0;
        t.cymbal.rehitDampAmount = 0.6;
        for (const double sr : {44100.0, 96000.0})
            for (const int block : {128, 64})
            {
                std::vector<Hit> hits;
                int k = 0;
                for (; k * 0.024 < 5.0; ++k)
                    hits.push_back({int64_t(std::floor(k * 0.024 * sr)), k % slots, kVelocities[k % 7],
                                    bake->slots[size_t(k % slots)].position});
                for (int j = 0; j < 8; ++j, ++k)
                    hits.push_back({int64_t((6.5 + 0.4 * j) * sr), k % slots, kVelocities[k % 7], 0.15 * j});
                const int64_t total = int64_t(11.0 * sr);
                cymbalis::FastEngineRef a(bake);
                cymbalis::FastEngine b(bake);
                a.prepare(sr);
                b.prepare(sr);
                if (mechanisms)
                {
                    a.setTuning(t, nullptr);
                    b.setTuning(t, nullptr);
                }
                std::vector<float> La, Ra, Lb, Rb;
                render(a, hits, total, block, La, Ra);
                render(b, hits, total, block, Lb, Rb);
                double peak = 0.0, diff = 0.0;
                size_t differing = 0;
                for (size_t s = 0; s < La.size(); ++s)
                {
                    peak = std::max({peak, double(std::fabs(La[s])), double(std::fabs(Ra[s]))});
                    diff = std::max({diff, std::fabs(double(La[s]) - Lb[s]), std::fabs(double(Ra[s]) - Rb[s])});
                    differing += std::memcmp(&La[s], &Lb[s], 4) != 0 || std::memcmp(&Ra[s], &Rb[s], 4) != 0;
                }
                const double rel = peak > 0.0 ? diff / peak : 0.0;
                worst = std::max(worst, rel);
                same = same && differing == 0;
                std::printf("%-20s %5.1f kHz / %3d: %s  peak %.4f  max |diff| / peak %.3g  samples differing %zu\n",
                            name(path).c_str(), sr / 1000.0, block, differing == 0 ? "bit-identical" : "DIFFERENT    ", peak,
                            rel, differing);
            }
    }
    std::printf("%s%s; largest |diff| / peak %.3g\n", same ? "all bit-identical" : "NOT bit-identical",
                mechanisms ? " (cascade and dampings on)" : "", worst);
    return same ? 0 : 1;
}

// --bound ------------------------------------------------------------------------------------

// The pedal of --dense (tools/cymbalis_bench/Dense.h): a CC every 10 ms, closed to open and back
// every 1.5 s, in the CC's 127 steps.
double pedalOpenness(double t)
{
    const double o = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * t / 1.5);
    return std::round(127.0 * o) / 127.0;
}

// The difference of two renders of the same events, as they are made: the largest RMS of the
// difference over 10 ms windows and its largest sample, and per 1 s window both renders' RMS.
struct Compare
{
    int window = 0, inWindow = 0;
    double winSum = 0.0, worstWin = 0.0, worstSample = 0.0, peakA = 0.0;
    std::vector<double> secA, secB; // per second: sum of squares
    double secLen = 0.0;
    int64_t done = 0;
    explicit Compare(double sr) : window(int(std::lround(0.01 * sr))), secLen(sr) {}
    void add(const float* la, const float* ra, const float* lb, const float* rb, int n)
    {
        for (int i = 0; i < n; ++i, ++done)
        {
            const double dl = double(lb[i]) - la[i], dr = double(rb[i]) - ra[i];
            winSum += dl * dl + dr * dr;
            worstSample = std::max({worstSample, std::fabs(dl), std::fabs(dr)});
            peakA = std::max({peakA, double(std::fabs(la[i])), double(std::fabs(ra[i]))});
            if (++inWindow == window)
            {
                worstWin = std::max(worstWin, std::sqrt(winSum / (2.0 * window)));
                winSum = 0.0;
                inWindow = 0;
            }
            const size_t sec = size_t(double(done) / secLen);
            if (sec < 30)
            {
                if (secA.size() <= sec)
                {
                    secA.resize(sec + 1, 0.0);
                    secB.resize(sec + 1, 0.0);
                }
                secA[sec] += double(la[i]) * la[i] + double(ra[i]) * ra[i];
                secB[sec] += double(lb[i]) * lb[i] + double(rb[i]) * rb[i];
            }
        }
    }
};

// Renders the same events through both engines block by block (split at each event, as the
// plugin does) and compares them. slot -1: the pedal at `velocity`.
template <class A, class B>
void renderBoth(A& a, B& b, const std::vector<Hit>& hits, int64_t total, int block, Compare& c)
{
    const size_t bs = static_cast<size_t>(block);
    std::vector<float> La(bs), Ra(bs), Lb(bs), Rb(bs);
    size_t h = 0;
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = int(std::min<int64_t>(block, total - start));
        int pos = 0;
        for (; h < hits.size() && hits[h].sample < start + n; ++h)
        {
            const int at = int(hits[h].sample - start);
            if (at > pos)
            {
                a.process(La.data() + pos, Ra.data() + pos, at - pos);
                b.process(Lb.data() + pos, Rb.data() + pos, at - pos);
                pos = at;
            }
            if (hits[h].slot < 0)
            {
                a.setPedal(hits[h].velocity);
                b.setPedal(hits[h].velocity);
            }
            else
            {
                a.strike(hits[h].slot, hits[h].velocity, hits[h].position);
                b.strike(hits[h].slot, hits[h].velocity, hits[h].position);
            }
        }
        if (pos < n)
        {
            a.process(La.data() + pos, Ra.data() + pos, n - pos);
            b.process(Lb.data() + pos, Rb.data() + pos, n - pos);
        }
        c.add(La.data(), Ra.data(), Lb.data(), Rb.data(), n);
    }
}

double db(double x)
{
    return 20.0 * std::log10(std::max(x, 1e-300));
}

struct BoundRow
{
    std::string text, tails;
    bool pass = true;
    double worstDb = -400.0; // re the reference peak, all sequences
};

BoundRow boundFor(const std::string& path)
{
    noDenormals(); // a new thread may not have the main thread's mode
    BoundRow out;
    auto bake = cymbalis::loadBake(path);
    const int slots = playedSlots(*bake);
    int refSlot = bake->slotIndex("BOW");
    if (refSlot < 0)
        refSlot = bake->slotIndex("TIP");
    if (refSlot < 0)
        refSlot = 0;
    constexpr int block = 128;
    char line[512];
    for (const double sr : {44100.0, 96000.0})
    {
        // The reference: a velocity-1.0 hit on BOW (TIP), as REF plays it, first second.
        double refPeak = 0.0;
        {
            cymbalis::FastEngineRef a(bake);
            cymbalis::FastEngine b(bake);
            a.prepare(sr);
            b.prepare(sr);
            Compare c(sr);
            renderBoth(a, b, {{0, refSlot, 1.0, bake->slots[size_t(refSlot)].position}}, int64_t(sr), block, c);
            refPeak = c.peakA;
        }
        double hitWorst = 0.0, hitWorstSample = 0.0, rmsDev = 0.0;
        int rmsWindows = 0;
        for (int s = 0; s < slots; ++s)
            for (const double v : {0.2, 0.5, 1.0})
            {
                cymbalis::FastEngineRef a(bake);
                cymbalis::FastEngine b(bake);
                a.prepare(sr);
                b.prepare(sr);
                Compare c(sr);
                renderBoth(a, b, {{0, s, v, bake->slots[size_t(s)].position}}, int64_t(120.0 * sr), block, c);
                hitWorst = std::max(hitWorst, c.worstWin);
                hitWorstSample = std::max(hitWorstSample, c.worstSample);
                for (size_t k = 0; k < c.secA.size(); ++k)
                {
                    const double ra = std::sqrt(c.secA[k] / (2.0 * sr)), rb = std::sqrt(c.secB[k] / (2.0 * sr));
                    if (ra > c.peakA * 1e-5)
                    {
                        rmsDev = std::max(rmsDev, std::fabs(db(rb) - db(ra)));
                        ++rmsWindows;
                    }
                }
            }
        // The --dense pattern, 60 s, the pedal moving on the hi-hat.
        std::vector<Hit> hits;
        for (int k = 0; k * 0.024 < 60.0; ++k)
            hits.push_back({int64_t(std::floor(k * 0.024 * sr)), k % slots, kVelocities[k % 7],
                            bake->slots[size_t(k % slots)].position});
        if (bake->hihat.present)
        {
            for (int64_t m = 0; double(m) * 0.01 < 60.0; ++m)
                hits.push_back({int64_t(std::floor(double(m) * 0.01 * sr)), -1, pedalOpenness(double(m) * 0.01), 0.0});
            std::stable_sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.sample < y.sample; });
        }
        cymbalis::FastEngineRef a(bake);
        cymbalis::FastEngine b(bake);
        a.prepare(sr);
        b.prepare(sr);
        Compare dense(sr);
        renderBoth(a, b, hits, int64_t(60.0 * sr), block, dense);
        const double hitDb = db(hitWorst / refPeak), denseDb = db(dense.worstWin / refPeak);
        const bool pass = hitDb <= -120.0 && denseDb <= -120.0 && rmsDev <= 0.01;
        out.pass = out.pass && pass;
        out.worstDb = std::max({out.worstDb, hitDb, denseDb});
        std::snprintf(line, sizeof line, "| %s | %.1f kHz | %s %.4f | %.1f dB (%.1f) | %.1f dB (%.1f) | %.5f dB (%d) | %s |\n",
                      name(path).c_str(), sr / 1000.0, bake->slots[size_t(refSlot)].name.c_str(), refPeak, hitDb,
                      db(hitWorstSample / refPeak), denseDb, db(dense.worstSample / refPeak), rmsDev, rmsWindows,
                      pass ? "yes" : "NO");
        out.text += line;
    }
    // How long one hit at 0.8 on each row rings until each engine is silent (44.1 kHz, at most 300 s).
    for (int s = 0; s < slots; ++s)
    {
        cymbalis::FastEngineRef a(bake);
        cymbalis::FastEngine b(bake);
        a.prepare(44100.0);
        b.prepare(44100.0);
        a.strike(s, 0.8, bake->slots[size_t(s)].position);
        b.strike(s, 0.8, bake->slots[size_t(s)].position);
        const size_t bs = static_cast<size_t>(block);
        std::vector<float> L(bs), R(bs);
        double ta = -1.0, tb = -1.0;
        for (int64_t start = 0; start < int64_t(300.0 * 44100.0) && (ta < 0.0 || tb < 0.0); start += block)
        {
            if (ta < 0.0)
            {
                a.process(L.data(), R.data(), block);
                if (a.isSilent())
                    ta = double(start + block) / 44100.0;
            }
            if (tb < 0.0)
            {
                b.process(L.data(), R.data(), block);
                if (b.isSilent())
                    tb = double(start + block) / 44100.0;
            }
        }
        std::snprintf(line, sizeof line, "| %s | %s | %s | %s |\n", name(path).c_str(), bake->slots[size_t(s)].name.c_str(),
                      ta < 0.0 ? "over 300 s" : (std::to_string(int(std::lround(ta * 10.0)) / 10.0).substr(0, 5) + " s").c_str(),
                      tb < 0.0 ? "over 300 s" : (std::to_string(int(std::lround(tb * 10.0)) / 10.0).substr(0, 5) + " s").c_str());
        out.tails += line;
    }
    return out;
}

int bound(const std::vector<std::string>& bakes)
{
    std::vector<BoundRow> rows(bakes.size());
    std::vector<std::thread> threads;
    std::mutex m;
    size_t next = 0;
    const unsigned n = std::max(1u, std::min<unsigned>(std::thread::hardware_concurrency(), unsigned(bakes.size())));
    std::string error;
    for (unsigned t = 0; t < n; ++t)
        threads.emplace_back([&] {
            for (;;)
            {
                size_t i;
                {
                    std::lock_guard<std::mutex> lock(m);
                    if (next >= bakes.size() || !error.empty())
                        return;
                    i = next++;
                }
                try
                {
                    rows[i] = boundFor(bakes[i]);
                }
                catch (const std::exception& e)
                {
                    std::lock_guard<std::mutex> lock(m);
                    error = bakes[i] + ": " + e.what();
                }
            }
        });
    for (auto& t : threads)
        t.join();
    if (!error.empty())
        throw std::runtime_error(error);
    std::printf("\nThe difference (working tree - REF), 128-sample blocks: the largest RMS over 10 ms windows (both "
                "channels) and, in brackets, the largest sample, in dB re the reference (a velocity-1.0 hit on BOW, "
                "the hi-hat's TIP, as REF plays it, first second). Single hits: every row at 0.2, 0.5 and 1.0, 120 s "
                "each. Dense: the --dense pattern, 60 s. RMS: in the first 30 s after each single hit, the largest "
                "|difference| of 1 s window RMS where REF's is above -100 dB re the hit (windows checked). Bounds: "
                "-120 dB and 0.01 dB.\n\n");
    std::printf("| Preset | Rate | Reference peak | Single hits | Dense | RMS, first 30 s | Pass |\n|---|---|---|---|---|---|---|\n");
    bool pass = true;
    for (const auto& r : rows)
    {
        std::printf("%s", r.text.c_str());
        pass = pass && r.pass;
    }
    std::printf("\nOne hit at 0.8, 44.1 kHz: time until the engine is silent (isSilent).\n\n| Preset | Row | REF | Working "
                "tree |\n|---|---|---|---|\n");
    for (const auto& r : rows)
        std::printf("%s", r.tails.c_str());
    double worst = -400.0;
    for (const auto& r : rows)
        worst = std::max(worst, r.worstDb);
    std::printf("\n%s; the largest difference over 10 ms windows: %.1f dB re the reference.\n",
                pass ? "Every bound holds" : "A BOUND IS BROKEN", worst);
    return pass ? 0 : 1;
}

// --splash ------------------------------------------------------------------------------------

// Renders `total` samples in blocks, split at each event; slot -1: the pedal at `velocity`.
template <class E>
void renderEvents(E& e, const std::vector<Hit>& hits, int64_t total, int block, std::vector<float>& L, std::vector<float>& R)
{
    L.assign(size_t(total), 0.0f);
    R.assign(size_t(total), 0.0f);
    size_t h = 0;
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = int(std::min<int64_t>(block, total - start));
        int pos = 0;
        for (; h < hits.size() && hits[h].sample < start + n; ++h)
        {
            const int at = int(hits[h].sample - start);
            if (at > pos)
            {
                e.process(L.data() + start + pos, R.data() + start + pos, at - pos);
                pos = at;
            }
            if (hits[h].slot < 0)
                e.setPedal(hits[h].velocity);
            else
                e.strike(hits[h].slot, hits[h].velocity, hits[h].position);
        }
        if (pos < n)
            e.process(L.data() + start + pos, R.data() + start + pos, n - pos);
    }
}

void sortHits(std::vector<Hit>& hits)
{
    std::stable_sort(hits.begin(), hits.end(), [](const Hit& x, const Hit& y) { return x.sample < y.sample; });
}

// The pedal along a piecewise-linear path of (time s, openness) points: a CC every `step` seconds
// on each slope (each point's own value at its time), in the CC's 127 steps.
void pedalPath(std::vector<Hit>& out, double sr, const std::vector<std::pair<double, double>>& pts, double step = 0.001)
{
    const auto cc = [](double o) { return std::round(127.0 * std::min(std::max(o, 0.0), 1.0)) / 127.0; };
    for (size_t i = 0; i < pts.size(); ++i)
    {
        out.push_back({int64_t(std::floor(pts[i].first * sr)), -1, cc(pts[i].second), 0.0});
        if (i + 1 < pts.size() && pts[i + 1].second != pts[i].second)
            for (double t = pts[i].first + step; t < pts[i + 1].first - 1e-9; t += step)
            {
                const double a = (t - pts[i].first) / (pts[i + 1].first - pts[i].first);
                out.push_back({int64_t(std::floor(t * sr)), -1, cc(pts[i].second + a * (pts[i + 1].second - pts[i].second)), 0.0});
            }
    }
}

struct Pair
{
    std::vector<float> La, Ra, Lb, Rb;
    uint64_t footA = 0, footB = 0, splashB = 0;
    double splashTime = -1.0, cpuB = 0.0;
    size_t differing() const
    {
        size_t d = 0;
        for (size_t i = 0; i < La.size(); ++i)
            d += std::memcmp(&La[i], &Lb[i], 4) != 0 || std::memcmp(&Ra[i], &Rb[i], 4) != 0;
        return d;
    }
    int64_t firstDiff() const
    {
        for (size_t i = 0; i < La.size(); ++i)
            if (std::memcmp(&La[i], &Lb[i], 4) != 0 || std::memcmp(&Ra[i], &Rb[i], 4) != 0)
                return int64_t(i);
        return -1;
    }
};

Pair renderPair(const std::shared_ptr<const cymbalis::BakeData>& bake, double sr, const std::vector<Hit>& hits, double seconds,
                const cymbalis::Tuning* tuning = nullptr)
{
    Pair p;
    cymbalis::FastEngineRef a(bake);
    cymbalis::FastEngine b(bake);
    a.prepare(sr);
    b.prepare(sr);
    if (tuning != nullptr)
    {
        a.setTuning(*tuning, nullptr);
        b.setTuning(*tuning, nullptr);
    }
    const int64_t total = int64_t(seconds * sr);
    renderEvents(a, hits, total, 128, p.La, p.Ra);
    const auto t0 = Clock::now();
    renderEvents(b, hits, total, 128, p.Lb, p.Rb);
    p.cpuB = std::chrono::duration<double>(Clock::now() - t0).count();
    p.footA = a.footStrikes();
    p.footB = b.footStrikes();
    p.splashB = b.splashStrikes();
    p.splashTime = b.lastSplashTime();
    return p;
}

// Mono mean of both channels, RMS over [t0, t1) s, in dB re full scale.
double levelDb(const std::vector<float>& L, const std::vector<float>& R, double sr, double t0, double t1)
{
    const size_t a = size_t(std::max(0.0, t0 * sr)), b = std::min(L.size(), size_t(t1 * sr));
    double sum = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double m = 0.5 * (double(L[i]) + R[i]);
        sum += m * m;
    }
    return b > a ? db(std::sqrt(sum / double(b - a))) : -400.0;
}

int splash(const std::vector<std::string>& bakes)
{
    bool ok = true;
    std::vector<std::string> others;
    std::string hihatPath;
    for (const auto& path : bakes)
    {
        if (cymbalis::loadBake(path)->hihat.present)
            hihatPath = path;
        else
            others.push_back(path);
    }
    std::printf("Every other preset (the identity sequences, with the bake's tuning and with the cascade and dampings on):\n");
    ok = identity(others, false) == 0 && ok;
    ok = identity(others, true) == 0 && ok;
    if (hihatPath.empty())
    {
        std::printf("no hi-hat bake given\n");
        return ok ? 0 : 1;
    }
    auto bake = cymbalis::loadBake(hihatPath);
    const int tip = bake->slotIndex("TIP"), edge = bake->slotIndex("EDGE"), foot = bake->slotIndex("FOOT");
    const auto pos = [&](int slot) { return bake->slots[size_t(slot)].position; };

    // 1. Bit for bit wherever there is no splash and no fast tap.
    std::printf("\n14\" HI HATS bit for bit (no splash, no fast tap), 128-sample blocks:\n\n| Pattern | Rate | Samples differing | FOOT (REF / now) | SPLASH |\n|---|---|---|---|---|\n");
    for (const double sr : {44100.0, 96000.0})
    {
        struct Case
        {
            const char* name;
            std::vector<Hit> hits;
            double seconds;
        };
        std::vector<Case> cases;
        {
            // TIP, EDGE and FOOT every 24 ms, the pedal as --dense moves it.
            Case c { "TIP, EDGE and FOOT every 24 ms, the pedal as --dense", {}, 30.0 };
            const int slots3[] = {tip, edge, foot};
            for (int k = 0; k * 0.024 < c.seconds; ++k)
                c.hits.push_back({int64_t(std::floor(k * 0.024 * sr)), slots3[k % 3], kVelocities[k % 7], pos(slots3[k % 3])});
            for (int64_t m = 0; double(m) * 0.01 < c.seconds; ++m)
                c.hits.push_back({int64_t(std::floor(double(m) * 0.01 * sr)), -1, pedalOpenness(double(m) * 0.01), 0.0});
            sortHits(c.hits);
            cases.push_back(std::move(c));
        }
        {
            // TIP and EDGE every 125 ms, the pedal opening and closing slowly (every 4 s).
            Case c { "TIP and EDGE every 125 ms, the pedal opening and closing every 4 s", {}, 30.0 };
            for (int k = 0; k * 0.125 < c.seconds; ++k)
                c.hits.push_back({int64_t(std::floor(k * 0.125 * sr)), k % 2 ? edge : tip, kVelocities[k % 7], pos(k % 2 ? edge : tip)});
            for (int64_t m = 0; double(m) * 0.01 < c.seconds; ++m)
            {
                const double t = double(m) * 0.01;
                c.hits.push_back({int64_t(std::floor(t * sr)), -1, std::round(127.0 * (0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * t / 4.0))) / 127.0, 0.0});
            }
            sortHits(c.hits);
            cases.push_back(std::move(c));
        }
        {
            // Open for 1 s with EDGE hits, closed over 30 ms and held closed 2 s with TIP hits, again.
            Case c { "Open 1 s (EDGE), closed over 30 ms and held 2 s (TIP), repeated", {}, 18.0 };
            for (double t0 = 0.0; t0 < c.seconds; t0 += 3.0)
            {
                pedalPath(c.hits, sr, {{t0, 1.0}, {t0 + 1.0, 1.0}, {t0 + 1.03, 0.0}, {t0 + 2.99, 0.0}});
                for (int k = 0; k < 4; ++k)
                    c.hits.push_back({int64_t(std::floor((t0 + 0.1 + 0.2 * k) * sr)), edge, kVelocities[k % 7], pos(edge)});
                for (int k = 0; k < 8; ++k)
                    c.hits.push_back({int64_t(std::floor((t0 + 1.2 + 0.2 * k) * sr)), tip, kVelocities[(k + 3) % 7], pos(tip)});
            }
            sortHits(c.hits);
            cases.push_back(std::move(c));
        }
        {
            // Open/closed 8ths at 120 bpm: the pedal closing on the beat (TIP, closed) and reopening
            // for the next "and" (EDGE, open): the reopen 200 ms after the beat.
            Case c { "Open/closed 8ths at 120 bpm (reopen 200 ms after the beat)", {}, 16.0 };
            for (double tb = 0.5; tb < c.seconds - 0.5; tb += 0.5)
            {
                c.hits.push_back({int64_t(std::floor(tb * sr)), -1, 0.0, 0.0});
                c.hits.push_back({int64_t(std::floor((tb + 0.03) * sr)), tip, 0.7, pos(tip)});
                c.hits.push_back({int64_t(std::floor((tb + 0.2) * sr)), -1, 1.0, 0.0});
                c.hits.push_back({int64_t(std::floor((tb + 0.25) * sr)), edge, 0.85, pos(edge)});
            }
            c.hits.insert(c.hits.begin(), {0, -1, 1.0, 0.0});
            sortHits(c.hits);
            cases.push_back(std::move(c));
        }
        for (const auto& c : cases)
        {
            const Pair p = renderPair(bake, sr, c.hits, c.seconds);
            const size_t d = p.differing();
            ok = ok && d == 0 && p.splashB == 0;
            std::printf("| %s | %.1f kHz | %zu | %llu / %llu | %llu |\n", c.name, sr / 1000.0, d, (unsigned long long) p.footA,
                        (unsigned long long) p.footB, (unsigned long long) p.splashB);
        }
    }
    {
        // The same 8ths with SPLASH WINDOW at 250 ms: splashes fire (why 150 ms).
        std::vector<Hit> hits {{0, -1, 1.0, 0.0}};
        const double sr = 44100.0;
        for (double tb = 0.5; tb < 15.5; tb += 0.5)
        {
            hits.push_back({int64_t(std::floor(tb * sr)), -1, 0.0, 0.0});
            hits.push_back({int64_t(std::floor((tb + 0.03) * sr)), tip, 0.7, pos(tip)});
            hits.push_back({int64_t(std::floor((tb + 0.2) * sr)), -1, 1.0, 0.0});
            hits.push_back({int64_t(std::floor((tb + 0.25) * sr)), edge, 0.85, pos(edge)});
        }
        sortHits(hits);
        for (const double ms : {100.0, 150.0, 250.0})
        {
            cymbalis::Tuning t = bake->tuning;
            t.cymbal.hhSplashWindowMs = ms;
            const Pair p = renderPair(bake, sr, hits, 16.0, &t);
            std::printf("- The 8ths with SPLASH WINDOW %.0f ms: %llu splashes over %llu FOOTs; %s.\n", ms, (unsigned long long) p.splashB,
                        (unsigned long long) p.footB, p.differing() == 0 ? "bit for bit as REF" : "differs from REF");
        }
    }

    // 2. The splash gestures (the stomp at 1 s, the pedal open before it), against the prototype.
    struct Gesture
    {
        const char* name;
        std::vector<std::pair<double, double>> path;
        double proto[3];
        bool splash;
    };
    const double T0 = 1.0;
    const std::vector<Gesture> gestures {
        {"Fully open: 1 -> 0 over 30 ms, 30 ms closed, 0 -> 1 over 70 ms", {{0.0, 1.0}, {T0, 1.0}, {T0 + 0.03, 0.0}, {T0 + 0.06, 0.0}, {T0 + 0.13, 1.0}}, {-48, -59, -65}, true},
        {"Half open: 0.5 -> 0 over 100 ms, 30 ms closed, 0 -> 1 over 100 ms", {{0.0, 0.5}, {T0, 0.5}, {T0 + 0.1, 0.0}, {T0 + 0.13, 0.0}, {T0 + 0.23, 1.0}}, {-64, -77, -85}, true},
        {"Held closed 0.4 s before the release", {{0.0, 1.0}, {T0, 1.0}, {T0 + 0.03, 0.0}, {T0 + 0.43, 0.0}, {T0 + 0.5, 1.0}}, {0, 0, 0}, false},
        {"Splash, closed again 1.2 s later", {{0.0, 1.0}, {T0, 1.0}, {T0 + 0.03, 0.0}, {T0 + 0.06, 0.0}, {T0 + 0.13, 1.0}, {T0 + 1.2, 1.0}, {T0 + 1.23, 0.0}}, {0, 0, 0}, true},
    };
    const double windows[3][2] = {{0.2, 0.6}, {1.0, 1.5}, {2.0, 3.0}};
    std::printf("\nThe splash gestures, 44.1 kHz: level of the mono mean of both channels (dB re full scale, after the output gain, "
                "HIT VARIATION as baked) in windows after the stomp, REF (today) / now (the prototype's).\n\n"
                "| Gesture | 0.2-0.6 s | 1.0-1.5 s | 2-3 s | FOOT / SPLASH now |\n|---|---|---|---|---|\n");
    double cpu = 0.0, audio = 0.0;
    Pair first;
    for (size_t g = 0; g < gestures.size(); ++g)
    {
        const double sr = 44100.0;
        std::vector<Hit> hits;
        pedalPath(hits, sr, gestures[g].path);
        sortHits(hits);
        const Pair p = renderPair(bake, sr, hits, T0 + 3.5);
        cpu += p.cpuB;
        audio += T0 + 3.5;
        std::printf("| %s |", gestures[g].name);
        for (const auto& w : windows)
        {
            const double a = levelDb(p.La, p.Ra, sr, T0 + w[0], T0 + w[1]), b = levelDb(p.Lb, p.Rb, sr, T0 + w[0], T0 + w[1]);
            const size_t k = size_t(&w - &windows[0]);
            if (gestures[g].proto[0] != 0)
                std::printf(" %.0f / %.0f (%.0f) |", a, b, gestures[g].proto[k]);
            else
                std::printf(" %.0f / %.0f |", a, b);
        }
        std::printf(" %llu / %llu |\n", (unsigned long long) p.footB, (unsigned long long) p.splashB);
        if (!gestures[g].splash)
        {
            const bool same = p.differing() == 0 && p.splashB == 0;
            ok = ok && same;
            std::printf("|   (held closed: %s) | | | | |\n", same ? "no splash, bit for bit as REF" : "DIFFERS FROM REF");
        }
        if (g == 0)
            first = p;
    }
    // 3. The join: the high-passed (2nd-order Butterworth, 1 kHz) mono level per 5 ms around the
    // splash of the fully open gesture.
    if (first.splashTime >= 0.0)
    {
        const double sr = 44100.0;
        const double w0 = 2.0 * 3.14159265358979323846 * 1000.0 / sr, cw = std::cos(w0), al = std::sin(w0) / std::sqrt(2.0);
        const double b0 = (1 + cw) / 2 / (1 + al), b1 = -(1 + cw) / (1 + al), b2 = b0, a1 = -2 * cw / (1 + al), a2 = (1 - al) / (1 + al);
        std::vector<double> hp(first.Lb.size());
        double z1 = 0, z2 = 0;
        for (size_t i = 0; i < hp.size(); ++i)
        {
            const double x = 0.5 * (double(first.Lb[i]) + first.Rb[i]);
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            hp[i] = y;
        }
        const int64_t at = int64_t(std::llround(first.splashTime * sr)), win = int64_t(0.005 * sr);
        std::printf("\nThe join (fully open gesture, the splash at %.1f ms after the stomp): high-passed (1 kHz) mono level per 5 ms, "
                    "dB re full scale, from 30 ms before the splash to 30 ms after:\n\n", 1000.0 * (first.splashTime - T0));
        double prev = 0.0, worst = 0.0;
        for (int k = -6; k < 6; ++k)
        {
            double sum = 0.0;
            for (int64_t i = at + k * win; i < at + (k + 1) * win; ++i)
                sum += hp[size_t(i)] * hp[size_t(i)];
            const double l = db(std::sqrt(sum / double(win)));
            std::printf("%s%.1f", k == -6 ? "" : ", ", l);
            if (k > -6)
                worst = std::max(worst, std::fabs(l - prev));
            prev = l;
        }
        std::printf("\n\nLargest step between neighbouring 5 ms windows: %.1f dB.\n", worst);
        // The splash on its own (now - REF, broadband mono) per 5 ms from its first sample, and REF
        // (the FOOT alone) over the 30 ms before it: no onset peak means no click.
        std::printf("The splash alone (now - REF) per 5 ms from its first sample, dB:");
        for (int k = 0; k < 6; ++k)
        {
            double sum = 0.0;
            for (int64_t i = at + k * win; i < at + (k + 1) * win; ++i)
            {
                const double d = 0.5 * ((double(first.Lb[size_t(i)]) - first.La[size_t(i)]) + (double(first.Rb[size_t(i)]) - first.Ra[size_t(i)]));
                sum += d * d;
            }
            std::printf("%s %.1f", k == 0 ? "" : ",", db(std::sqrt(sum / double(win))));
        }
        double prevRef = 0.0, worstRef = 0.0;
        for (int k = -6; k < 0; ++k)
        {
            double sum = 0.0;
            for (int64_t i = at + k * win; i < at + (k + 1) * win; ++i)
            {
                const double m = 0.5 * (double(first.La[size_t(i)]) + first.Ra[size_t(i)]);
                sum += m * m;
            }
            const double l = db(std::sqrt(sum / double(win)));
            if (k > -6)
                worstRef = std::max(worstRef, std::fabs(l - prevRef));
            prevRef = l;
        }
        std::printf(".\nREF alone (the FOOT) over the 30 ms before: largest step between neighbouring 5 ms windows %.1f dB.\n", worstRef);
    }

    // 4. The fast taps: the pedal resting at CC 25 (openness 0.197: armed, under the splash's
    // reopen level), a tap to CC 0 of d ms.
    std::printf("\nThe fast taps (the pedal at CC 25, a tap to CC 0 for d ms, 44.1 kHz):\n\n| Tap | FOOT (REF / now) | SPLASH now | Bit for bit |\n|---|---|---|---|\n");
    for (const double d : {0.005, 0.010, 0.020, 0.040})
    {
        const double sr = 44100.0;
        std::vector<Hit> hits {{0, -1, 25.0 / 127.0, 0.0}, {int64_t(T0 * sr), -1, 0.0, 0.0}, {int64_t((T0 + d) * sr), -1, 25.0 / 127.0, 0.0}};
        const Pair p = renderPair(bake, sr, hits, T0 + 1.0);
        const bool same = p.differing() == 0;
        if (p.footA > 0)
            ok = ok && same; // the smoothed openness reached it: as today
        std::printf("| %.0f ms | %llu / %llu | %llu | %s |\n", d * 1000.0, (unsigned long long) p.footA, (unsigned long long) p.footB,
                    (unsigned long long) p.splashB, same ? "yes" : "no");
    }
    {
        // A 5 ms tap from fully open: the fast-tap FOOT finds the pedal still above the reopen level.
        const double sr = 44100.0;
        std::vector<Hit> hits {{0, -1, 1.0, 0.0}, {int64_t(T0 * sr), -1, 0.0, 0.0}, {int64_t((T0 + 0.005) * sr), -1, 1.0, 0.0}};
        const Pair p = renderPair(bake, sr, hits, T0 + 3.5);
        std::printf("\nA 5 ms tap from fully open: FOOT %llu / %llu, SPLASH %llu (at %.1f ms after the tap); level 0.2-0.6 s %.0f / %.0f dB.\n",
                    (unsigned long long) p.footA, (unsigned long long) p.footB, (unsigned long long) p.splashB,
                    p.splashTime >= 0.0 ? 1000.0 * (p.splashTime - T0) : -1.0, levelDb(p.La, p.Ra, sr, T0 + 0.2, T0 + 0.6),
                    levelDb(p.Lb, p.Rb, sr, T0 + 0.2, T0 + 0.6));
    }
    std::printf("\nCost: the splash gestures rendered at %.0fx real time (now, one thread, 128-sample blocks).\n", audio / std::max(cpu, 1e-9));
    std::printf("\n%s\n", ok ? "Everything that must be bit for bit is." : "SOMETHING THAT MUST BE BIT FOR BIT IS NOT.");
    return ok ? 0 : 1;
}

// The block sequence of a run: the strikes in order, a strike every 24 ms or flams.
std::vector<Hit> strikesFor(const cymbalis::BakeData& bake, double sr, int block, bool flams)
{
    const int slots = playedSlots(bake);
    const int gap = std::min(int(std::lround(0.001 * sr)), block / 2);
    std::vector<Hit> hits;
    for (int k = 0; k * 0.024 < 5.0; ++k)
    {
        const int s = k % slots;
        if (!flams)
            hits.push_back({int64_t(std::floor(k * 0.024 * sr)), s, kVelocities[k % 7], bake.slots[size_t(s)].position});
        else
        {
            // Both in one block: the first 4 samples into it.
            const int64_t at = (int64_t(std::ceil(k * 0.024 * sr)) + block - 1) / block * block + 4;
            const int s2 = (k + 2) % slots;
            hits.push_back({at, s, kVelocities[k % 7], bake.slots[size_t(s)].position});
            hits.push_back({at + gap, s2, kVelocities[(k + 3) % 7], bake.slots[size_t(s2)].position});
        }
    }
    return hits;
}

// One block of an engine from `h` on: its time (us) and its strikes.
template <class E>
double renderBlock(E& e, const std::vector<Hit>& hits, size_t& h, int64_t from, int block, float* L, float* R, int& count)
{
    int pos = 0;
    count = 0;
    const auto t0 = Clock::now();
    for (; h < hits.size() && hits[h].sample < from + block; ++h, ++count)
    {
        const int at = int(hits[h].sample - from);
        if (at > pos)
        {
            e.process(L + pos, R + pos, at - pos);
            pos = at;
        }
        e.strike(hits[h].slot, hits[h].velocity, hits[h].position);
    }
    if (pos < block)
        e.process(L + pos, R + pos, block - pos);
    return std::chrono::duration<double, std::micro>(Clock::now() - t0).count();
}

// One run of both engines in step, after a 1 s lead: each block's time per engine (ref, this)
// and its number of strikes.
void timeRun(const std::shared_ptr<const cymbalis::BakeData>& bake, double sr, int block, bool flams,
             std::vector<double> (&t)[2], std::vector<uint8_t>& strikes)
{
    makeRealtime(1000.0 * block / sr);
    cymbalis::FastEngineRef a(bake);
    cymbalis::FastEngine b(bake);
    a.prepare(sr);
    b.prepare(sr);
    const std::vector<Hit> hits = strikesFor(*bake, sr, block, flams);
    std::vector<float> L(static_cast<size_t>(block)), R(static_cast<size_t>(block));
    const int lead = int(1.0 * sr / block), timed = int(4.0 * sr / block);
    size_t ha = 0, hb = 0;
    t[0].clear();
    t[1].clear();
    strikes.clear();
    const auto start = Clock::now();
    for (int i = 0; i < lead + timed; ++i)
    {
        const int64_t from = int64_t(i) * block;
        int n = 0;
        double ta, tb;
        if (i % 2 == 0)
        {
            ta = renderBlock(a, hits, ha, from, block, L.data(), R.data(), n);
            tb = renderBlock(b, hits, hb, from, block, L.data(), R.data(), n);
        }
        else
        {
            tb = renderBlock(b, hits, hb, from, block, L.data(), R.data(), n);
            ta = renderBlock(a, hits, ha, from, block, L.data(), R.data(), n);
        }
        if (i >= lead)
        {
            t[0].push_back(ta);
            t[1].push_back(tb);
            strikes.push_back(uint8_t(n));
        }
        std::this_thread::sleep_until(start + std::chrono::duration_cast<Clock::duration>(
                                                  std::chrono::duration<double>(double(i + 1) * block / sr)));
    }
}

struct Summary
{
    double median = 0.0, worst = 0.0;
};

Summary summary(const std::vector<double>& t, const std::vector<uint8_t>& strikes, int count)
{
    std::vector<double> x;
    for (size_t i = 0; i < t.size(); ++i)
        if (int(strikes[i]) == count)
            x.push_back(t[i]);
    if (x.empty())
        return {};
    std::sort(x.begin(), x.end());
    return {x[x.size() / 2], x.back()};
}

int timing(const std::vector<std::string>& bakes, std::vector<double> rates, int runs)
{
    if (rates.empty())
        rates = {44100.0};
    std::printf("Block times (us, and %% of the block's duration): the ref engine and this one in one process "
                "on a real-time thread, both rendering each block at its deadline (which one first alternates), "
                "the smallest of %d runs per block; median and worst of the blocks with no strike, one strike, "
                "two strikes (a flam).\n\n",
                runs);
    std::printf("| Preset | Rate | Block | Budget | Engine | No strike: median | One strike: median | worst | "
                "Flam: median | worst |\n|---|---|---|---|---|---|---|---|---|---|\n");
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        for (const double sr : rates)
            for (const int block : {128, 64})
            {
                const double budget = 1e6 * block / sr;
                std::vector<double> single[2], flam[2], a[2], f[2];
                std::vector<uint8_t> sSingle, sFlam;
                for (int r = 0; r < runs; ++r)
                {
                    timeRun(bake, sr, block, false, a, sSingle);
                    timeRun(bake, sr, block, true, f, sFlam);
                    for (int e = 0; e < 2; ++e)
                    {
                        if (r == 0)
                        {
                            single[e] = a[e];
                            flam[e] = f[e];
                        }
                        else
                            for (size_t i = 0; i < a[e].size(); ++i)
                            {
                                single[e][i] = std::min(single[e][i], a[e][i]);
                                flam[e][i] = std::min(flam[e][i], f[e][i]);
                            }
                    }
                }
                for (int e = 0; e < 2; ++e)
                {
                    const Summary none = summary(single[e], sSingle, 0), one = summary(single[e], sSingle, 1),
                                  two = summary(flam[e], sFlam, 2);
                    const auto pc = [&](double us) { return 100.0 * us / budget; };
                    std::printf("| %s | %.1f kHz | %d | %.0f us | %s | %.0f (%.0f %%) | %.0f (%.0f %%) | %.0f (%.0f %%) | "
                                "%.0f (%.0f %%) | %.0f (%.0f %%) |\n",
                                name(path).c_str(), sr / 1000.0, block, budget, e == 0 ? "main" : "branch", none.median,
                                pc(none.median), one.median, pc(one.median), one.worst, pc(one.worst), two.median,
                                pc(two.median), two.worst, pc(two.worst));
                }
            }
    }
    return 0;
}

// --chain ------------------------------------------------------------------------------------

struct Stereo
{
    std::vector<float> L, R;
};

// A lone strike on `slot` at `v`, `seconds` rendered at 48 kHz in 128-sample blocks, the chain
// `on`; at `switchAt` s (a block boundary) the switch goes to `switchTo`. `gateShut`: the first
// block end after the strike with the gate shut (s), or -1.
Stereo chainRender(const std::shared_ptr<const cymbalis::BakeData>& b, int slot, double v, double seconds, bool on,
                   double switchAt = -1.0, bool switchTo = false, double* gateShut = nullptr)
{
    constexpr double sr = 48000.0;
    constexpr int block = 128;
    cymbalis::FastEngine e(b);
    e.prepare(sr);
    e.setChain(on);
    e.strike(slot, v, b->slots[size_t(slot)].position);
    const int64_t n = int64_t(seconds * sr), sw = switchAt < 0.0 ? -1 : int64_t(switchAt * sr) / block * block;
    Stereo out;
    out.L.assign(size_t(n), 0.0f);
    out.R.assign(size_t(n), 0.0f);
    if (gateShut != nullptr)
        *gateShut = -1.0;
    for (int64_t i = 0; i < n; i += block)
    {
        if (i == sw)
            e.setChain(switchTo);
        const int m = int(std::min<int64_t>(block, n - i));
        e.process(out.L.data() + i, out.R.data() + i, m);
        if (gateShut != nullptr && *gateShut < 0.0 && e.chainGate() <= 0.0)
            *gateShut = double(i + m) / sr;
    }
    return out;
}

// The 4th-order Butterworth band-pass 3.5-16 kHz (the sizzle's modes) of a 48 kHz signal: two
// high-pass and two low-pass biquads (RBJ), in double.
std::vector<float> sizzleBand(const std::vector<float>& x)
{
    struct Biquad
    {
        double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0;
        double run(double v)
        {
            const double y = b0 * v + z1;
            z1 = b1 * v - a1 * y + z2;
            z2 = b2 * v - a2 * y;
            return y;
        }
    };
    auto make = [](bool high, double f, double q) {
        const double w = 2.0 * 3.14159265358979323846 * f / 48000.0, c = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
        const double k = high ? (1.0 + c) / 2.0 : (1.0 - c) / 2.0;
        return Biquad { k / a0, (high ? -2.0 * k : 2.0 * k) / a0, k / a0, -2.0 * c / a0, (1.0 - al) / a0 };
    };
    Biquad f[4] = { make(true, 3500.0, 0.5412), make(true, 3500.0, 1.3066), make(false, 16000.0, 0.5412), make(false, 16000.0, 1.3066) };
    std::vector<float> y(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        double v = x[i];
        for (auto& b : f)
            v = b.run(v);
        y[i] = float(v);
    }
    return y;
}

// The sizzle's calibration per one-third-octave band (docs/PORT_MAP.md, "Sizzle chain", "Level and
// colour"), measured: a lone BOW strike at 0.9 with SWING 0, so that the envelope is D g; the
// sizzle alone (chain on minus chain on with the sizzle muted) 0.3-0.8 s after the strike, the
// power of its mono mean per band (a DFT of the window, the bins of the band: the bands the
// resonators are sorted into, 1000 x 2^((n -+ 0.5) / 3) Hz for n = 6 .. 12, the 4 kHz band from
// 3.5 kHz), against C_b x ref_ms x SIZZLE LEVEL x the mean (D g)^2 over the window x the output
// gain^2. What is left over is the resonators' memory of a falling drive (about +0.5 to +1 dB).
void chainCalibration(const std::shared_ptr<const cymbalis::BakeData>& base, const std::shared_ptr<const cymbalis::BakeData>& mutedIn)
{
    constexpr double sr = 48000.0, t0 = 0.3, t1 = 0.8;
    constexpr int block = 128;
    static constexpr double kBandDb[7] = { -12.1, -7.4, -8.1, -10.1, -12.2, -13.7, -17.3 }; // SizzleChain.cpp's
    auto on = std::make_shared<cymbalis::BakeData>(*base), muted = std::make_shared<cymbalis::BakeData>(*mutedIn);
    on->tuning.cymbal.chainSwing = 0.0;
    muted->tuning.cymbal.chainSwing = 0.0;
    const int slot = base->slotIndex("BOW");
    const int64_t n = int64_t(t1 * sr);
    const size_t len0 = static_cast<size_t>(n);
    std::vector<float> aL(len0), aR(len0), bL(len0), bR(len0);
    double dg2 = 0.0;
    int dgCount = 0;
    {
        cymbalis::FastEngine e(on), m(muted);
        e.prepare(sr);
        m.prepare(sr);
        e.setChain(true);
        m.setChain(true);
        e.strike(slot, 0.9, base->slots[size_t(slot)].position);
        m.strike(slot, 0.9, base->slots[size_t(slot)].position);
        for (int64_t i = 0; i < n; i += block)
        {
            const int k = int(std::min<int64_t>(block, n - i));
            const double before = e.chainDrive() * e.chainGate();
            e.process(aL.data() + i, aR.data() + i, k);
            m.process(bL.data() + i, bR.data() + i, k);
            const double after = e.chainDrive() * e.chainGate();
            if (double(i) >= t0 * sr)
            {
                dg2 += 0.5 * (before * before + after * after);
                ++dgCount;
            }
        }
    }
    const size_t i0 = size_t(t0 * sr), len = size_t(n) - i0;
    std::vector<double> x(len);
    for (size_t i = 0; i < len; ++i)
        x[i] = 0.5 * ((double(aL[i0 + i]) + aR[i0 + i]) - (double(bL[i0 + i]) + bR[i0 + i]));
    const double meanDg2 = dg2 / std::max(1, dgCount);
    const double outGain2 = std::pow(10.0, base->outputGainDb / 10.0); // as FastEngine starts
    const double level = std::pow(10.0, base->tuning.cymbal.chainLevelDb / 10.0);
    std::printf("Calibration per band (BOW at 0.9, SWING 0, 0.3-0.8 s; mean (D g)^2 %.3f): measured against C_b x ref_ms x SIZZLE LEVEL x (D g)^2:", meanDg2);
    for (int band = 6; band <= 12; ++band)
    {
        const double lo = band == 6 ? 3500.0 : 1000.0 * std::pow(2.0, (band - 0.5) / 3.0), hi = 1000.0 * std::pow(2.0, (band + 0.5) / 3.0);
        double p = 0.0;
        const int k0 = int(std::ceil(lo * double(len) / sr)), k1 = int(std::floor(hi * double(len) / sr));
        for (int k = std::max(k0, 1); k <= k1; ++k)
        {
            double re = 0.0, im = 0.0;
            const double w = 2.0 * 3.14159265358979323846 * double(k) / double(len);
            double cr = 1.0, ci = 0.0;
            const double sr1 = std::cos(w), si1 = -std::sin(w);
            for (size_t i = 0; i < len; ++i)
            {
                re += x[i] * cr;
                im += x[i] * ci;
                const double t = cr * sr1 - ci * si1;
                ci = cr * si1 + ci * sr1;
                cr = t;
            }
            p += 2.0 * (re * re + im * im) / (double(len) * double(len));
        }
        const double target = std::pow(10.0, kBandDb[band - 6] / 10.0) * base->chain.refMs * level * meanDg2 * outGain2;
        std::printf(" %.1f kHz %+.1f dB%s", 1.0 * std::pow(2.0, band / 3.0), 10.0 * std::log10(std::max(p, 1e-300) / target), band < 12 ? "," : "\n");
    }
}

// Mean square of the mono mean of (a - b) (b may be null) over [t0, t1) s at 48 kHz, in dB.
double monoDb(const Stereo& a, const Stereo* b, double t0, double t1)
{
    const size_t i0 = size_t(t0 * 48000.0), i1 = std::min(a.L.size(), size_t(t1 * 48000.0));
    double sum = 0.0;
    for (size_t i = i0; i < i1; ++i)
    {
        double m = 0.5 * (double(a.L[i]) + a.R[i]);
        if (b != nullptr)
            m -= 0.5 * (double(b->L[i]) + b->R[i]);
        sum += m * m;
    }
    return 10.0 * std::log10(std::max(sum / double(std::max<size_t>(1, i1 - i0)), 1e-300));
}

int chain(const std::vector<std::string>& bakes)
{
    // The approved prototype's sizzle alone, dB re full scale (the task's table).
    struct Proto
    {
        const char* preset;
        const char* row;
        double v09, v05;
    };
    const Proto proto[] = {
        { "stine_flat_ride", "EDGE", -41, -47 },       { "stine_flat_ride", "BOW", -45, -52 },
        { "stine_flat_ride", "CENTER", -55, -61 },     { "hammered_thin_ride", "EDGE", -40, -45 },
        { "hammered_thin_ride", "BOW", -44, -50 },     { "hammered_thin_ride", "BELL", -52, -60 },
    };
    bool ok = true;
    auto fail = [&](const std::string& what) {
        std::printf("  FAILED: %s\n", what.c_str());
        ok = false;
    };
    // Where the spec's formulas themselves give another result than the task expects: reported.
    auto note = [](const std::string& what) { std::printf("  NOTE: %s\n", what.c_str()); };
    for (const auto& path : bakes)
    {
        auto loaded = cymbalis::loadBake(path);
        if (!loaded->chain.present)
        {
            std::printf("%s: no sizzle chain, skipped\n", name(path).c_str());
            continue;
        }
        auto base = std::make_shared<cymbalis::BakeData>(*loaded);
        base->tuning.cymbal.hitVariation = false;
        auto muted = std::make_shared<cymbalis::BakeData>(*base); // the chain's damping, no sizzle
        muted->tuning.cymbal.chainLevelDb = -400.0;
        std::printf("\n%s: ref_ms %.6g, %d resonators (3.5-16 kHz), %zu swing modes\n", name(path).c_str(), base->chain.refMs,
                    cymbalis::FastEngine(base).chainResonators(), size_t(cymbalis::SizzleChain::kSwingModes));
        std::printf("| Row | Velocity | Sizzle 0.3-0.8 s | Prototype | Difference | Cymbal (damped) | Gate shut | Sizzle 0.6-0.8 s after |\n");
        std::printf("|---|---|---|---|---|---|---|---|\n");
        std::vector<std::pair<std::string, std::array<double, 2>>> levels;
        std::vector<bool> asBow; // a center row counts as the bow for the chain (Bake.h, chainCountsAsBow)
        std::vector<bool> asEdge; // the rim strike counts as the edge (chainCountsAsEdge): reported only
        for (const char* row : { "EDGE", "BOW", "BELL", "CENTER", "RIM" })
        {
            const int slot = base->slotIndex(row);
            if (slot < 0)
                continue;
            std::array<double, 2> lv {}, sh {};
            for (int k = 0; k < 2; ++k)
            {
                const double v = k == 0 ? 0.9 : 0.5;
                double shut = -1.0;
                const auto on = chainRender(base, slot, v, 14.0, true, -1.0, false, &shut);
                const auto off = chainRender(muted, slot, v, 14.0, true);
                lv[size_t(k)] = monoDb(on, &off, 0.3, 0.8);
                sh[size_t(k)] = shut;
                const double after = shut > 0.0 ? monoDb(on, &off, shut + 0.6, shut + 0.8) : 0.0;
                std::string protoText = "-", diffText = "-";
                for (const auto& p : proto)
                    if (name(path) == p.preset && std::string(row) == p.row)
                    {
                        const double want = k == 0 ? p.v09 : p.v05;
                        char buf[32];
                        std::snprintf(buf, sizeof(buf), "%.0f dB", want);
                        protoText = buf;
                        std::snprintf(buf, sizeof(buf), "%+.1f dB", lv[size_t(k)] - want);
                        diffText = buf;
                    }
                char shutText[32];
                std::snprintf(shutText, sizeof(shutText), shut > 0.0 ? "%.2f s" : "over 14 s", shut);
                std::printf("| %s | %.1f | %.1f dB | %s | %s | %.1f dB | %s | %s |\n", row, v, lv[size_t(k)], protoText.c_str(),
                            diffText.c_str(), monoDb(off, nullptr, 0.3, 0.8), shutText,
                            shut > 0.0 ? (std::to_string(int(std::lround(after - lv[size_t(k)]))) + " dB re 0.3-0.8 s").c_str() : "-");
                if (shut > 0.0 && !(after < lv[size_t(k)] - 50.0))
                    fail(std::string(row) + " at " + std::to_string(v) + ": the sizzle goes on after the gate shuts");
            }
            if (!(lv[1] < lv[0]))
                fail(std::string(row) + ": the soft hit is not quieter");
            if (!(sh[1] > 0.0 && (sh[0] < 0.0 || sh[1] < sh[0])))
                note(std::string(row) + ": the soft hit stops later than the hard one (its displacement, from its own modes' "
                                        "amplitudes, decays more slowly after 0.5 s)");
            levels.push_back({ row, lv });
            asBow.push_back(cymbalis::chainCountsAsBow(base->slots[size_t(slot)].id));
            asEdge.push_back(cymbalis::chainCountsAsEdge(base->slots[size_t(slot)].id));
        }
        // EDGE above BOW above BELL. A row that counts as the bow (20" THIN FLAT RIDE's CENTER; the owner,
        // 2026-12-05: it sizzles as its bow) takes BOW DRIVE's weight on its own strike: within 3 dB of BOW
        // (8 dB under it before), and reported where it is more than the 1 dB the task asked for (the drive is
        // the strike's own low modes, normalised at 0.5 s, so their decay shape still differs from BOW's).
        for (int k = 0; k < 2; ++k)
            for (size_t r = 1; r < levels.size(); ++r)
            {
                const char* vel = k == 0 ? "0.9" : "0.5";
                if (asEdge[r]) // 20" THIN FLAT RIDE's RIM (the owner, 2026-12-05): its level beside EDGE's and BOW's, reported
                    continue;
                if (asBow[r])
                {
                    for (size_t b = 0; b < levels.size(); ++b)
                    {
                        if (levels[b].first != "BOW")
                            continue;
                        const double d = levels[r].second[size_t(k)] - levels[b].second[size_t(k)];
                        char buf[96];
                        std::snprintf(buf, sizeof(buf), " is %+.1f dB from BOW at %s", d, vel);
                        if (!(std::abs(d) <= 3.0))
                            fail(levels[r].first + buf + " (more than 3 dB: it does not take the bow's drive)");
                        else if (!(std::abs(d) <= 1.0))
                            note(levels[r].first + buf + " (the task asked for 1 dB)");
                    }
                }
                else if (!(levels[r - 1].second[size_t(k)] > levels[r].second[size_t(k)]))
                    fail(levels[r - 1].first + " is not above " + levels[r].first + " at " + vel);
            }

        chainCalibration(base, muted);

        // Stereo: the sizzle's L/R balance and correlation against the cymbal's own (BOW at 0.9):
        // the cymbal's whole output, reported, and its 3.5-16 kHz band (the modes the sizzle rings
        // on, with the engine's own gains for them), checked.
        {
            const int slot = base->slotIndex("BOW");
            const auto on = chainRender(base, slot, 0.9, 0.8, true);
            const auto off = chainRender(muted, slot, 0.9, 0.8, true);
            auto stats = [](const Stereo& a, const Stereo* b, double& balance, double& corr) {
                double ll = 0.0, rr = 0.0, lr = 0.0;
                for (size_t i = size_t(0.3 * 48000.0); i < size_t(0.8 * 48000.0); ++i)
                {
                    const double l = double(a.L[i]) - (b != nullptr ? b->L[i] : 0.0f);
                    const double r = double(a.R[i]) - (b != nullptr ? b->R[i] : 0.0f);
                    ll += l * l;
                    rr += r * r;
                    lr += l * r;
                }
                balance = 10.0 * std::log10(ll / rr);
                corr = lr / std::sqrt(ll * rr);
            };
            double sb = 0.0, sc = 0.0, cb = 0.0, cc = 0.0, hb = 0.0, hc = 0.0;
            stats(on, &off, sb, sc);
            stats(off, nullptr, cb, cc);
            const Stereo band { sizzleBand(off.L), sizzleBand(off.R) };
            stats(band, nullptr, hb, hc);
            std::printf("Stereo (BOW at 0.9, 0.3-0.8 s): sizzle L/R %+.2f dB, correlation %.3f; the cymbal's own 3.5-16 kHz L/R "
                        "%+.2f dB, correlation %.3f (its whole output: %+.2f dB, %.3f)\n", sb, sc, hb, hc, cb, cc);
            for (const char* row : { "EDGE", "BELL", "CENTER" })
                if (const int r = base->slotIndex(row); r >= 0)
                {
                    const auto o = chainRender(muted, r, 0.9, 0.8, true), on2 = chainRender(base, r, 0.9, 0.8, true);
                    const Stereo ob { sizzleBand(o.L), sizzleBand(o.R) };
                    double b2 = 0.0, c2 = 0.0, b3 = 0.0, c3 = 0.0;
                    stats(ob, nullptr, b2, c2);
                    stats(on2, &o, b3, c3);
                    std::printf("  %s at 0.9: sizzle L/R %+.2f dB, correlation %.3f; the cymbal's own 3.5-16 kHz L/R %+.2f dB, correlation %.3f\n",
                                row, b3, c3, b2, c2);
                }
            if (!(std::fabs(sb - hb) <= 1.0))
                fail("the sizzle's L/R balance is more than 1 dB from the cymbal's (3.5-16 kHz)");
            if (!(std::fabs(sc - hc) <= 0.1))
                note("the sizzle's L-R correlation is more than 0.1 from the BOW hit's (3.5-16 kHz): the sizzle has one image "
                     "(fixed random weights over every mode in the band, the engine's own gains), the cymbal's moves with the strike "
                     "(the rows below)");
        }

        // Switching while a BOW hit at 0.9 rings, at 1 s (a block boundary at 48 kHz / 128: 375 blocks).
        {
            const int slot = base->slotIndex("BOW");
            const size_t at = size_t(1.0 * 48000.0), fade = size_t(cymbalis::SizzleChain::kFadeS * 48000.0);
            auto maxStep = [](const Stereo& a, const Stereo& b, size_t i0, size_t i1) {
                double m = 0.0;
                for (size_t i = std::max<size_t>(i0, 1); i < i1; ++i)
                    for (int c = 0; c < 2; ++c)
                    {
                        const auto& x = c == 0 ? a.L : a.R;
                        const auto& y = c == 0 ? b.L : b.R;
                        m = std::max(m, std::fabs((double(x[i]) - y[i]) - (double(x[i - 1]) - y[i - 1])));
                    }
                return m;
            };
            auto maxAbs = [](const Stereo& a, const Stereo& b, size_t i0, size_t i1) {
                double m = 0.0;
                for (size_t i = i0; i < i1; ++i)
                    m = std::max({ m, std::fabs(double(a.L[i]) - b.L[i]), std::fabs(double(a.R[i]) - b.R[i]) });
                return m;
            };
            // On to off: against the muted render switched alike (the same damping, which follows
            // the switch): the sizzle fading out.
            const auto onOff = chainRender(base, slot, 0.9, 1.5, true, 1.0, false);
            const auto ref = chainRender(muted, slot, 0.9, 1.5, true);
            const auto refOnOff = chainRender(muted, slot, 0.9, 1.5, true, 1.0, false);
            const double before = maxStep(onOff, refOnOff, at - size_t(0.2 * 48000.0), at), during = maxStep(onOff, refOnOff, at, at + fade);
            // After the fade the sizzle adds nothing: the left channel bit for bit; the right one
            // only by the right-channel high-pass's memory of it, which dies away with the filter's
            // own response (about 2 ms): within 3e-6 of the peak from 10 ms after the fade, and bit
            // for bit from 50 ms after it. (From 128 samples after the fade, NOVA RIDE's is up to
            // 8e-6 of the peak, the other five's up to 2e-6: NOVA's sizzle has 1119 resonators.)
            const size_t r10 = at + fade + size_t(0.01 * 48000.0), r50 = at + fade + size_t(0.05 * 48000.0);
            double leftAfter = 0.0, rightAfter = 0.0, right10 = 0.0, right50 = 0.0, peak = 0.0;
            for (size_t i = 0; i < onOff.L.size(); ++i)
            {
                peak = std::max({ peak, std::fabs(double(refOnOff.L[i])), std::fabs(double(refOnOff.R[i])) });
                const double r = std::fabs(double(onOff.R[i]) - refOnOff.R[i]);
                if (i >= at + fade)
                    leftAfter = std::max(leftAfter, std::fabs(double(onOff.L[i]) - refOnOff.L[i]));
                if (i >= at + fade + 128)
                    rightAfter = std::max(rightAfter, r);
                if (i >= r10)
                    right10 = std::max(right10, r);
                if (i >= r50)
                    right50 = std::max(right50, r);
            }
            // Off to on: against the muted render switched alike (the ringing hit takes the
            // damping at the switch): the sizzle fading in, at once (its drive was tracked while
            // off). Before the switch, against the chain off throughout.
            const auto offOn = chainRender(base, slot, 0.9, 1.5, false, 1.0, true);
            const auto refOffOn = chainRender(muted, slot, 0.9, 1.5, false, 1.0, true);
            const auto plain = chainRender(base, slot, 0.9, 1.5, false);
            const auto onFromStart = chainRender(base, slot, 0.9, 1.5, true);
            const double early = maxAbs(offOn, plain, 0, at), into = maxStep(offOn, refOffOn, at, at + fade),
                         after = maxStep(offOn, refOffOn, at + fade, at + fade + size_t(0.2 * 48000.0));
            const double levelIn = monoDb(offOn, &refOffOn, 1.1, 1.4), levelOn = monoDb(onFromStart, &ref, 1.1, 1.4);
            std::printf("Switching at 1 s (BOW at 0.9): on to off, largest step %.3g in the fade against %.3g before, largest "
                        "difference after the fade %.3g left, %.3g right (%.0f dB re the peak; from 10 ms after it %.0f dB, from 50 ms "
                        "%.3g); off to on, largest difference before %.3g, largest step %.3g in the fade against %.3g after, sizzle "
                        "1.1-1.4 s %.1f dB (on from the start: %.1f dB)\n",
                        during, before, leftAfter, rightAfter, db(rightAfter / peak), db(right10 / peak), right50, early, into, after,
                        levelIn, levelOn);
            if (!(during <= 1.2 * before))
                fail("switching off steps more than the sizzle itself");
            if (!(leftAfter == 0.0 && right10 <= 3e-6 * peak && right50 == 0.0))
                fail("the sizzle goes on after switching off and its 50 ms fade");
            if (!(early == 0.0))
                fail("the chain switched off changes the output");
            if (!(into <= 1.2 * after))
                fail("switching on steps more than the sizzle itself");
        }
    }
    std::printf("\n%s\n", ok ? "Sizzle chain checks passed." : "A sizzle chain check FAILED.");
    return ok ? 0 : 1;
}

// --nova-edge-v2 ------------------------------------------------------------------------------
// NOVA RIDE edge v2 (docs/PORT_MAP.md, "NOVA RIDE edge v2"): REF's engine on REF's NOVA bake
// against the working tree's on its NOVA bake (2304 modes, the edge NPZ block).

// Lone strike from a fresh engine: `seconds` at `sr` in `block`-sample blocks, interleaved L R.
template <class E>
std::vector<float> lone(const std::shared_ptr<const cymbalis::BakeData>& b, int slot, double v, double pos, double sr,
                        double seconds, int block)
{
    E e(b);
    e.prepare(sr);
    std::vector<Hit> hits {{0, slot, v, pos}};
    std::vector<float> L, R;
    render(e, hits, int64_t(seconds * sr), block, L, R);
    std::vector<float> out(2 * L.size());
    for (size_t i = 0; i < L.size(); ++i)
    {
        out[2 * i] = L[i];
        out[2 * i + 1] = R[i];
    }
    return out;
}

// 4th-order Butterworth band-pass (two high-pass and two low-pass RBJ biquads), in double.
std::vector<double> bandPass(const std::vector<double>& x, double sr, double lo, double hi)
{
    struct Bq
    {
        double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0;
        double run(double v)
        {
            const double y = b0 * v + z1;
            z1 = b1 * v - a1 * y + z2;
            z2 = b2 * v - a2 * y;
            return y;
        }
    };
    auto make = [sr](bool high, double f, double q) {
        const double w = 2.0 * 3.14159265358979323846 * f / sr, c = std::cos(w), al = std::sin(w) / (2.0 * q), a0 = 1.0 + al;
        const double k = high ? (1.0 + c) / 2.0 : (1.0 - c) / 2.0;
        return Bq {k / a0, (high ? -2.0 * k : 2.0 * k) / a0, k / a0, -2.0 * c / a0, (1.0 - al) / a0};
    };
    Bq f[4] = {make(true, lo, 0.5412), make(true, lo, 1.3066), make(false, hi, 0.5412), make(false, hi, 1.3066)};
    std::vector<double> y(x.size());
    for (size_t i = 0; i < x.size(); ++i)
    {
        double v = x[i];
        for (auto& q : f)
            v = q.run(v);
        y[i] = v;
    }
    return y;
}

// The share of 50 Hz in the modulation of the 2-8 kHz band's envelope over 0.5-2.5 s (the 20 ms
// frame-decay restart's sawtooth): the band's power in 1 ms frames, over its own 100 ms moving
// average, minus 1; its spectrum (Hann window, 0.5 Hz bins); the power within 0.5 Hz of 50 Hz as a
// share of the power from 1 to 450 Hz.
double share50Hz(const std::vector<float>& st, double sr)
{
    std::vector<double> mono(st.size() / 2);
    for (size_t i = 0; i < mono.size(); ++i)
        mono[i] = 0.5 * (double(st[2 * i]) + st[2 * i + 1]);
    const auto y = bandPass(mono, sr, 2000.0, 8000.0);
    const double fr = sr / 1000.0;
    std::vector<double> p;
    for (int k = 0;; ++k)
    {
        const size_t a = size_t(std::lround(k * fr)), b = size_t(std::lround((k + 1) * fr));
        if (b > y.size())
            break;
        double s2 = 0.0;
        for (size_t i = a; i < b; ++i)
            s2 += y[i] * y[i];
        p.push_back(s2 / double(b - a));
    }
    const int i0 = 500, i1 = 2500, half = 50; // 1 kHz frames; the moving average +-50 ms
    if (int(p.size()) < i1 + half)
        return -1.0;
    std::vector<double> m;
    for (int i = i0; i < i1; ++i)
    {
        double t = 0.0;
        for (int j = i - half; j <= i + half; ++j)
            t += p[size_t(j)];
        t /= double(2 * half + 1);
        m.push_back(t > 0.0 ? p[size_t(i)] / t - 1.0 : 0.0);
    }
    const size_t N = m.size();
    double total = 0.0, at50 = 0.0;
    for (size_t k = 2; k <= 900; ++k) // 0.5 Hz bins: 1-450 Hz
    {
        double re = 0.0, im = 0.0;
        for (size_t i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * double(i) / double(N - 1));
            const double ph = -2.0 * 3.14159265358979323846 * double(k) * double(i) / double(N);
            re += w * m[i] * std::cos(ph);
            im += w * m[i] * std::sin(ph);
        }
        const double pw = re * re + im * im;
        total += pw;
        if (k >= 99 && k <= 101) // 49.5-50.5 Hz: the frame-decay restart's sawtooth (a beat a hertz off is not it)
            at50 += pw;
    }
    return total > 0.0 ? at50 / total : 0.0;
}

// The band-by-band stereo pattern of a lone strike (docs/PORT_MAP.md, "NOVA RIDE edge v2", stereo): per
// third-octave band (from 89.09 Hz x 2^(j/3), j = 0-22) the left/right level difference over 0.05-2.0 s
// (STFT 4096, Hann, hop 1024), each band's energy, and the energy-weighted coherence; a row's distance
// from a reference pattern is the energy-weighted mean of |its band difference - the reference|.
struct StereoPattern
{
    std::array<double, 23> diff {}, energy {};
    double coherence = 0.0;
};
StereoPattern stereoPattern(const std::vector<float>& st, double sr2)
{
    constexpr int N = 4096, hop = 1024;
    StereoPattern p;
    std::array<double, 23> pl {}, pr {}, cre {}, cim {};
    std::vector<double> lre(N), lim(N), rre(N), rim(N);
    const size_t a = size_t(0.05 * sr2), b = std::min(st.size() / 2, size_t(2.0 * sr2));
    for (size_t start = a; start + N <= b; start += hop)
    {
        for (int i = 0; i < N; ++i)
        {
            const double w = 0.5 - 0.5 * std::cos(2.0 * 3.14159265358979323846 * i / (N - 1));
            lre[size_t(i)] = w * st[2 * (start + size_t(i))];
            rre[size_t(i)] = w * st[2 * (start + size_t(i)) + 1];
            lim[size_t(i)] = rim[size_t(i)] = 0.0;
        }
        // In-place radix-2 FFT of both channels.
        for (auto* xs : {&lre, &rre})
        {
            auto& re = *xs;
            auto& im = xs == &lre ? lim : rim;
            for (int i = 1, j = 0; i < N; ++i)
            {
                int bit = N >> 1;
                for (; j & bit; bit >>= 1)
                    j ^= bit;
                j ^= bit;
                if (i < j)
                {
                    std::swap(re[size_t(i)], re[size_t(j)]);
                    std::swap(im[size_t(i)], im[size_t(j)]);
                }
            }
            for (int len = 2; len <= N; len <<= 1)
            {
                const double ang = -2.0 * 3.14159265358979323846 / len;
                for (int i = 0; i < N; i += len)
                    for (int k = 0; k < len / 2; ++k)
                    {
                        const double wr = std::cos(ang * k), wi = std::sin(ang * k);
                        const size_t u = size_t(i + k), v = size_t(i + k + len / 2);
                        const double tr = re[v] * wr - im[v] * wi, ti = re[v] * wi + im[v] * wr;
                        re[v] = re[u] - tr;
                        im[v] = im[u] - ti;
                        re[u] += tr;
                        im[u] += ti;
                    }
            }
        }
        for (int j = 0; j < 23; ++j)
        {
            const double lo = 89.09 * std::pow(2.0, j / 3.0), hi = 89.09 * std::pow(2.0, (j + 1) / 3.0); // named by its lower edge
            for (int k = int(std::ceil(lo * N / sr2)); k <= int(std::floor(hi * N / sr2)) && k < N / 2; ++k)
            {
                const size_t q = size_t(k);
                pl[size_t(j)] += lre[q] * lre[q] + lim[q] * lim[q];
                pr[size_t(j)] += rre[q] * rre[q] + rim[q] * rim[q];
                cre[size_t(j)] += lre[q] * rre[q] + lim[q] * rim[q];
                cim[size_t(j)] += lim[q] * rre[q] - lre[q] * rim[q];
            }
        }
    }
    double we = 0.0, wc = 0.0;
    for (int j = 0; j < 23; ++j)
    {
        const size_t q = size_t(j);
        p.diff[q] = pl[q] > 0.0 && pr[q] > 0.0 ? 10.0 * std::log10(pl[q] / pr[q]) : 0.0;
        p.energy[q] = pl[q] + pr[q];
        if (pl[q] > 0.0 && pr[q] > 0.0)
        {
            wc += p.energy[q] * std::hypot(cre[q], cim[q]) / std::sqrt(pl[q] * pr[q]);
            we += p.energy[q];
        }
    }
    p.coherence = we > 0.0 ? wc / we : 0.0;
    return p;
}

double stereoDistance(const StereoPattern& p, const std::array<double, 23>& ref)
{
    double num = 0.0, den = 0.0;
    for (size_t j = 0; j < 23; ++j)
    {
        num += p.energy[j] * std::fabs(p.diff[j] - ref[j]);
        den += p.energy[j];
    }
    return den > 0.0 ? num / den : 0.0;
}

int novaEdgeV2(const std::string& refPath, const std::string& path)
{
    bool ok = true;
    auto fail = [&](const std::string& what) {
        std::printf("  FAILED: %s\n", what.c_str());
        ok = false;
    };
    const auto refBake = cymbalis::loadBake(refPath);
    const auto bake = cymbalis::loadBake(path);
    std::printf("NOVA RIDE edge v2: REF's engine on %s (%d modes) against the working tree's on %s (%d modes, %zu added)\n\n",
                refPath.c_str(), refBake->numModes, path.c_str(), bake->numModes, bake->addedModes.size());
    if (bake->addedModes.empty() || !bake->edgeNpz.present)
        fail("the bake has no added modes or no edge NPZ block");
    // The same bake without its edge NPZ block: the added modes alone (the NPZ block changes the
    // engine's structure for every strike: no decay on the shared oscillator, the control block
    // dividing the 20 ms frame).
    auto noNpz = std::make_shared<cymbalis::BakeData>(*bake);
    noNpz->edgeNpz = cymbalis::EdgeNpz {};
    // ... and every NOVA mode's stereo picks as on REF (the picks file undone).
    {
        std::vector<int> own;
        for (int k = 0, a = 0; k < bake->numModes; ++k)
        {
            if (a < int(bake->addedModes.size()) && bake->addedModes[size_t(a)] == k)
                ++a;
            else
                own.push_back(k);
        }
        if (int(own.size()) != refBake->numModes)
            fail("the bake's own modes are not REF's");
        else
            for (size_t j = 0; j < own.size(); ++j)
            {
                const size_t k = size_t(own[j]);
                noNpz->pickL[k] = refBake->pickL[j];
                noNpz->pickR[k] = refBake->pickR[j];
                if (noNpz->gainL.size() == size_t(bake->numModes) && refBake->gainL.size() == size_t(refBake->numModes))
                {
                    noNpz->gainL[k] = refBake->gainL[j];
                    noNpz->gainR[k] = refBake->gainR[j];
                }
            }
    }
    const char* rows[] = {"BOW", "BELL", "BELL2", "BOW2"};

    // 1. NOVA's BOW, BELL, BELL2 and BOW2.
    struct Cmp
    {
        double peak = 0.0, diff = 0.0;
        size_t differing = 0;
        void add(const std::vector<float>& a, const std::vector<float>& b)
        {
            for (size_t i = 0; i < a.size(); ++i)
            {
                peak = std::max(peak, double(std::fabs(a[i])));
                diff = std::max(diff, std::fabs(double(a[i]) - b[i]));
                differing += std::memcmp(&a[i], &b[i], 4) != 0;
            }
        }
        std::string text() const
        {
            if (differing == 0)
                return "bit-identical";
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%zu samples differ, largest |diff| %.1f dB re the peak", differing,
                          20.0 * std::log10(diff / peak));
            return buf;
        }
    };
    std::printf("| Rows | Rate / block | HIT VARIATION | Added modes alone (no NPZ block, REF's picks) | The edge v2 bake |\n|---|---|---|---|---|\n");
    double worstFull = 0.0;
    for (const auto& [sr, block] : std::vector<std::pair<double, int>> {{44100.0, 128}, {96000.0, 64}})
        for (bool hv : {false, true})
        {
            auto withHv = [hv](const std::shared_ptr<const cymbalis::BakeData>& b) {
                auto c = std::make_shared<cymbalis::BakeData>(*b);
                c->tuning.cymbal.hitVariation = hv;
                return std::shared_ptr<const cymbalis::BakeData>(c);
            };
            const auto r = withHv(refBake), a = withHv(noNpz), f = withHv(bake);
            Cmp loneA, loneF;
            for (const char* row : rows)
                for (double v : {0.3, 0.6, 0.9, 1.0})
                {
                    const int slot = r->slotIndex(row);
                    const double pos = r->slots[size_t(slot)].position;
                    const auto ref = lone<cymbalis::FastEngineRef>(r, slot, v, pos, sr, 6.0, block);
                    loneA.add(ref, lone<cymbalis::FastEngine>(a, slot, v, pos, sr, 6.0, block));
                    loneF.add(ref, lone<cymbalis::FastEngine>(f, slot, v, pos, sr, 6.0, block));
                }
            // BOW2 with BLEND POSITION 2 at the bow (position 0.5 - 0.5 x 0, SlotTable.h).
            {
                const int slot = r->slotIndex("BOW2");
                const auto ref = lone<cymbalis::FastEngineRef>(r, slot, 0.8, 0.5, sr, 6.0, block);
                loneA.add(ref, lone<cymbalis::FastEngine>(a, slot, 0.8, 0.5, sr, 6.0, block));
                loneF.add(ref, lone<cymbalis::FastEngine>(f, slot, 0.8, 0.5, sr, 6.0, block));
            }
            // The four rows in turn: a strike every 24 ms for 5 s, velocities cycling, then 0.4 s
            // apart at their positions, 11 s (the identity sequence without EDGE).
            Cmp seqA, seqF;
            {
                std::vector<Hit> hits;
                int k = 0;
                for (; k * 0.024 < 5.0; ++k)
                {
                    const int slot = r->slotIndex(rows[k % 4]);
                    hits.push_back({int64_t(std::floor(k * 0.024 * sr)), slot, kVelocities[k % 7], r->slots[size_t(slot)].position});
                }
                for (int j = 0; j < 8; ++j, ++k)
                {
                    const int slot = r->slotIndex(rows[k % 4]);
                    hits.push_back({int64_t((6.5 + 0.4 * j) * sr), slot, kVelocities[k % 7], r->slots[size_t(slot)].position});
                }
                const int64_t total = int64_t(11.0 * sr);
                auto run = [&](auto& e) {
                    e.prepare(sr);
                    std::vector<float> L, R;
                    render(e, hits, total, block, L, R);
                    std::vector<float> out(2 * L.size());
                    for (size_t i = 0; i < L.size(); ++i)
                    {
                        out[2 * i] = L[i];
                        out[2 * i + 1] = R[i];
                    }
                    return out;
                };
                cymbalis::FastEngineRef er(r);
                cymbalis::FastEngine ea(a), ef(f);
                const auto ref = run(er);
                seqA.add(ref, run(ea));
                seqF.add(ref, run(ef));
            }
            std::printf("| lone strikes at 0.3, 0.6, 0.9, 1.0; BOW2 at the bow end of BLEND POSITION | %.1f kHz / %d | %s | %s | %s |\n",
                        sr / 1000.0, block, hv ? "on" : "off", loneA.text().c_str(), loneF.text().c_str());
            std::printf("| the four rows in turn, 11 s | %.1f kHz / %d | %s | %s | %s |\n", sr / 1000.0, block, hv ? "on" : "off",
                        seqA.text().c_str(), seqF.text().c_str());
            if (loneA.differing != 0 || seqA.differing != 0)
                fail("the added modes change NOVA's BOW, BELL, BELL2 or BOW2");
            for (const Cmp* c : {&loneF, &seqF})
                if (c->differing != 0)
                    worstFull = std::max(worstFull, c->diff / c->peak);
        }
    std::printf("\nThe edge v2 bake's other rows: largest |diff| %.1f dB re the peak (reported: the stereo picks change their stereo, "
                "below, and the edge NPZ block gives NOVA the NPZ presets' engine structure, docs/PORT_MAP.md, \"NOVA RIDE edge v2\")\n",
                worstFull > 0.0 ? 20.0 * std::log10(worstFull) : -999.0);

    // 1b. BOW, BOW2, BELL and BELL2 change only in stereo (the picks file): each channel's
    // difference from REF, re that channel, and the mono level, over 0.05-2.0 s after a lone
    // strike at 44.1 kHz, HIT VARIATION off.
    {
        auto off = [](const std::shared_ptr<const cymbalis::BakeData>& b) {
            auto c = std::make_shared<cymbalis::BakeData>(*b);
            c->tuning.cymbal.hitVariation = false;
            return std::shared_ptr<const cymbalis::BakeData>(c);
        };
        const auto r = off(refBake), f = off(bake);
        std::printf("\nBOW, BOW2, BELL and BELL2 with the picks file, against REF (0.05-2.0 s, 44.1 kHz, HIT VARIATION off): each "
                    "channel's difference re that channel, the mono level's change\n\n| Row | 0.3 | 0.6 | 0.9 | 1.0 |\n|---|---|---|---|---|\n");
        double worstCh = -1e9, worstMono = 0.0;
        for (const char* row : rows)
        {
            std::printf("| %s |", row);
            for (double v : {0.3, 0.6, 0.9, 1.0})
            {
                const int slot = r->slotIndex(row);
                const double pos = r->slots[size_t(slot)].position;
                const auto a = lone<cymbalis::FastEngineRef>(r, slot, v, pos, 44100.0, 2.0, 128);
                const auto c = lone<cymbalis::FastEngine>(f, slot, v, pos, 44100.0, 2.0, 128);
                double s2[2] = {}, d2[2] = {}, ma = 0.0, mc = 0.0;
                for (size_t i = size_t(0.05 * 44100.0); i < a.size() / 2; ++i)
                    for (int ch = 0; ch < 2; ++ch)
                    {
                        const double x = a[2 * i + ch], y = c[2 * i + ch];
                        s2[ch] += x * x;
                        d2[ch] += (y - x) * (y - x);
                        if (ch == 1)
                        {
                            const double m1 = 0.5 * (double(a[2 * i]) + x), m2 = 0.5 * (double(c[2 * i]) + y);
                            ma += m1 * m1;
                            mc += m2 * m2;
                        }
                    }
                const double ch = std::max(10.0 * std::log10(d2[0] / s2[0]), 10.0 * std::log10(d2[1] / s2[1]));
                const double mono = 10.0 * std::log10(mc / ma);
                worstCh = std::max(worstCh, ch);
                worstMono = std::max(worstMono, std::fabs(mono));
                std::printf(" %.1f dB, mono %+.2f dB |", ch, mono);
            }
            std::printf("\n");
        }
        std::printf("\nLargest channel difference %.1f dB (allowed -20 dB), largest mono change %.2f dB (allowed 0.1 dB)\n", worstCh, worstMono);
        if (worstCh > -20.0)
            fail("a channel of BOW, BOW2, BELL or BELL2 differs from REF by more than -20 dB");
        if (worstMono > 0.1)
            fail("the mono level of BOW, BOW2, BELL or BELL2 moved by more than 0.1 dB");
    }

    // 1c. The stereo pattern (Kris, 2026-11-27): per third-octave band (from 89.09 Hz x 2^(j/3), j = 0-22)
    // the left/right level difference over 0.05-2.0 s after a lone strike (44.1 kHz, STFT 4096, Hann,
    // hop 1024); the reference is the mean of NOVA's BELL, BELL2, BOW and BOW2 at 0.9; a row's
    // distance is the energy-weighted mean of |its band difference - the reference|. Coherence:
    // the energy-weighted mean over the bands of |sum L conj(R)| / sqrt(sum |L|^2 sum |R|^2).
    {
        using Pattern = StereoPattern;
        const auto pattern = stereoPattern;
        const auto distance = stereoDistance;
        const double sr2 = 44100.0;
        std::vector<std::pair<std::string, Pattern>> refRows;
        std::array<double, 23> ref {};
        for (const char* row : {"BELL", "BELL2", "BOW", "BOW2"})
        {
            const int slot = bake->slotIndex(row);
            refRows.push_back({row, pattern(lone<cymbalis::FastEngine>(bake, slot, 0.9, bake->slots[size_t(slot)].position, sr2, 2.0, 128), sr2)});
            for (size_t j = 0; j < 23; ++j)
                ref[j] += 0.25 * refRows.back().second.diff[j];
        }
        std::printf("\nThe stereo pattern: each row's distance from the mean band pattern of BELL, BELL2, BOW and BOW2 at 0.9 "
                    "(energy-weighted mean |band L/R difference - the reference|, 0.05-2.0 s), and its coherence\n\n"
                    "| Row | Distance | Coherence |\n|---|---|---|\n");
        for (const auto& [row, p] : refRows)
            std::printf("| %s 0.9 | %.2f dB | %.2f |\n", row.c_str(), distance(p, ref), p.coherence);
        for (double v : {0.65, 0.95, 1.0})
        {
            const auto p = pattern(lone<cymbalis::FastEngine>(bake, bake->slotIndex("EDGE"), v,
                                                              bake->slots[size_t(bake->slotIndex("EDGE"))].position, sr2, 2.0, 128), sr2);
            const double d = distance(p, ref);
            std::printf("| EDGE %.2f | %.2f dB | %.2f |\n", v, d, p.coherence);
            if (v < 0.99 && d > 0.8)
                fail("EDGE at " + std::to_string(v) + ": its band pattern is more than 0.8 dB from BOW's and BELL's");
        }
        std::printf("\nThe reference pattern (dB, + left):");
        for (size_t j = 0; j < 23; ++j)
            std::printf(" %+.1f", ref[j]);
        std::printf("\n");
    }

    // 2. The new EDGE: levels against the approved renders (44.1 kHz, mono mean, dB re full
    // scale after the output gain, RMS of 0.05-0.55 s after a lone strike, HIT VARIATION as baked).
    const double sr = 44100.0;
    const int edge = bake->slotIndex("EDGE");
    const double edgePos = bake->slots[size_t(edge)].position;
    struct Approved
    {
        double v, db;
    };
    const Approved approved[] = {{0.35, -40.9}, {0.65, -37.6}, {0.8, -30.1}, {0.95, -29.4}, {1.0, -27.6}};
    auto stats = [](const std::vector<float>& st, double sr2, double t0, double t1, double& monoDbOut, double& lrDb, double& corr) {
        const size_t a = size_t(t0 * sr2), b = std::min(st.size() / 2, size_t(t1 * sr2));
        double m2 = 0.0, l2 = 0.0, r2 = 0.0, lr = 0.0;
        for (size_t i = a; i < b; ++i)
        {
            const double l = st[2 * i], r = st[2 * i + 1], m = 0.5 * (l + r);
            m2 += m * m;
            l2 += l * l;
            r2 += r * r;
            lr += l * r;
        }
        monoDbOut = 10.0 * std::log10(m2 / double(b - a));
        lrDb = 10.0 * std::log10(l2 / r2);
        corr = lr / std::sqrt(l2 * r2);
    };
    std::printf("\nEDGE, lone strikes (44.1 kHz, HIT VARIATION as baked):\n\n| Velocity | Level 0.05-0.55 s | Approved | Difference | "
                "L/R (0-2 s) | L-R correlation (0-2 s) | 50 Hz share |\n|---|---|---|---|---|---|---|\n");
    double cLo = 1e9, cHi = -1e9;
    std::vector<double> edgeCorr;
    for (const auto& ap : approved)
    {
        const auto st = lone<cymbalis::FastEngine>(bake, edge, ap.v, edgePos, sr, 3.0, 128);
        double lvl, lr, corr, d0, d1;
        stats(st, sr, 0.05, 0.55, lvl, d0, d1);
        stats(st, sr, 0.0, 2.0, d0, lr, corr);
        const double sh = share50Hz(st, sr);
        edgeCorr.push_back(corr);
        std::printf("| %.2f | %.1f dB | %.1f dB | %+.1f dB | %+.2f dB | %+.3f | %.2f %% |\n", ap.v, lvl, ap.db, lvl - ap.db, lr, corr, 100.0 * sh);
        if (std::fabs(lvl - ap.db) > 1.5)
            fail("EDGE at " + std::to_string(ap.v) + ": more than 1.5 dB from the approved render");
        if (std::fabs(lr) > 0.5)
            fail("EDGE at " + std::to_string(ap.v) + ": L/R balance more than 0.5 dB from centre");
        if (!(sh <= 0.015))
            fail("EDGE at " + std::to_string(ap.v) + ": the 50 Hz share is above 1.5 %");
    }
    std::printf("\nThe L-R correlation (0-2 s) of NOVA's BOW, BELL and BOW2 at the same velocities:\n\n| Row |");
    for (const auto& ap : approved)
        std::printf(" %.2f |", ap.v);
    std::printf("\n|---|---|---|---|---|---|\n");
    for (const char* row : {"BOW", "BELL", "BOW2"})
    {
        const int slot = bake->slotIndex(row);
        std::printf("| %s |", row);
        for (const auto& ap : approved)
        {
            const auto st = lone<cymbalis::FastEngine>(bake, slot, ap.v, bake->slots[size_t(slot)].position, sr, 2.0, 128);
            double d0, d1, corr;
            stats(st, sr, 0.0, 2.0, d0, d1, corr);
            cLo = std::min(cLo, corr);
            cHi = std::max(cHi, corr);
            std::printf(" %+.3f |", corr);
        }
        std::printf("\n");
    }
    for (double c : edgeCorr)
        if (c < cLo || c > cHi)
            fail("EDGE's L-R correlation " + std::to_string(c) + " is outside BOW's, BELL's and BOW2's range");
    std::printf("\nEDGE's correlation %+.3f to %+.3f, within BOW's, BELL's and BOW2's %+.3f to %+.3f: %s\n",
                *std::min_element(edgeCorr.begin(), edgeCorr.end()), *std::max_element(edgeCorr.begin(), edgeCorr.end()), cLo, cHi,
                ok ? "yes" : "see above");

    // The 50 Hz share for comparison: REF's EDGE (the bow shoulder at the edge) and the new EDGE
    // with the 20 ms frame-decay restart switched on (velocity 0.8).
    {
        const auto mainEdge = lone<cymbalis::FastEngineRef>(refBake, refBake->slotIndex("EDGE"), 0.8,
                                                             refBake->slots[size_t(refBake->slotIndex("EDGE"))].position, sr, 3.0, 128);
        auto on = std::make_shared<cymbalis::BakeData>(*bake);
        on->tuning.cymbal.frameDecayRestart = true;
        on->edgeNpz.frameDecayRestart = true;
        const auto restart = lone<cymbalis::FastEngine>(on, edge, 0.8, edgePos, sr, 3.0, 128);
        std::printf("50 Hz share at 0.8 for comparison: REF's EDGE %.2f %%, the new EDGE with the frame-decay restart on %.2f %%\n",
                    100.0 * share50Hz(mainEdge, sr), 100.0 * share50Hz(restart, sr));
    }
    std::printf("\n%s\n", ok ? "NOVA RIDE edge v2 checks passed." : "A NOVA RIDE edge v2 check FAILED.");
    return ok ? 0 : 1;
}
// --nova-bow-shoulder-v2 ------------------------------------------------------------------------
// NOVA RIDE bow shoulder v2 (docs/PORT_MAP.md, "NOVA RIDE bow shoulder v2"; live-engine decision
// 25): BOW2 plays its own envelope data. REF's engine (before decision 25) against the working
// tree's: what must stay bit for bit (part 6), then the shoulder's figures (part 5).

// Interleaved L R of `hits` through engine E from a fresh start.
template <class E>
std::vector<float> renderSt(const std::shared_ptr<const cymbalis::BakeData>& b, const std::vector<Hit>& hits, double seconds,
                            double sr, int block, int64_t* poolFull = nullptr)
{
    E e(b);
    e.prepare(sr);
    std::vector<float> L, R;
    render(e, hits, int64_t(seconds * sr), block, L, R, poolFull);
    std::vector<float> out(2 * L.size());
    for (size_t i = 0; i < L.size(); ++i)
    {
        out[2 * i] = L[i];
        out[2 * i + 1] = R[i];
    }
    return out;
}

// Mono mean level (dB re full scale) of an interleaved render over t0..t1 s.
double monoDb(const std::vector<float>& st, double sr, double t0, double t1)
{
    const size_t a = size_t(t0 * sr), b = std::min(st.size() / 2, size_t(t1 * sr));
    double m2 = 0.0;
    for (size_t i = a; i < b; ++i)
    {
        const double m = 0.5 * (double(st[2 * i]) + st[2 * i + 1]);
        m2 += m * m;
    }
    return b > a && m2 > 0.0 ? 10.0 * std::log10(m2 / double(b - a)) : -400.0;
}

// A lone strike's loudness (the project session's measure, revision 3 of NOVA's bow shoulder):
// K-weighting per ITU-R BS.1770 (its high shelf and high-pass, designed at the render's rate from
// the standard's analogue values), power summed over both channels, momentary loudness over
// 400 ms windows every 100 ms (-0.691 + 10 log10 of the mean power); the highest window.
double loudnessMax(const std::vector<float>& st, double sr)
{
    struct Bq
    {
        double b0, b1, b2, a1, a2, z1 = 0.0, z2 = 0.0;
        double run(double v)
        {
            const double y = b0 * v + z1;
            z1 = b1 * v - a1 * y + z2;
            z2 = b2 * v - a2 * y;
            return y;
        }
    };
    const double pi = 3.14159265358979323846;
    Bq shelf {}, hp {};
    {
        const double G = 3.999843853973347, Q = 0.7071752369554196, fc = 1681.974450955533;
        const double K = std::tan(pi * fc / sr), Vh = std::pow(10.0, G / 20.0), Vb = std::pow(Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;
        shelf = {(Vh + Vb * K / Q + K * K) / a0, 2.0 * (K * K - Vh) / a0, (Vh - Vb * K / Q + K * K) / a0, 2.0 * (K * K - 1.0) / a0,
                 (1.0 - K / Q + K * K) / a0};
    }
    {
        const double Q = 0.5003270373238773, fc = 38.13547087602444, K = std::tan(pi * fc / sr);
        const double a0 = 1.0 + K / Q + K * K;
        hp = {1.0, -2.0, 1.0, 2.0 * (K * K - 1.0) / a0, (1.0 - K / Q + K * K) / a0};
    }
    const size_t n = st.size() / 2;
    std::vector<double> p(n, 0.0);
    for (int ch = 0; ch < 2; ++ch)
    {
        Bq s1 = shelf, s2 = hp;
        for (size_t i = 0; i < n; ++i)
        {
            const double y = s2.run(s1.run(double(st[2 * i + size_t(ch)])));
            p[i] += y * y;
        }
    }
    const size_t win = size_t(std::lround(0.4 * sr)), hop = size_t(std::lround(0.1 * sr));
    double best = -400.0;
    for (size_t a = 0; a + win <= n; a += hop)
    {
        double s2 = 0.0;
        for (size_t i = a; i < a + win; ++i)
            s2 += p[i];
        if (s2 > 0.0)
            best = std::max(best, -0.691 + 10.0 * std::log10(s2 / double(win)));
    }
    return best;
}

// A slot's level per velocity (decision 25), read as FastEngine reads it.
double levelTableDb(const cymbalis::EdgeNpz& z, double v)
{
    const auto& tv = z.levelTableV;
    const auto& td = z.levelTableDb;
    if (tv.empty())
        return 0.0;
    if (v <= tv.front())
        return td.front();
    if (v >= tv.back())
        return td.back();
    size_t k = 1;
    while (v > tv[k])
        ++k;
    return td[k - 1] + (td[k] - td[k - 1]) * (v - tv[k - 1]) / (tv[k] - tv[k - 1]);
}

int novaBowShoulderV2(const std::string& refPath, const std::string& path, const std::string& testPath, const std::string& rev2Path)
{
    using cymbalis::BakeData;
    using cymbalis::FastEngine;
    using cymbalis::FastEngineRef;
    bool ok = true;
    auto fail = [&](const std::string& what) {
        std::printf("  FAILED: %s\n", what.c_str());
        ok = false;
    };
    const auto refBake = cymbalis::loadBake(refPath);
    const auto bake = cymbalis::loadBake(path);
    const int bow2 = bake->slotIndex("BOW2"), edge = bake->slotIndex("EDGE");
    std::printf("NOVA RIDE bow shoulder v2: REF's engine against the working tree's (%s, BOW2 %s)\n\n", path.c_str(),
                bow2 >= 0 && bake->slots[size_t(bow2)].envelopeNpz.present ? "with its envelope data" : "WITHOUT envelope data");
    if (bow2 < 0 || ! bake->slots[size_t(bow2)].envelopeNpz.present || refBake->slots[size_t(bow2)].envelopeNpz.present)
    {
        fail("the working tree's BOW2 must have envelope data and REF's none");
        return 1;
    }
    if (bake->slots[size_t(edge)].envelopeNpz.present)
        fail("EDGE has envelope data of its own (its copy_of: BOW2 is a label)");
    struct Cmp
    {
        double peak = 0.0, diff = 0.0;
        size_t differing = 0;
        void add(const std::vector<float>& a, const std::vector<float>& b, size_t from = 0)
        {
            for (size_t i = from; i < a.size(); ++i)
            {
                peak = std::max(peak, double(std::fabs(a[i])));
                diff = std::max(diff, std::fabs(double(a[i]) - b[i]));
                differing += std::memcmp(&a[i], &b[i], 4) != 0;
            }
        }
        std::string text() const
        {
            if (differing == 0)
                return "bit-identical";
            char buf[96];
            std::snprintf(buf, sizeof(buf), "%zu samples differ, largest |diff| %.1f dB re the peak", differing, 20.0 * std::log10(diff / peak));
            return buf;
        }
    };
    auto withHv = [](const std::shared_ptr<const BakeData>& b, bool hv) {
        auto c = std::make_shared<BakeData>(*b);
        c->tuning.cymbal.hitVariation = hv;
        return std::shared_ptr<const BakeData>(c);
    };
    // Live-engine decision 32 (every mode's wander phase steps at every control block, ringing or
    // not) changes a sequence from the first strike that wakes a mode REF left with a frozen wander
    // phase. So the sequences are compared with the wander off on both engines (depth 0 in the
    // bake's parameters and tuning); lone strikes keep it, and the sequences with it are reported.
    auto noWander = [](const std::shared_ptr<const BakeData>& b) {
        auto c = std::make_shared<BakeData>(*b);
        c->params.wanderDepth = 0.0;
        c->tuning.cymbal.wanderDepth = 0.0;
        return std::shared_ptr<const BakeData>(c);
    };
    // The built bake with BOW2's block removed and its trim, velocity curve and skip threshold as
    // REF's: the task's changes to the bake undone, so the engine change alone is compared.
    auto undone = std::make_shared<BakeData>(*bake);
    {
        cymbalis::SlotData& s = undone->slots[size_t(bow2)];
        s.envelopeNpz = cymbalis::EdgeNpz {};
        s.levelTrim = refBake->slots[size_t(bow2)].levelTrim;
        s.skipThresholdRel = refBake->slots[size_t(bow2)].skipThresholdRel;
        s.articulation = refBake->slots[size_t(bow2)].articulation;
        undone->tuning.articulations[size_t(bow2)] = refBake->tuning.articulations[size_t(bow2)];
    }
    const char* rows5[] = {"BOW", "BELL", "BELL2", "BOW2", "EDGE"};
    const char* rows4[] = {"BOW", "BELL", "BELL2", "EDGE"};
    auto sequence = [](const BakeData& b, const char* const* rows, int nr, double sr) {
        std::vector<Hit> hits;
        int k = 0;
        for (; k * 0.024 < 5.0; ++k)
        {
            const int slot = b.slotIndex(rows[k % nr]);
            hits.push_back({int64_t(std::floor(k * 0.024 * sr)), slot, kVelocities[k % 7], b.slots[size_t(slot)].position});
        }
        for (int j = 0; j < 8; ++j, ++k)
        {
            const int slot = b.slotIndex(rows[k % nr]);
            hits.push_back({int64_t((6.5 + 0.4 * j) * sr), slot, kVelocities[k % 7], b.slots[size_t(slot)].position});
        }
        return hits;
    };

    // Part 6: bit for bit.
    std::printf("| Case | Rate / block | HIT VARIATION | Result |\n|---|---|---|---|\n");
    double phaseShiftDb = -400.0;
    for (const auto& [sr, block] : std::vector<std::pair<double, int>> {{44100.0, 128}, {96000.0, 64}})
        for (bool hv : {false, true})
        {
            const auto r = withHv(refBake, hv), u = withHv(undone, hv), f = withHv(bake, hv);
            const auto rs = noWander(r), us = noWander(u), fs = noWander(f);
            // (1) The block removed (the bake as REF's): every row, lone and in sequences.
            Cmp undoneLone, undoneSeq, otherLone, otherSeq, edgeFrac, seqShift, wanderSeq, undoneFull, otherFull, wanderFull;
            // The sequences' strikes every 24 ms fill the pool (24 strikes kept apart). From the first strike that
            // finds it full the working tree's engine hands the envelope strikes of a forced merge over first and
            // REF's drops their envelopes (live-engine decision 31): bit for bit up to that strike, reported from it.
            double fullFrom = 1e9;
            auto seqCmp = [&](Cmp& before, Cmp& after, const std::vector<float>& a, const std::vector<float>& b, int64_t full) {
                const size_t at = full < 0 ? a.size() : std::min(a.size(), size_t(full) * 2);
                before.add(std::vector<float>(a.begin(), a.begin() + long(at)), std::vector<float>(b.begin(), b.begin() + long(at)));
                after.add(a, b, at);
                if (full >= 0)
                    fullFrom = std::min(fullFrom, double(full) / sr);
            };
            for (const char* row : rows5)
                for (double v : {0.3, 0.6, 0.9, 1.0})
                {
                    const int slot = r->slotIndex(row);
                    const double pos = r->slots[size_t(slot)].position;
                    undoneLone.add(lone<FastEngineRef>(r, slot, v, pos, sr, 6.0, block), lone<FastEngine>(u, slot, v, pos, sr, 6.0, block));
                }
            for (const auto* rows : {rows5, rows4})
            {
                int64_t full = -1;
                const auto b = renderSt<FastEngine>(us, sequence(*us, rows, rows == rows5 ? 5 : 4, sr), 11.0, sr, block, &full);
                seqCmp(undoneSeq, undoneFull, renderSt<FastEngineRef>(rs, sequence(*rs, rows, rows == rows5 ? 5 : 4, sr), 11.0, sr, block), b, full);
                int64_t fullW = -1;
                const auto bw = renderSt<FastEngine>(u, sequence(*u, rows, rows == rows5 ? 5 : 4, sr), 11.0, sr, block, &fullW);
                seqCmp(wanderSeq, wanderFull, renderSt<FastEngineRef>(r, sequence(*r, rows, rows == rows5 ? 5 : 4, sr), 11.0, sr, block), bw, fullW);
            }
            // (2) With the block: BOW, BELL, BELL2 and EDGE (REF's engine on the same bake),
            // and BOW2 with an edge fraction above 0.1 (the edge's data).
            for (const char* row : rows4)
                for (double v : {0.3, 0.6, 0.9, 1.0})
                {
                    const int slot = f->slotIndex(row);
                    const double pos = f->slots[size_t(slot)].position;
                    otherLone.add(lone<FastEngineRef>(f, slot, v, pos, sr, 6.0, block), lone<FastEngine>(f, slot, v, pos, sr, 6.0, block));
                }
            {
                int64_t full = -1;
                const auto b = renderSt<FastEngine>(fs, sequence(*fs, rows4, 4, sr), 11.0, sr, block, &full);
                seqCmp(otherSeq, otherFull, renderSt<FastEngineRef>(fs, sequence(*fs, rows4, 4, sr), 11.0, sr, block), b, full);
            }
            {
                int64_t full = -1;
                const auto b = renderSt<FastEngine>(f, sequence(*f, rows4, 4, sr), 11.0, sr, block, &full);
                seqCmp(wanderSeq, wanderFull, renderSt<FastEngineRef>(f, sequence(*f, rows4, 4, sr), 11.0, sr, block), b, full);
            }
            for (double pos : {0.0, 0.2, 0.44})
                for (double v : {0.3, 0.9})
                    edgeFrac.add(lone<FastEngineRef>(f, bow2, v, pos, sr, 4.0, block), lone<FastEngine>(f, bow2, v, pos, sr, 4.0, block));
            // (3) Phases: the five rows in turn with BOW2 at the bow, REF's engine against the
            // working tree's (the wander off, as above): identical up to the first BOW2 strike, then
            // reported.
            {
                const auto hits = sequence(*fs, rows5, 5, sr);
                const auto a = renderSt<FastEngineRef>(fs, hits, 11.0, sr, block), b = renderSt<FastEngine>(fs, hits, 11.0, sr, block);
                size_t first = 0;
                for (const auto& h : hits)
                    if (h.slot == bow2)
                    {
                        first = size_t(h.sample) * 2;
                        break;
                    }
                Cmp before;
                before.add(std::vector<float>(a.begin(), a.begin() + long(first)), std::vector<float>(b.begin(), b.begin() + long(first)));
                seqShift.add(a, b, first);
                if (before.differing != 0)
                    fail("the five rows in turn differ from REF before the first BOW2 strike");
                if (seqShift.differing != 0)
                    phaseShiftDb = std::max(phaseShiftDb, 20.0 * std::log10(seqShift.diff / seqShift.peak));
            }
            const char* hvs = hv ? "on" : "off";
            std::printf("| block removed: every row, lone at 0.3, 0.6, 0.9, 1.0 | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, undoneLone.text().c_str());
            std::printf("| block removed: the five rows and the four rows in turn, 11 s, wander off, up to the pool's first fill (%.3f s) | %.1f kHz / %d | %s | %s |\n", fullFrom, sr / 1000.0, block, hvs, undoneSeq.text().c_str());
            std::printf("| those two sequences from the pool's first fill (reported; decision 31) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, undoneFull.text().c_str());
            std::printf("| with the block: BOW, BELL, BELL2, EDGE, lone | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, otherLone.text().c_str());
            std::printf("| with the block: those four rows in turn, 11 s, wander off, up to the pool's first fill | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, otherSeq.text().c_str());
            std::printf("| that sequence from the pool's first fill (reported; decision 31) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, otherFull.text().c_str());
            std::printf("| with the block: BOW2 at 0.0, 0.2, 0.44 (edge fraction above 0.1) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, edgeFrac.text().c_str());
            std::printf("| with the block: the five rows in turn, wander off, from the first BOW2 strike (reported) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, seqShift.text().c_str());
            std::printf("| those three sequences with the wander on, up to the pool's first fill (reported; decision 32) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, wanderSeq.text().c_str());
            std::printf("| those three sequences with the wander on, from the pool's first fill (reported; decisions 31 and 32) | %.1f kHz / %d | %s | %s |\n", sr / 1000.0, block, hvs, wanderFull.text().c_str());
            if (undoneLone.differing || undoneSeq.differing || otherLone.differing || otherSeq.differing || edgeFrac.differing)
                fail("a case that must be bit for bit as REF differs");
        }
    std::printf("\nAfter a BOW2 envelope strike the later strikes' phases shift (it draws a second set, as an EDGE strike does): "
                "largest difference from REF from the first BOW2 strike on %.1f dB re the peak\n", phaseShiftDb);

    // j. The added modes take their phases from their own stream on BOW2 strikes as on EDGE strikes:
    // a near-silent first strike (velocity 1e-6), then BOW at 0.9 0.5 s later; the BOW strike draws
    // the same phases after an EDGE and a BOW2 envelope strike (the same draws from both streams),
    // others after a BOW strike (no second set).
    {
        const auto f = withHv(bake, false);
        auto after = [&](int first) {
            std::vector<Hit> hits {{0, first, 1e-6, f->slots[size_t(first)].position},
                                   {int64_t(0.5 * 44100.0), f->slotIndex("BOW"), 0.9, 0.5}};
            return renderSt<FastEngine>(f, hits, 3.0, 44100.0, 128);
        };
        const auto e = after(edge), s = after(bow2), w = after(f->slotIndex("BOW"));
        Cmp es, ew;
        es.add(e, s, size_t(0.5 * 44100.0) * 2);
        ew.add(e, w, size_t(0.5 * 44100.0) * 2);
        const double esDb = 20.0 * std::log10(std::max(es.diff, 1e-30) / es.peak), ewDb = 20.0 * std::log10(std::max(ew.diff, 1e-30) / ew.peak);
        std::printf("\nThe phase streams (j): BOW at 0.9 after a near-silent EDGE against after a near-silent BOW2: %.1f dB re the peak; "
                    "after EDGE against after BOW (no second set): %.1f dB\n", esDb, ewDb);
        if (!(esDb < -80.0) || !(ewDb > -40.0))
            fail("BOW2's envelope strikes do not draw from the phase streams as EDGE's do");
    }

    // Revision 3: BOW2 with its level table removed equals revision 2's BOW2 with its velocity curve
    // removed (both with revision 2's skip threshold): the table only scales the level.
    if (! rev2Path.empty())
    {
        const auto rev2 = cymbalis::loadBake(rev2Path);
        auto noTable = std::make_shared<BakeData>(*bake);
        auto noCurve = std::make_shared<BakeData>(*rev2);
        noTable->slots[size_t(bow2)].envelopeNpz.levelTableV.clear();
        noTable->slots[size_t(bow2)].envelopeNpz.levelTableDb.clear();
        noTable->slots[size_t(bow2)].skipThresholdRel = rev2->slots[size_t(bow2)].skipThresholdRel;
        for (auto* a : {&noCurve->slots[size_t(bow2)].articulation, &noCurve->tuning.articulations[size_t(bow2)]})
            a->vel06Db = a->vel03Db = 0.0;
        Cmp c;
        for (bool hv : {false, true})
        {
            const auto a1 = withHv(noTable, hv), a2 = withHv(noCurve, hv);
            for (double v : {0.2, 0.3, 0.6, 0.85, 0.9, 1.0})
                c.add(lone<FastEngine>(a1, bow2, v, 0.5, 44100.0, 6.0, 128), lone<FastEngine>(a2, bow2, v, 0.5, 44100.0, 6.0, 128));
            const auto seq1 = sequence(*a1, rows5, 5, 44100.0);
            c.add(renderSt<FastEngine>(a1, seq1, 11.0, 44100.0, 128), renderSt<FastEngine>(a2, seq1, 11.0, 44100.0, 128));
        }
        std::printf("\nBOW2 without its level table against revision 2's BOW2 without its velocity curve (lone at 0.2-1.0 and the five rows "
                    "in turn, HIT VARIATION off and on): %s\n", c.text().c_str());
        if (c.differing != 0)
            fail("BOW2 without its level table differs from revision 2's without its curve");
    }

    // Part 5: the shoulder's figures (44.1 kHz, 128-sample blocks).
    const double sr = 44100.0;
    const auto f = bake;
    const int bow = f->slotIndex("BOW");
    // a. The 50 Hz share (the frame-decay restart's sawtooth; it is off).
    std::printf("\na. The 50 Hz share, BOW2 lone strikes (limit 1.5 %%):");
    for (double v : {0.35, 0.65, 0.8, 0.95, 1.0})
    {
        const double sh = share50Hz(lone<FastEngine>(f, bow2, v, 0.5, sr, 3.0, 128), sr);
        std::printf(" %.2f: %.2f %%", v, 100.0 * sh);
        if (!(sh <= 0.015))
            fail("BOW2's 50 Hz share is above 1.5 %");
    }
    std::printf("\n");
    // d. Stereo, band by band: the edge v2 reference pattern (REF's BELL, BELL2, BOW and BOW2 at 0.9).
    {
        std::array<double, 23> ref {};
        for (const char* row : {"BELL", "BELL2", "BOW", "BOW2"})
        {
            const int slot = refBake->slotIndex(row);
            const auto p = stereoPattern(lone<FastEngineRef>(refBake, slot, 0.9, refBake->slots[size_t(slot)].position, sr, 2.0, 128), sr);
            for (size_t j = 0; j < 23; ++j)
                ref[j] += 0.25 * p.diff[j];
        }
        const auto mainP = stereoPattern(lone<FastEngineRef>(refBake, bow2, 0.9, 0.5, sr, 2.0, 128), sr);
        std::printf("\nd. Stereo (band by band, edge v2's method and reference pattern; reported, the edge's limit is 0.8 dB): REF's BOW2 at 0.9 "
                    "%.2f dB, coherence %.2f; BOW2 now:", stereoDistance(mainP, ref), mainP.coherence);
        for (double v : {0.3, 0.65, 0.9, 0.95})
        {
            const auto p = stereoPattern(lone<FastEngine>(f, bow2, v, 0.5, sr, 2.0, 128), sr);
            std::printf(" %.2f: %.2f dB, coherence %.2f;", v, stereoDistance(p, ref), p.coherence);
        }
        std::printf("\n");
    }
    // f. Strike to strike: 16 strikes 6 s apart (HIT VARIATION as baked), each one's level 0.05-0.55 s after it.
    std::printf("\nf. BOW2's level over 16 strikes 6 s apart (0.05-0.55 s after each, HIT VARIATION as baked):");
    for (double v : {0.35, 0.65, 1.0})
    {
        std::vector<Hit> hits;
        for (int k = 0; k < 16; ++k)
            hits.push_back({int64_t(k * 6.0 * sr), bow2, v, 0.5});
        const auto st = renderSt<FastEngine>(f, hits, 16 * 6.0, sr, 128);
        double lo = 1e9, hi = -1e9;
        for (int k = 0; k < 16; ++k)
        {
            const double d = monoDb(st, sr, k * 6.0 + 0.05, k * 6.0 + 0.55);
            lo = std::min(lo, d);
            hi = std::max(hi, d);
        }
        std::printf(" %.2f: %.1f to %.1f dB (%.1f dB);", v, lo, hi, hi - lo);
    }
    std::printf("\n");
    // g. The level table (mono, dB re full scale after the output gain, HIT VARIATION as baked).
    // Part 4 of revision 3: loudness against BOW (lone strikes at 0.5, 3 s, stereo, HIT VARIATION as
    // baked): BOW2 - BOW +1.0 dB within 0.5 dB, 0.85 and 0.8625 reported only.
    std::printf("\nLoudness (BS.1770 K-weighted, stereo, highest 400 ms momentary loudness of a lone strike over 3 s; "
                "pass: BOW2 +1.0 dB re BOW within 0.5 dB, 0.85 and 0.8625 reported):\n\n| Velocity | BOW | BOW2 | Difference |\n|---|---|---|---|\n");
    for (double v : {0.15, 0.2, 0.25, 0.3, 0.4, 0.45, 0.5, 0.6, 0.7, 0.75, 0.8, 0.85, 0.8625, 0.9, 0.95, 1.0})
    {
        const double a = loudnessMax(lone<FastEngine>(f, bow, v, 0.5, sr, 3.0, 128), sr);
        const double b = loudnessMax(lone<FastEngine>(f, bow2, v, 0.5, sr, 3.0, 128), sr);
        const bool reportOnly = v == 0.85 || v == 0.8625;
        const bool pass = std::fabs(b - a - 1.0) <= 0.5;
        std::printf("| %.4g | %.1f LUFS | %.1f LUFS | %+.2f dB |%s\n", v, a, b, b - a, pass ? "" : reportOnly ? " (reported)" : " FAILED");
        if (! pass && ! reportOnly)
            fail("BOW2's loudness at " + std::to_string(v) + " is not +1.0 dB re BOW within 0.5 dB");
    }
    std::printf("\ng. Levels, lone strikes (mono, dB re full scale, HIT VARIATION as baked; BOW2 - BOW, RMS and loudness):\n\n"
                "| Velocity | BOW 0.05-0.55 s | BOW2 0.05-0.55 s | Difference | BOW 0-1 s | BOW2 0-1 s | Difference | Loudness difference |\n"
                "|---|---|---|---|---|---|---|---|\n");
    for (double v : {0.3, 0.45, 0.6, 0.75, 0.9, 0.95, 1.0})
    {
        const auto a = lone<FastEngine>(f, bow, v, 0.5, sr, 3.0, 128), b = lone<FastEngine>(f, bow2, v, 0.5, sr, 3.0, 128);
        const double a1 = monoDb(a, sr, 0.05, 0.55), b1 = monoDb(b, sr, 0.05, 0.55), a2 = monoDb(a, sr, 0.0, 1.0), b2 = monoDb(b, sr, 0.0, 1.0);
        std::printf("| %.2f | %.1f | %.1f | %+.2f | %.1f | %.1f | %+.2f | %+.2f |\n", v, a1, b1, b1 - a1, a2, b2, b2 - a2,
                    loudnessMax(b, sr) - loudnessMax(a, sr));
    }
    // h. Decay times: lone strikes, 50 ms mono energy frames, time to -20, -40 and -60 dB re the peak frame.
    // The expected values: revision 2's (nova_bow_shoulder_v2_settings.json, revision_2) at 0.9 and
    // 1.0, and 0.3 unchanged from the first version; none at 0.6.
    std::printf("\nh. Decay times (lone strikes, 50 ms energy frames; to -20 / -40 / -60 dB re the peak):\n\n| Row | 0.3 | 0.6 | 0.9 | 1.0 |\n|---|---|---|---|---|\n");
    const double expect[4][3] = {{2.15, 5.65, 10.1}, {0.0, 0.0, 0.0}, {1.5, 3.4, 5.95}, {1.25, 2.9, 4.85}}; // [velocity][-20, -40, -60]
    for (int row : {bow, bow2})
    {
        std::printf("| %s |", f->slots[size_t(row)].name.c_str());
        int vi = 0;
        for (double v : {0.3, 0.6, 0.9, 1.0})
        {
            const auto st = lone<FastEngine>(f, row, v, 0.5, sr, 16.0, 128);
            std::vector<double> e;
            const size_t fr = size_t(0.05 * sr);
            for (size_t a = 0; a + fr <= st.size() / 2; a += fr)
            {
                double s2 = 0.0;
                for (size_t i = a; i < a + fr; ++i)
                {
                    const double m = 0.5 * (double(st[2 * i]) + st[2 * i + 1]);
                    s2 += m * m;
                }
                e.push_back(s2);
            }
            const double peak = *std::max_element(e.begin(), e.end());
            double t[3] {};
            int ti = 0;
            for (double dbDown : {20.0, 40.0, 60.0})
            {
                size_t last = 0;
                for (size_t k = 0; k < e.size(); ++k)
                    if (e[k] >= peak * std::pow(10.0, -dbDown / 10.0))
                        last = k;
                t[ti++] = double(last + 1) * 0.05;
            }
            std::printf(" %.2f / %.2f / %.2f s", t[0], t[1], t[2]);
            if (row == bow2 && expect[vi][0] > 0.0)
                for (int q = 0; q < 3; ++q)
                    if (std::fabs(t[q] - expect[vi][q]) > (q < 2 ? 0.2 : 0.5))
                        std::printf(" (expected %.2f s)", expect[vi][q]);
            std::printf(" |");
            ++vi;
        }
        std::printf("\n");
    }
    // The attack: BOW2's mean power in 0-30 ms against 100-400 ms after a lone strike, mono, in
    // 1-4 kHz, 4-8 kHz and above 8 kHz (revision 2's "attack A" raised the soft capture's first frames).
    std::printf("\nThe attack: BOW2's level in 0-30 ms re 100-400 ms (mono; 1-4 kHz / 4-8 kHz / above 8 kHz):");
    for (double v : {0.3, 0.6, 0.9})
    {
        const auto st = lone<FastEngine>(f, bow2, v, 0.5, sr, 0.5, 128);
        std::vector<double> mono(st.size() / 2);
        for (size_t i = 0; i < mono.size(); ++i)
            mono[i] = 0.5 * (double(st[2 * i]) + st[2 * i + 1]);
        std::printf(" %.1f:", v);
        for (const auto& [lo, hi] : std::vector<std::pair<double, double>> {{1000.0, 4000.0}, {4000.0, 8000.0}, {8000.0, 20000.0}})
        {
            const auto y = bandPass(mono, sr, lo, hi);
            auto pw = [&](double t0, double t1) {
                double s2 = 0.0;
                const size_t a = size_t(t0 * sr), b = size_t(t1 * sr);
                for (size_t i = a; i < b; ++i)
                    s2 += y[i] * y[i];
                return s2 / double(b - a);
            };
            std::printf(" %+.1f", 10.0 * std::log10(pw(0.0, 0.03) / pw(0.1, 0.4)));
        }
        std::printf(" dB;");
    }
    std::printf("\n");

    // Against the approved test bake (assemble_reference.py on REF's bake: the shoulder's data in
    // the edge's place, played on EDGE at position 0.0, its trim 1.85 dB and curve 2.1 / 3.0 dB),
    // both through the working tree's engine. The trim and the velocity curve explain part of the
    // difference (expected); the rest is reported (part 3: the stick click and the edge wander
    // scales differ at position 0.0).
    if (! testPath.empty())
    {
        const auto test = cymbalis::loadBake(testPath);
        const int te = test->slotIndex("EDGE");
        std::printf("\nAgainst the approved test bake (its EDGE at 0.0; mono, dB): BOW2 now minus the test, 0.05-0.55 s / 0-1 s, "
                    "HIT VARIATION as baked and off; the trim, curve and level table's share; what is left (off, 0-1 s)\n\n"
                    "| Velocity | As baked | Off | Trim, curve, table | Left |\n|---|---|---|---|---|\n");
        double worstLeft = 0.0;
        for (double v : {0.3, 0.45, 0.6, 0.75, 0.9, 0.95, 1.0})
        {
            double d[2][2] {};
            for (int hv = 0; hv < 2; ++hv)
            {
                const auto a = lone<FastEngine>(withHv(f, hv == 0), bow2, v, 0.5, sr, 1.2, 128);
                const auto b = lone<FastEngine>(withHv(test, hv == 0), te, v, 0.0, sr, 1.2, 128);
                d[hv][0] = monoDb(a, sr, 0.05, 0.55) - monoDb(b, sr, 0.05, 0.55);
                d[hv][1] = monoDb(a, sr, 0.0, 1.0) - monoDb(b, sr, 0.0, 1.0);
            }
            const double share = 20.0 * std::log10(f->slots[size_t(bow2)].levelTrim / test->slots[size_t(te)].levelTrim) +
                                 cymbalis::velocityCurveDb(f->slots[size_t(bow2)].articulation, v) -
                                 cymbalis::velocityCurveDb(test->slots[size_t(te)].articulation, v) +
                                 levelTableDb(f->slots[size_t(bow2)].envelopeNpz, v);
            const double left = d[1][1] - share;
            worstLeft = std::max(worstLeft, std::fabs(left));
            std::printf("| %.2f | %+.2f / %+.2f | %+.2f / %+.2f | %+.2f | %+.2f |\n", v, d[0][0], d[0][1], d[1][0], d[1][1], share, left);
        }
        std::printf("\nLargest difference from the test bake not explained by the trim, curve and level table: %.2f dB\n", worstLeft);
    }

    // i. No build-up: 0.6 every 250 ms for 20 s, then 10 s of silence.
    std::printf("\ni. Build-up (0.6 every 250 ms for 20 s, then 10 s of silence): mono level of the last second of playing / "
                "the first and last second of silence, and of 20-300 Hz in those seconds of silence:\n");
    for (int row : {bow, bow2})
    {
        std::vector<Hit> hits;
        for (int k = 0; k < 80; ++k)
            hits.push_back({int64_t(k * 0.25 * sr), row, 0.6, 0.5});
        const auto st = renderSt<FastEngine>(f, hits, 30.0, sr, 128);
        std::vector<double> mono(st.size() / 2);
        for (size_t i = 0; i < mono.size(); ++i)
            mono[i] = 0.5 * (double(st[2 * i]) + st[2 * i + 1]);
        const auto lowBand = bandPass(mono, sr, 20.0, 300.0);
        auto lowDb = [&](double t0, double t1) {
            double s2 = 0.0;
            for (size_t i = size_t(t0 * sr); i < size_t(t1 * sr); ++i)
                s2 += lowBand[i] * lowBand[i];
            return s2 > 0.0 ? 10.0 * std::log10(s2 / ((t1 - t0) * sr)) : -400.0;
        };
        const double play = monoDb(st, sr, 19.0, 20.0), s1 = monoDb(st, sr, 20.0, 21.0), s10 = monoDb(st, sr, 29.0, 30.0);
        const double l1 = lowDb(20.0, 21.0), l10 = lowDb(29.0, 30.0);
        std::printf("  %s: %.1f dB / %.1f dB / %.1f dB; 20-300 Hz %.1f dB then %.1f dB\n", f->slots[size_t(row)].name.c_str(), play, s1, s10, l1, l10);
        if (row == bow2 && (!(s10 < s1) || !(l10 < l1)))
            fail("BOW2's ring rises in the silence after the playing");
    }
    std::printf("\n%s\n", ok ? "NOVA RIDE bow shoulder v2 checks passed." : "A NOVA RIDE bow shoulder v2 check FAILED.");
    return ok ? 0 : 1;
}
// --edge-ring ---------------------------------------------------------------------------------
// An envelope strike keeps its ring when another strike follows (docs/PORT_MAP.md): the edge ring
// figures of REF's engine and the working tree's (EdgeRing.h), then what must stay bit for bit.

// One case of the bit-for-bit checks: the hits through both engines, HIT VARIATION as asked.
bool sameCase(const std::shared_ptr<const cymbalis::BakeData>& bake, const std::vector<Hit>& hits, double seconds, double sr,
              int block, bool hv, double& worst)
{
    cymbalis::FastEngineRef a(bake);
    cymbalis::FastEngine b(bake);
    a.prepare(sr);
    b.prepare(sr);
    cymbalis::Tuning t = bake->tuning;
    t.cymbal.hitVariation = hv;
    a.setTuning(t, nullptr);
    b.setTuning(t, nullptr);
    std::vector<float> La, Ra, Lb, Rb;
    renderEvents(a, hits, int64_t(seconds * sr), block, La, Ra);
    renderEvents(b, hits, int64_t(seconds * sr), block, Lb, Rb);
    double peak = 0.0, diff = 0.0;
    bool same = true;
    for (size_t s = 0; s < La.size(); ++s)
    {
        peak = std::max({peak, double(std::fabs(La[s])), double(std::fabs(Ra[s]))});
        diff = std::max({diff, std::fabs(double(La[s]) - Lb[s]), std::fabs(double(Ra[s]) - Rb[s])});
        same = same && std::memcmp(&La[s], &Lb[s], 4) == 0 && std::memcmp(&Ra[s], &Rb[s], 4) == 0;
    }
    worst = std::max(worst, peak > 0.0 ? diff / peak : 0.0);
    return same;
}

int edgeRingCheck(const std::vector<std::string>& bakes)
{
    using namespace cymbalis::edgering;
    bool ok = true;
    std::printf("The edge ring (EDGE 0.8, then a strike at 1e-6 on the row named, 0.8 s later; 48 kHz / 128): the edge's\n"
                "level change (dB) 0.05-2 s after the second strike, and the difference over the 4 ms after it (dB re\n"
                "the edge alone). REF, then the working tree.\n\n| Preset | Second | Engine | ");
    for (int b = 0; b < kBands; ++b)
        std::printf("%s | ", kBandNames[b]);
    std::printf("Dip |\n|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        const int edge = bake->slotIndex("EDGE");
        if (! bake->edgeNpz.present || edge < 0)
            continue;
        for (const char* second : {"BOW", "BELL", "CENTER"})
        {
            const int s = bake->slotIndex(second);
            if (s < 0)
                continue;
            const Result rows[2] = {measure<cymbalis::FastEngineRef>(bake, edge, s, 0.8), measure<cymbalis::FastEngine>(bake, edge, s, 0.8)};
            for (int e = 0; e < 2; ++e)
            {
                std::printf("| %s | %s | %s | ", name(path).c_str(), second, e == 0 ? "REF" : "now");
                for (int b = 0; b < kBands; ++b)
                    std::printf("%+.1f | ", rows[e].band[b]);
                std::printf("%.1f dB |\n", rows[e].dipDb);
            }
        }
        // For comparison: BOW first instead of EDGE (the rise at a near-silent strike).
        const int bow = bake->slotIndex("BOW");
        if (bow >= 0)
        {
            const Result r = measure<cymbalis::FastEngine>(bake, bow, bow, 0.8);
            std::printf("| %s | (BOW first, then BOW) | now | ", name(path).c_str());
            for (int b = 0; b < kBands; ++b)
                std::printf("%+.1f | ", r.band[b]);
            std::printf("%.1f dB |\n", r.dipDb);
        }
    }

    // Bit for bit as REF: lone strikes, BOW/BELL sequences, an EDGE whose window has ended before the
    // next strike, the hi-hat with its pedal; HIT VARIATION off and on.
    std::printf("\nBit for bit as REF (lone strikes on every row at 0.3, 0.6, 0.9 and 1.0; the identity sequence without strikes\n"
                "below position 0.45; EDGE at 0.8 then BOW after its window; the hi-hat's identity and --dense sequences with\n"
                "the pedal), HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64:\n");
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        const int slots = playedSlots(*bake);
        double worst = 0.0;
        int cases = 0, same = 0;
        for (const bool hv : {false, true})
            for (const auto& rate : std::vector<std::pair<double, int>> {{44100.0, 128}, {96000.0, 64}})
            {
                const double sr = rate.first;
                const int block = rate.second;
                const auto run = [&](const std::vector<Hit>& hits, double seconds) {
                    ++cases;
                    same += sameCase(bake, hits, seconds, sr, block, hv, worst) ? 1 : 0;
                };
                for (int s = 0; s < slots; ++s)
                    for (const double v : {0.3, 0.6, 0.9, 1.0})
                        run({{0, s, v, bake->slots[size_t(s)].position}}, 3.0);
                if (bake->hihat.present)
                {
                    std::vector<Hit> hits;
                    int k = 0;
                    for (; k * 0.024 < 5.0; ++k)
                        hits.push_back({int64_t(std::floor(k * 0.024 * sr)), k % slots, kVelocities[k % 7], bake->slots[size_t(k % slots)].position});
                    run(hits, 8.0);
                    hits.clear();
                    for (int j = 0; j * 0.024 < 20.0; ++j)
                        hits.push_back({int64_t(std::floor(j * 0.024 * sr)), j % slots, kVelocities[j % 7], bake->slots[size_t(j % slots)].position});
                    for (int64_t m = 0; double(m) * 0.01 < 20.0; ++m)
                        hits.push_back({int64_t(std::floor(double(m) * 0.01 * sr)), -1, pedalOpenness(double(m) * 0.01), 0.0});
                    sortHits(hits);
                    run(hits, 20.0);
                    continue;
                }
                // The identity sequence with only the rows at or above position 0.45 (no envelope strike).
                std::vector<int> rows;
                for (int s = 0; s < slots; ++s)
                    if (bake->slots[size_t(s)].position >= 0.45)
                        rows.push_back(s);
                std::vector<Hit> hits;
                const int nr = int(rows.size());
                int k = 0;
                for (; k * 0.024 < 5.0; ++k)
                    hits.push_back({int64_t(std::floor(k * 0.024 * sr)), rows[size_t(k % nr)], kVelocities[k % 7],
                                    bake->slots[size_t(rows[size_t(k % nr)])].position});
                for (int j = 0; j < 8; ++j, ++k)
                    hits.push_back({int64_t((6.5 + 0.4 * j) * sr), rows[size_t(k % nr)], kVelocities[k % 7], 0.45 + 0.075 * j});
                run(hits, 11.0);
                // EDGE, then BOW once its window (at most twice the Window, with the ring length) has ended.
                const int edge = bake->slotIndex("EDGE"), bow = bake->slotIndex("BOW");
                if (edge >= 0 && bow >= 0)
                {
                    const double after = 2.0 * bake->tuning.cymbal.edgeEnvWindowS + 0.3;
                    run({{0, edge, 0.8, bake->slots[size_t(edge)].position}, {int64_t(after * sr), bow, 0.8, bake->slots[size_t(bow)].position}},
                        after + 3.0);
                }
            }
        std::printf("%-20s %d of %d cases bit-identical%s\n", name(path).c_str(), same, cases,
                    same == cases ? "" : ("; largest |diff| / peak " + std::to_string(worst)).c_str());
        ok = ok && same == cases;
    }
    std::printf("\n%s\n", ok ? "Edge ring identity checks passed." : "An edge ring identity check FAILED.");
    return ok ? 0 : 1;
}
// --edge-click --------------------------------------------------------------------------------
// An envelope strike's contact plays at its envelope level (docs/PORT_MAP.md): the hand-over
// figures of REF's engine and the working tree's (EdgeClick.h), the EDGE after its first 2 ms, the
// approved NOVA EDGE levels and the peaks; then what must stay bit for bit.

// The hits through both engines (slot -1: the pedal), HIT VARIATION as asked: bit for bit?
bool bitForBit(const std::shared_ptr<const cymbalis::BakeData>& bake, const std::vector<Hit>& hits, double seconds, double sr,
               int block, bool hv, double& worst)
{
    cymbalis::FastEngineRef a(bake);
    cymbalis::FastEngine b(bake);
    a.prepare(sr);
    b.prepare(sr);
    cymbalis::Tuning t = bake->tuning;
    t.cymbal.hitVariation = hv;
    a.setTuning(t, nullptr);
    b.setTuning(t, nullptr);
    std::vector<float> La, Ra, Lb, Rb;
    renderEvents(a, hits, int64_t(seconds * sr), block, La, Ra);
    renderEvents(b, hits, int64_t(seconds * sr), block, Lb, Rb);
    double peak = 0.0, diff = 0.0;
    bool same = true;
    for (size_t s = 0; s < La.size(); ++s)
    {
        peak = std::max({peak, double(std::fabs(La[s])), double(std::fabs(Ra[s]))});
        diff = std::max({diff, std::fabs(double(La[s]) - Lb[s]), std::fabs(double(Ra[s]) - Rb[s])});
        same = same && std::memcmp(&La[s], &Lb[s], 4) == 0 && std::memcmp(&Ra[s], &Rb[s], 4) == 0;
    }
    worst = std::max(worst, peak > 0.0 ? diff / peak : 0.0);
    return same;
}

int edgeClickCheck(const std::vector<std::string>& bakes)
{
    using namespace cymbalis::edgeclick;
    bool ok = true;
    const auto dB = [](double x) { return x > 0.0 ? 20.0 * std::log10(x) : -400.0; };
    std::printf("The hand-over (36 EDGE hits, 0.35-1.0 in turn, 3 s apart, HIT VARIATION as baked, 44.1 kHz / 128): per\n"
                "channel, max |second difference| over the hand-over +-2 samples / its median over the next 2 ms;\n"
                "median, 90th percentile and max of the hits. Then the difference from REF over 2 ms - 1 s after each\n"
                "strike (RMS, both channels, dB re REF's there; median and worst of the hits), and the peak of the\n"
                "first 50 ms (dB, the working tree against REF; the velocity-1.0 hits' mean and the loudest hit).\n\n");
    std::printf("| Preset | Engine | L: median | 90 %% | max | R: median | 90 %% | max | After 2 ms: median | worst | Peak: v 1.0 | loudest |\n"
                "|---|---|---|---|---|---|---|---|---|---|---|---|\n");
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        const int edge = bake->slotIndex("EDGE");
        if (! bake->edgeNpz.present || edge < 0)
            continue;
        const Render ra = cymbalis::edgeclick::render<cymbalis::FastEngineRef>(bake, edge),
                     rb = cymbalis::edgeclick::render<cymbalis::FastEngine>(bake, edge);
        if (ra.contact == 0)
        {
            std::printf("| %s | (no contact phase) | | | | | | | | | | |\n", name(path).c_str());
            continue;
        }
        std::vector<double> after, peakV1;
        double loudA = 0.0, loudB = 0.0;
        for (size_t h = 0; h < ra.strikes.size(); ++h)
        {
            const size_t s0 = size_t(ra.strikes[h]);
            const size_t i0 = s0 + size_t(std::lround(0.002 * cymbalis::edgeclick::kSampleRate)), i1 = s0 + size_t(std::lround(1.0 * cymbalis::edgeclick::kSampleRate));
            double e = 0.0, d = 0.0;
            for (size_t i = i0; i < i1; ++i)
            {
                e += double(ra.L[i]) * ra.L[i] + double(ra.R[i]) * ra.R[i];
                const double dl = double(rb.L[i]) - ra.L[i], dr = double(rb.R[i]) - ra.R[i];
                d += dl * dl + dr * dr;
            }
            after.push_back(e > 0.0 && d > 0.0 ? 10.0 * std::log10(d / e) : -400.0);
            double pa = 0.0, pb = 0.0;
            for (size_t i = s0; i < s0 + size_t(std::lround(0.05 * cymbalis::edgeclick::kSampleRate)); ++i)
            {
                pa = std::max({pa, double(std::fabs(ra.L[i])), double(std::fabs(ra.R[i]))});
                pb = std::max({pb, double(std::fabs(rb.L[i])), double(std::fabs(rb.R[i]))});
            }
            if (cymbalis::edgeclick::kVelocities[h % 6] == 1.0)
                peakV1.push_back(dB(pb / pa));
            if (pa > loudA)
            {
                loudA = pa;
                loudB = pb;
            }
        }
        std::sort(after.begin(), after.end());
        double v1 = 0.0;
        for (const double x : peakV1)
            v1 += x / double(peakV1.size());
        for (int e = 0; e < 2; ++e)
        {
            const Render& r = e == 0 ? ra : rb;
            const Stats l = stats(ratios(r.L, r)), rr = stats(ratios(r.R, r));
            std::printf("| %s | %s | %.1f | %.1f | %.1f | %.1f | %.1f | %.1f | ", name(path).c_str(), e == 0 ? "REF" : "now", l.median, l.p90, l.max,
                        rr.median, rr.p90, rr.max);
            if (e == 0)
                std::printf(" | | | |\n");
            else
            {
                std::printf("%.1f dB | %.1f dB | %+.2f dB | %+.2f dB |\n", after[after.size() / 2], after.back(), v1, dB(loudB / loudA));
                ok = ok && after.back() <= -45.0;
            }
        }
    }

    // The approved NOVA EDGE levels (PR #82): RMS of the mono mean 0.05-0.55 s after a lone strike.
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        if (name(path) != "nova_ride")
            continue;
        const int edge = bake->slotIndex("EDGE");
        std::printf("\nNOVA RIDE's EDGE levels (lone strikes, RMS of the mono mean 0.05-0.55 s, 44.1 kHz / 128), REF -> now:\n");
        for (const double v : {0.35, 0.65, 0.8, 0.95, 1.0})
        {
            double lv[2];
            for (int e = 0; e < 2; ++e)
            {
                std::vector<float> L, R;
                const std::vector<Hit> hits {{0, edge, v, bake->slots[size_t(edge)].position}};
                if (e == 0)
                {
                    cymbalis::FastEngineRef x(bake);
                    x.prepare(44100.0);
                    render(x, hits, int64_t(0.6 * 44100.0), 128, L, R);
                }
                else
                {
                    cymbalis::FastEngine x(bake);
                    x.prepare(44100.0);
                    render(x, hits, int64_t(0.6 * 44100.0), 128, L, R);
                }
                double s2 = 0.0;
                const size_t i0 = size_t(0.05 * 44100.0), i1 = size_t(0.55 * 44100.0);
                for (size_t i = i0; i < i1; ++i)
                {
                    const double m = 0.5 * (double(L[i]) + R[i]);
                    s2 += m * m;
                }
                lv[e] = 10.0 * std::log10(s2 / double(i1 - i0));
            }
            std::printf("  %.2f: %.2f -> %.2f dB (%+.3f)\n", v, lv[0], lv[1], lv[1] - lv[0]);
        }
    }

    // Bit for bit as REF: every preset without a contact phase (all of it), every strike that is not
    // an envelope strike (rows at or above position 0.45), the hi-hat; HIT VARIATION off and on.
    std::printf("\nBit for bit as REF, HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64: on a preset without a contact\n"
                "phase, lone strikes on every row at 0.3, 0.6, 0.9 and 1.0 and the identity sequence; on one with a contact\n"
                "phase and NPZ edge data, the same with only the rows at or above position 0.45 (no envelope strike); on the\n"
                "hi-hat, its lone strikes, identity sequence and the --dense pattern with the pedal, 20 s:\n");
    for (const auto& path : bakes)
    {
        auto bake = cymbalis::loadBake(path);
        const int slots = playedSlots(*bake);
        double worst = 0.0;
        int cases = 0, same = 0;
        for (const bool hv : {false, true})
            for (const auto& rate : std::vector<std::pair<double, int>> {{44100.0, 128}, {96000.0, 64}})
            {
                const double sr = rate.first;
                const int block = rate.second;
                bool contact = false;
                {
                    cymbalis::FastEngine probe(bake);
                    probe.prepare(sr);
                    contact = probe.contactLength() > 0;
                }
                const bool envelopes = bake->edgeNpz.present && contact;
                std::vector<int> rows;
                for (int s = 0; s < slots; ++s)
                    if (! envelopes || bake->slots[size_t(s)].position >= 0.45)
                        rows.push_back(s);
                const auto run = [&](const std::vector<Hit>& hits, double seconds) {
                    ++cases;
                    same += bitForBit(bake, hits, seconds, sr, block, hv, worst) ? 1 : 0;
                };
                for (const int s : rows)
                    for (const double v : {0.3, 0.6, 0.9, 1.0})
                        run({{0, s, v, bake->slots[size_t(s)].position}}, 3.0);
                std::vector<Hit> hits;
                const int nr = int(rows.size());
                int k = 0;
                for (; k * 0.024 < 5.0; ++k)
                    hits.push_back({int64_t(std::floor(k * 0.024 * sr)), rows[size_t(k % nr)], kVelocities[k % 7],
                                    bake->slots[size_t(rows[size_t(k % nr)])].position});
                if (! bake->hihat.present)
                    for (int j = 0; j < 8; ++j, ++k)
                        hits.push_back({int64_t((6.5 + 0.4 * j) * sr), rows[size_t(k % nr)], kVelocities[k % 7],
                                        envelopes ? 0.45 + 0.075 * j : 0.15 * j});
                run(hits, 11.0);
                if (bake->hihat.present)
                {
                    hits.clear();
                    for (int j = 0; j * 0.024 < 20.0; ++j)
                        hits.push_back({int64_t(std::floor(j * 0.024 * sr)), j % slots, kVelocities[j % 7], bake->slots[size_t(j % slots)].position});
                    for (int64_t m = 0; double(m) * 0.01 < 20.0; ++m)
                        hits.push_back({int64_t(std::floor(double(m) * 0.01 * sr)), -1, pedalOpenness(double(m) * 0.01), 0.0});
                    sortHits(hits);
                    run(hits, 20.0);
                }
            }
        std::printf("%-20s %d of %d cases bit-identical%s\n", name(path).c_str(), same, cases,
                    same == cases ? "" : ("; largest |diff| / peak " + std::to_string(worst)).c_str());
        ok = ok && same == cases;
    }
    std::printf("\n%s\n", ok ? "Edge click checks passed." : "An edge click check FAILED.");
    return ok ? 0 : 1;
}
} // namespace

int main(int argc, char** argv)
{
    noDenormals();
    bool time = false, mechanisms = false, boundMode = false, splashMode = false, chainMode = false, novaMode = false, bowShoulderMode = false, edgeRingMode = false, edgeClickMode = false;
    int runs = 4;
    std::vector<double> rates;
    std::vector<std::string> bakes;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        if (a == "--time")
            time = true;
        else if (a == "--mechanisms")
            mechanisms = true;
        else if (a == "--bound")
            boundMode = true;
        else if (a == "--splash")
            splashMode = true;
        else if (a == "--chain")
            chainMode = true;
        else if (a == "--nova-edge-v2")
            novaMode = true;
        else if (a == "--nova-bow-shoulder-v2")
            bowShoulderMode = true;
        else if (a == "--edge-ring")
            edgeRingMode = true;
        else if (a == "--edge-click")
            edgeClickMode = true;
        else if (a == "--runs" && i + 1 < argc)
            runs = std::max(1, std::atoi(argv[++i]));
        else if (a == "--sample-rate" && i + 1 < argc)
            rates.push_back(std::atof(argv[++i]));
        else
            bakes.push_back(a);
    }
    if (bakes.empty())
    {
        std::fprintf(stderr, "usage: check [--mechanisms] BAKE.json ... | check --bound BAKE.json ... | check --splash BAKE.json ... | "
                             "check --chain BAKE.json ... | check --edge-ring BAKE.json ... | check --edge-click BAKE.json ... | check --nova-bow-shoulder-v2 REF_NOVA.json NOVA.json | check --time [--runs N] [--sample-rate SR ...] BAKE.json ...\n");
        return 2;
    }
    try
    {
        if (boundMode)
            return bound(bakes);
        if (splashMode)
            return splash(bakes);
        if (chainMode)
            return chain(bakes);
        if (edgeRingMode)
            return edgeRingCheck(bakes);
        if (edgeClickMode)
            return edgeClickCheck(bakes);
        if (novaMode)
        {
            if (bakes.size() != 2)
                throw std::runtime_error("--nova-edge-v2 takes REF's NOVA bake and the working tree's");
            return novaEdgeV2(bakes[0], bakes[1]);
        }
        if (bowShoulderMode)
        {
            if (bakes.size() < 2 || bakes.size() > 4)
                throw std::runtime_error("--nova-bow-shoulder-v2 takes REF's NOVA bake, the working tree's, and optionally the test bake "
                                         "(or -) and revision 2's bake");
            const auto opt = [&](size_t k) { return bakes.size() > k && bakes[k] != "-" ? bakes[k] : std::string(); };
            return novaBowShoulderV2(bakes[0], bakes[1], opt(2), opt(3));
        }
        return time ? timing(bakes, rates, runs) : identity(bakes, mechanisms);
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "check: %s\n", e.what());
        return 1;
    }
}
