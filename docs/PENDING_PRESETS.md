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
| BELL | 1.0 | the bank strike, its bell weights from the bell shoulder takes (no bell tip was recorded) |
| BOW | 0.5 | its own envelope data from the seven bow tip takes, with a level per velocity |
| EDGE | 0.0 | `edge_npz` from the seven edge takes |
| BELL_SHOULDER | 1.0 | its own envelope data from the seven bell shoulder takes, with a level per velocity and a constant gain per band for each layer (round 3, below) |
| BOW_SHOULDER | 0.5 | a copy of BOW (no bow shoulder was recorded) |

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
  | BELL | +8.60 dB | −1.54 dB | the bell shoulder's | no |
  | BOW_SHOULDER | −2.69 dB | 0 | — | no |

  Skip thresholds and loudness tables measured on this bake.

**Known against the recordings:** the strike's impact is weaker than the takes'. In the takes the bell shoulder's impact
peaks 8–11 dB over its level at 50–100 ms; here it is 3–5 dB. Its ring from there matches its takes. The edge is held
3.4 dB under its recorded level against the bow by the peak cap.
