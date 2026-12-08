#pragma once

// The preset library: the baked presets (kPresets, SlotTable.h), parsed once and then only read. Each
// preset's packed bake comes from the owner (Cymbalis: its binary data), is unpacked without JUCE
// (BakeUnpack.h) and loaded as a bake; each row's TIP and SHOULDER entries are looked up in it; a bake
// with doublets gets its twin bake, built here once. A preset that fails keeps its error text and
// plays nothing.
//
// Held as std::shared_ptr<const PresetLibrary>: any number of cymbals (CymbalInstrument) may share
// one library, on any threads, since nothing in it changes after load().
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): plain C++, no JUCE.

#include "Bake.h"
#include "SlotTable.h"

#include <array>
#include <cstddef>
#include <functional>
#include <memory>
#include <string>

namespace cymbalis
{

// One baked preset, parsed.
struct PresetData
{
    std::shared_ptr<const BakeData> bake; // null when it failed to load
    // The bake with its twins built (doublets, bakeWithTwins): a cymbal is built from it while an
    // articulation's DOUBLETS is above 0 (doubletsOn). Null for a bake without doublets.
    std::shared_ptr<const BakeData> twinBake;
    // Bake entry of each row for TIP [0] and SHOULDER [1]; -1 = the row is silent (a row the preset
    // doesn't have, or one its bake may lack, PresetSlot::mayBeMissing).
    std::array<std::array<int, 2>, kNumSlots> entry {};
    std::string error; // why it failed to load; empty when it loaded
};

class PresetLibrary
{
public:
    // The packed bake (format 1, BakeUnpack.h) named `packName` (packed::packName of the preset's
    // bake file, e.g. nova_ride.bake.pack): its bytes, with `size` set, or null when the owner has
    // none. The bytes need only stay valid until the call to load() returns.
    using PackedLookup = std::function<const void* (const std::string& packName, std::size_t& size)>;

    // Parses every preset. Allocates and may take a few hundred milliseconds: never on an audio
    // thread. Never throws for a preset that fails to load (its error text says why).
    static std::shared_ptr<const PresetLibrary> load (const PackedLookup& lookup);

    const PresetData& preset (int index) const noexcept { return presets[(std::size_t) index]; }
    // Whether the preset's bake has a sizzle chain (docs/PORT_MAP.md, "Sizzle chain").
    bool hasChain (int index) const noexcept;

private:
    PresetLibrary() = default;
    std::array<PresetData, kNumPresets> presets;
};

} // namespace cymbalis
