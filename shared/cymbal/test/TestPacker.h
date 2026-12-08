#pragma once

// The tests' own packer (no JUCE): a JSON bake in the packed form, format 1 (BakeUnpack.h), compressed
// with the system zlib. It writes every value with its plain tag (no number arrays), which the unpack
// reads as well; the tree it packs is the JSON's, so a bake loads from it as from the JSON.
// tools/pack_bake, with JUCE, makes the packed presets the plugin embeds.

#include "Json.h"

#include <zlib.h>

#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace cymbalis::test
{

inline void putU32 (std::vector<std::uint8_t>& out, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i)
        out.push_back ((std::uint8_t) (v >> (8 * i)));
}

inline void putU64 (std::vector<std::uint8_t>& out, std::uint64_t v)
{
    for (int i = 0; i < 8; ++i)
        out.push_back ((std::uint8_t) (v >> (8 * i)));
}

inline void putText (std::vector<std::uint8_t>& out, const std::string& s)
{
    putU32 (out, (std::uint32_t) s.size());
    out.insert (out.end(), s.begin(), s.end());
}

inline void putValue (std::vector<std::uint8_t>& out, const json::Value& v)
{
    using T = json::Value::Type;
    switch (v.type())
    {
        case T::Null: out.push_back (0); return;
        case T::Bool: out.push_back (v.boolean() ? 2 : 1); return;
        case T::Number:
        {
            out.push_back (3);
            const double x = v.number();
            std::uint64_t u;
            std::memcpy (&u, &x, sizeof u);
            putU64 (out, u);
            return;
        }
        case T::String: out.push_back (4); putText (out, v.string()); return;
        case T::Array:
            out.push_back (5);
            putU32 (out, (std::uint32_t) v.array().size());
            for (const auto& item : v.array())
                putValue (out, item);
            return;
        case T::Object:
            out.push_back (6);
            putU32 (out, (std::uint32_t) v.object().size());
            for (const auto& [key, item] : v.object())
            {
                putText (out, key);
                putValue (out, item);
            }
            return;
    }
}

inline std::vector<std::uint8_t> pack (const json::Value& root)
{
    std::vector<std::uint8_t> payload;
    putValue (payload, root);
    std::uint64_t h = 0xcbf29ce484222325ULL;
    for (auto b : payload)
    {
        h ^= b;
        h *= 0x100000001b3ULL;
    }
    uLongf compressedSize = compressBound ((uLong) payload.size());
    std::vector<std::uint8_t> compressed (compressedSize);
    if (compress2 (compressed.data(), &compressedSize, payload.data(), (uLong) payload.size(), 6) != Z_OK)
        throw std::runtime_error ("zlib could not compress");
    compressed.resize (compressedSize);

    std::vector<std::uint8_t> out { 'C', 'Y', 'M', 'B', 'P', 'A', 'C', 'K' };
    putU32 (out, 1);
    putU32 (out, 0);
    putU64 (out, payload.size());
    putU64 (out, h);
    out.insert (out.end(), compressed.begin(), compressed.end());
    return out;
}

} // namespace cymbalis::test
