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
    int grams;                          // its weight
    std::array<const char*, 2> finish;  // up to two rows (nullptr: none), in capitals
};

// The owner's specs (2026-12-17). The other presets have none yet: theirs come when the owner gives them.
constexpr std::array<PresetSpec, 3> kPresetSpecs { {
    { "nova_ride", "B20", 2169, { { "TURK TOP / LATHED BOTTOM", nullptr } } },                    // 20" MEDIUM NOVA RIDE
    { "stine_flat_ride", "B20", 1844, { { "HAND HAMMERED", "LATHED TOP / BOTTOM" } } },           // 20" THIN FLAT RIDE
    { "hammered_thin_ride", "B20", 1587, { { "HAND HAMMERED", "LATHED TOP / BOTTOM" } } },        // 20" PAPER-THIN RIDE
} };

// The separator between two values in one row: two spaces, U+00B7 MIDDLE DOT, two spaces (as Modalis's).
inline const char* specSeparator() noexcept
{
    return "  \xc2\xb7  ";
}

// A preset's spec rows, UTF-8: none, or the alloy and weight ("B20  ·  2169 G") and then its finish rows.
inline std::vector<std::string> specRows (int preset)
{
    if (preset < 0 || preset >= kNumPresets)
        return {};
    for (const auto& s : kPresetSpecs)
    {
        if (std::strcmp (s.preset, kPresets[(size_t) preset].id) != 0)
            continue;
        std::vector<std::string> rows { std::string (s.alloy) + specSeparator() + std::to_string (s.grams) + " G" };
        for (const char* f : s.finish)
            if (f != nullptr)
                rows.emplace_back (f);
        return rows;
    }
    return {};
}

} // namespace cymbalis
