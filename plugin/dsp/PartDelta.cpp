#include "PartDelta.h"

#include "Bake.h"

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
const char* const kBaseKeys[] = { "file", "n_modes", "freq_hz_fnv1a64" };
const char* const kTopLevel[] = { "preset", "notes", "geometry", "stack", "tuning" };
const char* const kEntry[] = { "stack_row", "skip_threshold" };
const char* const kDerive[] = { "rule", "description", "diameter_in", "reference_diameter_in", "thickness_m", "shear_c",
                                "plate_speed_m_s", "f_max_hz" };
// A base the chime rule cannot derive from: its blocks other than the bank's arrays (the same as PITCH refuses,
// Bake.cpp's builtPitch, and the sizzle chain).
const char* const kNotForChimeRule[] = { "added_modes", "doublets", "edge_tail", "hihat", "chain" };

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

// The base's array `what` (checked: its shape, rank and checksum, as the loader checks them), named `where`.
Array arrayAt (const json::Value* v, const std::string& where, size_t rank, const std::string& name, const std::string& file)
{
    const auto* shape = v == nullptr ? nullptr : member (*v, "shape");
    const auto* data = v == nullptr ? nullptr : member (*v, "data");
    const auto* sum = v == nullptr ? nullptr : member (*v, "fnv1a64");
    if (shape == nullptr || ! shape->isArray() || data == nullptr || ! data->isArray() || sum == nullptr || ! sum->isString())
        throw BakeError (name + ": the chime rule needs " + where + " in its base " + file);
    Array a;
    size_t count = 1;
    for (const auto& d : shape->array())
    {
        if (! d.isNumber() || d.number() < 0 || d.number() != std::floor (d.number()))
            throw BakeError (name + ": " + file + "'s " + where + " has a bad shape");
        a.shape.push_back (static_cast<size_t> (d.number()));
        count *= a.shape.back();
    }
    if (a.shape.size() != rank || data->array().size() != count)
        throw BakeError (name + ": " + file + "'s " + where + " does not match its shape");
    a.data.reserve (count);
    for (const auto& x : data->array())
    {
        if (! x.isNumber())
            throw BakeError (name + ": " + file + "'s " + where + " holds a value that is not a number");
        a.data.push_back (x.number());
    }
    if (hex (checksum (a.data)) != sum->string())
        throw BakeError (name + ": " + file + "'s " + where + " does not match its checksum");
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
    checkObject (&rule, "derive", kDerive, name);
    const auto* ruleName = member (rule, "rule");
    if (ruleName == nullptr || ! ruleName->isString() || ruleName->string() != "chime-size")
        throw BakeError (name + ": the part delta's derive.rule is " + text (ruleName) + "; this plugin knows the rule \"chime-size\"");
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
        Array a = arrayAt (member (*sharedV, key), std::string ("shared.") + key, 1, name, file);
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
        const Array e = arrayAt (bowEdges, "shared.bow_onset_band_edges_hz", 1, name, file);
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
        const Array env = arrayAt (member (*z, "envelopes"), "edge_npz.envelopes", 3, name, file);
        if (env.shape[2] == 0)
            throw BakeError (name + ": " + file + "'s edge_npz.envelopes has no bands");
        const double top = static_cast<double> (env.shape[2] - 1);
        Array band = arrayAt (member (*z, "band_index"), "edge_npz.band_index", 1, name, file);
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
        const Array idx = arrayAt (member (*own, "indices"), where + " (indices)", 1, name, file);
        Array weight = arrayAt (member (*own, "weight"), where + " (weight)", 2, name, file);
        Array ring = arrayAt (member (*own, "ring_time_s"), where + " (ring_time_s)", 2, name, file);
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

    // The base's tree, derived by the delta's rule if it has one, with the delta's own values in place of its own.
    const auto* derive = member (delta, "derive");
    Members root = derive != nullptr ? deriveChime (base, *derive, name, file) : base.object();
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
