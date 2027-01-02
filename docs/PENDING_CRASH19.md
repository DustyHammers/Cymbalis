# Pending: the 19" crash (working name `crash19`)

A bake kept in `resources/pending/` so its settings are not lost while its name, size, weight and drawing are still to
come. It is not a preset yet: nothing builds, packs, registers or checks it. CMake packs only the presets it lists, and
CI's bake checks read `resources/presets/*.bake.json` only. No engine change.

`resources/pending/crash19.bake.json`: 900 modes, 44.1 kHz, bake format 1, MD5 `6306e33b2f74781d5125088151b14cae`.
Built in the project session from the owner's multisampled recordings of a 19" crash: bow tip and edge (the stick's
shoulder), seven velocities each. The recordings, the partial data made from them and the build scripts are not in
this repo (no SPEAR files, no recorded audio). The bake is the record. The scripts are kept in the project session's
notes. Written with `tools/bake_preset.py`'s formatter. Apart from its `preset` note, its data is the bake the owner
heard, and it renders bit for bit as that bake.

## How it was made

**The bank and the raw bake.**
- Each hit analysed into partial tracks, then the preset builder: 900 modes, the takes placed on velocity by their
  levels, the bell inferred (replaced below).
- Bow T60s refitted from the bow takes (687 of 725 modes), baked uncapped.
- `bake_preset.py` with `{"nl_amount": 0.0}`.

**BOW (tip): its own envelope data (decision 25), fitted to its takes.**
- Each of its seven layers is made from its own take, at the take's velocity: 0.121 / 0.207 / 0.323 / 0.373 / 0.479 /
  0.649 / 1.0.
- Each layer and band (the plugin's 22) then takes a smooth gain over time, so that its level against its take matches
  in seven windows from 0–20 ms to 2–5 s. It is interpolated in log time between the windows and applied in four passes.
  Nothing is fitted frame by frame, so the envelopes are as smooth as before the fit.
- A level table: the level follows 20 log10 v.

**EDGE: the builder's edge envelope data.**
- Each take is placed at the velocity where the engine plays it at its take's level: 0.0781 / 0.1171 / 0.1409 /
  0.2535 / 0.416 / 0.5082 / 1.0, in `edge_npz.velocities`, `pk_t_edge_velocities` and `vel_tilt_velocities`.
- This is needed because the engine scales each edge layer to its own peak, so a layer placed at its take's level
  played up to 4 dB off it.

**BELL (tip): derived from the bank, with its own envelope data.** No bell was recorded.
- It follows the rules the recorded bells of 21" MEDIUM TURK RIDE and 18" THIN DARK CRASH share:
  - below 1 kHz, the bow's main tones are held to 5 % of their band, and the bell's lows go to modes the bow sounds
    weakly, by the edge's weights for them;
  - above 1 kHz, the bow's modes, carried by fewer of them;
  - six long-ringing modes at 3162–3480 Hz as its strongest tones.
- Its band envelopes are BOW's, times 21" MEDIUM TURK RIDE's recorded bell tip against its bow tip, as smooth gains over
  time.

**BELL_SHOULDER: derived from BELL.** Its band envelopes are BELL's, times 21" MEDIUM TURK RIDE's recorded bell shoulder
against its bell tip, as smooth gains over time.

**BOW_SHOULDER: derived from BOW,** as 24" MEDIUM SWISH's bow shoulder.
- Its band envelopes are BOW's, times 21" MEDIUM TURK RIDE's recorded bow shoulder against its bow tip, as smooth gains
  over time.
- Its level per velocity is BOW's plus that ride's shoulder-vs-tip level of the same rank (−3.3 … +10.6 dB).

**Tuning block:** OUTPUT GAIN −11 dB, HIT VARIATION on, FIXED PHASES and SPACED STEREO on, and EDGE SWELL D on `bow`
and `bow_shoulder` (100 %, from 0.4, 15–90 ms, +5.75 dB, cap 1.0). No sizzle chain.

**Geometry:** 19".

**Trims:** against NOVA's BOW at 1.0, with the house peak cap 0.25365 after the output gain.

| Row | Trim | Target against BOW | Note |
|---|---|---|---|
| BOW | +14.61 dB | reference | lowered to the cap by hand (`cymbalis_trims` does not cap the reference row) |
| EDGE | +7.22 dB | +9.59 (recorded) | capped |
| BELL | +7.72 dB | −2.75 | the mean of the two recorded bells against their bows |
| BELL_SHOULDER | +8.62 dB | +7.85 | capped, about 2.8 dB over BELL |
| BOW_SHOULDER | +15.66 dB | +10.6 | capped, about 1.3 dB over BOW at 1.0 |

Skip thresholds and loudness tables are measured on this bake.

## Known

- The bow's soft and middle hits peak 3–4 dB weaker than the takes' against the loudest hit. Their RMS levels match.
- The low mids (150–390 Hz) are short of the takes: the builder drops low tones that shift pitch from take to take.
- The peak cap holds EDGE, BELL_SHOULDER and BOW_SHOULDER well under their recorded or derived levels.

## To make it a preset

1. Move it into `resources/presets/` under its preset id and register it: the CMake preset list, `SlotTable.h`,
   `CymbalSpec.h`, its drawing (mockup first), the tests and CI lists, and the docs.
2. Set its real geometry.
3. Redo its trims and tables.
