# Baseline manifest — Nova Ride (engine V19)

Imported 2026-10-13 from `Cymbalis_V8_Package_602_final.zip`. SPEAR files excluded.

## Baseline render check

Strikes (time s, velocity, position) = (1.0, 0.30, 0.5), (6.0, 0.65, 0.5), (11.0, 0.90, 0.5); 15.0 s; written with soundfile `PCM_24` at 44100 Hz.

| Articulation overlay | Expected MD5 | Result 2026-10-13 |
|---|---|---|
| `bow_tip.json` | `91ae9a6856c0f58ab4244b90cb078f73` | match |
| `bow_shoulder.json` | `b321ddb1f50137caa7a40b1a853ada3f` | match |

Checked with numpy 2.5.3, scipy 1.18.1, soundfile 0.14.0.

## File MD5s

| File | MD5 |
|---|---|
| `prototype/engine/multi_strike_engine_v19.py` | `bcd9e8d8af079b415a53d9968952a1bc` |
| `prototype/engine/spear_layer.py` | `28059a4f403eec26a590684d439366b3` |
| `prototype/engine/hertz_velocity.py` | `49082b6df9f89bcb62408c35ac454814` |
| `prototype/engine/dsp_filters.py` | `c74aa23b88a50a3011a3c824f4997921` |
| `prototype/load_preset.py` | `743cb9def145fd986c51c70cd9a1b3a7` |
| `presets/nova/Nova_Baseline19.json` | `e2025486455f50371ea0fc097482a61f` |
| `presets/nova/articulations/bell_shoulder.json` | `4c3e0ef0aa3cd4aae1a7fdd75f58ab96` |
| `presets/nova/articulations/bell_tip.json` | `bc394134bfd821417d6caf55a682825c` |
| `presets/nova/articulations/bow_shoulder.json` | `9bc8a83ba9b838c878c57c6f2c4c898b` |
| `presets/nova/articulations/bow_tip.json` | `8065132e1ea433a845552210a2a28eee` |
| `presets/nova/articulations/shoulder.json` | `13972322d914275e03cbf8f477744bec` |
| `presets/nova/articulations/tip.json` | `b75c1383e3375a6c2036bc9ed2e11e30` |
| `presets/nova/data/nova_band_envelopes.json` | `666da54b10ff37e4ac8d42759f9396cd` |
| `presets/nova/data/nova_bell_excitation_ratios_v6.json` | `76266d98eb8a534d1c11e26976e0a1e2` |
| `presets/nova/data/nova_bell_vel_participation.json` | `8cafcaddf4c607de37e60fdc1a3ab694` |
| `presets/nova/data/nova_bell_vp_shoulder_v2_corrected.json` | `ee27a67b29bc692f20373bc51b07fad1` |
| `presets/nova/data/nova_bell_vp_tip_corrected.json` | `ae1f02dde8024a3ee6c7aabdf67ae634` |
| `presets/nova/data/nova_edge_excitation_ratios_neutral.json` | `064ab60a71e0620f492d74dd2615db8d` |
| `presets/nova/data/nova_vel_participation.json` | `9e2591a23b7b48ca12dafa5c371ffcd7` |
| `presets/nova/data/nova_vel_participation_shoulder_correct.json` | `b35e81435c5fa52165c8c7758326a988` |
| `presets/nova/data/nova_vel_participation_tip_s2a_ceil.json` | `1d143acc1baf05397f436b5472f28d8e` |
| `presets/nova/data/nova_vel_tilt.json` | `54533e6c49985a21c3b01a98eccde1dd` |
| `presets/nova/edge_v2/nova_edge_v2_modes.json` | `91fb800e8dcf819034e8a7f3ad5267c4` |
| `presets/nova/edge_v2/nova_edge_v2_npz.json` | `f4bc023ac80aa05c0d7351938ed8bfd7` |
| `presets/nova/edge_v2/nova_edge_v2_settings.json` | `19d1d79f4c3cbde16beed297dcf8a7dd` |
| `presets/nova/edge_v2/nova_edge_v2_picks.json` | `13a5a61f17ce6f0812ae872683f0232d` |
| `presets/nova/edge_v2/assemble_reference.py` | `71430c520fdbc2d672342f05f30147f7` |
| `presets/nova/bow_shoulder_v2/nova_bow_shoulder_v2_npz.json` | `ee587420ead6963fc75c119217b7b4cc` |
| `presets/nova/bow_shoulder_v2/nova_bow_shoulder_v2_settings.json` | `2a9fe5ac09eb541520dc54b90803a7e6` |
| `presets/nova/bow_shoulder_v2/assemble_reference.py` | `dc06030bb6cfc3ce3c35c86225d4172d` |

## Notes

- `edge_v2/` (added 2026-11-27, Kris: NOVA RIDE's real edge). Built by the project session from Kris's new SPEAR captures Edge V1-V4 (recorded 2026-11-27 with some room noise; the captures stay out of the repo), on NOVA's own modes. NOVA had no edge captures: its EDGE row played the bow shoulder at the edge. `nova_edge_v2_modes.json`: the mode list after inserting 34 edge-only modes between 215 and 708 Hz, where half of the edge's energy had no NOVA mode (among them the edge's strongest partials, 652-665 Hz); every NOVA mode keeps its order and its values. `nova_edge_v2_npz.json`: the edge NPZ in the final mode order (velw, 22-band envelopes, gaps filled and smoothed, continued past the noise floor, the ring 15 % shorter). `nova_edge_v2_settings.json`: the EDGE trim, the 20 ms frame-decay restart off (it clicked at every frame on NOVA's fast-decaying modes), the edge velocity curve -2 dB at 0.6 and 0.3, the edge level law 1.3. `assemble_reference.py`: documents exactly how the approved test bake was assembled from the shipped bake and these three files (reference only). Velocities from the captures' levels: 0.30, 0.524, 0.932, 1.0. Kris approved the result by ear on 2026-11-27. `nova_edge_v2_picks.json` (added the same day, Kris: the edge must sit in the same stereo field as the other articulations): 575 modes the edge plays and bow and bell barely touch take the stereo picks of one of their band's 8 strongest bow/bell modes, so the edge has the band-by-band left/right pattern BOW, BOW2, BELL and BELL2 share (within 0.41-0.65 dB of it, before 0.79-1.33). BOW and BELL change only in stereo, 21-37 dB below the signal.
- `bow_shoulder_v2/` (added 2026-11-28: NOVA RIDE's bow shoulder from new captures). Built by the project session from new SPEAR captures Bow Shoulder V1-V3 (the captures stay out of the repo) with edge v2's builder, on NOVA's 2304 modes (after edge v2). `nova_bow_shoulder_v2_npz.json`: envelope data in the edge NPZ's format (velw, 22-band envelopes cleaned as edge v2's, the RMS correction), velocities 0.21, 0.792, 1.0 from the captures' levels; 96-99 % of each capture's energy lands on a NOVA mode. The harder captures' decay after 100 ms plays 5 % (0.792) and 15 % (1.0) faster, so harder hits shorten as bow tip does; the soft capture is as recorded. `nova_bow_shoulder_v2_settings.json`: BOW2's level rule (matched to BOW at 0.9, then +1 dB) and velocity-curve rule, with the test bake's values. `assemble_reference.py`: documents exactly how the approved test bake was assembled from the shipped bake and the NPZ file (the shoulder data in the edge's place, played on EDGE at position 0.0; reference only). Approved by ear on 2026-11-28. Revision 2 the same day, from renders through PR #87's engine: the soft capture's first 60-100 ms 3 dB higher above 1 kHz (more attack on soft hits), and the harder captures' decay 15 % (0.792) and 35 % (1.0) faster (was 5 % and 15 %). Revision 3 the same day: `level_db_by_velocity` in the NPZ file, a level per velocity for BOW2's envelope strikes that replaces its two-point velocity curve, so BOW2 sounds 1 dB louder than BOW at every velocity (before, its loudness barely rose from 0.6 to 1.0).
- `tip.json` and `shoulder.json` reference `nova_vel_participation_tip.json` and `nova_vel_participation_shoulder.json`, which are not in the package. Those two overlays cannot be loaded.
- The bow-shoulder baseline render peaks at 1.28 (above full scale) at velocity 0.9. This is the locked behaviour.

# Smoke Flat Ride (602) and Hammered Thin Ride (Bettis)

Imported 2026-10-14 from `Cymbalis_V8_Package_602_final.zip`, unchanged. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/602/602_Baseline3.json` | `cc3a078daf1a6b2dc590216dd8e0a2ca` |
| `presets/602/articulations/bow.json` | `5b29827f702c63a0e43e3f2a516f48b8` |
| `presets/602/articulations/edge.json` | `1b6cb8868bf449a9ad0f070652de9379` |
| `presets/602/data/602_edge_benv_trigger.json` | `4a99feb41f6a98cdad203d9b11b40836` |
| `presets/602/data/602_edge_npz_gamma_tc.json` | `56896ca35bbbbfba029280f782fcf8a8` |
| `presets/602/data/602_fingerprint_gamma.json` | `afc60b4e433c2865b5035abba76308d0` |
| `presets/602/data/602_pkt_data.json` | `21cd5405816d1dac6819a73dd56a1977` |
| `presets/bettis/Bettis_Baseline1.json` | `a22ce1165c84293b3ef5fff17e51e684` |
| `presets/bettis/data/bettis_band_envelopes.json` | `2bde84a5187dafbd227a15291d1f2cc4` |
| `presets/bettis/data/bettis_bell_excitation_ratios.json` | `3dcc4ce04272717c36c70a0e622f035a` |
| `presets/bettis/data/bettis_bow_vel_tilt.json` | `9ac527647b348373ed21069ad139d4a5` |
| `presets/bettis/data/bettis_clusters_full.json` | `7ac72a068981f1a9c5ba07a9a92eb48b` |
| `presets/bettis/data/bettis_edge_band_envs.json` | `37df6178278b7ce00aab9ceb0b238265` |
| `presets/bettis/data/bettis_edge_excitation_ratios.json` | `c07e54305fa73fea4e6cdec88a3930cc` |
| `presets/bettis/data/bettis_edge_excitation_ratios_neutral.json` | `48094acc45dc239bd6f4d1c08807eab3` |
| `presets/bettis/data/bettis_edge_npz_data.json` | `1a423771e81a1b783cea5cc726427514` |
| `presets/bettis/data/bettis_edge_vel_tilt.json` | `331ce293c41c3ea4a4a589d4705d05ac` |
| `presets/bettis/data/bettis_exc_norm_band4.json` | `16ad9f8f26a0aa9203cc33b8f47fb892` |
| `presets/bettis/data/bettis_fingerprint.json` | `c55d620ec6fe37f169321b73f50550a8` |
| `presets/bettis/data/bettis_pkt_data.json` | `7121b09e07e3c7619d6cf576da8a36e8` |

## Notes

- 602 has bow and edge only. Its two overlays (`bow.json`, `edge.json`) are empty.
- Bettis has no articulation overlays. `Bettis_Baseline1.json` sets `nl_amount` 1.0; the plugin bakes every preset with `nl_amount` 0.
- Bettis data files not referenced by `Bettis_Baseline1.json` (`bettis_band_envelopes.json`, `bettis_bow_vel_tilt.json`, `bettis_clusters_full.json`, `bettis_edge_excitation_ratios_neutral.json`, `bettis_exc_norm_band4.json`) are kept as delivered.
- Photos: `resources/ui/SmokeFlatRide.png` (714 x 718, MD5 `ad32593c8f50eea6c56d5955f481bff6`) and `resources/ui/HammeredThinRide.png` (709 x 713, MD5 `b1b457e6b28daf4247bf2ed476ae734d`). Both were recompressed losslessly on 2026-10-24 (oxipng); their decoded pixels are those of the imported files (MD5 `f40fc5681149ac288d628909a86968be` and `11157eed92bee276283a317f973a77d3`).

# Swish (22" China, medium heavy)

Imported 2026-10-17 from `Cymbalis_V8_Package_602_final.zip`, unchanged. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/swish/Swish_Baseline1.json` | `05424a58a7f2af49c80cf2d5906d5ed4` |
| `presets/swish/articulations/bow_shoulder.json` | `9754980a4d39c9876a5ae8e053cbdf1c` |
| `presets/swish/articulations/bow_tip.json` | `4a358134c4d7fa0fa485b95389ddbcdc` |
| `presets/swish/data/swish_bell_excitation_ratios.json` | `b14d367d4579e726295fbb961d2c430a` |
| `presets/swish/data/swish_edge_excitation_ratios_neutral.json` | `c02e2f89161eaf66aa98d2badb6ed3e6` |
| `presets/swish/data/swish_edge_npz_data.json` | `75873ff5d13ce3a35446685d79aeb041` |
| `presets/swish/data/swish_edge_vel_tilt.json` | `affb0b8d8187c0b2e19f999e9d7558a5` |
| `presets/swish/data/swish_fingerprint.json` | `2e8334cdea45b65bd81ed40e106c1066` |
| `presets/swish/data/swish_pkt_data.json` | `32bc33fbfcec5b0c1fc199f4cc758340` |

## Notes

- Python baseline: Render 15 (MD5 `314fc74156f202fbf355b4dd269cfce4`), bell ratios v11.
- Overlays: `bow_tip.json` sets `stick_gain` 6.0 (stick-click transient); `bow_shoulder.json` sets it to 0.0.
- The edge NPZ has 20 bands, 100-10000 Hz, six velocities (0.2-1.0) and one velw for all velocities.
- `Swish_Baseline1.json` sets no `edge_band_env_path`, so in Python V19 the NPZ band envelopes never run for Swish (the session summary's "_eb_band_scale not active").
- Photo: `resources/ui/Swish.png` (737 x 747, MD5 `ca66de93c2aae1d2808046f235a1661f`). Recompressed losslessly on 2026-10-24 (oxipng); its decoded pixels are those of the imported file (MD5 `e3b7230754d0a940be6c8e697cabb650`).


# Raven (20" dry ride)

Built 2026-10-26 in the project session from Kris's SPEAR captures (Bell V1-V4, Bow V1-V7, Edge V1-V7; bow and bell with the stick tip, edge with the shoulder) by `build_preset.py` (kept in the project with its documentation, `SPEAR_Preset_Builder.md`, not in this repo). SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/raven/Raven_Baseline1.json` | `f03d08ee5d10cf351a9019c2a876b52e` |
| `presets/raven/data/raven_bell_excitation_ratios.json` | `bdb90d26d2a9bc1a0119c5aea7fcd1ef` |
| `presets/raven/data/raven_build_info.json` | `528384e41cdc74e2e9a6715fdf1db33a` |
| `presets/raven/data/raven_edge_benv_trigger.json` | `0a1f20be7c52c42897acec4b6a01b042` |
| `presets/raven/data/raven_edge_excitation_ratios_neutral.json` | `d6fbff7aa816a34abc62dcd140ee5175` |
| `presets/raven/data/raven_edge_npz_data.json` | `5614a439a80f2a4e47e2ee427743fce5` |
| `presets/raven/data/raven_edge_vel_tilt.json` | `7ca4b1dfe389f178b93ed34c827464b6` |
| `presets/raven/data/raven_fingerprint.json` | `30cb99e57c5f501fe5761227473c5242` |
| `presets/raven/data/raven_pkt_data.json` | `700bda1627e8f58e0e2486f2160efc85` |

## Notes

- Bettis format: fingerprint (900 modes), bell ratios, neutral edge ratios, NPZ edge (7 velocities) with band envelopes, edge pk_t by velocity, edge velocity tilt, and an all-zero edge band envelope file that switches the NPZ envelope on in Python (as the 602's).
- Mode bank: partials of the bow and edge captures clustered within a 0.3 % span; exc from the bow captures only (80th percentile of each capture's normalised peak amplitude), gamma 0.8, modes below 400 Hz x0.65. 682 modes seen in at least 2 bow captures, plus 218 seen only in the edge captures (exc 0: they sound on edge strikes through the NPZ velw).
- T60: log-linear decay fits of the partials, amplitude-weighted median per mode, scaled per one-third-octave band so that the modelled band decay matches the SPEAR band decay of the three loudest bow captures; `t60_scale` 1.0.
- The NPZ edge uses the plugin's 22 one-third-octave bands exactly (89.09 Hz x 2^(j/3)), so the Tuning window's onset-shift bands map one to one. The band envelopes are the SPEAR band levels (loudest band = 1); `edge_rms_correction` divides each band by its velw norm (geometric mean over the velocities, within x0.25-x4), so a band's level follows the SPEAR band level. It acts after the engine normalises the envelope, so a sparse band cannot become the envelope's peak.
- Velocities from the captures' levels (RMS of the first 500 ms relative to the loudest capture of each articulation), in `data/raven_build_info.json` with the SPEAR level targets: BELL +4.72 dB and EDGE +16.23 dB above BOW (Bell V4, Edge V7 against Bow V7).
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bell and bow use the hertz law (v^2).
- Photo: `resources/ui/Raven.png` (712 x 712, transparent, MD5 `16a4fa620ab27117b6aa2c57dad51410`), made 2026-10-26 from Kris's only photo, which is taken at an angle: the rim ellipse (about 34 degrees of tilt) stretched back to a circle, the bell moved back to the centre by a correction that fades out towards the rim. Light and colour (version C2, Kris's choice, replacing version B): the bow's large-scale light and its tint taken from Nova's photo at the same angle, the hammering kept at Nova's local contrast, the edge zone lifted with the bow, the bell and rim moved towards Nova's tint; from about 3 to 4:30 o'clock the bow is version B (the photo's own light, evened out), blended over about 20 degrees. The bell (or centre) zone ends at about 0.29 of the photo's radius.

# Konstan Crash 18"

The preset (DARK CRASH 18" in the plugin) was removed from the plugin on 2026-12-05: its bake and wireframe are gone. The data below stays, locked, with its MD5s.

Built 2026-10-28 in the project session from Kris's SPEAR captures (Bow V1-V6, Edge V1-V7; bow with the stick tip, edge with the shoulder; no bell captures) by `build_preset.py --infer-bell --bell-seed 3` (kept in the project with its documentation, `SPEAR_Preset_Builder.md`, not in this repo). SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/konstan/Konstan_Baseline1.json` | `081621b7b0abf8e3326b6e966e938517` |
| `presets/konstan/data/konstan_bell_excitation_ratios.json` | `ba00beda9a47b75c2d97d8f8141bf3ce` |
| `presets/konstan/data/konstan_build_info.json` | `7f344b6668a273c0b968c60a017e8798` |
| `presets/konstan/data/konstan_edge_benv_trigger.json` | `0fceb8dc0b3dde81810e0e175a75c43e` |
| `presets/konstan/data/konstan_edge_excitation_ratios_neutral.json` | `e8e98e79b42bdf78304a10c84915249c` |
| `presets/konstan/data/konstan_edge_npz_data.json` | `5e152d329e7a88b8438d25fa28164b36` |
| `presets/konstan/data/konstan_edge_vel_tilt.json` | `3aa0644f8767cfa5b1a8c31a6d6a0568` |
| `presets/konstan/data/konstan_fingerprint.json` | `78ef40019a7c36ee44b422a938e899ca` |
| `presets/konstan/data/konstan_pkt_data.json` | `d28a1fe990cc07ca61e445e5098e907b` |

## Notes

- Bettis format, as RAVEN: fingerprint (900 modes), bell ratios, neutral edge ratios, NPZ edge (7 velocities) in the plugin's 22 bands with `edge_rms_correction`, edge pk_t by velocity, edge velocity tilt, and the all-zero trigger file that switches the NPZ envelope on.
- Mode bank: 700 modes seen in at least 2 bow captures plus 200 seen only in the edge captures. The builder now keeps up to 200 places for edge-only modes: without them the bow filled all 900 and the edge's 271 Hz wash mode was missing. RAVEN builds the same.
- T60: decay fits calibrated per band (82 % of the modes have their own fit).
- **T60 refit from the bow captures (2026-10-31, Kris's choice by ear, version C):** the bow's modes above about 1 kHz died 2-3x faster than in the recordings, partly from the per-band calibration and partly from V19's T60 cap (`_T60_CAP_F` / `_T60_CAP_VAL`: 6 s at 1 kHz, 3 s at 4 kHz, 1.6 s at 10 kHz), so the bow sank into its 376-445 Hz modes and sounded lower and unlike the edge. For each mode with exc > 0: the SPEAR partials within ±0.6 % of its frequency in Bow V4, V5 and V6, summed per frame; a straight-line fit of their level in dB from 0.3 to 3 s (at least 20 frames, peak above -75 dB); where at least two captures fit, T60 = their median, the change limited to x1/3-x3. 577 of the 700 bow modes refitted (median x2.6). The fingerprint now holds the effective T60 of every mode (the refit, or the old value after the cap for the others): 597 entries changed, rounded to 4 decimals. These T60s are meant to be used **without** V19's cap: 289 of them are above it. Between 2 and 4 s the bow's spectral centroid goes from about 480 Hz to 1970 Hz (the edge's is about 2700 Hz).
- **The bell is inferred, not captured.** On NOVA RIDE, RAVEN and HAMMERED THIN RIDE the bell excites the same modes as the bow with a consistent tilt in absolute frequency (less below 1.3 kHz, more at 2.5-9 kHz), concentrated in a few modes whose choice nothing measured predicts. The builder applies that tilt (eased below 1.5 kHz), an extra tilt putting the bell's centroid at 0.7 x the bow's, and a per-mode scatter from Nova's and Raven's bells (seed 3) widened to make the bell purer than theirs; chosen by ear by Kris, 2026-10-28. Shaping values in `data/konstan_build_info.json` (`bell_shaping`). Real bell captures would replace it.
- **The bell's scale (2026-11-29, the owner's choice by ear):** the inferred ratios were normalised to their strongest mode, which left the bell's energy (the sum of (exc x ratio)^2) 26.6 dB below the bow's; the other presets' bells are about 10-13 dB below. The engine blends the bell's and the bow's weights linearly by position, so a strike 2-4 % off the bell (HIT VARIATION moves bell strikes inward; BLEND POSITION 1) took a share of the bow louder than the bell: some hits sounded like bow, and BLEND POSITION 1 towards BOW gave hits up to 27 dB louder than the BOW row. Every ratio is now multiplied by 21.4516, so the bell's energy equals the bow's; the bell's shape is unchanged, and with BELL's trim lowered by the same 26.63 dB a strike at exactly 1.0 sounds as before. Record in `data/konstan_build_info.json` (`bell_scale`).
- SPEAR level targets in `data/konstan_build_info.json`: EDGE +13.5 dB above BOW (Edge V7 against Bow V6); BELL +4.72 dB, RAVEN's measured value (the bell is inferred).
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bell and bow use the hertz law (v^2).
- No photo: the plugin draws the wireframe (`docs/ui/wireframe_reference.py`, `konstan`).

# Extra Paper Thin Ride 24"

Built 2026-11-21 in the project session from Kris's SPEAR captures (Bell V1-V3 and Bow V1-V3 with the stick tip, Edge V1, V2, V3, V5 and V6 with the shoulder) by `build_preset.py --low-wash` (kept in the project with its documentation, `SPEAR_Preset_Builder.md`, not in this repo), then reworked by ear with Kris the same day (the edge, below). SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/paperthin/PaperThin_Baseline1.json` | `781ed44492d75bb783ec3714aa6af2e4` |
| `presets/paperthin/data/paperthin_bell_excitation_ratios.json` | `950e1bfaf6debc324f4aedf1bf394715` |
| `presets/paperthin/data/paperthin_build_info.json` | `8b8acbbc4e4a173b1c955074e8e39824` |
| `presets/paperthin/data/paperthin_edge_benv_trigger.json` | `df6358410f155bd495fca7e614288233` |
| `presets/paperthin/data/paperthin_edge_excitation_ratios_neutral.json` | `76066fa231d4b3d2a38b375ee7615b57` |
| `presets/paperthin/data/paperthin_edge_npz_data.json` | `ec17e1ceecad5990fccef5e4e3178223` |
| `presets/paperthin/data/paperthin_edge_vel_tilt.json` | `3fc4c6c51a032b63bd47509730c2f910` |
| `presets/paperthin/data/paperthin_fingerprint.json` | `ed4d79383a83784809276015f6ada6d5` |
| `presets/paperthin/data/paperthin_pkt_data.json` | `adc7aa2818b0896c135312d83d1e1a1b` |

## Notes

- Bettis format, as RAVEN and KONSTAN: fingerprint (900 modes), measured bell ratios, neutral edge ratios, NPZ edge (3 rows) in the plugin's 22 bands with `edge_rms_correction`, edge pk_t by velocity, edge velocity tilt, and the all-zero trigger file that switches the NPZ envelope on.
- Mode bank from the bow captures and Edge V3, V5 and V6: 771 modes seen in at least 2 bow captures and 129 edge-only modes, with up to 24 edge modes in each band below 400 Hz (`--low-wash`, the crash wash).
- **The edge (Kris, by ear, 2026-11-21, "C"; this replaces the first version of this branch, which used Edge V1, V2 and V6):**
  - **Edge V1 and V2 left out:** their onset is as bright as the bow's (centroid 3.7-4.5 kHz in the first 150 ms, the bow 4.3-5.4), and they sounded like a tip.
  - **Rows V5, V3, V6 at velocities 0.536, 0.649 and 1.0**, set so each row renders at its recorded level relative to the loudest (V5 0.552, V3 0.606, V6 1.0). The levels' order differs from the V numbers: V5 is quieter than V3.
  - **Every row uses Edge V5's mode weights (velw).** The loud recordings light up a different set of partials, which Kris heard as a different articulation at high velocity.
  - **The V3 and V6 rows keep each band's level and decay but build up to the band's peak as Bettis's edge does at 0.67 and 1.0** (per band: Bettis's normalised rise up to its peak, then the row's own decay from its peak). As recorded, V3's upper bands peaked within 20-60 ms (a ping) and V6's low bands within 20 ms (a thump); on Bettis the upper bands swell over 200-300 ms at high velocity.
- **T60 refit from the bow captures, as KONSTAN** (see its notes): 653 of the 771 bow modes refitted (median x3.0, the x3 limit); the others keep their T60 after V19's cap. Meant to be baked **without** the cap: 327 are above it. The cymbal rings long: the measured band decays are 10-27 s from 180 Hz to 2 kHz.
- **Bell measured,** not inferred: Bell V1-V3 against the upper half of the bow captures (V2, V3).
- SPEAR level targets in `data/paperthin_build_info.json`: BELL +8.69 dB and EDGE +15.77 dB above BOW (the loudest captures, first 500 ms).
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bell and bow use the hertz law (v^2).
- No photo: the plugin draws the wireframe (`docs/ui/wireframe_reference.py`, `paperthin`), from Kris's photos of 2026-11-21.

# Crash 16"

Built 2026-11-22 in the project session from Kris's SPEAR captures (Bell V1 and Bow V1-V2 with the stick tip, Edge V1-V3 with the shoulder) by `build_preset.py` with the T60 refit (`refit_t60.py`; both kept in the project with their documentation, `SPEAR_Preset_Builder.md`, not in this repo), then calibrated by rendering the plugin against the recordings the captures came from (below). SPEAR files and recordings excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/azcrash/AzCrash_Baseline1.json` | `303e6d9011d13409452962f8bab43685` |
| `presets/azcrash/data/azcrash_bell_excitation_ratios.json` | `e438f54b7e349ca28a291e9767f9a20b` |
| `presets/azcrash/data/azcrash_build_info.json` | `b1f66accd21091d51dada04d1dce7b74` |
| `presets/azcrash/data/azcrash_edge_benv_trigger.json` | `12b196fa0d48141426c79bec6690d1bb` |
| `presets/azcrash/data/azcrash_edge_excitation_ratios_neutral.json` | `f6f971dd825aa7e1bd89698a85ee73a4` |
| `presets/azcrash/data/azcrash_edge_npz_data.json` | `071ebfda929f2cbcf2bdab6999c089ec` |
| `presets/azcrash/data/azcrash_edge_vel_tilt.json` | `29e2b1d6e74224f8b757a8391b39f620` |
| `presets/azcrash/data/azcrash_fingerprint.json` | `5f01196ae1cec10b6dfbbf8d25d0c0dc` |
| `presets/azcrash/data/azcrash_pkt_data.json` | `a80a78f67c30fe86a34334f5bd3e9080` |

## Notes

- Bettis format, as RAVEN, KONSTAN and EXTRA PAPER THIN: fingerprint (900 modes: 706 from the bow captures, 194 seen only in the edge captures), measured bell ratios, neutral edge ratios, NPZ edge (3 rows) in the plugin's 22 bands with `edge_rms_correction`, edge pk_t by velocity, edge velocity tilt, and the all-zero trigger file that switches the NPZ envelope on.
- **T60 refit from the bow captures, as KONSTAN** (see its notes): 617 modes refitted (median x2.1). Meant to be baked **without** V19's cap: 322 of the final T60s are above it.
- **The 152 Hz hum (2026-11-22, Kris: "needs to go"):** the render calibration had stretched four quiet bow modes at 151.2, 151.5, 152.7 and 153.2 Hz (ids 49, 50, 52, 53) to a T60 of 364 s, so after a minute of playing a 152 Hz hum was left ringing for minutes. Their T60 is set back to 12.0 s, their value before the calibration (the neighbouring bow modes: 13.0 s at 127-128 Hz, 5.6 s at 194-196 Hz). Nothing else in the preset changes.
- **Calibrated by rendering (2026-11-22, Kris):** Kris heard the first build's edge as too high-pitched and its bow as too heavy in the low modes, though the captures are of this cymbal. The SPEAR resynthesis matched the recordings (Bow V1 = BeadSoft, Bow V2 = BeadMedium, Bell V1 = BellSoft, Edge V1-V3 = CrashSoft, CrashMedium, CrashLoud) within about 1 dB in every range; the built preset did not: the bow was short of 280-900 Hz with excess lows and highs in its tail, and the loud edge was about 5 dB short below 2.8 kHz with excess 7-18 kHz. So the plugin was rendered and compared with the recordings, and the data adjusted until they matched:
  - **Bow:** mode exc per range from the 0.3-1.0 s spectrum (relative to the highs: 280-900 Hz up about 2.2x), T60 per range from the decay between 0.3-1.0 s and 1-3 s (changes within x0.5-2).
  - **Bell:** the ratios of the modes the bell strikes (exc > 0) scaled per range against BellSoft, not clipped (34 above 1, at most 2.26); modes with exc 0 keep their built value.
  - **Edge:** see the next point.
  - **What remains:** the bow's first 150 ms lacks the strike's low thump and 4-11 kHz sizzle (one fixed decay per mode cannot make them); the bell's tail is thin at 280-900 Hz and bright on top.
- **The edge (Kris, by ear, 2026-11-22):**
  - **One set of mode weights (velw) on every row, Edge V2's.** Below 900 Hz the three captures' matched partials barely overlapped (similarity 0.08 between V2 and V3 below 280 Hz), and Kris heard the loudest edge as a different cymbal.
  - **The modes below 112 Hz weighted from the SPEAR energy within ±4 % of each mode, frame by frame.** On a loud hit the lowest partial glides from about 75 to 111 Hz over the first second, so the builder's ±0.25 % match gave those modes almost no weight, and the loud edge lost its 60-100 Hz body (about 25 dB short of CrashLoud). The split between the sub-89 Hz modes and the 89-112 Hz modes is set per row.
  - **Each row's band envelopes calibrated per band and time window** (0-0.2, 0.3-1.5 and 1.5-4 s) until the plugin matched its recording.
  - **Rows at velocities 0.27, 0.522 and 1.0,** set so each row renders at its recording's level relative to the loudest (0.224, 0.5, 1.0: -13 and -6 dB). The edge's level rises steadily with velocity: -18, -13, -8, -5, -2.4 and 0 dB at 0.15, 0.27, 0.45, 0.6, 0.8 and 1.0.
  - **Every row's envelope peaks at frame 1, band 7 (value 1.0).** The engine normalises a blend of two rows by the blend's peak (and the blended velw by its peak); with the rows peaking in different places, strikes between two rows came out up to about 5 dB louder than the rows themselves. With one set of velw and a shared envelope peak, they don't.
- SPEAR level targets in `data/azcrash_build_info.json`: EDGE +18.1 dB above BOW (Edge V3 against Bow V2, first 500 ms). The only bell capture is soft (Bell V1, -9.66 dB against Bow V2, about level with the soft Bow V1): the bell trim target is -0.7 dB against BOW, as in the renders Kris heard.
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bell and bow use the hertz law (v^2).
- No photo: the plugin draws the wireframe (`docs/ui/wireframe_reference.py`, `azcrash`), from Kris's photos of 2026-11-22.

# Crash 18"

Built 2026-11-29 in the project session from the owner's SPEAR captures of an 18" crash: Bell V1-V3 and Bow V1-V3 (soft, medium, loud) with the stick tip, Edge V1-V3 (soft, medium, loud) with the shoulder. Built by `build_preset.py --low-wash` and `refit_t60.py` only, as `SPEAR_Preset_Builder.md` in the project describes (neither is in this repo), with one change the owner asked for (the 260 Hz pair, below). No calibration against recordings, no values from another preset. SPEAR files excluded. A separate preset from KONSTAN CRASH 18", which stays as it is.

| File | MD5 |
|---|---|
| `presets/crash18/Crash18_Baseline1.json` | `d33e3cbe6fe89cab3ef680e4f3c90a8d` |
| `presets/crash18/data/crash18_bell_excitation_ratios.json` | `f92cad213a862c08352e2635f0307bcd` |
| `presets/crash18/data/crash18_build_info.json` | `ab48043f2125866a823fd282bc3d33ca` |
| `presets/crash18/data/crash18_edge_benv_trigger.json` | `9870f1c76eddc9bfb9f806d042008356` |
| `presets/crash18/data/crash18_edge_excitation_ratios_neutral.json` | `5e291e60bb26cd717a5eff38fb2ea555` |
| `presets/crash18/data/crash18_edge_npz_data.json` | `1d5e4179d4333a86f5ec7996ab43b2db` |
| `presets/crash18/data/crash18_edge_vel_tilt.json` | `486e986463516b07e802fc8771f945d4` |
| `presets/crash18/data/crash18_fingerprint.json` | `d47418b16402921f6bbb6ca91924305a` |
| `presets/crash18/data/crash18_pkt_data.json` | `fb759b96611666c2d543199552e89602` |

## Notes

- Bettis format, as RAVEN, KONSTAN, EXTRA PAPER THIN and CRASH 16": fingerprint (900 modes, 30.4 Hz-20.4 kHz), measured bell ratios (Bell V1-V3 against the upper half of the bow captures, V2-V3), neutral edge ratios, NPZ edge (3 rows, velocities 0.09, 0.308 and 1.0 from the captures' levels) in the plugin's 22 bands with `edge_rms_correction`, edge pk_t by velocity, edge velocity tilt, and the all-zero trigger file that switches the NPZ envelope on (window 11.4 s, 547 frames).
- Mode bank: 756 modes seen in at least 2 bow captures and 144 edge-only modes (exc 0), with up to 24 edge modes in each band below 400 Hz (`--low-wash`, the crash wash).
- **T60 refit from the bow captures, as KONSTAN and EXTRA PAPER THIN:** 645 of the 756 bow modes refitted (median x2.37); the others keep their T60 after V19's cap. Meant to be baked **without** the cap (`T60_UNCAPPED`): 225 are above it.
- **The 260 Hz pair shortened (the owner, 2026-11-29: "remove or greatly shorten").** In the bow captures the 260 Hz partial is strong at the strike and drops about 20 dB in the first 0.5 s; then a quieter partial at the same pitch rings on for 10 s or more. One mode with one decay can't do both: as built, the two modes at 260.46 and 261.11 Hz rang at full strike level for 65-67 s, held almost all of a bow hit's tail after 3 s (in the captures about 8 % of it) and, after a minute of bow playing, were nearly all that was left ringing. Both now take the first half second's decay, T60 1.65 s (Bow V2 1.70 s, Bow V3 1.60 s). Checked by rendering: a minute of BOW hits (every 0.3 s, velocities 0.5-0.75), 5 s after the last hit, -75.9 dB full scale with 150-300 Hz at -37.6 dB of what is left (before: -57.2 dB, and 150-300 Hz -0.1 dB of it). A bow hit's spectrum 3-6 s after the strike now follows Bow V3's from 300 Hz to 5 kHz within about 2 dB. Recorded in `data/crash18_build_info.json` (`mode_260_shortened`).
- SPEAR level targets in `data/crash18_build_info.json`: BELL +1.54 dB and EDGE +14.96 dB above BOW (the loudest captures, first 500 ms).
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bell and bow use the hertz law (v^2), made linear by the tuning block's velocity curve.
- Checked in the project session's bake (scratch): 5 slots, 900 modes, envelope on; trims BELL +0.27 dB, BOW -13.74 dB, EDGE +2.68 dB (capped at a peak of 0.9 before the output gain; +11.09 dB against BOW); levels rise with velocity on all three; the edge's late brightness (0.4-0.8 s) rises from 1.4 to 5.2 kHz (captures 1.0 to 4.4 kHz); `cymbalis_bench` 5.25 % of a core at 44.1 kHz.
- No photo: the plugin draws the wireframe (`docs/ui/wireframe_reference.py`, `crash18`), from the owner's photos of 2026-11-29.

# Stine Flat Ride

Built 2026-11-23 in the project session from Kris's SPEAR captures (Bow V1-V3 with the stick tip, Edge V1-V3 with the shoulder; no bell captures) by `build_preset.py` with the T60 refit (`refit_t60.py`; both kept in the project with their documentation, `SPEAR_Preset_Builder.md`, not in this repo). Built under the working name "New Flat"; Kris named it STINE FLAT RIDE (2026-11-23). It replaces SMOKE FLAT RIDE in the plugin; the 602's data (`presets/602/`) stays in the repo, locked, and the plugin as it was is kept on the branch `backup/smoke-flat-ride-602` (main at `81c1620`). SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/stine/Stine_Baseline1.json` | `e06267e8800a6c8f8ba4a0aad643cc5b` |
| `presets/stine/data/stine_build_info.json` | `99d0995b37c8a7a28a6c6cbd958621c2` |
| `presets/stine/data/stine_edge_benv_trigger.json` | `8657ebfb1096d33188da6d488cdd3b38` |
| `presets/stine/data/stine_edge_excitation_ratios_neutral.json` | `d638cc5d85aabd995d8b314bff2c2062` |
| `presets/stine/data/stine_edge_npz_data.json` | `37487bd3c442c9e16ae0eb6e020fb609` |
| `presets/stine/data/stine_edge_vel_tilt.json` | `45b44a177ecd6f84e2c725115a6eed5a` |
| `presets/stine/data/stine_fingerprint.json` | `ce353bff6f345bf0b832dde4ef491612` |
| `presets/stine/data/stine_pkt_data.json` | `56c43c17328039029fc10e2980606051` |

## Notes

- Bettis format, as RAVEN, KONSTAN, EXTRA PAPER THIN and CRASH 16": fingerprint (900 modes), neutral edge ratios, NPZ edge (3 rows: velocities 0.142, 0.325, 1.0) in the plugin's 22 bands with `edge_rms_correction`, edge pk_t by velocity, edge velocity tilt, and the all-zero trigger file that switches the NPZ envelope on.
- **No bell.** A flat ride: the builder needs `--infer-bell` to run without bell captures, but its bell ratios file is left out and the preset names none, as SMOKE FLAT RIDE has none. The plugin's bell rows play CENTER, a copy of BOW struck at position 1.0, as SMOKE FLAT RIDE's do. `data/stine_build_info.json` still records the inferred bell (`bell_inferred`, a bell level of +4.72 dB): neither is used.
- **T60 refit from the bow captures, as KONSTAN** (see its notes): 520 of 746 bow modes refitted (median x2.29). Meant to be baked **without** V19's cap: 278 of the final T60s are above it. The longest: 39.9 s at 292.7 Hz, 33.4 s and 32.2 s at 252.9 and 253.6 Hz; the captures' low range (89-400 Hz) rings 17.5-33.8 s.
- **The edge envelopes run 30 s (1500 frames) and the envelope window (`edge_band_env_onset_s`) is 30 s**, as CRASH 16"'s. The captures end at 11.7 s, and with the builder's 12.2 s window an edge hit's ring came back about +29 dB at 12.2 s. Each band is extended past its capture by its decay over the capture's last 3 s (T60 limited to 1-60 s); a band that dies inside its capture stays silent. `data/stine_build_info.json` records the builder's values (586 frames, 12.2 s); the preset's are the ones used. In the project session's renders, after one EDGE hit at velocity 1.0 the level stays below its level at 1 s all the way to 30 s; at the window's end it steps up from 74 to 67 dB under the hit.
- SPEAR level target in `data/stine_build_info.json`: EDGE +19.25 dB above BOW (Edge V3 against Bow V3, first 500 ms). The 0.9 cap holds EDGE at -2.95 dB against BOW (trim +5.44 dB; BOW -8.83 dB).
- Not the 602: the captures' strongest ringing partials (bow about 400, 557, 595, 852 Hz and 2 kHz) don't match SMOKE FLAT RIDE's (297-738 Hz). The edge has a low body (117-413 Hz) and brightens with velocity (spectral centroid 0.88, 3.1 and 4.1 kHz from Edge V1 to V3).
- Build-up (LF and MF) as Bettis and Swish; wander, stick click and NL off. No velocity tables: bow uses the hertz law (v^2).

# HI-HAT (14")

Built 2026-11-20 in the project session from Kris's SPEAR captures of a pair of 14" hats: HH Tip V1-V3 (stick tip on the bow, closed) and HH Shoulder Edge V1-V7 (stick shoulder on the edge; V1-V3 closed at three velocities, V4-V7 opened in steps, Kris 2026-11-20). SPEAR files excluded. Not a V19 preset: its own format (`cymbalis-hihat-1`), read by the hi-hat bake, with the strike model in `docs/hihat_reference.py`. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 |
|---|---|
| `presets/hihat/HiHat_A60.json` | `c491060b013d35997116a2ab99eeacea` |
| `presets/hihat/data/hihat_envelopes.json` | `d78586a3de2d06f65bae5764e0d52269` |
| `presets/hihat/data/hihat_weights.json` | `6f9f0a6e61d34fb535ce84647dcaa89d` |
| `presets/hihat/data/hihat_weights_free.json` | `687ef98f22320a52a3c5b99b13df7dc2` |
| `presets/hihat/data/hihat_splash.json` | `c48c4b84649e5202056596e39ede89ab` |
| `presets/hihat/data/hihat_bell.json` | `bdd3cc451fff61a0d7de46fd08abe59b` |

## Notes

- Mode bank: 683 modes, the SPEAR partial frequencies of all ten captures merged within 0.3 %, the strongest per band (12 in each band below 449 Hz, up to 45 above).
- Ten knots (`HiHat_A60.json`): closed TIP and EDGE at velocities 0.3 / 0.6 / 1.0 (V1-V3), and EDGE at openness 0.25 / 0.5 / 0.75 / 1.0 (V4-V7). The open captures' velocities are matched by attack level (first 20 ms) to the closed edge: V4 and V5 about V2 (0.6), V6 and V7 about V3 (1.0). V4 and V5 measure almost the same (level and decay).
- Per knot: the band envelope (22 plugin bands, 10 ms frames, the SPEAR band amplitude from the first frame with a partial) and each mode's weight within its band (unit norm per band; SPEAR energy within 0.4 % of the mode in the first 300 ms, floored at 8 % of the band's strongest).
- What the captures show: closed hits fade 20 dB in about 0.1 s in the upper bands, with a low body around 150-300 Hz; open hits ring 2-2.5 s (V4, V5) to 4-6 s (V6, V7) and lose the low body. SPEAR shows every strike rising over 20-40 ms (its analysis window), which sounds like the pedal closing the cymbals rather than a stick: the stick articulations replace that rise (`docs/hihat_reference.py`); the FOOT articulation keeps it.
- `hihat_weights_free.json` (added 2026-11-21, Kris: "version C"): the fully open knot (V7) as a single free-ringing cymbal, its mode weights from the SPEAR partials lasting at least 0.4 s only, each partial to its nearest mode, no floor (237 modes above 0.05, against 510). The fully open capture still has the bottom cymbal in it: its level pulses at about 1 and 4 Hz and its partials are short-lived (about 7,200 tracks in 1.5 s); the long partials are the top cymbal ringing.
- No photo: the plugin draws the wireframe (`docs/ui/wireframe_reference.py`, HI-HAT section).
- `hihat_splash.json` (added 2026-11-25, Kris: the foot splash): three foot splash knots from Kris's SPEAR captures SplashV1-V3 of the same hats (the pedal pressed down quickly and let up, the foot up at the end). Band envelopes and mode weights as the other knots (10 ms frames, 22 bands, the same 683 modes); 961-963 frames (9.6 s). Velocity matched by attack level (first 20 ms) to the closed EDGE: V1 0.72, V2 0.76, V3 0.85 (Kris: the dynamics of this articulation are hard to vary, so the three play at similar levels). Openness 1.0. What the captures show: a wash from the start, peaking within 10-40 ms and staying within about 10 dB of the peak for 300 ms; the first 50 ms close to the closed EDGE's attack (the hats meeting); the ring an open-hat ring (band shape as the open knots, not the closed), longer and darker than the open knots (-40 dB at 5.4-6.6 s against 3.9 s for V7; centroid about 1.4 kHz after 1 s against 3-4 kHz). Read by the hi-hat bake only; no existing file changes. (2026-11-29: the knots' capture names written as Splash V1-V3, without the maker's name; nothing else changed.)
- `hihat_bell.json` (added 2026-11-29, the owner chose it by ear from the project session's renders, "version C"): the hi-hat's BELL, inferred, since there are no bell captures. Per-mode gains (683) on the TIP strike, one row per knot of the TIP path: closed TIP V1-V3 (velocity 0.3, 0.6, 1.0) and the open EDGE knots V4-V7 (openness 0.25, 0.5, 0.75, 1.0), whose weights an open TIP plays. Each row is the preset builder's inferred-bell rule (`--infer-bell`: BELL_RULE eased below 1.5 kHz, BELL_SCATTER_Q drawn with seed 3, BELL_CENTROID 0.7, BELL_CONCENTRATION 2.4) applied to that knot's per-mode amplitude (weight x stick envelope peak in its band), with two changes chosen by ear: above 3 kHz the scatter only lowers a mode (otherwise one mode near 6.3 kHz carried the bell, which sounded small and bright), and the tilt and the scatter scale are fitted together. Each row is normalised to its knot's energy (the lesson from DARK CRASH 18"'s bell); the level comes from the entry's trim, +4.72 dB re TIP closed at velocity 1.0 (the builder's inferred-bell level). The bell is carried mostly by modes near 708 Hz and 1.6 kHz; its centroid is 0.49-0.72 x its knot's. The file's `use` says how a strike picks a row. Made by `claude/hihat_bell.py` in the project (MD5 3531f159f8d496a4dac8eab394a563d0). Read by the hi-hat bake only; no existing file changes.

# Refit data (2026-12-02)

Made in the project session (package version 3.1; not in this repo) from the owner's SPEAR captures of each preset and the plugin engine, fitted on the bakes of `cc28657`; approved by ear by the owner from the project session's test renders. Format `cymbalis-refit-2`, one layout for every preset: the bow bank (`exc_norm`, `t60_s`), the weights of a strike at position 1.0 (`bell`, or `centre` on a flat ride, with the bell's attack gains where it has them), the edge data (`velw`, `velw_normalize`, `rms_correction`, on some presets `envelope_scale` or, from data version 3, `envelope_gain_db`), the wander (`drift_hz` and its tuning values), the edge tail (`edge_tail`) and, on some presets, stick click and build-up tuning values. A bank marked `"unchanged": true` is in the file for the layout's sake only. Written into each bake by `tools/apply_refit.py` (`docs/BUILDS.md`, "Refit data"; `docs/PORT_MAP.md`, live-engine decision 29). Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 |
|---|---|---|---|---|
| `presets/stine/data/stine_flat_ride_refit.json` | STINE FLAT RIDE (superseded by version 3, below) | 900 | 0.142 / 0.325 / 1 | `c0b7536aa68954eae7dd6229a7ae039e` |
| `presets/paperthin/data/paperthin_refit.json` | EXTRA PAPER THIN 24" (superseded by version 3, below) | 900 | 0.536 / 0.649 / 1 | `37f28ec02b09ce8d6529c4a79c7bfccb` |
| `presets/azcrash/data/azcrash_refit.json` | CRASH 16" (superseded by version 2, below) | 900 | 0.27 / 0.522 / 1 | `6aa733680129cdcb56e1ac2fe11f457b` |
| `presets/crash18/data/crash18_refit.json` | CRASH 18" (superseded by version 2, below) | 900 | 0.09 / 0.308 / 1 | `180953db145cc3cc4f3664de4a9d4ae6` |
| `presets/swish/data/swish_refit.json` | SWISH (superseded by version 2, below) | 900 | 0.2 / 0.35 / 0.5 / 0.65 / 0.8 / 1 | `a80b09456160da9831799f3c8eb9e60d` |
| `presets/bettis/data/hammered_thin_ride_refit.json` | HAMMERED THIN RIDE | 780 | 0.273 / 0.355 / 0.545 / 0.67 / 1 | `f13b14eb32c6e99896db667c1f056bfc` |

## Refit data, version 2 (2026-12-03)

Made in the project session (package version 4.2; not in this repo) after the owner listened to the refits above, which they replace on three presets. Same format (`cymbalis-refit-2`, `data_version` 2) and the same tool. The version 1 files stay in the repo and in the table above, marked superseded; STINE FLAT RIDE, EXTRA PAPER THIN 24" and HAMMERED THIN RIDE keep theirs. Each file sits in a `v2` folder under the preset's `data/` (the tool checks the file's name, not its folder). Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces (version 1) |
|---|---|---|---|---|---|
| `presets/azcrash/data/v2/azcrash_refit.json` | CRASH 16" | 900 | 0.27 / 0.522 / 1 | `82eda9a0e88c87f55b356a1aa7655fbf` | `6aa733680129cdcb56e1ac2fe11f457b` |
| `presets/crash18/data/v2/crash18_refit.json` | CRASH 18" | 900 | 0.09 / 0.308 / 1 | `3fcfddc937a5ba3a0ba50b8f30d612ec` | `180953db145cc3cc4f3664de4a9d4ae6` |
| `presets/swish/data/v2/swish_refit.json` | SWISH (superseded by version 3, below) | 900 | 0.2 / 0.35 / 0.5 / 0.65 / 0.8 / 1 | `6bc6bb21a85fd9b0e342d342b9935927` | `a80b09456160da9831799f3c8eb9e60d` |

- **CRASH 16" and CRASH 18"**: the bow and bell rang 9–17 dB shorter than the captures and sat on a handful of modes per band. They are now a dense ring on one smooth ring-time law, with the bell's focus kept: new `exc_norm`, `t60_s` and `bell_weight`. Bow and bell strikes no longer feed the LF and MF build-up (`buildup.tuning_cymbal`: `lf_bow_weight`, `mf_bow_weight`, `lf_bell_weight`, `mf_bell_weight` all 0). The edge data, the edge tail's gains, the drift and the wander are as in version 1. Each file also holds `wander_more_top`, an alternative the owner has not chosen; `tools/apply_refit.py` never applies it.
- **SWISH:** the EDGE attack gains made soft hits sound stick-like, so the SOFT layer's gains are now 0 in every band; the HARD layer's stay. Everything else is as in version 1, its edge level factors (`envelope_scale`) included.

## Refit data, version 3 (2026-12-03)

Made in the project session (package version 5.1 for SWISH, 6.1 for EXTRA PAPER THIN 24", the "Stine bow update" package for STINE FLAT RIDE; not in this repo) after the owner listened to the refits above; each file replaces its preset's latest one. Same format (`cymbalis-refit-2`, `data_version` 3) and the same tool. The files it replaces stay in the repo and in the tables above, marked superseded. Each file sits in a `v3` folder under the preset's `data/` (the tool checks the file's name, not its folder). Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/swish/data/v3/swish_refit.json` | SWISH | 900 | 0.2 / 0.35 / 0.5 / 0.65 / 0.8 / 1 | `cba0bf5c9dca2e23d882231087b6b954` | `6bc6bb21a85fd9b0e342d342b9935927` (version 2) |
| `presets/paperthin/data/v3/paperthin_refit.json` | EXTRA PAPER THIN 24" | 900 | 0.536 / 0.649 / 1 | `53b9132d7d49eec4ced8220c08d584fd` | `37f28ec02b09ce8d6529c4a79c7bfccb` (`data_version` 2, in the first table) |
| `presets/stine/data/v3/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-05; superseded by version 4, below) | 900 | 0.142 / 0.325 / 1 | `68751dc0a412aa92ac6257994f6ddb6d` | `c0b7536aa68954eae7dd6229a7ae039e` (`data_version` 2, in the first table) |

- **SWISH:** the bow rang 5–13 dB shorter than its captures from 3 s on, while the refit edge matched its own, so bow and edge were out of balance. The bow ring times (`t60_s`, which the bell shares) now follow one ring time per one-third-octave band from 283 Hz up (within ±15 % of it), about two thirds of the way from version 2's ring to the captures (the owner's choice by ear, "version C"); 759 modes from 285 Hz change, by 0.6 to 400 times (median 2.8), 0.05–20 s overall. Each band keeps its level at the hit: one factor per band on `exc_norm` (−13.3 to +1.0 dB per mode, largest value 0.93). The edge stays where it was: one factor per band on `edge.velw` (0 to −1.4 dB, the same for every row). The envelopes and their level factors, `bell_weight`, `drift_hz`, the edge tail, the wander, the stick click and the attack gains are as in version 2.
- **EXTRA PAPER THIN 24"** (2026-12-03, the owner's version P2): the owner heard a sizzle on the edge that came in at medium velocities and faded again. Its middle edge row (0.649) was 4–10 dB too bright above 4.5 kHz from 0.1 to 1.5 s against the edge captures, while its neighbours are too dull, so its top end stood far above theirs. The one new entry, `edge.envelope_gain_db`, is a gain over time on that row's envelopes in the five bands from 4.5 kHz up (bands 17–21, 685 frames of 0.02 s, −10 to 0 dB, 0 dB from 3.0 s on), which puts the row between its neighbours. Everything else is as in the file it replaces, apart from its description, date and `data_version`. The soft and loud rows stay dull (the owner chose to leave them).
- **STINE FLAT RIDE** (2026-12-05; the package "Stine bow update", version 2 of 2026-12-04; the owner chose its settings by ear from the project session's scratch renders): the bow's standout tones from 449 Hz up are evened inside each one-third-octave band, each band's summed weight power kept (`exc_norm`); no bow mode from 1.1 kHz up rings longer than its range does in the bow captures, then every bow ring time × 0.75 (`t60_s`, which the centre rows share); `bell_weight` × the old bow weight over the new one, so a strike at position 1.0 keeps its weights. Two entries are new to the format and optional: `bow.attack` (attack band gains for the slots it names, here BOW: the first 40 ms take the bow captures' band shares, levelled so the attack is no louder than without it, then every band 3 dB lower) and `doublets_tuning` (DOUBLETS for the bow at 100 %, with the doublet data version 2 below; every other articulation stays at 0 %). Everything else is version 2's, number for number. The shoulders take the new bank and ring times but no attack gains and no DOUBLETS, and the centre rows ring shorter with the shared ring times; neither was rendered or approved by ear with the bow (not decided; left as the data has it).

## Refit data, version 4 (2026-12-06)

Made in the project session (the package "Stine capture fit"; not in this repo) from a new bow capture of the cymbal the owner supplied (one bow strike, medium forte to forte; not in this repo) and the plugin engine of pull request 107 at `ae84073`, fitted on that bake (MD5 `9698d7e5d68e15cb2827f2b468df3c18`, in `fitted_on`). It replaces version 3. Same format (`cymbalis-refit-2`, `data_version` 4) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v4` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files and the capture excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v4/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 5, below) | 900 | 0.142 / 0.325 / 1 | `b30b640febe508f93dba35454d3231b8` | `68751dc0a412aa92ac6257994f6ddb6d` (version 3) |

- **STINE FLAT RIDE** (2026-12-06; the owner's choice by ear, "L2" with the centre taking half, from the project session's renders): the bow, centre and edge move toward the capture, with more low mids and the modes the capture does not have brought down. Three entries change, everything else is version 3's number for number. `bow.exc_norm`: a gain per mode (the capture's level in a narrow window round the mode minus the bow's, −15 to +20 dB), two thirds of it, then one factor (−1.63 dB) so BOW 0.8 keeps its level over the first 0.5 s; of the 746 modes with bow weight, 383 rise (111 by more than 6 dB, up to 13.2 dB) and 363 fall (49 by more than 6 dB, up to 9.9 dB, at 185 Hz), most of the cuts from 2.3 to 9 kHz. `centre.bell_weight`: the centre takes half of each mode's bow gain, then one factor holds CENTER 0.8 at its level. `edge.velw`: per velocity row only the raises, only as far as the row's one-third-octave balance sits under the capture's, 10 dB at most, then one factor (−1.95 dB) holds EDGE 0.8 at its level. Ring times, the attack gains, DOUBLETS (`doublets_tuning`, the bow at 100 %), the wander and the edge tail are version 3's. The shoulders take the new bank as the bow does; they were not rendered for the owner.

## Refit data, version 5 (2026-12-06)

Made in the project session (the package "Stine attack rim centre", its version 2; not in this repo) on the plugin engine of pull request 107 at `ba8785c` (its bake, MD5 `7065ec5de68da089b21487ef9ac7177a`, in `fitted_on`). It replaces version 4. Same format (`cymbalis-refit-2`, `data_version` 5) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v5` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v5/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 6, below) | 900 | 0.142 / 0.325 / 1 | `9d11bdfd4cdda8e7827b6078d8f0e4b3` | `b30b640febe508f93dba35454d3231b8` (version 4) |

- **STINE FLAT RIDE** (2026-12-06; the owner's choice by ear, "K4", from the project session's renders): the bow's attack, which the owner heard as "a bit much". Only the bow's attack band gains change (`bow.attack.gains_db` and `gains_db_soft`, BOW's first 60 ms); everything else is version 4's, number for number. Below 566 Hz the eight band gains that were above 0 (4.84, 7.08 and 6.82 dB) are 0: version 3 fitted that lift before the bow's weights carried the low mids, which version 4 gave them. From 9 kHz up the two bands are 6 dB lower (−0.98 → −6.98 and −5.71 → −11.71 dB). EDGE, CENTER, both shoulders and RIM are untouched: the attack gains are BOW's alone.

## Refit data, version 6 (2026-12-06)

Made in the project session (the package "Stine attack rim centre", its version 2; not in this repo) on the plugin engine of pull request 107 at `ba8785c` (its bake, MD5 `7065ec5de68da089b21487ef9ac7177a`, in `fitted_on`). It replaces version 5. Same format (`cymbalis-refit-2`, `data_version` 6) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v6` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v6/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 7, below) | 900 | 0.142 / 0.325 / 1 | `f17a8be2840e9fb9051a0bd82058dc19` | `9d11bdfd4cdda8e7827b6078d8f0e4b3` (version 5) |

- **STINE FLAT RIDE** (2026-12-06; the owner's choice by ear, "CH2", from the project session's renders): the centre's highs. The centre (bow weights × `bell_weight`) was 8–13 dB brighter than the bow from 2.3 to 9 kHz against the low mids, its three strongest modes holding over half of each octave from 1.1 to 4.5 kHz. Only `centre.bell_weight` changes; everything else is version 5's, number for number. Per one-third-octave band from 1131 Hz up the centre's weights are compressed (weight^0.5, the band's power kept), then lowered by a tilt (0 dB at 1131 Hz, 8 dB from 2263 Hz up), then one factor (+6.23 dB on every mode) holds CENTER 0.8 at its level over its first 0.5 s. Against version 5: below 1131 Hz every bow-weighted mode +6.23 dB; 1131–2263 Hz −3.2 to +24.9 dB (median +11.0); from 2263 Hz −5.8 to +25.4 dB (median +4.5). Only CENTER and CENTER_SHOULDER change: `bell_weight` acts from position 0.5 up.

## Refit data, version 7 (2026-12-06)

Made in the project session (the package "Stine bow return", its version 1; not in this repo) on the plugin engine of pull request 107 at `8aee0e0` (its bake, MD5 `6bc1b3a1bebbb85409b859df04f23001`, in `fitted_on`). It replaces version 6. Same format (`cymbalis-refit-2`, `data_version` 7) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v7` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v7/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 8, below) | 900 | 0.142 / 0.325 / 1 | `3246f06edbe5fbde7f79ed64dfdff8dc` | `f17a8be2840e9fb9051a0bd82058dc19` (version 6) |

- **STINE FLAT RIDE** (2026-12-06; the owner's choice by ear, from the project session's renders): the bow back to version 3's, the centre and the edge matched to it. The owner compared the bow at each stage of pull request 107 and chose it as it was with version 3; the rim stays as it is. Four entries change; everything else is version 6's, number for number. `bow.exc_norm` and `bow.attack` (`gains_db` and `gains_db_soft`) are version 3's, number for number: version 4's fit of the low mids and version 5's change of the attack are out of the bow. `centre.bell_weight`: up to 1131 Hz the centre (bow weights × `bell_weight`) is version 3's centre; above it, version 6's change of the centre's highs is laid on per mode, against that change's median from 283 to 1131 Hz (+6.23 dB), faded in over 1131–2263 Hz; then every weight 3 dB up (not heard by itself yet). `edge_tail.ln_gain`: every mode and velocity row lowered by 0.67, 1.11, 1.91, 3.45 and 4.66 dB at the snapshots 0.5, 1.1, 2.5, 4.5 and 6.5 s, so that the edge's ring against the bow's is as on `main` before pull request 107 (the bow has rung 25 % shorter since version 3; the edge had kept its ring). `edge.velw` stays version 4's; the ring times, DOUBLETS (`doublets_tuning`) and the wander are as before.

## Refit data, version 8 (2026-12-06)

Made in the project session (the package "Stine bow tones", its version 1; not in this repo) on the plugin engine of pull request 107 at `49a4a51` (its bake, MD5 `35d08234af3f330cbaeeb397b021c022`, in `fitted_on`). It replaces version 7. Same format (`cymbalis-refit-2`, `data_version` 8) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v8` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v8/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 9, below) | 900 | 0.142 / 0.325 / 1 | `dfe239199b0dd7c9578a760438ff91a2` | `3246f06edbe5fbde7f79ed64dfdff8dc` (version 7) |

- **STINE FLAT RIDE** (2026-12-06; the owner's choice by ear, "1a", from the project session's renders on the pull request's engine): the bow's high tones. Version 7's bow had many tones of a similar level 15 to 50 Hz apart above 2.3 kHz, which the owner heard as a sizzle the real cymbal does not have. Two entries change; everything else is version 7's, number for number. `bow.exc_norm`: from 1131 Hz up each mode's weight moves in dB toward its weight on `main` (the archived bake of 2026-12-05) by a share that rises linearly in log frequency from 0 at 1131 Hz to one half from 2263 Hz up, then each one-third-octave band is scaled back to the power it had in version 7; 530 modes change, none below 1147 Hz, by −11.7 to +3.0 dB (3.8 dB rms above 2263 Hz). `centre.bell_weight`: version 7's divided by the same factor per mode, so the centre's strike weights (bow weight × `bell_weight`) are version 7's (within 2e-16) and the centre keeps its sound. Ring times, the attack gains, the edge (`edge.velw`, the edge tail), DOUBLETS (`doublets_tuning`, the bow at 100 %) and the wander are version 7's: the owner sets the bow's DOUBLETS and the wander by hand in the tuning.

## Refit data, version 9 (2026-12-06)

Made in the project session (the package "Stine late band", its revision 2; not in this repo) on the plugin engine of pull request 107 at `becf017`, whose preset data `main` carries unchanged since `6e85f46` (its bake, MD5 `0b333f8ba57c67ff25d25e3560095b2c`, in `fitted_on`). It replaces version 8. Same format (`cymbalis-refit-2`, `data_version` 9) and the same tool. The file it replaces stays in the repo and in the table above, marked superseded. The file sits in a `v9` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v9/stine_flat_ride_refit.json` | STINE FLAT RIDE (2026-12-06; superseded by version 10, below) | 900 | 0.142 / 0.325 / 1 | `56fe548325ff10537662f677b1dbc2ac` | `dfe239199b0dd7c9578a760438ff91a2` (version 8) |

- **STINE FLAT RIDE** (2026-12-06; the edge's change confirmed by ear by the owner, the bow's taken in by the owner's choice): a band that hangs on late. The owner heard a short, high, sizzling sound coming up about 1.5 to 1.7 s after soft and medium-soft EDGE strikes, and something like it on BOW. Two entries change; everything else is version 8's, number for number. `edge.envelope_gain_db` (new in this preset's refit data; `tools/apply_refit.py` already takes it): a gain over time on one level curve, row `[1]` (the medium-soft capture, velocity 0.325) and band `[18]` (5712–7137 Hz), 1500 frames of 0.02 s: 0 dB up to 0.72 s and after 3.48 s, −23.81 to +1.12 dB between (−0.64, −5.21, −10.76, −7.52 and −7.69 dB at 1.0, 1.4, 1.6, 1.8 and 2.0 s). In that capture the band fell only 1.2 dB from 1.0 to 1.6 s while the bands beside it fell 10 and 12.6 dB, then dropped; the gain makes it fall like the mean of the two bands beside it from 0.7 s on. `bow.t60_s`: every mode from 1400 Hz up is limited to 1.3 times the median ring time of the modes within half an octave either side of it (the mode itself included); 117 of the 595 modes there are shortened, none below 1437.9 Hz, to 0.52–0.996 of their ring time (median 0.89). The modes below 1400 Hz, the bow's and the centre's weights, the attack gains, the wander, `edge.velw`, the edge tail and DOUBLETS (`doublets_tuning`, the bow at 100 %) are version 8's: the owner sets the bow's DOUBLETS and the wander by hand in the tuning.

# Doublet data (2026-11-30)

Made in the project session (scripts in the project, `claude/Doublets_Build_Scripts.md`; not in this repo) from the owner's SPEAR bow captures of each preset and the plugin engine on `main` (`cc28657`). Format `cymbalis-doublets-1`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Twins | MD5 |
|---|---|---|---|
| `presets/stine/data/stine_flat_ride_doublets.json` | STINE FLAT RIDE (superseded by version 2, below) | 63 (18 measured, 45 fill) | `f589060aca98c32b46b78192018fab37` |
| `presets/bettis/data/hammered_thin_ride_doublets.json` | HAMMERED THIN RIDE | 85 (35 measured, 50 fill) | `3e9233158840f5c76c77d78543353811` |
| `presets/paperthin/data/paperthin_doublets.json` | EXTRA PAPER THIN 24" | 100 (30 measured, 70 fill) | `f46f62fcc51b8f8b6454e38da732cf43` |


## Refit data, version 10 (2026-12-18)

Made in the project session on `main` at `3c934e1` (its bake, MD5 `fd0b74daf7f438d2efe5aae52aa32dd0`, in `fitted_on`), fitted to a playing recording of this cymbal that the owner supplied (measurement only; the recording is not in the project or the repo). It replaces version 9. Same format (`cymbalis-refit-2`, `data_version` 10) and the same tool, with a companion tuning file for the band gains, which the refit format does not carry. Both files sit in a `v10` folder under the preset's `data/`. Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Modes | Edge rows | MD5 | Replaces |
|---|---|---|---|---|---|
| `presets/stine/data/v10/stine_flat_ride_refit.json` | STINE FLAT RIDE | 900 | 0.142 / 0.325 / 1 | `e341a32da29d8a29912d6a0d6934c0b7` | `56fe548325ff10537662f677b1dbc2ac` (version 9) |
| `presets/stine/data/v10/stine_flat_ride_fit2.tuning.json` | STINE FLAT RIDE | | | `4c6de22d3a828053a84dbe7d8ad8e885` | (new) |

- **STINE FLAT RIDE** (2026-12-18; "FIT2", the owner's choice by ear from the project session's renders; the bow shoulder to play as the FIT2 bow, the owner's choice the same day): the bow bank fitted again from the recording's bow-tip hits. The bank's mode frequencies line up with the recording's partials (its strongest within 0.1 %), so the bank is kept. `bow.t60_s`: each mode's ring time from how its partial dies away after a free hit (805 of 900 measured over at least 8 dB; the rest take their one-third-octave band's median ratio), between 0.5 and 4 times version 9's and at most 20 s (859 modes change, median ×1.28); then the late tail 15 % shorter, the owner's choice by ear the same day: each ring time T becomes T × (1 − 0.15 × s), s = smoothstep((T − 2.5 s) / 3.5 s), so modes ringing 6 s or longer ring 15 % shorter, modes under 2.5 s are unchanged and in between it eases in (440 modes change, 227 by the full 15 %). `bow.exc_norm`: each mode's level moved toward the recording's by at most 6 dB inside its band, then each band's level over the first 0.3 s put back to version 9's (746 modes change, −9.0 to +8.4 dB). `bow.attack` (BOW and BOW_SHOULDER) and `centre.attack` (CENTER, the same values): attack time 12 ms; below 283 Hz version 9's gains (+4.84 dB); from 283 Hz each band raised (−12 to +12 dB) so its tick stays at version 9's while the band gains lower its ring. The tuning file is the bake's own tuning (as the plugin saves it at `3c934e1`) with `band_gains_db` on `bow`, `bow_shoulder` and `center`: 0 dB below 283 Hz, then −1.57, 0, −2.15, −8.11, −4.58, −6.60, −7.75, −10.11, −10.35, −14.53, −11.90, −18.25, −13.47, −12.05, −7.84 and 0 dB: each band's ring (0.3–1.0 s) set under its own tick as in the recording, a measure the microphone's colour drops out of. Everything else is version 9's, number for number: the wander, `centre.bell_weight`, `edge.velw`, the edge envelopes and their gain, the edge tail and DOUBLETS.

## Notes

- **What a twin is.** A partner of an existing mode of the preset's bank: `parent_index` (the bake's mode order; `parent_hz` to check it), `split_hz` away from it (the beat rate; the sign says above or below), amplitude `ratio` to its parent. The pair keeps the parent's energy: parent × 1/√(1+r²), twin × r/√(1+r²). Everything else of the twin is its parent's (T60, drift, stereo picks, wander, every per-mode value).
- **Why.** A real cymbal's modes come in near-degenerate pairs a few Hz apart that beat slowly; the preset builder merges any partials within ±0.25 % into one mode, so the banks have no pairs closer than 2 Hz and, above 2 kHz, none within 5 Hz. In the plugin, the bow and bell of these presets barely move above about 1.3 kHz (0.1–0.3 dB of band movement against 0.6–1.5 dB in the captures). NOVA's bank, which has close pairs, is the one preset whose bow and bell move there (see the project's `claude/Shimmer_Data_Check.md`).
- **Measured twins.** The long-lived partials (2 s or more) of the bow captures that beat clearly (at least 1 dB RMS once the decay is removed, a spectral peak 10 dB over the mean, 0.4–7.9 Hz, from 283 Hz), mapped to their bank mode within ±0.25 %: split = the measured beat rate, ratio from the measured depth (two equal-decay partials).
- **Fill twins.** Each band from 713 Hz to 7.2 kHz whose movement in a lone BOW 1.0 strike stayed under 90 % of the bow captures' median movement got twins on its strongest other bow modes (5, or 10 where 5 fell short), splits spread 0.8–1.2 × the band's measured rate, the ratio fitted to the recorded movement over calibration renders of the plugin engine (the bake as on `main`, MD5 in `fitted_on`). No twin lies within 0.05 Hz of another mode or twin: where a fill twin would have (STINE fill twin 31, HAMMERED THIN RIDE fill twin 36), it sits on the other side of its parent, at the same split and ratio; the band movement is unchanged.
- **Band movement** (per one-third-octave band, 0.4–4 s after the strike, 10 ms RMS in dB, quadratic decay removed, 0.4–8 Hz, RMS): `bands` gives, per band, the captures' median (`recordings_db`), the plugin as on `main` (`now_db`) and with every twin at its ratio (`doublets_db`).
- **Captures.** STINE: bow V1–V3. HAMMERED THIN RIDE: bow V1–V3 (these captures' bow and bell match its bank best; its edge captures less clearly). EXTRA PAPER THIN: bow V1–V3.
- **Approval.** STINE and EXTRA PAPER THIN chosen by ear by the owner from the session's renders (2026-11-30, "measured with fill"); HAMMERED THIN made the same way the same day.

## Doublet data, version 2 (2026-12-05)

Made in the project session (the package "Stine bow update"; not in this repo) with the refit data version 3 above, which it goes with: its twins were fitted on that version's bow weights and ring times. Same format (`cymbalis-doublets-1`, `data_version` 2) and the same tool (`tools/add_doublets_data.py`). The version 1 file stays in the repo and in the table above, marked superseded. The file sits in a `v2` folder under the preset's `data/`. Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Twins | MD5 | Replaces |
|---|---|---|---|---|
| `presets/stine/data/v2/stine_flat_ride_doublets.json` | STINE FLAT RIDE | 531 (233 measured, 298 drawn) | `f9dad1e15e6bdb15e0caff4b13b4fc25` | `f589060aca98c32b46b78192018fab37` (version 1) |

- **Which modes.** Every mode from 280 Hz to 11 kHz whose bow weight is within 45 dB of the largest gets one twin, fitted on the bow captures V2 and V3. **Measured:** the tone at the mode's frequency is clear in a capture; with its straight decay removed, the rate of its strongest rise and fall (1–9 Hz) is the split, and the ratio is the one at which two beating tones move as much as the tone does. **Drawn:** no clear tone; split and ratio drawn from the measured twins of the same octave. The sign of each split is random.
- **Above 2.3 kHz** each ratio is lowered so its pair moves by k times what it did (k 1 at 2263 Hz down to 0.38 at 5.4 and 7.6 kHz, 0.4 at 10.8 kHz): the borrowed values moved the high tones up to twice as much as the captures and a playing recording. Ten twins moved to the other side of their parent, or 0.13 Hz further out, to keep 0.05 Hz clear of every other mode and twin.
- **Where it plays.** The refit data version 3, and versions 4 to 9 after it, set the bow's DOUBLETS to 100 % in the bake (`docs/TUNING.md`, "DOUBLETS"); every other articulation stays at 0 %.

# Strike data (2026-12-05)

Made in the project session (the packages "Stine rim strike", data version 1, "Stine rim rework", data version 2, "Stine rim top", data version 3, 2026-12-06, "Stine attack rim centre" (its version 2), data version 4, 2026-12-06, and "Stine bow tones" (its version 1), data version 5, 2026-12-06; not in this repo) from three rim strikes in a playing recording of a flat ride of the same model, on the preset's own modes; its velocity response is designed, not measured. Format `cymbalis-strike-1` (with an optional `velocity_rules` entry since data version 4). Written into the bake by `tools/add_strike_data.py` as an entry of its own (`docs/BUILDS.md`, "Strike data"; `docs/PORT_MAP.md`, "Rim strike", and live-engine decision 35). Added only: no existing file changes. SPEAR files excluded. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | Preset | Entry | Modes listed | MD5 |
|---|---|---|---|---|
| `presets/stine/data/stine_flat_ride_rim_strike.json` | STINE FLAT RIDE | RIM (`rim`) | 62 of 900 (32 main, 30 ring) | `e939d77389bf8978753f11d51de127dd` |
| `presets/stine/data/v2/stine_flat_ride_rim_strike.json` | STINE FLAT RIDE | RIM (`rim`) | 676 of 900 (343 main, 333 ring) | `e0557f8aefc3650e0da94044629bcca3` |
| `presets/stine/data/v3/stine_flat_ride_rim_strike.json` | STINE FLAT RIDE | RIM (`rim`) | 809 of 900 (410 main, 399 ring) | `794ac8bfc03660acc4a244b7f236bb2f` |
| `presets/stine/data/v4/stine_flat_ride_rim_strike.json` | STINE FLAT RIDE | RIM (`rim`) | 809 of 900 (410 main, 399 ring) | `3edf7a0d0093fd3727f6292353963cc0` |
| `presets/stine/data/v5/stine_flat_ride_rim_strike.json` | STINE FLAT RIDE | RIM (`rim`) | 809 of 900 (410 main, 399 ring) | `92ac3e57512ce00be74ff55f13bb64f6` |

- **What it holds.** Each listed mode's index (the bake's mode order), its frequency (to check it, within 1e-3 Hz of the bake's), its role and its weight at the reference velocity 0.6; the ring modes' own ring times; the main modes' ring time at 0.6 and its velocity rule; the velocity rules on the weights and the strike's level. Since version 4 the four velocity rules are numbers in the file (`velocity_rules`: `level_db_per_unit`, `ring_db_per_unit`, `top_db_per_unit`, `main_ring_octaves_per_unit`, per unit of velocity above 0.6); a file without them takes `tools/add_strike_data.py`'s own, 8, 18 and 12 dB and 2 octaves, which versions 1 to 3 were made with. Every mode it does not list is silent in the strike.
- **Approval.** The owner's choice by ear from the session's scratch prototype (its version 5 with the velocity response, 2026-12-04), as a starting place; the RIM row, hit display and TUNING values approved on 2026-12-05.
- **Version 2** (2026-12-06; in the bake until version 3, `docs/PORT_MAP.md`, "Rim strike", "Data version 2"). Version 1 was fitted on the sum of the two channels. About half of this preset's modes leave the two channels with opposite sign (`pick_l`, `pick_r`), so in stereo version 1 played almost out of phase (left/right correlation about −0.8, 10 dB lost in a mono sum), and it carried each band on one to five modes. Version 2 keeps version 1's format, band balance (each one-third-octave band's main power and ring power), two decays and velocity rules, and changes which modes carry them: half of each band's power stays on version 1's modes, the other half is spread over all the band's modes in proportion to the edge strike's weights, and each weight is set per channel. Ring modes ring at the bake's ring time (at most 3 s from 1 kHz up, 6 s below), main modes at the main ring time. `level.gain_db` −0.581, for the same level over the first 0.3 s as version 1. The owner's choice by ear ("D50", 2026-12-05) from renders on pull request 107's engine. Version 1's file is unchanged.
- **Version 3** (2026-12-06; in the bake until version 4, `docs/PORT_MAP.md`, "Rim strike", "Data version 3"). The owner asked for the strike to excite the cymbal's higher modes as well. Below 2.26 kHz it is version 2, weight for weight. From 2.26 to 4.53 kHz every listed mode is 7 dB up and from 4.53 to 9.05 kHz 9 dB up: a cut made by ear on the first prototype (4 dB, then 6 dB), undone, then 3 dB more. From 9.05 to 14.37 kHz 133 modes are added, where version 2 had none: main and ring in turn up the band, in proportion to the edge strike's weights, ring 10 dB under main, each weight set per channel. Their level was set by render, 10 dB under the 4.53–9.05 kHz band over the first 60 ms at velocity 0.6. Ring modes ring at the bake's ring time, main modes at the main ring time. `level.gain_db` −0.581 and the velocity rules are version 2's. The owner's choice by ear ("E3", 2026-12-05) from renders on pull request 107's engine. The files of versions 1 and 2 are unchanged.
- **Version 4** (2026-12-06; in the bake until version 5, `docs/PORT_MAP.md`, "Rim strike", "Data version 4"). The owner heard version 3 as "way too loud overall, not ringing enough, and the attack is a bit much", and lacking the high tones the centre has, against the recording. Version 3's 809 modes, roles and ring modes' ring times, with: flatter velocity rules, now in the file (the strike's level 0 dB per unit of velocity, was 8; the ring modes 9 dB, was 18; the modes from 1131 Hz up 6 dB, was 12; the main ring time 2 octaves, as before); every ring mode 6 dB up and the main ring time at 0.6 0.8 s (was 0.6 s); every main mode from 2.26 kHz up 3 dB down; then, per one-third-octave band from 1131 Hz to 11.4 kHz, half the gain that brings the band to the level the recording's three rim strikes have there against 283–566 Hz (0–60 ms after the strike for its main modes, 60–300 ms for its ring modes; found by render, −10 to +20 dB), with half of each band's main power re-spread in the pattern of the centre's weights (the bake's `exc_norm` × `bell_weight` with refit data version 4, per channel). Below 1131 Hz the main modes' weights are version 3's. `level.gain_db` −8.112: the strike 6.0 dB under BOW (as it was with refit data version 4) over its first 0.3 s at velocity 0.6, held through the change to its highs. The owner's choice by ear ("R1", then "RH1", 2026-12-06) from renders on pull request 107's engine. The files of versions 1 to 3 are unchanged.
- **Version 5** (2026-12-06; in the bake since then, `docs/PORT_MAP.md`, "Rim strike", "Data version 5"). Version 4 with `level.gain_db` 0.936 dB higher (−8.112 → −7.176), and its own `data_version`, `date`, `what` and `supersedes` entries; the modes, roles, ring times and velocity rules are version 4's. Version 4's level was set against the bow as it was then (RIM minus BOW over the first 0.3 s −7.7, −6.7, −5.4 and −0.7 dB at velocity 0.2, 0.35, 0.5 and 1.0); refit data version 7's bow, about 1 dB louder there, had brought that to −8.7, −7.8, −6.6 and −1.9 dB. Version 5 puts it back with refit data version 8's bow (−7.6, −6.6, −5.5 and −0.8 dB). Made in the same package as refit data version 8 and chosen with it, by ear, from renders on pull request 107's engine. The files of versions 1 to 4 are unchanged.

# PRIMAL STACK (2026-12-12)

The base data of 20" 13" 9" PRIMAL STACK (`primal_stack`): a china stack, closed hats sitting on it and a 9" bell upside down on the hats (CHIME), three pieces of one preset. Made in the project session (the package "Primal Stack, part 1", 2026-12-11/12; not in this repo) from captures and recordings that never enter this repo, SPEAR files included. The five base bakes are in the plugin's bake format (version 1) but were built outside the repo, so `tools/bake_preset.py` cannot remake them: they are locked source data, as the preset files above are. The compiled-in bakes are built from them (`docs/BUILDS.md`, "PRIMAL STACK"): five base bakes, three compiled-in parts since 2026-12-14 (notes below). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/primal_stack/base/primal_stack_china_tip.bake.json` | part `china_tip`: the china's bow captures (its EDGE entry plays CHINA TIP) | `4eb05add931afc02c5ac007207c840b0` |
| `presets/primal_stack/base/primal_stack_china_edge.bake.json` | part `china_edge`: the china's edge captures (CHINA EDGE) | `1c17a7e70a687649b32f9dec65ef1382` |
| `presets/primal_stack/base/primal_stack_hats_tip.bake.json` | part `hats_tip`: the hats' bow captures (HATS TIP) | `37b6b89266b5e97c85d6208ab400269a` |
| `presets/primal_stack/base/primal_stack_hats_edge.bake.json` | part `hats_edge`: the hats' edge captures (HATS EDGE) | `76103af3c753d7ea997acd56eb1ef4e1` |
| `presets/primal_stack/base/primal_stack_chime.bake.json` | part `chime`: one bank, two own-mode entries CTIP and CEDGE (CHIME TIP, CHIME EDGE) | `522459ad5d791b823ba10611a38e9d10` |
| `presets/primal_stack/data/primal_stack_rows.json` | the rows data (format `cymbalis-stack-rows-1`, data version 1) | `ae462b6898cadcafe624af2abe76ab3b` |

## Notes

- **The base bakes.** Each is one bank of modes, one per captured row of the china and the hats (until decision 42 each was a part and one `FastEngine` of its own). Each has a tuning block (output gain −11 dB and the values the owner chose) and a geometry block; none has level trims, skip thresholds or a sizzle chain. The china's bakes are at the captured pitch, with its tail extension already in them. The parts' BELL and BOW entries are the builder's and play nowhere.
- **The rows data.** The pieces and their parts (each piece's default `pitch_semitones` and `noise_level_db`, and whether it has noise); the six rows (part, entry, position, stick); for each china and hats row its round-robin captures (CHINA TIP 4, CHINA EDGE 2, HATS TIP 1, HATS EDGE 1), each with its envelope velocity row, `gain_db`, `mode_share` (10 ms frames × 22 bands) and `noise_rms` (512-sample frames at 48 kHz × 22 bands); for the chime rows a `gain_db`. Its `units` say what each number is. Sources are named by piece and capture only. `tools/add_stack_rows.py` writes it into the part bakes (`docs/BUILDS.md`, "PRIMAL STACK"; `docs/PORT_MAP.md`, live-engine decisions 38 to 40).
- **Approval.** Every setting chosen by ear by the owner from the project session's renders (2026-12-11/12).
- **One part per piece** (2026-12-14; `docs/PORT_MAP.md`, live-engine decision 42). The base data are unchanged: the six files above, their MD5s checked again that day. The build has one step more: after `tools/add_stack_rows.py`, `tools/merge_stack_part.py` merges each piece's TIP part into its EDGE part (`china_tip` into `china_edge`, `hats_tip` into `hats_edge`), so the compiled-in bakes are three, `primal_stack_china`, `primal_stack_hats` and `primal_stack_chime` (`docs/BUILDS.md`, "PRIMAL STACK"). The four former part bakes in `resources/presets/` are gone; the base bakes stay one per captured row.

# CHIME STACKS (2026-12-13)

The base data of 9" 6" CHIME STACK (`chime_stack_9_6`) and 10" 7" CHIME STACK (`chime_stack_10_7`): in each, a larger chime bell up with a smaller chime upside down on it, bell to bell with felt between; each chime is a piece and a part of its own (live-engine decision 41). Made in the project session (the package "Chime Stacks", 2026-12-13; not in this repo). The 9" chime is PRIMAL STACK's chime: it has no base bake of its own, and its part is built from `presets/primal_stack/base/primal_stack_chime.bake.json` (`522459ad5d791b823ba10611a38e9d10`, above). The 6", 7" and 10" chimes are derived from it by the project session (a flat bronze plate 1/4" thick at every size, the thick-plate bending dispersion; `docs/PORT_MAP.md`, "CHIME STACKS"). Their base bakes are in the plugin's bake format (version 1) but were built outside the repo, so `tools/bake_preset.py` cannot remake them: they are locked source data, as the preset files above are. The compiled-in bakes are built from them (`docs/BUILDS.md`, "CHIME STACKS"). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/chime_stack_9_6/base/chime_stack_9_6_chime_6.bake.json` | part `chime_6` of `chime_stack_9_6`: the 6" chime, two own-mode entries CTIP and CEDGE (6" TIP, 6" EDGE) | `8554c06e9a1273e5197d04187475072f` |
| `presets/chime_stack_9_6/data/chime_stack_9_6_rows.json` | the rows data of `chime_stack_9_6` (format `cymbalis-stack-rows-1`, data version 1); its part `chime_9` names PRIMAL STACK's chime base bake | `4f2590c9325e07dc891b6aae535478c7` |
| `presets/chime_stack_10_7/base/chime_stack_10_7_chime_10.bake.json` | part `chime_10` of `chime_stack_10_7`: the 10" chime (10" TIP, 10" EDGE) | `0b66a11d19bb9c459c9ce9f938416ba6` |
| `presets/chime_stack_10_7/base/chime_stack_10_7_chime_7.bake.json` | part `chime_7` of `chime_stack_10_7`: the 7" chime (7" TIP, 7" EDGE) | `724427638f3306e38dac17cd840b3c0d` |
| `presets/chime_stack_10_7/data/chime_stack_10_7_rows.json` | the rows data of `chime_stack_10_7` (format `cymbalis-stack-rows-1`, data version 1) | `125b011f47f0e2bb446bf6cd6f93bdea` |

## Notes

- **The base bakes.** As PRIMAL STACK's chime: one bank of 1600 modes and one `FastEngine` per part, two own-mode entries (CTIP, CEDGE) with the chime's own-mode weights, a tuning block (output gain −11 dB and PRIMAL STACK's chime values) and a geometry block; no level trims, skip thresholds or sizzle chain. Their BELL, BOW and EDGE entries are the builder's and play nowhere. Modes the derivation puts above 20 kHz (94 on the 7", 219 on the 6") stay in the bank, silent, and out of the own-mode entries.
- **The rows data.** Each preset's two pieces (one part each, default `pitch_semitones` 0, no noise) and four rows: each chime's TIP (`CTIP`, position 0.5, stick tip) and EDGE (`CEDGE`, position 0.5, stick shoulder), each with a `gain_db`: PRIMAL STACK's chime gains (TIP 5.822, EDGE 5.687 dB) plus a level match to the 9" chime. `tools/add_stack_rows.py` writes it into the part bakes (`docs/BUILDS.md`, "CHIME STACKS").
- **Approval.** Chosen by ear by the owner from the project session's renders, and the drawing from its mockups (2026-12-13).
- **The parts as deltas** (2026-12-14). The compiled-in parts are part deltas of PRIMAL STACK's compiled-in chime bake (`docs/BUILDS.md`, "Part deltas"): the 9" part's first, then the 6", 10" and 7" parts', which carry the chime rule and are derived from that bake at load (`docs/PORT_MAP.md`, "CHIME STACKS", "The derived chimes at load"). Their full part bakes are build intermediates and no longer committed. The base data above (the three derived base bakes and the two rows data files) and PRIMAL STACK's chime base bake are unchanged, and the steps from them give the same full bakes as before: `chime_9` `979f9e78433114c96de727cc149b1422`, `chime_6` `ae74df70fbd0e8490e15db3f10985782`, `chime_10` `2de464a5df135011c33d4748c7bf4bd9`, `chime_7` `e65e42d8f9bddb4224461f08175d18a5`. The derived base bakes stay the record of the project session's derivation; nothing builds from them at load.

# SPLASHES (2026-12-15)

The base data of 10" SPLASH (`splash_10`), 8" SPLASH (`splash_8`) and 6" SPLASH (`splash_6`): each a smaller, faster cymbal made from 16" THIN CRASH's bake (`resources/presets/azcrash.bake.json` at `main` `703c7a5`, MD5 `54c61b732f67b71b067b49f850ab81c3`) by the splash rule (`docs/PORT_MAP.md`, "SPLASHES"). Made in the project session (the package "Splash Presets", 2026-12-15; its builders are not in this repo). Each folder holds the splash's full bake (`base/`), the sound the owner approved, and its rule data (`data/`, format `cymbalis-splash-rule-data`, version 1): the rule's values and the three scatter arrays, 900 values each, stored as drawn. The full bakes are in the plugin's bake format (version 1) but were built outside the repo, so `tools/bake_preset.py` cannot remake them: they are locked source data, as the preset files above are. The compiled-in splashes are deltas of the crash's bake that carry the rule and are derived from it at load (`docs/BUILDS.md`, "SPLASHES"). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/splash_10/base/splash_10.bake.json` | the 10" splash's full bake (built and heard as a 12") | `b7a5abc166fb3842c6b2e82019c50e1a` |
| `presets/splash_10/data/splash_10_rule.json` | its rule data: `f_ratio` 4/3, `t_ratio` 1.6, tilt −0.4 dB/oct, fade 3 dB/s, TIP tilt 2.5 dB/oct, scatter seed 12 | `ac34e92aacf4b2db17d0307fb05ebe80` |
| `presets/splash_8/base/splash_8.bake.json` | the 8" splash's full bake (built and heard as a 10") | `06f727d52cc3f3662ddbe12e22e023f2` |
| `presets/splash_8/data/splash_8_rule.json` | its rule data: `f_ratio` 1.6, `t_ratio` 1.92, tilt −0.2 dB/oct, fade 6 dB/s, TIP tilt 2.5 dB/oct, scatter seed 10 | `f28c6ea0b716b83778673916e56efb4d` |
| `presets/splash_6/base/splash_6.bake.json` | the 6" splash's full bake (built and heard as an 8") | `e63d7e52a8719186ad074a194c0296e0` |
| `presets/splash_6/data/splash_6_rule.json` | its rule data: `f_ratio` 16/9, `t_ratio` 2.1333333, tilt +0.2 dB/oct, fade 9 dB/s, TIP tilt 3.0 dB/oct, scatter seed 8 | `eacfd1f1dc757345c3c7d80cde03f9a7` |

## Notes

- **The full bakes.** Each is the crash's bake derived by the splash rule with its rule data, and differs from it otherwise only in its `preset`, `notes` and geometry (10, 8 and 6 in, `tools/set_geometry.py`), the BOW entry's `calib_scalar` (TIP 4 dB under EDGE at velocity 0.7) and the tuning block's `output_gain_db` (the crash's −11.0 dB plus the level the renders played each splash at: −11.64, −5.19 and −10.89 dB). The entries' level trims, band gains, attack gains and skip thresholds are the crash's: the compiled-in splashes get skip thresholds of their own when they are built (`docs/BUILDS.md`, "SPLASHES"). One engine copy and 900 modes each, as the crash.
- **The rule data.** Common to all three: `tail_exp` 0.7, `env_fade_from_s` 0.3, `tilt_from_hz` 1000, `f_max_hz` 20000, `tip_t60_scale` 0.7 and `tip_pivot_hz` 2000. `freq_scatter` and `t60_scatter` are the per-mode factors (exp of numpy's normal draws, as numpy computed them) and `level_scatter_db` the per-mode dB values; nothing draws them again.
- **Sizes.** Chosen by ear: the project session built and rendered the splashes as 12", 10" and 8", and the owner had them renamed 10", 8" and 6". Only the geometry differs from what was heard; it narrows SPACED STEREO's spread a little and changes the level by under 0.1 dB.
- **Approval.** The sound by ear by the owner from the project session's renders (EDGE saved at round 4, TIP at round 5), the drawing from its mockups at true size, and the delta with independent tuning (2026-12-15).

# 18" CHINA LOW (2026-12-15)

The base data of 18" CHINA LOW (`china_18_low`): an 18" china made from 22" SWISH's bake (`resources/presets/swish.bake.json` at `main` `af3159c`, MD5 `4016ccee7776ecd02700db8757e65de5`) by the china rule (`docs/PORT_MAP.md`, "18" CHINA LOW"). Made in the project session (the package "China18 Low", 2026-12-15; its builders are not in this repo). The folder holds the china's full bake (`base/`), the sound the owner approved, and its rule data (`data/`, format `cymbalis-china-rule-data`, version 1): the rule's values, its voicing, detuning and explosive-edge values, and the three scatter arrays, 900 values each, stored as drawn. The full bake is in the plugin's bake format (version 1) but was built outside the repo, so `tools/bake_preset.py` cannot remake it: it is locked source data, as the preset files above are. The compiled-in china is a delta of SWISH's bake that carries the rule and is derived from it at load (`docs/BUILDS.md`, "18" CHINA LOW"). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/china_18_low/base/china_18_low.bake.json` | the china's full bake | `09637fc164e224fe02958dcb1c518816` |
| `presets/china_18_low/data/china_18_low_rule.json` | its rule data: `f_ratio` 1.2222 (+3.5 semitones), `t_ratio` 1.5, `tail_exp` 0.7, `attack` 2.5, fade 3 dB/s after 0.3 s, two voicing bands, 12 detuned modes, the explosive edge (+9 dB swell from velocity 0.45 and 800 Hz), scatter seed 18 | `03f21d4ea3623495aa5ca624a7e38c4e` |

## Notes

- **The full bake.** SWISH's bake derived by the china rule with the rule data, and otherwise differing from it only in its `preset`, `notes` and geometry (18 in, `tools/set_geometry.py`), in having no `chain` block (SWISH's sizzle chain was measured on SWISH's bank) and in its tuning block: `output_gain_db` −12.21 dB (SWISH's −11.0 dB plus the level the renders played the china at, −1.21 dB: its EDGE at velocity 0.8 matched to SWISH's over the first 0.5 s) and the EDGE articulation's VELOCITY RANGE, `velocity_range_db` 9.0 (`docs/TUNING.md`). Its entries are SWISH's, skip thresholds included: the compiled-in china gets skip thresholds of its own when it is built (`docs/BUILDS.md`, "18" CHINA LOW"). One engine copy and 900 modes, as SWISH.
- **The rule data.** `freq_scatter` and `t60_scatter` are the per-mode factors (exp of numpy's normal draws, seed 18, as numpy computed them) and `level_scatter_db` the per-mode dB values; `detune` holds the 12 [mode index, factor] pairs the project session's voicing moved (seed 7). Nothing draws them again.
- **Approval.** The sound by ear by the owner from the project session's renders (round 8, with +9 dB at velocity 1.0), and the drawing from its mockup C1 at true size (2026-12-15).

# 18" THIN DARK CRASH (2026-12-16)

The base data of 18" THIN DARK CRASH (`thin_dark_crash_18`): an 18" crash built from the owner's SPEAR captures of an 18" crash. Made in the project session (the package "Thin Dark Crash 18", 2026-12-15; its builders, the captures and the SPEAR files are not in this repo) with the standard SPEAR builder (`--low-wash`), the per-mode T60 refit and T60s uncapped, then by ear: bow version 4 and bell version Kc, the edge as built (`docs/PORT_MAP.md`, "18" THIN DARK CRASH"). The folder holds the preset's full bake (`base/`), the sound the owner approved. It is in the plugin's bake format (version 1) but was built outside the repo, so `tools/bake_preset.py` cannot remake it from `presets/`: it is locked source data, as PRIMAL STACK's base bakes are. The compiled-in bake is it with the owner's tuning of 2026-12-16 written in by `tools/apply_tuning.py` and the skip thresholds measured again (MD5 `d78aab9a91a5b305292a5986d1fb85b2`; since 2026-12-17, with EDGE SWELL's D and loudness tables, `f0f06edc5881c356b4c00a7eb1ab9f87`; `docs/BUILDS.md`, "18" THIN DARK CRASH" and "EDGE SWELL"); the base bake is unchanged, the record of the sound approved when the preset was named. Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/thin_dark_crash_18/base/thin_dark_crash_18.bake.json` | the preset's full bake | `fee0479b12637320da6fa30d8bcb30bf` |

## Notes

- **The full bake.** One bank of 900 modes and one engine copy, as 18" MEDIUM-THIN CRASH; five slots, BELL (position 1.0), BOW (0.5), EDGE (0.0) and the shoulder copies BELL_SHOULDER and BOW_SHOULDER; the edge on its envelope data (`edge_npz`). Already in it: the level trims, the skip thresholds measured on this bake, a tuning block (output gain −11 dB, HIT VARIATION, FIXED PHASES and SPACED STEREO on, the velocity curve 4.437 / 10.458 dB on bell, bow and their shoulder copies) and geometry (18 in, `tools/set_geometry.py`). Its `sources` block names the builder's preset and data files (`presets/thin_dark_crash_18/ThinDarkCrash18_Baseline1.json` and `data/`), which are not in this repo, as PRIMAL STACK's base bakes name theirs.
- **The EDGE trim.** Capped at a peak of 0.9 measured after the −11 dB output gain (`level_trim.peak_limit` 0.9; the other presets' trims use 0.25365, 0.9 before the output gain): +14.97 dB, against +21.33 dB at its SPEAR target. The EDGE sits about 11 dB hotter against the bow than the other presets' cap allows. Approved by the owner by ear; nothing here changes it (`docs/BUILDS.md`, "Headroom").
- **Approval.** The sound by ear by the owner from the project session's renders, at the point the preset was named, and the drawing from its mockup page (2026-12-15).

# 15" RAVEN HIHATS (2026-12-19)

The base data of 15" RAVEN HIHATS (`raven_hihats_15`): a pair of 15" hats re-voiced from 14" HI HATS' bake (`resources/presets/hihat.bake.json` at `main` `6dcfde7`, MD5 `03887c761b6d8b774c822c91c810a896`) by the hats rule (`docs/PORT_MAP.md`, "15" RAVEN HIHATS"). Made in the project session (voicing round 6, version B, 2026-12-19; its scratch scripts are not in this repo): the full bake by `tools/make_part_delta.py`'s hats rule on the 14" hats' bake, then its `preset`, `notes`, geometry, tuning block and five entries' ATTACK GAIN set. The folder holds the full bake (`base/`), the sound the owner chose, and its rule data (`data/`, format `cymbalis-hats-rule-data`, version 1): the rule's values and its 22 band gains. Locked source data, as the preset files above are. The compiled-in preset is a delta of 14" HI HATS' bake that carries the rule and is derived from it at load (`docs/BUILDS.md`, "15" RAVEN HIHATS"). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/raven_hihats_15/base/raven_hihats_15.bake.json` | the 15" hats' full bake | `32aa9513083655a5e69b737de1e265ac` |
| `presets/raven_hihats_15/data/raven_hihats_15_rule.json` | its rule data: the 250 Hz – 1.5 kHz bands' mode weights ^ 0.6, the band envelopes smoothed after their peak (300 ms), band gains +3 dB at 300 Hz – 1 kHz, −2 dB at 2–5 kHz, to −4 dB above 5 kHz, the weaker of each pair under 12 Hz apart and within 12 dB removed | `294756a2d08e7ee6a7d09723e05dd4af` |

## Notes

- **The full bake.** 14" HI HATS' bake derived by the hats rule with the rule data (its modes, frequencies, bands and ring times as they are), and otherwise differing from it only in its `preset`, `notes` (its own note first, then the 14" hats', the owner's name in them as "the owner"), geometry (15 in), its tuning block (`output_gain_db` −11.94 dB, 14" HI HATS' −11.0 dB minus the 0.94 dB that level-matched a closed TIP at 0.6; `hh_tip_open_tick_db` 5.25 dB) and the `attack_band_gains` of TIP, EDGE, BELL, BELL_SHOULDER and BOW_SHOULDER (+4.5 dB over 1.8–9 kHz, the soft layer +2.25 dB, 25 ms). Its entries are otherwise the 14" hats', skip thresholds and loudness tables included: the compiled-in preset gets its own when it is built (`docs/BUILDS.md`, "15" RAVEN HIHATS"). One engine copy and 683 modes, as the 14" hats.
- **Approval.** The sound by ear by the owner from the project session's renders (round 6, version B), and the drawing from its mockups (option A revised: RAVEN's power hammering at RAVEN's size in inches, the rim as dark as the bow, open bell lathing), the name and the spec line (2026-12-19).

# 20" HEAVY EARTH RIDE (2026-12-22)

The base data of 20" HEAVY EARTH RIDE (`heavy_earth_ride`): a heavy, raw 20" ride re-voiced from 22" RAVEN MEDIUM-THIN RIDE's bake (`resources/presets/raven.bake.json` at `main` `d89deaa`, MD5 `f3d51d2ff5add4353ffd3989ba53a2ba`), without a recording (`docs/PORT_MAP.md`, "20" HEAVY EARTH RIDE"). Made in the project session (voicing rounds 1–10, 2026-12-22: round 10's B1 and E2 on round 9's Q1; its scratch builders are not in this repo): RAVEN's modes, ring times, band data and edge envelope data changed as data only, at RAVEN's pitch, every changed array rounded to 9 significant digits and its checksum recomputed, and its `notes` set. The folder holds the full bake (`base/`), the sound the owner chose. It is in the plugin's bake format (version 1) but was built outside the repo, so `tools/bake_preset.py` cannot remake it from `presets/`: it is locked source data, as 18" THIN DARK CRASH's base bake is. The compiled-in bake is it with the geometry set to 20 in and the skip thresholds and loudness tables measured again (`docs/BUILDS.md`, "20" HEAVY EARTH RIDE"). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | What it is | MD5 |
|---|---|---|
| `presets/heavy_earth_ride/base/heavy_earth_ride.bake.json` | the preset's full bake | `e9a7dc5af780617a13bdb76e04d955c1` |

## Notes

- **The full bake.** RAVEN's bank (one engine copy, its modes and slots: BELL, BOW, EDGE and the shoulder copies BELL_SHOULDER and BOW_SHOULDER, the edge on its envelope data), with these changes, all as data:
  - **Bow:** mode weights per third octave raised to the power 2 (each band's energy kept), then tilted toward the low modes, × (f / 1 kHz)^−0.4 up to 2 kHz and flat above (energy kept); ring times from 1 kHz up × 0.5 for the non-dominant modes, × 0.85 for the dominant (the top quarter per band), × 0.6 above 6 kHz, then every ring time × 0.75; the attack tick +9 dB (HARD) / +4.5 dB (SOFT) from 2.26 to 9 kHz over 10 ms; LF and MF build-up 0.
  - **Bell:** weights tilted by (f / 2 kHz)^−0.4 and raised to the power 1.5 (energy kept); its 40 strongest modes below 2 kHz ring 1.4× longer; the 3638.7 Hz mode silent on the bell.
  - **The highs:** above 1.5 kHz no mode rings longer than 1.3× the median of its half-octave neighbours.
  - **Edge:** its band velocity weights raised to the power 3, every velocity row the middle row's, then tilted × (f / 1 kHz)^−0.6; 0.5–2 kHz +3 dB, above 4.5 kHz −1 dB; the wash from 2.26 kHz fading from 60 ms to −3 dB at 400 ms; the decay after each band's peak 0.5× as long at velocity 0.3, rising to 1.0× at 1.0; its band data two third octaves lower.
  - **Levels:** bow and bell level-matched to the first build's (RMS 0–0.5 s at velocity 0.8); the edge 6 dB stronger against the bow.
  - **Tuning block:** RAVEN's (output gain −11 dB, HIT VARIATION on, its velocity curve and BOW's EDGE SWELL values), no PITCH, and the 20 ms frame-decay restart off (`edge_frame_decay_restart` false, as NOVA's).
  - Its geometry (22 in), skip thresholds and loudness tables are still RAVEN's: the compiled-in bake gets its own. Its `sources` block names RAVEN's preset and data files.
- **Approval.** The sound by ear by the owner from the project session's velocity ladders (round 10's B1 and E2, after playing a first build a semitone lower through PITCH; then the frame-decay restart off, after hearing a faint static in the edge), and the drawing from its mockup page (option C3: the raw finish, its patina and mottling, the bell worn bright; bell profile 1), the name and the spec line (2026-12-22).

# 14" THIN DARK HI HATS (2026-12-25)

The source data of 14" THIN DARK HI HATS (`thin_dark_hihats_14`): a pair of 14" thin dark hats, made from the owner's WAV recordings of them (2026-12-25), in the hi-hat format of `presets/hihat/` (`cymbalis-hihat-1`), read by the hi-hat bake (`tools/bake_hihat.py --preset-dir presets/thin_dark_hihats_14`). The recordings and the partial files made from them are not in this repo (no SPEAR files, no recorded audio). Made in the project session (rounds 1–3; its scratch scripts are not in this repo). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 | What it is |
|---|---|---|
| `presets/thin_dark_hihats_14/HiHat_A60.json` | `3eefeb2a267c259583520d0f96aec1fb` | the modes (2042) and the knots |
| `presets/thin_dark_hihats_14/data/hihat_envelopes.json` | `39b446261e2b7d95664cca9c50a6a232` | the knots' band envelopes (22 bands, 10 ms frames) |
| `presets/thin_dark_hihats_14/data/hihat_weights.json` | `183f8d1d0b7c5f42cf50c88e0bfc3232` | the knots' mode weights |
| `presets/thin_dark_hihats_14/data/hihat_weights_free.json` | `be73739b85f0496149a2030f519355d9` | the fully open knot's FREE RING weights |
| `presets/thin_dark_hihats_14/data/hihat_splash.json` | `bf55e902fbaa77dd32736b21d0bf1109` | the foot splash's knots (a placeholder: the fully open edge) |
| `presets/thin_dark_hihats_14/data/hihat_bell.json` | `5cece7d61aae059935d073a4402454ab` | the bell's gains, from the bell recordings |

## Notes

- **The recordings.** 24-bit, 44.1 kHz, spaced stereo, one hit each: Bow 1–3 (stick tip on the bow, closed, soft to hard), Edge Shoulder 4–9 (stick shoulder on the edge, closed, a velocity ladder), Edge Shoulder 10 (half open) and 11 (fully open), Bell Open and Bell Shoulder, Foot (the owner, 2026-12-25).
- **The analysis.** As the chime stacks' recordings: an STFT written as SPEAR's par-text-frame-format, so the data is made as from SPEAR's files. Hann windows of 1024 samples for the first 0.12 s, 2048 to 0.3 s, then 4096, below 450 Hz 4096 from the first frame (the short windows cannot resolve the low bands, which then came out empty in the first 100 ms); zero-padded to 16384, 10 ms hop; each bin the power mean of the two channels; peaks above −90 dB of the file's strongest, parabolic interpolation; a peak joins the nearest open track within max(2 Hz, 0.25 %).
- **The modes.** The partial frequencies of all 14 recordings merged within 0.1 %, the strongest per band: up to 24 in bands 0–6 (below 449 Hz), up to 150 above; 2042 modes. Round 1 had the 14" hats' density (683 modes: 0.3 %, 12 and 45), which the owner heard as thin, synthesized and phasey on open hats: about 40 modes per third octave against recordings that are close to continuous there (spectral flatness 2–10 kHz 0.003 and 0.001 closed and open, against 0.40 and 0.08). With 2042, 0.06 and 0.016; the owner chose it (round 2's D2) over 4780 modes.
- **The knots.** The format's ten: closed tip v1–v3 (velocity 0.3, 0.6, 1.0) from Bow 1–3; closed edge v1–v3 from Edge Shoulder 4, 5 and 8 (6, 7 and 9 unused); open edge 0.5 from Edge Shoulder 10 and 1.0 from 11, their band envelopes after the first 30 ms played 0.8× as long (the owner: the open hats rang 15–20 % too long; round 3, 20 % shorter); 0.25 and 0.75 halfway in log amplitude between their neighbours (0.25 between closed edge v3 and 0.5), their weights the energy mean, so the engine's interpolation is as with two open knots. Velocity of the open knots by attack level (first 20 ms) against the closed edge: 1.0. Band envelopes: the square root of the summed partial amplitudes squared per band and frame, from the first frame with a partial. Weights: each mode's energy within 0.4 % in the first 300 ms, floored at 8 % of its band's strongest, unit norm per band. FREE RING: the fully open hit's partials lasting at least 0.4 s, each to its nearest mode, no floor.
- **The foot splash.** No recording: its three knots (velocity 0.72, 0.76, 0.85) are the fully open edge knot. FOOT plays the closed edge knots' rise, as on 14" HI HATS (the owner did not choose the Foot recording).
- **The bell.** From the bell recordings, not inferred: per mode the bell's amplitude over the knot's (weight × stick envelope peak of its band in each), each row normalised to its knot's energy; the closed tip rows from Bell Shoulder, the open rows from Bell Open. The bell keeps the TIP path's timing, so its spectrum is the recording's first 300 ms and its decay the tip's (the open bell's highs ring longer than in the recording). Its level, `level.target_db_vs_tip`: the recordings' Bell Shoulder against Bow 3, the first 500 ms of their band envelopes, −0.49 dB.
- **Approval.** The sound by ear by the owner from the project session's velocity ladders (round 2's D2, round 3's 20 % shorter open ring), the drawing from its mockup page (14" HI HATS' shape, 18" CHINA LOW's even light-gold lathing, no hammering) and the name (2026-12-25).

# 15" RAVEN HIHATS, a derivative of 14" THIN DARK HI HATS (2026-12-25)

The data of 15" RAVEN HIHATS since 2026-12-25: a delta of 14" THIN DARK HI HATS' bake by the hats-voice rule, derived from it at load (`docs/PORT_MAP.md`, "15" RAVEN HIHATS from 14" THIN DARK HI HATS"). The rule's values are the project session's round 3 version R3E, chosen by the owner by ear; the full bake the rule makes from the dark hats, with the preset's own tuning block, trims, skip thresholds, geometry and loudness tables, is locked here as the record of what the owner heard. The preset's earlier data (`presets/raven_hihats_15/base/` and `data/`, the hats rule on 14" HI HATS) stays as it was and is no longer compiled in; its delta, as it was compiled in until now, is kept for the hats rule's checks (`presets/raven_hihats_15/delta/`). Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 | What it is |
|---|---|---|
| `presets/raven_hihats_15/dark/raven_hihats_15_voice.json` | `622b65de15a71a21d33396f90ea76117` | the rule data (format `cymbalis-hats-voice-rule-data`): R3E's values |
| `presets/raven_hihats_15/dark/raven_hihats_15.bake.json` | `b88e4a91879a26cc4564f89281b1a5f0` | the full bake: the rule on 14" THIN DARK HI HATS' bake (MD5 `8a17e4cd4fa857144658561c429193dc`), with the preset's own `preset`, `notes`, tuning block, geometry and entries (1471 modes, 15") |
| `presets/raven_hihats_15/delta/raven_hihats_15.bake.json` | `0dfbb9af60d31ef1b035543cca42d536` | the hats-rule delta compiled in from 2026-12-19 to 2026-12-25, for the rule's checks only |

## Notes

- **The derivation** (the rule, from 14" THIN DARK HI HATS' bake, every knot's raw envelope in it, in this order):
  - overtones thinned above 2.8 kHz, each band's strongest 35 % kept (the rest removed: 2042 modes to 1471), every weight squared;
  - +4.5 dB at 280 Hz – 1.1 kHz and down to −6 dB above 11 kHz;
  - the open knots' 700 Hz – 3 kHz bands ringing 1.4× as long;
  - the bell tilted toward its low modes, (f / 1 kHz)^−0.7, and +4.5 dB;
  - the 15" size: every mode × 0.871, (14/15)², the band envelopes moving down with the modes;
  - a heavier ring: 1.35× on the open knots, 1.2× on the closed;
  - band gains toward the owner's reference recording of the hats he is after: three quarters of the measured difference, smoothed;
  - the hats baked again from the result as `tools/bake_hihat.py` bakes them.
  - The stick click 6 dB softer is a tuning value (`stick_gain`), in the preset's own tuning block (`docs/BUILDS.md`).
- **The same sound as the full bake compiled in before** (`ee3180342e25b395bb8fa9d5aa97e12f`, made from a hi-hat folder with these steps done once in the project session; the folder is removed): every array the plugin plays within 64 units in the last place of it, every other value the same. Only the knots that nothing plays now carry their raw envelopes too.
- **Against the reference** (an MP3 of the hats in a mix and on their own, not in this repo): band balance 4.5–7 dB rms after the correction (6–10 before it). Decay at −10/−20/−30/−40 dB:
  - closed tip: 0.03/0.07/0.13/0.21 s, against the reference's closed hits 0.04/0.07/0.13/0.20 s;
  - open edge: 0.04/0.40/1.00/2.5 s, against 0.10/0.36/0.92/1.9 s.
- **Approval.** The owner chose SMV in round 2 ("fairly close"), had R3E put into the plugin to try, then asked for it to be a true derivative of the dark hats with a tuning of its own (2026-12-25).

# 14" MEDIUM-THIN HI HATS (2026-12-29)

14" MEDIUM-THIN HI HATS (`medium_thin_hihats_14`): a pair of 14" medium-thin hats (938 g top, 1220 g bottom), made from the owner's multisampled recordings of them (2026-12-28) in the project session, with its own scripts. Neither the recordings, the partial files made from them nor the scripts are in this repo (no SPEAR files, no recorded audio; the repo is public), so there is no source folder under `presets/`: the compiled-in bake is the record. Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 | What it is |
|---|---|---|
| `resources/presets/medium_thin_hihats_14.bake.json` | `9777e36078387a7c74c1266bf86ad7e6` (`87c50ad0b53da159c38930c4f8717359` before its splash values, 2026-12-29) | the bake as compiled in: modes, knots, bell, trims, skip thresholds, size, loudness tables, tuning block (`docs/BUILDS.md`, "14" MEDIUM-THIN HI HATS") |

## Notes

- **The recordings.** One hit per velocity layer, seven layers each: tip and shoulder closed, at Open 1–5 (evenly spaced) and fully open; foot; foot splash (the owner, 2026-12-28).
- **The analysis.** As 14" THIN DARK HI HATS' (above): an STFT written as SPEAR's par-text-frame-format, made into the hi-hat format.
- **The modes.** 1946 in one bank: the partials of the 48 hits used (layers 2, 4 and 7 of each), merged within 0.1 %, up to 24 per band in bands 0–6, up to 150 above.
- **The knots, the level law, the compact envelopes and tails, the bell:** `docs/PORT_MAP.md`, "14" MEDIUM-THIN HI HATS", "The data".
- **Before this repo's steps** the bake was MD5 `3cbc5c4a218ff42a1e21dddea07c27f3` (the scratch bake the owner heard, with scratch trims); its notes and generator were then written, its scratch trims removed and the bell's rule kept as text only (its records dropped).
- **Approval.** The sound by ear by the owner from the project session's velocity ladders (rounds 1–3, the compact bake, the bell's A3), the drawing from its mockups (the P1 cross-section, the even lathing), the name and the spec line (2026-12-29).

# 14" MEDIUM TURK HI HATS (2026-12-30)

14" MEDIUM TURK HI HATS (`medium_turk_hihats_14`): a pair of 14" hats made from the owner's multisampled recordings of them (2026-12-29) in the project session, with its own scripts. Neither the recordings, the partial files made from them nor the scripts are in this repo (no SPEAR files, no recorded audio; the repo is public), so there is no source folder under `presets/`: the compiled-in bake is the record. Added only: no existing file changes. No baseline render check: the plugin is the reference (see `CLAUDE.md`).

| File | MD5 | What it is |
|---|---|---|
| `resources/presets/medium_turk_hihats_14.bake.json` | `30f8f9ee51ce78339231a57c1ea51f85` | the bake as compiled in: modes, knots, bell, trims, skip thresholds, size, loudness tables, tuning block (`docs/BUILDS.md`, "14" MEDIUM TURK HI HATS") |

## Notes

- **The recordings.** One hit per velocity layer, seven layers each: tip closed; shoulder closed, at Open 1–5 (evenly spaced) and fully open; foot splash; and one foot hit (the owner, 2026-12-29). The set's tip open files were copies of its shoulder open files, and its foot hits 1–6 copies of its splash hits 1–6: neither was used.
- **The analysis.** As 14" THIN DARK HI HATS' (above): an STFT written as SPEAR's par-text-frame-format, made into the hi-hat format.
- **The modes.** 1973 in one bank: the partials of the 22 hits used (layers 2, 4 and 7 of each; the foot's 7 only), merged within 0.1 %, up to 24 per band in bands 0–6, up to 150 above.
- **The knots, the one-cymbal open ring, the compact envelopes and tails, the bell:** `docs/PORT_MAP.md`, "14" MEDIUM TURK HI HATS", "The data".
- **Before this repo's steps** the bake was MD5 `c43a2f37654ec5c3b0b77abc243af2d4` (the scratch bake the owner heard, with scratch trims); its notes and generator were then written, its scratch trims removed and the bell's rule kept as text only (its records dropped): MD5 `72be1786215f9669d13bc498a8ad1aea`.
- **Approval.** The sound by ear by the owner from the project session's velocity ladders (option A, the one-cymbal open ring, bell b4), 14" HI HATS' UI and the name (2026-12-30); no spec line yet.

# Hi-hats removed from the plugin (2026-12-30)

14" HI HATS, 15" RAVEN HIHATS and 14" THIN DARK HI HATS are no longer in the plugin (the owner, 2026-12-30: "in the plugin only medium thin and medium turk hi hats"; `docs/PORT_MAP.md`, "Hi-hats removed"). Their compiled-in bakes left `resources/presets/`; they are on the branch `archive/hihats-14-raven-thin-dark` (main at `bfc53f5`), as they were:

| File (on the archive branch) | MD5 |
|---|---|
| `resources/presets/hihat.bake.json` | `959aca872a39726caacaa7b953b41acc` |
| `resources/presets/raven_hihats_15.bake.json` | `6f4c18a9d7cafaf500c8d89e316103d0` |
| `resources/presets/thin_dark_hihats_14.bake.json` | `75e245471e30a136b0db3e0b3cbceb99` |

Their data in `presets/` (`presets/hihat/`, `presets/raven_hihats_15/`, `presets/thin_dark_hihats_14/`) stays as it is, locked, with the MD5s above in this file; nothing builds, packs or tests it now.

# 21" MEDIUM TURK RIDE (2026-12-30)

21" MEDIUM TURK RIDE (`medium_turk_ride_21`): a 21" ride made from the owner's multisampled recordings of it (bell tip, bell shoulder, bow tip, bow shoulder and edge, seven velocity layers each; 2026-12-30) in the project session, with its own scripts. Neither the recordings, the partial files made from them nor the scripts are in this repo (no SPEAR files, no recorded audio): the bake is the record.

| File | MD5 | What it is |
|---|---|---|
| `resources/presets/medium_turk_ride_21.bake.json` | `cf84a3abc09f112d8d09bc93d4bac04d` | the bake as compiled in: modes, every row's own envelope data and level table, the edge's, trims, skip thresholds, size, chain block, loudness tables, tuning block (`docs/BUILDS.md`, "21" MEDIUM TURK RIDE") |

## Notes

- **The recordings.** 48 kHz, 24-bit, stereo; seven layers per articulation, about 8.4 s apart, their tails faded out after about 9–12 s. The export's `Edge` file was a copy of its `Bow Shoulder` file; the owner sent the real edge separately and confirmed the bow shoulder (2026-12-30).
- **The analysis.** As 14" MEDIUM-THIN HI HATS' (above): an STFT written as SPEAR's par-text-frame-format.
- **The bank.** The preset builder on the bell tip, bow tip and edge takes: 900 modes (34 Hz–23.9 kHz), then the T60 refit (529 of 732 bow modes, as 18" THIN DARK CRASH's), baked with `T60_UNCAPPED`.
- **Every row's own envelope data** (decision 25): each row's seven takes on the bank by the builder's edge method (velw, band envelopes in the 22 bands, 20 ms frames), a level per velocity so each row's level (RMS, first 500 ms) is 20 log10 v below its level at 1.0, as the takes' levels give their velocities. EDGE as the builder made it. On the ride's strike positions (BELL and BELL2 at 1.0, BOW and BOW2 at 0.5) the engine plays a row's own data (edge fraction 0.1 or less).
- **Approval.** The sound by ear by the owner from the project session's velocity ladders ("Sound is good as is"; rendered with a 20" size; the stored trims are those), the drawing from its mockups, the name, the spec line and the sizzle chain (2026-12-30).

# 24" MEDIUM SWISH (2027-01-01)

24" MEDIUM SWISH (`medium_swish_24`): a 24" swish made from the owner's multisampled recordings of it (bow tip, edge and bell shoulder, seven velocity layers each) in the project session, with its own scripts; kept as the pending bake `newswish` (`resources/pending/newswish.bake.json`, MD5 `fa8dac8cfb0fdbbf326e16f70d78e5cb`, 22" placeholder size) until its name, size and drawing came. Neither the recordings, the partial files made from them nor the scripts are in this repo (no SPEAR files, no recorded audio): the bake is the record.

| File | MD5 | What it is |
|---|---|---|
| `resources/presets/medium_swish_24.bake.json` | `3672de3ffb023fd192f355c7e43e4f9e` | the bake as compiled in: modes, BOW's, BELL_SHOULDER's, BELL's and BOW_SHOULDER's own envelope data and level tables, the edge's, trims, skip thresholds, size, loudness tables, tuning block (`docs/BUILDS.md`, "24" MEDIUM SWISH") |

## Notes

- **From the pending bake:** its size set to 24", the trims kept as heard except BOW and BOW_SHOULDER, lowered to the peak cap at 24", the skip thresholds and loudness tables measured again, and its `preset` note renamed. Every mode, envelope and tuning value is the pending bake's.
- **Approval.** The sound by ear by the owner from the project session's velocity ladders (rendered with the 22" size), the drawing from its mockups (revision 3), the name and the spec line (2027-01-01).

