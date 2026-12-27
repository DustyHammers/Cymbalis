#include "BundleTuning.h"

#include "TuningFields.h"

namespace cymbalis::bundle_tuning
{

std::string fileName (int preset)
{
    return std::string (kPresets[(std::size_t) preset].id) + ".tuning.json";
}

Set read (const FileLookup& lookup, const PresetLibrary& library)
{
    Set set;
    if (! lookup)
        return set;
    for (int k = 0; k < kNumPresets; ++k)
    {
        const auto& preset = library.preset (k);
        if (preset.bake == nullptr)
            continue;
        const std::string name = fileName (k);
        std::size_t size = 0;
        const void* data = lookup (name, size);
        if (data == nullptr)
            continue;
        const auto text = juce::String::fromUTF8 (static_cast<const char*> (data), (int) size);
        const auto& info = kPresets[(std::size_t) k];
        juce::String error;
        if (info.numParts > 0)
        {
            tuning::PartBakes bakes {};
            tuning::PartTunings out {};
            for (int p = 0; p < info.numParts; ++p)
            {
                bakes[(std::size_t) p] = preset.parts[(std::size_t) p].bake;
                if (bakes[(std::size_t) p] != nullptr)
                    out[(std::size_t) p] = bakes[(std::size_t) p]->tuning;
            }
            error = tuning::fromJsonStack (text, k, bakes, out);
            if (error.isEmpty())
                for (int p = 0; p < info.numParts; ++p)
                    set.tuning[(std::size_t) k][(std::size_t) p] = out[(std::size_t) p];
        }
        else
        {
            Tuning out = preset.bake->tuning;
            error = tuning::fromJson (text, *preset.bake, info.id, out);
            if (error.isEmpty())
                set.tuning[(std::size_t) k][0] = out;
        }
        if (error.isEmpty())
            set.applied.push_back (name);
        else
            set.refused.push_back (name + ": " + error.toStdString());
    }
    return set;
}

void applyTo (const Set& set, CymbalInstrument& instrument)
{
    for (int k = 0; k < kNumPresets; ++k)
        for (int p = 0; p < partCount (k); ++p)
            if (const auto& t = set.at (k, p))
                instrument.setTuning (k, p, *t);
}

void fillMissing (const Set& set, SessionState& state)
{
    for (int k = 0; k < kNumPresets; ++k)
    {
        auto& own = state.tuning[(std::size_t) k];
        bool has = false;
        for (int p = 0; p < partCount (k); ++p)
            has = has || own[(std::size_t) p].has_value();
        if (has)
            continue;
        for (int p = 0; p < partCount (k); ++p)
            if (const auto& t = set.at (k, p))
                own[(std::size_t) p] = *t;
    }
}

} // namespace cymbalis::bundle_tuning
