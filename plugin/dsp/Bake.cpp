#include "Bake.h"

#include "PartDelta.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace cymbalis
{

namespace
{
constexpr int kFormatVersion = 1;

std::string fmt(const char* f, double a)
{
    char buf[128];
    std::snprintf(buf, sizeof buf, f, a);
    return buf;
}

std::string hex64(uint64_t v)
{
    char buf[32];
    std::snprintf(buf, sizeof buf, "0x%016llx", static_cast<unsigned long long>(v));
    return buf;
}

uint64_t fnv1a64(const std::vector<double>& values)
{
    uint64_t h = 0xcbf29ce484222325ULL;
    for (double d : values)
    {
        uint64_t bits;
        std::memcpy(&bits, &d, sizeof bits);
        for (int b = 0; b < 8; ++b)
        {
            h ^= (bits >> (8 * b)) & 0xffu;
            h *= 0x100000001b3ULL;
        }
    }
    return h;
}

uint64_t parseHexU64(const std::string& s)
{
    if (s.size() < 3 || s[0] != '0' || (s[1] != 'x' && s[1] != 'X'))
        throw BakeError("bad hex value '" + s + "'");
    uint64_t v = 0;
    for (size_t i = 2; i < s.size(); ++i)
    {
        const char c = s[i];
        unsigned d;
        if (c >= '0' && c <= '9') d = unsigned(c - '0');
        else if (c >= 'a' && c <= 'f') d = unsigned(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = unsigned(c - 'A' + 10);
        else throw BakeError("bad hex value '" + s + "'");
        if (i - 2 >= 16) throw BakeError("hex value too long '" + s + "'");
        v = (v << 4) | d;
    }
    return v;
}

Pcg64::u128 parseHexU128(const std::string& s)
{
    if (s.size() != 34 || s[0] != '0' || s[1] != 'x')
        throw BakeError("expected a 128-bit hex value, got '" + s + "'");
    const uint64_t hi = parseHexU64("0x" + s.substr(2, 16));
    const uint64_t lo = parseHexU64("0x" + s.substr(18, 16));
    return Pcg64::make128(hi, lo);
}

// Reads {"shape": [...], "fnv1a64": "0x...", "data": [...]} and verifies the checksum.
std::vector<double> readArray(const json::Value& v, const std::string& name, std::vector<size_t> expectShape,
                              std::vector<std::string>& report)
{
    const auto& shape = v.at("shape").array();
    if (shape.size() != expectShape.size())
        throw BakeError(name + ": unexpected rank");
    size_t count = 1;
    for (size_t i = 0; i < shape.size(); ++i)
    {
        const auto dim = static_cast<size_t>(shape[i].number());
        if (expectShape[i] != 0 && dim != expectShape[i])
            throw BakeError(name + ": unexpected shape");
        count *= dim;
    }
    const auto& data = v.at("data").array();
    if (data.size() != count)
        throw BakeError(name + ": data length does not match shape");
    std::vector<double> out;
    out.reserve(count);
    for (const auto& x : data)
        out.push_back(x.number());
    const uint64_t want = parseHexU64(v.at("fnv1a64").string());
    const uint64_t got = fnv1a64(out);
    if (want != got)
        throw BakeError(name + ": checksum mismatch after parsing (baked " + hex64(want) + ", parsed " + hex64(got) +
                        ") - values were not read bit-exactly");
    report.push_back("checksum ok  " + name + " [" + std::to_string(count) + "]");
    return out;
}

VelocityTable readVelocityTable(const json::Value& v, const std::string& name, size_t numModes,
                                std::vector<std::string>& report)
{
    VelocityTable t;
    t.norms = readArray(v.at("vel_norms"), name + ".vel_norms", {0}, report);
    t.numVel = static_cast<int>(t.norms.size());
    if (t.numVel < 2)
        throw BakeError(name + ": need at least two velocity columns");
    t.curves = readArray(v.at("curves"), name + ".curves", {numModes, size_t(t.numVel)}, report);
    return t;
}

double eff(const json::Value& effective, const char* key)
{
    const json::Value& v = effective.at(key);
    if (v.isBool()) return v.boolean() ? 1.0 : 0.0;
    return v.number();
}

// A key that only bakes of presets using that mechanism have.
double effOpt(const json::Value& effective, const char* key, double fallback)
{
    const json::Value* v = effective.find(key);
    if (v == nullptr || v->isNull()) return fallback;
    if (v->isBool()) return v->boolean() ? 1.0 : 0.0;
    return v->number();
}

std::vector<size_t> shapeOf(const json::Value& v)
{
    std::vector<size_t> out;
    for (const auto& d : v.at("shape").array())
        out.push_back(static_cast<size_t>(d.number()));
    return out;
}

// The NPZ edge block written by tools/bake_preset.py (602 and Bettis); a slot's own envelope
// block (slots[].envelope_npz, decision 25) has the same fields and is read here too, with
// `name` its place in the bake and no report line (the caller writes the slot's).
void readEdgeNpz(const json::Value& z, size_t numModes, EdgeNpz& out, std::vector<std::string>& rep,
                 const std::string& name = "edge_npz", bool report = true)
{
    out.present = true;
    out.velocities = readArray(z.at("velocities"), name + ".velocities", {0}, rep);
    const size_t nv = out.velocities.size();
    if (nv < 2)
        throw BakeError(name + ": need at least two velocities");
    for (size_t i = 1; i < nv; ++i)
        if (!(out.velocities[i] > out.velocities[i - 1]))
            throw BakeError(name + ": velocities must be ascending");
    out.velw = readArray(z.at("velw"), name + ".velw", {nv, numModes}, rep);
    const auto shape = shapeOf(z.at("envelopes"));
    if (shape.size() != 3 || shape[0] != nv || shape[1] < 1 || shape[2] < 1)
        throw BakeError(name + ".envelopes: expected velocities x frames x bands");
    out.numFrames = static_cast<int>(shape[1]);
    out.numBands = static_cast<int>(shape[2]);
    out.envelopes = readArray(z.at("envelopes"), name + ".envelopes", {nv, shape[1], shape[2]}, rep);
    const auto band = readArray(z.at("band_index"), name + ".band_index", {numModes}, rep);
    out.bandIndex.resize(numModes);
    for (size_t i = 0; i < numModes; ++i)
    {
        out.bandIndex[i] = static_cast<int>(band[i]);
        if (out.bandIndex[i] < 0 || out.bandIndex[i] >= out.numBands)
            throw BakeError(name + ".band_index out of range");
    }
    out.frameDurS = z.at("frame_dur_s").number();
    out.useVelw = z.at("use_velw").boolean();
    out.normalize = z.at("velw_normalize").boolean();
    out.levelVelGainPower = z.at("level_vel_gain_power").number();
    if (!z.at("rms_correction").isNull())
        out.rmsCorrection = readArray(z.at("rms_correction"), name + ".rms_correction", {shape[2]}, rep);
    out.envelopeActive = z.at("envelope_active").boolean();
    out.onsetS = z.at("onset_s").number();
    out.frameDecayPeriodS = z.at("frame_decay_period_s").number();
    if (!(out.frameDurS > 0.0) || !(out.frameDecayPeriodS > 0.0) || !(out.onsetS >= 0.0))
        throw BakeError(name + ": frame lengths must be positive and onset_s >= 0");
    if (!report)
        return;
    rep.push_back("edge npz     " + std::to_string(nv) + " velocities, " + std::to_string(out.numFrames) + " frames x " +
                  std::to_string(out.numBands) + " bands of " + fmt("%.3f s", out.frameDurS) +
                  (out.envelopeActive ? fmt(", band envelope for %.1f s after an edge strike", out.onsetS)
                                      : std::string(", no band envelope")));
}

// The hi-hat block written by tools/bake_hihat.py (docs/PORT_MAP.md, "Hi-hat").
void readHiHat(const json::Value& h, const BakeData& b, HiHatData& out, std::vector<std::string>& rep)
{
    const size_t n = size_t(b.numModes), nb = size_t(kExcitationBands);
    if (h.at("format").string() != "cymbalis-hihat-1")
        throw BakeError("hihat: unknown format '" + h.at("format").string() + "'");
    if (static_cast<size_t>(h.at("bands").number()) != nb)
        throw BakeError("hihat: the envelopes must have the engine's " + std::to_string(nb) + " bands");
    out.present = true;
    out.frameS = h.at("frame_s").number();
    // Each mode's envelope band is its one-third-octave band, rising with the mode index.
    const auto band = readArray(h.at("mode_band"), "hihat.mode_band", {n}, rep);
    for (size_t i = 0; i < n; ++i)
    {
        if (static_cast<int>(band[i]) != excitationBand(b.freqHz[i]))
            throw BakeError("hihat.mode_band: mode " + std::to_string(i) + " is not in its one-third-octave band");
        if (i > 0 && band[i] < band[i - 1])
            throw BakeError("hihat.mode_band must rise with the mode index");
    }
    for (const auto& k : h.at("knots").array())
    {
        HiHatKnot knot;
        knot.id = k.at("id").string();
        const std::string art = k.at("articulation").string();
        if (art != "tip" && art != "edge" && art != "splash")
            throw BakeError("hihat knot " + knot.id + ": articulation must be tip, edge or splash");
        knot.articulation = art == "tip" ? 0 : art == "edge" ? 1 : 2;
        knot.openness = k.at("openness").number();
        knot.velocity = k.at("velocity").number();
        knot.frames = static_cast<int>(k.at("frames").number());
        if (knot.frames < 1 || !(knot.openness >= 0.0 && knot.openness <= 1.0) || !(knot.velocity > 0.0 && knot.velocity <= 1.0))
            throw BakeError("hihat knot " + knot.id + ": frames, openness or velocity out of range");
        const std::string name = "hihat.knots." + knot.id;
        knot.stick = readArray(k.at("stick"), name + ".stick", {nb, size_t(knot.frames)}, rep);
        if (!k.at("raw").isNull())
            knot.raw = readArray(k.at("raw"), name + ".raw", {nb, size_t(knot.frames)}, rep);
        knot.weights = readArray(k.at("weights"), name + ".weights", {n}, rep);
        const auto lvl = readArray(k.at("level_db"), name + ".level_db", {nb}, rep);
        std::copy(lvl.begin(), lvl.end(), knot.levelDb.begin());
        // FREE RING's version of the knot (optional: the fully open knot).
        const json::Value* sf = k.find("stick_free");
        const json::Value* wf = k.find("weights_free");
        if ((sf != nullptr && !sf->isNull()) != (wf != nullptr && !wf->isNull()))
            throw BakeError(name + ": stick_free and weights_free go together");
        if (sf != nullptr && !sf->isNull())
        {
            knot.stickFree = readArray(*sf, name + ".stick_free", {nb, size_t(knot.frames)}, rep);
            knot.weightsFree = readArray(*wf, name + ".weights_free", {n}, rep);
        }
        for (const auto* env : { &knot.stick, &knot.stickFree })
            for (double x : *env)
                if (!(x >= 0.0) || !std::isfinite(x))
                    throw BakeError(name + ".stick: envelopes must be finite and >= 0");
        out.maxFrames = std::max(out.maxFrames, knot.frames);
        out.knots.push_back(std::move(knot));
    }
    for (size_t i = 0; i < out.knots.size(); ++i)
    {
        const auto& k = out.knots[i];
        if (k.articulation == 2) // the foot splash (SPLASH): its own envelope, SPEAR's rise kept
        {
            if (k.raw.empty())
                throw BakeError("hihat knot " + k.id + ": a splash knot needs its raw envelope");
            out.splash.push_back(static_cast<int>(i));
            continue;
        }
        if (k.openness == 0.0)
        {
            int v = -1;
            for (int j = 0; j < 3; ++j)
                if (k.velocity == out.closedVelocity[j])
                    v = j;
            if (v < 0 || out.closed[k.articulation][v] >= 0)
                throw BakeError("hihat knot " + k.id + ": closed knots need velocities 0.3, 0.6 and 1.0, once each");
            out.closed[k.articulation][v] = static_cast<int>(i);
        }
        else
        {
            if (k.articulation != 1)
                throw BakeError("hihat knot " + k.id + ": an open knot must be an EDGE knot");
            out.open.push_back(static_cast<int>(i));
        }
    }
    for (int a = 0; a < 2; ++a)
        for (int v = 0; v < 3; ++v)
            if (out.closed[a][v] < 0)
                throw BakeError("hihat: closed TIP and EDGE knots at velocities 0.3, 0.6 and 1.0 are needed");
    for (int v = 0; v < 3; ++v)
        if (out.knots[size_t(out.closed[1][v])].raw.empty())
            throw BakeError("hihat: the closed EDGE knots need their raw envelopes (FOOT)");
    std::sort(out.open.begin(), out.open.end(), [&](int x, int y) { return out.knots[size_t(x)].openness < out.knots[size_t(y)].openness; });
    std::stable_sort(out.splash.begin(), out.splash.end(),
                     [&](int x, int y) { return out.knots[size_t(x)].velocity < out.knots[size_t(y)].velocity; });
    if (out.open.empty())
        throw BakeError("hihat: no open EDGE knot");
    for (size_t i = 1; i < out.open.size(); ++i)
        if (!(out.knots[size_t(out.open[i])].openness > out.knots[size_t(out.open[i - 1])].openness))
            throw BakeError("hihat: two open knots have the same openness");
    // The inferred bell (optional): one row of gains per knot of the TIP path, each closed TIP knot
    // and each open EDGE knot once.
    if (const json::Value* bell = h.find("bell"); bell != nullptr && !bell->isNull())
    {
        const auto& ids = bell->at("knots").array();
        const size_t rows = ids.size();
        out.bellGains = readArray(bell->at("gains"), "hihat.bell.gains", {rows, n}, rep);
        for (double x : out.bellGains)
            if (!(x >= 0.0) || !std::isfinite(x))
                throw BakeError("hihat.bell.gains must be finite and >= 0");
        out.bellOpenRow.assign(out.open.size(), -1);
        for (size_t row = 0; row < rows; ++row)
        {
            const std::string id = ids[row].string();
            bool placed = false;
            for (int v = 0; v < 3; ++v)
                if (out.knots[size_t(out.closed[0][v])].id == id && out.bellClosedRow[v] < 0)
                {
                    out.bellClosedRow[v] = static_cast<int>(row);
                    placed = true;
                }
            for (size_t i = 0; i < out.open.size() && !placed; ++i)
                if (out.knots[size_t(out.open[i])].id == id && out.bellOpenRow[i] < 0)
                {
                    out.bellOpenRow[i] = static_cast<int>(row);
                    placed = true;
                }
            if (!placed)
                throw BakeError("hihat.bell: knot '" + id + "' is not a closed TIP or open EDGE knot of the bake, or is named twice");
        }
        for (int v = 0; v < 3; ++v)
            if (out.bellClosedRow[v] < 0)
                throw BakeError("hihat.bell: every closed TIP knot needs a row");
        for (int row : out.bellOpenRow)
            if (row < 0)
                throw BakeError("hihat.bell: every open EDGE knot needs a row");
        rep.push_back("hi-hat bell  " + std::to_string(rows) + " rows of mode gains (BELL and BELL_SHOULDER)");
    }
    // The rattle (optional; decision 45).
    if (const json::Value* ra = h.find("rattle"); ra != nullptr && !ra->isNull())
    {
        HiHatRattleData& q = out.rattle;
        if (ra->at("format").string() != "cymbalis-hihat-rattle-1")
            throw BakeError("hihat.rattle: unknown format '" + ra->at("format").string() + "'");
        q.openness = readArray(ra->at("openness"), "hihat.rattle.openness", {0}, rep);
        const size_t np = q.openness.size();
        q.ratePerS = readArray(ra->at("rate_per_s"), "hihat.rattle.rate_per_s", {np}, rep);
        q.decayS = readArray(ra->at("decay_s"), "hihat.rattle.decay_s", {np}, rep);
        q.gain = readArray(ra->at("gain"), "hihat.rattle.gain", {np}, rep);
        q.targetDb = readArray(ra->at("target_db"), "hihat.rattle.target_db", {np}, rep);
        if (np < 2 || q.openness.front() != 0.0)
            throw BakeError("hihat.rattle.openness: at least two points, from 0");
        for (size_t i = 0; i < np; ++i)
        {
            if (i > 0 && !(q.openness[i] > q.openness[i - 1]))
                throw BakeError("hihat.rattle.openness must rise");
            if (!(q.ratePerS[i] >= 0.0) || !(q.decayS[i] > 0.0) || !(q.gain[i] >= 0.0) || !std::isfinite(q.ratePerS[i] + q.decayS[i] + q.gain[i]))
                throw BakeError("hihat.rattle: rates and gains must be >= 0 and decays > 0");
        }
        const auto modes = readArray(ra->at("modes"), "hihat.rattle.modes", {0}, rep);
        q.modeGain = readArray(ra->at("mode_gain"), "hihat.rattle.mode_gain", {modes.size()}, rep);
        if (modes.empty())
            throw BakeError("hihat.rattle.modes: none");
        for (size_t i = 0; i < modes.size(); ++i)
        {
            const double m = modes[i];
            if (m != std::floor(m) || m < 0.0 || m >= static_cast<double>(n) || (i > 0 && !(m > modes[i - 1])))
                throw BakeError("hihat.rattle.modes: base mode indices, rising");
            if (!(q.modeGain[i] >= 0.0) || !std::isfinite(q.modeGain[i]))
                throw BakeError("hihat.rattle.mode_gain must be finite and >= 0");
            q.modes.push_back(static_cast<int>(m));
        }
        q.microVelocity = ra->at("micro_velocity").number();
        q.bandVelocity = ra->at("band_velocity").number();
        if (!(q.bandVelocity > 0.0 && q.bandVelocity <= 1.0))
            throw BakeError("hihat.rattle.band_velocity must be in (0, 1]");
        q.startS = ra->at("start_s").number();
        q.strengthMin = ra->at("strength_min").number();
        const double sets = ra->at("phase_sets").number(), seed = ra->at("seed").number();
        if (!(q.microVelocity > 0.0 && q.microVelocity <= 1.0) || !(q.startS >= 0.0 && q.startS < 1.0) ||
            !(q.strengthMin >= 0.0 && q.strengthMin <= 1.0) || sets != std::floor(sets) || sets < 1.0 || sets > 16.0 ||
            !(seed >= 0.0 && seed < 9007199254740992.0) || seed != std::floor(seed))
            throw BakeError("hihat.rattle: micro_velocity in (0, 1], start_s in [0, 1), strength_min in [0, 1], phase_sets 1-16, seed whole");
        q.phaseSets = static_cast<int>(sets);
        q.seed = static_cast<std::uint64_t>(seed);
        q.present = true;
        rep.push_back("hi-hat rattle " + std::to_string(q.modes.size()) + " voice modes, " + std::to_string(np) + " openness points");
    }
    const auto& r = h.at("rate_knots");
    out.rateOpenness = readArray(r.at("openness"), "hihat.rate_knots.openness", {0}, rep);
    const size_t nr = out.rateOpenness.size();
    if (nr < 2 || out.rateOpenness.front() != 0.0)
        throw BakeError("hihat.rate_knots: at least two, from openness 0");
    for (size_t i = 1; i < nr; ++i)
        if (!(out.rateOpenness[i] > out.rateOpenness[i - 1]))
            throw BakeError("hihat.rate_knots.openness must be ascending");
    out.rates = readArray(r.at("rates"), "hihat.rate_knots.rates", {nr, nb}, rep);
    for (double x : out.rates)
        if (!(x > 0.0) || !std::isfinite(x))
            throw BakeError("hihat.rate_knots.rates must be positive");
    out.chokeRate = h.at("choke_rate").number();
    const auto& f = h.at("foot");
    out.footClosedBelow = f.at("closed_below").number();
    out.footRearmAbove = f.at("rearm_above").number();
    out.footWindowS = f.at("speed_window_s").number();
    out.footFullSpeed = f.at("full_speed").number();
    out.footMinVelocity = f.at("v_min").number();
    out.pedalSmoothS = h.at("pedal_smoothing_s").number();
    out.endFadeS = h.at("end_fade_s").number();
    if (!(out.frameS > 0.0) || !(out.chokeRate > 0.0) || !(out.footWindowS > 0.0) || !(out.footFullSpeed > 0.0) ||
        !(out.footClosedBelow < out.footRearmAbove) || !(out.pedalSmoothS > 0.0) || !(std::fabs(out.endFadeS - out.frameS) < 1e-12))
        throw BakeError("hihat: frame length, choke rate, foot or pedal settings out of range (the end fade is one frame)");
    rep.push_back("hi-hat       " + std::to_string(out.knots.size()) + " knots (" + std::to_string(out.open.size()) +
                  " open, " + std::to_string(out.splash.size()) + " splash), up to " + std::to_string(out.maxFrames) + " frames of " + fmt("%.3f s", out.frameS) +
                  fmt(", choke %.4g/s", out.chokeRate));
}

// Mechanisms present in the Python engine but not implemented here (PORT_MAP stages 3+).
std::vector<std::string> unsupportedMechanisms(const json::Value& e)
{
    std::vector<std::string> out;
    if (e.at("articulation").string() != "stick") out.push_back("brush articulation");
    if (!e.at("vel_participation").boolean() && e.find("tau_ref_ms") == nullptr)
        out.push_back("hertz_vel_scale (no velocity participation table, and the bake has no tau_ref_ms)");
    if (eff(e, "contact_tau_ms") > 0.0) out.push_back("contact sinc stick profile (contact_tau_ms)");
    if (eff(e, "tip_contact_ms") > 0.0 && !e.at("permode_contact").boolean())
        out.push_back("Gaussian contact force (tip_contact_ms > 0 without permode_contact)");
    if (eff(e, "release_gain") > 0.0 && eff(e, "tip_contact_ms") > 0.0 && !e.at("permode_contact").boolean())
        out.push_back("contact release pulse");
    if (eff(e, "rate_jitter") > 0.0) out.push_back("wander rate jitter (draws extra random numbers)");
    if (eff(e, "nl_amount") > 1e-6) out.push_back("NL redistribution (nl_amount > 0; off in the plugin)");
    if (eff(e, "hf_bloom_modes") > 0) out.push_back("HF bloom bank");
    if (eff(e, "sparkle_clusters") > 0 && eff(e, "sparkle_depth") > 0.0) out.push_back("sparkle");
    if (eff(e, "atk_noise") > 0.0) out.push_back("attack noise burst");
    // An edge band envelope without NPZ data does nothing in Python (_eb_active is never
    // set, lines 574 and 610), so only the NPZ case needs the edge_npz block.
    return out;
}

double clamp01(double x) { return std::min(std::max(x, 0.0), 1.0); }

// numpy's pairwise summation (pairwise_sum in loops_utils.h), as used by add.reduce
// along a contiguous axis. A row sum is the additive identity (0) plus this sum.
double numpyPairwiseSum(const double* a, size_t n)
{
    if (n < 8)
    {
        double res = 0.0;
        for (size_t i = 0; i < n; ++i)
            res += a[i];
        return res;
    }
    if (n <= 128)
    {
        double r[8];
        for (int j = 0; j < 8; ++j)
            r[j] = a[j];
        size_t i = 8;
        for (; i < n - (n % 8); i += 8)
            for (int j = 0; j < 8; ++j)
                r[j] += a[i + size_t(j)];
        double res = ((r[0] + r[1]) + (r[2] + r[3])) + ((r[4] + r[5]) + (r[6] + r[7]));
        for (; i < n; ++i)
            res += a[i];
        return res;
    }
    size_t n2 = n / 2;
    n2 -= n2 % 8;
    return numpyPairwiseSum(a, n2) + numpyPairwiseSum(a + n2, n - n2);
}

// _apply_strike lines 1073-1091: per-mode Gaussian force envelopes, DC-normalised per mode.
std::vector<double> computeContactForce(const std::vector<double>& freq, double position, const EngineParams& p,
                                        int& lenOut)
{
    const size_t n = freq.size();
    const double pos = clamp01(position);
    const double edgeFrac = clamp01(1.0 - pos / 0.5);
    const double tau0 = p.tipTau0 + edgeFrac * (p.shldTau0 - p.tipTau0);
    const double tauM = p.tipTauMax + edgeFrac * (p.shldTauMax - p.tipTauMax);
    const double fMax = *std::max_element(freq.begin(), freq.end());
    std::vector<double> tau(n), sig(n);
    double sigMax = -1.0;
    for (size_t i = 0; i < n; ++i)
    {
        const double fNorm = std::sqrt(freq[i] / (fMax + 1e-9));
        tau[i] = tauM - (tauM - tau0) * fNorm;
        sig[i] = std::max(tau[i] * p.sigmaRatio, 1.0);
        sigMax = std::max(sigMax, sig[i]);
    }
    const int len = static_cast<int>(tauM + 3.0 * sigMax) + 1;
    std::vector<double> f(n * size_t(len));
    for (size_t i = 0; i < n; ++i)
    {
        double* row = f.data() + i * size_t(len);
        for (int k = 0; k < len; ++k)
        {
            const double x = (static_cast<double>(k) - tau[i]) / sig[i];
            row[k] = std::exp(-0.5 * (x * x));
        }
        const double denom = (0.0 + numpyPairwiseSum(row, size_t(len))) + 1e-9;
        for (int k = 0; k < len; ++k)
            row[k] = row[k] / denom;
    }
    lenOut = len;
    return f;
}

Pcg64 readStream(const json::Value& s, const std::string& name, std::vector<std::string>& report)
{
    Pcg64 g(parseHexU128(s.at("state").string()), parseHexU128(s.at("inc").string()));
    Pcg64 check = g;
    const auto& raw = s.at("first_raw_u64").array();
    for (size_t i = 0; i < raw.size(); ++i)
    {
        const uint64_t want = parseHexU64(raw[i].string());
        const uint64_t got = check.nextU64();
        if (want != got)
            throw BakeError("PCG64 stream '" + name + "': raw output " + std::to_string(i) + " is " + hex64(got) +
                            ", numpy gave " + hex64(want));
    }
    report.push_back("pcg64 ok     " + name + ": first " + std::to_string(raw.size()) + " raw outputs match numpy");
    return g;
}

// numpy uniform() is `low + range * u`. Depending on how numpy was compiled, that
// expression may or may not be fused into one FMA. Both forms are numpy's uniform();
// the check accepts either, as long as one form matches every element.
enum class UniformForm { Unfused, Fused };

const char* formName(UniformForm f) { return f == UniformForm::Unfused ? "low + range*u" : "fma(range, u, low)"; }

double uniformAs(UniformForm f, double low, double range, double u)
{
    return f == UniformForm::Unfused ? low + range * u : std::fma(range, u, low);
}

// Regenerates `uniform(low, high, n)` (optionally times a factor / a +-1 choice) and
// compares it with the baked numpy array. Returns the matching form.
template <typename Gen>
UniformForm verifyAgainstNumpy(const std::vector<double>& baked, const char* name, Gen&& generate)
{
    for (UniformForm f : {UniformForm::Unfused, UniformForm::Fused})
    {
        const std::vector<double> mine = generate(f);
        if (mine.size() == baked.size() && std::memcmp(mine.data(), baked.data(), mine.size() * sizeof(double)) == 0)
            return f;
    }
    // Report the first mismatch for the unfused form.
    const std::vector<double> mine = generate(UniformForm::Unfused);
    for (size_t i = 0; i < mine.size() && i < baked.size(); ++i)
        if (mine[i] != baked[i])
            throw BakeError(std::string("PCG64/numpy mismatch in ") + name + " at index " + std::to_string(i) + ": " +
                            fmt("%.17g", mine[i]) + " vs numpy " + fmt("%.17g", baked[i]));
    throw BakeError(std::string("PCG64/numpy mismatch in ") + name + " (length)");
}

// The bake's doublets block (tools/add_doublets_data.py; Bake.h, DoubletData): its arrays, checked as the
// tool checks them (a parent index per twin, each mode at most once, a split that is not 0, a ratio in
// (0, 1]).
void readDoublets(const json::Value& d, const BakeData& b, DoubletData& out, std::vector<std::string>& rep)
{
    const size_t n = static_cast<size_t>(b.numModes);
    const auto parents = readArray(d.at("parent_index"), "doublets.parent_index", {0}, rep);
    const size_t t = parents.size();
    if (t == 0)
        throw BakeError("doublets: no twins");
    out.splitHz = readArray(d.at("split_hz"), "doublets.split_hz", {t}, rep);
    out.ratio = readArray(d.at("ratio"), "doublets.ratio", {t}, rep);
    std::vector<uint8_t> seen(n, 0);
    out.parent.resize(t);
    for (size_t k = 0; k < t; ++k)
    {
        const double x = parents[k];
        if (!(x >= 0.0 && x < double(n)) || x != std::floor(x))
            throw BakeError("doublets.parent_index: " + fmt("%.17g", x) + " is not a mode index");
        const size_t p = static_cast<size_t>(x);
        if (seen[p] != 0)
            throw BakeError("doublets.parent_index: mode " + std::to_string(p) + " has two twins");
        seen[p] = 1;
        out.parent[k] = static_cast<int>(p);
        if (!(std::isfinite(out.splitHz[k]) && out.splitHz[k] != 0.0))
            throw BakeError("doublets.split_hz: twin " + std::to_string(k) + " has no split");
        if (!(out.ratio[k] > 0.0 && out.ratio[k] <= 1.0))
            throw BakeError("doublets.ratio: twin " + std::to_string(k) + " is not in (0, 1]");
    }
    if (const json::Value* src = d.find("source"); src != nullptr && src->isObject())
    {
        if (const json::Value* p = src->find("path"); p != nullptr && p->isString())
            out.sourcePath = p->string();
        if (const json::Value* m = src->find("md5"); m != nullptr && m->isString())
            out.sourceMd5 = m->string();
    }
    out.present = true;
    rep.push_back("doublets     " + std::to_string(t) + " twins on " + std::to_string(n) + " modes (" + out.sourcePath + ")");
}

// The bake's edge tail block (tools/apply_refit.py; Bake.h, EdgeTailData), checked: its shape against the
// edge data's velocity rows and the mode count (before twins), snapshot times rising and after the start,
// gains finite and within ln 20 (26 dB) either way.
void readEdgeTail(const json::Value& d, const BakeData& b, EdgeTailData& out, std::vector<std::string>& rep)
{
    if (! b.edgeNpz.present)
        throw BakeError("edge_tail: the bake has no edge envelope data");
    const size_t n = static_cast<size_t>(b.numModes), nv = b.edgeNpz.velocities.size();
    out.startS = d.at("start_s").number();
    if (!(std::isfinite(out.startS) && out.startS >= 0.0))
        throw BakeError("edge_tail.start_s: " + fmt("%.17g", out.startS) + " is not a time");
    out.timesS = readArray(d.at("times_s"), "edge_tail.times_s", {0}, rep);
    const size_t ns = out.timesS.size();
    if (ns == 0)
        throw BakeError("edge_tail.times_s: no snapshots");
    for (size_t s = 0; s < ns; ++s)
        if (!(std::isfinite(out.timesS[s]) && out.timesS[s] > (s == 0 ? out.startS : out.timesS[s - 1])))
            throw BakeError("edge_tail.times_s: snapshot " + std::to_string(s) + " is not after the one before (or the start)");
    out.lnGain = readArray(d.at("ln_gain"), "edge_tail.ln_gain", {nv, ns, n}, rep);
    const double bound = std::log(20.0);
    for (size_t i = 0; i < out.lnGain.size(); ++i)
        if (!(std::isfinite(out.lnGain[i]) && std::fabs(out.lnGain[i]) <= bound))
            throw BakeError("edge_tail.ln_gain: value " + std::to_string(i) + " is not finite or beyond 26 dB");
    out.numRows = static_cast<int>(nv);
    out.numSnaps = static_cast<int>(ns);
    if (const json::Value* src = d.find("source"); src != nullptr && src->isObject())
    {
        if (const json::Value* p = src->find("path"); p != nullptr && p->isString())
            out.sourcePath = p->string();
        if (const json::Value* m = src->find("md5"); m != nullptr && m->isString())
            out.sourceMd5 = m->string();
    }
    out.present = true;
    rep.push_back("edge tail    " + std::to_string(nv) + " rows x " + std::to_string(ns) + " snapshots x " + std::to_string(n) + " modes (" + out.sourcePath + ")");
}

} // namespace

bool doubletsApply(const BakeData& b, size_t slot) noexcept
{
    return b.doublets.present && ! b.hihat.present && slot < b.slots.size();
}

int swellEdgeSlot(const BakeData& b) noexcept
{
    if (b.hihat.present || b.stack.present)
        return -1;
    for (size_t i = 0; i < b.slots.size(); ++i)
        if (b.slots[i].name == "EDGE")
            return static_cast<int>(i);
    return -1;
}

bool swellApplies(const BakeData& b, size_t slot) noexcept
{
    if (slot >= b.slots.size() || swellEdgeSlot(b) < 0)
        return false;
    const SlotData& s = b.slots[slot];
    return s.position > 0.25 && s.position < 0.75 && ! chainCountsAsEdge(s.id);
}

bool swellHasTables(const BakeData& b, size_t slot) noexcept
{
    return swellApplies(b, slot) && ! b.slots[slot].loudnessDb.empty()
           && ! b.slots[size_t(swellEdgeSlot(b))].loudnessDb.empty();
}

double loudnessAt(const SlotData& s, double v) noexcept
{
    const auto& tv = s.loudnessV;
    const auto& td = s.loudnessDb;
    if (tv.empty() || td.size() != tv.size())
        return 0.0;
    if (! (v > tv.front()))
        return td.front();
    if (v >= tv.back())
        return td.back();
    size_t k = 1;
    while (v > tv[k])
        ++k;
    return td[k - 1] + (td[k] - td[k - 1]) * (v - tv[k - 1]) / (tv[k] - tv[k - 1]);
}

bool doubletsOn(const BakeData& b, const Tuning& t) noexcept
{
    if (! b.doublets.present || b.hihat.present)
        return false;
    for (size_t s = 0; s < b.slots.size() && s < t.articulations.size(); ++s)
        if (t.articulations[s].doubletsPct > 0.0)
            return true;
    return false;
}

namespace
{
// A per-mode array (n entries; empty: absent) grows by each twin's parent's value.
template <typename T>
void growModes(std::vector<T>& v, const std::vector<int>& parent, size_t n)
{
    if (v.size() != n)
        return;
    v.reserve(n + parent.size());
    for (int p : parent)
        v.push_back(v[size_t(p)]);
}
// Rows of n modes (row-major, e.g. velocities x modes): every row grows by its parents' values.
void growRows(std::vector<double>& v, const std::vector<int>& parent, size_t n)
{
    if (v.empty())
        return;
    if (v.size() % n != 0)
        throw BakeError("bakeWithTwins: a table is not rows of the bake's modes");
    const size_t rows = v.size() / n, t = parent.size(), w = n + t;
    std::vector<double> out(rows * w);
    for (size_t r = 0; r < rows; ++r)
    {
        std::copy(v.begin() + std::ptrdiff_t(r * n), v.begin() + std::ptrdiff_t((r + 1) * n), out.begin() + std::ptrdiff_t(r * w));
        for (size_t k = 0; k < t; ++k)
            out[r * w + n + k] = v[r * n + size_t(parent[k])];
    }
    v.swap(out);
}
// One row per mode (modes x cols, row-major, e.g. a velocity participation table): each twin's row is its parent's.
void growModeRows(std::vector<double>& v, const std::vector<int>& parent, size_t n)
{
    if (v.empty())
        return;
    if (v.size() % n != 0)
        throw BakeError("bakeWithTwins: a table is not one row per mode");
    const size_t cols = v.size() / n;
    v.reserve(v.size() + parent.size() * cols);
    for (int p : parent)
        for (size_t c = 0; c < cols; ++c)
            v.push_back(v[size_t(p) * cols + c]);
}
void growNpz(EdgeNpz& z, const std::vector<int>& parent, size_t n)
{
    if (! z.present)
        return;
    growRows(z.velw, parent, n);
    growModes(z.bandIndex, parent, n);
    growModes(z.voiceAlpha, parent, n);
}
} // namespace

std::shared_ptr<const BakeData> bakeWithTwins(const BakeData& src)
{
    if (! src.doublets.present)
        throw BakeError("bakeWithTwins: the bake has no doublets block");
    if (src.hihat.present)
        throw BakeError("bakeWithTwins: the hi-hat takes no doublets");
    if (src.twinsBuilt)
        throw BakeError("bakeWithTwins: the twins are built already");
    auto out = std::make_shared<BakeData>(src);
    BakeData& b = *out;
    const size_t n = size_t(src.numModes), t = src.doublets.parent.size();
    const auto& par = src.doublets.parent;
    for (auto* v : {&b.freqHz, &b.t60S, &b.driftHz, &b.excNorm, &b.edgeWeight, &b.bellWeight, &b.pickL, &b.pickR,
                    &b.lfoRateHz, &b.lfoPhase, &b.gainL, &b.gainR, &b.mfBandpass, &b.lfSigmoid, &b.pkTBow, &b.pkTEdge,
                    &b.pythonT60S, &b.pythonLfoRateHz})
        growModes(*v, par, n);
    growModes(b.velTiltModeBand, par, n);
    growModes(b.bowOnsetModeBand, par, n);
    growRows(b.pkTEdgeByVel, par, n);
    growNpz(b.edgeNpz, par, n);
    growRows(b.edgeTail.lnGain, par, n); // each twin takes its parent's tail gains
    for (auto& s : b.slots)
    {
        growModeRows(s.bowVp.curves, par, n);
        growModeRows(s.bellVp.curves, par, n);
        growNpz(s.envelopeNpz, par, n);
        s.contactForce.clear(); // Engine's only (FastEngine computes its contact force from the frequencies)
        s.contactForce.shrink_to_fit();
    }
    b.numBaseModes = int(n);
    b.numModes = int(n + t);
    b.twinsBuilt = true;
    // The contact-phase step at the bake's rate, from each twin's own frequency and its parent's T60.
    b.modeStepRe.resize(n + t);
    b.modeStepIm.resize(n + t);
    for (size_t i = n; i < n + t; ++i)
    {
        const double w = b.twoPi * b.oscFreqHz(i) / b.sampleRate;
        const double e = std::exp(-b.log1000 / (b.t60S[i] * b.sampleRate));
        b.modeStepRe[i] = std::cos(w) * e;
        b.modeStepIm[i] = std::sin(w) * e;
    }
    for (auto* v : {&b.freqHz, &b.t60S, &b.excNorm, &b.pickL, &b.gainL, &b.pythonT60S, &b.modeStepRe})
        if (v->size() != n + t)
            throw BakeError("bakeWithTwins: a per-mode array did not grow");
    b.report.push_back("twins        " + std::to_string(t) + " twin lanes built after the " + std::to_string(n) + " modes");
    return out;
}

int BakeData::slotIndex(const std::string& name) const
{
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i].name == name) return static_cast<int>(i);
    return -1;
}

namespace
{
// ---- A preset made of parts (docs/PORT_MAP.md, live-engine decisions 38 to 40)

// tools/scratch/pitch.py's shift_bands: along the band axis of a rows x n table, band b takes the value at band
// position b + s (clipped to 0 .. n - 1), linear between bands; the end bands held.
void shiftBands(std::vector<double>& v, size_t n, double s)
{
    if (n == 0 || v.size() % n != 0)
        throw BakeError("shiftBands: not a rows x bands table");
    const size_t rows = v.size() / n;
    std::vector<double> out(v.size());
    for (size_t b = 0; b < n; ++b)
    {
        const double pos = std::min(std::max(static_cast<double>(b) + s, 0.0), static_cast<double>(n - 1));
        const size_t lo = static_cast<size_t>(std::floor(pos));
        const size_t hi = std::min(lo + 1, n - 1);
        const double w = pos - static_cast<double>(lo);
        for (size_t r = 0; r < rows; ++r)
            out[r * n + b] = v[r * n + lo] * (1.0 - w) + v[r * n + hi] * w;
    }
    v.swap(out);
}

// The pitch the bake is built at: the override (a rebuild at another PITCH), else its tuning block's
// pitch_semitones, else 0.
double builtPitch(const json::Value& root, const double* pitchOverride)
{
    double p = 0.0;
    if (pitchOverride != nullptr)
        p = *pitchOverride;
    else if (const json::Value* t = root.find("tuning"); t != nullptr && t->isObject())
        if (const json::Value* c = t->find("cymbal"); c != nullptr && c->isObject())
            if (const json::Value* x = c->find(kPitchKey); x != nullptr && x->isNumber())
                p = x->number();
    if (!(p >= kPitchMin && p <= kPitchMax))
        throw BakeError("pitch_semitones must lie in -12 to 12");
    if (p == 0.0)
        return p;
    const auto has = [&](const char* key) { const json::Value* v = root.find(key); return v != nullptr && !v->isNull(); };
    if (!has("stack"))
        throw BakeError("a pitch other than 0 needs a stack part's bake (a stack block)");
    if (has("added_modes") || has("doublets") || has("edge_tail") || has("hihat"))
        throw BakeError("PITCH moves a bake without added modes, doublets, an edge tail or a hi-hat block");
    // An entry's own envelope data (decision 42) moves with edge_npz's (buildBake).
    return p;
}

// A capture's frames x 22 table (mode_share, noise_rms), checked: values finite within lo .. hi (hi < 0: none).
void readStackTable(const json::Value& t, const std::string& name, double lo, double hi, double& frameS, int& frames,
                    std::vector<double>& out, std::vector<std::string>& rep)
{
    frameS = t.at("frame_dur_s").number();
    if (!(frameS > 0.0) || !std::isfinite(frameS))
        throw BakeError(name + ".frame_dur_s must be above 0");
    const auto shape = shapeOf(t.at("data"));
    if (shape.size() != 2 || shape[0] < 1 || shape[1] != size_t(kExcitationBands))
        throw BakeError(name + ".data: expected frames x 22 bands");
    out = readArray(t.at("data"), name + ".data", {shape[0], shape[1]}, rep);
    for (double x : out)
        if (!std::isfinite(x) || x < lo || (hi >= lo && x > hi))
            throw BakeError(name + ".data: a value is not finite or outside its range");
    frames = static_cast<int>(shape[0]);
}

// The stack block (tools/add_stack_rows.py): the part, its rows and their captures, the share and noise data
// moved to the built pitch (decision 40: band b reads the data's band b + (data pitch - pitch) / 4, linear,
// clamped; the bands whose upper edge is at or below 300 Hz keep share 1 and noise 0).
void readStack(const json::Value& root, BakeData& b, double pitch, std::vector<std::string>& rep)
{
    const auto& slotArr = root.at("slots").array();
    const json::Value* st = root.find("stack");
    if (st == nullptr || st->isNull())
    {
        for (const auto& s : slotArr)
            if (const json::Value* r = s.find("stack_row"); r != nullptr && !r->isNull())
                throw BakeError("slots[].stack_row without a stack block");
        return;
    }
    auto& sp = b.stack;
    if (st->at("format").string() != "cymbalis-stack-part-1")
        throw BakeError("stack: format must be \"cymbalis-stack-part-1\"");
    sp.present = true;
    sp.preset = st->at("preset").string();
    sp.part = st->at("part").string();
    sp.piece = st->at("piece").string();
    sp.dataPitch = st->at("data_pitch_semitones").number();
    sp.noise = st->at("noise").boolean();
    sp.noiseOutputGainDb = st->at("noise_output_gain_db").number();
    sp.builtPitch = pitch;
    if (!(sp.dataPitch >= kPitchMin && sp.dataPitch <= kPitchMax) || !std::isfinite(sp.noiseOutputGainDb))
        throw BakeError("stack: data_pitch_semitones must lie in -12 to 12 and noise_output_gain_db be finite");
    sp.bandEdgesHz = readArray(st->at("band_edges_hz"), "stack.band_edges_hz", {size_t(kExcitationBands) + 1}, rep);
    for (size_t j = 1; j < sp.bandEdgesHz.size(); ++j)
        if (!(sp.bandEdgesHz[j] > sp.bandEdgesHz[j - 1]))
            throw BakeError("stack.band_edges_hz must rise");
    if (b.hihat.present || !b.addedModes.empty())
        throw BakeError("stack: a stack part has no hi-hat block or added modes");
    const double shift = (sp.dataPitch - pitch) / 4.0;
    int rows = 0, captures = 0;
    for (size_t i = 0; i < slotArr.size() && i < b.slots.size(); ++i)
    {
        const json::Value* r = slotArr[i].find("stack_row");
        if (r == nullptr || r->isNull())
            continue;
        SlotData& slot = b.slots[i];
        StackRow& row = slot.stack;
        const std::string name = "slots[" + slot.name + "].stack_row";
        row.present = true;
        row.label = r->at("label").string();
        row.roundRobin = r->at("round_robin").boolean();
        ++rows;
        if (!row.roundRobin)
        {
            if (r->find("captures") != nullptr)
                throw BakeError(name + ": a row that is not round robin has no captures");
            row.gainDb = r->at("gain_db").number();
            if (!std::isfinite(row.gainDb))
                throw BakeError(name + ".gain_db is not finite");
            row.gain = std::pow(10.0, row.gainDb / 20.0);
            continue;
        }
        // Decision 42: or its entry's own envelope data (at 0.0, without own modes), which then plays wherever
        // the strike lands.
        if (!b.edgeNpz.present || slot.ownModes.present || slot.position != 0.0)
            throw BakeError(name + ": a round-robin row strikes the bake's NPZ edge envelopes or its entry's own (an entry at 0.0)");
        row.ownData = slot.envelopeNpz.present;
        const EdgeNpz& rowNpz = row.ownData ? slot.envelopeNpz : b.edgeNpz;
        const std::string rowNpzName = row.ownData ? "slots[" + slot.name + "].envelope_npz" : std::string("edge_npz");
        if (b.edgeNpz.numBands != kExcitationBands)
            throw BakeError(name + ": the envelopes need 22 bands");
        if (b.params.contactPermode)
            throw BakeError(name + ": a round-robin row's part has no contact phase (its envelope sets the strike's level)");
        const auto& caps = r->at("captures").array();
        if (caps.empty() || caps.size() > size_t(kMaxStackCaptures))
            throw BakeError(name + ": a round-robin row has 1 to " + std::to_string(kMaxStackCaptures) + " captures");
        for (size_t k = 0; k < caps.size(); ++k)
        {
            const auto& c = caps[k];
            const std::string cn = name + ".captures[" + std::to_string(k) + "]";
            StackCapture cap;
            if (const json::Value* src = c.find("source"); src != nullptr && src->isString())
                cap.source = src->string();
            cap.velocity = c.at("velocity").number();
            const auto& vel = rowNpz.velocities;
            const auto at = std::find(vel.begin(), vel.end(), cap.velocity);
            if (at == vel.end())
                throw BakeError(cn + ".velocity " + fmt("%.17g", cap.velocity) + " is not one of " + rowNpzName + ".velocities");
            cap.envRow = static_cast<int>(at - vel.begin());
            cap.gainDb = c.at("gain_db").number();
            if (!std::isfinite(cap.gainDb))
                throw BakeError(cn + ".gain_db is not finite");
            cap.gain = std::pow(10.0, cap.gainDb / 20.0);
            readStackTable(c.at("mode_share"), cn + ".mode_share", 0.0, 1.0, cap.shareFrameS, cap.shareFrames, cap.share, rep);
            const json::Value* nz = c.find("noise_rms");
            if ((nz != nullptr && !nz->isNull()) != sp.noise)
                throw BakeError(cn + (sp.noise ? ": noise_rms missing" : ": noise_rms on a part without noise"));
            if (sp.noise)
                readStackTable(*nz, cn + ".noise_rms", 0.0, -1.0, cap.noiseFrameS, cap.noiseFrames, cap.noise, rep);
            if (shift != 0.0)
            {
                shiftBands(cap.share, size_t(kExcitationBands), shift);
                if (!cap.noise.empty())
                    shiftBands(cap.noise, size_t(kExcitationBands), shift);
            }
            for (size_t j = 0; j < size_t(kExcitationBands); ++j)
                if (sp.bandEdgesHz[j + 1] <= 300.0)
                {
                    for (int f = 0; f < cap.shareFrames; ++f)
                        cap.share[size_t(f) * size_t(kExcitationBands) + j] = 1.0;
                    for (int f = 0; f < cap.noiseFrames; ++f)
                        cap.noise[size_t(f) * size_t(kExcitationBands) + j] = 0.0;
                }
            row.captures.push_back(std::move(cap));
            ++captures;
        }
    }
    if (rows == 0)
        throw BakeError("stack: no entry has a stack_row");
    rep.push_back("stack        part " + sp.part + " of " + sp.preset + " (" + sp.piece + "): " + std::to_string(rows) + " rows, " +
                  std::to_string(captures) + " captures" + (sp.noise ? " with noise" : "") + fmt(", built at pitch %+g", pitch) +
                  fmt(" (data at %+g)", sp.dataPitch));
}

std::shared_ptr<const BakeData> buildBake(const json::Value& root, const std::string& path, const double* pitchOverride)
{
    auto bake = std::make_shared<BakeData>();
    BakeData& b = *bake;
    auto& rep = b.report;
    b.path = path;

    try
    {
        if (delta::isDelta(root))
            throw BakeError(path + ": a part delta (PartDelta.h): it loads with its base bake, through loadBake(path) or "
                                   "the instrument layer's preset library, not on its own");
        if (root.at("format").string() != "cymbalis-bake")
            throw BakeError("not a cymbalis bake file");
        b.formatVersion = static_cast<int>(root.at("format_version").number());
        if (b.formatVersion != kFormatVersion)
            throw BakeError("unsupported bake format_version " + std::to_string(b.formatVersion));

        b.sampleRate = root.at("sample_rate").number();
        b.numModes = static_cast<int>(root.at("n_modes").number());
        const size_t n = static_cast<size_t>(b.numModes);
        const auto& c = root.at("constants");
        b.log1000 = c.at("log1000").number();
        b.twoPi = c.at("two_pi").number();
        b.ampSkipThreshold = c.at("amp_skip_threshold").number();
        b.overrides = root.at("overrides");
        // PITCH (a stack part, decision 40): moved before every derivation below, as if the bake were
        // tools/scratch/pitch.py's at -pitch semitones.
        const double pitch = builtPitch(root, pitchOverride);
        const double pitchRatio = std::pow(2.0, pitch / 12.0);
        // edge_npz's band index as written, before PITCH moves it: an entry's own envelope data is checked
        // against it (decision 42).
        std::vector<int> edgeBandWritten;

        // Modes added after the bake (Bake.h, addedModes): listed by the step that added them.
        b.numOwnModes = b.numModes;
        if (const json::Value* am = root.find("added_modes"); am != nullptr && !am->isNull())
        {
            for (const auto& v : am->at("indices").array())
            {
                const double x = v.number();
                if (!(x >= 0.0 && x < double(n)) || x != std::floor(x))
                    throw BakeError("added_modes.indices: " + fmt("%.17g", x) + " is not a mode index");
                const int k = static_cast<int>(x);
                if (!b.addedModes.empty() && k <= b.addedModes.back())
                    throw BakeError("added_modes.indices must be ascending");
                b.addedModes.push_back(k);
            }
            if (b.addedModes.empty() || b.addedModes.size() >= n)
                throw BakeError("added_modes.indices: need at least one added mode and one of the preset's own");
            b.numOwnModes = b.numModes - static_cast<int>(b.addedModes.size());
            rep.push_back("added modes  " + std::to_string(b.addedModes.size()) + " added to the preset's own " +
                          std::to_string(b.numOwnModes) + " (seeded values as baked; own modes checked below)");
        }
        // Modes whose stereo picks are baked, not seeded (Bake.h, bakedPicks).
        if (const json::Value* bp = root.find("baked_picks"); bp != nullptr && !bp->isNull())
        {
            for (const auto& v : bp->at("indices").array())
            {
                const double x = v.number();
                if (!(x >= 0.0 && x < double(n)) || x != std::floor(x))
                    throw BakeError("baked_picks.indices: " + fmt("%.17g", x) + " is not a mode index");
                const int k = static_cast<int>(x);
                if (!b.bakedPicks.empty() && k <= b.bakedPicks.back())
                    throw BakeError("baked_picks.indices must be ascending");
                b.bakedPicks.push_back(k);
            }
            rep.push_back("baked picks  " + std::to_string(b.bakedPicks.size()) + " modes' pick_l / pick_r as baked");
        }

        const auto& sh = root.at("shared");
        b.freqHz = readArray(sh.at("freq_hz"), "shared.freq_hz", {n}, rep);
        b.t60S = readArray(sh.at("t60_s"), "shared.t60_s", {n}, rep);
        b.driftHz = readArray(sh.at("drift_hz"), "shared.drift_hz", {n}, rep);
        b.excNorm = readArray(sh.at("exc_norm"), "shared.exc_norm", {n}, rep);
        b.edgeWeight = readArray(sh.at("edge_weight"), "shared.edge_weight", {n}, rep);
        b.bellWeight = readArray(sh.at("bell_weight"), "shared.bell_weight", {n}, rep);
        b.pickL = readArray(sh.at("pick_l"), "shared.pick_l", {n}, rep);
        b.pickR = readArray(sh.at("pick_r"), "shared.pick_r", {n}, rep);
        b.lfoRateHz = readArray(sh.at("lfo_rate_hz"), "shared.lfo_rate_hz", {n}, rep);
        b.lfoPhase = readArray(sh.at("lfo_phase"), "shared.lfo_phase", {n}, rep);
        // Arrays for later stages: parsed and checksummed now so a bad bake fails early.
        for (const char* key : {"mode_id", "nl_lf_mask", "nl_mf_mask", "nl_hf_mask", "lf_sigmoid", "mf_bandpass",
                                "pk_t_bow_s", "pk_t_edge_s", "vel_tilt_mode_band", "bow_onset_mode_band"})
        {
            const json::Value& v = sh.at(key);
            if (!v.isNull()) readArray(v, std::string("shared.") + key, {n}, rep);
        }
        for (const char* key : {"vel_tilt_velocities", "vel_tilt_reference"})
        {
            const json::Value& v = sh.at(key);
            if (!v.isNull()) readArray(v, std::string("shared.") + key, {0}, rep);
        }
        if (const json::Value& v = sh.at("bow_onset_band_edges_hz"); !v.isNull())
            b.bowOnsetBandEdges = readArray(v, "shared.bow_onset_band_edges_hz", {0}, rep);
        if (!sh.at("vel_tilt_fractions").isNull())
            readArray(sh.at("vel_tilt_fractions"), "shared.vel_tilt_fractions", {0, 0}, rep);

        b.modeStepRe = readArray(sh.at("mode_step_re"), "shared.mode_step_re", {n}, rep);
        b.modeStepIm = readArray(sh.at("mode_step_im"), "shared.mode_step_im", {n}, rep);
        if (pitch != 0.0)
        {
            for (size_t i = 0; i < n; ++i)
            {
                b.freqHz[i] *= pitchRatio;
                b.driftHz[i] *= pitchRatio;
                const double mag = std::hypot(b.modeStepRe[i], b.modeStepIm[i]);
                const double ph = std::atan2(b.modeStepIm[i], b.modeStepRe[i]) * pitchRatio;
                b.modeStepRe[i] = mag * std::cos(ph);
                b.modeStepIm[i] = mag * std::sin(ph);
            }
            rep.push_back("pitch        " + fmt("%+g semitones: every mode's frequency, drift and step x ", pitch) + fmt("%.9g", pitchRatio));
        }

        const auto sos = readArray(root.at("hp_right").at("sos"), "hp_right.sos", {1, 6}, rep);
        for (int i = 0; i < 6; ++i)
            b.hpSos[i] = sos[size_t(i)];
        if (b.hpSos[3] != 1.0)
            throw BakeError("hp_right.sos: a0 must be 1");

        // ---- engine-wide parameters: every slot must agree (only overlays differ per slot)
        const auto& slotArr = root.at("slots").array();
        if (slotArr.empty())
            throw BakeError("bake has no slots");
        const json::Value& e0 = slotArr.at(0).at("effective");
        for (const auto& s : slotArr)
            for (const auto& kv : e0.object())
            {
                if (kv.first == "bow_onset_gains_active" || kv.first == "stick_gain") continue; // overlay-specific
                const json::Value* other = s.at("effective").find(kv.first);
                if (other == nullptr || !json::equal(kv.second, *other))
                    throw BakeError("engine-wide parameter '" + kv.first + "' differs between slots " +
                                    slotArr.at(0).at("name").string() + " and " + s.at("name").string());
            }
        EngineParams& ep = b.params;
        ep.contactPermode = eff(e0, "tip_contact_ms") > 0.0 && e0.at("permode_contact").boolean();
        ep.tipTau0 = eff(e0, "tip_tau0");
        ep.tipTauMax = eff(e0, "tip_tau_max");
        ep.shldTau0 = eff(e0, "shld_tau0");
        ep.shldTauMax = eff(e0, "shld_tau_max");
        ep.sigmaRatio = eff(e0, "sigma_ratio");
        ep.wanderDepth = eff(e0, "wander_depth");
        ep.wanderRateHz = eff(e0, "wander_rate_hz");
        ep.edgeWanderDepth = eff(e0, "edge_wander_depth");
        ep.edgeWanderRate = eff(e0, "edge_wander_rate");
        ep.lfDepth = eff(e0, "lf_sens_depth");
        ep.lfTau = eff(e0, "lf_sens_tau");
        ep.lfMin = eff(e0, "lf_min_scale");
        ep.lfMax = eff(e0, "lf_max_scale");
        ep.lfWEdge = eff(e0, "lf_edge_weight");
        ep.lfWBow = eff(e0, "lf_bow_weight");
        ep.lfWBell = eff(e0, "lf_bell_weight");
        ep.lfWanderRateBoost = eff(e0, "lf_wander_rate_boost");
        ep.lfCutoffHz = eff(e0, "lf_cutoff_hz");
        ep.velLenTilt = eff(e0, "vel_len_tilt");
        ep.velLenTiltRef = eff(e0, "vel_len_tilt_ref");
        ep.mfDepth = eff(e0, "mf_sens_depth");
        ep.mfTau = eff(e0, "mf_sens_tau");
        ep.mfMin = eff(e0, "mf_min_scale");
        ep.mfMax = eff(e0, "mf_max_scale");
        ep.mfWEdge = eff(e0, "mf_edge_weight");
        ep.mfWBow = eff(e0, "mf_bow_weight");
        ep.mfWBell = eff(e0, "mf_bell_weight");
        ep.mfLoHz = eff(e0, "mf_lo_hz");
        ep.mfHiHz = eff(e0, "mf_hi_hz");
        ep.bandEnvOnset = e0.at("band_env_onset").boolean();
        ep.birthFrac = eff(e0, "band_env_birth_frac");
        ep.velTilt = e0.at("vel_tilt").boolean();
        if (ep.bandEnvOnset)
        {
            b.pkTBow = readArray(sh.at("pk_t_bow_s"), "shared.pk_t_bow_s (used)", {n}, rep);
            if (const json::Value* byVel = sh.find("pk_t_edge_by_vel_s"); byVel != nullptr && !byVel->isNull())
            {
                b.pkTEdgeVelocities = readArray(sh.at("pk_t_edge_velocities"), "shared.pk_t_edge_velocities (used)",
                                                {0}, rep);
                const size_t nv = b.pkTEdgeVelocities.size();
                if (nv < 1)
                    throw BakeError("shared.pk_t_edge_velocities is empty");
                b.pkTEdgeByVel = readArray(*byVel, "shared.pk_t_edge_by_vel_s (used)", {nv, n}, rep);
                rep.push_back("edge pk_t    velocity-bracketed at " + std::to_string(nv) + " velocities");
            }
            else
                b.pkTEdge = readArray(sh.at("pk_t_edge_s"), "shared.pk_t_edge_s (used)", {n}, rep);
        }
        if (ep.velTilt)
        {
            b.velTiltVelocities = readArray(sh.at("vel_tilt_velocities"), "shared.vel_tilt_velocities (used)", {0}, rep);
            b.velTiltReference = readArray(sh.at("vel_tilt_reference"), "shared.vel_tilt_reference (used)", {0}, rep);
            b.velTiltBands = static_cast<int>(b.velTiltReference.size());
            b.velTiltFractions = readArray(sh.at("vel_tilt_fractions"), "shared.vel_tilt_fractions (used)",
                                           {b.velTiltVelocities.size(), size_t(b.velTiltBands)}, rep);
            const auto band = readArray(sh.at("vel_tilt_mode_band"), "shared.vel_tilt_mode_band (used)", {n}, rep);
            b.velTiltModeBand.resize(n);
            for (size_t i = 0; i < n; ++i)
            {
                b.velTiltModeBand[i] = static_cast<int>(band[i]);
                if (pitch != 0.0) // np.digitize(f, [500, 2000, 8000])
                    b.velTiltModeBand[i] = int(b.freqHz[i] >= 500.0) + int(b.freqHz[i] >= 2000.0) + int(b.freqHz[i] >= 8000.0);
                if (b.velTiltModeBand[i] < 0 || b.velTiltModeBand[i] >= b.velTiltBands)
                    throw BakeError("vel_tilt_mode_band out of range");
            }
        }
        ep.tauRefMs = effOpt(e0, "tau_ref_ms", 0.0);
        if (e0.at("edge_npz").boolean())
        {
            const json::Value* z = root.find("edge_npz");
            if (z == nullptr || z->isNull())
                throw BakeError("the preset uses NPZ edge data but the bake has no edge_npz block");
            readEdgeNpz(*z, n, b.edgeNpz, rep);
            edgeBandWritten = b.edgeNpz.bandIndex;
            if (pitch != 0.0)
            {
                // Each mode's band from its moved frequency; the envelopes and RMS correction moved with the
                // modes, by -3 log2(r) bands.
                EdgeNpz& ez = b.edgeNpz;
                const int top = ez.numBands - 1;
                for (size_t i = 0; i < n; ++i)
                {
                    const double x = std::floor(3.0 * std::log2(std::max(b.freqHz[i], 1.0) / 89.0899));
                    ez.bandIndex[i] = static_cast<int>(std::min(std::max(x, 0.0), static_cast<double>(top)));
                }
                const double bands = -3.0 * std::log2(pitchRatio);
                shiftBands(ez.envelopes, size_t(ez.numBands), bands);
                if (!ez.rmsCorrection.empty())
                    shiftBands(ez.rmsCorrection, size_t(ez.numBands), bands);
            }
            // Python builds the envelope only with an edge band envelope file (line 691); a
            // plugin bake can switch it on itself, and says why (Swish).
            const json::Value* setBy = z->find("envelope_set_by");
            if (b.edgeNpz.envelopeActive != e0.at("edge_band_env").boolean() && (setBy == nullptr || setBy->isNull()))
                throw BakeError("edge_npz.envelope_active does not match edge_band_env");
            if (setBy != nullptr && ! setBy->isNull())
                rep.push_back("edge env     envelope_active set by the bake: " + setBy->string());
        }
        else if (e0.at("edge_band_env").boolean())
            rep.push_back("edge env     edge band envelope without NPZ data: no effect, as in Python");
        // The hi-hat (tools/bake_hihat.py): its strike model, not a V19 preset.
        if (const json::Value* hh = root.find("hihat"); hh != nullptr && !hh->isNull())
        {
            if (b.edgeNpz.present || ep.contactPermode || ep.bandEnvOnset || ep.velTilt || !b.addedModes.empty())
                throw BakeError("hihat: the hi-hat bake must have no NPZ edge data, contact, onset ramp or added modes");
            readHiHat(*hh, b, b.hihat, rep);
        }
        // The sizzle chain: its ref_ms (measured; null until then) and its seed.
        if (const json::Value* ch = root.find("chain"); ch != nullptr && !ch->isNull())
        {
            if (b.hihat.present)
                throw BakeError("chain: the hi-hat has no sizzle chain");
            b.chain.present = true;
            const json::Value* ref = ch->find("ref_ms");
            b.chain.refMs = ref != nullptr && !ref->isNull() ? ref->number() : 0.0;
            if (!std::isfinite(b.chain.refMs) || b.chain.refMs < 0.0)
                throw BakeError("chain.ref_ms must be a finite value >= 0");
            const double seed = ch->at("seed").number();
            if (!(seed >= 0.0 && seed < 9007199254740992.0) || seed != std::floor(seed))
                throw BakeError("chain.seed must be a whole number from 0 to 2^53");
            b.chain.seed = static_cast<std::uint64_t>(seed);
            rep.push_back("chain        sizzle chain, ref_ms " + (b.chain.refMs > 0.0 ? fmt("%.6g", b.chain.refMs) : std::string("not measured")) +
                          ", seed " + std::to_string(b.chain.seed));
        }
        // The cymbal's size (tools/set_geometry.py): SPACED STEREO's spacing follows its diameter.
        if (const json::Value* g = root.find("geometry"); g != nullptr && !g->isNull())
        {
            const double d = g->at("diameter_in").number();
            if (!std::isfinite(d) || d < 6.0 || d > 30.0)
                throw BakeError("geometry.diameter_in must be from 6 to 30 inches");
            b.geometry.present = true;
            b.geometry.diameterIn = d;
            rep.push_back("geometry     diameter " + fmt("%g", d) + " in");
        }
        else
            rep.push_back("geometry     no geometry block: " + fmt("%g", BakeData::kAssumedDiameterIn) + " in assumed");
        if (ep.mfDepth > 0.0)
        {
            if (sh.at("mf_bandpass").isNull())
                throw BakeError("mf_sens_depth > 0 but the bake has no mf_bandpass");
            b.mfBandpass = readArray(sh.at("mf_bandpass"), "shared.mf_bandpass (used)", {n}, rep);
        }
        if (ep.lfDepth > 0.0)
        {
            if (sh.at("lf_sigmoid").isNull())
                throw BakeError("lf_sens_depth > 0 but the bake has no lf_sigmoid");
            b.lfSigmoid = readArray(sh.at("lf_sigmoid"), "shared.lf_sigmoid (used)", {n}, rep);
        }
        rep.push_back("params ok    engine-wide parameters identical across slots");

        // ---- slots
        for (const auto& s : slotArr)
        {
            SlotData slot;
            slot.name = s.at("name").string();
            slot.overlay = s.at("overlay").isNull() ? std::string() : s.at("overlay").string();
            // Optional (plugin bake): an explicit articulation id, for an entry that copies
            // another's data ("copy_of"), such as the 602's CENTER (a copy of BOW).
            const json::Value* idKey = s.find("articulation");
            slot.id = idKey != nullptr && ! idKey->isNull() ? idKey->string() : articulationId(slot.name, slot.overlay);
            if (slot.id.empty())
                throw BakeError("slot " + slot.name + ": empty articulation id");
            for (const auto& other : b.slots)
                if (other.id == slot.id)
                    throw BakeError("slots " + other.name + " and " + slot.name + " have the same articulation id '" +
                                    slot.id + "'");
            if (const json::Value* copyOf = s.find("copy_of"); copyOf != nullptr && ! copyOf->isNull())
            {
                slot.copyOf = copyOf->string();
                rep.push_back("copy         slot " + slot.name + " (" + slot.id + "): a copy of " + slot.copyOf + "'s data");
            }
            slot.position = s.at("position").number();
            slot.calibScalar = s.at("calib_scalar").number();
            // Optional (plugin bake; docs/PORT_MAP.md, live-engine decision 25): the slot's own
            // envelope data, written by a preset's build step (NOVA RIDE: tools/apply_nova_bow_shoulder_v2.py).
            if (const auto* env = s.find("envelope_npz"); env != nullptr && ! env->isNull())
            {
                const std::string name = "slots[" + slot.name + "].envelope_npz";
                if (root.find("hihat") != nullptr && ! root.at("hihat").isNull())
                    throw BakeError(name + ": the hi-hat bake has no NPZ envelope data");
                // FastEngine lays its modes out by envelope band, and its control blocks on the
                // frame-decay grid, from edge_npz: a slot's block must share them (NOVA's does).
                if (! b.edgeNpz.present)
                    throw BakeError(name + ": a slot's envelope data needs the bake's edge_npz (the engine's envelope bands)");
                EdgeNpz& z = slot.envelopeNpz;
                readEdgeNpz(*env, static_cast<size_t>(b.numModes), z, rep, name, false);
                z.remapExponent = env->at("remap_exponent").number();
                z.frameDecayRestart = env->at("frame_decay_restart").boolean();
                if (!(z.remapExponent > 0.0))
                    throw BakeError(name + ".remap_exponent must be above 0");
                if (! z.useVelw || ! z.envelopeActive)
                    throw BakeError(name + ": use_velw and envelope_active must be true (a slot's envelope strike)");
                if (z.bandIndex != edgeBandWritten || z.numBands != b.edgeNpz.numBands)
                    throw BakeError(name + ": its band_index must be edge_npz's (the engine's envelope bands)");
                if (pitch != 0.0)
                {
                    // PITCH (decision 42): edge_npz's moved band index, and the envelopes and RMS correction moved
                    // by -3 log2(r) bands, as edge_npz's are.
                    z.bandIndex = b.edgeNpz.bandIndex;
                    const double bands = -3.0 * std::log2(pitchRatio);
                    shiftBands(z.envelopes, size_t(z.numBands), bands);
                    if (!z.rmsCorrection.empty())
                        shiftBands(z.rmsCorrection, size_t(z.numBands), bands);
                }
                if (z.frameDecayPeriodS != b.edgeNpz.frameDecayPeriodS)
                    throw BakeError(name + ": its frame_decay_period_s must be edge_npz's (the engine's control grid)");
                // Optional: a level per velocity (revision 3 of NOVA's bow shoulder), on top of
                // the level law for the slot's envelope strikes.
                if (const auto* lt = env->find("level_db_by_velocity"); lt != nullptr && ! lt->isNull())
                {
                    for (const auto& x : lt->at("velocities").array())
                        z.levelTableV.push_back(x.number());
                    for (const auto& x : lt->at("db").array())
                        z.levelTableDb.push_back(x.number());
                    if (z.levelTableV.empty() || z.levelTableV.size() != z.levelTableDb.size())
                        throw BakeError(name + ".level_db_by_velocity: velocities and db must be the same length, at least one");
                    for (size_t k = 0; k < z.levelTableV.size(); ++k)
                    {
                        const double v = z.levelTableV[k], d = z.levelTableDb[k];
                        if (!(v >= 0.0 && v <= 1.0) || (k > 0 && !(v > z.levelTableV[k - 1])))
                            throw BakeError(name + ".level_db_by_velocity: velocities must rise strictly within 0-1");
                        if (!(std::fabs(d) <= 24.0))
                            throw BakeError(name + ".level_db_by_velocity: each db must be within 24 dB");
                    }
                }
                const json::Value& src = env->at("source");
                slot.envelopeSource = src.at("file").string() + " (md5 " + src.at("md5").string() + ")";
                rep.push_back("slot " + slot.name + " envelope npz " + std::to_string(z.velocities.size()) + " velocities, " +
                              std::to_string(z.numFrames) + " frames x " + std::to_string(z.numBands) + " bands, " +
                              fmt("window %.1f s", z.onsetS) + fmt(", remap ^%g", z.remapExponent) +
                              (z.frameDecayRestart ? ", frame-decay restart" : ", no frame-decay restart") +
                              (z.levelTableV.empty() ? std::string() : ", level table " + std::to_string(z.levelTableV.size()) + " points") + "; from " +
                              slot.envelopeSource);
            }
            // Optional (plugin bake; docs/PORT_MAP.md, live-engine decision 35): the entry's own mode weights
            // and ring times, written by a preset's build step (20" THIN FLAT RIDE's RIM: tools/add_strike_data.py).
            if (const auto* own = s.find("own_modes"); own != nullptr && ! own->isNull())
            {
                const std::string name = "slots[" + slot.name + "].own_modes";
                if (root.find("hihat") != nullptr && ! root.at("hihat").isNull())
                    throw BakeError(name + ": the hi-hat bake has no entries with their own modes");
                if (slot.envelopeNpz.present)
                    throw BakeError(name + ": an entry with its own modes has no envelope data of its own");
                // Its ring times replace each listed mode's whole decay: every strike must carry its whole
                // decay (no share in the shared oscillator's), as with edge_npz (FastEngine::oscillatorWash).
                if (! b.edgeNpz.present)
                    throw BakeError(name + ": an entry's own ring times need the bake's edge_npz (each strike carries its whole decay)");
                OwnModes& o = slot.ownModes;
                const auto idx = readArray(own->at("indices"), name + ".indices", {0}, rep);
                o.velocity = readArray(own->at("velocities"), name + ".velocities", {0}, rep);
                const size_t m = idx.size(), nv = o.velocity.size();
                if (m == 0 || nv < 2)
                    throw BakeError(name + ": needs at least one mode and two velocity rows");
                for (size_t k = 0; k < m; ++k)
                {
                    const double x = idx[k];
                    if (!(x >= 0.0 && x < double(n)) || x != std::floor(x) || (k > 0 && !(x > idx[k - 1])))
                        throw BakeError(name + ".indices: whole mode indices of the bank, rising");
                    o.index.push_back(static_cast<int>(x));
                }
                for (size_t r = 0; r < nv; ++r)
                    if (!(o.velocity[r] >= 0.0 && o.velocity[r] <= 1.0) || (r > 0 && !(o.velocity[r] > o.velocity[r - 1])))
                        throw BakeError(name + ".velocities: must rise strictly within 0-1");
                const auto w = readArray(own->at("weight"), name + ".weight", {nv, m}, rep);
                const auto t = readArray(own->at("ring_time_s"), name + ".ring_time_s", {nv, m}, rep);
                o.lnWeight.resize(nv * m);
                o.lnRingS.resize(nv * m);
                for (size_t k = 0; k < nv * m; ++k)
                {
                    if (!(w[k] > 0.0) || ! std::isfinite(w[k]))
                        throw BakeError(name + ".weight: each weight must be finite and above 0");
                    if (!(t[k] > 0.0) || ! std::isfinite(t[k]))
                        throw BakeError(name + ".ring_time_s: each ring time must be finite and above 0");
                    o.lnWeight[k] = std::log(w[k]);
                    o.lnRingS[k] = std::log(t[k]);
                }
                const json::Value& src = own->at("source");
                o.source = src.at("file").string() + " (md5 " + src.at("md5").string() + ")";
                o.present = true;
                rep.push_back("own modes    slot " + slot.name + ": " + std::to_string(m) + " modes x " + std::to_string(nv) +
                              fmt(" velocity rows (%.2f", o.velocity.front()) + fmt(" to %.2f)", o.velocity.back()) +
                              "; from " + o.source);
            }
            // Optional (plugin bake): the level trim of this slot in dB, measured with
            // tools/cymbalis_trims and stored by tools/set_level_trims.py; editable by hand.
            if (const auto* trim = s.find("level_trim"); trim != nullptr && !trim->isNull())
            {
                const double db = trim->at("gain_db").number();
                if (!std::isfinite(db) || std::fabs(db) > 60.0)
                    throw BakeError("slot " + slot.name + ": level_trim.gain_db must be a finite value within 60 dB");
                slot.levelTrim = std::pow(10.0, db / 20.0);
                rep.push_back("level trim   slot " + slot.name + ": " + fmt("%+.2f dB", db));
            }
            // Optional (plugin bake): FastEngine's skip threshold factor for this slot, measured
            // with tools/cymbalis_trims --skip-thresholds and stored by tools/set_skip_thresholds.py.
            if (const auto* skip = s.find("skip_threshold"); skip != nullptr && !skip->isNull())
            {
                const double rel = skip->at("rel").number();
                if (!std::isfinite(rel) || !(rel > 0.0) || !(rel < 1e-3))
                    throw BakeError("slot " + slot.name + ": skip_threshold.rel must be a finite value in (0, 1e-3)");
                slot.skipThresholdRel = rel;
                rep.push_back("skip thresh. slot " + slot.name + ": " + fmt("%.4g x level", rel));
            }
            // Optional (plugin bake; docs/TUNING.md, "EDGE SWELL"): the entry's loudness by velocity, measured
            // with tools/cymbalis_trims --loudness and stored by tools/set_loudness_tables.py.
            if (const auto* loud = s.find("loudness_db_by_velocity"); loud != nullptr && ! loud->isNull())
            {
                const std::string name = "slots[" + slot.name + "].loudness_db_by_velocity";
                const auto& vs = loud->at("velocities").array();
                const auto& ds = loud->at("db").array();
                if (vs.size() < 2 || ds.size() != vs.size())
                    throw BakeError(name + ": needs at least two velocities and one level per velocity");
                for (size_t k = 0; k < vs.size(); ++k)
                {
                    const double v = vs[k].number(), d = ds[k].number();
                    if (!(v > 0.0 && v <= 1.0) || (k > 0 && !(v > slot.loudnessV.back())))
                        throw BakeError(name + ".velocities: must rise strictly within (0, 1]");
                    if (! std::isfinite(d) || std::fabs(d) > 200.0)
                        throw BakeError(name + ".db: each level must be finite, within 200 dB");
                    slot.loudnessV.push_back(v);
                    slot.loudnessDb.push_back(d);
                }
                rep.push_back("loudness     slot " + slot.name + ": " + std::to_string(vs.size()) +
                              fmt(" velocities (%.2f", slot.loudnessV.front()) + fmt(" to %.2f)", slot.loudnessV.back()) +
                              fmt(", %.1f", slot.loudnessDb.front()) + fmt(" to %.1f dB", slot.loudnessDb.back()));
            }
            // Optional (plugin bake, docs/TUNING.md): this articulation's excitation gain per
            // one-third-octave band, written by tools/apply_tuning.py.
            if (const auto* bands = s.find("excitation_band_gains_db"); bands != nullptr && ! bands->isNull())
            {
                const auto& edges = bands->at("band_edges_hz").array();
                const auto& gains = bands->at("gains_db").array();
                if (edges.size() != size_t(kExcitationBands + 1) || gains.size() != size_t(kExcitationBands))
                    throw BakeError("slot " + slot.name + ": excitation_band_gains_db needs " +
                                    std::to_string(kExcitationBands + 1) + " band edges and " +
                                    std::to_string(kExcitationBands) + " gains");
                for (int j = 0; j <= kExcitationBands; ++j)
                    if (std::fabs(edges[size_t(j)].number() - excitationBandEdge(j)) > 0.5)
                        throw BakeError("slot " + slot.name + ": excitation_band_gains_db band edges differ from the "
                                        "engine's one-third-octave bands");
                for (int j = 0; j < kExcitationBands; ++j)
                {
                    const double g = gains[size_t(j)].number();
                    if (! std::isfinite(g) || std::fabs(g) > 60.0)
                        throw BakeError("slot " + slot.name + ": excitation band gains must be finite, within 60 dB");
                    slot.articulation.bandDb[size_t(j)] = g;
                }
                rep.push_back("band gains   slot " + slot.name + ": excitation gain per one-third-octave band");
            }
            // Optional (plugin bake, docs/TUNING.md): this articulation's onset shift per
            // one-third-octave band (delay and speed), written by tools/apply_tuning.py: the
            // HARD layer (delay_ms, speed) and the SOFT layer (delay_ms_soft, speed_soft; the
            // HARD values where the bake has none).
            if (const auto* shift = s.find("onset_shift"); shift != nullptr && ! shift->isNull())
            {
                const auto& edges = shift->at("band_edges_hz").array();
                const auto* softD = shift->find("delay_ms_soft");
                const auto* softV = shift->find("speed_soft");
                const auto& delays = shift->at("delay_ms").array();
                const auto& speeds = shift->at("speed").array();
                const auto& delaysSoft = softD != nullptr && ! softD->isNull() ? softD->array() : delays;
                const auto& speedsSoft = softV != nullptr && ! softV->isNull() ? softV->array() : speeds;
                if (edges.size() != size_t(kExcitationBands + 1) || delays.size() != size_t(kExcitationBands) ||
                    speeds.size() != size_t(kExcitationBands) || delaysSoft.size() != size_t(kExcitationBands) ||
                    speedsSoft.size() != size_t(kExcitationBands))
                    throw BakeError("slot " + slot.name + ": onset_shift needs " + std::to_string(kExcitationBands + 1) +
                                    " band edges, " + std::to_string(kExcitationBands) + " delays and " +
                                    std::to_string(kExcitationBands) + " speeds per layer");
                for (int j = 0; j <= kExcitationBands; ++j)
                    if (std::fabs(edges[size_t(j)].number() - excitationBandEdge(j)) > 0.5)
                        throw BakeError("slot " + slot.name + ": onset_shift band edges differ from the engine's "
                                        "one-third-octave bands");
                for (int j = 0; j < kExcitationBands; ++j)
                {
                    const double d = delays[size_t(j)].number(), v = speeds[size_t(j)].number();
                    const double ds = delaysSoft[size_t(j)].number(), vs = speedsSoft[size_t(j)].number();
                    if (! std::isfinite(d) || std::fabs(d) > 1000.0 || ! std::isfinite(ds) || std::fabs(ds) > 1000.0)
                        throw BakeError("slot " + slot.name + ": onset delays must be finite, within 1000 ms");
                    if (! std::isfinite(v) || v < 1.0 / 16.0 || v > 16.0 || ! std::isfinite(vs) || vs < 1.0 / 16.0 ||
                        vs > 16.0)
                        throw BakeError("slot " + slot.name + ": onset speeds must lie in 1/16 to 16");
                    slot.articulation.delayMs[size_t(j)] = d;
                    slot.articulation.speed[size_t(j)] = v;
                    slot.articulation.delayMsSoft[size_t(j)] = ds;
                    slot.articulation.speedSoft[size_t(j)] = vs;
                }
                rep.push_back("onset shift  slot " + slot.name + ": onset delay and speed per one-third-octave band" +
                              (hasShiftLayers(slot.articulation) ? ", SOFT and HARD layers" : ""));
            }
            if (s.at("bow_vp").isNull())
            {
                if (s.at("effective").at("vel_participation").boolean())
                    throw BakeError("slot " + slot.name + ": velocity participation is on but bow_vp is missing");
                slot.hasBowVp = false;
                if (!(ep.tauRefMs > 0.0))
                    throw BakeError("slot " + slot.name + ": hertz_vel_scale needs tau_ref_ms > 0");
                rep.push_back("velocity     slot " + slot.name + fmt(": hertz_vel_scale, tau_ref %.3f ms", ep.tauRefMs));
            }
            else
                slot.bowVp = readVelocityTable(s.at("bow_vp"), "slot " + slot.name + ".bow_vp", n, rep);
            if (!s.at("bell_vp").isNull())
            {
                slot.hasBellVp = true;
                slot.bellVp = readVelocityTable(s.at("bell_vp"), "slot " + slot.name + ".bell_vp", n, rep);
            }
            const json::Value& e = s.at("effective");
            slot.onsetGainsActive = e.at("bow_onset_gains_active").boolean();
            if (slot.onsetGainsActive)
            {
                slot.onsetGains = readArray(s.at("onset_gains"), "slot " + slot.name + ".onset_gains", {0}, rep);
                if (b.bowOnsetModeBand.empty())
                {
                    const auto band = readArray(sh.at("bow_onset_mode_band"), "shared.bow_onset_mode_band (used)",
                                                {n}, rep);
                    b.bowOnsetModeBand.resize(n);
                    for (size_t i = 0; i < n; ++i)
                        b.bowOnsetModeBand[i] = static_cast<int>(band[i]);
                    if (pitch != 0.0) // clip(searchsorted(edges, f, 'right') - 1, 0, len(edges) - 2)
                    {
                        const auto& e = b.bowOnsetBandEdges;
                        if (e.size() < 2)
                            throw BakeError("bow_onset_band_edges_hz: PITCH needs the band edges");
                        for (size_t i = 0; i < n; ++i)
                        {
                            const long k = long(std::upper_bound(e.begin(), e.end(), b.freqHz[i]) - e.begin()) - 1;
                            b.bowOnsetModeBand[i] = static_cast<int>(std::min(std::max(k, 0L), long(e.size()) - 2));
                        }
                    }
                }
                for (int band : b.bowOnsetModeBand)
                    if (band < 0 || band >= static_cast<int>(slot.onsetGains.size()))
                        throw BakeError("slot " + slot.name + ": onset band index out of range");
            }
            slot.onsetTauS = s.at("onset_tau_s").number();
            // Attack band gains (docs/TUNING.md): the onset gains in one-third-octave bands,
            // each band the onset band that contains it, with the onset time. Python's time is
            // bow_onset_tau_ms x 0.001 (line 435), so the whole milliseconds give it back exactly.
            slot.articulation.attackMs = std::round(slot.onsetTauS * 1e9) / 1e6;
            if (slot.onsetGainsActive)
            {
                if (b.bowOnsetBandEdges.size() != slot.onsetGains.size() + 1)
                    throw BakeError("slot " + slot.name + ": the onset gains need " +
                                    std::to_string(slot.onsetGains.size() + 1) + " band edges");
                attackFromOnsetGains(slot.onsetGains.data(), static_cast<int>(slot.onsetGains.size()),
                                     b.bowOnsetBandEdges.data(), slot.articulation.attackDb);
            }
            slot.articulation.attackDbSoft = slot.articulation.attackDb; // one layer for every velocity
            // Optional (plugin bake, docs/TUNING.md): the attack band gains and time set by
            // tools/apply_tuning.py, instead of those from the onset gains.
            if (const auto* attack = s.find("attack_band_gains"); attack != nullptr && ! attack->isNull())
            {
                const auto& edges = attack->at("band_edges_hz").array();
                const auto& gains = attack->at("gains_db").array();
                const auto* soft = attack->find("gains_db_soft"); // the SOFT layer (else the HARD one)
                const auto& gainsSoft = soft != nullptr && ! soft->isNull() ? soft->array() : gains;
                if (edges.size() != size_t(kExcitationBands + 1) || gains.size() != size_t(kExcitationBands) ||
                    gainsSoft.size() != size_t(kExcitationBands))
                    throw BakeError("slot " + slot.name + ": attack_band_gains needs " +
                                    std::to_string(kExcitationBands + 1) + " band edges and " +
                                    std::to_string(kExcitationBands) + " gains per layer");
                for (int j = 0; j <= kExcitationBands; ++j)
                    if (std::fabs(edges[size_t(j)].number() - excitationBandEdge(j)) > 0.5)
                        throw BakeError("slot " + slot.name + ": attack_band_gains band edges differ from the "
                                        "engine's one-third-octave bands");
                for (int j = 0; j < kExcitationBands; ++j)
                {
                    const double g = gains[size_t(j)].number(), gs = gainsSoft[size_t(j)].number();
                    if (! std::isfinite(g) || std::fabs(g) > 60.0 || ! std::isfinite(gs) || std::fabs(gs) > 60.0)
                        throw BakeError("slot " + slot.name + ": attack band gains must be finite, within 60 dB");
                    slot.articulation.attackDb[size_t(j)] = g;
                    slot.articulation.attackDbSoft[size_t(j)] = gs;
                }
                const double ms = attack->at("time_ms").number();
                if (! std::isfinite(ms) || ms < 1.0 || ms > 10000.0)
                    throw BakeError("slot " + slot.name + ": attack_band_gains.time_ms must lie in 1 to 10000 ms");
                slot.articulation.attackMs = ms;
                slot.attackTuned = true;
                rep.push_back("attack       slot " + slot.name + ": attack gain per one-third-octave band and time");
            }
            slot.velGainPower = e.at("vel_gain_power").number();
            slot.edgeLevelBoost = e.at("edge_level_boost").number();
            // Stick click (_add_transient lines 1194-1211): its gain is the articulation's
            // stick_gain; the rest Python reads with p.get and these defaults.
            {
                const json::Value& prm = s.at("params");
                auto get = [&](const char* key, double dflt) {
                    const json::Value* v = prm.find(key);
                    const double x = v != nullptr && ! v->isNull() ? v->number() : dflt;
                    if (! std::isfinite(x))
                        throw BakeError("slot " + slot.name + ": " + key + " is not finite");
                    return x;
                };
                ArticulationTuning& a = slot.articulation;
                a.stickGain = eff(e, "stick_gain");
                a.stickLoHz = get("stick_bp_lo", 2500.0);
                a.stickHiHz = get("stick_bp_hi", 9000.0);
                a.stickLenMs = get("stick_len_ms", 8.0);
                a.stickDecayMs = get("stick_decay_ms", 3.0);
                a.stickBowWeight = get("stick_bow_weight", 1.0);
                a.stickBellWeight = get("stick_bell_weight", 1.0);
                a.stickEdgeWeight = get("stick_edge_weight", 1.0);
                if (a.stickGain > 0.0)
                    rep.push_back("stick click  slot " + slot.name + fmt(": gain %.3g, ", a.stickGain) +
                                  fmt("%.0f-", a.stickLoHz) + fmt("%.0f Hz, ", a.stickHiHz) +
                                  fmt("%.3g ms, ", a.stickLenMs) + fmt("decay %.3g ms", a.stickDecayMs));
            }

            const auto missing = unsupportedMechanisms(e);
            if (!missing.empty())
            {
                std::string msg = "slot " + slot.name + " needs mechanisms this engine does not implement yet:";
                for (const auto& m : missing)
                    msg += "\n  - " + m;
                throw BakeError(msg);
            }
            rep.push_back("stage gate   slot " + slot.name + ": all active mechanisms are implemented");

            if (ep.contactPermode)
            {
                slot.contactForce = computeContactForce(b.freqHz, slot.position, ep, slot.contactLen);
                const json::Value& py = s.at("contact_force_python");
                if (py.isNull())
                    throw BakeError("slot " + slot.name + ": contact is on but the bake has no Python force matrix");
                const auto pyForce = readArray(py, "slot " + slot.name + ".contact_force_python",
                                               {n, size_t(slot.contactLen)}, rep);
                double maxRel = 0.0;
                for (size_t i = 0; i < pyForce.size(); ++i)
                    if (pyForce[i] != slot.contactForce[i])
                        maxRel = std::max(maxRel, std::fabs(pyForce[i] - slot.contactForce[i]) /
                                                      std::max(std::fabs(pyForce[i]), 1e-300));
                rep.push_back("contact      slot " + slot.name + ": " + std::to_string(slot.contactLen) +
                              "-sample force matrix " +
                              (maxRel == 0.0 ? std::string("bit-identical to Python")
                                             : fmt("matches Python to %.2e relative", maxRel)));
            }
            b.slots.push_back(std::move(slot));
        }
        if (b.hihat.present)
        {
            for (const char* id : {"tip", "edge", "foot"})
            {
                bool found = false;
                for (const auto& s : b.slots)
                    found = found || s.id == id;
                if (!found)
                    throw BakeError(std::string("hihat: the bake needs an entry with articulation id '") + id + "'");
            }
            for (const auto& s : b.slots)
            {
                if (s.id == "splash" && b.hihat.splash.empty())
                    throw BakeError("hihat: the splash entry needs the splash knots");
                if (hiHatBellGains(s.id) && b.hihat.bellGains.empty())
                    throw BakeError("hihat: the " + s.id + " entry needs the bell's gains (hihat.bell)");
            }
        }

        // ---- RNG streams (stage 0: exact PCG64, uniform() and choice())
        const auto& rng = root.at("rng");
        const auto& streams = rng.at("streams");
        Pcg64 pick = readStream(streams.at("pick"), "pick", rep);
        Pcg64 wander = readStream(streams.at("wander"), "wander", rep);
        b.renderStream = readStream(streams.at("render"), "render", rep);
        readStream(streams.at("calibration"), "calibration", rep);

        // The preset's own modes (all of them unless modes were added), in their order: the
        // seeded values are checked on them, drawn for their count.
        std::vector<size_t> own;
        {
            size_t a = 0;
            for (size_t i = 0; i < n; ++i)
            {
                if (a < b.addedModes.size() && size_t(b.addedModes[a]) == i)
                    ++a;
                else
                    own.push_back(i);
            }
        }
        const size_t no = own.size();
        const auto ownValues = [&](const std::vector<double>& first, const std::vector<double>& second) {
            std::vector<double> out;
            out.reserve(2 * no);
            for (size_t i : own)
                out.push_back(first[i]);
            for (size_t i : own)
                out.push_back(second[i]);
            return out;
        };
        // The own modes (by their place among them) whose picks are baked: not checked (both the
        // baked and the regenerated values are set to 0 there).
        std::vector<size_t> bakedOwn;
        {
            size_t a = 0;
            for (size_t j = 0; j < no; ++j)
            {
                while (a < b.bakedPicks.size() && size_t(b.bakedPicks[a]) < own[j])
                    ++a;
                if (a < b.bakedPicks.size() && size_t(b.bakedPicks[a]) == own[j])
                    bakedOwn.push_back(j);
            }
        }
        const auto maskBaked = [&](std::vector<double>& pair) {
            for (size_t j : bakedOwn)
                pair[j] = pair[no + j] = 0.0;
        };
        // __init__ lines 205-207: uniform(0.6, 1.0, n) * choice([-1., 1.], n), for L then R.
        {
            const double low = 0.6, range = 1.0 - 0.6;
            auto pickPair = [&](UniformForm f) {
                Pcg64 g = pick;
                std::vector<double> out(2 * no);
                for (int side = 0; side < 2; ++side)
                {
                    std::vector<double> mag(no);
                    for (size_t i = 0; i < no; ++i)
                        mag[i] = uniformAs(f, low, range, g.nextDouble());
                    for (size_t i = 0; i < no; ++i)
                        out[side * no + i] = mag[i] * (g.choiceIndex2() == 0 ? -1.0 : 1.0);
                }
                maskBaked(out);
                return out;
            };
            std::vector<double> baked = ownValues(b.pickL, b.pickR);
            maskBaked(baked);
            const UniformForm f = verifyAgainstNumpy(baked, "pick_l/pick_r", pickPair);
            rep.push_back(std::string("numpy rng ok pick_l/pick_r regenerated bit-exactly (uniform as ") + formName(f) +
                          ", choice via 32-bit Lemire)");
        }
        // __init__ lines 209-211: uniform(0.7, 1.3, n) * wander_rate_hz, then uniform(0, 2pi, n).
        {
            const double rateHz = root.at("slots").array().at(0).at("effective").at("wander_rate_hz").number();
            auto lfo = [&](UniformForm f) {
                Pcg64 g = wander;
                std::vector<double> out(2 * no);
                const double range1 = 1.3 - 0.7;
                for (size_t i = 0; i < no; ++i)
                    out[i] = uniformAs(f, 0.7, range1, g.nextDouble()) * rateHz;
                const double range2 = b.twoPi - 0.0;
                for (size_t i = 0; i < no; ++i)
                    out[no + i] = uniformAs(f, 0.0, range2, g.nextDouble());
                return out;
            };
            const std::vector<double> baked = ownValues(b.lfoRateHz, b.lfoPhase);
            const UniformForm f = verifyAgainstNumpy(baked, "lfo_rate_hz/lfo_phase", lfo);
            rep.push_back(std::string("numpy rng ok lfo_rate_hz/lfo_phase regenerated bit-exactly (uniform as ") +
                          formName(f) + ")");
        }
        // render() line 1035: per strike, uniform(0, 2pi, n). Check the head of the stream. With
        // added modes, a strike draws as many from it as the preset has own modes (the added ones
        // draw from a stream of their own, FastEngine).
        {
            const auto& u = rng.at("render_phase_uniform");
            b.phaseLow = u.at("low").number();
            b.phaseHigh = u.at("high").number();
            if (static_cast<size_t>(u.at("per_strike").number()) != no)
                throw BakeError(b.addedModes.empty() ? "render_phase_uniform.per_strike != n_modes"
                                                     : "render_phase_uniform.per_strike != the preset's own modes");
            Pcg64 g = b.renderStream;
            const double range = b.phaseHigh - b.phaseLow;
            const auto& head = rng.at("render_phase_head").array();
            for (size_t i = 0; i < head.size(); ++i)
            {
                const double mine = g.uniform(b.phaseLow, range);
                if (mine != head[i].number())
                    throw BakeError("render phase " + std::to_string(i) + ": " + fmt("%.17g", mine) + " vs numpy " +
                                    fmt("%.17g", head[i].number()));
            }
            rep.push_back("numpy rng ok render phases: first " + std::to_string(head.size()) +
                          " uniform(0, 2pi) values match numpy");
        }
        // A preset made of parts: the part's rows (tools/add_stack_rows.py), their data at the built pitch.
        readStack(root, b, pitch, rep);
    }
    catch (const json::ParseError& e)
    {
        throw BakeError(path + ": " + e.what());
    }
    catch (const std::out_of_range& e)
    {
        throw BakeError(path + ": malformed bake (" + e.what() + ")");
    }

    // ---- plugin tuning (docs/TUNING.md): the bake's own values, then its tuning block
    {
        if (b.slots.size() > size_t(kMaxArticulations))
            throw BakeError(path + ": more slots than the tuning model holds");
        Tuning& u = b.untuned;
        const EngineParams& ep = b.params;
        CymbalTuning& c = u.cymbal;
        c.tauRefMs = ep.tauRefMs;
        c.wanderDepth = ep.wanderDepth;
        c.wanderRateHz = ep.wanderRateHz;
        c.edgeWanderDepth = ep.edgeWanderDepth;
        c.edgeWanderRate = ep.edgeWanderRate;
        c.mfDepth = ep.mfDepth;
        c.mfTau = ep.mfTau;
        c.mfMin = ep.mfMin;
        c.mfMax = ep.mfMax;
        c.mfWBow = ep.mfWBow;
        c.mfWEdge = ep.mfWEdge;
        c.mfWBell = ep.mfWBell;
        c.mfLoHz = ep.mfLoHz;
        c.mfHiHz = ep.mfHiHz;
        c.lfDepth = ep.lfDepth;
        c.lfTau = ep.lfTau;
        c.lfMin = ep.lfMin;
        c.lfMax = ep.lfMax;
        c.lfCutoffHz = ep.lfCutoffHz;
        c.lfWBow = ep.lfWBow;
        c.lfWEdge = ep.lfWEdge;
        c.lfWBell = ep.lfWBell;
        c.lfWanderRateBoost = ep.lfWanderRateBoost;
        c.edgeEnvWindowS = b.edgeNpz.onsetS;
        c.edgeEnvelope = b.edgeNpz.present && b.edgeNpz.envelopeActive;
        u.numArticulations = static_cast<int>(b.slots.size());
        for (size_t s = 0; s < b.slots.size(); ++s)
        {
            u.articulations[s].levelDb = 20.0 * std::log10(b.slots[s].levelTrim);
            u.articulations[s].bandDb = b.slots[s].articulation.bandDb;
            u.articulations[s].delayMs = b.slots[s].articulation.delayMs;
            u.articulations[s].speed = b.slots[s].articulation.speed;
            u.articulations[s].attackDb = b.slots[s].articulation.attackDb;
            u.articulations[s].delayMsSoft = b.slots[s].articulation.delayMsSoft;
            u.articulations[s].speedSoft = b.slots[s].articulation.speedSoft;
            u.articulations[s].attackDbSoft = b.slots[s].articulation.attackDbSoft;
            u.articulations[s].attackMs = b.slots[s].articulation.attackMs;
            u.articulations[s].stickGain = b.slots[s].articulation.stickGain;
            u.articulations[s].stickLoHz = b.slots[s].articulation.stickLoHz;
            u.articulations[s].stickHiHz = b.slots[s].articulation.stickHiHz;
            u.articulations[s].stickLenMs = b.slots[s].articulation.stickLenMs;
            u.articulations[s].stickDecayMs = b.slots[s].articulation.stickDecayMs;
            u.articulations[s].stickBowWeight = b.slots[s].articulation.stickBowWeight;
            u.articulations[s].stickBellWeight = b.slots[s].articulation.stickBellWeight;
            u.articulations[s].stickEdgeWeight = b.slots[s].articulation.stickEdgeWeight;
        }
        b.pythonT60S = b.t60S;
        if (b.edgeNpz.present)
        {
            b.edgeNpz.voiceAlpha.resize(b.edgeNpz.bandIndex.size());
            edgeVoiceAlpha(b, b.edgeNpz.voiceAlpha.data());
        }
        b.pythonLfoRateHz = b.lfoRateHz;
        b.gainL = b.pickL;
        b.gainR = b.pickR;
        b.tuning = u;
        // Doublets (Bake.h, DoubletData): before the tuning block, which may set their value.
        b.numBaseModes = b.numModes;
        if (const json::Value* d = root.find("doublets"); d != nullptr && ! d->isNull())
        {
            if (b.hihat.present)
                throw BakeError("doublets: the hi-hat takes no doublets");
            readDoublets(*d, b, b.doublets, rep);
        }
        // The edge tail (Bake.h, EdgeTailData): the edge envelope data's, never the hi-hat's.
        if (const json::Value* d = root.find("edge_tail"); d != nullptr && ! d->isNull())
        {
            if (b.hihat.present)
                throw BakeError("edge_tail: the hi-hat takes no edge tail");
            readEdgeTail(*d, b, b.edgeTail, rep);
        }
        try
        {
            if (const json::Value* block = root.find("tuning"); block != nullptr && ! block->isNull())
            {
                applyTuning(b, parseTuningBlock(*block, b, u));
                b.hasTuningBlock = true;
                rep.push_back("tuning       the bake's tuning block is applied");
            }
        }
        catch (const std::exception& e)
        {
            throw BakeError(path + ": " + e.what());
        }
        b.baked = b.tuning; // EDGE SWELL's levels as baked (decision 43)
        // Decision 42: a round-robin row on its entry's own envelope data keeps the piece's edge values as loaded
        // (the bake's defaults): at them it plays its data's own, at any other value that value.
        for (auto& s : b.slots)
            if (s.stack.ownData)
            {
                s.stack.pieceRemapExponent = b.tuning.cymbal.edgeRemapExponent;
                s.stack.pieceWindowS = b.tuning.cymbal.edgeEnvWindowS;
                s.stack.pieceFrameDecayRestart = b.tuning.cymbal.frameDecayRestart;
            }
        // The stereo gains apply_tuning.py wrote with the tuning block's stereo values: the
        // engine plays them as they are. Each mode keeps its level and the signs of its pick
        // vector entries (constant power), which shows they come from them.
        if (const json::Value* st = root.find(kStereoKey); st != nullptr && ! st->isNull())
        {
            const size_t n = b.pickL.size();
            if (! hasStereo(b.tuning.cymbal))
                throw BakeError(path + ": stereo gains without stereo values in the tuning block");
            auto gl = readArray(st->at("gain_l"), "stereo.gain_l", {n}, rep);
            auto gr = readArray(st->at("gain_r"), "stereo.gain_r", {n}, rep);
            for (size_t k = 0; k < n; ++k)
            {
                const double was = b.pickL[k] * b.pickL[k] + b.pickR[k] * b.pickR[k];
                const double now = gl[k] * gl[k] + gr[k] * gr[k];
                if (! std::isfinite(now) || std::fabs(now - was) > 1e-9 * was || std::signbit(gl[k]) != std::signbit(b.pickL[k])
                    || std::signbit(gr[k]) != std::signbit(b.pickR[k]))
                    throw BakeError(path + ": stereo gains of mode " + std::to_string(k)
                                    + " do not keep the level and signs of pick_l / pick_r");
            }
            b.gainL = std::move(gl);
            b.gainR = std::move(gr);
            rep.push_back("stereo       the bake's stereo gains are used");
        }
        for (const auto& s : b.slots)
            if (! s.hasBowVp && ! (b.params.tauRefMs > 0.0))
                throw BakeError(path + ": slot " + s.name + ": hertz_vel_scale needs tau_ref_ms > 0");
    }

    return bake;
}
} // namespace

std::shared_ptr<const BakeData> loadBake(const std::string& path)
{
    json::Value root;
    try
    {
        root = json::parseFile(path);
        // A part delta: resolved against its base bake, the file it names in the same folder.
        if (delta::isDelta(root))
        {
            const auto slash = path.find_last_of("/\\");
            const std::string folder = slash == std::string::npos ? std::string() : path.substr(0, slash + 1);
            const std::string name = path.substr(folder.size());
            root = delta::resolve(root, json::parseFile(folder + delta::baseFile(root, name)), name);
        }
    }
    catch (const json::ParseError& e)
    {
        throw BakeError(e.what());
    }
    return buildBake(root, path, nullptr);
}

std::shared_ptr<const BakeData> loadBakeFromText(const std::string& text, const std::string& name)
{
    json::Value root;
    try
    {
        root = json::parse(text);
    }
    catch (const json::ParseError& e)
    {
        throw BakeError(name + ": " + e.what());
    }
    return buildBake(root, name, nullptr);
}

std::shared_ptr<const BakeData> loadBakeFromJson(const json::Value& root, const std::string& name)
{
    return buildBake(root, name, nullptr);
}

std::shared_ptr<const BakeData> loadBakeFromJson(const json::Value& root, const std::string& name, double pitchSemitones)
{
    return buildBake(root, name, &pitchSemitones);
}

} // namespace cymbalis
