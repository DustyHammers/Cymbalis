# Tuning by ear: the TUNING page

Kris tunes each cymbal by ear on Cymbalis's TUNING page, saves the settings as a tuning file (JSON), and brings the file to the project session. There, `tools/apply_tuning.py` writes it into the preset's bake in `resources/presets/`, and the plugin plays the tuned values from the bake. This document is the approved spec, 2026-10-16. The tuning adds no host parameters; the plugin parameters (`docs/UI_SPEC.md` section 9) stay as they are.

## One plugin, with the tuning code

Cymbalis (plugin code `Cymb`, bundle ID `com.dhammers.cymbalis`) has the TUNING page (its tab in the editor's left column), live tuning values, tuning files and tuning in its session state. The CMake option `CYMBALIS_WITH_TUNING` (ON by default) builds this tuning code in; the code tests the macro `CYMBALIS_TUNING`. `-DCYMBALIS_WITH_TUNING=OFF` builds a lean Cymbalis under the same identity, with no TUNING page (no tabs: its editor shows the CYMBAL page), no live values, no tuning files and no tuning in its session state. Both read a bake's `tuning` block when they load the bake (below), so both play what was tuned. CI builds only the full plugin (`docs/BUILDS.md`).

Cymbalis Tuning (plugin code `CymT`), the separate tuning build of earlier versions, is no longer built. Its tuning files load in Cymbalis (**LOAD...**).

## The TUNING page

The editor has two pages, **CYMBAL** and **TUNING**, chosen by the two tabs in its left column, under the subtitle (`docs/UI_SPEC.md` sections 3 and 6); the pointer is a pointing hand over them. Click **TUNING** to show the tuning panel in the editor, and **CYMBAL** to go back to the cymbal. Both pages keep the background with its title and subtitle, the tabs, the CYMBAL label and box, the MIDI CHANNEL label and box and the DHammers logo; the CYMBAL page has everything else (the cymbal, the rows, the knobs and, on 14" HI HATS, the pedal), and the TUNING page hides those and shows the panel instead. The preset can be changed on the TUNING page too, with the CYMBAL box: the panel then shows the new preset's values. A lean build (above) has no tabs and shows only the CYMBAL page.

- **Where:** the panel fills the page area, from x 460 to 1500 and y 100 to 1000 in the editor's design units (1040 × 900), clear of the subtitle.
- **Text size:** the panel keeps the size it had in the window: it is not scaled with the editor, but laid out and drawn at one pixel per pixel in the page area's rectangle on screen (Kris chose this from the project session's mockups, 2026-11-24). At 1536 × 1024 that rectangle is 1040 × 900 pixels, at the opening size 1104 × 736 about 748 × 647, at the smallest size, 960 × 640, about 650 × 563. The list scrolls, and its layout follows the rectangle's width, as the window's did when it was resized. On a Retina display JUCE draws it at the display's scale, so it is sharp.
- **The open page** is kept while the plugin instance lives (a new editor opens on it) and saved in the session as `editorPage` (0 CYMBAL, 1 TUNING). A session without it opens on CYMBAL; a lean build ignores it.
- **The hidden page rests:** while the TUNING page shows, the wireframe cymbal is not drawn and its OpenGL context does not render; hits keep being taken from the processor, so its queue never fills, but they are not drawn, and back on the CYMBAL page the cymbal shows as it is then (the hits it missed are not replayed); the rows' lights follow the same rule. While the CYMBAL page shows, the panel's timer (its meters and refresh) stops; back on the TUNING page it shows the current preset (rebuilt if it changed), its values and its meters at once. The meters update 30 times a second; their text is made only when the readings have changed.
- **The panel** is made the first time the TUNING page opens and kept until the editor closes. Every value, the hand-over to the engine, tuning files and the session's tuning work as they did in the window.

Until 2026-11-24 (approved by Kris that day, from the project session's mockups) the panel was a separate **Tuning window**: a click on the CYMBALIS title, at the editor's top left (within 6 units of its letters), opened it and a second click closed it. It was attached to the editor's window (on macOS a child window of it, in front of the editor and the host's windows, on the editor's Space, hidden while the host was in the background; elsewhere kept on top), opened 860 pixels wide below the MIDI CHANNEL box, right-aligned with it, and its close button hid it. Until 2026-11-20 the **TUNING** box under the CYMBAL box opened it (and Cmd-click on the logo opened it too).

The panel has two parts, one below the other, each under a filled title band with a bronze rule (on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE, the SIZZLE CHAIN group comes first, above them: "Sizzle chain" below; on 20" 13" 9" PRIMAL STACK's CHINA and HATS pieces, the JINGLES group: "Jingles" below):

- **ARTICULATIONS** ("affects only this articulation"): each articulation's level and velocity curve, and the band rows (excitation gain, onset delay and speed) of the articulation chosen in its **Articulation** box. A value here changes only the strikes of that articulation.
- **WHOLE CYMBAL** ("affects every articulation"): the values of the preset as a whole, by group. Some of them act only on strikes of some articulations, such as the edge wander (edge strikes) or the build-up weights (strikes at one place). Their labels name those articulations, for example "Bow brightness vs velocity (tau_ref): BOW, CENTER, BOW_SHOULDER, CENTER_SHOULDER, RIM" on 20" THIN FLAT RIDE.

The panel uses plain JUCE controls in the editor's palette and font:

- Each value is a slider with a numeric box. Type a number into the box to enter it exactly.
- The mouse wheel and trackpad scrolling change no value. Over a slider or a numeric box, the band sliders included, they scroll the panel's list instead. A value changes only by a click and drag, a typed number or a button (reset, FLAT, RESET ALL, LOAD...).
- The arrow button at the right of a row resets that value to the baked one.
- A changed value has a bronze bar at the left of its row.
- **MODIFIED** next to the preset name means some value differs from the bake.
- **RESET ALL** returns every value of the preset to the bake.

Everything acts on the current preset; choosing another preset in the CYMBAL box shows its values. Each preset keeps its own tuning while you switch.

On a preset made of parts (20" 13" 9" PRIMAL STACK, 9" 6" CHIME STACK and 10" 7" CHIME STACK) the page shows one piece at a time, with WHOLE CHINA (HATS, CHIME; WHOLE 9" CHIME and so on for the chime stacks) in place of WHOLE CYMBAL: "Presets made of parts" below.

## The values

Changes apply live:
- **Per-strike values** take effect from the next strike.
- **Build-up (MF/LF) values** move the cymbal's scales from the next control point, through their 20 ms smoothing.
- **Wander depth and rate** change at the next control point, without a phase jump.
- **Output gain** is smoothed (20 ms).
- **Ring length per band** applies at the next control point. Every ringing strike decays at the new rates from there, without a step in level. An edge strike's band envelope keeps the factors it was struck with; the change reaches the envelope from the next strike ("Ring length" below).
- **Energy cascade** and **loud-band damping** values apply from the next control point; **re-hit damping** values from the next strike.
- **Ring length is the exception:** it rebuilds the engine through the preset-switch path. The cymbal stops (30 ms fade) and restarts, and the change applies when the slider is released.
- **DOUBLETS** applies from the next strike, but moving the first of a preset's DOUBLETS values above 0, or the last one back to 0, rebuilds the engine through the same path (the cymbal is built with its twin lanes, or without them): the cymbal stops (30 ms fade) and restarts. See "DOUBLETS" below.
- **PITCH** (a piece of a preset made of parts) rebuilds that piece's parts through the same path when the slider is released; the other pieces ring on. **NOISE LEVEL** applies from the next strike. See "Presets made of parts" below.

The values travel to the audio thread without locks or allocation.

### Per articulation

One set per bake entry: 20" MEDIUM NOVA RIDE `bell_shoulder`, `bow_tip`, `edge`, `bell_tip`, `bow_shoulder`; 20" THIN FLAT RIDE `bow`, `edge`, `center`, `bow_shoulder`, `center_shoulder`, `rim` (since 2026-12-05; below); 20" PAPER-THIN RIDE `bell`, `bow`, `edge`, `bell_shoulder`, `bow_shoulder`; 22" SWISH `bell`, `bow_tip`, `bow_shoulder`, `edge`, `bell_shoulder`; 22" RAVEN MEDIUM-THIN RIDE `bell`, `bow`, `edge`, `bell_shoulder`, `bow_shoulder`; 24" EXTRA PAPER-THIN RIDE `bell`, `bow`, `edge`, `bell_shoulder`, `bow_shoulder`; 16" THIN CRASH `bell`, `bow`, `edge`, `bell_shoulder`, `bow_shoulder`; 18" MEDIUM-THIN CRASH `bell`, `bow`, `edge`, `bell_shoulder`, `bow_shoulder`; 14" HI HATS `tip`, `edge`, `foot`, `splash`, `bell`, `bell_shoulder`, `bow_shoulder` (see "14" HI HATS" below). The articulation id is the entry's `articulation` key if it has one, else its overlay, else its name in lower case. Two entries of a bake may not share an id. Which rows and sticks play each articulation: `docs/UI_SPEC.md` section 8.

**Copies.** Some articulations are copies of another entry's data under their own id (`"articulation"`, `"copy_of"`, made by `tools/bake_preset.py`). Each is a full articulation with every per-articulation value of its own: level, velocity curve, band gains, onset shift and the re-hit damping weight. Each starts as an exact copy of its source, its level trim included, so untuned it plays exactly as its source. Changing a copy leaves its source alone, and the reverse.

| Preset | Articulation | Copy of | Played by |
|---|---|---|---|
| 20" THIN FLAT RIDE | `center` | `bow` (at the bell position) | CENTER, TIP (and CENTER2 until 2026-12-19) |
| 20" THIN FLAT RIDE | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 20" THIN FLAT RIDE | `center_shoulder` | `center` | CENTER, SHOULDER (and CENTER2 until 2026-12-19) |
| 20" PAPER-THIN RIDE | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 20" PAPER-THIN RIDE | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 22" SWISH | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 22" RAVEN MEDIUM-THIN RIDE | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 22" RAVEN MEDIUM-THIN RIDE | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 24" EXTRA PAPER-THIN RIDE | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 24" EXTRA PAPER-THIN RIDE | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 16" THIN CRASH | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 16" THIN CRASH | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 18" MEDIUM-THIN CRASH | `bell_shoulder` | `bell` | BELL and BELL2, SHOULDER |
| 18" MEDIUM-THIN CRASH | `bow_shoulder` | `bow` | BOW and BOW2, SHOULDER |
| 20" MEDIUM NOVA RIDE | `edge` | `bow_shoulder` (at the edge position, 0.0); since edge v2 (2026-11-27) it plays the edge captures' NPZ data | EDGE |

#### 14" HI HATS

(Since 2026-12-30 the plugin's hi-hats are 14" MEDIUM-THIN HI HATS and 14" MEDIUM TURK HI HATS, which have the same articulations, values and options; 14" HI HATS, 15" RAVEN HIHATS and 14" THIN DARK HI HATS were removed from it, `docs/PORT_MAP.md`, "Hi-hats removed", and their tuning files are refused like any file for a preset the plugin does not have.)

14" HI HATS has seven articulations (`docs/PORT_MAP.md`, "Hi-hat"): `tip` (the BOW rows with TIP), `edge` (the EDGE row, SHOULDER), `foot` (no row: the pedal closing plays it), `splash` (no row: the pedal reopening quickly after a FOOT plays it, since 2026-11-26; "14" HI HATS: the foot splash" below), and since 2026-11-29 `bell` (the BELL rows with TIP: the inferred bell), `bell_shoulder` (the BELL rows with SHOULDER, a copy of `bell`) and `bow_shoulder` (the BOW rows with SHOULDER, a copy of `tip`). Until 2026-11-29 the BOW row's stick was fixed on TIP and there were no bell rows. `tip`, `bell`, `bell_shoulder` and `bow_shoulder` strike on the TIP path: the same envelopes, knots, weights and openness rules; `bell` and `bell_shoulder` multiply each mode's coupling by the inferred bell's gains (`docs/PORT_MAP.md`, "Hi-hat", "The bell (inferred)"). Their strikes follow band envelopes interpolated from the hats' captures at the pedal's openness and the strike's velocity, so not every value acts on them:

- **Act, as on every preset:** level, the velocity curve (a level at velocities 0.6 and 0.3, on top of the captures' own velocity response), brightness vs velocity, the excitation band gains, the attack band gains and time, the onset delay and speed (each band's envelope read at (t − delay) × speed, as on an NPZ edge strike), and the stick click's gain, band, length and decay. FOOT and SPLASH have no click (gain 0); TIP's and EDGE's start at 0.1398 and 0.4189 (3 dB under the hit's first 3 ms), and BELL's and the shoulder copies' at TIP's values. SPLASH's values show and act as FOOT's do. BELL, BELL_SHOULDER and BOW_SHOULDER have every value TIP has, with the same ranges.
- **Hidden:** the stick click's bow, bell and edge weights (the hi-hat's strikes have no position on the cymbal; they stay 1).

TIP, EDGE, FOOT and SPLASH start with the same level trim, EDGE's, so TIP, FOOT and SPLASH keep their captured levels relative to EDGE; BELL starts 4.72 dB above TIP (closed, velocity 1.0), BELL_SHOULDER with BELL's trim and BOW_SHOULDER with TIP's. **TIP OPEN LEVEL, TIP OPEN TICK and TIP MODES** act on the four articulations on the TIP path, TIP, BELL, BELL_SHOULDER and BOW_SHOULDER (the TUNING page names them on those rows; "14" HI HATS: the open tip and the ring floor" and "14" HI HATS: the open-hat options" below). Since 2026-11-29 `bell_shoulder` and `bow_shoulder` have the NOVA SHOULDER PROFILE button (below); until then the hi-hat had none. A hi-hat tuning file saved before 2026-11-29 loads as before, with `bell`, `bell_shoulder` and `bow_shoulder` at their bake's values.

15" RAVEN HIHATS (2026-12-19; `docs/PORT_MAP.md`, "15" RAVEN HIHATS") has the same seven articulations and the same values and options as 14" HI HATS, in a tuning of its own (its bake is a delta of 14" HI HATS', `docs/BUILDS.md`, "Part deltas"): it starts with OUTPUT GAIN −11.94 dB, TIP OPEN TICK 5.25 dB, and ATTACK GAIN on `tip`, `edge`, `bell`, `bell_shoulder` and `bow_shoulder` (+4.5 dB over 1.8–9 kHz, the soft layer +2.25 dB, 25 ms); a tuning file for one of the two hi-hats never reaches the other. Since 2026-12-25 (a delta of 14" THIN DARK HI HATS' bake by the hats-voice rule, still with a tuning of its own: a tuning file for 15" RAVEN HIHATS never reaches 14" THIN DARK HI HATS, nor theirs it) it starts with 14" HI HATS' values (OUTPUT GAIN −11 dB, TIP OPEN TICK 4 dB, no ATTACK GAIN) and every stick click 6 dB softer (STICK CLICK gain 0.0699 on `tip`, `bell`, `bell_shoulder` and `bow_shoulder`, 0.20945 on `edge`).

14" THIN DARK HI HATS (2026-12-25; `docs/PORT_MAP.md`, "14" THIN DARK HI HATS") has the same seven articulations and the same values and options as 14" HI HATS, in a tuning of its own (its own full bake), with 14" HI HATS' starting values (OUTPUT GAIN −11 dB, the hi-hat values as baked); a tuning file for one hi-hat never reaches another.

14" MEDIUM-THIN HI HATS (2026-12-29; `docs/PORT_MAP.md`, "14" MEDIUM-THIN HI HATS") has the same seven articulations and the same values and options as 14" HI HATS, in a tuning of its own (its own full bake), with the other hats' starting values (OUTPUT GAIN −11 dB, the hi-hat values as baked, FOOT RE-ARM 30 %) but for its splash, SPLASH WINDOW 80 ms and SPLASH REOPEN 30 % since 2026-12-29 (the others 50 ms and 50 %; the owner: its splash was hard to trigger); a tuning file for one hi-hat never reaches another. Its FOOT plays knots of its own and its strikes ring up to 20 s (its bake's `max_ring_s`): no tuning value changes with them.

14" MEDIUM TURK HI HATS (2026-12-30; `docs/PORT_MAP.md`, "14" MEDIUM TURK HI HATS") has the same seven articulations and the same values and options as 14" HI HATS, in a tuning of its own (its own full bake), with the other hats' starting values (OUTPUT GAIN −11 dB, the hi-hat values as baked, SPLASH WINDOW 50 ms, SPLASH REOPEN 50 %, FOOT RE-ARM 30 %); a tuning file for one hi-hat never reaches another. As 14" HI HATS', its bake has no open TIP knots, so TIP OPEN LEVEL, TIP OPEN TICK and TIP MODES shape its open tip; its FOOT plays knots of its own and its strikes ring up to 20 s.

Nova Ride's `edge` replaced the base preset played at the edge (Nova had no edge captures). It is the one articulation that does not play as it did before: the EDGE row now sounds like the bow shoulder struck at the edge. A tuning file with `edge` values from before applies them to the new `edge`. Since 2026-11-27 it plays Kris's edge captures instead (edge v2, `docs/PORT_MAP.md`, "NOVA RIDE edge v2"), with the edge envelope values the other presets with NPZ edge data have; its velocity curve starts at −2 dB at 0.6 and 0.3.

#### 20" THIN FLAT RIDE's rim strike

`rim` (since 2026-12-05; approved by the owner from the project session's mockup `RIM_ui_mockup_tuning.png`; `docs/PORT_MAP.md`, "Rim strike") is the RIM row's articulation, an entry of its own with its own modes (live-engine decision 35). The page gives it everything an articulation has, with no new UI: level, the offsets at velocity 0.6 and 0.3, brightness vs velocity, DOUBLETS (its listed modes' twins ring at their parent's own time), the stick click (none to start with: the data has no tick), the band rows (excitation gain, attack gain and time, onset delay and speed, SOFT and HARD) and its weight under RE-HIT DAMPING. These are TUNING values, not host parameters.

- **Starting values.** Untuned, RIM plays its data file's strike. Its level trim is BOW's (−8.83 dB), its velocity curve the one its reference was made with, BOW's then (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458), stored as RIM's own (`tuning.articulations.rim`), so a later change to BOW's doesn't reach it. No band gains, attack gains or onset shifts.
- **Whole-cymbal values that act on RIM:** output gain; Bow brightness vs velocity (`tau_ref_ms`: its velocity law is BOW's; the label names RIM); ring length and ring length per band (they scale RIM's own ring times as they scale the bank's, also while it rings); HIT VARIATION with its POSITION SPREAD and VELOCITY SPREAD (as on any strike at 0.5: its position stays at 0.45 or above); stereo, the pan and width bands; the wander's depth and rate; the MF and LF build-up and their bow weights (it strikes at 0.5; the "Bow weight" labels name RIM); the energy cascade; the loud-band damping; the re-hit damping (with RIM's own weight); and the sizzle chain, for which RIM counts as the edge (EDGE DRIVE's weight and the edge's damping scale).
- **Whole-cymbal values that don't act on RIM:** the edge capture curve, the kept onset, the edge wander's depth and rate, EDGE VOICE FROM BOW and the edge envelope's window (the edge's own data); the MF and LF edge and bell weights, and the chain's BOW and BELL DRIVE (it counts as a bow strike for the build-up and as the edge for the chain); the hi-hat's values.
- **Tuning files.** `tools/apply_tuning.py` reads and writes `rim` like any articulation (its level into RIM's `level_trim`, its bands into RIM's slot keys, the rest into the tuning block). A 20" THIN FLAT RIDE file from before 2026-12-05, without `rim`, loads as before, with RIM at its bake's values.

#### NOVA SHOULDER PROFILE

Every shoulder articulation of every preset but 20" MEDIUM NOVA RIDE has a **NOVA SHOULDER PROFILE** button below its values: `bell_shoulder`, `bow_shoulder` and `center_shoulder` of 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH, and 14" HI HATS' `bell_shoulder` and `bow_shoulder` (since 2026-11-29; copies of its `bell` and `tip`, to be tuned with it). Most are copies of their tip. 22" SWISH's `bow_shoulder` is an overlay entry, not a copy, but not a shoulder capture either: its overlay (`presets/swish/articulations/bow_shoulder.json`) only sets `stick_gain` 0.0, and `bow_tip.json` only sets `stick_gain` 6.0, so 22" SWISH's BOW and BOW_SHOULDER entries differ only in the stick click and the level trim (+8.86 and +8.96 dB): its bow shoulder is the bow tip without the click, like the copies. It has the button too since 2026-10-31 (Kris), with the bow profile. 20" MEDIUM NOVA RIDE has none: its shoulders are the profiles' source. It sets that articulation's band gains, attack gains and attack time to Nova Ride's shoulder-minus-tip difference: the bow profile for `bow_shoulder` and `center_shoulder`, the bell profile for `bell_shoulder`. It is a starting point to tune from. The button only fills those values, which then work as any others (reset, FLAT, save).

The two profiles are data, computed once by `tools/shoulder_profile.py` from the Nova bake and stored in `shared/cymbal_tuning/ShoulderProfiles.h` (`--check` verifies the header). The profile values are fixed as approved: the way the profiles apply to the other presets' bell and bow shoulders sounds correct and must not change. They are kept even though 20" MEDIUM NOVA RIDE's BOW2 plays its own envelope data since 2026-11-28 (`docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2"); `plugin/tuning/ShoulderProfiles.h` is not regenerated. (`--check` has failed since edge v2, which changed NOVA's bands 4 and 5; the header stays as approved.) The band gains:

1. Each mode's coupling at velocity 0.9 for Nova's tip and shoulder articulation at its base position, as the engine computes it: `exc_norm` × velocity participation ^ `vel_gain_power` × position weight. The bow profile uses `bow_tip` and `bow_shoulder` at 0.5 (bow velocity tables), the bell profile `bell_tip` and `bell_shoulder` at 1.0 (bell velocity tables).
2. Per band, the energy: the sum of the squared couplings of its modes.
3. The shoulder's band energies are scaled so that both have the same total energy; per band, the ratio shoulder / tip in dB.
4. Bands with fewer than 5 Nova modes, or with no energy in either articulation, are set to 0 dB: bands 1–4 (112–283 Hz, 0–3 modes) for both, and bands 0 and 5 for the bell (Nova's bell strikes put no energy there).
5. Smoothed over neighbouring bands: weights 1/4, 1/2, 1/4, renormalised over the neighbours that step 4 did not zero.
6. Clamped to ±12 dB.

| Band (Hz) | 89 | 112 | 141 | 178 | 225 | 283 | 356 | 449 | 566 | 713 | 898 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| bow (dB) | −12.00 | 0 | 0 | 0 | 0 | +0.57 | +6.96 | +9.12 | +5.83 | +2.57 | +1.78 |
| bell (dB) | 0 | 0 | 0 | 0 | 0 | 0 | +1.07 | +2.96 | +2.19 | +0.42 | −0.66 |

| Band (Hz) | 1131 | 1426 | 1796 | 2263 | 2851 | 3592 | 4526 | 5702 | 7184 | 9051 | 11404 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| bow (dB) | +3.71 | +6.59 | +7.27 | +4.44 | +3.61 | +4.39 | +3.18 | +1.12 | −1.46 | −3.04 | −3.75 |
| bell (dB) | −0.02 | +4.56 | +7.68 | +5.22 | +4.03 | +3.49 | −1.57 | −5.10 | −5.62 | −4.07 | −0.93 |

(Each band is named by its lower edge.) Nova's bow shoulder has almost no energy in band 0 (89–112 Hz, 6 modes): −35 dB there before the clamp.

The attack gains and time: the shoulder's onset gains relative to the tip's.

- Each Nova articulation's onset gains (9 octave bands) are taken in the 22 bands, as the plugin does (see "Attack band gains" below); an articulation without onset gains counts as 0 dB.
- The profile is shoulder minus tip, per band, clamped to ±12 dB, with the shoulder's attack time.
- Bow: `bow_shoulder` is neutral (0 dB, 80 ms) against `bow_tip`'s onset gains (80 ms), so the profile is the tip's gains inverted, 80 ms.
- Bell: `bell_shoulder` (300 ms) against `bell_tip` (120 ms), 300 ms. The 1.4–2.9 kHz octave (2.4 against 0.45, +14.5 dB) is clamped to +12 dB.

| Band (Hz) | 89 | 112 | 141 | 178 | 225 | 283 | 356 | 449 | 566 | 713 | 898 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| bow attack (dB) | −1.58 | −1.58 | −1.58 | −0.26 | −0.26 | −0.26 | +0.45 | +0.45 | +0.45 | +0.82 | +0.82 |
| bell attack (dB) | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 | 0 |

| Band (Hz) | 1131 | 1426 | 1796 | 2263 | 2851 | 3592 | 4526 | 5702 | 7184 | 9051 | 11404 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| bow attack (dB) | +0.82 | +0.92 | +0.92 | +0.92 | +0.92 | +0.92 | +0.92 | −0.67 | −0.67 | −0.67 | −1.58 |
| bell attack (dB) | 0 | +12.00 | +12.00 | +12.00 | +5.11 | +5.11 | +5.11 | −11.02 | −11.02 | −11.02 | +3.00 |

Attack time: bow 80 ms, bell 300 ms.

| Value | Key | Range | Per strike | Effect |
|---|---|---|---|---|
| Level at velocity 1.0 | `level_db` | −40 to +40 dB | yes | The slot's level trim, initialised from the bake (`slots[].level_trim.gain_db`) |
| Offset at velocity 0.6 | `vel_0.6_db` | −24 to +24 dB | yes | Velocity curve, see below. Default 0 |
| Offset at velocity 0.3 | `vel_0.3_db` | −24 to +24 dB | yes | Velocity curve. Default 0 |
| Velocity range (dB at 1.0) | `velocity_range_db` | 0 to +18 dB, in 0.1 dB steps | yes | VELOCITY RANGE: R × smoothstep((v − 0.4) / 0.6) dB added to the velocity curve, so the loud end rises and soft hits stay, see below. Default 0 (none) |
| Excitation band gains | `band_gains_db` | −24 to +12 dB per band | yes | 22 values, one per one-third-octave band, see below. Default 0 |
| Onset delay | `onset_delay_ms`, `onset_delay_ms_soft` | −50 to +200 ms per band | yes | 22 values per layer (HARD, SOFT), see "Onset shift" and "Velocity layers". Default 0 |
| Onset speed | `onset_speed`, `onset_speed_soft` | ×0.25 to ×4 per band | yes | 22 values per layer; above 1 is faster. Default 1 |
| Attack band gains | `attack_band_gains_db`, `attack_band_gains_db_soft` | −12 to +12 dB per band | yes | 22 values per layer, see "Attack band gains". Default: the articulation's onset gains (0 dB without), in both layers |
| Attack time | `attack_time_ms` | 10–1000 ms | yes | How fast the attack gains fade back to 0 dB. Default: the articulation's onset time (80 ms without onset gains) |
| Brightness vs velocity | `brightness_db_per_oct` | −6 to +6 dB per octave | yes | Tilt of a velocity-0.3 strike relative to velocity 1.0; below 0.3 what it adds only cuts, see below. Default 0 |
| DOUBLETS | `doublets_pct` | 0–200 % | yes | Twin partners a few Hz from the bank's modes, measured from the captures, so they beat slowly like a real cymbal's mode pairs; 100 % = as measured. Only on the presets with doublet data, see "DOUBLETS" below. Default 0 % (off); 100 % on 20" THIN FLAT RIDE's BOW (its bake, since 2026-12-05) |
| STICK CLICK gain | `stick_gain` | 0–24 | yes | Level of the stick click, see below. Default: the articulation's `stick_gain` (6.0 for 22" SWISH `bow_tip` and, since 2026-10-29, 22" SWISH `edge`, both set to 0 by 22" SWISH's tuning block since its refit, 2026-12-02; 0 everywhere else: no click) |
| STICK CLICK band low, band high | `stick_bp_lo`, `stick_bp_hi` | 100–16000 Hz, 200–20000 Hz | yes | Edges of the click's band-pass. Default: the preset's values (2000 and 6000 Hz for 20" MEDIUM NOVA RIDE and 22" SWISH; Python's defaults 2500 and 9000 Hz for Stine, Bettis, Raven, Paper Thin and Crash 16) |
| STICK CLICK length | `stick_len_ms` | 1–50 ms | yes | Length of the noise burst. Default: the preset's (20" MEDIUM NOVA RIDE 20, 22" SWISH 8; Python's default 8) |
| STICK CLICK decay | `stick_decay_ms` | 0.5–50 ms | yes | Exponential decay of the burst. Default: the preset's (3; Python's default 3) |
| STICK CLICK bow weight, bell weight, edge weight | `stick_bow_weight`, `stick_bell_weight`, `stick_edge_weight` | 0–1 each | yes | The click's position weights, see below. Default: the articulation's own (20" MEDIUM NOVA RIDE and 22" SWISH 1, 0, 0; 22" SWISH `edge` 1, 0, 1 since 2026-10-29; Python's default 1, 1, 1 for Stine, Bettis, Raven, Paper Thin, Dark Crash 18 and Crash 16) |

The **velocity curve** is a level offset on top of the current level law. It is interpolated in log velocity through three points: 0 dB at velocity 1.0, the 0.6 offset at 0.6, and the 0.3 offset at 0.3. Below 0.3 it continues with the 0.6-to-0.3 slope (clamped to ±60 dB). It changes the level only. The spectral velocity behaviour stays as it is: velocity tables, the Hertz tilt and the NPZ captures. The velocity is the engine's: the MIDI velocity after the Velocity Sensitivity knob.

#### VELOCITY RANGE

Since 2026-12-15. **VELOCITY RANGE** (`velocity_range_db`, R, 0 to +18 dB in 0.1 dB steps, default 0) widens an articulation's dynamic range at the loud end: it raises its hard hits and leaves its soft hits where they are. At velocity v it adds

R × smoothstep((v − 0.4) / 0.6) dB, smoothstep(x) = x² (3 − 2x), x clamped to 0–1,

to the velocity curve: 0 dB up to velocity 0.4, R / 2 at 0.7, R at 1.0, smooth at both ends (no corner at 0.4 or at 1.0). For R = 9 dB:

| Velocity | ≤ 0.4 | 0.5 | 0.6 | 0.7 | 0.8 | 0.9 | 1.0 |
|---|---|---|---|---|---|---|---|
| Added | 0 dB | +0.67 dB | +2.33 dB | +4.50 dB | +6.67 dB | +8.33 dB | +9.00 dB |

- **Why a value of its own.** LEVEL moves every velocity by the same amount. The 0.6 and 0.3 offsets can take a raised top back off the soft end, but the curve runs straight in log velocity between its points and keeps the 0.6-to-0.3 slope below 0.3. With LEVEL up and the two offsets apart, hits below 0.3 come out quieter than before. VELOCITY RANGE raises the loud end with nothing below 0.4 moving, whatever the offsets.
- **The velocity** is the one the velocity curve reads: the engine's (the MIDI velocity after the Velocity Sensitivity knob, after HIT VARIATION's spread when it is on).
- **Where it acts.** It adds to the velocity curve's dB, so it scales a strike's whole level wherever the curve does, on every strike path. That covers the bank's strikes, the recorded-edge envelope strikes, a slot's own envelope data, the stick click, RIM, the hi-hat's strikes (FOOT and SPLASH included) and a stack part's rows. Every articulation of every preset has it, copies included. PRIMAL STACK's noise layer follows the row gain alone, as it does for LEVEL and the curve, so it does not move with it. The skip threshold and the energy cascade's band reference take the slot's level without the curve, as before, so it does not move them. A raised hit's modes ring down to 140 dB under a full hit without the range, R dB further under its own level: more conservative, never cut sooner.
- **At 0** nothing changes, to the bit: the curve is returned untouched, not summed with 0, and a tuning file or session at 0 has no `velocity_range_db`.
- **On the TUNING page:** one row per articulation, "Velocity range (dB at 1.0)", directly after "Offset at velocity 0.3". The rows under it sit one row lower in the list.
- **18" CHINA LOW's EDGE** starts at +9 dB (its bake's tuning block): see `docs/PORT_MAP.md`, "18" CHINA LOW".

**24" EXTRA PAPER-THIN RIDE's edge** (`edge`, Kris, 2026-11-21) starts with a curve of −4 dB at 0.6 and at 0.3, so flat below 0.6, and a level 4 dB above its capped trim: it plays as the capped trim alone at velocity 0.6 and below and gets louder only between 0.6 and 1.0, up to +4 dB (`docs/PORT_MAP.md`, "Extra Paper Thin Ride 24"", decision 6). Raising its level, or its curve towards 0 dB, by ear raises its loudest hits: at the start, a dense run of EDGE hits at velocity 1.0 with BOW hits at 0.8 peaks at about 0.86 at the plugin's output (99th percentile).

The **stick click** is the sound of the stick itself: a burst of noise at the strike, band-passed (order-2 Butterworth between the band edges) and decaying exponentially over the burst. Its level is the gain × the position weight × velocity^1.7, at the articulation's level (Python's `_add_transient`, `docs/PORT_MAP.md`, "Swish"). The position weight is bow fraction × bow weight + bell fraction × bell weight + edge fraction × edge weight, from the strike's position. The three weights are per articulation (STICK CLICK bow, bell and edge weight), starting at the articulation's own `stick_bow_weight`, `stick_bell_weight` and `stick_edge_weight` (Python's default 1 where it has none); 20" MEDIUM NOVA RIDE and 22" SWISH click only towards the bow, except 22" SWISH's edge (below). The noise comes from the engine's random sequence. At gain 0 there is no click; every articulation starts there (22" SWISH's `bow_tip` and `edge`, at 6 in their entries, since its refit of 2026-12-02 through its tuning block).

**22" SWISH's edge** (`edge`, set 2026-10-29, Kris's choice by ear). Its band envelopes start 4–10 dB under their peak in every band and swell to it over 120–480 ms, so a hard edge hit peaked about 200 ms in: a synth envelope rather than a China's edge, which explodes on impact. It now has a stick click (edge weight 1, gain 6, 1000–10000 Hz, 12 ms, decay 5 ms) and attack gains, the same in both layers: 0 dB from 89 to 356 Hz, +4 dB from 449 to 898 Hz, +8 dB from 1131 to 2263 Hz, +10 dB from 2851 to 11404 Hz (bands named by their lower edges), with an attack time of 25 ms. A hard edge hit now peaks at the strike, and the recorded swell follows unchanged. Setting the edge weight or the gain to 0 switches the click off. Since 22" SWISH's refit (2026-12-02; `docs/BASELINE_MANIFEST.md`, "Refit data") its tuning block sets the gain of `edge` and `bow_tip` to 0: no click; the attack gains stay. Since its refit data version 2 (2026-12-03), the SOFT layer's attack gains are 0 dB in every band (soft edge hits sounded stick-like); the HARD layer's stay as above, so a hit takes them by velocity ("Velocity layers" below): none at 0.3 and below, all of them at 1.0.

**Brightness vs velocity** is how much brighter (positive) or darker (negative) a soft strike of the articulation is than a full one. The value is the spectral tilt, in dB per octave, at velocity 0.3 relative to velocity 1.0. It is interpolated in log velocity like the velocity curve: 0 at 1.0 and the value at 0.3, t(v) = value × ln v / ln 0.3, with the same slope below 0.3 (within ±24 dB per octave). The tilt pivots at 1 kHz: at the strike, each mode's excitation is scaled by t(v) × L dB, L = log2(f / 1 kHz), so the level at 1 kHz is unchanged. It acts on the coupling, like the band gains, whatever path gives it (`brightnessGainLn`, both of the engine's strike paths). At 0 it is skipped.

**Below velocity 0.3, what the tilt adds only cuts** (since 2026-11-29; `docs/PORT_MAP.md`, live-engine decision 26). A mode's gain is t(0.3) × L + min(0, (t(v) − t(0.3)) × L) dB: the tilt up to its 0.3 value applies as above, and whatever it adds beyond that may only lower a mode, never raise it. With a negative value the modes above 1 kHz are cut further while those below keep their 0.3 gain; with a positive value, the reverse. Softer strikes keep getting darker and quieter. At 0.3 and above nothing changed. Before, the whole tilt applied below 0.3 too, and a steep negative value raised the lowest modes more than the softer strike lowered them: on DARK CRASH 18"'s BELL (a preset until 2026-12-05) with its tuning (−3.95 dB per octave), a strike softer than about 0.06 came out louder than a full one, almost all of it in the bell's lowest modes (17–60 Hz), so a very soft note sounded like the stick click over an inaudible thump. Its figures, with the stick click off (RMS of the first second against velocity 1.0, and the power-weighted spectral centroid of the first second, L + R with a Hann window, HIT VARIATION off; the click as tuned changes neither by more than 0.1 dB or 1 Hz):

| DARK CRASH 18" BELL | 0.3 | 0.15 | 0.08 | 0.04 | 0.02 | 0.008 |
|---|---|---|---|---|---|---|
| Before | −10.9 dB, 598 Hz | −7.7 dB, 93 Hz | −2.2 dB, 30 Hz | +4.4 dB, 22 Hz | +11.1 dB, 21 Hz | +19.9 dB, 21 Hz |
| Since 2026-11-29 | −10.9 dB, 598 Hz | −17.4 dB, 369 Hz | −23.0 dB, 303 Hz | −29.2 dB, 275 Hz | −35.4 dB, 260 Hz | −43.6 dB, 245 Hz |

#### EDGE SWELL

Since 2026-12-17 (`docs/PORT_MAP.md`, live-engine decision 43). With BLEND POSITION 2 above 0, a hit on the BOW or BOW2 row keeps its bow attack and then hands over to the preset's edge: the bow strike fades while a strike of the bake's `EDGE` entry rises in its place, so a hard bow hit swells into the crash of the edge. BLEND POSITION 2 is k, from 0 to 1: how much of the articulation's swell plays (`docs/UI_SPEC.md` section 9). At 0, the knob's default, nothing changes.

**The six values**, per bow articulation, in each articulation's block on the TUNING page directly after "Brightness vs velocity":

| Row | Key | Unit | Range | Default | The presets (D) |
|---|---|---|---|---|---|
| EDGE SWELL amount (at velocity 1.0) | `swell_amount_pct` | % | 0–100, step 1 | 0 | 100 |
| EDGE SWELL from velocity | `swell_from` | | 0–0.95 | 0.40 | 0.40 |
| EDGE SWELL handover start | `swell_start_ms` | ms | 0–200, step 1 | 15 | 15 |
| EDGE SWELL handover end | `swell_end_ms` | ms | 5–500, step 1, at least start + 5 | 90 | 90 |
| EDGE SWELL level (dB over the bow, full handover) | `swell_level_db` | dB | −12 to +18 | 0 | +5.75 |
| EDGE SWELL edge velocity cap | `swell_edge_cap` | | 0.05–1 | 1.00 | 1.00 |

Moving the start past the end, or the end before the start, takes the other with it, 5 ms apart. They take effect from the next strike; MODIFIED, the bronze bar and RESET ALL follow them as any value.

**Where they show** (`swellApplies`): on an entry struck on the bow (base position between 0.25 and 0.75) of a bake that has an entry named `EDGE`, not on 14" HI HATS or a preset made of parts, and not on 20" THIN FLAT RIDE's `rim` (struck at 0.5, but the rim). That is `bow_tip` and `bow_shoulder` on 20" MEDIUM NOVA RIDE (its entries BOW and BOW2), 22" SWISH and 18" CHINA LOW; `bow` and `bow_shoulder` on 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH and 18" THIN DARK CRASH; and `bow` and `bow_shoulder` on the three splashes, whose BOW row plays `bow` with both sticks (their `bow_shoulder`, which no row plays, shows the rows at 0 %). Every one the BOW and BOW2 rows play starts at D, the values in the last column (each bake's tuning block, `docs/BUILDS.md`, "EDGE SWELL").

**What a hit does.** With v the engine velocity (after the Velocity Sensitivity knob and HIT VARIATION's spread) and smoothstep(x) = x² (3 − 2x), x clamped to 0–1:

- share = k × amount / 100 × smoothstep((v − from) / (1 − from)), θmax = π/2 × share;
- r(t) = smoothstep((t − start) / (end − start)), t the time since the hit;
- the bow strike plays as it would alone, × cos(θmax r(t));
- the edge strike, the `EDGE` entry struck at the edge at velocity min(v, cap), plays × sin(θmax r(t)) × L(v).

So until `start` the hit is the bow strike alone, to the bit (the edge strike, its contact included, is held back and joins at `start` as it would be had it rung from the hit). Between `start` and `end` the bow fades and the edge rises, at constant power when L is 1. From `end` on the two play at fixed gains, cos θmax and sin θmax × L: the bow's power share cos² θmax, the edge's sin² θmax. A share of 0 (k 0, amount 0, v at or below `from`) is the hit as before, bit for bit. At D and k = 1:

| Velocity | ≤ 0.4 | 0.5 | 0.6 | 0.7 | 0.8 | 0.9 | 1.0 |
|---|---|---|---|---|---|---|---|
| share | 0 | 0.074 | 0.259 | 0.500 | 0.741 | 0.926 | 1 |
| The edge's power share from `end` | 0 | 1 % | 16 % | 50 % | 84 % | 99 % | 100 % |
| The bow from `end` | as alone | −0.06 dB | −0.74 dB | −3.0 dB | −8.0 dB | −18.7 dB | none |

r(t) at D: 0 at 15 ms, 0.10 at 30 ms, 0.5 at 52.5 ms, 0.90 at 75 ms, 1 at 90 ms.

**The level.** L(v) = loud_bow(v) / loud_edge(min(v, cap)) × 10^(level / 20). loud_bow(v) is the bow entry's loudness table at v plus its LEVEL, its velocity curve and its VELOCITY RANGE as they are now; loud_edge is the `EDGE` entry's table at min(v, cap) plus its LEVEL and velocity curve as baked (the bake's tuning block). So EDGE SWELL level is the edge over the bow at a full hand-over with the edge at its baked levels: at 0 dB a full hand-over's late level (0.2–1.5 s) is the bow strike's own, at +5.75 dB (D) 5.75 dB above it. The edge strike plays with its LEVEL and curve as they are now, so moving EDGE's LEVEL or velocity curve on the TUNING page moves the swell's edge by what it moves from the baked ones (and the EDGE row's own hits by the same). Moving the bow's LEVEL, curve or VELOCITY RANGE moves the whole hit, the balance between bow and edge unchanged. The output gain is in both tables and cancels. The cap lowers the edge strike's velocity, so a darker, softer edge, at the level L gives it: it changes the edge's colour, not its level.

**The loudness tables** (`loudness_db_by_velocity`, one per entry of every bake, the edge, the hi-hat and the stacks included, so later uses can take them): the level of one strike of the entry at its base position, the rms over 0.2–1.5 s after it (the mean of the two channels' power), in dB, at velocity 0.1, 0.2 … 1.0. Each strike is the first on a fresh engine at the bake's sample rate, HIT VARIATION off, the entry's LEVEL, velocity curve and VELOCITY RANGE at 0 dB (the engine adds the live ones), every other value of the bake's tuning block as baked, without DOUBLETS' twin lanes (as the level trims are measured; 20" THIN FLAT RIDE's BOW, at DOUBLETS 100 %, plays about 0.1 dB under its table). Between the points the engine interpolates linearly in dB; below 0.1 it takes the 0.1 value. `cymbalis_trims --bake B --loudness --json L.json` measures them and `tools/set_loudness_tables.py B L.json` stores them (in a part delta's entries for a delta, measured on the resolved bake); `docs/BUILDS.md` has the steps in every rebuild rule. A delta's tables are its own: the splashes, 18" CHINA LOW and the chimes carry tables measured on their resolved bakes, not their bases'. A bake lock does not cover them.

**An entry without a table** (a bake from before 2026-12-17): the swell is off on it, whatever its values, if either the bow entry or the bake's `EDGE` entry lacks a table. Its rows say so: "(off: no loudness table)" after the label. Every compiled-in bake has its tables, so no preset is affected.

**When to measure them again:** whenever what a single strike of an entry plays changes in the bake, other than its LEVEL, velocity curve and VELOCITY RANGE: after a rebuild of the bake, new data (a refit, envelope or strike data), a new calibration, or a tuning file applied with `tools/apply_tuning.py` that changes any other value a strike plays (band gains, brightness, onset shift, attack, ring length, stick click, the edge voice and so on). Changes made live on the TUNING page to those other values are not in the tables: L then lags them until the tables are measured again, so a swell tuned by ear with them may want its level touched once the bake is rebuilt. LEVEL, the velocity curves and VELOCITY RANGE never need a new table.

#### DOUBLETS

Since 2026-12-01 (`docs/PORT_MAP.md`, live-engine decision 27). **Twin partners a few Hz from the bank's modes, measured from the captures, so they beat slowly like a real cymbal's mode pairs. 100 % = as measured.** A real cymbal's modes come in pairs a few Hz apart that beat slowly; the bake builder merges partials closer than ±0.25 % into one mode, so the banks have none of these pairs, and the bows and bells of these presets barely move above about 1.3 kHz. The preset's doublet data (`docs/BASELINE_MANIFEST.md`, "Doublet data") gives some of its modes a twin: its split from the parent (0.4–9.5 Hz, the beat rate) and its amplitude against the parent (its ratio, at most 1). A twin rings exactly like its parent (decay, drift, stereo, wander, bands, brightness, contact), only at its own frequency.

- **Range:** 0–200 %. At k %, a twin's ratio r plays as min(r · k / 100, 1); the pair keeps the parent's energy (parent 1/√(1+r²), twin r/√(1+r²) of what the parent alone gets), so the level stays where it was and only the movement grows: 100 % gives the measured beating, 200 % deeper, with no twin louder than its parent. **0 % is off:** while every DOUBLETS of the preset is at 0 % the cymbal has no twin lanes and plays exactly as without doublets, at the same cost.
- **What it follows:** each articulation's value applies to its own strikes: their bow and bell excitation, their edge envelope or own envelope data, their contact, and the energy cascade's routing while they are the latest strike. Everything that acts on the parent acts on its twin.
- **Where it shows:** every articulation of 20" THIN FLAT RIDE (531 twins since 2026-12-05, its doublet data version 2; 63 before), 20" PAPER-THIN RIDE (85) and 24" EXTRA PAPER-THIN RIDE (100); the other presets have no doublet data, and the row does not show there. On the TUNING page it is one row in the articulation values, after Brightness.
- **Changes:** from the next strike; a strike sounding keeps the twin levels it started with. The first value above 0 builds the cymbal with its twin lanes, and the last back at 0 builds it without them: the cymbal stops (30 ms fade) and restarts, as for ring length. With the lanes there, the engine runs 7–11 % more modes, about 8–16 % more CPU (`docs/PORT_MAP.md`, decision 27); 20" THIN FLAT RIDE since 2026-12-05 runs 59 % more (1,431 lanes against 900), and a dense bow groove takes about 1.8–1.9 times the CPU (`docs/PORT_MAP.md`, "Stine Flat Ride").
- **20" THIN FLAT RIDE's bow** (since 2026-12-05, its refit data version 3, and versions 4 to 9 since 2026-12-06; `docs/BASELINE_MANIFEST.md`): its bake sets the BOW's DOUBLETS to 100 % and every other articulation's to 0 %, so the cymbal is built with its twin lanes from the start, and RESET ALL goes back to 100 % on the bow. The shoulders have 0 % (not decided).
- **Old tuning files and sessions** on 20" THIN FLAT RIDE: a file, or a session holding that preset's tuning, saved before 2026-12-05 has no `doublets_pct` and loads with every DOUBLETS at 0 % (a missing key loads as 0 %, below), the bow's too: no twin lanes. The rest of the bow update (its weights, ring times and the BOW's attack gains) is bake data and plays all the same. A session without that preset's tuning plays its bake's values, the bow at 100 %. The loading rule is as it was; the owner decides whether old files should keep the bake's DOUBLETS.

#### Excitation band gains

Each articulation has a gain per one-third-octave band. It scales the energy that articulation's strikes put into the modes of that band. It is not an output EQ:

- **What it scales:** the strike's coupling into each mode, whatever path gives it: the velocity tables, the Hertz tilt, the NPZ velw captures and, through them, the edge band envelopes.
- **What it leaves alone:** the decay, the onset, the shared cymbal's state (energy already ringing, the build-up, the wander) and the other articulations. A change applies from the next strike.

The bands are the 22 one-third-octave bands of the onset data. Band j runs from 11404 × 2^((j − 21)/3) Hz to 11404 × 2^((j − 20)/3) Hz: 89.1–112.3 Hz, 112.3–141.4 Hz, …, 9051–11404 Hz, 11404–14368 Hz. A mode belongs to the band its frequency falls in; modes below 89.1 Hz go to the first band, modes above 14368 Hz to the last.

#### Onset shift

Each articulation also has, per band, an **onset delay** (ms) and an **onset speed** (above 1 is faster). They move that articulation's onset in time, band by band. They act from the next strike, on that articulation's strikes only. The decay after the onset, the levels and the band gains are unchanged. They are tuning departures from the SPEAR onset (`docs/PORT_MAP.md`, live-engine decision 8).

How they act depends on the onset the strike has. The articulation struck decides which values apply, even when a blend knob moves the strike.

- **Band envelope.** This covers Nova, Stine, Bettis, Raven, Paper Thin, Dark Crash 18 and Crash 16 edge strikes, and on those presets any strike towards the edge (edge fraction above 0.1, such as BOW with Blend 2 past 20 %). Band j's envelope is read at (t − delay) × speed. Before the delay ends it holds its first frame. A negative delay starts that far into the envelope; the ring length then scales that time after the kept onset ("Ring length"). The 20 ms in-frame decay and the envelope window (`edge_band_env_onset_s`) keep real time. A band slowed below ×1 may therefore still be inside its envelope when the window ends (Nova's envelopes run 15.0 s and its window 15.5 s; Stine's 30 s and 30 s; Bettis 16.2 s and 20 s; Raven 8.7 s and 9.2 s; Paper Thin 13.7 s and 14.2 s; Dark Crash 18 7.1 s and 7.6 s; Crash 16 8.4 s and 8.9 s). The strike then rings on from its own decaying level, as at any window end; a longer window lets the envelope finish. The envelope bands are the NPZ bands of the same number: the same thirds, within 0.1 %.
- **Onset ramp.** This covers edge strikes, and strikes towards the edge (edge fraction above 0.1), with EDGE ONSET ENVELOPE off (and 20" MEDIUM NOVA RIDE's until its edge v2 of 2026-11-27, when it had no edge captures). Each mode's ramp, from 0.4 of its level (the birth fraction) to full, peaks at peak time / speed + delay, never below 0. A peak time of 1 ms or less means no ramp.
- **Bow, bell and center strikes at their base positions.** The engine has no onset ramp here: Python skips it for strikes with an edge fraction of 0.1 or less ("skip ramp for bow"). Their peak time is therefore 0:
  - a positive delay ramps the band from 0.4 to full level over the delay;
  - the speed has no onset to act on;
  - a negative delay changes nothing.

The attack band gains (Nova's onset gains among them) are not shifted: they start at the strike. A shifted bow or bell onset costs some CPU while its ramp runs; with every band of every articulation shifted, 20" MEDIUM NOVA RIDE at 96 kHz uses about 26 % of a core instead of 21 %.

#### Velocity layers

The onset delay, the onset speed and the attack gain each have two layers per articulation: **SOFT**, the value at velocity 0.3, and **HARD**, the value at velocity 1.0. At a strike, each band takes the value between the two in log velocity, as the velocity curve does: HARD at 1.0, SOFT at 0.3, and SOFT below 0.3. With weight t = ln(v) / ln(0.3) (0 at 1.0, 1 at 0.3):

- delay and attack gain: HARD + t × (SOFT − HARD);
- speed: geometric, HARD^(1 − t) × SOFT^t, so ×2 and ×0.5 meet at ×1 halfway.

They act on top of the onset the strike already has, as above. A band envelope keeps its own blend between the captures of its velocity, and the shift is applied to it. Bow, bell and center strikes act on their per-mode onset peak times. The attack time is a single value.

- **Defaults.** Both layers start equal, at the articulation's values: no delay, ×1, and the attack gains of the bake (Nova's from its onset gains, 0 dB elsewhere). With equal layers a band has the same value at every velocity, and every preset plays exactly as before.
- **Cost.** With equal layers the strike uses the articulation's values directly. With different layers it computes 22 values per strike from them (and 22 attack gains); nothing allocates.

In the panel, a bar above the attack gain row chooses the layer that the **ATTACK GAIN**, **ONSET DELAY** and **ONSET SPEED** rows show and edit:

- **SOFT (0.3)** / **HARD (1.0)**: the layer shown. It starts on HARD.
- **LINK** (on by default): an edit, a band's reset or FLAT sets both layers to the value. Off: only the layer shown changes.
- **COPY SOFT -> HARD**: the SOFT layer's attack gains, onset delays and onset speeds become the HARD layer's.

Under the rows, **PEAK** shows when each band of the last strike of the chosen articulation peaked, in ms after the strike. Per mode this is the time its band envelope peaks (after the onset shift and the ring length's time scale) or the end of its onset ramp, and 0 for a mode with neither. The band shows the mean over its modes, weighted by their energy at the strike. A dash means the band had no energy, or the articulation has not been struck since the plugin loaded.

#### Attack band gains

Each articulation has a gain per band at the strike, **ATTACK GAIN** (dB), that fades back to 0 dB with the **ATTACK TIME**: the gain at time t after the strike is 1 + (g − 1) · exp(−t / time), g the band's gain at the strike. It applies to that articulation's strikes only, from the next strike, and changes the onset only; the decay and levels after it are unchanged. It is how Nova's onset band gains (`bow_onset_band_gains`, `bow_onset_tau_ms`) always worked, now for every articulation of every preset.

- **Nova's onset gains are these.** `bell_shoulder`, `bow_tip` and `bell_tip` have onset gains in 9 octave bands (50–89 Hz, 89–178 Hz, … 11404–22050 Hz). Each of the 22 bands takes the value of the octave band that contains its centre, in dB, with the same time (300, 80 and 120 ms). Every Nova mode gets the gain it had: the only mode that falls in a different octave band (81 Hz) has the same gain in both. So 20" MEDIUM NOVA RIDE plays exactly as before. The other articulations start at 0 dB with 80 ms.
- **Where.** As in Python, the attack gains do not apply to a bow or bell strike blended all the way to the edge (edge fraction 0.9 or more, Blend 2 above 90 %). An edge articulation's apply at the edge.
- **Gains within 0.01 dB of 0** (|g − 1| below 0.001) count as 0 dB, as Python's do.

In the panel, the **BANDS** section below the articulations works like a graphic EQ:

- The **Articulation** box picks the articulation whose bands are shown.
- It has four rows of sliders: **GAIN** (dB), **ATTACK GAIN** (dB, with the **ATTACK TIME** under it), **ONSET DELAY** (ms) and **ONSET SPEED** (×, on a logarithmic scale with ×1 in the middle). The velocity layer bar sits above the attack gain row, and the **PEAK** readout under the onset speed row ("Velocity layers" above).
- Each row has one vertical slider per band. The label is the band's centre frequency; hold the pointer over the label to see the band's edges.
- Type a number into the box under a slider to enter it exactly.
- The arrow under each band resets it to the baked value.
- A row's **FLAT** sets every band of that row to no change: 0 dB, 0 ms or ×1.
- A changed band has a bronze bar at its left, like a changed row.

### Per cymbal

| Group | Value | Key | Range | Presets | Notes |
|---|---|---|---|---|---|
| Piece | PITCH | `pitch_semitones` | −12 to +12 semitones, 0.1 steps | 20" 13" 9" PRIMAL STACK, per piece; 9" 6" CHIME STACK and 10" 7" CHIME STACK, per chime | Every mode of the piece, the envelopes with them (`docs/PORT_MAP.md`, live-engine decision 40). The bakes: CHINA −6, HATS and CHIME 0, every chime of the chime stacks 0. Rebuilds the piece's parts when released. See "Presets made of parts" below |
| | NOISE LEVEL | `noise_level_db` | −24 to +6 dB | 20" 13" 9" PRIMAL STACK: CHINA and HATS | The level of the noise layer, the short, noisy share of each strike (decision 39). Default 0 dB. From the next strike |
| Cymbal | ZERO START (test) | `zero_start` | on/off | all | **A test, pending the owner's decision.** Each new strike starts every mode where its output is zero (its polarity still random), so a strike never makes the output jump. Off: exactly as before. Default off. From the next strike. See "Zero start (test)" below |
| | MERGE FADE (test) | `merge_fade` | on/off | all but 14" HI HATS | **A test, pending the owner's decision.** When 24 strikes ring and two that still follow their envelopes must be merged, their level moves to the merged level over one control block instead of at once, so the ring doesn't jump. Off: exactly as before. Default off. See "Merge fade (test)" below |
| | FIXED PHASES (test) | `fixed_phases` | on/off | all | **A test, on by default** (since 2026-12-08). Every strike starts each mode at the same phase (a fixed set per preset), so repeated hits keep their stereo image. Off: the old behaviour, exactly. Default on. From the next strike. See "Fixed phases (test)" below |
| | SPACED STEREO (test) | `spaced_stereo` | on/off | all | **A test, on by default** (since 2026-12-08). Each tone gets a fixed left/right phase difference set by the cymbal's size, as a spaced pair of mics hears it; its levels stay. Off: the old behaviour, exactly. Default on. Live, as a stereo change. See "Spaced stereo (test)" below |
| | Output gain | `output_gain_db` | −24 to +12 dB | all | Whole preset, for headroom; before the Volume knob |
| | Edge capture curve | `edge_velocity_remap_exponent` | 0.25–2.0 | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 | Exponent of the NPZ velocity remap (0.5 = sqrt). Each capture still maps to itself; this shapes how the velocities between captures are reached |
| | Bow brightness vs velocity | `tau_ref_ms` | 0.05–8 ms | Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 (no velocity tables) | `hertz_vel_scale` contact time at velocity 1 |
| | Ring length | `ring_length` | 0.5–2.0 × | all | Multiplier of the baked T60 of every mode (t60_scale), and of the length of an edge strike's band envelope after the kept onset (on 14" HI HATS every strike's); see "Ring length" below. Rebuilds the engine |
| | Kept onset | `edge_ring_keep_ms` | 0–300 ms | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16, 14" HI HATS | How much of an edge strike's band envelope (on 14" HI HATS every strike's) the ring length leaves as recorded; it scales the time after it ("Ring length"). Default 60 ms. Per strike |
| | Ring length per band | `ring_length_bands` | ×0.25–×4 per band | all | 22 values, see below. Default ×1 |
| | TIP OPEN LEVEL | `hh_tip_open_level` | 0–100 % | 14" HI HATS (its TIP path: TIP, BELL, BELL_SHOULDER, BOW_SHOULDER) | How much of the closed tip/edge level difference (per band, dB, smoothed to its straight-line fit over the bands) an open TIP strike drops at full opening: at openness o, (1 − value × o) × the difference. 0 %: as before. The bake's: 60 %. Per strike. See "14" HI HATS: the open tip and the ring floor" below |
| | TIP OPEN TICK | `hh_tip_open_tick_db` | 0 to +12 dB | 14" HI HATS (its TIP path) | The stick click of a strike on the TIP path raised by value × o dB at the strike's openness o. 0: as before. The bake's: +4 dB. Per strike |
| | RING FLOOR | `hh_ring_floor` | 0–200 % | 14" HI HATS | Each band's decay rate at least value × the median of the 22 at that openness (TIP and EDGE). 100 %: as PR #58 set it; 0 %: the raw rates; above 100 % shorter tails. The bake's: 100 %. Per strike |
| | FREE RING | `hh_free_ring` | on/off | 14" HI HATS | The fully open knot (1.0) plays as a single free cymbal: its mode weights from `presets/hihat/data/hihat_weights_free.json` and a smoothed envelope. Off: as before. The bake's: off. Per strike. See "14" HI HATS: the open-hat options" below |
| | TIP MODES | `hh_tip_modes_db` | 0–20 dB | 14" HI HATS (its TIP path) | An open TIP knot's mode weights lean towards the modes a tip strike favours, within ±value dB per mode; each band keeps its total. 0 dB: as before. The bake's: 0 dB. Per strike |
| | MAX OPEN | `hh_max_open` | 75–100 % | 14" HI HATS | The openness the pedal reaches fully up, at CC 0 (CC 127 until 2026-12-28): o = (127 − CC) / 127 × value, through the PEDAL lane's standard. The hats' and the pedal's drawing and every openness rule use it. 100 %: as before. The bake's: 100 % |
| | SPLASH WINDOW | `hh_splash_window_ms` | 50–400 ms | the hi-hats | After a FOOT, how long the pedal has to reopen to SPLASH REOPEN for a foot splash. The bake's: 150 ms (since 2026-12-28 the three hi-hats' tuning blocks: 50 ms). From the next FOOT. See "14" HI HATS: the foot splash" below |
| | SPLASH REOPEN | `hh_splash_reopen` | 5–80 % | the hi-hats | The smoothed openness at which the reopening pedal plays the splash. The bake's: 25 % (since 2026-12-28 the three hi-hats' tuning blocks: 50 %). From the next FOOT |
| | FOOT RE-ARM | `hh_foot_rearm` | 10–80 % | the hi-hats | After a FOOT, the smoothed openness the pedal has to reach before it can fire the next one, so a bounce of the foot after closing doesn't chick again (since 2026-12-28; the bakes' fixed `hihat.foot.rearm_above`, 15 %, until then). Absent: 15 % (since 2026-12-28 the three hi-hats' tuning blocks: 30 %). From the next pedal move. See "14" HI HATS: the foot splash" below |
| | FOOT AT SHUT | `hh_foot_shut_ms` | 0–40 ms | the hi-hats | Since 2026-12-30 (live-engine decision 50; decision 49's fixed 40 ms until then): the longest a FOOT read from a slower close than full speed waits for its hats to shut. 0: struck where it fires, as before decision 49. Absent: 40 ms. From the next FOOT. Also in the VELOCITY MAP window's FOOT tab (`docs/UI_SPEC.md` section 12) |
| | SPLASH SOFTEN | `hh_splash_soften_db` | −40–0 dB | the hi-hats | Since 2026-12-30 (decision 50; decision 48's fixed −30 dB until then): the level a splash more than 20 ms after its FOOT swells in from. 0 dB: no swell, as before decision 48. Absent: −30 dB. From the next splash. Also in the VELOCITY MAP window's SPLASH tab, with SPLASH WINDOW and SPLASH REOPEN (and FOOT RE-ARM on its FOOT tab): one value each, the same as this page's |
| Hit variation | HIT VARIATION | `hit_variation` | on/off | all | Switches the five values below. Off: every strike plays exactly as without it. Default off; every bake starts on (2026-10-31). See "Hit variation" below |
| | POSITION SPREAD | `hit_position_spread` | 0–0.15 (position units: 0 edge, 0.5 bow, 1 bell) | all but 14" HI HATS | Each strike's position moves by a uniform random amount in ±spread. Default 0.04. The hi-hat's strikes have no position |
| | VELOCITY SPREAD | `hit_velocity_spread_pct` | 0–15 % | all | Each strike's velocity is multiplied by 1 + a uniform random amount in ±spread. Default 3 % |
| | STICK SCATTER | `hit_scatter_in` | 0–2.00 in | all | How far the stick lands from its spot (the spread of its offset): each mode is excited more or less, some with the other polarity, each one's average over many hits as tuned. Default 0 (none). Per strike. See "Stick scatter and brightness spread" below |
| | PLATE THICKNESS | `plate_thickness_mm` | 0.40–3.00 mm | all | The plate's thickness under a bow strike (× 0.8 at the edge, × 2 at the bell): thinner, the modes' patterns are shorter and the same scatter changes more. Default 1.00 mm. Nothing without STICK SCATTER |
| | BRIGHTNESS SPREAD | `hit_brightness_spread_db` | 0–2.00 dB/oct | all | Each hit brighter or darker above 1 kHz by a random tilt, each mode's average over many hits as tuned. Default 0 (none). Per strike |
| Wander | Wander depth | `wander_depth` | 0–4 | all | |
| | Wander rate | `wander_rate_hz` | 0.05–10 Hz | all | Each mode's LFO keeps its baked ratio (0.7–1.3) to this rate |
| | Edge wander depth | `edge_wander_depth` | 0–4 | all | Depth scale added by edge strikes (× velocity × edge fraction), per strike |
| | Edge wander rate | `edge_wander_rate` | 0–4 | all | Rate scale added by edge strikes, per strike |
| MF build-up | Depth | `mf_sens_depth` | 0–2 | all | 0 switches it off |
| | Tau | `mf_sens_tau` | 0.05–20 s | all | Release of the accumulator |
| | Min scale | `mf_min_scale` | 0–1 | all | Floor in suppress mode |
| | Max scale | `mf_max_scale` | 0.1–3 | all | Above 1 = boost mode up to this, else suppress mode |
| | Bow, edge, bell weights | `mf_bow_weight`, `mf_edge_weight`, `mf_bell_weight` | 0–2 | all | How much a strike at each position adds. The tuning blocks of 16" THIN CRASH and 18" MEDIUM-THIN CRASH set bow and bell to 0 (since their refit data version 2, 2026-12-03, `docs/BASELINE_MANIFEST.md`, "Refit data, version 2"; their bakes have 1.0 and 0.2): only their edge strikes build up |
| | Low edge, high edge | `mf_lo_hz`, `mf_hi_hz` | 50–8000 Hz, 200–16000 Hz | all | The band-pass of the MF scale |
| LF build-up | Depth, tau, min scale, max scale | `lf_sens_depth`, `lf_sens_tau`, `lf_min_scale`, `lf_max_scale` | as MF | all | As MF; the LF scale applies in both modes (`docs/PORT_MAP.md`, live-engine decision 6) |
| | Cutoff | `lf_cutoff_hz` | 100–8000 Hz | all | Modes below it get the LF scale (sigmoid, 200 Hz wide) |
| | Bow, edge, bell weights | `lf_bow_weight`, `lf_edge_weight`, `lf_bell_weight` | 0–2 | all | 16" THIN CRASH and 18" MEDIUM-THIN CRASH set bow and bell to 0, as MF (their bakes have 0.5 and 0.1) |
| | Wander-rate boost | `lf_wander_rate_boost` | 0–2 | all | The LF accumulator speeds up the wander |
| Edge envelope | EDGE ONSET ENVELOPE | `edge_band_envelope` | on/off | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 | On (the bake; for Swish the bake switches it on, `docs/PORT_MAP.md`, "Swish"): an edge strike's level follows the NPZ band envelope for the window. Off: the strike rings from the start, with the onset ramp of its pk_t data, as Python plays Swish. Per strike |
| | EDGE VOICE FROM BOW | `edge_voice_from_bow` | 0–100 % | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 | Within each envelope band, how far the edge's long-ringing modes take the bow's mode pattern; see "Edge voice from bow" below. The bakes start at 100 % for Dark Crash 18 and at 0 % for Nova, Stine, Bettis, Swish and Raven. Per strike |
| | Window | `edge_band_env_onset_s` | 0.1–30 s | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 | How long an edge strike follows the NPZ band envelope; per strike. A ring length above ×1 lengthens it, up to ×2 ("Ring length") |
| | 20 ms frame-decay restart | `edge_frame_decay_restart` | on/off | Nova, Stine, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16, Heavy Earth Ride | On (the bake; off on Nova, whose fast-decaying modes clicked at every frame, `docs/PORT_MAP.md`, "NOVA RIDE edge v2", and on 20" HEAVY EARTH RIDE, whose dried highs pulsed as a faint static, "20" HEAVY EARTH RIDE"): the in-frame decay restarts every 20 ms (`docs/PORT_MAP.md`, "The in-frame decay is a 50 Hz sawtooth"). Off: no in-frame decay; the level follows the band envelope alone. Per strike |
| Energy cascade | Amount | `cascade_amount` | 0–1 | all | 0 (default) switches it off. See "Energy cascade" below |
| | Threshold | `cascade_threshold_db` | −40 to 0 dB | all | Per band, relative to that band's energy after a velocity-1.0 BOW strike (on 14" HI HATS a closed velocity-1.0 TIP strike at its peak). Default −12 dB |
| | Speed (attack) | `cascade_speed_ms` | 5–1000 ms | all | How fast the transfer starts, and its time constant at amount 1. Default 100 ms |
| | Release | `cascade_release_ms` | 10–3000 ms | all | How fast the transfer stops once the band falls below the threshold. Default 150 ms |
| | Spread | `cascade_spread` | 1–6 bands | all | How far up the energy goes. Default 2 |
| | Lowest band, highest band | `cascade_low_band`, `cascade_high_band` | band 0–21 | all | The bands that take part (shown as their centre frequencies). Default 0 and 21: all |
| Mode sharing | Amount | `share_amount` | 0–2 | all | 0 (default) switches it off; 1 hands over at the rate Speed sets, 2 twice as fast. 24" EXTRA PAPER-THIN RIDE's bake: 1. See "Mode sharing" below |
| | Edge amount | `share_edge_amount` | 0–2 | all | Multiplies Amount while an envelope strike (an edge; every hi-hat strike) plays its envelope window. 0: none then. Default 1 |
| | Limit | `share_limit_db` | −6 to +18 dB | all | How far a mode may ring above its band's mean energy per mode before it gives any away. Default 0 dB |
| | Speed | `share_speed_ms` | 50–3000 ms | all | The hand-over's time constant at Amount 1. Default 333 ms |
| | Share by ring time | `share_by_ring` | 0 or 1 | all | 1 (default): the receiving modes share in proportion to 1 / T60; 0: evenly |
| | Lowest band, highest band | `share_low_band`, `share_high_band` | band 0–21 | all | The bands that take part. Default 11 and 21 (1.13 kHz up) |
| Loud-band damping | Amount | `loud_damp_amount` | 0–4 | all | 0 (default) switches it off. See "Loud-band damping" below |
| | Threshold | `loud_damp_threshold_db` | −40 to 0 dB | all | As the cascade's: per band, relative to a velocity-1.0 BOW strike. Default −12 dB |
| | Tilt | `loud_damp_tilt` | −1 to +1 | all | Below 0 more effect on the low bands, above 0 on the high bands. Default 0 |
| Re-hit damping | Amount | `rehit_damp_amount` | 0–1 | all | 0 (default) switches it off. See "Re-hit damping" below |
| | Time | `rehit_damp_time_ms` | 1–50 ms | all | How long the damping takes. Default 10 ms |
| | Weight, per articulation | `rehit_damp_weights` | 0–2 each | all | One row per articulation of the preset, e.g. "Weight: BOW". Default 1 |

A slider's range widens to include a baked or loaded value outside it. Values for other presets are hidden.

On 14" HI HATS (`docs/PORT_MAP.md`, "Hi-hat") every per-cymbal value in the table acts as on the other presets, except those listed for other presets only and POSITION SPREAD: the ring length and ring length per band scale each band's envelope time after the kept onset (its strikes follow envelopes, not T60s), the MF and LF build-up and the edge wander count TIP as a bow strike and EDGE, FOOT and SPLASH as edge strikes (their positions 0.5 and 0.0), and the cascade and loud-band damping thresholds are relative to a closed TIP strike. The pedal and its choke are not tuning values: the openness comes from the pedal CC (`docs/UI_SPEC.md` section 9). TIP OPEN LEVEL, TIP OPEN TICK, RING FLOOR, FREE RING, TIP MODES, MAX OPEN, SPLASH WINDOW and SPLASH REOPEN are the hi-hat's own (below).

#### 14" HI HATS: the open tip and the ring floor

Three cymbal-wide values in the CYMBAL group, shown for 14" HI HATS only (approved by Kris, 2026-11-21; tuning values, not host parameters), so Kris can set by ear the open tip's level and stick attack against the edge, and how long the hats' quieter bands ring. Each takes effect for strikes struck after it changes, and a strike's openness is the pedal's at its note-on.

- **TIP OPEN LEVEL** (`hh_tip_open_level`, 0–100 %, the bake's 60 %). With the hats mostly or fully open the tip on the bow sounded weak and out of proportion to the edge (shoulder) at the same opening (Kris, 2026-11-21). The tip at an opening takes the EDGE's envelope there times the per-band level difference between the closed tip and the closed edge at that velocity (`docs/hihat_reference.py`, `HiHat.envelope`); in the captures that gap grows with velocity (the closed tip is about 4.5 dB under the closed edge at velocity 0.6 and 10.9 dB at 1.0: a tip on clamped hats barely gets louder), so on open hats a hard tip sat 7–8 dB under the edge at every opening. Each open knot's tip, at the knot's openness x, now uses (1 − value × x) × the difference; between the knots the interpolation makes it smooth in o. A closed strike (o = 0) is unchanged at any setting. Since the open modes change (2026-11-21, `docs/PORT_MAP.md`, "Hi-hat") the difference is smoothed first: per band it jumped by up to 13 dB, so the open tip takes its straight-line fit over the 22 bands (least squares on the band index), and TIP OPEN LEVEL scales that. The open tip also rings its open knot's own modes now, not the closed tip's.
- **TIP OPEN TICK** (`hh_tip_open_tick_db`, 0 to +12 dB, the bake's +4 dB). The TIP's stick click did not grow with the opening while the cymbal behind it got louder. It is raised by value × o dB.
- **RING FLOOR** (`hh_ring_floor`, 0–200 %, the bake's 100 %). PR #58 floored each band's decay rate at the median of the 22 band rates at that openness (`HiHat.rate`): that ended the long low tail, but it also shortened open hits, by up to about 3.5 dB at the PR #56 check points. Each band's rate is now at least value × the median, wherever the floored rates are used: TIP and EDGE's ring-on past their captured envelope, the opening's target, the choke's target and reference. 100 % is PR #58's floor; 0 % turns it off (the raw rates; PR #58's floor rule and choke from the highest opening stay); above 100 % shortens the tails further. FOOT keeps the raw rates.

#### 14" HI HATS: the open-hat options

Three more cymbal-wide values in the CYMBAL group, shown for 14" HI HATS only (approved by Kris, 2026-11-21; tuning values, not host parameters), so Kris can try them by ear: all three start off, and with them off the hi-hat plays bit for bit as before them. With the hats mostly or fully open (CC about 100–127), above all on TIP and at high velocities, the sound was phasey and unnatural; open hats should sound like a single cymbal ringing free (pedal up, the clutch clear of the bottom cymbal).

- **FREE RING** (`hh_free_ring`, on/off, the bake's off). The fully open capture (V7, the 1.0 knot) still has the bottom cymbal in it: its level pulses at about 1 and 4 Hz, its partials are short-lived (about 7,200 SPEAR tracks in 1.5 s, against about 1,700 for a closed hit), and the plugin rang all of that as one cymbal; only about 240 of its modes come from partials lasting 0.4 s or more, the top cymbal ringing. On, the 1.0 knot plays as that single free cymbal: its mode weights from `presets/hihat/data/hihat_weights_free.json` (`edge_open_100_free`: from the partials lasting at least 0.4 s, unit norm per band; Kris's data branch `presets-hihat-free`, its MD5 in `docs/BASELINE_MANIFEST.md`) and its stick envelope smoothed in the bake (`HiHat.free_envelope`): per band, in log amplitude, a 75th-percentile filter over 31 frames (centred, the edges repeated); the first 5 frames kept as they are; from frame 5 on each frame at most the one before it (a running minimum, frame 4 included), so the band never rises; values at the floor (under 1.5e-9) set to 0. Both versions are in the bake, so the switch acts from the next strike. Only strikes that use the 1.0 knot change (openness above 0.75); the shared per-mode T60s and `exc_norm` stay as they were. This is "version C" of the project session's renders.
- **TIP MODES** (`hh_tip_modes_db`, 0–20 dB, the bake's 0). Since the open modes change, an open TIP uses its open knot's modes scaled as a whole, so it favours no modes of its own and sounds like a quieter EDGE. Above 0, an open TIP knot's weights are multiplied per mode by r = (w_tip + 0.001) / (w_edge + 0.001), w_tip and w_edge the closed TIP's and closed EDGE's weights at the strike's velocity (interpolated over velocity as the closed knots are), r clamped to ±value dB; then each band is scaled back to the knot's own weights' norm in it. So the band levels stay and only which modes ring inside each band changes. Above about 1 kHz, where the closed and open hats share most modes, it brings over the tip's own mode emphasis; in the low bands the ratio is mostly near 1. With FREE RING on, it acts on the free weights at the 1.0 knot.
- **MAX OPEN** (`hh_max_open`, 75–100 %, the bake's 100 %). The openness the pedal reaches fully up, at CC 0 (since 2026-12-28, when CC 127 became closed; at CC 127 until then): o = (127 − CC) / 127 × value with the PEDAL lane standard, before the pedal's smoothing. Everything that uses the openness uses the scaled one: the knots, the choke, the opening, FOOT's thresholds, the hats' and the pedal's drawing. A change moves the pedal to where it asks for at the new scale.

Measured in memory (2026-11-21): at the defaults the hi-hat plays bit for bit as before (open and closed hits, a fast close firing FOOT, a closed hit opened and closed, random fast playing with the pedal moving); closed hits and FOOT are bit for bit at any setting (FOOT fired by a close from the top changes with MAX OPEN only because the pedal starts lower); FREE RING changes TIP and EDGE strikes above openness 0.75 only; TIP MODES leaves every band's norm as it was (to 1e-15) and EDGE untouched; at MAX OPEN 80 % CC 127 gives openness 0.800.

Starting points heard in the project session's prototype: 60 % with +4 dB brings a fully open tip to about 4 dB under the edge (5 dB at 60 % open), 80 % with +6 dB to about 3 dB under. Measured in memory (2026-11-21; a fully open TIP against a fully open EDGE at velocity 0.8, stick clicks on, the first 300 ms): −8.5 dB at 0 % and 0 dB, −4.2 dB at the bake's 60 % and +4 dB (−5.5 dB at 60 % open), −2.7 dB at 80 % and +6 dB. The click itself rises by exactly value × o (+4.0 dB fully open, +2.0 dB half open); over the first 300 ms that adds less than 0.1 dB. At 0 %, 0 dB and 100 % the hi-hat plays bit for bit as before them.

#### 14" HI HATS: the foot splash

Two cymbal-wide values in the CYMBAL group, shown for 14" HI HATS only (approved by Kris by ear on 2026-11-25, from the project session's renders of a prototype in a copy of `FastEngine`, "B sounds right"; tuning values, not host parameters). A foot splash is the pedal pressed down quickly and let up: the hats close briefly, open, and ring with the foot up. The pedal alone plays it, with no note or row (Kris: "pedal only"). After a FOOT, the splash is armed until the FOOT's time + SPLASH WINDOW; if the pedal's smoothed openness reaches SPLASH REOPEN within that time, a SPLASH strike is struck there, at the FOOT's velocity (`docs/PORT_MAP.md`, "Hi-hat", "The foot splash").

- **SPLASH WINDOW** (`hh_splash_window_ms`, 50–400 ms, the bake's 150 ms; since 2026-12-28 50 ms in the three hi-hats' tuning blocks, with REOPEN 50 % and FOOT RE-ARM 30 %: `docs/PORT_MAP.md`, "Hi-hat", "A real pedal"). Why 150 ms: at 250 ms, open/closed 8ths at 120 bpm (EDGE open on the "and", the pedal closing on the beat and reopening for the next "and") fired splashes Kris wouldn't want; at 150 ms and 100 ms they played identically to before the splash.
- **SPLASH REOPEN** (`hh_splash_reopen`, 5–80 %, the bake's 25 %). The smoothed openness that plays the splash.
- **FOOT RE-ARM** (`hh_foot_rearm`, 10–80 %, since 2026-12-28; absent: 15 %, the bakes' `hihat.foot.rearm_above`, which the engine used until then and which the bake loader still reads and checks). After a FOOT, the smoothed openness the pedal has to reach before the next close fires another FOOT: a foot bouncing after closing (16–19 % open in the owner's FD-9 takes) re-armed it at 15 % and chicked twice. From the next pedal move; saved in tuning files and written by `tools/apply_tuning.py`.

Both take effect from the next FOOT (a splash already armed keeps the values it was armed with). They are saved in tuning files and `tools/apply_tuning.py` writes them. SPLASH's own articulation values (level, velocity curve, brightness vs velocity, band gains, attack, onset shift; no stick click) show and act as FOOT's do.

#### Ring length

**Ring length** multiplies the baked T60 of every mode (`t60_scale`), so every strike rings that much longer or shorter. A change rebuilds the engine when the slider is released ("The values" above).

**A slot's own envelope data (20" MEDIUM NOVA RIDE's BOW2, since 2026-11-28; `docs/PORT_MAP.md`, live-engine decision 25).** A BOW2 strike that is not an edge strike (edge fraction 0.1 or less, BLEND POSITION 2 at or near the bow) follows BOW2's own envelope data as an edge strike follows the edge's. Its own window (10.1 s), velocity remap exponent (0.5), frame-decay restart (off) and, since revision 3, its own level per velocity (`level_db_by_velocity`, 11 points, on top of the level law; `docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2") are fixed in the bake. NOVA's `bow_shoulder` has no velocity curve in the bake: the level table replaces it. A `bow_shoulder` velocity curve set later on the TUNING page applies on top of the table, as any curve applies on top of a slot's level (the curve scales the strike's calibration, the table its NPZ level: they multiply). Fixed in the bake: EDGE ONSET ENVELOPE, `edge_band_env_onset_s` (the window), `edge_velocity_remap_exponent`, `edge_frame_decay_restart` and EDGE VOICE FROM BOW act on the edge's data only. What acts on BOW2's strikes as on any strike: its level, velocity curve, excitation and attack band gains, brightness, stick click and onset shift (BOW2's articulation), and, on its envelope as on the edge's, the ring length, the ring length per band and the kept onset (`edge_ring_keep_ms`, below). With BLEND POSITION 2 towards the edge (edge fraction above 0.1) a BOW2 strike becomes the edge and takes the edge's data and values.

**Edge strikes with a band envelope.** On 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH, an edge strike's level follows its recorded NPZ band envelope for the envelope window (EDGE ONSET ENVELOPE on), not its T60. The T60 alone changes only its 20 ms in-frame decay and its ring after the window. So the ring length also scales the envelope in time, after a kept onset:

- **The factor.** Each envelope band has a ring factor x = ring length × that band's **Ring length per band** (below). An envelope band takes the per-band value of the one-third-octave band its middle mode is in, as for the onset shift; on Nova, Stine, Bettis, Raven, Paper Thin, Dark Crash 18 and Crash 16 that is the band of the same number. 22" SWISH's 20 envelope bands are its own, so there the values of the 225–283 Hz, 898–1131 Hz, 7.2–9.1 kHz and 9.1–11.4 kHz bands reach no envelope (they still set those modes' T60).
- **The kept onset.** The envelope's first k ms play as recorded, so the attack keeps its timing. k is **Kept onset** (`edge_ring_keep_ms`, 0–300 ms, default 60 ms), in the CYMBAL group under Ring length.
- **The time scale.** After the kept onset k, the envelope is read x times slower: at time t after the strike it plays the recording's k + (t − k) / x. At ×2 everything after k takes twice as long: the bloom, the recorded flutter and the decay. At ×0.5 it takes half as long. The levels are the recording's; only their timing changes.
- **With the onset shift.** The envelope time is (t − delay) × speed, as before; the ring length then scales that time after k.
- **The window.** With a factor above 1 the envelope is stretched and may still be sounding when the window would end. The strike's window is then the **Window** times the largest factor of its bands, at most ×2: at ring length ×2, 22" RAVEN MEDIUM-THIN RIDE's 9.2 s window becomes 18.4 s. With no factor above 1 the window is unchanged.
- **The 20 ms in-frame decay** is unchanged. It follows the modes' T60, which the ring length scales too. **20 ms frame-decay restart** switches it off.
- **When.** Each strike takes the factors and the kept onset when it is struck, like the onset shift. A change applies from the next strike.
- **At ×1** in every band nothing changes, whatever the kept onset: every preset plays exactly as before.

Where a band's envelope data end before the window, its last frame is held until the window ends, as before. The data end at k + (data length − k) × x after the strike. At ring length ×0.5 that is about halfway: 22" RAVEN MEDIUM-THIN RIDE's 8.7 s of data end at 4.4 s and hold to 9.2 s. At ×2 they end at 17.3 s and hold to 18.4 s. Most last frames are 0 (`docs/PORT_MAP.md`, live-engine decision 20). At the window's end the strike's ring continues from what each mode plays there and decays at its T60 from that level (live-engine decision 30), so a band at 0 stays silent and nothing steps.

On every other strike the ring length acts through the T60 alone.

#### Ring length per band

Each of the 22 one-third-octave bands of the band gains has a ring-length multiplier, ×0.25 to ×4 (default ×1). It multiplies the T60 of every mode in the band, on top of **Ring length**: T60 = baked T60 × ring length × the band's multiplier. Modes belong to bands by their frequency, as for the band gains. It acts on every articulation: the T60 belongs to the mode, not to the strike. On an edge strike with a band envelope it also scales the envelope's time after the kept onset, with the factor ring length × the band's multiplier ("Ring length" above).

In the panel it is the **RING LENGTH PER BAND** row in the CYMBAL group: 22 vertical sliders on a logarithmic scale with ×1 in the middle, numeric entry, a per-band reset and FLAT (every band to ×1).

A change applies live, at the next control point (about 2.8 ms). The new decay coefficients are computed off the audio thread and handed over; there the ringing state is re-anchored, as a strike does without its contact, and every ringing strike decays at the new rates from that sample. Nothing steps. A band envelope keeps the factors of its strike; the change reaches the envelopes of the strikes after it. With every band at ×1 nothing changes and nothing is computed.

#### Hit variation

Since FIXED PHASES went on by default (2026-12-08, #110; "Fixed phases (test)" below) every strike starts each mode at the same phase, fixed per preset, so identical hits sound nearly identical. With FIXED PHASES off every strike draws fresh random mode phases, so the beating of close modes and the attack's fine texture change from hit to hit (and the stereo image jumps with them). Either way a mode's level is fixed by the row, the velocity, the stick and the BLEND POSITION knobs: eight identical 22" RAVEN MEDIUM-THIN RIDE bow tip hits, with random phases, differ by 0.56 dB in level and 0.07 dB in a typical band (2026-10-31), and repeated hits sound like copies. On a real cymbal most of the difference between hits comes from where the stick lands, which the engine models through the strike position. **HIT VARIATION** (the HIT VARIATION group, below CYMBAL; not host parameters; approved by the owner, 2026-10-31, who chose the amounts by ear) moves each strike's position and velocity a little: with the defaults (position ±0.04, velocity ±3 %, version B of three 22" RAVEN MEDIUM-THIN RIDE renders) the eight hits differ by 1.2 dB in level and 0.33 dB in a typical band.

It is one cymbal-wide setting and applies to every articulation of every preset (bell, bow, edge, center and the shoulder copies) and to every row of the editor. Since 2026-12-08 it also varies how each mode is excited where the stick lands (STICK SCATTER, PLATE THICKNESS and BRIGHTNESS SPREAD, below; off at their defaults). When it is on, each strike draws two numbers, before anything else in the strike:

- **Position**: p′ = p + U(−s, s), with p the strike's position after the BLEND POSITION knobs and s the POSITION SPREAD.
  - **Mirrored at the ends**: below 0, p′ = −p′; above 1, p′ = 2 − p′. The EDGE rows (0.0) and bell rows (1.0) vary inward instead of sticking at the end.
  - **Never crosses 0.45**: a strike at p ≥ 0.45 stays at 0.45 or above, one below 0.45 stays below it (at most the double just under 0.45). So it stays on the same side of the bow ↔ edge switch, the edge fraction's 0.1 (`docs/PORT_MAP.md`, live-engine decision 22): a bow hit never becomes an NPZ or envelope edge hit, nor the reverse.
  - p′ replaces p wherever the strike uses its position: the position weights, the edge and bell fractions, the NPZ coupling and band envelope, the onset ramp, the stick click weights and the contact.
- **Velocity**: v′ = v · (1 + U(−d, d)), with v the engine's velocity (after the Velocity Sensitivity knob) and d the VELOCITY SPREAD, at most 1. v′ replaces v wherever the strike uses its velocity: its level, the velocity tables, the NPZ velocity, the envelopes, the onset layers, the stick click and the velocity curve.

The two numbers come from a random sequence of their own, not the engine's: the mode phases and the stick click's noise draw what they drew before. It is seeded from the bake's strike-phase seed and a constant, so a preset plays the same variation each time it is loaded, and offline renders repeat; presets whose bakes share a seed (22" SWISH and 20" MEDIUM NOVA RIDE; 20" THIN FLAT RIDE, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH) get the same sequence. Nothing is allocated or locked on the audio thread. A change of the switch or a spread applies from the next strike. The hit display shows the row's position and velocity before the variation; the LAST HIT meter gives the velocity before the variation, with the level the varied strike played.

Two consequences of the rules, measured in memory (2026-10-31; trims unchanged):

- **The bell rows get louder on average.** A strike at an end can only move inward, so the bell rows (1.0) take in some of the bow's modes. Over 48 strikes at velocity 1.0 (NOVA 0.9), each against the same strike without the variation: NOVA's BELL2 at BLEND POSITION 1 = 0 +1.8 dB and BELL +1.0 dB, 22" RAVEN MEDIUM-THIN RIDE's BELL and BELL_SHOULDER +0.75 dB, HAMMERED's BELL +0.4 dB. Every other row moves by 0.3 dB or less (BOW −0.1 to −0.3 dB, partly because a velocity of 1.0 can only go down).
- **The stick click can come in.** Where an articulation's click weight is 0 at its position, a varied strike can get a quiet click: on 22" SWISH, BOW2 at BLEND POSITION 2 = 100 % strikes the bow articulation (bow weight 1, edge weight 0) at 0.0, and moved inward to at most 0.04 it clicks with a weight of at most 0.08. That click's noise comes from the engine's random sequence, so every later strike's phases are drawn further along it than without the variation.

With HIT VARIATION off, every preset plays bit for bit as it did before it existed.

**Stick scatter and brightness spread** (2026-12-08; `docs/PORT_MAP.md`, live-engine decision 37). POSITION SPREAD barely changes a bow hit and does nothing to an envelope (edge) strike's band levels, and VELOCITY SPREAD is mostly loudness. Each mode's pattern near the strike point is a standing wave a few millimetres to a few centimetres long, so a stick that lands a little off its spot excites each mode more or less, some with the other polarity; and the stick's angle and the part of its tip that lands make each hit a little brighter or darker. These three values play that, while HIT VARIATION is on, on every articulation of every preset (14" HI HATS included) and every strike path: the bank's, an entry's own modes (20" THIN FLAT RIDE's RIM), NPZ and band-envelope (edge) strikes, the twins (DOUBLETS) and the hi-hat's. They are rows of the HIT VARIATION group, after VELOCITY SPREAD, shown on every preset.

- **STICK SCATTER** (`hit_scatter_in`, 0–2.00 in, default 0): σ, the spread of where the stick lands: its offsets dx and dy are σ × N(0, 1) each (σ in metres = value × 0.0254).
- **PLATE THICKNESS** (`plate_thickness_mm`, 0.40–3.00 mm, default 1.00): h, the plate under a bow strike. Where the strike lands scales it: × 0.8 below position 0.45 (the edge rows, and RIM, which counts as the edge as it does for the sizzle chain), × 2.0 above 0.8 (the bell, and the center rows, which the sizzle chain counts as the bow), × 1 between, with the strike's position after POSITION SPREAD. On 14" HI HATS × 1 on the TIP path (TIP, BELL, BELL_SHOULDER and BOW_SHOULDER) and × 0.8 on EDGE, FOOT and SPLASH. It does nothing while STICK SCATTER is 0.
- **BRIGHTNESS SPREAD** (`hit_brightness_spread_db`, 0–2.00 dB/oct, default 0): b, the spread of each hit's tilt above 1 kHz.

The rules, per strike:

- **Draws:** three numbers, dx, dy and z in that order, from a random sequence of their own (seeded from the bake's strike-phase seed with constants of its own; POSITION and VELOCITY SPREAD's sequence and the strike phases draw what they drew before), on every strike while STICK SCATTER or BRIGHTNESS SPREAD is above 0, and none while both are 0. z is N(0, 1) limited to ±3.
- **Per mode, fixed per preset** (every lane: the bank's modes, then the twins): q = √(ω / κ), with ω the mode's frequency in rad/s and κ = √(E / (12 ρ (1 − ν²))) = 1097.8 m/s (bronze: E 110 GPa, ρ 8600 kg/m³, ν 0.34); β, the direction of the mode's pattern at the strike point, uniform in [0°, 180°); ψ, where the strike point sits in it, uniform in [−60°, +60°]. β and ψ come from a fixed hash of the mode's index (nothing random), the same on every load.
- **Scatter** (STICK SCATTER above 0): k = q / √h, the mode's bending wavenumber (h in metres); x = k (dx cos β + dy sin β); the mode's coupling × g = (cos x + tan ψ sin x) / √(½ (1 + e^(−2k²σ²)) + tan²ψ · ½ (1 − e^(−2k²σ²))). The divisor is g's root mean square over the scatter, so **each mode's average energy over many hits stays as tuned**. At σ = 0, g = 1. g can be negative: the mode's polarity flips on both channels alike, so it keeps its place in the stereo image (SPACED STEREO's phases are unchanged). The higher the mode, the shorter its pattern and the more it varies; a thicker plate (and the bell) varies less.
- **Brightness** (BRIGHTNESS SPREAD above 0): a mode above 1 kHz, with s = b · log2(f / 1 kHz), × 10^((z s − 0.1151 s²) / 20); below 1 kHz × 1. The second term (s² ln 10 / 20) keeps each mode's average energy over many hits as tuned. f is the mode's frequency in the bake (a twin's: its parent's, as for the brightness vs velocity).
- **What it leaves:** the stick click and the sizzle chain's own noise are untouched (the chain's drive follows the strike's coupling, as always). Nothing is allocated or locked on the audio thread: one pass over the modes per strike, nothing per sample. A change applies from the next strike.
- **Defaults:** at 0, 1.00 and 0 every preset plays bit for bit as before (`tools/cymbalis_identity/run.sh`, every preset, also with PLATE THICKNESS changed), and with HIT VARIATION off whatever they are.

Measured in memory (2026-12-08, 20,000 strikes each; no audio): each mode's mean g² stays within 2 % of 1 at STICK SCATTER 0.25 and 1.00 in on 20" THIN FLAT RIDE (BOW and EDGE, with and without its 531 twins) and 20" MEDIUM NOVA RIDE (BOW), and within 0.3 % at BRIGHTNESS SPREAD 1 dB/oct (the modes above 1 kHz); the worst lane in each case is in `docs/PORT_MAP.md`, decision 37. Limiting z to ±3 takes a little off the top modes' average: at 1 dB/oct about 0.3 % at 10 kHz and 0.6 % at 20 kHz, at 2 dB/oct 3 % and 8 % (−0.36 dB).

#### Zero start (test)

**A test build's switch, pending the owner's decision** (2026-12-01; `docs/PORT_MAP.md`, "ZERO START"). Either zero start becomes how every strike works and the switch goes, or this branch is closed. **Note on the TUNING page:** "Test: each new strike starts every mode where its output is zero (polarity random), so a strike never makes the output jump. Off = as before." It is the first row of the CYMBAL values.

- **Why:** every strike starts each mode at a random point in its cycle (its strike phase), so the output jumps on the strike's sample. The attack's top end normally hides the jump. With BRIGHTNESS turned down, the tilt cuts that top end and its boost below 1 kHz enlarges the jump (STINE's modes around 30 Hz get +11 to +28 dB), and the jump becomes a click, far left or far right as a few boosted low modes with random stereo picks dominate it.
- **On:** each strike gives every mode the coupling it gives now (the same magnitude: excitation, velocity tables, position weights, band gains, brightness, level, NPZ coupling and level), at the phase where the mode's output at the strike's sample is exactly zero. Of the two such phases, the one on the side of the phase the strike draws today (the sign of its sine), so every random stream draws as before and each mode's polarity still changes from hit to hit. Every strike path: the bow and bell strike, an edge strike's NPZ coupling, a slot's own envelope data (NOVA's BOW2), the contact phase (20" MEDIUM NOVA RIDE, 22" SWISH), and the hi-hat's strikes (FOOT and SPLASH included). Modes already ringing are untouched. The energy cascade is untouched too: what it adds ramps in from zero over a control block, so it never jumps.
- **With DOUBLETS** (20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 24" EXTRA PAPER-THIN RIDE): a strike's twins start at zero too, each on the side of its own drawn phase.
- **Off:** every preset plays bit for bit as before (the default). A file or session at off has no `zero_start`.

#### Merge fade (test)

**A second test switch, pending the owner's decision** (2026-12-01; `docs/PORT_MAP.md`, "ZERO START and MERGE FADE"), the row after ZERO START. Either it becomes how the engine works and the switch goes, or it is dropped. **Note:** "Test: when 24 strikes ring and two that still follow their envelopes must be merged, their level moves to the merged level over one control block instead of at once, so the ring doesn't jump. Off = as before."

- **Why:** the engine keeps 24 strikes apart. A strike that follows a band envelope (every preset's EDGE, 20" MEDIUM NOVA RIDE's BOW2) never settles, so in steady edge playing the pool fills with them, and each new strike then merges the two oldest and drops what is left of their envelopes. Their level switched at once, at the new strike's sample: a click on the hit every so often, far left or far right, worst with brightness turned down.
- **On:** that merge happens as before, but over the control block that starts there (126 samples at 44.1 kHz, 240 at 96 kHz, on presets with edge data; at the end of the contact on presets with one) the two strikes' level moves linearly from what they had to the merged level. From the end of that block everything is as without the switch. The new strike is untouched. Merges of two settled strikes, the rare "reuse the oldest" path and the hi-hat's pool (never merged) are as before.
- **Since the forced-merge hand-over** (2026-12-03, `docs/PORT_MAP.md`, live-engine decision 31): each envelope strike of the pair is first handed to its ring at what it plays, so the merged level is what the two strikes played and without the switch the merge steps little more than a strike that merges nothing (`ride40`, the worst step against the typical movement: 22" SWISH 7.1× → 0.1×, 20" THIN FLAT RIDE 1.6× → 0.2×). With the switch on the steps are as before.
- **The two switches are independent:** either one on its own, or both.
- **With DOUBLETS:** the twin lanes fade with their strike, over the same block.
- **Off:** every preset plays bit for bit as before (the default). A file or session at off has no `merge_fade`.

#### Fixed phases (test)

**A third test switch, on by default since 2026-12-08** (2026-12-06, from the project session's stereo study; `docs/PORT_MAP.md`, "FIXED PHASES" and live-engine decision 36), the row after MERGE FADE. The switch stays, so the old behaviour is one click away. **Note on the TUNING page:** "Test: every strike starts each mode at the same phase, so repeated hits keep their stereo image. Default on; off = the old behaviour."

- **Why:** every strike draws a new random start phase for each mode. Each mode has its own left and right gains (opposite in sign on about half of them), so two close tones on different sides add up differently on every hit and their image moves left and right from hit to hit; 20" THIN FLAT RIDE's edge is the worst.
- **On:** each preset has one fixed start phase per mode, drawn once when it loads, uniform over the bake's phase range, from a stream of its own (seeded from the preset's strike-phase seed, as HIT VARIATION's stream is): every preset has its own set, the same every time. Each twin lane (DOUBLETS) has one of its own. Every strike gives each mode the coupling it gives now (the same magnitude) at the phase where the mode's output at the strike's sample is at its fixed phase: the wander phase there is taken out, as ZERO START takes it into account. The strike's random draws still happen, so every random stream (strike phases, twins, HIT VARIATION, the stick click, the noise layer, the chain) draws as with the switch off. Every strike path: the bow and bell strike, an edge strike's NPZ coupling, a slot's own envelope data (20" MEDIUM NOVA RIDE's BOW2), an entry's own modes (20" THIN FLAT RIDE's RIM), the contact phase (20" MEDIUM NOVA RIDE, 22" SWISH), the twins and the hi-hat's strikes (FOOT and SPLASH included). Strikes already ringing are untouched: a change of the switch acts from the next strike.
- **With ZERO START also on:** each mode starts where its output is zero, at ZERO START's phase, on the side given by the sign of its fixed phase's sine, so its polarity is fixed too.
- **Not changed:** magnitudes, the left and right gains, the stereo values, the wander, the decay, merges, HIT VARIATION (position and velocity still vary from hit to hit), the stick click and the noise layer (noise, not modes), and the phase the energy cascade gives a mode it brings in.
- **The jumping it removes** (in memory, the project session's measure: ten identical hits at 0.7, 6 s apart, third octaves 283 Hz–9 kHz, 0.1–0.9 s after each hit, the standard deviation over the hits of each band's left-minus-right level, averaged over the bands; HIT VARIATION as baked; dB):

  | Preset | EDGE off | EDGE on | EDGE off, wander depth 0 | EDGE on, wander depth 0 | BOW off | BOW on | BOW off, wander depth 0 | BOW on, wander depth 0 |
  |---|---|---|---|---|---|---|---|---|
  | 20" THIN FLAT RIDE | 0.55 | 0.25 | 0.42 | 0.02 | 0.37 | 0.08 | 0.35 | 0.01 |
  | 20" MEDIUM NOVA RIDE | 0.26 | 0.03 | 0.26 | 0.02 | 0.13 | 0.03 | 0.13 | 0.03 |
  | 20" PAPER-THIN RIDE | 0.20 | 0.16 | 0.13 | 0.01 | 0.05 | 0.04 | 0.01 | 0.01 |
  | 22" SWISH | 0.40 | 0.32 | 0.20 | 0.04 | 0.14 | 0.09 | 0.08 | 0.01 |
  | 22" RAVEN MEDIUM-THIN RIDE | 0.32 | 0.03 | 0.32 | 0.03 | 0.15 | 0.00 | 0.15 | 0.00 |
  | 24" EXTRA PAPER-THIN RIDE | 0.60 | 0.36 | 0.45 | 0.01 | 0.36 | 0.10 | 0.29 | 0.00 |
  | 16" THIN CRASH | 0.47 | 0.21 | 0.38 | 0.01 | 0.14 | 0.05 | 0.10 | 0.00 |
  | 18" MEDIUM-THIN CRASH | 0.40 | 0.33 | 0.28 | 0.01 | 0.37 | 0.10 | 0.33 | 0.01 |

  14" HI HATS, TIP: closed 0.89 → 0.03, half open (pedal 0.5) 0.41 → 0.00 (no wander). 20" THIN FLAT RIDE's figures are the project session's (0.55 / 0.25 / 0.42 / 0.02 and 0.37 / 0.08 / 0.35 / 0.01).
- **What is left on the edge is the wander:** the wander phase is taken out at the strike, but it keeps moving after it, differently on every hit, most after an edge strike on the presets with edge wander (edge wander depth 3.0, wander rate 7 Hz: 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 24" EXTRA PAPER-THIN RIDE and the two crashes). With the switch on and wander depth at 0 the jumping falls to 0.00–0.04 dB everywhere. 22" RAVEN MEDIUM-THIN RIDE and 14" HI HATS have no wander; 20" MEDIUM NOVA RIDE's (depth 1.0 at 1.5 Hz, no edge part) moves too little within the window to show.
- **What else changes when on** (in memory, `docs/PORT_MAP.md`, "FIXED PHASES"):
  - **Repeated hits into a ringing cymbal:** a new strike now meets each ringing mode at a phase set by the time since the last strike, not at random, so the level of closely repeated hits depends on their timing. Two BOW hits 0.25 s apart: 20" MEDIUM NOVA RIDE −1.3 dB against off, 0.24 s apart +1.0 dB, 0.26 s +0.9 dB; 22" RAVEN MEDIUM-THIN RIDE −1.2 dB at 0.25 s. Over varied playing it averages out: a 40 s playing at six tempos (0.88–1.12 × 120 bpm, ±5 ms of timing) is within ±0.15 dB of off on every preset (single playings up to ±0.4 dB); on a strict 120 bpm grid −0.32 to +0.67 dB. Isolated hits: within 0.16 dB.
  - **The lowest octaves' left/right likeness** (141–566 Hz, few modes): with the switch on it is that of the preset's one fixed set instead of an average over hits. From 566 Hz up within ±0.06 of off on every preset (the six-tempo playing); below, up to 0.14 on 18" MEDIUM-THIN CRASH (141 Hz octave), 0.11 on 24" EXTRA PAPER-THIN RIDE, 0.14 on 20" MEDIUM NOVA RIDE (283 Hz), 0.07 on 22" SWISH, just over 0.06 on 22" RAVEN MEDIUM-THIN RIDE, 0.17–0.21 on 14" HI HATS. Its size and sign depend on the set drawn, not on the switch as such (another set moves 18" MEDIUM-THIN CRASH's 141 Hz octave by −0.23 instead of +0.14).
- **Off:** every preset plays bit for bit as before the switch (the default until 2026-12-08). Saving writes `fixed_phases` always, true or false ("On by default" below for old files and sessions).

#### Stereo

How stereo works: every mode has a fixed left and right gain from the bake (the pick vectors `pick_l`, `pick_r`, random from the preset's seed, signed; on 20" MEDIUM NOVA RIDE, 575 of them are baked instead, so that its edge sits in the cymbal's stereo field: `docs/PORT_MAP.md`, "NOVA RIDE edge v2"). The engine-only stereo values ("Engine-only stereo values" below) change them.

- **Modes and bands.** Modes belong to the 22 bands by their frequency, as for the band gains.
- **A mode's baked gains** are a level, sqrt(L² + R²), and a position from −1 (hard left) to +1 (hard right): atan2(|R|, |L|) / (π/4) − 1. The baked positions lie within about L31 to R30.
- **Its new position** is the band's pan + its baked position × the band's width × the overall width, clamped to hard left / hard right.
- **Its new gains** are level × cos and level × sin of (new position + 1) × π/4 (constant power: the level stays), each with the sign of its baked gain.
- **Width 0 %** puts every mode of the band at the pan point; **100 %** at centre pan gives the baked gains exactly (the engine uses them as they are); **200 %** doubles the spread.
- The width scales each mode's whole baked position, the band's own mean offset with it (a band's mean baked position is near centre but not at it: mostly within L5 to R5, up to 9, and L24 for a band of Hammered Thin Ride that has one mode). So at centre and 100 % nothing changes, at 0 % every mode is at the pan point, and the spread around the band's mean doubles at 200 %.

**Live.** When the gains change (SPACED STEREO switched; until 2026-12-08 also a STEREO row moved), the TUNING page computes every mode's gains (off the audio thread) and sends them with the other values. The engine takes them at the next control point of the free phase and moves every ringing mode's gains to them linearly over that control block (about 3 ms), so nothing steps. A change that arrives while a strike's contact is running (a few ms) waits for its end. If a strike lands inside such a ramp, the gains stay where the ramp got to and the rest of the move follows the contact. While nothing rings, new gains apply at once. Outside a ramp block the engine renders exactly as before: no per-sample cost.

**The right-channel high-pass is removed** (2026-12-08; `docs/PORT_MAP.md`, live-engine decision 36). Python's render filters the right channel alone at 120 Hz (`_hp(out[:,1], 120)`); the plugin carried it over as a switch and a frequency (20–300 Hz) and now plays both channels as the engine renders them, the right with its low end as the left. Sessions, tuning files and bakes that hold its keys, `right_highpass` and `right_highpass_hz`, load and ignore them; nothing writes them, and `tools/apply_tuning.py` notes them as ignored. A preset that had it switched off plays bit for bit as it did.

##### Engine-only stereo values (not on the TUNING page)

Since 2026-12-08 (`docs/PORT_MAP.md`, live-engine decision 36) the TUNING page has no STEREO group: its PAN and WIDTH rows and the overall width are gone. The engine keeps the three values unchanged, at centre and 100 % in every bake:

| Value | Key | Range | What it does |
|---|---|---|---|
| Pan per band | `stereo_pan_bands` | 22 values, −100 (L100) to 100 (R100) | The pan point of the band's modes (the model above). Default centre (0) |
| Width per band | `stereo_width_bands` | 22 values, 0–200 % | The spread of the band's modes around the pan point. Default 100 % |
| Overall width | `stereo_width` | 0–200 % | Multiplies every band's width. Default 100 % |

- **What they do:** `stereoGains` (`plugin/dsp/Tuning.cpp`) gives every mode a level position by its band, as above (constant power, signs kept). With SPACED STEREO on, a mode's width, its band's × the overall, also scales its spacing (w in "Spaced stereo (test)" below: 0 % is mono, 200 % doubles it). At centre and 100 % the engine plays the baked gains exactly.
- **Where they live:** `CymbalTuning::panBands`, `widthBands` and `stereoWidth` (`plugin/dsp/Tuning.h`); `stereoGains` and `applyTuning` (`plugin/dsp/Tuning.cpp`), which recomputes the left and right gains when they differ from the bake's; the live path that sends new gains to the engine (`shared/cymbal/CymbalInstrument.cpp`, used by SPACED STEREO's switch); the bake loader's `stereo` block (below).
- **How to set them:** from code, in a `CymbalTuning`, or from a bake's tuning block (the keys above; the loader checks their ranges). Tuning files and sessions never write them, and a file or session that holds them (from a build with the STEREO rows) loads without a message and keeps the bake's values: on the TUNING page, from a session and in `tools/apply_tuning.py`, which notes a file's non-default ones as ignored.
- **In the bake.** The loader still reads a bake's `stereo` block (`gain_l`, `gain_r`, checksummed like the other arrays) and plays those gains as they are, a lean build (`CYMBALIS_WITH_TUNING` OFF) too; it needs the stereo values in the tuning block and checks that each gain pair keeps the level and signs of its pick vector entries. `pick_l` and `pick_r` stay as baked: the loader still regenerates them from the seed (all but the modes the bake lists as having baked picks or as added). No bake has a `stereo` block or stereo values today. `tools/apply_tuning.py` keeps a bake's own and no longer writes them from a tuning file.

##### Spaced stereo (test)

**A fourth test switch, on by default since 2026-12-08** (2026-12-07; `docs/PORT_MAP.md`, "SPACED STEREO" and live-engine decision 36), the row after FIXED PHASES. It is independent of FIXED PHASES: SPACED STEREO sets how each tone sits between the channels, FIXED PHASES keeps the image still from hit to hit; either can be on alone, or both. The switch stays, so the old behaviour is one click away. **Note on the TUNING page:** "Test: each tone gets a fixed left/right phase difference set by the cymbal's size, as a spaced pair of mics hears it; levels stay. Default on; off = the old behaviour."

- **Why:** a mode's left and right gains (above) are real numbers with random signs, so each mode plays either exactly together in the two channels or exactly opposite. Where a few modes carry an octave, the whole octave can play nearly opposite: 20" MEDIUM NOVA RIDE's edge is −0.91 alike at 283–566 Hz and loses 13 dB of that octave in mono. A spaced pair of mics over a real cymbal hears each tone with a small time difference instead: the low tones nearly together, the high ones scattered.
- **On:** every mode (the bake's modes, 20" MEDIUM NOVA RIDE's added modes, the DOUBLETS twins) keeps its two levels, |gain_l| and |gain_r| after the engine-only stereo values, and gets a fixed delay between the channels, τ = (2u − 1) × τmax × w:
  - u, from 0 to 1, is a fixed hash of the mode's index in bake order (a twin takes its parent's index);
  - τmax = s × D / (2 × r × c): a pair s = 0.80 m apart, r = 1.00 m from the cymbal, c = 343 m/s, and D the cymbal's diameter from the bake's geometry block (`docs/BUILDS.md`): 414.7 µs at 14", 473.9 at 16", 533.2 at 18", 592.4 at 20", 651.7 at 22", 710.9 at 24";
  - w is the width of the mode's band (its frequency's band of the 22, as for the band gains) × the overall width: 0 % is mono (left = right), 200 % doubles the spacing. PAN stays a level move only.
  - The mode's phase difference is φ = 2π f τ, f its own oscillator frequency (a twin's own). Left = |gain_l| Re(z e^{+iφ/2}), right = |gain_r| Re(z e^{−iφ/2}), z the mode's state.
- **Every output path** takes it: the ring, the kinks, the contact, the rotated contact, the gain ramps, the lane moves and the hi-hat. The skip test and the output bounds use the levels, as before. The sizzle chain's resonators on a mode take that mode's levels and φ (each from two taps of its own state; "Sizzle chain" below); the chain's level calibration is as before.
- **Unchanged:** every mode's level, decay and wander, the strike phases and every random stream, the merges and the pool.
- **Live:** switching it, or a width change while it is on, moves every ringing mode's gains over one control block as any stereo change does (above), and the sizzle chain's mix over 3 ms: no click.
- **With ZERO START:** zero start keeps its rule (the mode's output without the delay is zero at the strike's sample), so with both on a strike's first sample is no longer zero in each channel (`docs/PORT_MAP.md`, "SPACED STEREO", for the figures).
- **In the bake:** a tuning block without `spaced_stereo` gives on; `tools/apply_tuning.py` writes it always, true or false ("On by default" below). The `stereo` block's gains stay the signed gains: the plugin takes their levels and works out the phases when it loads the bake.
- **Off:** every preset plays bit for bit as before the switch (the default until 2026-12-08). Saving writes `spaced_stereo` always, true or false.

##### On by default: FIXED PHASES and SPACED STEREO

Since 2026-12-08 both switches are on by default on every preset (live-engine decision 36). No bake data changed: the default is the plugin's.

- **A new session, RESET ALL:** both on (a bake's tuning block without the key gives on; none of the nine bakes has one).
- **Saving** (tuning files and a session's stored tuning): `fixed_phases` and `spaced_stereo` are always written, true or false, in `cymbal` and in `effective`. ZERO START and MERGE FADE keep their rule (written only when on).
- **Old files and sessions:** a tuning file, or a session whose stored tuning has no key, loads that switch off: it was made before the default went on, with the switch off. A session with no stored tuning (the preset as baked) gets the defaults, on.
- **`tools/apply_tuning.py`** writes both keys into the bake's tuning block, true or false. A file with the key sets it; a file without it leaves the bake's value (on unless the block says false) and prints that the file didn't say.

#### Edge voice from bow

On the presets with NPZ edge data, an edge strike's per-mode levels are the NPZ velw table, made by matching the recorded edge partials to the preset's modes. Those partials are dense and drift, so they land on other modes than the bow's. The edge's onset and band levels are right (Kris), but its tail rings on a different set of modes, so it sounds like a different cymbal. Of the 20 longest-ringing modes (coupling × √T60), the edge shares with the bow 9 on 20" PAPER-THIN RIDE (the closest by ear; 8 before its refit, 2026-12-02), 0 on STINE (2 before its refit, 2026-12-02) and 1 on 22" SWISH (2 with its refit data version 2, 0 before its refit, 2026-12-02).

**EDGE VOICE FROM BOW** (`edge_voice_from_bow`, 0–100 %, in the EDGE ENVELOPE group below EDGE ONSET ENVELOPE; not a host parameter; approved by Kris, 2026-10-29) gives the long-ringing modes of each envelope band the bow's pattern and leaves the short-ringing ones the edge's, so the crash and the onset stay as recorded. Each band keeps its level at every NPZ velocity and the envelopes are untouched, so the velocity behaviour does not change. With a = value / 100:

1. **Weights per mode**, once when the preset loads (`edgeVoiceAlpha`, `plugin/dsp/Tuning.cpp`). For each envelope band, over its modes with `exc_norm` > 0 (at least 2): med = the median of their baked `t60_s` (of an even count, the mean of the middle two), and α = clamp((log2(T60 / med) + 1) / 2, 0, 1). A mode ringing half as long as the median or less has α = 0, twice as long or more α = 1. Modes with `exc_norm` 0, and bands with fewer than 2 such modes, have α = 0. The baked T60 is used, so the weights don't move with the ring length.
2. **Per NPZ velocity row and band** (`edgeVoiceVelw`): with ne = the norm of the row's velw over the band's modes and ns = that of their `exc_norm` (a band where either is 0 is left alone), each mode's new value is (1 − a·α) · velw / ne + a·α · exc_norm / ns, and the band is scaled back to ne.
3. **The engine** uses that table for the edge coupling from the next strike on; strikes already ringing keep their coupling. It is computed off the audio thread (when the preset loads, and by the TUNING page when the value changes) and handed over with the other values.

It acts wherever the NPZ coupling does: every strike with an edge fraction above 0.1, so also a bow or bell row blended towards the edge. At 0 % the table is the bake's, and every preset plays bit for bit as without the value. 20" THIN FLAT RIDE, 22" SWISH, 20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH start at 0 % (DARK CRASH 18", removed on 2026-12-05, started at 100 %). SMOKE FLAT RIDE (in the plugin until 20" THIN FLAT RIDE took its place, 2026-11-23) was tried at 100 % and set back to 0 % by Kris by ear (2026-10-31): he prefers its edge as it was.

The build checks these values at 100 % (`tools/pack_bake`), from the shipped bakes; the last column ranks the bow by `exc_norm` × √`t60_s` and the edge by the top velocity row of the new table × √`t60_s`:

| Preset | Modes with α = 1 | Modes with 0 < α < 1 | Of the 20 longest-ringing edge modes, shared with the bow |
|---|---|---|---|
| 20" THIN FLAT RIDE | 34 | 613 | 1 (35, 603 and 1 with FIT2 before its late tail was shortened, 2026-12-18; 19, 631 and 1 with its refit data version 9, until 2026-12-18; 24, 625 and 1 with its refit data version 8, 2026-12-06; 0 with its refit data version 7, 2026-12-06; 1 with its refit data versions 3 to 6, until 2026-12-06; 32, 617 and 3 with its refit data version 2, until 2026-12-05; 52, 590 and 8 before its refit, 2026-12-02) |
| 22" SWISH | 42 | 817 | 1 (1 at 0 %; 226, 378, 7 and 2 with its refit data version 2, 2026-12-03; 6 and 0 before its refit, 2026-12-02) |

No band has α = 1 for most of its modes: the most is 33 % (22" SWISH's 398–501 Hz envelope band, 7 of 21 modes; with its refit data version 2, 42 %: its 1000–1259 Hz envelope band, 17 of 40 modes).

#### Energy cascade

After hard hits, energy moves from lower bands into higher ones over time, and the cymbal's total energy stays the same: the bloom and wash of a crash. The bands are the 22 one-third-octave bands of the band gains. It is a plugin mechanism (`docs/PORT_MAP.md`, plugin mechanism 10) and acts on the whole cymbal, whatever struck it.

At every control point (about 2.8 ms) the engine:

1. **Measures** the ringing energy of each band: every strike together, as the modes ring (before the LF and MF build-up scales).
2. **Compares** it with the band's threshold. 0 dB is that band's energy right after a velocity-1.0 strike of the preset's BOW articulation (as it plays now: its level and band gains count). At −12 dB, a band rings above its threshold after a BOW strike of about velocity 0.5 or harder.
3. **Activates** the band. Its activation rises towards 1 while it is above the threshold, with the attack time **Speed**, and falls towards 0 below it, with the **Release** time. So the transfer starts smoothly and stops smoothly once the band has fallen below the threshold.
4. **Moves** energy. Each band from the lowest to the highest gives up the fraction 1 − exp(−amount × activation × 2.8 ms / Speed) of its energy per control point. At amount 1 and full activation, a band's energy moves on with the time constant Speed.
   - The energy goes to the bands up to **Spread** above it, within the highest band. Each band further up gets half as much as the one below it.
   - Within a band it goes to the ringing modes in proportion to their excitation weights (`exc_norm`).
   - It arrives as new ringing energy in each mode, with a random phase from the engine's random sequence, and decays with the mode's own T60. A band that receives energy and is above its own threshold passes energy on in turn.

Energy is conserved: what leaves a band arrives above it. The moved part is exact; its interference with what already rings in a mode averages out over a band's modes, as when two strikes add. A highest band has nowhere to pass energy to, so energy gathers there.

Nothing clicks: the source modes are scaled down and the target modes raised across each control block, with no step. A strike that lands inside a block takes the part of that block's change already played.

With amount 0 the cascade is skipped entirely: nothing is measured or computed, and every preset plays exactly as before. In the panel it is the **ENERGY CASCADE** group of the whole-cymbal part.

Limits:
- Energy goes only to modes that are ringing. Silent modes (below the skip threshold, 140 dB under a full hit since 2026-11-25; `docs/PORT_MAP.md`, "One silence rule") receive none, and a band with no ringing mode takes no energy.
- The moved energy is held by one strike component of the engine's pool of 24. When the pool holds 24 strikes and none of them has settled (dense playing, every strike still in its onset), nothing moves for that control point.
- During a strike's contact (20" MEDIUM NOVA RIDE only, about 0.3 ms) nothing moves.

#### Mode sharing

A mode ringing far above the rest of its band gives part of its energy to the band's other modes, so that no mode rings on alone: a plate trades energy between its modes all the time, and the clean, separate tones that otherwise stand out of a high band's tail ("tinnitus ringing") blend into the cymbal. It is a plugin mechanism (`docs/PORT_MAP.md`, live-engine decision 51) and acts on the whole cymbal, whatever struck it. Energy stays within each band; nothing moves between bands.

At every control point (about 2.8 ms) the engine, for each band from the lowest to the highest:

1. **Measures** each ringing mode's energy and the band's mean energy per mode (the modes with an excitation weight, `exc_norm` > 0), every strike together, before the LF and MF build-up scales, as the energy cascade measures.
2. **Finds** the modes over the **Limit**: at 0 dB, every mode above the band's mean per mode.
3. **Moves** part of each such mode's excess (its energy above the limit): the fraction 1 − exp(−rate × 2.8 ms) of it, rate = Amount / Speed, times **Edge amount** while an envelope strike plays its envelope window. At Amount 1 and Speed 333 ms, three times a second.
4. **Shares** what the band's modes gave among its other ringing modes (with an excitation weight, not giving this block): in proportion to 1 / T60 with **Share by ring time** at 1, so each receiver rings out the same amount of sound and the moved energy does not gather in the longest-ringing modes; evenly at 0. It arrives as new ringing energy in each mode, as the cascade's does (into the same strike component, in phase with what it holds there, a new mode with a random phase from the engine's random sequence), and decays with the mode's own T60.

The attack is hardly touched (the hand-over is slow against a strike's onset); the tail is carried by many more of a band's modes. On 24" EXTRA PAPER-THIN RIDE (Amount 1, Limit 0 dB, Speed 333 ms, by ring time, 1.13 kHz up), the tones within 10 dB of each 1.8–9 kHz band's loudest, 1–2.5 s after a velocity-1.0 BOW hit, went from 4–10 to 17–47 (the real cymbal's recording: 13–59).

With Amount 0 it is skipped entirely, and every preset plays exactly as before. In the panel it is the **MODE SHARING** group of the whole-cymbal part. Its values are left out of tuning files and sessions while they equal the bake's, so a file or session from before them loads as it did.

Limits:
- **Edge amount goes by time, not by strike:** while any envelope strike plays its window, the whole cymbal shares at Amount × Edge amount, a bow hit ringing at the same time too. 24" EXTRA PAPER-THIN RIDE's edge window is 14.2 s, so an edge hit's whole ring.
- As the cascade's: only ringing modes take part; the moved energy is held by one strike component of the pool of 24 (when none can be freed, nothing moves for that control point); nothing moves during a strike's contact.

#### Loud-band damping

While a band rings above its threshold, its modes decay faster. It is a plugin mechanism (`docs/PORT_MAP.md`, plugin mechanism 11) and acts on the whole cymbal.

At every control point the band energies are measured as for the energy cascade (every strike together, before the LF and MF build-up scales). For each band:

- **How far above** the threshold it is: 0 at the threshold, 1 at 20 dB above it and beyond (capped), linear in dB in between. It is smoothed over 20 ms, so the damping comes and goes without steps.
- **Tilt** weights the bands: 1 − tilt for the lowest band, 1 + tilt for the highest, linear in between. At −1 the low bands get up to twice the effect and the highest none; at +1 the reverse.
- **The decay rate** of the band's modes becomes rate × (1 + amount × tilt weight × how far above). The rate is the mode's own, from its T60. At amount 4, a band 20 dB or more above its threshold (tilt 0) decays five times as fast.

The extra decay acts on every strike ringing in the band alike. It is applied smoothly across each control block, with no step. With amount 0 it is skipped entirely. In the panel it is the **LOUD-BAND DAMPING** group of the whole-cymbal part.

When the energy cascade is also on, the damping acts first in each control block, and the cascade moves part of what is left.

#### Re-hit damping

A new strike first damps what is already ringing, then adds its own energy. It is a plugin mechanism (`docs/PORT_MAP.md`, plugin mechanism 12) and acts on the whole cymbal.

- **How much:** at a strike, everything already ringing is scaled down to 1 − amount × velocity × the struck articulation's weight (never below 0). The velocity is the engine's: after the Velocity Sensitivity knob. For example, at amount 0.5, a velocity-0.8 BOW strike with weight 1 leaves 60 % of the ringing amplitude.
- **How fast:** the scaling runs over **Time** (1–50 ms) as a smooth S-curve, from the moment the strike's contact ends (20" MEDIUM NOVA RIDE: about 0.3 ms; the other presets have no contact phase). It is evaluated at the control points (about 2.8 ms apart) and interpolated in between. So a Time shorter than one control block still takes about one block, smoothly, with no click.
- **What it acts on:** only the energy that was already ringing, every strike of it. The new strike's own energy is not scaled.
- **Weights:** each articulation of the preset has its own weight (0–2, default 1). A weight of 0 means that articulation's strikes do not damp; 2 doubles the effect.
- **Strikes in quick succession:** a strike that lands while an earlier damping is still running carries what is left of it into its own: the earlier damping completes within the new strike's Time.

With amount 0 nothing is computed and every preset plays exactly as before (a damping already running when the amount is set to 0 completes). In the panel it is the **RE-HIT DAMPING** group of the whole-cymbal part, with one weight row per articulation.

### Sizzle chain

Added 2026-12-04 (`docs/PORT_MAP.md`, "Sizzle chain", and live-engine decision 34; first built on #81, 2026-11-26). A bead chain resting on the ride, on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE and (since 2026-12-30) 21" MEDIUM TURK RIDE only (their bakes have a `chain` block; seven presets since 21" MEDIUM TURK RIDE, the "six" below counts the first six). In the panel it is the **SIZZLE CHAIN** group at the top, above ARTICULATIONS, on those six presets only. Its header, drawn like the part headers, names the six presets and ends in "only" (the six names are longer than the header at every editor size, so the line ends in "...": `docs/UI_SPEC.md` section 6) and has **CHAIN** with an **OFF | ON** pair of boxes at its right.

- **The switch** (CHAIN OFF | ON) is session state, not a tuning value and not a host parameter (no automation). It is off by default on all six. Since 2026-12-21 the same switch is on the CYMBAL page too, in its SIZZLE panel, on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 22" RAVEN MEDIUM-THIN RIDE and (since 2026-12-30) 21" MEDIUM TURK RIDE only for now (`docs/UI_SPEC.md` section 3): set on either page, both show it. The other three keep it here only.
  - It acts at once: the sizzle fades in or out over 50 ms, and the damping comes on or off every ringing strike at the next strike or control point (within 3 ms), a change of decay rate only.
  - Each preset keeps its own, saved with the session as `chain_<preset id>` only while on (`1`; a session without it: off, so a session saved with every chain off is the same as one from before the chain).
  - No tuning file holds it, RESET ALL leaves it, and **MODIFIED** does not count it.
  - Off, the cymbal plays bit for bit as without the chain.
  - **What stays after switching off:** from 50 ms after switching off, the only difference from a chain never switched on is that the strikes made while it was on are quieter, by what they lost; they decay at the normal rates. A strike made within those 50 ms gets no sizzle (the fading sizzle holds the level it had at the switch). Checked on every pull request (`CymbalisChainOff`; `docs/PORT_MAP.md`, "Sizzle chain", "Off is off").
- **The eight values** are tuning values (the bake's tuning block, tuning files, the session's tuning, `tools/apply_tuning.py`), acting from the next block; the same defaults on all six presets:

| Key | Shown as | Default | Range |
|---|---|---|---|
| `chain_level_db` | SIZZLE LEVEL | 0.0 dB | −20 to +12 dB |
| `chain_edge_db` | EDGE DRIVE | +4.0 dB | −30 to +12 dB |
| `chain_bow_db` | BOW DRIVE | 0.0 dB | −30 to +12 dB |
| `chain_bell_db` | BELL DRIVE | −10.0 dB | −30 to +12 dB |
| `chain_velocity` | VELOCITY EFFECT (0 = none) | 1.25 | 0 to 2 |
| `chain_stop_db` | STOPS AT (below a full hit) | −28 dB | −50 to −10 dB |
| `chain_swing` | SWING (with the cymbal's motion) | 1.20 | 0 to 3 |
| `chain_damping` | DAMPING (mostly high frequencies) | 0.35 | 0 to 1 |

  EDGE DRIVE and VELOCITY EFFECT were +6.0 dB and 1.00 on #81; the owner chose +4 dB and 1.25 for the port (EDGE over BOW and the soft hits closer to the prototype's table, `docs/PORT_MAP.md`, "Sizzle chain").
  - **SIZZLE LEVEL** adds to every band of the sizzle.
  - **EDGE, BOW and BELL DRIVE** weigh a strike's drive by where it lands: at positions 0.0, 0.5 and 1.0, linear in dB between them (so the blend knobs fall in between). 20" THIN FLAT RIDE's CENTER rows (at 1.0) count as the bow for the chain: BOW DRIVE, and the bow's share of DAMPING.
  - **VELOCITY EFFECT:** the drive × (velocity / 0.9) to this power.
  - **STOPS AT:** the gate closes over the 6 dB under this, in dB below a full hit's drive 0.5 s after it (BOW at 0.9 stops 3.5 s after the hit on 20" MEDIUM NOVA RIDE, 4.2 s on 20" PAPER-THIN RIDE and 5.9 s on 20" THIN FLAT RIDE and 22" SWISH).
  - **SWING:** how much the sizzle follows the plate's motion (0: a steady sizzle). It changes the flicker, not the level: the swing is scaled to keep the sizzle's power. Since 2027-01-01 it acts through a curve, 3 × (SWING / 3)², so the default 1.20 sits on the cymbal and the flicker comes in as SWING is pushed towards 3, which is as before (`docs/PORT_MAP.md`, "Sizzle chain", "A gentler SWING").
  - **DAMPING:** with the chain on, every mode's t60 / (1 + s × (this × (f / 4 kHz)^1.5 + this × g)), on every ringing strike. s is the strike's share by where it lands: a quarter at the edge (0.0), rising to half at the bow (0.5), and half from there to the bell (1.0); so the bow and the bell take half of it, the edge a quarter. The first term damps the top; the second damps every band alike while the beads bounce, g being the chain's gate (1 while it sizzles, falling to 0 as it stops), so the ring shortens most early on and the extra damping goes as the sizzle stops. A change of DAMPING reaches every ringing strike at the next strike or control point (within 3 ms); the gate's term moves in steps of 0.02. Envelope strikes (EDGE, and BOW2 on 20" MEDIUM NOVA RIDE) take it through their level, and keep what they lost when the chain is switched off. 0: no damping at all (`docs/PORT_MAP.md`, "Sizzle chain", "The bounce damping" and "The damping by strike position").

  The values live in one small struct with its own keys (`plugin/dsp/ChainSettings.h`), apart from the TUNING page's code, so that they can move as they are to the combined kit plugin.

- **With SPACED STEREO** (a test, on by default; "Spaced stereo (test)" above): a resonator on mode k mixes into the left channel at mode k's left level with the phase +φ_k/2, and into the right at its right level with −φ_k/2, from two taps of its own output: left = |g gain_l| (sin(ω + φ/2) y[n] − ρ sin(φ/2) y[n−1]) / sin ω, right the same with −φ/2 (ω its frequency per sample, ρ its pole radius; a resonator with |sin ω| under 0.05 takes one tap at cos(φ/2)). Its level per band is calibrated as before, from the signed gains. Switching SPACED STEREO, or a width change with it on, moves the mix over 3 ms while the chain rings. Off: exactly as before the switch.

### Jingles

Added 2026-12-20 (`docs/PORT_MAP.md`, "JINGLE RING", and live-engine decision 45; approved by the owner from the project session's renders, "B, clash", and mockups). A thin steel ring, 5" across, resting around the bell with five pairs of jingles riveted on it, on 20" 13" 9" PRIMAL STACK's china and hats only (not its chime, no other preset; the hi-hats' rings were taken off on 2026-12-21, their entries kept as spares). The parts that carry one are listed in the instrument layer (`shared/cymbal/Jingles.h`), not in their bakes. In the panel it is the **JINGLES** group at the top, above ARTICULATIONS: on the stack's CHINA and HATS pieces (not CHIME). Its header, drawn like the SIZZLE CHAIN group's, reads "the PRIMAL STACK's china and hats only" and has **JINGLES** with an **OFF | ON** pair of boxes at its right.

- **The switch** (JINGLES OFF | ON) is session state, not a tuning value and not a host parameter (no automation). It is off by default.
  - One switch per ring: on the stack the CHINA piece's and the HATS piece's are separate (each piece shows its own). Since 2026-12-21 the same switches are on the CYMBAL page too, in its JINGLES panel (`docs/UI_SPEC.md` section 3): set on either page, both show it.
  - It acts at once: the jingles fade in or out over 50 ms; off, they clash no more and their ring is cleared at the fade's end. The damping comes on or off every ringing strike at the next strike or control point (the hats: at the next control block), a change of decay rate only.
  - Each ring keeps its own, saved with the session only while on (`1`; a session without it: off): `jingles_<preset id>`, on a preset made of parts `jingles_<preset id>_<part id>`: today `jingles_primal_stack_china` and `jingles_primal_stack_hats`.
  - No tuning file holds it, RESET ALL leaves it, and **MODIFIED** does not count it.
  - Off, the cymbal plays bit for bit as without the ring (the instrument test's "jingles" checks it on the stack, switched on and off while silent, and with the values moved while off).
- **The five values** are tuning values (the bake's tuning block, tuning files, the session's tuning, `tools/apply_tuning.py`), acting from the next block; the same defaults on every part with a ring. On the stack each piece has its own (the CHINA piece's and the HATS piece's).

| Key | Shown as | Default | Range |
|---|---|---|---|
| `jingle_level_db` | JINGLE LEVEL | 0.0 dB | −20 to +12 dB |
| `jingle_stop_db` | STOPS AT (below a full hit) | −40 dB | −60 to −10 dB |
| `jingle_density` | DENSITY (clashes a second per pair, full hit) | 60 /s | 10 to 120 /s |
| `jingle_swing` | SWING (with the cymbal's motion) | 1.00 | 0 to 3 |
| `jingle_damping` | DAMPING (mostly high frequencies) | 0.35 | 0 to 1 |

  - **JINGLE LEVEL** on every clash. At 0 dB the jingles' RMS over the first second of a lone EDGE hit at 0.9 (the stack's parts on their own) is about 6 dB under the cymbal's, the level the owner heard in the project session's renders.
  - **STOPS AT:** the clashes stop as the plate's drive falls to this, in dB below a full hit's (the part's own EDGE at 0.9, its largest drive in the first 0.2 s). The gate g runs linearly in dB from 1 at the full hit's drive to 0 here. Each hit's drive also falls with the ring's settling time, 0.2 s, fixed in the engine, so the rattle lasts about as long on every part: a lone EDGE at 0.9 rattles about 0.4 s on the two hi-hats (fully open), 0.6 s on the china and 0.3 s on the stack's hats. A lower STOPS AT lets soft hits rattle more, a higher one less; neither lengthens a hard hit's rattle much past those.
  - **DENSITY:** each pair's clashes a second with the gate open; the rate is DENSITY × g^1.5, at least 5 ms apart, so a hard hit starts with a burst and the clashes thin out as the cymbal decays. A clash's strength follows g^0.8 with some randomness, so a soft hit clashes fewer and quieter.
  - **SWING:** how much the clash rate follows the plate's motion (0: clashes at random, at the rate the drive sets), in the straight form the sizzle chain's SWING had until 2027-01-01: the rate × max(0, 1 + SWING × u × r), u the plate's motion from its largest low modes and r a slow random flutter. It is scaled so that the number of clashes stays the same.
  - **DAMPING:** with the ring on, as the sizzle chain's: every mode's t60 / (1 + s × (this × (f / 4 kHz)^1.5 + this × g)), s a quarter at the edge rising to half at the bow and the bell, g the ring's gate. On 14" HI HATS it acts on each band's level by the band's centre frequency (the hats' strikes follow their band envelopes), from the strike's band rates.

  The values live in one small struct with its own keys (`plugin/dsp/JingleSettings.h`), as the chain's do.

- **Its stereo:** each jingle mode plays at the left and right levels of the cymbal's mode nearest it in frequency (their ratio and sign, at unit level); with SPACED STEREO, turned by that mode's ±φ/2, from the quadrature of its own complex resonator.

### Meters

- **Output, after the Volume and Pan knobs:** the peak (held for 1.5 s) and the RMS over about 300 ms, in dBFS. **CLIP** lights when a sample reaches 0 dBFS; click it to reset it.
- **Last hit, before the Volume knob:**
  - the row and articulation it played, and its velocity;
  - its peak, and the RMS of the first 500 ms after the strike, both channels.

  The 500 ms include whatever else is ringing. "(measuring)" shows until the 500 ms are over.

### MODES view

**VALUES | MODES**, in the top bar before SAVE..., switch the panel between its rows (VALUES) and the **MODES** view: every mode of the shown preset (on a preset made of parts, of the piece's first part), to find a tone that does not belong and change that mode alone (live-engine decision 52, `docs/PORT_MAP.md`; the approved mockup `MODES_mockup.png`, 2026-12-31). The meters stay above it. Below 920 × 690 pixels the view scrolls; below 760 pixels high the help lines go.

- **Articulation, Hit at, Show:** the strike the levels are estimated for (an articulation of the part, at velocity 0.3 to 1.0), and when: **AT THE HIT** or **IN THE TAIL** (1.75 s after it). A level is the strike's coupling to the mode as the engine figures it at the articulation's base position (`exc_norm` × the position weight × the velocity participation ^ `vel_gain_power` × the band gain), × the mode's output gains, and in the tail less 60 dB per T60. It is an estimate from the data, without onsets, envelopes or the sizzle chain.
- **Mark:** **LONG RING** (silver, the palette's pedal highlight; approved from `RING_mockup_A1_ring_in_theme.png`, 2026-12-31): a sounding mode above 500 Hz, within 60 dB of the loudest, ringing over 1.5× the median ring time of its sounding neighbours within a quarter octave (at least three of them); a bracket over its line in the band, a dot over it on ALL MODES, its ratio in the RING lane. **STANDS OUT** (orange): a mode above 500 Hz carrying more than a tenth of the power within a critical band (Zwicker) around its pitch, and within 25 dB of the loudest mode; **BEATING** (arcs, with the beat rate in Hz): two strong neighbours in the opened band within 20 Hz and 3 dB of each other, both within 12 dB of the band's loudest; **STACKED** (red marks): two sounding modes closer than 1.5 Hz.
- **ALL MODES:** every mode from 60 Hz to 16 kHz on one strip, louder taller, the opened band lit. Click the strip to open that band; drag across it to choose a span (any width), then **MUTE RANGE**.
- **SWEEP:** **ON** mutes a window of the whole range while you play: **<** and **>** step it by its own width across 60 Hz to 16 kHz, **Width** is 1/3 octave, 1/6 octave, 100 Hz or 25 Hz. When the tone goes, narrow the width and **OPEN BAND** shows the window's band. **OFF** ends it.
- **The band:** one excitation band (the band rows' bands; the lowest and highest take every mode below or above), each mode a line at its level, under a scale in dB from its loudest. Click a mode to choose it; drag across the band to choose a range, then **MUTE RANGE** (kept) or **SOLO RANGE** (only that range sounds, while it is on). **<** and **>** at its top right open the next band down or up.
- **RING:** under the band, each of its modes as a dot at its ring time (its T60 with RING LENGTH, the ring per band and its own ring), 0.3 to 30 s on a log scale; long ringers silver with how many times their neighbours' median they ring.
- **Dragging a dot:** a mode's dot in the band dragged up or down sets its level (0.5 dB steps, the band's dB scale held while it moves; acts at once, also on the mode ringing), its dot in the RING lane its ring time (the lane's scale; from the next strike). The value shows beside the dot while it moves; Option (Alt) moves a quarter as far (level in 0.1 dB steps); a double-click puts that value back to the preset's. A drag that starts on empty space still chooses a range. The pointer shows up and down over a dot.
- **Several modes at once:** Shift-click a dot to add a mode to the picked ones or take it out; a range dragged across the band picks every mode in it (the range stays for MUTE RANGE and SOLO RANGE). Dragging any picked dot moves them all: each level by the same dB, each ring time by the same factor, each from its own value. The MODE panel then names how many are picked and their span; Level − / +, Ring − / +, MUTE (all, or all back when all are muted) and RESET act on all of them; SOLO plays one mode only. A click on a picked dot without moving it chooses that mode alone. Past 64 edited modes a further mode's edit is not taken (the tuning's limit).
- **MODE:** the chosen mode's frequency; **Level**, its own level edit only (0.0 dB is the preset's: what Level − / + and a drag in the band change); its ring time (its T60 with every ring value) and its own ring factor; **Heard**, read only, its estimated level in the view chosen (at the hit, or in the tail, where a shorter ring lowers it) against the loudest mode, or "nothing: muted"; how much of what you hear around it it carries; and the neighbours it beats with. **Level − / +** changes its output 1 dB a step (−60 to +24 dB), **Ring − / +** its T60 by ×1.25 a step (×0.05 to ×8), **MUTE** silences it (**UNMUTE** gives it back), **SOLO** sounds it alone (while on), **RESET** returns it to the preset's.
- **EDITED:** a chip for each muted range (click it to unmute the range) and each edited mode (click it to show the mode), and while it is on the audition (SWEEP or SOLO). **RESET ALL** here removes every mode edit and muted range; the top bar's RESET ALL resets everything, these with it.

Level, mute and muted ranges act on the modes' output gains, so they act at once, also on modes ringing; a ring change acts on the next strike. They are whole-cymbal tuning values: saved in tuning files and in the session (`mode_edits`, `muted_ranges`), and they make the preset MODIFIED. The audition (SWEEP, SOLO, SOLO RANGE) is never saved; it ends when the view or the TUNING page closes, the preset or piece changes, or a tuning file is loaded.

In a tuning file's `cymbal` block, both only when there are any:

```json
"mode_edits": [ { "mode": 292, "hz": 1469.686, "ring": 0.3 }, { "mode": 500, "hz": 3488.976, "db": -6.0 },
                { "mode": 512, "hz": 3601.204, "muted": true } ],
"muted_ranges": [ { "lo": 3300.0, "hi": 3450.0 } ]
```

`mode` is the bake's mode index, in rising order, at most 64; `hz` its frequency, checked against the bake (within 0.05 Hz: a file made for other data is refused, not applied to other modes); `db` −60 to 24 (default 0), `ring` 0.05 to 8 (default 1), `muted` (default false). `muted_ranges`: at most 16, each `lo` < `hi` in Hz; a range mutes every mode between, whatever the bake's modes are. `tools/apply_tuning.py` writes both into a bake's tuning block, where the loader applies them as the plugin does.

## Tuning files

**SAVE...** writes the current preset's tuning to a file (default name `<preset>.tuning.json`). **LOAD...** reads one. A file for another preset is refused with a message. So is a file for another bake format, an unknown value, band gains that are not 22 numbers from −24 to +12 dB, or a ring length, edge capture curve, wander rate or `tau_ref_ms` that is not above 0, an `edge_voice_from_bow` outside 0–100 %, a stick click weight outside 0–1, a `hit_position_spread` outside 0–0.15, a `hit_velocity_spread_pct` outside 0–15 %, or a `hh_tip_open_level` outside 0–100 %, `hh_tip_open_tick_db` outside 0–12 dB, `hh_ring_floor` outside 0–200 %, `hh_tip_modes_db` outside 0–20 dB, `hh_max_open` outside 75–100 %, `hh_splash_window_ms` outside 50–400 ms, `hh_splash_reopen` outside 5–80 %, or a `chain_` value outside its range (above) or on a preset without a sizzle chain, or a `doublets_pct` outside 0–200 % or on a preset without doublet data, or a `velocity_range_db` outside 0–18 dB, or an EDGE SWELL value outside its range, an end less than 5 ms after its start, or one on an articulation without EDGE SWELL. Cymbalis also saves each preset's tuning (if it differs from the bake) in its session state, and restores it with the session. A session without tuning, such as one saved by Cymbalis before it had the Tuning window, loads with every preset at its bake's values.

```json
{
  "format": "cymbalis-tuning",
  "version": 1,
  "preset": "nova_ride",
  "bake_format_version": 1,
  "date": "2026-10-16T14:02:11.000+02:00",
  "producer": "Cymbalis",
  "cymbal": { "mf_sens_depth": 0.3, "ring_length": 1.2,
              "ring_length_bands": [1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 1, 0.7, 0.6, 0.5, 0.5],
              "cascade_amount": 0.4, "cascade_threshold_db": -18.0, "cascade_spread": 3.0,
              "rehit_damp_amount": 0.5, "rehit_damp_weights": { "bell_tip": 1, "bell_shoulder": 1, "bow_tip": 1, "bow_shoulder": 1, "edge": 0.5 } },
  "articulations": {
    "bow_tip": { "entry": "BOW", "level_db": -1.0, "vel_0.6_db": -2.0 },
    "edge": { "entry": "EDGE", "band_gains_db": [0, 0, 0, -3.5, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 2.0, 2.0, 0, 0],
              "onset_delay_ms": [0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 25.0, 40.0] }
  },
  "effective": {
    "cymbal": { "output_gain_db": 0.0, "...": "every value of the preset" },
    "articulations": { "bow_tip": { "entry": "BOW", "level_db": -1.0, "vel_0.6_db": -2.0, "vel_0.3_db": 0.0, "band_gains_db": ["22 values"],
                                    "onset_delay_ms": ["22 values"], "onset_speed": ["22 values"] }, "...": "" }
  }
}
```

- `cymbal` and `articulations` hold only the values that differ from the bake; loading a file applies these on top of the bake. A per-band cymbal value (`ring_length_bands`) is written as all 22 bands, lowest first, when any differs. `rehit_damp_weights` is written with every articulation's weight, by articulation id, when any differs. An articulation's `band_gains_db`, `attack_band_gains_db`, `onset_delay_ms` and `onset_speed` are each written as all 22 bands, lowest first, when any of them differs. The last three are the HARD layers; their SOFT layers, `attack_band_gains_db_soft`, `onset_delay_ms_soft` and `onset_speed_soft`, are written with them when either layer differs. A file without the `_soft` keys (from before the layers) gives both layers its values.
- `edge_voice_from_bow` is always written for the presets with NPZ edge data, even when it is the bake's. So a file without it is from before EDGE VOICE FROM BOW and was tuned without it: it loads as 0 %, on the TUNING page, from a session and in `tools/apply_tuning.py`.
- `hit_variation` (true or false), `hit_position_spread`, `hit_velocity_spread_pct`, `hit_scatter_in`, `plate_thickness_mm` and `hit_brightness_spread_db` are written when they differ from the bake. A file without them, such as one from before HIT VARIATION or from before the last three (2026-12-08), keeps the bake's values, on the TUNING page, from a session and in `tools/apply_tuning.py`; a bake's tuning block without the last three gives their defaults (0 in, 1.00 mm, 0 dB/oct). A value outside its range (0–2 in, 0.40–3 mm, 0–2 dB/oct) is refused with a message naming the key and its range.
- `hh_tip_open_level`, `hh_tip_open_tick_db`, `hh_ring_floor`, `hh_free_ring` (true or false), `hh_tip_modes_db`, `hh_max_open`, `hh_splash_window_ms`, `hh_splash_reopen` and `hh_foot_rearm` (the hi-hats only) are written when they differ from the bake. A file without them, such as one from before them, keeps the bake's values (60 %, +4 dB, 100 %, off, 0 dB, 100 %, 150 ms, 25 %), on the TUNING page, from a session and in `tools/apply_tuning.py`, which refuses them for any other preset.
- `doublets_pct` (DOUBLETS) is written, in `articulations` and in `effective`, only for an articulation whose value is above 0 or differs from the bake's (the bakes have 0 %, but 20" THIN FLAT RIDE's BOW 100 % since 2026-12-05: its 0 % is written, as `doublets_pct` 0). A missing key loads as 0 %, on the TUNING page, from a session and in `tools/apply_tuning.py`: a file from before DOUBLETS, or one saved with every DOUBLETS at 0 %. So a file or session saved at 0 % has no `doublets_pct` and still loads in a build from before DOUBLETS; one that uses DOUBLETS above 0 needs this build (an older one refuses the key). A file with it on a preset without doublet data is refused, as is a value outside 0–200 %.
- `velocity_range_db` (VELOCITY RANGE) is written, in `articulations` and in `effective`, only for an articulation whose value is not 0. A missing key loads as 0 dB, on the TUNING page, from a session and in `tools/apply_tuning.py`. A file from before it, or one saved with it at 0, has no `velocity_range_db`, so a build from before it still loads that file; a file with it needs this build (an older one refuses the key). On a bake whose tuning block sets it (18" CHINA LOW's EDGE, +9 dB), a file saved with it back at 0 has no key and loads at 0. A value outside 0–18 dB is refused.
- `swell_amount_pct`, `swell_from`, `swell_start_ms`, `swell_end_ms`, `swell_level_db` and `swell_edge_cap` (EDGE SWELL, since 2026-12-17) are written, all six, in `articulations` and in `effective`, only for an articulation whose amount is not 0. A missing key loads as its default (0 %, 0.40, 15 ms, 90 ms, 0 dB, 1.00), on the TUNING page, from a session and in `tools/apply_tuning.py`. So a file or session from before it loads with every amount at 0 %: on a preset at D its EDGE SWELL is off until the amounts are set again, and `tools/apply_tuning.py` with such a file takes D out of the bake (as a file from before DOUBLETS takes 20" THIN FLAT RIDE's bow to 0 %; `docs/BUILDS.md`, "EDGE SWELL", puts D back). One saved with every amount at 0 has none of the keys and still loads in a build from before it; a file with them needs this build. Since the bow articulations start at amount 100 % (D), a file saved from a bake with D carries the six keys on each of them. A file with one on an articulation without EDGE SWELL ("Where they show" above) is refused, as is a value outside its range or an end less than 5 ms after its start; `tools/apply_tuning.py` refuses the same and writes the six into the bake's tuning block only where the amount is not 0.
- `chain_level_db`, `chain_edge_db`, `chain_bow_db`, `chain_bell_db`, `chain_velocity`, `chain_stop_db`, `chain_swing` and `chain_damping` (the six presets with a sizzle chain only) are written when they differ from the bake. A file without them keeps the bake's values (0 dB, +4 dB, 0 dB, −10 dB, 1.25, −28 dB, 1.2, 0.35 in every bake), on the TUNING page, from a session and in `tools/apply_tuning.py`, which refuses them for any other preset. The chain's switch is not in tuning files (session state).
- `zero_start` and `merge_fade` (ZERO START, MERGE FADE: tests) are each written only when on, in `cymbal` and in `effective`. A file without one loads it off, on the TUNING page, from a session and in `tools/apply_tuning.py`, so a file or session at off stays loadable by a build without it.
- `fixed_phases` and `spaced_stereo` (FIXED PHASES, SPACED STEREO: tests, on by default since 2026-12-08) are always written, true or false, in `cymbal` and in `effective`. A file without one is from before the default went on, made with that switch off: it loads it off, on the TUNING page and from a session. `tools/apply_tuning.py` with such a file leaves the bake's value (on unless the bake's tuning block says false) and prints that the file didn't say ("On by default: FIXED PHASES and SPACED STEREO" above).
- `edge_shared_bloom` (SHARED BLOOM, removed on 2026-12-03, `docs/PORT_MAP.md`, live-engine decision 33) is never written. A file or session from a build that had it loads without a message and plays as with it off, whatever its value: on the TUNING page, from a session and in `tools/apply_tuning.py`, which also drops it from a bake's tuning block.
- `stereo_pan_bands`, `stereo_width_bands` and `stereo_width` (the engine-only stereo values, off the TUNING page since 2026-12-08: "Engine-only stereo values" above) are never written. A file or session that holds them, from a build with the STEREO rows, loads without a message and keeps the bake's values, on the TUNING page, from a session and in `tools/apply_tuning.py` (which notes non-default ones as ignored).
- `effective` is a full copy of every value for reference (DOUBLETS only where it is written, above); nothing reads it.
- `entry` names the bake entry (slot) of an articulation.
- `preset` is the preset id (`nova_ride`, `stine_flat_ride`, `hammered_thin_ride`, `swish`, `raven`); `bake_format_version` is the bake's `format_version`.
- A preset made of parts (`primal_stack`, `chime_stack_9_6`, `chime_stack_10_7`) has a section per piece instead of `cymbal` and `articulations`: "Presets made of parts" below.
- 10" SPLASH, 8" SPLASH and 6" SPLASH (`splash_10`, `splash_8`, `splash_6`, since 2026-12-15; `docs/PORT_MAP.md`, "SPLASHES") are one-bake presets: their files have `cymbal` and `articulations` as any one-bake preset's. Each bake is a part delta of 16" THIN CRASH's (`docs/BUILDS.md`, "Part deltas") that carries its own tuning block and every entry's tunable values, so each splash tunes on its own: the TUNING page, its tuning files and `tools/apply_tuning.py` change the splash's delta only, never the crash's bake, and a file for 16" THIN CRASH changes nothing in the splashes (the tool's note names them and says none of the change reaches them; "A part delta" below). The TUNING page shows the five articulations the bake has, as the crash's (its entries BELL, BOW, EDGE, BELL_SHOULDER and BOW_SHOULDER), though only BOW and EDGE have rows, and EDGE VOICE FROM BOW, since the splash rule keeps the crash's EDGE envelope data.
- 18" CHINA LOW (`china_18_low`, since 2026-12-15; `docs/PORT_MAP.md`, "18" CHINA LOW") is a one-bake preset, as the splashes are. Its bake is a part delta of 22" SWISH's under the china rule (`docs/BUILDS.md`, "Part deltas") that carries its own tuning block and every entry's tunable values, so the china tunes on its own: the TUNING page, its tuning files and `tools/apply_tuning.py` change the china's delta only, never SWISH's bake, and a file for 22" SWISH changes nothing in the china (the tool's note names it). The TUNING page shows SWISH's five articulations (`bell`, `bow_tip`, `bow_shoulder`, `edge`, `bell_shoulder`; the entries BELL, BOW, BOW_SHOULDER, EDGE and BELL_SHOULDER) and EDGE VOICE FROM BOW, since the china rule keeps SWISH's recorded edge envelopes (moved by the rule). EDGE's VELOCITY RANGE starts at +9 dB. There is no SIZZLE CHAIN group: the china has no chain block.

## Tuning files in the bundle

Added 2026-12-26 (the owner: "put the tuning files in a folder in the bundle and those tuning would override"; "I want to be able to change the tuning in Cymbalis. Save the file, and load it into Modalis"). A tuning file saved by **SAVE...**, put in a plugin bundle's tuning folder, overrides that preset's bake in that plugin, without a new bake or a new build. The same files work in Cymbalis and in Modalis, read by the same code (`shared/cymbal_tuning`), so a preset tuned in Cymbalis plays the same in Modalis's kit.

- **The folder:** `<bundle>/Contents/Resources/tuning/`, beside the packed presets (`docs/BUILDS.md`, "Packed presets in the bundle"): `Cymbalis.vst3/Contents/Resources/tuning/` and `Cymbalis.component/Contents/Resources/tuning/`, and in Modalis its own bundles'. Every build makes it, empty.
- **The file:** the one **SAVE...** writes, under its default name, `<preset id>.tuning.json` (`nova_ride.tuning.json`; a preset made of parts, its one file with a section per piece, `primal_stack.tuning.json`). Only that name is read: a renamed file is passed over.
- **When:** when the plugin starts (a new instance, or a host loading a project), never while it runs. To hear a changed file, open the plugin again.
- **Which wins:** the bake, then the bundle's file, then a session's own tuning:
  - a new instance plays each preset with a file at the file's tuning;
  - a session (project) that saved its own tuning for a preset plays that, as before; one with none for it (a new project, or one saved before the file was there) plays the file's;
  - Cymbalis saves a preset's tuning in its session whenever it differs from the bake, so a project saved with a file in place keeps that tuning even where the file is later removed;
  - on the TUNING page a preset with a file shows its values and **MODIFIED** (it differs from the bake), and **RESET ALL** goes back to the bake, as for any tuning;
  - Modalis saves no cymbal tuning in its sessions, so there the file is the last word: remove it and the preset plays its bake again.
- **A file that is refused** (another preset's, a value out of range, a bake format the preset's bake doesn't have: every check **LOAD...** makes) leaves its preset at its bake's values; the other presets are unaffected. Nothing is shown in the editor yet.
- **Putting a file in:** in the Finder, Show Package Contents on the installed `Cymbalis.vst3` (or `.component`), open `Contents/Resources/tuning` and copy the file in. Two things to know:
  - A file added to a signed bundle breaks its ad-hoc signature. A host may still load it, but to be safe re-sign the bundle once after adding or removing files: `codesign --force --deep -s - ~/Library/Audio/Plug-Ins/VST3/Cymbalis.vst3` (and the same for the `.component`). The CI's bundle check reports whether a copy with a file in it loaded as it was or needed re-signing.
  - A reinstall replaces the whole bundle, its tuning folder included: keep your files elsewhere too.
- **Tuning builds only:** the files are read only in a build with the TUNING page (`CYMBALIS_WITH_TUNING`, the default, and Modalis's); a lean build plays the bakes.
- **The code:** `shared/cymbal_tuning/BundleTuning.h` (`cymbalis_tuning_files`, with the tuning file format, `TuningFields`, moved there from `plugin/tuning/`): `read` (every preset's file, checked as LOAD... checks it), `applyTo` (each instrument the owner makes), `fillMissing` (a session's state before `cymbalis::session::apply`). The processor reads the folder from its own bundle (`dhbundle::resourcesFolderOf`); its tools, not in a bundle, read none, so they play the bakes as they are.
- **The release path** stays the bake: `tools/apply_tuning.py` writes a file into the preset's bake for everyone (below), and Modalis takes it with its next pin move. The bundle folder is for trying tuning in either plugin without that.

## The round trip

1. Tune on the TUNING page, **SAVE...** the file, and bring it to the project session.
2. When Kris asks (running it is a separate task), apply it:

   ```
   python tools/apply_tuning.py nova_ride.tuning.json
   ```

   - The tool first validates the file: its format and version, the preset id against `resources/presets/<preset>.bake.json`, the bake format, and every articulation and value it names. `--bake PATH` picks another bake (its file name must still be `<preset>.bake.json`); `--dry-run` prints the result without writing. A file of a preset made of parts goes into each part's bake (`--bakes DIR`: "Presets made of parts" below).
   - It applies the file's changes on top of the bake's current values: the bake's own values and any `tuning` block it already has.
   - Each articulation's **level** goes into `slots[].level_trim.gain_db` (with a `set_by` note).
   - Each articulation's **band gains** go into its excitation data, `slots[].excitation_band_gains_db`: `{"band_edges_hz": [23 edges], "gains_db": [22 gains], "set_by"}`. An articulation whose bands are all 0 dB has no entry; applying FLAT removes it.
   - Each articulation's **onset shift** goes into its onset data, `slots[].onset_shift`: `{"band_edges_hz": [23 edges], "delay_ms": [22], "speed": [22], "delay_ms_soft": [22], "speed_soft": [22], "set_by"}`, both velocity layers. An articulation with delay 0 and speed 1 in every band of both layers has no entry.
   - Each articulation's **attack band gains and time** go into its attack data, `slots[].attack_band_gains`: `{"band_edges_hz": [23 edges], "gains_db": [22], "gains_db_soft": [22], "time_ms", "set_by"}`. An articulation whose values are those its onset gains give, in both layers (0 dB and 80 ms without onset gains), has no entry; the loader then takes them from the onset gains. A bake entry without the `_soft` arrays (from before the layers) uses its values for both layers.
   - Each articulation's **VELOCITY RANGE** goes into the tuning block where it is not 0; a file without it gives 0 dB.
   - Each articulation's **brightness vs velocity** goes into the tuning block with its velocity curve, and so does its **stick click**, position weights included, where it differs from the slot's own values (its `stick_*` parameters, Python's defaults where it has none).
   - A file's **stereo** values (`stereo_pan_bands`, `stereo_width_bands`, `stereo_width`) are ignored, with a note where they differ from centre and 100 %: they are engine-only ("Engine-only stereo values" above). The bake's own, in its tuning block, stay, and so does a `stereo` block (`gain_l`, `gain_r`) if it has one; the tool no longer writes either from a file. A file's **right-channel high-pass** keys (`right_highpass`, `right_highpass_hz`) are ignored, with a note: the plugin has no high-pass (`docs/PORT_MAP.md`, live-engine decision 36).
   - **Every other value that differs from the bake's own** (the cymbal values and the velocity curves) goes into the bake's top-level `tuning` block: `{"format": "cymbalis-tuning", "version": 1, "applied_utc", "source", "cymbal": {...}, "articulations": {id: {"vel_0.6_db", "vel_0.3_db"}}}`. A per-band cymbal value is stored there as its 22 numbers.
   - **EDGE VOICE FROM BOW** goes into the tuning block like the other cymbal values (0 %, the neutral value, drops out). On a bake with NPZ edge data, a file without it gives 0 %.
   - **TIP OPEN LEVEL**, **TIP OPEN TICK**, **RING FLOOR**, **FREE RING**, **TIP MODES**, **MAX OPEN**, **SPLASH WINDOW**, **SPLASH REOPEN** and **FOOT RE-ARM** go into the tuning block like the other cymbal values (0 %, 0 dB, 100 %, off, 0 dB, 100 %, 150 ms, 25 % and 15 %, the values of a bake without them, drop out). They are refused for any bake but the hi-hat's, whose tuning block starts at 60 %, +4 dB, 100 %, off, 0 dB, 100 %, 150 ms and 25 % (`tools/bake_hihat.py`).
   - The **sizzle chain's** eight values go into the tuning block like the other cymbal values (their defaults, the values of a bake without them, drop out). They are refused for a bake without a `chain` block. The bake's `chain` block itself (seed, `ref_ms`) stays as it is.
   - **FIXED PHASES** and **SPACED STEREO** always go into the tuning block, true or false (on by default since 2026-12-08; a block without them gives on). A file without one leaves the bake's value, with a note (`note: the file has no fixed_phases: the bake's value (on) stays`). **ZERO START** and **MERGE FADE** go in only when on.
   - A value equal to the bake's own drops out of the block (FIXED PHASES and SPACED STEREO excepted), so applying the same file twice gives the same bake. Nothing else in the bake changes.
3. Rebuild the plugin. Its bake loader (`plugin/dsp/Bake.cpp`, `Tuning.cpp`) applies the block (`applyTuning`):
   - the parameters;
   - every mode's T60 times `ring_length` and its band's `ring_length_bands` factor;
   - the settings of the energy cascade, the loud-band damping and the re-hit damping (with its weights by articulation id), which the engine reads when it is built;
   - the LFO rates scaled to `wander_rate_hz`;
   - the LF and MF weights from `lf_cutoff_hz`, `mf_lo_hz` and `mf_hi_hz`;
   - the NPZ settings, the output gain and the velocity curves.

   The loader also reads each slot's band gains and turns them into one gain per mode for that articulation (`excitationModeGains`). The engine multiplies each strike's coupling by it (`docs/PORT_MAP.md`, live-engine decision 7). It reads each slot's onset shift, and the engine applies it to that articulation's band envelopes and onset peak times at each strike (decision 8). It reads each slot's attack band gains (from its attack data, else from its onset gains), which the engine applies at each strike (decision 15), and the brightness from the tuning block.

   The TUNING page applies the values live with the same functions, so the tuned bake plays what was heard while tuning.

Re-baking a preset (`tools/bake_preset.py`) drops its trims, its band gains, its onset shifts, its attack data and its tuning block. `Engine`, the retired Python-matching path, refuses a bake with a tuning block, band gains, onset shifts or attack data.

## Presets made of parts

Since 2026-12-12 (`docs/PORT_MAP.md`, live-engine decisions 38–41 and "PRIMAL STACK"; `docs/INSTRUMENT.md` section 1.5) a preset may be made of parts, each a bake of its own, grouped into pieces. The first is 20" 13" 9" PRIMAL STACK (`primal_stack`). Since 2026-12-14 (decision 42) each of its pieces is one part; until then the china and the hats were two parts each (the former parts below), each row on its part's `EDGE` entry:

| Piece (id) | Part | Rows (entry) | Former parts (until 2026-12-14) | PITCH (bake) | NOISE LEVEL |
|---|---|---|---|---|---|
| CHINA (`china`) | `china` | CHINA TIP (`TIP`), CHINA EDGE (`EDGE`) | `china_tip`, `china_edge` | −6 | yes |
| HATS (`hats`) | `hats` | HATS TIP (`TIP`), HATS EDGE (`EDGE`) | `hats_tip`, `hats_edge` | 0 | yes |
| CHIME (`chime`) | `chime` | CHIME TIP (`CTIP`), CHIME EDGE (`CEDGE`) | — | 0 | no |

Since 2026-12-13 9" 6" CHIME STACK (`chime_stack_9_6`) and 10" 7" CHIME STACK (`chime_stack_10_7`) are made of parts too (`docs/PORT_MAP.md`, "CHIME STACKS"): two pieces each, a chime each, one part per piece, and no noise layer, so each piece has PITCH and no NOISE LEVEL:

| Preset | Piece (id) | Part | Rows (row ids) | PITCH (bake) | NOISE LEVEL |
|---|---|---|---|---|---|
| 9" 6" CHIME STACK | 9" CHIME (`chime_9`) | `chime_9` | 9" TIP, 9" EDGE (`9"_tip`, `9"_edge`) | 0 | no |
| | 6" CHIME (`chime_6`) | `chime_6` | 6" TIP, 6" EDGE (`6"_tip`, `6"_edge`) | 0 | no |
| 10" 7" CHIME STACK | 10" CHIME (`chime_10`) | `chime_10` | 10" TIP, 10" EDGE (`10"_tip`, `10"_edge`) | 0 | no |
| | 7" CHIME (`chime_7`) | `chime_7` | 7" TIP, 7" EDGE (`7"_tip`, `7"_edge`) | 0 | no |

Everything below holds for them as for PRIMAL STACK, with their own names: the piece bar shows **9" CHIME | 6" CHIME** (**10" CHIME | 7" CHIME**) and opens on the larger chime; WHOLE 9" CHIME ("affects both 9" chime articulations") holds the PIECE group with PITCH only; their files are `chime_stack_9_6.tuning.json` and `chime_stack_10_7.tuning.json`, with the pieces above and the row ids above (in JSON `"9\"_tip"`). Nothing was added for them: no new value, no new code on the page or in the tools.

Each part has every tuning value of its own, but the TUNING page and tuning files work per **piece**: a piece's whole values are one set, written to each of its parts, and each of its rows has its articulation values, in its part's entry. The approved mockups are the project session's (`STACK_Tuning_Pieces.png`, `STACK_Tuning_Page_China.png`, 2026-12-12); they are not in the repo.

**The page.**

- **The piece bar.** After the preset name, the top bar shows **PIECE** and a button per piece, **CHINA | HATS | CHIME** (radio buttons, bronze when on). Where the bar is too narrow for them after the name and MODIFIED, they take a line of their own below it. The page shows one piece at a time; it opens on the first piece (CHINA), and the choice is kept while the editor is open (not in the session).
- **ARTICULATIONS** shows the piece's two rows, each under its own header: `ARTICULATION  CHINA TIP  (bow, tip)` and `ARTICULATION  CHINA EDGE  (edge, shoulder)`, with the values every articulation has (level, velocity curve and the rest). The rows' names stand for the articulation ids (CHINA TIP is `china_tip`).
- **BANDS:** its articulation box lists the piece's two rows and opens on the TIP row.
- **WHOLE CHINA** (WHOLE HATS, WHOLE CHIME; "affects both china articulations") replaces WHOLE CYMBAL. It starts with the **PIECE** group: PITCH, then NOISE LEVEL on CHINA and HATS. Then come the groups every preset has (CYMBAL with its test switches, HIT VARIATION, WANDER and the rest), for that piece: ZERO START, MERGE FADE, FIXED PHASES and SPACED STEREO are per piece. A label that names articulations uses the row names ("Weight: CHINA EDGE"); a value that acts on none of the piece's rows (one for some articulations only) is left out.
- **A change** to a whole value is written to each of the piece's parts, and to an articulation value to its row's part and entry. MODIFIED, RESET ALL, SAVE... and LOAD... cover the whole preset, every piece. A slider's reset arrow returns that value of the piece to its bakes'.
- **Meters:** OUTPUT is the whole preset; LAST HIT is the last strike, whichever piece; its bands are its part's.

Every other preset's page is as before.

**The values of a piece** (also in the "Per cymbal" table):

- **PITCH** (`pitch_semitones`, −12 to +12 semitones in 0.1 steps): every mode of the piece, the envelopes with them (decision 40). The china's bakes say −6, the hats' and the chime's 0. A change rebuilds the piece's parts through the preset-switch path when the slider is released, as RING LENGTH does: they stop (30 ms fade) and restart at the new pitch, while the other pieces ring on.
- **NOISE LEVEL** (`noise_level_db`, −24 to +6 dB, default 0; CHINA and HATS only): the level of the noise layer, the short, noisy share of each strike (decision 39). From the next strike.

**The tuning file.** One per preset, `primal_stack.tuning.json`, with a section per piece under `pieces` (and the same under `effective`), instead of the `cymbal` and `articulations` of a preset with one bake:

```json
{
  "format": "cymbalis-tuning",
  "version": 1,
  "preset": "primal_stack",
  "bake_format_version": 1,
  "date": "2026-12-12T14:02:11.000+01:00",
  "producer": "Cymbalis",
  "pieces": {
    "china": {
      "parts": [ "china" ],
      "cymbal": { "pitch_semitones": -4.5, "noise_level_db": -3.0, "fixed_phases": true, "spaced_stereo": true,
                  "rehit_damp_amount": 0.5, "rehit_damp_weights": { "china_tip": 1, "china_edge": 0.5 } },
      "articulations": {
        "china_edge": { "level_db": -1.5, "part": "china", "entry": "EDGE" }
      }
    },
    "hats": { "parts": [ "hats" ], "cymbal": { "fixed_phases": true, "spaced_stereo": true },
              "articulations": {} },
    "chime": { "parts": [ "chime" ], "cymbal": { "fixed_phases": true, "spaced_stereo": true },
               "articulations": { "chime_tip": { "vel_0.6_db": -2.0, "part": "chime", "entry": "CTIP" } } }
  },
  "effective": { "pieces": { "china": { "parts": [ "china" ], "cymbal": { "...": "every value of the piece" },
                                        "articulations": { "...": "every value of both rows" } }, "...": "" } }
}
```

- `parts`: the piece's parts, in any order. `cymbal`: the piece's whole values, as a preset's `cymbal` block (only those that differ from the bakes; the same rules for each key as above), with `rehit_damp_weights` by row id. `articulations`: each row's values by row id (`china_tip`, `china_edge`, `hats_tip`, `hats_edge`, `chime_tip`, `chime_edge`: the row's name in lower case), as a preset's, with `part` and `entry` naming the part and the bake entry it plays (CHINA TIP: `china`, `TIP`).
- A piece's whole values are written from its first part; the TUNING page keeps them the same in each.
- **Refused**, with a message, and nothing changes: a file for another preset, or without `pieces`; an unknown piece; a piece whose `parts` are not the preset's; an unknown key in a piece's section; an unknown row, in `articulations` or in `rehit_damp_weights`; a row whose `part` or `entry` is not the one it plays; a `pitch_semitones` outside −12 to +12 or a `noise_level_db` outside −24 to +6 dB, or `noise_level_db` on a piece without noise (CHIME, and every chime of the chime stacks: "this part has no noise"); and anything the file of a preset with one bake is refused for, in any part.
- A piece the file leaves out loads its bakes' values.
- **Files saved before 2026-12-14** (PRIMAL STACK with five parts) load as they did. Such a file lists a piece's former parts (`"parts": [ "china_tip", "china_edge" ]`) and gives each row the part and entry it played then (CHINA TIP: `"part": "china_tip", "entry": "EDGE"`). The TUNING page's LOAD... and `tools/apply_tuning.py` take both lists, and put each row's values into the entry that plays it now (CHINA TIP's into `china`'s `TIP`). The piece's whole values are one set in either file. A row's former part goes only with that row (CHINA EDGE with `"part": "china_tip"` is refused). Sessions saved then load too (`docs/INSTRUMENT.md` section 1.5): there the whole values come from the EDGE part's `Tuning` element. SAVE... writes the three-part form.
- A session saves each part's tuning (a `Tuning` element per part, with a `part` attribute: `docs/INSTRUMENT.md` section 1.5), so the page shows each piece as it was saved.

**Applying it.**

```
python tools/apply_tuning.py primal_stack.tuning.json [--bakes resources/presets] [--dry-run]
```

The tool finds the preset's parts by the `stack` blocks of `<bakes>/<preset>_<part>.bake.json` (`primal_stack_<part>`, `chime_stack_9_6_<part>`, `chime_stack_10_7_<part>`) (`--bakes DIR`, default `resources/presets`) and the rows by their `stack_row` labels. It checks every part before it writes any bake. It writes each piece's whole values into each of its parts' bakes, its re-hit weights and each row's values into the row's part and entry, by the rules of "The round trip" below, each part as a file for that bake alone. `pitch_semitones` and `noise_level_db` go into each part's tuning block where they differ from 0 (the china's −6 included). A piece the file leaves out keeps its parts' bakes as they are. `--bake` is refused for a stack file, and `--bakes` for a file for one bake. A file with PRIMAL STACK's five parts applies the same as its three-part form (above; the tool's `FORMER_PARTS`, the same table as `shared/cymbal/SessionState.cpp`'s).

**A part delta** (since 2026-12-14, the CHIME STACKS' four chimes; since 2026-12-15 also a whole preset's bake: `docs/BUILDS.md`, "Part deltas") is read resolved against its base bake (derived by its rule first, where it carries one) and written back as a delta against the same base, its rule as it was. Its tuning block is its own, so the whole values and the articulation values the tuning block holds apply as to any bake. A row's level, BANDS gains, onset shift and attack band gains go into its entry: a value the file changes goes into the delta's entries and stays there (as null where the file takes it away: the entry then has none, whatever its base's has), and a value the file leaves stays as it was. So a chime part follows PRIMAL STACK's chime in each of these values until the value is tuned on the chime; from then on the delta carries it (the delta becomes format version 2). A delta with the splash or the china rule carries all of them, and its tuning block, from the start. A file for the base's preset changes the delta parts too, all but the values their deltas carry (PRIMAL STACK, whose CHIME the four chimes build on); the tool prints a note naming each delta, and says so where a delta carries everything and none of the change reaches it. A delta with a lock on its base (`base.lock_fnv1a64`) is not touched by a re-tune of the base: the lock covers none of the values a tuning file writes.
