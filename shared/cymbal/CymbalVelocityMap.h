#pragma once

// The cymbal VELOCITY MAP (docs/VELOCITY_MAP.md, "The cymbal map"): per preset, curves over the incoming
// velocity (and, on the hi-hat, the pedal CC), saved with the session, not host parameters. Built on the
// shared map's maths (shared/velmap: evalVelCurve, Range, sanitiseCurve), with the cymbal's own lanes:
//
//   HIT STRENGTH     the velocity the cymbal is struck with, before Velocity Sensitivity (the drums' lane).
//                    Standard: y = x.                                                  Every preset.
//   BELL 1, BELL 2   an offset to BLEND POSITION 1 for the BELL row (BELL 1) and the BELL2 row (BELL 2), each its
//                    own curve, in the knob's units (-1 .. 1; the sum stays 0 .. 1: BELL 1.0 .. BOW 0.5).
//                    Standard: flat at 0.                                              Presets with blend knobs,
//                                                                                      for each row they play.
//   EDGE SWELL       the share a bow hit hands to the edge (0 BOW .. 1 EDGE), x BLEND POSITION 2. Standard
//                    (not edited): the preset's tuned swell, as the engine plays it.  Presets with the swell.
//   PEDAL            the pedal CC (0 .. 127) -> the opening's CC. Standard: y = x.      14" HI HATS.
//
// A standard lane plays bit for bit as before the map existed: the instrument skips it.
//
// Part of the cymbal instrument layer (shared/cymbal, docs/INSTRUMENT.md): plain C++, no JUCE.

#include "../velmap/VelocityMap.h"
#include "SlotTable.h"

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

    std::vector<velmap::VelPoint> strength { { 1.0f, 1.0f }, { 127.0f, 127.0f } };
    std::vector<velmap::VelPoint> bell1 { { 1.0f, 0.0f }, { 127.0f, 0.0f } }; // the BELL row
    std::vector<velmap::VelPoint> bell2 { { 1.0f, 0.0f }, { 127.0f, 0.0f } }; // the BELL2 row
    bool swellEdited = false; // false: the tuned swell (the curve below is not used)
    std::vector<velmap::VelPoint> swell { { 1.0f, 0.0f }, { 127.0f, 0.0f } };
    std::vector<velmap::VelPoint> pedal { { 0.0f, 0.0f }, { 127.0f, 127.0f } };

    bool strengthIsStandard() const noexcept { return velmap::isIdentity (strength); }
    bool bell1IsFlat() const noexcept { return velmap::isFlat (bell1, 0.0f); }
    bool bell2IsFlat() const noexcept { return velmap::isFlat (bell2, 0.0f); }
    bool pedalIsStandard() const noexcept { return velmap::isIdentity (pedal); }
    bool isStandard() const noexcept { return strengthIsStandard() && bell1IsFlat() && bell2IsFlat() && ! swellEdited && pedalIsStandard(); }

    bool operator== (const CymbalVelocityMap& o) const noexcept
    {
        return strength == o.strength && bell1 == o.bell1 && bell2 == o.bell2 && swellEdited == o.swellEdited && (! swellEdited || swell == o.swell)
               && pedal == o.pedal;
    }
    bool operator!= (const CymbalVelocityMap& o) const noexcept { return ! (*this == o); }

    void sanitise()
    {
        velmap::sanitiseCurve (strength, kStrengthRange, 1.0f, 127.0f);
        velmap::sanitiseCurve (bell1, kBellRange, 0.0f, 0.0f);
        velmap::sanitiseCurve (bell2, kBellRange, 0.0f, 0.0f);
        velmap::sanitiseCurve (swell, kSwellRange, 0.0f, 0.0f);
        velmap::sanitiseCurve (pedal, kPedalRange, 0.0f, 127.0f);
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

namespace velocitymap
{
// A curve as saved ("1:1 48:70 127:127"; x whole, y as written by std::to_chars's shortest form), and back.
// parseCurve is lenient: what it can't read it drops, and the map's sanitise() tidies the rest.
std::string curveText (const std::vector<velmap::VelPoint>& pts);
std::vector<velmap::VelPoint> parseCurve (const std::string& text);

// A preset's map as one saved value ("strength=1:1 127:127;bell1=...;bell2=...;swell=...;pedal=..."), only the lanes
// that aren't standard; and back (a lane not named is standard). Empty for a standard map.
std::string toText (const CymbalVelocityMap& map);
CymbalVelocityMap fromText (const std::string& text);
} // namespace velocitymap

} // namespace cymbalis
