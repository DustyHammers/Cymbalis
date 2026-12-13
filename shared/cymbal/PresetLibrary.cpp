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
        const int numParts = partCount ((int) k);
        try
        {
            for (int part = 0; part < numParts; ++part)
            {
                // The bake's packed form (tools/pack_bake), which unpacks to the bake's JSON tree.
                const char* file = partBakeFile ((int) k, part);
                std::size_t size = 0;
                const void* data = lookup ? lookup (packed::packName (file), size) : nullptr;
                if (data == nullptr)
                    throw BakeError (std::string ("the ") + info.name + " preset is missing from the plugin");
                const std::string name = info.numParts > 0 ? std::string (info.name) + " (" + info.parts[(std::size_t) part].id + ")"
                                                           : std::string (info.name);
                auto bake = loadBakeFromJson (packed::read (data, size, name), name);
                auto& p = preset.parts[(std::size_t) part];
                // Doublets: the bake with its twins built, for a cymbal with DOUBLETS above 0 (built once, here).
                if (bake->doublets.present)
                    p.twinBake = bakeWithTwins (*bake);
                // A stack part: its packed bake, for its bake at another pitch (atPitch).
                if (bake->stack.present)
                    p.packed.assign (static_cast<const unsigned char*> (data), static_cast<const unsigned char*> (data) + size);
                p.bake = std::move (bake);
            }
            auto entryFor = [&] (const BakeData& bake, const char* name, bool mayBeMissing) {
                if (*name == 0)
                    return -1; // a silent row
                const int e = bake.slotIndex (name);
                if (e < 0 && ! mayBeMissing)
                    throw BakeError (std::string ("the ") + info.name + " preset has no " + name + " entry");
                return e; // -1: a row its bake may lack (PresetSlot::mayBeMissing) plays nothing
            };
            for (std::size_t s = 0; s < preset.entry.size(); ++s)
            {
                const auto& bake = *preset.parts[(std::size_t) rowPart ((int) k, (int) s)].bake;
                preset.entry[s][0] = entryFor (bake, info.slots[s].tipEntry, info.slots[s].mayBeMissing);
                preset.entry[s][1] = entryFor (bake, info.slots[s].shoulderEntry, info.slots[s].mayBeMissing);
            }
            preset.bake = preset.parts[0].bake;
            preset.twinBake = preset.parts[0].twinBake;
        }
        catch (const std::exception& e)
        {
            preset.parts = {};
            preset.bake.reset();
            preset.twinBake.reset();
            preset.error = e.what();
            if (preset.error.empty())
                preset.error = "unknown error";
        }
    }
    return library;
}

std::shared_ptr<const BakeData> PresetLibrary::atPitch (int index, int part, double semitones) const
{
    const auto& p = presets[(std::size_t) index].parts[(std::size_t) part];
    if (p.bake == nullptr || p.packed.empty())
        throw BakeError (std::string ("the ") + kPresets[(std::size_t) index].name + " preset has no stack part " + std::to_string (part));
    const auto& info = kPresets[(std::size_t) index];
    const std::string name = std::string (info.name) + " (" + info.parts[(std::size_t) part].id + ")";
    return loadBakeFromJson (packed::read (p.packed.data(), p.packed.size(), name), name, semitones);
}

bool PresetLibrary::hasChain (int index) const noexcept
{
    const auto& b = presets[(std::size_t) index].bake;
    return b != nullptr && b->chain.present;
}

} // namespace cymbalis
