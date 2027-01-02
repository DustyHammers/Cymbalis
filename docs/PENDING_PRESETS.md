# Pending presets

Bakes kept in the repo before they become presets, so that their settings are not lost. A pending bake lives in
`resources/pending/`, not `resources/presets/`. Nothing builds, packs or checks it: CMake packs only the presets it
lists, and CI's bake checks (`bake_lock.py`, the unpack check, `cymbalis_edgering`, `cymbalis_edgeclick`, the identity
script) read `resources/presets/*.bake.json` only. The plugin and Modalis are unchanged by it.

To make one a preset:
1. Move it into `resources/presets/` under its preset's name.
2. Register it as any new preset: CMake's preset list, `SlotTable.h`, `CymbalSpec.h`, its drawing (mockup first), the
   tests and docs that list every preset.
3. Set its geometry to its real size (`tools/set_geometry.py`), then redo its trims, skip thresholds and loudness tables
   (`cymbalis_trims`).

## newswish (working name): a swish from the owner's recordings

`resources/pending/newswish.bake.json`: 900 modes, 44.1 kHz, bake format 1. Built in the project session (its
round 3) from the owner's multisampled recordings of a swish. The recordings, their partial data and the build scripts
are not in the repo. Name, size, weight, spec line and drawing are still to come from the owner.

**Recorded and fitted:** bow tip, edge and bell shoulder, seven velocities each (hits at 2.40 + 6.6 k s, 48 kHz).

**Rows:**

| Row | Position | Data |
|---|---|---|
| BELL | 1.0 | a bell tip derived from the recorded bell shoulder (no bell tip was recorded): its own envelope data, with a level per velocity ("The bell tip", below) |
| BOW | 0.5 | its own envelope data from the seven bow tip takes, with a level per velocity |
| EDGE | 0.0 | `edge_npz` from the seven edge takes |
| BELL_SHOULDER | 1.0 | its own envelope data from the seven bell shoulder takes, with a level per velocity and a constant gain per band for each layer (round 3, below) |
| BOW_SHOULDER | 0.5 | a bow shoulder derived from the recorded bow tip (no bow shoulder was recorded): its own envelope data, with a level per velocity ("The bow shoulder", below) |

**How it was built:**
- **Partial data and bank:** each hit's partials (Hann 1024 samples for the first 0.12 s, 2048 to 0.3 s, then 4096; 4096
  always below 450 Hz; 10 ms hop). The bank is 900 modes, with clusters within ±0.15 % kept where at least two
  captures support them. Velocities were placed by level: bow 0.077 / 0.124 / 0.299 / 0.347 / 0.516 / 0.632 / 1.0; edge
  0.096 / 0.194 / 0.283 / 0.369 / 0.485 / 0.608 / 1.0; bell shoulder 0.099 / 0.145 / 0.234 / 0.326 / 0.423 / 0.563 / 1.0.
- **Bake:** each mode's T60 refitted from the bow takes (baked uncapped), then `bake_preset.py` with `{"nl_amount": 0.0}`.
  BOW and BELL_SHOULDER each carry their own envelope data (decision 25).
- **Round 3:** BELL_SHOULDER's balance between bands corrected per layer. Each layer's envelope takes a constant gain per
  band: the take's energy share over 0.06–1.5 s against the plugin's, 5 passes. Each gain is the same at every frame, so
  the envelopes' frame-to-frame changes are untouched. The level per velocity was kept through the row's level table.
  Against the takes, band shape 1.0–1.7 dB at layers 3, 5 and 7 (3.3–7.5 dB before).
- **Tuning block:** output gain −11 dB, HIT VARIATION on, fixed phases, spaced stereo, and EDGE SWELL D on `bow` and
  `bow_shoulder` (100 %, from 0.4, 15–90 ms, +5.75 dB, cap 1.0).
- **Geometry:** 22", a placeholder.
- **Trims** against NOVA BOW at 1.0, with the peak cap 0.25365 after the output gain:

  | Row | Trim | Against BOW | Recorded | Capped |
  |---|---|---|---|---|
  | BOW | +6.40 dB | — | — | no |
  | EDGE | +6.41 dB | +1.32 dB | +4.72 dB | yes |
  | BELL_SHOULDER | +9.30 dB | −1.54 dB | −1.54 dB | no |
  | BELL | −0.74 dB | −11.0 dB (9.5 dB under BELL_SHOULDER at every velocity) | — | no |
  | BOW_SHOULDER | +2.98 dB | +0.65 dB (the derivation asks +10.6 at 1.0) | — | yes |

  Skip thresholds and loudness tables measured on this bake.

**The bell tip** (the owner: "It sounds like the correct articulation"; then the sizzle, below, fixed):
- **Its character is the swish's own.** The two softest bell shoulder takes sound like tip strikes. Against layers 4–7
  they have much less low-mid body (225–900 Hz, −3 to −16 dB) and more top (3.6 kHz up, +3 to +5 dB). So BELL's
  envelope data is BELL_SHOULDER's layer 2 (envelope shape and mode weights) at all seven layers, with the shoulder's
  velocities and band correction.
- **Soft to loud, as a real bell tip changes.** 21" MEDIUM TURK RIDE's recorded bell tip takes, each layer against its
  layers 1–2, are measured in four windows: 0–40 ms, 40–100 ms, 0.1–0.5 s and 0.5–1.5 s. Each window's band level is
  taken relative to the hit's own 0–0.5 s total. This gives a gain per band and window, smoothed ¼ ½ ¼ over bands and
  layers, clamped to ±12 dB, with layers 1–2 unchanged. It is applied to each band's envelope as a smooth gain over time:
  interpolated in log time between the windows' centres (0.02, 0.07, 0.3 and 1.0 s) and held outside them. Nothing is
  fitted frame by frame, so the envelopes are as smooth as the shoulder's (frame-to-frame jumps over 0.2–3 s: median
  0.26 dB, 95th percentile 1.17).
- **Level:** 9.5 dB under BELL_SHOULDER at every velocity from 0.1 to 1.0 (the Turk ride's tip against its shoulder,
  mean of its seven layers), through the row's level table and trim; peak well under the cap.
- **The sizzle fix: a derived change with velocity must follow time.** A first version applied the Turk tip's
  soft-to-loud change as one constant gain per band, from its 0–0.5 s energy, plus a decay speed per band. But the
  Turk tip brightens with velocity only in its first half-second: at layer 7 against layers 1–2, 9–11 kHz are +5 to
  +11 dB over 0–0.5 s, then −11 to −16 dB over 0.5–1.5 s. The constant gain kept the highs up through the ring: a high
  sizzle after the attack, growing with velocity (the owner). At layer 7, 5.7–14 kHz at 1–2.4 s was −29.5 dB re the
  hit's 0–0.5 s total, against the shoulder's −38.8. Followed over time, it is −43.9: the bright attack kept, and from
  0.3 s no brighter than the shoulder. Rule: measure any change borrowed from another take or cymbal in several time
  windows and apply it as a smooth curve over time. Never average a window into one gain for the whole hit, and never
  fit it frame by frame.

**The bow shoulder** (the owner: "good enough"), made as the bell tip:
- **Base:** BOW's own envelope data, each layer its own recorded bow tip take, with BOW's velocities, mode weights and
  band correction. The swish has no shoulder-sounding bow take, so its character comes from the relation below alone.
- **The change:** 21" MEDIUM TURK RIDE's recorded bow shoulder against its bow tip, same rank. It is measured in the
  same four windows and applied as the same smooth gain over time per band (the sizzle-fix rule, under "The bell tip").
  - Early, the shoulder is darker: 7–11 kHz −5 to −16 dB in the first 100 ms at soft and medium hits.
  - More body around 450 Hz at soft and medium hits.
  - At the loudest hit, its upper mids come up later: 2.9 kHz +4 to +6 dB after 0.1 s.
  - Frame-to-frame jumps over 0.2–3 s: median 0.29 dB, 95th percentile 1.03, equal to BOW's.
- **Level:** BOW's at each velocity plus the Turk shoulder-vs-tip level of the same rank (−3.2 / −2.1 / +1.0 / +3.9 /
  +5.6 / +7.6 / +10.6 dB, smoothed over layers), through the row's level table. The peak cap then holds it to +0.65 dB
  over BOW at 1.0, so the whole row sits about 10 dB under that, keeping its trend with velocity; the Turk ride's own
  BOW_SHOULDER is capped too. EDGE SWELL D on `bow_shoulder` as before.

**Known against the recordings:** the strike's impact is weaker than the takes'. In the takes the bell shoulder's impact
peaks 8–11 dB over its level at 50–100 ms; here it is 3–5 dB. Its ring from there matches its takes. The edge is held
3.4 dB under its recorded level against the bow by the peak cap.
