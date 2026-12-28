#include "PartDelta.h"

#include "Bake.h"
#include "Pcg64.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <utility>
#include <vector>

namespace cymbalis::delta
{
namespace
{
using Members = std::vector<std::pair<std::string, json::Value>>;

// What a delta may hold, and what it may replace (PartDelta.h).
const char* const kDeltaKeys[] = { "format", "format_version", "description", "generator", "base", "derive", "replace", "entries" };
const char* const kBaseKeys[] = { "file", "n_modes", "freq_hz_fnv1a64", "lock_fnv1a64" };
const char* const kTopLevel[] = { "preset", "notes", "geometry", "stack", "tuning" };
// The values an entry may carry: its stack row, its skip threshold, its tunable values (the values
// tools/apply_tuning.py writes into an entry) and its loudness table (EDGE SWELL's, tools/set_loudness_tables.py;
// docs/TUNING.md, "EDGE SWELL"). The same list as tools/make_part_delta.py's and tools/bake_lock.py's.
const char* const kEntry[] = { "stack_row", "skip_threshold", "calib_scalar", "level_trim", "excitation_band_gains_db",
                               "onset_shift", "attack_band_gains", "loudness_db_by_velocity" };
// What a delta of format version 2 may give as null, "none" (the key is removed): the tuning block, and an entry's
// skip threshold, tunable values and loudness table.
const char* const kNullableTopLevel[] = { "tuning" };
const char* const kNullableEntry[] = { "skip_threshold", "calib_scalar", "level_trim", "excitation_band_gains_db", "onset_shift",
                                       "attack_band_gains", "loudness_db_by_velocity" };
// What an entry of a delta of format version 1 may carry.
const char* const kVersion1Entry[] = { "stack_row", "skip_threshold" };
const char* const kChimeKeys[] = { "rule", "description", "diameter_in", "reference_diameter_in", "thickness_m", "shear_c",
                                   "plate_speed_m_s", "f_max_hz" };
// A base the chime rule cannot derive from: its blocks other than the bank's arrays (the same as PITCH refuses,
// Bake.cpp's builtPitch, and the sizzle chain).
const char* const kNotForChimeRule[] = { "added_modes", "doublets", "edge_tail", "hihat", "chain" };
const char* const kSplashValues[] = { "f_ratio", "t_ratio", "tail_exp", "env_fade_from_s", "env_fade_db_s", "tilt_db_oct",
                                      "tilt_from_hz", "f_max_hz", "tip_t60_scale", "tip_tilt_db_oct", "tip_pivot_hz" };
const char* const kSplashPositive[] = { "f_ratio", "t_ratio", "tilt_from_hz", "f_max_hz", "tip_t60_scale", "tip_pivot_hz" };
const char* const kSplashArrays[] = { "freq_scatter", "t60_scatter", "level_scatter_db" };
const char* const kSplashKeys[] = { "rule", "description", "f_ratio", "t_ratio", "tail_exp", "env_fade_from_s", "env_fade_db_s",
                                    "tilt_db_oct", "tilt_from_hz", "f_max_hz", "tip_t60_scale", "tip_tilt_db_oct", "tip_pivot_hz",
                                    "freq_scatter", "t60_scatter", "level_scatter_db" };
// A base the splash rule cannot derive from: blocks of more than the one bank and its recorded edge.
const char* const kNotForSplashRule[] = { "added_modes", "doublets", "hihat", "chain" };
const char* const kChinaValues[] = { "f_ratio", "t_ratio", "tail_exp", "f_max_hz", "attack", "peak_search_s", "env_fade_from_s",
                                     "env_fade_db_s" };
const char* const kChinaPositive[] = { "f_ratio", "t_ratio", "f_max_hz", "attack", "peak_search_s" };
const char* const kChinaKeys[] = { "rule", "description", "f_ratio", "t_ratio", "tail_exp", "f_max_hz", "attack", "peak_search_s",
                                   "env_fade_from_s", "env_fade_db_s", "voice_gains", "detune", "explode", "freq_scatter",
                                   "t60_scatter", "level_scatter_db" };
// The explosive edge's values (derive.explode), and those that must be above 0 (the rest finite; v_from below 1).
const char* const kChinaExplode[] = { "v_from", "f_from_hz", "f_full_hz", "band_f_scale", "attack", "fall", "swell_db", "swell_rise_s",
                                      "swell_hold_s", "swell_tau_s" };
const char* const kChinaExplodePositive[] = { "f_from_hz", "f_full_hz", "band_f_scale", "attack", "fall", "swell_rise_s", "swell_tau_s" };
// A base the china rule cannot derive from: blocks of more than the one bank and its recorded edge (its sizzle chain,
// measured on the base's bank, the rule removes).
const char* const kNotForChinaRule[] = { "added_modes", "doublets", "hihat" };
// The edge envelope bands the china rule reads: SWISH's, a tenth of a decade each from 100 Hz.
constexpr size_t kChinaBands = 20;
// The hats rule (tools/make_part_delta.py's HATS_*): its values, those above 0, its keys.
const char* const kHatsValues[] = { "flatten_exponent", "flatten_from_hz", "flatten_to_hz", "smooth_sigma_frames", "smooth_keep_frames",
                                    "smooth_fade_frames", "pair_hz", "pair_within_db" };
const char* const kHatsPositive[] = { "flatten_exponent", "flatten_from_hz", "flatten_to_hz", "smooth_fade_frames", "pair_hz" };
const char* const kHatsKeys[] = { "rule", "description", "flatten_exponent", "flatten_from_hz", "flatten_to_hz", "smooth_sigma_frames",
                                  "smooth_keep_frames", "smooth_fade_frames", "pair_hz", "pair_within_db", "band_gains_db" };
// A base the hats rule cannot derive from: blocks of more than the one bank and its hi-hat block.
const char* const kNotForHatsRule[] = { "added_modes", "doublets", "edge_tail", "chain" };
// The hi-hat block's bands (the engine's one-third-octave bands).
constexpr size_t kHatsBands = 22;
// The hats-voice rule (tools/make_part_delta.py's HATS_VOICE_*): its values, those above 0, its keys; the shared arrays
// it makes (every other shared value of its base must be null).
const char* const kHatsVoiceValues[] = { "keep_from_hz", "keep_fraction", "weight_exponent", "bell_tilt", "bell_gain_db", "freq_scale",
                                         "ring_open", "ring_closed", "keep_frames" };
const char* const kHatsVoicePositive[] = { "keep_fraction", "weight_exponent", "freq_scale", "ring_open", "ring_closed" };
const char* const kHatsVoiceKeys[] = { "rule", "description", "keep_from_hz", "keep_fraction", "weight_exponent", "bell_tilt",
                                       "bell_gain_db", "freq_scale", "ring_open", "ring_closed", "keep_frames", "voice_gains_db",
                                       "open_stretch", "final_gains_db" };
const char* const kHatsVoiceShared[] = { "freq_hz", "t60_s", "drift_hz", "exc_norm", "edge_weight", "bell_weight", "pick_l", "pick_r",
                                         "lfo_rate_hz", "lfo_phase", "mode_step_re", "mode_step_im" };
// The stack-choke rule (tools/make_part_delta.py's STACK_CHOKE_*): its keys, a choke's and a copy's; the bands of the
// envelopes it chokes (the engine's 22 excitation bands); a base it cannot derive from.
const char* const kStackChokeKeys[] = { "rule", "description", "chokes", "band_gains_db", "copies" };
const char* const kStackChokeChokeKeys[] = { "entry", "from_s", "full_s", "late_scale" };
const char* const kStackChokeCopyKeys[] = { "from", "name", "gain_db" };
constexpr size_t kStackChokeBands = 22;
const char* const kNotForStackChokeRule[] = { "added_modes", "doublets", "hihat", "chain" };
// The lock's walk skips these top-level values (a delta replaces them, or they only record how the bake was made) and,
// in each entry, the values an entry of a delta may carry (kEntry).
const char* const kLockSkippedTopLevel[] = { "generator", "created_utc", "python", "preset", "notes", "geometry", "stack", "tuning" };

// A list of keys: one of the lists above, or none.
struct Keys
{
    const char* const* first = nullptr;
    size_t size = 0;

    Keys() = default;
    template <size_t N>
    Keys (const char* const (&list)[N]) : first (list), size (N)
    {
    }
    const char* const* begin() const { return first; }
    const char* const* end() const { return first + size; }
};

bool among (const std::string& key, Keys list)
{
    return std::find_if (list.begin(), list.end(), [&] (const char* k) { return key == k; }) != list.end();
}

std::string listOf (Keys list)
{
    std::string s;
    for (size_t i = 0; i < list.size; ++i)
        s += (i == 0 ? "" : i + 1 == list.size ? " and " : ", ") + std::string (list.first[i]);
    return s;
}

const json::Value* member (const json::Value& v, const char* key)
{
    return v.isObject() ? v.find (key) : nullptr;
}

// Checks an object of the delta: its keys each once and among `allowed`, no value null but those `nullable` names.
void checkObject (const json::Value* v, const std::string& what, Keys allowed, const std::string& name, Keys nullable = {})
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
        if (value.isNull() && ! among (key, nullable))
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

// `key` and its value removed from `members` (nothing where it has none).
void erase (Members& members, const std::string& key)
{
    members.erase (std::remove_if (members.begin(), members.end(), [&] (const auto& m) { return m.first == key; }), members.end());
}

std::string text (const json::Value* v)
{
    return v == nullptr ? "none" : json::toString (*v);
}

// What in a delta version 1 had not (so the delta must be format version 2), or "" (tools/make_part_delta.py,
// needs_version_2).
std::string needsVersion2 (const json::Value& delta)
{
    if (const auto* b = member (delta, "base"); b != nullptr && member (*b, "lock_fnv1a64") != nullptr)
        return "a lock on its base (base.lock_fnv1a64)";
    if (const auto* d = member (delta, "derive"))
        if (const auto* rule = member (*d, "rule"); rule != nullptr && rule->isString())
        {
            if (rule->string() == "splash")
                return "the splash rule";
            if (rule->string() == "china")
                return "the china rule";
            if (rule->string() == "hats")
                return "the hats rule";
            if (rule->string() == "hats-voice")
                return "the hats-voice rule";
            if (rule->string() == "stack-choke")
                return "the stack-choke rule";
        }
    if (const auto* replace = member (delta, "replace"))
        for (const auto& [key, value] : replace->object())
            if (value.isNull())
                return "replace." + key + " null";
    if (const auto* entries = member (delta, "entries"))
        for (const auto& [entry, values] : entries->object())
            if (values.isObject())
                for (const auto& [key, value] : values.object())
                {
                    if (! among (key, kVersion1Entry))
                        return "entry " + entry + "'s " + key;
                    if (value.isNull())
                        return "entry " + entry + "'s " + key + " null";
                }
    return {};
}

// FNV-1a 64, fed byte by byte.
struct Fnv
{
    uint64_t h = 0xcbf29ce484222325ULL;

    void byte (unsigned char c)
    {
        h ^= c;
        h *= 0x100000001b3ULL;
    }
    void mark (char c) { byte (static_cast<unsigned char> (c)); }
    // A string's UTF-8 bytes and a 0 byte.
    void str (const std::string& s)
    {
        for (char c : s)
            mark (c);
        byte (0);
    }
    // A double's 8 bytes, little-endian.
    void num (double d)
    {
        uint64_t bits;
        std::memcpy (&bits, &d, sizeof bits);
        for (int b = 0; b < 8; ++b)
            byte (static_cast<unsigned char> ((bits >> (8 * b)) & 0xffu));
    }
};

// The lock's walk (tools/bake_lock.py): objects in file order without the keys `skip` names, arrays, values.
void walk (Fnv& f, const json::Value& v, Keys skip = {})
{
    if (v.isObject())
    {
        f.mark ('{');
        for (const auto& [key, x] : v.object())
            if (! among (key, skip))
            {
                f.str (key);
                walk (f, x);
            }
        f.mark ('}');
    }
    else if (v.isArray())
    {
        f.mark ('[');
        for (const auto& x : v.array())
            walk (f, x);
        f.mark (']');
    }
    else if (v.isBool())
        f.mark (v.boolean() ? 't' : 'f');
    else if (v.isNull())
        f.mark ('z');
    else if (v.isNumber())
    {
        f.mark ('n');
        f.num (v.number());
    }
    else
    {
        f.mark ('s');
        f.str (v.string());
    }
}

// ---------------------------------------------------------------------------------------------------------------
// The chime rule (`derive`, rule "chime-size"; docs/PORT_MAP.md, "CHIME STACKS", "The derivation"): a chime of
// diameter d from the base's chime, as the project session's derive_chime.py makes it, in its order of operations
// (so that the frequencies, ring times and drifts come out bit for bit as it wrote them; tools/make_part_delta.py
// mirrors it).

// A bake array, {"shape", "fnv1a64", "data"}.
struct Array
{
    std::vector<size_t> shape;
    std::vector<double> data;
};

// The bake arrays' checksum, as Bake.cpp's readArray verifies it: FNV-1a 64 over each double's little-endian bytes.
uint64_t checksum (const std::vector<double>& values)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    for (double d : values)
    {
        uint64_t bits;
        std::memcpy (&bits, &d, sizeof bits);
        for (int b = 0; b < 8; ++b)
        {
            h ^= (bits >> (8 * b)) & 0xffu;
            h *= 0x100000001b3ULL;
        }
    }
    return h;
}

std::string hex (uint64_t v)
{
    char buf[32];
    std::snprintf (buf, sizeof buf, "0x%016llx", static_cast<unsigned long long> (v));
    return buf;
}

// The array `where` of `owner` (a possessive: "<base file>'s" or "the part delta's"), checked as the loader checks a bake
// array: its shape and rank, its values numbers, its checksum. `rule` names the rule that needs it.
Array arrayAt (const json::Value* v, const std::string& where, size_t rank, const std::string& name, const std::string& owner,
               const char* rule = "chime")
{
    const auto* shape = v == nullptr ? nullptr : member (*v, "shape");
    const auto* data = v == nullptr ? nullptr : member (*v, "data");
    const auto* sum = v == nullptr ? nullptr : member (*v, "fnv1a64");
    if (shape == nullptr || ! shape->isArray() || data == nullptr || ! data->isArray() || sum == nullptr || ! sum->isString())
        throw BakeError (name + ": the " + rule + " rule needs " + owner + " " + where);
    Array a;
    size_t count = 1;
    for (const auto& d : shape->array())
    {
        if (! d.isNumber() || d.number() < 0 || d.number() != std::floor (d.number()))
            throw BakeError (name + ": " + owner + " " + where + " has a bad shape");
        a.shape.push_back (static_cast<size_t> (d.number()));
        count *= a.shape.back();
    }
    if (a.shape.size() != rank || data->array().size() != count)
        throw BakeError (name + ": " + owner + " " + where + " does not match its shape");
    a.data.reserve (count);
    for (const auto& x : data->array())
    {
        if (! x.isNumber())
            throw BakeError (name + ": " + owner + " " + where + " holds a value that is not a number");
        a.data.push_back (x.number());
    }
    if (hex (checksum (a.data)) != sum->string())
        throw BakeError (name + ": " + owner + " " + where + " does not match its checksum");
    return a;
}

json::Value arrayValue (const Array& a)
{
    std::vector<json::Value> shape, data;
    for (size_t d : a.shape)
        shape.push_back (json::Value::makeNumber (static_cast<double> (d)));
    data.reserve (a.data.size());
    for (double x : a.data)
        data.push_back (json::Value::makeNumber (x));
    return json::Value::makeObject ({ { "shape", json::Value::makeArray (std::move (shape)) },
                                      { "fnv1a64", json::Value::makeString (hex (checksum (a.data))) },
                                      { "data", json::Value::makeArray (std::move (data)) } });
}

double positive (const json::Value& rule, const char* key, const std::string& name)
{
    const auto* v = member (rule, key);
    if (v == nullptr || ! v->isNumber() || ! std::isfinite (v->number()) || ! (v->number() > 0.0))
        throw BakeError (name + ": the part delta's derive." + key + " must be a number above 0");
    return v->number();
}

// The base's tree with the chime rule applied to its bank (derive_chime.py, lines 61-98).
Members deriveChime (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kChimeKeys, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "chime-size")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + ", not the chime rule \"chime-size\"");
    const double d = positive (rule, "diameter_in", name);
    const double d0 = positive (rule, "reference_diameter_in", name);
    const double h = positive (rule, "thickness_m", name);
    const double shearC = positive (rule, "shear_c", name);
    const double c = positive (rule, "plate_speed_m_s", name);
    const double fMax = positive (rule, "f_max_hz", name);

    for (const char* key : kNotForChimeRule)
        if (const auto* v = member (base, key); v != nullptr && ! v->isNull())
            throw BakeError (name + ": the chime rule derives a plain chime; its base " + file + " has a " + key + " block");
    const auto* nModes = member (base, "n_modes");
    const auto* rate = member (base, "sample_rate");
    const auto* sharedV = member (base, "shared");
    const auto* slotsV = member (base, "slots");
    if (nModes == nullptr || ! nModes->isNumber() || rate == nullptr || ! rate->isNumber() || sharedV == nullptr
        || ! sharedV->isObject() || slotsV == nullptr || ! slotsV->isArray())
        throw BakeError (name + ": the chime rule needs its base " + file + "'s n_modes, sample_rate, shared and slots");
    const size_t n = static_cast<size_t> (nModes->number());
    const double sr = rate->number();
    const auto bank = [&] (const char* key) {
        Array a = arrayAt (member (*sharedV, key), std::string ("shared.") + key, 1, name, file + "'s");
        if (a.shape[0] != n)
            throw BakeError (name + ": " + file + "'s shared." + key + " does not have n_modes values");
        return a;
    };
    const Array f = bank ("freq_hz");
    const Array t60 = bank ("t60_s");
    Array drift = bank ("drift_hz");

    // f' = w(k(f) D0 / d) / 2 pi, k(f) by bisection on w(k) = 2 pi f (derive_chime.py, lines 31-46).
    constexpr double kPi = 3.141592653589793;
    const double root12 = std::sqrt (12.0);
    const auto omega = [&] (double k) { return k * k * h * c / root12 / std::sqrt (1.0 + shearC * ((k * h) * (k * h))); };
    Array f2 { f.shape, std::vector<double> (n) }, t602 { f.shape, std::vector<double> (n) };
    std::vector<double> r (n);
    std::vector<bool> keep (n);
    for (size_t i = 0; i < n; ++i)
    {
        if (! (f.data[i] > 0.0) || ! std::isfinite (f.data[i]))
            throw BakeError (name + ": the chime rule needs every mode of " + file + " above 0 Hz");
        const double w = 2.0 * kPi * f.data[i];
        double lo = 1e-3, hi = 1e5;
        for (int step = 0; step < 200; ++step)
        {
            const double mid = std::sqrt (lo * hi);
            if (omega (mid) > w)
                hi = mid;
            else
                lo = mid;
        }
        const double k = std::sqrt (lo * hi);
        f2.data[i] = omega (k * d0 / d) / (2.0 * kPi);
        if (i > 0 && ! (f2.data[i] > f2.data[i - 1]))
            throw BakeError (name + ": the chime rule changes the order of " + file + "'s modes (mode " + std::to_string (i) + ")");
        r[i] = f2.data[i] / f.data[i];
        t602.data[i] = t60.data[i] / r[i];
        drift.data[i] = drift.data[i] * r[i];
        keep[i] = f2.data[i] <= fMax;
    }
    // The step per sample at the bake's rate (mode_step), from f' and T60'.
    constexpr double kLn1000 = 6.907755278982137;
    Array stepRe { f.shape, std::vector<double> (n) }, stepIm { f.shape, std::vector<double> (n) };
    for (size_t i = 0; i < n; ++i)
    {
        const double mag = std::exp (-kLn1000 / (t602.data[i] * sr));
        const double ang = 2.0 * kPi * f2.data[i] / sr;
        stepRe.data[i] = mag * std::cos (ang);
        stepIm.data[i] = mag * std::sin (ang);
    }
    const bool allKept = std::all_of (keep.begin(), keep.end(), [] (bool k) { return k; });

    Members shared = sharedV->object();
    put (shared, "freq_hz", arrayValue (f2));
    put (shared, "t60_s", arrayValue (t602));
    put (shared, "drift_hz", arrayValue (drift));
    put (shared, "mode_step_re", arrayValue (stepRe));
    put (shared, "mode_step_im", arrayValue (stepIm));
    // The velocity tilt's band per mode: np.digitize(f', [500, 2000, 8000]).
    if (const auto* v = member (*sharedV, "vel_tilt_mode_band"); v != nullptr && ! v->isNull())
    {
        Array band = bank ("vel_tilt_mode_band");
        for (size_t i = 0; i < n; ++i)
            band.data[i] = double (int (f2.data[i] >= 500.0) + int (f2.data[i] >= 2000.0) + int (f2.data[i] >= 8000.0));
        put (shared, "vel_tilt_mode_band", arrayValue (band));
    }
    // The bow onset's band per mode: clip(searchsorted(edges, f', 'right') - 1, 0, len(edges) - 2).
    const auto* bowBand = member (*sharedV, "bow_onset_mode_band");
    const auto* bowEdges = member (*sharedV, "bow_onset_band_edges_hz");
    if (bowBand != nullptr && ! bowBand->isNull() && bowEdges != nullptr && ! bowEdges->isNull())
    {
        const Array e = arrayAt (bowEdges, "shared.bow_onset_band_edges_hz", 1, name, file + "'s");
        if (e.data.size() < 2)
            throw BakeError (name + ": " + file + "'s shared.bow_onset_band_edges_hz needs two edges or more");
        Array band = bank ("bow_onset_mode_band");
        for (size_t i = 0; i < n; ++i)
        {
            const long k = long (std::upper_bound (e.data.begin(), e.data.end(), f2.data[i]) - e.data.begin()) - 1;
            band.data[i] = double (std::min (std::max (k, 0L), long (e.data.size()) - 2));
        }
        put (shared, "bow_onset_mode_band", arrayValue (band));
    }
    // Modes above f_max: unexcited (they stay in the bank: its stereo picks are checked against their seeded draws).
    if (! allKept)
    {
        Array exc = bank ("exc_norm");
        for (size_t i = 0; i < n; ++i)
            if (! keep[i])
                exc.data[i] = 0.0;
        put (shared, "exc_norm", arrayValue (exc));
    }

    Members root = base.object();
    put (root, "shared", json::Value::makeObject (std::move (shared)));
    // The edge envelopes' band per mode: clip(floor(3 log2(max(f', 1) / 89.0899)), 0, bands - 1); the envelopes and
    // RMS correction stay as they are.
    if (const auto* z = member (base, "edge_npz"); z != nullptr && z->isObject() && ! z->object().empty())
    {
        const Array env = arrayAt (member (*z, "envelopes"), "edge_npz.envelopes", 3, name, file + "'s");
        if (env.shape[2] == 0)
            throw BakeError (name + ": " + file + "'s edge_npz.envelopes has no bands");
        const double top = static_cast<double> (env.shape[2] - 1);
        Array band = arrayAt (member (*z, "band_index"), "edge_npz.band_index", 1, name, file + "'s");
        if (band.shape[0] != n)
            throw BakeError (name + ": " + file + "'s edge_npz.band_index does not have n_modes values");
        for (size_t i = 0; i < n; ++i)
            band.data[i] = std::min (std::max (std::floor (3.0 * std::log2 (std::max (f2.data[i], 1.0) / 89.0899)), 0.0), top);
        Members edge = z->object();
        put (edge, "band_index", arrayValue (band));
        put (root, "edge_npz", json::Value::makeObject (std::move (edge)));
    }
    // Each entry's own modes: their ring times / r; the modes above f_max leave them.
    std::vector<json::Value> slots;
    for (const auto& slot : slotsV->array())
    {
        if (const auto* env = member (slot, "envelope_npz"); env != nullptr && ! env->isNull())
            throw BakeError (name + ": the chime rule derives a plain chime; its base " + file + " has an entry with its own envelope data");
        const auto* own = member (slot, "own_modes");
        if (own == nullptr || own->isNull())
        {
            slots.push_back (slot);
            continue;
        }
        const std::string where = "own_modes of entry " + text (member (slot, "name"));
        const Array idx = arrayAt (member (*own, "indices"), where + " (indices)", 1, name, file + "'s");
        Array weight = arrayAt (member (*own, "weight"), where + " (weight)", 2, name, file + "'s");
        Array ring = arrayAt (member (*own, "ring_time_s"), where + " (ring_time_s)", 2, name, file + "'s");
        const size_t m = idx.data.size();
        if (weight.shape[1] != m || ring.shape[1] != m)
            throw BakeError (name + ": " + file + "'s " + where + " does not match its indices");
        for (double x : idx.data)
            if (! (x >= 0.0 && x < double (n)) || x != std::floor (x))
                throw BakeError (name + ": " + file + "'s " + where + " names a mode outside the bank");
        for (size_t row = 0; row < ring.shape[0]; ++row)
            for (size_t j = 0; j < m; ++j)
                ring.data[row * m + j] = ring.data[row * m + j] / r[size_t (idx.data[j])];
        Members ownMembers = own->object();
        if (! allKept)
        {
            Array idx2 { { 0 }, {} };
            std::vector<size_t> kept;
            for (size_t j = 0; j < m; ++j)
                if (keep[size_t (idx.data[j])])
                {
                    kept.push_back (j);
                    idx2.data.push_back (idx.data[j]);
                }
            idx2.shape[0] = kept.size();
            const auto pick = [&] (const Array& a) {
                Array out { { a.shape[0], kept.size() }, {} };
                for (size_t row = 0; row < a.shape[0]; ++row)
                    for (size_t j : kept)
                        out.data.push_back (a.data[row * m + j]);
                return out;
            };
            put (ownMembers, "indices", arrayValue (idx2));
            put (ownMembers, "weight", arrayValue (pick (weight)));
            ring = pick (ring);
        }
        put (ownMembers, "ring_time_s", arrayValue (ring));
        Members slotMembers = slot.object();
        put (slotMembers, "own_modes", json::Value::makeObject (std::move (ownMembers)));
        slots.push_back (json::Value::makeObject (std::move (slotMembers)));
    }
    put (root, "slots", json::Value::makeArray (std::move (slots)));
    return root;
}

// ---------------------------------------------------------------------------------------------------------------
// The splash rule (`derive`, rule "splash"; docs/PORT_MAP.md, "SPLASHES"): a smaller, faster cymbal from the base's
// bank and recorded edge, as the project session's splash_rule_ref.py makes it, in its order of operations
// (tools/make_part_delta.py's derive_splash mirrors it). Its log, exp and pow make the ring times, the excitations,
// the steps and the edge's velocity weights and envelopes to within the last bits of the maths library.

// Each band of a rows x bands row moved by s bands (Bake.cpp's shiftBands, for one row).
std::vector<double> shiftRow (const double* row, size_t bands, double s)
{
    std::vector<double> out (bands);
    for (size_t b = 0; b < bands; ++b)
    {
        const double pos = std::min (std::max (static_cast<double> (b) + s, 0.0), static_cast<double> (bands - 1));
        const size_t lo = static_cast<size_t> (std::floor (pos));
        const size_t hi = std::min (lo + 1, bands - 1);
        const double w = pos - static_cast<double> (lo);
        out[b] = row[lo] * (1.0 - w) + row[hi] * w;
    }
    return out;
}

Members deriveSplash (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kSplashKeys, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "splash")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + ", not the splash rule \"splash\"");
    const auto value = [&] (const char* key) {
        const bool positive = among (key, kSplashPositive);
        const auto* v = member (rule, key);
        if (v == nullptr || ! v->isNumber() || ! std::isfinite (v->number()) || (positive && ! (v->number() > 0.0)))
            throw BakeError (name + ": the part delta's derive." + key + " must be a number" + (positive ? " above 0" : ""));
        return v->number();
    };
    for (const char* key : kSplashValues)
        value (key);
    for (const char* key : kNotForSplashRule)
        if (const auto* v = member (base, key); v != nullptr && ! v->isNull())
            throw BakeError (name + ": the splash rule derives a cymbal of one bank; its base " + file + " has a " + key + " block");
    const auto* nModes = member (base, "n_modes");
    const auto* rate = member (base, "sample_rate");
    const auto* sharedV = member (base, "shared");
    const auto* slotsV = member (base, "slots");
    const auto* constants = member (base, "constants");
    const auto* log1000 = constants == nullptr ? nullptr : member (*constants, "log1000");
    if (nModes == nullptr || ! nModes->isNumber() || ! (nModes->number() >= 1.0) || nModes->number() != std::floor (nModes->number())
        || rate == nullptr || ! rate->isNumber() || sharedV == nullptr || ! sharedV->isObject() || slotsV == nullptr
        || ! slotsV->isArray() || log1000 == nullptr || ! log1000->isNumber())
        throw BakeError (name + ": the splash rule needs its base " + file + "'s n_modes, sample_rate, constants.log1000, shared and slots");
    const auto* z = member (base, "edge_npz");
    const auto* et = member (base, "edge_tail");
    if (z == nullptr || ! z->isObject() || z->object().empty() || et == nullptr || ! et->isObject() || et->object().empty())
        throw BakeError (name + ": the splash rule needs its base " + file + "'s recorded edge (edge_npz and edge_tail)");
    for (const auto& slot : slotsV->array())
        for (const char* key : { "own_modes", "envelope_npz" })
            if (const auto* v = member (slot, key); v != nullptr && ! v->isNull())
                throw BakeError (name + ": the splash rule moves the bank only; its base " + file + " has an entry with " + key);
    const size_t n = static_cast<size_t> (nModes->number());
    const double sr = rate->number(), l1000 = log1000->number();
    const std::string owner = file + "'s";

    // A checked array of the base; with `ofN`, its last dimension n_modes.
    const auto checked = [&] (const json::Value* v, const std::string& where, size_t rank, bool ofN) {
        Array a = arrayAt (v, where, rank, name, owner, "splash");
        if (ofN && a.shape.back() != n)
            throw BakeError (name + ": " + owner + " " + where + " does not match its shape (n_modes per row)");
        return a;
    };
    const auto bank = [&] (const char* key) { return checked (member (*sharedV, key), std::string ("shared.") + key, 1, true); };
    const auto scatter = [&] (const char* key, bool positive) {
        Array a = arrayAt (member (rule, key), std::string ("derive.") + key, 1, name, "the part delta's", "splash");
        if (a.shape[0] != n)
            throw BakeError (name + ": the part delta's derive." + key + " does not have n_modes values");
        for (double x : a.data)
            if (! std::isfinite (x) || (positive && ! (x > 0.0)))
                throw BakeError (name + ": the part delta's derive." + key + " must hold finite numbers" + (positive ? " above 0" : ""));
        return a.data;
    };
    const double rf = value ("f_ratio"), rt = value ("t_ratio");
    const auto fj = scatter ("freq_scatter", true), tj = scatter ("t60_scatter", true), dbj = scatter ("level_scatter_db", false);
    const Array f = bank ("freq_hz"), t60 = bank ("t60_s");

    // 1. Frequency x f_ratio, the scatter, sorted rising; ring time / t_ratio, the scatter, by index.
    std::vector<double> f2 (n), t2 (n);
    for (size_t i = 0; i < n; ++i)
    {
        f2[i] = (f.data[i] * rf) * fj[i];
        t2[i] = (t60.data[i] / rt) * tj[i];
    }
    std::sort (f2.begin(), f2.end());
    // 2. Ring times above the median pulled toward it.
    std::vector<double> srt = t2;
    std::sort (srt.begin(), srt.end());
    const double med = n % 2 == 0 ? (srt[n / 2 - 1] + srt[n / 2]) / 2.0 : srt[n / 2];
    const double e = 1.0 - value ("tail_exp");
    for (auto& t : t2)
        if (t > med)
            t = t * std::pow (med / t, e);
    // 3. Per-mode level: the scatter, and the tilt above tilt_from_hz.
    const double tf = value ("tilt_from_hz"), tilt = value ("tilt_db_oct");
    std::vector<double> lvlJit (n), lvl (n);
    for (size_t i = 0; i < n; ++i)
    {
        lvlJit[i] = std::pow (10.0, dbj[i] / 20.0);
        lvl[i] = std::pow (10.0, (dbj[i] + tilt * std::log2 (std::max (f2[i], tf) / tf)) / 20.0);
    }

    // 4. The bank.
    Members shared = sharedV->object();
    put (shared, "freq_hz", arrayValue ({ { n }, f2 }));
    Array drift = bank ("drift_hz");
    for (auto& d : drift.data)
        d = d * rf;
    put (shared, "drift_hz", arrayValue (drift));
    for (const char* key : { "pk_t_bow_s", "pk_t_edge_s", "pk_t_edge_by_vel_s" })
    {
        const auto* v = member (*sharedV, key);
        if (v == nullptr || v->isNull())
            continue;
        const auto* shape = member (*v, "shape");
        Array a = checked (v, std::string ("shared.") + key, shape != nullptr && shape->isArray() ? shape->array().size() : 1, true);
        for (auto& x : a.data)
            x = x / rt;
        put (shared, key, arrayValue (a));
    }
    // The velocity tilt's band per mode: np.digitize(f', [500, 2000, 8000]).
    if (const auto* v = member (*sharedV, "vel_tilt_mode_band"); v != nullptr && ! v->isNull())
    {
        Array band = bank ("vel_tilt_mode_band");
        for (size_t i = 0; i < n; ++i)
            band.data[i] = double (int (f2[i] >= 500.0) + int (f2[i] >= 2000.0) + int (f2[i] >= 8000.0));
        put (shared, "vel_tilt_mode_band", arrayValue (band));
    }
    // The bow onset's band per mode: clip(searchsorted(edges, f', 'right') - 1, 0, len(edges) - 2).
    const auto* bowBand = member (*sharedV, "bow_onset_mode_band");
    const auto* bowEdges = member (*sharedV, "bow_onset_band_edges_hz");
    if (bowBand != nullptr && ! bowBand->isNull() && bowEdges != nullptr && ! bowEdges->isNull())
    {
        const Array edges = checked (bowEdges, "shared.bow_onset_band_edges_hz", 1, false);
        if (edges.data.size() < 2)
            throw BakeError (name + ": " + owner + " shared.bow_onset_band_edges_hz needs two edges or more");
        Array band = bank ("bow_onset_mode_band");
        for (size_t i = 0; i < n; ++i)
        {
            const long k = long (std::upper_bound (edges.data.begin(), edges.data.end(), f2[i]) - edges.data.begin()) - 1;
            band.data[i] = double (std::min (std::max (k, 0L), long (edges.data.size()) - 2));
        }
        put (shared, "bow_onset_mode_band", arrayValue (band));
    }
    // The excitations x lvl; 0 at or above f_max_hz (the modes stay in the bank).
    const double fMax = value ("f_max_hz");
    std::vector<bool> hi (n);
    for (size_t i = 0; i < n; ++i)
        hi[i] = f2[i] >= fMax;
    Array exc;
    for (const char* key : { "exc_norm", "edge_weight", "bell_weight" })
    {
        Array a = bank (key);
        for (size_t i = 0; i < n; ++i)
            a.data[i] = hi[i] ? 0.0 : a.data[i] * lvl[i];
        if (std::string (key) == "exc_norm")
            exc = a;
        else
            put (shared, key, arrayValue (a));
    }

    // 5. The recorded edge envelopes: up the bands as PITCH moves them, faster in time, the fade and the tilt.
    Members edge = z->object();
    const Array env = checked (member (*z, "envelopes"), "edge_npz.envelopes", 3, false);
    const size_t nv = env.shape[0], nfr = env.shape[1], nb = env.shape[2];
    if (nb == 0 || nfr < 11)
        throw BakeError (name + ": the splash rule needs " + owner + " edge envelopes with bands and 11 frames or more");
    Array bandIndex = checked (member (*z, "band_index"), "edge_npz.band_index", 1, true);
    for (size_t i = 0; i < n; ++i)
        bandIndex.data[i] = std::min (std::max (std::floor (3.0 * std::log2 (std::max (f2[i], 1.0) / 89.0899)), 0.0), double (nb - 1));
    put (edge, "band_index", arrayValue (bandIndex));
    const double s = -3.0 * std::log2 (rf);
    const auto* frameDur = member (*z, "frame_dur_s");
    const auto* onset = member (*z, "onset_s");
    if (frameDur == nullptr || ! frameDur->isNumber())
        throw BakeError (name + ": the splash rule needs " + owner + " edge_npz.frame_dur_s");
    if (onset == nullptr || ! onset->isNumber())
        throw BakeError (name + ": the splash rule needs " + owner + " edge_npz.onset_s");
    // ln of each frame's moved row, floored at 1e-30.
    std::vector<double> lg (nv * nfr * nb);
    for (size_t row = 0; row < nv * nfr; ++row)
    {
        const auto moved = shiftRow (env.data.data() + row * nb, nb, s);
        for (size_t b = 0; b < nb; ++b)
            lg[row * nb + b] = std::log (std::max (moved[b], 1e-30));
    }
    const double fd = frameDur->number(), f0 = value ("env_fade_from_s"), fdb = value ("env_fade_db_s"), ln10 = std::log (10.0);
    std::vector<double> tiltb (nb);
    for (size_t b = 0; b < nb; ++b)
    {
        const double fc = 89.0899 * std::pow (2.0, (double (b) + 0.5) / 3.0);
        tiltb[b] = tilt * std::log2 (std::max (fc, tf) / tf) / 20.0 * ln10;
    }
    Array env2 { env.shape, std::vector<double> (env.data.size()) };
    std::vector<double> slope (nb), row (nb);
    for (size_t v = 0; v < nv; ++v)
    {
        const double* last = lg.data() + (v * nfr + nfr - 1) * nb;
        const double* early = lg.data() + (v * nfr + nfr - 11) * nb;
        for (size_t b = 0; b < nb; ++b)
            slope[b] = (last[b] - early[b]) / 10.0;
        for (size_t k = 0; k < nfr; ++k)
        {
            const double pos = double (k) * rt;
            const size_t lo = std::min (static_cast<size_t> (std::floor (pos)), nfr - 1);
            const size_t h = std::min (lo + 1, nfr - 1);
            const double w = std::min (std::max (pos - double (lo), 0.0), 1.0);
            const double* a = lg.data() + (v * nfr + lo) * nb;
            const double* c = lg.data() + (v * nfr + h) * nb;
            for (size_t b = 0; b < nb; ++b)
                row[b] = pos > double (nfr - 1) ? last[b] + slope[b] * (pos - double (nfr - 1)) : a[b] * (1.0 - w) + c[b] * w;
            const double fade = std::max (double (k) * fd - f0, 0.0) * fdb / 20.0 * ln10;
            for (size_t b = 0; b < nb; ++b)
                env2.data[(v * nfr + k) * nb + b] = std::exp ((row[b] - fade) + tiltb[b]);
        }
    }
    put (edge, "envelopes", arrayValue (env2));
    if (const auto* rc = member (*z, "rms_correction"); rc != nullptr && ! rc->isNull())
    {
        const Array a = checked (rc, "edge_npz.rms_correction", 1, false);
        if (! a.data.empty())
            put (edge, "rms_correction", arrayValue ({ a.shape, shiftRow (a.data.data(), a.data.size(), s) }));
    }
    put (edge, "onset_s", json::Value::makeNumber (onset->number() / rt));
    Array velw = checked (member (*z, "velw"), "edge_npz.velw", 2, true);
    for (size_t r = 0; r < velw.shape[0]; ++r)
        for (size_t i = 0; i < n; ++i)
            velw.data[r * n + i] = hi[i] ? 0.0 : velw.data[r * n + i] * lvlJit[i];
    put (edge, "velw", arrayValue (velw));

    // 6. The edge tail, faster in time.
    Members tail = et->object();
    const auto* start = member (*et, "start_s");
    if (start == nullptr || ! start->isNumber())
        throw BakeError (name + ": the splash rule needs " + owner + " edge_tail.start_s");
    put (tail, "start_s", json::Value::makeNumber (start->number() / rt));
    Array times = checked (member (*et, "times_s"), "edge_tail.times_s", 1, false);
    for (auto& t : times.data)
        t = t / rt;
    put (tail, "times_s", arrayValue (times));

    // 7. The TIP: the bow's excitation tilted about tip_pivot_hz, every ring time x tip_t60_scale, the steps.
    const double tt = value ("tip_tilt_db_oct"), pv = value ("tip_pivot_hz"), tipScale = value ("tip_t60_scale");
    for (size_t i = 0; i < n; ++i)
        exc.data[i] = exc.data[i] * std::pow (10.0, tt * std::log2 (std::max (f2[i], 20.0) / pv) / 20.0);
    put (shared, "exc_norm", arrayValue (exc));
    std::vector<double> t3 (n);
    for (size_t i = 0; i < n; ++i)
        t3[i] = t2[i] * tipScale;
    put (shared, "t60_s", arrayValue ({ { n }, t3 }));
    bank ("mode_step_re");
    bank ("mode_step_im");
    constexpr double kPi = 3.141592653589793;
    std::vector<double> stepRe (n), stepIm (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double mag = std::exp (-l1000 / (t3[i] * sr));
        const double ang = 2.0 * kPi * f2[i] / sr;
        stepRe[i] = mag * std::cos (ang);
        stepIm[i] = mag * std::sin (ang);
    }
    put (shared, "mode_step_re", arrayValue ({ { n }, stepRe }));
    put (shared, "mode_step_im", arrayValue ({ { n }, stepIm }));

    Members root = base.object();
    put (root, "shared", json::Value::makeObject (std::move (shared)));
    put (root, "edge_npz", json::Value::makeObject (std::move (edge)));
    put (root, "edge_tail", json::Value::makeObject (std::move (tail)));
    return root;
}

// ---------------------------------------------------------------------------------------------------------------
// The china rule (`derive`, rule "china"; docs/PORT_MAP.md, "18\" CHINA LOW"): a smaller, higher, faster china from the
// base's bank and recorded edge, every mode keeping its own edge envelope band, as the project session's
// china_rule_ref.py makes it, in its order of operations (tools/make_part_delta.py's derive_china mirrors it). Its log,
// exp, pow and cos make the ring times, the excitations, the steps and the edge's velocity weights and envelopes to
// within the last bits of the maths library.

// 0 at or below 0, 1 at or above 1, x^2 (3 - 2x) between.
double smoothstep (double x)
{
    return x <= 0.0 ? 0.0 : x >= 1.0 ? 1.0 : x * x * (3.0 - 2.0 * x);
}

// The first frame of the largest value among frames 0 .. count - 1 of band b of one velocity row (frames x bands, ln).
double peakFrame (const double* rowLog, size_t count, size_t bands, size_t b)
{
    size_t best = 0;
    for (size_t k = 1; k < count; ++k)
        if (rowLog[k * bands + b] > rowLog[best * bands + b])
            best = k;
    return static_cast<double> (best);
}

Members deriveChina (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kChinaKeys, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "china")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + ", not the china rule \"china\"");
    const auto number = [&] (const json::Value* v, const std::string& where, bool positive) {
        if (v == nullptr || ! v->isNumber() || ! std::isfinite (v->number()) || (positive && ! (v->number() > 0.0)))
            throw BakeError (name + ": the part delta's " + where + " must be a number" + (positive ? " above 0" : ""));
        return v->number();
    };
    const auto value = [&] (const char* key) { return number (member (rule, key), std::string ("derive.") + key, among (key, kChinaPositive)); };
    for (const char* key : kChinaValues)
        value (key);
    // The voicing's band gains: [lo_hz, hi_hz, db] each.
    struct BandGain
    {
        double lo, hi, db;
    };
    std::vector<BandGain> gains;
    const auto* gainsV = member (rule, "voice_gains");
    if (gainsV == nullptr || ! gainsV->isArray())
        throw BakeError (name + ": the part delta's derive.voice_gains must be a list of [lo_hz, hi_hz, db]");
    for (const auto& g : gainsV->array())
    {
        if (! g.isArray() || g.array().size() != 3)
            throw BakeError (name + ": the part delta's derive.voice_gains must be a list of [lo_hz, hi_hz, db]");
        gains.push_back ({ number (&g.array()[0], "derive.voice_gains lo_hz", true), number (&g.array()[1], "derive.voice_gains hi_hz", true),
                           number (&g.array()[2], "derive.voice_gains db", false) });
    }
    // The explosive edge's values.
    const auto* explode = member (rule, "explode");
    checkObject (explode, "derive.explode", kChinaExplode, name);
    const auto xe = [&] (const char* key) {
        return number (member (*explode, key), std::string ("derive.explode.") + key, among (key, kChinaExplodePositive));
    };
    for (const char* key : kChinaExplode)
        xe (key);
    if (! (xe ("v_from") < 1.0))
        throw BakeError (name + ": the part delta's derive.explode.v_from must be below 1");
    if (! (xe ("f_full_hz") > xe ("f_from_hz")))
        throw BakeError (name + ": the part delta's derive.explode.f_full_hz must be above its f_from_hz");
    for (const char* key : kNotForChinaRule)
        if (const auto* v = member (base, key); v != nullptr && ! v->isNull())
            throw BakeError (name + ": the china rule derives a cymbal of one bank; its base " + file + " has a " + key + " block");
    const auto* nModes = member (base, "n_modes");
    const auto* rate = member (base, "sample_rate");
    const auto* sharedV = member (base, "shared");
    const auto* slotsV = member (base, "slots");
    const auto* constants = member (base, "constants");
    const auto* log1000 = constants == nullptr ? nullptr : member (*constants, "log1000");
    if (nModes == nullptr || ! nModes->isNumber() || ! (nModes->number() >= 1.0) || nModes->number() != std::floor (nModes->number())
        || rate == nullptr || ! rate->isNumber() || sharedV == nullptr || ! sharedV->isObject() || slotsV == nullptr
        || ! slotsV->isArray() || log1000 == nullptr || ! log1000->isNumber())
        throw BakeError (name + ": the china rule needs its base " + file + "'s n_modes, sample_rate, constants.log1000, shared and slots");
    const auto* z = member (base, "edge_npz");
    const auto* et = member (base, "edge_tail");
    if (z == nullptr || ! z->isObject() || z->object().empty() || et == nullptr || ! et->isObject() || et->object().empty())
        throw BakeError (name + ": the china rule needs its base " + file + "'s recorded edge (edge_npz and edge_tail)");
    for (const auto& slot : slotsV->array())
        for (const char* key : { "own_modes", "envelope_npz" })
            if (const auto* v = member (slot, key); v != nullptr && ! v->isNull())
                throw BakeError (name + ": the china rule moves the bank only; its base " + file + " has an entry with " + key);
    const size_t n = static_cast<size_t> (nModes->number());
    const double sr = rate->number(), l1000 = log1000->number();
    const std::string owner = file + "'s";
    // The detuned modes: [mode index, factor] each.
    std::vector<std::pair<size_t, double>> detune;
    const auto* detuneV = member (rule, "detune");
    const std::string detuneShape = ": the part delta's derive.detune must be a list of [mode index (0 to n_modes - 1), factor]";
    if (detuneV == nullptr || ! detuneV->isArray())
        throw BakeError (name + detuneShape);
    for (const auto& d : detuneV->array())
    {
        if (! d.isArray() || d.array().size() != 2 || ! d.array()[0].isNumber())
            throw BakeError (name + detuneShape);
        const double i = d.array()[0].number();
        if (! (i >= 0.0 && i < static_cast<double> (n)) || i != std::floor (i))
            throw BakeError (name + detuneShape);
        detune.emplace_back (static_cast<size_t> (i), number (&d.array()[1], "derive.detune factor", true));
    }

    // A checked array of the base; with `ofN`, its last dimension n_modes.
    const auto checked = [&] (const json::Value* v, const std::string& where, size_t rank, bool ofN) {
        Array a = arrayAt (v, where, rank, name, owner, "china");
        if (ofN && a.shape.back() != n)
            throw BakeError (name + ": " + owner + " " + where + " does not match its shape (n_modes per row)");
        return a;
    };
    const auto bank = [&] (const char* key) { return checked (member (*sharedV, key), std::string ("shared.") + key, 1, true); };
    const auto scatter = [&] (const char* key, bool positive) {
        Array a = arrayAt (member (rule, key), std::string ("derive.") + key, 1, name, "the part delta's", "china");
        if (a.shape[0] != n)
            throw BakeError (name + ": the part delta's derive." + key + " does not have n_modes values");
        for (double x : a.data)
            if (! std::isfinite (x) || (positive && ! (x > 0.0)))
                throw BakeError (name + ": the part delta's derive." + key + " must hold finite numbers" + (positive ? " above 0" : ""));
        return a.data;
    };
    const double rf = value ("f_ratio"), rt = value ("t_ratio"), atk = value ("attack");
    const auto fj = scatter ("freq_scatter", true), tj = scatter ("t60_scatter", true), dbj = scatter ("level_scatter_db", false);
    const Array f = bank ("freq_hz"), t60 = bank ("t60_s");

    // 1. Frequency x f_ratio, the scatter, sorted rising; ring time / t_ratio, the scatter, by index; ring times above
    //    the median pulled toward it.
    std::vector<double> f2 (n), t2 (n);
    for (size_t i = 0; i < n; ++i)
    {
        f2[i] = (f.data[i] * rf) * fj[i];
        t2[i] = (t60.data[i] / rt) * tj[i];
    }
    std::sort (f2.begin(), f2.end());
    std::vector<double> srt = t2;
    std::sort (srt.begin(), srt.end());
    const double med = n % 2 == 0 ? (srt[n / 2 - 1] + srt[n / 2]) / 2.0 : srt[n / 2];
    const double e = 1.0 - value ("tail_exp");
    for (auto& t : t2)
        if (t > med)
            t = t * std::pow (med / t, e);
    // 2. Per-mode level: the scatter (no tilt).
    std::vector<double> lvl (n);
    for (size_t i = 0; i < n; ++i)
        lvl[i] = std::pow (10.0, dbj[i] / 20.0);

    // 3. The bank: drift, the onset peak times (the edge's faster by attack), the excitations x lvl, 0 at or above
    //    f_max_hz (the modes stay in the bank).
    Members shared = sharedV->object();
    Array drift = bank ("drift_hz");
    for (auto& d : drift.data)
        d = d * rf;
    put (shared, "drift_hz", arrayValue (drift));
    for (const char* key : { "pk_t_bow_s", "pk_t_edge_s", "pk_t_edge_by_vel_s" })
    {
        const auto* v = member (*sharedV, key);
        if (v == nullptr || v->isNull())
            continue;
        const auto* shape = member (*v, "shape");
        Array a = checked (v, std::string ("shared.") + key, shape != nullptr && shape->isArray() ? shape->array().size() : 1, true);
        const double by = rt * (std::strstr (key, "edge") != nullptr ? atk : 1.0);
        for (auto& x : a.data)
            x = x / by;
        put (shared, key, arrayValue (a));
    }
    const double fMax = value ("f_max_hz");
    std::vector<bool> hi (n);
    for (size_t i = 0; i < n; ++i)
        hi[i] = f2[i] >= fMax;
    std::vector<Array> exc;
    for (const char* key : { "exc_norm", "edge_weight", "bell_weight" })
    {
        Array a = bank (key);
        for (size_t i = 0; i < n; ++i)
            a.data[i] = hi[i] ? 0.0 : a.data[i] * lvl[i];
        exc.push_back (std::move (a));
    }

    // 4. The recorded edge envelopes, every band in its place (band_index and rms_correction unchanged): each band's
    //    rise to its peak t_ratio x attack faster, the rest t_ratio faster; the fade. In ln, as D.
    Members edge = z->object();
    const Array env = checked (member (*z, "envelopes"), "edge_npz.envelopes", 3, false);
    const size_t nv = env.shape[0], nfr = env.shape[1], nb = env.shape[2];
    if (nb != kChinaBands)
        throw BakeError (name + ": the china rule reads " + std::to_string (kChinaBands)
                         + " edge envelope bands (a tenth of a decade each from 100 Hz); " + owner + " edge envelopes have "
                         + std::to_string (nb));
    if (nfr < 11)
        throw BakeError (name + ": the china rule needs " + owner + " edge envelopes with 11 frames or more");
    checked (member (*z, "band_index"), "edge_npz.band_index", 1, true);
    const auto* frameDur = member (*z, "frame_dur_s");
    const auto* onset = member (*z, "onset_s");
    if (frameDur == nullptr || ! frameDur->isNumber())
        throw BakeError (name + ": the china rule needs " + owner + " edge_npz.frame_dur_s");
    if (onset == nullptr || ! onset->isNumber())
        throw BakeError (name + ": the china rule needs " + owner + " edge_npz.onset_s");
    const Array vel = checked (member (*z, "velocities"), "edge_npz.velocities", 1, false);
    if (vel.data.size() != nv)
        throw BakeError (name + ": " + owner + " edge_npz.velocities does not have one velocity per envelope row");
    const double fd = frameDur->number();
    if (! (fd > 0.0))
        throw BakeError (name + ": the china rule needs " + owner + " edge_npz.frame_dur_s above 0");
    // round() as Python's, half to even (std::nearbyint in the default rounding mode).
    const double searchFrames = std::max (1.0, std::nearbyint (value ("peak_search_s") / fd)), explodeFrames = std::nearbyint (0.5 / fd);
    if (! (searchFrames <= double (nfr)) || ! (explodeFrames >= 1.0 && explodeFrames <= double (nfr)))
    {
        char counts[64];
        std::snprintf (counts, sizeof counts, "%g and %g", searchFrames, explodeFrames);
        throw BakeError (name + ": the china rule's peak searches (" + counts + " frames) need " + owner
                         + " edge envelopes to have that many frames, one or more (they have " + std::to_string (nfr) + ")");
    }
    const size_t nsearch = static_cast<size_t> (searchFrames), ns2 = static_cast<size_t> (explodeFrames);
    std::vector<double> lg (env.data.size());
    for (size_t i = 0; i < lg.size(); ++i)
        lg[i] = std::log (std::max (env.data[i], 1e-30));
    const double f0 = value ("env_fade_from_s"), fdb = value ("env_fade_db_s"), ln10 = std::log (10.0);
    const double fast = rt * atk;
    std::vector<double> dl (env.data.size());
    for (size_t v = 0; v < nv; ++v)
    {
        const double* L = lg.data() + v * nfr * nb;
        for (size_t b = 0; b < nb; ++b)
        {
            const double tp = peakFrame (L, nsearch, nb, b);
            const double last = L[(nfr - 1) * nb + b];
            const double slope = (last - L[(nfr - 11) * nb + b]) / 10.0;
            for (size_t k = 0; k < nfr; ++k)
            {
                const double kf = double (k) * fast;
                const double pos = kf < tp ? kf : tp + (double (k) - tp / fast) * rt;
                const size_t lo = std::min (static_cast<size_t> (std::floor (pos)), nfr - 1);
                const size_t h = std::min (lo + 1, nfr - 1);
                const double w = std::min (std::max (pos - double (lo), 0.0), 1.0);
                const double x = pos > double (nfr - 1) ? last + slope * (pos - double (nfr - 1)) : L[lo * nb + b] * (1.0 - w) + L[h * nb + b] * w;
                dl[(v * nfr + k) * nb + b] = x - std::max (double (k) * fd - f0, 0.0) * fdb / 20.0 * ln10;
            }
        }
    }
    put (edge, "onset_s", json::Value::makeNumber (onset->number() / rt));
    Array velw = checked (member (*z, "velw"), "edge_npz.velw", 2, true);
    for (size_t r = 0; r < velw.shape[0]; ++r)
        for (size_t i = 0; i < n; ++i)
            velw.data[r * n + i] = hi[i] ? 0.0 : velw.data[r * n + i] * lvl[i];
    Members tail = et->object();
    const auto* start = member (*et, "start_s");
    if (start == nullptr || ! start->isNumber())
        throw BakeError (name + ": the china rule needs " + owner + " edge_tail.start_s");
    put (tail, "start_s", json::Value::makeNumber (start->number() / rt));
    Array times = checked (member (*et, "times_s"), "edge_tail.times_s", 1, false);
    for (auto& t : times.data)
        t = t / rt;
    put (tail, "times_s", arrayValue (times));

    // 5. The voicing: the band gains on every excitation, then the listed modes detuned; the ring times, the steps and
    //    the bands from the detuned frequencies.
    constexpr double kPi = 3.141592653589793;
    std::vector<double> g (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double x = std::log2 (std::max (f2[i], 1.0));
        double total = 0.0;
        for (const auto& bg : gains)
        {
            const double up = std::min (std::max ((x - (std::log2 (bg.lo) - 0.25)) / 0.5, 0.0), 1.0);
            const double dn = std::min (std::max (((std::log2 (bg.hi) + 0.25) - x) / 0.5, 0.0), 1.0);
            total += bg.db * (0.5 - 0.5 * std::cos (kPi * std::min (up, dn)));
        }
        g[i] = std::pow (10.0, total / 20.0);
    }
    const char* const excKeys[] = { "exc_norm", "edge_weight", "bell_weight" };
    for (size_t k = 0; k < 3; ++k)
    {
        for (size_t i = 0; i < n; ++i)
            exc[k].data[i] = exc[k].data[i] * g[i];
        put (shared, excKeys[k], arrayValue (exc[k]));
    }
    for (size_t r = 0; r < velw.shape[0]; ++r)
        for (size_t i = 0; i < n; ++i)
            velw.data[r * n + i] = velw.data[r * n + i] * g[i];
    put (edge, "velw", arrayValue (velw));
    std::vector<double> f3 = f2;
    for (const auto& [i, r] : detune)
        f3[i] = f2[i] * r;
    put (shared, "freq_hz", arrayValue ({ { n }, f3 }));
    put (shared, "t60_s", arrayValue ({ { n }, t2 }));
    bank ("mode_step_re");
    bank ("mode_step_im");
    std::vector<double> stepRe (n), stepIm (n);
    for (size_t i = 0; i < n; ++i)
    {
        stepRe[i] = std::exp (-l1000 / (t2[i] * sr)) * std::cos (2.0 * kPi * f3[i] / sr);
        stepIm[i] = std::exp (-l1000 / (t2[i] * sr)) * std::sin (2.0 * kPi * f3[i] / sr);
    }
    put (shared, "mode_step_re", arrayValue ({ { n }, stepRe }));
    put (shared, "mode_step_im", arrayValue ({ { n }, stepIm }));
    // The velocity tilt's band per mode: np.digitize(f, [500, 2000, 8000]).
    if (const auto* v = member (*sharedV, "vel_tilt_mode_band"); v != nullptr && ! v->isNull())
    {
        Array band = bank ("vel_tilt_mode_band");
        for (size_t i = 0; i < n; ++i)
            band.data[i] = double (int (f3[i] >= 500.0) + int (f3[i] >= 2000.0) + int (f3[i] >= 8000.0));
        put (shared, "vel_tilt_mode_band", arrayValue (band));
    }
    // The bow onset's band per mode: clip(searchsorted(edges, f, 'right') - 1, 0, len(edges) - 2).
    const auto* bowBand = member (*sharedV, "bow_onset_mode_band");
    const auto* bowEdges = member (*sharedV, "bow_onset_band_edges_hz");
    if (bowBand != nullptr && ! bowBand->isNull() && bowEdges != nullptr && ! bowEdges->isNull())
    {
        const Array edges = checked (bowEdges, "shared.bow_onset_band_edges_hz", 1, false);
        if (edges.data.size() < 2)
            throw BakeError (name + ": " + owner + " shared.bow_onset_band_edges_hz needs two edges or more");
        Array band = bank ("bow_onset_mode_band");
        for (size_t i = 0; i < n; ++i)
        {
            const long k = long (std::upper_bound (edges.data.begin(), edges.data.end(), f3[i]) - edges.data.begin()) - 1;
            band.data[i] = double (std::min (std::max (k, 0L), long (edges.data.size()) - 2));
        }
        put (shared, "bow_onset_mode_band", arrayValue (band));
    }

    // 6. The explosive edge, on the envelopes of step 4 as written (exp, then ln again): in the upper velocity rows and
    //    bands, the highs' fall slower and a swell on top; then exp.
    const double vFrom = xe ("v_from"), fFrom = xe ("f_from_hz"), fFull = xe ("f_full_hz"), bandScale = xe ("band_f_scale");
    const double xAttack = xe ("attack"), xFall = xe ("fall"), swellDb = xe ("swell_db");
    const double rise = xe ("swell_rise_s"), hold = xe ("swell_hold_s"), tau = xe ("swell_tau_s");
    std::vector<double> wv (nv), hb (nb);
    for (size_t v = 0; v < nv; ++v)
        wv[v] = smoothstep ((vel.data[v] - vFrom) / (1.0 - vFrom));
    for (size_t b = 0; b < nb; ++b)
    {
        const double fc = std::pow (10.0, (double (b) + 20.5) / 10.0) * bandScale;
        hb[b] = smoothstep ((std::log2 (fc) - std::log2 (fFrom)) / (std::log2 (fFull) - std::log2 (fFrom)));
    }
    std::vector<double> el (dl.size());
    for (size_t i = 0; i < el.size(); ++i)
        el[i] = std::log (std::max (std::exp (dl[i]), 1e-30));
    std::vector<double> out = el;
    for (size_t v = 0; v < nv; ++v)
    {
        const double* E = el.data() + v * nfr * nb;
        for (size_t b = 0; b < nb; ++b)
        {
            const double x = wv[v] * hb[b];
            if (x <= 0.0)
                continue;
            const double fa = 1.0 + (xAttack - 1.0) * x, fdc = 1.0 + (xFall - 1.0) * x;
            const double tp = peakFrame (E, ns2, nb, b);
            const double last = E[(nfr - 1) * nb + b];
            const double slope = (last - E[(nfr - 11) * nb + b]) / 10.0;
            for (size_t k = 0; k < nfr; ++k)
            {
                const double kf = double (k) * fa;
                const double pos = kf < tp ? kf : tp + (double (k) - tp / fa) * fdc;
                const size_t lo = std::min (static_cast<size_t> (std::floor (pos)), nfr - 1);
                const size_t h = std::min (lo + 1, nfr - 1);
                const double w = std::min (std::max (pos - double (lo), 0.0), 1.0);
                const double c = pos > double (nfr - 1) ? last + slope * (pos - double (nfr - 1)) : E[lo * nb + b] * (1.0 - w) + E[h * nb + b] * w;
                const double t = double (k) * fd;
                const double u = std::min (std::max (t / rise, 0.0), 1.0);
                const double shape = t <= hold ? u * u * (3.0 - 2.0 * u) : std::exp (-(t - hold) / tau);
                out[(v * nfr + k) * nb + b] = c + (swellDb * x * shape + 0.0 * x) / 20.0 * ln10;
            }
        }
    }
    for (auto& o : out)
        o = std::exp (o);
    put (edge, "envelopes", arrayValue ({ env.shape, std::move (out) }));

    Members root = base.object();
    put (root, "shared", json::Value::makeObject (std::move (shared)));
    put (root, "edge_npz", json::Value::makeObject (std::move (edge)));
    put (root, "edge_tail", json::Value::makeObject (std::move (tail)));
    // 7. The sizzle chain, measured on the base's bank: removed.
    erase (root, "chain");
    return root;
}

// The hats rule (`derive`, rule "hats"; docs/PORT_MAP.md, "15\" RAVEN HIHATS"): a pair of hi-hats re-voiced from the
// base's hi-hat block, its modes as they are, in the order of operations of tools/make_part_delta.py's derive_hats (its
// derive.description says each step). Its pow, log10 and exp make the knots' weights and envelopes, to within the last
// bits of the maths library.
Members deriveHats (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kHatsKeys, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "hats")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + ", not the hats rule \"hats\"");
    const auto value = [&] (const char* key) {
        const auto* v = member (rule, key);
        const bool above = among (key, kHatsPositive);
        if (v == nullptr || ! v->isNumber() || ! std::isfinite (v->number()) || v->number() < 0.0 || (above && ! (v->number() > 0.0)))
            throw BakeError (name + ": the part delta's derive." + key + " must be a number " + (above ? "above 0" : "0 or above"));
        return v->number();
    };
    for (const char* key : kHatsValues)
        value (key);
    if (! (value ("flatten_to_hz") > value ("flatten_from_hz")))
        throw BakeError (name + ": the part delta's derive.flatten_to_hz must be above its flatten_from_hz");
    std::vector<double> g;
    const auto* gainsV = member (rule, "band_gains_db");
    if (gainsV != nullptr && gainsV->isArray())
        for (const auto& x : gainsV->array())
            g.push_back (x.isNumber() && std::isfinite (x.number()) ? x.number() : std::nan (""));
    if (g.size() != kHatsBands || std::any_of (g.begin(), g.end(), [] (double x) { return std::isnan (x); }))
        throw BakeError (name + ": the part delta's derive.band_gains_db must be " + std::to_string (kHatsBands) + " numbers");
    for (const char* key : kNotForHatsRule)
        if (const auto* v = member (base, key); v != nullptr && ! v->isNull())
            throw BakeError (name + ": the hats rule derives hi-hats of one bank; its base " + file + " has a " + key + " block");
    const auto* nModes = member (base, "n_modes");
    const auto* sharedV = member (base, "shared");
    const auto* hihatV = member (base, "hihat");
    if (nModes == nullptr || ! nModes->isNumber() || sharedV == nullptr || ! sharedV->isObject() || hihatV == nullptr || ! hihatV->isObject())
        throw BakeError (name + ": the hats rule needs its base " + file + "'s n_modes, shared and hihat block");
    const auto* hhFormat = member (*hihatV, "format");
    const auto* hhBands = member (*hihatV, "bands");
    const auto* knotsV = member (*hihatV, "knots");
    if (hhFormat == nullptr || ! hhFormat->isString() || hhFormat->string() != "cymbalis-hihat-1" || hhBands == nullptr
        || ! hhBands->isNumber() || hhBands->number() != double (kHatsBands) || knotsV == nullptr || ! knotsV->isArray())
        throw BakeError (name + ": the hats rule needs its base " + file + "'s hi-hat block (cymbalis-hihat-1, 22 bands, knots)");
    const size_t n = static_cast<size_t> (nModes->number());
    const std::string owner = file + "'s";
    const Array f = arrayAt (member (*sharedV, "freq_hz"), "shared.freq_hz", 1, name, owner, "hats");
    const Array bandA = arrayAt (member (*hihatV, "mode_band"), "hihat.mode_band", 1, name, owner, "hats");
    if (f.data.size() != n || bandA.data.size() != n)
        throw BakeError (name + ": " + file + "'s hihat.mode_band must give each of its " + std::to_string (n) + " modes a band");
    std::vector<size_t> band (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double b = bandA.data[i];
        if (! (b >= 0.0 && b < double (kHatsBands)) || b != std::floor (b))
            throw BakeError (name + ": " + file + "'s hihat.mode_band must give each of its modes a band 0 .. 21");
        band[i] = static_cast<size_t> (b);
    }
    const double lo = value ("flatten_from_hz"), hi = value ("flatten_to_hz"), p = value ("flatten_exponent");
    std::vector<bool> flat (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double centre = 11404.0 * std::pow (2.0, (double (band[i]) - 21.0) / 3.0) * std::pow (2.0, 1.0 / 6.0);
        flat[i] = lo < centre && centre < hi;
    }
    std::vector<double> gl (kHatsBands);
    for (size_t b = 0; b < kHatsBands; ++b)
        gl[b] = std::pow (10.0, g[b] / 20.0);
    const double within = std::pow (10.0, -value ("pair_within_db") / 20.0), pairHz = value ("pair_hz");
    const double sigma = value ("smooth_sigma_frames"), keep = value ("smooth_keep_frames"), fade = value ("smooth_fade_frames");
    std::vector<double> taps;
    if (sigma > 0.0)
    {
        const int r = static_cast<int> (4.0 * sigma + 0.5);
        for (int x = -r; x <= r; ++x)
            taps.push_back (std::exp (-0.5 / (sigma * sigma) * double (x * x)));
        double total = 0.0;
        for (double t : taps)
            total += t;
        for (double& t : taps)
            t = t / total;
    }
    const auto smoothRow = [&] (double* row, size_t frames) {
        double top = 0.0;
        for (size_t k = 0; k < frames; ++k)
            top = std::max (top, std::abs (row[k]));
        if (! (top > 0.0))
            return;
        size_t i = 0;
        while (std::abs (row[i]) != top)
            ++i;
        const double floor = top * 1e-6;
        const size_t m = frames - i;
        std::vector<double> d (m);
        for (size_t k = 0; k < m; ++k)
            d[k] = 20.0 * std::log10 (std::max (std::abs (row[i + k]), floor));
        const long r = long (taps.size() / 2);
        for (size_t k = 0; k < m; ++k)
        {
            double acc = 0.0;
            for (size_t j = 0; j < taps.size(); ++j)
                acc += taps[j] * d[size_t (std::min (std::max (long (k) + long (j) - r, 0L), long (m) - 1))];
            const double u = std::min (std::max ((double (k) - keep) / fade, 0.0), 1.0);
            const double x = row[i + k];
            if (std::abs (x) <= floor)
                row[i + k] = 0.0;
            else
            {
                const double v = std::pow (10.0, ((1.0 - u) * d[k] + u * acc) / 20.0);
                row[i + k] = x > 0.0 ? v : -v;
            }
        }
    };
    const auto unitBands = [&] (std::vector<double>& w) {
        std::vector<double> energy (kHatsBands, 0.0), norm (kHatsBands);
        for (size_t i = 0; i < n; ++i)
            energy[band[i]] += w[i] * w[i];
        for (size_t b = 0; b < kHatsBands; ++b)
            norm[b] = std::sqrt (energy[b]);
        for (size_t i = 0; i < n; ++i)
            if (norm[band[i]] > 0.0)
                w[i] = w[i] / norm[band[i]];
    };
    std::vector<json::Value> knots;
    for (const auto& kv : knotsV->array())
    {
        if (! kv.isObject())
            throw BakeError (name + ": " + file + "'s hihat knots must be objects");
        const auto* idV = member (kv, "id");
        const std::string kid = idV != nullptr && idV->isString() ? idV->string() : std::string ("?");
        Members k = kv.object();
        // 1. The weights flattened.
        std::vector<std::pair<const char*, Array>> weights;
        for (const char* key : { "weights", "weights_free" })
        {
            const auto* v = member (kv, key);
            if (v == nullptr || v->isNull())
                continue;
            Array w = arrayAt (v, "hihat knot " + kid + " " + key, 1, name, owner, "hats");
            if (w.data.size() != n)
                throw BakeError (name + ": " + file + "'s hihat knot " + kid + " " + key + " has not its " + std::to_string (n) + " modes");
            for (size_t i = 0; i < n; ++i)
            {
                w.data[i] = std::abs (w.data[i]);
                if (flat[i])
                    w.data[i] = std::pow (w.data[i], p);
            }
            unitBands (w.data);
            weights.emplace_back (key, std::move (w));
        }
        // 2. The envelopes smoothed and voiced, the levels voiced.
        std::vector<double> peak (kHatsBands, 0.0);
        for (const char* key : { "stick", "raw", "stick_free" })
        {
            const auto* v = member (kv, key);
            if (v == nullptr || v->isNull())
                continue;
            Array e = arrayAt (v, "hihat knot " + kid + " " + key, 2, name, owner, "hats");
            const size_t rows = e.shape[0], frames = e.shape[1];
            if (rows != kHatsBands)
                throw BakeError (name + ": " + file + "'s hihat knot " + kid + " " + key + " has not 22 bands");
            for (size_t b = 0; b < rows; ++b)
            {
                double* row = e.data.data() + b * frames;
                if (! taps.empty())
                    smoothRow (row, frames);
                for (size_t q = 0; q < frames; ++q)
                    row[q] = row[q] * gl[b];
                if (std::strcmp (key, "stick") == 0 && frames > 0)
                    peak[b] = *std::max_element (row, row + frames);
            }
            put (k, key, arrayValue (e));
        }
        Array lv = arrayAt (member (kv, "level_db"), "hihat knot " + kid + " level_db", 1, name, owner, "hats");
        if (lv.data.size() != kHatsBands)
            throw BakeError (name + ": " + file + "'s hihat knot " + kid + " level_db has not 22 bands");
        for (size_t b = 0; b < kHatsBands; ++b)
            lv.data[b] = lv.data[b] + g[b];
        put (k, "level_db", arrayValue (lv));
        // 3. The close pairs.
        for (auto& [key, w] : weights)
        {
            std::vector<double> amp (n);
            for (size_t i = 0; i < n; ++i)
                amp[i] = w.data[i] * peak[band[i]];
            for (bool removed = true; removed;)
            {
                removed = false;
                size_t a = n;
                for (size_t c = 0; c < n && ! removed; ++c)
                {
                    if (! (w.data[c] > 0.0))
                        continue;
                    if (a < n)
                    {
                        const double big = std::max (amp[a], amp[c]);
                        if (f.data[c] - f.data[a] < pairHz && std::min (amp[a], amp[c]) > big * within)
                        {
                            const size_t j = amp[a] < amp[c] ? a : c;
                            w.data[j] = 0.0;
                            amp[j] = 0.0;
                            removed = true;
                        }
                    }
                    a = c;
                }
            }
            unitBands (w.data);
            put (k, key, arrayValue (w));
        }
        knots.push_back (json::Value::makeObject (std::move (k)));
    }
    Members hihat = hihatV->object();
    put (hihat, "knots", json::Value::makeArray (std::move (knots)));
    Members root = base.object();
    put (root, "hihat", json::Value::makeObject (std::move (hihat)));
    return root;
}

// ---------------------------------------------------------------------------------------------------------------
// The hats-voice rule (`derive`, rule "hats-voice"; docs/PORT_MAP.md, "15\" RAVEN HIHATS from 14\" THIN DARK HI
// HATS"): a pair of hi-hats made from the base's hi-hat block, every knot's raw envelope in it, and baked again as
// tools/bake_hihat.py bakes, in the order of operations of tools/make_part_delta.py's derive_hats_voice (its
// derive.description says each step). Its log, exp, pow, log10, cos and sin, the sums through interpolation, the
// band rates' fits and the bell's norms make every array it computes, to within the last bits of the maths library.

// np.interp at one x (xp rising): fp[0] below, fp[n - 1] (or `right`, when `hasRight`) above (tools/make_part_delta.py,
// hv_interp).
double hvInterp (double x, const std::vector<double>& xp, const std::vector<double>& fp, bool hasRight = false, double right = 0.0)
{
    const size_t n = xp.size();
    if (x < xp[0])
        return fp[0];
    if (x > xp[n - 1])
        return hasRight ? right : fp[n - 1];
    if (x == xp[n - 1])
        return fp[n - 1];
    size_t lo = 0, hi = n - 1;
    while (hi - lo > 1)
    {
        const size_t mid = (lo + hi) / 2;
        if (xp[mid] <= x)
            lo = mid;
        else
            hi = mid;
    }
    const double slope = (fp[lo + 1] - fp[lo]) / (xp[lo + 1] - xp[lo]);
    return slope * (x - xp[lo]) + fp[lo];
}

double hvNorm (const std::vector<double>& v)
{
    double s = 0.0;
    for (double x : v)
        s += x * x;
    return std::sqrt (s);
}

using Rows = std::vector<std::vector<double>>; // bands x frames

// Each band after `keep` frames played scale[b] x as long, in log amplitude (floor 1e-12), interpolated; past its end
// log `right` (hasRight) or the last value held (hv_timewarp).
Rows hvTimewarp (const Rows& rows, const std::vector<double>& scale, size_t keep, bool hasRight, double right)
{
    const size_t frames = rows[0].size();
    const double most = *std::max_element (scale.begin(), scale.end());
    const size_t total = keep + static_cast<size_t> (std::ceil (double (frames - keep) * most));
    std::vector<double> xp (frames);
    for (size_t k = 0; k < frames; ++k)
        xp[k] = double (k);
    Rows out;
    for (size_t b = 0; b < rows.size(); ++b)
    {
        const double s = scale[b];
        std::vector<double> le (frames), o (total);
        for (size_t k = 0; k < frames; ++k)
            le[k] = std::log (std::max (rows[b][k], 1e-12));
        for (size_t k = 0; k < total; ++k)
        {
            const double tn = double (k);
            o[k] = std::exp (hvInterp (tn < double (keep) ? tn : double (keep) + (tn - double (keep)) / s, xp, le, hasRight, right));
        }
        out.push_back (std::move (o));
    }
    return out;
}

// docs/hihat_reference.py _impulsive: each band's rise replaced by its decay after its peak, at most max_db.
Rows hvImpulsive (const Rows& rows, size_t look, double maxDb)
{
    Rows out;
    for (const auto& x : rows)
    {
        std::vector<double> o = x;
        if (*std::max_element (x.begin(), x.end()) > 0.0)
        {
            size_t p = 0;
            for (size_t k = 1; k < std::min (look, x.size()); ++k)
                if (x[k] > x[p])
                    p = k;
            const size_t q = std::min (x.size() - 1, p + 3);
            double slope = x[q] > 0.0 && x[p] > 0.0 ? (20.0 * std::log10 (x[q] / x[p])) / double (q - p) : -1.0;
            slope = std::min (slope, 0.0);
            for (size_t k = 0; k <= p; ++k)
                o[k] = x[p] * std::pow (10.0, std::min (-slope * double (p - k), maxDb) / 20.0);
        }
        out.push_back (std::move (o));
    }
    return out;
}

size_t hvPeakFrame (const Rows& rows)
{
    double best = -1.0;
    size_t p = 0;
    for (size_t k = 0; k < rows[0].size(); ++k)
    {
        double s = 0.0;
        for (const auto& row : rows)
            s += row[k] * row[k];
        if (s > best)
        {
            best = s;
            p = k;
        }
    }
    return p;
}

// docs/hihat_reference.py _lvl100: each band's mean square over the 10 frames from the peak frame, in dB.
std::vector<double> hvLevel (const Rows& rows)
{
    const size_t p = hvPeakFrame (rows);
    std::vector<double> out;
    for (const auto& row : rows)
    {
        const size_t end = std::min (row.size(), p + 10);
        double s = 0.0;
        for (size_t k = p; k < end; ++k)
            s += row[k] * row[k];
        out.push_back (10.0 * std::log10 (s / double (end - p) + 1e-20));
    }
    return out;
}

// docs/hihat_reference.py _band_rate: each band's decay rate after the peak frame, the slope of a least-squares line
// over 0.05-1.5 s above -60 dB (more than 5 points, else 20 dB/s), at least 2 dB/s, in 1/s.
std::vector<double> hvBandRate (const Rows& rows, double frameS)
{
    const size_t p = hvPeakFrame (rows);
    std::vector<double> out;
    for (const auto& row : rows)
    {
        std::vector<double> en;
        for (size_t k = p; k < row.size(); ++k)
            en.push_back (row[k] * row[k]);
        const double top = std::max (*std::max_element (en.begin(), en.end()), 1e-30);
        std::vector<double> xs, ys;
        for (size_t k = 0; k < en.size(); ++k)
        {
            const double y = 10.0 * std::log10 (en[k] / top + 1e-15);
            const double x = double (k) * frameS;
            if (x > 0.05 && x < 1.5 && y > -60.0)
            {
                xs.push_back (x);
                ys.push_back (y);
            }
        }
        double k = -20.0;
        if (xs.size() > 5)
        {
            double sx = 0.0, sy = 0.0;
            for (double x : xs)
                sx += x;
            for (double y : ys)
                sy += y;
            const double xm = sx / double (xs.size()), ym = sy / double (ys.size());
            double sxy = 0.0, sxx = 0.0;
            for (size_t i = 0; i < xs.size(); ++i)
            {
                sxy += (xs[i] - xm) * (ys[i] - ym);
                sxx += (xs[i] - xm) * (xs[i] - xm);
            }
            k = sxy / sxx;
        }
        out.push_back (std::max (-k, 2.0) / 8.686);
    }
    return out;
}

// docs/hihat_reference.py free_envelope: FREE RING's envelope of the fully open knot (75th percentile over 31 frames,
// the first 5 kept, never rising, below 1.5e-9 nothing).
Rows hvFreeEnvelope (const Rows& rows)
{
    constexpr size_t span = 31, keep = 5, rank = 23, h = span / 2; // rank: int(31 x 75 / 100)
    constexpr double floor = 1.5e-9;
    Rows out;
    for (const auto& e : rows)
    {
        const size_t n = e.size();
        std::vector<double> L (n), F (n), w (span), o (n);
        for (size_t k = 0; k < n; ++k)
            L[k] = std::log (std::max (e[k], 1e-9));
        for (size_t k = 0; k < n; ++k)
        {
            for (size_t j = 0; j < span; ++j)
                w[j] = L[size_t (std::min (std::max (long (k) + long (j) - long (h), 0L), long (n) - 1))];
            std::sort (w.begin(), w.end());
            F[k] = w[rank];
        }
        for (size_t k = 0; k < std::min (keep, n); ++k)
            F[k] = L[k];
        for (size_t k = keep; k < n; ++k)
            F[k] = std::min (F[k], F[k - 1]);
        for (size_t k = 0; k < n; ++k)
            o[k] = std::exp (F[k]);
        for (size_t k = 0; k < std::min (keep, n); ++k)
            o[k] = e[k];
        for (size_t k = keep; k < n; ++k)
            o[k] = std::min (o[k], o[k - 1]);
        for (size_t k = keep; k < n; ++k)
            if (o[k] < floor)
                o[k] = 0.0;
        out.push_back (std::move (o));
    }
    return out;
}

uint64_t hvHex64 (const std::string& s, size_t from)
{
    uint64_t v = 0;
    for (size_t i = from; i < from + 16; ++i)
    {
        const char c = s[i];
        const int d = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1;
        if (d < 0)
            throw BakeError ("the hats-voice rule: a bad hex digit in a PCG64 state");
        v = (v << 4) | uint64_t (d);
    }
    return v;
}

// A numpy PCG64 stream from the base's rng block (its post-seeding state and increment).
Pcg64 hvStream (const json::Value& base, const char* which, const std::string& name, const std::string& file)
{
    const auto* rng = member (base, "rng");
    const auto* streams = rng != nullptr ? member (*rng, "streams") : nullptr;
    const auto* s = streams != nullptr ? member (*streams, which) : nullptr;
    const auto* state = s != nullptr ? member (*s, "state") : nullptr;
    const auto* inc = s != nullptr ? member (*s, "inc") : nullptr;
    if (state == nullptr || inc == nullptr || ! state->isString() || ! inc->isString() || state->string().size() != 34
        || inc->string().size() != 34)
        throw BakeError (name + ": the hats-voice rule needs " + file + "'s rng stream " + which);
    return Pcg64 (Pcg64::make128 (hvHex64 (state->string(), 2), hvHex64 (state->string(), 18)),
                  Pcg64::make128 (hvHex64 (inc->string(), 2), hvHex64 (inc->string(), 18)));
}

// numpy's uniform(low, high), fused into one FMA or not as numpy was compiled (Bake.cpp checks either form).
double hvUniform (bool fused, double low, double range, double u)
{
    return fused ? std::fma (range, u, low) : low + range * u;
}

// The pick vectors (uniform(0.6, 1.0, n) x choice([-1, 1], n), L then R) and the LFO tables (uniform(0.7, 1.3, n) x
// the wander rate, then uniform(0, 2 pi, n)) for n modes, as tools/bake_hihat.py draws them.
std::vector<double> hvPicks (Pcg64 g, size_t n, bool fused)
{
    std::vector<double> out (2 * n), mag (n);
    for (int side = 0; side < 2; ++side)
    {
        for (size_t i = 0; i < n; ++i)
            mag[i] = hvUniform (fused, 0.6, 1.0 - 0.6, g.nextDouble());
        for (size_t i = 0; i < n; ++i)
            out[size_t (side) * n + i] = mag[i] * (g.choiceIndex2() == 0 ? -1.0 : 1.0);
    }
    return out;
}

std::vector<double> hvLfo (Pcg64 g, size_t n, bool fused, double rateHz)
{
    std::vector<double> out (2 * n);
    for (size_t i = 0; i < n; ++i)
        out[i] = hvUniform (fused, 0.7, 1.3 - 0.7, g.nextDouble()) * rateHz;
    const double twoPi = 2.0 * 3.141592653589793;
    for (size_t i = 0; i < n; ++i)
        out[n + i] = hvUniform (fused, 0.0, twoPi - 0.0, g.nextDouble());
    return out;
}

Members deriveHatsVoice (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kHatsVoiceKeys, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "hats-voice")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + ", not the hats-voice rule \"hats-voice\"");
    const auto value = [&] (const char* key) {
        const auto* v = member (rule, key);
        const bool above = among (key, kHatsVoicePositive);
        if (v == nullptr || ! v->isNumber() || ! std::isfinite (v->number()) || (above && ! (v->number() > 0.0)))
            throw BakeError (name + ": the part delta's derive." + key + " must be a number" + (above ? " above 0" : ""));
        return v->number();
    };
    for (const char* key : kHatsVoiceValues)
        value (key);
    const double keepFramesV = value ("keep_frames");
    if (keepFramesV != std::floor (keepFramesV) || keepFramesV < 0.0 || value ("keep_fraction") > 1.0)
        throw BakeError (name + ": the part delta's derive.keep_frames must be a whole number 0 or above and its keep_fraction at most 1");
    const size_t keepFrames = static_cast<size_t> (keepFramesV);
    const auto bands = [&] (const char* key) {
        std::vector<double> g;
        const auto* v = member (rule, key);
        if (v != nullptr && v->isArray())
            for (const auto& x : v->array())
                g.push_back (x.isNumber() && std::isfinite (x.number()) ? x.number() : std::nan (""));
        if (g.size() != kHatsBands || std::any_of (g.begin(), g.end(), [] (double x) { return std::isnan (x); }))
            throw BakeError (name + ": the part delta's derive." + key + " must be " + std::to_string (kHatsBands) + " numbers");
        return g;
    };
    const std::vector<double> voiceDb = bands ("voice_gains_db"), stretch = bands ("open_stretch"), finalDb = bands ("final_gains_db");
    if (std::any_of (stretch.begin(), stretch.end(), [] (double x) { return ! (x > 0.0); }))
        throw BakeError (name + ": the part delta's derive.open_stretch must be above 0 in every band");
    for (const char* key : kNotForHatsRule)
        if (const auto* v = member (base, key); v != nullptr && ! v->isNull())
            throw BakeError (name + ": the hats-voice rule derives hi-hats of one bank; its base " + file + " has a " + key + " block");
    const auto* nModes = member (base, "n_modes");
    const auto* sharedV = member (base, "shared");
    const auto* hihatV = member (base, "hihat");
    const auto* srV = member (base, "sample_rate");
    if (nModes == nullptr || ! nModes->isNumber() || sharedV == nullptr || ! sharedV->isObject() || hihatV == nullptr || ! hihatV->isObject()
        || srV == nullptr || ! srV->isNumber())
        throw BakeError (name + ": the hats-voice rule needs its base " + file + "'s n_modes, sample_rate, shared and hihat block");
    for (const auto& [key, v] : sharedV->object())
        if (! among (key, kHatsVoiceShared) && ! v.isNull())
            throw BakeError (name + ": the hats-voice rule bakes the hats again; its base " + file + " has shared." + key
                             + ", which it would not make");
    const auto* hhFormat = member (*hihatV, "format");
    const auto* hhBands = member (*hihatV, "bands");
    const auto* knotsV = member (*hihatV, "knots");
    if (hhFormat == nullptr || ! hhFormat->isString() || hhFormat->string() != "cymbalis-hihat-1" || hhBands == nullptr
        || ! hhBands->isNumber() || hhBands->number() != double (kHatsBands) || knotsV == nullptr || ! knotsV->isArray())
        throw BakeError (name + ": the hats-voice rule needs its base " + file + "'s hi-hat block (cymbalis-hihat-1, 22 bands, knots)");
    const size_t n = static_cast<size_t> (nModes->number());
    const std::string owner = file + "'s";
    const char* rn = "hats-voice";
    const Array fA = arrayAt (member (*sharedV, "freq_hz"), "shared.freq_hz", 1, name, owner, rn);
    const Array bandA = arrayAt (member (*hihatV, "mode_band"), "hihat.mode_band", 1, name, owner, rn);
    if (fA.data.size() != n || bandA.data.size() != n)
        throw BakeError (name + ": " + file + "'s hihat.mode_band must give each of its " + std::to_string (n) + " modes a band");
    const std::vector<double>& f = fA.data;
    std::vector<size_t> band (n);
    for (size_t i = 0; i < n; ++i)
    {
        const double b = bandA.data[i];
        if (! (b >= 0.0 && b < double (kHatsBands)) || b != std::floor (b))
            throw BakeError (name + ": " + file + "'s hihat.mode_band must give each of its modes a band 0 .. 21");
        band[i] = static_cast<size_t> (b);
    }
    std::vector<double> edges (kHatsBands + 1), centres (kHatsBands);
    for (size_t j = 0; j <= kHatsBands; ++j)
        edges[j] = 11404.0 * std::pow (2.0, (double (j) - 21.0) / 3.0);
    for (size_t j = 0; j < kHatsBands; ++j)
        centres[j] = edges[j] * std::pow (2.0, 1.0 / 6.0);
    centres[0] = 100.0;

    struct Knot
    {
        const json::Value* v;
        std::string id;
        bool open;
    };
    std::vector<Knot> mainKnots, splashKnots;
    for (const auto& kv : knotsV->array())
    {
        if (! kv.isObject())
            throw BakeError (name + ": " + file + "'s hihat knots must be objects");
        const auto* idV = member (kv, "id");
        const auto* art = member (kv, "articulation");
        const auto* op = member (kv, "openness");
        const std::string kid = idV != nullptr && idV->isString() ? idV->string() : std::string ("?");
        if (art == nullptr || ! art->isString() || op == nullptr || ! op->isNumber())
            throw BakeError (name + ": " + file + "'s hihat knot " + kid + " needs its articulation and openness");
        const auto* raw = member (kv, "raw");
        if (raw == nullptr || raw->isNull())
            throw BakeError (name + ": the hats-voice rule needs every knot's raw envelope; " + file + "'s knot " + kid
                             + " has none (bake it with tools/bake_hihat.py --raw-all)");
        (art->string() == "splash" ? splashKnots : mainKnots).push_back ({ &kv, kid, op->number() > 0.0 });
    }
    if (mainKnots.empty())
        throw BakeError (name + ": " + file + "'s hihat block has no knots");
    const auto rowsOf = [&] (const Knot& k, const char* key) {
        const Array e = arrayAt (member (*k.v, key), "hihat knot " + k.id + " " + key, 2, name, owner, rn);
        const size_t rows = e.shape[0], frames = e.shape[1];
        if (rows != kHatsBands || frames < 1)
            throw BakeError (name + ": " + file + "'s hihat knot " + k.id + " " + key + " has not 22 bands");
        Rows out (rows);
        for (size_t b = 0; b < rows; ++b)
            out[b].assign (e.data.begin() + long (b * frames), e.data.begin() + long ((b + 1) * frames));
        return out;
    };
    const auto weightsOf = [&] (const Knot& k, const char* key) {
        Array w = arrayAt (member (*k.v, key), "hihat knot " + k.id + " " + key, 1, name, owner, rn);
        if (w.data.size() != n)
            throw BakeError (name + ": " + file + "'s hihat knot " + k.id + " " + key + " has not its " + std::to_string (n) + " modes");
        return w.data;
    };

    // 1. Fewer overtones.
    std::vector<std::vector<double>> W;
    for (const auto& k : mainKnots)
        W.push_back (weightsOf (k, "weights"));
    std::vector<bool> keep (n, true);
    const double keepFrom = value ("keep_from_hz"), keepFraction = value ("keep_fraction");
    for (size_t b = 0; b < kHatsBands; ++b)
    {
        std::vector<size_t> idx;
        for (size_t i = 0; i < n; ++i)
            if (band[i] == b)
                idx.push_back (i);
        if (idx.empty() || centres[b] < keepFrom)
            continue;
        std::vector<double> mean (n, 0.0);
        for (size_t i : idx)
        {
            double acc = 0.0;
            for (const auto& w : W)
                acc += w[i];
            mean[i] = acc / double (W.size());
        }
        const size_t m = std::max<size_t> (1, static_cast<size_t> (std::nearbyint (double (idx.size()) * keepFraction)));
        std::stable_sort (idx.begin(), idx.end(), [&] (size_t x, size_t y) { return -mean[x] < -mean[y]; });
        for (size_t j = m; j < idx.size(); ++j)
            keep[idx[j]] = false;
    }
    std::vector<size_t> kept;
    for (size_t i = 0; i < n; ++i)
        if (keep[i])
            kept.push_back (i);
    const size_t nk = kept.size();
    const double p = value ("weight_exponent"), fs = value ("freq_scale");
    std::vector<double> f2 (nk);
    std::vector<size_t> band2 (nk);
    for (size_t j = 0; j < nk; ++j)
    {
        f2[j] = f[kept[j]] * fs;
        size_t b = 0;
        while (b < kHatsBands && edges[b + 1] <= f2[j])
            ++b;
        band2[j] = std::min (b, kHatsBands - 1);
    }
    const auto weights = [&] (const std::vector<double>& w) {
        std::vector<double> v (nk);
        for (size_t j = 0; j < nk; ++j)
            v[j] = std::pow (w[kept[j]], p); // 2.
        for (size_t b = 0; b < kHatsBands; ++b)
        {
            std::vector<size_t> sel;
            std::vector<double> vals;
            for (size_t j = 0; j < nk; ++j)
                if (band[kept[j]] == b)
                {
                    sel.push_back (j);
                    vals.push_back (v[j]);
                }
            const double nm = hvNorm (vals);
            if (! sel.empty() && nm > 0.0)
                for (size_t j : sel)
                    v[j] = v[j] / nm;
        }
        for (size_t b = 0; b < kHatsBands; ++b) // 5.
        {
            std::vector<size_t> sel;
            std::vector<double> vals;
            for (size_t j = 0; j < nk; ++j)
                if (band2[j] == b)
                {
                    sel.push_back (j);
                    vals.push_back (v[j]);
                }
            const double nm = hvNorm (vals);
            for (size_t j : sel)
                v[j] = nm > 0.0 ? v[j] / nm : 1.0 / std::sqrt (double (sel.size()));
        }
        return v;
    };
    std::vector<double> g1 (kHatsBands), g2 (kHatsBands), lf (kHatsBands), q (kHatsBands);
    for (size_t b = 0; b < kHatsBands; ++b)
    {
        g1[b] = std::pow (10.0, voiceDb[b] / 20.0);
        g2[b] = std::pow (10.0, finalDb[b] / 20.0);
        lf[b] = std::log (centres[b]);
        q[b] = std::log (centres[b] / fs);
    }
    const double ringOpen = value ("ring_open"), ringClosed = value ("ring_closed");
    const auto envelope = [&] (Rows rows, bool open) {
        for (size_t b = 0; b < kHatsBands; ++b) // 3. voice
            for (double& x : rows[b])
                x = x * g1[b];
        if (open)
            rows = hvTimewarp (rows, stretch, keepFrames, true, -60.0); // 3. clang
        const size_t frames = rows[0].size();
        Rows moved (kHatsBands, std::vector<double> (frames)); // 5. size
        std::vector<double> col (kHatsBands);
        for (size_t k = 0; k < frames; ++k)
        {
            for (size_t b = 0; b < kHatsBands; ++b)
                col[b] = std::log (std::max (rows[b][k], 1e-12));
            for (size_t b = 0; b < kHatsBands; ++b)
                moved[b][k] = std::exp (hvInterp (q[b], lf, col));
        }
        const double r = open ? ringOpen : ringClosed; // 6. heavier
        if (r != 1.0)
            moved = hvTimewarp (moved, std::vector<double> (kHatsBands, r), keepFrames, false, 0.0);
        for (size_t b = 0; b < kHatsBands; ++b) // 7.
            for (double& x : moved[b])
                x = x * g2[b];
        return moved;
    };
    const auto* firing = member (*hihatV, "stick_firing");
    const auto* lookV = firing != nullptr ? member (*firing, "look_frames") : nullptr;
    const auto* maxDbV = firing != nullptr ? member (*firing, "max_db") : nullptr;
    const auto* frameSV = member (*hihatV, "frame_s");
    if (lookV == nullptr || ! lookV->isNumber() || maxDbV == nullptr || ! maxDbV->isNumber() || frameSV == nullptr || ! frameSV->isNumber())
        throw BakeError (name + ": the hats-voice rule needs " + file + "'s hihat.stick_firing and frame_s");
    const size_t look = static_cast<size_t> (lookV->number());
    const double maxDb = maxDbV->number(), frameS = frameSV->number();
    std::vector<Rows> raw;
    std::vector<std::vector<double>> wts;
    int freeKnot = -1;
    std::vector<double> freeWeights;
    for (size_t i = 0; i < mainKnots.size(); ++i)
    {
        const auto& k = mainKnots[i];
        raw.push_back (envelope (rowsOf (k, "raw"), k.open));
        wts.push_back (weights (weightsOf (k, "weights")));
        if (const auto* wf = member (*k.v, "weights_free"); wf != nullptr && ! wf->isNull())
        {
            freeKnot = int (i);
            freeWeights = weights (weightsOf (k, "weights_free"));
        }
    }
    std::vector<Rows> sraw;
    std::vector<std::vector<double>> swts;
    for (const auto& k : splashKnots)
    {
        sraw.push_back (envelope (rowsOf (k, "raw"), true));
        swts.push_back (weights (weightsOf (k, "weights")));
    }
    // 4. The bell.
    const auto* bellV = member (*hihatV, "bell");
    if (bellV == nullptr || ! bellV->isObject())
        throw BakeError (name + ": the hats-voice rule needs " + file + "'s hihat.bell");
    const Array bg = arrayAt (member (*bellV, "gains"), "hihat.bell.gains", 2, name, owner, rn);
    const size_t nr = bg.shape[0];
    if (bg.shape[1] != n)
        throw BakeError (name + ": " + file + "'s hihat.bell.gains has not its " + std::to_string (n) + " modes");
    const double bellGain = std::pow (10.0, value ("bell_gain_db") / 20.0), tilt = value ("bell_tilt");
    Array bellOut { { nr, nk }, {} };
    for (size_t r = 0; r < nr; ++r)
    {
        std::vector<double> g0 (nk), g (nk);
        for (size_t j = 0; j < nk; ++j)
        {
            g0[j] = bg.data[r * n + kept[j]];
            g[j] = g0[j] * std::pow (f[kept[j]] / 1000.0, tilt);
        }
        const double sc = hvNorm (g0) / std::max (hvNorm (g), 1e-30);
        for (size_t j = 0; j < nk; ++j)
            bellOut.data.push_back (g[j] * sc * bellGain);
    }
    // The bake again.
    const auto* rk = member (*hihatV, "rate_knots");
    const auto* rkIds = rk != nullptr ? member (*rk, "ids") : nullptr;
    if (rkIds == nullptr || ! rkIds->isArray())
        throw BakeError (name + ": the hats-voice rule needs " + file + "'s hihat.rate_knots");
    const Array rkOpen = arrayAt (member (*rk, "openness"), "hihat.rate_knots.openness", 1, name, owner, rn);
    if (rkOpen.data.size() != rkIds->array().size())
        throw BakeError (name + ": " + file + "'s hihat.rate_knots must give each knot its openness");
    std::vector<size_t> rkKnot;
    for (const auto& id : rkIds->array())
    {
        size_t at = mainKnots.size();
        for (size_t i = 0; i < mainKnots.size(); ++i)
            if (id.isString() && mainKnots[i].id == id.string())
                at = i;
        if (at == mainKnots.size())
            throw BakeError (name + ": " + file + "'s hihat.rate_knots names a knot it has not");
        rkKnot.push_back (at);
    }
    const auto fullOpenAt = std::find (rkOpen.data.begin(), rkOpen.data.end(), 1.0);
    if (fullOpenAt == rkOpen.data.end())
        throw BakeError (name + ": " + file + "'s hihat.rate_knots has no fully open knot");
    const size_t fullOpen = size_t (fullOpenAt - rkOpen.data.begin());
    Array rates { { rkKnot.size(), kHatsBands }, {} };
    std::vector<double> openRate;
    for (size_t r = 0; r < rkKnot.size(); ++r)
    {
        const auto rr = hvBandRate (raw[rkKnot[r]], frameS);
        rates.data.insert (rates.data.end(), rr.begin(), rr.end());
        if (r == fullOpen)
            openRate = rr;
    }
    const double log1000 = std::log (1000.0), sr = srV->number();
    std::vector<double> t60 (nk), stepRe (nk), stepIm (nk);
    for (size_t j = 0; j < nk; ++j)
    {
        t60[j] = log1000 / openRate[band2[j]];
        const double th = 2.0 * 3.141592653589793 * f2[j] / sr;
        const double a = std::exp (-log1000 / (t60[j] * sr));
        stepRe[j] = std::cos (th) * a;
        stepIm[j] = std::sin (th) * a;
    }
    // The pick vectors and LFO tables for the kept count, in the form of numpy's uniform that made the base's.
    const Pcg64 pick = hvStream (base, "pick", name, file), wander = hvStream (base, "wander", name, file);
    const auto* slotsV = member (base, "slots");
    const auto* eff = slotsV != nullptr && slotsV->isArray() && ! slotsV->array().empty() ? member (slotsV->array()[0], "effective") : nullptr;
    const auto* rateV = eff != nullptr ? member (*eff, "wander_rate_hz") : nullptr;
    if (rateV == nullptr || ! rateV->isNumber())
        throw BakeError (name + ": the hats-voice rule needs " + file + "'s first entry's wander_rate_hz");
    const double rateHz = rateV->number();
    const auto pair = [&] (const char* a, const char* b) {
        std::vector<double> out = arrayAt (member (*sharedV, a), std::string ("shared.") + a, 1, name, owner, rn).data;
        const auto second = arrayAt (member (*sharedV, b), std::string ("shared.") + b, 1, name, owner, rn).data;
        out.insert (out.end(), second.begin(), second.end());
        return out;
    };
    const auto basePicks = pair ("pick_l", "pick_r"), baseLfo = pair ("lfo_rate_hz", "lfo_phase");
    int pickForm = -1, lfoForm = -1;
    for (int fused = 0; fused < 2; ++fused)
    {
        if (pickForm < 0 && hvPicks (pick, n, fused != 0) == basePicks)
            pickForm = fused;
        if (lfoForm < 0 && hvLfo (wander, n, fused != 0, rateHz) == baseLfo)
            lfoForm = fused;
    }
    if (pickForm < 0 || lfoForm < 0)
        throw BakeError (name + ": " + file + "'s pick vectors or LFO tables are not numpy's draws from its rng block");
    const auto picks = hvPicks (pick, nk, pickForm != 0), lfo = hvLfo (wander, nk, lfoForm != 0, rateHz);
    const auto one = [] (std::vector<double> v) { return arrayValue (Array { { v.size() }, std::move (v) }); };
    const auto two = [] (const Rows& rows) {
        Array a { { rows.size(), rows[0].size() }, {} };
        for (const auto& r : rows)
            a.data.insert (a.data.end(), r.begin(), r.end());
        return arrayValue (a);
    };

    Members shared = sharedV->object();
    put (shared, "freq_hz", one (f2));
    put (shared, "t60_s", one (t60));
    put (shared, "drift_hz", one (std::vector<double> (nk, 0.0)));
    put (shared, "exc_norm", one (wts[rkKnot[fullOpen]]));
    put (shared, "edge_weight", one (std::vector<double> (nk, 1.0)));
    put (shared, "bell_weight", one (std::vector<double> (nk, 1.0)));
    put (shared, "pick_l", one (std::vector<double> (picks.begin(), picks.begin() + long (nk))));
    put (shared, "pick_r", one (std::vector<double> (picks.begin() + long (nk), picks.end())));
    put (shared, "lfo_rate_hz", one (std::vector<double> (lfo.begin(), lfo.begin() + long (nk))));
    put (shared, "lfo_phase", one (std::vector<double> (lfo.begin() + long (nk), lfo.end())));
    put (shared, "mode_step_re", one (stepRe));
    put (shared, "mode_step_im", one (stepIm));

    const auto knotHead = [] (const Knot& k, size_t frames) {
        Members d;
        for (const char* key : { "id", "capture", "articulation", "openness", "velocity" })
            if (const auto* v = member (*k.v, key))
                d.emplace_back (key, *v);
        d.emplace_back ("frames", json::Value::makeNumber (double (frames)));
        return d;
    };
    std::vector<json::Value> knots;
    for (size_t i = 0; i < mainKnots.size(); ++i)
    {
        const Rows& e = raw[i];
        const Rows st = hvImpulsive (e, look, maxDb);
        Members d = knotHead (mainKnots[i], e[0].size());
        d.emplace_back ("stick", two (st));
        d.emplace_back ("raw", two (e));
        d.emplace_back ("weights", one (wts[i]));
        d.emplace_back ("level_db", one (hvLevel (e)));
        if (int (i) == freeKnot)
        {
            d.emplace_back ("stick_free", two (hvFreeEnvelope (st)));
            d.emplace_back ("weights_free", one (freeWeights));
        }
        knots.push_back (json::Value::makeObject (std::move (d)));
    }
    for (size_t i = 0; i < splashKnots.size(); ++i)
    {
        const Rows& e = sraw[i];
        Members d = knotHead (splashKnots[i], e[0].size());
        d.emplace_back ("stick", two (e));
        d.emplace_back ("raw", two (e));
        d.emplace_back ("weights", one (swts[i]));
        d.emplace_back ("level_db", one (hvLevel (e)));
        knots.push_back (json::Value::makeObject (std::move (d)));
    }
    std::vector<double> modeBand (nk);
    for (size_t j = 0; j < nk; ++j)
        modeBand[j] = double (band2[j]);
    Members hihat = hihatV->object();
    put (hihat, "mode_band", one (modeBand));
    put (hihat, "knots", json::Value::makeArray (std::move (knots)));
    Members rkM = rk->object();
    put (rkM, "rates", arrayValue (rates));
    put (hihat, "rate_knots", json::Value::makeObject (std::move (rkM)));
    Members bell = bellV->object();
    put (bell, "gains", arrayValue (bellOut));
    put (hihat, "bell", json::Value::makeObject (std::move (bell)));

    Members root = base.object();
    put (root, "n_modes", json::Value::makeNumber (double (nk)));
    put (root, "shared", json::Value::makeObject (std::move (shared)));
    if (const auto* rngV = member (base, "rng"); rngV != nullptr && rngV->isObject())
    {
        Members rng = rngV->object();
        for (auto& [key, v] : rng)
            if (key == "render_phase_uniform" && v.isObject())
            {
                Members u = v.object();
                put (u, "per_strike", json::Value::makeNumber (double (nk)));
                v = json::Value::makeObject (std::move (u));
            }
        put (root, "rng", json::Value::makeObject (std::move (rng)));
    }
    put (root, "hihat", json::Value::makeObject (std::move (hihat)));
    return root;
}


// The stack-choke rule (`derive`, rule "stack-choke"; docs/PORT_MAP.md, "18\" 14\" CHINA STACK"): a stack part's
// envelopes choked and darkened, then entries copied, in the order of operations of tools/make_part_delta.py's
// derive_stack_choke (its log10 and pow to within the last bits of the maths library).

struct StackChoke
{
    std::string entry;
    double fromS = 0.0, fullS = 0.0, lateScale = 1.0;
};

double finiteMember (const json::Value& v, const char* key, const std::string& what, const std::string& name)
{
    const auto* x = member (v, key);
    if (x == nullptr || ! x->isNumber() || ! std::isfinite (x->number()))
        throw BakeError (name + ": the part delta's " + what + "." + key + " must be a number");
    return x->number();
}

// Step (1) on one array (frames x bands, or rows x frames x bands), in place of `where` in `owner`.
json::Value chokeRows (const json::Value* arrayV, double frame, const StackChoke& c, const std::vector<double>& gains,
                       const std::string& where, const std::string& name, const std::string& file)
{
    const auto* shapeV = arrayV == nullptr ? nullptr : member (*arrayV, "shape");
    const size_t rank = shapeV != nullptr && shapeV->isArray() ? shapeV->array().size() : 0;
    if (rank != 2 && rank != 3)
        throw BakeError (name + ": " + file + "'s " + where + " must be frames x bands or rows x frames x bands");
    Array a = arrayAt (arrayV, where, rank, name, file + "'s", "stack-choke");
    const size_t rows = rank == 3 ? a.shape[0] : 1, n = a.shape[rank - 2], nb = a.shape[rank - 1];
    if (nb != kStackChokeBands)
        throw BakeError (name + ": the stack-choke rule needs " + std::to_string (kStackChokeBands) + " bands in " + where);
    if (! (frame > 0.0) || ! std::isfinite (frame))
        throw BakeError (name + ": " + where + "'s frame_dur_s must be above 0");
    const double tailD = std::nearbyint (1.0 / frame); // Python's round: half to even
    if (! (tailD >= 1.0) || tailD >= static_cast<double> (n))
        throw BakeError (name + ": " + where + " needs more than a second of frames");
    const auto tail = static_cast<size_t> (tailD);
    if (! (c.fromS >= 0.0 && c.fullS > c.fromS && c.lateScale > 0.0))
        throw BakeError (name + ": a choke needs 0 <= from_s < full_s and late_scale above 0");
    std::vector<double> out = a.data, col (n), d (n);
    for (size_t r = 0; r < rows; ++r)
        for (size_t k = 0; k < nb; ++k)
        {
            for (size_t i = 0; i < n; ++i)
            {
                col[i] = a.data[(r * n + i) * nb + k];
                d[i] = 20.0 * std::log10 (std::max (col[i], 1e-12));
            }
            size_t p = 0;
            for (size_t i = 1; i < n; ++i)
                if (d[i] > d[p])
                    p = i;
            const double slope = std::min ((d[n - 1] - d[n - 1 - tail]) / static_cast<double> (tail), 0.0);
            double src = 0.0;
            for (size_t i = 0; i < n; ++i)
            {
                double x;
                if (i <= p)
                    x = static_cast<double> (i);
                else
                {
                    const double u = smoothstep ((static_cast<double> (i - p) * frame - c.fromS) / (c.fullS - c.fromS));
                    src += 1.0 + (1.0 / c.lateScale - 1.0) * u;
                    x = static_cast<double> (p) + src;
                }
                double v;
                if (x <= static_cast<double> (n - 1))
                {
                    const size_t j = std::min (static_cast<size_t> (std::floor (x)), n - 2);
                    v = (d[j + 1] - d[j]) * (x - static_cast<double> (j)) + d[j];
                }
                else
                    v = d[n - 1] + slope / c.lateScale * (x - static_cast<double> (n - 1));
                out[(r * n + i) * nb + k] = col[i] == 0.0 ? 0.0 : std::pow (10.0, (v + gains[k]) / 20.0);
            }
        }
    a.data = std::move (out);
    return arrayValue (a);
}

// The object `v` with member `key` set to `value` (put), as a new value.
json::Value withMember (const json::Value& v, const std::string& key, const json::Value& value)
{
    Members m = v.object();
    put (m, key, value);
    return json::Value::makeObject (std::move (m));
}

Members deriveStackChoke (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    checkObject (&rule, "derive", kStackChokeKeys, name);
    const auto* stack = member (base, "stack");
    if (stack == nullptr || ! stack->isObject())
        throw BakeError (name + ": the stack-choke rule needs a stack part's bake (" + file + " has no stack block)");
    for (const char* key : kNotForStackChokeRule)
        if (const auto* x = member (base, key); x != nullptr && ! x->isNull())
            throw BakeError (name + ": the stack-choke rule cannot derive from " + file + ": it has " + key);
    const auto* gainsV = member (rule, "band_gains_db");
    if (gainsV == nullptr || ! gainsV->isArray() || gainsV->array().size() != kStackChokeBands)
        throw BakeError (name + ": the part delta's derive.band_gains_db must be " + std::to_string (kStackChokeBands) + " numbers");
    std::vector<double> gains;
    for (const auto& g : gainsV->array())
    {
        if (! g.isNumber() || ! std::isfinite (g.number()))
            throw BakeError (name + ": the part delta's derive.band_gains_db must be numbers");
        gains.push_back (g.number());
    }
    Members root = base.object();
    const auto slotsAt = std::find_if (root.begin(), root.end(), [] (const auto& m) { return m.first == "slots"; });
    if (slotsAt == root.end() || ! slotsAt->second.isArray())
        throw BakeError (name + ": its base " + file + " has no entries (slots)");
    std::vector<json::Value> slots = slotsAt->second.array();
    const auto find = [&] (const std::string& entry) -> json::Value* {
        for (auto& s : slots)
            if (const auto* nm = member (s, "name"); nm != nullptr && nm->isString() && nm->string() == entry)
                return &s;
        return nullptr;
    };
    bool edgeUsed = false;
    std::vector<std::string> seen;
    const auto* chokes = member (rule, "chokes");
    if (chokes == nullptr || ! chokes->isArray())
        throw BakeError (name + ": the part delta's derive.chokes must be a list");
    for (const auto& cv : chokes->array())
    {
        checkObject (&cv, "derive.chokes[]", kStackChokeChokeKeys, name);
        const auto* entryV = member (cv, "entry");
        if (entryV == nullptr || ! entryV->isString())
            throw BakeError (name + ": a choke names no entry");
        StackChoke c { entryV->string(), finiteMember (cv, "from_s", "derive.chokes[]", name),
                       finiteMember (cv, "full_s", "derive.chokes[]", name), finiteMember (cv, "late_scale", "derive.chokes[]", name) };
        json::Value* slot = find (c.entry);
        if (slot == nullptr || std::find (seen.begin(), seen.end(), c.entry) != seen.end())
            throw BakeError (name + ": a choke names entry " + c.entry + ", which " + file + " lacks or another choke names");
        seen.push_back (c.entry);
        const std::string own = "slots[" + c.entry + "].envelope_npz";
        if (const auto* z = member (*slot, "envelope_npz"); z != nullptr && z->isObject())
        {
            const double frame = finiteMember (*z, "frame_dur_s", own, name);
            *slot = withMember (*slot, "envelope_npz",
                                withMember (*z, "envelopes", chokeRows (member (*z, "envelopes"), frame, c, gains, own + ".envelopes", name, file)));
        }
        else
        {
            const auto* pos = member (*slot, "position");
            auto edgeAt = std::find_if (root.begin(), root.end(), [] (const auto& m) { return m.first == "edge_npz"; });
            if (pos == nullptr || ! pos->isNumber() || pos->number() != 0.0 || edgeAt == root.end() || ! edgeAt->second.isObject() || edgeUsed)
                throw BakeError (name + ": choked entry " + c.entry + " has no envelope data of its own (edge_npz: an entry at 0.0, once)");
            edgeUsed = true;
            const double frame = finiteMember (edgeAt->second, "frame_dur_s", "edge_npz", name);
            edgeAt->second = withMember (edgeAt->second, "envelopes",
                                         chokeRows (member (edgeAt->second, "envelopes"), frame, c, gains, "edge_npz.envelopes", name, file));
        }
        if (const auto* row = member (*slot, "stack_row"); row != nullptr && row->isObject())
            if (const auto* caps = member (*row, "captures"); caps != nullptr && caps->isArray())
            {
                std::vector<json::Value> out;
                for (size_t i = 0; i < caps->array().size(); ++i)
                {
                    const json::Value& cap = caps->array()[i];
                    const auto* nr = member (cap, "noise_rms");
                    if (nr != nullptr && nr->isObject())
                    {
                        const std::string where = "slots[" + c.entry + "].stack_row.captures[" + std::to_string (i) + "].noise_rms";
                        const double frame = finiteMember (*nr, "frame_dur_s", where, name);
                        out.push_back (withMember (cap, "noise_rms",
                                                   withMember (*nr, "data", chokeRows (member (*nr, "data"), frame, c, gains, where, name, file))));
                    }
                    else
                        out.push_back (cap);
                }
                *slot = withMember (*slot, "stack_row", withMember (*row, "captures", json::Value::makeArray (std::move (out))));
            }
    }
    if (const auto* copies = member (rule, "copies"); copies != nullptr)
    {
        if (! copies->isArray())
            throw BakeError (name + ": the part delta's derive.copies must be a list");
        for (const auto& cv : copies->array())
        {
            checkObject (&cv, "derive.copies[]", kStackChokeCopyKeys, name);
            const auto* fromV = member (cv, "from");
            const auto* nameV = member (cv, "name");
            if (fromV == nullptr || ! fromV->isString() || nameV == nullptr || ! nameV->isString() || nameV->string().empty())
                throw BakeError (name + ": a copy needs from and name");
            const double gain = finiteMember (cv, "gain_db", "derive.copies[]", name);
            const json::Value* src = find (fromV->string());
            if (src == nullptr || find (nameV->string()) != nullptr)
                throw BakeError (name + ": a copy of " + fromV->string() + " as " + nameV->string() + ": " + file
                                 + " lacks it or already has that name");
            Members m = src->object();
            put (m, "name", json::Value::makeString (nameV->string()));
            erase (m, "articulation");
            put (m, "copy_of", json::Value::makeString (fromV->string()));
            for (auto& [key, v] : m)
                if (key == "stack_row" && v.isObject())
                {
                    const auto* caps = member (v, "captures");
                    if (caps != nullptr && caps->isArray() && ! caps->array().empty())
                    {
                        std::vector<json::Value> out;
                        for (const auto& cap : caps->array())
                            out.push_back (withMember (cap, "gain_db", json::Value::makeNumber (finiteMember (cap, "gain_db", "a capture", name) + gain)));
                        v = withMember (v, "captures", json::Value::makeArray (std::move (out)));
                    }
                    else
                        v = withMember (v, "gain_db", json::Value::makeNumber (finiteMember (v, "gain_db", "stack_row", name) + gain));
                }
            slots.push_back (json::Value::makeObject (std::move (m)));
        }
    }
    slotsAt->second = json::Value::makeArray (std::move (slots));
    return root;
}

// The base's tree derived by the delta's rule.
Members derive (const json::Value& base, const json::Value& rule, const std::string& name, const std::string& file)
{
    const auto* which = member (rule, "rule");
    if (which != nullptr && which->isString() && which->string() == "chime-size")
        return deriveChime (base, rule, name, file);
    if (which != nullptr && which->isString() && which->string() == "splash")
        return deriveSplash (base, rule, name, file);
    if (which != nullptr && which->isString() && which->string() == "china")
        return deriveChina (base, rule, name, file);
    if (which != nullptr && which->isString() && which->string() == "hats")
        return deriveHats (base, rule, name, file);
    if (which != nullptr && which->isString() && which->string() == "hats-voice")
        return deriveHatsVoice (base, rule, name, file);
    if (which != nullptr && which->isString() && which->string() == "stack-choke")
        return deriveStackChoke (base, rule, name, file);
    throw BakeError (name + ": the part delta's derive.rule is " + text (which)
                     + "; this plugin knows the rules \"chime-size\", \"splash\", \"china\", \"hats\", \"hats-voice\" and \"stack-choke\"");
}
} // namespace

bool isDelta (const json::Value& root) noexcept
{
    const auto* format = member (root, "format");
    return format != nullptr && format->isString() && format->string() == kFormat;
}

std::string lock (const json::Value& bake)
{
    if (! bake.isObject())
        throw BakeError ("the lock is taken of a bake, a JSON object");
    Fnv f;
    f.mark ('{');
    for (const auto& [key, x] : bake.object())
    {
        if (among (key, kLockSkippedTopLevel))
            continue;
        f.str (key);
        if (key == "slots" && x.isArray())
        {
            f.mark ('[');
            for (const auto& slot : x.array())
                walk (f, slot, kEntry);
            f.mark (']');
        }
        else
            walk (f, x);
    }
    f.mark ('}');
    return hex (f.h);
}

std::string baseFile (const json::Value& delta, const std::string& name)
{
    if (! isDelta (delta))
        throw BakeError (name + ": not a part delta");
    const auto* version = member (delta, "format_version");
    if (version == nullptr || ! version->isNumber() || version->number() < kOldestFormatVersion || version->number() > kFormatVersion
        || version->number() != std::floor (version->number()))
        throw BakeError (name + ": part delta format_version " + text (version) + ", this plugin reads versions "
                         + std::to_string (kOldestFormatVersion) + (kFormatVersion == kOldestFormatVersion + 1 ? " and " : " to ")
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

    // The delta's own values: what it may replace, and null only where it may give "none".
    const auto* replace = member (delta, "replace");
    if (replace != nullptr)
        checkObject (replace, "replace", kTopLevel, name, kNullableTopLevel);
    const auto* entries = member (delta, "entries");
    if (entries != nullptr)
    {
        if (! entries->isObject())
            throw BakeError (name + ": the part delta's entries must be an object");
        for (const auto& [entry, values] : entries->object())
            checkObject (&values, "entry " + entry, kEntry, name, kNullableEntry);
    }
    if (const std::string why = needsVersion2 (delta); ! why.empty() && delta.at ("format_version").number() == 1.0)
        throw BakeError (name + ": a part delta of format_version 1 cannot hold " + why + " (format_version 2)");

    // The lock: the base must still hold what the delta builds on (a re-tune of the base changes nothing it covers).
    if (const auto* wantLock = member (b, "lock_fnv1a64"))
    {
        if (! wantLock->isString())
            throw BakeError (name + ": the part delta's base.lock_fnv1a64 must be a string");
        const std::string have = lock (base);
        if (have != wantLock->string())
            throw BakeError (name + ": made for a base whose lock is " + wantLock->string() + "; " + file + "'s is " + have + ": "
                             + file + " has changed in what " + name + " builds on (a refit or re-bake, not a re-tune). Rebuild "
                             + name + " on purpose: a new full bake from the new " + file
                             + ", heard by the owner, then a new delta (docs/BUILDS.md, \"Part deltas\")");
    }

    // The base's tree, derived by the delta's rule if it has one, with the delta's own values in place of its own (null:
    // the value removed).
    const auto* rule = member (delta, "derive");
    Members root = rule != nullptr ? derive (base, *rule, name, file) : base.object();
    if (replace != nullptr)
        for (const auto& [key, value] : replace->object())
        {
            if (value.isNull())
                erase (root, key);
            else
                put (root, key, value);
        }
    if (entries != nullptr)
    {
        const auto baseSlots = std::find_if (root.begin(), root.end(), [] (const auto& m) { return m.first == "slots"; });
        if (baseSlots == root.end() || ! baseSlots->second.isArray())
            throw BakeError (name + ": its base " + file + " has no entries (slots)");
        std::vector<json::Value> slots = baseSlots->second.array();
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
            Members members = slot->object();
            for (const auto& [key, value] : values.object())
            {
                if (value.isNull())
                    erase (members, key);
                else
                    put (members, key, value);
            }
            *slot = json::Value::makeObject (std::move (members));
        }
        put (root, "slots", json::Value::makeArray (std::move (slots)));
    }
    return json::Value::makeObject (std::move (root));
}

} // namespace cymbalis::delta
