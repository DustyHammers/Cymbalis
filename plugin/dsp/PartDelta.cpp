#include "PartDelta.h"

#include "Bake.h"

#include <algorithm>
#include <iterator>
#include <utility>
#include <vector>

namespace cymbalis::delta
{
namespace
{
using Members = std::vector<std::pair<std::string, json::Value>>;

// What a delta may hold, and what it may replace (PartDelta.h).
const char* const kDeltaKeys[] = { "format", "format_version", "description", "generator", "base", "replace", "entries" };
const char* const kBaseKeys[] = { "file", "n_modes", "freq_hz_fnv1a64" };
const char* const kTopLevel[] = { "preset", "notes", "geometry", "stack", "tuning" };
const char* const kEntry[] = { "stack_row", "skip_threshold" };

template <size_t N>
bool among (const std::string& key, const char* const (&list)[N])
{
    return std::find_if (std::begin (list), std::end (list), [&] (const char* k) { return key == k; }) != std::end (list);
}

template <size_t N>
std::string listOf (const char* const (&list)[N])
{
    std::string s;
    for (size_t i = 0; i < N; ++i)
        s += (i == 0 ? "" : i + 1 == N ? " and " : ", ") + std::string (list[i]);
    return s;
}

const json::Value* member (const json::Value& v, const char* key)
{
    return v.isObject() ? v.find (key) : nullptr;
}

// Checks an object of the delta: its keys each once and among `allowed`, no value null (a delta cannot remove one).
template <size_t N>
void checkObject (const json::Value* v, const std::string& what, const char* const (&allowed)[N], const std::string& name)
{
    if (v == nullptr || ! v->isObject())
        throw BakeError (name + ": the part delta's " + what + " must be an object");
    std::vector<std::string> seen;
    for (const auto& [key, value] : v->object())
    {
        if (! among (key, allowed))
            throw BakeError (name + ": a part delta may hold only " + listOf (allowed) + " in " + what + ", not '" + key + "'");
        if (std::find (seen.begin(), seen.end(), key) != seen.end())
            throw BakeError (name + ": the part delta names '" + key + "' twice in " + what);
        if (value.isNull())
            throw BakeError (name + ": the part delta's " + what + "." + key + " is null (a delta cannot remove a value)");
        seen.push_back (key);
    }
}

// `value` in place of `key`'s value, or added at the end where `members` has none.
void put (Members& members, const std::string& key, const json::Value& value)
{
    for (auto& m : members)
        if (m.first == key)
        {
            m.second = value;
            return;
        }
    members.emplace_back (key, value);
}

std::string text (const json::Value* v)
{
    return v == nullptr ? "none" : json::toString (*v);
}
} // namespace

bool isDelta (const json::Value& root) noexcept
{
    const auto* format = member (root, "format");
    return format != nullptr && format->isString() && format->string() == kFormat;
}

std::string baseFile (const json::Value& delta, const std::string& name)
{
    if (! isDelta (delta))
        throw BakeError (name + ": not a part delta");
    const auto* version = member (delta, "format_version");
    if (version == nullptr || ! version->isNumber() || version->number() != kFormatVersion)
        throw BakeError (name + ": part delta format_version " + text (version) + ", this plugin reads version "
                         + std::to_string (kFormatVersion));
    checkObject (&delta, "the file", kDeltaKeys, name);
    checkObject (member (delta, "base"), "base", kBaseKeys, name);
    const auto* file = member (delta.at ("base"), "file");
    const std::string suffix = ".bake.json";
    if (file == nullptr || ! file->isString())
        throw BakeError (name + ": the part delta names no base bake (base.file)");
    const std::string& f = file->string();
    if (f.size() <= suffix.size() || f.compare (f.size() - suffix.size(), suffix.size(), suffix) != 0
        || f.find_first_of ("/\\:") != std::string::npos || f[0] == '.')
        throw BakeError (name + ": the part delta must name its base by the bake file's name (<name>.bake.json, no folder), not '"
                         + f + "'");
    return f;
}

json::Value resolve (const json::Value& delta, const json::Value& base, const std::string& name)
{
    const std::string file = baseFile (delta, name);
    const auto& b = delta.at ("base");

    // The base: a full bake, the one the delta was made from (its modes and their frequencies).
    if (isDelta (base))
        throw BakeError (name + ": its base " + file + " is a part delta itself; a delta's base must be a full bake (no chains of deltas)");
    const auto* format = member (base, "format");
    if (format == nullptr || ! format->isString() || format->string() != "cymbalis-bake")
        throw BakeError (name + ": its base " + file + " is not a cymbalis bake");
    const auto* wantModes = member (b, "n_modes");
    const auto* haveModes = member (base, "n_modes");
    if (wantModes == nullptr || ! wantModes->isNumber())
        throw BakeError (name + ": the part delta gives no base.n_modes");
    if (haveModes == nullptr || ! haveModes->isNumber() || haveModes->number() != wantModes->number())
        throw BakeError (name + ": made for a base with " + text (wantModes) + " modes; " + file + " has " + text (haveModes));
    const auto* wantSum = member (b, "freq_hz_fnv1a64");
    if (wantSum == nullptr || ! wantSum->isString())
        throw BakeError (name + ": the part delta gives no base.freq_hz_fnv1a64");
    const json::Value* haveSum = nullptr;
    if (const auto* shared = member (base, "shared"))
        if (const auto* freq = member (*shared, "freq_hz"))
            haveSum = member (*freq, "fnv1a64");
    if (haveSum == nullptr || ! haveSum->isString() || haveSum->string() != wantSum->string())
        throw BakeError (name + ": made for a base whose shared.freq_hz checksum is " + wantSum->string() + "; " + file + "'s is "
                         + text (haveSum) + " (rebuild the delta from its full part bake, docs/BUILDS.md)");

    // The base's tree with the delta's own values in place of its own.
    Members root = base.object();
    if (const auto* replace = member (delta, "replace"))
    {
        checkObject (replace, "replace", kTopLevel, name);
        for (const auto& [key, value] : replace->object())
            put (root, key, value);
    }
    if (const auto* entries = member (delta, "entries"))
    {
        if (! entries->isObject())
            throw BakeError (name + ": the part delta's entries must be an object");
        const auto* baseSlots = member (base, "slots");
        if (baseSlots == nullptr || ! baseSlots->isArray())
            throw BakeError (name + ": its base " + file + " has no entries (slots)");
        std::vector<json::Value> slots = baseSlots->array();
        std::vector<std::string> seen;
        for (const auto& [entry, values] : entries->object())
        {
            if (std::find (seen.begin(), seen.end(), entry) != seen.end())
                throw BakeError (name + ": the part delta names entry " + entry + " twice");
            seen.push_back (entry);
            const auto slot = std::find_if (slots.begin(), slots.end(), [&] (const json::Value& s) {
                const auto* n = member (s, "name");
                return n != nullptr && n->isString() && n->string() == entry;
            });
            if (slot == slots.end())
                throw BakeError (name + ": its base " + file + " has no entry " + entry);
            checkObject (&values, "entry " + entry, kEntry, name);
            Members members = slot->object();
            for (const auto& [key, value] : values.object())
                put (members, key, value);
            *slot = json::Value::makeObject (std::move (members));
        }
        put (root, "slots", json::Value::makeArray (std::move (slots)));
    }
    return json::Value::makeObject (std::move (root));
}

} // namespace cymbalis::delta
