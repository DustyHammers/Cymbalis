#include "PresetLibrary.h"

#include "BakeUnpack.h"

#include <exception>
#include <utility>

namespace cymbalis
{

// The baked presets are data, parsed here once. A preset that cannot be loaded stays silent and
// keeps its error.
std::shared_ptr<const PresetLibrary> PresetLibrary::load (const PackedLookup& lookup)
{
    std::shared_ptr<PresetLibrary> library (new PresetLibrary());
    for (std::size_t k = 0; k < library->presets.size(); ++k)
    {
        const auto& info = kPresets[k];
        auto& preset = library->presets[k];
        try
        {
            // The bake's packed form (tools/pack_bake), which unpacks to the bake's JSON tree.
            std::size_t size = 0;
            const void* data = lookup ? lookup (packed::packName (info.bakeFile), size) : nullptr;
            if (data == nullptr)
                throw BakeError (std::string ("the ") + info.name + " preset is missing from the plugin");
            auto bake = loadBakeFromJson (packed::read (data, size, info.name), info.name);
            auto entryFor = [&] (const char* name, bool mayBeMissing) {
                if (*name == 0)
                    return -1; // a silent row
                const int e = bake->slotIndex (name);
                if (e < 0 && ! mayBeMissing)
                    throw BakeError (std::string ("the ") + info.name + " preset has no " + name + " entry");
                return e; // -1: a row its bake may lack (PresetSlot::mayBeMissing) plays nothing
            };
            for (std::size_t s = 0; s < preset.entry.size(); ++s)
            {
                preset.entry[s][0] = entryFor (info.slots[s].tipEntry, info.slots[s].mayBeMissing);
                preset.entry[s][1] = entryFor (info.slots[s].shoulderEntry, info.slots[s].mayBeMissing);
            }
            // Doublets: the bake with its twins built, for a cymbal with DOUBLETS above 0 (built once, here).
            if (bake->doublets.present)
                preset.twinBake = bakeWithTwins (*bake);
            preset.bake = std::move (bake);
        }
        catch (const std::exception& e)
        {
            preset.bake.reset();
            preset.error = e.what();
            if (preset.error.empty())
                preset.error = "unknown error";
        }
    }
    return library;
}

bool PresetLibrary::hasChain (int index) const noexcept
{
    const auto& b = presets[(std::size_t) index].bake;
    return b != nullptr && b->chain.present;
}

} // namespace cymbalis
