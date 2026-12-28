#pragma once

// The jingle ring's parts (docs/PORT_MAP.md, live-engine decision 45; docs/INSTRUMENT.md section 1.8; approved by the
// owner on 2026-12-20): a 5" steel ring with five pairs of jingles resting around the bell of 20" 13" 9" PRIMAL STACK's
// china and hats; not its chime (the owner, 2026-12-21: the stack only for now); and since 2026-12-28 one on each china of
// 18" 14" CHINA STACK. Each part's ring
// is given to its bake when the preset library loads it (BakeData::jingle), not written into the bake, so that no bake
// and no part delta's lock changes. Any part can carry one: an entry in kJingleParts is all it takes (a hi-hat's ring
// takes its drive from the band envelopes, so the pedal chokes it); kJingleSpares keeps the measured entries of parts
// that had one.
//
// driveRef and levelRef per part (JingleSettings.h, JingleSpec), measured on the part's own engine at 48 kHz at the
// bake's tuning (the project session, 2026-12-20): a lone EDGE strike at velocity 0.9 (the stack's parts on their own;
// a hi-hat fully open), the ring on. driveRef: its largest drive over the first 0.2 s (the gate's 0 dB);
// levelRef: the clash gain that puts the jingles' RMS over the first second 6 dB under the cymbal's (the level the
// owner heard in the project session's renders), the jingles taken as the difference from the same strike with the
// ring off (DAMPING 0 for the measurement). Measure again if a part's bake or its EDGE level changes.

#include "JingleSettings.h"
#include "SlotTable.h"

#include <array>
#include <cstring>

namespace cymbalis
{

struct JinglePart
{
    const char* preset; // kPresets id
    const char* part;   // its part's id ("": a preset of one bake)
    JingleSpec spec;
};

inline constexpr std::array<JinglePart, 4> kJingleParts { {
    { "primal_stack", "china", { true, 0.0917141, 0.052854, 0x4a494e474c454348ULL } },
    { "primal_stack", "hats", { true, 0.212654, 0.122086, 0x4a494e474c454854ULL } },
    // 18" 14" CHINA STACK's two chinas (the owner, 2026-12-28: "jingle will be available"), measured as above on
    // 2026-12-28; not its bell.
    { "china_stack_18_14", "bottom", { true, 0.0655404, 0.0958546, 0x4a494e474c533138ULL } },
    { "china_stack_18_14", "top", { true, 0.0425451, 0.0630274, 0x4a494e474c533134ULL } },
} };

// Measured, given to no bake: the two hi-hats' rings (on PR #134 until the owner took them off, 2026-12-21). Moving an
// entry into kJingleParts puts its ring back as it was; cymbalis_bench --jingles still finds them.
inline constexpr std::array<JinglePart, 2> kJingleSpares { {
    { "hihat", "", { true, 0.11433, 0.0422224, 0x4a494e474c453134ULL } },
    { "raven_hihats_15", "", { true, 0.155837, 0.0406315, 0x4a494e474c453135ULL } },
} };

namespace detail
{
template <std::size_t N>
JingleSpec jingleIn (const std::array<JinglePart, N>& table, int preset, int part) noexcept
{
    if (preset < 0 || preset >= kNumPresets)
        return {};
    const auto& info = kPresets[(std::size_t) preset];
    const char* partId = info.numParts > 0 ? (part >= 0 && part < info.numParts ? info.parts[(std::size_t) part].id : nullptr) : (part == 0 ? "" : nullptr);
    if (partId == nullptr)
        return {};
    for (const auto& j : table)
        if (std::strcmp (j.preset, info.id) == 0 && std::strcmp (j.part, partId) == 0)
            return j.spec;
    return {};
}
} // namespace detail

// The ring a preset's part carries (present false: none).
inline JingleSpec jingleSpec (int preset, int part) noexcept
{
    return detail::jingleIn (kJingleParts, preset, part);
}

// The ring of the part whose bake file is `bakeFile` (its name in resources/presets/; none: present false), for tools
// that load a bake on its own (cymbalis_bench --jingles); a spare's ring too.
inline JingleSpec jingleSpecForBake (const char* bakeFile) noexcept
{
    for (int k = 0; k < kNumPresets; ++k)
        for (int p = 0; p < partCount (k); ++p)
            if (const char* f = partBakeFile (k, p); f != nullptr && std::strcmp (f, bakeFile) == 0)
            {
                const auto spec = jingleSpec (k, p);
                return spec.present ? spec : detail::jingleIn (kJingleSpares, k, p);
            }
    return {};
}

// The ring of a preset's part: its index among the preset's parts with a ring, in part order (PRIMAL STACK's china 0,
// hats 1), or -1 for a part without one. Each ring has its own switch.
inline int jingleRing (int preset, int part) noexcept
{
    if (! jingleSpec (preset, part).present)
        return -1;
    int ring = 0;
    for (int p = 0; p < part; ++p)
        if (jingleSpec (preset, p).present)
            ++ring;
    return ring;
}

// How many rings a preset's parts carry.
inline int jingleRingCount (int preset) noexcept
{
    int n = 0;
    for (int p = 0; p < partCount (preset); ++p)
        if (jingleSpec (preset, p).present)
            ++n;
    return n;
}

// Whether any part of a preset carries a ring.
inline bool presetHasJingles (int preset) noexcept
{
    for (int p = 0; p < partCount (preset); ++p)
        if (jingleSpec (preset, p).present)
            return true;
    return false;
}

} // namespace cymbalis
