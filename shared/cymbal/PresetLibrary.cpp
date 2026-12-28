#include "PresetLibrary.h"

#include "Jingles.h"

#include "BakeUnpack.h"
#include "PartDelta.h"

#include <exception>
#include <map>
#include <utility>

namespace cymbalis
{

namespace
{
// A part's JSON tree from its packed bake. A part delta (PartDelta.h) is resolved against its base, whose packed
// bytes `baseBytes (baseFile, size)` gives (null when there are none).
template <typename BaseBytes>
json::Value partTree (const void* data, std::size_t size, const std::string& name, BaseBytes&& baseBytes)
{
    auto root = packed::read (data, size, name);
    if (! delta::isDelta (root))
        return root;
    const std::string base = delta::baseFile (root, name);
    std::size_t baseSize = 0;
    const void* baseData = baseBytes (base, baseSize);
    if (baseData == nullptr)
        throw BakeError (name + ": its base bake " + base + " is missing from the plugin");
    return delta::resolve (root, packed::read (baseData, baseSize, base), name);
}
// The jingle ring a part carries (Jingles.h, decision 45), on a copy of its bake: not in the bake's data, so no bake
// and no delta's lock changes.
std::shared_ptr<const BakeData> withJingle (std::shared_ptr<const BakeData> bake, int preset, int part)
{
    const JingleSpec spec = jingleSpec (preset, part);
    if (! spec.present || bake == nullptr)
        return bake;
    auto copy = std::make_shared<BakeData> (*bake);
    copy->jingle = spec;
    return copy;
}
} // namespace

// The baked presets are data, parsed here once. A preset that cannot be loaded stays silent and
// keeps its error.
std::shared_ptr<const PresetLibrary> PresetLibrary::load (const PackedLookup& lookup)
{
    std::shared_ptr<PresetLibrary> library (new PresetLibrary());
    // Part deltas' bases: their packed bytes, kept once each for the stack parts built on them (atPitch).
    std::map<std::string, std::shared_ptr<const std::vector<unsigned char>>> bases;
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
                // A part delta's base: its file and packed bytes.
                std::string baseFile;
                const void* baseData = nullptr;
                std::size_t baseSize = 0;
                auto bake = loadBakeFromJson (partTree (data, size, name,
                                                        [&] (const std::string& base, std::size_t& n) {
                                                            baseFile = base;
                                                            baseData = lookup (packed::packName (base), n);
                                                            baseSize = n;
                                                            return baseData;
                                                        }),
                                              name);
                bake = withJingle (std::move (bake), (int) k, part);
                auto& p = preset.parts[(std::size_t) part];
                // Doublets: the bake with its twins built, for a cymbal with DOUBLETS above 0 (built once, here).
                if (bake->doublets.present)
                    p.twinBake = bakeWithTwins (*bake);
                // A stack part: its packed bake, for its bake at another pitch (atPitch).
                if (bake->stack.present)
                {
                    p.packed.assign (static_cast<const unsigned char*> (data), static_cast<const unsigned char*> (data) + size);
                    if (baseData != nullptr)
                    {
                        auto& kept = bases[baseFile];
                        if (kept == nullptr)
                            kept = std::make_shared<const std::vector<unsigned char>> (static_cast<const unsigned char*> (baseData),
                                                                                       static_cast<const unsigned char*> (baseData) + baseSize);
                        p.basePacked = kept;
                    }
                }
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
                const int also = info.slots[s].alsoPart;
                if (also >= 0)
                {
                    if (also >= numParts)
                        throw BakeError (std::string ("the ") + info.name + " preset's row " + std::to_string (s) + " strikes a part it lacks");
                    const auto& alsoBake = *preset.parts[(std::size_t) also].bake;
                    preset.alsoEntry[s][0] = entryFor (alsoBake, info.slots[s].alsoTipEntry, false);
                    preset.alsoEntry[s][1] = entryFor (alsoBake, info.slots[s].alsoShoulderEntry, false);
                }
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
    const auto tree = partTree (p.packed.data(), p.packed.size(), name, [&] (const std::string&, std::size_t& size) -> const void* {
        if (p.basePacked == nullptr)
            return nullptr;
        size = p.basePacked->size();
        return p.basePacked->data();
    });
    return withJingle (loadBakeFromJson (tree, name, semitones), index, part);
}

bool PresetLibrary::hasJingles (int index) const noexcept
{
    return presetHasJingles (index) && ! presets[(std::size_t) index].parts.empty() && presets[(std::size_t) index].bake != nullptr;
}

bool PresetLibrary::hasChain (int index) const noexcept
{
    const auto& b = presets[(std::size_t) index].bake;
    return b != nullptr && b->chain.present;
}

} // namespace cymbalis
