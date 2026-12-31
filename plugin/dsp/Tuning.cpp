#include "Tuning.h"

#include "Bake.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <stdexcept>

namespace cymbalis
{

namespace
{
// The sizzle chain's values (ChainSettings.h, its presets only) after the others, with their own keys.
std::vector<CymbalKey> withChainKeys (std::vector<CymbalKey> keys)
{
    for (const auto& c : chainKeys())
        keys.push_back ({ c.key, static_cast<double CymbalTuning::*> (c.member) });
    for (const auto& j : jingleKeys()) // the jingle ring's (JingleSettings.h, its parts only) after them
        keys.push_back ({ j.key, static_cast<double CymbalTuning::*> (j.member) });
    return keys;
}
} // namespace

const std::vector<CymbalKey>& cymbalKeys()
{
    static const std::vector<CymbalKey> keys = withChainKeys ({
        { "output_gain_db", &CymbalTuning::outputGainDb },
        { "edge_velocity_remap_exponent", &CymbalTuning::edgeRemapExponent },
        { "tau_ref_ms", &CymbalTuning::tauRefMs },
        { "ring_length", &CymbalTuning::ringLength },
        { "edge_ring_keep_ms", &CymbalTuning::edgeRingKeepMs },
        { "wander_depth", &CymbalTuning::wanderDepth },
        { "wander_rate_hz", &CymbalTuning::wanderRateHz },
        { "edge_wander_depth", &CymbalTuning::edgeWanderDepth },
        { "edge_wander_rate", &CymbalTuning::edgeWanderRate },
        { "mf_sens_depth", &CymbalTuning::mfDepth },
        { "mf_sens_tau", &CymbalTuning::mfTau },
        { "mf_min_scale", &CymbalTuning::mfMin },
        { "mf_max_scale", &CymbalTuning::mfMax },
        { "mf_bow_weight", &CymbalTuning::mfWBow },
        { "mf_edge_weight", &CymbalTuning::mfWEdge },
        { "mf_bell_weight", &CymbalTuning::mfWBell },
        { "mf_lo_hz", &CymbalTuning::mfLoHz },
        { "mf_hi_hz", &CymbalTuning::mfHiHz },
        { "lf_sens_depth", &CymbalTuning::lfDepth },
        { "lf_sens_tau", &CymbalTuning::lfTau },
        { "lf_min_scale", &CymbalTuning::lfMin },
        { "lf_max_scale", &CymbalTuning::lfMax },
        { "lf_cutoff_hz", &CymbalTuning::lfCutoffHz },
        { "lf_bow_weight", &CymbalTuning::lfWBow },
        { "lf_edge_weight", &CymbalTuning::lfWEdge },
        { "lf_bell_weight", &CymbalTuning::lfWBell },
        { "lf_wander_rate_boost", &CymbalTuning::lfWanderRateBoost },
        { "edge_band_env_onset_s", &CymbalTuning::edgeEnvWindowS },
        { kEdgeVoiceKey, &CymbalTuning::edgeVoiceFromBow },
        { kHitPositionSpreadKey, &CymbalTuning::hitPositionSpread },
        { kHitVelocitySpreadKey, &CymbalTuning::hitVelocitySpreadPct },
        { kHitScatterKey, &CymbalTuning::hitScatterIn },
        { kPlateThicknessKey, &CymbalTuning::plateThicknessMm },
        { kHitBrightnessSpreadKey, &CymbalTuning::hitBrightnessSpreadDb },
        { kPitchKey, &CymbalTuning::pitchSemitones },
        { kNoiseLevelKey, &CymbalTuning::noiseLevelDb },
        { kHhTipOpenLevelKey, &CymbalTuning::hhTipOpenLevel },
        { kHhTipOpenTickKey, &CymbalTuning::hhTipOpenTickDb },
        { kHhRingFloorKey, &CymbalTuning::hhRingFloor },
        { kHhTipModesKey, &CymbalTuning::hhTipModesDb },
        { kHhMaxOpenKey, &CymbalTuning::hhMaxOpen },
        { kHhSplashWindowKey, &CymbalTuning::hhSplashWindowMs },
        { kHhSplashReopenKey, &CymbalTuning::hhSplashReopen },
        { kHhFootRearmKey, &CymbalTuning::hhFootRearm },
        { kHhFootShutKey, &CymbalTuning::hhFootShutMs },
        { kHhSplashSoftenKey, &CymbalTuning::hhSplashSoftenDb },
        { "cascade_amount", &CymbalTuning::cascadeAmount },
        { "cascade_threshold_db", &CymbalTuning::cascadeThresholdDb },
        { "cascade_speed_ms", &CymbalTuning::cascadeSpeedMs },
        { "cascade_release_ms", &CymbalTuning::cascadeReleaseMs },
        { "cascade_spread", &CymbalTuning::cascadeSpread },
        { "cascade_low_band", &CymbalTuning::cascadeLowBand },
        { "cascade_high_band", &CymbalTuning::cascadeHighBand },
        { "share_amount", &CymbalTuning::shareAmount },
        { "share_edge_amount", &CymbalTuning::shareEdgeAmount },
        { "share_limit_db", &CymbalTuning::shareLimitDb },
        { "share_speed_ms", &CymbalTuning::shareSpeedMs },
        { "share_by_ring", &CymbalTuning::shareByRing },
        { "share_low_band", &CymbalTuning::shareLowBand },
        { "share_high_band", &CymbalTuning::shareHighBand },
        { "loud_damp_amount", &CymbalTuning::loudDampAmount },
        { "loud_damp_threshold_db", &CymbalTuning::loudDampThresholdDb },
        { "loud_damp_tilt", &CymbalTuning::loudDampTilt },
        { "rehit_damp_amount", &CymbalTuning::rehitDampAmount },
        { "rehit_damp_time_ms", &CymbalTuning::rehitDampTimeMs },
        { "stereo_width", &CymbalTuning::stereoWidth },
    });
    return keys;
}

std::string articulationId(const std::string& entryName, const std::string& overlay)
{
    if (! overlay.empty())
        return overlay;
    std::string id = entryName;
    for (auto& ch : id)
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    return id;
}

double excitationBandEdge(int j)
{
    return 11404.0 * std::pow(2.0, static_cast<double>(j - 21) / 3.0);
}

double excitationBandCentre(int band)
{
    return 11404.0 * std::pow(2.0, (static_cast<double>(band - 21) + 0.5) / 3.0);
}

namespace
{
// The bands' lower edges (index 1 .. 21 used), set up when the library loads, so that no
// call ever initialises anything.
const std::array<double, kExcitationBands> kBandLowerEdges = [] {
    std::array<double, kExcitationBands> e {};
    for (int j = 0; j < kExcitationBands; ++j)
        e[size_t(j)] = excitationBandEdge(j);
    return e;
}();
} // namespace

int excitationBand(double freqHz) noexcept
{
    int band = 0;
    while (band + 1 < kExcitationBands && freqHz >= kBandLowerEdges[size_t(band + 1)])
        ++band;
    return band;
}

bool hasBandGains(const ArticulationTuning& a) noexcept
{
    for (double g : a.bandDb)
        if (g != 0.0)
            return true;
    return false;
}

void tunedT60(const CymbalTuning& c, const double* pythonT60, const double* freqHz, int numModes, double* out) noexcept
{
    for (int i = 0; i < numModes; ++i)
        out[i] = pythonT60[i] * c.ringLength * c.ringBand[size_t(excitationBand(freqHz[i]))];
    // MODES view: a mode's own ring factor on top (decision 52).
    for (int e = 0; e < c.modeEditCount && e < kMaxModeEdits; ++e)
    {
        const ModeEdit& m = c.modeEdits[size_t(e)];
        if (m.mode >= 0 && m.mode < numModes && m.ring != 1.0f)
            out[m.mode] *= static_cast<double>(m.ring);
    }
}

bool hasModeRings(const CymbalTuning& c) noexcept
{
    for (int e = 0; e < c.modeEditCount && e < kMaxModeEdits; ++e)
        if (c.modeEdits[size_t(e)].ring != 1.0f)
            return true;
    return false;
}

bool hasModeOutput(const CymbalTuning& c) noexcept
{
    if (c.auditionHiHz > c.auditionLoHz || c.mutedRangeCount > 0)
        return true;
    for (int e = 0; e < c.modeEditCount && e < kMaxModeEdits; ++e)
        if (c.modeEdits[size_t(e)].muted || c.modeEdits[size_t(e)].gainDb != 0.0f)
            return true;
    return false;
}

namespace
{
// The edits that act on one side (ring, or output), in order: equal lists act the same.
template <typename Acts, typename Same>
bool sameEdits(const CymbalTuning& a, const CymbalTuning& b, Acts acts, Same same) noexcept
{
    int i = 0, j = 0;
    for (;;)
    {
        while (i < a.modeEditCount && ! acts(a.modeEdits[size_t(i)]))
            ++i;
        while (j < b.modeEditCount && ! acts(b.modeEdits[size_t(j)]))
            ++j;
        const bool endA = i >= a.modeEditCount, endB = j >= b.modeEditCount;
        if (endA || endB)
            return endA && endB;
        if (a.modeEdits[size_t(i)].mode != b.modeEdits[size_t(j)].mode || ! same(a.modeEdits[size_t(i)], b.modeEdits[size_t(j)]))
            return false;
        ++i;
        ++j;
    }
}
} // namespace

bool sameModeRings(const CymbalTuning& a, const CymbalTuning& b) noexcept
{
    return sameEdits(a, b, [](const ModeEdit& m) { return m.ring != 1.0f; }, [](const ModeEdit& x, const ModeEdit& y) { return x.ring == y.ring; });
}

bool sameModeOutput(const CymbalTuning& a, const CymbalTuning& b) noexcept
{
    const bool audA = a.auditionHiHz > a.auditionLoHz, audB = b.auditionHiHz > b.auditionLoHz;
    if (audA != audB || (audA && (a.auditionLoHz != b.auditionLoHz || a.auditionHiHz != b.auditionHiHz || a.auditionSolo != b.auditionSolo)))
        return false;
    if (a.mutedRangeCount != b.mutedRangeCount)
        return false;
    for (int e = 0; e < a.mutedRangeCount && e < kMaxMutedRanges; ++e)
        if (a.mutedRanges[size_t(e)] != b.mutedRanges[size_t(e)])
            return false;
    return sameEdits(a, b, [](const ModeEdit& m) { return m.muted || m.gainDb != 0.0f; },
                     [](const ModeEdit& x, const ModeEdit& y) { return x.muted == y.muted && (x.muted || x.gainDb == y.gainDb); });
}

void modeOutputFactors(const CymbalTuning& c, const double* freqHz, int numModes, double* out) noexcept
{
    const bool aud = c.auditionHiHz > c.auditionLoHz;
    for (int k = 0; k < numModes; ++k)
    {
        const bool in = aud && freqHz[k] >= c.auditionLoHz && freqHz[k] <= c.auditionHiHz;
        out[k] = (aud && (c.auditionSolo ? ! in : in)) || inMutedRange(c, freqHz[k]) ? 0.0 : 1.0;
    }
    for (int e = 0; e < c.modeEditCount && e < kMaxModeEdits; ++e)
    {
        const ModeEdit& m = c.modeEdits[size_t(e)];
        if (m.mode >= 0 && m.mode < numModes)
            out[m.mode] *= m.muted ? 0.0 : std::pow(10.0, static_cast<double>(m.gainDb) / 20.0);
    }
}

double brightnessTiltDb(const ArticulationTuning& a, double v) noexcept
{
    if (a.brightnessDbOct == 0.0)
        return 0.0;
    constexpr double x3 = -1.2039728043259361; // ln 0.3
    const double x = std::log(std::min(std::max(v, 1e-4), 1.0));
    return std::min(std::max(a.brightnessDbOct * x / x3, -24.0), 24.0);
}

bool brightnessGainLn(const ArticulationTuning& a, double v, const double* lnF1k, int n, double* out) noexcept
{
    constexpr double dbOctToLn = 0.16609640474436813; // ln 10 / (20 ln 2): dB per octave to the exponent of f / 1 kHz
    const double tiltDb = brightnessTiltDb(a, v);
    if (! (v < 0.3))
    {
        // At 0.3 and above: the tilt as it is, every mode raised or lowered by it.
        if (tiltDb == 0.0)
            return false;
        const double tiltExp = tiltDb * dbOctToLn;
        for (int i = 0; i < n; ++i)
            out[i] = tiltExp * lnF1k[i];
        return true;
    }
    // Below 0.3: the tilt up to its 0.3 value as above; what the tilt adds beyond it may only
    // lower a mode (for a negative value the modes above 1 kHz, for a positive one those below).
    const double baseDb = brightnessTiltDb(a, 0.3);
    if (baseDb == 0.0 && tiltDb == 0.0)
        return false;
    const double baseExp = baseDb * dbOctToLn;
    const double extraExp = (tiltDb - baseDb) * dbOctToLn;
    for (int i = 0; i < n; ++i)
        out[i] = baseExp * lnF1k[i] + std::min(0.0, extraExp * lnF1k[i]);
    return true;
}

void attackFromOnsetGains(const double* gains, int numGains, const double* edgesHz,
                          std::array<double, kExcitationBands>& outDb) noexcept
{
    for (int j = 0; j < kExcitationBands; ++j)
    {
        const double centre = excitationBandCentre(j);
        int k = 0;
        while (k + 1 < numGains && centre >= edgesHz[k + 1])
            ++k;
        outDb[size_t(j)] = 20.0 * std::log10(gains[k]);
    }
}

bool hasOnsetShift(const ArticulationTuning& a) noexcept
{
    for (int j = 0; j < kExcitationBands; ++j)
        if (a.delayMs[size_t(j)] != 0.0 || a.speed[size_t(j)] != 1.0 || a.delayMsSoft[size_t(j)] != 0.0 ||
            a.speedSoft[size_t(j)] != 1.0)
            return true;
    return false;
}

bool hasShiftLayers(const ArticulationTuning& a) noexcept
{
    return a.delayMs != a.delayMsSoft || a.speed != a.speedSoft;
}

bool hasAttackLayers(const ArticulationTuning& a) noexcept
{
    return a.attackDb != a.attackDbSoft;
}

double onsetLayerT(double v) noexcept
{
    constexpr double x3 = -1.2039728043259361; // ln 0.3
    const double x = std::log(std::min(std::max(v, 1e-4), 1.0));
    return std::min(std::max(x / x3, 0.0), 1.0);
}

void layeredShift(const ArticulationTuning& a, double t, double* delayMs, double* speed) noexcept
{
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
    {
        delayMs[j] = a.delayMs[j] + t * (a.delayMsSoft[j] - a.delayMs[j]);
        speed[j] = a.speed[j] == a.speedSoft[j]
                       ? a.speed[j]
                       : std::exp(std::log(a.speed[j]) + t * (std::log(a.speedSoft[j]) - std::log(a.speed[j])));
    }
}

void layeredAttack(const ArticulationTuning& a, double t, double* attackDb) noexcept
{
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
        attackDb[j] = a.attackDb[j] + t * (a.attackDbSoft[j] - a.attackDb[j]);
}

void excitationModeGains(const ArticulationTuning& a, const double* freqHz, int numModes, float* out) noexcept
{
    std::array<float, kExcitationBands> gain {};
    for (int j = 0; j < kExcitationBands; ++j)
        gain[size_t(j)] = static_cast<float>(std::pow(10.0, a.bandDb[size_t(j)] / 20.0));
    for (int k = 0; k < numModes; ++k)
        out[k] = gain[size_t(excitationBand(freqHz[k]))];
}

bool hasStereo(const CymbalTuning& c) noexcept
{
    if (c.stereoWidth != 100.0)
        return true;
    for (size_t j = 0; j < size_t(kExcitationBands); ++j)
        if (c.panBands[j] != 0.0 || c.widthBands[j] != 100.0)
            return true;
    return false;
}

void stereoGains(const CymbalTuning& c, const double* pickL, const double* pickR, const double* freqHz, int numModes,
                 double* outL, double* outR) noexcept
{
    constexpr double quarterPi = 0.78539816339744831;
    for (int k = 0; k < numModes; ++k)
    {
        const size_t j = size_t(excitationBand(freqHz[k]));
        const double pan = c.panBands[j] / 100.0;
        const double width = (c.widthBands[j] / 100.0) * (c.stereoWidth / 100.0);
        const double l = pickL[k], r = pickR[k];
        if (pan == 0.0 && width == 1.0)
        {
            outL[k] = l;
            outR[k] = r;
            continue;
        }
        const double level = std::sqrt(l * l + r * r);
        const double position = std::atan2(std::fabs(r), std::fabs(l)) / quarterPi - 1.0;
        const double moved = std::min(std::max(pan + position * width, -1.0), 1.0);
        const double angle = (moved + 1.0) * quarterPi;
        outL[k] = std::copysign(level * std::cos(angle), l);
        outR[k] = std::copysign(level * std::sin(angle), r);
    }
    // MODES view (decision 52): each mode's own level, mute and the audition, on its output gains.
    if (hasModeOutput(c))
    {
        const bool aud = c.auditionHiHz > c.auditionLoHz;
        for (int k = 0; k < numModes; ++k)
            if ((aud && (freqHz[k] >= c.auditionLoHz && freqHz[k] <= c.auditionHiHz) != c.auditionSolo) || inMutedRange(c, freqHz[k]))
                outL[k] = outR[k] = 0.0;
        for (int e = 0; e < c.modeEditCount && e < kMaxModeEdits; ++e)
        {
            const ModeEdit& m = c.modeEdits[size_t(e)];
            if (m.mode < 0 || m.mode >= numModes)
                continue;
            const double g = m.muted ? 0.0 : std::pow(10.0, static_cast<double>(m.gainDb) / 20.0);
            outL[m.mode] *= g;
            outR[m.mode] *= g;
        }
    }
}

double spacedStereoTauMax(double diameterIn) noexcept
{
    return (kSpacedPairSpacingM * diameterIn * kMetresPerInch) / (2.0 * kSpacedPairDistanceM * kSpeedOfSoundMps);
}

double spacedStereoUnit(int key) noexcept
{
    // The prototype's hash (Option_D_Spaced_Stereo_Prototype.md), so the sound is the one the owner heard.
    std::uint64_t h = 0xD6E8FEB86659FD93ull * static_cast<std::uint64_t>(key + 11);
    h ^= h >> 32;
    h *= 0xD6E8FEB86659FD93ull;
    h ^= h >> 32;
    return static_cast<double>(h >> 11) * (1.0 / 9007199254740992.0);
}

void spacedStereoHalfAngles(const CymbalTuning& c, const BakeData& b, double* halfCos, double* halfSin) noexcept
{
    const double tauMax = spacedStereoTauMax(b.geometry.diameterIn);
    const int n = b.numModes;
    const int nBase = b.twinsBuilt ? b.numBaseModes : n;
    for (int k = 0; k < n; ++k)
    {
        const int key = k < nBase ? k : b.doublets.parent[size_t(k - nBase)];
        const size_t j = size_t(excitationBand(b.freqHz[size_t(k)]));
        const double w = (c.widthBands[j] / 100.0) * (c.stereoWidth / 100.0);
        const double tau = (2.0 * spacedStereoUnit(key) - 1.0) * tauMax * w;
        const double half = 0.5 * b.twoPi * b.oscFreqHz(size_t(k)) * tau;
        halfCos[k] = std::cos(half);
        halfSin[k] = std::sin(half);
    }
}

double velocityRangeDb(const ArticulationTuning& a, double v) noexcept
{
    if (a.velRangeDb == 0.0)
        return 0.0;
    const double x = std::min(std::max((v - 0.4) / 0.6, 0.0), 1.0);
    return a.velRangeDb * (x * x * (3.0 - 2.0 * x));
}

double* swellValue(ArticulationTuning& a, const std::string& key) noexcept
{
    return key == kSwellAmountKey ? &a.swellAmountPct
           : key == kSwellFromKey ? &a.swellFrom
           : key == kSwellStartKey ? &a.swellStartMs
           : key == kSwellEndKey ? &a.swellEndMs
           : key == kSwellLevelKey ? &a.swellLevelDb
           : key == kSwellCapKey ? &a.swellEdgeCap
                                 : nullptr;
}

void swellRange(const std::string& key, double& lo, double& hi) noexcept
{
    lo = 0.0;
    hi = 0.0;
    if (key == kSwellAmountKey)
        hi = kSwellAmountMax;
    else if (key == kSwellFromKey)
        hi = kSwellFromMax;
    else if (key == kSwellStartKey)
        hi = kSwellStartMaxMs;
    else if (key == kSwellEndKey)
    {
        lo = kSwellEndMinMs;
        hi = kSwellEndMaxMs;
    }
    else if (key == kSwellLevelKey)
    {
        lo = kSwellLevelMinDb;
        hi = kSwellLevelMaxDb;
    }
    else if (key == kSwellCapKey)
    {
        lo = kSwellCapMin;
        hi = 1.0;
    }
}

double swellShare(const ArticulationTuning& a, double k, double v) noexcept
{
    if (! (k > 0.0) || ! (a.swellAmountPct > 0.0) || ! (v > a.swellFrom))
        return 0.0;
    const double x = std::min(std::max((v - a.swellFrom) / (1.0 - a.swellFrom), 0.0), 1.0);
    return std::min(k, 1.0) * (a.swellAmountPct / 100.0) * (x * x * (3.0 - 2.0 * x));
}

double velocityCurveDb(const ArticulationTuning& a, double v) noexcept
{
    // VELOCITY RANGE adds to the curve; at 0 the curve is returned untouched (not summed with 0).
    const double range = velocityRangeDb(a, v);
    if (a.vel06Db == 0.0 && a.vel03Db == 0.0)
        return range;
    constexpr double x6 = -0.51082562376599068, x3 = -1.2039728043259361; // ln 0.6, ln 0.3
    const double x = std::log(std::min(std::max(v, 1e-4), 1.0));
    const double db = x >= x6 ? a.vel06Db * x / x6 : a.vel06Db + (a.vel03Db - a.vel06Db) * (x - x6) / (x3 - x6);
    const double curve = std::min(std::max(db, -60.0), 60.0);
    return range == 0.0 ? curve : curve + range;
}

void edgeVoiceAlpha(const BakeData& b, double* alpha)
{
    const EdgeNpz& z = b.edgeNpz;
    const size_t n = z.bandIndex.size();
    std::fill(alpha, alpha + n, 0.0);
    std::vector<double> t60;
    for (int band = 0; band < z.numBands; ++band)
    {
        t60.clear();
        for (size_t i = 0; i < n; ++i)
            if (z.bandIndex[i] == band && b.excNorm[i] > 0.0)
                t60.push_back(b.pythonT60S[i]);
        if (t60.size() < 2)
            continue;
        // The median (of an even count, the mean of the middle two, as numpy's).
        std::sort(t60.begin(), t60.end());
        const size_t m = t60.size() / 2;
        const double med = t60.size() % 2 != 0 ? t60[m] : 0.5 * (t60[m - 1] + t60[m]);
        for (size_t i = 0; i < n; ++i)
            if (z.bandIndex[i] == band && b.excNorm[i] > 0.0)
                alpha[i] = std::min(std::max((std::log2(b.pythonT60S[i] / med) + 1.0) / 2.0, 0.0), 1.0);
    }
}

void edgeVoiceVelw(const BakeData& b, double percent, double* out)
{
    voiceVelw(b, b.edgeNpz, percent, out);
}

size_t voiceTablesSize(const BakeData& b)
{
    size_t n = b.edgeNpz.velw.size();
    for (const auto& s : b.slots)
        if (s.stack.ownData)
            n += s.envelopeNpz.velw.size();
    return n;
}

void voiceTables(const BakeData& b, double percent, double* out)
{
    voiceVelw(b, b.edgeNpz, percent, out);
    size_t at = b.edgeNpz.velw.size();
    for (const auto& s : b.slots)
        if (s.stack.ownData)
        {
            voiceVelw(b, s.envelopeNpz, percent, out + at);
            at += s.envelopeNpz.velw.size();
        }
}

void voiceVelw(const BakeData& b, const EdgeNpz& z, double percent, double* out)
{
    std::copy(z.velw.begin(), z.velw.end(), out);
    const double a = std::min(std::max(percent, 0.0), kEdgeVoiceMax) / kEdgeVoiceMax;
    // Each mode's alpha is edge_npz's (from the bank's ring times and edge_npz's bands, which z shares).
    const std::vector<double>& alpha = b.edgeNpz.voiceAlpha;
    // With twins built (bakeWithTwins) every row holds the bake's modes, then the twins: the bands' sums
    // and each mode's mix run over the bake's modes, as without them, and each twin takes its parent's
    // value (so the bake's modes get exactly what they get without twins).
    const size_t w = z.bandIndex.size(), nv = z.velocities.size(), nb = size_t(z.numBands);
    const size_t n = b.twinsBuilt ? size_t(b.numBaseModes) : w;
    if (! (a > 0.0) || alpha.size() != w || z.bandIndex != b.edgeNpz.bandIndex)
        return;
    std::vector<double> ns(nb, 0.0), ne(nb), nn(nb);
    for (size_t i = 0; i < n; ++i)
        ns[size_t(z.bandIndex[i])] += b.excNorm[i] * b.excNorm[i];
    for (auto& x : ns)
        x = std::sqrt(x);
    for (size_t v = 0; v < nv; ++v)
    {
        const double* row = z.velw.data() + v * w;
        std::fill(ne.begin(), ne.end(), 0.0);
        for (size_t i = 0; i < n; ++i)
            ne[size_t(z.bandIndex[i])] += row[i] * row[i];
        for (auto& x : ne)
            x = std::sqrt(x);
        auto mixed = [&](size_t i) {
            const size_t k = size_t(z.bandIndex[i]);
            const double wt = a * alpha[i];
            return (1.0 - wt) * row[i] / ne[k] + wt * b.excNorm[i] / ns[k];
        };
        std::fill(nn.begin(), nn.end(), 0.0);
        for (size_t i = 0; i < n; ++i)
        {
            const size_t k = size_t(z.bandIndex[i]);
            if (ne[k] > 0.0 && ns[k] > 0.0)
                nn[k] += mixed(i) * mixed(i);
        }
        for (size_t i = 0; i < n; ++i)
        {
            const size_t k = size_t(z.bandIndex[i]);
            if (ne[k] > 0.0 && ns[k] > 0.0 && nn[k] > 0.0)
                out[v * w + i] = ne[k] * mixed(i) / std::sqrt(nn[k]);
        }
        for (size_t i = n; i < w; ++i)
            out[v * w + i] = out[v * w + size_t(b.doublets.parent[i - n])];
    }
}

// 1 / (1 + exp(-(f - cutoff) / 200)), line 393.
double lfSigmoid(double freqHz, double cutoffHz) noexcept
{
    return 1.0 / (1.0 + std::exp(-(freqHz - cutoffHz) / 200.0));
}

// Rises at lo, falls at hi (lines 401-403).
double mfBandpass(double freqHz, double loHz, double hiHz) noexcept
{
    const double lo = 1.0 / (1.0 + std::exp(-(freqHz - loHz) / 200.0));
    const double hi = 1.0 / (1.0 + std::exp(-(freqHz - hiHz) / 200.0));
    return lo * (1.0 - hi);
}

void applyTuning(BakeData& b, const Tuning& t)
{
    const CymbalTuning& c = t.cymbal;
    const CymbalTuning& py = b.untuned.cymbal; // the bake's own values
    const size_t n = b.freqHz.size();
    EngineParams& p = b.params;

    p.tauRefMs = c.tauRefMs;
    p.wanderDepth = c.wanderDepth;
    p.wanderRateHz = c.wanderRateHz;
    p.edgeWanderDepth = c.edgeWanderDepth;
    p.edgeWanderRate = c.edgeWanderRate;
    p.mfDepth = c.mfDepth;
    p.mfTau = c.mfTau;
    p.mfMin = c.mfMin;
    p.mfMax = c.mfMax;
    p.mfWBow = c.mfWBow;
    p.mfWEdge = c.mfWEdge;
    p.mfWBell = c.mfWBell;
    p.mfLoHz = c.mfLoHz;
    p.mfHiHz = c.mfHiHz;
    p.lfDepth = c.lfDepth;
    p.lfTau = c.lfTau;
    p.lfMin = c.lfMin;
    p.lfMax = c.lfMax;
    p.lfCutoffHz = c.lfCutoffHz;
    p.lfWBow = c.lfWBow;
    p.lfWEdge = c.lfWEdge;
    p.lfWBell = c.lfWBell;
    p.lfWanderRateBoost = c.lfWanderRateBoost;

    // Ring length: every mode's T60 times the multiplier and its band's multiplier, and the
    // contact-phase step with it.
    if (c.ringLength != py.ringLength || c.ringBand != py.ringBand || ! sameModeRings(c, py) || b.t60S.size() != n)
    {
        b.t60S.resize(n);
        tunedT60(c, b.pythonT60S.data(), b.freqHz.data(), static_cast<int>(n), b.t60S.data());
        for (size_t i = 0; i < n; ++i)
        {
            const double w = b.twoPi * b.oscFreqHz(i) / b.sampleRate; // a twin's own (doublets)
            const double e = std::exp(-b.log1000 / (b.t60S[i] * b.sampleRate));
            b.modeStepRe[i] = std::cos(w) * e;
            b.modeStepIm[i] = std::sin(w) * e;
        }
    }
    // Wander rate: the LFO rates are uniform(0.7, 1.3) x wander_rate_hz (line 210).
    if (c.wanderRateHz != py.wanderRateHz && py.wanderRateHz > 0.0)
        for (size_t i = 0; i < n; ++i)
            b.lfoRateHz[i] = b.pythonLfoRateHz[i] / py.wanderRateHz * c.wanderRateHz;
    // LF and MF weights, from the cutoff and band edges.
    if (c.lfDepth > 0.0 && (b.lfSigmoid.size() != n || c.lfCutoffHz != py.lfCutoffHz))
    {
        b.lfSigmoid.resize(n);
        for (size_t i = 0; i < n; ++i)
            b.lfSigmoid[i] = lfSigmoid(b.freqHz[i], c.lfCutoffHz);
    }
    if (c.mfDepth > 0.0 && (b.mfBandpass.size() != n || c.mfLoHz != py.mfLoHz || c.mfHiHz != py.mfHiHz))
    {
        b.mfBandpass.resize(n);
        for (size_t i = 0; i < n; ++i)
            b.mfBandpass[i] = mfBandpass(b.freqHz[i], c.mfLoHz, c.mfHiHz);
    }

    // Stereo: each mode's output gains from its pick vector entries and the stereo values.
    if (c.panBands != b.tuning.cymbal.panBands || c.widthBands != b.tuning.cymbal.widthBands || ! sameModeOutput(c, b.tuning.cymbal)
        || c.stereoWidth != b.tuning.cymbal.stereoWidth || b.gainL.size() != n)
    {
        b.gainL.resize(n);
        b.gainR.resize(n);
        stereoGains(c, b.pickL.data(), b.pickR.data(), b.freqHz.data(), static_cast<int>(n), b.gainL.data(), b.gainR.data());
    }

    b.outputGainDb = c.outputGainDb;
    b.edgeNpz.remapExponent = c.edgeRemapExponent;
    b.edgeNpz.onsetS = c.edgeEnvWindowS;
    b.edgeNpz.frameDecayRestart = c.frameDecayRestart;
    if (b.edgeNpz.present)
        b.edgeNpz.envelopeActive = c.edgeEnvelope;

    for (size_t s = 0; s < b.slots.size() && s < size_t(kMaxArticulations); ++s)
    {
        const ArticulationTuning& a = t.articulations[s];
        b.slots[s].levelTrim = std::pow(10.0, a.levelDb / 20.0);
        b.slots[s].articulation = a;
    }
    b.tuning = t;
}

void readModeEdits(const json::Value& list, const BakeData& b, CymbalTuning& c)
{
    if (! list.isArray())
        throw std::runtime_error(std::string("tuning: ") + kModeEditsKey + " must be a list");
    const auto& items = list.array();
    if (items.size() > size_t(kMaxModeEdits))
        throw std::runtime_error(std::string("tuning: ") + kModeEditsKey + " has more than " + std::to_string(kMaxModeEdits) + " modes");
    c.modeEditCount = 0;
    int last = -1;
    for (const auto& it : items)
    {
        ModeEdit m;
        const auto num = [&](const char* key, double fallback) {
            const auto* v = it.find(key);
            if (v == nullptr)
                return fallback;
            const double x = v->number();
            if (! std::isfinite(x))
                throw std::runtime_error(std::string("tuning: ") + kModeEditsKey + "." + key + " is not finite");
            return x;
        };
        const double mode = num("mode", -1.0), hz = num("hz", 0.0);
        if (mode < 0.0 || mode >= double(b.numModes) || mode != std::floor(mode) || int(mode) <= last)
            throw std::runtime_error(std::string("tuning: ") + kModeEditsKey + ": modes must be the bake's, in rising order");
        m.mode = static_cast<std::int16_t>(mode);
        // Checked against the bake: a file from another version of the preset's data is refused, not misapplied.
        if (std::fabs(hz - b.freqHz[size_t(m.mode)]) > 0.05)
            throw std::runtime_error(std::string("tuning: ") + kModeEditsKey + ": mode " + std::to_string(m.mode) + " is at "
                                     + std::to_string(b.freqHz[size_t(m.mode)]) + " Hz, not " + std::to_string(hz));
        m.hz = static_cast<float>(b.freqHz[size_t(m.mode)]);
        m.gainDb = static_cast<float>(std::min(std::max(num("db", 0.0), -60.0), 24.0));
        m.ring = static_cast<float>(std::min(std::max(num("ring", 1.0), 0.05), 8.0));
        if (const auto* v = it.find("muted"); v != nullptr)
            m.muted = v->boolean();
        c.modeEdits[size_t(c.modeEditCount++)] = m;
        last = m.mode;
    }
}

void readMutedRanges(const json::Value& list, CymbalTuning& c)
{
    if (! list.isArray())
        throw std::runtime_error(std::string("tuning: ") + kMutedRangesKey + " must be a list");
    const auto& items = list.array();
    if (items.size() > size_t(kMaxMutedRanges))
        throw std::runtime_error(std::string("tuning: ") + kMutedRangesKey + " has more than " + std::to_string(kMaxMutedRanges) + " ranges");
    c.mutedRangeCount = 0;
    for (const auto& it : items)
    {
        const auto* lo = it.find("lo");
        const auto* hi = it.find("hi");
        if (lo == nullptr || hi == nullptr)
            throw std::runtime_error(std::string("tuning: ") + kMutedRangesKey + ": each range needs lo and hi");
        const double l = lo->number(), h = hi->number();
        if (! std::isfinite(l) || ! std::isfinite(h) || l < 0.0 || h <= l || h > 48000.0)
            throw std::runtime_error(std::string("tuning: ") + kMutedRangesKey + ": a range must run from lo up to hi (Hz)");
        c.mutedRanges[size_t(c.mutedRangeCount++)] = { static_cast<float>(l), static_cast<float>(h) };
    }
}

Tuning parseTuningBlock(const json::Value& block, const BakeData& b, const Tuning& base)
{
    Tuning t = base;
    if (! block.isObject())
        throw std::runtime_error("tuning: not an object");
    if (const auto* f = block.find("format"); f == nullptr || ! f->isString() || f->string() != "cymbalis-tuning")
        throw std::runtime_error("tuning: format must be \"cymbalis-tuning\"");
    if (const auto* v = block.find("version"); v == nullptr || ! v->isNumber() || v->number() != 1.0)
        throw std::runtime_error("tuning: unsupported version");
    if (const auto* cy = block.find("cymbal"); cy != nullptr && ! cy->isNull())
    {
        for (const auto& kv : cy->object())
        {
            if (kv.first == kModeEditsKey)
            {
                readModeEdits(kv.second, b, t.cymbal);
                continue;
            }
            if (kv.first == kMutedRangesKey)
            {
                readMutedRanges(kv.second, t.cymbal);
                continue;
            }
            if (kv.first == kFrameDecayRestartKey)
            {
                t.cymbal.frameDecayRestart = kv.second.boolean();
                continue;
            }
            if (kv.first == kEdgeEnvelopeKey)
            {
                t.cymbal.edgeEnvelope = kv.second.boolean();
                continue;
            }
            if (isRemovedCymbalKey(kv.first)) // a removed value (SHARED BLOOM, the right-channel high-pass): ignored
                continue;
            if (kv.first == kHitVariationKey)
            {
                t.cymbal.hitVariation = kv.second.boolean();
                continue;
            }
            if (kv.first == kZeroStartKey)
            {
                t.cymbal.zeroStart = kv.second.boolean();
                continue;
            }
            if (kv.first == kMergeFadeKey)
            {
                t.cymbal.mergeFade = kv.second.boolean();
                continue;
            }
            if (kv.first == kFixedPhasesKey)
            {
                t.cymbal.fixedPhases = kv.second.boolean();
                continue;
            }
            if (kv.first == kSpacedStereoKey)
            {
                t.cymbal.spacedStereo = kv.second.boolean();
                continue;
            }
            if (kv.first == kHhFreeRingKey)
            {
                t.cymbal.hhFreeRing = kv.second.boolean();
                continue;
            }
            if (kv.first == kPanBandsKey || kv.first == kWidthBandsKey)
            {
                const bool pan = kv.first == kPanBandsKey;
                const auto& a = kv.second.array();
                if (a.size() != size_t(kExcitationBands))
                    throw std::runtime_error("tuning: " + kv.first + " needs 22 values");
                for (size_t j = 0; j < a.size(); ++j)
                {
                    const double x = a[j].number();
                    if (! std::isfinite(x) || (pan ? std::fabs(x) > kPanMax : (x < 0.0 || x > kWidthMax)))
                        throw std::runtime_error("tuning: " + kv.first + (pan ? " values must lie in -100 to 100"
                                                                               : " values must lie in 0 to 200"));
                    (pan ? t.cymbal.panBands : t.cymbal.widthBands)[j] = x;
                }
                continue;
            }
            if (kv.first == kRingBandsKey)
            {
                const auto& a = kv.second.array();
                if (a.size() != size_t(kExcitationBands))
                    throw std::runtime_error("tuning: ring_length_bands needs 22 values");
                for (size_t j = 0; j < a.size(); ++j)
                {
                    const double x = a[j].number();
                    if (! std::isfinite(x) || ! (x > 0.0))
                        throw std::runtime_error("tuning: ring_length_bands values must be > 0");
                    t.cymbal.ringBand[j] = x;
                }
                continue;
            }
            if (kv.first == kRehitWeightsKey)
            {
                for (const auto& w : kv.second.object())
                {
                    int slot = -1;
                    for (size_t s = 0; s < b.slots.size(); ++s)
                        if (b.slots[s].id == w.first)
                            slot = static_cast<int>(s);
                    if (slot < 0 || slot >= kMaxArticulations)
                        throw std::runtime_error("tuning: rehit_damp_weights names no articulation \"" + w.first + "\"");
                    const double x = w.second.number();
                    if (! std::isfinite(x) || x < 0.0)
                        throw std::runtime_error("tuning: rehit_damp_weights values must be >= 0");
                    t.cymbal.rehitWeight[size_t(slot)] = x;
                }
                continue;
            }
            bool known = false;
            for (const auto& k : cymbalKeys())
                if (kv.first == k.key)
                {
                    const double x = kv.second.number();
                    if (! std::isfinite(x))
                        throw std::runtime_error("tuning: " + kv.first + " is not finite");
                    t.cymbal.*(k.member) = x;
                    known = true;
                }
            if (! known)
                throw std::runtime_error("tuning: unknown cymbal value \"" + kv.first + "\"");
        }
    }
    if (const auto* ar = block.find("articulations"); ar != nullptr && ! ar->isNull())
        for (const auto& kv : ar->object())
        {
            int slot = -1;
            for (size_t s = 0; s < b.slots.size(); ++s)
                if (b.slots[s].id == kv.first)
                    slot = static_cast<int>(s);
            if (slot < 0 || slot >= kMaxArticulations)
                throw std::runtime_error("tuning: the bake has no articulation \"" + kv.first + "\"");
            for (const auto& v : kv.second.object())
            {
                const double x = v.second.number();
                if (! std::isfinite(x))
                    throw std::runtime_error("tuning: " + kv.first + "." + v.first + " is not finite");
                if (v.first == kVel06Key) t.articulations[size_t(slot)].vel06Db = x;
                else if (v.first == kVel03Key) t.articulations[size_t(slot)].vel03Db = x;
                else if (v.first == kVelRangeKey)
                {
                    if (! (x >= 0.0 && x <= kVelRangeMax))
                        throw std::runtime_error("tuning: " + kv.first + "." + kVelRangeKey + " must lie in 0 to 18");
                    t.articulations[size_t(slot)].velRangeDb = x;
                }
                else if (v.first == kBrightnessKey) t.articulations[size_t(slot)].brightnessDbOct = x;
                else if (v.first == kStickGainKey) t.articulations[size_t(slot)].stickGain = x;
                else if (v.first == kStickLoKey) t.articulations[size_t(slot)].stickLoHz = x;
                else if (v.first == kStickHiKey) t.articulations[size_t(slot)].stickHiHz = x;
                else if (v.first == kStickLenKey) t.articulations[size_t(slot)].stickLenMs = x;
                else if (v.first == kStickDecayKey) t.articulations[size_t(slot)].stickDecayMs = x;
                else if (v.first == kStickBowWeightKey) t.articulations[size_t(slot)].stickBowWeight = x;
                else if (v.first == kStickBellWeightKey) t.articulations[size_t(slot)].stickBellWeight = x;
                else if (v.first == kStickEdgeWeightKey) t.articulations[size_t(slot)].stickEdgeWeight = x;
                else if (v.first == kDoubletsKey)
                {
                    if (! doubletsApply(b, size_t(slot)))
                        throw std::runtime_error("tuning: " + kv.first + " has no doublets (" + kDoubletsKey + ")");
                    if (! (x >= 0.0 && x <= kDoubletsMax))
                        throw std::runtime_error("tuning: " + kv.first + "." + kDoubletsKey + " must lie in 0 to 200");
                    t.articulations[size_t(slot)].doubletsPct = x;
                }
                else if (double* sw = swellValue(t.articulations[size_t(slot)], v.first); sw != nullptr)
                {
                    if (! swellApplies(b, size_t(slot)))
                        throw std::runtime_error("tuning: " + kv.first + " takes no EDGE SWELL (" + v.first + ")");
                    double lo = 0.0, hi = 0.0;
                    swellRange(v.first, lo, hi);
                    if (! (x >= lo && x <= hi))
                    {
                        char range[64];
                        std::snprintf(range, sizeof range, " must lie in %g to %g", lo, hi);
                        throw std::runtime_error("tuning: " + kv.first + "." + v.first + range);
                    }
                    *sw = x;
                }
                else
                    throw std::runtime_error("tuning: unknown articulation value \"" + v.first + "\" (the level is "
                                             "slots[].level_trim.gain_db)");
            }
            const ArticulationTuning& a = t.articulations[size_t(slot)];
            if (! (a.swellEndMs >= a.swellStartMs + kSwellGapMs))
                throw std::runtime_error("tuning: " + kv.first + "." + kSwellEndKey + " must lie at least 5 ms after "
                                         + kSwellStartKey);
        }
    if (! (t.cymbal.ringLength > 0.0) || ! (t.cymbal.edgeRemapExponent > 0.0))
        throw std::runtime_error("tuning: ring_length and edge_velocity_remap_exponent must be > 0");
    if (! (t.cymbal.stereoWidth >= 0.0 && t.cymbal.stereoWidth <= kWidthMax))
        throw std::runtime_error("tuning: stereo_width must lie in 0 to 200");
    if (! (t.cymbal.edgeVoiceFromBow >= 0.0 && t.cymbal.edgeVoiceFromBow <= kEdgeVoiceMax))
        throw std::runtime_error("tuning: edge_voice_from_bow must lie in 0 to 100");
    if (! (t.cymbal.hitPositionSpread >= 0.0 && t.cymbal.hitPositionSpread <= kHitPositionSpreadMax)
        || ! (t.cymbal.hitVelocitySpreadPct >= 0.0 && t.cymbal.hitVelocitySpreadPct <= kHitVelocitySpreadMax))
        throw std::runtime_error("tuning: hit_position_spread must lie in 0 to 0.15 and hit_velocity_spread_pct in 0 to 15");
    if (! (t.cymbal.hitScatterIn >= 0.0 && t.cymbal.hitScatterIn <= kHitScatterMax)
        || ! (t.cymbal.plateThicknessMm >= kPlateThicknessMin && t.cymbal.plateThicknessMm <= kPlateThicknessMax)
        || ! (t.cymbal.hitBrightnessSpreadDb >= 0.0 && t.cymbal.hitBrightnessSpreadDb <= kHitBrightnessSpreadMax))
        throw std::runtime_error("tuning: hit_scatter_in must lie in 0 to 2, plate_thickness_mm in 0.4 to 3 and "
                                 "hit_brightness_spread_db in 0 to 2");
    if (! (t.cymbal.pitchSemitones >= kPitchMin && t.cymbal.pitchSemitones <= kPitchMax)
        || ! (t.cymbal.noiseLevelDb >= kNoiseLevelMin && t.cymbal.noiseLevelDb <= kNoiseLevelMax))
        throw std::runtime_error("tuning: pitch_semitones must lie in -12 to 12 and noise_level_db in -24 to 6");
    if (t.cymbal.pitchSemitones != 0.0 && ! b.stack.present)
        throw std::runtime_error("tuning: pitch_semitones is for a stack part's bake (a stack block)");
    if (t.cymbal.noiseLevelDb != 0.0 && ! b.stack.noise)
        throw std::runtime_error("tuning: noise_level_db is for a stack part with noise");
    if (! (t.cymbal.hhTipOpenLevel >= 0.0 && t.cymbal.hhTipOpenLevel <= kHhTipOpenLevelMax)
        || ! (t.cymbal.hhTipOpenTickDb >= 0.0 && t.cymbal.hhTipOpenTickDb <= kHhTipOpenTickMax)
        || ! (t.cymbal.hhRingFloor >= 0.0 && t.cymbal.hhRingFloor <= kHhRingFloorMax))
        throw std::runtime_error("tuning: hh_tip_open_level must lie in 0 to 100, hh_tip_open_tick_db in 0 to 12 and "
                                 "hh_ring_floor in 0 to 200");
    if (! (t.cymbal.hhTipModesDb >= 0.0 && t.cymbal.hhTipModesDb <= kHhTipModesMax)
        || ! (t.cymbal.hhMaxOpen >= kHhMaxOpenMin && t.cymbal.hhMaxOpen <= kHhMaxOpenMax))
        throw std::runtime_error("tuning: hh_tip_modes_db must lie in 0 to 20 and hh_max_open in 75 to 100");
    if (! (t.cymbal.hhSplashWindowMs >= kHhSplashWindowMin && t.cymbal.hhSplashWindowMs <= kHhSplashWindowMax)
        || ! (t.cymbal.hhSplashReopen >= kHhSplashReopenMin && t.cymbal.hhSplashReopen <= kHhSplashReopenMax))
        throw std::runtime_error("tuning: hh_splash_window_ms must lie in 50 to 400 and hh_splash_reopen in 5 to 80");
    if (! (t.cymbal.hhFootRearm >= kHhFootRearmMin && t.cymbal.hhFootRearm <= kHhFootRearmMax))
        throw std::runtime_error("tuning: hh_foot_rearm must lie in 10 to 80");
    if (! (t.cymbal.hhFootShutMs >= 0.0 && t.cymbal.hhFootShutMs <= kHhFootShutMax)
        || ! (t.cymbal.hhSplashSoftenDb >= kHhSplashSoftenMin && t.cymbal.hhSplashSoftenDb <= 0.0))
        throw std::runtime_error("tuning: hh_foot_shut_ms must lie in 0 to 40 and hh_splash_soften_db in -40 to 0");
    if (! chainSettingsValid (t.cymbal))
        throw std::runtime_error("tuning: a chain_ value lies outside its range (ChainSettings.h)");
    if (! jingleSettingsValid (t.cymbal))
        throw std::runtime_error("tuning: a jingle_ value lies outside its range (JingleSettings.h)");
    for (int s = 0; s < t.numArticulations && s < kMaxArticulations; ++s)
    {
        const ArticulationTuning& a = t.articulations[size_t(s)];
        for (double w : { a.stickBowWeight, a.stickBellWeight, a.stickEdgeWeight })
            if (! (w >= 0.0 && w <= kStickWeightMax))
                throw std::runtime_error("tuning: the stick click weights must lie in 0 to 1");
    }
    return t;
}

} // namespace cymbalis
