// cymbalis_bench — CPU cost of FastEngine, the plugin's real-time engine.
//
//   cymbalis_bench --bake BAKE.json [--sample-rate 48000 ...] [--seconds 60] [--block 256] [--chain] [--jingles] [--switches-off]
//                  [--hit-scatter IN] [--brightness-spread DBOCT] [--swell] [--choke]
//
// Plays every slot of the bake on a busy pattern: a strike every 1/8 s cycling through
// the slots at their default positions, velocities cycling 0.3 .. 1.0, plus a second,
// simultaneous strike on another slot every 0.5 s (10 strikes per second in all). It
// renders --seconds of audio in host-sized blocks, split at each strike as the plugin
// does, and reports the time spent in the engine as a percentage of one core
// (render time / audio time x 100). Denormals are flushed to zero, as in the plugin.
// It also reports the output's peak and fails if any sample is not finite. Nothing is
// written to disk. On the hi-hat the pedal moves as well (pedalOpenness, Dense.h): a CC every
// 10 ms, opening and closing every 1.5 s, so the choke runs and FOOT fires at every close.
// --doublets PCT sets DOUBLETS (docs/TUNING.md; live-engine decision 27) to PCT % on every slot of a bake
// with a doublets block and plays the bake with its twin lanes built (bakeWithTwins), as the plugin
// does once a value is above 0, so the twins' cost shows; without it every DOUBLETS stays at 0 %, as
// the bakes have it, and no twin lanes are built.
// --chain plays with the sizzle chain on (the six presets that have one; docs/PORT_MAP.md,
// "Sizzle chain"); without it the chain is off, as the plugin starts.
// --jingles plays with the jingle ring on (a part that has one: hihat.bake.json, primal_stack_china.bake.json,
// primal_stack_hats.bake.json; shared/cymbal/Jingles.h, live-engine decision 45); without it the ring is off.
// --choke plays with the CHOKE's hand moving (FastEngine::setChoke; docs/PORT_MAP.md, "CHOKE"; live-engine
// decision 46): a CC every 10 ms, from 0 up to 127 and back every 2 s, so every component is damped again at
// every control point it moves. The bake must have a choke (every part but the hi-hats').
// --switches-off plays with FIXED PHASES and SPACED STEREO off (the old behaviour; docs/TUNING.md): the bake's
// tuning with both switches off, as the TUNING page turns them off; without it they are the bake's (on by default
// since 2026-12-08, docs/PORT_MAP.md, live-engine decision 36).
// --hit-scatter IN and --brightness-spread DBOCT play with HIT VARIATION on and its STICK SCATTER (in) and
// BRIGHTNESS SPREAD (dB per octave) at these values (docs/TUNING.md, "Hit variation"; live-engine decision 37),
// the rest of the bake's tuning as it is; either one alone turns HIT VARIATION on with the other at the bake's.
// --swell plays every strike with BLEND POSITION 2 at 1 (FastEngine::strike(..., swell); docs/TUNING.md, "EDGE SWELL";
// live-engine decision 43): the bow articulations with EDGE SWELL's values hand over to the edge, the others play as
// without it. The bake must have one such articulation; the strikes column gives the hand-overs that joined.
//
//   cymbalis_bench --dense --bake BAKE.json [--bake ...] [options]
//
// Dense playing instead: a strike every 24 ms, block times and strike() times (Dense.cpp).
//
//   cymbalis_bench --stack DIR [--preset ID] [--sample-rate SR ...] [--block N ...] [--seconds S] [--no-noise] [--velocity V]
//
// A preset made of parts from its part bakes in DIR (20" 13" 9" PRIMAL STACK unless --preset names another,
// chime_stack_9_6, chime_stack_10_7 or china_stack_18_14): per part and for the whole preset, on a dense pattern at 100 BPM
// (Stack.cpp).
//
//   cymbalis_bench --kit [options]
//
// Several cymbals together through the engine pool, on one thread and on several (Kit.cpp;
// not in cymbalis_bench_profile).
#include "Bake.h"
#include "Dense.h"
#include "FastEngine.h"
#include "Jingles.h"
#include "Stack.h"
#if CYMBALIS_BENCH_KIT
#include "Kit.h"
#endif

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
#endif

namespace
{
// Flush denormals to zero, as the plugin does (juce::ScopedNoDenormals in processBlock).
void noDenormals()
{
#if defined(__x86_64__) || defined(_M_X64)
    _mm_setcsr(_mm_getcsr() | 0x8040); // FTZ | DAZ
#elif defined(__aarch64__)
    uint64_t fpcr;
    asm volatile("mrs %0, fpcr" : "=r"(fpcr));
    asm volatile("msr fpcr, %0" : : "r"(fpcr | (uint64_t(1) << 24))); // FZ
#endif
}
} // namespace

int main(int argc, char** argv)
{
    noDenormals();
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
#if CYMBALIS_BENCH_KIT
        const bool kit = a == "--kit";
#else
        const bool kit = false;
        if (a == "--kit")
        {
            std::fprintf(stderr, "cymbalis_bench: --kit is not in this build (cymbalis_bench has it)\n");
            return 2;
        }
#endif
        if (a == "--stack")
        {
            try
            {
                return runStack(argc, argv);
            }
            catch (const std::exception& e)
            {
                std::fprintf(stderr, "cymbalis_bench: %s\n", e.what());
                return 1;
            }
        }
        if (a == "--dense" || kit)
        {
            try
            {
#if CYMBALIS_BENCH_KIT
                if (kit)
                    return runKit(argc, argv);
#endif
                return runDense(argc, argv);
            }
            catch (const std::exception& e)
            {
                std::fprintf(stderr, "cymbalis_bench: %s\n", e.what());
                return 1;
            }
        }
    }
    std::string bakePath;
    std::vector<double> rates;
    double seconds = 60.0, doubletsPct = -1.0, scatterIn = -1.0, brightSpread = -1.0;
    int block = 256;
    bool chain = false, switchesOff = false, swell = false, jingles = false, choke = false;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("missing value for " + a);
            return argv[++i];
        };
        if (a == "--bake") bakePath = next();
        else if (a == "--sample-rate") rates.push_back(std::stod(next()));
        else if (a == "--seconds") seconds = std::stod(next());
        else if (a == "--block") block = std::stoi(next());
        else if (a == "--doublets") doubletsPct = std::stod(next());
        else if (a == "--chain") chain = true;
        else if (a == "--jingles") jingles = true;
        else if (a == "--switches-off") switchesOff = true;
        else if (a == "--hit-scatter") scatterIn = std::stod(next());
        else if (a == "--brightness-spread") brightSpread = std::stod(next());
        else if (a == "--swell") swell = true;
        else if (a == "--choke") choke = true;
        else
        {
            std::fprintf(stderr, "usage: cymbalis_bench --bake BAKE.json [--sample-rate SR ...] [--seconds S] [--block N] "
                                 "[--doublets PCT] [--chain] [--jingles] [--switches-off] [--hit-scatter IN] [--brightness-spread DBOCT] "
                                 "[--swell] [--choke]\n");
            return 2;
        }
    }
    if (bakePath.empty()) return 2;
    if (rates.empty()) rates = {44100.0, 48000.0, 88200.0, 96000.0};

    try
    {
        std::shared_ptr<const cymbalis::BakeData> bake = cymbalis::loadBake(bakePath);
        if (chain && !bake->chain.present)
            throw std::runtime_error(bakePath + " has no sizzle chain (--chain)");
        if (chain)
            std::printf("The sizzle chain on.\n\n");
        if (choke)
            std::printf("The CHOKE's hand moving: CC 0 to 127 and back every 2 s, a step every 10 ms.\n\n");
        if (jingles)
        {
            // The part's jingle ring, as the preset library gives it (shared/cymbal/Jingles.h), on.
            const auto slash = bakePath.find_last_of("/\\");
            const auto spec = cymbalis::jingleSpecForBake(bakePath.substr(slash == std::string::npos ? 0 : slash + 1).c_str());
            if (! spec.present)
                throw std::runtime_error(bakePath + " has no jingle ring (--jingles)");
            auto b = std::make_shared<cymbalis::BakeData>(*bake);
            b->jingle = spec;
            bake = b;
            std::printf("The jingle ring on.\n\n");
        }
        if (swell)
        {
            std::string rows;
            for (size_t s = 0; s < bake->slots.size(); ++s)
                if (cymbalis::swellHasTables(*bake, s) && bake->slots[s].articulation.swellAmountPct > 0.0)
                    rows += (rows.empty() ? "" : ", ") + bake->slots[s].name;
            if (rows.empty())
                throw std::runtime_error(bakePath + " has no articulation with EDGE SWELL (--swell)");
            std::printf("EDGE SWELL on: BLEND POSITION 2 at 1 on every strike; %s hand over to the edge.\n\n", rows.c_str());
        }
        if (switchesOff)
        {
            auto b = std::make_shared<cymbalis::BakeData>(*bake);
            b->tuning.cymbal.fixedPhases = false;
            b->tuning.cymbal.spacedStereo = false;
            bake = b;
            std::printf("FIXED PHASES and SPACED STEREO off (the old behaviour).\n\n");
        }
        if (scatterIn >= 0.0 || brightSpread >= 0.0)
        {
            auto b = std::make_shared<cymbalis::BakeData>(*bake);
            auto& c = b->tuning.cymbal;
            c.hitVariation = true;
            if (scatterIn >= 0.0)
                c.hitScatterIn = scatterIn;
            if (brightSpread >= 0.0)
                c.hitBrightnessSpreadDb = brightSpread;
            if (! (c.hitScatterIn <= cymbalis::kHitScatterMax) || ! (c.hitBrightnessSpreadDb <= cymbalis::kHitBrightnessSpreadMax))
                throw std::runtime_error("--hit-scatter: IN is 0 .. 2; --brightness-spread: DBOCT is 0 .. 2");
            bake = b;
            std::printf("HIT VARIATION on: STICK SCATTER %.2f in, PLATE THICKNESS %.2f mm, BRIGHTNESS SPREAD %.2f dB/oct.\n\n",
                        c.hitScatterIn, c.plateThicknessMm, c.hitBrightnessSpreadDb);
        }
        if (doubletsPct >= 0.0)
        {
            if (! (doubletsPct <= 200.0))
                throw std::runtime_error("--doublets: PCT is 0 .. 200");
            auto b = std::make_shared<cymbalis::BakeData>(*bake);
            if (! cymbalis::doubletsApply(*b, 0))
                throw std::runtime_error("--doublets: the bake has no doublets block");
            for (size_t s = 0; s < b->slots.size(); ++s)
            {
                b->slots[s].articulation.doubletsPct = doubletsPct;
                if (s < b->tuning.articulations.size())
                    b->tuning.articulations[s].doubletsPct = doubletsPct;
            }
            bake = cymbalis::doubletsOn(*b, b->tuning) ? cymbalis::bakeWithTwins(*b) : std::shared_ptr<const cymbalis::BakeData>(b);
            std::printf("DOUBLETS %.0f %% on every slot: %d modes (%d twin lanes)\n\n", doubletsPct, bake->numModes,
                        bake->numModes - bake->numBaseModes);
        }
        const int slots = static_cast<int>(bake->slots.size());
        std::printf("| Sample rate | Control block | Host block | Strikes | CPU (%% of one core) | Mean strike (us) | "
                    "Block p99 (us) | Worst block (us) | Block budget (us) | Peak |\n");
        std::printf("|---|---|---|---|---|---|---|---|---|---|\n");
        bool allFinite = true;
        for (const double sr : rates)
        {
            cymbalis::FastEngine engine(bake);
            engine.prepare(sr);
            engine.setChain(chain);
            engine.setJingles(jingles);
            const int64_t total = static_cast<int64_t>(seconds * sr);
            if (choke && ! engine.hasChoke())
                throw std::runtime_error(bakePath + " has no choke (--choke)");
            struct Hit { int64_t sample; int slot; double velocity; }; // slot -1: the pedal at `velocity`; -2: the choke's CC
            std::vector<Hit> hits;
            const double vel[] = {0.3, 0.45, 0.6, 0.75, 0.9, 1.0, 0.5};
            int k = 0;
            for (double t = 0.0; t < seconds; t += 0.125, ++k)
            {
                const int64_t s = static_cast<int64_t>(t * sr);
                hits.push_back({s, k % slots, vel[k % 7]});
                if (k % 4 == 0) hits.push_back({s, (k / 4 + 2) % slots, vel[(k + 3) % 7]});
            }
            if (engine.isHiHat())
            {
                for (int64_t m = 0; m * kPedalStepS < seconds; ++m)
                    hits.push_back({static_cast<int64_t>(double(m) * kPedalStepS * sr), -1, pedalOpenness(double(m) * kPedalStepS)});
                std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.sample < b.sample; });
            }
            if (choke)
            {
                for (int64_t m = 0; double(m) * 0.01 < seconds; ++m)
                {
                    const int phase = int(m % 200); // 2 s: 100 steps up, 100 down
                    const int cc = int(std::lround(127.0 * (phase < 100 ? phase : 200 - phase) / 100.0));
                    hits.push_back({static_cast<int64_t>(double(m) * 0.01 * sr), -2, double(cc)});
                }
                std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.sample < b.sample; });
            }
            size_t strikes = 0;
            for (const auto& x : hits)
                strikes += x.slot >= 0 ? 1 : 0;
            std::vector<float> L(static_cast<size_t>(block)), R(static_cast<size_t>(block));
            size_t h = 0;
            double engineSeconds = 0.0, strikeSeconds = 0.0, worstBlock = 0.0;
            float peak = 0.0f;
            bool finite = true;
            std::vector<double> blockTimes;
            blockTimes.reserve(static_cast<size_t>(total / block + 1));
            using clock = std::chrono::steady_clock;
            for (int64_t start = 0; start < total; start += block)
            {
                const int n = static_cast<int>(std::min<int64_t>(block, total - start));
                const auto b0 = clock::now();
                int pos = 0;
                for (; h < hits.size() && hits[h].sample < start + n; ++h)
                {
                    const int at = static_cast<int>(hits[h].sample - start);
                    if (at > pos)
                    {
                        engine.process(L.data() + pos, R.data() + pos, at - pos);
                        pos = at;
                    }
                    if (hits[h].slot == -2)
                    {
                        engine.setChoke(static_cast<int>(hits[h].velocity));
                        continue;
                    }
                    if (hits[h].slot < 0)
                    {
                        engine.setPedal(hits[h].velocity);
                        continue;
                    }
                    const auto s0 = clock::now();
                    if (swell)
                        engine.strike(hits[h].slot, hits[h].velocity, bake->slots[size_t(hits[h].slot)].position, 1.0);
                    else
                        engine.strike(hits[h].slot, hits[h].velocity, bake->slots[size_t(hits[h].slot)].position);
                    strikeSeconds += std::chrono::duration<double>(clock::now() - s0).count();
                }
                if (pos < n) engine.process(L.data() + pos, R.data() + pos, n - pos);
                const double dt = std::chrono::duration<double>(clock::now() - b0).count();
                engineSeconds += dt;
                worstBlock = std::max(worstBlock, dt);
                blockTimes.push_back(dt);
                for (int i = 0; i < n; ++i)
                {
                    finite = finite && std::isfinite(L[size_t(i)]) && std::isfinite(R[size_t(i)]);
                    peak = std::max({peak, std::fabs(L[size_t(i)]), std::fabs(R[size_t(i)])});
                }
            }
            std::sort(blockTimes.begin(), blockTimes.end());
            const double p99 = blockTimes[std::min(blockTimes.size() - 1, blockTimes.size() * 99 / 100)];
            const double audio = static_cast<double>(total) / sr;
            const std::string strikeText =
                std::to_string(strikes) + (engine.isHiHat() ? " + " + std::to_string(engine.footStrikes()) + " FOOT + " +
                                                 std::to_string(engine.splashStrikes()) + " SPLASH" : std::string())
                + (swell ? " (" + std::to_string(engine.swellJoins()) + " swells)" : std::string());
            std::printf("| %.0f Hz | %d | %d | %s | %.2f %% | %.0f | %.0f | %.0f | %.0f | %s |\n", sr,
                        engine.controlBlock(), block, strikeText.c_str(), 100.0 * engineSeconds / audio,
                        1e6 * strikeSeconds / double(strikes), 1e6 * p99, 1e6 * worstBlock, 1e6 * block / sr,
                        finite ? std::to_string(peak).c_str() : "NOT FINITE");
            allFinite = allFinite && finite;
        }
        if (!allFinite)
        {
            std::fprintf(stderr, "cymbalis_bench: the engine produced a sample that is not finite\n");
            return 1;
        }
        return 0;
    }
    catch (const std::exception& e)
    {
        std::fprintf(stderr, "cymbalis_bench: %s\n", e.what());
        return 1;
    }
}
