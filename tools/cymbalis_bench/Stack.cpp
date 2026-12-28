// cymbalis_bench --stack (Stack.h): the CPU cost of a preset made of parts, 20" 13" 9" PRIMAL STACK, a CHIME STACK or
// 18" 14" CHINA STACK (docs/PORT_MAP.md, "PRIMAL STACK", "CHIME STACKS" and "18\" 14\" CHINA STACK"), per part and for
// the whole preset, on a dense pattern.

#include "Stack.h"

#include "Bake.h"
#include "FastEngine.h"
#include "SlotTable.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <map>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace
{
struct Hit
{
    int64_t sample;
    int part, slot;
    double velocity, position;
};
} // namespace

int runStack(int argc, char** argv)
{
    std::string dir, presetId = "primal_stack";
    std::vector<double> rates;
    std::vector<int> blocks;
    double seconds = 60.0;
    bool noNoise = false;
    double fixedVelocity = -1.0;
    for (int i = 1; i < argc; ++i)
    {
        const std::string a = argv[i];
        auto next = [&]() -> std::string {
            if (i + 1 >= argc) throw std::runtime_error("missing value for " + a);
            return argv[++i];
        };
        if (a == "--stack") dir = next();
        else if (a == "--preset") presetId = next();
        else if (a == "--sample-rate") rates.push_back(std::stod(next()));
        else if (a == "--block") blocks.push_back(std::stoi(next()));
        else if (a == "--seconds") seconds = std::stod(next());
        else if (a == "--no-noise") noNoise = true;
        else if (a == "--velocity") fixedVelocity = std::stod(next());
        else
        {
            std::fprintf(stderr, "usage: cymbalis_bench --stack DIR [--preset ID] [--sample-rate SR ...] [--block N ...] [--seconds S] [--no-noise] [--velocity V]\n");
            return 2;
        }
    }
    if (dir.empty() || fixedVelocity > 1.0) return 2;
    if (rates.empty()) rates = {44100.0, 48000.0, 96000.0};
    if (blocks.empty()) blocks = {256};

    // The preset, made of parts (shared/cymbal/SlotTable.h).
    int preset = -1;
    for (int k = 0; k < cymbalis::kNumPresets; ++k)
        if (presetId == cymbalis::kPresets[size_t(k)].id)
            preset = k;
    if (preset < 0 || cymbalis::kPresets[size_t(preset)].numParts == 0)
        throw std::runtime_error(presetId + ": not a preset made of parts");
    const auto& info = cymbalis::kPresets[size_t(preset)];
    const bool primal = presetId == "primal_stack";
    // A preset whose rows strike a second part with the same hit (PresetSlot::alsoPart, 18" 14" CHINA STACK): its rows
    // are taken from SlotTable.h (its part, its entry at the row's default stick, the second strike's), not by their
    // stack labels (both its chinas' bakes carry the same ones), and a part need not have a stack block (its bell).
    bool secondStrikes = false;
    for (int slot = 0; slot < cymbalis::kNumSlots; ++slot)
        secondStrikes = secondStrikes || (cymbalis::rowPlays(preset, slot) && info.slots[size_t(slot)].alsoPart >= 0);
    const int numParts = info.numParts;
    std::vector<const char*> partIds;
    for (int p = 0; p < numParts; ++p)
        partIds.push_back(info.parts[size_t(p)].id);

    // The parts' bakes (each at its tuning block's PITCH, as the plugin loads it), and the rows: each
    // part's entries with a stack_row block (tools/add_stack_rows.py), by label.
    std::vector<std::shared_ptr<const cymbalis::BakeData>> bakes(static_cast<size_t>(numParts));
    std::map<std::string, std::pair<int, int>> rows; // label -> part, slot
    for (int p = 0; p < numParts; ++p)
    {
        auto b = cymbalis::loadBake(dir + "/" + info.parts[size_t(p)].bakeFile);
        if (! b->stack.present && ! secondStrikes)
            throw std::runtime_error(std::string(partIds[size_t(p)]) + ": the bake has no stack block");
        if (noNoise && b->stack.present)
        {
            auto copy = std::make_shared<cymbalis::BakeData>(*b);
            copy->stack.noise = false;
            b = copy;
        }
        for (size_t s = 0; s < b->slots.size(); ++s)
            if (b->slots[s].stack.present)
                rows[b->slots[s].stack.label] = {p, static_cast<int>(s)};
        bakes[size_t(p)] = b;
    }
    // Every row the preset plays, by its label in SlotTable.h, in its part's bake.
    std::vector<std::string> playedRows;
    // With second strikes: each row's strike and its second, by part and entry.
    struct RowStrikes
    {
        int part, slot;
        double position;
        int alsoPart, alsoSlot;
        double alsoVelocity, alsoPosition;
    };
    std::vector<RowStrikes> rowStrikes;
    auto entryIn = [&](int part, const char* name) {
        const int s = bakes[size_t(part)]->slotIndex(name);
        if (s < 0)
            throw std::runtime_error(std::string(partIds[size_t(part)]) + ": no entry " + name);
        return s;
    };
    for (int slot = 0; secondStrikes && slot < cymbalis::kNumSlots; ++slot)
    {
        if (! cymbalis::rowPlays(preset, slot))
            continue;
        const auto& row = info.slots[size_t(slot)];
        const bool shoulder = row.stick == cymbalis::StickDisplay::shoulder
                              || (row.stick == cymbalis::StickDisplay::choice && row.defaultStick == cymbalis::Stick::shoulder);
        RowStrikes r {};
        r.part = row.part;
        r.slot = entryIn(row.part, shoulder ? row.shoulderEntry : row.tipEntry);
        r.position = row.position >= 0.0 ? row.position : bakes[size_t(row.part)]->slots[size_t(r.slot)].position;
        r.alsoPart = row.alsoPart;
        r.alsoSlot = row.alsoPart >= 0 ? entryIn(row.alsoPart, shoulder ? row.alsoShoulderEntry : row.alsoTipEntry) : -1;
        r.alsoVelocity = row.alsoVelocity;
        r.alsoPosition = row.alsoPosition;
        rowStrikes.push_back(r);
        playedRows.push_back(std::string(cymbalis::rowLabel(preset, slot)) + (shoulder ? " (shoulder)" : ""));
    }
    for (int slot = 0; ! secondStrikes && slot < cymbalis::kNumSlots; ++slot)
    {
        if (! cymbalis::rowPlays(preset, slot))
            continue;
        const std::string label = cymbalis::rowLabel(preset, slot);
        const auto r = rows.find(label);
        if (r == rows.end())
            throw std::runtime_error("no part plays " + label);
        if (r->second.first != cymbalis::rowPart(preset, slot))
            throw std::runtime_error(label + ": played by part " + partIds[size_t(r->second.first)] + ", SlotTable.h names "
                                     + partIds[size_t(cymbalis::rowPart(preset, slot))]);
        playedRows.push_back(label);
    }

    const std::string velocities = fixedVelocity >= 0.0 ? "Every strike at velocity " + std::to_string(fixedVelocity).substr(0, 4) + "."
                                                         : "Velocities 0.55 to 1.0 in turn.";
    bool anyNoise = false;
    for (const auto& b : bakes)
        anyNoise = anyNoise || b->stack.noise;
    const char* noiseNote = noNoise   ? "Without the noise layer (each part's bake with its noise off)."
                            : anyNoise ? "With the noise layer (as baked)."
                                       : "No part has a noise layer.";
    if (primal)
        std::printf("PRIMAL STACK, the dense pattern at 100 BPM (60 s): eighth notes on HATS TIP, every fourth on HATS EDGE;\n"
                    "CHINA EDGE on beat 1 of every bar, CHINA TIP on beats 2 to 4 of every other bar; CHIME on beat 1 of every\n"
                    "other bar, TIP and EDGE in turn. %s %s\n\n",
                    velocities.c_str(), noiseNote);
    else
    {
        std::string order;
        for (const auto& label : playedRows)
            order += (order.empty() ? "" : ", ") + label;
        std::printf("%s, the dense pattern at 100 BPM (%.0f s): eighth notes on its rows in turn (%s)%s. %s %s\n\n", info.name,
                    seconds, order.c_str(), secondStrikes ? ", each with its second strike" : "", velocities.c_str(), noiseNote);
    }
    std::printf("| Sample rate | Host block | Strikes | Whole preset (%% of one core) |");
    for (const char* p : partIds) std::printf(" %s |", p);
    std::printf(" Block p99 (us) | Worst block (us) | Block budget (us) | Real time | Peak | Noise voices together, most (faded by the cap / cut) |\n|---|---|---|---|");
    for (int p = 0; p < numParts; ++p) std::printf("---|");
    std::printf("---|---|---|---|---|---|\n");

    bool ok = true;
    for (const double sr : rates)
        for (const int block : blocks)
        {
            std::vector<std::unique_ptr<cymbalis::FastEngine>> engines(static_cast<size_t>(numParts));
            for (int p = 0; p < numParts; ++p)
            {
                engines[size_t(p)] = std::make_unique<cymbalis::FastEngine>(bakes[size_t(p)]);
                engines[size_t(p)]->prepare(sr);
            }
            // The pattern: 100 BPM in 4/4, an eighth note every 0.3 s, a bar every 2.4 s.
            const double eighth = 60.0 / 100.0 / 2.0;
            const double vel[] = {0.55, 0.7, 0.85, 1.0, 0.6, 0.9, 0.75};
            std::vector<Hit> hits;
            auto add = [&](double t, const char* label, int k) {
                const auto& r = rows.at(label);
                const auto& slot = bakes[size_t(r.first)]->slots[size_t(r.second)];
                hits.push_back({static_cast<int64_t>(t * sr), r.first, r.second, fixedVelocity >= 0.0 ? fixedVelocity : vel[k % 7],
                                slot.position});
            };
            int k = 0;
            for (int e = 0; double(e) * eighth < seconds; ++e, ++k)
            {
                const double t = double(e) * eighth;
                if (secondStrikes)
                {
                    const auto& r = rowStrikes[size_t(e) % rowStrikes.size()];
                    const double v = fixedVelocity >= 0.0 ? fixedVelocity : vel[k % 7];
                    hits.push_back({static_cast<int64_t>(t * sr), r.part, r.slot, v, r.position});
                    if (r.alsoPart >= 0)
                        hits.push_back({static_cast<int64_t>(t * sr), r.alsoPart, r.alsoSlot, v * r.alsoVelocity, r.alsoPosition});
                    continue;
                }
                if (! primal)
                {
                    add(t, playedRows[size_t(e) % playedRows.size()].c_str(), k);
                    continue;
                }
                const int bar = e / 8, inBar = e % 8;
                add(t, e % 4 == 3 ? "HATS EDGE" : "HATS TIP", k);
                if (inBar == 0)
                    add(t, "CHINA EDGE", k + 2);
                if (bar % 2 == 1 && (inBar == 2 || inBar == 4 || inBar == 6))
                    add(t, "CHINA TIP", k + 4);
                if (bar % 2 == 0 && inBar == 0)
                    add(t, (bar / 2) % 2 == 0 ? "CHIME TIP" : "CHIME EDGE", k + 1);
            }
            std::stable_sort(hits.begin(), hits.end(), [](const Hit& a, const Hit& b) { return a.sample < b.sample; });

            const int64_t total = static_cast<int64_t>(seconds * sr);
            std::vector<float> L(static_cast<size_t>(block)), R(static_cast<size_t>(block)), pl(static_cast<size_t>(block)), pr(static_cast<size_t>(block));
            std::vector<double> partSeconds(static_cast<size_t>(numParts));
            double worstBlock = 0.0, wholeSeconds = 0.0;
            std::vector<double> blockTimes;
            blockTimes.reserve(size_t(total / block + 1));
            float peak = 0.0f;
            bool finite = true;
            size_t h = 0;
            using clock = std::chrono::steady_clock;
            for (int64_t start = 0; start < total; start += block)
            {
                const int n = static_cast<int>(std::min<int64_t>(block, total - start));
                std::fill(L.begin(), L.begin() + n, 0.0f);
                std::fill(R.begin(), R.begin() + n, 0.0f);
                double blockSeconds = 0.0;
                // Each part renders the block, split at its own strikes, into its scratch, then is added
                // into the preset's output (as the instrument does).
                for (int p = 0; p < numParts; ++p)
                {
                    auto& engine = *engines[size_t(p)];
                    const auto t0 = clock::now();
                    int pos = 0;
                    for (size_t j = h; j < hits.size() && hits[j].sample < start + n; ++j)
                    {
                        if (hits[j].part != p)
                            continue;
                        const int at = static_cast<int>(hits[j].sample - start);
                        if (at > pos)
                        {
                            engine.process(pl.data() + pos, pr.data() + pos, at - pos);
                            pos = at;
                        }
                        engine.strike(hits[j].slot, hits[j].velocity, hits[j].position);
                    }
                    if (pos < n) engine.process(pl.data() + pos, pr.data() + pos, n - pos);
                    for (int i = 0; i < n; ++i)
                    {
                        L[size_t(i)] += pl[size_t(i)];
                        R[size_t(i)] += pr[size_t(i)];
                    }
                    const double dt = std::chrono::duration<double>(clock::now() - t0).count();
                    partSeconds[size_t(p)] += dt;
                    blockSeconds += dt;
                }
                while (h < hits.size() && hits[h].sample < start + n)
                    ++h;
                wholeSeconds += blockSeconds;
                worstBlock = std::max(worstBlock, blockSeconds);
                blockTimes.push_back(blockSeconds);
                for (int i = 0; i < n; ++i)
                {
                    finite = finite && std::isfinite(L[size_t(i)]) && std::isfinite(R[size_t(i)]);
                    peak = std::max({peak, std::fabs(L[size_t(i)]), std::fabs(R[size_t(i)])});
                }
            }
            std::sort(blockTimes.begin(), blockTimes.end());
            const double p99 = blockTimes[std::min(blockTimes.size() - 1, blockTimes.size() * 99 / 100)];
            const double audio = double(total) / sr;
            const double cpu = 100.0 * wholeSeconds / audio;
            std::printf("| %.0f Hz | %d | %zu | %.2f %% |", sr, block, hits.size(), cpu);
            for (int p = 0; p < numParts; ++p)
                std::printf(" %.2f %% |", 100.0 * partSeconds[size_t(p)] / audio);
            std::string voices;
            for (int p = 0; p < numParts; ++p)
            {
                const auto& noise = engines[size_t(p)]->stackNoise();
                if (! noise.built() || noNoise)
                    continue;
                voices += (voices.empty() ? "" : ", ") + std::string(partIds[size_t(p)]) + " " + std::to_string(noise.peakVoices()) + " ("
                          + std::to_string(noise.voicesFaded()) + " / " + std::to_string(noise.voicesCut()) + ")";
            }
            std::printf(" %.0f | %.0f | %.0f | %.1fx%s | %s | %s |\n", 1e6 * p99, 1e6 * worstBlock, 1e6 * block / sr,
                        audio / wholeSeconds, audio / wholeSeconds < 3.0 ? " (under 3x on this machine)" : "",
                        finite ? std::to_string(peak).c_str() : "NOT FINITE", voices.empty() ? "none" : voices.c_str());
            ok = ok && finite;
        }
    if (! ok)
        std::fprintf(stderr, "cymbalis_bench: the stack failed (a sample not finite)\n");
    return ok ? 0 : 1;
}
