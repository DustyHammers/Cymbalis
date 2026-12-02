// cymbalis_bench --bloom: the cost of SHARED BLOOM (the tuning switch edge_shared_bloom;
// docs/TUNING.md, "Shared bloom"; docs/PORT_MAP.md, live-engine decision 28).
//
//   cymbalis_bench --bloom --bake BAKE.json [--bake ...] [--sample-rate SR ...] [--block N] [--doublets PCT]
//
// Each cymbal with edge envelope data (not the hi-hat) plays four edge patterns, each followed by
// 8 s of ring, with the switch off and on (the bake's tuning block with edge_shared_bloom set):
//   ride40        40 EDGE hits 0.25 s apart, velocities 0.55 / 0.7 in turn
//   roll32        32 EDGE hits 60 ms apart, velocity 0.5 rising to 0.7
//   ride60        60 EDGE hits 0.2 s apart, velocities 0.55 / 0.7 in turn
//   edge_bowride  one EDGE hit at 1.0, then 40 BOW hits 0.25 s apart (0.55 / 0.7), from 0.5 s on
// rendered in host blocks split at each strike, as in the plugin. It reports the real-time factor
// (audio time / engine time) off and on, the merges and the forced merges of two joined strikes
// (rule 9), the worst host block off and on, and the worst block with a merge in it. The profile
// build (cymbalis_bench_profile) also times the merges themselves (EngineProfile.h). It fails if
// a sample is not finite or if ride40 never merges with the switch on; never on timing. With
// --doublets PCT, a bake with a doublets block plays with DOUBLETS at PCT % on every slot and its
// twin lanes built (bakeWithTwins), as the plugin builds it; bakes without one as they are.
#include "Bake.h"
#include "FastEngine.h"
#if CYMBALIS_ENGINE_PROFILE
#include "EngineProfile.h"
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

namespace
{
struct Hit
{
    double t;
    int slot;
    double velocity, position;
};

struct Pattern
{
    const char* name;
    std::vector<Hit> hits;
    double end;
};

std::vector<Pattern> patterns(const cymbalis::BakeData& b)
{
    const int edge = b.slotIndex("EDGE"), bow = b.slotIndex("BOW");
    if (edge < 0 || bow < 0) throw std::runtime_error(b.path + ": no EDGE or BOW slot");
    std::vector<Pattern> out;
    auto add = [&](const char* name, std::vector<Hit> hits) {
        const double end = hits.back().t + 8.0;
        out.push_back({name, std::move(hits), end});
    };
    std::vector<Hit> h;
    for (int i = 0; i < 40; ++i) h.push_back({0.3 + 0.25 * i, edge, i % 2 == 0 ? 0.55 : 0.7, 0.0});
    add("ride40", h);
    h.clear();
    for (int i = 0; i < 32; ++i) h.push_back({0.3 + 0.06 * i, edge, 0.5 + 0.2 * i / 31.0, 0.0});
    add("roll32", h);
    h.clear();
    for (int i = 0; i < 60; ++i) h.push_back({0.3 + 0.2 * i, edge, i % 2 == 0 ? 0.55 : 0.7, 0.0});
    add("ride60", h);
    h.clear();
    h.push_back({0.3, edge, 1.0, 0.0});
    for (int i = 0; i < 40; ++i) h.push_back({0.8 + 0.25 * i, bow, i % 2 == 0 ? 0.55 : 0.7, 0.5});
    add("edge_bowride", h);
    return out;
}

struct Run
{
    double engineSeconds = 0.0, worstBlock = 0.0, worstMergeBlock = 0.0;
    uint64_t merges = 0, pairMerges = 0;
    bool finite = true;
#if CYMBALIS_ENGINE_PROFILE
    cymbalis::profile::Totals prof;
#endif
};

Run render(const std::shared_ptr<const cymbalis::BakeData>& bake, const Pattern& p, double sr, int block)
{
    cymbalis::FastEngine engine(bake);
    engine.prepare(sr);
    const int64_t total = static_cast<int64_t>(p.end * sr);
    std::vector<float> L(static_cast<size_t>(block)), R(static_cast<size_t>(block));
    Run r;
    size_t h = 0;
    using clock = std::chrono::steady_clock;
#if CYMBALIS_ENGINE_PROFILE
    cymbalis::profile::totals = {};
#endif
    for (int64_t start = 0; start < total; start += block)
    {
        const int n = static_cast<int>(std::min<int64_t>(block, total - start));
        const uint64_t m0 = engine.bloomMerges();
        const auto b0 = clock::now();
        int pos = 0;
        for (; h < p.hits.size() && static_cast<int64_t>(std::llround(p.hits[h].t * sr)) < start + n; ++h)
        {
            const int at = static_cast<int>(std::llround(p.hits[h].t * sr) - start);
            if (at > pos)
            {
                engine.process(L.data() + pos, R.data() + pos, at - pos);
                pos = at;
            }
            engine.strike(p.hits[h].slot, p.hits[h].velocity, p.hits[h].position);
        }
        if (pos < n) engine.process(L.data() + pos, R.data() + pos, n - pos);
        const double dt = std::chrono::duration<double>(clock::now() - b0).count();
        r.engineSeconds += dt;
        r.worstBlock = std::max(r.worstBlock, dt);
        if (engine.bloomMerges() != m0) r.worstMergeBlock = std::max(r.worstMergeBlock, dt);
        for (int i = 0; i < n; ++i)
            r.finite = r.finite && std::isfinite(L[size_t(i)]) && std::isfinite(R[size_t(i)]);
    }
#if CYMBALIS_ENGINE_PROFILE
    r.prof = cymbalis::profile::totals;
#endif
    r.merges = engine.bloomMerges();
    r.pairMerges = engine.bloomPairMerges();
    return r;
}
} // namespace

int runBloom(int argc, char** argv)
{
    std::vector<std::string> bakes;
    std::vector<double> rates;
    int block = 64;
    double doubletsPct = -1.0;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("missing value for " + a);
            return argv[++i];
        };
        if (a == "--bloom") continue;
        if (a == "--bake") bakes.push_back(next());
        else if (a == "--sample-rate") rates.push_back(std::stod(next()));
        else if (a == "--block") block = std::stoi(next());
        else if (a == "--doublets") doubletsPct = std::stod(next());
        else
        {
            std::fprintf(stderr, "usage: cymbalis_bench --bloom --bake BAKE.json [--bake ...] [--sample-rate SR ...] [--block N] [--doublets PCT]\n");
            return 2;
        }
    }
    if (bakes.empty() || block < 1) return 2;
    if (rates.empty()) rates = {44100.0, 96000.0};
    bool ok = true;
    for (const auto& path : bakes)
    {
        std::shared_ptr<const cymbalis::BakeData> off = cymbalis::loadBake(path);
        bool twins = false;
        if (doubletsPct > 0.0 && cymbalis::doubletsApply(*off, 0))
        {
            auto d = std::make_shared<cymbalis::BakeData>(*off);
            for (size_t s = 0; s < d->slots.size(); ++s)
            {
                d->slots[s].articulation.doubletsPct = doubletsPct;
                if (s < d->tuning.articulations.size())
                    d->tuning.articulations[s].doubletsPct = doubletsPct;
            }
            off = cymbalis::bakeWithTwins(*d);
            twins = true;
        }
        std::string name = path.substr(path.find_last_of('/') + 1);
        name = name.substr(0, name.find('.'));
        auto onData = std::make_shared<cymbalis::BakeData>(*off);
        onData->tuning.cymbal.edgeSharedBloom = true;
        const std::shared_ptr<const cymbalis::BakeData> on = onData;
        std::printf("#### %s, SHARED BLOOM off and on%s\n\n", name.c_str(),
                    twins ? (", DOUBLETS " + std::to_string(int(doubletsPct)) + " % (" + std::to_string(off->numModes - off->numBaseModes) + " twin lanes)").c_str() : "");
        if (! cymbalis::FastEngine(off).hasSharedBloom())
        {
            std::printf("No edge envelope data (or the hi-hat): no shared bloom.\n\n");
            continue;
        }
        std::printf("| Sample rate | Host block | Pattern | Strikes | Merges | Forced pair merges | Real time off | Real time on | "
                    "Worst block off (us) | Worst block on (us) | Worst block with a merge (us) | Block budget (us) |"
#if CYMBALIS_ENGINE_PROFILE
                    " Merge mean (us) | Merge worst (us) | Pair merge worst (us) | Strike scheduling worst (us) |"
#endif
                    "\n|---|---|---|---|---|---|---|---|---|---|---|---|"
#if CYMBALIS_ENGINE_PROFILE
                    "---|---|---|---|"
#endif
                    "\n");
        for (const double sr : rates)
            for (const auto& p : patterns(*off))
            {
                const Run a = render(off, p, sr, block);
                const Run b = render(on, p, sr, block);
                ok = ok && a.finite && b.finite;
                if (std::string(p.name) == "ride40" && b.merges == 0)
                {
                    std::fprintf(stderr, "cymbalis_bench: %s ride40 at %.0f Hz never merged with SHARED BLOOM on\n", name.c_str(), sr);
                    ok = false;
                }
                std::printf("| %.0f Hz | %d | %s | %zu | %llu | %llu | %.1fx | %.1fx | %.0f | %.0f | %.0f | %.0f |", sr, block, p.name,
                            p.hits.size(), static_cast<unsigned long long>(b.merges), static_cast<unsigned long long>(b.pairMerges),
                            p.end / a.engineSeconds, p.end / b.engineSeconds, 1e6 * a.worstBlock, 1e6 * b.worstBlock,
                            1e6 * b.worstMergeBlock, 1e6 * block / sr);
#if CYMBALIS_ENGINE_PROFILE
                namespace pf = cymbalis::profile;
                const auto& t = b.prof;
                const auto mean = [&](int part) { return t.calls[part] ? 1e-3 * double(t.ns[part]) / double(t.calls[part]) : 0.0; };
                std::printf(" %.0f | %.0f | %.0f | %.1f |", mean(pf::bloomMerge), 1e-3 * double(t.maxNs[pf::bloomMerge]),
                            1e-3 * double(t.maxNs[pf::bloomPair]), 1e-3 * double(t.maxNs[pf::bloomStrike]));
#endif
                std::printf("%s\n", a.finite && b.finite ? "" : " NOT FINITE");
            }
        std::printf("\n");
    }
#if CYMBALIS_ENGINE_PROFILE
    std::printf("Profile build: the part timers add their own cost, so its real-time factors are lower than "
                "cymbalis_bench's.\n");
#endif
    if (! ok) std::fprintf(stderr, "cymbalis_bench --bloom: failed\n");
    return ok ? 0 : 1;
}
