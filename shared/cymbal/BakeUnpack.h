#pragma once

// The packed form of a baked preset (format 1, plugin/PackedBake.h; docs/BUILDS.md), unpacked without
// JUCE: the zlib stream after the 32-byte header goes through the system zlib, the payload is checked
// against its size and its FNV-1a 64 checksum, and the JSON tree read from it is the tree, and an error
// the error text, that packed::unpack in plugin/PackedBake.h gives for the same bytes (tools/pack_bake/
// unpack_check.cpp compares them on every packed preset). tools/pack_bake still packs with JUCE.
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md).

#include "Json.h"

#include <cstddef>
#include <string>

namespace cymbalis::packed
{

// The name of a bake's packed form: nova_ride.bake.json -> nova_ride.bake.pack (resourceName in
// plugin/PackedBake.h).
std::string packName (const std::string& bakeFile);

// The JSON tree of a packed bake. Throws BakeError, naming `name`, when the data is not a packed bake,
// has another format version, does not decompress to its size or fails its checksum.
json::Value read (const void* data, std::size_t size, const std::string& name);

} // namespace cymbalis::packed
