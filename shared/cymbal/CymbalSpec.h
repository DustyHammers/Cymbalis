#pragma once

// The spec line (docs/UI_SPEC.md section 4; docs/INSTRUMENT.md section 1.7): each preset's alloy, weight and
// finish, as the owner gives them, drawn in rows under the CYMBAL box as Modalis's drum page draws its drums'
// spec rows. The rows' text is shared so that every owner draws the same rows; the drawing is the owner's.
// A preset without a spec has none, and nothing is drawn for it. Adding a preset's spec is one line of data.
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): plain C++, no JUCE.

#include "SlotTable.h"

#include <array>
#include <cstring>
#include <string>
#include <vector>

namespace cymbalis
{

struct PresetSpec
{
    const char* preset;                 // a kPresets id
    const char* alloy;                  // e.g. "B20"
    int grams;                          // its weight (a pair of hi-hats: its top cymbal's)
    std::array<const char*, 2> finish;  // up to two rows (nullptr: none), in capitals
    int bottomGrams = 0;                // a pair of hi-hats: its bottom cymbal's weight (0: a single cymbal)
};

// The owner's specs (2026-12-17; 15" RAVEN HIHATS's 2026-12-19, removed with it 2026-12-30; 20" HEAVY EARTH RIDE's 2026-12-22; 14" MEDIUM-THIN HI
// HATS' 2026-12-29; 21" MEDIUM TURK RIDE's 2026-12-30; 24" MEDIUM SWISH's 2027-01-01). The other presets
// have none yet: theirs come when the owner gives them.
constexpr std::array<PresetSpec, 7> kPresetSpecs { {
    { "nova_ride", "B20", 2169, { { "TURK TOP / LATHED BOTTOM", nullptr } } },                    // 20" MEDIUM NOVA RIDE
    { "stine_flat_ride", "B20", 1844, { { "HAND HAMMERED", "LATHED TOP / BOTTOM" } } },           // 20" THIN FLAT RIDE
    { "hammered_thin_ride", "B20", 1587, { { "HAND HAMMERED", "LATHED TOP / BOTTOM" } } },        // 20" PAPER-THIN RIDE
    { "heavy_earth_ride", "B20", 3150, { { "RAW", nullptr } } },                                   // 20" HEAVY EARTH RIDE
    { "medium_turk_ride_21", "B20", 2200, { { "TURK TOP / LATHED BOTTOM", nullptr } } },          // 21" MEDIUM TURK RIDE
    { "medium_swish_24", "B8", 2995, { { "HAND HAMMERED", "LATHED TOP / BOTTOM" } } },              // 24" MEDIUM SWISH
    { "medium_thin_hihats_14", "B20", 938, { { "LATHED TOP / LATHED BOTTOM", nullptr } }, 1220 },  // 14" MEDIUM-THIN HI HATS
} };

// The separator between two values in one row: two spaces, U+00B7 MIDDLE DOT, two spaces (as Modalis's).
inline const char* specSeparator() noexcept
{
    return "  \xc2\xb7  ";
}

// A preset's spec rows, UTF-8: none, or the alloy and weight ("B20  ·  2169 G"; a pair of hi-hats both weights, "B20  ·
// 1198 G TOP / 1264 G BOTTOM") and then its finish rows.
inline std::vector<std::string> specRows (int preset)
{
    if (preset < 0 || preset >= kNumPresets)
        return {};
    for (const auto& s : kPresetSpecs)
    {
        if (std::strcmp (s.preset, kPresets[(size_t) preset].id) != 0)
            continue;
        std::vector<std::string> rows { std::string (s.alloy) + specSeparator() + std::to_string (s.grams) + " G" };
        if (s.bottomGrams > 0)
            rows[0] += " TOP / " + std::to_string (s.bottomGrams) + " G BOTTOM";
        for (const char* f : s.finish)
            if (f != nullptr)
                rows.emplace_back (f);
        return rows;
    }
    return {};
}

} // namespace cymbalis
