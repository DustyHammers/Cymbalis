#include "TuningFields.h"

#include "SessionState.h"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <type_traits>


namespace cymbalis::tuning
{

const char* groupName (Group g)
{
    switch (g)
    {
        case Group::cymbal: return "CYMBAL";
        case Group::wander: return "WANDER";
        case Group::mf: return "MF BUILD-UP";
        case Group::lf: return "LF BUILD-UP";
        case Group::edgeEnvelope: return "EDGE ENVELOPE";
        case Group::hitVariation: return "HIT VARIATION";
        case Group::cascade: return "ENERGY CASCADE";
        case Group::modeShare: return "MODE SHARING";
        case Group::loudDamping: return "LOUD-BAND DAMPING";
        case Group::rehitDamping: return "RE-HIT DAMPING";
        case Group::chain: return "SIZZLE CHAIN";
        case Group::jingles: return "JINGLES";
        case Group::piece: return "PIECE";
    }
    return "";
}

bool applies (Needs needs, const BakeData& b)
{
    switch (needs)
    {
        case Needs::always: return true;
        case Needs::npzEdge: return b.edgeNpz.present && b.edgeNpz.useVelw;
        case Needs::envelope: return b.edgeNpz.present; // the tuning can switch the envelope on
        case Needs::bandEnvelope: return b.edgeNpz.present || b.hihat.present;
        case Needs::positions: return ! b.hihat.present;
        case Needs::hihat: return b.hihat.present;
        case Needs::chain: return b.chain.present;
        case Needs::jingles: return b.jingle.present;
        case Needs::stack: return b.stack.present;
        case Needs::stackNoise: return b.stack.present && b.stack.noise;
        case Needs::noVelocityTables:
            if (b.hihat.present)
                return false; // the hi-hat's strikes do not take the hertz velocity law
            for (const auto& s : b.slots)
                if (! s.hasBowVp)
                    return true;
            return false;
    }
    return false;
}

bool inScope (Scope scope, const BakeData& b, size_t slot)
{
    const auto& s = b.slots[slot];
    const double x = s.position;
    return scope == Scope::edge   ? x <= 0.25
           : scope == Scope::bow  ? x > 0.25 && x < 0.75
           : scope == Scope::bell ? x >= 0.75
           : scope == Scope::hertz ? x > 0.25 && ! s.hasBowVp
           : scope == Scope::envelope ? b.hihat.present || x <= 0.25
           : scope == Scope::hhTipPath ? b.hihat.present && hiHatTipPath (s.id)
                                       : false;
}

juce::String scopeNames (Scope scope, const BakeData& b)
{
    juce::StringArray names;
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (inScope (scope, b, s))
            names.add (juce::String (b.slots[s].id).toUpperCase());
    return names.joinIntoString (", ");
}

namespace
{
// The sizzle chain's rows after the others: ChainSettings.h's keys, members and ranges, in its
// order, with what the page shows for each.
std::vector<Field> withChainFields (std::vector<Field> fields)
{
    struct Shown
    {
        const char* label;
        const char* unit;
        int decimals;
    };
    static constexpr Shown shown[] {
        { "SIZZLE LEVEL", "dB", 1 },
        { "EDGE DRIVE", "dB", 1 },
        { "BOW DRIVE", "dB", 1 },
        { "BELL DRIVE", "dB", 1 },
        { "VELOCITY EFFECT (0 = none)", "", 2 },
        { "STOPS AT (below a full hit)", "dB", 1 },
        { "SWING (with the cymbal's motion)", "", 2 },
        { "DAMPING (mostly high frequencies)", "", 2 },
    };
    static_assert (std::size (shown) == std::tuple_size_v<std::decay_t<decltype (chainKeys())>>);
    for (size_t i = 0; i < chainKeys().size(); ++i)
    {
        const auto& k = chainKeys()[i];
        fields.push_back ({ k.key, shown[i].label, shown[i].unit, Group::chain, Needs::chain, k.lo, k.hi, shown[i].decimals,
                            static_cast<double CymbalTuning::*> (k.member), false });
    }
    return fields;
}

// The jingle ring's rows after them (decision 45): JingleSettings.h's keys, members and ranges, in its order.
std::vector<Field> withJingleFields (std::vector<Field> fields)
{
    struct Shown
    {
        const char* label;
        const char* unit;
        int decimals;
    };
    static constexpr Shown shown[] {
        { "JINGLE LEVEL", "dB", 1 },
        { "STOPS AT (below a full hit)", "dB", 1 },
        { "DENSITY (clashes a second per pair, full hit)", "/s", 0 },
        { "SWING (with the cymbal's motion)", "", 2 },
        { "DAMPING (mostly high frequencies)", "", 2 },
    };
    static_assert (std::size (shown) == std::tuple_size_v<std::decay_t<decltype (jingleKeys())>>);
    for (size_t i = 0; i < jingleKeys().size(); ++i)
    {
        const auto& k = jingleKeys()[i];
        fields.push_back ({ k.key, shown[i].label, shown[i].unit, Group::jingles, Needs::jingles, k.lo, k.hi, shown[i].decimals,
                            static_cast<double CymbalTuning::*> (k.member), false });
    }
    return fields;
}
} // namespace

const std::vector<Field>& cymbalFields()
{
    using C = CymbalTuning;
    static const std::vector<Field> fields = withJingleFields (withChainFields ({
        { "output_gain_db", "Output gain", "dB", Group::cymbal, Needs::always, -24.0, 12.0, 1, &C::outputGainDb, false },
        { "edge_velocity_remap_exponent", "Edge capture curve", "", Group::cymbal, Needs::npzEdge, 0.25, 2.0, 2, &C::edgeRemapExponent, false, Scope::edge },
        { "tau_ref_ms", "Bow brightness vs velocity (tau_ref)", "ms", Group::cymbal, Needs::noVelocityTables, 0.05, 8.0, 2, &C::tauRefMs, false, Scope::hertz },
        { "ring_length", "Ring length (x t60_scale)", "x", Group::cymbal, Needs::always, 0.5, 2.0, 2, &C::ringLength, true },
        { "edge_ring_keep_ms", "Kept onset (ring length acts after it)", "ms", Group::cymbal, Needs::bandEnvelope, 0.0, 300.0, 0, &C::edgeRingKeepMs, false, Scope::envelope },
        { kHhTipOpenLevelKey, "TIP OPEN LEVEL (share of the closed tip/edge gap an open tip drops at full opening)", "%", Group::cymbal, Needs::hihat, 0.0, kHhTipOpenLevelMax, 0, &C::hhTipOpenLevel, false, Scope::hhTipPath },
        { kHhTipOpenTickKey, "TIP OPEN TICK (the tip's stick click raised at full opening)", "dB", Group::cymbal, Needs::hihat, 0.0, kHhTipOpenTickMax, 1, &C::hhTipOpenTickDb, false, Scope::hhTipPath },
        { kHhRingFloorKey, "RING FLOOR (each band's decay rate at least this share of the median; 0 = off)", "%", Group::cymbal, Needs::hihat, 0.0, kHhRingFloorMax, 0, &C::hhRingFloor, false },
        { kHhTipModesKey, "TIP MODES (an open tip favours the modes a tip strike favours; 0 = off)", "dB", Group::cymbal, Needs::hihat, 0.0, kHhTipModesMax, 1, &C::hhTipModesDb, false, Scope::hhTipPath },
        { kHhMaxOpenKey, "MAX OPEN (the openness the pedal reaches fully up, CC 0)", "%", Group::cymbal, Needs::hihat, kHhMaxOpenMin, kHhMaxOpenMax, 0, &C::hhMaxOpen, false },
        { kHhSplashWindowKey, "SPLASH WINDOW (after a FOOT, how long the pedal has to reopen for a splash)", "ms", Group::cymbal, Needs::hihat, kHhSplashWindowMin, kHhSplashWindowMax, 0, &C::hhSplashWindowMs, false },
        { kHhSplashReopenKey, "SPLASH REOPEN (the opening that plays the splash)", "%", Group::cymbal, Needs::hihat, kHhSplashReopenMin, kHhSplashReopenMax, 0, &C::hhSplashReopen, false },
        { kHhFootRearmKey, "FOOT RE-ARM (the opening the pedal reaches before the next FOOT)", "%", Group::cymbal, Needs::hihat, kHhFootRearmMin, kHhFootRearmMax, 0, &C::hhFootRearm, false },
        { kHhFootShutKey, "FOOT AT SHUT (the longest a slow close's FOOT waits for the hats to shut; 0 = off)", "ms", Group::cymbal, Needs::hihat, 0.0, kHhFootShutMax, 0, &C::hhFootShutMs, false },
        { kHhSplashSoftenKey, "SPLASH SOFTEN (the level a slow splash swells in from; 0 = off)", "dB", Group::cymbal, Needs::hihat, kHhSplashSoftenMin, 0.0, 0, &C::hhSplashSoftenDb, false },

        // A stack part's (docs/PORT_MAP.md, live-engine decisions 39 and 40): PITCH rebuilds the part.
        { kPitchKey, "PITCH (every mode, the envelopes with them)", "semitones", Group::piece, Needs::stack, kPitchMin, kPitchMax, 1, &C::pitchSemitones, true, Scope::all, 0.1 },
        { kNoiseLevelKey, "NOISE LEVEL (the short, noisy share)", "dB", Group::piece, Needs::stackNoise, kNoiseLevelMin, kNoiseLevelMax, 1, &C::noiseLevelDb, false },

        { kHitPositionSpreadKey, "POSITION SPREAD (0 edge, 0.5 bow, 1 bell)", "", Group::hitVariation, Needs::positions, 0.0, kHitPositionSpreadMax, 3, &C::hitPositionSpread, false },
        { kHitVelocitySpreadKey, "VELOCITY SPREAD", "%", Group::hitVariation, Needs::always, 0.0, kHitVelocitySpreadMax, 1, &C::hitVelocitySpreadPct, false },
        { kHitScatterKey, "STICK SCATTER", "in", Group::hitVariation, Needs::always, 0.0, kHitScatterMax, 2, &C::hitScatterIn, false },
        { kPlateThicknessKey, "PLATE THICKNESS", "mm", Group::hitVariation, Needs::always, kPlateThicknessMin, kPlateThicknessMax, 2, &C::plateThicknessMm, false },
        { kHitBrightnessSpreadKey, "BRIGHTNESS SPREAD", "dB/oct", Group::hitVariation, Needs::always, 0.0, kHitBrightnessSpreadMax, 2, &C::hitBrightnessSpreadDb, false },

        { "wander_depth", "Wander depth", "", Group::wander, Needs::always, 0.0, 4.0, 2, &C::wanderDepth, false },
        { "wander_rate_hz", "Wander rate", "Hz", Group::wander, Needs::always, 0.05, 10.0, 2, &C::wanderRateHz, false },
        { "edge_wander_depth", "Edge wander depth", "", Group::wander, Needs::always, 0.0, 4.0, 2, &C::edgeWanderDepth, false, Scope::edge },
        { "edge_wander_rate", "Edge wander rate", "", Group::wander, Needs::always, 0.0, 4.0, 2, &C::edgeWanderRate, false, Scope::edge },

        { "mf_sens_depth", "Depth", "", Group::mf, Needs::always, 0.0, 2.0, 3, &C::mfDepth, false },
        { "mf_sens_tau", "Tau", "s", Group::mf, Needs::always, 0.05, 20.0, 2, &C::mfTau, false },
        { "mf_min_scale", "Min scale", "", Group::mf, Needs::always, 0.0, 1.0, 2, &C::mfMin, false },
        { "mf_max_scale", "Max scale (above 1 = boost)", "", Group::mf, Needs::always, 0.1, 3.0, 2, &C::mfMax, false },
        { "mf_bow_weight", "Bow weight", "", Group::mf, Needs::always, 0.0, 2.0, 2, &C::mfWBow, false, Scope::bow },
        { "mf_edge_weight", "Edge weight", "", Group::mf, Needs::always, 0.0, 2.0, 2, &C::mfWEdge, false, Scope::edge },
        { "mf_bell_weight", "Bell weight", "", Group::mf, Needs::always, 0.0, 2.0, 2, &C::mfWBell, false, Scope::bell },
        { "mf_lo_hz", "Low edge", "Hz", Group::mf, Needs::always, 50.0, 8000.0, 0, &C::mfLoHz, false },
        { "mf_hi_hz", "High edge", "Hz", Group::mf, Needs::always, 200.0, 16000.0, 0, &C::mfHiHz, false },

        { "lf_sens_depth", "Depth", "", Group::lf, Needs::always, 0.0, 2.0, 3, &C::lfDepth, false },
        { "lf_sens_tau", "Tau", "s", Group::lf, Needs::always, 0.05, 20.0, 2, &C::lfTau, false },
        { "lf_min_scale", "Min scale", "", Group::lf, Needs::always, 0.0, 1.0, 2, &C::lfMin, false },
        { "lf_max_scale", "Max scale (above 1 = boost)", "", Group::lf, Needs::always, 0.1, 3.0, 2, &C::lfMax, false },
        { "lf_cutoff_hz", "Cutoff", "Hz", Group::lf, Needs::always, 100.0, 8000.0, 0, &C::lfCutoffHz, false },
        { "lf_bow_weight", "Bow weight", "", Group::lf, Needs::always, 0.0, 2.0, 2, &C::lfWBow, false, Scope::bow },
        { "lf_edge_weight", "Edge weight", "", Group::lf, Needs::always, 0.0, 2.0, 2, &C::lfWEdge, false, Scope::edge },
        { "lf_bell_weight", "Bell weight", "", Group::lf, Needs::always, 0.0, 2.0, 2, &C::lfWBell, false, Scope::bell },
        { "lf_wander_rate_boost", "Wander-rate boost", "", Group::lf, Needs::always, 0.0, 2.0, 2, &C::lfWanderRateBoost, false },

        { kEdgeVoiceKey, "EDGE VOICE FROM BOW (0: the edge's own modes, 100: its long-ringing modes take the bow's)", "%", Group::edgeEnvelope, Needs::envelope, 0.0, kEdgeVoiceMax, 0, &C::edgeVoiceFromBow, false, Scope::edge },
        { "edge_band_env_onset_s", "Window", "s", Group::edgeEnvelope, Needs::envelope, 0.1, 30.0, 2, &C::edgeEnvWindowS, false, Scope::edge },

        { "cascade_amount", "Amount (0 = off)", "", Group::cascade, Needs::always, 0.0, 1.0, 2, &C::cascadeAmount, false },
        { "cascade_threshold_db", "Threshold (0 dB = a velocity-1.0 BOW strike)", "dB", Group::cascade, Needs::always, -40.0, 0.0, 1, &C::cascadeThresholdDb, false },
        { "cascade_speed_ms", "Speed (attack)", "ms", Group::cascade, Needs::always, 5.0, 1000.0, 0, &C::cascadeSpeedMs, false },
        { "cascade_release_ms", "Release", "ms", Group::cascade, Needs::always, 10.0, 3000.0, 0, &C::cascadeReleaseMs, false },
        { "cascade_spread", "Spread", "bands", Group::cascade, Needs::always, 1.0, 6.0, 0, &C::cascadeSpread, false, Scope::all, 1.0 },
        { "cascade_low_band", "Lowest band", "", Group::cascade, Needs::always, 0.0, 21.0, 0, &C::cascadeLowBand, false, Scope::all, 1.0, true },
        { "cascade_high_band", "Highest band", "", Group::cascade, Needs::always, 0.0, 21.0, 0, &C::cascadeHighBand, false, Scope::all, 1.0, true },
        { "share_amount", "Amount (0 = off)", "", Group::modeShare, Needs::always, 0.0, 2.0, 2, &C::shareAmount, false },
        { "share_edge_amount", "Edge amount (x Amount while an edge rings)", "", Group::modeShare, Needs::always, 0.0, 2.0, 2, &C::shareEdgeAmount, false },
        { "share_limit_db", "Limit (0 dB = the band's average mode)", "dB", Group::modeShare, Needs::always, -6.0, 18.0, 1, &C::shareLimitDb, false },
        { "share_speed_ms", "Speed", "ms", Group::modeShare, Needs::always, 50.0, 3000.0, 0, &C::shareSpeedMs, false },
        { "share_by_ring", "Share by ring time (0 = evenly)", "", Group::modeShare, Needs::always, 0.0, 1.0, 0, &C::shareByRing, false, Scope::all, 1.0 },
        { "share_low_band", "Lowest band", "", Group::modeShare, Needs::always, 0.0, 21.0, 0, &C::shareLowBand, false, Scope::all, 1.0, true },
        { "share_high_band", "Highest band", "", Group::modeShare, Needs::always, 0.0, 21.0, 0, &C::shareHighBand, false, Scope::all, 1.0, true },

        { "loud_damp_amount", "Amount (0 = off)", "", Group::loudDamping, Needs::always, 0.0, 4.0, 2, &C::loudDampAmount, false },
        { "loud_damp_threshold_db", "Threshold (0 dB = a velocity-1.0 BOW strike)", "dB", Group::loudDamping, Needs::always, -40.0, 0.0, 1, &C::loudDampThresholdDb, false },
        { "loud_damp_tilt", "Tilt (- more on low bands, + on high)", "", Group::loudDamping, Needs::always, -1.0, 1.0, 2, &C::loudDampTilt, false },

        { "rehit_damp_amount", "Amount (0 = off)", "", Group::rehitDamping, Needs::always, 0.0, 1.0, 2, &C::rehitDampAmount, false },
        { "rehit_damp_time_ms", "Time", "ms", Group::rehitDamping, Needs::always, 1.0, 50.0, 1, &C::rehitDampTimeMs, false },
    }));
    return fields;
}

const std::vector<ArticulationField>& articulationFields()
{
    using A = ArticulationTuning;
    static const std::vector<ArticulationField> fields {
        { kLevelKey, "Level at velocity 1.0", "dB", -40.0, 40.0, 2, &A::levelDb },
        { kVel06Key, "Offset at velocity 0.6", "dB", -24.0, 24.0, 1, &A::vel06Db },
        { kVel03Key, "Offset at velocity 0.3", "dB", -24.0, 24.0, 1, &A::vel03Db },
        { kVelRangeKey, "Velocity range (dB at 1.0)", "dB", 0.0, kVelRangeMax, 1, &A::velRangeDb, false, false, false, true, 0.1 },
        { kBrightnessKey, "Brightness vs velocity (tilt at 0.3, pivot 1 kHz)", "dB/oct", kBrightnessMin, kBrightnessMax, 2,
          &A::brightnessDbOct },
        // EDGE SWELL (docs/TUNING.md): on the bow entries of a bake with EDGE.
        { kSwellAmountKey, "EDGE SWELL amount (at velocity 1.0)", "%", 0.0, kSwellAmountMax, 0, &A::swellAmountPct,
          false, false, false, false, 1.0, true },
        { kSwellFromKey, "EDGE SWELL from velocity", "", 0.0, kSwellFromMax, 2, &A::swellFrom, false, false, false, false, 0.0, true },
        { kSwellStartKey, "EDGE SWELL handover start", "ms", 0.0, kSwellStartMaxMs, 0, &A::swellStartMs,
          false, false, false, false, 1.0, true },
        { kSwellEndKey, "EDGE SWELL handover end", "ms", kSwellEndMinMs, kSwellEndMaxMs, 0, &A::swellEndMs,
          false, false, false, false, 1.0, true },
        { kSwellLevelKey, "EDGE SWELL level (dB over the bow, full handover)", "dB", kSwellLevelMinDb, kSwellLevelMaxDb, 2,
          &A::swellLevelDb, false, false, false, false, 0.0, true },
        { kSwellCapKey, "EDGE SWELL edge velocity cap", "", kSwellCapMin, 1.0, 2, &A::swellEdgeCap, false, false, false, false, 0.0, true },
        { kDoubletsKey, "DOUBLETS (twin partners a few Hz from the bank's modes, measured from the captures, so they beat "
                        "slowly like a real cymbal's mode pairs; 100 % = as measured)", "%", 0.0, kDoubletsMax, 0,
          &A::doubletsPct, false, false, true },
        { kAttackTimeKey, "ATTACK TIME", "ms", kAttackTimeMinMs, kAttackTimeMaxMs, 0, &A::attackMs, true },
        { kStickGainKey, "STICK CLICK gain (0 = none)", "", 0.0, kStickGainMax, 2, &A::stickGain },
        { kStickLoKey, "STICK CLICK band low", "Hz", kStickLoMinHz, kStickLoMaxHz, 0, &A::stickLoHz },
        { kStickHiKey, "STICK CLICK band high", "Hz", kStickHiMinHz, kStickHiMaxHz, 0, &A::stickHiHz },
        { kStickLenKey, "STICK CLICK length", "ms", kStickLenMinMs, kStickLenMaxMs, 1, &A::stickLenMs },
        { kStickDecayKey, "STICK CLICK decay", "ms", kStickDecayMinMs, kStickDecayMaxMs, 1, &A::stickDecayMs },
        { kStickBowWeightKey, "STICK CLICK bow weight", "", 0.0, kStickWeightMax, 2, &A::stickBowWeight, false, true },
        { kStickBellWeightKey, "STICK CLICK bell weight", "", 0.0, kStickWeightMax, 2, &A::stickBellWeight, false, true },
        { kStickEdgeWeightKey, "STICK CLICK edge weight", "", 0.0, kStickWeightMax, 2, &A::stickEdgeWeight, false, true },
    };
    return fields;
}

bool articulationFieldApplies (const ArticulationField& f, const BakeData& b, size_t slot)
{
    if (f.positional && b.hihat.present) // the hi-hat's click weights stay 1
        return false;
    if (f.doublets && ! doubletsApply (b, slot))
        return false;
    if (f.swell && ! swellApplies (b, slot))
        return false;
    return true;
}

void keepSwellGap (ArticulationTuning& a, double ArticulationTuning::*changed) noexcept
{
    if (a.swellEndMs >= a.swellStartMs + kSwellGapMs)
        return;
    if (changed == &ArticulationTuning::swellEndMs)
        a.swellStartMs = std::max (0.0, a.swellEndMs - kSwellGapMs);
    else if (changed == &ArticulationTuning::swellStartMs)
        a.swellEndMs = std::min (kSwellEndMaxMs, a.swellStartMs + kSwellGapMs);
}

const std::vector<BandField>& bandFields()
{
    static const std::vector<BandField> fields {
        { { kBandGainsKey, "GAIN", "dB", kBandGainMinDb, kBandGainMaxDb, 0.0, 1, false }, &ArticulationTuning::bandDb },
        { { kAttackGainsKey, "ATTACK GAIN", "dB", kAttackGainMinDb, kAttackGainMaxDb, 0.0, 1, false }, &ArticulationTuning::attackDb,
          &ArticulationTuning::attackDbSoft, kAttackGainsSoftKey },
        { { kOnsetDelayKey, "ONSET DELAY", "ms", kOnsetDelayMinMs, kOnsetDelayMaxMs, 0.0, 1, false }, &ArticulationTuning::delayMs,
          &ArticulationTuning::delayMsSoft, kOnsetDelaySoftKey },
        { { kOnsetSpeedKey, "ONSET SPEED", "x", kOnsetSpeedMin, kOnsetSpeedMax, 1.0, 2, true }, &ArticulationTuning::speed,
          &ArticulationTuning::speedSoft, kOnsetSpeedSoftKey },
    };
    return fields;
}

const std::vector<CymbalBandField>& cymbalBandFields()
{
    static const std::vector<CymbalBandField> fields {
        { { kRingBandsKey, "RING LENGTH PER BAND", "x", kRingBandMin, kRingBandMax, 1.0, 2, true }, Group::cymbal, &CymbalTuning::ringBand },
    };
    return fields;
}

const NovaShoulderProfile* novaShoulderProfile (const BakeData& b, const juce::String& presetId, size_t slot)
{
    if (presetId == "nova_ride" || slot >= b.slots.size())
        return nullptr;
    const auto& id = b.slots[slot].id;
    if (id == "bell_shoulder")
        return &kNovaShoulderBell;
    if (id == "bow_shoulder" || id == "center_shoulder")
        return &kNovaShoulderBow;
    return nullptr;
}

namespace
{
// 22 numbers within the spec's range from a JSON array into `out`; an error message, or empty.
juce::String readBands (const juce::var& value, const BandSpec& f, const juce::String& name,
                        std::array<double, kExcitationBands>& out)
{
    const auto* bands = value.getArray();
    if (bands == nullptr || bands->size() != kExcitationBands)
        return name + " needs " + juce::String (kExcitationBands) + " values.";
    for (int j = 0; j < kExcitationBands; ++j)
    {
        const auto& item = (*bands)[j];
        const double g = (double) item;
        const bool number = item.isDouble() || item.isInt() || item.isInt64();
        if (! number || ! std::isfinite (g) || g < f.lo - 1e-9 || g > f.hi + 1e-9)
            return name + " values must lie in " + juce::String (f.lo) + " to " + juce::String (f.hi) + " " + f.unit + ".";
        out[(size_t) j] = g;
    }
    return {};
}

juce::String idOf (const BakeData& b, size_t s) { return b.slots[s].id; }

bool sameRehitWeights (const BakeData& b, const CymbalTuning& x, const CymbalTuning& y)
{
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (! juce::exactlyEqual (x.rehitWeight[s], y.rehitWeight[s]))
            return false;
    return true;
}

juce::var cymbalObject (const BakeData& b, const Tuning& t, bool onlyChanged)
{
    auto* o = new juce::DynamicObject();
    for (const auto& f : cymbalFields())
    {
        if (! applies (f.needs, b))
            continue;
        const double v = t.cymbal.*(f.member);
        const bool changed = ! juce::exactlyEqual (v, b.tuning.cymbal.*(f.member));
        // The jingle ring's values (decision 45) only where they differ from the bake's, in both blocks: a missing key
        // loads as the bake's, so a file or session with them untouched stays as a build without the ring reads it.
        if (f.needs == Needs::jingles && ! changed)
            continue;
        // MODE SHARING's values (decision 51) the same way: a file or session from before them reads as it did.
        if (f.group == Group::modeShare && ! changed)
            continue;
        // EDGE VOICE FROM BOW always: a file without it is older, and loads it as 0.
        if (! onlyChanged || changed || f.member == &CymbalTuning::edgeVoiceFromBow)
            o->setProperty (f.key, v);
    }
    if (applies (Needs::envelope, b)
        && (! onlyChanged || t.cymbal.frameDecayRestart != b.tuning.cymbal.frameDecayRestart))
        o->setProperty (kFrameDecayRestartKey, t.cymbal.frameDecayRestart);
    if (applies (Needs::envelope, b) && (! onlyChanged || t.cymbal.edgeEnvelope != b.tuning.cymbal.edgeEnvelope))
        o->setProperty (kEdgeEnvelopeKey, t.cymbal.edgeEnvelope);
    if (! onlyChanged || t.cymbal.hitVariation != b.tuning.cymbal.hitVariation)
        o->setProperty (kHitVariationKey, t.cymbal.hitVariation);
    // ZERO START (a test) only when on, in both blocks: a missing key loads as off, and a file or session at off
    // stays as a build without it reads it.
    if (t.cymbal.zeroStart)
        o->setProperty (kZeroStartKey, true);
    if (t.cymbal.mergeFade) // MERGE FADE (a test): the same rule
        o->setProperty (kMergeFadeKey, true);
    // FIXED PHASES and SPACED STEREO (tests, default on): always, true or false, in both blocks, so a file or
    // session at off says so; one without them (from before the defaults) loads them off.
    o->setProperty (kFixedPhasesKey, t.cymbal.fixedPhases);
    o->setProperty (kSpacedStereoKey, t.cymbal.spacedStereo);
    if (applies (Needs::hihat, b) && (! onlyChanged || t.cymbal.hhFreeRing != b.tuning.cymbal.hhFreeRing))
        o->setProperty (kHhFreeRingKey, t.cymbal.hhFreeRing);
    // The per-band values: all 22 when any differs.
    for (const auto& f : cymbalBandFields())
        if (! onlyChanged || t.cymbal.*(f.member) != b.tuning.cymbal.*(f.member))
        {
            juce::Array<juce::var> bands;
            for (double g : t.cymbal.*(f.member))
                bands.add (g);
            o->setProperty (f.spec.key, bands);
        }
    // MODES view's mode edits and muted ranges (decision 52): both lists where they differ from the bake's (in the
    // effective block, each where there are any): a file or session without them stays as a build without the
    // view reads it.
    const bool modesChanged = ! sameModeEdits (t.cymbal, b.tuning.cymbal);
    if (onlyChanged ? modesChanged : t.cymbal.modeEditCount > 0)
    {
        juce::Array<juce::var> list;
        for (int e = 0; e < t.cymbal.modeEditCount; ++e)
        {
            const auto& m = t.cymbal.modeEdits[(size_t) e];
            auto* item = new juce::DynamicObject();
            item->setProperty ("mode", (int) m.mode);
            item->setProperty ("hz", juce::roundToInt ((double) m.hz * 1000.0) / 1000.0);
            if (m.gainDb != 0.0f) // the float's value to 0.01 dB and 0.0001: as typed, not 0.300000011920929
                item->setProperty ("db", juce::roundToInt ((double) m.gainDb * 100.0) / 100.0);
            if (m.ring != 1.0f)
                item->setProperty ("ring", juce::roundToInt ((double) m.ring * 10000.0) / 10000.0);
            if (m.muted)
                item->setProperty ("muted", true);
            list.add (juce::var (item));
        }
        o->setProperty (kModeEditsKey, list);
    }
    if (onlyChanged ? modesChanged : t.cymbal.mutedRangeCount > 0)
    {
        juce::Array<juce::var> list;
        for (int e = 0; e < t.cymbal.mutedRangeCount; ++e)
        {
            const auto& r = t.cymbal.mutedRanges[(size_t) e];
            auto* item = new juce::DynamicObject();
            item->setProperty ("lo", juce::roundToInt ((double) r.loHz * 10.0) / 10.0);
            item->setProperty ("hi", juce::roundToInt ((double) r.hiHz * 10.0) / 10.0);
            list.add (juce::var (item));
        }
        o->setProperty (kMutedRangesKey, list);
    }
    // Re-hit damping weights: every articulation's, by id, when any differs.
    if (! onlyChanged || ! sameRehitWeights (b, t.cymbal, b.tuning.cymbal))
    {
        auto* w = new juce::DynamicObject();
        for (size_t s = 0; s < b.slots.size(); ++s)
            w->setProperty (idOf (b, s), t.cymbal.rehitWeight[s]);
        o->setProperty (kRehitWeightsKey, juce::var (w));
    }
    return juce::var (o);
}

// MODES view's mode edits from a file's list: {mode, hz, db, ring, muted}, the bake's modes in rising order, each
// at the bake's frequency (a file from another version of the preset's data is refused, not misapplied).
juce::String readModeEditList (const juce::var& value, const BakeData& b, CymbalTuning& c)
{
    const auto* list = value.getArray();
    if (list == nullptr)
        return juce::String (kModeEditsKey) + " must be a list.";
    if (list->size() > kMaxModeEdits)
        return juce::String (kModeEditsKey) + ": at most " + juce::String (kMaxModeEdits) + " modes.";
    int count = 0, last = -1;
    std::array<ModeEdit, kMaxModeEdits> edits {};
    for (const auto& item : *list)
    {
        auto* o = item.getDynamicObject();
        if (o == nullptr || ! o->hasProperty ("mode") || ! o->hasProperty ("hz"))
            return juce::String (kModeEditsKey) + ": each needs mode and hz.";
        const int mode = (int) o->getProperty ("mode");
        const double hz = (double) o->getProperty ("hz");
        if (mode < 0 || mode >= b.numModes || mode <= last)
            return juce::String (kModeEditsKey) + ": modes must be the preset's, in rising order.";
        if (std::abs (hz - b.freqHz[(size_t) mode]) > 0.05)
            return juce::String (kModeEditsKey) + ": mode " + juce::String (mode) + " is at " + juce::String (b.freqHz[(size_t) mode], 2)
                   + " Hz in this preset, not " + juce::String (hz, 2) + " Hz (a file for other data).";
        ModeEdit m;
        m.mode = (std::int16_t) mode;
        m.hz = (float) b.freqHz[(size_t) mode];
        m.gainDb = (float) juce::jlimit (-60.0, 24.0, o->hasProperty ("db") ? (double) o->getProperty ("db") : 0.0);
        m.ring = (float) juce::jlimit (0.05, 8.0, o->hasProperty ("ring") ? (double) o->getProperty ("ring") : 1.0);
        m.muted = o->hasProperty ("muted") && (bool) o->getProperty ("muted");
        edits[(size_t) count++] = m;
        last = mode;
    }
    c.modeEdits = edits;
    c.modeEditCount = count;
    return {};
}

// MODES view's muted ranges from a file's list: {lo, hi} in Hz.
juce::String readMutedRangeList (const juce::var& value, CymbalTuning& c)
{
    const auto* list = value.getArray();
    if (list == nullptr)
        return juce::String (kMutedRangesKey) + " must be a list.";
    if (list->size() > kMaxMutedRanges)
        return juce::String (kMutedRangesKey) + ": at most " + juce::String (kMaxMutedRanges) + " ranges.";
    int count = 0;
    std::array<MutedRange, kMaxMutedRanges> ranges {};
    for (const auto& item : *list)
    {
        auto* o = item.getDynamicObject();
        if (o == nullptr || ! o->hasProperty ("lo") || ! o->hasProperty ("hi"))
            return juce::String (kMutedRangesKey) + ": each needs lo and hi.";
        const double lo = (double) o->getProperty ("lo"), hi = (double) o->getProperty ("hi");
        if (! std::isfinite (lo) || ! std::isfinite (hi) || lo < 0.0 || hi <= lo || hi > 48000.0)
            return juce::String (kMutedRangesKey) + ": a range runs from lo up to hi (Hz).";
        ranges[(size_t) count++] = { (float) lo, (float) hi };
    }
    c.mutedRanges = ranges;
    c.mutedRangeCount = count;
    return {};
}

// One articulation's values (all, or those that differ from the bake), or nullptr when there are none.
juce::DynamicObject* articulationValues (const BakeData& b, const Tuning& t, size_t s, bool onlyChanged)
{
    {
        auto* a = new juce::DynamicObject();
        bool any = false;
        for (const auto& f : articulationFields())
        {
            if (! articulationFieldApplies (f, b, s))
                continue;
            const double v = t.articulations[s].*(f.member);
            const bool differs = ! juce::exactlyEqual (v, b.tuning.articulations[s].*(f.member));
            // DOUBLETS only above 0 or where it differs from the bake, in both blocks: a missing key loads as 0, and a
            // file or session at 0 % keeps no doublets_pct anywhere, so a build from before DOUBLETS (which refuses
            // the key) still loads it.
            // VELOCITY RANGE only when it isn't 0, in both blocks: a missing key loads as 0, so every file and
            // session at 0 reads as before the value existed.
            // EDGE SWELL's six only when its amount isn't 0, all six, in both blocks: a missing key loads as its
            // default, so a file or session with no swell reads as before the values existed (and in a build from
            // before them).
            const bool swellOn = f.swell && ! juce::exactlyEqual (t.articulations[s].swellAmountPct, 0.0);
            if (f.swell ? swellOn
                        : f.zeroOmitted ? ! juce::exactlyEqual (v, 0.0) : f.doublets ? (v > 0.0 || differs) : (! onlyChanged || differs))
            {
                a->setProperty (f.key, v);
                any = true;
            }
        }
        // The per-band values (gains, attack gains, onset delays, onset speeds): all 22 when any
        // differs, both layers of a layered value when either differs.
        for (const auto& f : bandFields())
        {
            const auto& x = t.articulations[s];
            const auto& baked = b.tuning.articulations[s];
            const bool changed = x.*(f.member) != baked.*(f.member)
                                 || (f.softMember != nullptr && x.*(f.softMember) != baked.*(f.softMember));
            if (onlyChanged && ! changed)
                continue;
            auto write = [&] (const char* key, const std::array<double, kExcitationBands>& values) {
                juce::Array<juce::var> bands;
                for (double g : values)
                    bands.add (g);
                a->setProperty (key, bands);
            };
            write (f.spec.key, x.*(f.member));
            if (f.softMember != nullptr)
                write (f.softKey, x.*(f.softMember));
            any = true;
        }
        if (any)
            return a;
        delete a;
        return nullptr;
    }
}

juce::var articulationObject (const BakeData& b, const Tuning& t, bool onlyChanged)
{
    auto* o = new juce::DynamicObject();
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (auto* a = articulationValues (b, t, s, onlyChanged))
        {
            a->setProperty ("entry", juce::String (b.slots[s].name));
            o->setProperty (idOf (b, s), juce::var (a));
        }
    return juce::var (o);
}
} // namespace

juce::String toJson (const BakeData& b, const juce::String& presetId, const Tuning& t, const juce::String& producer)
{
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", kFormat);
    root->setProperty ("version", kVersion);
    root->setProperty ("preset", presetId);
    root->setProperty ("bake_format_version", b.formatVersion);
    root->setProperty ("date", juce::Time::getCurrentTime().toISO8601 (true));
    root->setProperty ("producer", producer);
    root->setProperty ("cymbal", cymbalObject (b, t, true));
    root->setProperty ("articulations", articulationObject (b, t, true));
    auto* eff = new juce::DynamicObject();
    eff->setProperty ("cymbal", cymbalObject (b, t, false));
    eff->setProperty ("articulations", articulationObject (b, t, false));
    root->setProperty ("effective", juce::var (eff));
    return juce::JSON::toString (juce::var (root), false, 6) + "\n";
}

namespace
{
// The header of a tuning file: an error message, or empty.
juce::String checkHeader (const juce::String& text, juce::var& root, const juce::String& presetId, int bakeFormatVersion)
{
    const auto parsed = juce::JSON::parse (text, root);
    if (parsed.failed() || ! root.isObject())
        return "This is not a tuning file (" + parsed.getErrorMessage() + ").";
    if (root["format"].toString() != kFormat)
        return "This is not a Cymbalis tuning file.";
    if ((int) root["version"] != kVersion)
        return "This tuning file has version " + root["version"].toString() + "; this build reads version "
               + juce::String (kVersion) + ".";
    if (root["preset"].toString() != presetId)
        return "This tuning file is for " + root["preset"].toString() + ", but the current preset is " + presetId
               + ". Choose that preset first.";
    if ((int) root["bake_format_version"] != bakeFormatVersion)
        return "This tuning file was made for bake format " + root["bake_format_version"].toString()
               + "; this preset's bake has format " + juce::String (bakeFormatVersion) + ".";
    return {};
}

// A file's "cymbal" and "articulations" blocks (articulations keyed by the bake's ids) over the
// bake's values into `out`: an error message, or empty (`out` then unchanged).
juce::String readValues (const juce::var& cymbal, const juce::var& articulations, const BakeData& b, Tuning& out)
{
    Tuning t = b.tuning;
    // A file from before EDGE VOICE FROM BOW has none: 0 %, what it was tuned with.
    if (auto* c = cymbal.getDynamicObject(); applies (Needs::envelope, b) && (c == nullptr || ! c->hasProperty (kEdgeVoiceKey)))
        t.cymbal.edgeVoiceFromBow = 0.0;
    t.cymbal.zeroStart = false; // ZERO START is written only when on: a file without it has it off
    t.cymbal.mergeFade = false; // so is MERGE FADE
    t.cymbal.fixedPhases = false; // FIXED PHASES and SPACED STEREO are always written: a file without them is from
    t.cymbal.spacedStereo = false; // before their defaults went on, made with them off
    if (auto* c = cymbal.getDynamicObject())
        for (const auto& p : c->getProperties())
        {
            const auto key = p.name.toString();
            if (key == kFrameDecayRestartKey)
            {
                t.cymbal.frameDecayRestart = (bool) p.value;
                continue;
            }
            if (key == kModeEditsKey) // MODES view (decision 52)
            {
                if (auto err = readModeEditList (p.value, b, t.cymbal); err.isNotEmpty())
                    return err;
                continue;
            }
            if (key == kMutedRangesKey)
            {
                if (auto err = readMutedRangeList (p.value, t.cymbal); err.isNotEmpty())
                    return err;
                continue;
            }
            if (key == kEdgeEnvelopeKey)
            {
                if (! applies (Needs::envelope, b))
                    return juce::String (kEdgeEnvelopeKey) + ": this preset has no NPZ edge envelope.";
                t.cymbal.edgeEnvelope = (bool) p.value;
                continue;
            }
            if (isRemovedCymbalKey (key.toStdString())) // a removed value (SHARED BLOOM, the right-channel high-pass): ignored
                continue;
            if (key == kHitVariationKey)
            {
                t.cymbal.hitVariation = (bool) p.value;
                continue;
            }
            if (key == kZeroStartKey)
            {
                t.cymbal.zeroStart = (bool) p.value;
                continue;
            }
            if (key == kMergeFadeKey)
            {
                t.cymbal.mergeFade = (bool) p.value;
                continue;
            }
            if (key == kFixedPhasesKey)
            {
                t.cymbal.fixedPhases = (bool) p.value;
                continue;
            }
            if (key == kSpacedStereoKey)
            {
                t.cymbal.spacedStereo = (bool) p.value;
                continue;
            }
            if (key == kHhFreeRingKey)
            {
                t.cymbal.hhFreeRing = (bool) p.value;
                continue;
            }
            if (isEngineOnlyCymbalKey (key.toStdString())) // the stereo values, engine-only (decision 36): ignored
                continue;
            if (key == kRehitWeightsKey)
            {
                auto* w = p.value.getDynamicObject();
                if (w == nullptr)
                    return juce::String (kRehitWeightsKey) + " must name articulations and their weights.";
                for (const auto& q : w->getProperties())
                {
                    int slot = -1;
                    for (size_t s = 0; s < b.slots.size(); ++s)
                        if (idOf (b, s) == q.name.toString())
                            slot = (int) s;
                    if (slot < 0)
                        return "This preset has no articulation \"" + q.name.toString() + "\" (" + kRehitWeightsKey + ").";
                    const double x = (double) q.value;
                    if (! std::isfinite (x) || x < 0.0)
                        return juce::String (kRehitWeightsKey) + " values must be 0 or more.";
                    t.cymbal.rehitWeight[(size_t) slot] = x;
                }
                continue;
            }
            bool known = false;
            for (const auto& f : cymbalBandFields())
                if (key == f.spec.key)
                {
                    const auto error = readBands (p.value, f.spec, key, t.cymbal.*(f.member));
                    if (error.isNotEmpty())
                        return error;
                    known = true;
                }
            if (known)
                continue;
            for (const auto& f : cymbalFields())
                if (key == f.key)
                {
                    if (f.needs == Needs::chain && ! applies (f.needs, b))
                        return key + ": this preset has no sizzle chain.";
                    if (f.needs == Needs::jingles && ! applies (f.needs, b))
                        return key + ": this preset (or piece) has no jingle ring.";
                    if (f.needs == Needs::stack && ! applies (f.needs, b))
                        return key + ": this preset is not made of parts.";
                    if (f.needs == Needs::stackNoise && ! applies (f.needs, b))
                        return key + ": this part has no noise.";
                    t.cymbal.*(f.member) = (double) p.value;
                    known = true;
                }
            if (! known)
                return "Unknown value \"" + key + "\" in the tuning file.";
        }
    // A missing doublets_pct is 0 %: a file from before DOUBLETS (what it was tuned with), or one saved with the
    // articulation at 0 % on a bake at 0 % (the writer leaves the key out there).
    for (size_t s = 0; s < b.slots.size(); ++s)
        t.articulations[s].doubletsPct = 0.0;
    // A missing velocity_range_db is 0 dB: the writer leaves it out at 0 (a file from before the value, or one saved
    // with the range at 0 on a bake whose tuning block sets one).
    for (size_t s = 0; s < b.slots.size(); ++s)
        t.articulations[s].velRangeDb = 0.0;
    // A missing EDGE SWELL key is its default (the writer leaves all six out at amount 0).
    for (size_t s = 0; s < b.slots.size(); ++s)
        for (const auto& f : articulationFields())
            if (f.swell)
                t.articulations[s].*(f.member) = ArticulationTuning {}.*(f.member);
    if (auto* a = articulations.getDynamicObject())
        for (const auto& p : a->getProperties())
        {
            int slot = -1;
            for (size_t s = 0; s < b.slots.size(); ++s)
                if (idOf (b, s) == p.name.toString())
                    slot = (int) s;
            if (slot < 0)
                return "This preset has no articulation \"" + p.name.toString() + "\".";
            if (auto* v = p.value.getDynamicObject())
            {
                // A layered value without its SOFT layer (a file from before the layers) is the
                // same at every velocity: both layers take it.
                for (const auto& f : bandFields())
                    if (f.softMember != nullptr && v->hasProperty (f.spec.key) && ! v->hasProperty (f.softKey))
                    {
                        const auto error = readBands (v->getProperty (f.spec.key), f.spec, p.name.toString() + "." + f.spec.key,
                                                      t.articulations[(size_t) slot].*(f.softMember));
                        if (error.isNotEmpty())
                            return error;
                    }
                for (const auto& q : v->getProperties())
                {
                    if (q.name.toString() == "entry")
                        continue;
                    bool known = false;
                    for (const auto& f : bandFields())
                    {
                        const bool hard = q.name.toString() == f.spec.key;
                        const bool soft = f.softKey != nullptr && q.name.toString() == f.softKey;
                        if (! hard && ! soft)
                            continue;
                        const auto error = readBands (q.value, f.spec, p.name.toString() + "." + q.name.toString(),
                                                      t.articulations[(size_t) slot].*(hard ? f.member : f.softMember));
                        if (error.isNotEmpty())
                            return error;
                        known = true;
                    }
                    if (known)
                        continue;
                    for (const auto& f : articulationFields())
                        if (q.name.toString() == f.key)
                        {
                            if (f.doublets && ! articulationFieldApplies (f, b, (size_t) slot))
                                return p.name.toString() + " has no doublets on this preset (" + f.key + ").";
                            if (f.swell && ! articulationFieldApplies (f, b, (size_t) slot))
                                return p.name.toString() + " takes no EDGE SWELL on this preset (" + f.key + ").";
                            t.articulations[(size_t) slot].*(f.member) = (double) q.value;
                            known = true;
                        }
                    if (! known)
                        return "Unknown value \"" + q.name.toString() + "\" for " + p.name.toString() + ".";
                }
            }
        }
    if (! (t.cymbal.ringLength > 0.0) || ! (t.cymbal.edgeRemapExponent > 0.0) || ! (t.cymbal.wanderRateHz > 0.0)
        || ! (t.cymbal.tauRefMs > 0.0 || ! applies (Needs::noVelocityTables, b)))
        return "The tuning file has a ring length, edge capture curve, wander rate or tau_ref that is not above 0.";
    if (! (t.cymbal.edgeVoiceFromBow >= 0.0 && t.cymbal.edgeVoiceFromBow <= kEdgeVoiceMax))
        return "The tuning file's edge_voice_from_bow must lie in 0 to 100 %.";
    if (! (t.cymbal.hitPositionSpread >= 0.0 && t.cymbal.hitPositionSpread <= kHitPositionSpreadMax)
        || ! (t.cymbal.hitVelocitySpreadPct >= 0.0 && t.cymbal.hitVelocitySpreadPct <= kHitVelocitySpreadMax))
        return "The tuning file's hit_position_spread must lie in 0 to 0.15 and hit_velocity_spread_pct in 0 to 15 %.";
    if (! (t.cymbal.hitScatterIn >= 0.0 && t.cymbal.hitScatterIn <= kHitScatterMax))
        return "The tuning file's hit_scatter_in must lie in 0 to 2 in.";
    if (! (t.cymbal.plateThicknessMm >= kPlateThicknessMin && t.cymbal.plateThicknessMm <= kPlateThicknessMax))
        return "The tuning file's plate_thickness_mm must lie in 0.40 to 3 mm.";
    if (! (t.cymbal.hitBrightnessSpreadDb >= 0.0 && t.cymbal.hitBrightnessSpreadDb <= kHitBrightnessSpreadMax))
        return "The tuning file's hit_brightness_spread_db must lie in 0 to 2 dB/oct.";
    if (! (t.cymbal.hhTipOpenLevel >= 0.0 && t.cymbal.hhTipOpenLevel <= kHhTipOpenLevelMax)
        || ! (t.cymbal.hhTipOpenTickDb >= 0.0 && t.cymbal.hhTipOpenTickDb <= kHhTipOpenTickMax)
        || ! (t.cymbal.hhRingFloor >= 0.0 && t.cymbal.hhRingFloor <= kHhRingFloorMax))
        return "The tuning file's hh_tip_open_level must lie in 0 to 100 %, hh_tip_open_tick_db in 0 to 12 dB and hh_ring_floor in 0 to 200 %.";
    if (! (t.cymbal.hhTipModesDb >= 0.0 && t.cymbal.hhTipModesDb <= kHhTipModesMax)
        || ! (t.cymbal.hhMaxOpen >= kHhMaxOpenMin && t.cymbal.hhMaxOpen <= kHhMaxOpenMax))
        return "The tuning file's hh_tip_modes_db must lie in 0 to 20 dB and hh_max_open in 75 to 100 %.";
    if (! (t.cymbal.hhSplashWindowMs >= kHhSplashWindowMin && t.cymbal.hhSplashWindowMs <= kHhSplashWindowMax)
        || ! (t.cymbal.hhSplashReopen >= kHhSplashReopenMin && t.cymbal.hhSplashReopen <= kHhSplashReopenMax))
        return "The tuning file's hh_splash_window_ms must lie in 50 to 400 ms and hh_splash_reopen in 5 to 80 %.";
    if (! (t.cymbal.hhFootRearm >= kHhFootRearmMin && t.cymbal.hhFootRearm <= kHhFootRearmMax))
        return "The tuning file's hh_foot_rearm must lie in 10 to 80 %.";
    if (! (t.cymbal.hhFootShutMs >= 0.0 && t.cymbal.hhFootShutMs <= kHhFootShutMax)
        || ! (t.cymbal.hhSplashSoftenDb >= kHhSplashSoftenMin && t.cymbal.hhSplashSoftenDb <= 0.0))
        return "The tuning file's hh_foot_shut_ms must lie in 0 to 40 ms and hh_splash_soften_db in -40 to 0 dB.";
    if (! (t.cymbal.pitchSemitones >= kPitchMin && t.cymbal.pitchSemitones <= kPitchMax))
        return "The tuning file's pitch_semitones must lie in -12 to 12 semitones.";
    if (! (t.cymbal.noiseLevelDb >= kNoiseLevelMin && t.cymbal.noiseLevelDb <= kNoiseLevelMax))
        return "The tuning file's noise_level_db must lie in -24 to 6 dB.";
    for (const auto& k : chainKeys())
        if (! (t.cymbal.*(k.member) >= k.lo && t.cymbal.*(k.member) <= k.hi))
            return "The tuning file's " + juce::String (k.key) + " must lie in " + juce::String (k.lo) + " to " + juce::String (k.hi) + ".";
    for (const auto& k : jingleKeys())
        if (! (t.cymbal.*(k.member) >= k.lo && t.cymbal.*(k.member) <= k.hi))
            return "The tuning file's " + juce::String (k.key) + " must lie in " + juce::String (k.lo) + " to " + juce::String (k.hi) + ".";
    for (size_t s = 0; s < b.slots.size(); ++s)
        for (double w : { t.articulations[s].stickBowWeight, t.articulations[s].stickBellWeight, t.articulations[s].stickEdgeWeight })
            if (! (w >= 0.0 && w <= kStickWeightMax))
                return "The tuning file's stick click weights must lie in 0 to 1.";
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (! (t.articulations[s].doubletsPct >= 0.0 && t.articulations[s].doubletsPct <= kDoubletsMax))
            return juce::String ("The tuning file's ") + kDoubletsKey + " must lie in 0 to 200 %.";
    for (size_t s = 0; s < b.slots.size(); ++s)
        if (! (t.articulations[s].velRangeDb >= 0.0 && t.articulations[s].velRangeDb <= kVelRangeMax))
            return juce::String ("The tuning file's ") + kVelRangeKey + " must lie in 0 to 18 dB.";
    for (size_t s = 0; s < b.slots.size(); ++s)
    {
        for (const auto& f : articulationFields())
            if (f.swell)
            {
                const double v = t.articulations[s].*(f.member);
                if (! (v >= f.lo && v <= f.hi))
                    return juce::String ("The tuning file's ") + f.key + " must lie in " + juce::String (f.lo) + " to "
                           + juce::String (f.hi) + (juce::String (f.unit).isEmpty() ? "" : juce::String (" ") + f.unit) + ".";
            }
        if (! (t.articulations[s].swellEndMs >= t.articulations[s].swellStartMs + kSwellGapMs))
            return juce::String ("The tuning file's ") + kSwellEndKey + " must lie at least 5 ms after " + kSwellStartKey + ".";
    }
    out = t;
    return {};
}
} // namespace

juce::String fromJson (const juce::String& text, const BakeData& b, const juce::String& presetId, Tuning& out)
{
    juce::var root;
    if (const auto error = checkHeader (text, root, presetId, b.formatVersion); error.isNotEmpty())
        return error;
    return readValues (root["cymbal"], root["articulations"], b, out);
}

juce::String fromJson (const juce::String& text, const BakeData& b, const juce::String& presetId, Tuning& out,
                       const juce::String& fromId, const juce::String& toId)
{
    if (fromId == toId)
        return fromJson (text, b, presetId, out);
    juce::var root;
    if (const auto error = checkHeader (text, root, presetId, b.formatVersion); error.isNotEmpty())
        return error;
    // A copy of an object with its property `fromId` named `toId` (which it must not have already).
    juce::String clash;
    auto renamed = [&] (const juce::var& v) -> juce::var {
        auto* o = v.getDynamicObject();
        if (o == nullptr)
            return v;
        if (o->hasProperty (toId))
            clash = toId;
        auto* copy = new juce::DynamicObject();
        for (const auto& p : o->getProperties())
            copy->setProperty (p.name.toString() == fromId ? juce::Identifier (toId) : p.name, p.value);
        return juce::var (copy);
    };
    juce::var cymbal = root["cymbal"];
    if (auto* c = cymbal.getDynamicObject(); c != nullptr && c->hasProperty (kRehitWeightsKey))
    {
        auto* copy = new juce::DynamicObject();
        for (const auto& p : c->getProperties())
            copy->setProperty (p.name, p.name.toString() == kRehitWeightsKey ? renamed (p.value) : p.value);
        cymbal = juce::var (copy);
    }
    const auto articulations = renamed (root["articulations"]);
    if (clash.isNotEmpty())
        return "This tuning file already has an articulation \"" + clash + "\".";
    return readValues (cymbal, articulations, b, out);
}

std::vector<int> pieceParts (int preset, int piece)
{
    std::vector<int> parts;
    const auto& p = kPresets[(size_t) preset];
    for (int k = 0; k < p.numParts; ++k)
        if (p.parts[(size_t) k].piece == piece)
            parts.push_back (k);
    return parts;
}

std::vector<PieceRow> pieceRows (int preset, int piece, const PartBakes& bakes)
{
    std::vector<PieceRow> rows;
    const auto& p = kPresets[(size_t) preset];
    if (p.numParts <= 0)
        return rows;
    for (int slot = 0; slot < kNumSlots; ++slot)
    {
        if (! rowPlays (preset, slot))
            continue;
        const int part = rowPart (preset, slot);
        if (p.parts[(size_t) part].piece != piece || bakes[(size_t) part] == nullptr)
            continue;
        const int e = bakes[(size_t) part]->slotIndex (p.slots[(size_t) slot].tipEntry);
        if (e >= 0)
            rows.push_back ({ slot, part, (size_t) e });
    }
    return rows;
}

juce::String rowId (int preset, int slot)
{
    return juce::String (rowLabel (preset, slot)).toLowerCase().replaceCharacter (' ', '_');
}

juce::String toJsonStack (int preset, const PartBakes& bakes, const PartTunings& t, const juce::String& producer)
{
    const auto& p = kPresets[(size_t) preset];
    auto pieces = [&] (bool onlyChanged) {
        auto* o = new juce::DynamicObject();
        for (int piece = 0; piece < p.numPieces; ++piece)
        {
            const auto parts = pieceParts (preset, piece);
            if (parts.empty())
                continue;
            const auto rows = pieceRows (preset, piece, bakes);
            auto* section = new juce::DynamicObject();
            juce::Array<juce::var> partIds;
            for (int k : parts)
                partIds.add (juce::String (p.parts[(size_t) k].id));
            section->setProperty ("parts", partIds);
            // The piece's whole values: one set, the same in each of its parts (written from its first),
            // the re-hit damping weights by row (each row's entry in its part).
            const int first = parts.front();
            auto cymbal = cymbalObject (*bakes[(size_t) first], t[(size_t) first], onlyChanged);
            auto* c = cymbal.getDynamicObject();
            c->removeProperty (kRehitWeightsKey);
            bool weightsChanged = false;
            for (const auto& r : rows)
                weightsChanged = weightsChanged
                                 || ! juce::exactlyEqual (t[(size_t) r.part].cymbal.rehitWeight[r.entry],
                                                          bakes[(size_t) r.part]->tuning.cymbal.rehitWeight[r.entry]);
            if (! onlyChanged || weightsChanged)
            {
                auto* w = new juce::DynamicObject();
                for (const auto& r : rows)
                    w->setProperty (rowId (preset, r.slot), t[(size_t) r.part].cymbal.rehitWeight[r.entry]);
                c->setProperty (kRehitWeightsKey, juce::var (w));
            }
            section->setProperty ("cymbal", cymbal);
            // Each row's articulation values, by row, with its part and that part's entry.
            auto* arts = new juce::DynamicObject();
            for (const auto& r : rows)
                if (auto* a = articulationValues (*bakes[(size_t) r.part], t[(size_t) r.part], r.entry, onlyChanged))
                {
                    a->setProperty ("part", juce::String (p.parts[(size_t) r.part].id));
                    a->setProperty ("entry", juce::String (bakes[(size_t) r.part]->slots[r.entry].name));
                    arts->setProperty (rowId (preset, r.slot), juce::var (a));
                }
            section->setProperty ("articulations", juce::var (arts));
            o->setProperty (p.pieces[(size_t) piece].id, juce::var (section));
        }
        return juce::var (o);
    };
    auto* root = new juce::DynamicObject();
    root->setProperty ("format", kFormat);
    root->setProperty ("version", kVersion);
    root->setProperty ("preset", juce::String (p.id));
    root->setProperty ("bake_format_version", bakes[0]->formatVersion);
    root->setProperty ("date", juce::Time::getCurrentTime().toISO8601 (true));
    root->setProperty ("producer", producer);
    root->setProperty ("pieces", pieces (true));
    auto* eff = new juce::DynamicObject();
    eff->setProperty ("pieces", pieces (false));
    root->setProperty ("effective", juce::var (eff));
    return juce::JSON::toString (juce::var (root), false, 6) + "\n";
}

juce::String fromJsonStack (const juce::String& text, int preset, const PartBakes& bakes, PartTunings& out)
{
    const auto& p = kPresets[(size_t) preset];
    if (p.numParts <= 0)
        return "This preset is not made of parts.";
    for (int k = 0; k < p.numParts; ++k)
        if (bakes[(size_t) k] == nullptr)
            return "This preset's bakes are not loaded.";
    juce::var root;
    if (const auto error = checkHeader (text, root, p.id, bakes[0]->formatVersion); error.isNotEmpty())
        return error;
    auto* pieces = root["pieces"].getDynamicObject();
    if (pieces == nullptr)
        return "This tuning file has no pieces (the preset's file keeps a section per piece).";
    PartTunings t = out;
    for (int k = 0; k < p.numParts; ++k)
        t[(size_t) k] = bakes[(size_t) k]->tuning; // a piece the file leaves out: its bakes' values
    for (const auto& q : pieces->getProperties())
    {
        int piece = -1;
        for (int i = 0; i < p.numPieces; ++i)
            if (q.name.toString() == p.pieces[(size_t) i].id)
                piece = i;
        if (piece < 0)
            return "This preset has no piece \"" + q.name.toString() + "\".";
        const juce::String name = p.pieces[(size_t) piece].name;
        auto* section = q.value.getDynamicObject();
        if (section == nullptr)
            return name + " must hold the piece's values.";
        for (const auto& v : section->getProperties())
            if (v.name.toString() != "parts" && v.name.toString() != "cymbal" && v.name.toString() != "articulations")
                return "Unknown value \"" + v.name.toString() + "\" for " + name + ".";
        const auto parts = pieceParts (preset, piece);
        juce::StringArray ids;
        for (int k : parts)
            ids.add (p.parts[(size_t) k].id);
        if (section->hasProperty ("parts"))
        {
            juce::StringArray listed;
            if (auto* a = section->getProperty ("parts").getArray())
                for (const auto& x : *a)
                    listed.add (x.toString());
            auto sorted = [] (juce::StringArray x) {
                x.sort (false);
                return x;
            };
            // A file from before a part change names the former parts (session::FormerPart).
            juce::StringArray former;
            for (int k : parts)
            {
                const auto f = session::formerParts (preset, k);
                if (f.empty())
                    former.add (p.parts[(size_t) k].id);
                for (const auto& x : f)
                    former.add (x.id);
            }
            if (sorted (listed) != sorted (ids) && sorted (listed) != sorted (former)) // in any order
                return name + "'s parts in the file (" + listed.joinIntoString (", ") + ") are not the preset's ("
                       + ids.joinIntoString (", ") + ").";
        }
        const auto rows = pieceRows (preset, piece, bakes);
        auto rowOf = [&] (const juce::String& id) -> const PieceRow* {
            for (const auto& r : rows)
                if (rowId (preset, r.slot) == id)
                    return &r;
            return nullptr;
        };
        // Each part's blocks, as a file for that part alone: the piece's whole values, the weights and
        // articulations of its rows keyed by the part's entry ids.
        std::array<juce::DynamicObject::Ptr, kMaxParts> cym, arts;
        for (int k : parts)
        {
            cym[(size_t) k] = new juce::DynamicObject();
            arts[(size_t) k] = new juce::DynamicObject();
        }
        const auto cymbal = section->getProperty ("cymbal");
        if (! cymbal.isVoid() && cymbal.getDynamicObject() == nullptr)
            return name + "'s cymbal block must hold values.";
        if (auto* c = cymbal.getDynamicObject())
            for (const auto& v : c->getProperties())
            {
                if (v.name.toString() != kRehitWeightsKey)
                {
                    for (int k : parts)
                        cym[(size_t) k]->setProperty (v.name, v.value);
                    continue;
                }
                auto* w = v.value.getDynamicObject();
                if (w == nullptr)
                    return name + ": " + kRehitWeightsKey + " must name rows and their weights.";
                std::array<juce::DynamicObject::Ptr, kMaxParts> per;
                for (int k : parts)
                    per[(size_t) k] = new juce::DynamicObject();
                for (const auto& x : w->getProperties())
                {
                    const auto* r = rowOf (x.name.toString());
                    if (r == nullptr)
                        return name + " has no row \"" + x.name.toString() + "\" (" + kRehitWeightsKey + ").";
                    per[(size_t) r->part]->setProperty (idOf (*bakes[(size_t) r->part], r->entry), x.value);
                }
                for (int k : parts)
                    cym[(size_t) k]->setProperty (kRehitWeightsKey, juce::var (per[(size_t) k].get()));
            }
        const auto articulations = section->getProperty ("articulations");
        if (! articulations.isVoid() && articulations.getDynamicObject() == nullptr)
            return name + "'s articulations block must hold rows.";
        if (auto* a = articulations.getDynamicObject())
            for (const auto& x : a->getProperties())
            {
                const auto* r = rowOf (x.name.toString());
                if (r == nullptr)
                    return name + " has no row \"" + x.name.toString() + "\".";
                const juce::String part = p.parts[(size_t) r->part].id;
                const juce::String entry = bakes[(size_t) r->part]->slots[r->entry].name;
                auto* v = x.value.getDynamicObject();
                if (v == nullptr)
                    return x.name.toString() + " must hold values.";
                // A file from before a part change: the row's former part and the entry it played there.
                const auto* former = v->hasProperty ("part") ? session::formerPart (preset, v->getProperty ("part").toString().toStdString())
                                                             : nullptr;
                const bool formerRow = former != nullptr && part == former->now && entry == former->nowEntry
                                       && (! v->hasProperty ("entry") || v->getProperty ("entry").toString() == former->entry);
                if (! formerRow && v->hasProperty ("part") && v->getProperty ("part").toString() != part)
                    return x.name.toString() + " is played by part " + part + ", not " + v->getProperty ("part").toString() + ".";
                if (! formerRow && v->hasProperty ("entry") && v->getProperty ("entry").toString() != entry)
                    return x.name.toString() + " plays entry " + entry + ", not " + v->getProperty ("entry").toString() + ".";
                auto* values = new juce::DynamicObject();
                for (const auto& y : v->getProperties())
                    if (y.name.toString() != "part" && y.name.toString() != "entry")
                        values->setProperty (y.name, y.value);
                arts[(size_t) r->part]->setProperty (idOf (*bakes[(size_t) r->part], r->entry), juce::var (values));
            }
        for (int k : parts)
            if (const auto error = readValues (juce::var (cym[(size_t) k].get()), juce::var (arts[(size_t) k].get()),
                                               *bakes[(size_t) k], t[(size_t) k]);
                error.isNotEmpty())
                return name + ": " + error;
    }
    out = t;
    return {};
}

bool isModified (const BakeData& b, const Tuning& t)
{
    for (const auto& f : cymbalFields())
        if (! juce::exactlyEqual (t.cymbal.*(f.member), b.tuning.cymbal.*(f.member)))
            return true;
    if (t.cymbal.frameDecayRestart != b.tuning.cymbal.frameDecayRestart || t.cymbal.edgeEnvelope != b.tuning.cymbal.edgeEnvelope
        || t.cymbal.hitVariation != b.tuning.cymbal.hitVariation
        || t.cymbal.hhFreeRing != b.tuning.cymbal.hhFreeRing || t.cymbal.zeroStart != b.tuning.cymbal.zeroStart
        || t.cymbal.mergeFade != b.tuning.cymbal.mergeFade || t.cymbal.fixedPhases != b.tuning.cymbal.fixedPhases
        || t.cymbal.spacedStereo != b.tuning.cymbal.spacedStereo)
        return true;
    if (! sameRehitWeights (b, t.cymbal, b.tuning.cymbal) || ! sameModeEdits (t.cymbal, b.tuning.cymbal))
        return true;
    for (const auto& f : cymbalBandFields())
        if (t.cymbal.*(f.member) != b.tuning.cymbal.*(f.member))
            return true;
    for (size_t s = 0; s < b.slots.size(); ++s)
    {
        for (const auto& f : articulationFields())
            if (! juce::exactlyEqual (t.articulations[s].*(f.member), b.tuning.articulations[s].*(f.member)))
                return true;
        for (const auto& f : bandFields())
            if (t.articulations[s].*(f.member) != b.tuning.articulations[s].*(f.member)
                || (f.softMember != nullptr && t.articulations[s].*(f.softMember) != b.tuning.articulations[s].*(f.softMember)))
                return true;
    }
    return false;
}

} // namespace cymbalis::tuning
