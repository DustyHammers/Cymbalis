#pragma once

// TURK SHOULDER PROFILE (docs/TUNING.md; live-engine decision 52): 21" MEDIUM TURK RIDE's shoulder-minus-tip
// difference per band, measured from its recorded tip and shoulder takes (bow and bell), for the shoulder
// articulations of the other presets. Values as heard and approved (2026-12-30/31); computed once in the project
// session (STFT in the 22 bands, interpolated in log velocity to 1.0 for HARD and 0.3 for SOFT):
//   band gains: shoulder against tip energy over 0-0.5 s, both at the same total, smoothed 1/4 1/2 1/4, within +-12 dB;
//   onset delay: the shoulder's peak time minus the tip's (under 5 ms: 0; median of neighbouring bands);
//   onset speed: the tip's time to -20 dB over the shoulder's (x0.25 to x4, smoothed over neighbouring bands);
//   bands 0-3: delay 0 and speed x1. Attack gains 0 in both layers, attack time 80 ms (the onset delay carries the
//   shoulder's later onset, so the two do not count it twice).

#include "Tuning.h"

namespace cymbalis::tuning
{
struct TurkShoulderProfile
{
    const char* name;                                  // "bow" or "bell"
    std::array<double, kExcitationBands> bandDb;       // band gains, lowest band first
    std::array<double, kExcitationBands> delayMs;      // onset delay, HARD layer
    std::array<double, kExcitationBands> delayMsSoft;  // onset delay, SOFT layer
    std::array<double, kExcitationBands> speed;        // onset speed, HARD layer
    std::array<double, kExcitationBands> speedSoft;    // onset speed, SOFT layer
    double attackMs;                                   // attack time (attack gains 0 in both layers)
};
// 21" MEDIUM TURK RIDE bow_shoulder relative to bow.
inline constexpr TurkShoulderProfile kTurkShoulderBow {
    "bow",
    {
        -6.1072, -2.2902, -0.4576, -0.1859, 1.0010, 1.0009, 0.7218, -0.5062, -2.8042, -1.3590, 1.6279,
        1.5184, 1.7263, 3.3306, 3.5512, 3.2488, 2.7033, 0.6218, -0.9854, -1.1021, -2.5294, -5.1526,
    },
    {
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 10.0000, 35.0000, 10.0000,
        0.0000, 0.0000, 30.0000, 30.0000, 20.0000, 20.0000, 0.0000, 0.0000, 0.0000, 0.0000, 5.0000,
    },
    {
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 45.0000, 45.0000, 6.0000, 6.0000, 6.0000,
        0.0000, 0.0000, 15.0000, 15.0000, 9.0000, 9.0000, 8.0000, 0.0000, 0.0000, 0.0000, 0.0000,
    },
    {
        1.0000, 1.0000, 1.0000, 1.0000, 0.8200, 1.3000, 1.6600, 1.4300, 1.0100, 1.1500, 1.4900,
        1.3200, 1.0200, 0.9500, 0.7700, 0.5500, 0.4300, 0.3900, 0.4900, 0.7100, 0.7700, 0.7100,
    },
    {
        1.0000, 1.0000, 1.0000, 1.0000, 0.4600, 0.7300, 1.1900, 1.5500, 1.7200, 1.2900, 0.9700,
        0.8300, 0.7200, 0.7700, 0.8200, 0.8000, 0.8500, 0.8700, 0.8600, 0.9200, 1.0000, 1.0400,
    },
    80.0,
};
// 21" MEDIUM TURK RIDE bell_shoulder relative to bell.
inline constexpr TurkShoulderProfile kTurkShoulderBell {
    "bell",
    {
        -7.2222, -2.7083, 0.2683, 1.2828, 1.7608, 1.6269, 1.1627, -0.9689, -2.4254, 0.4027, 4.0770,
        4.3187, 2.7118, 2.1071, 2.8141, 2.7144, 2.8664, 1.8941, -0.6705, -2.0184, -3.0148, -3.8250,
    },
    {
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000,
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 5.0000,
    },
    {
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000,
        0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000, 0.0000,
    },
    {
        1.0000, 1.0000, 1.0000, 1.0000, 1.0100, 1.1800, 1.7600, 1.6900, 0.9000, 0.4300, 0.3900,
        0.5700, 0.4700, 0.2900, 0.2900, 0.5200, 0.8800, 0.8800, 0.8300, 0.9200, 0.9400, 0.9000,
    },
    {
        1.0000, 1.0000, 1.0000, 1.0000, 1.9200, 1.0800, 0.8700, 1.0800, 1.5400, 1.3800, 0.9500,
        0.9100, 0.5900, 0.3000, 0.3500, 0.7600, 1.2700, 1.1800, 0.9700, 0.9800, 1.0800, 1.0700,
    },
    80.0,
};
} // namespace cymbalis::tuning
