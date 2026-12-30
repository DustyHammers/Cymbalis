# The velocity map (`shared/velmap`)

`shared/velmap/VelocityMap.h` holds the VELOCITY MAP's maths: the curves, their tidy-up and their tests. The drums (Modalis) and the cymbals (Cymbalis, step 2 below) share it.

- **Header only.** Plain C++17, no JUCE, `namespace velmap`.
- **Building.** The CMake target is the INTERFACE library `velmap` (the folder is its include directory, `cxx_std_17`). The root `CMakeLists.txt` adds it beside `shared/dhpool`, so it builds with `CYMBALIS_BUILD_PLUGIN=OFF` and fetches nothing.
- **Nothing uses it yet** (2026-12-17). Cymbalis doesn't include it, and Modalis keeps its own `plugin/VelocityMap.h` until its switch (section 7). No sound, UI, parameter or session changes.

## 1. Why it lives in Cymbalis

Modalis's drums have had a velocity map since 2026-12-06. The cymbals get one of their own (the design of 2026-12-17), with lanes the drums don't have.

- **One copy of the code.** The two maps use the same curves, the same tidy-up and the same tests, so the code lives once, where the drums' and the cymbals' maps can't drift apart.
- **Shared the usual way.** It lives in Cymbalis's shared folder, which Modalis already takes from the Cymbalis submodule (as it takes `shared/dhpool` and `shared/cymbal`).
- **Moved bit for bit.** The maths is Modalis's code (Modalis `main` `8b988e5`), with the same order of operations, so it gives the same bits. Each curve's ranges became settings, because the cymbal lanes need other ranges than the drums' two curves.

## 2. A curve

A curve is a list of `VelPoint`s (x, y) over the incoming value (a velocity, or for the PEDAL lane the pedal CC).

- **Its points.** Tidied, a curve is sorted by x, whole numbers, one point per x, with a point at each end of its x range. The end points move up and down only; the points in between are freely added and removed.
- **`evalVelCurve (pts, x)`.** The curve at x: a monotone cubic through the points (Fritsch–Carlson), so a curve never overshoots past a point. Each segment is a cubic Hermite.
  - **The tangents.** At the two ends, the end segment's slope. Between, flat (0) at a turn, that is where the two neighbouring slopes differ in sign or one of them is 0. Otherwise, the harmonic mean of the two slopes.
  - **Outside the points:** at or below the first point, its y; at or above the last, its y.
  - **Fewer than two points:** an empty curve gives 0, and a single point gives its y.
- **`sameValue (a, b)`.** Exactly equal, written without `==` so `-Wfloat-equal` doesn't complain. `VelPoint::operator==` and the tests below use it.

## 3. Ranges, the tidy-up, the tests

- **`Range { xLo, xHi, yLo, yHi }`.** A curve's settings: its x ends and its y limits.
  - A velocity curve's x runs 1 to 127. The hi-hat's PEDAL lane (step 2) runs over the pedal CC, 0 to 127: `(0, 127, 0, 127)`.
  - **Named ranges, for the drums' two curves:**
    - `kStrengthRange`: (1, 127, 1, 127);
    - `kStrikeRange`: (1, 127, −0.95, 0.95).
- **`sanitiseCurve (pts, range, endY0, endY1)`.** The tidy-up, Modalis's rules with its fixed 1 and 127 and its y limits taken from the range:
  - x is rounded to a whole number, then clamped to xLo..xHi;
  - y is clamped to yLo..yHi, and a y that is not finite becomes 0 (section 6);
  - the points are sorted by x with a stable sort, and of two points at one x the first is kept;
  - a missing end is added with its neighbour's y. When the curve is empty, the point at xLo gets `endY0`, and when only one point is left, the point at xHi gets `endY1`.
- **`isIdentity (pts)`:** y equals x at every point (the strength curve's standard).
- **`isFlat (pts, value)`:** y equals value at every point (the strike curve's standard, 0).
- **`sanitiseThreshold (from, lo = 1, hi = 127)`.** Modalis's rule for its rim-shot threshold: 0 or below gives 0 (off); any other value is clamped to lo..hi.

## 4. The drums' map: `VelocityMap`

`velmap::VelocityMap` has the same API and results as Modalis's `tympanis::VelocityMap`, so that Modalis can take it in place of its own and change nothing else.

- **The members and their defaults:**
  - `strength` {1:1, 127:127}: the velocity the drum is struck with, before Velocity Sensitivity. The standard is y = x.
  - `strike` {1:0, 127:0}: an offset round the Strike Position knob. The standard is 0 everywhere.
  - `rimFrom` 0: from this velocity up, a head note plays the rim shot; 0 is off.
- **`kStrikeMax`:** 0.95.
- **The tests:** `strengthIsStandard` (`isIdentity`), `strikeIsFlat` (`isFlat` at 0), `isStandard`, `operator==`.
- **`sanitise`:**
  - `sanitiseCurve (strength, kStrengthRange, 1, 127)`;
  - `sanitiseCurve (strike, kStrikeRange, 0, 0)`;
  - `rimFrom = sanitiseThreshold (rimFrom)`.
- **The drums' map stays the drums'.** The rim-shot threshold and the strike offset are theirs. The cymbal map doesn't reuse `VelocityMap`: its lanes are built on `evalVelCurve`, `Range` and `sanitiseCurve` with ranges of their own, and it has no threshold.
- **What stays in Modalis.** Its per-velocity tables, its strike code and its session format (the `VelocityMaps` element) are Modalis's own code. None of it is here.

## 5. The test

`velmap_test` (`shared/velmap/test/velmap_test.cpp`) builds with the option `VELMAP_TESTS` (ON by default), with `-O2 -fno-fast-math -Wall -Wextra` and `-msse4.1` on the x86_64 slice, as `cymbalis_instrument_test`.

- **In CI.** CI builds and runs it on every run, in the "Instrument layer without JUCE" step right after `cymbalis_instrument_test`, and prints its output to the log and the job summary. A failed check fails the job (`docs/BUILDS.md`).
- **What it compares against.** `test/modalis_VelocityMap_8b988e5.h` is Modalis's `plugin/VelocityMap.h` at Modalis `main` `8b988e5`, `namespace tympanis` kept. One line is added at the top. One word in its first comment differs: the owner's name reads "the owner". The code is byte for byte; the original file's MD5 is `0fb31fba72f64d5bb5966f79cad4e059`. Never edit it.
- **How it runs.** It uses one fixed seed and its own random numbers (splitmix64), so every compiler and standard library makes the same maps. It runs in memory and takes about a quarter of a second. It prints a line per check and exits 1 on a failure.

The checks against Modalis compare float bits, not values:

1. **Curves.** `evalVelCurve` on 10,000 maps' strength and strike curves (20,000 curves). Each has 2 to 16 points and was tidied by Modalis's `sanitise`.
   - **The kinds:** random; rising; the drums' standard curves; flat; steep steps between neighbouring velocities; turns; at the range's limits; untidy points tidied.
   - **Where:** each curve at every x from 0 to 128 in steps of 0.25, and at 100 random x: 12,260,000 values.
   - **Also:** empty and one-point curves, 40,000 values.
2. **Sanitise.** 10,000 untidy maps, tidied by both, then compared point by point (x and y bits) and `rimFrom`.
   - **The curves include:** empty curves; single points, at 1 and at 127 among them; unsorted points and duplicate x; x below 1 and above 127; fractional x that round onto one another (halves included).
   - **The y values include:** NaN, both infinities, finite and out of range, −0, and one ulp off a limit.
   - **`rimFrom`:** −5, 0, 1, 64, 127, 300 and others, the int limits among them.
   - **Coverage:** the test counts each kind among the maps it made, and fails if any is missing.
3. **The tests.** `strengthIsStandard`, `strikeIsFlat`, `isStandard` and `operator==`:
   - on every map of check 2, untidy and tidied, 40,000 cases in all;
   - on a copy of each with one point nudged by one ulp, in x or y;
   - on the defaults, `kStrikeMax` and the named ranges.

The new behaviours are checked by value, not against Modalis:

4. **The ranges are settings.**
   - **PEDAL (0, 127, 0, 127):** a point at x 0 is kept, and the ends are added at 0 and 127 with their neighbours' y. Its standard curve (empty, tidied) is 0:127 127:0 since 2026-12-28 (CC 127 closed, as hi-hat controller pedals send it; 0:0 127:127 until then, `isIdentity`): `CymbalVelocityMap::pedalIsStandard` holds for y = 127 − x, and it plays CC 0 open to CC 127 closed straight, within 0.001.
   - **The strength range** moves the same point at x 0 to x 1.
   - **A share range (1, 127, 0, 1)** clamps y to 0..1.
   - **A threshold** with a range of its own.

**What bit for bit covers.** The same code, in the same order of operations, gives the same bits under the same compiler and flags. The test builds both copies in one program, so a change to the shared header's arithmetic or rules shows. A local mutation run on 2026-12-17 (not kept) confirmed it: each of these made the test fail:

- a plain sort in place of the stable one;
- a different end value;
- NaN to the lower limit;
- `<` for `<=` at a turn;
- the Hermite terms reordered;
- a tolerance in `isIdentity`;
- a threshold of 0 kept;
- a strike limit one ulp off.

## 6. Known behaviour, kept as Modalis has it (2026-12-17)

The tidy-up keeps all of Modalis's rules, including these. Step 2 should know them.

- **A non-finite y becomes 0 in every curve, even where 0 is outside the curve's range.**
  - It is the same for NaN, +infinity and −infinity: +infinity gives 0, not the top of the range.
  - For a strength curve (1..127), the point lands at 0, below its own range. Modalis's tables clamp the strength to 1..127 afterwards, so nothing plays wrong.
  - A cymbal lane whose range leaves out 0 should clamp what it reads, or treat 0 as meaning something.
- **`sameValue` counts NaN as equal to anything.** So an untidied curve with a NaN y passes `isIdentity` and `isFlat`. A tidied curve has no NaN y.
- **A NaN x is not tidied.**
  - **How it can arrive.** JUCE's `getFloatValue` reads "nan" as NaN, so a damaged session whose curve holds "nan:5" gives a NaN x.
  - **What the tidy-up does.** The clamp leaves a NaN x as it is, and the sort has no order for NaN. Then `sameValue` lets the NaN point stand for both ends and swallow the points after it.
  - **The result.** In a scratch run of Modalis's copy, a strength curve "nan:5 64:80" came out as the single point nan:5, so the drum played at velocity 5 for every note.
  - **Not tested.** The test leaves NaN x out: the sort is undefined for it. Modalis's own sessions never write one unless they read one.

## 7. What comes next

The order comes from the design of 2026-12-17.

1. **This step:** the shared header and its test (`claude/velocity-map-shared`).
2. **Cymbalis, the cymbal map.** Built on branch `claude/velocity-map-cymbals` (2026-12-17; section 8).
   - **The lanes,** in the instrument layer at the marked place in `CymbalInstrument::strikeRow` (`docs/INSTRUMENT.md` section 6):
     - HIT STRENGTH, for every cymbal;
     - BELL 1 and BELL 2 (the owner, 2026-12-17: two lanes, one per bell row, in place of BELL 2 POSITION);
     - EDGE SWELL, the share handed to the edge;
     - PEDAL, on the hi-hat's pedal CC.
   - **What they carry:** their per-velocity tables, their session state, the swell's share into the engine, and the pedal curve.
   - **The window,** in the shared cymbal page.
   - **Its button,** VELOCITY MAP  >, in Cymbalis's left column under the CYMBAL box and its spec line (2026-12-17): at the box's bottom + 91 (y 524), as Modalis's TUNING  > sits under its drum page's spec rows.
   - **Bit for bit:** every standard map plays as before.
   - **Built on** `evalVelCurve`, `Range` and `sanitiseCurve`.
3. **Modalis, its switch at a pin move.**
   - It adds `third_party/cymbalis/shared/velmap` and includes `VelocityMap.h` from there.
   - It replaces `tympanis::VelocityMap`, `VelPoint` and `evalVelCurve` with `velmap::`, and deletes its own copy.
   - Its sessions stay as they are (the `VelocityMaps` format is Modalis's own code), and its host test must play every drum bit for bit as before.
   - Until then, Modalis needs no change at a pin move: it doesn't add `shared/velmap`.

## 8. The cymbal map

Per preset, session state (`velmap_<preset id>`, written only when the map isn't standard), not parameters. `shared/cymbal/CymbalVelocityMap.h` (the lanes, their ranges, which presets have which), `CymbalInstrument` (the tables and the strike), `shared/cymbal_ui/VelocityMapWindow.h` (the window, at the drum window's resolution with a tab per row; `docs/UI_SPEC.md` section 12).

**Per row since 2026-12-27** (the owner's choice from the project session's mockups `VELMAP_ROWS_*.png`: a cymbal's map is like a drum's, and every articulation has its own lanes): HIT STRENGTH is one curve per row (slot 0 .. 5), EDGE SWELL one per bow row (BOW, slot 1; BOW2, slot 4: `kSwellSlots`), the bell lanes as before (they are already the BELL and BELL2 rows'), PEDAL the hats' own. Until then the map had one HIT STRENGTH for every row and one EDGE SWELL for both bow rows.

| Lane | Range (`velmap::Range`) | What it moves | Standard | Presets |
|---|---|---|---|---|
| HIT STRENGTH (per row) | 1 .. 127 → 1 .. 127 | the velocity the row is struck with, before VELOCITY SENSITIVITY (the drums' lane) | y = x | every row of every one |
| BELL 1 | 1 .. 127 → −1 .. 1 | an offset to BLEND POSITION 1 for the BELL row (the sum kept 0 .. 1: BELL 1.0 .. BOW 0.5) | flat at 0 | blend knobs and a BELL row (`mapHasBell1`) |
| BELL 2 | 1 .. 127 → −1 .. 1 | the same for the BELL2 row | flat at 0 | blend knobs and a BELL2 row (`mapHasBell2`) |
| EDGE SWELL (per bow row) | 1 .. 127 → 0 .. 1 | the share the row's hit hands to the edge, × BLEND POSITION 2 | not edited: the row's tuned swell | the swell's presets, BOW and BOW2 where they play (`mapHasSwell (preset, slot)`) |
| PEDAL | 0 .. 127 → 0 .. 127 | the pedal CC (127 closed) → the opening's CC (0 closed) | y = 127 − x (since 2026-12-28; y = x before) | the hi-hats |
| FOOT (since 2026-12-30) | 1 .. 127 → 1 .. 127 | the pedal's FOOT velocity (how fast it closes, × 127) → the velocity the FOOT is struck with | y = x | the hi-hats |
| SPLASH (since 2026-12-30) | 1 .. 127 → 1 .. 127 | the same FOOT velocity → the velocity its splash is struck with (the splash took the FOOT's velocity until then) | y = x | the hi-hats |

- **Where it acts** (`CymbalInstrument::strikeRow`): the lanes are read at the incoming velocity's whole value (1 .. 127). The struck row's HIT STRENGTH first, then VELOCITY SENSITIVITY on its result (vf + s (v − vf)), as the drums'. BELL 1 and BELL 2 move their row's position before the strike. A bow row's edited EDGE SWELL gives the engine the share itself (`FastEngine::strikeShare`; the hand-over's times, level and edge cap stay the articulation's), the knob scaling it; at a share of 0 the strike plays without the swell. PEDAL: every pedal value through the curve (`setPedal`, and the pedal a new cymbal takes).
- **FOOT and SPLASH** (live-engine decision 50): the engine works out a FOOT's velocity itself, from the pedal, so it reads these two: each preset's tables (`PedalStrengthTables` in `plugin/dsp/FastEngine.h`, in the instrument's `MapTables`) are handed to the hats' engine when it is built (`FastEngine::setPedalStrength`); at a FOOT it takes the lane's value at its velocity × 127, linearly between whole velocities. VELOCITY SENSITIVITY does not act on them (it never acted on the pedal).
- **Bit for bit:** a standard lane is skipped, so a standard map plays exactly as before the map; a session with standard maps saves nothing new.
- **Threads:** the window sets a map on the message thread (`setVelocityMap`: tidied, then per-velocity tables of atomics, per preset); the audio thread reads one value per lane per strike, lock-free.
- **The standard EDGE SWELL as drawn:** the chosen bow row's tuned amount and from velocity (`standardSwell (preset, slot)`: the bake's, then the TUNING page's), through that row's HIT STRENGTH and VELOCITY SENSITIVITY, before HIT VARIATION. Each bow row's lane is edited on its own; the other keeps its tuned swell.
- **The saved text:** `strength_<slot>=` for each row whose HIT STRENGTH isn't standard, `swell_<slot>=` (1 or 4) for each edited EDGE SWELL, `bell1=`, `bell2=`, `pedal=` as before, and since 2026-12-30 `foot=` and `splash=`. A map saved before 2026-12-27 (`strength=`, `swell=`) reads back with its HIT STRENGTH on every row and its EDGE SWELL on both bow rows, so it plays as it did.
- **The hits** carry their incoming velocity and the share they handed over (`HitEvent::velocityIn`, `share`) for the window's light.
- **VELOCITY SENSITIVITY in the window** (since 2026-12-19, the owner's choice from the project session's mockups): the host parameter, read through the page model (`knobParameter (KnobId::velocitySensitivity)`), is a slider row under the lanes in Modalis's TUNING row style, so the map and the sensitivity it acts with are set in one place; the cymbal page has no Velocity Sensitivity knob since then. The plots are centred in the window, RESET is small at HIT STRENGTH's title and the axis names are gone (`docs/UI_SPEC.md` section 12).
- **For Modalis:** the instrument layer plays the map for each kit cymbal as for Cymbalis's one, and saves it with its session functions (`velmap_` values). The page model's map methods are not pure (`velocityMap`, `setVelocityMap`, `standardSwell`, and since 2026-12-27 `rowStandardSwell (slot)`, which defaults to `standardSwell ()`, the BOW row's): until Modalis implements them and hosts `VelocityMapWindow` on its CYMBAL tab (its drum window's place, 420, 104, 740 × 636), its kit cymbals keep standard maps. The new `CymbalPage::setCymbalCovered` and the `HitEvent` fields are additions; nothing it uses changes.

