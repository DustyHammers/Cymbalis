// PartDelta.h — a part delta: a bake file that names a base bake and carries only what differs from it
// (docs/BUILDS.md, "Part deltas"; docs/PORT_MAP.md, "CHIME STACKS", "SPLASHES", "18\" CHINA LOW" and "15\" RAVEN
// HIHATS"). A delta may stand for a stack part (the CHIME STACKS' chimes) or for a whole preset (the SPLASHES, 18" CHINA
// LOW, 15" RAVEN HIHATS).
//
// A delta is JSON, written by tools/make_part_delta.py:
//
//   {"format": "cymbalis-part-delta", "format_version": 1, "description": "...", "generator": "...",
//    "base": {"file": "primal_stack_chime.bake.json", "n_modes": 1600, "freq_hz_fnv1a64": "0x..."},
//    "derive": {"rule": "chime-size", "description": "...", "diameter_in": 6.0, ...},
//    "replace": {"geometry": {...}, "stack": {...}},
//    "entries": {"CTIP": {"stack_row": {...}, "skip_threshold": {...}}, ...}}
//
// resolve() is the one place a delta becomes a bake: the base's JSON tree, derived by the delta's rule if it has
// one, with the delta's own values in place of its values. `replace` may hold the top-level values preset, notes,
// geometry, stack and tuning; `entries`, per entry of the base by name, its stack_row, skip_threshold, tunable
// values (calib_scalar, level_trim, excitation_band_gains_db, onset_shift and attack_band_gains, the values
// tools/apply_tuning.py writes into an entry) and loudness table (loudness_db_by_velocity, EDGE SWELL's). Each replaces the value whole (or is added where there is none). The
// base is named by its bake file's name (a bare file name, no folder) and must be a full bake (no chains of deltas),
// with the delta's n_modes and the same shared.freq_hz checksum. Anything else is refused with a BakeError.
// loadBake(path) resolves a delta against the base in the same folder; the instrument layer's PresetLibrary against
// the base's packed bake, which it asks its owner for by name (shared/cymbal/PresetLibrary.h, docs/INSTRUMENT.md).
//
// Format versions 1 and 2 are read. Version 2 adds, and version 1 may not hold:
//   * null, "none": replace.tuning null and an entry's skip_threshold, tunable value or loudness table null remove the value (the
//     resolved bake has no tuning block, the entry none of that value), so a delta can say that it has none where its
//     base has one; nothing else may be null;
//   * the entries' tunable values and loudness tables (version 1: only stack_row and skip_threshold);
//   * base.lock_fnv1a64, the lock (lock() below): resolve() computes the base's lock and refuses the delta when it
//     differs, so a refit or re-bake of the base stops the build instead of silently changing what is built on it;
//   * the splash, china, hats, hats-voice and stack-choke rules.
//
// `derive` (optional) names a rule that makes the base's bank another cymbal's before the values are put in:
//   * "chime-size" (docs/PORT_MAP.md, "CHIME STACKS", "The derivation") moves the base chime's modes to another
//     diameter by the thick-plate bending dispersion, each mode keeping its Q. The delta carries only the rule's
//     values (diameter_in, reference_diameter_in, thickness_m, shear_c, plate_speed_m_s, f_max_hz) and resolve()
//     computes the arrays from them in the order of operations of the project session's derive_chime.py: the
//     frequencies, ring times and drifts come out bit for bit as it wrote them, and mode_step to within the last bit
//     of the maths library's exp, cos and sin (the loader recomputes the steps from the frequencies and ring times).
//     A base with added modes, doublets, an edge tail, a hi-hat block or a sizzle chain is refused for the rule.
//   * "splash" (docs/PORT_MAP.md, "SPLASHES") makes a smaller, faster cymbal from the base's bank and recorded edge:
//     the frequencies x f_ratio and scattered, the times / t_ratio and scattered, the long ring times pulled toward
//     the median, a level scatter and tilt, the edge envelopes moved up and sped up, and the TIP's tilt and ring
//     scale. The delta carries the rule's eleven values and its three scatter arrays (as drawn, never drawn again);
//     resolve() computes the arrays in the order of operations of the project session's splash_rule_ref.py, to
//     within the last bits of the maths library's log, exp and pow. A base with added modes, doublets, a hi-hat
//     block, a sizzle chain or an entry's own modes or envelopes is refused for the rule; it needs the base's
//     recorded edge (edge_npz and edge_tail).
//   * "china" (docs/PORT_MAP.md, "18\" CHINA LOW") makes a smaller, higher, faster china from the base's bank and
//     recorded edge, every mode keeping its own edge envelope band: the frequencies x f_ratio and scattered, the
//     times / t_ratio and scattered, the long ring times pulled toward the median, a level scatter, the edge
//     envelopes sped up in place (each band's rise to its peak faster again by attack) and faded, the voicing (band
//     gains, a few modes detuned) and the explosive edge (in the upper velocity rows and bands, the highs' fall slower
//     under a swell). The base's sizzle chain block is removed. The delta carries the rule's eight values, voice_gains,
//     detune, explode and its three scatter arrays (as drawn, never drawn again); resolve() computes the arrays in the
//     order of operations of the project session's china_rule_ref.py, to within the last bits of the maths library's
//     log, exp, pow and cos. A base with added modes, doublets, a hi-hat block, an entry's own modes or envelopes, or
//     edge envelopes of other than 20 bands is refused for the rule; it needs the base's recorded edge.
//   * "hats" (docs/PORT_MAP.md, "15\" RAVEN HIHATS") re-voices a pair of hi-hats from the base's hi-hat block, its modes,
//     frequencies, bands and ring times as they are: in every knot the weights of the bands between flatten_from_hz and
//     flatten_to_hz raised to flatten_exponent, the band envelopes smoothed in dB after their peak and voiced by 22 band
//     gains (its levels too), and the weaker mode of each close pair of similar strength removed; each band's weights
//     back to unit energy. The delta carries the rule's eight values and band_gains_db; resolve() computes the knots in
//     the order of operations of tools/make_part_delta.py's derive_hats, to within the last bits of the maths library's
//     exp, log10 and pow. A base without a hi-hat block, or with added modes, doublets, an edge tail or a sizzle chain,
//     is refused for the rule.
//   * "hats-voice" (docs/PORT_MAP.md, "15\" RAVEN HIHATS from 14\" THIN DARK HI HATS") makes a pair of larger, heavier
//     hi-hats from the base's hi-hat block and bakes them again: in the upper bands only each band's strongest modes kept
//     (the derived bake has fewer modes than its base; the delta's base.n_modes is the base's), the weights sharpened,
//     every knot's raw envelope voiced, the open ring stretched in the middle bands, every mode moved down by freq_scale
//     with the envelopes, the ring longer, voiced again, the bell tilted; then the stick envelopes, levels, band rates,
//     ring times, FREE RING envelope, pick vectors and LFO tables (numpy's draws from the base's own streams, for the
//     modes kept) made as tools/bake_hihat.py makes them. The delta carries the rule's nine values and its three 22-band
//     arrays; resolve() computes every array in the order of operations of tools/make_part_delta.py's
//     derive_hats_voice, to within the last bits of the maths library's log, exp, pow, log10, cos and sin. A base
//     without every knot's raw envelope (tools/bake_hihat.py --raw-all), without a hi-hat block, or with added modes,
//     doublets, an edge tail, a sizzle chain or a shared array the rule would not make is refused for the rule.
//   * "stack-choke" (docs/PORT_MAP.md, "18\" 14\" CHINA STACK", "The stack-choke rule") chokes a stack part: per choke
//     {entry, from_s, full_s, late_scale}, the entry's band envelopes (its own envelope_npz, or edge_npz for the entry at
//     0.0, once) and its stack_row captures' noise_rms envelopes read as they are up to from_s after each band's peak,
//     then faster, 1 / late_scale times as fast from full_s on (a smoothstep between), past the data's end along its
//     last second's slope; then 22 band gains added (darker), and copies of entries made with a gain on their captures.
//     The delta carries the chokes, band_gains_db and copies; resolve() computes the envelopes in the order of operations
//     of tools/make_part_delta.py's derive_stack_choke, to within the maths library's last bits of log10 and pow, which the
//     late tail's slope amplifies (the check allows 65536 units in the last place, about 1.5e-11 relative). A
//     base without a stack block, or with added modes, doublets, a hi-hat block or a sizzle chain, is refused for the
//     rule.
#pragma once

#include "Json.h"

#include <string>

namespace cymbalis::delta
{

inline constexpr const char* kFormat = "cymbalis-part-delta";
// The format versions this plugin reads: kOldestFormatVersion to kFormatVersion.
inline constexpr int kOldestFormatVersion = 1;
inline constexpr int kFormatVersion = 2;

// Whether `root` is a part delta (its format is kFormat), whatever its version.
bool isDelta(const json::Value& root) noexcept;

// The bake file a delta names as its base, e.g. primal_stack_chime.bake.json. Throws BakeError, naming `name`,
// when `delta` is not a delta of a version this plugin reads or the name is not a bare *.bake.json file name.
std::string baseFile(const json::Value& delta, const std::string& name);

// The bake a delta stands for: `base` with the delta's own values. Throws BakeError, naming `name`, for a delta
// that breaks a rule above or does not match `base`.
json::Value resolve(const json::Value& delta, const json::Value& base, const std::string& name);

// A bake's lock, "0x" and 16 hex digits (tools/bake_lock.py computes the same): FNV-1a 64 over a walk of its JSON
// tree in file order that skips the top-level values a delta replaces or that only record how the bake was made
// (generator, created_utc, python, preset, notes, geometry, stack, tuning) and in each entry (slots[]) the values an
// entry of a delta may carry. The walk: each object key as its UTF-8 bytes and a 0 byte; each number as "n" and its
// double's 8 little-endian bytes; each string as "s", its UTF-8 bytes and a 0 byte; "t", "f" and "z" for true,
// false and null; arrays and objects bracketed by "[" "]" and "{" "}". Throws BakeError if `bake` is not an object.
std::string lock(const json::Value& bake);

} // namespace cymbalis::delta
