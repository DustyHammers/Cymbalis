// cymbalis_edgering — an EDGE strike's ring is not cut by the next strike (docs/PORT_MAP.md,
// live-engine decision "An envelope strike keeps its ring when another strike follows"), in
// memory, with the plugin's engine (FastEngine). CI runs it on every build.
//
//   cymbalis_edgering BAKE.json ...
//
// On every bake with NPZ edge data: EDGE at 0.8 alone, against EDGE at 0.8 followed 0.8 s later
// by BOW, and by BELL (STINE: CENTER), at velocity 1e-6 (EdgeRing.h), at 48 kHz in 128-sample
// blocks; and the same with the second strike 1 ms later, off the control grid. Per case the
// edge's level change in seven bands over 0.05-2 s after the second strike, and the difference
// over the 4 ms after it. It fails if a band above the silence floor (below) falls by more than
// 1 dB or the difference is above -30 dB re the edge alone. Bakes without NPZ edge data (the
// hi-hat) are named and skipped, and so is a part's bake whose EDGE no row of its preset plays
// (kEdgeNotPlayed: 18" 14" CHINA STACK's bell, whose rows play its BELL and BELL_SHOULDER; the
// instrument test checks that no row strikes its EDGE). Exit status 1 if a case fails.
//
// The check is about the envelope ring (the decision above), so it holds the cymbal-wide wander
// scale: every strike sets it to 1 + velocity x edge fraction x edge_wander_depth (and the rate
// scale likewise; FastEngine::strike, Python lines 1114-1125), so on a preset with an edge wander
// depth the near-silent second strike would take the edge's extra wander away at once, by design
// of that rule, not of the ring. Each bake is played with edge_wander_depth and edge_wander_rate 0
// (docs/PORT_MAP.md, live-engine decision 29, "With the edge wander depth").
//
// For the same reason it holds the cymbal-wide LF and MF scales (decision 6): any second strike,
// even at 1e-6, lets the strike before it into their accumulators, which raises the whole cymbal's
// ring below 6 kHz by 1-3 dB over their 20 ms smoothing (decision 24, "The rise at any second
// strike", the owner's call); on 20" 13" 9" PRIMAL STACK's HATS parts that ramp alone made the
// 4 ms difference -29.9 dB. Each bake is played with lf_sens_depth and mf_sens_depth 0.
//
// A band is judged only above the silence floor: 140 dB below the louder of the two slots' full
// hits (fullHitPeak), the engine's silence rule (docs/PORT_MAP.md, "One silence rule: 140 dB below
// a full hit"), which may drop any mode below it at any strike, by the threshold of the slot
// struck last. A band whose level, the edge alone over the stretch's first 0.1 s, is under the
// floor (its mean square under floor^2 / 2: every mode in it below the floor) holds only modes
// that rule may drop; its change is printed in parentheses and not judged. On 20" 13" 9" PRIMAL
// STACK's HATS parts the 12-22 kHz band is under it, 176-216 dB below a full hit
// (docs/PORT_MAP.md, "PRIMAL STACK", Checks 8).

#include "Bake.h"
#include "EdgeRing.h"
#include "FastEngine.h"

#include <algorithm>
#include <cstdio>
#include <exception>
#include <memory>
#include <string>
#include <vector>

namespace
{
constexpr double kBandLimitDb = -1.0;
constexpr double kDipLimitDb = -30.0;
constexpr double kSilenceFloorDb = 140.0; // below a full hit (the engine's silence rule)

std::string nameOf(const std::string& path)
{
    std::string s = path.substr(path.find_last_of('/') + 1);
    return s.substr(0, s.find('.'));
}
} // namespace

// Parts' bakes whose EDGE entry no row plays: their EDGE ring is never heard, so not judged.
// 18" 14" CHINA STACK's bell (2026-12-28): a delta of 22" SWISH by the china rule, its EDGE kept from
// the rule's output; the stack's EDGE row plays the two chinas. Off the control grid its 12-22 kHz
// band fell 2.3 dB (the frame restart rounding, PR #137's subject; 18" CHINA LOW 0.8 dB).
const char* const kEdgeNotPlayed[] = { "china_stack_18_14_bell" };

int main(int argc, char** argv)
{
    using namespace cymbalis::edgering;
    if (argc < 2)
    {
        std::fprintf(stderr, "usage: cymbalis_edgering BAKE.json ...\n");
        return 2;
    }
    bool ok = true;
    int cases = 0, unjudged = 0;
    std::printf("| Preset | Second strike | After | ");
    for (int b = 0; b < kBands; ++b)
        std::printf("%s | ", kBandNames[b]);
    std::printf("Dip (4 ms) | |\n|---|---|---|");
    for (int b = 0; b <= kBands + 1; ++b)
        std::printf("---|");
    std::printf("\n");
    for (int i = 1; i < argc; ++i)
    {
        std::shared_ptr<const cymbalis::BakeData> bake;
        try
        {
            bake = cymbalis::loadBake(argv[i]);
        }
        catch (const std::exception& e)
        {
            std::fprintf(stderr, "cymbalis_edgering: %s: %s\n", argv[i], e.what());
            return 2;
        }
        // The cymbal-wide wander scale held at 1 (above).
        {
            auto held = std::make_shared<cymbalis::BakeData>(*bake);
            held->params.edgeWanderDepth = held->params.edgeWanderRate = 0.0;
            held->tuning.cymbal.edgeWanderDepth = held->tuning.cymbal.edgeWanderRate = 0.0;
            held->params.lfDepth = held->params.mfDepth = 0.0; // the LF and MF scales held at 1 (above)
            held->tuning.cymbal.lfDepth = held->tuning.cymbal.mfDepth = 0.0;
            bake = held;
        }
        if (std::find_if(std::begin(kEdgeNotPlayed), std::end(kEdgeNotPlayed),
                         [&](const char* n) { return nameOf(argv[i]) == n; }) != std::end(kEdgeNotPlayed))
        {
            std::printf("| %s | (EDGE played by no row of its preset: skipped) | | | | | | | | | | |\n", nameOf(argv[i]).c_str());
            continue;
        }
        const int edge = bake->slotIndex("EDGE");
        if (! bake->edgeNpz.present || edge < 0)
        {
            std::printf("| %s | (no NPZ edge data: skipped) | | | | | | | | | | |\n", nameOf(argv[i]).c_str());
            continue;
        }
        // EDGE first, then every slot with envelope data of its own (decision 25: NOVA RIDE's BOW2)
        // first, followed by BOW, BELL, BELL2, EDGE and itself.
        std::vector<std::pair<int, std::vector<std::string>>> runs { { edge, { "BOW", "BELL", "CENTER" } } };
        std::vector<double> fullPeak(bake->slots.size(), -1.0); // each slot's full hit peak, as needed
        auto peakOf = [&](int k) {
            if (fullPeak[size_t(k)] < 0.0)
                fullPeak[size_t(k)] = fullHitPeak<cymbalis::FastEngine>(bake, k);
            return fullPeak[size_t(k)];
        };
        for (int k = 0; k < int(bake->slots.size()); ++k)
            if (bake->slots[size_t(k)].envelopeNpz.present)
                runs.push_back({ k, { "BOW", "BELL", "BELL2", "EDGE", bake->slots[size_t(k)].name } });
        for (const auto& [first, seconds] : runs)
        for (const std::string& second : seconds)
        {
            const int s = bake->slotIndex(second);
            if (s < 0)
                continue;
            const std::string label = first == edge ? nameOf(argv[i]) : nameOf(argv[i]) + " " + bake->slots[size_t(first)].name + " first";
            for (const double after : { 0.8, 0.801 })
            {
                const Result r = measure<cymbalis::FastEngine>(bake, first, s, after);
                const double floorDb = 20.0 * std::log10(std::max(peakOf(first), peakOf(s))) - kSilenceFloorDb;
                bool pass = r.dipDb <= kDipLimitDb;
                std::printf("| %s | %s | %.3f s | ", label.c_str(), second.c_str(), after);
                for (int b = 0; b < kBands; ++b)
                {
                    if (r.aloneStartDb[b] + 10.0 * std::log10(2.0) < floorDb)
                    {
                        std::printf("(%+.1f) | ", r.band[b]); // under the silence floor: not judged
                        ++unjudged;
                        continue;
                    }
                    std::printf("%+.1f | ", r.band[b]);
                    pass = pass && r.band[b] >= kBandLimitDb;
                }
                std::printf("%.1f dB | %s |\n", r.dipDb, pass ? "ok" : "FAILED");
                ok = ok && pass;
                ++cases;
            }
        }
    }
    std::printf("\nThe edge's level change (dB) 0.05-2 s after the second strike (none may fall by more than 1 dB) and "
                "the difference over the 4 ms after it (dB re the edge alone; at most -30 dB); the wander, LF and MF "
                "scales held at 1. In parentheses (%d): a band under the silence floor, 140 dB below the louder slot's "
                "full hit, over the stretch's first 0.1 s, whose modes the silence rule may drop at any strike; not "
                "judged.\n%d cases: %s\n",
                unjudged, cases, ok ? "all passed" : "a case FAILED");
    return ok ? 0 : 1;
}
