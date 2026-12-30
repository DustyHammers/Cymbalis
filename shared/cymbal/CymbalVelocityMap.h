#pragma once

// The cymbal VELOCITY MAP (docs/VELOCITY_MAP.md, "The cymbal map"): per preset (per cymbal), curves over the incoming
// velocity (and, on the hi-hats, the pedal CC), saved with the session, not host parameters. Built on the shared
// map's maths (shared/velmap: evalVelCurve, Range, sanitiseCurve), with the cymbal's own lanes. Since 2026-12-27 each
// row has its own (the owner: "we have multiple articulations and it doesn't seem like all are covered in the map"):
//
//   HIT STRENGTH     per row: the velocity the row is struck with, before Velocity Sensitivity (the drums' lane).
//                    Standard: y = x.                                                  Every row of every preset.
//   BELL 1, BELL 2   an offset to BLEND POSITION 1 for the BELL row (BELL 1) and the BELL2 row (BELL 2), each its
//                    own curve, in the knob's units (-1 .. 1; the sum stays 0 .. 1: BELL 1.0 .. BOW 0.5).
//                    Standard: flat at 0.                                              Presets with blend knobs,
//                                                                                      for each row they play.
//   EDGE SWELL       per bow row (BOW, BOW2): the share a hit on it hands to the edge (0 BOW .. 1 EDGE), x BLEND
//                    POSITION 2. Standard (not edited): the row's tuned swell, as the engine plays it.
//                                                                                      Presets with the swell.
//   PEDAL            the pedal CC (0 .. 127, 127 closed) -> the opening's CC (0 closed .. 127 open).
//                    Standard: y = 127 - x (since 2026-12-28; y = x, 0 closed, before). The hi-hats.
//
// A standard lane plays bit for bit as before the map existed: the instrument skips it.
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): plain C++, no JUCE.

#include "../velmap/VelocityMap.h"
#include "SlotTable.h"

#include <array>
#include <string>
#include <vector>

namespace cymbalis
{

struct CymbalVelocityMap
{
    static constexpr velmap::Range kStrengthRange { 1.0f, 127.0f, 1.0f, 127.0f };
    static constexpr velmap::Range kBellRange { 1.0f, 127.0f, -1.0f, 1.0f };
    static constexpr velmap::Range kSwellRange { 1.0f, 127.0f, 0.0f, 1.0f };
    static constexpr velmap::Range kPedalRange { 0.0f, 127.0f, 0.0f, 127.0f };
    // The bow rows that carry EDGE SWELL (BOW, BOW2), and a row's index into swell / swellEdited (-1: none).
    static constexpr int kSwellSlots[2] = { 1, 4 };
    static constexpr int swellIndex (int slot) noexcept { return slot == kSwellSlots[0] ? 0 : slot == kSwellSlots[1] ? 1 : -1; }

    using Curve = std::vector<velmap::VelPoint>;
    static Curve identity() { return { { 1.0f, 1.0f }, { 127.0f, 127.0f } }; }
    static Curve flat() { return { { 1.0f, 0.0f }, { 127.0f, 0.0f } }; }

    std::array<Curve, kNumSlots> strength { identity(), identity(), identity(), identity(), identity(), identity() }; // per row
    Curve bell1 = flat(); // the BELL row
    Curve bell2 = flat(); // the BELL2 row
    std::array<bool, 2> swellEdited { false, false }; // per bow row; false: its tuned swell (its curve is not used)
    std::array<Curve, 2> swell { flat(), flat() };
    Curve pedal { { 0.0f, 127.0f }, { 127.0f, 0.0f } }; // CC 0 open, CC 127 closed
    // The hi-hats' FOOT and SPLASH lanes (since 2026-12-30): the pedal's FOOT velocity (how fast it closes, 1 .. 127) ->
    // the velocity the FOOT, and the splash after it, is struck with.
    Curve foot = identity();
    Curve splash = identity();

    bool strengthIsStandard (int slot) const noexcept { return velmap::isIdentity (strength[(size_t) slot]); }
    bool strengthIsStandard() const noexcept
    {
        for (int s = 0; s < kNumSlots; ++s)
            if (! strengthIsStandard (s))
                return false;
        return true;
    }
    bool bell1IsFlat() const noexcept { return velmap::isFlat (bell1, 0.0f); }
    bool bell2IsFlat() const noexcept { return velmap::isFlat (bell2, 0.0f); }
    bool pedalIsStandard() const noexcept
    {
        return std::all_of (pedal.begin(), pedal.end(), [] (const velmap::VelPoint& p) { return velmap::sameValue (p.y, 127.0f - p.x); });
    }
    bool footIsStandard() const noexcept { return velmap::isIdentity (foot); }
    bool splashIsStandard() const noexcept { return velmap::isIdentity (splash); }
    bool isStandard() const noexcept
    {
        return strengthIsStandard() && bell1IsFlat() && bell2IsFlat() && ! swellEdited[0] && ! swellEdited[1] && pedalIsStandard()
               && footIsStandard() && splashIsStandard();
    }

    bool operator== (const CymbalVelocityMap& o) const noexcept
    {
        for (size_t i = 0; i < 2; ++i)
            if (swellEdited[i] != o.swellEdited[i] || (swellEdited[i] && swell[i] != o.swell[i]))
                return false;
        return strength == o.strength && bell1 == o.bell1 && bell2 == o.bell2 && pedal == o.pedal && foot == o.foot && splash == o.splash;
    }
    bool operator!= (const CymbalVelocityMap& o) const noexcept { return ! (*this == o); }

    void sanitise()
    {
        for (auto& c : strength)
            velmap::sanitiseCurve (c, kStrengthRange, 1.0f, 127.0f);
        velmap::sanitiseCurve (bell1, kBellRange, 0.0f, 0.0f);
        velmap::sanitiseCurve (bell2, kBellRange, 0.0f, 0.0f);
        for (auto& c : swell)
            velmap::sanitiseCurve (c, kSwellRange, 0.0f, 0.0f);
        velmap::sanitiseCurve (pedal, kPedalRange, 127.0f, 0.0f);
        velmap::sanitiseCurve (foot, kStrengthRange, 1.0f, 127.0f);
        velmap::sanitiseCurve (splash, kStrengthRange, 1.0f, 127.0f);
    }
};

// Which lanes a preset's map has (the window shows these; a lane a preset lacks plays nothing).
// The BELL 1 and BELL 2 lanes' rows (BELL, BELL2: the rows BLEND POSITION 1 moves), and whether a preset has the
// lane: blend knobs, the row played, no position of its own for it.
inline constexpr int kBell1MapSlot = 0, kBell2MapSlot = 3;
inline bool bellLaneMoves (int preset, int slot) noexcept
{
    const auto& p = kPresets[(size_t) preset];
    return (slot == kBell1MapSlot || slot == kBell2MapSlot) && p.blendKnobs && ! p.pedal && kSlots[(size_t) slot].blend == Blend::bellToBow
           && p.slots[(size_t) slot].position < 0.0 && rowPlays (preset, slot);
}
inline bool mapHasBell1 (int preset) noexcept { return bellLaneMoves (preset, kBell1MapSlot); }
inline bool mapHasBell2 (int preset) noexcept { return bellLaneMoves (preset, kBell2MapSlot); }
inline bool mapHasSwell (int preset) noexcept { return swellKnob (preset); }
inline bool mapHasPedal (int preset) noexcept { return kPresets[(size_t) preset].pedal; }
// A row's EDGE SWELL lane: a bow row (BOW, BOW2) the preset plays, on a preset with the swell.
inline bool mapHasSwell (int preset, int slot) noexcept
{
    return mapHasSwell (preset) && CymbalVelocityMap::swellIndex (slot) >= 0 && rowPlays (preset, slot);
}

namespace velocitymap
{
// A curve as saved ("1:1 48:70 127:127"; x whole, y as written by std::to_chars's shortest form), and back.
// parseCurve is lenient: what it can't read it drops, and the map's sanitise() tidies the rest.
std::string curveText (const std::vector<velmap::VelPoint>& pts);
std::vector<velmap::VelPoint> parseCurve (const std::string& text);

// A preset's map as one saved value ("strength_2=1:1 127:127;bell1=...;bell2=...;swell_1=...;pedal=...;foot=...;splash=..."),
// only the
// lanes that aren't standard; and back (a lane not named is standard). Empty for a standard map. A row's lane is named
// with its slot (strength_<slot>, swell_<slot>, slot 0 .. 5, as SlotTable.h's rows). Read too: the names before
// 2026-12-27, when one HIT STRENGTH and one EDGE SWELL served every row ("strength=", "swell="): each is given to
// every row it served (every row; BOW and BOW2), so a session saved then plays as it did.
std::string toText (const CymbalVelocityMap& map);
CymbalVelocityMap fromText (const std::string& text);
} // namespace velocitymap

} // namespace cymbalis
