#pragma once

// The jingle ring's settings (docs/PORT_MAP.md, live-engine decision 45; docs/TUNING.md, "Jingles"): the five
// values a ring of five jingle pairs resting around a cymbal's bell is tuned with. Plain C++, one small struct
// with its own keys, as ChainSettings.h is, so that it can move as it is to the combined kit plugin. They are
// tuning values (the tuning block, tuning files, tools/apply_tuning.py); the ring's on/off switch is not here:
// it is session state, per preset, not a host parameter. The same defaults on every part; only the parts the
// instrument layer gives a ring (shared/cymbal/Jingles.h: 14" HI HATS, and 20" 13" 9" PRIMAL STACK's china and
// hats) have one.

#include <array>
#include <cstdint>

namespace cymbalis
{

struct JingleSettings
{
    double jingleLevelDb = 0.0;  // JINGLE LEVEL: dB on every clash (0: about 6 dB under the cymbal on a full hit)
    double jingleStopDb = -40.0; // STOPS AT: the clashes stop with the drive this far below a full hit's, dB
    double jingleDensity = 60.0; // DENSITY: clashes a second per pair at a full hit (thinning as the drive falls)
    double jingleSwing = 1.0;    // SWING: how much the clash rate follows the plate's motion
    double jingleDamping = 0.35; // DAMPING: every mode's t60 / (1 + this x (f / 4 kHz) ^ 1.5 + this x the gate)
};

// Each value's tuning-block key (in the "cymbal" object) and its range.
struct JingleKey
{
    const char* key;
    double JingleSettings::*member;
    double lo, hi;
};

inline const std::array<JingleKey, 5>& jingleKeys()
{
    static const std::array<JingleKey, 5> keys { {
        { "jingle_level_db", &JingleSettings::jingleLevelDb, -20.0, 12.0 },
        { "jingle_stop_db", &JingleSettings::jingleStopDb, -60.0, -10.0 },
        { "jingle_density", &JingleSettings::jingleDensity, 10.0, 120.0 },
        { "jingle_swing", &JingleSettings::jingleSwing, 0.0, 3.0 },
        { "jingle_damping", &JingleSettings::jingleDamping, 0.0, 1.0 },
    } };
    return keys;
}

// Whether every value lies in its range.
inline bool jingleSettingsValid (const JingleSettings& s)
{
    for (const auto& k : jingleKeys())
        if (! (s.*(k.member) >= k.lo && s.*(k.member) <= k.hi))
            return false;
    return true;
}

// The ring a part carries: not in its bake (a bake change would move the lock of every delta built on it), but
// given by the instrument layer's table (shared/cymbal/Jingles.h) when the preset library loads the part.
// driveRef: the part's drive (JingleLayer) at the start of a lone EDGE strike at velocity 0.9 (14" HI HATS fully
// open), the gate's 0 dB; levelRef: the clash gain that puts the jingles about 6 dB under the cymbal (RMS, the
// first second of that strike) at JINGLE LEVEL 0 dB; seed: the ring's own random generator's.
struct JingleSpec
{
    bool present = false;
    double driveRef = 1.0;
    double levelRef = 1.0;
    std::uint64_t seed = 0;
};

} // namespace cymbalis
