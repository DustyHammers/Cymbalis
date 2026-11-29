// cymbalis_brightness — brightness vs velocity (docs/TUNING.md; docs/PORT_MAP.md, live-engine
// decision 26). Checks brightnessGainLn, the gain per mode both of FastEngine's strike paths use:
//   - below velocity 0.3, no mode's gain is above its gain at the 0.3 tilt: g_i(v) <= t(0.3) L_i,
//     against the gain brightnessGainLn gives at 0.3 (exactly) and against t(0.3) L_i computed
//     here (to 1e-9 dB), and a softer strike never raises a mode (g_i non-increasing as v falls);
//   - at 0.3 and above, the gain is the old law's exactly: (brightnessTiltDb ln 10 / (20 ln 2)) ln(f / 1 kHz),
//     bit for bit, and a strike without a tilt gets none (false, as brightnessTiltDb 0).
// Brightness from -6 to +6 dB per octave in steps of 0.5; velocities from 1e-4 to 0.3 (240,
// log-spaced, both ends included) and from 0.3 to 1.0 (60); frequencies the 22 band centres and
// 2000 log-spaced from 16 Hz to 20 kHz. Exits 1 if a check fails.
#include "Tuning.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

using cymbalis::ArticulationTuning;

int main()
{
    std::vector<double> freqs;
    for (int j = 0; j < cymbalis::kExcitationBands; ++j)
        freqs.push_back(std::sqrt(cymbalis::excitationBandEdge(j) * cymbalis::excitationBandEdge(j + 1)));
    const int nGrid = 2000;
    for (int k = 0; k < nGrid; ++k)
        freqs.push_back(16.0 * std::pow(20000.0 / 16.0, double(k) / double(nGrid - 1)));
    const int n = int(freqs.size());
    std::vector<double> lnF(static_cast<size_t>(n)), l2(static_cast<size_t>(n));
    for (int i = 0; i < n; ++i)
    {
        lnF[size_t(i)] = std::log(freqs[size_t(i)] / 1000.0);
        l2[size_t(i)] = std::log2(freqs[size_t(i)] / 1000.0);
    }

    std::vector<double> soft;
    const int nSoft = 240;
    for (int k = 0; k < nSoft; ++k)
        soft.push_back(1e-4 * std::pow(0.3 / 1e-4, double(k) / double(nSoft - 1)));
    soft.back() = 0.3;
    soft.front() = 1e-4;
    std::vector<double> loud;
    const int nLoud = 60;
    for (int k = 0; k < nLoud; ++k)
        loud.push_back(0.3 * std::pow(1.0 / 0.3, double(k) / double(nLoud - 1)));
    loud.front() = 0.3;
    loud.back() = 1.0;

    constexpr double lnToDb = 8.685889638065035; // 20 / ln 10
    constexpr double dbOctToLn = 0.16609640474436813;
    long cases = 0, failures = 0;
    double worstOverBase = -1e300, worstOverFormula = -1e300, worstRise = -1e300, deepestCut = 0.0;
    std::vector<double> g(static_cast<size_t>(n)), g03(static_cast<size_t>(n)), prev(static_cast<size_t>(n));
    for (int step = -12; step <= 12; ++step)
    {
        ArticulationTuning a;
        a.brightnessDbOct = 0.5 * step;
        const bool has03 = cymbalis::brightnessGainLn(a, 0.3, lnF.data(), n, g03.data());
        if (has03 != (a.brightnessDbOct != 0.0))
        {
            std::printf("FAILED: brightness %+.1f: a tilt at 0.3 %s\n", a.brightnessDbOct, has03 ? "where there is none" : "missing");
            ++failures;
        }
        // At 0.3 and above: the old law, bit for bit.
        for (double v : loud)
        {
            const double t = cymbalis::brightnessTiltDb(a, v);
            const bool has = cymbalis::brightnessGainLn(a, v, lnF.data(), n, g.data());
            ++cases;
            if (has != (t != 0.0))
            {
                std::printf("FAILED: brightness %+.1f, v %.4f: tilt %s\n", a.brightnessDbOct, v, has ? "where the old law has none" : "missing");
                ++failures;
                continue;
            }
            if (! has)
                continue;
            const double tiltExp = t * dbOctToLn;
            for (int i = 0; i < n; ++i)
                if (g[size_t(i)] != tiltExp * lnF[size_t(i)])
                {
                    std::printf("FAILED: brightness %+.1f, v %.4f, %.1f Hz: %.17g, the old law %.17g\n", a.brightnessDbOct, v,
                                freqs[size_t(i)], g[size_t(i)], tiltExp * lnF[size_t(i)]);
                    ++failures;
                    break;
                }
        }
        if (! has03)
            continue;
        // Below 0.3: never above the 0.3 gain, and never rising as the velocity falls.
        for (int i = 0; i < n; ++i)
            prev[size_t(i)] = g03[size_t(i)];
        for (int k = nSoft - 1; k >= 0; --k)
        {
            const double v = soft[size_t(k)];
            const bool has = cymbalis::brightnessGainLn(a, v, lnF.data(), n, g.data());
            ++cases;
            if (! has)
            {
                std::printf("FAILED: brightness %+.1f, v %.6f: no tilt\n", a.brightnessDbOct, v);
                ++failures;
                continue;
            }
            bool bad = false;
            for (int i = 0; i < n; ++i)
            {
                const double gi = g[size_t(i)], base = g03[size_t(i)];
                const double formulaDb = a.brightnessDbOct * l2[size_t(i)]; // t(0.3) L_i
                worstOverBase = std::max(worstOverBase, (gi - base) * lnToDb);
                worstOverFormula = std::max(worstOverFormula, gi * lnToDb - formulaDb);
                worstRise = std::max(worstRise, (gi - prev[size_t(i)]) * lnToDb);
                deepestCut = std::min(deepestCut, (gi - base) * lnToDb);
                if (gi > base || gi * lnToDb > formulaDb + 1e-9 || gi > prev[size_t(i)])
                    bad = true;
                prev[size_t(i)] = gi;
            }
            if (bad)
            {
                std::printf("FAILED: brightness %+.1f, v %.6f: a mode above its 0.3 gain or rising as the velocity falls\n", a.brightnessDbOct, v);
                ++failures;
            }
        }
    }
    std::printf("Brightness vs velocity (brightnessGainLn): brightness -6 to +6 dB/oct in 0.5 steps, %d velocities below 0.3 and %d from 0.3 to 1.0, "
                "%d frequencies (22 band centres, 16 Hz-20 kHz)\n",
                nSoft, nLoud, n);
    std::printf("  at 0.3 and above: the old law bit for bit\n");
    std::printf("  below 0.3: largest gain above the 0.3 gain %+.3g dB (against t(0.3) L_i: %+.3g dB); largest rise as the velocity falls %+.3g dB; deepest extra cut %.1f dB\n",
                worstOverBase, worstOverFormula, worstRise, deepestCut);
    std::printf("%ld cases: %s\n", cases, failures == 0 ? "all passed" : "a case FAILED");
    return failures == 0 ? 0 : 1;
}
