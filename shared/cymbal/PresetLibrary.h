#pragma once

// The preset library: the baked presets (kPresets, SlotTable.h), parsed once and then only read. Each
// preset's packed bake comes from the owner (Cymbalis: its binary data), is unpacked without JUCE
// (BakeUnpack.h) and loaded as a bake; each row's TIP and SHOULDER entries are looked up in it; a bake
// with doublets gets its twin bake, built here once. A preset made of parts (20" 13" 9" PRIMAL STACK)
// has a bake per part, each loaded so, and each row's entries are looked up in its part's bake; a
// part keeps its packed bytes, for a bake at another pitch (atPitch). A part whose bake is a part delta
// (plugin/dsp/PartDelta.h: the 9" chime of 9" 6" CHIME STACK) is resolved against its base bake, whose
// packed bake the owner gives by name like any other, even when the base belongs to another preset
// (PRIMAL STACK's chime); the part keeps the base's packed bytes too, for atPitch. A preset that fails
// (any of its parts, or a part's base) keeps its error text and plays nothing.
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
#include <vector>

namespace cymbalis
{

// One part of a baked preset, parsed (a preset with one bake has one part).
struct PartData
{
    std::shared_ptr<const BakeData> bake; // null when the preset failed to load
    // The bake with its twins built (doublets, bakeWithTwins): a cymbal is built from it while an
    // articulation's DOUBLETS is above 0 (doubletsOn). Null for a bake without doublets.
    std::shared_ptr<const BakeData> twinBake;
    // A stack part (a bake with a stack block): its packed bake, for PresetLibrary::atPitch. Empty otherwise.
    std::vector<unsigned char> packed;
    // A stack part that is a part delta: its base's packed bake (shared by the parts with that base), for
    // atPitch. Null otherwise.
    std::shared_ptr<const std::vector<unsigned char>> basePacked;
};

// One baked preset, parsed.
struct PresetData
{
    // Its parts (partCount, SlotTable.h); `bake` and `twinBake` are part 0's.
    std::array<PartData, kMaxParts> parts;
    std::shared_ptr<const BakeData> bake;     // part 0's; null when it failed to load
    std::shared_ptr<const BakeData> twinBake; // part 0's
    // Bake entry of each row for TIP [0] and SHOULDER [1], in the row's part (rowPart); -1 = the row is
    // silent (a row the preset doesn't have, or one its bake may lack, PresetSlot::mayBeMissing).
    std::array<std::array<int, 2>, kNumSlots> entry {};
    // The entry of each row's second strike (PresetSlot::alsoPart) for TIP [0] and SHOULDER [1], in that part; -1 =
    // none.
    std::array<std::array<int, 2>, kNumSlots> alsoEntry { { { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 }, { -1, -1 } } };
    std::string error; // why it failed to load; empty when it loaded
};

class PresetLibrary
{
public:
    // The packed bake (format 1, BakeUnpack.h) named `packName` (packed::packName of the preset's
    // bake file, e.g. nova_ride.bake.pack, or of a part delta's base bake, e.g.
    // primal_stack_chime.bake.pack): its bytes, with `size` set, or null when the owner has none. The
    // owner packs a part delta as it is, like a bake. The bytes need only stay valid until the call to
    // load() returns.
    using PackedLookup = std::function<const void* (const std::string& packName, std::size_t& size)>;

    // Parses every preset. Allocates and may take a few hundred milliseconds: never on an audio
    // thread. Never throws for a preset that fails to load (its error text says why).
    static std::shared_ptr<const PresetLibrary> load (const PackedLookup& lookup);

    const PresetData& preset (int index) const noexcept { return presets[(std::size_t) index]; }
    // Whether the preset's bake has a sizzle chain (docs/PORT_MAP.md, "Sizzle chain").
    bool hasChain (int index) const noexcept;
    // Whether a preset's parts carry a jingle ring (Jingles.h, decision 45), and it loaded.
    bool hasJingles (int index) const noexcept;
    // A stack part's bake at PITCH `semitones` (docs/PORT_MAP.md, live-engine decision 40): built from its
    // packed bake (loadBakeFromJson), a part delta resolved against its base's first. Allocates and takes a while: never on an audio thread. Throws
    // BakeError for a part without a stack block, or one that failed to load.
    std::shared_ptr<const BakeData> atPitch (int index, int part, double semitones) const;

private:
    PresetLibrary() = default;
    std::array<PresetData, kNumPresets> presets;
};

} // namespace cymbalis
