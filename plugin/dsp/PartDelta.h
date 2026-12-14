// PartDelta.h — a part delta: a bake file that names a base bake and carries only what differs from it
// (docs/BUILDS.md, "Part deltas"; docs/PORT_MAP.md, "CHIME STACKS").
//
// A delta is JSON, written by tools/make_part_delta.py:
//
//   {"format": "cymbalis-part-delta", "format_version": 1, "description": "...", "generator": "...",
//    "base": {"file": "primal_stack_chime.bake.json", "n_modes": 1600, "freq_hz_fnv1a64": "0x..."},
//    "replace": {"geometry": {...}, "stack": {...}},
//    "entries": {"CTIP": {"stack_row": {...}, "skip_threshold": {...}}, ...}}
//
// resolve() is the one place a delta becomes a bake: the base's JSON tree with the delta's own values in place
// of the base's. `replace` may hold the top-level values preset, notes, geometry, stack and tuning; `entries`,
// per entry of the base by name, its stack_row and skip_threshold. Each replaces the base's value whole (or is
// added where the base has none). The base is named by its bake file's name (a bare file name, no folder) and
// must be a full bake (no chains of deltas), with the delta's n_modes and the same shared.freq_hz checksum.
// Anything else is refused with a BakeError. loadBake(path) resolves a delta against the base in the same
// folder; the instrument layer's PresetLibrary against the base's packed bake, which it asks its owner for by
// name (shared/cymbal/PresetLibrary.h, docs/INSTRUMENT.md).
#pragma once

#include "Json.h"

#include <string>

namespace cymbalis::delta
{

inline constexpr const char* kFormat = "cymbalis-part-delta";
inline constexpr int kFormatVersion = 1;

// Whether `root` is a part delta (its format is kFormat), whatever its version.
bool isDelta(const json::Value& root) noexcept;

// The bake file a delta names as its base, e.g. primal_stack_chime.bake.json. Throws BakeError, naming `name`,
// when `delta` is not a delta of this version or the name is not a bare *.bake.json file name.
std::string baseFile(const json::Value& delta, const std::string& name);

// The bake a delta stands for: `base` with the delta's own values. Throws BakeError, naming `name`, for a delta
// that breaks a rule above or does not match `base`.
json::Value resolve(const json::Value& delta, const json::Value& base, const std::string& name);

} // namespace cymbalis::delta
