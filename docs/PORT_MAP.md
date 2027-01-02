# Port map: Nova Ride, engine V19 → C++

This document describes how the Python reference engine produces a Nova Ride render. It is meant to guide the C++ port and the Python-vs-C++ comparisons. It describes the engine as it is. Nothing here proposes a behaviour change.

**Sources read:** `prototype/engine/*.py`, `prototype/load_preset.py`, `prototype/render_nova.py`, `prototype/NOVA_BOW_BL_SPLIT.json`, `presets/nova/**`, `docs/history/*`, `docs/BASELINE_MANIFEST.md`. Line numbers refer to `prototype/engine/multi_strike_engine_v19.py` (MD5 `bcd9e8d8af079b415a53d9968952a1bc`) unless another file is named.

**How the claims were checked:** I used a venv with numpy 2.5.4, scipy 1.18.1 and soundfile 0.14.0. Every locked file matches its manifest MD5. The baseline render check reproduces both expected MD5s (`bow_tip` `91ae9a68…`, `bow_shoulder` `b321ddb1…`). Every number marked *measured* comes from `load_engine(..., overrides=...)` renders, or from reading engine attributes after loading. No locked file was changed. Audio from these measurements was written only to a scratch directory, outside the repo.

**Preset names** (2026-12-05): RAVEN is now 22" RAVEN MEDIUM-THIN RIDE, HI-HAT 14" HI HATS, CRASH 16" 16" THIN CRASH, CRASH 18" 18" MEDIUM-THIN CRASH, 20" PAPERTHIN RIDE 20" PAPER-THIN RIDE and 24" EXTRA PAPERTHIN RIDE 24" EXTRA PAPER-THIN RIDE (ids, bakes and session keys unchanged; `docs/UI_SPEC.md`). DARK CRASH 18" (`konstan`) was removed from the plugin the same day. The dated records below keep the names of their day; the "Preset" lines use the current ones.

## Nova facts used throughout

| Item | Value |
|---|---|
| Sample rate | 44100, a module constant (`SR`, line 52). The engine has no other rate. |
| Body modes | 2270. `birth_gate_s = 100` is larger than the largest birth (4.87 s), so every fingerprint mode is a body mode. Frequencies run 81.09 Hz to 18 981.6 Hz in ascending order. |
| Fingerprint | `data/nova_vel_participation.json`. The base velocity participation (VP) file also serves as the fingerprint. No overlay replaces it. Mode `id`s are **not** `0..n-1`. |
| T60 | SPEAR `t60` × `t60_scale` (1.0), capped by `np.interp(f, [200,1000,4000,10000,20000], [12,6,3,1.6,1.0])` (58 modes are capped), then floored at 0.02 s (no mode hits the floor). Range 0.05 to 12 s (lines 136–138). |
| Excitation | `exc_norm = exc / (max(exc) + 1e-9)` (line 140). |
| Contact length | 13 samples at every position. The preset's tip and shoulder tau values are equal, so the position blend has no effect. |
| Calibration scalar | `0.3282202728544299` for no overlay, `bell_tip` and `bell_shoulder`. `0.32834604084352215` for `bow_shoulder`. `0.4794880078673403` for `bow_tip`. |
| Render cost | About 20–27 s of CPU for the 15 s baseline render on this container. |

---

## a. How `render()` turns strikes into audio

### a.1 Top level: `render(strikes, total_dur)` (lines 500–705)

1. `N = int(total_dur * SR)`, then `out = zeros((N, 2))` as float64.
2. `rng = np.random.default_rng(seed)`. A fresh generator is created on every call (seed 7 for Nova).
3. `_schedule_sparkle(total_dur, rng)` does nothing for Nova (no clusters) and makes no draws.
4. Events are sorted by time with a stable sort, so ties keep their input order. Nova uses `articulation = 'stick'`, so each strike becomes one `'full'` event (line 530).
5. For each event, in this order (lines 606–696):
   1. If `ev.time − t_prev > 1e-4`, the gap `[t_prev, ev.time)` is rendered as **one** call to `_render_segment` (lines 590–593, 608–613).
   2. `_apply_strike(ev, rng)` (a.2).
   3. `_add_transient(...)` does nothing for Nova (`stick_gain = 0`, `atk_noise = 0`) and makes no draws.
   4. Onset-ramp bookkeeping (lines 621–650), LF accumulator (lines 652–672), MF accumulator (lines 674–688). See a.3.
   5. `t_prev = ev.time`.
6. The tail `[t_last, total_dur)` is rendered as one segment if it is longer than 1e-4 s (lines 697–702).
7. `out[:,1] = _hp(out[:,1], 120)` applies a 2nd-order Butterworth high-pass at 120 Hz to the **right channel only**. It is `scipy.signal.sosfilt` over the whole channel, starting from zero state (line 703). The single SOS section is `b = [0.9879833041335018, −1.9759666082670035, 0.9879833041335018]`, `a = [1, −1.9758222020741683, 0.9761110144598384]`.
8. `out *= calib_scalar` (line 704).

A **segment** is the time from one strike to the next strike, or to the end of the render. There is no block size. A 10 s tail is a single `_render_segment` call, and several mechanisms are evaluated once per segment (see f).

### a.2 `_apply_strike(ev, rng)` (lines 961–1133)

Here `v = ev.velocity`, `pos = ev.position` and `ef = clip(1 − pos/0.5, 0, 1)` (1 at the edge, 0 at bow and bell).

1. **Bow VP** (lines 963–977). `v` is clipped to [0, 1].
   - If `v ≤ norms[0]`: `curves[:,0] · v/(norms[0] + 1e-9)`.
   - If `v ≥ norms[-1]`: `curves[:,-1]`.
   - Otherwise: linear interpolation between columns `idx` and `idx+1`, where `idx = searchsorted(norms, v) − 1`, clipped to `[0, n−2]`, and the denominator carries `+1e-12`.
2. `stick_profile = 1` (`contact_tau_ms = 0`, lines 981–983).
3. **Position weight** (lines 985–995).
   - If `pos ≤ 0.5`: `edge_weight + (pos/0.5)·(1 − edge_weight)`.
   - Otherwise: `(1 − bf)·1 + bf·bell_weight`, with `bf = clip((pos − 0.5)/0.5, 0, 1)`.
4. **Bell VP blend** for `pos > 0.5` (lines 1001–1015): `vel = (1 − bf)·vel + bf·bell_vel`. The bell VP uses the same interpolation rule as the bow VP.
5. `edge_level_boost = 1.0`, so the boost is skipped (lines 1020–1022).
6. **Coupling** (lines 1033–1035): `exc_norm · vel**1.0 · stick_profile · pos_weight · exp(j·φ)`, with `φ = rng.uniform(0, 2π, 2270)`. This is the only RNG use per strike.
7. `_beo_injection = |coupling|` (line 1041). Nova never reads it.
8. **Contact**: `tip_contact_ms = 0.05 > 0` and `permode_contact = true` select the per-mode branch (lines 1067–1093).
   - `tau0 = 2` and `tauM = 7`, at every position.
   - `tau_i = tauM − (tauM − tau0)·sqrt(f_i/(f_max + 1e-9))` and `σ_i = max(0.28·tau_i, 1)`.
   - `n = int(tauM + 3·max σ) + 1 = 13`.
   - `F[i,k] = exp(−½((k − tau_i)/σ_i)²)`, with each row divided by `(row sum + 1e-9)`.
   - The engine stores `_active_contact = ('permode', F, coupling)`. **Nothing is added to `_state` yet.**
9. `_wander_scale = 1.0` and `_wander_rate_scale = 1.0`, because the edge wander parameters are 0 and `rate_jitter = 0`. The rate scale has a floor of 0.1 (lines 1114–1125).
10. `_wash_damp = max(0.3, 1 + 0.4·(v − 0.787))` (lines 1127–1130). This gives 0.685 at v 0, 0.805 at v 0.3, 0.945 at v 0.65, 1.045 at v 0.9 and 1.085 at v 1.0.
11. There is no HF bloom bank, so nothing more happens (lines 1132–1133).

### a.3 Per-strike bookkeeping in `render()` after `_apply_strike`

- **Onset-ramp target** (lines 621–650).
  - `pk_t = ef·edge_pk + (1 − ef)·bow_pk`, from `mode_pk_t` in `nova_band_envelopes.json`. That array is indexed by **mode position**, not by mode `id`.
  - `_beo_t_strike = ev.time` and `_beo_ef = ef`.
  - If `ef > 1e-3`, each mode's `pk_t` is multiplied by `1 + ef·(1/sqrt(max(frac(v)/frac(1.0), 0.01)) − 1)`. Here `frac` is the per-band fraction from `nova_vel_tilt.json` interpolated at `v`, and the bands are [0, 500, 2000, 8000, 99999) Hz.
- **LF accumulator** (lines 652–672).
  - `dt = ev.time − lf_t_last`, or 0 if `lf_t_last == 0`.
  - `S *= exp(−dt/1.5)`.
  - `lf_scale_now = min(1 + 0.2·S, 1.4)`. This value has no audio effect (b, row 9).
  - `S += v·w`, with `w` = 1.0 if `pos ≤ 0.25`, 0.05 if `pos ≥ 0.75`, otherwise 0.3.
  - `_wander_rate_scale = max(_wander_rate_scale, 1 + 0.2·S)`.
- **MF accumulator** (lines 674–688). It decays the same way, with tau 1.5. `mf_scale_now = max(1 − 0.25·S, 0.4)` is computed **before** this strike is added. Then `S += v·w`, with `w` = 1.0 at edge or bow and 0.1 at bell.

### a.4 `_render_segment(duration, t_abs, rng)` (lines 707–959)

1. `N = int(duration·SR)`. If `N == 0`, the function returns and the pending contact is **not** consumed. `rng` is never used here.
2. **Contact phase** (lines 721–736, 786). This runs only in the first segment after a strike. For `k` in `0 .. min(13, N) − 1`:
   - `state += F[:,k]·coupling`
   - `out[k] = Σ Re(state)·pick`
   - `state *= mode_step`, where `mode_step = exp(j2πf/SR)·exp(−ln1000/(T60·SR))` uses the **undamped** T60 (lines 277–278).

   No wander, ramp, onset gain, MF scale or `wash_damp` is applied in these samples. Afterwards `_active_contact` is set to `None`.
3. **NL redistribution** (lines 788–839). It runs **once per segment**, from the band energies of the state after contact, with `dt = duration`, the length of the whole segment.
4. **Free ring** (lines 841–922). This covers `n_free = N − n_contact` samples. For each mode with `|z| ≥ 1e-9`, with `A = |z|` and `φ0 = arg z`:

   ```
   wave(t) = A · exp(−ln1000 · t / T60') · cos(2πf·t + φ0 + wander(t_abs_arr))
             · ramp · onset_gain · mf_scale          (lf_scale is inert, see b)
   t         = local time from the start of the free phase
   T60'      = T60 / wash_damp     (exactly T60 when wash_damp == 1.0)
   t_abs_arr = t_abs + n_contact/SR + t
   wander(τ) = −(D/lr)·(cos(2π·lr·τ + lp) − cos(lp))
   D         = drift · wander_depth · wander_scale
   lr        = lfo_rate · wander_rate_scale
   ```

   Then `L += pick_L·wave` and `R += pick_R·wave`.
5. **State advance** (lines 924–926): `state *= exp(j2πf·n_free/SR)·exp(−ln1000·(n_free/SR)/T60)`. This uses the **undamped** T60 and no wander.
6. HF bloom: none for Nova.

### a.5 How strike times become sample positions

- A segment is written at output index `int(t_start·SR)` with length `int((t_end − t_start)·SR)` (`_write`, lines 1220–1222). `_write` uses `+=`, so overlapping writes add together.
- A strike's first force sample is written at `int(t·SR)`, and force sample `k` at `int(t·SR) + k`.
- The two floors are taken independently. This produces one-sample holes, rare overlaps, and strikes landing one sample early (f.6).
- The modal state advances by the number of samples actually rendered, which is `int(dur·SR)/SR` per segment. Wander, ramp and onset gains use absolute time, `t_abs + k/SR`.
- A gap of 1e-4 s or less (4 samples or fewer) is not rendered at all. No samples are written, the state is not advanced, and the next strike overwrites the pending contact (f.7).

### a.6 State carried between segments

| State | Set by | Used by | Notes |
|---|---|---|---|
| `_state` (2270 complex values) | Contact, NL scaling, state advance | Every segment | This is the only audio-carrying state. |
| `_active_contact` | Strike | The first segment after the strike with `N ≥ 1` | Lost if the next strike comes first. |
| `_nl_state` | NL, once per segment | NL | Starts at **0.918**, left over from calibration (a.7). |
| `_wash_damp` | The latest strike | The free-ring decay of **every** mode | It also changes the decay of earlier strikes' ring. |
| `_wander_rate_scale` | The latest strike plus the LF block | Wander | `_wander_scale` stays 1.0. |
| `_beo_t_strike`, `_beo_ef`, `_beo_pk_t_blended` | The latest strike | Ramp and onset gains for **every** mode | They are measured from the time since the latest strike. |
| `_lf_S`, `_lf_t_last`, `_mf_S`, `_mf_t_last`, `_mf_scale_now` | Strike bookkeeping | Wander rate, MF scale | |
| RNG position | 2270 doubles per strike | Strike phases | |
| HP filter state | — | The right channel | Filtered once after the loop. This is the same as a streaming biquad that starts at sample 0. |

These are stateless functions of time and are not carried: the wander phase (a function of absolute render time), and the ramp and onset-gain envelopes (functions of the time since the latest strike).

`render()` never calls `reset()`. A second `render()` on the same instance starts from the first render's ringing state, accumulators and `nl_state`. *Measured:* two identical `render()` calls on one instance differ by up to 0.386.

### a.7 Calibration: `_compute_calib_scalar` (lines 450–476), run at construction

1. `reset()`, then `rng = default_rng(42)`.
2. `_apply_strike` for an edge strike at v 1.0, t 0.05.
3. `_nl_ref_e = Σ|state|²`. This evaluates to **1e-30** because the contact has not been applied yet (f.1).
4. `_render_segment(0.25, t_abs = 0.05)`.
5. `peak = max(|L|, |R|)`, taken before the HP filter. `scalar = 0.89/peak`.

Afterwards it restores `_state`, the HF state and queue, the sparkle events and the two wander scales. It does **not** restore `_nl_state` (left at 0.918), `_wash_damp` (left at 1.0852), `_beo_injection` or `_nl_last_pos`.

The calibration render includes contact, wander (at absolute time 0.05 s), `wash_damp`, and NL with `dt = 0.25 s`. It has no onset ramp, no onset gains and no LF or MF scaling, because the strike is applied outside `render()` and `_beo_t_strike` is `None`. Because of this, the scalar changes with any override that touches contact, wander, `vel_len_tilt` or NL. The C++ side must compute it the same way, under the same overrides.

---

## b. Sound-producing mechanisms

"Off" means the override makes the mechanism a no-op in the Python output, by reading the code (exactly `×1.0` or `+0.0`). The calibration scalar changes along with it (a.7).

### Active for Nova

| # | Mechanism | Code | Reads | Nova | Turn off with `overrides` |
|---|---|---|---|---|---|
| 1 | Body modal bank: analytic free ring and state advance | 132–140, 277–278, 841–926 | Fingerprint `f`, `t60`, `exc`, `drift`, `birth`; `birth_gate_s`, `t60_scale`; T60 cap table | Always | None. This is the instrument. |
| 2 | Bow velocity participation | 159–175, 963–977 | `data_files.vel_participation` (`vel_norms`, per-id `vel_curve`); `vel_gain_power` (default 1.0) | Always. `hertz_vel_scale` is used only when there is no VP. | None. It comes from a data file, and `overrides` only patches parameters. |
| 3 | Bell VP blend | 177–194, 1001–1015 | `data_files.bell_vel_participation` | `pos > 0.5` | None. Bypassed when `pos ≤ 0.5`. |
| 4 | Position weight: edge ratios with band fallbacks, and bell ratios | 213–250, 985–995 | `edge_ratios`, `bell_ratios`; `_EDGE_BAND_FALLBACK` | Always | None. The weight is exactly 1 at `pos = 0.5`. |
| 5 | Random strike phases and stereo pick vectors | 205–207, 1033–1035 | `seed` | Always | None. |
| 6 | Per-mode Gaussian contact | 1067–1093, 721–736 | `tip_contact_ms`, `permode_contact`, `tip_tau0`, `tip_tau_max`, `shld_tau0`, `shld_tau_max`, `sigma_ratio` | Always (13 samples) | `tip_contact_ms: 0.0` gives instantaneous injection (lines 1063–1066). |
| 7 | LFO wander (phase modulation) | 209–211, 864–867 | `wander_depth`, `wander_rate_hz`, `drift`; `edge_wander_depth`, `edge_wander_rate`, `rate_jitter` (all 0) | Always | `wander_depth: 0.0` |
| 8 | LF accumulator → wander-rate boost | 346–355, 652–672 | `lf_sens_depth`, `lf_sens_tau`, `lf_edge_weight`, `lf_bow_weight`, `lf_bell_weight`, `lf_max_scale`, `lf_min_scale`, `lf_wander_rate_boost` | From the first strike. Python sets the rate only at a strike; the plugin's follows the decaying accumulator (live-engine decision 6). | `lf_wander_rate_boost: 0.0`. `lf_sens_depth: 0.0` also works and skips the whole block. |
| 9 | LF amplitude scaling | 391–397, 914–916 | `lf_cutoff_hz`, `lf_sens_depth`, `lf_max_scale` | **Inert in Python.** `lf_max_scale = 1.4` selects boost mode, but the scale is applied only when it is below 1. The plugin applies it in both modes, from the 2nd strike (live-engine decision 6). | Already off in Python. In the plugin, `lf_sens_depth: 0.0`. |
| 10 | MF accumulator suppression | 357–366, 399–405, 674–688, 917–919 | `mf_sens_depth`, `mf_sens_tau`, `mf_min_scale`, `mf_max_scale`, `mf_*_weight`; `mf_lo_hz`, `mf_hi_hz` (defaults 500 and 4000) | From the 2nd strike (the scale is 1.0 on the first). Python holds the scale until the next strike; the plugin's releases continuously and is smoothed (live-engine decision 6). | `mf_sens_depth: 0.0` |
| 11 | Velocity-dependent T60 (`wash_damp`) | 1127–1130, 861–863 | `vel_len_tilt`, `vel_len_tilt_ref` | Always | `vel_len_tilt: 0.0` (gives exactly `wash_damp = 1.0`) |
| 12 | Per-mode onset ramp | 281–302, 621–634, 847–856, 895–901 | `band_env_onset_path` (`mode_pk_t`), `band_env_birth_frac` | Only strikes with `ef > 0.1` (`pos < 0.45`), so the Nova edge | `band_env_birth_frac: 1.0` makes the ramp exactly 1. The path cannot be overridden to `None` (f.19). |
| 13 | Velocity tilt of `pk_t` | 368–390, 639–650 | `vel_tilt_path` | Computed when `ef > 1e-3`, but audible only through #12 | No override. It is inert when #12 is off, and exactly an identity at `v = 1.0`. |
| 14 | Nonlinear modal redistribution (NL) | 407–423, 466, 788–839 | `nl_amount`, plus defaults: `nl_threshold` 0.55, `nl_attack_ms` 100, `nl_release_ms` 150, `nl_k_lf_mf` 0.02, `nl_k_mf_hf` 0.04, `nl_k_lf_hf` 0.01, `nl_lf_hz` 500, `nl_hf_hz` 4000 | Always (`nl_amount = 1.0`) | `nl_amount: 0.0` |
| 15 | Onset band gains | 425–442, 902–913 | `bow_onset_band_gains`, `bow_onset_tau_ms` | Overlays `bow_tip`, `bell_tip`, `bell_shoulder`, at positions with `ef < 0.9` (`pos > 0.05`). `bow_shoulder` is all 1.0, so it is bypassed. Absent with no overlay. | `bow_onset_band_gains: None` |
| 16 | Calibration scalar | 444–476, 704 | Everything in a.7 | Always | None. Compare `out / eng._calib_scalar` if needed. |
| 17 | 120 Hz high-pass, right channel only | 703 | — | Always | None. The left channel is the unfiltered signal. |

### Present in the engine but inactive for Nova

| Mechanism | Code | Why it is inactive |
|---|---|---|
| Hammering tilt | 141–154 | `hammering_tilt = 0.0`. It would be applied twice if it were above 0 (f.18). |
| Contact sinc stick profile | 981–983 | `contact_tau_ms = 0.0` |
| Edge level boost | 1020–1022 | `edge_level_boost = 1.0`, and the gate is `> 1.0` |
| Gaussian contact (`'gauss'`) and release pulse | 1095–1112, 761–784 | `permode_contact = true` takes precedence. `release_gain` defaults to 0. |
| Hertz mass-spring contact | 738–759 | Unreachable. No code ever creates a `'hertz'` contact. |
| HF bloom bank | 252–274, 928–957, 1135–1149 | No `hf_bloom` data file; `hf_bloom_gain = 0` |
| Sparkle | 124–128, 1158–1189 | No `clusters` file; `sparkle_depth = 0` |
| Stick-click transient | 1194–1211 | `stick_gain = 0`. The base preset and all four overlays set it. |
| Attack noise burst | 1212–1217 | `atk_noise = 0` |
| Brush expansion | 508–528 | `articulation = 'stick'` |
| Edge band envelope (Bettis) | 304–327, 535–604, 690–694 | No `edge_band_env_path`. `_eb_active` is never set to anything but `None`, so `_render_gap_eb` is unreachable. |
| NPZ edge `velw` | 329–345, 1043–1061, 869–894 | No `edge_npz_path` |
| Velocity-bracketed edge `pk_t` | 289–296 | The Nova file uses `mode_pk_t` |
| Edge wander depth and rate, rate jitter | 1114–1124 | All 0. `rate_jitter > 0` would add 2 RNG draws per strike. |

Preset keys the engine never reads: `alpha_contact`, `stick_hp`, `t60_split_ms`. Defaults the engine never reads: `hertz_contact`, `m_stick`, `k_stiff`, `feedback_scale`, `v_scale`.

---

## c. Random-number generators in a Nova render

### Algorithm, verified against numpy 2.5.4

- `default_rng(s)` is PCG64 seeded through `SeedSequence(s)`. The C++ side can skip SeedSequence and start from the initial 128-bit `(state, inc)` that numpy produces:

  | Seed | Used for | `state` | `inc` |
  |---|---|---|---|
  | 7 | `rng0` and the render RNG | `0x9d0aecc4e7b188919ae2415a6b292038` | `0xc4751896ce8acebf66887f5ac070d959` |
  | 42 | Calibration | `0xcea44f6798798f2aacbc7c9d68860ac8` | `0xfa505436c9a8416e66caf2e28d25abff` |
  | 7 + 0xA2A2A2 = 10658473 | Wander | `0x7a3121f2d49679c13e18683063d45998` | `0x5b783832288ac2e0ba3700790ddf4375` |

- Each raw 64-bit output does two things:
  1. `state = state·0x2360ED051FC65DA44385DF649FCCF645 + inc (mod 2^128)`.
  2. Output `rotr64(hi64(state) ^ lo64(state), state >> 122)`.

  A pure-Python version of this matched numpy's `random_raw()` for 5000 outputs, for seeds 7 and 42.
- `uniform(lo, hi, n)`: `lo + (hi − lo)·u`, with `u = (raw >> 11)·2^−53` and one raw output per value. Compute `hi − lo` in double precision first. For example, `1.3 − 0.7 = 0.6000000000000001`.
- `choice([-1., 1.], n)`: one raw output gives two 32-bit halves, low half first. The index is `half >> 31`. So `n` values use `n/2` raw outputs (2270 is even, so no half is left over).
- With this, `_pick_L`, `_pick_R`, `_lfo_rates`, `_lfo_phases` and the strike phases were reproduced **bit-exactly** from the raw streams.

### Streams and call order

| Stream | Created | Calls, in order | Raw outputs |
|---|---|---|---|
| `rng0 = default_rng(7)` | `__init__`, line 205 | `uniform(0.6, 1.0, 2270)` × `choice([-1,1], 2270)` → `_pick_L`, then the same pair → `_pick_R` (lines 206–207). Python evaluates the left operand first, so uniform comes before choice. | 2270 + 1135 + 2270 + 1135 = 6810 |
| `wander_rng = default_rng(7 + 0xA2A2A2)` | `__init__`, line 209 | `uniform(0.7, 1.3, 2270)·1.5` → `_lfo_rates`, then `uniform(0, 2π, 2270)` → `_lfo_phases` | 4540 |
| `ref_rng = default_rng(42)` | Calibration, line 462 | One `uniform(0, 2π, 2270)` for the calibration strike. `_render_segment` ignores its `rng` argument. | 2270, once per engine instance |
| `rng = default_rng(7)` | Each `render()`, line 504 | Sparkle scheduling makes no draws. Each strike, in time-sorted order, makes one `uniform(0, 2π, 2270)` (line 1035) and nothing else: bloom, transients, NPZ and rate jitter are all off. | **2270 per strike**. Strike `k` uses raw outputs `[2270k, 2270(k+1))`. |
| `hf_rng`, `hf_w` (seeds + 0xC0C0C0, + 0xD1D1D1) | — | Not created for Nova, because there is no HF bloom data. | 0 |
| `rng_b` (brush) | — | Not created, because the articulation is `'stick'`. | 0 |

The render RNG and `rng0` share seed 7. Because of that, the first strike's phases are `2π·u_i`, where `|pick_L_i| = 0.6 + 0.4·u_i` uses the same `u_i`. *Measured:* the correlation is exactly 1.0 (f.11).

---

## d. What the overlays change

`load_preset.load_engine` merges the overlay's `parameters` into the preset's `parameters`, then merges the overlay's `data_files` into the preset's `data_files` (lines 225–232 of `prototype/load_preset.py`).

### Literal differences from no overlay

| Overlay | `data_files` change | Parameter changes (key absent in the base preset) |
|---|---|---|
| none ("edge") | — | `bow_onset_band_gains` absent, so onset gains are off. `bow_onset_tau` is the unused default, 0.08. |
| `bow_tip` | `vel_participation` → `nova_vel_participation_tip_s2a_ceil.json` | `bow_onset_band_gains = [1.20, 1.20, 1.03, 0.95, 0.91, 0.90, 0.90, 1.08, 1.20]`, `bow_onset_tau_ms = 80` |
| `bow_shoulder` | `vel_participation` → `nova_vel_participation_shoulder_correct.json` (the plugin's bake plays its V4 column at every velocity: live-engine decision 17) | `bow_onset_band_gains` all 1.0, so it is bypassed (line 433). `bow_onset_tau_ms = 80`, which equals the default and is unused. |
| `bell_tip` | `bell_vel_participation` → `nova_bell_vp_tip_corrected.json` | `bow_onset_band_gains = [1, 1, 1, 1, 1, 0.45, 0.75, 1.85, 0.85]`, `bow_onset_tau_ms = 120` |
| `bell_shoulder` | `bell_vel_participation` → `nova_bell_vp_shoulder_v2_corrected.json` | `bow_onset_band_gains = [1, 1, 1, 1, 1, 2.40, 1.35, 0.52, 1.20]`, `bow_onset_tau_ms = 300` |

Every overlay also sets `stick_gain = 0.0`, which is the same as the base value.

### Confirmation that everything else is identical

I loaded all five engines and compared every instance attribute against no overlay, plus all SpearLayer arrays (`freqs`, `t60s`, `excs`, `drifts`, `births`, `lives`, `ids`). *Measured:*

| Overlay | Attributes that differ | Nothing else differs |
|---|---|---|
| `bow_tip` | `_vel_curves` (1651 of 2270 rows), `_vel_norms` (`[0.2608, 0.5191, 0.6841, 0.9905, 1.0]` → `[0.3812, 0.7588, 1, 1, 1]`), `_bow_onset_band_gains`, `_bow_onset_mode_band`, `_params`, `_calib_scalar` (→ 0.47949, +3.29 dB), `_beo_injection` (calibration leftover, unused) | Yes |
| `bow_shoulder` | `_vel_curves` (1887 rows), `_vel_norms` (→ `[0.9905, 0.9905, 1, 1, 1]`), `_params`, `_calib_scalar` (→ 0.328346, +0.0033 dB), `_beo_injection` | Yes |
| `bell_tip` | `_bell_vel_curves` (2264 rows), `_bell_vel_norms` (`[0.35, 0.9]` → `[1.0, 1.0]`), `_bow_onset_band_gains`, `_bow_onset_mode_band`, `_bow_onset_tau` (0.12), `_params` | Yes. The calibration scalar is identical. |
| `bell_shoulder` | Same set as `bell_tip`, with its own values (`_bow_onset_tau` 0.30) | Yes. The calibration scalar is identical. |

All six VP files have 2270 modes in fingerprint order, no missing ids, no null `vel_curve` and no short curves. The bow-VP default of "all ones for a missing id" (line 170) and the bell-VP default of "all zeros" (line 189) are therefore never used.

### What that means for each strike position

*Measured:* single strike at v 0.65, 0.6 s render, compared with no overlay after dividing by each calibration scalar.

| Strike position | `bow_tip` | `bow_shoulder` | `bell_tip` | `bell_shoulder` |
|---|---|---|---|---|
| Edge (0.0) | Differs: bow VP, calibration | Differs: bow VP, calibration | **Bit-identical** | **Bit-identical** |
| Bow (0.5) | Differs: VP, onset gains, calibration | Differs: VP, calibration | **Differs: onset gains** | **Differs: onset gains** |
| Bell (1.0) | Differs: onset gains, calibration | Same up to the calibration scalar | Differs: bell VP, onset gains | Differs: bell VP, onset gains |

The bow VP governs every position up to 0.5, edge included. At `pos = 1.0` its weight is exactly `1 − bf = 0`. The onset gains are gated only by `ef < 0.9`, so the bell overlays' gains also act on bow strikes, and `bow_tip`'s gains act on bell strikes (f.15). Between 0.5 and 1.0 the two VPs blend linearly.

---

## e. Proposed porting order

In each stage, Python renders with the override set shown, and the C++ render must match it. Each stage switches on one more mechanism, so a mismatch points at the mechanism just added.

Compare the float64 output of `render()` before PCM quantisation. Start with a tolerance such as `max|diff| ≤ 1e-8`; the PCM24 step is 1.19e-7. Python itself only agrees with itself to about 3e-9: splitting a segment shifts its output by up to 2.5e-9 (*measured*, see below). Bit-exact output is not realistic, because numpy's vectorised `cos` and `exp` and its summation order will differ from C++. If the C++ uses a recursive oscillator instead of the per-segment analytic cosine, its phase error grows with segment length. The long-tail cases in stage 2 measure that.

```python
ALL_OFF = {
    'tip_contact_ms':       0.0,   # contact → instantaneous injection
    'wander_depth':         0.0,
    'lf_wander_rate_boost': 0.0,
    'vel_len_tilt':         0.0,
    'mf_sens_depth':        0.0,
    'band_env_birth_frac':  1.0,   # onset ramp ≡ 1
    'bow_onset_band_gains': None,  # overlay onset gains off
    'nl_amount':            0.0,
}
```

With `ALL_OFF`, the engine is linear and time-invariant. *Measured:* the same strike at 0.2 s and at 1.2 s gives bit-identical output once aligned. Splitting a segment with a zero-velocity strike changes the output only by rounding: `max|diff|` ≤ 2.5e-9, which is −149 to −178 dB, at edge, bow and bell, with no overlay, `bow_tip` and `bell_shoulder`.

| Stage | Adds | Overrides (remove keys from `ALL_OFF` cumulatively) | What to compare and which cases to cover |
|---|---|---|---|
| 0 | Data loading, static arrays, PCG64 | — (no audio) | Bit-exact against engine attributes: `_bF`, `_bT`, `_bD`, `_exc_norm`, `_vel_curves`, `_vel_norms`, `_bell_vel_curves`, `_bell_vel_norms`, `_edge_weight`, `_bell_weight`, `_pick_L`, `_pick_R`, `_lfo_rates`, `_lfo_phases`, `_beo_pk_t`, `_vel_tilt`, `_bow_onset_mode_band`, `_lf_sigmoid`, `_mf_bandpass`, the NL masks. Check every overlay. |
| 1 | Strike coupling (#2–#5) | `ALL_OFF` | After `eng.reset(); eng._apply_strike(SE(t,v,pos), np.random.default_rng(7))`, `eng._state` equals the coupling. Grid: pos {0, 0.1, 0.25, 0.45, 0.5, 0.75, 1.0} × v {0, 0.1, 0.2608, 0.3, 0.65, 0.9, 0.9905, 1.0}, plus every VP branch, for every overlay. |
| 2 | Modal free ring, segment scheduler, sample rounding, calibration, right-channel HP (#1, #16, #17) | `ALL_OFF` | Single strikes at each position; strike pairs off the sample grid (holes, f.6); gaps under 1e-4 s; tails of 10 s and longer. |
| 3 | Per-mode contact (#6) | − `tip_contact_ms` | Strikes under 13 samples apart and under 1e-4 s apart (f.7). |
| 4 | Wander (#7) | − `wander_depth` | The same strike at different absolute times. Multi-strike runs, where older ring has no wander during each contact phase (f.4). |
| 5 | LF accumulator → wander rate (#8) | − `lf_wander_rate_boost` | Multi-strike runs at mixed positions, including a strike at t = 0.0 (f.8). |
| 6 | `vel_len_tilt` (#11) | − `vel_len_tilt` | Multi-strike runs at different velocities and gap lengths, to cover the boundary steps in f.2. |
| 7 | MF accumulator (#10) | − `mf_sens_depth` | Two or more strikes at short spacing. |
| 8 | Edge onset ramp and velocity tilt (#12, #13) | − `band_env_birth_frac` | Positions below 0.45: first at v = 1.0, where the tilt is exactly an identity, then at other velocities. Include a second strike during a ramp (f.3). |
| 9 | Onset gains (#15) | − `bow_onset_band_gains` | Overlays `bow_tip`, `bell_tip`, `bell_shoulder`, at bow and bell positions. |
| 10 | NL (#14), which is the full preset | − `nl_amount` (`overrides=None`) | The harness must know each segment's length before rendering it (f.1). Finish with the baseline-check strikes and `render_nova.py`'s 47 s, 9-strike run for every overlay. |

Why this order:
- Contact comes before the output modifiers, because `n_contact` moves the free-phase start that wander, the ramp and the onset gains all use.
- The strike-level accumulators (5–7) come before the time-since-strike envelopes (8–9). They are simpler, and they can be checked at positions where 8–9 are inactive.
- NL comes last, because it is the only mechanism that needs information from the future (f.1). It also needs a decision about live playing before it can go into the real-time path. As a per-segment state transform, it can be added without touching the earlier stages.

---

## f. Dependencies on render length and segment boundaries, and things that look wrong

Reported only. Nothing here has been fixed.

**f.1 NL depends on segment length, which makes it non-causal and dependent on render length.** NL runs once per segment, at the segment's start, with `dt = duration` (lines 792, 807, 815–817): `T_LM = LF·ns·0.02·dt`, `T_LH = LF·ns·0.01·dt`, `T_MH = MF·ns·0.04·dt`.
- How much energy moves after a strike depends on the time until the **next** strike, or until the end of the render for the last strike. A live plugin cannot know this.
- `_nl_ref_e` is meant to be "post-strike state" energy. With per-mode contact it is taken before the contact is applied, so it evaluates to the 1e-30 floor (line 466). The normalised excitation is therefore always 1, the drive is always 1, and `nl_threshold` has no effect.
- `nl_state` starts at 0.918, left over from calibration (a.7).
- *Measured:* the first 1.0 s of a bow v 0.9 strike differs between a 1 s and a 2 s render at −31 dB re signal. It is bit-identical with `nl_amount = 0`.
- *Measured:* band energy right after a bow v 0.9 strike, relative to `nl_amount = 0`, by length of the following segment:

  | Segment | LF | MF | HF |
  |---|---|---|---|
  | 0.5 s | ×0.985 | ×0.980 | ×1.118 |
  | 4 s | ×0.880 | ×0.840 | ×1.95 |
  | 10 s | ×0.700 | ×0.600 | ×3.38 |
  | 26 s | ×0.220 | ×0 | ×6.96 |
  | 40 s | ×0 | ×0 | ×6.96 |

  A strike followed by about 25 s of silence loses its MF modes from the onset. After about 33 s it also loses its LF modes. In the locked baselines, segments are 4–5 s long and `render_nova.py`'s tail is 10 s. `SESSION_SUMMARY_V8` estimates the transfer "per 20 ms segment", but segments are not 20 ms.

**f.2 `wash_damp` decay does not match the state advance.** Within a segment, the output decays with `T60/wash_damp` (line 861). The state is advanced with plain `T60` (line 926). At the next strike every mode jumps by a factor of `10^(3·gap·(wash_damp − 1)/T60)`, and the new strike's `wash_damp` then re-times the decay of all older ring.
- Example: v 0.3, a 5 s gap and a 3 s T60 give ×0.106 (−19.5 dB). A 12 s T60 gives ×0.57.
- *Measured:* only `vel_len_tilt` on, broadband 10 ms RMS step at a zero-velocity strike 5 s later: −8.4 dB after a v 0.3 strike, +1.9 dB after a v 0.9 strike.

**f.3 Output-only modifiers act on all ringing modes and follow the latest strike.** The ramp, onset gains, MF scale and `wash_damp` scale the output, not the state, for every mode, including ring from earlier strikes.
- A new edge strike pulls the older ring back down to 40 % (`birth_frac`).
- A new bow strike re-applies the overlay onset gains to the older ring.
- A bow strike after an edge strike cancels what remains of the edge ramp.
- *Measured* (difference over the following second, caused by a zero-velocity strike 0.8 s later):

  | Situation | Difference |
  |---|---|
  | Edge v 0.65, then a zero strike at bow | −21.8 dB |
  | Edge v 0.65, then a zero strike at edge | −11.1 dB |
  | Bow v 0.9 with `bow_tip`, only onset gains on | −32.3 dB |
  | Bow v 0.9, MF only | −19.5 dB |
  | Bow v 0.9, NL only | −20.7 dB |
  | Bow v 0.9, `vel_len_tilt` only | −11.9 dB |
  | Bow v 0.9, all defaults | −14.3 dB |

**f.4 Discontinuity between the contact phase and the free phase.** During the 13 contact samples the output is `Re(state)·pick`, with no wander, ramp, onset gain, MF scale or `wash_damp` (line 733). At sample 13 all of them switch on. *Plugin:* the contact phase applies the cymbal-wide LF/MF gain and wander phase (live-engine decision 6); the strikes' own ramps, onset gains and `wash_damp` still pause there.
- *Measured:* for an edge strike at v 1.0, the ramp-on/ramp-off ratio is 1.00 for samples 0–10 and 0.40 from sample 15 on. That is an 8 dB step about 0.3 ms after the onset.
- Every older ringing mode loses its wander for those 13 samples. That gives a phase step at both ends of every contact.

**f.5 Wander uses absolute time, and its rate changes at every strike.** `wander(t)` is evaluated at absolute render time (line 867).
- `lf_wander_rate_boost` changes `lr` at every strike (line 670), so every ringing mode's phase jumps.
- *Measured:* the same strike at 0.2 s and at 1.2 s differs by −27.8 dB with wander on. It is bit-identical with wander off.
- A plugin needs a definition of "absolute time".
- *Plugin:* the time origin is plugin load (live-engine decision 2), and the wander phase is integrated over time, so rate and depth changes never make it jump (live-engine decision 6), for every mode at every control block, ringing or not (live-engine decision 32).

**f.6 Sample rounding leaves holes.** The write position `int(t_start·SR)` and the length `int(dur·SR)` are floored separately (a.5).
- *Measured:* on a 10 ms grid, 605 of 999 consecutive boundaries leave a one-sample hole. The hole is an exact 0.0 sample: the left channel at index 1322 for strikes at 0.02 s and 0.03 s.
- Over 550 165 arbitrary 1 ms-grid pairs, 47.8 % leave a hole and 64 overlap (that sample is summed twice).
- A strike at `t = n/SR` lands on sample `n − 1` for 29 of 401 sampled `n`.
- The locked renders use a 0.5 s grid and never hit this.

**f.7 Closely spaced strikes.**
- A gap of 1e-4 s (4 samples) or less is not rendered. The earlier strike's pending contact is overwritten, so that strike is lost entirely, and the state is not advanced over the gap. *Measured:* a v 0.9 strike followed 50 µs later by a zero-velocity strike outputs exactly 0.0.
- Strikes less than 13 samples apart cut the force short. *Measured:* 8 samples apart keeps 60 % of the energy.

**f.8 Strike at t = 0.0.** `dt = ... if lf_t_last > 0 else 0.0` (lines 654 and 676) treats `t_last = 0.0` as "no previous strike". The strike after a strike at exactly 0.0 therefore gets no accumulator decay. *Measured:* two edge v 0.9 strikes 0.5 s apart give `lf_S = mf_S = 1.8` when the first is at 0.0, and 1.545 when the pair is shifted by 1 ms. *Plugin:* each accumulator has an explicit "there was a strike" flag, so a strike at 0.0 decays like any other (live-engine decision 6).

**f.9 The LF accumulator is only half inert.** The amplitude scaling never applies (b, row 9), as `SESSION_SUMMARY_V8` already says. The accumulator still changes the wander rate through `lf_wander_rate_boost = 0.2`, which that summary does not mention. *Plugin:* the LF scale applies in both modes (live-engine decision 6), so Nova (`lf_max_scale` 1.4) and Bettis (1.7) now get the LF boost.

**f.10 The high-pass filter is on the right channel only** (line 703). The left channel keeps everything below 120 Hz. The lowest mode is at 81 Hz. *Plugin:* removed (live-engine decision 36, 2026-12-08): both channels play unfiltered. Decision 19 had kept it as a tuning switch and frequency, on at 120 Hz by default.

**f.11 The strike phases reuse `rng0`'s seed.** The render RNG and `rng0` are both `default_rng(seed)`, so the first strike's phases are perfectly correlated (r = 1.0) with `|pick_L|`. Each `render()` also restarts the phase sequence. A plugin has to decide when the stream restarts.

**f.12 State leaks out of calibration and across renders.** `render()` never resets the engine (a.6). Calibration leaves `nl_state = 0.918` and `wash_damp = 1.0852` behind (a.7).

**f.13 Calibration does not match what it claims.** The docstring says the edge-forte reference means "nothing clips". The calibration strike gets neither the edge ramp nor the onset gains, and its NL runs for only 0.25 s. The `bow_shoulder` baseline peaks at 1.28, as the manifest already notes.

**f.14 The "neutral" edge ratios are not neutral.** `nova_edge_excitation_ratios_neutral.json` lists 1090 modes, all with ratio 1.0. The other modes (and those below 500 Hz) fall back to Level-4 band values (lines 229–239). At the edge, 923 of 2270 modes are weighted:

| Band | Modes | Weight |
|---|---|---|
| 500 Hz–1 kHz | 108 | ×1.742 |
| 1–4 kHz | 496 | ×2.679 |
| 4–10 kHz | 319 | ×1.036 |

The weights fade out linearly towards `pos = 0.5`. Calibration uses them too.

**f.15 Overlays affect other positions.** The onset gains are gated only by `ef < 0.9`, so `bell_tip` and `bell_shoulder` change bow strikes, and `bow_tip` changes bell strikes (d). `SESSION_SUMMARY_NOVA_TIPSHLD` says position blending was removed, then later says "`bow_frac` position blending ensures natural crossfade".

**f.16 The velocity-tilt comment contradicts the data.** The comment at lines 637–638 says LF `pk_t` shrinks at soft velocities. With Nova's data the per-band `pk_t` factors are LF ×1.73, 500 Hz–2 kHz ×1.32, 2–8 kHz ×1.27 and above 8 kHz ×0.76 at v 0.3. At v 0.65 they are ×1.30, ×1.12, ×1.02 and ×0.91. So LF builds slower and very high frequencies build faster.

**f.17 Mode indexing is mixed.** VP curves and ratio files are matched by mode `id`. `mode_pk_t` is matched by array position (line 897). This is consistent today, because all files are in fingerprint order. Any `birth_gate_s` below 4.87 s would make `n_body < 2270`, and the `pk_t` values would silently land on the wrong modes.

**f.18 Dead code.**
- The Hertz contact branch is unreachable, and its parameters are never read.
- `_render_gap_eb` and `_eb_seg_scale` are unreachable (`_eb_active` is always `None`).
- Hammering tilt would be applied twice if it were above 0 (lines 144–147 and 151–154).
- `alpha_contact`, `stick_hp` and `t60_split_ms` in the preset are never read.
- The `bow`/`edge` `envelopes` and `meta` blocks in `nova_band_envelopes.json` are never read; only `mode_pk_t` is.

**f.19 Two mechanisms cannot be switched off with overrides.** `band_env_onset_path: None` and `vel_tilt_path: None` raise `TypeError` in `load_preset` (`os.path.join(base, None)`). That is why b uses `band_env_birth_frac: 1.0` instead.

**f.20 Velocity edge cases.** A velocity-0 strike adds no energy, but it still sets `wash_damp = 0.685`, updates the accumulators, replaces the ramp and onset state, and splits the segment. The VP clips velocity to [0, 1]; `wash_damp` and the accumulators use the raw value.

### Decisions needed from Kris before the real-time path

1. NL (f.1): how the plugin should get `dt` when the next strike is not yet known. The offline comparison harness can reproduce it exactly.
2. The time origin for wander (f.5): plugin start, transport, or something else.
3. When the strike-phase RNG stream restarts (f.11).
4. Whether the real-time path should reproduce the one-sample holes and the dropped or truncated close strikes (f.6, f.7). Reproducing them needs up to 4 samples of look-ahead.
5. Overlays: Python gives each overlay its own engine, with its own modal state and calibration scalar. Should the plugin keep one engine per overlay, or share the modal state between them?

---

## Live-engine decisions

Kris decided the five questions above as follows. These decisions override anything earlier in this document that conflicts with them.

1. **NL is off in the plugin** (`nl_amount = 0`). The plugin's reference sound is Python with the overrides `{'nl_amount': 0.0}`. Stage 10 of section e is therefore not ported, and f.1 does not apply to the plugin.
2. **The engine clock and the strike-phase random sequence start when the plugin loads.** The clock is the time base for wander (f.5). Neither the clock nor the sequence restarts on playback. Loading another preset starts the sequence again from that preset's seed; the clock carries on ("602 and Bettis", decision 6). Python's `render()` creates a fresh RNG and starts at t = 0 on every call. A comparison therefore treats each Python render as one plugin load: a freshly loaded engine renders the same sequence from sample 0.
3. **Every strike plays, at its exact sample.** Python's dropped close strikes and one-sample holes (f.6, f.7) are not reproduced. Comparison sequences use only strike times where Python has neither:
   - every gap is longer than 1e-4 s;
   - `int(a·SR) + int((b − a)·SR) == int(b·SR)` at every segment boundary;
   - every strike time is a whole number of samples.
4. **One shared cymbal.** All five slots ring the same modal state. Each slot's overlay data is applied to that slot's own strikes. The overlay data is the velocity tables and the onset gains, plus the slot's calibration level. For a sequence that uses only one slot, this matches Python, which gives each overlay its own engine. Python has no reference for sequences that mix slots.
5. **Slots** (Nova Ride; the 602 and Bettis slots are in "602 and Bettis" below):

| Slot | Overlay | Position |
|---|---|---|
| BELL | `bell_shoulder` | 1.0 |
| BOW | `bow_tip` | 0.5 |
| EDGE | `edge`: a copy of `bow_shoulder` (decision 13; no overlay until 2026-10-17) | 0.0 |
| BELL2 | `bell_tip` | 1.0 |
| BOW2 | `bow_shoulder` | 0.5 |

6. **LF and MF build-up follow their accumulators continuously, and wander is phase-continuous** (2026-10-16). A deliberate sound change for Nova and Bettis: LF now builds on repeated hits and MF releases between hits. SMOKE FLAT RIDE has both accumulators off and no wander, so it is unchanged. `FastEngine` only; `Engine`, the Python-matching path, is unchanged and refuses LF suppress mode, which it never implemented.
   - **The LF scale applies in both modes** (b, row 9; f.9). Python applies it only when it is below 1 (line 914), so boost mode never scaled anything. Per mode: `scale = lf + (1 − lf) · sigmoid((f − lf_cutoff_hz) / 200)`, as Python defines it. It is cymbal-wide, like the MF scale.
   - **The accumulators decay continuously:** `S(t) = S · exp(−Δt / tau)`. Python decays S and recomputes the scale only at a strike, so the scale held until the next hit and then jumped on the whole ringing cymbal (the likely cause of Nova's "sharp dry click at hit 7–8").
   - **The scales are evaluated at every control block and smoothed.** The targets are boost `min(1 + S·depth, max)` or suppress `max(1 − S·depth, min)`, as in Python. Changes go through a 20 ms one-pole, and the gains are interpolated across each block, so nothing steps.
   - **As in Python, a strike's own contribution to S is added after the scale for that strike is taken.** Until the next strike, the scale follows the decaying accumulator without that strike's contribution, which enters (smoothed) at the next strike. A single hit therefore sounds as before; the scale is 1.0 on the first. The wander-rate boost follows all of S, including the latest strike, as line 670 does.
   - **The contact phase applies the cymbal-wide gain and wander phase** taken at the strike to the whole state, so neither steps for the contact's samples. The strikes' own factors (onset gains, ramp, `wash_damp`) still pause there (f.4).
   - **Wander is integrated over time** (f.5). Each mode's LFO phase is `2π · lfo_rate · τ + lfo_phase`, where τ is the integral of the wander rate scale. Its wander phase changes per control block by `−(D/lr) · Δcos(LFO phase)`, with D and lr at that block's depth and rate. With a constant rate and depth this is line 867. A change of rate (`edge_wander_rate`, the LF boost) or of depth (`edge_wander_depth`) changes only the slope, never the phase. The LF rate boost follows the decaying accumulator at every control block. Since decision 32 every mode with wander is integrated this way at every control block from the first strike on, ringing or not; before it only the ringing modes were, and a mode that had gone quiet was caught up at its next strike in one step.
   - **"No previous strike" is an explicit flag** on each accumulator, not `t_last > 0` (f.8).
   - **Effect at the baked values.** Nova: MF scale down to 0.4 (−8 dB in 500 Hz–4 kHz) and LF up to 1.4 (+2.9 dB below about 1.5 kHz) on dense playing, releasing with tau 1.5 s. Bettis: LF up to 1.7 (+4.6 dB below about 2 kHz) and MF up to 1.4 (+2.9 dB), releasing with tau 5 s and 3 s; louder repeated hits peak higher than the single hits the level trims were measured with.
7. **Excitation band gains per articulation** (2026-10-16, `docs/TUNING.md`). Each bake entry can carry a gain per one-third-octave band, `slots[].excitation_band_gains_db`, tuned by ear in Cymbalis Tuning and written by `tools/apply_tuning.py`. Python has nothing like it. With every gain at 0 dB, as in the shipped bakes, nothing changes.
   - **Bands.** The 22 one-third-octave bands of the onset data: edges at 11404 · 2^((j − 21)/3) Hz, j = 0 … 22 (89.09, 112.25, … 11404, 14368 Hz). A mode belongs to the band its frequency falls in; modes below 89.09 Hz go to band 0, modes above 14368 Hz to band 21 (`excitationBand`). The NPZ files' own table of band edges (…, 11392–14353 Hz) differs from these by about 0.1 %.
   - **Where it applies.** The per-mode gain multiplies the strike's coupling `m` in `FastEngine::strike()`, after the coupling path has produced it: the velocity tables (with `vel_gain_power`), the Hertz tilt, the NPZ velw row (after its peak normalisation) and the position weights. The contact phase and the free-ring injection take the coupling from there, and an edge strike's band-envelope state is copied from it (`Er` from `Br`). So it scales the energy that articulation's strikes put into each mode, in every path. Decay, onset ramp and onset gains, the shared cymbal's state and the other articulations are not touched.
   - **Why at the strike and not in the tables.** NPZ velw rows are peak-normalised after the velocity interpolation, so a pre-scaled row would be partly normalised away. Hertz entries have no per-mode table. And `vel_gain_power` would bend a pre-scaled velocity table. The bake therefore stores the gains with the articulation's excitation data. The loader turns them into one per-mode gain array per bake entry (`excitationModeGains`), and the strike multiplies by it: one multiply per mode, and only for entries with a gain that is not 0 dB.
   - **Tuning build.** The message thread computes the arrays when a value changes and hands them to the audio thread with the other tuning values, through the triple buffer: no locks, no allocation. They apply from the next strike.
   - `Engine`, the retired Python-matching path, refuses bakes with band gains.
8. **Onset shifts are tuning departures from the SPEAR onset, recorded per band in the tuning JSON** (2026-10-17, `docs/TUNING.md`, "Onset shift"). The SPEAR captures fix each band's onset timing: the NPZ band envelopes and the pk_t peak times. Kris can move it by ear, per articulation and per one-third-octave band (the 22 bands of decision 7). Each band gets a delay (−50 to +200 ms) and a speed (×0.25 to ×4). The tuning file records them per articulation (`onset_delay_ms`, `onset_speed`). `tools/apply_tuning.py` stores them with the articulation's bake entry (`slots[].onset_shift`), and the engine applies them at each strike of that articulation. At delay 0 and speed 1, as in the shipped bakes, nothing changes.
   - **Band envelope** (an envelope strike: the 602 and Bettis towards the edge): band j's envelope is read at (t − delay) × speed, in `sumComponents`. It holds its first frame before the delay ends. The in-frame decay and the envelope window keep real time. The strike keeps a copy of the values, so a change applies from the next strike. Each NPZ envelope band takes the shift band of its middle mode; for both presets that is the band of the same number.
   - **Onset ramp** (lines 896-901): each mode's peak time becomes pk_t / speed + delay, never below 0, with the mode's band from its frequency (`excitationBand`).
   - **No ramp in the engine.** At edge fraction 0.1 or less the engine has no ramp (lines 848-851, "skip ramp for bow"). This covers bow, bell and center strikes at their base positions. Their peak time counts as 0: a positive delay gives those modes a ramp from the birth fraction over the delay, and the speed acts on nothing. The task named these articulations as ones "with per-mode onset peak times". Their baked `pk_t_bow` is used only for strikes blended towards the edge, as in Python. Turning the bow ramp on at the base position would be a separate sound change.
   - **Why stored per entry and applied at the strike.** The envelopes and pk_t arrays are shared by every entry of a bake, so a per-articulation shift cannot be written into them. Like the band gains, it is stored with the entry.
   - **Cost.** Per strike, one division per mode; per control block, two multiplies per envelope band. A shifted bow or bell strike runs the ramp path until its last delayed band peaks. With random shifts on every band of every articulation, NOVA RIDE at 96 kHz goes from about 21 % to 26 % of a core (bench); the 602 and Bettis change little.
   - `Engine` refuses bakes with onset shifts.

### Plugin mechanisms of the whole cymbal (tuning)

These are plugin mechanisms; none is a port of Python. Kris tunes them by ear in Cymbalis Tuning (`docs/TUNING.md`), and `tools/apply_tuning.py` bakes them into the preset's `tuning` block, so the normal build plays them. At their neutral values (×1, amounts 0) each is skipped entirely: no computation, no cost, and every preset plays exactly as before.

9. **Ring length per band** (2026-10-17). Each of the 22 one-third-octave bands of decision 7 has a ring-length multiplier, `ring_length_bands` (×0.25 to ×4). A mode's T60 is baked T60 × `ring_length` × its band's multiplier (`tunedT60`, used by both the bake loader and the live path). It belongs to the mode, so it acts on every strike. On an edge strike with a band envelope it also scales the envelope's time after a kept onset (decision 20).
   - **Baked:** `applyTuning` multiplies `t60S`, and the engine is built with it, like `ring_length`.
   - **Live (tuning build):** the processor's message thread computes every decay coefficient at the prepared rate (`FastEngine::computeDecay`: decay rate, contact step, shared-oscillator steps, contact response). The coefficients are cached per preset and sent with each tuning message. The audio thread takes them at the next control point of the free phase (`applyDecay`):
     - it re-anchors the state as a strike does without its contact (`rebaseComponents`, then a new segment on the same control grid), so every ringing strike's amplitude is exact at that sample;
     - it swaps the arrays in (no allocation) and recomputes each ringing strike's own decay per block.
     - From there everything decays at the new rates, with no level step; a change during a contact waits for its end.
     - The overall ring length still rebuilds the engine, and a new cymbal gets the band factors baked in.
10. **Energy cascade** (2026-10-17). After hard hits, energy moves from lower one-third-octave bands into higher ones over time, with the cymbal's total energy kept: the bloom and wash of a crash. The idea comes from Python V19's NL redistribution (stage 10 above, lines 407–423 and 788–839: LF/MF/HF band energies, a drive with attack and release, energy-conserving transfers upward, `nl_attack_ms` 100 and `nl_release_ms` 150), which is off in the plugin (live-engine decision 1). It is not a port: it runs continuously, at every control point, on the 22 bands of decision 7 and across all strikes. Values: `cascade_amount` (0–1, 0 = off), `cascade_threshold_db`, `cascade_speed_ms`, `cascade_release_ms`, `cascade_spread`, `cascade_low_band`, `cascade_high_band` (`docs/TUNING.md`, "Energy cascade").
   - **Measure:** after the components are summed, band j's energy is the sum over its ringing modes of |Y A1|² (the shared oscillator and the components' sum at the block's end, before the LF/MF scales).
   - **Threshold:** `cascade_threshold_db` relative to the band's energy after a velocity-1 strike of the BOW articulation at its position, as its contact leaves it (|coupling × H|², with the articulation's calibration, level trim and band gains as it plays now; `computeCascadeRef`).
   - **Activation:** one-pole per band towards 1 above the threshold and 0 below it, with the attack time `cascade_speed_ms` or the release time.
   - **Transfer:** a band in [low, high] gives the fraction f = 1 − exp(−amount × activation × K/sr / speed) of its energy. Targets are the bands up to `cascade_spread` above it, within the highest band and with a ringing mode, weighted 1, 1/2, 1/4, … and normalised. Within a target band each ringing mode gets a share ∝ `exc_norm`.
   - **Source modes:** scaled by √(1 − f) through the shared oscillator: its anchor at the block's end (`Y`) and this block's end amplitude, so every strike in the mode is scaled alike and the block ramps to it. The gains are kept per mode for the segment (`oscG_`), so a strike's re-anchoring (`rebaseComponents`) includes them; a strike inside a block takes the part of the block's change already rendered.
   - **Target modes:** a dedicated component (the cascade component, decaying with each mode's T60: `wash_damp` 1) is raised in each target mode in phase with what it holds, so its energy rises by exactly the mode's share; a mode it does not hold yet takes a phase from the engine's strike-phase sequence (`rng_`). The rise ramps in over the block and enters the component at the next control point. Its interference with what else rings in the mode averages out over a band's modes, as two strikes' do.
   - **Range:** a mode can keep receiving energy while its shared oscillator decays far below 1 (its T60 over a long segment) and while the cascade component's own decay factor does. The amplitude relative to them would then outgrow float. So, while the cascade is on, a mode whose oscillator falls below 1e-3 has that magnitude moved into its components' amplitudes, and the cascade component's decay factor is folded in the same way (`renormOscillators`). What rings does not change.
   - **Pool:** the cascade component is one of the 24. A strike merging it away, or the drop of quiet components, ends it; the next transfer starts a new one. Without a free slot, two settled strikes are merged first (their own decay taken into their amplitudes); if none has settled, nothing moves for that control point.
   - **Neutral:** with amount 0 none of it runs: no measurement, no gains, no random numbers drawn, so every preset plays exactly as before. Both builds have it; the tuning build changes the values live (from the next control point). Silent modes take no energy. `strike()` and `process()` still do not allocate; at maximum settings NOVA RIDE uses about 21 % of a core at 96 kHz (20 % without).
11. **Loud-band damping** (2026-10-17). While a band rings above a threshold, its modes decay faster: decay rate × (1 + amount × how far above, capped). Values: `loud_damp_amount` (0–4, 0 = off), `loud_damp_threshold_db` (as the cascade's: relative to a velocity-1 BOW strike's band energy), `loud_damp_tilt` (−1 to +1). It is new: Python has nothing like it.
   - **How far above:** at every control point, from the cascade's band energies, x = min(dB above the threshold / 20 dB, 1), smoothed with a 20 ms one-pole.
   - **Tilt weight:** w_j = 1 + tilt × (j − 10.5) / 10.5 (bands 0..21), never below 0.
   - **Decay:** each ringing mode of the band gets the per-block gain exp(−ln 1000 / T60 × amount × w_j × x_j × K / sr). T60 is the mode's own, with ring length and per-band ring length. The gain goes through the shared oscillator, as the cascade's source gains do (the same block ramp, segment product and strike re-anchoring), so every strike in the mode is damped alike. That is the mode's decay rate times (1 + amount × w × x); a strike's own `wash_damp` is not part of the extra rate.
   - **With the cascade:** the damping applies first; the cascade's moved fraction is taken of the energy left after it.
   - **Neutral:** amount 0 skips it entirely.
12. **Re-hit damping** (2026-10-17). A new strike first damps what is already ringing, then adds its own energy. Values: `rehit_damp_amount` (0–1, 0 = off), `rehit_damp_time_ms` (1–50 ms), `rehit_damp_weights` (per articulation id, 0–2, default 1). It is new: Python has nothing like it.
   - **Target:** at a strike, every component already ringing (not the new one, nor one still in its contact) gets a gain ramp to s = max(0, 1 − amount × velocity × weight of the struck articulation).
   - **Shape:** a smoothstep over the ramp time, starting when the free phase starts (the end of the contact). The gain is evaluated per component at the control points and interpolated across the block in the component sum (`sumBlock<true>`, used only while some component has a ramp; otherwise the summation is the unchanged `sumBlock<false>`). The shortest ramp is therefore about one control block (2.7–2.9 ms), linear across it.
   - **Ramp end:** the end value goes into the component's amplitudes, and the ramp is dropped.
   - **Strikes:** a strike re-anchors the state with each component's current gain (as rendered) and continues its ramp relative to it. A further strike combines what is left of an earlier ramp with its own target over its own ramp time. Merged components keep the energy-weighted remainder.
   - **Live changes:** a ramp that is running when the amount goes to 0 completes.
   - **Neutral:** amount 0 changes nothing: no ramp is created, and the summation and strikes are as before.

### Articulations and sticks

13. **Every edge is SHOULDER only, and Nova's EDGE plays the bow shoulder at the edge** (2026-10-17; NOVA's EDGE since 2026-11-27: "NOVA RIDE edge v2"). Nova has no edge captures. Its EDGE row played the base preset (no overlay) at position 0.0, a stand-in. That stand-in is gone from the bake. The row now plays `edge`, a copy of `bow_shoulder` (velocity tables, calibration, no onset gains) struck at 0.0, with bow_shoulder's level trim (−7.91 dB). As a separate articulation it is tuned apart from the bow shoulder. This is a deliberate sound change, and the only one: every other row of every preset plays as before. The 602 and Bettis edges are SHOULDER captures already and stay as they are. The EDGE stick box shows SHOULDER, fixed, on every preset.
14. **The 602 and Bettis get SHOULDER versions of their tip articulations, as copies** (2026-10-17). Their bell, bow and center are TIP. Each gets a SHOULDER copy that starts as an exact copy, its level trim included, and is tuned on its own: 602 `bow_shoulder` and `center_shoulder`, Bettis `bell_shoulder` and `bow_shoulder`. Python has no shoulder data for these presets; the copies exist to be tuned by ear.
   - **Sticks.** Their bell and bow rows offer TIP / SHOULDER, as Nova's do. They started on TIP; since 2026-10-31 BELL and BOW start on TIP and BELL2 and BOW2 on SHOULDER, on every preset, Nova included (`docs/UI_SPEC.md` section 8, "Default sticks"). Each preset keeps its own stick choices (`docs/UI_SPEC.md` sections 6, 8 and 9).
   - **NOVA SHOULDER PROFILE.** The tuning button fills such a copy's band gains with Nova's shoulder-minus-tip difference (`docs/TUNING.md`), computed once from the Nova velocity tables by `tools/shoulder_profile.py`.
   - **Bake.** `tools/bake_preset.py` writes the copies (`COPIED_ENTRIES`); a copy named like an existing entry replaces it in place, which is how Nova's EDGE became the copy. The shipped bakes received exactly the re-bake's new entries, checked equal to a re-bake everywhere else, with their sources' trims.

### Per-articulation attack and brightness (tuning)

15. **Attack band gains replace the onset gains' octave bands** (2026-10-17). Every articulation has a gain per one-third-octave band at the strike that fades back to 0 dB with its attack time: gain(t) = 1 + (g − 1) · exp(−t / time). This is exactly how Python's onset band gains work (lines 425–442, 902–913), now with the 22 bands of decision 7 and for every articulation. Values: `attack_band_gains_db` and `attack_time_ms` per articulation (`docs/TUNING.md`, "Attack band gains").
   - **Nova's onset gains are expressed in this form.** The loader takes each of the 22 bands from the octave band (`bow_onset_band_edges_hz`) that contains the band's centre, in dB, and the time from `onset_tau_s` (Python's `bow_onset_tau_ms × 0.001`, line 435, which the whole milliseconds reproduce exactly). Per mode the engine uses the mode's 22-band (`excitationBand`) instead of its octave band (`bow_onset_mode_band`). For Nova they differ for one mode only, mode 0 at 81 Hz (octave band 0, 50–89 Hz, but 22-band 0, whose centre is in octave band 1). All three Nova onset gain sets have the same gain in octave bands 0 and 1. So every mode keeps its gain, |g − 1| < 0.001 still counts as none, and NOVA RIDE renders bit for bit as before (checked).
   - **Gate.** As in Python, a strike with edge fraction 0.9 or more (a bow or bell row blended to the edge) gets none. An articulation whose base position is the edge (0.25 or below) gets its attack gains at any position: Python never had onset gains there, so this changes nothing until they are tuned.
   - **Stored** in the bake with the slot (`slots[].attack_band_gains`) when tuned, else derived from the onset gains. `FastEngine` no longer reads `onset_gains`; `Engine` still does, and refuses a bake with attack data.
   - **Cost.** Per strike, a table lookup per mode, as before.
16. **Brightness vs velocity** (2026-10-17). Per articulation, the spectral tilt of a velocity-0.3 strike relative to a velocity-1.0 one, in dB per octave around 1 kHz (`brightness_db_per_oct`, −6 to +6). It is interpolated in log velocity like the velocity curve (0 at 1.0, within ±24 dB per octave), and multiplies each mode's coupling at the strike by (f / 1 kHz)^(tilt · ln 10 / (20 ln 2)), whatever the coupling path. 1 kHz is unchanged. At 0 it is skipped; otherwise it costs one `exp` per mode per strike. It is stored in the tuning block with the velocity curve. Python has nothing like it. Below velocity 0.3, what the tilt adds beyond its 0.3 value only cuts (decision 26).

### Velocity tables

17. **Nova's bow shoulder plays V4 at every velocity** (2026-10-17). Its velocity table, `nova_vel_participation_shoulder_correct.json`, has the columns V4, V4, V5, V5, V5 at `vel_norms` 0.9905, 0.9905, 1, 1, 1. It played V4 up to velocity 0.9905 and V5 above it, so at MIDI 126 and 127. V5 has about half of V4's modes (531 against 1091 above 0.01). At velocity 1.0 its ring is dominated by 647 Hz and 2044 Hz, and it is 5.6 dB quieter than V4 at 0.98. So the bow shoulder, and the EDGE row copied from it (decision 13), turned bell-like at the top two velocities.
   - **The fix, in the bake only.** In `bow_shoulder`'s `bow_vp`, every V5 column is replaced with V4, for BOW2 and for EDGE. `vel_norms` stay as they are. Below 0.9905 the table gives V4 × v / 0.9905, as before; from 0.9905 on, V4.
   - **Unchanged:**
     - every velocity up to 0.9905;
     - `presets/` (the data file stays as it is);
     - the bell table, the level trims (measured at 0.9) and the NOVA SHOULDER PROFILE (computed at 0.9);
     - the calibration scalar. Python computes it with an edge strike at velocity 1.0 (a.7), so with V5. It is kept so that nothing below 0.9905 changes.
   - **Where.** `tools/bake_preset.py` applies it (`VP_COLUMN_FIXES`), so a re-bake keeps it, and records it in the bake's `notes`. Both builds play the same bake. The tuning build has no copy of the velocity tables.

### Velocity layers (tuning)

18. **The onset shift and the attack gains have SOFT and HARD velocity layers** (2026-10-17; `docs/TUNING.md`, "Velocity layers"). Per articulation and band, the onset delay, onset speed and attack gain each have a value at velocity 0.3 (SOFT) and at 1.0 (HARD). A strike takes each band between them with the weight t = ln v / ln 0.3, clamped to 0..1, as the velocity curve does. Delay and attack gain are interpolated linearly, speed geometrically (`layeredShift`, `layeredAttack`). Python has nothing like it.
   - **On top of the onset data.** As decisions 8 and 15: a band envelope keeps its blend between the captures of the strike's velocity and is read at (t − delay) × speed; an onset ramp peaks at peak time / speed + delay; a bow, bell or center strike at its base position has peak time 0.
   - **Neutral.** Both layers start as the articulation's single values (delay 0, speed 1, the attack gains of the bake). A slot whose layers are equal uses its values exactly as before (`shiftLayers_`, `attackLayers_`), so every preset plays bit for bit as before (checked).
   - **Per strike.** With different layers: 22 delays and speeds and 22 attack gains (one `pow` each) from the two arrays, into fixed arrays; no allocation.
   - **Stored** in the bake with the slot: `slots[].onset_shift.delay_ms_soft`, `speed_soft` and `slots[].attack_band_gains.gains_db_soft` beside the HARD values. Without them a bake entry uses one layer for both.
   - **Peak readout** (tuning build only, `FastEngine::onsetPeaksMs`). At each strike: per mode the time its band envelope peaks after the shift (its band's largest interpolated frame, `startEnvelope`), or its ramp's peak time, else 0; per one-third-octave band the mean weighted by |coupling|². The processor hands it to the Tuning window through atomics. It does not change the sound.

### Stereo (tuning)

19. **Per-band pan and width, and a tunable right-channel high-pass** (2026-10-24; `docs/TUNING.md`, "Stereo"; the high-pass removed by decision 36, 2026-12-08). Python's stereo is fixed: each mode's output gains are its pick vector entries `pick_l`, `pick_r` (random from the seed, lines 205–207), and the right channel alone goes through a 120 Hz high-pass (line 703, f.10). The whole cymbal now has, per preset, a pan (`stereo_pan_bands`, L100 to R100) and a width (`stereo_width_bands`, 0–200 %) per band of decision 7, an overall width (`stereo_width`, 0–200 %), and the high-pass's on/off (`right_highpass`) and frequency (`right_highpass_hz`, 20–300 Hz). At centre, 100 %, on and 120 Hz everything plays bit for bit as before (checked).
   - **Engine-only since 2026-12-08** (decision 36): the TUNING page's STEREO group is gone, and the three values are not in tuning files or sessions; the engine keeps them and everything below unchanged. See "Engine-only stereo values (not on the TUNING page)" after this decision.
   - **The model** (`stereoGains`, `plugin/dsp/Tuning.cpp`; until 2026-12-08 also in `tools/apply_tuning.py`). A mode's baked gains are a level sqrt(L² + R²) and a position atan2(|R|, |L|) / (π/4) − 1 (−1 hard left, +1 hard right; the baked ones lie within ±0.31). Its new position is band pan + position × band width × overall width, clamped to ±1. Its new gains are level × cos and level × sin of (position + 1) × π/4, each with its baked gain's sign. A band at centre and 100 % copies the baked gains unchanged.
   - **The band's mean position is not taken out.** A band's mean baked position is near centre but not at it (mostly within ±0.05, up to ±0.09, and −0.24 for a band with one mode), so a formula with it subtracted could not give the baked gains at centre and 100 %. Here the width scales each mode's whole position, the band's small mean offset with it.
   - **The gains the engine plays** are `BakeData::gainL`, `gainR`: the pick vectors, or a bake's `stereo` block (`gain_l`, `gain_r`, written by `tools/apply_tuning.py` until 2026-12-08; the loader checks each pair keeps its pick entries' level within 1e-9 and their signs). The pick vectors stay as baked and are still regenerated and checked against the seed.
   - **Live changes.** The Tuning window computes the gains on the message thread and sends them with the other values (`TuningMessage::gainL`, `gainR`). `FastEngine::setTuning` copies them, without allocating, into a pending set. At the next free-phase control point the engine moves to them linearly over one control block: per mode a gain step per sample (`kernel<G, true>`, used only in that block; kinks too). The block's end values become the gains. A change during a strike's contact waits for its end; a strike inside a ramp keeps the gains the ramp has reached, and the rest of the change follows. While the cymbal is silent, or before `prepare`, new gains apply at once. The free phase's culling bounds use the larger of the current and the target gains during a ramp.
   - **The high-pass** (removed by decision 36: the plugin has none since 2026-12-08, and its keys are ignored on load; kept here as the record) was the same 2nd-order Butterworth, at the tuned frequency, computed from the host rate. A change of frequency moves its five coefficients linearly over 20 ms. Every point on that line is a stable high-pass with its zeros at DC: both end filters have a = [1, a1, a2] inside the stability triangle, which is convex. On/off crossfades between the filtered and the unfiltered right channel over the same 20 ms; the filter keeps running while it fades out. Outside a ramp, on at a fixed frequency, the filter runs exactly as before.

#### Engine-only stereo values (not on the TUNING page)

Since 2026-12-08 (decision 36) these three values are engine-only. They are unchanged in the engine and at centre and 100 % in every bake:

- **The values:** `stereo_pan_bands` (`CymbalTuning::panBands`: per band of decision 7, the pan point of its modes, −100 L100 to 100 R100, default 0), `stereo_width_bands` (`widthBands`: per band, the spread around it, 0–200 %, default 100) and `stereo_width` (`stereoWidth`: the overall width, 0–200 %, multiplying every band's, default 100).
- **What they do:** `stereoGains` gives every mode a level position by its band (the model above: constant power, signs kept); with SPACED STEREO on, a lane's band width × the overall width is its w, which scales its spacing τ (0 %: mono; 200 %: twice). At centre and 100 % the engine plays the baked gains exactly.
- **Where they live:** `CymbalTuning` (`plugin/dsp/Tuning.h`; their keys `kEngineOnlyCymbalKeys`); `stereoGains`, `spacedStereoHalfAngles` and `applyTuning` (`plugin/dsp/Tuning.cpp`), which recomputes `gainL`, `gainR` when they differ from the bake's; the TUNING page's live path (`shared/cymbal/CymbalInstrument.cpp`: `sameStereo`, `stereoGainsFor`), which SPACED STEREO's switch uses; `FastEngine`'s gain ramp and `outputTargets`; the bake loader's `stereo` block, which needs them in the tuning block.
- **How to set them:** from code, in a `CymbalTuning`, or from a bake's tuning block (the same keys; `parseTuningBlock` checks their ranges). Tuning files and sessions never write them, and on load ignore them (`isEngineOnlyCymbalKey`), keeping the bake's: a file or session from a build with the STEREO rows loads without a message. `tools/apply_tuning.py` ignores a file's, with a note where they are not centre and 100 %, keeps a bake's own in its tuning block, and no longer writes the `stereo` block (its `stereo_gains` is gone).

### Ring length on the band envelope (tuning)

20. **The ring length acts on edge strikes with a band envelope, as a time scale after a kept onset** (2026-10-27; `docs/TUNING.md`, "Ring length"). Such a strike's level follows its recorded NPZ band envelope for its window, not its T60 ("602 and Bettis", decision 1). So `ring_length` and `ring_length_bands` (decision 9) changed only its 20 ms in-frame decay and its ring after the window, and Kris heard no change on SMOKE FLAT RIDE, HAMMERED THIN RIDE, SWISH and RAVEN edge hits. Now they also scale the envelope in time. Python has nothing like it.
    - **Why a time scale.** The first version (PR #41) scaled the envelope's level after each band's peak, peak × (env / peak)^(1/x). Kris compared renders of the options on RAVEN at ring length 0.5 (2026-10-27). The level scaling sounded unnatural: the bloom kept its full length and then collapsed, and the recorded flutter was exaggerated. He chose the time scale as the most natural, so it replaces the level scaling.
    - **Factor.** Per envelope band, x = `ring_length` × the `ring_length_bands` value of the band's onset-shift band (that of its middle mode, decision 8). For the 602, Bettis and Raven that is the band of the same number. Swish's 20 envelope bands take 18 of the 22; bands 4, 10, 19 and 20 act on no envelope.
    - **Time scale** (`ringTime`, in `sumComponents`). With te the envelope time as read before (after the onset shift), the band's envelope is read at te' = te up to the kept onset k, and at te' = k + (te − k) / x after it. So the recording after k (bloom, flutter, decay) runs x times as long, at its own levels. At x = 1, te' = te.
    - **Kept onset** (`edge_ring_keep_ms`, 0–300 ms, default 60 ms). A per-cymbal tuning value (`CymbalTuning::edgeRingKeepMs`), in the Tuning window's CYMBAL group under Ring length, saved in tuning files and stored in the bake's tuning block by `tools/apply_tuning.py` (60 ms, the bake's own, drops out). It acts only where a factor is not 1.
    - **With the onset shift.** The envelope time is (t − delay) × speed as before, then scaled after k. The PEAK readout (decision 18) maps each band's peak back through both.
    - **Window** (`computeEnvRing`), as before. The strike's window is the Window (`edge_band_env_onset_s`, the tuned value) times the largest factor of an envelope band with modes, within 1 and 2. With no factor above 1 it is unchanged.
    - **The in-frame decay** is unchanged. It follows the modes' T60, which the ring length scales as before. `edge_frame_decay_restart` switches it off per cymbal.
    - **At the strike.** The factors and k are taken at the strike and kept with it, like the onset shift. A change of `ring_length_bands` or of the kept onset reaches the envelopes from the next strike; the T60s change at the next control point, as before. A change of `ring_length` rebuilds the engine, as before.
    - **Neutral.** With every factor 1, as in the shipped bakes, nothing is computed and the envelope and window are as before, whatever k is. Every preset plays bit for bit as before (`tools/cymbalis_identity`, in memory: every preset, 44.1 and 96 kHz, 128- and 64-sample blocks, with the bake's tuning and with the cascade and dampings on; with k at 60, 0 and 300 ms).
    - **Cost.** Per strike, one factor per envelope band. Per control block, per envelope strike and band, a multiply and an add. No allocation: the per-band array is allocated with the components.
    - **The held last frame.** Where a velocity's envelope data end before the window, its last frame is held until the window ends, as before ("602 and Bettis", "The NPZ envelopes are shorter than their windows"). Most of those frames are 0. With the time scale the data end at k + (data length − k) × x and the held level is the recording's.
      - Below 1 the data end sooner and the hold lasts longer. At ×0.5 with k = 60 ms: RAVEN's 8.7 s of data end at 4.4 s (window 9.2 s); SMOKE FLAT RIDE's 9 s at 4.5 s (10 s); HAMMERED THIN RIDE's 16.2 s at 8.1 s (20 s); SWISH's 14 s at 7.0 s (20 s).
      - At ×2 they end at 17.3, 17.9, 32.3 and 27.9 s, within the doubled windows (18.4, 20, 40 and 40 s).
      - The frames held are as recorded. RAVEN holds 2–11 bands at every velocity, the loudest −52 to −73 dB below the strike's loudest band peak. SMOKE FLAT RIDE's 0.65 capture holds 9 bands, the loudest at −39 dB. HAMMERED THIN RIDE and SWISH hold one band at one velocity, below −70 dB.

### The edge's voice (tuning)

21. **The edge's long-ringing modes take the bow's pattern** (2026-10-29; `docs/TUNING.md`, "Edge voice from bow"). On the presets with NPZ edge data, an edge strike's per-mode levels are the NPZ velw table, which comes from matching the recorded edge partials to the preset's modes (lines 1043–1061). Those partials are dense and drift, so they land on other modes than the bow's: the edge's onset and band levels are right (Kris), but its tail rings on a different set of modes and sounds like a different cymbal. Of the 20 longest-ringing modes (coupling × √T60) the edge shares with the bow 8 on Bettis (the closest by ear), 3 on Dark Crash 18 (2 since its T60 refit, 2026-10-31), 2 on the 602 and 0 on Swish. Python has nothing like it.
    - **The value.** `edge_voice_from_bow` (0–100 %, per cymbal; not a host parameter). Within each envelope band, each mode's weight α grows with its baked T60 against the band's median (0 at half the median or less, 1 at twice or more, over the modes with `exc_norm` > 0); the long-ringing modes move from the edge's velw pattern to the bow's `exc_norm` pattern by a·α, and the band is scaled back to its velw norm at every NPZ velocity. The short-ringing modes keep the edge's pattern, and the envelopes are untouched, so the crash, the onset and the velocity behaviour stay as recorded.
    - **Per strike.** `FastEngine` keeps its own velw table (the bake's at 0 %) and reads it in `npzCoupling` at the strike. A new value's table is computed off the audio thread and handed over with the other tuning values; it applies from the next strike.
    - **At 100 %**, of the 20 longest-ringing edge modes, the bow's share 14 on the 602 (was 2), 6 on Swish (was 0) and 10 on Konstan (was 2; 3 before its T60 refit). No band has α = 1 for most of its modes (the most is 43 %, the 602's 566–713 Hz band), so no band takes the bow's pattern whole.
    - **Starting values.** Dark Crash 18 (KONSTAN then) starts at 100 %, Kris's choice by ear from renders in the project session (2026-10-29), with EDGE re-trimmed at 100 %; the 602, Bettis, Swish, Raven, Extra Paper Thin, Crash 16 and Crash 18 stay at 0 %. The 602 was tried at 100 % in the build and set back to 0 % by Kris by ear (2026-10-31): he prefers its edge as it was.
    - **Neutral.** At 0 % every preset plays bit for bit as before (`tools/cymbalis_identity`, in memory).
    - **Cost.** None per strike or block: the table replaces the bake's. Per value change, one pass over the velw table on the message thread.

### Hit-to-hit variation (tuning)

22. **Each strike's position and velocity vary a little** (2026-10-31; `docs/TUNING.md`, "Hit variation"). Every strike draws fresh mode phases (Python's `rng`), so the beating of close modes and the attack's texture change from hit to hit, but a mode's level is fixed by the row, the velocity, the stick and the blend knobs. Measured on RAVEN, 8 identical bow tip hits one second apart differ by 0.56 dB in level and 0.07 dB in a typical band: repeated hits sound like copies. On a real cymbal the main cause of the difference is where the stick lands, which changes the balance of the modes, and the engine already models it through the strike position. Kris chose version B of three renders by ear (made in the project session): position ±0.04 and velocity ±3 %, with which the 8 hits differ by 1.2 dB in level and 0.33 dB in a typical band. Python has nothing like it.
    - **The values.** `hit_variation` (on/off), `hit_position_spread` (0–0.15, default 0.04) and `hit_velocity_spread_pct` (0–15 %, default 3), per cymbal, for every articulation and row; not host parameters. Every bake has it on with the defaults since 2026-10-31 (its tuning block, `tools/apply_tuning.py`).
    - **Per strike.** At the top of `FastEngine::strike`, before anything reads them: p′ = p + U(−s, s), mirrored at 0 and 1 (−p′, 2 − p′), and kept on its side of 0.45 (at least 0.45 when p ≥ 0.45, else at most the double below 0.45). 0.45 is where the edge fraction 1 − p/0.5 passes 0.1, the switch between the bow's paths and an edge strike's NPZ coupling, band envelope and onset ramp (table b, mechanism 12; `edge_frac > 0.1`), so no strike changes paths. v′ = v · (1 + U(−d, d)), at most 1. Every later use of the strike's position and velocity takes p′ and v′: the position weights, edge and bell fractions, NPZ coupling and velocity, band envelope, onset ramp and layers, velocity tables and curve, level, contact and stick click. The slot's base position, which only identifies an edge articulation, is unchanged.
    - **Its own random sequence.** A PCG64 of its own, seeded from the bake's strike-phase state and two constants, gives the two numbers (two draws per strike). The strike-phase stream draws what it drew before, and a preset repeats its variation from each load. Presets whose bakes share a strike-phase seed (Nova and Swish, the 602 and Bettis, Raven and Dark Crash 18) share the sequence. No allocation or locking; a change applies from the next strike.
    - **Neutral.** Off, every preset plays bit for bit as before (`tools/cymbalis_identity`, in memory), and each bake with it switched off plays bit for bit as before it was switched on.
    - **Checked in memory** (2026-10-31, at the largest spreads, 0.15 and 15 %): two renders of the same sequence are identical; over 1000 strikes per base position (0, 0.02, 0.3, 0.44, 0.449, 0.45, 0.451, 0.5, 0.7, 0.98, 1) the positions stay in [0, 1], within the spread after the mirror, and on their side of 0.45, and the velocities within the spread and at most 1; a strike at 0.5 never took the envelope path and one at 0.0 always did (1000 each, the five presets with NPZ edge data); with the stick click off, the strike-phase stream stays in step with an engine without the variation, strike after strike, so every varied strike took the NPZ path exactly as the unvaried one.
    - **The ends are one-sided.** At 0 and 1 the mirror only moves a strike inward, so the bell rows (1.0) take in some of the bow's modes and get louder on average. Mean change over 48 strikes against the same strikes without it (velocity 1.0, first 500 ms; Nova 0.9 and 1 s, as its trims): Konstan BELL and BELL_SHOULDER +3.9 dB (single strikes +0.1 to +6.9 dB; its bell is trimmed +26 dB; as Dark Crash 18, with its bell ratios scaled since 2026-11-29, −0.2 dB, per-hit levels within 0.6 dB: "Dark Crash 18"), Nova BELL2 +1.8 dB and BELL +1.0 dB, Raven BELL and BELL_SHOULDER +0.75 dB, Bettis BELL +0.4 dB; every other row 0.3 dB or less (BOW −0.1 to −0.3 dB: a velocity of 1.0 only goes down). The trims are unchanged (Kris to decide).
    - **The stick click.** Its weight follows p′. Where an articulation's click weight is 0 at its position, a varied strike can click quietly: on Swish, BOW2 at BLEND POSITION 2 = 100 % strikes the bow articulation (bow weight 1, edge 0) at 0.0, and at up to 0.04 it clicks with a weight of up to 0.08. The click's noise comes from the strike-phase stream, so from then on that stream runs ahead of where it would be without the variation.
    - **Cost.** Two random numbers and a few comparisons per strike.
23. **An envelope strike's contact plays at its envelope level** (2026-11-27, requested after the owner heard a click in NOVA's edge attack: not on every hit, sometimes hard left, sometimes hard right, more at higher velocities). `FastEngine` only; no data change.
    - **What was wrong.** NOVA RIDE has a per-mode contact (`permode_contact`), so every strike starts with a contact phase (13 samples at 44.1 kHz), and its EDGE is an NPZ envelope strike. During the contact, `renderContactSample()` played the strike's injected coupling with no envelope, at its full level. At the hand-over (`startFreePhase()`) the strike plays `E × band envelope` from the envelope's first frame, which on NOVA's edge is only 0.05–0.4 of the peak, by band and velocity. So each edge hit began with a 0.3 ms burst at full level and then dropped by 8–26 dB in most bands: a step at the hand-over. Its size in each channel follows the strike's random phases and the modes' stereo picks, so it lands left on some hits, right on others, and is small on some.
    - **Why it appeared with NOVA edge v2.** Before #82 NOVA's EDGE was a copy of BOW2, not an envelope strike. Of the other edge presets only SWISH has a contact phase, and its step was small; RAVEN, STINE, HAMMERED THIN, EXTRA PAPER THIN, KONSTAN and CRASH 16" have none.
    - **The fix.** An NPZ envelope strike with a contact phase injects its contact scaled per mode by the level its free phase starts at, at the end of its contact: its band envelope there (through the onset shift and the ring length, as `sumComponents` reads it), times the in-frame decay (as `restartFrames` sets it; 1 on NOVA, whose restart is off) and the onset gain (`contactAtEnvelope()`, called from `strike()`). Its own coupling `B` stays unscaled, so `E` at the hand-over, the envelope, `emax` and the ring after the window are as before. The hi-hat's strikes take another path (no contact) and are unchanged. A departure from f.4 for these strikes: their contact now carries their own envelope, where every other strike's contact plays without its own factors.
    - **Figures** (`tools/cymbalis_edgeclick` and `tools/cymbalis_identity/run.sh --edge-click`: 36 EDGE hits at 0.35, 0.5, 0.65, 0.8, 0.9 and 1.0 in turn, 3 s apart, HIT VARIATION as baked, 44.1 kHz, 128-sample blocks). Each channel's largest second difference over the hand-over and the 2 samples either side, against its median over the next 2 ms, median / 90th percentile / max of the hits, left and right:

      | | Median | 90 % | Max |
      |---|---|---|---|
      | NOVA RIDE EDGE, before | 10.7 / 11.7× | 43.4 / 25.0× | 56.5 / 63.7× |
      | NOVA RIDE EDGE, after | 2.1 / 1.9× | 3.5 / 3.1× | 4.9 / 3.9× |
      | SWISH EDGE, before | 2.7 / 2.6× | 4.7 / 4.5× | 6.0 / 7.4× |
      | SWISH EDGE, after | 2.3 / 2.5× | 4.0 / 4.3× | 6.0 / 5.5× |

      For comparison, the project session measured NOVA's BOW (no envelope) at 1.9×, 3.5× and 5.2×, and RAVEN's EDGE (no contact phase) at 3.0×, 6.4× and 11×. The check fails NOVA above 4×, 8× or 15×, and SWISH above its figures before the fix.
    - **Everything after the contact is as before.** The left channel is bit for bit from the hand-over on (the only samples that differ are the 13 contact samples of each hit). The right channel differs after it only through its 120 Hz high-pass, whose memory carries the quieter burst for a few milliseconds: over 2 ms – 1 s after each strike the difference is −59.6 dB re the hit at the median and −48.0 dB at worst on NOVA (−67.4 and −58.1 on SWISH); after 50 ms, 3 samples of the 36 hits differ, by at most 2e-9. NOVA's EDGE levels (RMS of 0.05–0.55 s after a lone strike, as approved in #82) are unchanged to 0.001 dB at 0.35, 0.65, 0.8, 0.95 and 1.0.
    - **The peak.** Where the burst was the hit's peak (at samples 9–12, inside the contact), the hit loses it: on NOVA by 0.4, 4.3, 3.3, 0.9 and 0.9 dB on average at 0.35, 0.5, 0.65, 0.8 and 0.9, by up to 7.8 dB. At 1.0 the peak is the envelope's own, about 30 ms in, and is unchanged on every hit.
    - **What stays bit for bit** (`run.sh --edge-click`, in memory, HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64): every preset without a contact phase (lone strikes on every row at 0.3, 0.6, 0.9 and 1.0, and the identity sequence, EDGE included); on NOVA RIDE and SWISH every strike that is not an envelope strike (the rows at or above position 0.45: lone strikes and the identity sequence); the hi-hat with its pedal.
    - **Cost.** One pass over the modes per envelope strike with a contact, at the strike (an envelope value per band, a multiply per mode; on SWISH, whose frame restart is on, an exp per mode). In dense playing (`run.sh --time`, both engines in one process, 44.1 kHz, Linux) a block with one strike costs 6–11 µs more at the median on NOVA and SWISH (NOVA 767 → 774 µs at 128 samples); the worst blocks move within the runs' noise, and the presets without a contact phase and the hi-hat not at all.
24. **An envelope strike keeps its ring when another strike follows** (2026-11-27, requested after the owner heard NOVA's EDGE followed by BOW and BELL, slow and fast, in the project session's renders). `FastEngine` only; no data change.
    - **What was wrong.** On every preset with NPZ edge data an EDGE strike is an envelope strike: it plays `E × band envelope × in-frame decay × onset gain` (`sumBlock`), and its `B·D` is only the ring it plays after its window (`edge_band_env_onset_s`, 15.5 s on NOVA). But the shared state `rebaseComponents()` builds at every new strike summed every component's `B·D`, envelope strikes included. At every strike that followed an envelope strike still in its window, two things went wrong:
      - **The skip test dropped modes the edge was still playing.** `startFreePhase()` drops a mode in every component when the state is below the skip threshold there. For an envelope strike the state held its decayed `B·D`, not what it plays, so modes that had decayed in `B·D` but were still held up by the captured envelope were dropped for good. `dropQuietModes()` already counted an envelope strike's `E × emax`.
      - **The contact phase played the wrong level.** It outputs the state, so for the new strike's contact every envelope strike played its `B·D` instead of `E × envelope`, then snapped back: a dip at every hit, repeated in fast playing.
    - **The fix.**
      - **The state holds what an envelope strike plays.** In `rebaseComponents()` an envelope strike's share is `E` (turned to the strike's sample, as before) times its level there, as `sumBlock` renders it: `x0 = em0 · f0 · (1 + gm1 · env0)` at the control block's start and `x1 = em1 · f1 · (1 + gm1 · env1)` at its end, linear between them as the kernel interpolates (`x1` at a control point; with no block since the free phase started at that sample, the envelope there). Its own `B`, `E`, `D` and its ring after the window are untouched. The contact phase then plays it at its level, stepped as the rest of the state is, with no dip.
      - **The skip test keeps what an envelope strike can still give.** A mode is dropped only if the state is below the threshold there and, for every envelope strike that has had a free start of its own (not the new strikes), `|B|² + |E|² · emax²` is below it too, as `dropQuietModes()` counts it. The new strikes are left out of that test, so a single strike drops exactly the modes it did.
      - **Scope:** NPZ edge envelope strikes only. The hi-hat's strikes are envelope strikes too, but they have no contact phase and their `B` is their level for the skip test; they are unchanged.
    - **A departure from f.4 for envelope strikes.** The contact phase still plays every other strike without its own factors (onset gains, ramp, `wash_damp`), as Python does. An envelope strike now keeps its level through a contact: its band envelope, in-frame decay and onset gain at the strike, held for the contact's samples.
    - **Figures** (`tools/cymbalis_edgering`, and `tools/cymbalis_identity/run.sh --edge-ring` for main's engine; 48 kHz, 128-sample blocks). EDGE at 0.8 alone, against EDGE at 0.8 then a BOW at velocity 1e-6 0.8 s later. The second strike adds nothing, so the edge's ring should not change. The edge's level change 0.05–2 s after it, dB, before → after:

      | Preset | 0–300 Hz | 300–700 | 700–1.5k | 1.5–3k | 3–6k | 6–12k | 12–22k | Difference over the 4 ms after the strike, re the edge alone |
      |---|---|---|---|---|---|---|---|---|
      | NOVA RIDE | +0.2 → +0.3 | **−8.1 → −0.0** | −2.1 → −0.2 | −1.8 → −0.6 | −4.5 → −0.8 | −3.1 → −0.1 | −4.6 → −0.1 | −2.7 → −35.0 dB |
      | STINE FLAT RIDE | +1.0 → +1.0 | +1.4 → +1.4 | +2.0 → +2.0 | +1.3 → +1.5 | +0.8 → +0.8 | −0.0 → −0.0 | −1.2 → +0.0 | −17.5 → −35.5 dB |
      | HAMMERED THIN RIDE | +0.6 → +1.3 | +1.8 → +1.8 | +2.3 → +2.3 | +1.8 → +1.8 | +1.1 → +1.1 | +0.0 → +0.0 | +0.1 → +0.1 | −33.1 → −33.1 dB |
      | SWISH | −1.1 → +1.1 | +0.3 → +1.7 | +0.9 → +1.9 | +1.1 → +1.5 | +0.6 → +1.3 | −0.2 → +0.0 | −8.5 → +1.4 | −8.4 → −33.5 dB |
      | RAVEN | +1.1 → +1.1 | +1.6 → +1.6 | +1.9 → +2.0 | +1.2 → +1.5 | +1.2 → +1.2 | −0.1 → +0.0 | −0.0 → +1.5 | −16.8 → −32.6 dB |
      | EXTRA PAPER THIN 24" | −0.3 → +1.1 | +1.3 → +1.3 | +2.0 → +2.0 | +1.5 → +1.5 | +1.1 → +1.1 | +0.0 → +0.0 | −1.2 → +0.1 | −18.3 → −34.1 dB |
      | KONSTAN CRASH 18" | +1.0 → +1.0 | +1.6 → +1.6 | +1.9 → +2.0 | +1.5 → +1.5 | +0.7 → +0.7 | +0.0 → +0.0 | −0.9 → +0.0 | −29.9 → −36.4 dB |
      | CRASH 16" | +1.0 → +1.0 | +1.4 → +1.6 | +2.0 → +2.0 | +1.6 → +1.6 | +0.7 → +0.7 | −0.0 → +0.0 | −0.4 → +0.0 | −20.6 → −35.4 dB |

      A BELL (STINE: CENTER) second strike gives the same figures within 0.2 dB; so does a second strike 1 ms off the control grid (−32.5 to −36.4 dB). The rises on every preset but NOVA are not the edge: they are the LF/MF scales below, and they are there with BOW first as well (STINE +0.7, +1.1, +1.7, +1.5, +1.1, 0, 0). NOVA's −0.6 and −0.8 dB at 1.5–6 kHz after the fix are its MF scale, which suppresses (`mf_max_scale` 1.0): with LF and MF off, its edge ring changes by 0.1 dB at most.
    - **The rise at any second strike** (reported 2026-11-27, not changed). On every preset but NOVA, any new strike, even at velocity 1e-6, raises the ringing already sounding by 1–2.3 dB below 6 kHz. The cause is decision 6: a strike's own contribution to the LF and MF accumulators enters their scale only at the next strike, and the scales are cymbal-wide. A strike at 1e-6 adds nothing itself, but it lets the strike before it into the scale, which then boosts (`lf_max_scale` 1.7, `mf_max_scale` 1.4 on STINE, HAMMERED THIN, SWISH, RAVEN, EXTRA PAPER THIN, KONSTAN and CRASH 16") the whole cymbal, the earlier strikes' ring included, over the 20 ms smoothing. With `lf_sens_depth` and `mf_sens_depth` at 0 the rise is 0.0 dB in every band (and the 4 ms difference −97 dB on STINE). On SWISH and RAVEN the MF boost also reaches 12–22 kHz (+1.4 and +1.5 dB with EDGE first), presumably through the energy cascade. Whether a near-silent strike should release the earlier strike's contribution is the owner's call: the alternatives are to count each strike in the scale from its own strike, or to weigh the release by the new strike's velocity.
    - **The check holds the LF and MF scales** (since 2026-12-12, 20" 13" 9" PRIMAL STACK; "PRIMAL STACK" below, Checks 8). `tools/cymbalis_edgering` plays every bake with `lf_sens_depth` and `mf_sens_depth` 0, as it holds the wander scale (decision 29), and judges a band only above the silence floor, 140 dB below the louder of the two slots' full hits ("One silence rule: 140 dB below a full hit"); a band under it, the edge alone over the stretch's first 0.1 s, is printed in parentheses and not judged. The figures above are from before; with the scales held every judged band of the presets before PRIMAL STACK changes by 0.2 dB at most and the 4 ms difference is −38 to −101 dB.
    - **What stays bit for bit** (`run.sh --edge-ring`, in memory, HIT VARIATION off and on, 44.1 kHz / 128 and 96 kHz / 64): lone strikes on every row of every preset at 0.3, 0.6, 0.9 and 1.0; the identity sequence with only the rows at or above position 0.45, where no strike is an envelope strike; EDGE at 0.8, then BOW once its window has ended; the hi-hat's identity sequence and the --dense pattern with its pedal. The plain identity sequences (`run.sh`) differ on the eight edge presets, as they play EDGE among the other rows; the hi-hat's stay bit for bit.
    - **Cost.** At a strike, a pass over the modes per envelope strike still in its window at the rebase, and the skip test reads those strikes' `B`, `E` and `emax` for the modes the state alone would drop. In dense playing (`run.sh --time`, both engines in one process, 44.1 kHz, 128- and 64-sample blocks, Linux) a block with one strike costs 4–16 µs more at the median (1–5 %; NOVA 812 → 823 µs at 128 samples), a flam 6–37 µs; the worst blocks move within the runs' noise either way, the blocks without a strike and the hi-hat not at all.

25. **A slot may carry its own envelope data** (2026-11-28, approved by ear from the project session's test bake: "NOVA RIDE bow shoulder v2" below). `slots[].envelope_npz` holds what the top-level `edge_npz` holds (velocities, velw, envelopes, band index, RMS correction, window `onset_s`, level law), read by the same reader (`readEdgeNpz`), plus its own `remap_exponent`, `frame_decay_restart` and `source`. Nothing is shared with `edge_npz`, and nothing is read from it; the peak-time table (`shared.pk_t_edge_*`) stays the edge's.
    - **Which data a strike uses** (`FastEngine::strike`): with an edge fraction above 0.1 (position below 0.45), the edge's, as before, on every slot (BOW2 with BLEND POSITION 2 towards the edge still becomes the edge); otherwise, if the struck slot has `envelope_npz`, that block; otherwise the bow/bell path. A round-robin row's entry with its own block (PRIMAL STACK's `TIP`) uses its block at any position (decision 42).
    - **Using the block** is exactly an edge NPZ strike with the block in `edge_npz`'s place: the coupling (`npzCoupling`, its velw, normalisation and remap exponent), the level (`npzLevel`, its level law), the second set of strike phases (own modes from `rng_`, added modes from `addRng_`), the band envelope (`startEnvelope`, its envelopes and RMS correction, its window, its frame-decay restart), no onset ramp, the contact at its envelope level (decision 23) and the ring kept when another strike follows (decision 24). Each strike records the block it follows (`Component::npz`), which `envelopeAt`, `restartFrames` and `contactAtEnvelope` read.
    - **What stays the strike's own** (position, slot, articulation), as for any strike there: the slot's calibration, level trim and velocity curve; the excitation and attack band gains; the brightness tilt; the stick click (BOW2 at 0.5: the bow weight); the wander scales (edge fraction about 0: none added); the velocity-dependent decay; and the ring length, per-band ring lengths and kept onset (`edge_ring_keep_ms`), which act on its envelope as on the edge's.
    - **The edge-only Tuning values act on the edge's data only:** EDGE ONSET ENVELOPE, `edge_band_env_onset_s`, `edge_velocity_remap_exponent`, `edge_frame_decay_restart` and EDGE VOICE FROM BOW (`docs/TUNING.md`). A round-robin row's entry is the exception: they act on its block as they did when it was a part's `edge_npz` (decision 42, E).
    - **A level per velocity** (since 2026-11-28, NOVA's bow shoulder revision 3): a slot's block may carry `level_db_by_velocity` (`velocities` rising strictly within 0–1, `db` the same length, each within ±24 dB; the loader refuses anything else and names it, `level table 11 points`). For a strike that uses the slot's block, `npzLevel` is multiplied by 10^(db / 20) right after the level law sets it, db read at the same velocity, linear between neighbouring points, the first value below the first point and the last at or above the last. Edge strikes never read it; the bow/bell path and bakes without it are unchanged. One multiply per such strike, read at load. A velocity curve on the slot's articulation applies on top of it.
    - **A limit:** `FastEngine` lays its modes out by envelope band and its control blocks on the 20 ms frame grid from `edge_npz`, so a slot's block needs the bake's `edge_npz` and must share its `band_index` (as written; PITCH then moves both alike, decision 42) and `frame_decay_period_s` (the loader refuses it otherwise). NOVA's does.
    - **Real time:** read at load like `edge_npz`; at a strike nothing is allocated or locked.
26. **Below velocity 0.3, brightness only cuts** (2026-11-29, chosen by ear from the project session's renders of three versions, "C"; `docs/TUNING.md`, "Brightness vs velocity"). Decision 16's tilt is t(v) = B · ln v / ln 0.3 dB per octave around 1 kHz, within ±24, with B the articulation's `brightness_db_per_oct`, applied as a gain of t · L_i dB per mode, L_i = log2(f_i / 1 kHz). Below 0.3 it kept steepening, and with a negative B the modes far below 1 kHz gained more than the softer strike lost. The edge ring check (`tools/cymbalis_edgering`) found it on the tuned DARK CRASH 18" bake (DustyHammers/Cymbalis#90): its BELL (B = −3.95) at 0.008 came out 19.9 dB above a full hit, its centroid near 21 Hz, the bell's lowest modes (17–60 Hz) taking almost all the energy; in the plugin a very soft note sounded like the stick click over an inaudible sub-bass thump. No bake on `main` had brightness then; the TUNING page played it.
    - **The rule:** at v ≥ 0.3, unchanged: g_i = t(v) · L_i. Below 0.3: g_i = t(0.3) · L_i + min(0, (t(v) − t(0.3)) · L_i). The tilt up to its 0.3 value applies as before; whatever it adds beyond that may only lower a mode. With a negative B only the modes above 1 kHz are cut further, so softer hits keep getting darker and quieter and the bell stays audible (DARK CRASH 18" BELL at 0.008: −43.6 dB, centroid 245 Hz; the figures are in `docs/TUNING.md`). With a positive B the extra cuts the modes below 1 kHz.
    - **Where:** `brightnessGainLn` (`plugin/dsp/Tuning.cpp`, next to `brightnessTiltDb`, which is unchanged), which both of `FastEngine`'s strike paths use (the strike coupling and `strikeHiHat`); the TUNING page plays through the same engine. BRIGHTNESS keeps its range and meaning; no parameter, tuning-file key, saved state or Tuning window value changed, and tuning files need not be saved again.
    - **Turned down:** "A", the tilt keeps steepening and the strike is scaled back to the 0.3 tilt's energy (soft hits turned into a noise blip); "B", the tilt held at its 0.3 value below 0.3 (soft hits stopped getting darker).
    - **Checked:** `tools/cymbalis_brightness` (CI, every build): brightness −6 to +6 in steps of 0.5, velocities 1e−4 to 1.0, the 22 band centres and 2000 frequencies from 16 Hz to 20 kHz; below 0.3 no mode is above its gain at the 0.3 tilt, nor rises as the velocity falls; at 0.3 and above the gain is the old law's, bit for bit. Every preset on `main` plays bit for bit (none has brightness), and so does every strike at 0.3 and above on any bake; a strike played at 0.3 with HIT VARIATION on can land just below 0.3 and then takes the rule.
    - **Real time:** t(0.3) is computed per strike, as t(v) is; one `min` per mode in the loop that fills the exponent array; nothing allocated.
27. **Doublets** (2026-12-01; the data chosen by ear by the owner from the project session's test bakes, 2026-11-30; `docs/TUNING.md`, "DOUBLETS"). A real cymbal's modes come in near-degenerate pairs a few Hz apart that beat slowly. The preset builder merges partials within ±0.25 % into one mode, so the banks have no such pairs, and the bows and bells of STINE FLAT RIDE, HAMMERED THIN RIDE and EXTRA PAPER THIN 24" barely move above about 1.3 kHz (0.1–0.3 dB of band movement against 0.6–1.5 dB in the captures). Their doublet data (`docs/BASELINE_MANIFEST.md`, "Doublet data": 63, 85 and 100 twins, measured from the bow captures and fitted to the captures' band movement) gives some of their modes a twin partner; DOUBLETS (`doublets_pct`, per articulation, 0–200 %, default 0 %) plays it.
    - **The data** is a top-level `doublets` block in the bake (`tools/add_doublets_data.py`, `docs/BUILDS.md`): per twin its parent mode (`parent_index`, the bake's mode order), `split_hz` (the beat rate; the sign says above or below the parent) and `ratio` (its amplitude against the parent, in (0, 1]); one twin per parent. The loader (`readDoublets`, `plugin/dsp/Bake.cpp`) checks it as the tool does and refuses it on the hi-hat. It adds 3.7–4.9 kB to each of the three bakes' JSON and 1.4–1.8 kB to their packed form; no saved state changes.
    - **What a twin is:** a second lane for its parent at f + split. Everything else is the parent's: T60, drift, wander, stereo picks and gains, excitation weights, velocity curves, peak times, sigmoids, bands (so band gains, attack gains, brightness, ring length per band, the dampings and the cascade treat it as its parent), contact and envelope rows. `bakeWithTwins()` derives that bake: every per-mode array, row and curve grows by one copy of its parent's value per twin, its frequency included, the twins after all of the bake's modes (`numBaseModes`), so the bake's modes keep their lanes, order, sums and SIMD groups. Only the oscillator runs at the twin's own frequency, `oscFreqHz()` (parent + split): `FastEngine`'s per-mode rotation and decay, and `applyTuning`'s mode step.
    - **The energy split:** at a strike on an articulation with DOUBLETS k, each twin's r_k = min(r · k / 100, 1); its parent gets 1/√(1+r_k²) and the twin r_k/√(1+r_k²) of the coupling the parent alone would get, at the twin's own phase: in the strike's coupling (bow and bell excitation, an edge's NPZ velw, a slot's own envelope data, with their brightness and band gains), in the contact phase and in the band envelope's sums, which run over the bake's modes and give each twin its parent's band. The pair keeps the parent's energy, so a strike's level is unchanged (within 0.1 dB, checked below) and only its movement grows. The energy cascade splits each parent's weight the same way, as energy shares (parent 1/(1+r_k²), twin r_k²/(1+r_k²)). **The cascade's split follows the latest strike's value:** the cascade moves the whole cymbal's band energy, not a strike's, so it keeps one set of weights; each strike sets them from its articulation's k (`setCascadeTwins`), and they hold until the next strike. After a strike on an articulation at another value, the energy the cascade moves into a pair goes to parent and twin by that strike's k, for every strike still sounding. At k = 0 a twin gets nothing, and its parent exactly what it gets without doublets.
    - **The twins' phases** come from a stream of their own (`twinRng_`), never from `rng_` or `addRng_`, so the bake's modes and the added modes draw exactly what they draw without doublets. Every strike draws one phase per twin, in rising twin frequency, at every k (the NPZ second set too): the order and the stream's seed are those of the project session's test bakes, where the twins were added modes with their phases from the added-modes stream, so twins built at 100 % play those bakes' strikes (band movement within 0.37 dB of the data's `doublets_db`, below). On a bake with added modes (NOVA RIDE, which has no doublet data) the stream would be seeded apart from `addRng_`.
    - **0 % is main, by construction:** while every articulation of the preset is at 0 %, the plugin builds the cymbal from the bake itself, with no twin lanes: the engine, its data and its cost are main's. The first value above 0 builds it from the twin bake (built once at load, `Preset::twinBake`), and the last back at 0 from the bake again, through the ring length's rebuild path (`loaderTick`, `prepareToPlay`; a 30 ms fade); the TUNING page's tables for the audio thread go only to a cymbal built from the same bake (`TuningMessage::twins`). Tuning files and sessions carry `doublets_pct` only where it is above 0 or differs from the bake's (a missing key loads as 0 %), so one saved at 0 % stays loadable by a build from before DOUBLETS, which refuses the key. With twin lanes built, a strike at 0 % plays exactly what it plays without them (bit for bit, checked below), so the articulations left at 0 % sound as before.
    - **Cost:** 7.0 % more lanes on STINE FLAT RIDE (963 for 900; since 2026-12-05, with its doublet data version 2, 59 % more, 1,431 for 900, and its bow at 100 % in the bake: "Stine Flat Ride", "Bow update"), 10.9 % on HAMMERED THIN RIDE (865 for 780), 11.1 % on EXTRA PAPER THIN 24" (1000 for 900). With DOUBLETS at 100 % on every articulation, `cymbalis_bench` (10 strikes a second) costs 8–16 % more CPU than at 0 % (STINE 15.7 % at 44.1 kHz, 10.2 % at 96; HAMMERED 7.8 %, 8.6 %; PAPER THIN 15.4 %, 13.1 %), and the engine stays 16–18× faster than real time at 44.1 kHz and 9–11× at 96. More than the lane count, probably because the twins sit on strong, long-ringing modes, which the skip test seldom drops while many of the bake's modes are skipped. At 0 % every preset costs what it costs on `main` (within the bench's noise, ±6 %, either way). Per strike, one square root per twin and one phase draw per twin; nothing allocated on the audio thread (the lanes, factors and weights are sized when the engine is built).
    - **Checked** (in memory; no render leaves the session): every preset at 0 % bit for bit with `main` (`cymbalis_identity` at 44.1 and 96 kHz, 128- and 64-sample blocks, cascade and dampings on); the three bakes differ from `main`'s only by the block; twins built with every value at 0 %, and with BOW at 100 % on a pattern without BOW, bit for bit with the bake played without twins; band movement of a lone BOW 1.0 strike, bands 713 Hz–7.2 kHz, against the data's `now_db` at 0 % (within 0.11 dB) and `doublets_db` at 100 % (within 0.37 dB); the level at 100 % within 0.052 dB of 0 % over 0.5–5 s and 0.091 dB over the first 300 ms; the beat of the five twins with the largest ratio and a split of at least 1 Hz (13 of 15 within 10 % of their split in the band of the parent ± (|split|/2 + 3) Hz; the two others share that band with another twin, and in a band around the pair alone all 15 are within 10 %); at 200 % the movement rises and no ratio passes 1; `cymbalis_bench --doublets 100`.

### ZERO START and MERGE FADE (tests, pending the owner's decision)

Not a decision: a test switch (2026-12-01; `docs/TUNING.md`, "Zero start (test)"), off by default, for the owner to compare by ear in one instance. If it is adopted, zero start becomes how every strike works, the switch goes and this becomes a live-engine decision; otherwise the branch is closed.

- **What it does:** every strike draws its phases as before (`rng_`, `addRng_`, the NPZ second set), then `zeroStartPhases()` moves each mode's phase to where its output at the strike's sample is zero, on the side of the drawn phase's sine. A strike's coupling c reaches the output at its first sample as Re(c u) per mode, u = exp(i W) times real factors (W the mode's wander phase there, 0 without wander; in the contact phase also the LF/MF gain and the picks; in a free start the ramp, onset gains, band envelope, LF/MF gain, re-hit damping and picks). So c = m s (sin W, cos W), m the coupling's magnitude as now and s = ±1 from the drawn sine. With W = 0 (every preset but NOVA RIDE) c is purely imaginary and the mode's output at the strike sample is exactly 0.
- **Where:** `strike()` after the phases are drawn and `cymbalWideAtStrike()` has brought W to the strike, before the coupling (the bow and bell strike, the NPZ edge, a slot's own envelope data, the contact phase that spreads the coupling), and `strikeHiHat()` (FOOT and SPLASH too). Modes already ringing are untouched, and so is the energy cascade: it adds energy at a random phase only into a mode it has not fed yet, and that energy enters a control block's end amplitude, ramping in from zero across the block, so it never jumps.
- **Off** is the engine as before, bit for bit (`tools/cymbalis_identity`: every preset, 44.1 and 96 kHz, 128- and 64-sample blocks, cascade and dampings on). On, a strike costs one sin and cos per mode more; `cymbalis_bench` shows no change (every preset within ±5 %, either way, at 44.1 and 96 kHz). With it on, each strike's own output at its first sample is exactly 0 on every preset but NOVA RIDE, where it holds to rounding (2,000 random overlapping strikes per articulation, in memory).

- **The envelope merge (found while measuring ZERO START):** a strike that follows an NPZ band envelope (every preset's EDGE; NOVA RIDE's BOW2) keeps `envOn` while it rings (its window is its whole capture), so it never counts as settled. Once the pool is full (24), `allocateComponent()` finds no settled pair, merges the two oldest and drops what is left of their envelopes (`mergeComponents(…, dropEnvelopes = true)`), and their output switches at once from envelope-scaled to plain at the new strike's sample. On STINE EDGE soft hits (0.03–0.30, 0.3–0.6 s apart, brightness −4) the strike event alone (its coupling at 0, against no strike) moved the ring by up to 37.8× the typical movement, every strike over 5× a merge; heard as clicks on the hit every so often in steady edge playing.
- **MERGE FADE (a test switch, `merge_fade`, off by default):** such a merge still happens at the strike, exactly as before, but for the control block that starts there (the first block of the new grid: at the strike, or at the end of the contact on presets with one) the two strikes as they were play into the block's start and the merged component into its end, so the kernel's own interpolation moves their level linearly from one to the other. The pair waits in two spare slots after the pool's 24 (`kFadeSpares`), which the pool never chooses (free slot, merges, oldest, the cascade's component); they take part in everything a component does until the block (rebase, free start, re-hit damping) but not in what keeps modes alive (`dropQuietModes`, the free start's envelope check), where the merged component stands for them, and are released after it. `sumBlock<Rho, true>` weights them only in that block, so other blocks cost nothing more. A strike before or during the fade ends it as before (`cancelFade`). Merges of settled strikes, the "reuse the oldest" path and the hi-hat's pool are unchanged. Off is the engine as before, bit for bit.
- **With DOUBLETS** (merged first, live-engine decision 27; STINE FLAT RIDE, HAMMERED THIN RIDE, EXTRA PAPER THIN 24"): both switches cover the twin lanes with no code of their own. A twin's strike phase is drawn from `twinRng_` (into `scratchPhase_`, then `phaseSin_` and `phaseCos_`) before `zeroStartPhases()` runs, and that loop takes every lane, so each twin starts where its output is zero, its polarity the side of its own drawn phase's sine; `twinRng_`, `rng_` and `addRng_` draw exactly what they draw without the switch. MERGE FADE fades whole components and its spare slots are whole copies, so a twin lane fades with its component in the same block. Checked (2026-12-02, scratch harnesses, in memory): with both switches off, bit for bit with `main` at DOUBLETS 0 % on every preset and at 100 % on the three (`tools/cymbalis_identity`'s checker on the twin bake); with ZERO START on and DOUBLETS at 100 %, each strike's own first sample is exactly 0 in all 30,000 strikes (2,000 per articulation), twins included, with the skip threshold as baked and with none; the jump at the strike on, worst 4.6–6.2× on every articulation but STINE EDGE (13.3×, the envelope merge, 14.7× at 0 %); the level within 0.5 dB of off in the first 5 ms and 0.04 dB over 0.5–3 s; MERGE FADE at 100 % (EDGE steady and fast on the three, STINE's soft hits at −4 dB/oct and `ride40`, 40 edge hits at 0.25 s, which fills the pool): the left channel bit for bit outside the fade blocks and the components exactly off's after each fade, and the merging strikes' step down from up to 40.2× to 1.9× (STINE soft hits) and from 1.4× to 0.4× (`ride40`).

### FIXED PHASES (a test, on by default since 2026-12-08)

A test switch (2026-12-06, from the project session's stereo study; `docs/TUNING.md`, "Fixed phases (test)"), off by default at first, for the owner to compare by ear, as ZERO START. Since 2026-12-08 it is on by default and the switch stays, so off plays the old behaviour (live-engine decision 36). The coherent-stereo options of the same study (one sign per mode on both sides) were not taken: the left and right picks are unchanged.

- **Why:** each strike draws a fresh random phase per mode (`rng_`, `addRng_`, `twinRng_`). A mode's left and right picks have independent random signs (opposite on about half the modes), so two close tones on opposite sides add up differently on every hit and their image moves from hit to hit (20" THIN FLAT RIDE's edge worst).
- **The table:** built with the engine for a bake (`FastEngine`'s constructor, so again whenever the plugin builds a cymbal, the DOUBLETS rebuild included): one phase θ per lane, uniform over the bake's phase range, the bake's modes first, in their order, then the twin lanes, each with one of its own, so building the twins leaves the bake modes' θ as they are (checked: identical on the three presets with doublet data). From a stream of its own: two outputs of a copy of the render stream (the preset's strike-phase seed) mixed with constants of its own, as HIT VARIATION's stream is, so no stream a strike draws from is touched; every preset has its own table and it is the same every time it loads. Kept as cos θ and sin θ (`fixCos_`, `fixSin_`, one pair per lane: per instrument, no shared state).
- **The rule** (`fixedStartPhases()`): a strike's coupling c reaches the output at its first sample as Re(c u) per mode, u = exp(i W) times real factors ("ZERO START and MERGE FADE" above). After the strike's phases are drawn (they still are, so every stream draws as with the switch off), each lane's phase is replaced by θ − W: the mode's output at the strike's sample is then at phase θ whatever its wander phase W there (exactly θ where W = 0). With ZERO START also on, ZERO START's zero-output phase instead, c ∝ s (sin W, cos W) with s the sign of sin θ, so the polarity is fixed too. The magnitudes are as before. The step takes ZERO START's place (`zeroStartPhases()` runs only with FIXED PHASES off), one sin and cos of W per lane.
- **Where:** ZERO START's two sites. `strike()`, after the phases (and an NPZ strike's second set, and the twins' phases) are drawn and `cymbalWideAtStrike()` has brought W to the strike, before the coupling: the bow and bell strike, the NPZ edge, a slot's own envelope data (NOVA's BOW2), an entry's own modes (decision 35: the coupling loop takes each listed lane with its phase), the contact phase (which spreads that coupling) and the twins. `strikeHiHat()`, FOOT and SPLASH included. `setTuning()` sets the flag; it acts from the next strike, and strikes already ringing are untouched.
- **Not covered, on purpose:** the energy cascade's phase for a mode it brings in (`bandBlock`'s draws from `rng_`, `addRng_` and `twinRng_`): not a strike, and that energy ramps in over a control block. The stick click and the noise layer are noise, not modes.
- **Off is off.** Audit: with the switch off nothing reads the table; the strike path gains one test of the flag before ZERO START's; the table's draw takes a copy of the render stream, so `rng_`, `addRng_`, `twinRng_`, the HIT VARIATION stream and the chain's and noise layer's streams start and draw as before. Checked (in memory, 2026-12-07): `tools/cymbalis_identity/run.sh` against `main` (`6e85f46`), every preset bit for bit (NOVA included; 44.1 and 96 kHz, 128- and 64-sample blocks, default tuning and with the cascade and both dampings on); RIM, which that tool leaves out, against `main`'s engine in 24 runs (RIM alone and mixed with every other 20" THIN FLAT RIDE slot, 44.1 and 96 kHz, with ZERO START and MERGE FADE each on, DOUBLETS at 0 %, as baked and 200 %): bit for bit; CymbalisChainOff's reduced set: 66 of 66.
- **Checked with it on** (in memory; figures in `docs/TUNING.md`, "Fixed phases (test)"):
  1. **Fixed:** HIT VARIATION off, two identical strikes 2.41 s apart (W differing by up to 4.6 rad): each lane's start phase in absolute terms (the coupling's phase + W) the same to 8.9·10⁻¹⁶ rad and equal to θ, on every slot of every preset (RIM, BOW2, the NPZ edges, the hi-hat's seven slots at pedal 0 and 0.5), twins included (20" THIN FLAT RIDE's 531, and at DOUBLETS 100 % 20" PAPER-THIN RIDE's 85 and 24" EXTRA PAPER-THIN RIDE's 100); with ZERO START on, at s π/2 to 4.4·10⁻¹⁶ rad; the coupling on its phase to float rounding (5.5·10⁻⁸).
  2. **The jumping:** the project session's measure reproduces its 20" THIN FLAT RIDE figures to the last digit (EDGE 0.55 → 0.25 dB, 0.42 → 0.02 with wander depth 0; BOW 0.37 → 0.08, 0.35 → 0.01); every preset in `docs/TUNING.md`.
  3. **Level and likeness:** isolated hits within 0.16 dB of off. Closely repeated hits are not: a strike now meets a ringing mode at the phase ω Δt + ΔW (θ cancels), not at random, so their level depends on the timing and not on the table (two BOW hits on 20" MEDIUM NOVA RIDE: −1.3 dB at 0.25 s, +1.0 at 0.24 s, +0.9 at 0.26 s; the same with each of three tables). Over six tempos (0.88–1.12 × 120 bpm, ±5 ms) a 40 s playing of every slot is within ±0.15 dB of off on every preset (single playings up to 0.43 dB either way; on a strict 120 bpm grid −0.32 to +0.67 dB). The left/right likeness per octave is within ±0.06 from 566 Hz up; in the 141 and 283 Hz octaves (few modes) a fixed table freezes it at one draw where off averages over hits, beyond ±0.06 on six presets (18" MEDIUM-THIN CRASH 0.14, 24" EXTRA PAPER-THIN RIDE 0.11, 20" MEDIUM NOVA RIDE 0.14, 22" SWISH 0.07, 22" RAVEN MEDIUM-THIN RIDE 0.06, 14" HI HATS 0.17–0.21), its size and sign set by the table (18" MEDIUM-THIN CRASH's 141 Hz octave +0.14, −0.23, +0.13 with three tables; 14" HI HATS −0.28 to +0.28 over nine), and the 2026-12-04 prototype's hash table does the same under this measure (up to 0.18). The prompt's "±0.06 on every preset" is not met in those octaves; nothing was tuned to meet it.
  4. **No clicks:** the switch flipped while strikes ring: bit for bit until the next strike, both ways, on every preset. Every strike of a 40 s playing (92 per preset), the step at the strike against the typical movement before it: median and worst no larger than off on every preset, but for 22" RAVEN MEDIUM-THIN RIDE's median (6.2× against 5.1×; its worst 47.6× against 72.8×) and 22" SWISH's worst (8.7× against 5.7×, p99 5.4× against 5.1×; 3.8× with ZERO START too); 14" HI HATS against each strike's peak: closed median 0.52 against 0.53, worst 1.4 against 1.2; half open 0.49 against 0.45, worst 1.4 both. Flams inside the contact phase (20" MEDIUM NOVA RIDE, 22" SWISH; 1–20 samples apart): the largest step against the pair's peak no larger than off (EDGE, BOW, BELL: 0.18–0.60 on, 0.23–0.81 off), but for 22" SWISH's EDGE (0.64 against 0.55; 0.55 with ZERO START too).
  5. **CPU:** `cymbalis_bench` at 48 kHz, three runs each way: no change beyond run-to-run noise (20" THIN FLAT RIDE with DOUBLETS 100 % 8.8 → 8.9 % of a core, 20" MEDIUM NOVA RIDE 12.5 → 12.4 %, 14" HI HATS 3.0 → 3.0 %, 16" THIN CRASH 4.4 → 4.4 %); a strike 15–22 µs longer on the largest presets (one sin and cos per lane).

### SPACED STEREO (a test, on by default since 2026-12-08)

A test switch (2026-12-07; `docs/TUNING.md`, "Spaced stereo (test)"), off by default at first, like ZERO START, for the owner to compare by ear. Since 2026-12-08 it is on by default and the switch stays, so off plays the old behaviour (live-engine decision 36). It ports option D of the project session's spaced-pair study (its prototype's hash, constants and the sizzle chain's two-tap mix as they are) into the engine's stereo: a level and a phase per lane per side, not a filter after the engine.

- **What it does:** every lane k (the bake's modes, NOVA RIDE's added modes, the DOUBLETS twins) plays Re(z G) per side with complex output gains G_L = |gain_l| e^{+iφ/2}, G_R = |gain_r| e^{−iφ/2} (gain_l, gain_r the stereo gains after the engine-only stereo values; their signs dropped). φ = 2π f τ, f the lane's own oscillator frequency, τ = (2u − 1) τmax w:
  - u: the prototype's hash (64-bit multiply-xorshift, `spacedStereoUnit`) of the lane's key, its index in bake order (a twin takes its parent's); the engine's u against the prototype's for keys 0–4,999: 0 differ;
  - τmax = s D / (2 r c), s 0.80 m, r 1.00 m, c 343 m/s, D the bake's `geometry.diameter_in` (20" when a bake has none, and the loader says so): 592.42 µs at 20";
  - w = the band's width % × the overall width % / 10⁴, the band of the lane's bake frequency (the 22 bands of the band gains).
  `spacedStereoHalfAngles` (`plugin/dsp/Tuning.cpp`) gives each lane's cos and sin of φ/2: the TUNING page computes them off the audio thread with the stereo gains and sends them with the tuning (`TuningMessage::spacedHalf`); the engine computes them itself at load and for a new cymbal.
- **The output paths it covers** (`plugin/dsp/FastEngine.cpp`):
  1. the free phase's kernel, `kernel<G, Ramp, Spaced>`: with `Spaced` it adds −Im(y a) Im(G) per side; `renderFree` picks it per block while a gain in use or the ramp's target has an imaginary part (`gainImag_`, `rampImag_`);
  2. the float gain copies of the ringing lanes, `ql32_`, `qr32_` and their steps `dql32_`, `dqr32_`, wherever `pl32_`/`pr32_` are set: the free phase's start (`startFreePhase`), the lane moves of `dropQuietModes`, the gain ramp's start, end and interruption;
  3. the kinks (`addKink`, `renderKinks`): Re(y G) when an imaginary part or its step is not 0;
  4. the contact: `renderContactSample` takes the rotated path (`renderContactRotated`) while the gains are complex, and `cymbalWideAtStrike` folds them into its factors (u × G, or G as it is without cymbal-wide factors);
  5. the gain ramp: pending → ramp → in use carries the real and the imaginary arrays together (`startGainRamp`, `endGainRamp`, `interruptGainRamp`), so switching, and a width change with it on, moves every ringing lane's gains over one control block as any stereo change (`setTuning`; at once while nothing rings);
  6. the hi-hat: its strikes take the same contact and free-phase paths;
  7. the skip test and the output bounds: `outputBound` takes |G| (`hypot`; `fabs` when the imaginary part is 0);
  8. the sizzle chain (`plugin/dsp/SizzleChain.cpp`): `setSpaced` takes the half angles; `computeResonators` gives each resonator r on mode k two taps per side, L = |g_r gain_l,k| [sin(ω + φ/2) y[n] − ρ sin(φ/2) y[n−1]] / sin ω and R the same with −φ/2 (ω its frequency per sample, ρ = √−a2 its pole radius; |sin ω| < 0.05: one tap at cos(φ/2)), so its output per side is |g_r gain| |H| at the phase ±φ/2 at its own pole; `process` runs a two-tap loop; `setGains` ramps the mix over 3 ms (`kSpacedRampS`) when SPACED STEREO is on or has just been switched while the resonators ring. The level calibration is as before (the signed gains, 0.5 (gain_l + gain_r)).
- **Unchanged:** every lane's magnitude, decay and wander, the strike phases and every random stream, the merges and the pool.
- **Off is off (the audit).** With the switch off: `outputTargets` copies the signed gains as they are with imaginary parts 0, and `gainImag_`, `pendImag_` and `rampImag_` stay false, so `renderFree` picks the kernels it picked before (`Spaced` false compiles to the kernel as it was), the contact keeps its path (`contactRot_` alone decides), `renderKinks` its loop (every imaginary part is 0), `cymbalWideAtStrike` its products and `outputBound` its `fabs`. `setTuning` compares the same values as before to decide on a change (the real parts are the gains themselves) and calls the chain's `setGains` only when they change or the switch does (off → off: never more than before). The chain zeroes its second taps, and `process` takes its old loop (the ramp runs only when SPACED STEREO is on or has just been switched). The new arrays cost memory only.
- **Checked** (2026-12-07, in memory, x86 Linux; a scratch harness, nothing written):
  1. **Off is off:** `tools/cymbalis_identity/run.sh` against `main` (`0be16d7`; its bakes without the geometry block, this branch's with it): bit-identical on all nine presets at 44.1 and 96 kHz with 128- and 64-sample blocks, with the default tuning and with the cascade and both dampings on (72 renders, 0 samples differ). The chain's off-is-off with the switch on and off: item 6.
  2. **Phases of single lanes** (only that lane's gains; stick click and HIT VARIATION off; 48 kHz; φ measured as the phase of the left channel's demodulated lane against the right's, 0.2–1.0 s): a 20" THIN FLAT RIDE bake mode (lane 385, 2278.60 Hz, φ 64.985°) and a second one (470, 3411.28 Hz, −149.870°), its twin (1130, 2274.97 Hz, its parent's key, 64.307°), a 20" MEDIUM NOVA RIDE added mode (40, 465.90 Hz, −77.119°) and a bake mode (64, 646.57 Hz, 51.172°), 14" HI HATS half open on TIP (81, 439.72 Hz, −30.088°) and EDGE (426, 3280.00 Hz, 164.775°): every one within 0.0001° of the formula; each side's level as with the switch off (±0.0000 dB), |L/R| = |gain_l / gain_r|.
  3. **Likeness against the prototype** (the study's measure, `meas.py` `stats()`: octaves from 141 Hz, 0.05–2.0 s after the ladder's velocity 0.7 hit, HIT VARIATION on, 44.1 kHz, the chain off). Within ±0.1 per octave on all 10 rows the study gives (largest difference 0.076, NOVA BOW); off matches the study's "today" within 0.005:

     | Preset, slot | Prototype D | This |
     |---|---|---|
     | 20" THIN FLAT RIDE BOW | 0.42, 0.53, 0.17, 0.15, −0.08, 0.11, −0.03 | 0.42, 0.52, 0.16, 0.15, −0.11, 0.08, −0.00 |
     | 20" THIN FLAT RIDE EDGE | 0.52, 0.60, 0.20, 0.13, −0.04, 0.09, −0.01 | 0.52, 0.59, 0.18, 0.14, −0.04, 0.08, 0.01 |
     | 14" HI HATS TIP (half open) | 0.67, 0.70, 0.41, −0.18, 0.21, 0.10, −0.05 | 0.67, 0.70, 0.39, −0.18, 0.21, 0.11, −0.01 |
     | 14" HI HATS EDGE (half open) | 0.61, 0.70, 0.40, −0.16, 0.22, 0.10, −0.05 | 0.61, 0.70, 0.39, −0.16, 0.22, 0.11, −0.01 |
     | 18" MEDIUM-THIN CRASH BOW | 0.75, 0.49, 0.32, 0.02, −0.01, 0.01, 0.05 | 0.75, 0.48, 0.31, 0.03, −0.01, −0.00, 0.04 |
     | 18" MEDIUM-THIN CRASH EDGE | 0.48, 0.41, 0.08, 0.11, 0.08, 0.01, 0.00 | 0.48, 0.40, 0.06, 0.12, 0.09, 0.02, −0.01 |
     | 20" MEDIUM NOVA RIDE BOW | 0.67, 0.84, 0.55, −0.39, 0.32, −0.06, −0.06 | 0.66, 0.84, 0.54, −0.36, 0.35, −0.05, −0.14 |
     | 20" MEDIUM NOVA RIDE EDGE | 0.64, 0.05, 0.15, −0.07, −0.11, −0.12, −0.12 | 0.64, 0.03, 0.13, −0.06, −0.12, −0.12, −0.18 |
     | 24" EXTRA PAPER-THIN RIDE BOW | 0.72, 0.33, 0.08, 0.01, −0.01, −0.01, 0.15 | 0.72, 0.32, 0.08, 0.03, 0.01, −0.03, 0.14 |
     | 24" EXTRA PAPER-THIN RIDE EDGE | 0.94, 0.54, −0.32, 0.09, 0.09, −0.03, 0.11 | 0.94, 0.53, −0.31, 0.09, 0.09, −0.03, 0.06 |

     The four the study has no figures for, off → on: 20" PAPER-THIN RIDE BOW 0.23, 0.49, −0.09, 0.04, 0.08, 0.07, 0.02 → 0.44, 0.56, 0.19, 0.02, −0.01, −0.11, −0.09, EDGE 0.24, 0.59, −0.16, −0.00, −0.14, 0.14, 0.20 → 0.41, 0.62, 0.17, 0.04, −0.04, −0.06, 0.01; 22" SWISH BOW 0.18, 0.60, −0.05, −0.08, −0.39, 0.27, 0.16 → 0.72, 0.20, 0.36, 0.04, −0.11, 0.09, −0.03, EDGE 0.18, 0.13, 0.14, 0.18, −0.25, 0.14, −0.00 → 0.71, 0.43, −0.00, 0.31, −0.09, 0.20, 0.00; 22" RAVEN MEDIUM-THIN RIDE BOW −0.55, 0.62, −0.59, 0.15, −0.05, −0.07, 0.22 → 0.01, 0.34, 0.13, 0.36, −0.04, −0.05, 0.02, EDGE −0.66, −0.11, −0.06, 0.18, −0.22, −0.15, −0.02 → −0.05, 0.28, −0.04, 0.11, −0.16, 0.20, 0.03; 16" THIN CRASH BOW −0.35, 0.59, 0.40, 0.06, 0.10, 0.03, 0.12 → 0.23, 0.55, 0.23, 0.05, 0.10, −0.07, 0.02, EDGE −0.41, −0.01, 0.27, −0.07, 0.05, 0.01, 0.04 → 0.57, 0.72, 0.35, 0.10, −0.10, −0.08, 0.05.
  4. **Levels** (ten hits at 0.7 on the same slots, HIT VARIATION as baked, 0.05–2.0 s after each, summed; each channel's level per octave, on against off): from 1.1 kHz up within 0.11 dB on all nine presets (the limit: 0.3). Below it within ±0.6 dB but for two octaves: 18" MEDIUM-THIN CRASH BOW right +4.66 dB at 141–283 Hz (left −0.56) and 24" EXTRA PAPER-THIN RIDE EDGE left −0.79 dB at 283–566 Hz (right −0.51). Each lane's level per side is the same on and off (check 2), so what moves there is how a few neighbouring lanes that carry the octave add up in each channel.
  5. **Width:** at 0 %, L = R exactly on 20" THIN FLAT RIDE, 20" MEDIUM NOVA RIDE and 14" HI HATS (0 samples differ). At 200 % every lane's φ is twice its 100 % φ (within 6·10⁻¹⁴°, four presets), and a single lane measures 129.971° against 2 × 64.985°. Mono loss below 566 Hz on 20" THIN FLAT RIDE at the defaults: BOW −1.49 and −1.21 dB, EDGE −1.21 and −0.99 dB (off: −2.53, −2.75 and −3.54, −3.85).
  6. **The sizzle chain** (the six presets; 44.1, 48 and 96 kHz): every resonator's gain and phase per side from its two taps and its own pole: φ within 0.0000° of its mode's (|φ| up to 360°), the level per side at its pole within 0.0000 dB, none on one tap; white noise through the resonators, each side's level per one-third-octave band against |g gain| |H| within 0.014 dB. The chain's off-is-off (`cymbalis_chain_off --switches`, its reduced set: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE at 48 kHz / 512, HIT VARIATION on) with SPACED STEREO on as a fifth configuration: 22 of 22 cases on each, as with the bake's switches, ZERO START, MERGE FADE and DOUBLETS (308 of 308 in all); the 14 cases per preset that are bit-identical with the bake's switches (A, B, C, the processor's, the preset switches, the sessions) are bit-identical with it on, and case D's residual is the bake's to 0.1 dB (−28.6, −32.4, −35.5 dB; Dense D −15.4, −26.1, −29.9 against −15.2, −26.1, −30.0). `full_tests` runs the full set with SPACED STEREO's six configurations (one per preset with a chain).
  7. **No clicks** (HIT VARIATION off so the renders compare): switching on and off while BOW (14" HI HATS: TIP) rings, and the width 100 → 160 % with it on, on 20" THIN FLAT RIDE, 20" MEDIUM NOVA RIDE, 14" HI HATS and 18" MEDIUM-THIN CRASH at 44.1 and 96 kHz, the chain on and off on the two with one (36 cases): before the switch the output is the unswitched one exactly; from the switch's ramp on, the left channel is exactly (or to rounding, within 1.5·10⁻⁷ of the peak) the output with the new setting from the start, and the right channel too once the high-pass has forgotten the input before the switch (40 ms); the largest second difference within 10 ms of the switch is at most the larger of the two settings' own (ratio 0.74–1.00). Strikes in each other's contact (1.5 and 0.7 ms apart, and one on a ringing hit) on 20" THIN FLAT RIDE, 20" MEDIUM NOVA RIDE, 14" HI HATS, 18" MEDIUM-THIN CRASH and 24" EXTRA PAPER-THIN RIDE, the chain on and off where there is one, 48 kHz: the largest second difference at those strikes over the peak, off 0.31–1.40, on 0.26–1.12, the strikes' own attacks (largest rise: NOVA, chain off, 0.31 → 0.47; largest fall: NOVA, chain on, 0.72 → 0.48).
  8. **CPU** (`cymbalis_bench`, 60 s, every slot playing, 256-sample blocks, one run each; this container: x86, SSE4.1, the kernel one vector of four lanes at a time; % of one core, off → on):

     | Preset | 44.1 kHz | 96 kHz | 44.1 kHz, chain on | 96 kHz, chain on |
     |---|---|---|---|---|
     | 20" MEDIUM NOVA RIDE | 15.44 → 16.66 | 27.58 → 33.55 | 19.53 → 21.30 | 37.64 → 42.96 |
     | 20" THIN FLAT RIDE | 6.99 → 7.80 | 12.20 → 14.21 | 10.33 → 10.66 | 14.91 → 19.29 |
     | 20" PAPER-THIN RIDE | 6.38 → 7.87 | 9.60 → 11.99 | 7.61 → 8.58 | 13.65 → 15.05 |
     | 22" SWISH | 7.32 → 8.60 | 12.39 → 14.68 | 8.47 → 10.71 | 15.37 → 18.30 |
     | 22" RAVEN MEDIUM-THIN RIDE | 5.87 → 6.96 | 11.13 → 12.65 | 8.19 → 9.07 | 14.62 → 17.11 |
     | 24" EXTRA PAPER-THIN RIDE | 7.20 → 8.28 | 12.17 → 13.53 | 8.67 → 10.18 | 15.66 → 19.05 |
     | 16" THIN CRASH | 6.08 → 7.04 | 11.54 → 12.52 | — | — |
     | 18" MEDIUM-THIN CRASH | 6.46 → 6.87 | 10.40 → 12.94 | — | — |
     | 14" HI HATS | 4.43 → 5.00 | 7.26 → 9.26 | — | — |

     On costs 3–29 % more (the quadrature product and two more multiply-adds per lane per sample, the chain's second tap per resonator; single runs, so a few points of it are this container's noise). The slowest with it on is 20" MEDIUM NOVA RIDE at 96 kHz: 33.55 % with the chain off, 42.96 % with it on. The 3× rule is CI's to judge: on this container `main`'s own 20" MEDIUM NOVA RIDE at 96 kHz with the chain already runs at 37.64 % (2.7×), where CI's macOS runner gave it 15.58 %, and 12.20 % with the chain off (`0be16d7`). CI's CPU benchmark step now also runs every preset with SPACED STEREO on, and the six with it and the chain on, at 44.1 and 96 kHz; its figures for this change are in its pull request. Off (`tools/cymbalis_identity/run.sh --time --runs 5` against `main`, both engines in one process, interleaved; every preset, 44.1 kHz, 128- and 64-sample blocks): blocks with no strike −1.5 to +5.8 % (mean +0.6 %; the kernel is the same code), the median block with a strike −1.7 to +5.0 % (mean +0.9 %), with a flam −1.4 to +2.8 % (mean +0.8 %), the worst blocks −10 to +6 %. What it still does with the switch off: two more float copies per lane where the free phase starts or lanes move (`ql32_`, `qr32_`, held at 0), four more fields per kink and a test of them per block, one more flag tested per contact sample.
- **With ZERO START:** zero start keeps its rule (the lane's output without the delay is zero at the strike's sample), so with both on a strike's first sample is no longer 0 in each channel. From silence, every slot at 1.0 and 0.7, 48 kHz, the largest first sample per channel (over the hit's peak): 20" THIN FLAT RIDE 0.118 (0.49, CENTER at 1.0), 22" RAVEN MEDIUM-THIN RIDE 0.193 (0.21), 18" MEDIUM-THIN CRASH 0.239 (0.29), 24" EXTRA PAPER-THIN RIDE 0.144 (0.10), 20" PAPER-THIN RIDE 0.075 (0.12), 16" THIN CRASH 0.104 (0.10), 14" HI HATS 0.070 (0.46, EDGE; with ZERO START alone 0.025, its stick click, whose first sample is not 0: its modes start at 0), 20" MEDIUM NOVA RIDE 0.0070 (0.006), 22" SWISH 0.0013 (0.007). With ZERO START alone every other preset's is 0 to rounding (at most 2.5·10⁻⁸).
- **For the owner to listen for** (no change made): soft edges on 20" THIN FLAT RIDE felt more sluggish in the prototype: the low body plays together in both channels while the highs stay scattered, so in the centre it stands 0.5–3 dB higher against the highs than today, at velocity 0.15–0.55; the band levels may want re-tuning with the switch on. Where one tone carries an octave, its single draw decides that octave: 20" MEDIUM NOVA RIDE's edge at 283–566 Hz comes out unrelated (0.03 here, 0.05 in the prototype) against −0.91 today; four tones carry about 80 % of it and two drew delays past 90° (466 Hz at −96°, 543 Hz at −116°, about 20° of each the right channel's high-pass). A different seed, or a limit on the low tones' spread, is on the to-do, not in this switch.
- **Found on the way, not changed** (both as on `main`; reported, not part of this switch):
  - `FastEngine::prepare` during a gain ramp (a stereo change taken less than one control block before the engine is prepared again; the processor does that only for a new sample rate, which also silences it) sets `gainRamp_` false without taking the ramp's target (`rampL_`, `rampR_`): the strikes after it play with the gains from before the change until the tuning is next sent. With SPACED STEREO the same holds for its imaginary parts, so a switch taken in that block would be lost the same way. Taking `rampL_`/`rampR_` (and their imaginary parts) into the gains in use there would fix it.
  - The sizzle chain computes its swing's RMS once per piece of a control block that one `process` call renders (`SizzleChain::process`), so where the host splits a block changes the output slightly (about 10⁻⁵ of the peak in the click check's references, which split at the same sample to compare).

### Shared bloom (tuning, removed by decision 33)

28. **SHARED BLOOM: one bloom state for the whole cymbal** (**removed by decision 33**, 2026-12-03: the code, the switch, its Tuning window row and its CPU check are gone; the text below is kept as history). (2026-12-01, the project session's scratch test of the same day; tuning switch `edge_shared_bloom`, off by default, every bake off; not to be merged until the owner has listened; `docs/TUNING.md`, "Shared bloom", had the rules until decision 33). Each edge strike follows its own recorded band envelope for its whole window (11.4 s on CRASH 18", 15.5 s on NOVA RIDE, 30 s on STINE FLAT RIDE), so overlapping hits superpose as independent washes. With the switch on, a strike on a ringing cymbal keeps its own onset; 60 ms later the cymbal is located on the edge's single-strike trajectories from its band energies above 1 kHz, the strikes' rim drive decides how far back the bloom goes, and each band's explained share of every ringing strike follows that one trajectory, its level continuous. `FastEngine` only, inside each cymbal's own engine (no shared state: safe as a parallel job in the kit); no data change.
    - **Where.** `bloomStrike` (from `strike()`, rules 1–2, before the contact setup), `bloomMergeNow` (from `sumComponents` at the merge's control point, rules 3–7), `bloomLeave` (rule 8, at the shared window's end and at a fresh bloom), `bloomMergePair` (from `allocateComponent`, rule 9). A joined strike plays through `bloomBlock` (per-block multipliers: the shared envelope per band at the block's ends, its own part as a per-mode ring stepped like `dmul`), in `sumBlock`'s own loop (`joinList_`, no frame restart) or in its envelope loop. `envelopeModes` reads a joined strike's level (`bloomModesAt`), so the rebase, the skip test and decision 24's contact level see what it plays.
    - **Off is bit for bit** (`tools/cymbalis_identity/run.sh` against `cc28657`, in memory: every preset, HI-HAT included, 44.1 and 96 kHz, 128- and 64-sample blocks, default tuning and with the cascade and both dampings on). A change applies from the next strike: off drops a merge that is waiting, and strikes already joined finish their bloom (until its window ends). With EDGE ONSET ENVELOPE off nothing is scheduled.
    - **Tables, off the audio thread.** When the preset loads (presets with edge envelope data, not the hi-hat): the 46-velocity grid's envelope rows, scales and band peaks; the coarse pass's log table (float, every third grid velocity × fit band × frame, held at the data's last frame up to the longest window the tuning allows); the coupling part (per slot, grid velocity and band, ln Σ|coupling|², as `strike()` computes it with EDGE VOICE FROM BOW's velw). The TUNING page computes the coupling part for each set of values (`publishTuning`) and hands it over with the rest; the engine takes it while the switch is on. The big tables depend only on the bake, so there is one copy per cymbal. Memory (`bloomcheck`, scratch): all tables 0.68–1.41 MB per cymbal (STINE FLAT RIDE 1.41, NOVA RIDE 0.96, CRASH 18" 0.82), per-strike arrays 82–224 KB. Nothing is allocated, locked or printed on the audio thread.
    - **Differences from the scratch rule** (`shared_bloom_scratch.patch` against `cc28657`), each for a reason:
      - The in-frame decay of an envelope strike in M_b is read as the last block left it (before a frame restart due at the merge's control point), as the scratch measured it. Read after the restart, every fit moved to a higher velocity (0.88 against 0.80 on CRASH 18"'s `rehit`).
      - A joined plain ring keeps its onset gains fading (the scratch froze them at the merge): its own decay rule, from the strike.
      - A strike still in its onset ramp joins at a later merge (the scratch joined it with its ramp held at its value at the merge).
      - Any strike, edge, bow or bell, pushes a waiting merge on (in the scratch a bow or bell strike with no bloom running returned before it, even with a merge waiting), and a strike on a silent cymbal drops a waiting merge and releases strikes still in an earlier bloom (rule 1; the scratch kept both).
      - Past the shared window the shared envelope rings on at the band's mean decay rate (only a strike leaving at the next control point reads it there); every joined strike leaves at the first control point at or after the window's end (rule 8).
      - Where a strike's own envelope at the merge is under 3 % of its peak, its own part is a plain band ring at the band's mean decay from the merge, instead of the scratch's floored reference, which stepped the level at the merge; this is continuous and still bounded (the scratch's STINE crescendo blow-up).
      - Rule 9 (pool full) is new: the scratch left the forced merge as it was, so two joined strikes merged there lost their envelopes and the bloom. Two joined strikes merge in the bloom: per band, the merged strike's shared share is the two shares power-weighted by the two strikes' played levels at the new strike (as `addEnvelopeShare` computes them), and its own part is a plain ring. With one joined, it leaves the bloom first and the forced merge is as before.
      - The search runs coarse to fine (every third velocity at 20 ms, then the best three and a second minimum refined over ±2 velocities and ±20 ms at 5 ms) where the scratch searched the full grid at 5 ms; same result within 1 dB on every sequence it covers. The coarse pass runs past the data's last frame (held) up to the window: CRASH 18"'s window (11.4 s) and SWISH's (20 s) are longer than their data (10.9 and 14 s).
    - **Acceptance** (scratch harnesses, x86 Linux, 44.1 kHz, 256-sample blocks unless stated; the WAV pairs went to the owner, not into the repository).
      1. Off: bit for bit, as above.
      2. Single hits on vs off, sample for sample: 132 on CRASH 18", STINE FLAT RIDE and NOVA RIDE (EDGE and BOW at 0.15–1.0, positions 0.0–0.8; HIT VARIATION off and as shipped) and 264 more on the other six edge presets: all identical.
      3. Against the scratch reference (octave bands 250 Hz–16 kHz, 0.5 s windows from the first re-hit to 5 s after the last hit, where the band is within 60 dB of its loudest window): every sequence without a full pool within 1 dB (largest: CRASH 18" `edge_ride` 0.95, `pos_0.0` 0.76, `crescendo` 0.62). The pool-full sequences differ through rule 9, which the scratch lacks: STINE `ride60` 17.7 dB and `roll32_70ms` 16.2 dB, `ride40` 6.8; the bow rides after one edge accent (`edge_bowride`) 3.6–5.0; CRASH 18" `ride60` 2.8, `ride40` 1.15. Against a pool that never fills (64 components, switch on), the same sequences agree within 0.8 dB (STINE `roll32_70ms` 3.1 dB).
      4. No clicks: a merge against no merge from the same state steps by at most 3·10⁻⁶ of the typical sample-to-sample movement at its first sample and 0.02 over its first 16. The worst step around merges, pair merges, window ends and the switch turned off mid-bloom stays within the ordinary blocks' range (on: up to 9×, off: up to 8× at the same events), STINE EDGE at −4 dB/oct included; rule 9's merge against a strike with its coupling at 0: on 0.38× at worst, off (envelopes dropped) up to 3.6×.
      5. Peaks within 1 dB of off on the three presets except STINE `ride60` (−1.35 dB) and `roll32_70ms` (−3.5 dB), both quieter: off's forced merges (below) raise them. On the other six (HIT VARIATION off): SWISH up to 3.7 dB quieter, RAVEN `ride60` +1.7 dB (one sample peak; its 2 s RMS within +0.3 dB), CRASH 16" `ride40` +1.2 dB (RMS within +0.8 dB); no runaway.
      6. Block sizes 64, 512 and 1013 give the 256-sample output exactly.
      7. 44.1, 48 and 96 kHz: the same merge counts, on−off band tables within 0.25 dB.
      8. Tuning files: a file saved with the switch on loads with it on, one without the key loads with it off; `tools/apply_tuning.py` writes the key and removes it, and the bake plays with it.
    - **Cost** (`cymbalis_bench --bloom`; the build's SHARED BLOOM CPU step has the CI Mac's figures). On the x86 build machine, 64-sample blocks, the merge itself (profile build): CRASH 18" mean 113–166 µs, worst 237; STINE mean 157–276 µs, worst 291; NOVA mean 165–235 µs, worst 410. The real-time factor with it on: STINE `ride40` 12.2×, `roll32` 12.9× at 96 kHz (off 12.4×, 12.3×); CRASH 18" 13.3× and 12.7× (13.5×, 13.3×); NOVA 9.2× and 8.8× (7.9×, 7.5×). An edge accent followed by a bow ride costs more: NOVA 5.6× against 8.4× at 96 kHz, CRASH 18" 14.0× against 18.1×.
    - **Findings.**
      - **The explained share is cymbal-wide.** w_b is one value per band, applied to every joined strike, so each strike's explained share follows the edge recording's band envelope from the merge on instead of its own modes' decay. Above 4 kHz the recording decays slower than the modes (STINE 4–8 kHz: recording 9–14 dB/s, a bow ring 14 dB/s, the modes' median 22; 8–16 kHz: 22–36 against 29 and 60), so a long ride's top octave comes out above off: 4–16 kHz +1.2 to +4.6 dB in the windows 0.5–5 s after the first re-hit on `ride40` and `ride60` (CRASH 18" and STINE), +0.2 to +1.0 on NOVA. At 1–4 kHz a bow ring decays slower than the recording (STINE 1–2 kHz: 5 dB/s against 6–15), so in STINE's `bow_edge` the bow's share decays faster after the edge hit: 1–4 kHz −1.0 to −1.8 dB 0.5–2 s after it and −2.4 to −3.3 dB 2–5 s after, as the scratch found.
      - **STINE at positions 0.1–0.4.** The rim drive is 0.16–0.35 there, so the bloom moves back only part of the way (`pos_0.2`: from 0.57 s to 0.45 s into the bloom), and the second strike's own fresh bloom is replaced by the shared one from that later point: 4–16 kHz −1.5 to −2 dB in the first 0.5 s and −3 to −7 dB 2–5 s after (the scratch: 2–4 dB). A partial restart by design (rule 4); whether it sounds right is the owner's call.
      - **The roll.** `roll32` (60 ms) merges once, after its last hit, at 44.1, 48 and 96 kHz: on those rates 60 ms is an exact number of control blocks and the next strike, applied before its block, wins the tie. At 50 ms it also merges once; at 70 ms at every hit (31 merges, 8 pair merges). A roll near 60 ms can therefore flip between the two from hit to hit (on NOVA its 13-sample contact shifts the grid); no hysteresis was added.
      - **The forced merge with the switch off** (an existing fault, unchanged here; fixed by decision 31): once 24 strikes ring, the forced merge of the two oldest drops their envelopes, which raises a long ride's tail below 1 kHz against a pool that never fills: STINE `ride60` +17.5 dB, `roll32_70ms` +16.4 dB (+10 dB in 250 Hz–1 kHz 2–5 s after), `ride40` +6.6; CRASH 18" `roll32_70ms` +9.5, `ride60` +2.4. Rule 9 avoids it with the switch on; #95's MERGE FADE addresses it with the switch off.
      - **HIT VARIATION** moves an edge strike up to 0.04 in from the rim, where the rim drive falls steeply (1.0 at 0, 0.48 at 0.05), so with it on most edge hits restart the bloom only part of the way.
    - **With DOUBLETS** (decision 27): every band sum the bloom uses counts the twin lanes (`nBase_` .. `n_` − 1, outside the bands' `bandStart_`..`bandEnd_` ranges) in their parent's band: the strike's silence test, the cymbal's level M_b, the pair merge's power split, and the levels joined strikes play (a twin takes its parent's band value where the bloom fills a band, and its own decay where a plain ring decays per mode). The trajectories T_b sum the bake's own modes only, since a strike splits each parent's coupling between it and its twin with the pair's energy kept. The tables are built in the constructor, so a cymbal rebuilt with or without twins gets them anew, off the audio thread.
    - **With MERGE FADE** (#95): two strikes both in the running bloom still merge inside it (rule 9); every other forced merge takes the engine's path, so with MERGE FADE on its dropped envelopes fade over one control block, a joined strike leaving the bloom first. MERGE FADE's spare slots stay out of the bloom (its level and its joins: the merged strike stands for them).
    - **With ZERO START** (#95): independent; nothing in the bloom reads a strike's drawn phases (only magnitudes, and the merge is 60 ms after the strike).
    - **Merge impact.** The kit's loader and tuning hand-over must carry the cymbal-wide key `edge_shared_bloom` (absent = off) and the coupling part (`FastEngine::bloomCouplingTable`, for the twin bake when DOUBLETS is above 0).

29. **The edge tail** (2026-12-02; approved by ear by the owner from the project session's test renders with the preset refits, `docs/BASELINE_MANIFEST.md`, "Refit data"). A per-mode gain over time inside each envelope band of an edge strike: the captures' edge ring changes its balance between modes within a band (some tones come up late, others die early), which one envelope per band cannot play. Its data is the bake's optional `edge_tail` block, written by `tools/apply_refit.py` from a preset's refit data: `start_s`, `times_s` (the snapshots, rising, each after `start_s`), `ln_gain` (edge velocity rows × snapshots × modes, the natural log of an amplitude gain) and `source`. Without the block the engine plays bit for bit as before (`tools/cymbalis_identity/run.sh`, every preset, and NOVA RIDE separately, below).
    - **Which strikes.** Those that play the edge's envelope data, `edge_npz` (`startEnvelope`, then `tailStrike`). Not a slot's own envelope data (decision 25), not the hi-hat (the loader refuses the block on it).
    - **The gain.** Per velocity row v, L_v is 0 up to `start_s`, linear from 0 to the first snapshot's value, linear between snapshots and held after the last. A strike mixes the two `velw` rows its coupling mixes, j and j + 1 with the weight w of its remapped velocity (as `npzCoupling`), each row's gain with that row's weight: mode k's band envelope × ((1 − w) velw[j][k] e^L_j + w velw[j+1][k] e^L_j+1) / ((1 − w) velw[j][k] + w velw[j+1][k]), and × 1 where the denominator is 0. `velw` is the engine's table (EDGE VOICE FROM BOW's). The rows, each mode's share of the second row and the gain held after the last snapshot are set at the strike.
    - **Time base.** Each band's own envelope time, after the onset shift and the ring length's mapping, as `envelopeModes` reads the band envelope: RING LENGTH and the onset shift move the tail with the envelope. At the bakes' tuning (no onset shift, ring length 1) that is the time since the strike, as in the project session's scratch patch; the reference figures match.
    - **Level bound.** A strike's per-mode bound (`emax`, for dropping quiet modes) is its band envelope's peak × the largest gain the mode can still reach in its two rows: at the strike e^max(0, L) over both rows and every snapshot; when a band moves into the next snapshot interval, the largest from that interval's start on (1 included before the first snapshot), and the held gain after the last (`tailBound`). It comes down as the strike rings, so a mode the tail lifts early and lowers later is not kept alive by its early gain.
    - **Cost: running values, no `exp` per block** (review of #97, method 1). Between two snapshots L is linear in a band's envelope time, and that time is linear in engine time between the onset delay, the kept onset and the snapshots, so from one control block to the next each row's e^L changes by a fixed ratio per mode. Each strike keeps per mode its two rows' terms with their shares folded in, (1 − p) e^L_j and p e^L_j+1 (`TailRun`, in double), multiplies them by the ratios each block and writes level × their sum into the band levels in the same pass (`tailBand`, called from `envelopeModes`; a block's start is the last block's end, so it reuses the gains there). The ratios, e^(slope × step) per row and mode, are computed once per band and interval, and again if the band's rate changes. The terms are seeded exactly with `exp` wherever the time does not advance by one block at the band's rate: at `start_s`, at each snapshot, the onset delay and the kept onset, after a strike (its new control grid) and after a change of RING LENGTH. A band before `start_s` or past the last snapshot costs nothing per block. Over every mode and block of a 30 s EDGE strike (ring length 1.0 and 1.5, velocity 1.0 and 0.6, with and without an onset shift) the running terms stay within 1.2·10⁻¹³ of an exact exp(L) on the six presets (the review's limit: 10⁻⁶), and the 62 reference figures stay within ±0.00 dB. Nothing is allocated on the audio thread: the per-strike arrays come with the pool when the bake has the block.
    - **CPU** (`cymbalis_bench`, 10 strikes a second, x86 Linux, 20 s, the smallest of five interleaved runs on one core; `main` / the refit without the tail / with it, at 44.1 and at 96 kHz): STINE FLAT RIDE 3.50 / 4.10 / 4.51 % and 6.03 / 7.00 / 7.23 %; EXTRA PAPER THIN 24" 3.50 / 3.87 / 4.68 % and 6.16 / 6.68 / 7.22 %; CRASH 16" 3.12 / 3.78 / 4.24 % and 5.97 / 6.65 / 7.21 %; CRASH 18" 3.53 / 3.76 / 4.26 % and 6.35 / 6.96 / 7.43 %; SWISH 3.46 / 4.13 / 4.59 % and 6.29 / 7.31 / 7.57 %; HAMMERED THIN RIDE 3.12 / 3.54 / 4.00 % and 5.44 / 5.97 / 6.36 %. The tail adds 0.2–0.8 points of a core (the first version, two `exp` per mode per block, 2.2–3.1), the refit without it 0.2–1.0 (its data and the wander, below). With it every preset is 21× or more faster than real time at 44.1 kHz and 13× at 96.
    - **The wander's cost.** With the refit's wander depth (0.5, and an edge wander depth of 3.0) a mode's wander step per control block can exceed the small-angle limit (0.05 rad) already at a wander scale of 1. The engine checked that limit for the cymbal as a whole (`wanderSmall_`), so every ringing mode took `std::cos` and `std::sin` twice per block instead of their series (`beginControlBlock`); on STINE FLAT RIDE that was about a sixth of the engine's instructions. Since decision 32 each mode is checked against its own drift, which keeps the series for 92–98 % of the modes at a scale of 1 and 29–38 % after an EDGE strike at 0.8; the series and the library functions differ in the last bits, so samples changed there (at most −150 dB re the peak, decision 32).
    - **Values above 1.** Several refit weights exceed 1 on purpose (SWISH's `velw` up to 80, 86 with its data version 2, and its `bell_weight` up to 3.80, 3.89 on CRASH 16" with its data version 1; STINE FLAT RIDE's `exc_norm` up to 3.45). Nothing that bounds a strike's level assumes a weight of at most 1: the skip test compares amplitudes as played against the slot's threshold (`rel` × calibration × trim), and an envelope strike's bound is |B|² + |E|² × `emax`², E its coupling as struck.
    - **With DOUBLETS** (decision 27): the twin bake grows `ln_gain` with each twin's parent's rows, as `velw`; the engine computes the gains for the bake's own modes and a twin plays its parent's band level, tail included (`copyToTwins`), so a twin takes its parent's gains and its parent's `velw` in the row rule.
    - **With ZERO START** (#95): independent (it sets the strike's phases; the gain is 1 for the first 0.15 s).
    - **With MERGE FADE** (#95): the spares are copies of the merged pair and play their envelope with its gain into the fade, so the fade starts from what each mode played. The merged strike drops its envelope, and its tail with it, as every forced merge drops envelopes; since decision 31 each envelope strike of the pair is handed over first, its tail's gain included.
    - **With the edge wander depth.** The refit's wander values include `edge_wander_depth` 3.0, and every strike sets the cymbal-wide wander scale to 1 + velocity × edge fraction × that depth (`FastEngine::strike`, Python lines 1114–1125), so the last strike decides it: a soft bow tap after an edge crash takes the crash's extra wander (3.4× at 0.8) away at once, and an edge hit raises the wander of bow tones already ringing. Phases stay continuous, so it is a sudden change of detune, not a click; the project session's test renders had it too. `tools/cymbalis_edgering` (CI's "Edge ring kept") measured it as its 4 ms dip after a near-silent second strike: −25.2 to −29.0 dB on STINE FLAT RIDE, EXTRA PAPER THIN 24", CRASH 16", CRASH 18" and SWISH, over its −30 dB limit, and −32.0 dB on HAMMERED THIN RIDE (STINE: −28.8 dB without the tail, −34.4 without the wander values). The check is about the envelope ring (decision 24), so it now holds that scale at 1 (edge wander depth and rate 0 in the check): all 46 cases pass, the six at −32.4 to −96 dB, the other presets as before. A rule where a quieter or non-edge strike does not reset the scale while a louder edge strike rings is for a pull request of its own, to be heard first.
    - **At the window's end** (8.9–30 s on the six presets, all after the last snapshot at ring length 1) the strike's ring continues from what each mode plays there, the tail's gain included (decision 30); the tail has no hand-over of its own. A first version (`b3c99b3`) carried only the held gain into the strike's own ring, which still jumped from what the envelope played to the strike's decay; decision 30 replaced it.
    - **With SHARED BLOOM** (decision 28; removed by decision 33, kept as history):
      - **Trajectories.** T_b = coupling part × envelope_b² × F_b, with F_b the band's mean of g_k² weighted by |c_k|² (the coupling at that grid velocity), each grid velocity with its own row mix. It is a third part of the coupling table (`bloomCouplingTable`): per grid velocity, band and tail grid time (`start_s`, then each snapshot interval in equal steps of at most 0.1 s: 65 times on these data), ln F linear between them, held after the last snapshot. It is the same for every slot: a slot's excitation gains and brightness tilt barely change within one band. It is computed off the audio thread with the coupling part, on every hand-over while the bloom is on, so it follows EDGE VOICE FROM BOW and the edge capture curve, and the coarse pass's log table takes it again whenever it changes (`bloomTailFold`). The scaled envelopes of SWISH and HAMMERED THIN RIDE are the bake's envelopes, from which every envelope table is built when the preset loads.
      - **Joined strikes.** Per mode em = r √((A es g_s)² + (P own g_o)²): the shared part's gain g_s at the bloom's envelope time, the own part's g_o at the strike's own (up to its own window), both with the strike's own row mix. At each merge r is the mode's level there over what the two parts' gains give, so every mode is continuous, and it glides to 1 with a 60 ms time constant (the bloom's onset, `kTailGlideS`). A first version kept each part's gain relative to its value at the merge instead; on a ride that merges at every hit, where each merge pushes the bloom's time back, those ratios compounded from merge to merge (EXTRA PAPER THIN 24" `ride40`: +1.6 dB RMS on against off, up to +3.6 dB); with the glide it is −1.8 dB, as without the tail (−1.6 dB). The bound grows by the mode's largest gain and by r.
      - **What keeps its gains as they are.** A strike that joins as a plain ring (past its window, where its gain is held) and the strike two joined strikes merge into (rule 9) keep what they play (in E) and follow the bloom's band envelope without further tail movement.
    - **Acceptance** (in memory, x86 Linux, 44.1 kHz; scratch harnesses, nothing written):
      1. Without the block, bit for bit (above). With it, the reference figures of the six presets (62 lone strikes: peak, level and one-third-octave bands in four windows) all within ±0.00 dB of the project session's renders, the edge strikes between two rows included (STINE 0.6, EXTRA PAPER THIN 0.8, CRASH 16" 0.75 and 0.4, CRASH 18" 0.6 and 0.2, SWISH 0.72 and 0.42, HAMMERED THIN RIDE 0.8, 0.6 and 0.45). Each of the six with the block left out equals its "data only (no tail)" figures.
      2. MERGE FADE on, a pool-full edge ride (40 EDGE hits 0.25 s apart, 0.55 and 0.7 in turn): the merging strikes step by 0.03–0.11× the typical sample-to-sample movement at the median and 0.2× at worst, as the strikes that merge nothing (up to 0.3×); without it up to 0.5× (1.3× on STINE). SWISH's contact takes the step on both (0.0×).
      3. ZERO START: every slot of the six, lone strikes at 0.05–1.0: the first sample is 0 to float rounding, at most 1.7·10⁻⁸ of the strike's peak (−155 dB; among 2,000 random overlapping strikes per articulation at most 3.6·10⁻⁵ of the strike's own peak). With the refit's wander values taken out it is exactly 0 again: ZERO START's rule is exact only where a mode's wander phase is 0 ("ZERO START and MERGE FADE" above), and the refit turns the wander on, as NOVA RIDE has it. The tail itself is 1 for the first 0.15 s.
      4. SHARED BLOOM: single hits on and off sample for sample on the six (44 each: EDGE and BOW at 0.15–1.0, positions 0.0–0.8, HIT VARIATION off and as baked). The six sequences of #96 (`rehit`, `edge_ride`, `bow_edge`, `crescendo`, `ride40`, `roll32`) on each: a merge against no merge from the same state steps by at most 2.8·10⁻⁶ of the typical movement at its first sample and 0.02 over its first 16; the worst step at merges, pair merges and leaves stays within the ordinary blocks' range (on 3.4–7.5×, off 3.4–6.7× at the same events; the ordinary blocks up to 7.7–29.8×). Peaks within 1 dB of off except HAMMERED THIN RIDE `ride40` (+1.1 dB, one sample with HIT VARIATION off; its 0.5 s RMS on − off −1.5 to +0.1 dB, as without the tail) and SWISH, quieter on as on `main`: `edge_ride` −3.0, `ride40` −2.0, `crescendo` −1.6 dB (on `main` −3.7, −3.4, −2.1). The mean 0.5 s RMS on − off with the tail is within 0.3 dB of the same bake without it (`ride40` on five of the six, SWISH's `edge_ride`, `ride40` and `crescendo`).
      5. DOUBLETS at 100 % (STINE FLAT RIDE, EXTRA PAPER THIN 24", HAMMERED THIN RIDE): in every block of a 4 s EDGE strike each twin's band level equals its parent's, tail included (99,200 checks; the tail moves the parents' levels by up to 14 dB); SHARED BLOOM's single hits on and off sample for sample, and `rehit` and `ride40` without clicks (peaks −0.2 to +1.1 dB of off).
    - **Merge impact.** The kit's loader, `tools/pack_bake` and the bake pipeline carry the optional block; every tool that rewrites a bake in place keeps it (they read the whole bake and write it back with its other keys). A preset with refit data gains one step after its trims (`docs/BUILDS.md`, "Refit data").
    - **Running the refit tool again** (2026-12-03). `tools/apply_refit.py` multiplied `edge_npz.envelopes` by the file's `edge.envelope_scale` on every run, so a second run on a bake it had written scaled them twice (HAMMERED THIN RIDE −8.7 to +8.0 dB, SWISH −17.2 to +6.0 dB). It now records the factors it applied in the bake, `edge_npz.envelope_scale_applied` (the factors, rows × bands, with the data file's path and MD5), and divides out what a bake already carries before applying the file's: the record, or on a bake written before the record existed, the factors of the file its `edge_tail.source` names (checked by its MD5). Where those are the file's own factors the envelopes stay as they are, bit for bit. The loader ignores the record; `tools/pack_bake` and the bake tools carry it. Checked on `main`'s six bakes: their own data files give them back number for number (SWISH and HAMMERED THIN RIDE gain the record), a second run gives the same bake, and the data files of the next version give the same bakes on `main`'s bakes as on the bakes before the refits (`65cae17`), outside the skip thresholds.
    - **A gain over time on the edge envelopes** (2026-12-03, refit package 6.1). A data file can carry `edge.envelope_gain_db`: velocity rows, bands, `frame_dur_s`, `n_frames` and a gain in dB per row, frame and band. `tools/apply_refit.py` multiplies those rows' and bands' envelopes by 10^(gain/20), frame by frame; every other row and band stays. Unlike `envelope_scale` it changes an envelope's shape, not only its level. The tool checks `frame_dur_s`, the frame count and the indices against the bake and refuses a mismatch, and keeps the gains within 26 dB (the tail's bound). It is applied once, like `envelope_scale`: the bake records it (`edge_npz.envelope_gain_applied`, with the data file's path and MD5), a later run divides the recorded gain out first, and where it is the file's own the envelopes stay as they are, bit for bit. A file without the entry changes nothing: the six refit bakes come out of their own data files as with the tool before (five byte for byte; HAMMERED THIN RIDE gains the factor record, as it did before). The loader ignores the record; `tools/pack_bake` and the bake tools carry it. EXTRA PAPER THIN 24"'s data version 3 uses it (`docs/BASELINE_MANIFEST.md`, "Refit data, version 3").
30. **At its window's end an envelope strike's ring continues from what it plays** (2026-12-02, the owner's decision on #97, from the project session's measurement there). When an envelope strike's window ends, it is handed to its own ring. That ring was the strike's own decay from the strike, whatever the envelope had brought each mode down to ("The NPZ envelopes are shorter than their windows", ported as is from Python): modes whose envelope had faded to 0 came back as a faint ring, and tones still playing stepped. On `be0eb7c`, a lone EDGE 1.0 (the output's RMS over 0.2 s before and after the window's end, re the strike's peak): EXTRA PAPER THIN 24" −72.3 → −62.1 dB, CRASH 16" −89.6 → −75.5, CRASH 18" −94.4 → −72.3; per mode up to +52 dB on STINE FLAT RIDE.
    - **The rule** (`envelopeHandOver`). At the control point where the window ends, each mode's ring takes what the mode plays there, as `sumBlock` plays it: B = E × its band level (the envelope, with the edge tail's gain, decision 29) × the in-frame decay, and D = 1. Each mode keeps its amplitude and phase, a mode at 0 stays at 0, and from there the ring decays at the mode's own rate (`dmul`), as after the window before. The onset and re-hit gains apply on both sides as they did. It was also what a strike leaving the shared bloom did (decision 28, rule 8, `bloomLeave`; removed by decision 33). It replaces the edge tail's carried gain (`b3c99b3`, `tailIntoRing`): the tail's gain is part of what each mode plays.
    - **Which strikes.** Every envelope strike, on the edge's envelope data or a slot's own (decision 25), twins from their own levels. The windows: STINE FLAT RIDE 30 s; SWISH and HAMMERED THIN RIDE 20 s; NOVA RIDE 15.5 s (its BOW2 10.1 s); EXTRA PAPER THIN 24" 14.2 s; CRASH 18" 11.4 s; RAVEN 9.2 s; CRASH 16" 8.9 s; DARK CRASH 18" 7.6 s; the archived SMOKE FLAT RIDE 10 s; times the ring length's stretch of the window (up to 2). Not the hi-hat, whose strikes end with their envelope; no other preset has a window.
    - **A frame restart due there.** On presets with the 20 ms frame-decay restart the window ends on a frame boundary, where the window path would restart the in-frame decay. The ring takes the in-frame decay before the restart, so it continues from the last block's end.
    - **Before a window ends** every preset plays bit for bit as before; after it, by design, the ring differs.
    - **Forced merges** (pool full, no settled pair: the two oldest strikes merged and their envelopes dropped, `mergeComponents`) still hand the pair over to the sum of their own rings, which come back the same way. Not changed here; on `ride40` (40 EDGE hits 0.25 s apart, 0.55 and 0.7 in turn, HIT VARIATION off), at each of the 16 forced merges: the pair's rings against what the pair played, over every mode, median +1.6 dB, at most +20.1 dB on STINE FLAT RIDE (CRASH 18" +2.1, +15.2 dB); what the rings bring back above what the pair played, against what the whole cymbal plays then, median −13.0 dB, at most −11.7 dB (CRASH 18" −33.2, −29.5 dB). MERGE FADE changes how the merge is crossed (over one block), not what the rings bring back: the same figures with it on. Since decision 31 a forced merge first hands each envelope strike of the pair over by this rule, so nothing comes back.
    - **Cost.** One multiply per mode, once per strike; a ring that starts lower is dropped sooner. Nothing allocated.
    - **Checks** (in memory, x86 Linux, 44.1 kHz; scratch harnesses, nothing written):
      1. **No jump.** A lone EDGE at 1.0 and 0.5 on every preset with envelope data, and BOW2 on NOVA RIDE, HIT VARIATION off: at the control point where the window ends every mode's amplitude equals the last block's end, bit for bit, and no mode comes back from 0 (on `be0eb7c` 10–785 modes came back, per mode up to +77 dB). The output's RMS over 0.2 s before → after the window's end at EDGE 1.0, re the strike's peak: STINE FLAT RIDE −84.5 → −85.8 dB (on `be0eb7c` → −99.8), EXTRA PAPER THIN 24" −72.3 → −75.4 (→ −62.1), CRASH 16" −89.6 → −90.0 (→ −75.5), CRASH 18" −94.4 → −94.5 (→ −72.3), NOVA RIDE −81.8 → −88.0 (→ −114.5), DARK CRASH 18" −82.5 → −83.3 (→ −58.2), RAVEN −75.5 → −78.6 (→ −74.9); SWISH, HAMMERED THIN RIDE and SMOKE FLAT RIDE are silent there and stay so (on `be0eb7c` a ring came back, 85–132 dB under the peak). What falls after the window's end is the ring taking its own decay rate, faster than the envelope's last frames.
      2. **RING LENGTH 0.5 and 2.0** (windows up to 60 s on STINE FLAT RIDE) and **DOUBLETS at 100 %** (the three rides, EDGE 1.0 and 0.5, twins included): the same, bit for bit at the hand-over.
      3. **Bit for bit before the first window end**, against `be0eb7c`, in 467 sequence runs: the six refit presets, NOVA RIDE (BOW2 included), DARK CRASH 18" and RAVEN, on #96's six sequences and long ones (`rehit_long`, `four_edges_long`, `ladder_edge`), each run on until every strike has reached its window's end; every switch off and with each of ZERO START, MERGE FADE and SHARED BLOOM on; DOUBLETS at 100 % on the three rides; HI-HAT bit for bit throughout. The 62 reference figures of decision 29 stay within ±0.00 dB.
      4. **In sequences**, at each window end (about 1,100 plain ones and 600 strikes leaving the shared bloom): the ending strike's own per-mode step, against what its window path played at the last block's end, is at most 1.3·10⁻⁷ of its largest mode. The output's sample-to-sample step over that control block is at most 3.1–8.3× its typical movement on seven presets, within their ordinary blocks (p99 up to 6–7×); on `be0eb7c` 28–12,600× at the same points. Larger only where other strikes' 20 ms frame steps fall on the same boundary, as at every frame boundary there: EXTRA PAPER THIN 24" once 27× (`crescendo` with ZERO START, 77 dB under the peak; `be0eb7c` 20×), SWISH up to 103× (90–109 dB under the peak, where the typical movement is tiny; its ordinary blocks reach 24× at p99; `be0eb7c` up to 9,700×).
      5. **SHARED BLOOM's leave** (rule 8, unchanged) continues within 1.2·10⁻⁷ as well, except on SWISH `ride40`, where a leaving strike steps by up to 8 % of its largest mode (1.5× the typical movement), on `be0eb7c` too. Not changed here.
      6. "Edge ring kept" (`tools/cymbalis_edgering`, 46 cases), the edge attack check (`tools/cymbalis_edgeclick`) and NOVA RIDE bow shoulder v2 against `19479a4` (`tools/cymbalis_identity/run.sh --nova-bow-shoulder-v2`) pass.
31. **A forced merge hands its envelope strikes over first** (2026-12-03, the third commit of #99; the drone the project session heard on SWISH with its data version 3). When 24 strikes ring and no two have settled, a new strike merges the two oldest that are not pending and drops their envelopes (`allocateComponent`, `mergeComponents`). The merged strike played the sum of the pair's own free rings: for an envelope strike that is its own decay from the strike, whatever the envelope had brought each mode down to, so tones the envelope had silenced came back, as at a window's end before decision 30. Loudest on SWISH since its data version 3 (bow and bell ring times toward the captures, the edge held): dense EDGE playing left a drone at 283–356 Hz, on `ride40` 23.8 dB above a pool that never fills in that band, its whole tail 7.8 dB above.
    - **The rule.** In a forced merge, after MERGE FADE has copied the pair to its spares and before `mergeComponents`, each of the two that follows an envelope (`envOn`) and is not joined to the shared bloom (since decision 33, which removed the bloom: each that follows an envelope) is handed to its ring by decision 30's rule (`envelopeHandOver`) at the new strike's sample (engine time `timeBase_ + baseSample_ / sr_`, as `bloomLeave` takes it there), and its envelope ends (`envOn` cleared). The merge then adds what each mode plays: the merged strike continues from the pair's level and phase there, at each mode's own rate, and a mode the envelope had brought to 0 stays at 0. The edge tail's gain (decision 29) is part of what is handed over.
    - **Not changed.** MERGE FADE's spares (copies of the pair as it was: they fade out what it played); SHARED BLOOM's rules 8 (a joined strike leaves the bloom first, by `bloomLeave`) and 9 (two joined strikes merge inside the bloom), both gone with decision 33; a merge of two settled strikes (nothing to drop); a pair without envelopes; the "reuse the oldest" path; the hi-hat, whose pool never merges.
    - **Where it plays.** Only when the pool is full with no settled pair: dense playing with envelope strikes, on every preset but HI-HAT. Lone strikes and playing that never fills the pool play bit for bit as before. Nothing in the bake format, saved state, parameters, MIDI, UI or threading changes.
    - **Cost.** Decision 30's hand-over: the envelope level at that sample (`envelopeModes`, as a control block reads it) and three multiplies per mode, for at most two strikes per forced merge; nothing allocated. `cymbalis_bench` (x86 Linux, 10 strikes a second through every row, 20 s, the smallest of five interleaved runs on one core, % of a core, `fed5d60` → the rule; every preset, and DOUBLETS at 100 % on the three rides): −0.42 to +0.39 at 44.1 kHz, −0.24 to +1.11 at 96 kHz, the benchmark's noise (NOVA RIDE's five runs at 96 kHz spread from 17.7 to 22.2). The instruction counts (callgrind, 10 s) move by +0.012 % at most: NOVA RIDE at 96 kHz 20,682.6 M → 20,683.5 M, EXTRA PAPER THIN 24" with DOUBLETS at 100 % 6,297.3 M → 6,298.1 M, STINE FLAT RIDE and SWISH at 44.1 kHz within 0.0001 %.
    - **Checks** (in memory, x86 Linux, 44.1 kHz, every switch off unless named, HIT VARIATION as baked; scratch harnesses, nothing written). `ride40`: 40 EDGE hits 0.25 s apart, 0.55 and 0.7 in turn, its tail 10.5–14 s; `dense40`: the same at 1.0; `roll32`: 32 EDGE hits 60 ms apart, 0.5 rising to 0.7, its tail 2.3–6 s. They force 16, 16 and 8 merges, with 17, 17 and 9 hand-overs.
      1. **Bit for bit without a hand-over**, against `fed5d60`: lone strikes on every preset (15 each, HI-HAT 21), and 18 sequences on each of the ten presets and on SWISH and STINE FLAT RIDE with their data version 2 (#96's six, the long ones, `roll24`: 24 hits, the pool just full, `edge_bowride` and `all64` with up to 40 settled merges). Every run without a forced hand-over is bit for bit (169 of 216); the 47 that differ are exactly those with one (`ride40`, `dense40`, `roll32` and `ride60` on every preset but HI-HAT; `all64` on CRASH 18", EXTRA PAPER THIN 24" and NOVA RIDE). HI-HAT is bit for bit in all 18. `tools/cymbalis_identity/run.sh` against `fed5d60` differs on every preset but HI-HAT, as it should: its dense sequence (a strike every 24 ms through every row for 5 s) fills the pool, with 52 forced merges and 35 hand-overs on CRASH 16", CRASH 18" and EXTRA PAPER THIN 24" and 12 merges and 24 hand-overs on the others; with the cascade and both dampings on, which keep the pool from forcing a merge there, it is bit for bit on every preset. NOVA RIDE, which `run.sh` leaves to its bow shoulder check: 185 forced merges and 74 hand-overs in that sequence (95 and 74 with the mechanisms on); its bow shoulder check (`run.sh --nova-bow-shoulder-v2` against `19479a4`) now compares its rows in turn bit for bit up to the first strike that finds the pool full and reports them from there ("NOVA RIDE bow shoulder v2", "Checks").
      2. **Tails as without forced merges**, against the same engine with a 64-slot pool, the tail's level on `ride40` / `roll32` / `dense40` before → after: SWISH +7.8 / +16.0 / +8.2 → −0.1 / −0.0 / −0.1 dB; STINE FLAT RIDE +3.0 / +9.5 / +4.2 → −0.0 / +0.0 / +0.0; on `roll32` HAMMERED THIN RIDE +5.6 → −0.0, EXTRA PAPER THIN 24" +2.8 → −0.0, CRASH 18" +1.2 → −0.0, DARK CRASH 18" +1.0 → −0.1, CRASH 16" +0.5 → −0.0. After, every run is within −0.13 / +0.21 dB. NOVA RIDE keeps about +0.2 dB (+0.17 / +0.21 / +0.02; before +0.17 / +0.09 / +0.02): its merged strikes' decay, there without a hand-over too. The 283–356 Hz band in the tail: SWISH +23.8 / +36.4 / +26.1 → −0.9 / −0.2 / −1.1 dB; on `roll32` HAMMERED THIN RIDE +17.9 → −1.3, CRASH 18" +10.3 → −0.2, STINE FLAT RIDE +8.8 → +0.2. Peaks within 0.12 dB of the 64-slot pool's in every run (before up to 10.8 dB above: SWISH `roll32` +8.4 dBFS against −2.4).
      3. **#99's own figures.** Dense full-velocity playing (`docs/BUILDS.md`, "Refit data"): SWISH EDGE +2.7 → −1.6 dBFS, STINE FLAT RIDE EDGE −5.4 → −5.5, EXTRA PAPER THIN 24" EDGE −3.2 → −3.3; the other slots of the test unchanged. The output's step at a merge (the new strike with its coupling at 0 against no strike, `ride40`, the worst of 16, against the typical sample-to-sample movement): SWISH at the contact's end 7.1× → 0.1× with MERGE FADE off, 0.1× → 0.1× with it on; STINE FLAT RIDE at the strike 1.6× → 0.2× off (0.2× on); HAMMERED THIN RIDE 0.5× → 0.1×, EXTRA PAPER THIN 24" 0.5× → 0.2×; every other no larger than before.
      4. **With each switch on** (ZERO START, MERGE FADE, SHARED BLOOM, DOUBLETS at 100 %): tails within −0.25 / +0.22 dB of the 64-slot pool's (before up to +16.1 dB), peaks within 0.12 dB. Merge steps no larger than on `fed5d60`, but for DARK CRASH 18" with ZERO START and MERGE FADE off: 0.11× → 0.15×, as with MERGE FADE on (0.15×), within what strikes that merge nothing step (up to 0.2×). ZERO START's first sample: lone strikes bit for bit as on `fed5d60` (check 1); among 2,000 random overlapping strikes per articulation (no skip threshold), each strike's own first sample is unchanged on every row but five EDGE rows, the ones that hand over, where the worst falls (CRASH 16" 6.6 → 5.6·10⁻⁶ of the strike's peak, CRASH 18" 2.2 → 1.8·10⁻⁵, STINE FLAT RIDE 2.6 → 1.2·10⁻⁵, HAMMERED THIN RIDE 3.7 → 1.7·10⁻⁵) or rises within decision 29's bound (EXTRA PAPER THIN 24" 1.5 → 2.3·10⁻⁵; at most 3.6·10⁻⁵ there, the wander's share); DARK CRASH 18" and RAVEN stay exactly 0, SWISH and NOVA RIDE at most 1.2·10⁻¹⁸, as before.
      - **STINE FLAT RIDE's refit data version 3 was dropped afterwards** (2026-12-03, the owner's decision; `fed5d60` reverted on #99): STINE FLAT RIDE plays `main`'s data. The figures above that name it were measured with version 3. On `main`'s STINE data, the project session's scratch build of the same hand-over gives tails against no forced merges (`ride40` / `roll32` / `dense40`) of +3.1 / +10.5 / +4.2 → 0.0 / 0.0 / 0.0 dB.
      5. The 64 reference figures of decision 29 (lone strikes; peak, level and one-third-octave bands in four windows) within ±0.00 dB.
32. **Every mode's wander phase moves at every control block, ringing or not** (2026-12-03; the sizzle chain needs it). Decision 6 integrates each mode's wander phase W block by block with that block's depth and rate, but only while the mode rang. A mode that had dropped below the skip threshold kept the W of the latest strike, and at its next strike `cymbalWideAtStrike` caught it up in one step, W + wC · g · (cos φ(t) − cos φ(t_last)), with g the depth / rate of that moment and no in-block interpolation. So a mode's later wander depended on when it went quiet: anything that moves a drop-out (another level, another skip threshold, a mechanism that adds or takes energy) changed the phase of the modes a later strike wakes. That is why the sizzle chain's "off is off" failed on NOVA RIDE at about −57 dB (its cases B and F2, #81, shelved). Seven presets have wander: NOVA RIDE (depth 1.0, 1.5 Hz, its LF accumulator boosting the rate), and STINE FLAT RIDE, EXTRA PAPER THIN 24", CRASH 16", CRASH 18", SWISH and HAMMERED THIN RIDE (depth 0.5, edge depth 3.0, 7 Hz).
    - **The rule.** From the first strike after a bake is set, every mode with wander (wC ≠ 0) steps its LFO phasor and W at every control block with that block's depth and rate, whether it rings or not (`stepWander`). It is the arithmetic the ringing modes had, now kept per mode (in mode order) and run by one loop for ringing and silent modes alike, so both round the same way. At a strike every such mode takes W where its oscillator would be (the in-block interpolation, as ringing modes did). A free start restarts every such mode's phasor and W from the closed form (decision 6), not only the ringing ones'. A wander change from the Tuning window (`applyPendingWander`) takes every stepping mode's W. W is then a function of the cymbal-wide history alone: time, strikes and tuning changes.
    - **Unchanged.** The time origin (plugin load, decision 2), the LFO tables and the strike-phase random sequence. The contact phase (no control blocks run in it: every mode follows the closed form from the strike, as before). Before the first strike every mode is silent and follows the closed form from t = 0, the same for all, so a lone strike plays bit for bit as before.
    - **What changes.** Presets without wander (DARK CRASH 18", RAVEN, HI-HAT): nothing, bit for bit in every sequence. Presets with wander: lone strikes bit for bit; a sequence bit for bit up to the first strike that couples into a mode that was silent, after which that mode's phase comes from the full history. The same holds with ZERO START, MERGE FADE, SHARED BLOOM or DOUBLETS on.
    - **Cost.** Each silent mode with wander now takes one complex rotation per control block, and on NOVA RIDE, while its LF accumulator moves the rate, the new LFO step as well (its series per mode; the ringing modes took it before). From the first strike on, on a bake where every mode has wander (all seven), every mode steps, so `stepWander` runs them in one loop with nothing to test (`stepWanderAll`), kept scalar on clang (the plugin's compiler): on arm64, which fuses a product into an add (`-ffp-contract=fast`), its vector form fused the other product of cr·qr − ci·qi than the scalar code the ringing modes took before, which moved a wander phase by a rounding step and NOVA RIDE's lone strikes with it (2–10 samples, −216.5 to −217.6 dB re the peak, in the first CI run of check 5; x86 has no fused form, so it did not show there). A new rate takes the series for every mode in one such loop when the largest LFO step is within its range (rounding keeps the order, so then every mode's is); that loop stays vectorised, its steps having one product each, fused the same way in both forms. The arithmetic per mode is the plain loop's, so both give the same samples: bit for bit against it in every sequence and lone strike of checks 2 and 3, with each switch, at 96 kHz and with 37-sample host blocks. Silent, after one strike on every row (44.1 kHz, the best of five runs, % of one core): NOVA RIDE 0.23 while its LF rate moves (about 45 s), then 0.14 (`main` 0.05); STINE FLAT RIDE, EXTRA PAPER THIN 24" and SWISH 0.067 (`main` 0.030). Playing: `cymbalis_bench` (x86 Linux, 10 strikes a second through every row, 20 s, the smallest of five interleaved runs on one core, fifteen on NOVA RIDE; % of a core, `main` → the rule): NOVA RIDE 10.78 → 10.65 at 44.1 kHz and 18.73 → 18.01 at 96 kHz; the six refit presets −0.08 to +0.11 at 44.1 kHz and −0.10 to +0.53 at 96 kHz. That is the benchmark's noise: the presets without wander, whose path is unchanged, move by up to 0.11, NOVA RIDE's runs spread over about a point, and the silent stepping measured alone is 0.04–0.18 of a point.
    - **Checks** (in memory, x86 Linux, 44.1 kHz, 128-sample host blocks, scratch harnesses; nothing written):
      1. **Independence.** Two runs of the same strikes that differ only in when modes drop out: every skip threshold +10 dB, or one BOW strike (position 0.5, so no edge wander) at half the velocity, which on the six refit presets changes nothing cymbal-wide (NOVA RIDE's LF accumulator counts velocity, so there only the threshold). Sequences: a BOW strike, 3 s of silence, an EDGE strike; 40 BOW strikes 0.25 s apart at 0.55 and 0.7 in turn; and as controls `ride40` and an EDGE strike, 3 s, EDGE (envelope strikes keep every mode they can still give for their window, so in these two no mode drops at a different time). With the rule every mode's W is bit for bit the same at every strike, in every case, on all seven presets, also with ZERO START, MERGE FADE or SHARED BLOOM on and DOUBLETS at 100 % on the three rides. On `main` it is not: up to 0.079 rad on NOVA RIDE (the 40 BOW strikes, 3,297 mode-strikes), 0.0063 rad on SWISH, 0.0022 on STINE FLAT RIDE, 0.0020 on HAMMERED THIN RIDE, 5.8·10⁻⁴ on EXTRA PAPER THIN 24", and 4–7·10⁻¹³ rad on CRASH 16" and CRASH 18" (constant rate: only the rounding of the one-step catch-up).
      2. **Identity** against `main`: `tools/cymbalis_identity/run.sh` bit for bit on DARK CRASH 18", RAVEN and HI-HAT, with the cascade and dampings on too. NOVA RIDE separately (`run.sh` leaves it to check 5): its lone strikes below, and check 5. Every row of every preset struck alone at 0.3, 0.6, 0.9 and 1.0, at 0.25 s and at 1.7 s after load: bit for bit (416 cases, NOVA RIDE's 40 and HI-HAT's 56 included), also with each switch on.
      3. **Size** (the ten sequences below on each preset, against `main`; largest difference re the peak): it first appears at the first strike that couples into a silent mode, never before. The sequences: #96's six (`rehit`, `edge_ride`, `bow_edge`, `crescendo`, `ride40`, `roll32`), the 60-hit ride, EDGE 1.0 then EDGE 0.6 3 s later, BOW then EDGE 3 s later, and the 40 BOW strikes. NOVA RIDE: `rehit` −73.8 dB, `bow_edge` −70.8, `crescendo` −52.3, `roll32` −82.5 (from its 5th strike), EDGE then EDGE −63.1, BOW then EDGE −61.5, the 40 BOW strikes −68.4; `ride40`, the 60-hit ride and `edge_ride` bit for bit. SWISH: `bow_edge` −89.3, BOW then EDGE −84.7, the 40 BOW strikes −89.5. STINE FLAT RIDE: the 40 BOW strikes −103.2. HAMMERED THIN RIDE: `ride40` −130.1, `edge_ride` −129.7, the 40 BOW strikes −124.8. CRASH 16": `bow_edge` −151.8, BOW then EDGE −200.0. EXTRA PAPER THIN 24" and CRASH 18": bit for bit in all ten. Everything else bit for bit. In the dense sequence of `run.sh` (a strike every 24 ms through every row for 5 s, then strikes 0.4 s apart): CRASH 16" −77.0 dB, CRASH 18" −83.3, STINE FLAT RIDE −85.5, EXTRA PAPER THIN 24" −90.7, SWISH −132.1, HAMMERED THIN RIDE bit for bit; NOVA RIDE in check 5's sequences −45.0 to −46.6 dB. With MERGE FADE or SHARED BLOOM on the figures are about the same (NOVA RIDE −51.3 to −52.3 dB at most; EXTRA PAPER THIN 24" −130.5 with SHARED BLOOM); with ZERO START smaller (NOVA RIDE −112.6 dB at most), since a woken mode starts from its zero crossing there; with DOUBLETS at 100 % on the three rides STINE FLAT RIDE −103.1, HAMMERED THIN RIDE −124.0. Always from the first strike that wakes a silent mode.
      4. **The 64 refit reference figures** (lone strikes, decision 29; with #99's SWISH and STINE FLAT RIDE bakes): ±0.00 dB.
      5. **NOVA RIDE bow shoulder v2** (`run.sh --nova-bow-shoulder-v2` against `19479a4`): its lone cases bit for bit, as before. Its 11 s sequences (a strike every 24 ms for 5 s through the rows, then eight strikes 0.4 s apart) wake silent modes, so they differed from REF by −45.0 to −46.6 dB re the peak; the check compares them with the wander off on both engines (bit for bit, up to the pool's first fill since decision 31) and reports the difference with it ("Checks" under "NOVA RIDE bow shoulder v2").
      6. "Edge ring kept" (`tools/cymbalis_edgering`, 46 cases) and the edge attack check (`tools/cymbalis_edgeclick`) pass.
    - **The small-angle shortcut, per mode** (2026-12-03, with the rule). A ringing mode's oscillator step per control block takes exp(i d) for its wander phase's change d, and exp(i d / K) for the step per sample. Where d stays under 0.05 rad (`kSmallAngle`) a short series gives them; otherwise `std::cos` and `std::sin`, twice per block. That was decided once for the whole cymbal from its largest drift (`wanderSmall_`). With the refit presets' wander values (depth 0.5, edge depth 3.0) it failed already at a wander scale of 1, so every ringing mode took the library functions (decision 29, "The wander's cost"). Now each mode decides from its own bound, 2π · |drift · depth| · wander scale · K / sample rate (`updateWanderSmall`, at every free start and wander change; the bound does not depend on the rate). On the six refit presets the series now takes 91.9–98.3 % of the modes at a wander scale of 1 (BOW strikes; 92.6–98.7 % of the ringing mode-blocks over 40 BOW strikes), 28.7–38.0 % after an EDGE strike at 0.8 (scale 3.4) and 25.2–33.8 % at 1.0 (scale 4.0); over `ride40` (EDGE at 0.55 and 0.7) 33–44 %. Before, 0 % on all six. NOVA RIDE's whole cymbal was under the limit already, so its modes take the series as before.
      - **What changes.** The series and the library functions differ in their last bits, so the refit presets' samples change there; nothing else does. Against the rule alone: NOVA RIDE, DARK CRASH 18", RAVEN and HI-HAT bit for bit (every sequence and lone strike above); on the six refit presets lone strikes at most −152.2 dB re the strike's peak (1–20 of each preset's 40 cases differ at all), the eleven sequences (the ten above and a lone EDGE at 1.0) at most −150.1 dB re the peak (SWISH `ride40`). W is not touched: check 1 holds as before, W bit for bit in every case. The 64 reference figures stay ±0.00 dB; NOVA RIDE bow shoulder v2, "Edge ring kept" and the edge attack check pass.
      - **CPU** (`cymbalis_bench`, x86 Linux, 10 strikes a second through every row, 20 s, the smallest of five interleaved runs on one core, fifteen on NOVA RIDE; `main` / the rule / the rule with the per-mode shortcut, % of a core):

        | Preset | 44.1 kHz | 96 kHz |
        |---|---|---|
        | NOVA RIDE | 10.78 / 10.65 / 10.00 | 18.73 / 18.01 / 18.33 |
        | STINE FLAT RIDE | 4.52 / 4.49 / 4.32 | 7.45 / 7.50 / 7.10 |
        | EXTRA PAPER THIN 24" | 4.38 / 4.37 / 3.88 | 7.34 / 7.35 / 6.91 |
        | CRASH 16" | 4.45 / 4.38 / 3.91 | 7.29 / 7.23 / 6.72 |
        | CRASH 18" | 4.39 / 4.31 / 3.96 | 7.32 / 7.59 / 6.99 |
        | SWISH | 4.66 / 4.61 / 4.21 | 7.71 / 7.61 / 7.09 |
        | HAMMERED THIN RIDE | 3.90 / 4.01 / 3.65 | 6.24 / 6.77 / 6.25 |
        | DARK CRASH 18" (no wander) | 3.42 / 3.41 / 3.39 | 6.23 / 6.30 / 6.24 |
        | RAVEN (no wander) | 3.52 / 3.44 / 3.44 | 6.41 / 6.30 / 6.27 |
        | STINE FLAT RIDE, DOUBLETS 100 % | 5.00 / 5.06 / 4.75 | 8.30 / 8.21 / 7.71 |
        | EXTRA PAPER THIN 24", DOUBLETS 100 % | 4.93 / 4.88 / 4.30 | 8.32 / 8.51 / 7.55 |
        | HAMMERED THIN RIDE, DOUBLETS 100 % | 4.45 / 4.31 / 4.13 | 7.39 / 7.13 / 6.82 |

        On the refit presets the per-mode shortcut takes 0.17–0.58 points off the rule alone at 44.1 kHz and 0.31–0.96 at 96 kHz (4–12 %). NOVA RIDE and the presets without wander take the same path as before; their differences are the benchmark's noise (NOVA RIDE's runs spread over about a point).
    - **Against `main` after #99** (2026-12-04, re-measured at `ddda27b` once #99 was merged in: decision 31's forced-merge hand-over and SWISH's data version 3; STINE FLAT RIDE's data as before; the same scratch harnesses, x86 Linux, 44.1 kHz, 128-sample host blocks):
      1. **Independence:** every mode's W bit for bit at every strike, in every case, on all seven presets, also with ZERO START, MERGE FADE or SHARED BLOOM on and DOUBLETS at 100 % on the three rides. On `main` up to 0.079 rad on NOVA RIDE, 0.0022 on STINE FLAT RIDE, 0.0020 on HAMMERED THIN RIDE, 5.8·10⁻⁴ on EXTRA PAPER THIN 24", 2.9·10⁻⁴ on SWISH (0.0063 with its data version 2) and 5–7·10⁻¹³ rad on CRASH 16" and CRASH 18".
      2. **Identity:** `run.sh` bit for bit on DARK CRASH 18", RAVEN and HI-HAT, with the cascade and dampings on too; DARK CRASH 18" and RAVEN bit for bit in all eleven sequences of check 3 (with a lone EDGE at 1.0); the 416 lone strikes bit for bit with the rule alone.
      3. **Size,** the rule alone against `main`: as in check 3 (NOVA RIDE `roll32` −82.4 dB), but for SWISH with its data version 3: `bow_edge` −115.2 dB, BOW then EDGE −87.6, the 40 BOW strikes −121.4. EXTRA PAPER THIN 24" and CRASH 18" bit for bit in all ten. In `run.sh`'s dense sequence (with the shortcut): CRASH 16" −77.4 dB, CRASH 18" −82.4, STINE FLAT RIDE −84.9, EXTRA PAPER THIN 24" −88.1; SWISH and HAMMERED THIN RIDE bit for bit (SWISH −131.6 dB with the cascade and dampings on). NOVA RIDE in check 5's sequences −45.5 to −49.4 dB (HIT VARIATION off and on); against REF (`19479a4`, without decisions 31 and 32) −105.3 to −130.1 dB up to the pool's first fill and −14.6 to −15.1 dB from it.
      4. **Decision 31 holds with the rule:** on `ride40`, `roll32` and `dense40` every preset but HI-HAT keeps its tail within −0.13 / +0.21 dB of the same engine's with a 64-slot pool (NOVA RIDE +0.17 / +0.21 / +0.02, as on `main`), and its peak within 0.12 dB; the same as `main` to 0.01 dB in every run.
      5. **The 64 refit reference figures:** ±0.000 dB against `main` (peak, level and every band), SWISH's version 3 included.
      6. **The shortcut against the rule alone:** NOVA RIDE, DARK CRASH 18", RAVEN and HI-HAT bit for bit; on the six refit presets lone strikes at most −152.2 dB re the strike's peak, the eleven sequences at most −146.3 dB re the peak (SWISH `ride40`).
      7. NOVA RIDE bow shoulder v2 passes (e. Phases 1.8–2.1 dB); "Edge ring kept" (46 cases) and the edge attack check pass.
      8. **CPU** (`cymbalis_bench`, as above; `main` at `ddda27b` → this, % of a core):

        | Preset | 44.1 kHz | 96 kHz |
        |---|---|---|
        | NOVA RIDE | 10.25 → 9.82 | 18.24 → 17.49 |
        | STINE FLAT RIDE | 4.56 → 4.39 | 7.64 → 7.01 |
        | EXTRA PAPER THIN 24" | 4.36 → 3.86 | 7.38 → 6.68 |
        | CRASH 16" | 4.45 → 3.92 | 7.24 → 6.74 |
        | CRASH 18" | 4.33 → 3.87 | 7.35 → 6.77 |
        | SWISH | 4.63 → 4.28 | 7.59 → 7.24 |
        | HAMMERED THIN RIDE | 3.92 → 3.67 | 6.37 → 6.16 |
        | DARK CRASH 18" (no wander) | 3.35 → 3.40 | 6.35 → 6.22 |
        | RAVEN (no wander) | 3.46 → 3.48 | 6.30 → 6.38 |
        | STINE FLAT RIDE, DOUBLETS 100 % | 4.81 → 4.54 | 8.20 → 7.72 |
        | EXTRA PAPER THIN 24", DOUBLETS 100 % | 4.94 → 4.42 | 8.30 → 7.56 |
        | HAMMERED THIN RIDE, DOUBLETS 100 % | 4.66 → 4.10 | 7.48 → 6.89 |

        Lower on every preset with wander (0.25–0.56 points at 44.1 kHz, 0.21–0.74 at 96 kHz); the two without wander, whose path is unchanged, move by up to 0.13 either way (the benchmark's noise).
33. **SHARED BLOOM removed** (2026-12-03, the owner's decision). Decision 28's bloom state is gone with its switch, so every edge strike follows its own envelope for its whole window, as every bake played it (they all had the switch off). Nothing that plays changes.
    - **What went.** In `FastEngine`: the bloom's strike, merge, leave and pair-merge paths (`bloomStrike`, `bloomMergeNow`, `bloomLeave`, `bloomMergePair`, `bloomBlock`, `bloomModesAt`) with their tables, the coupling part (`bloomCouplingTable`) and the joined strikes' fields. In `allocateComponent`, decision 28's rules 8 and 9 (a joined strike leaving before a forced merge; two joined strikes merging inside the bloom), so a full pool takes the free slot, the settled pair, the forced merge of the two oldest or the oldest, as before decision 28. Decision 31's hand-over in a forced merge loses its bloom condition: every envelope strike of the pair is handed over. At a window's end the leave branch: every envelope strike takes `envelopeHandOver` (decision 30). The edge tail's shared time base (`tcShared`, the tail grid, `kTailGlideS`): a strike keeps only its own (`tcOwn`). The bloom's profile counters (`EngineProfile`). In the tuning: `cymbal.edgeSharedBloom`, `kSharedBloomKey`, the SHARED BLOOM row of the TUNING page and the processor's coupling-table hand-over. In the tools: `cymbalis_bench --bloom` (`Bloom.cpp`), the mouse test's bloom step and `tools/apply_tuning.py`'s key. In the build: the SHARED BLOOM CPU step.
    - **What stays.** Python's HF bloom bank (`hf_bloom_*`, `edge_bloom_boost`; not ported, the note in `Bake.cpp`) and the drawing's glow, which share only the word.
    - **Old files.** `edge_shared_bloom` is read and ignored wherever a tuning is read: a tuning file (the TUNING page's LOAD...), a session (`readTuningState`, the same reader), a bake's tuning block and `tools/apply_tuning.py`'s input, which also drops it from the bake's block. It is never written (`kRemovedCymbalKeys` in `Tuning.h`, `REMOVED_KEYS` in the tool). A file saved with it on loads without a message and plays as with it off.
    - **Checked** (in memory, x86 Linux; scratch harnesses, nothing written). `cymbalis_identity` against `main` (`ddda27b`, with decision 31) with `main`'s switch read as off, its value in every bake: every preset, HI-HAT included, at 44.1 and 96 kHz with 128- and 64-sample blocks, with the bake's tuning and with the cascade and both dampings on, bit for bit (80 cases; NOVA RIDE alone too); again with test bakes that switch ZERO START on (80), MERGE FADE on (80) and DOUBLETS to 100 % on STINE FLAT RIDE, HAMMERED THIN RIDE and EXTRA PAPER THIN 24" (24, twins built), bit for bit. Each switch changes those runs' output against the plain bakes (MERGE FADE from the first forced envelope merge, 0.58–2.74 s in; never on HI-HAT), so they test its paths. The forced merges, where decision 31's hand-over now runs without its bloom condition, counted by a scratch harness against the same `main` on the plain bakes, the MERGE FADE and the DOUBLETS test bakes, with the bake's tuning and with the mechanisms on, at both rates and block sizes: bit for bit in all 552 cases. `cymbalis_identity`'s sequence forces 52 merges, 35 of them with an envelope strike, on CRASH 16", CRASH 18" and EXTRA PAPER THIN 24", 12 and 12 on the other cymbals and 185 and 74 on NOVA RIDE (with the mechanisms on none, but 95 and 74 on NOVA RIDE); 32 EDGE hits 60 ms apart force 8, 40 EDGE hits 0.25 s apart 16, each with an envelope strike, on every cymbal (with the mechanisms on none, but 9 on SWISH's 32); HI-HAT never merges. With MERGE FADE on, every forced merge fades. A tuning file as the TUNING page saves it, with `edge_shared_bloom` added as true and as false (in `cymbal` and `effective`), loads on every preset without a message, to the same values, and plays bit for bit as the file without it; so does each bake with the key in its tuning block, and `tools/apply_tuning.py` writes the same bake from either. An unknown key is still refused. CPU (`cymbalis_bench`, 10 strikes a second, 20 s, the smallest of five interleaved runs on one core): the nine cymbals and HI-HAT at 44.1 and 96 kHz within 0.95–1.05× of `main` before #99 (`a069138`; mean 1.00×), timing noise; callgrind (5 s at 44.1 kHz) counts 1.3 % fewer instructions on NOVA RIDE and 4.0 % fewer on STINE FLAT RIDE. After #99 was merged in, CRASH 16", NOVA RIDE, STINE FLAT RIDE and SWISH at both rates within 0.94–1.05× of `ddda27b` (the smallest of three runs). After #100 was merged in (decision 32), `cymbalis_identity` against `main` (`53b6494`) with its switch read as off: the same runs again bit for bit (the plain bakes, the ZERO START, MERGE FADE and DOUBLETS test bakes, each with the bake's tuning and with the mechanisms on; 264 cases, and NOVA RIDE alone).
34. **The sizzle chain on six presets, off by default** (2026-12-04, the owner's decisions for the port of #81; "Sizzle chain" below has the model, the checks and the figures). A bead chain on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH, RAVEN and 24" EXTRA PAPERTHIN RIDE: a sizzle on the cymbal's own modes from 3.5 to 16 kHz, driven by the plate's displacement, and a slight damping of every ringing strike while it is on (`plugin/dsp/SizzleChain.*`, inside each cymbal's `FastEngine`).
    - **What the owner decided.** Its eight values are tuning values, not host parameters. Their defaults are #81's except EDGE DRIVE +4 dB (was +6) and VELOCITY EFFECT 1.25 (was 1.00). The chain is off by default on all six, and off it plays exactly as without it. Its switch is session state (`chain_<preset id>`, written only while on).
    - **The data.** Each of the six bakes has a `chain` block, the seed and `ref_ms`, re-measured on today's bakes (`docs/BUILDS.md`, "Sizzle chain"). A bake without the block builds no chain: every other preset, and every preset with the block taken out, plays bit for bit as before (`tools/cymbalis_identity/run.sh` against `main`, 20" MEDIUM NOVA RIDE included).
    - **With today's engine.** SHARED BLOOM is gone (decision 33) and its paths are not ported. The damping follows the switch (#81) and fits decisions 29–31, `mergeComponents`' energy-weighted rates, MERGE FADE's spares and DOUBLETS' twins (each in "The port onto today's engine", below). Decision 32 makes off off on 20" MEDIUM NOVA RIDE too.
    - **Three check criteria changed** (case D's no-chain control, the fade window's right channel at small blocks, and a right-channel +0 against −0 counted as the same value; "Off is off", below): the owner to confirm.
35. **An entry's own mode weights and ring times** (2026-12-05, the owner's decision "A" for 20" THIN FLAT RIDE's rim strike; "Rim strike" below has the data, the route and the checks). An entry may carry `own_modes`: some of the bank's modes and, per velocity row, each one's coupling weight and ring time. A strike on such an entry couples only those modes, each with its own weight in place of the bank's excitation (`excNorm`), and rings each at its own time in place of the bank's T60. Between two rows the weights interpolate in dB and the ring times in log; outside the rows the end row holds. Everything else of the entry acts as on any strike: its velocity law, position weight, level trim, velocity curve, brightness, excitation band gains, attack band gains, onset shift and stick click. Only `FastEngine` has it (`ownWeights`, `ownDecay`, `ownChain`); the loader reads the block (`OwnModes`, `Bake.h`).
    - **The ring lengths act on it.** `ring_length` and `ring_length_bands` scale the own times as they scale the bank's. Each listed mode's factor on the bank's decay rate, T60 before the ring lengths / own time, sits in the strike's per-mode decay (`epsK`), so a ring-length change while it rings (`applyDecay`, `setDecay`) keeps its own rates and never resets them to the bank's. A twin (DOUBLETS) rings at its parent's own time.
    - **So do the dampings.** The re-hit damping, the loud-band damping, the cascade, the sizzle chain's damping and a forced merge act on it as on any strike. The chain's step uses the lanes' own rates (`ownChain`).
    - **Why not envelope data (decision 25).** An envelope gives every mode of a band one level curve. The rim strike's main modes die in 0.6 s at velocity 0.6, while ring modes in the same bands ring 1.4–6 s, so under one curve per band the main modes rang on the slow tail. Its seven reference strikes (data version 1) missed by up to +7.7 dB in a band, against a limit of 0.5 dB. With its own modes they pass at 0.00 dB, as data version 2's and version 3's do.
    - **Off is off.** The new code runs only for an entry with the block, outside the existing loops: one pointer chosen before the coupling loop, one loop after the strike's decay is set, one after the chain's step. Every other entry and preset plays bit for bit (`tools/cymbalis_identity/run.sh` against `main`), 20" THIN FLAT RIDE's other entries included. On arm64 the compiled strike keeps main's floating-point operations in the same order (clang 18, the plugin's flags, generic and Apple M1).
    - **Cost.** None while it rings. A strike on such an entry costs two `exp` per listed mode (809 on the rim strike since its data version 3, 676 in version 2, 62 in version 1).
    - **Merge impact.** The kit's engine and loader must carry an entry's own mode weights and ring times: the optional `own_modes` block, read per entry, and the three steps above in the strike.

36. **Stereo decisions from #110's build** (2026-12-07, the owner's, from listening to #110's build; each part below is one commit of #110, revertable on its own).
    - **The STEREO section leaves the TUNING page; its values become engine-only** (2026-12-08). The page's PAN and WIDTH band rows (`stereo_pan_bands`, `stereo_width_bands`), the overall width (`stereo_width`), their resets and the group's header are gone (`Group::stereo`, the band rows' pan display and CENTRE button with it). The engine keeps `panBands`, `widthBands`, `stereoWidth`, `stereoGains`, SPACED STEREO's width scaling, the loader's `stereo` block and `outputTargets` unchanged ("Engine-only stereo values" under decision 19).
      - Tuning files and sessions no longer write the three keys and ignore them on load (`kEngineOnlyCymbalKeys`), keeping the bake's values; `tools/apply_tuning.py` ignores them in a file, with a note where they are not centre and 100 %, keeps a bake's own and no longer writes the bake's `stereo` block from a file. No bake has stereo values or a `stereo` block, so nothing plays differently.
      - **Checked:** off is off against `main` as for the high-pass below (72 cases, unchanged by this part); a session or file with non-default stereo keys loads with the bake's values and no message, saving writes none, and `apply_tuning.py` notes them and leaves the bake's block as it was.
    - **The right-channel high-pass is removed** (2026-12-08). Python's render filters the right channel alone at 120 Hz (line 703, f.10), and decision 19 kept it as a tuning switch and frequency, on at 120 Hz by default. It has no physical reason to act on one side only, and with SPACED STEREO on it pulls the lowest octaves apart again: on 20" THIN FLAT RIDE at velocity 0.7, BOW / EDGE, 70–141 Hz, the left/right likeness was −0.05 / 0.28 with it on and 0.98 / 0.93 off, the mono loss −3.2 / −2.0 dB on and −0.1 / −0.2 dB off (the project session's figures).
      - `FastEngine` plays both channels as it renders them: the filter, its coefficient ramp and on/off crossfade, its state and its `setTuning` branch are gone, and so is the constructor's check that the bake's `hp_sos` is a 120 Hz Butterworth (the bake format keeps `hp_sos`). The profiler's last part is the output gain alone (`outputGain`). `Engine` (`plugin/dsp/Engine.cpp`), the C++ port of the Python render, keeps its line-703 filter as the record of the port, with a comment: only `tools/cymbalis_render` plays it; nothing the plugin plays goes through it.
      - `right_highpass` and `right_highpass_hz` are removed values (`kRemovedCymbalKeys`, with SHARED BLOOM's): sessions, tuning files and bake tuning blocks that hold them load and ignore them, and nothing writes them; `tools/apply_tuning.py` ignores them in a file, with a note. `CymbalTuning`'s `highPassOn` and `highPassHz` are gone, with their TUNING row, field and range checks. No bake has them.
      - **Off is off:** the engine plays as `main` (`0be16d7`) played with `right_highpass` false, bit for bit: `tools/cymbalis_identity/run.sh`, which now builds its reference engine with the high-pass off (its reads of the two removed values replaced by off and 120 Hz, so an older reference still builds), every preset at 44.1 and 96 kHz, 128- and 64-sample blocks, with the bake's tuning and with the cascade and both dampings on (72 cases).
      - **The checks lose the filter's allowances.** The sizzle chain's off-is-off cases (`CymbalisChainOff`) allowed the right channel a trace below −90 dB after a switch-off fade, counted a right-channel +0 against −0 as the same value, and waited 2 s after the silence test in cases B and dense B; the identity tool's chain check (`run.sh --chain`) allowed the right channel the filter's memory for 50 ms after the fade. All of it is gone: both channels bit-identical after the fade, every bit compared, the second playing straight after the silence test. The reduced set passes (66 of 66 cases) and the full set runs with `full_tests`; `run.sh --chain`: after the fade 0 left, 0 right on all six.

    - **FIXED PHASES and SPACED STEREO on by default** (2026-12-08). Both test switches stay, on by default on every preset, so off is one click away and plays the old behaviour bit for bit ("FIXED PHASES" and "SPACED STEREO" above). No bake data changes: `CymbalTuning`'s `fixedPhases` and `spacedStereo` default to true, so a bake's tuning block without the key gives on (none of the nine has one).
      - **Keys:** `fixed_phases` and `spaced_stereo` are always written, true or false, in `cymbal` and in `effective`: tuning files, a session's stored tuning and, by `tools/apply_tuning.py`, the bake's tuning block. ZERO START and MERGE FADE keep their rule (written only when on). A tuning file, or a session's stored tuning, without one loads it off: it was made before the default went on, with the switch off. A session with no stored tuning (the preset as baked) gets on. `apply_tuning.py` with a file without one leaves the bake's value and prints that the file didn't say; a file with it sets it.
      - **The tools follow:** `tools/cymbalis_identity/run.sh` plays the working tree with both switches off (`loadBakeSwitchesOff` in `check.cpp`); `CymbalisChainOff`'s switch configuration "SPACED STEREO" becomes "FIXED PHASES and SPACED STEREO off", the bake's switches now being on; `cymbalis_bench --switches-off` replaces `--spaced` (CI: every preset with both off, and the six with the chain on); the mouse test's `fixedphases` and `spacedstereo` steps expect on, off, on, and 14" HI HATS' `spacedstereo` step runs after `hihatvalues`, so that the session stores the preset's tuning (it stores none for a preset as baked).
      - **Checked** (2026-12-08, in memory, x86 Linux; scratch harnesses, nothing written):
        1. **Off is off:** `run.sh` with both switches off against `main` (`0be16d7`) with `right_highpass` false: every preset at 44.1 and 96 kHz, 128- and 64-sample blocks, with the bake's tuning and with the cascade and both dampings on, bit-identical (72 cases).
        2. **The rules:** a new processor has both on for all nine presets; a file at the defaults writes both true, one at off both false, in both blocks; a file without them loads both off, with them as written; the engine-only stereo keys and the removed high-pass keys are still ignored. Sessions: no stored tuning loads on and saves none; stored tuning without the keys loads off and saves false; switched off, stored false, reopened off; back to the bake's, no stored tuning, reopened on. Bake blocks without the keys give on, with false off. `apply_tuning.py`: a file without the keys on a bake at on writes true and true with two notes, on a bake whose block says false keeps false; files with false, true or one of each write them as given; applying a file twice gives the same bake; against the tool before this part, only the two keys are added to the block.
        3. **Jump and likeness with the new defaults** (the project session's measure: ten hits at 0.7, 6 s apart, the 15 third octaves from 283 Hz to 9 kHz, 0.1–0.9 s after each hit): the jumping on 20" THIN FLAT RIDE's EDGE 0.546 → 0.232 dB, BOW 0.369 → 0.089 dB, 14" HI HATS' TIP closed 0.886 → 0.043 dB (both off → both on; FIXED PHASES alone 0.250, 0.078, 0.033; SPACED STEREO alone 0.506, 0.317, 0.712). The left/right likeness at 70–141 Hz 0.05–2.0 s after the 0.7 hit of a velocity ladder: BOW 0.97, EDGE 0.99, mono loss −0.1 dB on both (both off 0.64 and 0.99, −0.9 and −0.1 dB); at 141–283 Hz 0.90 and 0.95 (both off −0.03 and −0.24); 14" HI HATS' TIP closed 0.98 at 70–141 Hz (both off −0.69, −8.1 dB in mono).
        4. **No clicks:** each switch, and both together, flipped both ways while two strikes ring, on all nine presets at 44.1 and 96 kHz with the chain off and, on the six with one, on (180 cases): bit for bit until the switch; after one control block (and the chain's 3 ms) exactly what plays with the new SPACED STEREO and the old FIXED PHASES (ringing strikes keep their start phases; FIXED PHASES acts from the next strike); the largest second difference around the switch no larger than without it.
        5. **CI's other engine checks with the defaults on:** the edge ring kept (`cymbalis_edgering`, 42 of 42) and the edge attack (`cymbalis_edgeclick`, all within their limits).
        6. **The sizzle chain off is off** with the defaults: the reduced set 66 of 66; with `--switches` (the reduced set's three presets, each also with ZERO START on, MERGE FADE on, FIXED PHASES and SPACED STEREO off, and DOUBLETS 100 % where it has doublet data) 308 of 308; the full set runs with `full_tests`.
      - **Merge impact:** a session saved by an earlier build with stored tuning (a preset changed on the TUNING page) opens with both switches off, as it played; one with no stored tuning plays the new defaults. Tuning files from before this part load with both off. A kit built on this engine plays both on unless its bake's tuning block or its own tuning says off.

37. **HIT VARIATION's stick scatter and brightness spread** (2026-12-08, the owner's decision, after hearing the project session's prototype: the scatter in inches, adjustable, as TUNING values for now; `docs/TUNING.md`, "Hit variation", has the values and the rules). Three cymbal-wide tuning values in the HIT VARIATION group, after VELOCITY SPREAD: STICK SCATTER (`hit_scatter_in`, 0–2.00 in, default 0), PLATE THICKNESS (`plate_thickness_mm`, 0.40–3.00 mm, default 1.00) and BRIGHTNESS SPREAD (`hit_brightness_spread_db`, 0–2.00 dB/oct, default 0). Not host parameters. They act only while HIT VARIATION is on (every bake has it on); at their defaults every preset plays bit for bit as before.
    - **Where.** `FastEngine::hitScatter(zone)`, called in `strike()` and `strikeHiHat()` while HIT VARIATION is on and STICK SCATTER or BRIGHTNESS SPREAD is above 0, after `varyHit` and after the start phases (drawn, FIXED PHASES or ZERO START), before any coupling. It multiplies each lane's `phaseCos_` and `phaseSin_` by its gain, so every coupling path reads it: the bank's, an entry's own modes (decision 35), NPZ and band-envelope (edge) strikes, the twins (DOUBLETS) and 14" HI HATS' strikes. The stick click doesn't read the phases, nor does the sizzle chain's own noise (the chain's drive follows the strike's coupling, as always). SPACED STEREO's per-side phases act at the output, on the lane's state (`outputTargets`), so a negative gain flips a lane on both sides alike and it keeps its place in the stereo image.
    - **The stream.** `scatterRng_`, a `Pcg64` seeded as `hitRng_` is, with constants of its own: two outputs of a copy of the bake's render stream (the strike-phase seed), XOR `0x5343415454455253` and XOR `0x85EBCA77C2B2AE63`, as its state, and (`0x27D4EB2F165667C5`, `0x94D049BB133111EB` | 1) as its increment. Each scattering strike draws three numbers, dx, dy and z in that order, each N(0, 1) by Box–Muller (`scatterGauss`: u₁ = 1 − U, u₂ = U, √(−2 ln u₁) cos 2πu₂, one number per two `nextDouble`); z is limited to ±3. No draw while both values are 0. The strike phases (`rng_`), POSITION and VELOCITY SPREAD's two draws (`hitRng_`) and the added modes' stream (`addRng_`) are untouched, so everything they play is as before. A value change doesn't reset the stream; a reload of the preset (a new engine) starts it from the seed again, so the same strikes after a load play the same sequence.
    - **The table, per lane, at load.** Every lane: the bake's modes in their order, then the twin lanes (a DOUBLETS change builds a new engine with its twins, and the table with it). `scatQ_` = √(ω / κ), with ω = `omega_` (rad/s; a twin's at its parent's frequency plus its split) and κ = √(E / (12 ρ (1 − ν²))) = 1097.8 m/s (bronze: E 110 GPa, ρ 8600 kg/m³, ν 0.34; `kPlateKappa`); the lane's bending wavenumber is q / √h. `scatCos_` and `scatSin_` = cos β and sin β, β = π · H(key ⊕ `0x77`), the direction of the lane's pattern at the strike point, in [0, π). `scatTan_` = tan ψ, ψ = (2 H(key ⊕ `0x99`) − 1) · 60°, where the strike point sits in the pattern, in [−60°, +60°]. key = (lane index + 1) × `0xD1B54A32D192ED03` (mod 2⁶⁴). H (`laneHash01`) is the murmur3 64-bit finaliser (xor-shift 33, × `0xFF51AFD7ED558CCD`, xor-shift 33, × `0xC4CEB9FE1A85EC53`, xor-shift 33), its top 53 bits + ½ over 2⁵³, in (0, 1). Nothing is drawn from a stream: the same on every load and on every machine. Four doubles per lane: 28.8 KB on a 900-lane preset, 45.8 KB on 20" THIN FLAT RIDE with its 531 twins (1,431 lanes), 73.7 KB on 20" MEDIUM NOVA RIDE (2,304), 21.9 KB on 14" HI HATS (683).
    - **The zone factor** on h = PLATE THICKNESS × 10⁻³ m. A cymbal strike: × 0.8 if it counts as the edge for the sizzle chain (`chainCountsAsEdge`: RIM) or its position after `varyHit` is below 0.45 (the EDGE rows); × 2.0 above 0.8 (the bell rows, and 20" THIN FLAT RIDE's CENTER rows, at position 1.0, which the chain counts as the bow, `chainCountsAsBow`); RIM sits at 0.5; × 1 between. 14" HI HATS: × 1 on the TIP path (`hhArt_` 0: TIP, BELL, BELL_SHOULDER and BOW_SHOULDER), × 0.8 on EDGE, FOOT and SPLASH.
    - **Per strike.** σ = STICK SCATTER × 0.0254 m, b = BRIGHTNESS SPREAD. Per lane, with q, cos β, sin β and t = tan ψ from the table:
      - **Scatter** (σ above 0): k = q / √h; x = k (σ dx cos β + σ dy sin β); e = e^(−2k²σ²), taken no lower than e^(−700) (`kScatterExpFloor`: keeps `vecmath`'s exp in its range; 1e-304 is 0 next to the 1 it is added to); g = (cos x + t sin x) / √(½ (1 + e) + t² · ½ (1 − e)). At σ = 0, g = 1 (the pass is skipped).
      - **Brightness** (b above 0): a lane whose bake frequency f is above 1 kHz (`logF1k_` above 0; a twin's f is its parent's, as for the brightness vs velocity), with s = b · log2(f / 1 kHz) and c = ln 10 / 20, × exp(c (z s − c s²)), which is 10^((z s − 0.1151 s²) / 20); below 1 kHz × 1.
      - The lane's `phaseCos_` and `phaseSin_` × g × the brightness factor.
      - `vecmath`: one `sinCosArray` and one `expArray` for the scatter, one `expArray` for the brightness, in `vmArg_`, `vmArg2_`, `vmExp_`, `vmSin_`, `vmCos_` and `vmSin2_` (free at that point; the coupling refills the ones it reads). Nothing allocated or locked, nothing per sample. A changed value (`setCymbalTuning`) applies from the next strike.
    - **Why each lane's energy is kept.** dx and dy are independent N(0, 1), so x is N(0, k²σ²): E[cos² x] = ½ (1 + e^(−2k²σ²)), E[sin² x] = ½ (1 − e^(−2k²σ²)), E[cos x sin x] = 0. The divisor is g's root mean square and E[g²] = 1 for every lane, whatever its k and t. For z ~ N(0, 1), E[e^(2c(z s − c s²))] = 1. Limiting z to ±3 takes a little off that (exact, at 1 dB/oct: −0.10 % at 5 kHz, −0.27 % at 10 kHz, −0.62 % at 20 kHz; at 2 dB/oct −0.79 %, −2.95 % and −8.3 %, −0.36 dB).
    - **Checked** (2026-12-08, in memory, x86 Linux; scratch harnesses, nothing written):
      1. **Off at the defaults:** `tools/cymbalis_identity/run.sh` against `main` (`9a2c070`): every preset at 44.1 and 96 kHz, 128- and 64-sample blocks, with the bake's tuning and with the cascade and both dampings on, bit-identical (72 cases); again with PLATE THICKNESS 2.50 mm (STICK SCATTER and BRIGHTNESS SPREAD 0, HIT VARIATION on), with FIXED PHASES and SPACED STEREO as the bakes have them (on) on both sides, and with both: 72 of 72 each.
      2. **Energy:** each lane's mean g² over 20,000 strikes (PLATE THICKNESS 1.00 mm), within ±5 % of 1 on every lane. Worst lanes: 20" THIN FLAT RIDE BOW (900 lanes) at 0.25 in lane 876 (16.1 kHz) +1.22 %, at 1.00 in lane 891 (17.9 kHz) −1.74 %; its EDGE (× 0.8) at 0.25 in lane 827 (13.4 kHz) −1.31 %, at 1.00 in lane 735 (9.7 kHz) −1.89 %; with its 531 twins (1,431 lanes) the same worst values; 20" MEDIUM NOVA RIDE BOW (2,304 lanes) at 0.25 in lane 376 (1.28 kHz) +1.93 %, at 1.00 in lane 2045 (13.3 kHz) −1.80 %. BRIGHTNESS SPREAD 1 dB/oct (the lanes above 1 kHz): 20" THIN FLAT RIDE lane 780 (11.4 kHz) +0.29 %, 20" MEDIUM NOVA RIDE lane 2303 (19.0 kHz) −0.17 %. Both together (1.00 in and 1 dB/oct, not asked): at most −3.30 %, the sum of the two draws' sampling noise and the ±3 limit.
      3. **Same hits, same result:** on every preset, at STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct, 48 strikes over 6 s (every slot in turn, five velocities; 14" HI HATS with its pedal moving), 44.1 kHz: two engines from the same bake give the same samples, bit for bit, and so does the bake loaded again from its file. The scatter moves the output (against both values at 0, the largest difference 1.05–1.56 × the peak), and it stays finite. With STICK SCATTER at 0, PLATE THICKNESS 2.50 mm plays bit for bit as 1.00 mm; with HIT VARIATION off, the three values set play bit for bit as off at the defaults.
      4. **CPU:** `hitScatter` alone, the smallest mean of seven runs of 2,000 calls: 20" MEDIUM NOVA RIDE (2,304 lanes) 29.7 µs with STICK SCATTER, 10.4 µs with BRIGHTNESS SPREAD, 39.1 µs with both; a 900-lane preset 11.2–11.6, 3.7–3.9 and 15.0–15.7 µs; 20" THIN FLAT RIDE with its twins (1,431) 18.0, 6.2 and 24.3 µs; 14" HI HATS (683) 8.6, 2.9 and 11.4 µs: about 17 ns per lane with both. A strike costs 110–460 µs on this machine (`cymbalis_bench`'s mean strike), so both values add 5–10 % to a strike and nothing between strikes. `cymbalis_bench` (60 s, 256-sample blocks) with STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct: every preset within the benchmark's noise of the defaults, the largest 24.7 % of one core (20" MEDIUM NOVA RIDE, 96 kHz; 23.6 % at the defaults), and 28.5 % with its sizzle chain on (29.5 % at the defaults): at least 3× real time. CI runs the same (the CPU benchmark step) and, on request, the dense block times with both values.
    - **Merge impact.** Per strike only, inside each cymbal's own `FastEngine`: a constant table per lane (four doubles) and a random stream of its own; no shared state, safe as a parallel job; one pass over the lanes per strike, nothing per sample. Three cymbal tuning keys with the absent-key rules above (`docs/TUNING.md`, "Keys"); three TUNING rows, Cymbalis-only. None for the sound at the defaults, host parameters, MIDI, `dhpool` or the bake format.

38. **Round-robin rows, row gains and mode share** (2026-12-12, the owner's, chosen by ear from the project session's renders for 20" 13" 9" PRIMAL STACK; "PRIMAL STACK" below has the data, the checks and the figures). Only bakes with a `stack` block (`tools/add_stack_rows.py`) have it; every other bake plays bit for bit as before.
    - **A round-robin row** (a `stack_row` block with `round_robin` and captures: CHINA TIP 4 captures, CHINA EDGE 2, HATS TIP 1, HATS EDGE 1) plays one capture per strike, chosen at random among the row's captures but never the one that row played last (with one capture, always that one, and nothing drawn). The pick has a stream of its own, `stackRng_`, seeded as `hitRng_` is with constants of its own (two outputs of a copy of the bake's render stream, XOR `0x524F554E44524F42` and `0xC2B2AE3D27D4EB4F`), so no other preset's draws move; it draws one number per strike on a row with two captures or more (`FastEngine::pickCapture`).
    - **Never blended.** The strike takes the entry (the part's `EDGE`, an NPZ envelope strike at 0.0) at the capture's `velocity`, which is exactly one of the envelope data's velocity rows: everything in the strike that takes the velocity (the velocity law, the row pick, the onset shift's layer, the brightness) takes that one.
    - **The level.** The strike's whole output, modes and noise, is multiplied by 10^(`gain_db`/20) × the engine velocity (after Velocity Sensitivity and after HIT VARIATION's velocity spread), as a linear factor: velocity changes the level only, never the colour, as in the renders the owner approved. The velocity curve's offsets (the TUNING page's VELOCITY CURVE) take the engine velocity, not the capture's.
    - **HIT VARIATION.** Its velocity spread acts on that factor (it is applied in `varyHit` before the factor is taken) and not on the capture choice: the pick sequence is the same with HIT VARIATION on or off (checked). Its position spread, stick scatter and brightness spread act as on any strike.
    - **The chime's rows** are not round robin: they strike their own-mode entries (decision 35) at 0.5 with the engine velocity as usual, and their output is multiplied by the row's `gain_db`.
    - **Mode share.** At each control block, a strike on a capture with `mode_share` (10 ms frames × 22 bands) multiplies each band's envelope value by the capture's share for that band at the band's envelope time `te` (after the onset shift and the ring length's mapping: the time the envelope is read at), linear between frames, the first held before and the last after (`FastEngine::stackShare`, one multiplication in `envelopeModes`). `envScale`, the band peaks, the peak times and the edge tail's bounds stay as computed from the unscaled data. The data itself is not scaled: the engine normalises per band, so that would cancel out.
39. **The noise layer and NOISE LEVEL** (2026-12-12, the owner's; "PRIMAL STACK" below, "The noise layer"). The captures carry energy the bank's modes do not hold (tracks shorter than 150 ms, or not within 0.25 % of a mode), about half of each hit early on; band noise carries it. A strike on a capture with `noise_rms` (512-sample frames at 48 kHz × 22 bands) adds band noise, independent on left and right, made at the strike from the data as `noise_reference.py` makes it: short-time frames of white Gaussian noise scaled band by band to the data, overlap-added, centred at the strike and after it, nothing before it (`plugin/dsp/StackNoise.*`). No samples are stored or played.
    - **Gain.** 10^(`gain_db`/20) × the engine velocity × NOISE LEVEL (`noise_level_db`, a TUNING value per piece, −24 to +6 dB, default 0, on the CHINA and HATS pieces), read from the next strike. The noise is added before the output gain, scaled by the inverse of the gain the data was measured at (`noise_output_gain_db`, −11 dB), so the output gain, Volume and Pan act on it as on the modes; SPACED STEREO, FIXED PHASES and the stereo gains do not.
    - **Time.** Each band is read at its envelope time (the strike's onset shift and ring length, as for the modes), so RING LENGTH stretches the noise with its band. A strike's noise ends one frame past its data (about 8 s on the china, 2 s on the hats).
    - **Voices.** At most 16 sound together on a part (8 before decision 42); a seventeenth fades the oldest out over 30 ms (a raised cosine) in one of 4 spare voices; with none free the oldest fading one stops at once. All allocated in `prepare()`.
    - **Its stream.** A `Pcg64` of its own (`noiseStream`: the render stream mixed with constants of its own), Gaussian by a 128-layer ziggurat.
40. **A piece's PITCH** (2026-12-12, the owner's: the china at −6 "to give a sense of larger cymbals"; "PRIMAL STACK" below, "Pitch"). PITCH (`pitch_semitones`, a TUNING value per piece, −12 to +12, 0.1 steps; the china's default −6, the hats' and the chime's 0). A part played at pitch p is exactly its bake after `tools/scratch/pitch.py` (the project session's) with −p semitones, loaded as the loader loads that bake: with r = 2^(p/12), every mode's frequency, drift and contact-step phase × r; the modes' bands recomputed (`vel_tilt_mode_band`, `bow_onset_mode_band`, `edge_npz.band_index`); the NPZ envelopes and RMS correction moved by −3·log2(r) bands (linear between bands, the top band held). Everything else stays (ring times, own-mode weights and ring times, `lf_sigmoid`, `mf_bandpass`, levels). The shift is made before every derivation of the loader (`loadBakeFromJson (root, name, pitch)`); at 0 the bake loads as baked. The share and noise data are at the piece's default pitch (`data_pitch_semitones`): at pitch p band b reads band b + (default − p)/4, linear, clamped at the ends; the bands whose upper edge is at or below 300 Hz keep share 1 and noise 0. A PITCH change rebuilds that piece's parts on the loader thread when the slider is released, as RING LENGTH does; the other parts ring on. A bake without a `stack` block refuses a pitch other than 0, as does one with added modes, doublets, an edge tail or a hi-hat block; an entry's own envelope data moves with `edge_npz`'s (decision 42).
41. **Presets made of parts** (2026-12-12; `docs/INSTRUMENT.md`, "Presets made of parts"). A preset may name several parts, each a bake and a `FastEngine` of its own, grouped into pieces (the cymbals of a stack). `PresetLibrary` loads each part; `CymbalInstrument` builds, prepares, swaps and fades a preset's parts together and renders them into the same block, summed before Volume and Pan; each row strikes its part's entry at its own position. Tuning, the triple buffer, the ring-length and pitch rebuilds and `onsetPeaks` work per part; the TUNING page and tuning files work per piece (`docs/TUNING.md`, "Presets made of parts"). A preset with one bake is part 0 of itself and plays exactly as before. The first such preset is 20" 13" 9" PRIMAL STACK: three pieces, five parts until decision 42, three since.
42. **A round-robin row on its entry's own envelope data** (2026-12-14, the owner's: PRIMAL STACK's CHINA and HATS on one engine copy each, approved by ear from the project session's renders; "PRIMAL STACK" below). Each piece's TIP part becomes an entry `TIP` of its EDGE part's bake, carrying the TIP part's `edge_npz` as its own `envelope_npz` (decision 25), so one copy of the engine plays both rows of a piece and its cymbal-wide state (re-hit damping, the LF/MF build-up, cascade, merges, wander) hears both, as one cymbal would. Five changes let that entry play its data exactly as the TIP part's `EDGE` entry played it; a bake without such an entry plays bit for bit as before.
    - **A. The row** (`readStack`). A round-robin row may strike an entry at 0.0 without own modes whose `envelope_npz` is present (`StackRow::ownData`); its captures' velocities must then be among that data's `velocities`, not `edge_npz`'s. Every other check stays.
    - **B. Its data wherever it lands** (`FastEngine::strike`). A strike on such a row uses its entry's data (`slotZ`) at any position and never `edge_npz`. Decision 25 hands a strike below 0.45 to `edge_npz`, so without this the row would play the EDGE row's data. HIT VARIATION's position spread keeps a strike on its side of 0.45, so the row's strikes stay envelope strikes. Every other entry with its own data (20" MEDIUM NOVA RIDE's BOW2) keeps decision 25's rule.
    - **C. PITCH moves the entry's data** (`builtPitch`, `buildBake`). A bake with a `stack` block may have entries with own envelope data at a pitch other than 0. At pitch p the entry's `band_index` is checked against `edge_npz.band_index` as written (before PITCH recomputes it), then takes `edge_npz`'s recomputed one, and its envelopes and RMS correction move by −3·log2(r) bands with `shiftBands`, exactly as `edge_npz`'s (decision 40). The china is built at −6.
    - **D. Noise voices** (`StackNoise::kMaxVoices` 8 → 16, spares still 4, all allocated in `prepare()`). On the bench's dense pattern the china's two parts reached 6 and 4 voices together; one copy needs 10, and with the cap at 8 it would fade the oldest early. Every part before stayed below 8, so nothing that played before changes.
    - **E. The TUNING values keep their reach.** Every TUNING value that acted on a row before acts on it now, with the same effect. Before, both rows of a piece struck `edge_npz`, so the edge values decision 25 keeps to `edge_npz` acted on both. These needed code:
      - **Edge capture curve** (`edge_velocity_remap_exponent`), **Window** (`edge_band_env_onset_s`) and **frame-decay restart** (`edge_frame_decay_restart`): the row plays its data's own `remap_exponent`, `onset_s` and `frame_decay_restart` while the piece's value is the bake's as loaded (`StackRow::pieceRemapExponent`, `pieceWindowS`, `pieceFrameDecayRestart`, recorded after the tuning block), and the piece's value once it differs, live, as the EDGE row does. The china's TIP and EDGE data have the same three values, so there the row simply follows the piece. The hats' TIP window is 0.9 s and its EDGE window 1.1 s: at the bake's values each row keeps its own window, as the two parts did; any other value acts on both rows, as the TUNING page's write to both parts did. One state has no place in a single value: the hats' Window set to exactly 1.10 s, which before gave the TIP part 1.1 s, now leaves TIP at its own 0.9 s.
      - **EDGE ONSET ENVELOPE** (`edge_band_envelope`) switches the row's envelope as it switches the EDGE row's; with it off the row plays without its envelope, with the onset ramp from the bank's peak times, as the TIP part did from its own bank's.
      - **EDGE VOICE FROM BOW** (`edge_voice_from_bow`): the row's data's velw is voiced as `edge_npz`'s is, with the bake's edge voice (`edge_npz`'s `voiceAlpha`; `voiceVelw`, `voiceTables`), so the value acts on both rows.
      - No code: RING LENGTH, the per-band ring lengths and the kept onset (`edge_ring_keep_ms`), the onset shift, the attack, the articulation values (the TIP entry's own, as the TIP part's EDGE entry's), the re-hit weights (per entry), edge wander, the MF/LF edge weights, PITCH, NOISE LEVEL, the output gain and HIT VARIATION act on the row as before: they are per strike, per entry or per position, or cymbal-wide.
43. **EDGE SWELL: a bow hit hands over to the edge** (2026-12-17, the owner's; `docs/TUNING.md`, "EDGE SWELL"). One hit, two strikes: a strike of a bow articulation keeps its attack, then fades as a strike of the bake's `EDGE` entry rises in its place. `FastEngine::strike (slot, velocity, position, swell)` takes k (BLEND POSITION 2 on the rows that play it, 0 everywhere else; the three-argument `strike` is the same with k = 0). With v the engine velocity (after Velocity Sensitivity and HIT VARIATION) and the articulation's six values (amount, from, start, end, level, cap):
    - share = k × amount/100 × smoothstep((v − from)/(1 − from)), smoothstep(x) = x²(3 − 2x) on x clipped to 0..1; θmax = π/2 × share; r(t) = smoothstep((t − start)/(end − start)).
    - The bow strike plays as today × cos(θmax r(t)); the edge strike, the `EDGE` entry struck at position 0 and velocity min(v, cap), × sin(θmax r(t)) × L(v), with L(v) = loud_bow(v) / loud_edge_baked(min(v, cap)) × 10^(level/20): each entry's loudness table (`loudness_db_by_velocity`) plus its level trim and velocity curve, the bow's as they are now, the edge's as baked. The edge strike plays with its own trim and curve as they are now, so EDGE LEVEL and its velocity curve move the swell's edge by what they move from the baked ones.
    - share 0 (k 0, amount 0, v at or below from, no `EDGE` entry, or a missing table on either entry) is the hit as before, bit for bit.
    - **Where it applies** (`swellApplies`): an entry between 0.25 and 0.75 (the bow articulations) on a bake with an `EDGE` entry, not the hi-hat, a stack piece or an entry `chainCountsAsEdge` names (20" THIN FLAT RIDE's `RIM`, at 0.5).
    - **The edge strike is held until start** (`holdSwellEdge`, `joinSwell`). It is built at the hit, as `strike()` builds an `EDGE` strike (its phases from the engine's streams after every draw of the bow's, its HIT VARIATION stick scatter as an edge strike's, its coupling, decay, sizzle chain damping, band envelope and edge tail, onset shift, ramp and attack), into one of four held slots outside the pool; with all four waiting a hit plays without its swell. Nothing of it plays before start, its contact included. At the first control point of the free phase at or after start (after a merge fade's block), it joins the pool (a full pool merges as for a strike) with the state it would have had it rung from the hit: its coupling through the contact's response H (on the presets with a contact), turned and decayed since the contact's end at its own rate; its band envelope's coupling turned with the oscillator's decay alone and the sizzle chain's extra decay; its frame phase on the grid; its chain damping moved from the factors of the hit to the chain's now. Then the cymbal-wide state is rebased and the free phase restarts on its grid, as at `applyDecay`.
    - **The gains** are evaluated at the control points (K = 128 at 44.1 and 48 kHz, 256 at 88.2 and 96 kHz) and linear between them, as re-hit damping's: each strike's swell gain × its re-hit damping gain goes where `rho0` and `rho1` go (`sumComponents`), kept apart from the damping (`sw0`, `sw1`, `dr0`, `dr1`), so a rebase puts the damping into the amplitudes and not the swell (`rebaseSwell`). The bow's gain is sin(π/2 − θmax r), exactly 0 at a full hand-over. From end on both gains go into the amplitudes (`foldSwell`) and the strikes are as any other. While a later strike's contact runs the gains hold (up to 2 ms).
    - **Merges** (a forced merge of the two oldest, a merge of a settled pair) take a strike's gain where it is into its amplitudes first, and from there it plays with the merged strike. The energy cascade never merges a strike in its hand-over. Until its edge strike joins, a swelling hit's bow strike stays out of a full pool's merge and out of the cascade's (with no strike held the choice is as before), so that dense playing keeps every hit's swell: in a roll of full-velocity bow hits 25 a second on 18" THIN DARK CRASH, every hit swells (79 of 146 hits did when the merge could take the bow strike first). Only a pool whose contacts all still run reuses its oldest, which can be such a bow strike; then, or after a release, the hit plays as a plain bow strike.
    - **What keeps modes alive:** a strike in its hand-over counts at the largest gain it can still have, the edge's at end (sin θmax × L), the bow's at 1 (`dropQuietModes`); at a free start the edge's ring at end keeps its modes as an older envelope strike's do (`startFreePhase`).
    - **Cymbal-wide state, once per hit:** HIT VARIATION draws once, for the bow; re-hit damping of what rings is the bow's strike's alone (an edge strike waiting to join takes later strikes' damping from their strike time); the strike count, the stick click (the bow's), the hit display, `StrikeReport`, the observer and the onset meters see one hit, the bow's. At the join the edge strike's share goes in, in proportion to sin²θmax: the wander's depth and rate scales become 1 + min(v, cap) × sin²θmax × edge wander depth and rate (only while no strike has followed the hit; otherwise the latest strike's stay); the LF and MF build-up take min(v, cap) × the edge weight × sin²θmax, added as at the hit and decayed to the join, kept out of the scales until the next strike as the hit's own contribution is; the sizzle chain's drive takes a record of the edge strike, weighted sin²θmax, from the join (its bounce gate with it).
    - **Approximations:** the edge's ring until the join is computed as if it rang alone (a later strike's contact, during which every ringing strike decays at its mode's own T60, is not in it; the sizzle chain's damping uses the factors of the hit until the join and the chain's from there); its re-hit damping ramp from a later strike starts at that strike, not at the end of its contact; it plays no stick click; the energy cascade's and loud-band damping's gains between the hit and the join are not in it (both are off in every preset).
44. **The hi-hat's blends** (2026-12-19, the owner's request: "a more straight forward blend between tip bow and edge shoulder ... rather than swell"; built from the project session's scratch prototype and its renders; "Hi-hat", "The blends" below). On 14" HI HATS both Blend Position controls act (`hatBlend`, `blend2Shown` in `SlotTable.h`; the preset's `blendKnobs` on):
    - **BLEND POSITION 1** moves the bell rows' position as on every preset with blend knobs (1.0 − 0.5·blend_1). The hi-hat's strike takes it as the bell gains' share b = (position − 0.5)/0.5: each mode's bell gain g becomes 1 + (g − 1)·b (linear: in the log, g^b, the level fell by 4.6 of its 6.6 dB in the first quarter, closed), and the row's level trim moves in dB towards its tip-path partner's (BELL: TIP's, BELL_SHOULDER: BOW_SHOULDER's, +1.16 → −3.85 dB) by 1 − b. At b = 1 (the default) as before, bit for bit; at b = 0 the BELL row plays the BOW row's TIP strike bit for bit.
    - **BLEND POSITION 2** is no swell here: the bow rows (BOW, BOW2) carry it as the strike's swell k (`rowSwell`), and the hi-hat's strike takes it as the EDGE capture's share in its TIP strike (`hhEdgeMix_`, `hiHatEnvelope`). Closed, the closed TIP and EDGE knots at v with shares 1 − k and k, the log envelopes summed with those shares and the mode weights blended in energy, sqrt((1 − k) w_tip² + k w_edge²), as between openness knots since the pedal jump; between closed and the first open knot the closed side the same; open (there is no open tip capture), the tip's offset from the EDGE knot (the smoothed closed tip/edge level difference) scaled by 1 − k, and TIP MODES' weights blended in energy towards the knot's own. Hit variation's scatter goes from ×1.0 to ×0.8 with k. The row keeps its own stick click, attack values and build-up weights. At k = 0 as before, bit for bit; at k = 1 at the EDGE row's level from 20 ms on (within 0.001 dB; the first 20 ms −0.7 to −0.8 dB, the tip's click).
    - **Unchanged:** the EDGE, FOOT and SPLASH strikes, the choke and the opening, the hats' VELOCITY MAP (HIT STRENGTH and PEDAL; `bellLaneMoves` leaves out a preset with a pedal). Nothing allocated; the hats bench unchanged (3.46 % against 3.51 % before, the same output).

45. **The jingle ring** (2026-12-20, the owner's: "create this jingle type instrument similar to sizzle change behavior on/off", from his tambourine recordings; version B, "clash", chosen by ear from the project session's renders, the parts, the TUNING group and the drawing approved from its mockups; "JINGLE RING" below). A 5" steel ring with five pairs of jingles resting around the bell, on 20" 13" 9" PRIMAL STACK's china and hats; not its chime and no other preset (the owner, 2026-12-21: the stack only for now). 14" HI HATS and 15" RAVEN HIHATS carried one on PR #134 until then; their measured entries stay in `Jingles.h` as spares, and any part can be given a ring by an entry in `kJingleParts`. It lives in the part's own `FastEngine` (`plugin/dsp/JingleLayer.*`), as the sizzle chain does: the plate's drive from its modes under 1 kHz (the hi-hat: from its band envelopes, with the pedal's choke) opens a gate, and each hit's drive also falls with the ring's settling time (0.2 s), so the rattle lasts about as long on every part; each pair clashes at random at a rate the gate and the plate's swing set; each clash rings the pair's two jingles, each a set of eight resonators from the recordings' modes. A switch per ring (the stack's china and hats each their own) with a 50 ms fade, and the sizzle chain's damping (the same machinery off the hi-hat; on the hi-hat, on the band gains). Five tuning values (`plugin/dsp/JingleSettings.h`). The parts are listed in the instrument layer (`shared/cymbal/Jingles.h`), not in their bakes: no bake and no delta's lock changes. Off, every part plays bit for bit as before.

46. **The CHOKE** (2026-12-21, the owner's: "One thing we are going to need to prototype for all cymbals is a choke. Id like it to be controlled with Midi CC1 [...] the modes can't just be cutoff, and the modwhell would determine how quick they get cutoff"; the curve, the residual ring and the shares chosen by ear over four rounds of the project session's renders; "CHOKE" below). A hand on the cymbal, held by a MIDI CC (CC 1 by default, any channel, its own CC box in a CHOKE row): 0 is no hand, 1 to 127 a grip whose time to 60 dB down runs from 1.2 s to 0.265 s on a log scale. The hand adds to each mode's decay rate, as the sizzle chain's damping does (the rate factor 1 + s (f − 1), its own state): each mode's grip by where the hand sits on its nodal pattern, so some modes ring on under it; the bow's and the bell's strikes take less. It closes over a smoothstep (30 % of its T60, 12 to 120 ms) and lifts in 30 ms; what is left rings on. On every preset but the hi-hats (their pedal) and PRIMAL STACK; on a preset made of parts, all of them. Fixed for now: no tuning values. With the CC at 0, every part plays bit for bit as before.
48. **A slow splash swells in** (2026-12-29, the owner's: on 14" MEDIUM-THIN HI HATS the soft foot splash "sounds like a double attack that the others dont have"; 47 is held by the parked PR #137). A SPLASH reads its envelope from its FOOT's time (`hhEnvT0`). Where that is more than `kSplashSwellAfterS` (20 ms) before the splash fires, the splash swells in (`hhSwellS`, twice the time past 20 ms): its envelope gain runs from `kSplashSwellStartDb` (−30 dB) to 0 dB as −30 (1 − x)² dB, on top of the end fade, outside the pedal's gain state. Until now it stepped in at full level partway through its envelope, a second attack after the FOOT's chick. A splash within 20 ms of its FOOT (a fast close) plays bit for bit; from 0.3 s on every splash rings as before. All hi-hats.
49. **A FOOT is struck when its hats shut** (2026-12-29, the owner's: "I want it to sound the same lower in level"). A FOOT fires where the smoothed openness falls under `foot.closed_below` (0.05); on a slower close than `foot.full_speed` that is before the hats shut (20 ms at 2.5 per s, the speed of velocity 0.25), so a soft FOOT and its splash came earlier against the pedal than a loud one. `footStrike` reads the velocity there as before and the strike waits `closed_below × (1 / speed − 1 / full_speed)`, at most `kFootShutMaxS` (40 ms; `footPendingAt_`, struck by `footFire`); nothing else fires while it waits, and a pedal set at once drops it. Every FOOT now starts 7–10 ms after the pedal shuts (until now −8 ms at velocity 0.25, +9 ms at 1.0), so a soft splash keeps a loud one's timing. A full-speed close is unchanged; a close a little under full speed moves by under a millisecond. All hi-hats, the fast tap's FOOT included.
50. **The pedal's strength and its two timings for the player** (2026-12-30, the owner's: "some kind of control over the 150 splash/foot changes so that users can dial this into their preference. Velocity map window seems like the right place"; approved from the project session's mockups `VELMAP_FOOT_tab_mockup.png` and `VELMAP_SPLASH_tab_mockup.png`: "Will try as shown"). Decisions 48 and 49's fixed values are tuning values: SPLASH SOFTEN (`hh_splash_soften_db`, −40 .. 0 dB, absent −30: `kSplashSwellStartDb`) and FOOT AT SHUT (`hh_foot_shut_ms`, 0 .. 40 ms, absent 40: `kFootShutMaxS`), each from the next FOOT; at 0 each is off, as before its decision (SOFTEN 0: `hhSwellS` 0; AT SHUT 0: a FOOT struck where it fires). The splash takes the swell's level at its strike (`Component::hhSwellK`). And the VELOCITY MAP gains the hats' FOOT and SPLASH lanes (`docs/VELOCITY_MAP.md` section 8): the engine reads them where the pedal fires a FOOT (`FastEngine::setPedalStrength`, `PedalStrengthTables` owned by the instrument layer; `pedalStrength`, linear between whole velocities), the FOOT struck at its lane's value and its splash, which took the FOOT's velocity, at the SPLASH lane's. A standard lane is not read, and the defaults play every preset bit for bit (`tools/cymbalis_identity/run.sh --ref main`). All hi-hats.

51. **Mode sharing** (2026-12-30, the owner's: "We also need to start looking at ways to get rid of these problem tones. Its the difference between a cymbal that sounds wrong and one that sounds as it should like a unified piece of bronze"; prototyped in the project session on 24" EXTRA PAPER-THIN RIDE and chosen by ear as "D4"; "Fitted doesn't sound right well need to make the engine change. all other presets applicable can get the new params but the presets must stay bit for bit identical at default and old tuning files must still work"; the TUNING rows approved from the mockup `MODE_SHARING_mockup.png`, with the edge's own amount the owner asked for: "maybe a way to file in more or less overall and more or less on edge separately"). In each band from `share_low_band` to `share_high_band`, a ringing mode whose energy is over the limit (`share_limit_db` over the band's mean per mode with `exc_norm` > 0) gives up the fraction 1 − exp(−rate × block) of the excess, rate = `share_amount` / `share_speed_ms` × `share_edge_amount` while any envelope strike plays its window; it lands on the band's other ringing modes with `exc_norm` > 0, in proportion to 1 / T60 (`share_by_ring` 1) or evenly, into the cascade's component (`FastEngine::bandBlock`, after the cascade's own moves; `docs/TUNING.md`, "Mode sharing"). Energy is kept within each band. `share_amount` 0, the default, skips it: every preset but 24" EXTRA PAPER-THIN RIDE plays bit for bit as before (`tools/cymbalis_identity/run.sh --ref main`), and the values are left out of tuning files and sessions while they equal the bake's, so files and sessions from before them read as they did. With it on, the oscillators are renormalised every control block as with the cascade on. All presets (24" EXTRA PAPER-THIN RIDE's bake: 1, 1, 0 dB, 333 ms, by ring time, bands 11 to 21).

52. **The MODES view: mode edits and muted ranges** (2026-12-31, the owner's: "What can ewe do to pinpoint these problem frequencies", "Well I would consider it a tuning problem so probably should live on. the tuning window", "I can scan the full range in this window?", "Let's try it here. Id also like this as a commit to the PR if possible"; the view approved from the mockup `MODES_mockup.png`). The TUNING page's MODES view (`docs/TUNING.md`, "MODES view") edits single modes, whole cymbal: a mode's output level (dB), its ring time (a factor of its T60) or a mute (`mode_edits`, at most 64, each checked against the bake's frequency), and spans of frequency muted whole (`muted_ranges`, at most 16). Level, mute and ranges multiply the modes' output gains in `stereoGains` (taken live by FastEngine's gain ramp, so they act on modes ringing); a ring factor multiplies the mode's T60 in `tunedT60` after the ring length and band factors (taken by the live decay path; `sameModeRings` joins the ring band's condition in `FastEngine::setTuning`, the instrument's decay precompute and the rebuild of a new part). The view also shows each mode's ring time (a RING lane under the band) and marks long ringers (LONG RING: over 1.5× the median of their neighbours within a quarter octave), and a mode's level and ring time can be dragged on its dots (2026-12-31, the owner's: "It would be helpful to have a mark for ring time", "What about dragging the modes up and down with the mouse"; option A1 of the ring mockups). The view's audition (SWEEP, SOLO, SOLO RANGE) is the same output gain path from a window `auditionLoHz`..`auditionHiHz` (muted, or with solo everything else), never saved. `CymbalTuning` keeps all of it in fixed arrays (16-byte edits), so a tuning copies without allocating. With no edits, no ranges and no audition nothing changes: every preset plays bit for bit as before (`tools/cymbalis_identity/run.sh`), and the keys are written only when there are any, so files and sessions without them read as before.

### Implementation notes for these decisions

- **Calibration is applied when the strike is injected.** Python multiplies the whole output by one scalar at the end. With NL off, every remaining mechanism is linear in amplitude, so the two give the same result to within rounding.
- **The skip threshold is scaled to match.** Python skips a mode for a segment when `|z| < 1e-9` in its uncalibrated units (line 859). The C++ state holds calibrated amplitudes, so `Engine` uses `1e-9 × calibration` of the slot that struck most recently. For a single-slot sequence this is the same test as Python's, and `Engine` keeps it. `FastEngine` uses this too for a bake without the per-slot factor. Since 2026-11-25 it puts the threshold 140 dB below a full hit on that slot instead ("One silence rule: 140 dB below a full hit" below).
- **Contacts in the live engine run in full.** In Python, a strike that lands while an earlier contact is still running cuts that contact short (f.7). `EngineConfig::truncateContactsLikePython` selects between the two behaviours. With `false`, the default and the live engine, every contact plays all its force samples. The contact phase of the new segment lasts until every running contact has finished. If more than 64 contacts overlap, the oldest one's remaining force is applied at once, so it still enters in full. With `true`, used with `cymbalis_render --python-contact-truncation`, a new strike discards the rest of a running contact, as Python does. The A/B sequences never overlap contacts, so both settings render them identically.
- **The plugin uses a faster engine.** `FastEngine` (`plugin/dsp/FastEngine.h`) keeps `Engine`'s segments, strike logic and the decisions above, with the superposition described in the next section. It renders the free ring with one recursive complex oscillator per mode in float, re-anchored from double every control block (128 samples at 44.1/48 kHz, 256 at 88.2/96 kHz, about 2.8 ms; for the 602 and Bettis presets a seventh or an eighth of the band envelope's 20 ms frame, see "602 and Bettis"). Wander, onset ramp, onset gains, the LF and MF scales and each strike's own decay are evaluated at the control points and interpolated; a mode whose ramp reaches 1 inside a block gets the exact ramp for that block. Every rate-dependent value is computed from the host rate: mode steps and the contact force, whose Python taus and sigma floor are samples at 44.1 kHz (13 samples at 44.1 kHz, 14 at 48 kHz, 26 at 88.2 kHz, 28 at 96 kHz for Nova). The strike position is an argument, so the blend knobs can move it. It requires tip and shoulder taus to be equal (Nova's are), so the contact length does not depend on position.
- **Level trims (plugin only).** Each slot of the plugin's bake carries a level trim, `level_trim.gain_db`: the gain that gives a velocity-0.9 hit at its base position the same 1-second RMS (both channels) as one on BOW (tip). It is measured with `FastEngine` itself (`tools/cymbalis_trims`), stored by `tools/set_level_trims.py`, and can be edited by hand. `FastEngine` multiplies a strike's coupling by calibration × trim, and scales the skip threshold the same way; blends use their slot's trim. `Engine`, the Python-matching path, ignores it. Nova Ride: BELL shoulder +10.48 dB, BOW tip 0, EDGE −7.91 dB (bow shoulder's, decision 13; the stand-in had −8.61 dB), BELL tip +17.48 dB, BOW shoulder −7.91 dB.
- **The comparison pipeline** is `tools/bake_preset.py`, `tools/render_reference.py`, `cymbalis_render`, `tools/compare_ab.py` and `tools/run_ab.py`. The sequences are in `tests/sequences/`. Each stage's sequences switch on everything up to that stage and nothing after it.

### Superposition in the plugin

Kris's decision, a deliberate departure from Python V19 in `FastEngine` only (`Engine`, the Python-matching path, is unchanged). In Python, several effects follow the latest strike and act on everything that is ringing (f.2, f.3), so a bell hit recolours and shortens the bow ring and vice versa. In the plugin, each strike's own effects apply only to the energy that strike added:

- the onset band gains of its slot's overlay and their tau (since 2026-10-17 its articulation's attack band gains and time, decision 15);
- the edge onset ramp, with its velocity tilt;
- the velocity-dependent decay (`wash_damp` from `vel_len_tilt`).

These stay cymbal-wide, as in Python: the shared modal state (strikes add together), the LF and MF accumulators' scales, the LF accumulator's wander-rate boost, and the wander (live-engine decision 6).

How `FastEngine` does it:

- Each strike is a component: per mode, the complex amplitude its contact left, its own decay relative to the shared oscillator, its onset envelope and its ramp. One oscillator per mode carries what the components share: frequency, wander, and the slowest decay a strike can have (T60 divided by the smallest `wash_damp` of a velocity in 0..1, 0.685 for Nova), so each component's own decay only ever falls.
- At every control point the components are summed per mode (times the LF/MF gain) and the sum is interpolated across the block.
- At a new strike, every component is brought to that sample and their sum is the state the contact phase starts from. For the contact's samples the whole state is output with only the cymbal-wide LF/MF gain and wander phase, so the rest of f.4 still holds: older strikes' gains and ramps pause there.
- A single strike is computed as before. The f.2 jump at the next strike no longer exists, because each strike's decay is applied to its own energy rather than to the output.
- The pool holds 24 components. When it is full, the two settled components (no onset envelope or ramp left) with the closest decays are merged, decay weighted by energy per mode; if none are settled, the two oldest are merged and what remains of their envelopes is dropped. Components and modes below the skip threshold are released.
- `strike()` and `process()` do not allocate. `cymbalis_bench` reports the cost.

### Cost of a strike

`cymbalis_bench --dense` plays a strike every 24 ms and times every block; `cymbalis_bench_profile` times the engine's parts as well (`tools/cymbalis_bench/Dense.cpp`, `plugin/dsp/EngineProfile.h`; docs/BUILDS.md). What they show, on the CI Mac (Apple M1, virtual, 3 cores):

- **A block with a strike costs about three times one without** (NOVA RIDE, 44.1 kHz, 128 samples: about 650 µs against 230 µs), at 64 samples five to thirteen times, since a strike's work does not shrink with the block. That is the engine's own spike: it is the same block in every run. The single blocks of 3 to 30 ms seen before are the virtual machine: never the same block in two runs. The dense mode therefore takes the smallest of three runs per block.
- **What a strike does at its sample**, largest first. It brings every ringing component to the strike (per mode the shared oscillator's rotation and decay, then a pass over the 24 components). It starts the free phase at the contact's end (per ringing mode the wander and oscillator anchor, the older components stepped over the contact, its own decay per mode). It evaluates the cymbal-wide state at the strike (wander and contact factors per mode). It merges two components, because in dense playing the pool is full at every strike; the pair search is negligible, the merged decay costs an exp per mode. It adds a second control point at the free start, with the quiet-mode check, and the coupling per mode. With a band envelope (SMOKE FLAT RIDE, HAMMERED THIN RIDE, SWISH) the largest part is restarting the in-frame decay of every envelope strike still in its window on the new control grid: an exp per mode per strike.
- **All of it depends on the strike's time, velocity or the state at that sample**, so it cannot be computed before the strike without changing the output, and strikes stay sample-accurate. What could move: the strike phases come from a sequence that does not depend on the strike, so the next strike's phases and their cos and sin are drawn ahead, a quarter of the modes per `process()` call (`drawPhasesAhead`). The free phase's skip test compares |z|² with the threshold² and calls hypot only within 1e-12 of it.
- **The per-mode exp, sin and cos of a strike run two at a time** (`plugin/dsp/VecMath.h`: fdlibm's algorithms in 128-bit vectors, each value within 1 ulp of libm's, most of them equal). A 1-ulp change of a double almost never reaches a float, and the output stays bit-identical to the libm version in every check (every preset, 44.1 and 96 kHz, 128- and 64-sample blocks, dense and sparse playing, the cascade and dampings on and off, arm64 and x86_64); it is not guaranteed to be.
- **What is left is mostly passes over the 24 components** (bringing them to the strike, stepping them over the contact, the quiet-mode check, two component sums), and the free ring's kernel running from colder caches after them. They grow with the number of modes and components, not with the block, so at 64 samples a strike block stays several times an ordinary one.
- **Denormals** are flushed in `processBlock` (`juce::ScopedNoDenormals`: FTZ and DAZ on x86_64, FZ on arm64) and the bench does the same; `--ftz-off` shows the cost without.

**Checking that a change to `FastEngine` keeps the sound.** `tools/cymbalis_identity/run.sh` compiles the working tree's `FastEngine` and the one at a git ref (default `origin/main`, its class renamed) into one program with `cymbalis_fast`'s flags, and compares their output in memory, sample by sample, with no audio written: every preset, 44.1 and 96 kHz, 128- and 64-sample blocks, a strike every 24 ms for 5 s and then strikes 0.4 s apart at positions in between, first with the bake's tuning and then with the energy cascade, loud-band and re-hit damping on. It prints, per case, whether the output is bit-identical, the largest difference relative to the peak and how many samples differ, and fails if any does. It needs a configured build for the bake loader (`--build DIR`, default `build`); on a Mac, `--arch arm64` and `--arch x86_64` (under Rosetta) check both slices. `--time [--runs N]` instead times both engines in one process on a real-time thread, both rendering each block at its deadline (which one first alternates, so a slow moment of a shared machine falls on both), the smallest of the runs per block: blocks with no strike, one strike and two (a flam), at 128 and 64 samples, 44.1 kHz.

```
cmake --build build --target cymbalis_engine
tools/cymbalis_identity/run.sh --build build                # identity against origin/main
tools/cymbalis_identity/run.sh --build build --arch x86_64  # the Intel slice (Mac)
tools/cymbalis_identity/run.sh --build build --time --runs 4
```

### Multi-cymbal rendering (step 1)

Step 1 of the high-priority "multi-threaded rendering" item (Kris, 2026-11-25). The goal is 4–10 cymbals in one Cymbalis instance. A plugin renders on the host's one audio thread, and a NOVA RIDE strike block costs about 650 µs of a 2.9 ms block (above), so several cymbals struck in one block would miss the deadline on one core. This step adds an engine pool and a kit benchmark to measure it on CI's Mac. **The plugin doesn't use the pool yet:** nothing in the plugin, the sound, the UI or the parameters changes (`tools/cymbalis_identity`: every preset bit for bit as before).

**The pool** (`plugin/dsp/EnginePool.h/.cpp`, library `cymbalis_pool`; plain C++, no JUCE; only `cymbalis_bench` links it):

- **One block.** The caller queues each engine's strikes and pedal moves at their sample offsets, then `render()` renders every engine into its own buffer, split at its events as the plugin splits at MIDI events, and mixes the buffers.
- **The mix, in a fixed order.** The buffers are summed engine 0, 1, 2 … into the output, whichever thread rendered them. Float addition is not associative, so summing in the order the engines finish would change the last bits from run to run. With a fixed order the output is bit-identical at any number of threads:
  - each engine keeps its own state and random sequences;
  - an engine is rendered by one thread at a time;
  - the workers take the calling thread's floating-point mode (flush to zero) before each engine.
- **The hand-out.** One atomic counter hands the engines out, heaviest first, and the calling thread takes engines from it too:
  - **struck in this block:** by their number of strikes, then their ringing modes;
  - **still ringing:** by their ringing modes (`FastEngine::activeModes`: every mode during a contact). It is a field read, as cheap a cost estimate as the engine has; a strike costs far more than a block of ringing (above), hence strikes first;
  - **silent** (`isSilent`) last: about 1 µs a block.

  The counter also carries the block's number, so a worker that wakes late can't take an engine of the next block.
- **Waiting.**
  - **The caller** waits only for engines already in progress on a worker, never for work it could take itself.
  - **When fewer than two engines need rendering** (struck, or not silent), the caller renders the block alone and no worker is woken.
  - **Otherwise** it wakes as many workers as there are engines to share, up to threads − 1.
- **The workers** (threads − 1) are made in `prepare()` (sample rate, block size, engines), never on the audio path. Between blocks a worker:
  - spins for 50 µs (`EnginePool::kDefaultSpinMicros`), then sleeps on a semaphore of its own (macOS: a Mach semaphore, available from macOS 11, unlike `os_sync_wait_on_address`; Linux: a POSIX semaphore);
  - is woken by the caller with a flag exchange and a signal: no lock, no allocation, and no system call on the audio path but that signal.

  **Why 50 µs.**
  - **It is about twice what waking a sleeping real-time thread costs** on a Mac, so a worker never wastes more than about two wake-ups' worth of CPU waiting.
  - **It is a small part of the shortest block** (667 µs at 96 kHz / 64), so it bounds the cost: at most 50 µs per worker per block, 7.5 % of a core at 96 kHz / 64 and 1.7 % at 44.1 kHz / 128.
  - **It bridges the gap to the next block only when that gap is short,** which is when blocks come back to back and the deadline is near. Otherwise the workers sleep and the next block pays a wake-up.

  The bench measures the alternative, workers spinning through the whole block.
- **Real time.**
  - **Policy.** The workers run with the time-constraint policy `cymbalis_bench --dense` gives its own thread (`EnginePool::makeRealtime`): period one block, computation half of it, constraint one block. Linux: SCHED_FIFO where permitted.
  - **The workgroup hook.** `Options::joinWorkgroup` and `leaveWorkgroup` are called once on each worker thread, at its start and its end, for the host's audio workgroup. The plugin will pass JUCE's `AudioWorkgroup` there in a later step. JUCE 7.0.12's AU wrapper delivers it (`AudioProcessor::audioWorkgroupContextChanged`); its VST3 wrapper doesn't, so there the time-constraint policy is the only route. The bench has no workgroup and leaves the hook empty.
- **The engine count** is fixed for the pool's life; changing it means `prepare()` again, off the audio path. `release()` (and the destructor) stop and join every worker.
- **Checked:**
  - a ThreadSanitizer build of the bench on Linux (GCC 13), on short 4-thread kit cases, reports no data race, with workers spinning 0, 5, 50 and 1000 µs;
  - every threaded mix in every bench run is bit-identical to one thread's.

**The kit benchmark** (`cymbalis_bench --kit`, `tools/cymbalis_bench/Kit.cpp`):

- **The kit, in order** (the first N play):
  1. NOVA RIDE
  2. 14" HI HATS, its pedal moving as in `--dense`
  3. 16" THIN CRASH
  4. 18" MEDIUM-THIN CRASH (DARK CRASH 18" until its removal, 2026-12-05)
  5. STINE FLAT RIDE
  6. 22" RAVEN MEDIUM-THIN RIDE
  7. SWISH
  8. EXTRA PAPER THIN 24"
  9. HAMMERED THIN RIDE
  10. SMOKE FLAT RIDE, from `resources/presets/archive/`, read as a file
- **The patterns.** Each comes from fixed seeds, one random sequence per cymbal, so the first N cymbals play the same at every N and every sample rate.
  - **groove:** 140 bpm.
    - The ride plays 8ths on BOW, one in four on BELL, at velocities 0.45–0.75.
    - The hi-hat plays 8ths on TIP.
    - Each other cymbal crashes on EDGE (0.8–1.0) once every 2 bars, cymbal k on beat k − 3 of the two bars.
    - On bar 1 of every 4, the ride, 16" THIN CRASH and 18" MEDIUM-THIN CRASH hit on the same sample.
    - It starts one bar early (the lead, in which cymbals 7–10 crash). The timed part starts on bar 1.
  - **stress:** every cymbal is hit every 200 ms, on a random row at a random velocity (0.3–1.0). Every 4th hit lands on the same sample for all cymbals; the others are 20 ms apart from cymbal to cymbal. The lead is 0.8 s, and the timed part starts on a hit of every cymbal.
  - **quiet:** 10 cymbals, the ride playing its groove part and the nine others silent. They are never struck, which is the same state as rung out (`isSilent`). Against the ride alone it gives what a silent cymbal costs per block.
- **The cases:** N = 1, 2, 4, 6 and 10 cymbals; threads 1 up to the performance cores (1 cymbal only at 1 and the most, since the pool never wakes a worker for one); 44.1 and 96 kHz; 128- and 64-sample blocks.
- **Each run:**
  - builds fresh engines, so every run starts from the same state;
  - renders the lead back to back;
  - waits for the workers to fall asleep;
  - then renders the timed seconds block by block, each block waiting for its deadline, on a real-time thread as `--dense` does.
- **Repeats.** Each case runs three times in turn, at every thread count each time, and the smallest time per block is kept: the runner is a virtual machine.
- **Failures.** The run fails if any run's mix differs from its case's one-thread mix by a single bit in any block (lead included), or if a sample is not finite. It never fails on timing.
- **Run length.** The bench defaults to 60 s per run. CI runs 2 s: the whole set at 60 s would take about 6 hours. A step of about 15 minutes keeps the job within its hour.

**Reading it.** One table per pattern, one row per case:

- **Mean, p99, p99.9, worst:** the block time as a percentage of the block's duration. The p99.9 of a 2 s run is close to its worst: 689 blocks at 44.1 kHz / 128, 3000 at 96 kHz / 64.
- **Over 100 % / over 70 %:** blocks that missed the deadline, and blocks with little margin left.
- **Speed-up:** one thread's mean and p99 over this row's.
- **Workers' CPU:** all the workers together, as a percentage of one core, spinning included, and the part spent rendering. The difference is what waiting costs.
- **Wake-up:** from the caller's dispatch to a worker starting, median and p99, and how many wake-ups found the worker asleep. A spinning worker starts in under a microsecond.
- **Blocks shared:** the blocks the workers were woken for.

Then the quiet cymbals, and the 10-cymbal cases with the workers spinning through each block (3 ms), for comparison. A one-thread row is in every table: it is the reference.

**First CI numbers** (run 45648241812, 2026-11-25; Apple M1, virtual, 3 performance cores; 2 s per run, smallest of 3 runs per block; workers sleeping after 50 µs).

- **Bit identity:** all 336 threaded runs are bit-identical to one thread's.
- **The step** took 13.8 minutes and the job 47.6.

Ten cymbals, block time as a percentage of the block (mean / worst / blocks over 100 %):

| Rate / block | Pattern | 1 thread | 2 threads | 3 threads | 3 threads, workers spinning through |
|---|---|---|---|---|---|
| 44.1 kHz / 128 | groove | 36 / 87 / 0 | 24 / 64 / 0 | 17 / 42 / 0 | 8.7 / 19 / 0 |
| 44.1 kHz / 128 | stress | 41 / 168 / 3 | 26 / 83 / 0 | 13 / 44 / 0 | 12 / 34 / 0 |
| 44.1 kHz / 64 | groove | 45 / 174 / 7 | 23 / 80 / 0 | 20 / 75 / 0 | |
| 44.1 kHz / 64 | stress | 42 / 272 / 17 | 23 / 155 / 1 | 22 / 109 / 1 | |
| 96 kHz / 128 | groove | 43 / 102 / 1 | 38 / 125 / 3 | 28 / 114 / 1 | |
| 96 kHz / 128 | stress | 45 / 136 / 7 | 35 / 184 / 2 | 32 / 134 / 2 | |
| 96 kHz / 64 | groove | 36 / 170 / 9 | 29 / 126 / 2 | 17 / 62 / 0 | 17 / 71 / 0 |
| 96 kHz / 64 | stress | 45 / 250 / 28 | 38 / 163 / 48 | 32 / 189 / 6 | 19 / 118 / 2 |

The spinning-through runs have their own one-thread rows: 34 / 84 / 0 and 48 / 158 / 1 at 44.1 kHz / 128, 39 / 162 / 29 and 45 / 292 / 34 at 96 kHz / 64.

What they say:

- **How much of the difference is the runner's.**
  - With one cymbal the pool never shares a block, so its rows at 1 and at 3 threads do the same work. Yet their means differ by up to 1.6× (stress, 44.1 kHz / 128: 12.7 % against 7.7 %) and their worst blocks by up to 1.7×. In 7 of the 8 pairs the one-thread row is the slower, which inflates the speed-ups somewhat.
  - The same one-thread case measured in the two steps differs by up to 16 % in mean and 17 % in worst block.
  - So, at 2 s per run on this virtual machine, differences under about 1.5× between rows are noise. The large ones hold: blocks over 100 % going from dozens to a few, worst blocks halving.
- **Where one thread misses the deadline.**
  - **44.1 kHz / 128:** never in the groove up to 10 cymbals (worst 87 %). In the stress pattern from 6 cymbals: 1 block at 6, 3 at 10 (worst 168 %).
  - **44.1 kHz / 64:** from 4 cymbals in both patterns. At 10: 7 blocks in the groove, 17 in the stress pattern (worst 272 %).
  - **96 kHz / 128:** from 2 cymbals (worst 232 % in the groove, the ride and hi-hat struck in one block).
  - **96 kHz / 64:** already with one: 6–7 blocks over, worst 152 %. A single NOVA strike outruns a 667 µs block (`--dense`, same run: NOVA's worst block is 238 % there). The pool can't help, since the unit of work is one engine for one block.
- **What each thread buys.**
  - **44.1 kHz:** a second thread clears the misses but one at 10 cymbals, 64 samples; the mean speed-up is about 1.5–2× at 10 cymbals. A third thread brings the worst blocks to 42–44 % at 128 samples (75–109 % at 64), with mean speed-ups of 1.9–3.1×.
  - **96 kHz:** less. 2 threads give 1.1–1.3×, 3 threads 1.4–2.1×, and blocks over 100 % remain at 64 samples.
- **What waiting costs.**
  - **Sleeping (50 µs spin), the default:**
    - **wake-up:** median 27–44 µs, p99 110–340 µs at 96 kHz / 64 and up to 1 ms at 44.1 kHz / 128 (a longer sleep, a slower wake on this virtual machine);
    - **CPU:** the workers' CPU beyond rendering is 2–18 % of a core;
    - **share of wake-ups:** 83–100 % of them found the worker asleep.

    At 96 kHz / 64, a 30–40 µs wake-up is 5–6 % of the block, and the p99 up to half of it. That is why 2 threads there did no better than 1 in the stress pattern (48 blocks over against 28).
  - **Spinning through (3 ms):** the wake-up is 0.3–0.4 µs, and the misses go (96 kHz / 64 stress: 2 blocks over 100 %, 3 over 70 %, against 6 and 69 sleeping). But the two workers use about two whole cores (180–200 % of one) to render 19–43 % of one. In a host that is 1.6–1.8 cores taken from every other track and plugin. Rendering itself also got faster when the cores were kept busy (44.1 kHz / 128 groove: mean 8.7 % against 16.7 % sleeping), so this virtual machine pays for idle cores waking up. Real hardware, and an audio workgroup (AU), may pay less.

    The choice between the two, or something in between, is for a later step, measured in a host:
    - spin only after a heavy block;
    - spin until the block's expected end;
    - the workgroup.
- **Quiet cymbals.**
  - **Cost:** one silent cymbal costs between −2 and +14 µs a block here. That spread is noise: the same case's one- and three-thread rows differ by more than the nine silent cymbals add. Locally the cost is 1–2.5 µs, so a silent cymbal is close to free (under 0.5 % of a block).
  - **What does cost:** cymbals in their quiet tails (above), which can last 70–110 s after a hit at −130 dB and below. The project session's "about 3 % each" was most likely such ringing, not silence.

**Local numbers (Linux container, Intel Xeon 2.1 GHz, 4 cores, a virtual machine; not the target).** 44.1 kHz / 128, 10 cymbals, blocks back to back:

| Threads | groove: mean | stress: mean | stress: worst |
|---|---|---|---|
| 1 | 28 % | 35 % | 89 % |
| 4 | 9.6 % | 11.7 % | 31 % |

- **Speed-ups:** about 1.9× with 2 threads, 2.5× with 3 and 3× with 4.
- **A sleeping worker wakes in about 13–50 µs** (p99 40–160 µs); a spinning one in 0.5 µs.
- **A silent cymbal costs about 1–2.5 µs a block.**

**What makes splitting harder** (nothing changed here):

- **The engine shares nothing between instances.** No static or global state; the bake is shared read-only. So engines render in parallel without locks.
- **The profile build's part timers are global** (`EngineProfile.h`, "for one engine on one thread"), so `--kit` is in `cymbalis_bench` only, not in `cymbalis_bench_profile`.
- **`FastEngine` must not be copied.** Its implicit copy constructor exists, but a stick voice points into its own engine's noise buffer (`StickVoice::noise`), so a copy would read the original's. The pool holds pointers and never copies; the bench builds a fresh engine per run.
- **The unit of work is one engine for one block.** One cymbal's strike can't be split across threads, so a block in which a single NOVA strike outruns the deadline stays over it at any thread count. Locally, at 96 kHz / 64, one cymbal's worst block was 103–110 % at every thread count.
- **Quiet tails are rendered for a long time.** A component stops being rendered below 1e-9 × its level. This is what step 1 measured; step 3, "One silence rule: 140 dB below a full hit" below, has the rule since.
  - **One strike at 0.8 on each row** (44.1 kHz) rings until `isSilent` for:
    - CRASH 16": 72–78 s;
    - EXTRA PAPER THIN 24": 81–101 s;
    - STINE FLAT RIDE: 102–113 s;
    - KONSTAN: 40–48 s.

    For CRASH 16", EXTRA PAPER THIN and STINE, everything after 60 s is 130–180 dB below full scale.
  - **After 4 s of strikes** (every 200 ms, each row in turn), the others are silent within 26–33 s (HI-HAT within 2 s). CRASH 16", EXTRA PAPER THIN and STINE are still not silent 60 s later.
  - **The cost:** a cymbal in such a tail costs about 13 µs a block at 44.1 kHz / 128 (locally), against about 1 µs silent.

  This was not changed in step 1: the skip threshold is part of the sound. Step 3 changed it, with Kris's approval.

### Multi-cymbal rendering (step 2): the shared job pool

Step 2 (Kris, 2026-11-25) of the plan "Cymbalis + Tympanis: one physically modelled kit". The pool from step 1 becomes instrument-neutral: **dhpool** (`shared/dhpool/`, `shared/dhpool/README-pool.md`), a job pool that can schedule Cymbalis's cymbals and Tympanis's drums alike. `EnginePool` is rebuilt on top of it. **The plugin still doesn't use the pool:** nothing changes in the plugin, the sound, the UI or the parameters (`tools/cymbalis_identity`: every preset bit for bit as before).

**Why scheduling and mixing are separate now.**
- **What step 1's pool owned:** `FastEngine` only, plus the events, the float buffers and the mix.
- **What Tympanis needs instead:**
  - its drums render in double precision through its own `Kit`;
  - its snare buzz is a coupling pass that runs after every drum has rendered (`Kit::renderChunk`, Tympanis `plugin/dsp/Engine.cpp`). Each snare is driven by the rest of the kit's mix, the snares in order, each hearing the earlier snares' sympathetic ring and wires.

  A pool that mixes can't do that.
- **dhpool only hands out jobs:** `run(count, order, fn, ctx)` calls `fn(ctx, order[k])` for every k, on the calling thread and the workers, and returns when all are done. `fn` is a plain function pointer, so nothing is allocated.
- **The caller owns everything else:** the events, the buffers (float or double), the hand-out order, the mix, and any serial work between runs.

**What dhpool keeps from step 1:**
- the atomic hand-out with a generation, so a late worker never takes a job of another run;
- the spin-then-sleep handshake, with no wake-up lost or left over;
- the time-constraint policy on the workers. The period is now an option (one block), since the pool no longer knows the block;
- no lock, allocation or system call on the audio path but the wake-up signal;
- a clean shutdown;
- with `count < 2` or one thread, the caller runs the jobs alone and wakes no worker. Each run hands the caller's floating-point control to the workers, as before.

**New in dhpool:**
- **Several runs per block.**
  - `run()` may be called more than once in a block, for example the drums, then the snare pass on the caller, then more parallel work.
  - After its last job a worker spins for 50 µs before it sleeps, so a run that follows a short serial pass finds it awake.
  - In the self-test (two runs and two serial passes per block, a 1.5 ms pause every 8th block), only the first run after each pause needed a worker woken from sleep: 256 of 3966 wake-ups at 2 threads, 2000 blocks.
  - A serial pass longer than the spin puts the workers to sleep, and the next run pays a wake-up (30–40 µs on CI's Mac, step 1).
- **The workgroup generation.**
  - **Step 1's limit:** each worker joined its workgroup once, at its start.
  - **The fix:** `setWorkgroupHook(join, leave)` may now be called at any time off the audio path, as from JUCE's `audioWorkgroupContextChanged`, which hosts can call more than once. It publishes a new hook pair and bumps a generation.
  - **Each worker** checks the generation at every wake-up and, if it changed, leaves the workgroup it joined and joins the new one before it takes a job. A worker joins the current hook at its start and leaves it at its end.
  - **The calling thread never joins.** Hook pairs no worker holds any more are freed at `release()`. They are few: one per call.
- **The caller's wait.** In a shared run, the time from the hand-out counter running out (the caller has nothing left to take) to the last job still on a worker returning. It is the cost of a worker being slow, late or preempted mid-job, which the review of #74 asked to see. It is kept with the wake-up delays when timing is asked for, and `cymbalis_bench --kit` reports its median, p99 and max per case.
- **Size.** At most 4095 jobs per run: the counter holds a 40-bit generation, a 12-bit count and a 12-bit next job.

**`EnginePool` on dhpool.** Its interface and behaviour stay:
- the per-engine event queues and float buffers;
- the hand-out order: struck, then ringing, then silent;
- the fixed-order mix;
- one thread when fewer than two engines need rendering.

What changed:
- **The run holds only the engines that need rendering.** The caller renders the silent ones itself after the run. Their cost is about 1 µs each. Step 1 put them at the end of the hand-out, so the caller almost always took them anyway. This keeps step 1's number of workers woken: one per engine to share, up to threads − 1.
- **`setWorkgroupHook`** passes dhpool's through, and `callerWaitsMicros()` is new.
- **Bit identity is checked against step 1.** `tools/cymbalis_bench/EnginePool74.*` is a copy of step 1's pool, unchanged but for its name and kept for the bench only. For every `--kit` case, the bench renders the same events through it at the case's most threads (blocks back to back) and requires the new pool's one-thread mix to match it in every block, lead included.

**Checked:**
- **ThreadSanitizer** (GCC 13, Linux): the self-test (full and `--quick`) and 4-thread `--kit` cases (stress and groove, 4 cymbals; spin 0, 50 and 1000 µs; paced and back to back) report no data race.
- **The self-test** (`dhpool_selftest`, also in CI): every job exactly once per run; the same bits at 1–4 threads with flush to zero on and off; two runs per block; workgroup hook changes reaching every worker, never the caller, each join with its leave; 60 prepare / release cycles leaving no thread behind.
  - **It catches a pool without the floating-point hand-over.** Checked with a copy of the pool with that line removed: its results differ at 2–4 threads.
  - **Step 1's bench never tested that hand-over:** its workers were created after the bench turned flush to zero on, and a new thread takes its creator's mode. The self-test now starts the workers in the other mode.
- **Locally,** every `--kit` case is bit-identical at 2–4 threads to one thread, and to step 1's pool (44 cases).

**First CI numbers** (run 45664324717, 2026-11-25; Apple M1, virtual, 3 cores; against step 1's run 45648241812).

- **Checks.** All 336 threaded runs are bit-identical to one thread, and all 48 cases' one-thread mixes to step 1's pool. The self-test passed, in 0.3 minutes.
- **Time.** The kit step took 14.1 minutes (step 1: 13.8), the job 47.9 (47.6).

Ten cymbals, mean / worst / blocks over 100 % (% of the block), step 1 → step 2, and step 2's caller wait at 3 threads (median / p99 / max, µs):

| Rate / block | Pattern | 2 threads | 3 threads | Caller's wait, 3 threads |
|---|---|---|---|---|
| 44.1 kHz / 128 | groove | 24 / 64 / 0 → 23 / 52 / 0 | 17 / 42 / 0 → 15 / 40 / 0 | 0.2 / 305 / 1816 |
| 44.1 kHz / 128 | stress | 26 / 83 / 0 → 33 / 90 / 0 | 13 / 44 / 0 → 16 / 36 / 0 | 58 / 283 / 2735 |
| 44.1 kHz / 64 | groove | 23 / 80 / 0 → 26 / 159 / 1 | 20 / 74 / 0 → 17 / 74 / 0 | 10 / 270 / 9991 |
| 44.1 kHz / 64 | stress | 23 / 155 / 1 → 25 / 99 / 0 | 22 / 109 / 1 → 23 / 109 / 1 | 16 / 427 / 5074 |
| 96 kHz / 128 | groove | 38 / 125 / 3 → 43 / 108 / 2 | 28 / 114 / 1 → 29 / 93 / 0 | 34 / 886 / 5662 |
| 96 kHz / 128 | stress | 35 / 184 / 2 → 34 / 191 / 1 | 32 / 134 / 2 → 26 / 129 / 1 | 30 / 650 / 6668 |
| 96 kHz / 64 | groove | 29 / 126 / 2 → 29 / 164 / 3 | 17 / 62 / 0 → 21 / 70 / 0 | 9.3 / 185 / 6536 |
| 96 kHz / 64 | stress | 38 / 163 / 48 → 38 / 194 / 23 | 32 / 189 / 6 → 32 / 191 / 5 | 20 / 301 / 6554 |

What they say:

- **No measurable change from step 1.**
  - Over all groove and stress cases, the mean block time is within 1 % of step 1's at 2 and 3 threads (geometric mean of the ratios: 1.01 and 1.01), and the worst blocks 4 % lower (0.96).
  - Blocks over 100 %: 98 → 64 at 2 threads, 54 → 49 at 3.
  - The one-thread rows, whose code did not change, move as much: 0.99 in mean, 275 → 278 blocks over. So these differences are the runner's.
- **The caller's wait, in shared blocks, pooled over the three runs:**
  - **Median:** usually about 0.1 µs (the caller finishes last or waits for nothing). It is 28–77 µs in a few cases, where a worker holds the heaviest cymbal, a NOVA strike, while the caller finishes the light ones.
  - **p99:** 20–890 µs, typically about 220 µs.
  - **Max:** 0.3 to 12 ms in every threaded case, typically about 4 ms. That is a worker stopped mid-job for several milliseconds. On this virtual machine a thread on the deadline sometimes loses its core for that long, and the one-thread runs see the same directly (`--dense`'s worst block per run: 3–27 ms).
  - **Why the block tables don't show them:** the block tables keep the smallest of the three runs per block, and no stall falls on the same block twice. The caller-wait stat, pooled over the runs, shows what each such stall costs once a cymbal is on another thread: the caller can't take back an engine in the middle of its block.
  - **What could reduce them** is for a later step, measured in a host on real hardware: the host's audio workgroup (the hook is ready), smaller jobs, or the caller taking the heaviest engine itself before waking the workers.
- **Wake-ups:** median 27–28 µs, as in step 1 (27–44 µs).
- **Quiet cymbals:** again within the noise (−12 to +12 µs per silent cymbal).

**Driving Tympanis's `Kit` with dhpool.** Read at Tympanis `ab23ec8`; nothing in Tympanis is changed here.
- **`Kit::renderChunk` does everything in one private function:** each drum into its own double buffer, the mix, the snare pass and the stereo gains. dhpool can't be put under it from outside. `Kit` would need its stages exposed:
  - rendering one drum into its buffer, which becomes the job;
  - the mix, the snare pass and the stereo mix, which stay on the caller after the run.
- **The mix stays bit-identical.** `renderChunk` adds each drum into the mix in drum order as it goes, so summing the drums' buffers in drum order after a parallel run gives the same bits. `Drum::render` adds into its buffer, so each job clears its own first, as `renderChunk` does now.
- **The snare pass is serial by nature.** Each snare is driven by the mix with the earlier snares' sympathetic head and wires already in it, so the snares can't render in parallel without changing the sound. The pass stays on the caller between runs. It is cheap: per snare, its head modes × the samples, plus a band-passed noise bank.
- **Many short runs.**
  - Tympanis's `processBlock` renders each stretch between note-ons separately, and `renderStereo` splits a stretch into 1024-sample chunks. Each piece would be one run, so a flam makes 2–3 runs in a block. With the spin, only the first needs a wake-up.
  - A piece of a few samples (two hits close together) costs a whole dispatch for little work. A size below which the caller renders alone may be worth having; a later step, measured.
- **No cost estimate yet.** `Drum` has `silent()` but no cheap measure of its work: its active-mode count is private. Heaviest first would need a getter.
- **No shared state found.** No static or global state in Tympanis's engine; the kit data is shared read-only; every drum has its own noise generators. Double buffers make no difference to dhpool.
- **A question for the merge:** whether the cymbals should drive the snares' buzz too. If they should, the snare pass needs the whole kit's mix, cymbals included (float into double), before it runs.

### One silence rule: 140 dB below a full hit (step 3)

Step 3 of the plan "Cymbalis + Tympanis: one physically modelled kit". **Kris approved 140 dB on 2026-11-25.** `FastEngine` now stops rendering what has decayed 140 dB below a full hit, as Tympanis does: its −140 dB gate clears and skips a drum's slot that has decayed 140 dB below a full hit. The two engines then behave alike in the kit.

This is a sound change by definition, but only far below hearing. No parameter, UI or tuning changes. The bakes gain one field per slot.

**Before.** A mode or component stopped being rendered below the skip threshold, 1e-9 × the level (calibration × trim) of the last slot struck: Python's `amp_skip_threshold`, scaled to calibrated amplitudes. Against a velocity-1.0 hit on that slot, that was 159–197 dB down, depending on the slot (the table below). Quiet tails rang for up to 113 s ("Multi-cymbal rendering (step 1)", "Quiet tails are rendered for a long time").

**The measurement: why each slot has its own factor.**
- **What was measured:** per preset and slot, the peak of a velocity-1.0 hit at the slot's base position against the slot's level, with `tools/cymbalis_trims --skip-thresholds`:
  - the median peak of 16 hits, each with the next phase draw, first second, both channels;
  - HIT VARIATION off;
  - no trim, since a trim scales the peak and the level alike.
- **The result:** the ratios span −21.1 dB (HI-HAT TIP) to +16.7 dB (SWISH EDGE), 37.8 dB, not within ±6 dB of one value.
- **Why they spread:** the trims bring every slot's peak close to the others (0.07–0.27 at the plugin's level), while the levels themselves range from 0.03 to 2.45.
- **The consequence:** one constant would have left some slots' thresholds over 20 dB from 140 dB. So each slot gets its own factor:
  - **Where it lives:** `skip_threshold.rel` in the bake, stored by `tools/set_skip_thresholds.py` with the measurement beside it (`docs/BUILDS.md`).
  - **What it gives:** rel × calibration × trim is 140 dB below that slot's full hit.
  - **How the engine uses it:** in place of `amp_skip_threshold`, for the last slot struck, as before.
- **A bake without the factor** keeps `amp_skip_threshold` × level.

| Preset | Full-hit peak re level, by row (dB) | Old threshold re full hit (dB) |
|---|---|---|
| NOVA RIDE | BELL −15.0, BOW −8.1, EDGE −1.2, BELL2 −20.5, BOW2 +0.1 | −159.5 to −180.1 |
| HI-HAT | TIP −21.1, EDGE −11.2, FOOT −19.3 | −158.9 to −168.8 |
| CRASH 16" | BELL −9.5, BOW +5.4, EDGE +6.2 (shoulders as their rows) | −170.5 to −186.2 |
| KONSTAN CRASH 18" | BELL −16.1, BOW +12.1, EDGE +6.1 | −163.9 to −192.1 |
| STINE FLAT RIDE | BOW +14.0, EDGE −2.5, CENTER +13.4 | −177.5 to −194.0 |
| RAVEN | BELL −2.6, BOW +12.0, EDGE +4.4 | −177.4 to −192.0 |
| SWISH | BELL +5.2, BOW +7.3, BOW_SHOULDER +5.5, EDGE +16.7 | −185.2 to −196.7 |
| EXTRA PAPER THIN 24" | BELL +0.4, BOW +14.3, EDGE −0.2 | −179.8 to −194.3 |
| HAMMERED THIN RIDE | BELL −3.6, BOW +8.4, EDGE +3.5 | −176.4 to −188.4 |
| SMOKE FLAT RIDE (archive) | BOW and CENTER +10.7, EDGE +7.7 | −187.7 to −190.7 |

**Where it applies.** Every use of the skip threshold moves together:
- the segment threshold at the start of each free phase, which drops a mode and clears what the components and contacts left in it;
- the periodic drop of quiet modes and of components below it in every mode, every few control blocks.

Nothing else changes: the onset, the cascade, the dampings, the build-up, the hi-hat's choke and ring floor, and the NPZ edge envelopes. `Engine`, the Python-matching path, keeps 1e-9: the Python engine is locked and `Engine` mirrors it.

**The HI-HAT does not change at all.** Its strikes end by their own rules, at 120 dB under the strike's peak or after 8 s ("Hi-hat"), before the skip threshold matters. Its output is bit for bit as before in every check below, and its factors are stored only so that every slot has one.

**Checked in memory against `main`** (`tools/cymbalis_identity/run.sh --bound`, at 44.1 and 96 kHz, 128-sample blocks). Each sequence was rendered by both engines and compared as it went:
- **Single hits:** every row at velocities 0.2, 0.5 and 1.0, 120 s each.
- **Dense:** the `--dense` pattern for 60 s, with the bake's build-up, cascade and dampings, and the pedal moving on HI-HAT.

| Preset | Single hits: worst 10 ms window, 44.1 / 96 kHz (dB re full BOW hit) | Dense | RMS in the first 30 s, largest deviation |
|---|---|---|---|
| NOVA RIDE | −134.1 / −134.2 | −124.2 / −124.5 | 0.0004 dB |
| HI-HAT (re TIP) | identical | identical | 0 |
| CRASH 16" | −140.6 / −140.7 | identical | 0.0003 dB |
| KONSTAN CRASH 18" | −140.8 / −140.8 | identical | 0.0006 dB |
| STINE FLAT RIDE | −142.6 / −142.9 | identical | 0.0005 dB |
| RAVEN | −140.9 / −141.1 | identical | 0.0023 dB |
| SWISH | −139.3 / −141.5 | identical | 0.0074 dB |
| EXTRA PAPER THIN 24" | −140.4 / −140.5 | identical | 0.0005 dB |
| HAMMERED THIN RIDE | −138.0 / −138.1 | identical | 0.0022 dB |

- **The difference stays inside the bound.** Its RMS over 10 ms windows stays under −120 dB re a velocity-1.0 BOW hit (HI-HAT: TIP), as `main` plays it, everywhere: at worst −124.2 dB (NOVA, dense), and −134 to −143 dB for single hits. The largest single sample is −119.7 dB (NOVA, 96 kHz), far below 24-bit resolution at the plugin's output level.
- **No step at a drop.** A mode dropped at −140 dB leaves a step under −140 dB of the full hit, and no window around a drop shows more than that.
- **Loudness is unchanged.** In the first 30 s after each hit, the RMS of every 1 s window where `main`'s is above −100 dB re the hit is within 0.0074 dB of `main`'s (bound 0.01 dB).
- **Why dense playing barely changes:** strikes every 24 ms keep almost every mode above both thresholds. Only NOVA differs there, by −124 dB. Most likely, among its 2270 modes, some are excited by a strike below the new threshold and are dropped at the segment's start. Each is under −140 dB, and together they give the −124 dB. This is not traced mode by mode.

**The tails, one hit at 0.8 on each row, 44.1 kHz,** time until `isSilent`, `main` → now:
- CRASH 16": 72–78 → 53–57 s;
- EXTRA PAPER THIN 24": 81–101 → 57–68 s;
- STINE FLAT RIDE: 102–113 → 66–88 s;
- KONSTAN CRASH 18": 40–48 → 33–35 s;
- NOVA RIDE: 19–27 → 16–21 s;
- RAVEN: 27–33 → 21–24 s;
- SWISH: 29–30 → 21 s;
- HAMMERED THIN RIDE: 27–30 → 21–23 s;
- HI-HAT: 1.8–2.3 s, unchanged.

The long rides still ring for a minute or more. Their slowest modes (T60 of 25–40 s) need that long to fall 140 dB below the hit, and the rule keeps them until then. The cost of a cymbal in its tail falls as its modes drop one by one, and the tail ends 20–35 s sooner than before.

**Cost.**
- **One hit's tail, timed directly** (a BOW hit at 0.8, 120 s at 44.1 kHz / 128, both engines in one program, smallest of 3 runs, the Linux container):
  - the whole ring costs 18–35 % less CPU;
  - at 20–30 s after the hit a block costs a third to two-thirds less;
  - by 40 s both engines are close to the silent floor of about 1 µs a block.

| Preset | CPU for the 120 s, main → now (ms) | µs per block at 20–30 s | at 40–50 s |
|---|---|---|---|
| NOVA RIDE | 217 → 179 | 2.8 → 1.8 | 1.7 → 1.8 |
| CRASH 16" | 192 → 145 | 3.3 → 1.8 | 1.5 → 1.4 |
| KONSTAN CRASH 18" | 205 → 153 | 3.6 → 1.6 | 1.3 → 0.9 |
| STINE FLAT RIDE | 256 → 193 | 7.5 → 4.0 | 2.4 → 1.6 |
| RAVEN | 163 → 125 | 3.1 → 1.0 | 1.0 → 1.0 |
| SWISH | 150 → 105 | 1.9 → 0.9 | 0.9 → 0.9 |
| EXTRA PAPER THIN 24" | 304 → 214 | 7.5 → 3.2 | 2.5 → 1.7 |
| HAMMERED THIN RIDE | 275 → 178 | 1.9 → 1.0 | 0.9 → 0.9 |

- **On CI** (run 45685356961, against #75's run 45664324717):
  - **Real time:** every preset stays at 3× real time or better. The CPU benchmark's worst is NOVA at 96 kHz, 13.7 % of a core (#75's run: 16.5 %).
  - **`cymbalis_bench --kit` shows no change it can measure, and none was expected.** Its quiet cymbals were never struck, so the rule doesn't touch them. Its groove and stress patterns strike every cymbal within seconds, so no tail comes near −140 dB inside a 2 s window.
  - **The differences are the runner's.** The kit's means moved by +4 to +18 % against #75's run, and its blocks over 100 % by up to ±70, in both directions. The one-thread rows, whose work the rule leaves unchanged inside those windows, moved just as much.
  - **Every threaded mix was again bit-identical to one thread, and to #74's pool,** for 316 + 20 runs and 48 cases.

## 602 and Bettis (Smoke Flat Ride, Hammered Thin Ride)

Added 2026-10-15. SMOKE FLAT RIDE was in the plugin until 2026-11-23, when 20" THIN FLAT RIDE took its place ("Stine Flat Ride" below); its bake is kept in `resources/presets/archive/`. The plugin is the reference (`CLAUDE.md`): these presets were ported with the Python engine as a guide and are checked by ear, with no render comparison. Both are baked with `nl_amount = 0`, as Nova is (Bettis's JSON sets 1.0). Nova Ride's bake is unchanged, and so is every code path it uses: each new mechanism is used only when a bake carries its data.

### What each preset uses

| | 602 (`602_Baseline3.json`) | Bettis (`Bettis_Baseline1.json`) |
|---|---|---|
| Modes | 900 | 780 |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) | same |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling and NPZ band envelope, 10 s window | same, 20 s window, with `edge_rms_correction` |
| Bow and bell strikes | standard coupling; no position weights (no ratio files) | standard coupling with edge and bell ratio weights |
| Onset ramp data | velocity-bracketed edge pk_t (2000 entries; see below) | velocity-bracketed edge pk_t, edge velocity tilt |
| Contact | none (`tip_contact_ms` 0): instantaneous strikes | none |
| MF / LF accumulators | off | MF in boost mode (depth 0.4, tau 3 s, max 1.4; bow 1, edge 1, bell 0.2); LF in boost mode (depth 0.2, tau 5 s, max 1.7, cutoff 2 kHz; bow 0.5, edge 1, bell 0.1), applied since live-engine decision 6 |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, NL | off | off |

Every other key the two presets set either has its default effect or is not read by the engine (`alpha_contact`, `stick_hp`).

### What was ported, and where

- **Bake tool** (`tools/bake_preset.py --preset 602|bettis`, entries in `tools/ab_common.py` `PRESETS`). New fields, written only when a preset uses them, so a Nova re-bake keeps its layout:
  - `shared.pk_t_edge_by_vel_s` and `pk_t_edge_velocities`: the velocity-bracketed edge pk_t, one row per velocity. Previously rejected.
  - `edge_npz`: the NPZ velocities, velw table, band envelopes (velocities × frames × bands, zero-padded as Python pads them), each mode's band, frame length, and the switches `edge_use_velw`, `edge_velw_normalize`, `edge_rms_correction`, `edge_band_env_onset_s`, the NPZ level exponent (`vel_gain_power`, default 0.7 there) and whether an edge band envelope file is set.
  - `effective.tau_ref_ms` and `bow_vp: null` when a preset has no velocity participation table.
  - `notes`: facts about the data (602's pk_t length).
- **Loader** (`plugin/dsp/Bake.{h,cpp}`): reads those fields (`EdgeNpz`, `pkTEdgeByVel`, `EngineParams::tauRefMs`, `SlotData::hasBowVp`). The stage gate now accepts `hertz_vel_scale`, NPZ edge data and the edge band envelope. An edge band envelope without NPZ data is accepted and reported as having no effect, because Python never applies it (`_eb_active` is never set).
- **FastEngine** (`plugin/dsp/FastEngine.cpp`):
  - `hertzVelocity()`: `hertz_vel_scale` (v² × H(f, τ(v)) / H(f, τ_ref), with v clipped to 1e-4..1).
  - `npzCoupling()`: for an edge strike, the velw row at the remapped velocity, peak-normalised, times v^p and a second set of random phases (Python draws both sets, lines 1033-1060).
  - Envelope strikes (`startEnvelope()`, `envelopeAt()`, `restartFrames()`): for its onset window, an edge strike's level in each mode is |coupling| × its band envelope × the in-frame decay `exp(−ln1000·(t mod 20 ms)/T60)` (lines 869-894). The band envelope is interpolated between the NPZ velocities, peak-normalised, and multiplied by the RMS correction. After the window the strike rings with its own decaying amplitude, as in Python; since 2026-12-02 from what each mode plays at the window's end (live-engine decision 30).
  - The bracketed edge pk_t is interpolated per strike, then the velocity tilt is applied as before.
  - A strike without a contact phase now gets its own decay at once. Before this, `FastEngine` set it only when a contact ended, which every Nova strike has.
- **`Engine`**, the Python-matching A/B path, rejects bakes that need any of these. It is retired, and they exist only in `FastEngine`.

### Live-engine decisions for these presets

1. **The band envelope belongs to its strike** (the superposition decision above). In Python, one envelope, that of the latest edge strike, replaces the level of every ringing mode, including energy from later bow strikes, and the onset ramp never applies again after it (lines 869-896). In the plugin, each edge strike's envelope drives only its own energy, and other strikes ring normally. A strike with an envelope has no onset ramp, as in Python.
2. **The shared oscillator does not decay for these two presets.** An envelope strike's level follows its envelope, not its T60, so every strike carries its whole decay (`oscWash_ = 0`). Nova keeps its oscillator decay.
3. **The control block divides the 20 ms frame.** It is 126 samples at 44.1 kHz, 120 at 48 kHz, 252 at 88.2 kHz and 240 at 96 kHz (7 or 8 blocks per frame), so the in-frame decay restarts on a control point. At each later strike, the next restart of every running envelope is rounded to the new control grid (at most half a block, about 1.4 ms, once per strike). Nova keeps 128/256.
4. **Slots.** SMOKE FLAT RIDE: BOW and BOW2 play the 602 bow and EDGE the 602 edge. BELL and BELL2, labelled CENTER and CENTER2, play the 602 center (2026-10-17; silent before). 20" PAPERTHIN RIDE: BELL/BELL2 play the bell, BOW/BOW2 the bow, EDGE the edge. Those are the TIP versions. Since 2026-10-17 the bell and bow rows also offer SHOULDER copies (decision 14 under "Articulations and sticks"). EDGE is SHOULDER only (`docs/UI_SPEC.md` section 8). Bake entries: 602 `BOW` (`bow.json`, 0.5), `EDGE` (`edge.json`, 0.0), `CENTER` (a copy of `BOW` at 1.0, articulation id `center`), `BOW_SHOULDER` (a copy of `BOW`) and `CENTER_SHOULDER` (a copy of `CENTER`); Bettis `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), with no overlays, `BELL_SHOULDER` and `BOW_SHOULDER` (copies). Python has no center or shoulder data for these presets: those are plugin entries made of the tip data, to be tuned by ear (`docs/TUNING.md`).
5. **Level trims follow the SPEAR captures, capped by peak** (2026-10-15; they replaced trims that made every slot equally loud at velocity 0.9). All levels are at full velocity (1.0), the RMS of the first 500 ms (both channels).
   - BOW is matched to Nova BOW (tip), so the presets stay level with each other. It is never lowered, even where it peaks above 0.9.
   - EDGE and BELL go to their SPEAR target, the level the cymbal's loudest SPEAR captures have relative to its bow (mean over the first 500 ms; recording gain assumed equal). But they go no higher than the trim at which one hit peaks at 0.9 (about −1 dBFS) before the Volume knob.
   - Each hit draws its own random phases, so its peak changes from hit to hit, and the highest of many hits keeps rising the more hits are measured. "The peak of one hit" is therefore the 99th percentile of the peaks of 1024 hits (first second of each), each with the next phase draw of the preset's sequence, as the plugin plays them.
   - BOW2 and BELL2 share BOW's and BELL's bake entries and trims.
   - The 602's CENTER starts with BOW's trim. Measured again, it has no SPEAR target and is matched to Nova's BOW (tip) like BOW, so it gets BOW's trim.
   - The shoulder copies (602 `BOW_SHOULDER`, `CENTER_SHOULDER`; Bettis `BELL_SHOULDER`, `BOW_SHOULDER`) start with their sources' trims.
   - Each bake records, next to the trim (`slots[].level_trim`): `spear_target_db`, and where capped, `capped`, `capped_level_db`, `uncapped_gain_db` and `cap_reason`.
   - Measured with `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target SLOT=DB --peak-limit 0.9` (`docs/BUILDS.md`). Nova keeps its own trims (velocity 0.9, 1 s).
   - The 602 stays at EDGE VOICE FROM BOW 0 % with its EDGE trim −0.05 dB (Kris, 2026-10-31). At 100 % it would be −0.60 dB: the voiced edge is 0.55 dB louder over the first 500 ms.

   | Preset | Entry | SPEAR target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile) | Capped |
   |---|---|---|---|---|---|---|
   | SMOKE FLAT RIDE | BOW | 0 dB | −1.76 dB | 0 dB | 1.04 | no (BOW) |
   | SMOKE FLAT RIDE | EDGE | +2.8 dB | −0.05 dB | +2.8 dB | 0.90 | no |
   | 20" PAPERTHIN RIDE | BOW | 0 dB | −0.85 dB | 0 dB | 0.92 | no (BOW) |
   | 20" PAPERTHIN RIDE | BELL | +2.7 dB | +10.44 dB | +0.8 dB | 0.90 | yes (+12.32 dB would peak at 1.12) |
   | 20" PAPERTHIN RIDE | EDGE | +14.2 dB | +5.36 dB | +0.6 dB | 0.90 | yes (+18.95 dB would peak at 4.30) |

6. **One engine; a preset is data loaded into it.** The three bakes are parsed at plugin load. The processor owns one `FastEngine`, loaded with the current preset's bake. Choosing a preset, or restoring a session with a different one, goes the same way:
   - A loader thread builds the engine state for the new bake at the current sample rate and hands it to the audio thread through an atomic pointer, without locks. It takes over at the next block.
   - It continues the old engine's clock (`FastEngine::continueFrom`), so the engine clock never restarts. Only the clock carries over.
   - If the old cymbal is still ringing, it fades out over 30 ms (raised cosine) alongside the new one. The audio thread then hands it back, and the loader thread frees it.
   - Outside that fade only one engine exists. Nothing on the audio thread allocates, frees, locks or touches files.
   - The preset is session state, not a parameter.
   - The strike-phase random sequence starts from the loaded preset's own seed (20" MEDIUM NOVA RIDE 7, SMOKE FLAT RIDE and 20" PAPERTHIN RIDE 11), as in Python. This happens each time a preset is loaded: at plugin load, on a switch and on a session restore. Each bake's pick vectors and wander tables also come from its own seed.
   - The MF and LF accumulators belong to the cymbal and start fresh with the new one.
7. **Bettis bell and bow follow velocity linearly** (2026-10-25). With no measured velocity tables, Bettis's bell and bow strikes use the Hertz law, amplitude v² (`hertzVelocity`): −12 dB at MIDI 64 and −20 dB at MIDI 40, where Nova and every edge fall about linearly (−6 and −10 dB). On pads that left the bell and bow too quiet at mid velocities.
   - The fix is a velocity curve (`docs/TUNING.md`) on the four bell and bow articulations, tip and shoulder (`bell`, `bow`, `bell_shoulder`, `bow_shoulder`): `vel_0.6_db` 4.437 (20·log10(1/0.6)) and `vel_0.3_db` 10.458 (20·log10(1/0.3)). Interpolated in log velocity, it turns v² into v at every velocity, within 0.001 dB down to 0.15; below 0.3 the same slope continues.
   - It is the bake's tuning block, applied with `tools/apply_tuning.py`; re-baking Bettis drops it, as any tuning.
   - Level only: the Hertz law's spectral term (softer strikes darker) stays. At velocity 1.0 the curve is 0 dB, so the trims (decision 5, measured at 1.0) and full-velocity hits do not change.
   - EDGE is not touched: its NPZ captures are already linear in velocity. The 602 and Swish are not changed yet.

### Things in the source data or engine that look wrong (ported as they are)

- **602 notes vs parameters.** The 602 JSON's notes say `t60_scale=2.5`, but the parameter is 3.5. They also say "same 2000-mode pool as B1/B2", but the fingerprint has 900 modes. The NPZ notes say it is for the 900-mode v3 fingerprint.
- **602 pk_t length.** `602_pkt_data.json` has 2000 entries per array for 900 modes. Python reads them by position, so the first 900 are used (f.17). The bake does the same and records it.
- **The NPZ velocity remap adds the lowest velocity twice (fixed in the plugin, 2026-10-15).** At line 1051, `_evels[0] + np.interp(..., _evels)` gives a mapped velocity from 2 × v_min to v_min + v_max, so the softest velw rows are never used. That meant 0.15–0.25 for 602 (every strike was shifted up by about 0.15, and from about 0.87 up the 1.0 capture played), and 0.273–0.355 for Bettis (from about 0.72 up the 1.0 capture played). `FastEngine::npzCoupling` now does what the comment intends: the sqrt remap over the captured velocities, with no extra offset; each capture maps to itself, and below the softest capture its row is used. Only the velw coupling used the shifted velocity. The band envelopes always interpolated at the true velocity and are unchanged.
- **The NPZ envelopes are shorter than their windows.** 602's run 8–9 s for a 10 s window; Bettis's run 12.8–16.2 s for a 20 s window. Velocities with fewer frames are zero-padded, and the last frame is held after the data ends. A strike's level therefore drops toward zero before the window ends, then jumped to its exponential decay when the window ended: the decay from the strike, at the mode's T60. Ported as is until 2026-12-02; since then the ring continues from what each mode plays at the window's end (live-engine decision 30), so a mode the envelope has brought to 0 stays at 0.
- **The in-frame decay is a 50 Hz sawtooth.** It restarts every 20 ms (`t_in_frame`, line 891), which amplitude-modulates every envelope mode at 50 Hz by up to e^(−6.9·0.02/T60) per frame: 37 % for a 0.3 s T60.
- **The pk_t ramps have no effect in these presets.** With the NPZ envelope active, the edge pk_t ramp never applies (it is skipped whenever the envelope is active), and bow strikes never ramp. Bettis's velocity-bracketed pk_t and edge velocity tilt are therefore inaudible here.
- **Bettis's LF accumulator is inert in Python.** It is in boost mode (`lf_max_scale` 1.7), which never scales amplitude (line 914), and `lf_wander_rate_boost` is 0 with `wander_depth` 0. The plugin applies the LF scale in both modes (live-engine decision 6), so Bettis's LF builds up to ×1.7 on repeated hits.
- **Bettis's `edge_band_env_path` file is never used.** It is a 4-band, 200-frame envelope that the NPZ path overrides. 602's file is an all-zero trigger: it only switches the NPZ envelope on.
- **NPZ edge coupling ignores the excitation table.** It skips `exc_norm`, the edge position weights and `edge_level_boost`. The calibration strike (Python's `_compute_calib_scalar`) is rendered without the band envelope, so the calibration scalar does not reflect the envelope's level. The trims make up for it.
- **`hertz_vel_scale` scales amplitude by v².** Its docstring says the Hertz peak force goes as v^(6/5); the code comments that v² is a perceptual calibration. Bettis's bell and bow are offset to v by a velocity curve (decision 7).

## Swish (22" China)

Added 2026-10-17. As for the 602 and Bettis, the plugin is the reference: Swish was ported with the Python engine as a guide and is checked by ear, with no render comparison. It is baked with `nl_amount = 0`, as its JSON sets. 20" MEDIUM NOVA RIDE, SMOKE FLAT RIDE and 20" PAPERTHIN RIDE play bit for bit as before (checked), because each new mechanism acts only where a bake asks for it: a stick gain above 0, or an NPZ band envelope switched on by the bake.

### What Swish uses

| | Swish (`Swish_Baseline1.json`) |
|---|---|
| Modes | 900 (every mode is born before `birth_gate_s` 100) |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Contact | per mode (`permode_contact`, `tip_contact_ms` 2.0): tip and shoulder taus 2 and 7 samples, `sigma_ratio` 0.28, 13 samples at 44.1 kHz; the same at every position, as Nova's |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (6 velocities, 0.2–1.0) and, switched on by the bake, the NPZ band envelope: 20 bands, 100 Hz–10 kHz, 20 s window, `edge_rms_correction` all 1, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the edge ratios (neutral, all 1) and the bell ratios (v11) as position weights |
| Onset ramp data | bow pk_t (BowV4), velocity-bracketed edge pk_t (6 velocities), edge velocity tilt (4 bands) |
| MF / LF accumulators | MF in boost mode (depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2); LF in boost mode (depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1), applied as live-engine decision 6 |
| Stick click | `bow_tip` only (`stick_gain` 6.0; 2–6 kHz, 8 ms, decay 3 ms; bow weight 1, bell 0, edge 0) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

Every other key either has its default effect or is not read by the engine: `alpha_contact`, `stick_hp`, `atk_len`, `atk_dec`, and `tip_contact_ms` and `shld_contact_ms` beyond switching the per-mode contact on (the per-mode contact uses only the taus).

### What was ported, and where

- **Stick click** (`_add_transient`, lines 1194-1211; `FastEngine::startStick`, `renderStick`, `butterworthBandPass2`). The plugin's first noise source.
  - **When.** `render()` calls it right after `_apply_strike` (line 620); `strike()` starts it after the strike's own random draws.
  - **The burst.** `int(stick_len_ms × 0.001 × rate)` standard normal values × `exp(−k / (stick_decay_ms × 0.001 × rate))`. Python draws them with `rng.standard_normal` from the strike rng. The plugin draws them from the same strike-phase sequence, at the same point, as Box–Muller pairs of uniforms. numpy's ziggurat is not reproduced, so the strikes after a bow-tip strike draw other phases than Python's would; there is no comparison.
  - **The band-pass.** `dsp_filters._bp`: scipy `butter(2, [lo, hi] / nyquist, 'band')`, here designed at the host rate as two biquads (checked against scipy: coefficients and response to about 1e-15). Each click has its own filter starting from zero, as Python filters each click on its own.
  - **The level.** `stick_gain` × the position weight (`stick_bow_weight` × bow fraction + `stick_bell_weight` × bell fraction + `stick_edge_weight` × edge fraction, Python's fractions of the strike position) × velocity^1.7, at the strike's level: calibration × level trim × velocity curve. Python scales the whole output by the calibration (line 704); the trim and the velocity curve are the plugin's, and the click keeps its balance with the strike it belongs to.
  - **Output.** Both channels, as in `render()` (where the right channel's 120 Hz high-pass follows; the plugin has none, decision 36).
  - **Rate.** Python runs at 44.1 kHz. The noise is scaled by √(rate / 44.1 kHz), so the band-limited burst keeps its level at every rate.
  - **Voices.** Eight, each with a burst buffer of up to 50 ms, allocated in `prepare()`. When all are busy the oldest is replaced. A voice ends when its burst is over and its filter has rung down below 1e-9 of the noise level, or a second after the burst; Python's filter runs to the end of the render. `strike()` and `process()` do not allocate. Per strike: the burst and the filter design; per sample: two biquads per running voice.
  - **Loader.** `stick_gain` is per articulation (an overlay sets it) and no longer counts as an engine-wide value. The band, length, decay and weights are read from the slot's parameters with Python's `p.get` defaults (2500 Hz, 9000 Hz, 8 ms, 3 ms, weights 1). `Engine`, the retired path, refuses a click. Every articulation of the other presets has `stick_gain` 0, so nothing changes there.
- **NPZ edge data with its own band layout.** The NPZ code of the 602 and Bettis already takes the band count from the data (`EdgeNpz::numBands`, `band_index`). Swish's 20 bands load as they are: `our_band_idx` agrees with `band_edges_hz` for every mode. The one place tied to the 22 bands is the onset shift, where each envelope band takes the shift band of its middle mode; for Swish 14 of the 20 envelope bands map to the shift band of the same number. Nothing assumes 22 envelope bands.
- **The edge band envelope, switched on by the bake.** Python builds the NPZ envelope only when an edge band envelope file is also set (line 691); `Swish_Baseline1.json` sets none, so Python never runs it. The bake sets `edge_npz.envelope_active` and records why in `edge_npz.envelope_set_by` and in its `notes` (`tools/bake_preset.py` `ENVELOPE_ON`), as the 602's all-zero trigger file does in Python. The loader accepts an `envelope_active` that differs from the preset's `edge_band_env` only with that note.
  - **With a contact.** Swish is the first preset with both a contact and an envelope. The envelope scales what the contact leaves, and its time runs from the strike, contact included (`_s0`, line 877).
  - **EDGE ONSET ENVELOPE** (tuning build, `edge_band_envelope`; `docs/TUNING.md`) switches it per strike, from the next strike. Off, edge strikes play as Python plays Swish: the velw coupling and the edge onset ramp. So that the switch can act live, an NPZ preset's engine structure now follows its NPZ data rather than the switch: the control block that divides the 20 ms frame, the shared oscillator without decay, and the envelope buffers. For the 602 and Bettis, whose envelope is on, that is what it was.
- **Bake** (`tools/bake_preset.py --preset swish`; entries in `tools/ab_common.py` `PRESETS`). `BELL` (no overlay, 1.0, the base preset's v11 bell ratios), `BOW` (`bow_tip`, 0.5), `BOW_SHOULDER` (`bow_shoulder`, 0.5), `EDGE` (no overlay, 0.0), and `BELL_SHOULDER`, a copy of `BELL` (`COPIED_ENTRIES`). Every entry has the same calibration scalar, 0.0435: Python's calibration is an edge strike at velocity 1.0, which no overlay changes and which has no click.

### Live-engine decisions for Swish

1. **Slots** (`docs/UI_SPEC.md` section 8). BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow_tip` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8).
2. **Level trims**, as for the 602 and Bettis (their decision 5): velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their SPEAR targets (Bow V6, Bell V3, Edge V7: BELL +5.3 dB and EDGE +4.7 dB above BOW), capped where one hit (99th percentile of 1024 hits) would peak above 0.9. `bow_shoulder` takes BOW's target and `bell_shoulder` BELL's. Measured with `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=5.3 --spear-target BELL_SHOULDER=5.3 --spear-target EDGE=4.7 --peak-limit 0.9`. Each bake entry records its target, cap and reason (`slots[].level_trim`).

   | Entry | SPEAR target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile) | Capped |
   |---|---|---|---|---|---|
   | BOW (`bow_tip`) | 0 dB | +8.86 dB | 0 dB | 1.45 (with the click) | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | +8.96 dB | 0 dB | 1.11 | no (BOW's target) |
   | BELL | +5.3 dB | +7.60 dB | −0.23 dB | 0.90 | yes (+13.13 dB would peak at 1.70) |
   | BELL_SHOULDER | +5.3 dB (BELL's) | +7.60 dB | −0.23 dB | 0.90 | yes (as BELL) |
   | EDGE | +4.7 dB | −3.44 dB | −0.77 dB | 0.90 | yes (+2.03 dB would peak at 1.69) |

3. **Seed.** The strike-phase sequence starts from Swish's seed, 7.
4. **The edge explodes on impact** (2026-10-29, Kris's choice by ear; `docs/TUNING.md`, "Per articulation"). Swish's edge envelopes start 4–10 dB under their peak in every band and swell to it over 120–480 ms: a velocity-1.0 edge hit's loudest 10 ms came about 200 ms in, 7.5 dB above its first 10 ms. It sounded like a synth envelope rather than a China's edge. Its stick click could not help: `stick_edge_weight` is 0 in every Swish slot. The click's position weights are now per-articulation tuning values, and Swish's `edge` has, in its tuning block and attack data:
    - a stick click: edge weight 1.0, gain 6.0, band 1000–10000 Hz, 12 ms, decay 5 ms;
    - attack gains, both layers: 0 dB for 89–356 Hz, +4 dB for 449–898 Hz, +8 dB for 1131–2263 Hz, +10 dB for 2851–11404 Hz, with an attack time of 25 ms.

   A hard edge hit now peaks in its first 10 ms; after 0.43 s it plays bit for bit as before, so the recorded swell follows unchanged. EDGE's trim stays −3.44 dB: measured again it would be −3.88 dB (capped), since the click raises the hit's peak about 0.4 dB above the cap.

### Things in the Swish data or engine that look wrong (ported as they are)

- **The NPZ velw is the same at all six velocities.** An edge strike's spectrum therefore does not change with velocity through the captures; only its level (velocity^1.0) and the envelope's interpolation between velocities do. The NPZ notes call velw "per-band audio onset shape from actual recordings (0-50ms per velocity)", but the engine uses it as each mode's coupling weight.
- **The edge excitation ratios are neutral** (all 1.0, "Pending real edge characterisation"), so a bow strike blended towards the edge has no position weighting. `edge_rms_correction` is all 1.0 too.
- **The NPZ envelopes are shorter than the 20 s window.** They run 11.7–14 s (587–700 frames), are zero-padded, and end at 0.02–0.2 % of their peak. After the window a strike rang at its own decay, by then at least 120 dB down (T60 at most 10 s), so the jump at 20 s was inaudible; since live-engine decision 30 it continues from what it plays there, and a mode at 0 stays at 0.
- **A drone in dense edge playing** (heard with its data version 3, #99). Once 24 strikes rang, each forced merge dropped the two oldest strikes' envelopes and brought back, in their own free rings, the tones the envelopes had silenced; with version 3's longer ring times the tail of dense EDGE playing held a drone at 283–356 Hz, 24–36 dB above a pool that never fills in that band (`ride40`, `roll32`, `dense40`), the whole tail 8–16 dB above. Fixed by live-engine decision 31 (a forced merge hands each envelope strike over first): the tail is within 0.13 dB of a pool that never fills, the band within 1.1 dB.
- **The outer envelope bands hold far more than their range.** Band 0 holds every mode below 125.9 Hz (106 modes, down to 19 Hz), band 19 every mode above 7.94 kHz (209 modes, up to 23.7 kHz); they follow the envelopes of the 100–126 Hz and 7.9–10 kHz bands.
- **14 modes lie above 22.05 kHz** (up to 23.68 kHz). At 44.1 kHz they fold back below Nyquist, as in Python; the 602 has 8 such modes.
- **pk_t runs up to 5 s**, bow and edge. With the envelope on, the edge pk_t and the edge velocity tilt are inaudible (the envelope skips the ramp, as for Bettis). With EDGE ONSET ENVELOPE off, some edge modes ramp in over up to 5 s. The bow pk_t (BowV4 at velocity 0.65) applies only to strikes blended towards the edge.
- **The calibration does not see the envelope or the click.** The calibration strike (`_compute_calib_scalar`) is an edge strike without the band envelope and without `_add_transient`; the trims make up for the level.
- **BOW (tip) peaks at 1.45 at velocity 1.0** (99th percentile, with its trim) before the Volume knob, from the click on top of the strike. BOW is never capped, by the rule; BOW_SHOULDER, without the click, peaks at 1.11.
- **The click is bow-only** in the data. `stick_bell_weight` and `stick_edge_weight` are 0: there is no click at the bell, and a bow row blended towards the edge clicks less, with its bow fraction. The edge has its own click since 2026-10-29 (decision 4).

## Raven (20" dry ride)

Added 2026-10-27. Raven was built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, Raven) in the Bettis format, and needs no new engine code: every mechanism it uses is one the 602, Bettis and Swish already have. It is baked with `nl_amount = 0`, as its JSON sets. 20" MEDIUM NOVA RIDE, SMOKE FLAT RIDE, 20" PAPERTHIN RIDE and 22" SWISH bake and play bit for bit as before (checked: re-baked with the new tools they are identical but for `created_utc`, and `tools/cymbalis_identity` finds the engine's output identical to main's in memory).

### What Raven uses

| | Raven (`Raven_Baseline1.json`) |
|---|---|
| Modes | 900, 34 Hz–19.8 kHz (none above 22.05 kHz). 682 seen in at least two bow captures; 218 seen only in the edge captures, with `exc` 0: they sound only on edge strikes, through the NPZ velw |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (7 velocities, 0.119–1.0) and the NPZ band envelope, switched on by the all-zero trigger file (as the 602's): 22 bands, exactly the plugin's thirds, 8.7 s of data, 9.2 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the neutral edge ratios (all 1) and the bell ratios (from the bell captures) as position weights |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (7 velocities), edge velocity tilt (4 bands) |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | MF in boost mode (depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2); LF in boost mode (depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1), applied as live-engine decision 6. As Swish |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

Every other key either has its default effect or is not read by the engine (`alpha_contact`, `stick_hp`, `atk_len`, `atk_dec`). With NPZ data, the engine is built as for the 602 and Bettis (their decisions 2 and 3): the shared oscillator carries no decay, and the control block divides the 20 ms frame.

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset raven`; `tools/ab_common.py` `PRESETS`): `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), no overlays, and the copies `BELL_SHOULDER` (`bell_shoulder`, from `BELL`) and `BOW_SHOULDER` (`bow_shoulder`, from `BOW`) (`COPIED_ENTRIES`), as Bettis. No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true). Every entry has the same calibration scalar, 0.0766 (Python's calibration strike is an edge strike at velocity 1.0).
- **Preset** 22" RAVEN MEDIUM-THIN RIDE, after 22" SWISH (`shared/cymbal/SlotTable.h`): 20" PAPER-THIN RIDE's rows (`docs/UI_SPEC.md` section 8); photo `Raven.png`; hit display bell zone 0.29 of the photo's radius, measured from the photo.

### Live-engine decisions for Raven

1. **Slots.** BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8). Raven has no shoulder captures for the bell and bow: the copies are tip data, to be tuned by ear (`docs/TUNING.md`; they have the NOVA SHOULDER PROFILE button).
2. **Level trims**, as for the 602, Bettis and Swish (their decision 5): velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their SPEAR targets (Bell V4 and Edge V7 against Bow V7, `data/raven_build_info.json`: BELL +4.72 dB and EDGE +16.23 dB above BOW), capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain. `bell_shoulder` takes BELL's target; the copies come out with their sources' trims, since they have their data. The tuning block (below) was applied first: the trims tool measures Nova's BOW with Nova's −11 dB output gain, so the cap is 0.25365 after Raven's (0.9 × 10^(−11/20)), and a bake without the block would have been trimmed 11 dB too low. Measured with `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=4.72 --spear-target BELL_SHOULDER=4.72 --spear-target EDGE=16.23 --peak-limit 0.25365`. Each bake entry records its target, cap and reason (`slots[].level_trim`).

   | Entry | SPEAR target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile), before the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | −1.23 dB | 0 dB | 1.26 | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | −1.23 dB | 0 dB | 1.26 | no (BOW's target) |
   | BELL | +4.72 dB | +10.61 dB | −2.44 dB | 0.90 | yes (+17.77 dB would peak at 2.06) |
   | BELL_SHOULDER | +4.72 dB (BELL's) | +10.61 dB | −2.44 dB | 0.90 | yes (as BELL) |
   | EDGE | +16.23 dB | +3.77 dB | −0.88 dB | 0.90 | yes (+20.88 dB would peak at 6.46) |

3. **Tuning block** (`tools/apply_tuning.py`), as the other presets have: `output_gain_db` −11.0 (headroom, `docs/BUILDS.md`), and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458; Bettis's decision 7). EDGE is not touched: its NPZ captures are already linear in velocity. At velocity 1.0 the curve is 0 dB, so it does not change the trims.
4. **Seed.** The strike-phase sequence starts from Raven's seed, 13.

### Things in the Raven data or engine that look wrong (ported as they are)

- **The NPZ envelopes are a little shorter than the window, and some low modes ring far longer.** The envelopes run 8.7 s (435 frames) for a 9.2 s window; the last frame is held to the window's end. The strike then rings from its own decay, which for the longest low modes is far above the held envelope, so their level jumps up 9.2 s after an edge strike. Relative to the strike's coupling, the median mode of band 1 (116–127 Hz) goes from −84 dB to −23 dB, band 4 (224–283 Hz) from −60 dB to −29 dB, and band 9 (713–898 Hz) from nothing to −61 dB. It is the same mechanism as the 602's and Bettis's window ends, but there the envelopes end well before their windows and the low modes ring less.
- **`edge_rms_correction` caps the lowest bands.** It divides each band by its velw norm, within ×0.25–×4. Bands 0, 2 and 4 would need ×24.4, ×15.6 and ×9.2 and stay at ×4, so on edge strikes they are about 16, 12 and 7 dB below their SPEAR level. Band 1 has ×1.0 where its norm asks ×28.5 (about 29 dB below): at velocity 0.194 neither of its two modes has any velw, which is probably why the build left it at 1. Band 3 (178–224 Hz) has no modes.
- **Band 1's two modes take turns with velocity.** 115.8 Hz has velw at 0.119, 0.348, 0.528 and 1.0; 127.4 Hz at 0.438 and 0.725; at 0.194 neither. The interpolation between captures crossfades between them.
- **Five modes have T60 exactly 30 s** (127, 170, 299, 343 and 403 Hz), which looks like a cap in the build's decay fits.
- **92 modes have bell ratio 0**, 46 of them with `exc` above 0: a bell strike leaves those out; a bow strike plays them.
- **BELL and EDGE stay well below their SPEAR targets** once capped (BELL −2.44 dB against +4.72, EDGE −0.88 dB against +16.23). EDGE at its target would peak at 6.5 before the output gain; its SPEAR level is that of Edge V7, a much harder strike than the loudest bow capture.
- **BOW peaks at 1.26 at velocity 1.0** before the output gain (99th percentile, with its trim): BOW is never capped, by the rule.
- **The pk_t ramps have no effect** with the envelope on (as for Bettis): the edge pk_t and the edge velocity tilt are inaudible, and bow strikes never ramp. With EDGE ONSET ENVELOPE off, edge modes ramp in over up to 8.4 s (the edge pk_t's longest).
- **The calibration does not see the envelope** (as for the 602, Bettis and Swish); the trims make up for the level.

## Dark Crash 18"

(named KONSTAN CRASH 18" until 2026-11-29; id `konstan`). **Removed from the plugin on 2026-12-05** with its preset: its SlotTable entry, bake, wireframe shape and its places in the tools. Its data under `presets/konstan/` and the bake tooling's entries stay. A session saved with it opens on the first preset, 20" MEDIUM NOVA RIDE (`docs/UI_SPEC.md`). This section is history.

Added 2026-10-28. It was built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, Konstan Crash 18") in the Bettis format, as Raven, and needs no new engine code: every mechanism it uses is one Raven already has. Its preset JSON differs from Raven's only in its data files, its edge envelope window (`edge_band_env_onset_s` 7.6 s, Raven 9.2 s) and its `edge_rms_correction`. It is baked with `nl_amount = 0`. 20" MEDIUM NOVA RIDE, SMOKE FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH and RAVEN bake and play bit for bit as before (checked: re-baked with the new tools they are identical but for `created_utc` and the build machine's name, and `tools/cymbalis_identity` finds the engine's output identical to main's in memory for every preset, Konstan included).

### What Dark Crash 18 uses

| | Dark Crash 18 (`Konstan_Baseline1.json`) |
|---|---|
| Modes | 900, 17.2 Hz–18.8 kHz (none above 22.05 kHz). 700 seen in at least two bow captures; 200 seen only in the edge captures, with `exc` 0: they sound only on edge strikes, through the NPZ velw |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (7 velocities, 0.122–1.0) and the NPZ band envelope, switched on by the all-zero trigger file: 22 bands, exactly the plugin's thirds, 7.1 s of data (356 frames), 7.6 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the neutral edge ratios (all 1) and the inferred bell ratios (below; scaled ×21.4516 since 2026-11-29) as position weights |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (7 velocities), edge velocity tilt (4 bands) |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | as Raven (MF in boost mode, depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2. LF in boost mode, depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

**The bell is inferred, not captured.** There are no bell captures. The builder (`build_preset.py --infer-bell --bell-seed 3`) gave the bell the bow's modes with the bell-against-bow tilt measured on 20" MEDIUM NOVA RIDE, RAVEN and 20" PAPERTHIN RIDE (eased below 1.5 kHz), an extra tilt and a per-mode scatter from Nova's and Raven's bells, made purer than theirs; Kris chose it by ear (`docs/BASELINE_MANIFEST.md`). Its shaping values are in `data/konstan_build_info.json` (`bell_shaping`). The bell's level target is RAVEN's measured +4.72 dB above BOW. Nothing in the plugin treats it differently from a captured bell; real bell captures would replace it.

**The bell's scale (2026-11-29, the owner's choice by ear, with the name DARK CRASH 18").** The bell sounded right, but only on some hits; on others it sounded like the bow. The project session found why:
- **The ratios were too small.** Inferred and normalised to their strongest mode, they left the bell's energy (Σ(exc × ratio)²) 26.6 dB below the bow's (Σexc²); the other presets' bells are about 10–13 dB below theirs.
- **The engine blends the bell and the bow linearly by position** (`pos_weight = (1 − bell_frac) + bell_frac · bell_weight`), so a strike moved slightly off the bell is mostly bow. HIT VARIATION moves bell strikes inward, to as low as 0.96, and a strike 2–4 % off the bell took a share of the bow louder than the bell itself. BLEND POSITION 1 likewise: the BELL row towards BOW was up to 27 dB louder than the BOW row.
- **The fix** (`data/konstan_bell_excitation_ratios.json`, version 2; `data/konstan_build_info.json`, `bell_scale`): every ratio × 21.4516, which makes the bell's energy equal the bow's. The bell's shape is unchanged, and BELL's trim comes down by the same 26.63 dB, so a strike at exactly 1.0 sounds as before.
- **The bake:** re-baked, it differs from the bake before only in `shared.bell_weight` (× 21.4516, per mode as the file gives it; every other array and scalar equal; the tuning block carried over unchanged).
- **The trims** (decision 2): BELL and BELL_SHOULDER −0.59 dB, capped at +1.21 dB against BOW (+26.04 dB, capped at +1.20 dB, before); BOW, BOW_SHOULDER and EDGE as before (−1.37, −1.37 and +3.32 dB; measured again within 0.003 dB, their records kept).
- **The skip threshold factor** of BELL and BELL_SHOULDER: 3.375e-7 (1.573e-8 before; ×21.45 with the weights, and with the trim 26.63 dB lower the threshold itself, rel × calibration × trim, is the same). BOW's, BOW_SHOULDER's and EDGE's come out as before (4.013e-7, 4.013e-7, 2.014e-7): their strikes don't read the bell weights.
- **Checked in memory:**
  - **BELL at exactly 1.0**, HIT VARIATION off, against the bake before: −0.0008 dB at velocity 0.3, 0.6 and 1.0 (first 500 ms); the largest sample difference 4.6e-6, 1.0e-5 and 1.8e-5 (the trim's 0.01 dB rounding).
  - **With HIT VARIATION** (48 velocity-1.0 BELL hits, 3 s apart, first 500 ms each): the mean power −0.24 dB against the same hits without it, the per-hit levels within 0.61 dB (before: +3.90 dB and 6.77 dB; the project session: −0.11 dB and 0.7 dB).
  - **BLEND POSITION 1** (the BELL row moved towards the bow, HIT VARIATION off, velocity 1.0, first 500 ms): 25 % −29.3 dB (peak 0.17), 50 % −29.8 dB (peak 0.19), 100 % −28.7 dB (peak 0.23), against the BOW row's −29.5 dB (peak 0.21) and the BELL row at the bell, −28.3 dB (peak 0.19). Before: −13.5, −7.9 and −2.1 dB (peaks 1.32, 2.50 and 4.85). It is now a crossfade from the bell to the bow.
  - **Unchanged:** with HIT VARIATION off, BOW (0.5), EDGE (0.0) and BOW_SHOULDER play bit for bit as before (with it on, a BOW strike can land up to 0.54, where the bell weights blend in). `tools/pack_bake`'s EDGE VOICE FROM BOW check values pass unchanged: edge strikes don't read the bell weights.
- **Tried and taken out the same day:** a bell inferred from two crashes' bell captures (the "crash rule"), in this change's first version; the owner had mixed up the two hits in the project session's comparison and chose it by mistake. It is not in the data or the bake.

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset konstan`; `tools/ab_common.py` `PRESETS`): `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), no overlays, and the copies `BELL_SHOULDER` (`bell_shoulder`, from `BELL`) and `BOW_SHOULDER` (`bow_shoulder`, from `BOW`) (`COPIED_ENTRIES`), as Raven. No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true). Its T60s are baked without V19's cap (`T60_UNCAPPED`, decision 5). Every entry has the same calibration scalar, 0.0662 (0.0692 before the T60 refit).
- **Preset** DARK CRASH 18" (named KONSTAN CRASH 18" until 2026-11-29), id `konstan`, seventh, after 24" EXTRA PAPER-THIN RIDE (after 22" RAVEN MEDIUM-THIN RIDE when it was added) (`shared/cymbal/SlotTable.h`): 22" RAVEN MEDIUM-THIN RIDE's rows (`docs/UI_SPEC.md` section 8); its wireframe cymbal `kKonstanShape` (section 11), whose bell radius, 0.25, was the hit display's bell zone (section 10). Removed 2026-12-05.

### Live-engine decisions for Dark Crash 18

1. **Slots.** As Raven: BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8). The copies are tip data, to be tuned by ear (`docs/TUNING.md`; they have the NOVA SHOULDER PROFILE button).
2. **Level trims**, as for Raven: velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their SPEAR targets (`data/konstan_build_info.json`: BELL +4.72 dB, RAVEN's measured value since the bell is inferred, and EDGE +13.5 dB above BOW, Edge V7 against Bow V6), capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain. `bell_shoulder` takes BELL's target; the copies come out with their sources' trims. The tuning block (below) was applied first, so the cap is `--peak-limit 0.25365` (0.9 × 10^(−11/20), `docs/BUILDS.md`): `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=4.72 --spear-target BELL_SHOULDER=4.72 --spear-target EDGE=13.5 --peak-limit 0.25365`. Each bake entry records its target, cap and reason (`slots[].level_trim`). Since the bell's scale (2026-11-29, above): BELL and BELL_SHOULDER −0.59 dB, capped (+1.21 dB against BOW), 26.63 dB lower with the scaled ratios; the table below is the 2026-10-31 measurement.

   Measured again on 2026-10-31 after the T60 refit (decision 5), with the tuning block in place (EDGE VOICE FROM BOW 100 % included):

   | Entry | SPEAR target vs BOW | Trim (before the refit) | Level vs BOW | Peak of one hit with trim (99th percentile), before the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | −1.37 dB (+0.10) | 0 dB | 1.02 | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | −1.37 dB (+0.10) | 0 dB | 1.02 | no (BOW's target) |
   | BELL | +4.72 dB | +26.04 dB (+25.92) | +1.20 dB | 0.90 | yes (+29.56 dB would peak at 1.35) |
   | BELL_SHOULDER | +4.72 dB (BELL's) | +26.04 dB (+25.92) | +1.20 dB | 0.90 | yes (as BELL) |
   | EDGE | +13.5 dB | +3.32 dB (+3.33) | −0.22 dB | 0.90 | yes (+17.04 dB would peak at 4.36) |

   The project session's estimate (BELL about +19.5 dB, peaking at 0.44; EDGE capped about 11 dB above BOW) is what the trims tool gives on a bake without the tuning block: there Nova's BOW is measured with its −11 dB and Konstan's without, so every level against BOW reads 11 dB high. EDGE's trim, +2.20 dB, is the same either way; with the block in place BOW is matched to Nova and BELL meets the 0.9 cap first.
3. **Tuning block** (`tools/apply_tuning.py`), as Raven's: `output_gain_db` −11.0, and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458). EDGE is not touched. Since 2026-10-29 also `edge_voice_from_bow` 100 (live-engine decision 21), with EDGE re-trimmed at 100 %: +2.20 → +3.33 dB, capped as before (the voiced edge is 1.46 dB quieter over the first 500 ms and peaks lower). Put back unchanged after the T60 refit's re-bake (decision 5).
4. **Seed.** The strike-phase sequence starts from Dark Crash 18's seed, 13 (Raven's too).
5. **The bow's decay times come from its recordings, without V19's T60 cap** (2026-10-31, Kris's choice by ear: version C of three renders in the project session).
   - **The problem.** KONSTAN's bow sounded too low for an 18" crash and unlike its edge. Its first 150 ms matched the recording; after that its modes above about 1 kHz died 2–3× faster than in the bow captures, so the sound sank into its 376–445 Hz modes. Two things cut those T60s: the SPEAR builder's per-band calibration, and V19's T60 cap (`_T60_CAP_F` / `_T60_CAP_VAL`: 12 s at 200 Hz, 6 s at 1 kHz, 3 s at 4 kHz, 1.6 s at 10 kHz), which the bake applied. The edge did not have the problem: its band envelope holds the highs for its 7.6 s window.
   - **The refit** (`docs/BASELINE_MANIFEST.md`, Konstan, "T60 refit from the bow captures"). 577 of the 700 bow modes got T60s fitted from Bow V4–V6 (median ×2.6, each limited to ×1/3–×3). The fingerprint holds every mode's effective T60: the refit, or the old value after V19's cap for the others.
   - **No cap.** Those T60s are meant to be used without V19's cap, so the bake writes them as they are: `tools/bake_preset.py` has a per-preset set, `T60_UNCAPPED` = {konstan}. For those presets, after the engine is built, each mode's T60 is max(fingerprint `t60` × `t60_scale`, 0.02) in place of V19's capped value, the contact-phase mode step is recomputed with V19's formula, and so is the calibration scalar, whose reference edge strike rings with these T60s (0.06665 → 0.06619 against the capped T60s of the same fingerprint). The Python engine is unchanged; the bake tool only replaces the values. This is a plugin-side decision: the plugin is the reference (`CLAUDE.md`). Every other preset bakes byte for byte as before (but for `created_utc`).
   - **What changed in the bake.** 593 of the 900 T60s (median ×2.5); 298 are above V19's cap. The bow's modes above 1 kHz now have a median T60 of 2.69 s (1.15 s before). Nothing else in the bake depends on the T60s but the mode step and the calibration scalar. The plugin applies no T60 cap of its own: every mode's T60 is the baked one × the ring length × its band's ring length (`tunedT60`).
   - **The trims** were measured again (decision 2): BOW −1.37 dB (was +0.10; its first 500 ms are 1.47 dB louder with the highs ringing on), BELL +26.04 dB (+25.92, capped), EDGE +3.32 dB (+3.33, capped); the shoulder copies take their sources'.
   - **EDGE VOICE FROM BOW**'s weights α come from the baked T60s, so its check values at 100 % moved: modes with α = 1 from 67 to 42, with 0 < α < 1 from 556 to 592; shared long-ringing modes still 10 of 20 at 100 % (2 at 0 %, was 3) (`docs/TUNING.md`).

### Things in the Dark Crash 18 data or engine that look wrong (ported as they are)

- **The BELL rows got far louder with BLEND POSITION 1, until the bell's scale** (2026-11-29, above: the BELL row now crossfades from the bell to the bow, within 1.2 dB of the BOW row). The record from before (measured before the T60 refit, with BELL's trim then): BELL's trim (+25.92 dB then, +26.04 dB until 2026-11-29) lifted the inferred bell, whose level was low because its ratios were small. Moving a BELL row toward the bow brings the bow's modes in under that trim: one velocity-1.0 hit (99th percentile of 64, after the output gain) peaks at 0.26 at the bell, 1.57 at blend 25 %, 2.94 at 50 % and 6.47 at 100 % (position 0.5, about 26 dB above BOW). The other presets' BELL rows rise too, but to 1.1–1.3 at 100 % (20" MEDIUM NOVA RIDE 1.13, 20" PAPERTHIN RIDE 1.12, RAVEN 1.31). At the default (blend 0) nothing changes. A strike every 24 ms through every entry, with in-between positions (`tools/cymbalis_identity`), peaks at 2.80 on Konstan against 0.64–1.07 on the others.
- **Seven modes are below 20 Hz** (17.2–19.8 Hz; four of them with `exc` above 0, so bow strikes play them), and 19 below the lowest band (89 Hz), 13 of them excited. Raven's lowest mode is 34 Hz.
- **The mode at 106.2 Hz had T60 exactly 30 s** in the first fingerprint, which looks like the build's cap (Raven had five); V19's cap made it 12 s, and the refit fingerprint holds 12 s. Band 0's T60 calibration factor is exactly 6.0, against a measured band decay of 68 s, which looks like a limit too.
- **Seven modes ring longer than 12 s** since the refit (decision 5), where V19's cap would allow at most 12 s even at 200 Hz and below: 569.2 Hz at 17.1 s (9.2 s before), and six between 1.8 and 2.8 kHz at 12.1–12.8 s (1778.1, 2168.9, 2638.8, 2644.0, 2813.9 and 2838.2 Hz; 4.1–4.8 s before), all bow modes (`exc` 0.08–0.26). The cap at those frequencies is 4.5–6 s.
- **The bell's centroid is 0.83 × the bow's** (`bell_shaping.centroid_vs_bow` 0.828), where the bell data's description says the tilt puts it at 0.7 ×.
- **The NPZ envelopes are a little shorter than the window**: 7.1 s of data for a 7.6 s window; the last frame is held to the window's end, as for Raven.
- **`edge_rms_correction` is at its limits in the lowest bands**: band 0 at ×4 (the cap), bands 1–4 at ×1.0. Band 2 (141–178 Hz) has no modes; band 1's one mode has no velw at velocities 0.265 and 0.745, band 4's two modes none at 0.122 and 0.265, and band 3's three none at 0.828, so the interpolation between captures fades those bands in and out with velocity.
- **BELL and EDGE stay below their SPEAR targets** once capped (BELL +1.21 dB against +4.72, +1.20 dB before the bell's scale; EDGE −0.22 dB against +13.5 at EDGE VOICE FROM BOW 100 %; decision 5).
- **BOW peaks at 1.02 at velocity 1.0** before the output gain (99th percentile, with its trim; 1.23 before the T60 refit): BOW is never capped, by the rule.
- **The pk_t ramps have no effect** with the envelope on (as for Raven): the edge pk_t and the edge velocity tilt are inaudible, and bow strikes never ramp. With EDGE ONSET ENVELOPE off, edge modes ramp in over up to 6.9 s (the edge pk_t's longest).
- **The calibration does not see the envelope** (as for the other NPZ presets); the trims make up for the level.

## Extra Paper Thin Ride 24"

Added 2026-11-21. 24" EXTRA PAPERTHIN RIDE (named EXTRA PAPER THIN 24" until 2026-12-04) was built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, Extra Paper Thin Ride 24") in the Bettis format, as Raven and Dark Crash 18, and needs no new engine code: every mechanism it uses is one Dark Crash 18 already has, its uncapped T60s included. Its preset JSON differs from Dark Crash 18's only in its data files, its edge envelope window (`edge_band_env_onset_s` 14.2 s, Dark Crash 18 7.6 s) and its `edge_rms_correction`. It is baked with `nl_amount = 0`. Its edge is the one Kris chose by ear the same day ("C", below), which replaced a first version built from Edge V1, V2 and V6. Every other preset bakes and plays bit for bit as before (checked: re-baked with the new tools they are identical but for `created_utc` and the build machine's Python string, the tuning blocks and trims that re-baking drops aside, and `tools/cymbalis_identity` finds the engine's output identical to main's in memory for every preset).

### What Paper Thin uses

| | Paper Thin (`PaperThin_Baseline1.json`) |
|---|---|
| Modes | 900, 37.0 Hz–19.1 kHz (none above 22.05 kHz). 771 seen in at least two bow captures; 129 seen only in Edge V3, V5 and V6, with `exc` 0: they sound only on edge strikes, through the NPZ velw. Built with `--low-wash`: up to 24 edge modes in each band below 400 Hz, the crash wash |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (3 rows, at velocities 0.536, 0.649 and 1.0, all with Edge V5's mode weights) and the NPZ band envelope, switched on by the all-zero trigger file: 22 bands, exactly the plugin's thirds, 13.7 s of data (685 frames), 14.2 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the neutral edge ratios (all 1) and the bell ratios, measured from Bell V1–V3 against Bow V2–V3, as position weights |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (3 velocities), edge velocity tilt (4 bands) |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | as Raven and Dark Crash 18 (MF in boost mode, depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2. LF in boost mode, depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

**The edge** (Kris, by ear, 2026-11-21, "C"; `docs/BASELINE_MANIFEST.md`; `data/paperthin_build_info.json`, `edge_captures_used` and `edge_npz_rework`). It is reworked data, not the captures as recorded; the bake takes it as it is, and nothing in the plugin chooses captures or rows.

- **Edge V1 and V2 are left out:** their onset is as bright as the bow's (centroid 3.7–4.5 kHz in the first 150 ms, the bow 4.3–5.4 kHz), and they sounded like a tip.
- **Rows V5, V3 and V6, at velocities 0.536, 0.649 and 1.0.** The row velocities are set so each row renders at its recorded level relative to the loudest (V5 0.552, V3 0.606, V6 1.0); V5 is quieter than V3. An edge strike between rows interpolates between them, as on every NPZ preset; below 0.536 it takes the V5 row.
- **Every row has Edge V5's mode weights (velw).** The loud recordings light up a different set of partials, which Kris heard as a different articulation at high velocity, so the edge is the same articulation at every velocity: only its band levels and envelopes change. EDGE VOICE FROM BOW still acts on that one pattern (it starts at 0 %).
- **The V3 and V6 rows keep each band's level and decay but build up to the band's peak as Bettis's edge does at 0.67 and 1.0** (per band, Bettis's normalised rise to its peak, then the row's own decay from its peak). As recorded, V3's upper bands peaked within 20–60 ms (a ping) and V6's low bands within 20 ms (a thump); on Bettis the upper bands swell over 200–300 ms at high velocity.

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset paperthin`; `tools/ab_common.py` `PRESETS`): `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), no overlays, and the copies `BELL_SHOULDER` (`bell_shoulder`, from `BELL`) and `BOW_SHOULDER` (`bow_shoulder`, from `BOW`) (`COPIED_ENTRIES`), as Raven and Dark Crash 18. No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true). Its T60s are baked without V19's cap (`T60_UNCAPPED` = {konstan, paperthin}; below). Every entry has the same calibration scalar, 0.1006 (0.1011 with the capped T60s). 5 slots, 900 modes; every locked file matches the manifest.
- **Preset** 24" EXTRA PAPER-THIN RIDE, id `paperthin`, after 22" RAVEN MEDIUM-THIN RIDE and before 16" THIN CRASH (before DARK CRASH 18" until 2026-12-05) (`shared/cymbal/SlotTable.h`): 22" RAVEN MEDIUM-THIN RIDE's and DARK CRASH 18"'s rows (`docs/UI_SPEC.md` section 8); its wireframe cymbal `kPaperThinShape` (section 11), whose bell radius, 0.20, is the hit display's bell zone (section 10).

### Live-engine decisions for Paper Thin

1. **Slots.** As Raven and Dark Crash 18: BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8). There are no shoulder captures for the bell and bow: the copies are tip data, to be tuned by ear (`docs/TUNING.md`; they have the NOVA SHOULDER PROFILE button, the bell profile on `bell_shoulder` and the bow profile on `bow_shoulder`).
2. **Level trims**, as for Raven and Dark Crash 18: velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their SPEAR targets (`data/paperthin_build_info.json`: BELL +8.69 dB and EDGE +15.77 dB above BOW, the loudest captures), capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain. `bell_shoulder` takes BELL's target; the copies come out with their sources' trims. The tuning block (below) was applied first, so the cap is `--peak-limit 0.25365` (0.9 × 10^(−11/20), `docs/BUILDS.md`): `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=8.69 --spear-target BELL_SHOULDER=8.69 --spear-target EDGE=15.77 --peak-limit 0.25365`. EDGE then gets its boost (decision 6). Each bake entry records its target, cap and reason, and EDGE's its boost (`slots[].level_trim`).

   | Entry | SPEAR target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile), before the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | −7.55 dB | 0 dB | 0.99 | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | −7.55 dB | 0 dB | 0.99 | no (BOW's target) |
   | BELL | +8.69 dB | +5.43 dB | +0.27 dB | 0.90 | yes (+13.85 dB would peak at 2.4) |
   | BELL_SHOULDER | +8.69 dB (BELL's) | +5.43 dB | +0.27 dB | 0.90 | yes (as BELL) |
   | EDGE | +15.77 dB | +5.19 dB capped, +9.19 dB with the boost | −1.21 dB at velocity 0.6 and below, +2.79 dB at 1.0 | 0.90 capped, 1.43 with the boost | yes (+22.17 dB would peak at 6.4) |

   Its first spec gave `--peak-limit 0.9`; that is what the trims tool gives on a bake without the tuning block, as for Dark Crash 18 (decision 2 there), and Kris confirmed RAVEN's and KONSTAN's cap with the reworked edge (2026-11-21).
3. **Tuning block** (`tools/apply_tuning.py`), as Raven's and Dark Crash 18's: `output_gain_db` −11.0, `hit_variation` true, and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458). EDGE's NPZ captures are already linear in velocity; its curve is the boost's (decision 6): `vel_0.6_db` −4.0, `vel_0.3_db` −4.0. EDGE VOICE FROM BOW is not in the block, so it starts at 0 %, as Raven's.
4. **Seed.** The strike-phase sequence starts from Paper Thin's seed, 13 (Raven's and Dark Crash 18's too).
5. **The bow's decay times come from its recordings, without V19's T60 cap**, as Dark Crash 18's (its decision 5).
   - **The refit** (`docs/BASELINE_MANIFEST.md`, Extra Paper Thin Ride 24"; `data/paperthin_build_info.json`, `t60_refit`). Dark Crash 18's method, on Bow V1–V3: 653 of the 771 bow modes got T60s fitted from the captures (median ×3.0, each limited to ×1/3–×3). The fingerprint holds every mode's effective T60: the refit, or the old value after V19's cap for the others.
   - **No cap.** `paperthin` is in `T60_UNCAPPED`, so each mode's T60 is max(fingerprint `t60` × `t60_scale`, 0.02), the contact-phase mode step is recomputed from it, and so is the calibration scalar (0.10107 → 0.10058).
   - **What that changes in the bake.** 328 of the 900 T60s differ from the capped ones, all bow modes: 327 by more than 0.01 s, the manifest's count, and one (260.9 Hz) by 0.00004 s, the fingerprint's four decimals against V19's interpolated cap. The bow's modes above 1 kHz have a median T60 of 2.75 s (2.29 s with the cap). 23 modes ring longer than 12 s, the longest 36.6 s at 476.2 Hz, 25.6 s at 254.7 Hz and 21.9 s at 938.2 Hz. The captures' band decays are 10–27 s from 180 Hz to 2 kHz (the manifest), so a long ring is the cymbal's.
6. **EDGE is louder at high velocity** (Kris, 2026-11-21: "a large unruly sounding cymbal, it should be a bit louder at high velocity", without clipping).
   - **The boost.** EDGE's trim is 4 dB above its capped trim (+5.19 → +9.19 dB), and its velocity curve takes the 4 dB back off at velocity 0.6 and below (`vel_0.6_db` −4.0, `vel_0.3_db` −4.0; the curve is flat below 0.6, `docs/TUNING.md`). Edge strikes at 0.6 and below play exactly as with the capped trim alone; between 0.6 and 1.0 the extra level comes in, linear in log velocity: +1.21 dB at 0.7, +2.25 dB at 0.8, +3.18 dB at 0.9, +4.00 dB at 1.0 (checked in memory, first 500 ms; at 0.1, 0.3, 0.5 and 0.6 the output is sample for sample the capped trim's). `tools/set_level_trims.py --boost EDGE=4` stores it, and checks that the curve is in the tuning block (`docs/BUILDS.md`).
   - **The clipping check** (in memory, at the plugin's output after the −11 dB output gain, Volume 0 dB). Kris asked for +5 dB, lowered in 0.5 dB steps until both peaked below 0.9:
     - one EDGE hit at velocity 1.0, 99th percentile of 1024 hits (as `tools/cymbalis_trims` measures, HIT VARIATION off);
     - a dense run: 8 EDGE hits at 1.0, 150 ms apart, with BOW hits at 0.8 every 150 ms over the same time (with each EDGE hit, and 75 ms after it), HIT VARIATION on, 2 s of ring after the last. Each strike draws its own phases, so the dense run's peak is also taken as the 99th percentile, of 1024 runs.

     | Boost | One EDGE hit (99th percentile of 1024) | Dense run, first after loading | Dense run, 99th percentile of 1024 (BOW with EDGE / 75 ms after) |
     |---|---|---|---|
     | +5 dB | 0.45 | 0.75 | 0.94 / 0.95 |
     | +4.5 dB | 0.43 | 0.72 | 0.902 / 0.906 |
     | **+4 dB** | **0.40** | **0.69** | **0.86 / 0.86** |

     At +4 dB the loudest of the 1024 dense runs peaked at 0.96. EDGE's single hit stays far below the cap at any of these boosts; the dense run, with the bow ringing under it, sets the limit.

### Things in the Paper Thin data or engine that look wrong (ported as they are)

- **157 of the 771 bow modes ring longer than their band's measured decay** (`t60_band_measured_s`, loud bow captures). The largest: 476.2 Hz at 36.6 s against 17.5 s for its band (449–566 Hz), 938.2 Hz at 21.9 s against 14.3 s, 1972.3 Hz at 18.6 s against 10.8 s and 2388.5 Hz at 20.0 s against 9.4 s. Nine bow modes above 1 kHz ring 15.6–20.0 s, 2.9–4.3 × V19's cap there.
- **The refit's median change is ×3.0, its limit**: at least half the refitted modes would have gone further.
- **The lowest three bands' T60 calibration factors are exactly 6.0** (`t60_band_factor`), against measured band decays of 116, 62 and 60 s (89–141 Hz), which looks like a limit in the builder, as Dark Crash 18's band 0.
- **`edge_rms_correction` is at its cap in the four lowest bands** (×4, 89–178 Hz). By the velw norms (the same in every row) they would need ×10.8, ×7.0, ×21.6 and ×4.06, so on edge strikes bands 0–2 are about 8.6, 4.9 and 14.6 dB below their SPEAR level (band 3 0.1 dB). In band 1 only 6 of its 24 modes have any velw.
- **The NPZ envelopes are a little shorter than the window**: 13.7 s of data for a 14.2 s window; the last frame is held to the window's end, as for Raven and Dark Crash 18.
- **65 modes have bell ratio 0**, 25 of them with `exc` above 0: a bell strike leaves those out; a bow strike plays them.
- **16 modes are below the lowest band (89 Hz)**, 15 of them excited, from 37.0 Hz.
- **BELL and EDGE stay well below their SPEAR targets** once capped (BELL +0.27 dB against +8.69; EDGE −1.21 dB at 0.6 and below and +2.79 dB at 1.0 with its boost, against +15.77; decisions 2 and 6).
- **BOW peaks at 0.99 at velocity 1.0** before the output gain (99th percentile, with its trim): BOW is never capped, by the rule.
- **The pk_t ramps have no effect** with the envelope on (as for Raven and Dark Crash 18): the edge pk_t and the edge velocity tilt are inaudible, and bow strikes never ramp. With EDGE ONSET ENVELOPE off, edge modes ramp in over up to 13.25 s (the edge pk_t's longest).
- **The calibration does not see the envelope** (as for the other NPZ presets); the trims make up for the level.

## Crash 16"

Added 2026-11-22. CRASH 16" (a 16" crash) was built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, Crash 16") in the Bettis format, as Raven, Dark Crash 18 and Extra Paper Thin, then calibrated by rendering the plugin against the recordings the captures came from; Kris chose its sound by ear from the project session's plugin-engine renders ("v3"). It needs no new engine code: every mechanism it uses is one Extra Paper Thin already has, its uncapped T60s included. Its preset JSON differs from Dark Crash 18's only in its data files, its edge envelope window (`edge_band_env_onset_s` 8.9 s) and its `edge_rms_correction`. It is baked with `nl_amount = 0`. Every other preset bakes and plays bit for bit as before (their bakes and the engine are unchanged).

### What Crash 16 uses

| | Crash 16 (`AzCrash_Baseline1.json`) |
|---|---|
| Modes | 900, 56.6 Hz–20.3 kHz (none above 22.05 kHz). 706 from the bow captures; 194 seen only in the edge captures, with `exc` 0: they sound only on edge strikes, through the NPZ velw |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (3 rows, at velocities 0.27, 0.522 and 1.0: Edge V1, V2 and V3, every row with Edge V2's mode weights above 112 Hz) and the NPZ band envelope, switched on by the all-zero trigger file: 22 bands, exactly the plugin's thirds, 8.4 s of data (422 frames), 8.9 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the neutral edge ratios (all 1) and the bell ratios (measured from Bell V1, then calibrated by rendering, below) as position weights |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (3 velocities), edge velocity tilt (4 bands) |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | as Raven, Dark Crash 18 and Extra Paper Thin (MF in boost mode, depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2. LF in boost mode, depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

**Calibrated by rendering** (`docs/BASELINE_MANIFEST.md`; `data/azcrash_build_info.json`, `render_calibration`). Kris heard the first build's edge as too high-pitched and its bow as too heavy in the low modes. The SPEAR resynthesis matched the recordings within about 1 dB per range; the built preset did not (the bow short of 280–900 Hz with excess lows and highs in its tail, the loud edge about 5 dB short below 2.8 kHz with excess 7–18 kHz). So the plugin was rendered and compared with the recordings per range (89–280, 280–900, 900–2800, 2800–7000 and 7000–18000 Hz; 0–0.15, 0.3–1.0 and 1.0–3.0 s) and the data adjusted until they matched: the bow's mode `exc` and T60 per range, the bell ratios of the modes the bell strikes, and the edge's band envelopes per band. What remains (the manifest): the bow's first 150 ms lacks the strike's low thump and 4–11 kHz sizzle, which one fixed decay per mode cannot make; the bell's tail is thin at 280–900 Hz and bright on top. The bake takes the data as it is; nothing in the plugin calibrates.

**The edge** (Kris, by ear, 2026-11-22; the manifest and `data/azcrash_edge_npz_data.json`'s notes). It is reworked data, set up so the edge's level rises steadily with velocity:

- **One set of mode weights (velw) on every row, Edge V2's.** Below 900 Hz the three captures' matched partials barely overlapped (similarity 0.08 between V2 and V3 below 280 Hz), and Kris heard the loudest edge as a different cymbal. Checked in the bake: the three rows differ only in the 25 modes below 112 Hz (56.6–112.0 Hz).
- **The modes below 112 Hz are weighted from the SPEAR energy within ±4 % of each mode, frame by frame,** with the split between the sub-89 Hz and the 89–112 Hz modes set per row. On a loud hit the lowest partial glides from about 75 to 111 Hz over the first second, so the builder's ±0.25 % match gave those modes almost no weight, and the loud edge lost its 60–100 Hz body.
- **Each row's band envelopes are calibrated per band and time window** (0–0.2, 0.3–1.5 and 1.5–4 s) until the plugin matched its recording.
- **The row velocities, 0.27, 0.522 and 1.0,** are set so each row renders at its recording's level relative to the loudest (0.224, 0.5 and 1.0: −13 and −6 dB). Below 0.27 an edge strike takes the V1 row.
- **Every row's envelope peaks at frame 1, band 7, at 1.0.** The engine normalises a blend of two rows by the blend's peak (`startEnvelope`), and the blended velw by its own peak (`npzCoupling`). With the rows peaking in different places, strikes between two rows came out up to about 5 dB louder than the rows themselves; with one set of velw and a shared envelope peak they don't, since every blend then peaks at 1.0 in the same place.

The edge's level against velocity, checked in memory (RMS of the first 500 ms, HIT VARIATION off, against velocity 1.0; the project session's values in brackets): −18.9 dB at 0.15 (−18), −13.8 dB at 0.27 (−13), −8.4 dB at 0.45 (−8), −6.5 dB at 0.522, −5.3 dB at 0.6 (−5), −2.6 dB at 0.8 (−2.4), 0 dB at 1.0. It rises steadily, with no step at the rows.

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset azcrash`; `tools/ab_common.py` `PRESETS`): `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), no overlays, and the copies `BELL_SHOULDER` (`bell_shoulder`, from `BELL`) and `BOW_SHOULDER` (`bow_shoulder`, from `BOW`) (`COPIED_ENTRIES`), as Extra Paper Thin. No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true). Its T60s are baked without V19's cap (`T60_UNCAPPED` = {konstan, paperthin, azcrash}; below). Every entry has the same calibration scalar, 0.083536 (0.083541 with the capped T60s). 5 slots, 900 modes; every locked file matches the manifest.
- **Preset** 16" THIN CRASH, id `azcrash`, after 24" EXTRA PAPER-THIN RIDE (after DARK CRASH 18" until 2026-12-05) (`shared/cymbal/SlotTable.h`): 24" EXTRA PAPER-THIN RIDE's rows (`docs/UI_SPEC.md` section 8); its wireframe cymbal `kAzCrashShape` (section 11), drawn at its true size (`drawScale` 0.8), whose bell radius, 0.25, is the hit display's bell zone (section 10).

### Live-engine decisions for Crash 16

1. **Slots.** As Extra Paper Thin: BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8). There are no shoulder captures for the bell and bow: the copies are tip data, to be tuned by ear (`docs/TUNING.md`; they have the NOVA SHOULDER PROFILE button, the bell profile on `bell_shoulder` and the bow profile on `bow_shoulder`).
2. **Level trims**, as for Raven, Dark Crash 18 and Extra Paper Thin: velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their targets, capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain. EDGE's target is its SPEAR level, +18.1 dB above BOW (Edge V3 against Bow V2). BELL's is not: its only capture is soft (Bell V1, −9.66 dB against Bow V2, about level with the soft Bow V1), so its target is −0.7 dB against BOW, the level in the renders Kris heard (`data/azcrash_build_info.json`). `bell_shoulder` takes BELL's target; the copies come out with their sources' trims. The tuning block (below) was applied first, so the cap is `--peak-limit 0.25365` (0.9 × 10^(−11/20), `docs/BUILDS.md`): `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=-0.7 --spear-target BELL_SHOULDER=-0.7 --spear-target EDGE=18.1 --peak-limit 0.25365`. Each bake entry records its target, cap and reason (`slots[].level_trim`). The values are the project session's.

   | Entry | Target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile), before the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | +3.82 dB | 0 dB | 1.13 | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | +3.82 dB | 0 dB | 1.13 | no (BOW's target) |
   | BELL | −0.7 dB | +16.81 dB | −0.70 dB | 0.88 | no |
   | BELL_SHOULDER | −0.7 dB (BELL's) | +16.81 dB | −0.70 dB | 0.88 | no (as BELL) |
   | EDGE | +18.1 dB | +1.02 dB | −2.56 dB | 0.90 | yes (+21.68 dB would peak at 9.7) |

3. **Tuning block** (`tools/apply_tuning.py`), as the other rides': `output_gain_db` −11.0, `hit_variation` true, and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458). EDGE is not touched: its NPZ rows are already linear in velocity (above). EDGE VOICE FROM BOW is not in the block, so it starts at 0 %, as Raven's.
4. **Seed.** The strike-phase sequence starts from Crash 16's seed, 13 (Raven's, Dark Crash 18's and Extra Paper Thin's too).
5. **The bow's decay times come from its recordings and the render calibration, without V19's T60 cap**, as Dark Crash 18's (its decision 5).
   - **The refit and calibration** (the manifest): 617 modes refitted from the bow captures (median ×2.1), then each range's T60 adjusted by rendering (within ×0.5–2). The fingerprint holds every mode's effective T60.
   - **No cap.** `azcrash` is in `T60_UNCAPPED`, so each mode's T60 is max(fingerprint `t60` × `t60_scale`, 0.02), the contact-phase mode step is recomputed from it, and so is the calibration scalar (0.083541 → 0.083536).
   - **What that changes in the bake.** 322 of the 900 T60s differ from the capped ones, the manifest's count: 311 by more than 0.01 s; of the other 11, nine edge-only modes differ by under 0.0001 s (the fingerprint's four decimals against V19's interpolated cap) and two bow modes by 0.003 and 0.006 s. The bow's modes above 1 kHz have a median T60 of 2.36 s (2.08 s with the cap). 14 modes ring longer than 12 s, the longest 29.9 s at 2004.1 Hz.
6. **The 152 Hz hum removed** (Kris, 2026-11-22: "needs to go"; the data branch's commit 51d5f75, `docs/BASELINE_MANIFEST.md`). The project session's render calibration had stretched four quiet bow modes, at 151.2, 151.5, 152.7 and 153.2 Hz (fingerprint ids 49, 50, 52 and 53), to a T60 of 363.9 s, the same value to the fourth decimal: 30 × V19's cap there and 9 × their band's measured decay (39.4 s, 141–178 Hz). They are that band's only bow modes and quiet (`exc` 0.0017–0.0035; together about 4·10⁻⁶ of the bow's excitation energy), so one hit barely sounds them, but they built up while the cymbal was played: after a minute of bow hits a 152 Hz hum was all that was left ringing once the playing stopped, and it lasted for minutes. Their T60 is now 12.0 s, their value before the calibration (their neighbours ring 13.0 s at 127–128 Hz and 5.6 s at 194–196 Hz), which is also V19's cap there. Nothing else in the preset changed: the bake differs only in those four modes' T60 and contact-phase mode step; the calibration scalar and the trims (BELL +16.81, BOW +3.82, EDGE +1.02 dB) came out as before, BOW's RMS in its first 500 ms 0.00001 dB lower. Checked in memory:
   - **The hum is gone:** a minute of BOW hits (one every 0.3 s, velocities 0.5–0.75), then stop. 5 s after the last hit the 150–155 Hz band is at −109.5 dB full scale, against −58.3 dB before (51.1 dB lower; the project session: −64 and −114 dB). Before, it was most of what was left ringing then (everything −56.8 dB); now everything is at −62.3 dB. While playing, the band is at −70.7 dB against −54.9 dB, the whole sound at −24.1 dB either way.
   - **Nothing else moves:** over a minute of playing, every 0.3 s, then 10 s, the new bake differs from the old by 32.7 dB under the signal on BOW (the project session: 34 dB) and 47.3 dB on BELL (a bell strike moved inward by HIT VARIATION takes in some bow modes), with 99.999 % of the difference's energy in 145–160 Hz: the hum itself. The rest is 86 dB (BOW) and 111 dB (BELL) under the signal: the MF and LF build-up read the band energies, so those four modes' decay moves the other low modes that little. EDGE is bit for bit as before (those modes have no edge weight).

Its CPU cost (`cymbalis_bench`, 60 s, this container): 3.5 % of a core at 44.1 kHz (about 28× real time; the project session measured 5.7 %) and 6.3 % at 96 kHz.

### Things in the Crash 16 data or engine that look wrong (ported as they are)

- **Four bow modes at 151.2–153.2 Hz had T60 363.9 s**, from the render calibration, which left a 152 Hz hum ringing for minutes after playing; set back to 12.0 s since 2026-11-22 (decision 6).
- **230 of the 706 bow modes ring longer than their band's measured decay** (`t60_band_measured_s`), for example 2004.1 Hz at 29.9 s against 6.9 s and 11507 Hz at 6.7 s against 1.2 s.
- **The bell ratios file has 14 ratios above 1** (at most 2.26), where its own description and the manifest say 34. The bake has the file's values.
- **`edge_rms_correction` is at its cap in the five lowest bands** (×4, 89–224 Hz). By the velw norms (the same in every row but for the modes below 112 Hz) bands 0, 1, 2 and 4 would need about ×9.6, ×12.0, ×14.9 and ×7.0, and band 3 ×3.3 where it has ×4: the correction does not follow the rows' velw (it is "as built", per the NPZ notes). The band envelopes were then calibrated by rendering through the plugin, correction included, so the edge's levels are the calibrated ones; changing the correction would undo that. In band 1 only one of its 15 modes has velw.
- **Two rows also reach their envelope peak elsewhere**: V2 at frame 0, band 7 (1.0) and V3 at frame 2, band 18 (1.0), besides frame 1, band 7. A blend of two rows still peaks at 1.0 at frame 1, band 7, so it does no harm.
- **The NPZ envelopes are a little shorter than the window**: 8.4 s of data for an 8.9 s window; the last frame is held to the window's end, as for Raven, Dark Crash 18 and Extra Paper Thin.
- **217 modes have bell ratio 0**, 91 of them with `exc` above 0: a bell strike leaves those out; a bow strike plays them.
- **6 modes are below the lowest band (89 Hz)**, all excited, from 56.6 Hz.
- **EDGE stays below its SPEAR target** once capped (−2.56 dB against +18.1); EDGE at its target would peak at 9.7 before the output gain.
- **BOW peaks at 1.13 at velocity 1.0** before the output gain (99th percentile, with its trim): BOW is never capped, by the rule.
- **The pk_t ramps have no effect** with the envelope on (as for the other NPZ presets): the edge pk_t and the edge velocity tilt are inaudible, and bow strikes never ramp. With EDGE ONSET ENVELOPE off, edge modes ramp in over up to 7.95 s (the edge pk_t's longest).
- **The calibration does not see the envelope** (as for the other NPZ presets); the trims make up for the level.
- **`data/azcrash_build_info.json` has no `t60_refit` record** (null); the refit's numbers are in the manifest only.

## Stine Flat Ride

Added 2026-11-23. STINE FLAT RIDE (now 20" THIN FLAT RIDE) takes SMOKE FLAT RIDE's place in the plugin: Kris chose it by ear on 2026-11-23, from the project session's renders of both cymbals playing the same score, and named it. It was built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, "Stine Flat Ride"; working name "New Flat") in the Bettis format, as Raven, Dark Crash 18 and Crash 16", and needs no new engine code: every mechanism it uses is one Crash 16" already has, its uncapped T60s included. Its preset JSON differs from Crash 16"'s only in its data files, its edge envelope window (`edge_band_env_onset_s` 30 s) and its `edge_rms_correction`, and it names no bell ratios file. It is baked with `nl_amount = 0`. Every other preset bakes and plays bit for bit as before (their bakes and the engine are unchanged).

### What Stine uses

| | Stine (`Stine_Baseline1.json`) |
|---|---|
| Modes | 900, 29.6 Hz–19.0 kHz (none above 22.05 kHz). 746 from the bow captures; 154 seen only in the edge captures, with `exc` 0: they sound only on edge strikes, through the NPZ velw |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (3 rows, at velocities 0.142, 0.325 and 1.0: Edge V1, V2 and V3) and the NPZ band envelope, switched on by the all-zero trigger file: 22 bands, exactly the plugin's thirds, 30 s of data (1500 frames), 30 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow strikes | standard coupling with the neutral edge ratios (all 1); no bell ratios |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (3 velocities), edge velocity tilt (4 bands) |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | as Crash 16" (MF in boost mode, depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2. LF in boost mode, depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

**No bell.** A flat ride: there are no bell captures, and the preset names no bell ratios file, as SMOKE FLAT RIDE named none. The builder needs `--infer-bell` to run without bell captures; `data/stine_build_info.json` records the inferred bell (`bell_inferred`), which nothing uses. The plugin's bell rows play CENTER, a copy of BOW struck at position 1.0, as SMOKE FLAT RIDE's did.

**The T60s are refit from the bow captures, as Dark Crash 18's** (its decision 5; the manifest): 520 of the 746 bow modes refitted (median ×2.29), meant to be used without V19's cap. The captures' low range (89–400 Hz) rings 17.5–33.8 s.

**The edge envelopes run 30 s** (1500 frames) **and so does the window** (`edge_band_env_onset_s` 30.0), as the manifest describes. The captures end at 11.7 s; with the builder's 12.2 s window an edge hit's ring came back about 29 dB at the window's end, where the envelope hands each mode back to its own T60 (up to 40 s here). So each band was extended past its capture by its decay over the capture's last 3 s (T60 limited to 1–60 s), and a band that dies inside its capture stays silent. `data/stine_build_info.json` records the builder's values (586 frames, 12.2 s); the preset's are the ones used.

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset stine`; `tools/ab_common.py` `PRESETS`): SMOKE FLAT RIDE's layout. `BOW` (0.5) and `EDGE` (0.0), no articulation folder, and the copies `CENTER` (`center`, from `BOW`, at 1.0), `BOW_SHOULDER` (`bow_shoulder`, from `BOW`, at 0.5) and `CENTER_SHOULDER` (`center_shoulder`, from `CENTER`, at 1.0) (`COPIED_ENTRIES`), exactly as `'602'` has them. Since 2026-12-05 a sixth entry, `RIM` (`rim`), the rim strike, added after the doublets block by `tools/add_strike_data.py` ("Rim strike" below). No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true, `onset_s` 30.0). Its T60s are baked without V19's cap (`T60_UNCAPPED` = {konstan, paperthin, azcrash, stine}; decision 4). Every entry has the same calibration scalar, 0.11862169212183724 (0.11956305757274611 with the capped T60s). 5 slots, 900 modes; every locked file matches the manifest.
- **Preset** 20" THIN FLAT RIDE, id `stine_flat_ride`, second in the CYMBAL list, in SMOKE FLAT RIDE's place (`shared/cymbal/SlotTable.h`): SMOKE FLAT RIDE's five rows, sticks, labels (CENTER, CENTER2, and CENTER · BOW under Blend 1) and notes (`docs/UI_SPEC.md` section 8); its wireframe cymbal SMOKE FLAT RIDE's `kSmokeShape`, unchanged ("Same wireframe render as smoke"; section 11), until 2026-12-04, then its own, `kStineShape`, with a rod and sleeve on the bell (approved by the owner on 2026-12-04 from the project session's mockups, `Cymbal_UI_final_mockup.png`; UI only, `docs/UI_SPEC.md` section 11). CMake packs `stine_flat_ride` in `smoke_flat_ride`'s place.
- **SMOKE FLAT RIDE is kept.** Its data, `presets/602/`, stays as it is, locked. Its bake moved unchanged (`git mv`, the same bytes) to `resources/presets/archive/smoke_flat_ride.bake.json`; nothing builds, packs or tests the archive (CMake packs a list of names, and `tools/cymbalis_identity` and the other tools read `resources/presets/*.bake.json`, which does not descend into `archive/`). The `'602'` entries stay in `tools/ab_common.py` and `tools/bake_preset.py`, so `--preset 602` still re-bakes it (`docs/BUILDS.md`). The plugin as it was, SMOKE FLAT RIDE included, is on the branch `backup/smoke-flat-ride-602` (main at `81c1620`).
- **Saved sessions** (`shared/cymbal/SessionState.cpp`, `kFormerPresets`). A session saved with preset `smoke_flat_ride` opens on 20" THIN FLAT RIDE with that preset's stick choices and notes: a missing `stick_stine_flat_ride_*` key is read from `stick_smoke_flat_ride_*` (and a prefixed note key the same way; SMOKE FLAT RIDE's notes were the shared `note_*` keys, which STINE reads as they are). Its SMOKE tuning is not applied: the session's Tuning child for `smoke_flat_ride` names another preset and is ignored, so STINE starts at its bake's values, and a tuning file for `smoke_flat_ride` is refused like any file for another preset (`docs/TUNING.md`).

### Live-engine decisions for Stine

1. **Slots.** As SMOKE FLAT RIDE: BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); BELL and BELL2, labelled CENTER and CENTER2, play `center` (TIP) or `center_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed) (`docs/UI_SPEC.md` section 8). Since 2026-12-19 no BELL2 row (CENTER2; the owner: five rows, as the other rides): `CENTER_SHOULDER` stays CENTER's SHOULDER, BELL2's note plays nothing on this preset, and the rows draw as CENTER, BOW, BOW2, RIM, EDGE in the five-row places (`docs/UI_SPEC.md` section 3). Data and bake unchanged. **Merge impact for Modalis:** it shares `shared/cymbal/SlotTable.h` and `shared/cymbal_ui/RowsColumn.cpp`, so on taking them its 20" THIN FLAT RIDE kit cymbal has these five rows too: its row layout follows `rowTop`, and its MIDI map must not route BELL2's note to this cymbal (`rowPlays` is false for it). Since 2026-12-05 a sixth row, RIM, plays `rim` (no stick choice, its stick box SHOULDER, fixed, since 2026-12-07; note 65 since 2026-12-07, 67 until then; "Rim strike" below). The copies are tip data, to be tuned by ear (`docs/TUNING.md`; the shoulders have the NOVA SHOULDER PROFILE button, with the bow profile).
2. **Level trims**, as for Raven and the presets after it: velocity 1.0, the mean level of the first 500 ms, measured after the tuning block was applied (`--peak-limit 0.25365`, `docs/BUILDS.md`). BOW is matched to Nova BOW (tip) and never capped; CENTER (no SPEAR target) is matched to it too and gets BOW's trim; the shoulder copies take their sources'. EDGE goes to its SPEAR target, +19.25 dB above BOW (Edge V3 against Bow V3, `data/stine_build_info.json`), capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain: `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=19.25 --peak-limit 0.25365`. The values are the project session's.

   | Entry | Target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile), after the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | −8.83 dB | 0 dB | 0.280 | no (BOW) |
   | CENTER | 0 dB (BOW's) | −8.83 dB | 0 dB | 0.256 | no (BOW's target) |
   | BOW_SHOULDER | 0 dB (BOW's) | −8.83 dB | 0 dB | 0.280 | no (as BOW) |
   | CENTER_SHOULDER | 0 dB (BOW's) | −8.83 dB | 0 dB | 0.256 | no (as CENTER) |
   | EDGE | +19.25 dB | +5.44 dB | −2.95 dB | 0.254 | yes (+27.64 dB would peak at 3.27) |

3. **Tuning block** (`tools/apply_tuning.py`, the file `stine_flat_ride.tuning.json`), as the other new rides': `output_gain_db` −11.0, `hit_variation` true, and on `bow`, `center`, `bow_shoulder` and `center_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458). EDGE is not touched: its NPZ rows are already linear in velocity. EDGE VOICE FROM BOW is not in the block, so it starts at 0 %. Its check values at 100 % (`tools/pack_bake`, `docs/TUNING.md`): modes with α = 1: 52, with 0 < α < 1: 590, shared long-ringing modes 8 of 20 (2 at 0 %); since its bow update (2026-12-05, below) 24, 625 and 1 of 20 (0 at 0 %), the same with its refit data version 4 (2026-12-06, "Capture fit" below) version 5 (2026-12-06, "Bow attack" below) and version 6 (2026-12-06, "Centre highs" below); since its refit data version 7 (2026-12-06, "Bow return" below) 24, 625 and 0 of 20 (0 at 0 %); since its refit data version 8 (2026-12-06, "Bow tones" below) 24, 625 and 1 of 20 (0 at 0 %); since its refit data version 9 (2026-12-06, "Late band" below) 19, 631 and 1 of 20 (0 at 0 %); since its refit data version 10 (2026-12-18, "FIT2" below) 35, 603 and 1 of 20.
4. **No T60 cap**, as Dark Crash 18, Extra Paper Thin and Crash 16": `stine` is in `T60_UNCAPPED`, so each mode's T60 is max(fingerprint `t60` × `t60_scale`, 0.02), the contact-phase mode step is recomputed from it, and so is the calibration scalar (0.119563 → 0.118622). 297 of the 900 T60s differ from the capped ones: 278 by more than 0.0001 s, the manifest's count; the other 19 (8 edge-only modes and 11 bow modes) by under 0.0001 s, the fingerprint's four decimals against V19's interpolated cap. 49 modes ring longer than 12 s, the longest 39.9 s at 292.7 Hz (33.4 s and 32.2 s at 252.9 and 253.6 Hz).
5. **Seed.** The strike-phase sequence starts from Stine's seed, 13 (Raven's, Dark Crash 18's, Extra Paper Thin's and Crash 16"'s too).

**Checked in memory** (2026-11-23, 44.1 kHz, the engine's output with the tuning block's −11 dB):

- **Levels**, single hits, HIT VARIATION off, RMS of the two channels' mean over the first 500 ms (the project session's in brackets): BOW −43.5 (−43.5), −36.6 (−36.2) and −31.5 dBFS (−31.0) at 0.3, 0.6 and 1.0; EDGE −46.7 (−45.0), −38.8 (−38.0) and −35.7 dBFS (−35.2); CENTER −38.4 (−38.2) at 0.5 and −31.5 dBFS (−31.1) at 1.0. EDGE's spectral centroid over 0.05–0.6 s: 1000, 2858 and 4363 Hz at 0.3, 0.6 and 1.0 (933, 3207 and 4398 Hz).
- **No ring returning.** After one EDGE hit at 1.0, every 250 ms from 1.25 s to 30 s stays below the level at 1 s (13.0 dB under the first 500 ms; the loudest later block, at 1.25 s, is 3.9 dB under it). At the window's end the ring stepped up: 74.9 dB under the hit in 29.75–30 s, 59.6 dB in 30–30.25 s (the project session: 74 → 67 dB), still 46.6 dB under the level at 1 s. Since live-engine decision 30 (2026-12-02) it continues from what it plays there instead.
- **Peaks.** The loudest of 128 single hits at 1.0, HIT VARIATION on as baked: 0.244 on BOW, CENTER and their shoulders, 0.151 on EDGE, within the 0.9 cap (0.254 after the output gain). The trims tool's 99th percentile with HIT VARIATION off is higher on BOW (0.280) and CENTER (0.256): BOW is never capped, as SMOKE FLAT RIDE's BOW was not.
- **Headroom** (`docs/BUILDS.md`, "Headroom"): the stress pattern peaks at +4.7 dBFS before the −11 dB, −6.3 dBFS after; the worst of 16 phase sequences −6.2 dBFS; the loudest single hit −1.3 → −12.3 dBFS (BOW, CENTER and their shoulders).
- **Every other preset** plays bit for bit as on main (`tools/cymbalis_identity`, 44.1 and 96 kHz, blocks of 128 and 64, cascade and dampings on and off).

Its CPU cost (`cymbalis_bench`, 60 s, every slot, EDGE hits included, this container): 4.6 % of a core at 44.1 kHz (about 22× real time), 5.0 % at 48 kHz and 8.1 % at 96 kHz. A dense run of BOW hits (one every 0.125 s for 60 s, its low modes ringing up to 40 s): 6.8× real time at 44.1 kHz and 5.4× at 96 kHz.

### Bow update (2026-12-05)

The project session's package "Stine bow update" (version 2 of 2026-12-04; the owner chose its settings by ear from the project session's scratch renders): refit data version 3 and doublet data version 2 (`docs/BASELINE_MANIFEST.md`). Not the refit data version 3 dropped on 2026-12-03 (decision 31, `fed5d60` reverted on #99): a new file. **Data only:** no engine change, no new parameter; every value it sets is one the bake already had a place for. The backup of the bake before it (and before the rim strike) is `resources/presets/archive/stine_flat_ride_2026-12-05.bake.json` (`docs/BUILDS.md`).

- **What changes.** The bow bank's standout tones from 449 Hz up are evened inside each one-third-octave band (`exc_norm`, each band's summed weight power kept). No bow mode from 1.1 kHz up rings longer than its range does in the bow captures, then every ring time × 0.75 (`t60_s`, the mode steps recomputed). `bell_weight` × old bow weight / new, so a strike at position 1.0 keeps its weights. The BOW slot gets attack band gains (`slots[].attack_band_gains`, 60 ms; the first 40 ms take the captures' band shares, then every band 3 dB lower). The bow's DOUBLETS is 100 % in the bake's tuning, every other articulation's 0 %, so the plugin builds the cymbal with its twin lanes (531 twins) from the start (decision 27). Everything else is refit data version 2's, number for number.
- **Shared, not decided.** The centre rows and the shoulders share the bow's bank and ring times, so the centre rings shorter, and the shoulders change as BOW does but with no attack gains and no DOUBLETS. Neither was rendered or approved by ear with the bow; they go in as the data has them.
- **The tool** (`tools/apply_refit.py`) learned two optional entries: `bow.attack`, written to `slots[].attack_band_gains` of the slots it names as `bell.attack` / `centre.attack` are, and `doublets_tuning.tuning_articulations`, written into the tuning block as `stick_click.tuning_articulations` is (only `doublets_pct`, 0–200 %, and only on a bake with a doublets block). A file without them gives the same bake byte for byte (checked against the tool before it on the nine refit files in the repo that apply; SWISH's versions 1 and 2 are refused by both, as before).
- **Order:** the doublets block now comes before the refit (the refit's DOUBLETS needs it), then the skip thresholds, the rim strike and its skip threshold, and the chain block (`docs/BUILDS.md`). Skip thresholds measured again for BOW, EDGE, CENTER and the shoulders (RIM measures the same, 8.765e-7, and was kept): BOW 6.105e-7 → 4.932e-7 (its peak 13.86 dB over its level, 15.71 before), EDGE 1.149e-7 → 1.129e-7, CENTER and CENTER_SHOULDER 6.532e-7 → 6.324e-7, BOW_SHOULDER 6.105e-7 → 6.327e-7. Trims, RIM's entry and tuning, and the chain block (`ref_ms` 0.000302972) as they were.
- **Sizes.** The bake's JSON 1,071,593 → 1,107,122 bytes (doublet data 63 → 531 twins and the attack gains), packed 460,744 → 465,252; the plugin (the Linux VST3 build, Release, with the Tuning window) 12,744,472 → 12,748,568 bytes.

**Checked in memory** (2026-12-05, x86 Linux, 44.1 kHz unless said; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off; no render left the session):

- **The package's reference strikes** (`tools/refcheck.py` of the package; BOW 0.2–1, CENTER 0.3/0.7/1, EDGE 0.142/0.325/0.6/1): all 13 within 0.00 dB in peak, level and every band window, BOW at the bake's 100 %. The study's own figures against `main` (BOW about −2.2 dB peak, −1.5 dB first 0.5 s; tone movement 0.5 → 3.1 dB) were measured on #94's engine; the reference figures match today's engine exactly.
- **EDGE against `main`:** −0.04 to −0.08 dB in every window at all four velocities (the first 40 ms −0.06). Single bands move by up to +2.3 dB, each 40–63 dB below its window's top band.
- **CENTER against `main`:** at 1.0 peak −0.58 dB, windows 0–0.3 / 0.3–1 / 1–3 / 3–6 s −0.89 / −2.71 / −4.26 / −6.07 dB (0.3: −0.54, −0.88 / −2.60 / −4.04 / −5.95; 0.7: −0.58, −0.89 / −2.68 / −4.19 / −6.04). The shared ring times, as expected.
- **BOW against `main`:** at 0.7 peak −1.92 dB, first 0.5 s −1.10, first 40 ms −1.79, windows −1.07 / −1.62 / −2.10 / −2.57; at 1.0 −2.07, −1.13, −1.84; at 0.35 peak −1.62, level −1.03. By band, +3.2 dB at 449 Hz in 0–0.3 s, down to −33 dB at 7.2 kHz in 3–6 s (the shorter top).
- **Bow tone movement** (BOW 1.0; the 40 strongest tones from 300 Hz to 6 kHz, 0.25–2.75 s after the strike, STFT 4096 / hop 441 on each channel's power, each tone's straight decay in dB removed, then 0.4–8 Hz): 1.67 dB RMS on `main` → 3.27 dB (typical swing 4 → 13 dB). The study gives 0.5 → 3.1 (and a swing of 2 → 13); its script is not in the package, and its 0.5 on `main` could not be reproduced (on the sum of the two channels, without the band-pass: 2.58 → 4.20).
- **BOW velocity sweep** 0.20–1.00 in steps of 0.04: two steps above 1.5 dB, 0.20 → 0.24 (+1.83 dB) and 0.24 → 0.28 (+1.55), as on `main` (+1.85, +1.57): the velocity curve's low end, not this data. Levels −43.70 / −32.65 / −27.50 dBFS at 0.2 / 0.6 / 1.0 (`main` −42.73 / −31.57 / −26.38).
- **The shoulders:** BOW_SHOULDER at 0.7 against `main` peak +0.21 dB, first 0.5 s −0.43, windows −0.30 / −1.61 / −2.05 / −2.53 (1.0 within 0.04 of that); CENTER_SHOULDER as CENTER.
- **RIM:** its seven reference strikes bit for bit with the bake before this update, with the twin lanes built (its own modes; the twins ring only where an articulation's DOUBLETS is above 0).
- **The sizzle chain** (`cymbalis_identity --chain`'s measurement: sizzle alone 0.3–0.8 s, dB re full scale, at 0.9 / 0.5; gate shut after the strike), before → after: EDGE −43.10 / −49.76 → −43.07 / −49.57, gate 7.51 / 5.76 → 5.83 / 4.48 s; BOW −48.27 / −54.64 → −48.09 / −54.47, 5.90 / 4.28 → 5.16 / 3.85 s; CENTER −46.40 / −52.77 → −46.42 / −52.78, 5.37 / 3.78 → 4.55 / 3.30 s; RIM −47.65 / −54.18 → −47.66 / −54.20, 3.62 / 3.00 s unchanged. The cymbal under it (damped, 0.3–0.8 s) is 2.2 dB lower on BOW and 2.6 dB on CENTER at 0.9. The same with or without the twin lanes, but BOW's damped cymbal (0.07 dB).
- **`cymbalis_trims --chain-ref`** on the new bake: 0.000204 (−1.72 dB against the stored 0.000302972; −1.79 dB with the twin lanes); on the bake before it 0.000257 (−0.71 dB). `ref_ms` is kept: the owner decides by ear.
- **CPU.** A dense bow groove (BOW only, 60 s, 256-sample blocks, the plugin's setup): 16ths at 120 BPM 2.95 → 5.41 % of one core (chain on 3.79 → 5.91 %); a strike every 24 ms 3.15 → 5.97 % (chain on 3.99 → 7.02 %), about 14× real time at worst. `cymbalis_bench` (median of three): without twin lanes as `main` within its noise; with `--doublets 100` (every slot at 100 %, more than the bake plays) 7.8 / 9.5 / 13.2 / 15.2 % of one core at 44.1 / 48 / 88.2 / 96 kHz, 10.8 / 12.6 / 15.1 / 16.4 % with the chain (`main` with the chain 7.2 / 7.7 / 11.0 / 11.7 %): over 5× real time in every run.
- **Old sessions and tuning files** (the processor and the tuning-file reader of this build, on a session and a file written by `main`'s): a session without 20" THIN FLAT RIDE's tuning plays the bake, bow at 100 % with its twins; a session or file holding that preset's tuning has no `doublets_pct` and loads every DOUBLETS at 0 %, the bow's too, with no twin lanes, its other values (and the update's bake data) as before. The loading rule is unchanged (`docs/TUNING.md`, "DOUBLETS").
- **Every other preset** bit for bit: their bakes and the engine are unchanged by this update.

**Reported, not changed:**

- **The tools measure without the twin lanes.** `cymbalis_trims`, `cymbalis_identity` and `cymbalis_bench` (without `--doublets`, which sets every slot) load a bake as the plugin does at 0 %, so their figures for this preset leave its 531 twins out: the skip thresholds and the CI's CPU figures among them. The pair keeps the parent's energy, so levels move by under 0.1 dB.
- **Old files turn the bow's doublets off**, as above.

### Capture fit (refit data version 4, 2026-12-06)

The project session's package "Stine capture fit" (2026-12-06): refit data version 4 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 4"). The owner supplied a true bow capture of this cymbal (one strike, medium forte to forte; not in this repo); the bow, the centre and the edge move toward it, and the owner chose the strength by ear ("L2", the centre taking half) from the project session's renders on pull request 107's engine at `ae84073`. **Data only:** no engine, tool, UI, tuning or host parameter change. RIM is untouched. Since refit data version 7 ("Bow return" below) the bow and the centre below 1131 Hz are version 3's again; this version's edge weights stand.

- **What changes.** Three entries of the refit file; the rest is version 3's, number for number. `bow.exc_norm`: a gain per mode (the capture's level in a narrow window round the mode minus the bow's, −15 to +20 dB), two thirds of it, then −1.63 dB on every mode so BOW 0.8 keeps its level over the first 0.5 s. Of the 746 modes with bow weight 383 rise (111 by more than 6 dB, up to 13.2 dB) and 363 fall (49 by more than 6 dB, up to 9.9 dB at 185 Hz), most of the cuts from 2.3 to 9 kHz. `centre.bell_weight`: the centre takes half of each mode's bow gain, then one factor holds CENTER 0.8 at its level. `edge.velw`: per velocity row only the raises, only as far as the row's one-third-octave balance sits under the capture's, 10 dB at most, then −1.95 dB holds EDGE 0.8. Ring times, the attack gains, DOUBLETS, the edge tail and the wander are version 3's.
- **The bake.** `tools/apply_refit.py` with the new path changes `shared.exc_norm` (746 of 900 values), `shared.bell_weight` (all 900), `edge_npz.velw` (2,697 of 2,700) and the edge tail's source record (path and MD5). Everything else is as it was, checked against the bake before it: RIM's entry and tuning, the chain block (seed, `ref_ms` 0.000302972), the doublets block, the trims and the tuning block. The bake is then `1382cb47fdedeb0df600f81fedf47716` (the package's `8fb35a9b…` was made from a scratch path, which the tool writes into the edge tail's source record; the numbers are the same). Skip thresholds measured again for the five entries that change (RIM measures the same, 1.49e-6, and was kept): BOW 4.932e-7 → 6.11e-7 (its full hit 13.86 → 15.72 dB over its level), EDGE 1.129e-7 → 1.334e-7 (1.05 → 2.50 dB), CENTER and CENTER_SHOULDER 6.324e-7 → 7.654e-7 (16.02 → 17.68 dB), BOW_SHOULDER 6.327e-7 → 8.863e-7 (16.02 → 18.95 dB). The chain block stays last, as it was. The bake ends as `7065ec5de68da089b21487ef9ac7177a`; the same commands with version 3's path give back the bake before version 4 byte for byte (`9698d7e5d68e15cb2827f2b468df3c18`, the thresholds measured again included).
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`, `docs/TUNING.md`) stay 24, 625 and 1 of 20: α depends on which modes have `exc_norm` above 0 (the same 746) and on the ring times (unchanged), and the edge's 20 longest-ringing modes at 100 % still share one with the bow's 20. The check table needed no change.
- **Sizes.** The bake grows from 1,387,861 to 1,409,659 bytes (+21,798), its packed copy in the plugin from 542,857 to 543,955 bytes (+1,098; all nine packs 6,216,328 → 6,217,426). The plugin (the Linux VST3 build, Release, with the Tuning window) grows from 12,826,392 to 12,830,488 bytes (+4,096).

**Checked in memory** (2026-12-06, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes, BOW at the bake's DOUBLETS; HIT VARIATION off unless said; no render left the session):

- **The package's reference strikes** (its `refcheck.py`; BOW 0.2, 0.35, 0.5, 0.7, 0.85 and 1, CENTER 0.3, 0.7 and 1, EDGE 0.142, 0.325, 0.6 and 1): with the skip thresholds the reference was made with (the bake's before they were measured again), 0.00 dB in peak, level and every band window, all 13. With the thresholds measured again: peak and level 0.0000 dB, the largest band difference 0.0001 dB (CENTER 0.3); the two renders differ by at most −121 dB re the peak (CENTER 0.3), EDGE's bit for bit.
- **RIM:** its seven reference strikes (0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0) bit for bit with the bake before. At 0.6 it sits 2.10 dB under BOW over the first 0.5 s (2.05 before; the study gives 2.1–2.2); at 1.0 its peak is 6.5 dB above BOW's (8.8 before).
- **Against the bake before** (peak; level over the first 0.5 s; level 1–2 s after the strike; dB):

  | Strike | Peak | 0–0.5 s | 1–2 s |
  |---|---|---|---|
  | BOW 0.2 / 0.35 / 0.5 / 0.7 / 0.85 / 1.0 | +1.68 / +1.91 / +2.05 / +2.19 / +2.27 / +2.33 | +0.32 / +0.18 / +0.10 / +0.03 / −0.01 / −0.04 | +1.95 / +1.83 / +1.75 / +1.68 / +1.64 / +1.60 |
  | CENTER 0.3 / 0.7 / 1.0 | +1.88 / +1.94 / +1.95 | −0.02 / −0.01 / 0.00 | +0.25 / +0.16 / +0.12 |
  | EDGE 0.142 / 0.325 / 0.6 / 1.0 | −1.54 / −0.39 / +0.70 / +1.53 | −1.71 / −0.72 / −0.17 / −0.08 | −0.95 / −0.47 / −0.38 / −1.03 |

  The study's figures within their rounding; BOW 0.2 is at the edge of its ranges (+0.32 against "0.0 to +0.3", +1.95 against "+1.6 to +1.9").
- **The shoulders** (not rendered for the owner): BOW_SHOULDER at 0.3, 0.6, 0.8 and 1.0 peak +3.11, +3.18, +3.21 and +3.23 dB, first 0.5 s +0.64, +0.59, +0.58 and +0.57 dB, 1–2 s +1.90, +1.75, +1.69 and +1.64 dB; at 1.0 it peaks at −9.2 dBFS (−12.4 before). It takes the bow's new weights but not BOW's attack gains or DOUBLETS, and the factor that holds the bow's level was set on BOW, so it comes out about 0.6 dB louder. CENTER_SHOULDER moves as CENTER (peak +1.88 to +1.95 dB, level within 0.02 dB).
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, 3 s of ring, HIT VARIATION as baked, the worst of 16 phase sequences, with the twin lanes): BOW −8.2 → −5.3 dBFS, CENTER and CENTER_SHOULDER −7.4 → −6.3, EDGE −5.6 → −4.8, BOW_SHOULDER −7.2 → −3.8, all below full scale. Over the cap a trims run would set (a peak of 0.9 before the output gain; of these slots only EDGE has a SPEAR target and a cap): EDGE 3.3 → 3.8 dB (its stored +5.44 dB against a capped +2.14 → +1.61 dB). One hit's peak with the stored trims (99th percentile of 1024, after the output gain): BOW 0.273 → 0.356, CENTER and CENTER_SHOULDER 0.359 → 0.415, BOW_SHOULDER 0.347 → 0.504, EDGE 0.371 → 0.393. The trims are kept.
- **Velocity sweeps** 0.20–1.00 in steps of 0.04 (peak / level steps above 1.5 dB): BOW 0.24 +1.86 / +1.78 and 0.28 +1.58 / +1.51 (before +1.79 / +1.83 and +1.51 / +1.55); CENTER 0.24 +1.88 / +1.86 and 0.28 +1.59 / +1.58 (before +1.86 / +1.86 and +1.57 / +1.57); EDGE 0.24 +1.84 / +2.04 and 0.28 +2.00 / +1.85 (before +1.75 / +1.84 and +1.50 / +1.71). No others. From 0.20 to 1.00 the level spans BOW 15.8 dB (16.2 before), CENTER 16.5 (16.4), EDGE 15.6 (14.5).
- **The sizzle chain** (sizzle alone 0.3–0.8 s at 0.9 / 0.5, dB re full scale; gate shut after the strike; `ref_ms` unchanged), before → after: EDGE −43.07 / −49.57 → −44.18 / −50.73, gate 5.83 / 4.48 → 5.68 / 4.52 s; BOW −48.09 / −54.47 → −48.06 / −54.44, 5.16 / 3.85 → 4.88 / 3.69 s; CENTER −46.42 / −52.78 → −47.89 / −54.26, 4.55 / 3.30 → 4.91 / 3.63 s; RIM −47.94 / −54.35 → −43.97 / −50.37 (below), gate 3.60 / 2.97 s unchanged. The damped cymbal under it: EDGE −0.7 / −0.8 dB, BOW −0.6 / −0.4, CENTER −0.7 / −0.6, RIM unchanged. `run.sh --chain` passes; its note that CENTER sat 1.7 dB above BOW is gone (0.2 dB now). `cymbalis_trims --chain-ref` measures 0.000336 (0.000204 before; the bake keeps 0.000302972, commit 3's open decision).
- **Every other preset** bit for bit: their bakes and the engine are unchanged (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the cascade and dampings on).
- **CPU:** no change. `cymbalis_bench --dense`, this bake before and after, two runs each in both orders: run second, each matches the other (blocks with a strike median 443 and 449 µs, without 116 and 117 µs at 44.1 kHz / 128; worst 655 and 702 µs); whichever ran first was slower in every row, the machine warming up. `cymbalis_bench`: 4.9–10.0 % of one core at 44.1–88.2 kHz for both in three runs each (this container's noise), at least 10 times faster than real time.

**Reported, not changed:**

- **RIM's sizzle now swings, and is 4.0 dB louder alone.** The chain's swing (`SizzleChain::build`) is the plate's motion in the 16 modes under 1 kHz with the largest `exc_norm` × 300 Hz / f, and the sound divides the envelope by the swing's expected size (`swingNorm_`), so a strike that gives the swing nothing plays its sizzle under that. With version 3 the 16 were 12 modes at 30–32 Hz and 4 at 59–61 Hz, none of them among RIM's own modes (185 Hz up): a lone RIM strike's sizzle had no swing and sat 4.0 dB under. Version 4's weights swap six of them for modes at 294, 359, 442, 519, 581 and 583 Hz, all RIM's, so RIM's sizzle swings like the others'. When other strikes are ringing, they move the swing for RIM too. EDGE's and CENTER's sizzle come out 1.1 and 1.5 dB lower. The chain as built; nothing changed for it.
- **RIM goes over full scale in dense full-velocity playing,** before and after this change (it is unchanged): +2.2 dBFS in the headroom test above, median +0.7 dBFS; one hit's peak with its trim 0.836 (99th percentile). RIM's level and velocity offsets are TUNING values, the owner's to set. Since the rim strike's data version 4 (2026-12-06, "Rim strike", "Data version 4"), −6.9 dBFS, median −9.0, one hit 0.252; since its data version 5 (2026-12-06, "Rim strike", "Data version 5"), −6.1 dBFS, median −8.2.
- **BOW_SHOULDER is the loudest of the bow rows now** (dense −3.8 dBFS, one hit 0.504), as above.

**Merge impact of the capture fit:** data only. One new file (`presets/stine/data/v4/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake the bow weights (`shared.exc_norm`), the centre weights (`shared.bell_weight`), the edge weights (`edge_npz.velw`), the edge tail's source record and the skip thresholds of BOW, EDGE, CENTER and both shoulders. `tools/pack_bake`'s check table is unchanged (its values did not move). No engine, tool, UI, tuning or host parameter change.

### Bow attack (refit data version 5, 2026-12-06)

The project session's package "Stine attack rim centre" (its version 2, 2026-12-06): refit data version 5 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 5"). The owner heard the bow's attack on pull request 107's build at `ba8785c` as "a bit much"; the project session rendered versions on that engine and the owner chose "K4" by ear. **Data only:** no engine, tool, UI, tuning or host parameter change. Since refit data version 7 ("Bow return" below) the attack gains are version 3's again.

- **What changes.** Only the bow's attack band gains (`bow.attack.gains_db` and `gains_db_soft`, written to BOW's `attack_band_gains`, the first 60 ms of a BOW strike; live-engine decision 29); the rest is version 4's, number for number. Below 566 Hz the eight band gains that were above 0 dB (4.84, 7.08 and 6.82 dB, in both layers) are 0: refit data version 3 fitted that lift so the attack had the older bow captures' band shares, before the bow's weights carried the low mids, which version 4 gave them. From 9 kHz up the two bands are 6 dB lower (−0.98 → −6.98 dB and −5.71 → −11.71 dB). 10 of the 22 bands change in each layer.
- **The bake.** `tools/apply_refit.py` with the new path changes BOW's `attack_band_gains` and the edge tail's source record (path and MD5). Everything else is as it was, checked against the bake before it: every other entry, RIM's entry and tuning, the chain block (`ref_ms` 0.000302972), the doublets block, the trims and the tuning block. BOW's skip threshold measured again: 4.356e-7, its full hit peaking 12.78 dB above its level (6.11e-7, 15.72 dB before); the other entries measure as they were. Chain block last. The bake is then `7407925af33c29493be74dc503cdb84f`.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`) stay 24, 625 and 1 of 20: the attack gains move neither the bow's weights nor its ring times.
- **Sizes.** The bake goes from 1,409,813 to 1,409,800 bytes (−13), its packed copy in the plugin from 536,511 to 536,502 bytes (−9).

**Checked in memory** (2026-12-06, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off unless said; no render left the session):

- **The package's reference strikes** (its `refcheck.py`; BOW 0.2, 0.35, 0.5, 0.7, 0.85 and 1, with refit data version 6 in, which leaves BOW bit for bit): with the skip threshold the reference was made with (6.11e-7), 0.00 dB in peak, level and every band window. With BOW's own, measured again: peak and level 0.0000 dB, the largest band difference 0.0001 dB (BOW 0.2); the two renders differ by at most −115.9 dB re the peak (BOW 0.2; −132.1 dB at 1.0).
- **Against the bake before** (peak / level over the first 0.3 s / first 0.5 s / 1–2 s after the strike, dB): BOW 0.2 −2.73 / −1.47 / −1.29 / +0.00, 0.35 −2.86 / −1.44 / −1.27 / +0.00, 0.5 −2.95 / −1.43 / −1.26 / 0.00, 0.7 −2.97 / −1.41 / −1.25 / 0.00, 0.85 −2.96 / −1.41 / −1.25 / 0.00, 1.0 −2.95 / −1.40 / −1.25 / 0.00: the study's figures (peak −2.7 to −3.0, the first 0.3 s −1.4 to −1.5, 1–2 s unchanged).
- **The other entries** (EDGE, CENTER, both shoulders and RIM) against the bake before: lone at 0.3, 0.6, 0.9 and 1.0, HIT VARIATION off in 256-sample blocks and on in 64-sample blocks, bit for bit.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, the worst of 16 phase sequences, with the twin lanes): BOW −5.3 → −8.4 dBFS, median −7.2 → −9.4. One hit's peak with the stored trim (99th percentile of 1024, after the output gain): 0.356 → 0.243, under the 0.254 limit the BOW peak was above before (BOW is never capped, by the rule; "Things in the Stine data or engine that look wrong").
- **Velocity sweep** 0.20–1.00 in steps of 0.04 (peak / level steps above 1.5 dB): 0.24 +1.82 / +1.79 and 0.28 +1.54 / +1.52 (before +1.86 / +1.78 and +1.58 / +1.51); no others. The level spans 15.9 dB from 0.20 to 1.00 (15.8 before).
- **The sizzle chain** (`ref_ms` unchanged): BOW's sizzle 0.3–0.8 s −48.06 / −54.44 dB at 0.9 / 0.5 and its gate shut 4.88 / 3.69 s after the strike, as before; the damped cymbal under it within 0.01 dB. `cymbalis_trims --chain-ref` (measured on BOW from 0.3 s on) gives 0.000335 against 0.000336 before; the bake keeps 0.000302972. `run.sh --chain` passes.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`).
- **CPU:** no change ("Rim strike", "Checks of data version 4": the three changes together).

**Merge impact of the bow attack:** data only. One new file (`presets/stine/data/v5/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake BOW's attack band gains (`attack_band_gains`), the edge tail's source record and BOW's skip threshold. `tools/pack_bake`'s check table is unchanged. No engine, tool, UI, tuning or host parameter change.

### Centre highs (refit data version 6, 2026-12-06)

The project session's package "Stine attack rim centre" (its version 2, 2026-12-06): refit data version 6 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 6"). Measured on pull request 107's engine at `ba8785c`, the centre (bow weights × `bell_weight`) was 8–13 dB brighter than the bow from 2.3 to 9 kHz against the low mids, its three strongest modes holding over half of each octave from 1.1 to 4.5 kHz; the project session rendered versions on that engine and the owner chose "CH2" by ear. **Data only:** no engine, tool, UI, tuning or host parameter change. Refit data version 7 ("Bow return" below) keeps this change of the highs, laid on version 3's centre.

- **What changes.** Only `centre.bell_weight` (written to the bake's `shared.bell_weight`); the rest is version 5's, number for number. Per one-third-octave band from 1131 Hz up the centre's weights are compressed (weight^0.5, the band's power kept), then lowered by a tilt (0 dB at 1131 Hz, rising to 8 dB at 2263 Hz and 8 dB above), then one factor (+6.23 dB on every mode) holds CENTER 0.8 at its level over its first 0.5 s. Against version 5: below 1131 Hz all 216 bow-weighted modes +6.23 dB; from 1131 to 2263 Hz −3.2 to +24.9 dB (median +11.0); from 2263 Hz −5.8 to +25.4 dB (median +4.5). The weights act from position 0.5 up (the position weight, `(1 − bf) + bf·bell_weight`, "Position weight" above), so only CENTER and CENTER_SHOULDER change; BOW, EDGE, BOW_SHOULDER and RIM are bit for bit as before.
- **The bake.** `tools/apply_refit.py` with the new path changes `shared.bell_weight` (all 900 values) and the edge tail's source record (path and MD5). Everything else is as it was, checked against the bake before it: every other entry, RIM's entry and tuning, the chain block (`ref_ms` 0.000302972), the doublets block, the trims and the tuning block. CENTER's and CENTER_SHOULDER's skip thresholds measured again: 6.978e-7, their full hit peaking 16.87 dB above their level (7.654e-7, 17.68 dB before); the others measure as they were. Chain block last. The bake is then `6bc1b3a1bebbb85409b859df04f23001`. Built in the documented order from the bake before all three changes (refit data version 6, the skip thresholds, strike data version 4, RIM's skip threshold, the chain block), it is the same bake byte for byte.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`) stay 24, 625 and 1 of 20: they depend on the bow's weights and ring times, not on `bell_weight`.
- **Sizes.** The bake goes from 1,409,800 to 1,409,526 bytes (−274), its packed copy in the plugin from 536,502 to 536,493 bytes (−9).

**Checked in memory** (2026-12-06, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off unless said; no render left the session):

- **The package's reference strikes** (its `refcheck.py`; CENTER 0.3, 0.7 and 1): with the skip thresholds the reference was made with (7.654e-7), 0.00 dB in peak, level and every band window. With the thresholds measured again: peak and level 0.0000 dB, the largest band difference 0.0004 dB (CENTER 0.3); the two renders differ by at most −122.7 dB re the peak (CENTER 0.3; −136.2 dB at 1.0).
- **Against the bake before** (peak / level over the first 0.3 s / first 0.5 s / 1–2 s after the strike, dB): CENTER 0.3 −0.08 / +0.08 / +0.32 / +5.34, 0.7 −0.16 / −0.17 / +0.03 / +5.18, 1.0 −0.19 / −0.27 / −0.08 / +5.11. The study gives peak −0.1 to −0.2, the first 0.3 s within 0.3 and 1–2 s +5.1 to +5.3: CENTER 0.3's peak and 1–2 s are a hair outside (−0.08 and +5.34). CENTER_SHOULDER moves as CENTER (the same figures at 0.3 and 1.0; at 0.6 −0.14 / −0.13 / +0.08 / +5.21).
- **The other entries** (BOW, EDGE, BOW_SHOULDER and RIM) against the bake before: lone at 0.3, 0.6, 0.9 and 1.0, HIT VARIATION off in 256-sample blocks and on in 64-sample blocks, bit for bit.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, the worst of 16 phase sequences, with the twin lanes): CENTER and CENTER_SHOULDER −6.3 → −6.5 dBFS, median −7.4 both. One hit's peak with the stored trims (99th percentile of 1024, after the output gain): 0.415 → 0.372.
- **Velocity sweep** 0.20–1.00 in steps of 0.04 (peak / level steps above 1.5 dB): CENTER 0.24 +1.86 / +1.80 and 0.28 +1.58 / +1.52 (before +1.88 / +1.86 and +1.59 / +1.58); no others. The level spans 15.9 dB from 0.20 to 1.00 (16.5 before).
- **The sizzle chain** (`ref_ms` unchanged): CENTER's sizzle 0.3–0.8 s −47.89 / −54.26 dB at 0.9 / 0.5 and its gate shut 4.91 / 3.63 s after the strike, as before (the chain counts the CENTER rows as the bow, "Sizzle chain" below). The damped cymbal under it is louder, −45.34 / −50.94 → −41.63 / −47.01 dB (+3.7 / +3.9 dB): the centre's longer ring. `run.sh --chain` passes (its note on CENTER's sizzle against the prototype's, +7.1 / +6.7 dB, as before).
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`).
- **CPU:** no change ("Rim strike", "Checks of data version 4": the three changes together).

**Reported, not changed:** CENTER rings on 5.1–5.3 dB louder from 1 s to 2 s (the factor that holds its level is set on the first 0.5 s at 0.8, and the +6.23 dB below 1131 Hz carries the long ring), and so its damped sound under the sizzle chain is 3.7 dB louder at 0.9 while its sizzle stays where it was. CENTER_SHOULDER takes the same change; it was not rendered for the owner.

**Merge impact of the centre highs:** data only. One new file (`presets/stine/data/v6/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake the centre's strike weights (`shared.bell_weight`), the edge tail's source record and the skip thresholds of CENTER and CENTER_SHOULDER. `tools/pack_bake`'s check table is unchanged. No engine, tool, UI, tuning or host parameter change.

### Bow return (refit data version 7, 2026-12-06)

The project session's package "Stine bow return" (its version 1, 2026-12-06): refit data version 7 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 7"). The owner compared the bow at each stage of pull request 107 and chose it as it was with refit data version 3 (the bow update, `735a5b1`); the project session then matched the centre and the edge to it by ear, from its renders on this engine at `8aee0e0`. The rim stays as it is. **Data only:** no engine, UI, tuning or host parameter change; of the tools, only `tools/pack_bake`'s check table changes (one value, below).

- **What changes.** Four entries of the refit file; the rest is version 6's, number for number. `bow.exc_norm` and `bow.attack` (`gains_db` and `gains_db_soft`) are version 3's, number for number: version 4's fit of the low mids ("Capture fit" above) and version 5's attack ("Bow attack" above) are out of the bow. `centre.bell_weight`: up to 1131 Hz the centre (bow weights × `bell_weight`) is version 3's centre; above it, version 6's change of the highs ("Centre highs" above) is laid on per mode, against that change's median from 283 to 1131 Hz (+6.23 dB), faded in over 1131–2263 Hz; then every weight 3 dB up, which the owner has not heard by itself yet. `edge_tail.ln_gain`: every mode and velocity row −0.67, −1.11, −1.91, −3.45 and −4.66 dB at the snapshots 0.5, 1.1, 2.5, 4.5 and 6.5 s, so that EDGE's ring against BOW's is as on `main` before this pull request (the bow has rung 25 % shorter since version 3; the edge had kept its ring). `edge.velw` stays version 4's; the ring times, DOUBLETS and the wander are as they were.
- **The data, checked** (the project session's checks, repeated here): the files' MD5s; `bow.exc_norm` and the attack gains equal version 3's number for number; below 1131 Hz every centre weight is version 3's +3.000 dB; the edge tail is −0.6678, −1.1057, −1.9089, −3.4494 and −4.6572 dB at the five snapshots on every mode and row.
- **The bake.** `tools/apply_refit.py` with the new path changes `shared.exc_norm` (746 of 900 values), `shared.bell_weight` (all 900), BOW's `attack_band_gains` (10 of 22 bands in each layer), the edge tail's gains (`edge_tail.ln_gain`, all 13,500) and its source record (path and MD5). Everything else is as it was, checked against the bake before it: `edge_npz.velw`, RIM's entry and tuning, the chain block (`ref_ms` 0.000302972), the doublets block, the trims and the tuning block. BOW's `exc_norm` and `attack_band_gains` equal those at `735a5b1`, and so do BOW's and BOW_SHOULDER's entries once their thresholds are measured. Skip thresholds measured again for the four entries that change (EDGE measures the same, 1.334e-7, and RIM too, 4.29e-7; both kept): BOW 4.356e-7 → 4.932e-7 (its full hit 12.78 → 13.86 dB over its level), the value at `735a5b1`; CENTER and CENTER_SHOULDER 6.978e-7 → 4.103e-7 (16.87 → 12.26 dB); BOW_SHOULDER 8.863e-7 → 6.327e-7 (18.95 → 16.02 dB), as at `735a5b1`. Chain block last. The bake is then `35d08234af3f330cbaeeb397b021c022`. Built in the documented order from the bake before it (refit data version 7, the skip thresholds, strike data version 4, RIM's skip threshold, the chain block), it is the same bake byte for byte.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`, `docs/TUNING.md`) move from 24, 625 and 1 of 20 to 24, 625 and 0 (0 at 0 %, as before), and the check table is set to them: α depends on which modes have `exc_norm` above 0 (the same 746) and on the ring times (unchanged), but the bow's 20 longest-ringing modes (`exc_norm` × √T60) are version 3's again while the edge's (the top row of the voiced `velw`) come from version 4's edge weights, which stand, and the one mode the two shared is no longer among both. At `735a5b1`, with version 3's edge weights, it was 1. The build refuses a table that does not match the shipped bake, as with the refits before.
- **Sizes.** The bake grows from 1,409,526 to 1,597,458 bytes (+187,932: the edge tail's 13,500 gains are all full-precision numbers now, 7,020 of them 0 before), its packed copy in the plugin from 536,493 to 543,959 bytes (+7,466). The plugin (the Linux VST3 build, Release, with the Tuning window) goes from 12,822,296 to 12,830,488 bytes (+8,192).

**Checked in memory** (2026-12-06, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off unless said; no render left the session):

- **The package's reference strikes** (its `refcheck.py`; BOW 0.2, 0.35, 0.5, 0.7, 0.85 and 1, CENTER 0.3, 0.7 and 1, EDGE 0.15, 0.35, 0.7 and 1, BOW_SHOULDER 0.7 and CENTER_SHOULDER 0.7): with the skip thresholds the reference was made with (the bake's before they were measured again), 0.00 dB in peak, level and every band window, all 15. With the thresholds measured again: peak and level 0.0000 dB, the largest band difference 0.0003 dB (CENTER 0.3); the two renders differ by at most −114.5 dB re the peak (CENTER 0.3), EDGE's bit for bit.
- **BOW against `735a5b1`:** lone at 0.2, 0.3, 0.35, 0.5, 0.6, 0.7, 0.85, 0.9 and 1.0 (HIT VARIATION off, 256-sample blocks) and at 0.3, 0.6, 0.9 and 1.0 (on, as baked, 64-sample blocks), bit for bit; BOW_SHOULDER at 0.3, 0.6, 0.7 and 1.0 the same. BOW's skip threshold measures 4.932e-7, that commit's value, so the threshold changes nothing against it; against the branch's 4.356e-7 it moves the renders by at most −122.9 dB re the peak (BOW 0.2).
- **RIM against the bake before:** lone at 0.2, 0.3, 0.35, 0.5, 0.6, 0.9 and 1.0 (off, 256-sample blocks) and at 0.3, 0.6, 0.9 and 1.0 (on, 64-sample blocks), bit for bit, and its skip threshold measures as before. Struck into its own ring it is not: forty strikes at 1.0, 0.25 s apart, are bit for bit up to the second strike and differ from there on (below).
- **Against the bake before** (peak; level over 0–0.3, 0.3–1, 1–2, 2–4 and 4–6 s after the strike; dB):

  | Strike | Peak | 0–0.3 s | 0.3–1 s | 1–2 s | 2–4 s | 4–6 s |
  |---|---|---|---|---|---|---|
  | BOW 0.2 / 0.35 / 0.5 / 0.7 / 0.85 / 1.0 | +1.04 / +0.95 / +0.89 / +0.78 / +0.69 / +0.62 | +0.97 / +1.09 / +1.15 / +1.21 / +1.24 / +1.26 | +0.09 / +0.32 / +0.47 / +0.61 / +0.69 / +0.76 | −1.95 / −1.83 / −1.75 / −1.68 / −1.64 / −1.60 | −2.02 / −1.98 / −1.95 / −1.92 / −1.91 / −1.90 | −1.12 / −1.09 / −1.07 / −1.06 / −1.05 / −1.05 |
  | CENTER 0.3 / 0.7 / 1.0 | −4.73 / −4.87 / −4.93 | −3.32 / −3.32 / −3.33 | −3.06 / −2.96 / −2.92 | −3.70 / −3.64 / −3.61 | −4.00 / −3.95 / −3.94 | −4.07 / −4.04 / −4.03 |
  | EDGE 0.15 / 0.35 / 0.7 / 1.0 | 0.00 / 0.00 / 0.00 / 0.00 | −0.05 / −0.03 / −0.04 / −0.04 | −0.65 / −0.64 / −0.62 / −0.61 | −1.29 / −1.26 / −1.23 / −1.21 | −2.10 / −2.16 / −2.13 / −2.09 | −3.64 / −3.63 / −3.62 / −3.59 |
  | BOW_SHOULDER 0.3 / 0.7 / 1.0 | −3.11 / −3.20 / −3.23 | −0.82 / −0.77 / −0.77 | +0.22 / +0.57 / +0.72 | −1.90 / −1.72 / −1.64 | −1.87 / −1.81 / −1.78 | −1.16 / −1.13 / −1.11 |

  CENTER_SHOULDER moves as CENTER (at 0.7 the same figures). The study's figures within their rounding, apart from BOW at 0.2 (peak +1.04 against +0.6 to +1.0, the first 0.3 s +0.97 against +1.0 to +1.3, 1–2 s −1.95 against −1.6 to −1.9) and CENTER 1.0's peak (−4.93 against −4.7 to −4.9).
- **RIM against BOW** (RIM minus BOW at the same velocity, level over the first 0.3 s / peak, dB): 0.2 −8.72 / −6.07, 0.35 −7.76 / −5.43, 0.5 −6.58 / −4.69, 1.0 −1.93 / −1.62 (before −7.75 / −5.02, −6.68 / −4.48, −5.43 / −3.80, −0.67 / −1.00): the study's figures. RIM is unchanged; BOW is about 1 dB louder over its first 0.3 s.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, 3 s of ring, HIT VARIATION as baked, the worst of 16 phase sequences and their median, with the twin lanes), before → after, dBFS: BOW −8.4 (median −9.4) → −8.2 (−8.9), as at `735a5b1`; CENTER and CENTER_SHOULDER −6.5 (−7.4) → −10.9 (−11.6); EDGE −4.8 (−6.0) → −5.0 (−6.0); BOW_SHOULDER −3.8 (−5.5) → −7.2 (−7.8), as at `735a5b1`; RIM −6.9 (−9.0) → −7.1 (−9.2). With the study's pattern (48 hits 0.125 s apart): BOW −6.7 (−7.6) → −6.1 (−7.1), CENTER and CENTER_SHOULDER −4.7 (−5.8) → −8.0 (−9.4), EDGE −3.7 (−4.9) → −3.9 (−5.0), BOW_SHOULDER −3.6 (−4.7) → −5.1 (−6.7), RIM −5.2 (−6.9) → −5.2 (−7.0). The study has (the branch, then version 7) BOW −7.5 and −7.5, CENTER and CENTER_SHOULDER −6.2 and −9.6, EDGE −4.3 and −4.4, BOW_SHOULDER −5.0 and −6.4: CENTER, EDGE and BOW_SHOULDER move here by about as much (−3.3 to −3.6, −0.1 to −0.2 and −1.5 to −2.0 dB), but BOW comes out 0.5–0.6 dB louder here where the study has it unchanged. All below full scale. One hit's peak (99th percentile, with its trim): BOW 0.273 again, as with version 3 ("Things in the Stine data or engine that look wrong" below).
- **Velocity sweeps** 0.20–1.00 in steps of 0.04 (peak / level steps above 1.5 dB): CENTER 0.24 +1.83 / +1.80 and 0.28 +1.55 / +1.52 (before +1.86 / +1.80 and +1.58 / +1.52); EDGE 0.24 +1.84 / +2.05 and 0.28 +2.00 / +1.86 (before +1.84 / +2.04 and +2.00 / +1.85); no others. From 0.20 to 1.00 the level spans 15.9 dB on CENTER and 15.6 dB on EDGE, as before. BOW's sweep is version 3's (under "Capture fit" above, its "before").
- **The sizzle chain** (sizzle alone 0.3–0.8 s at 0.9 / 0.5, dB re full scale; gate shut after the strike; `ref_ms` unchanged), before → after: EDGE −44.18 / −50.73 → −43.03 / −49.57, gate 5.68 / 4.52 s unchanged; BOW −48.06 / −54.44 → −48.09 / −54.47, gate 4.88 / 3.69 → 5.16 / 3.85 s; CENTER and CENTER_SHOULDER −47.89 / −54.26 → −46.42 / −52.78, 4.91 / 3.63 → 4.55 / 3.30 s; BOW_SHOULDER −48.04 / −54.42 → −48.09 / −54.47, 4.88 / 3.69 → 5.16 / 3.85 s; RIM −43.95 / −50.38 → −47.94 / −54.35 (below), gate 3.60 / 2.97 s unchanged. BOW's, BOW_SHOULDER's and CENTER's sizzle and gates are those at `735a5b1`, EDGE's sizzle within 0.04 dB of it. The damped cymbal under it: EDGE −0.56 / −0.59 dB, BOW 0.00 / −0.24, CENTER −3.09 / −3.16, BOW_SHOULDER −0.04 / −0.26, RIM unchanged. `run.sh --chain` passes; its note that CENTER's sizzle sits 1.7 dB above BOW's is back (it was there at `735a5b1`; version 4 took it away). `cymbalis_trims --chain-ref` measures 0.000204, as at `735a5b1` (0.000335 before); the bake keeps 0.000302972.
- **Every other preset** bit for bit: their bakes and the engine are unchanged (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the cascade and dampings on).
- **CPU:** no change. `cymbalis_bench --dense` (44.1 kHz / 128, four runs per bake, the smallest of them per block), this bake, the bake before and the bake at `735a5b1`, in both orders: blocks with a strike median 434–438 µs for all three, without 115–116 µs, worst 679–729 µs (25 % of the 2,902 µs budget). A first pass with two runs per bake had the bake before 5–12 % faster in both orders; four runs did not repeat it (this container's noise). `cymbalis_bench`: 4.6–10.3 % of one core at 44.1–96 kHz for both bakes in three runs each, at least 9 times faster than real time.

**Reported, not changed:**

- **RIM's sizzle stops swinging again, and is 4.0 dB quieter alone** (−47.94 dB at 0.9, as with refit data version 3). The chain's swing takes the 16 modes under 1 kHz with the largest `exc_norm` × 300 Hz / f ("Capture fit" above, "Reported, not changed"); with version 3's weights back, version 4's six at 294–583 Hz, all RIM's, give way again to six at 30–32 Hz, none of them RIM's: the set at `735a5b1`. EDGE's and CENTER's sizzle come out 1.2 and 1.5 dB louder, as at `735a5b1`. Only with SIZZLE CHAIN on (off by default).
- **RIM struck into a ringing cymbal follows BOW.** Its lone strikes are bit for bit, but in repeated playing the loud-band damping and the energy cascade act on it, and they take their band thresholds from a velocity-1 BOW strike (`FastEngine::computeBandRef`) and move energy in proportion to `exc_norm`, both of which change: in the headroom test RIM peaks 0.2 dB lower. The engine as built; any change to BOW's strike or to `exc_norm` does the same.
- **CENTER is 3.3 dB quieter over its first 0.3 s and 3.6–4.1 dB quieter in its ring than before** (at 0.7); its 3 dB lift has not been heard by itself (the study). CENTER_SHOULDER takes the same change; it was not rendered for the owner.
- **BOW_SHOULDER takes the bow's version 3 weights again**, as at `735a5b1`: at 0.7 its peak −3.20 dB and its first 0.3 s −0.77 dB (the study's −3.2 and −0.8); not rendered for the owner.
- **The study's open points:** the high "sizzle" the owner hears (left–right correlation and flutter) is not settled; the bow lies under the capture from 178 to 450 Hz; the centre's 3 dB and the rim's level may still move.

**Merge impact of the bow return:** data, with one value of a build check. One new file (`presets/stine/data/v7/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake the bow weights (`shared.exc_norm`), the centre weights (`shared.bell_weight`), BOW's attack band gains (`attack_band_gains`), the edge tail's gains (`edge_tail.ln_gain`) and source record, and the skip thresholds of BOW, CENTER and both shoulders; `tools/pack_bake`'s check table (20" THIN FLAT RIDE's shared modes, 1 → 0) and its copy in `docs/TUNING.md`. It takes back version 4's bow weights (its fit of the low mids, and the centre's share of it) and version 5's attack gains; version 6's change of the centre's highs stays, laid on version 3's centre. Version 4's edge weights (`edge_npz.velw`) and the rim strike (strike data version 4: RIM's entry, tuning and threshold) stand. It reverts on its own: the bake is then `6bc1b3a1bebbb85409b859df04f23001`. No engine, UI, tuning or host parameter change.

### Bow tones (refit data version 8, 2026-12-06)

The project session's package "Stine bow tones" (its version 1, 2026-12-06): refit data version 8 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 8"). With the bow back at version 3's ("Bow return" above) the owner still heard a sizzle in the bow's mid-highs and highs that the real cymbal does not have. The project session rendered one change at a time on this engine (at `8aee0e0`, the final build at `49a4a51`); the owner chose "1a": in the bow's highs the tone levels half-way back to `main`'s order, each band's level held. The centre keeps its sound, the edge is left alone; the rim's level against the new bow is the strike data's version 5 (a commit of its own, "Rim strike", "Data version 5"). The owner sets the bow's DOUBLETS and the wander by hand in the tuning: neither changes here. **Data only:** no engine, UI, tuning or host parameter change; of the tools, only `tools/pack_bake`'s check table changes (one value, below).

- **What changes.** Two entries of the refit file; the rest is version 7's, number for number. `bow.exc_norm`: from 1131 Hz up each mode's weight moves in dB toward its weight on `main` (the archived bake, `resources/presets/archive/stine_flat_ride_2026-12-05.bake.json`) by a share that rises linearly in log frequency from 0 at 1131 Hz to one half from 2263 Hz up; then each one-third-octave band is scaled back to its power in version 7. Version 7's bow had about 150 to 180 tones per octave above 2.3 kHz at similar levels, 15 to 50 Hz apart; the change gives part of `main`'s order back, fewer tones on top. `centre.bell_weight`: version 7's divided by the same factor per mode, so the centre's strike weights (bow weight × `bell_weight`) stay version 7's. Ring times, the attack gains, the edge (`edge.velw`, the edge tail), DOUBLETS (the bow at 100 %) and the wander are version 7's.
- **The data, checked:** the files' MD5s; against version 7 only `bow.exc_norm` and `centre.bell_weight` differ; 530 bow weights change, none below 1147 Hz, by −11.7 to +3.0 dB (3.8 dB rms above 2263 Hz); each one-third-octave band's power is version 7's; bow weight × `bell_weight` equals version 7's within 1.9e-16 on every mode.
- **The bake.** `tools/apply_refit.py` with the new path changes `shared.exc_norm` (530 of 900 values), `shared.bell_weight` (553 of 900: the 530 and 23 more in the last bit only, 2.2e-16) and the edge tail's source record (path and MD5). Everything else is as it was, checked against the bake before it: `edge_npz.velw`, the edge tail's gains, RIM's entry and tuning, the chain block (`ref_ms` 0.000302972), the doublets block, the trims and the tuning block. Skip thresholds measured again for the two entries that change: BOW 4.932e-7 → 4.734e-7 (its full hit 13.86 → 13.51 dB over its level), BOW_SHOULDER 6.327e-7 → 6.022e-7 (16.02 → 15.59 dB). EDGE (1.334e-7), CENTER and CENTER_SHOULDER (4.103e-7) and RIM (4.29e-7) measure as before and are kept. Chain block last. The bake is then `c09a001e2c81a03e38e05dc9fe360e1d`. Built in the documented order from the bake before it (refit data version 8, the skip thresholds, strike data version 4, RIM's skip threshold, the chain block), it is the same bake byte for byte.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`, `docs/TUNING.md`) move from 24, 625 and 0 of 20 to 24, 625 and 1 (0 at 0 %, as before), and the check table is set to them: the bow's 20 longest-ringing modes (`exc_norm` × √T60) change with the weights from 1131 Hz up, and one of them is among the edge's 20 again, as with versions 3 to 6. The build refuses a table that does not match the shipped bake, as with the refits before.
- **Sizes.** The bake goes from 1,597,458 to 1,597,416 bytes, its packed copy in the plugin from 543,959 to 544,007 bytes.

**Checked in memory** (2026-12-06, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off unless said; no render left the session):

- **CENTER, CENTER_SHOULDER and EDGE, bit for bit.** Lone at their own positions with HIT VARIATION off (256-sample blocks: CENTER 0.3, 0.6, 0.7 and 1.0, CENTER_SHOULDER 0.3, 0.7 and 1.0, EDGE 0.15, 0.35, 0.6, 0.7 and 1.0), bit for bit against the bake before, with the skip thresholds they have (which measure as before). EDGE also with HIT VARIATION on (as baked, 64-sample blocks). CENTER and CENTER_SHOULDER with HIT VARIATION on are not (below, "Reported").
- **RIM:** its skip threshold measures as before (4.29e-7) and its lone strikes are bit for bit against the bake before, with HIT VARIATION off (0.2 to 1.0) and on. Struck into a ringing cymbal it follows BOW as before ("Bow return" above, "Reported"): in the headroom test it peaks 0.1 dB higher.
- **The package's reference strikes** (its `refcheck.py`, made with both of the package's data files in): with version 8 alone, the 11 strikes other than RIM's within 0.0000 dB in peak, level and every band window, with the skip thresholds the reference was made with (the branch's) and with those measured again. RIM's six are 0.94 dB under the reference: the rim's level is the strike data's version 5 ("Rim strike", "Data version 5").
- **Against the bake before** (peak; level over 0–0.3, 0.3–1, 1–2, 2–4 and 4–6 s after the strike; dB):

  | Strike | Peak | 0–0.3 s | 0.3–1 s | 1–2 s | 2–4 s | 4–6 s |
  |---|---|---|---|---|---|---|
  | BOW 0.2 / 0.35 / 0.5 / 0.7 / 0.85 / 1.0 | +0.08 / +0.09 / +0.09 / +0.09 / +0.10 / +0.10 | −0.18 / −0.19 / −0.19 / −0.19 / −0.19 / −0.20 | −0.22 / −0.24 / −0.25 / −0.26 / −0.26 / −0.27 | −0.08 / −0.09 / −0.10 / −0.10 / −0.11 / −0.11 | −0.02 / −0.02 / −0.02 / −0.02 / −0.03 / −0.03 | 0.00 |
  | BOW_SHOULDER 0.3 / 0.7 / 1.0 | −0.50 / −0.50 / −0.50 | −0.25 / −0.26 / −0.26 | −0.23 / −0.25 / −0.26 | −0.08 / −0.10 / −0.11 | −0.02 / −0.02 / −0.03 | 0.00 |

  The study's figures (BOW peak +0.1, first 0.3 s −0.2, 1–2 s −0.1; BOW_SHOULDER 0.7 peak −0.5, first 0.3 s −0.3).
- **BOW's spectrum per octave** (141 Hz to 22 kHz, octaves 141–283 Hz and up, against the bake before, BOW 0.2, 0.5, 0.7 and 1.0): over 0.1–0.7 s within 0.7 dB in every octave up to 18.1 kHz (the largest −0.68 dB, 9–18 kHz; 4.5–9 kHz −0.57 dB), as the study has it; above 18.1 kHz −3.6 dB, 61 dB under the strongest octave. Over the first 0.3 s within 0.7 dB up to 18.1 kHz too. Later the ring from 2.3 to 9 kHz falls faster: 1–3 s −0.64 and −1.31 dB, 3–6 s −1.91 and −1.86 dB (there 50 and 70 dB under the strongest octave at 0.1–0.7 s), because each band's power is held at the strike while the weight moves onto modes that ring shorter (power-weighted ring time 2263–4525 Hz 2.52 → 2.44 s, 4525–9051 Hz 1.85 → 1.72 s). Below 1131 Hz 0.00 dB.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, 3 s of ring, HIT VARIATION as baked, the worst of 16 phase sequences and their median, with the twin lanes), before → after, dBFS: BOW −8.2 (median −8.9) → −8.4 (−8.8); CENTER and CENTER_SHOULDER −10.9 (−11.6) → −10.8 (−11.6); EDGE −5.0 (−6.0) unchanged; BOW_SHOULDER −7.2 (−7.8) → −7.4 (−8.2); RIM −7.1 (−9.2) → −7.0 (−9.2). With the study's pattern (48 hits 0.125 s apart): BOW −6.1 (−7.1) → −6.2 (−7.3), CENTER and CENTER_SHOULDER −8.0 (−9.4) → −8.1 (−9.4), EDGE −3.9 (−5.0) unchanged, BOW_SHOULDER −5.1 (−6.7) → −5.2 (−6.6), RIM −5.2 (−7.0) → −5.2 (−7.1). The study has (the branch, then both data files in) BOW −7.5 → −7.7, CENTER −9.6 → −9.6, BOW_SHOULDER −6.4 → −6.6: the same changes within 0.1 dB, the levels as different as they were with version 7 ("Bow return" above). All below full scale.
- **The sizzle chain** (sizzle alone 0.3–0.8 s at 0.9 / 0.5, dB re full scale; gate shut after the strike; `ref_ms` unchanged): every entry's sizzle level and gate time unchanged (EDGE −43.03 / −49.57, 5.68 / 4.52 s; BOW and BOW_SHOULDER −48.09 / −54.47, 5.16 / 3.85 s; CENTER and CENTER_SHOULDER −46.42 / −52.78, 4.55 / 3.30 s; RIM −47.94 / −54.35, 3.60 / 2.97 s): the chain's swing modes are below 1 kHz, where nothing changes. The damped cymbal under it: BOW −0.22 / −0.19 dB, BOW_SHOULDER −0.20 / −0.19, the others unchanged. `run.sh --chain` passes. `cymbalis_trims --chain-ref` measures 0.000204 (0.000203802), as before; the bake keeps 0.000302972.
- **Every other preset** bit for bit: their bakes and the engine are unchanged (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the cascade and dampings on).
- **CPU:** no change. `cymbalis_bench --dense` (44.1 kHz / 128, four runs per bake, the smallest of them per block), this bake, the bake before, the bake with both data files and the bake at `735a5b1`, in both orders: blocks with a strike median 520–553 µs for all four, without 143–153 µs (this container ran slower today than for version 7, the bake at `735a5b1` with it). `cymbalis_bench`: 4.5–9.0 % of one core at 44.1–96 kHz, at least 11 times faster than real time; the worst single blocks jump about alike for the bake before.

**Reported, not changed:**

- **CENTER and CENTER_SHOULDER are not bit for bit with HIT VARIATION on** (as baked). HIT VARIATION moves each strike's position by up to ±0.04 (`FastEngine::varyHit`), mirrored at 1, so a strike at 1.0 lands between 0.96 and 1.0, and the strike weight there is a blend, (1 − b) × the bow's weight + b × the centre's, b = (position − 0.5) / 0.5 (`FastEngine.cpp`, the position weights): up to 8 % of each mode's weight is the bow's, which changes. Over 16 draws at 0.3, 0.7 and 1.0 the largest change is 0.07 dB in peak, 0.04 dB over the first 0.3 s, 0.02 dB at 0.3–1 s and under 0.01 dB later; the renders differ by −33 to −47 dB re the peak. The engine as built; any change to the bow's weights does the same.
- **BOW's late ring above 2.3 kHz is about 1.3 to 1.9 dB shorter** (above): the band powers are held at the strike, not in the ring.
- **The study's open points:** the bow's DOUBLETS and the wander are the owner's to set by hand (the owner preferred the bow with both off; the data does not record that); the stereo of the highs; against the owner's capture the bow is still thin from 178 to 450 Hz, its highs fall faster than the recording's and its stick attack sits higher.

**Merge impact of the bow tones:** data, with one value of a build check. One new file (`presets/stine/data/v8/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake the bow weights (`shared.exc_norm`), the centre's `bell_weight` (`shared.bell_weight`, so that the centre's weights stay as they were), the edge tail's source record, and the skip thresholds of BOW and BOW_SHOULDER that follow; `tools/pack_bake`'s check table (20" THIN FLAT RIDE's shared modes, 0 → 1) and its copy in `docs/TUNING.md`. It reverts on its own: the bake is then `35d08234af3f330cbaeeb397b021c022`. No engine, UI, tuning or host parameter change.

### Late band (refit data version 9, 2026-12-06)

The project session's package "Stine late band" (its revision 2, 2026-12-06): refit data version 9 (`docs/BASELINE_MANIFEST.md`, "Refit data, version 9"), made on pull request 107's engine at `becf017`, whose preset data `main` carries unchanged since `6e85f46`. The owner heard a short, high, sizzling sound coming up about 1.5 to 1.7 s after soft and medium-soft EDGE strikes, and something like it on BOW. On the edge it is one level curve of the medium-soft capture (5712–7137 Hz) that holds while the bands beside it fall; the owner confirmed the fix by ear. On the bow the project session found the same kind of thing in the ring times, and the owner chose to take that change in as well (whether it cures what was heard on the bow is not confirmed). The owner sets the bow's DOUBLETS and the wander by hand in the tuning: neither changes here. **Data only:** no engine, UI, tuning or host parameter change; of the tools, only `tools/pack_bake`'s check table changes (two values, below).

- **What changes.** Two entries of the refit file; the rest is version 8's, number for number. `edge.envelope_gain_db` (new in this preset's refit data; `tools/apply_refit.py` already takes it, live-engine decision 29): a gain over time on the edge envelope row `[1]` (velocity 0.325) and band `[18]` (5712–7137 Hz), 1500 frames of 0.02 s, −23.81 to +1.12 dB over 0.72–3.48 s and 0 elsewhere, so that the curve falls like the mean of the two bands beside it. `bow.t60_s`: every mode from 1400 Hz up limited to 1.3 times the median ring time of the modes within half an octave either side of it; 117 modes shortened (the lowest at 1437.9 Hz), to 0.52–0.996 of their ring time, median 0.89.
- **The data, checked:** the files' MD5s; against version 8 only `bow.t60_s`, `edge.envelope_gain_db`, `data_version`, `description` and `fitted_on` differ; both changes come out exactly from `main`'s bake by the package's rules.
- **The bake.** `tools/apply_refit.py` with the new path (16 fields written) changes `shared.t60_s` and the contact-phase steps `mode_step_re` and `mode_step_im` (117 of 900 values each), `edge_npz.envelopes` (139 of 99,000 values: row 1, band 18) and its checksum, adds the record `edge_npz.envelope_gain_applied`, and changes the edge tail's source record (path and MD5): `e3bd30ae58ccc07efa41f09eafff61eb`. Run again, the bake is the same byte for byte (the gain is divided out first, then applied once). Everything else is as it was: the weights, `edge_npz.velw`, the edge tail's gains, RIM's entry and tuning, the chain block (`ref_ms` 0.000302972), the doublets block, the trims and the tuning block. Skip thresholds measured again: BOW 4.734e-7 as before (its full hit 13.51 → 13.50 dB over its level), CENTER and CENTER_SHOULDER 4.103e-7 → 4.101e-7, BOW_SHOULDER 6.022e-7 → 6.019e-7; EDGE (1.334e-7) measures as before; RIM's step leaves the bake as it is (4.778e-7). The bake is then `cf90dc2602d9e3644eebb62e13acb458`. Built in the documented order from `main`'s bake (refit data version 9, the skip thresholds, strike data version 5, RIM's skip threshold, the chain block kept), it is the same bake byte for byte.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`, `docs/TUNING.md`) move from 24, 625 and 1 of 20 to 19, 631 and 1 (0 at 0 %, as before), and the check table is set to them: the edge voice's α compares each mode's ring time with its band's median (`edgeVoiceAlpha`): five of the shortened modes (12.8–18.2 kHz) now ring less than twice their band's median (α 0.57–0.94), and one more mode gets an α above 0; 227 modes' α changes.
- **Sizes.** The bake goes from 1,597,103 to 1,607,583 bytes (the gain record), its packed copy in the plugin from 543,994 to 545,549 bytes.

**Checked in memory** (2026-12-07, x86 Linux, 44.1 kHz; the engine set up as the plugin sets up a cymbal, the bake's tuning and twin lanes; HIT VARIATION off unless said; no render left the session):

- **The package's reference strikes** (its `refcheck.py`, 17 lone strikes: BOW 0.2 to 1, EDGE 0.15 to 1, CENTER 0.3, 0.7 and 1, BOW_SHOULDER and CENTER_SHOULDER 0.7): all within 0.0000 dB in peak, level and every band, with `main`'s skip thresholds (the reference's) and with those measured again.
- **RIM, bit for bit:** 0.2, 0.35, 0.5 and 1.0 against `main`, sample for sample. Its skip threshold measures as before.
- **The edge's band** (EDGE 0.3, 0.4 and 0.5; both channels' power in a 0.1 s Hann window at 1.0, 1.4, 1.6, 1.8 and 2.2 s after the strike, each band against its own level at 0.5 s, dB). 5712–7137 Hz before → after: 0.3 −7 −10 −9 −15 −22 → −7 −15 −19 −22 −28; 0.4 −7 −11 −10 −15 −23 → −7 −15 −18 −22 −28; 0.5 −7 −12 −12 −17 −25 → −8 −16 −19 −22 −29. The bands beside it (4551–5690 and 7187–9051 Hz) are unchanged. Over the mean of those two the band stood +1.6 to +11.5 dB before and stands +0.7 to +1.8 dB after (+0.6 to +1.4 dB in a 0.2 s window).
- **Against `main`** (peak; level over 0–0.3, 0.3–1, 1–2, 2–4 and 4–6 s after the strike; dB): BOW 0.2 to 1 peak 0.00, −0.03 / −0.04, −0.16 to −0.18, −0.17 to −0.22, −0.08 to −0.11, −0.02 / −0.03; BOW_SHOULDER 0.7 0.00, −0.03, −0.18, −0.21, −0.10, −0.03; CENTER 0.3 / 0.7 / 1 0.00, −0.04, −0.11 / −0.13 / −0.14, −0.12 / −0.14 / −0.15, −0.06 / −0.07 / −0.07, −0.01; CENTER_SHOULDER 0.7 as CENTER 0.7; EDGE 0.15 to 1 peak 0.00, 0.00, 0.00, at most −0.06, at most −0.01, 0.00.
- **CENTER against BOW** at 0.7 (level over the first 0.3 s / peak): −2.14 / −1.53 dB on `main`, −2.15 / −1.52 dB now.
- **Dense full-velocity peaks** (48 strikes 0.125 s apart at 1.0): with HIT VARIATION off BOW −7.7, BOW_SHOULDER −6.6, CENTER and CENTER_SHOULDER −9.6, EDGE −4.4, RIM −5.9 dBFS, on `main` and now; with it as baked −7.9, −6.7 → −6.8, −9.7, −4.5 and −6.1. The headroom test (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart, the worst of 16 phase sequences), with one sequence set for both bakes: BOW −8.5 → −8.4, the other five as on `main` (BOW_SHOULDER −7.2, CENTER and CENTER_SHOULDER −10.8, EDGE −5.6, RIM −7.4); the sequence set is not the one the figures in `docs/BUILDS.md` were made with, which stay.
- **The sizzle chain** (`run.sh --chain`; sizzle alone 0.3–0.8 s at 0.9 / 0.5, gate shut after the strike; `ref_ms` unchanged): every entry's sizzle level and gate time unchanged (EDGE −43.0 / −49.6 dB, 5.68 / 4.53 s; BOW and BOW_SHOULDER −48.1 / −54.5, 5.16 / 3.86 s; CENTER and CENTER_SHOULDER −46.4 / −52.8, 4.56 / 3.30 s; RIM −47.9 / −54.4, 3.60 / 2.98 s). The damped cymbal under it: BOW and BOW_SHOULDER −0.2 / −0.2 dB, CENTER and CENTER_SHOULDER −0.1 / −0.1, EDGE and RIM unchanged. `cymbalis_trims --chain-ref` measures 0.00020371 (0.00020380 on `main`); the bake keeps 0.000302972.
- **Every other preset** bit for bit: their bakes and the engine are unchanged (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks).
- **CPU:** no change. `cymbalis_bench`, this bake and `main`'s in both orders: 4.8–5.4 % of one core at 44.1 kHz, 8.0–8.6 % at 96 kHz, for both.

**Reported, not changed:**

- **The edge's band is still 0.7 to 1.8 dB over the mean of the bands beside it** at 1.0–2.2 s (0.1 s window; 0.6 to 1.4 dB in a 0.2 s window), where the package expects it within 1 dB. The data is the package's, applied as it is: not tuned to meet the figure.
- **The bow:** whether shortening its long-ringing high modes cures what the owner heard on the bow is not confirmed (the package says so).

**Merge impact of the late band:** data, with two values of a build check. One new file (`presets/stine/data/v9/stine_flat_ride_refit.json`); in 20" THIN FLAT RIDE's bake the ring times above 1.4 kHz (`shared.t60_s` with its steps), one edge level curve (`edge_npz.envelopes`) and its record (`edge_npz.envelope_gain_applied`), the edge tail's source record, and the skip thresholds that follow; `tools/pack_bake`'s check table (20" THIN FLAT RIDE's modes with α = 1 and 0 < α < 1, 24 → 19 and 625 → 631) and its copy in `docs/TUNING.md`. It reverts on its own: the bake is then `0b333f8ba57c67ff25d25e3560095b2c`. No engine, threading, saved-state, UI, tuning or host parameter change.

### FIT2 (refit data version 10, 2026-12-18)

The owner found 20" THIN FLAT RIDE not soft and smooth enough, and supplied a playing recording of this cymbal (a video's soundtrack, MP3; measurement only, not in the project or the repo) with the strokes named: bow tip, bow and soft edge hits, soft bow and edge shoulders, rim hits. The project session fitted the bow bank to its clean bow-tip hits; the owner chose the result, "FIT2", by ear (2026-12-18) over the preset as it was and over versions with a shorter ring, and asked for it on the bow and the centre, with the edge and the rim as they are (`docs/BASELINE_MANIFEST.md`, "Refit data, version 10"). **Data only:** no engine, UI, tuning value or host parameter change; of the tools, only `tools/pack_bake`'s check table changes.

- **What the recording showed** (measures the microphone's colour drops out of): the bank's frequencies line up with the recording's partials (its strongest within 0.1 %); from 1.4 kHz up the bow's highs died two to three times faster than the recording's (and than the preset's own EDGE, which plays recorded envelopes); and each band's ring sat much closer to its tick than in the recording (5-16 dB under it, against 13-28 dB at 0.7-9 kHz).
- **The fit:** per mode, the ring time from the decay of its partial after a free bow-tip hit, and the level within its band; then per band, the ring under its tick by BOW's excitation band gains with the tick kept by its attack gains (12 ms). CENTER plays the bow's modes (weighted toward the bell) and takes BOW's band and attack gains; the owner chose that over the bank change alone. BOW_SHOULDER takes them too: the owner chose the FIT2 bow over a fit of the recording's shoulder strikes (its own shoulder-minus-tip, measured at 17.1-17.7 s) and over the NOVA SHOULDER PROFILE values, so the shoulder plays as the FIT2 bow (its DOUBLETS stay at 0 %, the bow's at 100 %). CENTER_SHOULDER shares the bank and keeps its own (no) band and attack gains.
- **Decay, 0.2-3.0 s after a hit, dB/s, one-third-octave bands from 0.57 kHz:** the recording's free bow-tip hit −4.7, −9.6, −8.0, −5.7, −7.8, −7.8, −10.1, −14.6, −13.5, −15.2, −18.2, −21.2, −21.2; BOW at 0.84 before FIT2 −6.6, −6.6, −7.3, −8.8, −11.3, −14.6, −17.1, −19.2, −19.7, −21.9, −25.1, −32.6, −46.3; FIT2 −5.3, −6.4, −6.4, −5.9, −6.4, −7.1, −8.1, −13.4, −11.4, −15.3, −17.5, −23.1, −26.5.
- **The late tail 15 % shorter** (the owner, the same day, after hearing FIT2 in the plugin: "bring the ring times of the late tails down ... even and not affect the attack and early decays"; chosen by ear from renders of 10 % and 15 %). Only the long-ringing modes change, all by the same share: a ring time T becomes T × (1 − 0.15 × s), s = smoothstep((T − 2.5 s) / 3.5 s), so 6 s and longer ring 15 % shorter, under 2.5 s nothing changes (440 of 900 modes, 227 by the full 15 %). FIT2's long modes sit at 283 Hz-1.1 kHz (median 7.8 s, 82 over 10 s, 21 at the 20 s cap). Every mode starts at the same level, so the attack is untouched. BOW at 1.0 against FIT2 before it, at 0.5-1 / 1-2 / 3-5 / 8-12 / 15-19 s: 0.28-1.1 kHz −0.7 / −1.2 / −2.6 / −5.6 / −9.2 dB, 1.1-4.5 kHz −0.9 / −1.7 / −3.6 / −6.2 / −9.3 dB; above 4.5 kHz at most −0.7 dB to 2 s (those bands are some 66 dB down by 3-5 s). CENTER the same within about 1 dB; EDGE within 0.1 dB (it plays its recorded envelopes); RIM unchanged (its own modes). The long modes also reach the skip threshold sooner, so a hit costs less CPU late in its tail.
- **Loudness tables** (0.2-1.5 s), against before: BOW −3.4 dB at 0.1 to −4.8 dB at 1.0 (its ring under the tick; the late tail's change −0.5 of that); CENTER −2.7 to −3.6; BOW_SHOULDER as BOW; CENTER_SHOULDER +1.0 to +1.2 (the longer ring, without the band gains); EDGE within 0.05 dB (the bank's ring times reach an edge strike only in its 20 ms in-frame decay and after its 30 s window); RIM the same. The level trims are kept: the owner chose FIT2 at them. EDGE SWELL's edge follows the bow's table, so a swelling bow hit keeps the edge +5.75 dB over the bow as before.
- **EDGE VOICE FROM BOW's check values** (`tools/pack_bake`, `docs/TUNING.md`) move from 19, 631 and 1 of 20 to 34, 613 and 1 (35, 603 and 1 before the late tail was shortened; α compares each mode's ring time with its band's median), and the check table is set to them. The value is 0 % on this preset, so nothing is heard of it unless it is turned up.
- **Checks (in memory, no audio written):** the bake's sound fields equal the fitted scratch bake (`exc_norm`, `t60_s` exactly; the steps within 3e-16; the band and attack gains within 5e-4 dB, the tools' rounding); `tools/pack_bake` packs and checks it; the instrument test passes; `cymbalis_bench --swell --doublets 100`, every slot, 20 s: 14.0 % of one core at 48 kHz and 24.9 % at 96 kHz (before: 16.5 % and 23.4 %), 4.0× real time at 96 kHz.
- **Back to before:** `docs/BUILDS.md`, "20" THIN FLAT RIDE before FIT2" (the branch `backup/thin-flat-ride-before-fit2`).

**Merge impact of FIT2:** data, with three values of a build check. Two new files (`presets/stine/data/v10/`); in 20" THIN FLAT RIDE's bake the bank's weights and ring times (`shared.exc_norm`, `shared.t60_s` with its steps, the late tail 15 % shorter), BOW's attack gains and time, BOW_SHOULDER's and CENTER's attack gains and time (new), BOW's, BOW_SHOULDER's and CENTER's band gains (new), the records of the refit's source, the skip thresholds of the four bow-bank slots, the chain block's `ref_ms`, the loudness tables and the tuning block's `fixed_phases` and `spaced_stereo` (written by `tools/apply_tuning.py`, as on by default); `tools/pack_bake`'s check table and its copy in `docs/TUNING.md`. For Modalis: a new bake for its kit cymbal of this preset, nothing in the engine or the instrument layer.

### Things in the Stine data or engine that look wrong (ported as they are)

- **EDGE is not steady in level between its first two rows.** RMS of the first 500 ms against velocity 1.0, HIT VARIATION off: −17.4 dB at 0.142 (the V1 row), −11.2 at 0.2, −11.5 at 0.25, −11.0 at 0.3, −11.1 at 0.325 (the V2 row), then rising steadily (−8.8 at 0.4, −5.5 at 0.5, −3.1 at 0.6, 0 at 1.0). Between 0.142 and 0.325 the edge jumps to the V2 row's level by 0.2 and stays flat. V1's envelope peaks at frame 4 (band 6), V2's and V3's at frame 1 (band 6): the engine normalises a blend of two rows by the blend's own peak (`startEnvelope`), which lifts blends of rows peaking in different places, as Crash 16"'s data notes describe (there the rows were aligned to one peak).
- **The ring stepped up at the 30 s window's end**, by 15.3 dB (74.9 → 59.6 dB under the hit), where the project session measured about 7 dB (74 → 67). It stayed far under the level at 1 s. Since live-engine decision 30 (2026-12-02) it continues from what it plays there.
- **`edge_rms_correction` is at its cap in the five lowest bands** (×4, 89–224 Hz), as Crash 16"'s.
- **27 modes are below the lowest band (89 Hz)**, 25 of them excited, from 29.6 Hz.
- **EDGE stays below its SPEAR target** once capped (−2.95 dB against +19.25); at its target it would peak at 3.27 after the output gain.
- **BOW peaks at 0.280 at velocity 1.0** after the output gain (99th percentile, with its trim), above the 0.254 limit: BOW is never capped, by the rule. (0.356 with refit data version 4; 0.243 with versions 5 and 6, "Bow attack" above; since version 7, "Bow return" above, 0.273 again, as with version 3.)
- **`data/stine_build_info.json` has no `t60_refit` record** (null); the refit's numbers are in the manifest only. Its `edge_envelope_frames` and `edge_band_env_onset_s` are the builder's (586, 12.2 s), not the preset's (1500, 30 s).
- **The pk_t ramps have no effect** with the envelope on (as for the other NPZ presets), and **the calibration does not see the envelope**; the trims make up for the level.

## Rim strike (20" THIN FLAT RIDE)

Added 2026-12-05 (the owner's decisions of the day; the project session's package "Stine rim strike", data version 1). A strike on the rim itself, the stick meeting the outer edge in the plane of the cymbal: a short, sparse, hollow tock with two or three high pings and a faint ring. The project session built it from three such strikes in a playing recording of a flat ride of the same model, on this preset's own modes; its velocity response is designed, not measured, and the owner approved the scratch prototype by ear as a starting place. Only 20" THIN FLAT RIDE has it: a sixth row, RIM, note F3 (65) by default (G3, 67, until 2026-12-07), its stick box SHOULDER, fixed, as EDGE's (a dash until 2026-12-07; no stick choice) (`docs/UI_SPEC.md` sections 3 and 8), its own hit display (UI_SPEC sections 10 and 11) and its own TUNING values (`docs/TUNING.md`). Every other preset, and every other entry of this one, plays bit for bit as before.

Since 2026-12-06 the bake carries the strike's data version 5 ("Data version 5" below), version 4 at a level 0.936 dB higher. Version 4 ("Data version 4" below) is version 3's 809 modes, quieter against the bow, ringing longer, with flatter velocity rules (now numbers in the file) and its highs from 1.1 kHz up set from the recording. Version 3 ("Data version 3" below) is version 2 ("Data version 2" below, the same strike carried by 676 modes in place of 62, set per channel) with its top raised from 2.26 kHz up and 133 modes added from 9.05 kHz up. What follows up to "Data version 2" describes the strike as built from version 1.

### The data

`presets/stine/data/stine_flat_ride_rim_strike.json` (format `cymbalis-strike-1`, MD5 in `docs/BASELINE_MANIFEST.md`, "Strike data"): 62 of the bank's 900 modes, each with its index, frequency and weight at the reference velocity 0.6. 32 are main modes, ringing 0.6 × 2^(2d) s to −60 dB (d = velocity − 0.6), and 30 are ring modes with their own times, 1.45–6.0 s. Its velocity rules, in dB: the ring modes' weights + 18 d, every listed mode at or above 1131 Hz + 12 d, and the whole strike −13.291 + 8 d, on top of the BOW slot's own velocity law. Not modelled: the stick's own tick, strike-to-strike variation (which tone leads) and anything above 9 kHz; every tone is this preset's own mode, 2.4 % above the recorded cymbal's.

The prototype played it on a copy of main's BOW (position 0.5, BOW's velocity law and attack, BOW's velocity curve `vel_0.6_db` 4.437 and `vel_0.3_db` 10.458, no attack band gains), with the listed weights in place of the bank's excitation (every other mode silent) and the listed ring times in place of the bank's. Its reference figures are lone strikes at 0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0 (`refcheck.py`: peak and level within 0.2 dB, each band within 0.5 dB, HIT VARIATION off).

### The route

The handoff expected RIM to carry its own envelope data, as NOVA RIDE's BOW2 does (live-engine decision 25). Built that way from the data (weights per velocity, rows every 0.025, each band's envelope its main and ring modes together, a 6.5 s window, BOW's velocity curve as RIM's own), it loaded and played on main without an engine change, but all seven reference strikes failed:

| Velocity | Peak | Level | 0–0.3 s | 0.3–1 s | 1–3 s | 3–6 s |
|---|---|---|---|---|---|---|
| 0.2 | +0.54 | +0.37 | +2.2 | +2.8 | +7.6 | +1.8 |
| 0.5 | +0.50 | +0.48 | +2.3 | +2.8 | +7.6 | +1.8 |
| 0.8 | +0.18 | +0.71 | +2.2 | +2.8 | +7.7 | +1.8 |
| 1.0 | −0.01 | +0.89 | +2.0 | +2.7 | +7.7 | +1.8 |

(dB against the reference; the window columns give the largest band difference.) An envelope gives every mode of a band one level curve, and RIM's main modes share bands with ring modes that ring five to ten times longer. The worst case, the strongest main mode at 358.6 Hz just above a band edge, rang on its band's slow tail and added 7.6 dB to the band below between 1 and 3 s. The engine's 22 bands are fixed, so no layout of the data avoids it. Keeping the ring modes as modes of their own missed by the same amounts. The owner chose the engine change instead ("A"): live-engine decision 35, an entry's own mode weights and ring times.

### The build step (`tools/add_strike_data.py`)

`python3 tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/stine_flat_ride_rim_strike.json` writes the strike as an entry of its own at the end of `slots`, named from the data's `working_name` (RIM, articulation id `rim`):

- **A copy of BOW's entry** (`copy_of: BOW`, a label): its position 0.5, calibration, level trim (−8.83 dB), velocity law and onset gains, without BOW's tuned band gains, onset shifts and attack band gains. RIM starts with none of its own.
- **`own_modes`:** the 62 indices and, per velocity row (0.0 to 1.0 in steps of 0.1), each mode's weight and ring time. Each weight is the data's weight with its velocity rules and the strike's level folded in; BOW's velocity law stays the engine's. Each rule is linear in dB, or in log, in the velocity, so the engine's interpolation reproduces the data exactly between rows. 62 indices, 11 velocities and 2 × 682 values.
- **RIM's own starting tuning values,** `tuning.articulations.rim`: BOW's velocity curve the reference was made with (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458), so a later change to BOW's tuning doesn't reach RIM.

The tool checks the data first (its format, bake id, mode count and frequencies within 1e-3 Hz of the bake's, each listed mode, no repeats) and that nothing else in the bake changes: the bake parsed before and after is equal outside the entry and its tuning, every checksum the same. Run again, it replaces both in place. Since 2026-12-06 ("Data version 4" below) it reads the four velocity rules from the data's optional `velocity_rules` entry (`level_db_per_unit`, `ring_db_per_unit`, `top_db_per_unit`, `main_ring_octaves_per_unit`; an object of finite numbers, no other key but `note`); a file without it, or a rule it leaves out, takes the tool's own 8, 18 and 12 dB and 2 octaves, as before. Then RIM's skip threshold is measured (`tools/cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py --only RIM`): 8.765e-7, its full hit peaking 18.86 dB above its level (BOW: 6.105e-7, 15.71 dB). The level trim stays BOW's: the data's level was set against BOW at the bake's own trims.

**Sizes.** The bake grows from 1,043,787 to 1,071,593 bytes (+27,806), its packed copy in the plugin from 454,666 to 460,744 bytes (+6,078). The plugin (the Linux VST3 build, Release, with the Tuning window) grows from 12,710,720 to 12,744,472 bytes (+33,752: the packed bake, the engine's own modes, the sixth row and the rim flash).

### The engine and the chain

RIM plays through decision 35 and nothing else new. For the sizzle chain RIM counts as the edge (`chainCountsAsEdge`, by its articulation id, as `chainCountsAsBow` does for CENTER): its drive weight and its damping scale take position 0.0, whatever its own position (0.5). There is no RIM DRIVE of its own. The chain block stays in the bake. The sizzle at the defaults, 0.3–0.8 s after a lone strike (`run.sh --chain`; dB against full scale after the output gain):

| Row | 0.9 | 0.5 |
|---|---|---|
| EDGE | −43.1 | −49.8 |
| BOW | −48.3 | −54.6 |
| CENTER | −46.4 | −52.8 |
| RIM | −47.7 | −54.2 |

With the chain on, RIM's own output 0.3–0.8 s (damped) is −46.4 dB at 0.9 and −62.2 dB at 0.5; the chain's gate shuts 3.62 s and 3.00 s after the strike.

### Checks (in memory or in scratch, 2026-12-05; nothing rendered is kept)

- **The seven reference strikes** (HIT VARIATION off): 0.00 dB in peak, level and every band window at 0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0.
- **Velocity sweep** 0.20–1.00 in steps of 0.04, against the prototype's method at every step: peak and level within 0.000 dB, bands within 0.003 dB. Level steps above 1.5 dB (the prototype's own, BOW's velocity law and curve): +2.23 dB at 0.24, +1.99 at 0.28, +1.82 at 0.32, +1.69 at 0.36, +1.59 at 0.40 and +1.51 at 0.44 (peak +2.09 to +1.31). From 0.48 every step is at most 1.45 dB. Levels (RMS over the first 500 ms, after the output gain): −53.15 dBFS at 0.2, −36.74 at 0.6, −23.43 at 1.0.
- **Ring lengths:** RIM at 0.3, 0.6 and 0.9 with `ring_length` 1.7 and per-band ring lengths, fixed and with a per-band change at 1.0 s while it rings, against the prototype's method with the same settings: 0.00 dB in peak, level and every band window.
- **The other entries:** BOW, EDGE, CENTER and both shoulders, lone at 0.3, 0.6, 0.9 and 1.0, the rows in turn and EDGE then BOW, HIT VARIATION off and on: 22 of 22 cases bit for bit with main's engine and bake.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the mechanisms on). On arm64, the compiled strike keeps main's floating-point operations in the same order (decision 35).
- **Rings into the same cymbal.** RIM 0.8 or 0.5 struck 0.5 s after BOW 0.8, and BOW 0.8 0.5 s after RIM 0.8 or 0.5: the earlier strike's ring carries on in every case. Inside the two strikes it differs from the strike alone by up to +0.95 dB (BOW then RIM 0.8), +0.90 dB (RIM 0.8 then BOW) and +4.3 dB (RIM 0.5 then BOW 0.8, a strike about 26 dB louder after a quiet one), fading over the next seconds. That is the cymbal-wide LF and MF build-up (live-engine decision 6), as between any two strikes: with both depths at 0 in a scratch bake every window is 0.00 dB, and BOW 0.8 then BOW 0.8 differs by the same amounts (+0.87 to +0.10 dB).
- **Note 67 and sessions** (`CymbalisProcessor` of `main` and of this branch): 27 sessions saved on main (every preset as chosen; with the chain on, slot 0 SHOULDER and its note 77; with BOW on 67) open on the branch with the same preset, chain, sticks and notes, RIM on 67; saved again they equal main's apart from `note_RIM`. On every preset a note on BOW's note, and on BOW moved to 67, gives the same output bits as on main; on every other preset note 67 stays silent with no hit event, and with BOW on 67 only BOW plays. On 20" THIN FLAT RIDE note 67 plays RIM, with one hit event (row 5, rim); with BOW also on 67 both play, with two hit events.
- **Two rows on one note.** Today every row whose note matches plays (`NoteMap::noteOn`), each with its own hit event and row highlight; RIM does the same. No new rule.
- **The archived bake** (`resources/presets/archive/stine_flat_ride_2026-12-05.bake.json`, no RIM entry) in place of today's: the RIM row draws and plays nothing (its entry may be missing, `PresetSlot::mayBeMissing`), note 67 plays nothing, the editor opens, and `tools/cymbalis_identity` is bit for bit with main.

### Data version 2 (2026-12-06)

The owner heard the rim strike on pull request 107's build as "disjointed from bow/edge". The cause was in the data, not the code: version 1 was fitted by the project session on the sum of the two channels. About half of this preset's modes (48 %) leave the two channels with opposite sign (`pick_l`, `pick_r`) and nearly cancel in that sum, so the fit raised them until they showed in it. In stereo they were far over the level meant and inverted between left and right: a lone strike's left/right correlation was about −0.8 over its first second, and 9–10 dB of it was lost in a mono sum. And it carried each one-third-octave band on one to five tones, where BOW has 10–57 and EDGE 12–148. The project session reworked the data on that pull request's engine (its package "Stine rim rework"), and the owner chose version "D50" by ear.

**The data.** `presets/stine/data/v2/stine_flat_ride_rim_strike.json` (format `cymbalis-strike-1`, `data_version` 2, MD5 in `docs/BASELINE_MANIFEST.md`, "Strike data"): 676 of the bank's 900 modes, 343 main and 333 ring, from 185 Hz to 9.05 kHz. The same format, band balance, two decays and velocity rules as version 1. Per one-third-octave band (178 Hz to 9.05 kHz) the summed main power and the summed ring power are kept; half of each stays on version 1's own modes (its leading tones and pings), the other half is spread over all the band's modes in proportion to the edge strike's weights (`edge_npz.velw`, middle row). A mode's weight is the square root of its power per channel divided by sqrt((`pick_l`² + `pick_r`²) / 2), so its level is right in stereo. Ring modes ring at the bake's ring time (with the bow update), at most 3 s from 1 kHz up and 6 s below; main modes at the main ring time. `level.gain_db` −0.581 sets the level over the first 0.3 s equal to version 1's. Version 1's file stays as it was.

**The build step.** The same tool and order, with the new path (`docs/BUILDS.md`, "Strike data"): `python3 tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v2/stine_flat_ride_rim_strike.json` replaces RIM's entry in place: 676 indices, 11 velocities and 2 × 7,436 values. Unchanged, as checked against the bake before it: every other entry, the tuning block (RIM's starting values `vel_0.6_db` 4.437 and `vel_0.3_db` 10.458 included), the chain block (seed and `ref_ms` 0.000302972) and every other key; in RIM's entry, everything but `own_modes` and the skip threshold. RIM's skip threshold measured again: 1.001e-6, its full hit peaking 20.01 dB above its level (version 1: 8.765e-7, 18.86 dB). The chain block stays as it is: `ref_ms` is measured on BOW, which this doesn't touch (`cymbalis_trims --chain-ref` gives the same figure on the bakes before and after). The same commands with version 1's path give back the bake before version 2 byte for byte.

**Sizes.** The bake grows from 1,107,122 to 1,338,558 bytes (+231,436), its packed copy in the plugin from 465,252 to 528,526 bytes (+63,274; all nine packs 6,138,723 → 6,201,997). The plugin (the Linux VST3 build, Release, with the Tuning window) grows from 12,748,568 to 12,814,104 bytes (+65,536).

**Cost** (Linux x86, 2.3 GHz Xeon, in scratch). A RIM strike, `strike()` alone: 150–153 µs median (version 1 148 µs, BOW 144 µs); the work every strike does over the 1,431 modes and twins dominates, the 676 listed modes add a few µs. While it rings, RIM now keeps many more modes above the skip threshold: a strike on RIM every 24 ms (velocities and block splitting as `cymbalis_bench --dense`) takes a block median of 78.5 µs at 44.1 kHz / 128 (version 1 30.4 µs, the same pattern on BOW 136 µs), worst 315 µs, 10.9 % of the block (version 1 228 µs, BOW 422 µs); at 96 kHz / 64, 28.6 µs median and 235 µs worst, 35 % of the block (version 1 7.1 / 203 µs, BOW 49.1 / 280 µs). `cymbalis_bench --dense` (every slot in turn) is unchanged within noise (44.1 kHz / 128: median 117 µs, worst 702 µs; version 1 116 / 695 µs), as is `cymbalis_bench`: 5.4–7.9 % of one core at 44.1–96 kHz (version 1 5.4–8.0 %), over 12 times faster than real time.

**The sizzle chain** (`run.sh --chain`, the defaults; `ref_ms` unchanged): RIM's sizzle 0.3–0.8 s is −47.9 dB at 0.9 and −54.3 dB at 0.5 (version 1 −47.7 and −54.2), its gate shuts 3.60 s and 2.98 s after the strike (version 1 3.62 and 3.00 s), and the check passes. RIM's own output with the chain on (damped, 0.3–0.8 s) reads −35.4 dB and −51.1 dB (version 1 −46.4 and −62.2): that column is the mono mean of the two channels, where version 1 cancelled. In the power of both channels it is −34.5 and −50.2 dB (version 1 −38.4 and −55.4), the louder ring of version 2; the chain damps both versions alike (0.5–0.8 dB against the chain off).

### Checks of data version 2 (in memory or in scratch, 2026-12-06; nothing rendered is kept)

- **The seven reference strikes** (the package's `refcheck.py` and reference figures, HIT VARIATION off): with the skip threshold the tool copies from BOW (4.932e-7), the one the reference was made with, 0.00 dB in peak, level and every band window at 0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0. With RIM's own, measured again (1.001e-6): peak and level 0.000 dB, the largest band difference 0.0008 dB (at 0.2); the two renders differ by at most −98.5 dB re the peak (at 0.2; −126 dB at 1.0).
- **Stereo,** a lone strike's first second: left/right correlation +0.39 at 0.2, +0.42, +0.45, +0.47, +0.48, +0.50 and +0.52 at 1.0 (version 1: −0.77 to −0.80); the mono sum 1.60 dB under the stereo level at 0.2 down to 1.19 dB at 1.0 (version 1: 9.3–9.9 dB). BOW at 0.7 for comparison: +0.19, 2.3 dB.
- **Velocity sweep** 0.20–1.00 in steps of 0.04: level steps above 1.5 dB at 0.24 (+2.41 dB) down to 0.56 (+1.53 dB), peak +2.25 to +1.34 dB; from 0.60 every step is at most 1.5 dB. Version 1's ended at 0.44 (+2.23 to +1.51 dB): version 2 spans 32.2 dB from 0.20 to 1.00 against version 1's 29.7. Levels (RMS over the first 500 ms, after the output gain): −54.40 dBFS at 0.2, −36.28 at 0.6, −22.25 at 1.0.
- **The other entries** (BOW, EDGE, CENTER and both shoulders) against the bake before version 2: lone at 0.3, 0.6, 0.9 and 1.0 in 256- and 64-sample blocks, the rows in turn and a dense mixed pattern, HIT VARIATION off and on, and with the chain on: 97 of 97 cases bit for bit.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the mechanisms on); the sizzle chain off (`CymbalisChainOff`): 66 of 66.
- **Rings into the same cymbal.** RIM 0.8 struck 0.5 s after BOW 0.8, and BOW 0.8 0.5 s after RIM 0.5 or 0.8 (HIT VARIATION off; the strike alone rendered with the other at velocity 1e-4, so the strike phases are drawn in the same order): the earlier strike's ring carries on in every case. With the LF and MF depths at 0 in a scratch bake it is the strike alone, 0.00 dB in every window (the rest at most −103 dB re its peak). As the bake has them, it differs from the strike alone by up to +2.6 dB (BOW then RIM 0.8; RIM 0.5 then BOW 0.8) and +1.7 dB (RIM 0.8 then BOW) in the quarter second after the second strike, fading to +0.5 to +1.2 dB at 3.5–6 s: the cymbal-wide build-up (decision 6), as BOW 0.8 then BOW 0.8 (+2.1 dB) and BOW 0.5 then BOW 0.8 (+1.7 dB) show. Version 1 measured the same way: +2.7, +5.0 and +2.3 dB.
- **Tests naming version 1's figures:** none. No check in `tools/` or CI holds RIM's mode count, reference figures or skip threshold (`run.sh --chain` checks RIM's level order, its gate and the silence after it, not its figures); only these docs, `docs/BASELINE_MANIFEST.md` and `docs/BUILDS.md` named them, and now name version 2. `tools/add_strike_data.py`'s usage example still names version 1's file, which stays valid (no tool change).

**Merge impact of version 2:** data only. One new file (`presets/stine/data/v2/stine_flat_ride_rim_strike.json`), RIM's entry in 20" THIN FLAT RIDE's bake (`own_modes`: 676 modes in place of 62) and RIM's skip threshold. No engine, tool, UI, tuning or host parameter change.

### Data version 3 (2026-12-06)

The owner listened to version 2 on pull request 107's build and asked for the rim strike to excite the cymbal's higher modes along with what it does now. Version 2 had nothing above 9.05 kHz, where the bank has 133 modes with an edge strike weight up to 14.37 kHz, and its top still carried a cut made by ear on the first prototype (2026-12-04, "too much high frequency"): 4 dB off 2.26–4.53 kHz and 6 dB off above. That prototype had the stereo fault version 2 corrected, so the cut was judged on a different sound. The project session rendered three versions on that pull request's engine (its package "Stine rim top"), and the owner chose "E3" by ear.

**The data.** `presets/stine/data/v3/stine_flat_ride_rim_strike.json` (format `cymbalis-strike-1`, `data_version` 3, MD5 in `docs/BASELINE_MANIFEST.md`, "Strike data"): 809 of the bank's 900 modes, 410 main and 399 ring, from 185 Hz to 14.3 kHz. Below 2.26 kHz it is version 2, weight for weight. Every listed mode from 2.26 to 4.53 kHz is 7 dB up and from 4.53 to 9.05 kHz 9 dB up: the cut undone, then 3 dB more. Between 9.05 and 14.37 kHz 133 modes are added, main and ring in turn up the band, in proportion to the edge strike's weights (`edge_npz.velw`, middle row), ring 10 dB under main and each weight set per channel as in version 2. Their level was set by render, 10 dB under the 4.53–9.05 kHz band over the first 60 ms at velocity 0.6. Ring modes ring at the bake's ring time (about 0.5 s up there), main modes at the main ring time (0.6 s at velocity 0.6, 1.0 s at 1.0), a little longer than the cymbal's own ring there. `level.gain_db` −0.581 and the velocity rules are version 2's. The files of versions 1 and 2 stay as they were.

**The build step.** The same tool and order, with the new path (`docs/BUILDS.md`, "Strike data"): `python3 tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v3/stine_flat_ride_rim_strike.json` replaces RIM's entry in place: 809 indices, 11 velocities and 2 × 8,899 values. Unchanged, as checked against the bake before it: every other entry, the tuning block (RIM's starting values `vel_0.6_db` 4.437 and `vel_0.3_db` 10.458 included), the chain block (seed and `ref_ms` 0.000302972) and every other key; in RIM's entry, everything but `own_modes` and the skip threshold. RIM's skip threshold measured again: 1.49e-6, its full hit peaking 23.46 dB above its level (version 2: 1.001e-6, 20.01 dB). The chain block stays as it is: `ref_ms` is measured on BOW, which this doesn't touch (`cymbalis_trims --chain-ref` still gives 0.000204, as on the bakes before; the bake keeps 0.000302972, commit 3's open decision). The same commands with version 2's path give back the bake before version 3 byte for byte.

**Sizes.** The bake grows from 1,338,558 to 1,387,861 bytes (+49,303), its packed copy in the plugin from 528,526 to 542,857 bytes (+14,331; all nine packs 6,201,997 → 6,216,328). The plugin (the Linux VST3 build, Release, with the Tuning window) grows from 12,814,104 to 12,826,392 bytes (+12,288).

**Cost** (Linux x86, 2.3 GHz Xeon, in scratch). A RIM strike, `strike()` alone: 147–159 µs median over five runs (version 2 144–155 µs in the same runs), within noise. A strike on RIM every 24 ms (velocities and block splitting as `cymbalis_bench --dense`), three runs: at 44.1 kHz / 128 a block median of 87.2–87.6 µs (version 2 77.2–78.1 µs, the same pattern on BOW 132 µs), p99 288–325 µs (version 2 280–290 µs), worst 304–370 µs, 10.5–12.8 % of the block (version 2 305–314 µs, BOW 438–617 µs); at 96 kHz / 64 a median of 33.0–33.1 µs (version 2 28.3 µs, BOW 48–49 µs), worst 256–369 µs, 38–55 % of the block (version 2 233–265 µs, BOW 273–284 µs). The worst blocks are those with a strike in them and vary from run to run. `cymbalis_bench --dense` (every slot in turn) is unchanged within noise (44.1 kHz / 128: median 122 µs, worst 772 µs; version 2 124 / 785 µs), as is `cymbalis_bench`: 4.8–7.8 % of one core at 44.1–96 kHz (version 2 5.7–8.6 % in the same session), over 12 times faster than real time.

**The sizzle chain** (`run.sh --chain`, the defaults; `ref_ms` unchanged): RIM's sizzle 0.3–0.8 s is −47.9 dB at 0.9 and −54.3 dB at 0.5 and its gate shuts 3.60 s and 2.98 s after the strike, as with version 2 (−47.94 / −54.35 dB and 3.60 / 2.97 s in scratch for both versions), and the check passes. RIM's own output with the chain on (damped, 0.3–0.8 s) reads −35.2 dB and −51.0 dB (version 2 −35.4 and −51.1), in the power of both channels −34.2 and −50.2 dB (version 2 −34.5 and −50.2): the added top is in the hit, not in the ring.

### Checks of data version 3 (in memory or in scratch, 2026-12-06; nothing rendered is kept)

- **The seven reference strikes** (the package's `refcheck.py` and reference figures, HIT VARIATION off): with the skip threshold the tool copies from BOW (4.932e-7), the one the reference was made with, 0.00 dB in peak, level and every band window at 0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0. With RIM's own, measured again (1.49e-6): peak and level 0.000 dB, the largest band difference 0.0036 dB (at 0.2); the two renders differ by at most −92.9 dB re the peak (at 0.2; −122 dB at 1.0).
- **Stereo,** a lone strike's first second: left/right correlation +0.40 at 0.2, +0.43, +0.45, +0.47, +0.47, +0.48 at 0.8 and +0.47 at 1.0 (version 2: +0.39 to +0.52); the mono sum 1.55 dB under the stereo level at 0.2 and 1.32–1.46 dB from 0.35 up (version 2: 1.60 down to 1.19 dB).
- **RIM against BOW and EDGE**, lone strikes, HIT VARIATION off (peak, and the mean of both channels' power over the first 0.3 s, in dBFS): at 0.6 RIM −19.3 / −35.9, BOW −19.7 / −34.1, EDGE −20.9 / −35.9; at 0.8 RIM −12.4 / −28.4, BOW −16.9 / −31.2, EDGE −17.7 / −32.8; at 1.0 RIM −5.9 / −21.1, BOW −14.7 / −28.9, EDGE −15.1 / −30.0. At 1.0 RIM peaks 8.8 dB above BOW (version 2: 4.9 dB) and is level with it at 0.6, as the project session's study found. Nothing changed for it: RIM's level and velocity offsets are TUNING values, the owner's to set.
- **Velocity sweep** 0.20–1.00 in steps of 0.04: level steps above 1.5 dB from 0.24 (+2.50 dB) to 0.72 (+1.51 dB); from 0.76 every step is at most 1.5 dB (+1.46 to +1.50). Peak steps above 1.5 dB from 0.24 (+2.23) to 0.52 (+1.50). Version 2's level steps ended at 0.56 (+2.41 to +1.53 dB). Version 3 spans 33.9 dB from 0.20 to 1.00 against version 2's 32.2. Levels (RMS over the first 500 ms, after the output gain): −53.66 dBFS at 0.2, −34.69 at 0.6, −19.78 at 1.0 (version 2 −54.40, −36.28, −22.25).
- **The other entries** (BOW, EDGE, CENTER and both shoulders) against the bake before version 3: lone at 0.3, 0.6, 0.9 and 1.0 in 256- and 64-sample blocks, the rows in turn and a dense mixed pattern, HIT VARIATION off and on, and with the chain on: 97 of 97 cases bit for bit.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the mechanisms on).
- **Rings into the same cymbal,** measured as for version 2. The earlier strike's ring carries on in every case, and before the second strike it is the strike alone bit for bit. With the LF and MF depths at 0 it is the strike alone, 0.00 dB in every window (the rest at most −103 dB re its peak). As the bake has them, in the quarter second after the second strike: BOW 0.8 then RIM 0.8 +3.0 dB (version 2 +2.6), RIM 0.5 then BOW 0.8 +2.6 dB (+2.6), RIM 0.8 then BOW 0.8 +1.7 dB (+1.7), fading to +0.5 to +1.2 dB at 3.5–6 s. BOW then BOW gives +2.0 dB (0.8, 0.8) and +1.7 dB (0.5, 0.8). That is the cymbal-wide build-up (decision 6), larger after a louder second strike: RIM at 0.8 now peaks 4.5 dB above BOW at 0.8.
- **Tests naming version 2's figures:** none in `tools/` or CI, as for version 2. These docs, `docs/BASELINE_MANIFEST.md` and `docs/BUILDS.md` now name version 3.

**Merge impact of version 3:** data only. One new file (`presets/stine/data/v3/stine_flat_ride_rim_strike.json`), RIM's entry in 20" THIN FLAT RIDE's bake (`own_modes`: 809 modes in place of 676) and RIM's skip threshold. No engine, tool, UI, tuning or host parameter change.

### Data version 4 (2026-12-06)

The owner listened to pull request 107's build at `ba8785c` (version 3, refit data version 4) and found the rim strike "way too loud overall, not ringing enough, and the attack is a bit much", and, against the recording, lacking the high tones the centre has. Version 3's level against BOW's at the same velocity climbed 17.6 dB from 0.2 to 1.0 (10.1 dB under BOW at 0.2, 7.7 dB over it at 1.0), because its velocity rules were designed on top of the BOW slot's own law, and in dense full-velocity playing it went 2.2 dB over full scale (the capture fit's checks). The project session's package "Stine attack rim centre" (its version 2, which replaced "Stine attack rim" before that was applied) rendered versions on that engine, and the owner chose "R1" for the level, ring and velocity rules and "RH1" for the highs by ear.

**The data.** `presets/stine/data/v4/stine_flat_ride_rim_strike.json` (format `cymbalis-strike-1`, `data_version` 4, MD5 in `docs/BASELINE_MANIFEST.md`, "Strike data"): version 3's 809 modes (410 main, 399 ring), their roles and the ring modes' ring times, with:

- **flatter velocity rules,** in a new optional entry `velocity_rules`: the strike's level 0 dB per unit of velocity above 0.6 (was 8), the ring modes 9 dB (was 18), every listed mode from 1131 Hz up 6 dB (was 12), the main ring time 2 octaves (as before);
- **more ring:** every ring mode 6 dB up, and the main ring time at 0.6 0.8 s (was 0.6 s);
- **a softer attack:** every main mode from 2.26 kHz up 3 dB down;
- **its highs from the recording:** per one-third-octave band from 1131 Hz to 11.4 kHz, half the gain that brings the band to the level the recording's three rim strikes have there against 283–566 Hz (0–60 ms after the strike for the band's main modes, 60–300 ms for its ring modes; found by render in damped passes, −10 to +20 dB), and inside each band half the main modes' power re-spread in the pattern of the centre's weights (`exc_norm` × `bell_weight` of the bake with refit data version 4, per channel). Below 1131 Hz the main modes' weights are version 3's, the ring modes' 6 dB up; from 1131 Hz up the main modes' move by −9.1 to +25.5 dB (median −2.3) and the ring modes' by +8.3 to +16.3 dB (median +8.9) against version 3's;
- **`level.gain_db` −8.112** (was −0.581): the strike 6.0 dB under BOW (as BOW was at `ba8785c`, before refit data version 5) over its first 0.3 s at velocity 0.6, then held through the change to its highs (the mean of 0.35, 0.6 and 0.8).

The files of versions 1 to 3 stay as they were.

**The tool.** `tools/add_strike_data.py` had the four rules as constants. It now takes them from `velocity_rules` (checked: an object, each rule a finite number, no other key but `note`; anything else refused), each defaulting to its old constant, and says which it used. No engine change: the bake stores the strike as weights and ring times per velocity row, as before. Every older data file gives the same bake as before the change, byte for byte (versions 1, 2 and 3 through the tool before and after it, on the same bake).

**The build step.** The same order, with the new path (`docs/BUILDS.md`, "Strike data"): `python3 tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v4/stine_flat_ride_rim_strike.json` replaces RIM's entry in place: 809 indices, 11 velocities and 2 × 8,899 values (every weight and the 4,510 main ring times change). Its skip threshold is BOW's until measured: then 4.29e-7, its full hit peaking 12.65 dB above its level (version 3: 1.49e-6, 23.46 dB). Unchanged, as checked against the bake before it: every other entry, `tuning.articulations.rim` (`vel_0.6_db` 4.437 and `vel_0.3_db` 10.458, its starting values), the chain block (last, `ref_ms` 0.000302972), the doublets block, the trims and every other key. The bake is then `765b7e0eabf936330c7a95c698a63bef`. The same commands with version 3's path give back the bake before version 4 byte for byte (`7065ec5de68da089b21487ef9ac7177a`).

**Sizes.** The bake grows from 1,409,659 to 1,409,813 bytes (+154); its packed copy in the plugin shrinks from 543,955 to 536,511 bytes (−7,444).

### Checks of data version 4 (in memory or in scratch, 2026-12-06; nothing rendered is kept)

The project session's reference covers the three changes of that package together (the rim strike here, then refit data versions 5 and 6, "Bow attack" and "Centre highs" under "Stine Flat Ride"); the figures below are measured with all three in unless said. RIM's own sound depends on none of the other two: each of them leaves RIM bit for bit.

- **The seven reference strikes** (the package's `refcheck.py` and reference figures; 0.2, 0.35, 0.5, 0.6, 0.65, 0.8 and 1.0, HIT VARIATION off): with the skip threshold the tool copies from BOW (6.11e-7), the one the reference was made with, 0.00 dB in peak, level and every band window. With RIM's own, measured again (4.29e-7): peak and level 0.0000 dB, the largest band difference 0.0003 dB (at 0.2); the two renders differ by at most −104.9 dB re the peak (at 0.2).
- **RIM against BOW** (lone strikes, HIT VARIATION off, power of both channels; level over the first 0.3 s / peak): −7.75 / −5.02 dB at 0.2, −6.68 / −4.48 at 0.35, −5.43 / −3.80 at 0.5 and −0.67 / −1.00 at 1.0, the study's figures (−7.7, −6.7, −5.4 and −0.7; −5.0, −4.5, −3.8 and −1.0). With version 3 and the bow before: −10.10 / −7.66, −7.36 / −5.91, −4.28 / −3.43 and +7.67 / +6.50.
- **Against version 3** (peak / level over the first 0.3 s / level 1–2 s, dB): −0.09 / +0.89 / +5.28 at 0.2, −1.43 / −0.76 / +2.74 at 0.35, −3.32 / −2.58 / +0.19 at 0.5, −4.60 / −3.87 / −1.51 at 0.6, −7.44 / −6.67 / −4.91 at 0.8, −10.45 / −9.74 / −8.32 at 1.0.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, 3 s of ring, the worst of 16 phase sequences, with the twin lanes): RIM −6.9 dBFS, median −9.0 (version 3: +2.2, median +0.7). One hit's peak with its trim (99th percentile of 1024, after the output gain): 0.252 (0.836).
- **Stereo,** a lone strike's first second: left/right correlation +0.50 at 0.2, +0.49, +0.49, +0.48, +0.48, +0.47 at 0.8 and +0.45 at 1.0 (the study: +0.45 to +0.50); the mono sum 1.25–1.40 dB under the stereo level.
- **Velocity sweep** 0.20–1.00 in steps of 0.04 (peak / level steps above 1.5 dB): 0.24 +1.95 / +2.05, 0.28 +1.68 / +1.80 and 0.32 +1.49 / +1.61, none after (version 3: level steps above 1.5 dB from 0.24, +2.50, to 0.72, +1.51). From 0.20 to 1.00 the level spans 23.0 dB (version 3: 33.9). Levels over the first 0.5 s −52.26 / −38.25 / −29.31 dBFS at 0.2 / 0.6 / 1.0 (version 3 −53.66 / −34.69 / −19.78).
- **The sizzle chain** (`cymbalis_identity --chain`'s measurement, `ref_ms` unchanged): RIM's sizzle 0.3–0.8 s −43.95 / −50.38 dB at 0.9 / 0.5 and its gate shut 3.60 / 2.97 s after the strike, as with version 3 (−43.97 / −50.37 dB, 3.60 / 2.97 s); the damped cymbal under it −41.74 / −50.77 dB (version 3: −35.19 / −51.02). `run.sh --chain` passes.
- **The other entries** (BOW, EDGE, CENTER and both shoulders) against the bake before: lone at 0.3, 0.6, 0.9 and 1.0, HIT VARIATION off in 256-sample blocks and on in 64-sample blocks, bit for bit.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the mechanisms on).
- **Cost** (Linux x86, 2.3 GHz Xeon, in scratch, with all three changes; RIM's strike carries version 3's 809 modes): `cymbalis_bench` 4.9–8.2 % of one core at 44.1–96 kHz over three runs (before 5.0–8.5 %), over 12 times faster than real time. `cymbalis_bench --dense` at 44.1 kHz / 128, both orders: a block median of 117 and 123 µs (before 118 and 118), the worst block 686 and 855 µs (before 680 and 645), within the run-to-run spread (the warm-up favours whichever bake runs second).
- **Tests naming version 3's figures:** none in `tools/` or CI. These docs, `docs/BASELINE_MANIFEST.md` and `docs/BUILDS.md` now name version 4.

**Reported, not changed:** RIM's sizzle keeps its level while the strike under it is quieter: at 0.9 it sits 2.2 dB under RIM's damped sound (version 3: 8.8 dB). The chain's level follows the velocity and the swing, not the strike's level (decision 34); nothing changed for it.

**Merge impact of version 4:** a tool change (`tools/add_strike_data.py` reads the optional `velocity_rules`; older files give the same bake byte for byte), one new file (`presets/stine/data/v4/stine_flat_ride_rim_strike.json`), RIM's entry in 20" THIN FLAT RIDE's bake (`own_modes`: new weights and main ring times) and RIM's skip threshold. No engine, UI, tuning or host parameter change.

### Data version 5 (2026-12-06)

The project session's package "Stine bow tones" (its version 1), with refit data version 8 ("Bow tones" under "Stine Flat Ride"; a commit of its own, before this one). The owner set version 4's level against the bow as it was then (RIM minus BOW over the first 0.3 s −7.7, −6.7, −5.4 and −0.7 dB at velocity 0.2, 0.35, 0.5 and 1.0, "Checks of data version 4" below). Refit data version 7's bow, about 1 dB louder over its first 0.3 s, had brought that to −8.7, −7.8, −6.6 and −1.9 dB ("Bow return"); version 5 puts the rim's level back against version 8's bow. The rim strike's modes were fitted to the recording's rim strikes, not to the bow, so they stay.

**The data.** `presets/stine/data/v5/stine_flat_ride_rim_strike.json` (format `cymbalis-strike-1`, `data_version` 5, MD5 in `docs/BASELINE_MANIFEST.md`, "Strike data"): version 4 with `level.gain_db` 0.936 dB higher (−8.112 → −7.176) and its own `data_version`, `date`, `what` and `supersedes` entries. The modes, roles, weights, ring times and velocity rules are version 4's (checked against version 4's file, key by key). The files of versions 1 to 4 stay as they were.

**The build step.** The same order, with the new path (`docs/BUILDS.md`, "Strike data"): `tools/add_strike_data.py` replaces RIM's entry in place; every one of its 8,899 weights is 0.936 dB higher (all alike within 1e-14 dB), its indices, velocities and ring times as before. Its skip threshold is BOW's until measured (4.734e-7, the value refit data version 8 left BOW): then 4.778e-7, its full hit peaking 13.58 dB above its level (version 4: 4.29e-7, 12.65 dB). Unchanged, as checked against the bake before it: every other entry, `tuning.articulations.rim`, the chain block (last, `ref_ms` 0.000302972), the doublets block, the trims and every other key. The bake is then `0b333f8ba57c67ff25d25e3560095b2c`. Built in the documented order from the bake before refit data version 8, it is the same bake byte for byte; the same commands with version 4's path on it give back the bake before version 5 byte for byte (`c09a001e2c81a03e38e05dc9fe360e1d`).

**Sizes.** The bake goes from 1,597,416 to 1,597,103 bytes, its packed copy in the plugin from 544,007 to 543,994 bytes. The plugin (the Linux VST3 build, Release, with the Tuning window), with refit data version 8 and this, is 12,830,488 bytes, as before both.

### Checks of data version 5 (in memory or in scratch, 2026-12-06; nothing rendered is kept)

The project session's reference covers refit data version 8 and this together; the figures below are measured with both in unless said.

- **The package's reference strikes** (its `refcheck.py`: BOW 0.2, 0.35, 0.5, 0.7, 0.85 and 1, CENTER 0.3, 0.7 and 1, RIM 0.2, 0.35, 0.5, 0.6, 0.8 and 1, BOW_SHOULDER 0.7 and CENTER_SHOULDER 0.7; HIT VARIATION off): with the skip thresholds the reference was made with (the branch's, RIM's 4.29e-7 among them), 0.0000 dB in peak, level and every band window, all 17. With the thresholds measured again: peak and level 0.0000 dB, the largest band difference 0.0001 dB (RIM 0.2).
- **Against the bake before** (lone strikes, HIT VARIATION off; peak and level over 0–0.3, 0.3–1, 1–2, 2–4 and 4–6 s): RIM +0.94 dB in every figure at 0.2, 0.35, 0.5, 0.6, 0.8 and 1.0, the study's +0.9.
- **RIM against BOW** (RIM minus BOW at the same velocity, level over the first 0.3 s / peak, dB): 0.2 −7.60 / −5.22, 0.35 −6.64 / −4.58, 0.5 −5.46 / −3.85, 1.0 −0.80 / −0.79: the study's figures (−7.6, −6.6, −5.5 and −0.8; −5.2, −4.6, −3.8 and −0.8). With refit data version 7 and strike data version 4: −8.72 / −6.07, −7.76 / −5.43, −6.58 / −4.69 and −1.93 / −1.62; with version 8 and strike data version 4: −8.54 / −6.15, −7.58 / −5.52, −6.39 / −4.78 and −1.73 / −1.72.
- **Headroom** (`docs/BUILDS.md`, "Refit data": 40 hits 0.25 s apart at velocity 1.0, 3 s of ring, HIT VARIATION as baked, the worst of 16 phase sequences and their median, with the twin lanes): RIM −7.0 (median −9.2) → −6.1 (−8.2) dBFS; in that test it was +2.2 dBFS with data version 3 and −6.9 with version 4 ("Checks of data version 4" below). With the study's pattern (48 hits 0.125 s apart): −5.2 (−7.1) → −4.3 (−6.1); the study has −6.8 → −5.9, the same change. Every other entry as with refit data version 8 alone, to 0.1 dB: BOW −8.4, CENTER and CENTER_SHOULDER −10.8, EDGE −5.0, BOW_SHOULDER −7.4 dBFS (with the study's pattern −6.2, −8.1, −3.9 and −5.2; the study's BOW −7.7, CENTER and CENTER_SHOULDER −9.6, BOW_SHOULDER −6.6). All below full scale.
- **Stereo,** a lone strike's first second: left/right correlation +0.50 at 0.2, +0.49 at 0.5, +0.48 at 0.6 and +0.45 at 1.0, as with version 4 (the study: +0.48; expected +0.45 to +0.50).
- **The sizzle chain** (sizzle alone 0.3–0.8 s at 0.9 / 0.5, dB re full scale; gate shut after the strike; `ref_ms` unchanged): RIM's sizzle −47.94 / −54.35 dB and its gate 3.60 / 2.97 s, unchanged; the damped cymbal under it −40.75 / −49.87 → −39.82 / −48.94 dB. Every other entry unchanged. `run.sh --chain` passes; `cymbalis_trims --chain-ref` measures 0.000204, as before.
- **The other entries** (BOW, EDGE, CENTER and both shoulders) against the bake before: lone at 0.3, 0.6 and 1.0 (and BOW at 0.2 to 1.0, EDGE at 0.15 to 1.0, CENTER and CENTER_SHOULDER at 0.3 to 1.0), HIT VARIATION off in 256-sample blocks and on in 64-sample blocks, bit for bit; CENTER and CENTER_SHOULDER also over 16 draws of HIT VARIATION at 0.3, 0.7 and 1.0.
- **Every other preset** bit for bit (`tools/cymbalis_identity/run.sh` against `main`, 44.1 and 96 kHz, 128 and 64 blocks, the default tuning and the mechanisms on).
- **CPU:** no change (the same runs as for refit data version 8: the bake with both data files among the four, blocks with a strike median 529 and 553 µs in the two orders, the others 520–540 µs). `cymbalis_bench` with both: 4.5–8.8 % of one core at 44.1–96 kHz, at least 11 times faster than real time.

**Reported, not changed:** RIM's sizzle keeps its level while the strike under it is 0.9 dB louder: the chain's level follows the velocity and the swing, not the strike's level (decision 34), and since refit data version 7 the swing's modes are none of RIM's ("Bow return", "Reported, not changed").

**Merge impact of version 5:** data only. One new file (`presets/stine/data/v5/stine_flat_ride_rim_strike.json`), RIM's entry in 20" THIN FLAT RIDE's bake (`own_modes`: its weights and source record) and RIM's skip threshold. It reverts on its own: the bake is then `c09a001e2c81a03e38e05dc9fe360e1d`. No engine, tool, UI, tuning or host parameter change.

### Merge impact

- **Engine and loader:** live-engine decision 35 (an entry's own mode weights and ring times). The kit's engine and loader must carry it.
- **Bake:** one more entry on 20" THIN FLAT RIDE, with its `own_modes` block, its tuning entry and its skip threshold; `tools/add_strike_data.py` runs in the bake pipeline after the doublets block, then RIM's skip threshold, then the chain block (`docs/BUILDS.md`).
- **Chain:** RIM counts as the edge (`chainCountsAsEdge`).
- **MIDI and UI:** a sixth row on one preset, with its own note (default 65, F3, since 2026-12-07; 67 until then) and its stick box SHOULDER, fixed, as EDGE's (`StickDisplay::shoulder` in the preset table; a dash until 2026-12-07). The kit's MIDI map and row layout must carry a per-preset row count, and its MIDI map 65 as RIM's default.
- **Saved state:** RIM's note key, `note_RIM` (absent: 65; 67 until 2026-12-07, and a session that stored 67 keeps it), and `rim`'s tuning values in tuning files. RIM saves no stick.
- **Hit display:** a rim zone (its arc flash, wobble and flex), carried by the kit's wireframe renderer.
- **Host parameters:** none.

## Hi-hat

Added 2026-11-20 (Kris approved the sound by ear on 2026-11-20, from prototype renders made in the project session). HI-HAT is a pair of 14" hats, built from Kris's SPEAR captures (`docs/BASELINE_MANIFEST.md`, HI-HAT). It is not a V19 preset: the Python engine cannot load it. Its strike model is the approved reference, `docs/hihat_reference.py` (documentation only, not run in CI), and the plugin follows its knots, rules and constants. Strikes are not bit-identical to the reference, but the per-strike envelopes and mode weights agree with it to within float rounding (below). This is part 1, the sound and the playing. The editor's hi-hat UI (the wireframe, the pedal drawing and a PEDAL CC selector) is part 2.

### The model

- **Knots** (`presets/hihat/HiHat_A60.json`): ten captures, each a band envelope (the plugin's 22 one-third-octave bands, 10 ms frames) and each mode's weight within its band (683 modes, unit norm per band):
  - closed TIP and closed EDGE, each at velocities 0.3, 0.6 and 1.0 (V1–V3);
  - EDGE opened in four steps: openness 0.25, 0.5, 0.75 and 1.0 (V4–V7), at velocities 0.6, 0.6, 1.0 and 1.0 (matched by attack level to the closed edge);
  - since 2026-11-26, three foot splash captures (SplashV1–V3, `presets/hihat/data/hihat_splash.json`), openness 1.0, at velocities 0.72, 0.76 and 0.85 ("The foot splash" below).
- **A strike** at openness o and velocity v, for articulation TIP, EDGE or FOOT (`HiHat.envelope`):
  - its band envelopes are interpolated in log amplitude between the two knots around o (openness 0 is the closed knot), every knot padded to the longer of the two with 1e-9;
  - closed: between the two closed knots around v (0.3 / 0.6 / 1.0) in log amplitude; outside 0.3–1.0 the nearest knot, moved by the closed level law (each knot's level per band over the first 100 ms after its peak, linear in v between the knots and extrapolated with the nearest two outside);
  - an open knot is moved from its own velocity to v by the closed EDGE's level change per band;
  - TIP at an opening (there is no open tip capture): the EDGE's envelope there, with that open knot's own mode weights, times the closed TIP/EDGE level difference at v smoothed to its straight-line fit over the 22 bands (least squares on the band index); TIP OPEN LEVEL (a Tuning window value, the bake's 60 %) takes value × the knot's openness of that difference off at each open knot (the open modes and the smoothing since 2026-11-21, below);
  - FOOT: the closed EDGE's own envelopes (SPEAR's rise), at its velocity, whatever the openness;
  - SPLASH (since 2026-11-26): the splash knot nearest v, its own envelopes (SPEAR's rise) and weights, moved from the knot's velocity to v by the closed EDGE's level change per band, whatever the openness ("The foot splash" below);
  - each mode's amplitude is its weight × its band's envelope, each weight the two knots' blended in energy with the envelope's share a of the upper knot, w_k = sqrt((1 − a) w_lo,k² + a w_hi,k²) (since 2026-12-03, "The pedal jump" below; at a knot its own weights; between closed and the 0.25 knot the closed side's are the closed knots' at v, interpolated in v), linear between the 10 ms frames, for the envelope's whole length (up to 7 s). No in-frame decay, no 20 ms frame restart. One frame after the last, the strike has faded to 0 (a 10 ms fade) and ends;
  - a random start phase per mode per strike, from the strike-phase sequence, as on every preset.
- **The open modes** (Kris, 2026-11-21, by ear from the project session's plugin-engine renders, "version C"). With the hats mostly or fully open (CC about 100–127), TIP and EDGE sounded phasey, almost higher in pitch, worst on TIP. Three causes, each changed (TIP and EDGE with o > 0; closed hits and FOOT unchanged): (1) an open TIP knot took the open EDGE's envelope with the closed TIP's mode weights, the clamped hats' partials, which die within a fraction of a second on a closed hit but rang for seconds on an open one (in bands 0–8 and 9–14 the closed TIP's weights have a cosine similarity of only 0.29 and 0.52 with the fully open knot's): it now takes the open knot's own weights, as EDGE does; (2) the tip/edge level difference, from the closed captures' first 100 ms, jumps by up to 13 dB between neighbouring bands (at velocity 0.6, −23 dB at 141 Hz and +7 dB at 283 Hz), which over a long open ring sounded like a comb filter: it is now its straight-line fit, d̂_b = c0 + k b; (3) between two knots the blend of both knots' weights rang two slightly different sets of partials at once (the 0.75 and 1.0 knots' weights have a similarity of 0.29 in bands 0–8 and 0.66 in bands 9–14), and was not unit norm per band (those bands up to about 2 dB low): the nearer knot's weights alone then (since 2026-12-03, the two knots' weights blended in energy: "The pedal jump" below). The engine does it in `hiHatEnvelope` (`openKnot`, `closed` with separate envelope and weight shares).
- **The open-hat options** (Tuning window values, all off by default; Kris, 2026-11-21; `docs/TUNING.md`, "14" HI HATS: the open-hat options"). FREE RING: the 1.0 knot plays as a single free cymbal, its weights from `presets/hihat/data/hihat_weights_free.json` (from Kris's data branch `presets-hihat-free`, commit d6c1683) and its stick envelope smoothed in the bake (`HiHat.free_envelope`; the knot's `stick_free` and `weights_free` in the bake, both versions baked, so it acts from the next strike); the fully open capture still has the bottom cymbal in it (its level pulses at about 1 and 4 Hz; about 7,200 short SPEAR tracks in 1.5 s against about 1,700 for a closed hit; only about 240 of its modes come from partials lasting 0.4 s or more). TIP MODES: an open TIP knot's weights times, per mode, (w_tip + 0.001) / (w_edge + 0.001) of the closed TIP's and EDGE's weights at v, clamped to ±value dB, each band back to the knot's norm (`hiHatEnvelope`, `closedWeights`). MAX OPEN: `setPedal` scales the pedal's openness, o = CC / 127 × value, so every openness rule and the drawing follow it (`pedal_openness` in the reference).
- **The pedal jump** (2026-12-03; heard by ear: past about CC 100 every articulation jumped up in pitch, abruptly). Between two knots the mode weights were the nearer knot's alone, switching at a = 0.5 (CC 16, 48, 80 and 112 with MAX OPEN 100 %), and the BELL and BELL_SHOULDER rows switched with them: one CC changed the spectrum by up to 2.8 dB on TIP and EDGE at 0.8 (BELL 7.7 dB), against 0.1–0.5 dB between most neighbouring CCs ("Checked" below). Every knot weights all 683 modes (the same frequencies, every weight positive); the knots differ in where they put their energy (each knot's energy pattern correlates at 0.15–0.35 with its neighbour's), so a blend is one set of tones with an in-between emphasis. Each mode's weight is now the two knots' blended in energy with the envelope's share a, w_k = sqrt((1 − a) w_lo,k² + a w_hi,k²): each band's weight energy goes linearly from one knot's to the other's, where an amplitude blend of two weakly correlated patterns dips by about 3 dB halfway (and the one before the open modes fix, item (3) above, was up to about 2 dB low per band). It applies wherever the weights come from a knot: the closed side (the closed knots' weights at v) against the 0.25 knot, the open knots, FREE RING (the 1.0 knot's free weights) and TIP MODES (each knot's own modified weights, then blended). The BELL and BELL_SHOULDER rows are blended with the same share ("The bell (inferred)" below). At a knot (a = 1) and closed (o = 0) a strike is bit for bit as before. The engine does it in `hiHatEnvelope` (`openKnot` copies a knot's weights into a buffer; `hhWeightLo_`, `hhWeightHi_` and `hhWeightShare_` give `strikeHiHat` the bell rows); per strike, one square root per mode and two copies of the weights, nothing allocated.
- **Stick firing.** SPEAR shows every strike rising over 20–40 ms (its analysis window), which sounds like the pedal closing the hats, not a stick. For TIP and EDGE each band's rise is replaced by its decay after the peak, extended back to t = 0, at most +9 dB above the captured peak (`_impulsive`: the peak within the first 5 frames, the slope over the 3 frames after it). FOOT keeps SPEAR's rise.
- **Velocity** is the engine's velocity: after Velocity Sensitivity, with HIT VARIATION's velocity spread; the articulation's velocity curve (`vel_0.6_db`, `vel_0.3_db`) is a level on top, as on every preset. Positions and the position spread do not apply.

### The pedal

- **Pedal CC:** a MIDI CC, default CC 4 (a foot controller; CC 1, the mod wheel, until 2026-12-22, when the CHOKE took CC 1: live-engine decision 46), settable to 1–127 per plugin instance (`CymbalisProcessor::setPedalCc`; saved in the session as `pedalCc`; not a host parameter; set in the editor's PEDAL box, part 2). It is read on every MIDI channel (since 2026-11-21; until then only on the instance's MIDI channel, which dropped a keyboard's mod wheel on channel 1 when the pads were on 16), at its sample; the notes are still read on the MIDI channel only: the processor renders up to it and the instrument hands the engine the opening its PEDAL lane gives (`FastEngine::setPedal`): since 2026-12-28 CC 127 is closed and 0 open, (127 − value) / 127 with the lane standard, as hi-hat controller pedals and trigger modules send it (the owner, with a Roland FD-9 on a ddrum DDTi: the hats moved the wrong way); value / 127 until then. The hats start closed before any CC. A new cymbal (a preset switch) takes the pedal where it is. Before any CC the hats are closed (o = 0).
- **Openness:** smoothed with a 10 ms one-pole. The engine keeps it as segments (from each CC, an exponential towards its value), so the openness at any time is exact: a strike takes it at its note-on.
- **The choke.** While the pedal is more closed than at a ringing strike, that strike is damped further, per band, at the extra rate `max(rate(o_now), CHOKE_RATE × (o_strike − o_now) / o_strike) − rate(o_strike)`, never negative (`HiHat.choke_rate`). CHOKE_RATE = ln(1000) / 0.3 s (every band at least a 0.3 s T60 fully closed); rate(o) is interpolated in log between the measured band decay rates of the closed EDGE V3 and the four open knots, each band at least RING FLOOR × the median of the 22 at o (since the ring tails fix, below; RING FLOOR is a Tuning window value, the bake's 100 %: closed 7.3 per second, a 0.95 s T60; 0.25 and 0.5 open about 3.1, 0.75 open 1.5, fully open 1.7). The floor applies wherever a TIP or EDGE strike's rate is used (its ring-on past its captured envelope, the opening's target, the choke's target and reference), with RING FLOOR as it was at the strike's note-on (`hhRingFloor`); FOOT's choke keeps the raw rates (`hiHatRate`, `hiHatRateMedian`). Once a strike has opened up, its choke measures from the highest opening instead of o_strike (Opening, below). The engine applies it to the strike's band envelopes at every control point (about 2.9 ms), exactly as a piecewise exponential from the openness at each control point. Opening the pedal again stops the damping; it never brings level back.
- **Opening** (approved by Kris on 2026-11-21, prototype renders version B; `HiHat.level_step`): the pedal moves a ringing TIP or EDGE strike's decay both ways. Per strike and band the level L (natural log of amplitude) steps at every control point by `level_step(s_env, o_strike, o_now, dt, t_since_strike, opened, o_ref, at_floor)`, s_env being its envelope's own log step over the block as the strike reads it. A strike that has not opened up follows its envelope: closing, the choke above; otherwise s_env. Opening (o_now > o_strike + OPEN_EPS, OPEN_EPS = 0.004, half a CC step; from OPEN_AFTER = 30 ms after the strike) opens it up, for the rest of its life, and raises o_ref, the highest openness the pedal has opened it to (from o_strike), to o_now. From then on its level is a state of its own, stepped on every control block whatever the pedal does, from the envelope's step clamped, s_c = s_env clipped to ±STEP_MAX × dt (STEP_MAX = 50 per second); where either end of the step has the envelope at its floor, under FLOOR = 1e-6 of the strike's peak (−120 dB) or 0, s_c = −rate(o_strike) dt, as past the end of its captured envelope. Closing, from the highest opening (o_now < o_ref − OPEN_EPS; opening back up while still under it too, with the smaller extra rate): slope = (1 − w_ref) s_c − w_ref rate(o_ref) dt − extra dt, w_ref = min(1, (o_ref − o_strike) / OPEN_BLEND), extra = max(max(rate(o_now), CHOKE_RATE × (o_ref − o_now) / o_ref) − rate(o_ref), 0); opening, w = min(1, (o_now − o_strike) / OPEN_BLEND), OPEN_BLEND = 0.1, slope = (1 − w) s_c + w (−rate(o_now) dt), never above max(s_c, 0), so opening never makes a band louder (a captured bloom still shows) and a strike opened fully decays at rate(o_now) from the level it had; otherwise s_c. Past the end of its captured envelope a strike decays at rate(o_strike) (s_env = −rate(o_strike) dt), so a hit opened after it was struck rings on at the opening's rate instead of stopping when its closed data ends; it ends when every band is 120 dB under the strike's peak, or at 8 s at most with the 10 ms end fade. The engine carries this as the gain on the strike's envelope (`hhGain`), which may now also rise above 1 to cancel the envelope's own decay, bounded so that no band goes above its envelope's peak (`hiHatPedalStep`, the control loop, `hiHatEnvelopeAt`). Once the strike has opened up (`hhOpened`, set on its first opening block) the gain takes g1 = g0 · exp(slope − s) with s the envelope's raw step on every block, so v1 · g1 = v0 · g0 · exp(slope): the envelope's dropouts cannot move the level. Each strike keeps o_ref and the band rates there (`hhOpenRef`, `hhRateRef`).
- **The pedal bursts fix** (approved by Kris on 2026-11-21; the opened state, OPEN_EPS and STEP_MAX above). With fast pedal movement Kris heard a "phase swooshing or sucking" sound. SPEAR's partials stop and restart, so a knot's band envelope falls to its floor (ln 1e-9) for a few frames and comes back: one-frame drops of more than 26 dB occur 176 times in `edge_open_100`, 137 in `edge_open_75` and 44–71 times in each closed knot. Before the fix, the opening rule was applied as a gain only on blocks where the pedal was opening: during a dropout the envelope's step is about −20 in one block, so the gain rose by about w × 20, and when the pedal step changed before the envelope came back (w changed, or the pedal went still or closed) the gain was never brought back down. The band then came back up to e^20 too loud, held at its peak by the peak cap: a burst until the envelope dipped again. The smoothed pedal settling towards its target also put strikes struck with a held pedal into the opening branch (o 1e-5 above o_strike); OPEN_EPS keeps them out. The openness of a new strike is still taken at its note-on. FOOT is unchanged: only the choke applies to it, and it ends with its captured envelope (the prompt's "FOOT is unchanged"; it is the pedal closing the hats).
- **The ring tails fix** (approved by Kris on 2026-11-21; the floor rule, o_ref and the rate floor above). Kris heard the lowest band ring on for seconds after a hit (in his recording the low tail hangs on after 1.6 s), and in quick playing with the pedal opening and closing, a frequency still ringing with the hats fully closed and nothing playing (on TIP). Three causes. (1) Past the point where a band's partials stop, the captured envelope is flat at its floor (ln 1e-9), a step of 0; an opened strike followed that step, so it held its level until the 8 s limit (a TIP at velocity 0.7 struck closed, opened to 0.9 and closed again: 0.7–18 kHz held at about −30 dB re its peak from 1.3 s to about 4.5 s, with the hats closed). (2) A strike struck closed was never choked after the pedal opened it: the choke measured from o_strike (0, or about 2e-15 left over from the smoothing), so it had nothing to close from (an extra rate of about 8e-13) and rang on at its envelope's own rate. (3) The low bands' own rates are very slow: band 0 (89–112 Hz) 0.87 per second closed (T60 about 8 s) and 0.5–1.05 open, bands 1–8 2–5.5 closed; a strike rings on at rate(o_strike) past its captured envelope, and an opened one at rate(o). The prompt's "FOOT unchanged" is read as covering the rate floor too: FOOT's choke keeps the raw rates, and FOOT plays bit for bit as before.
- **Closed hits ring on past their data.** The closed captures end with their lowest band (around 89 Hz) still at about −50 to −58 dB under the hit's peak (TIP V1 −55, V3 −58; EDGE V1 −50, V2 −56; the louder ones at −73 to −94 dB), and its closed rate is slow (0.87/s, about 7.5 dB/s). With the rule above a closed hit no longer stops when its data ends: its lowest band rings on at that rate. A soft closed hit (velocity 0.3) therefore lasts to the 8 s limit, its tail from about −55 dB under its peak (−108 dB re full scale at 2 s, −132 dB at 4 s, before the output gain); the louder ones, whose data ends 120 dB down, end with their data (about 1.8–2.0 s) as before.
- **FOOT** has no row and no note: the pedal plays it. It fires when the smoothed openness falls below 0.05 after it was at FOOT RE-ARM or more since the last FOOT (or since the start; FOOT RE-ARM, `hh_foot_rearm`, a tuning value since 2026-12-28, `docs/TUNING.md`; the bake's fixed 0.15 until then), at the sample where it crosses 0.05 (solved exactly within the pedal's segment). Its velocity is how fast the pedal closed: the openness drop per second over the last 50 ms, / 10, within 0.1–1.0 (`foot_velocity`). Since 2026-12-28 the drop is from the highest smoothed openness in those 50 ms (at the window's start or at a pedal segment's start in it): a close from at least 50 ms ago reads as before, bit for bit; a quick lift and stomp inside the window reads from the top of the lift, over the time since it (at least the pedal's 10 ms smoothing). Until then such a close read from before the lift and came out at 0.1 (the owner's FD-9 on a DDTi: a fast stomp right after a lift, and the splash it armed, played softly). It strikes like any other articulation (its own level trim and tuning values), so the choke applies to everything ringing when the pedal closes, the FOOT included (it fires at openness 0.05 and the pedal goes on closing). Since 2026-11-26 a tap to closed too short for the smoothed openness to reach 0.05 fires it too ("The fast tap" below), and a FOOT arms the foot splash ("The foot splash" below).
- No pedal-chick note (Kris).

### The foot splash

Added 2026-11-26. Kris approved it by ear on 2026-11-25, from the project session's renders made with a prototype in a copy of `FastEngine` (B: "B sounds right"). A foot splash is the pedal pressed down quickly and let up, so the hats close briefly, open, and ring with the foot up. Kris: "pedal only" (no note or row), the timing as tuning values, and the captures may all be at about the same level ("it's hard to get dynamics in this articulation").

- **Before:** the close fired FOOT (the chick) and choked what rang; the FOOT is choked by its own close ("Things in the hi-hat data or model that look wrong" below), and reopening played nothing. So a splash came out as a chick and then silence.
- **Data:** `presets/hihat/data/hihat_splash.json`, from Kris's data branch `presets-hihat-splash` (commit e4a5ea2; its MD5 and note in `docs/BASELINE_MANIFEST.md`, HI-HAT). It holds three knots from the captures SplashV1–V3, in the hi-hat's knot format:
  - velocity 0.72, 0.76 and 0.85, matched by attack level to the closed EDGE;
  - openness 1.0 (the capture ends with the foot up);
  - 961–963 frames (9.6 s) of the 22 bands, and the 683 modes' weights.
- **Bake** (`tools/bake_hihat.py`):
  - the knots, with articulation `splash`: their envelope as both `stick` and `raw` (the splash keeps SPEAR's rise, as FOOT does), their weights, and `level_db` (`_lvl100`);
  - the entry SPLASH: articulation `splash`, position 0.0, no row and no note, no stick click, EDGE's level trim (`--same-as SPLASH=EDGE`) and its own skip threshold factor (`cymbalis_trims --skip-thresholds`, 4.75e-9);
  - SPLASH WINDOW 150 ms and SPLASH REOPEN 25 % in the tuning block (`hh_splash_window_ms`, `hh_splash_reopen`; `docs/TUNING.md`, "14" HI HATS: the foot splash").
  - Every existing entry, knot and value stayed as it was: the bake's diff against #76's has only additions, apart from the `python.platform` line.
- **Trigger** (`process`, `footStrike`, `splashStrike`):
  - After a FOOT fires, the splash is armed until the FOOT's time + SPLASH WINDOW, with the window and REOPEN as they are at the FOOT.
  - If the smoothed openness reaches SPLASH REOPEN within that time, SPLASH is struck at the sample where it crosses. The crossing is solved exactly within the pedal's segment, as FOOT's is, so `process` splits the block there. If the openness is already above REOPEN, the strike comes at once (after a fast tap from wide open, below).
  - Past the window it is disarmed, and nothing changes from before. One splash per FOOT.
- **Strike** (`strikeHiHat`, `hiHatEnvelope`):
  - Velocity: the FOOT's (how fast the pedal closed), with HIT VARIATION as on every strike.
  - Knot: the splash knot nearest that velocity, its raw envelope and weights. It is moved from the knot's velocity to the strike's by the closed EDGE's level change per band, as an open knot is moved.
  - SPLASH's articulation values apply as FOOT's do: level, velocity curve, brightness vs velocity, band gains, attack, onset shift. It has no stick click.
  - **Its envelope time starts at the FOOT's time.** The strike reads its envelope at (t − t_FOOT) (`hhEnvT0`), so the FOOT is its attack and the wash picks up where the recording is at that moment, with no added delay. The FOOT itself plays as before.
  - It rings on past its envelope as TIP and EDGE do, at the open rate, up to `kHiHatMaxRingS` (8 s), with the end fade. RING FLOOR applies as on TIP and EDGE.
  - It draws no hit, as FOOT.
- **Choke** (`hiHatPedalStep`, `hhSplash`). This replaces the TIP/EDGE choke and opening rule, for SPLASH only:
  - It is struck as fully open: o_strike = 1.0, its rates at 1.0.
  - It keeps o_max (`hhOMax`), the highest smoothed openness since its strike, starting from the openness at the strike.
  - Each control block, every band takes an extra decay of max(max(rate(o_now), CHOKE_RATE × (o_max − o_now) / o_max) − rate(1.0), 0).
  - So closing chokes it like any open hit, a foot resting part-way open makes it die at least as fast as an open hit at that opening would, and fully open it plays as captured.
  - The opening rule never applies to it.
- **Why this design** (the prototype's): the splash captures hold the close's chick and the hats reopening, but the plugin strikes SPLASH only where the pedal has reopened, 40–90 ms after the FOOT in the figures below. Reading the capture from the FOOT's time joins the recording where the pedal is, after the FOOT that already played the chick, so nothing is doubled or delayed. Striking it as fully open with its own o_max lets the pedal choke it, whatever openness it was struck at.
- **The prototype's figures and the plugin's.** Mono mean of both channels, levels in dB re full scale after the output gain, HIT VARIATION as baked, windows after the stomp; "today" is main before the splash, "now" is this engine, in brackets the prototype's:

  | Gesture | 0.2–0.6 s, today / now | 1.0–1.5 s, today / now | 2–3 s, today / now |
  |---|---|---|---|
  | Fully open: 1 → 0 over 30 ms, 30 ms closed, 0 → 1 over 70 ms | −72 / −48 (prototype −48) | −93 / −59 (−59) | −106 / −65 (−65) |
  | Half open: 0.5 → 0 over 100 ms, 30 ms closed, 0 → 1 over 100 ms | −81 / −65 (prototype −64; its "today" −80) | −99 / −77 (−77; −100) | −215 / −85 (−85; −200) |
  | Held closed 0.4 s before the release | −91 / −91 | −159 / −159 | −177 / −177 |
  | Splash, closed again 1.2 s later | −72 / −48 | −49 / −49 (the second close's FOOT) | −231 / −231 (choked, silence) |

  Held closed, no splash is struck, and it is bit for bit as before.

### A real pedal (2026-12-28)

The owner played the hi-hats from a Roland FD-9 on a ddrum DDTi (CC 4, channel 10) and sent two takes as MIDI files: one of chicks only (13 closes), one of four deliberate foot splashes. Played through the instrument as the plugin plays them (outside the repo):

- **The pedal's direction.** The DDTi sends CC 127 with the pedal pressed down: since 2026-12-28 CC 127 is closed ("The pedal" above; `docs/INSTRUMENT.md`).
- **Splashes he didn't play.** After 4 of the 13 chicks his foot came up to 47–60 % open within 50–60 ms, past SPLASH REOPEN (25 %) within SPLASH WINDOW (150 ms), so each played a splash. His deliberate splashes open past 50 % in 23–29 ms and fully; the lifts after a chick took 62–72 ms to get to 50 %, when they got there at all. So the line is how fast the pedal reopens: **SPLASH WINDOW 50 ms and SPLASH REOPEN 50 %**. A REOPEN of 75 % with the old window also separated them, but struck the splash 40–60 ms after the chick (12–16 ms before) and cut into its wash; at 50 % / 50 ms it comes 23–29 ms after.
- **Double chicks.** Twice the foot bounced to 16–19 % open after closing, past the re-arm level (15 %), and closed again: a second, soft FOOT. **FOOT RE-ARM 30 %** (a tuning value since 2026-12-28, `hh_foot_rearm`).
- **Soft chicks after a quick lift.** A lift and stomp within 50 ms measured its speed from before the lift: velocity 0.1 for a fast stomp, and the splash it armed with it. FOOT's speed is now measured from the highest opening in its window ("The pedal" above).
- **All three hi-hats** (the owner: "make all hi hats behave the same"): 14" HI HATS, 15" RAVEN HIHATS (its delta's own tuning block) and 14" THIN DARK HI HATS carry SPLASH WINDOW 50 ms, SPLASH REOPEN 50 % and FOOT RE-ARM 30 % in their tuning blocks. Both takes on each: 12 chicks at velocity 1.0, no splash, no double chick; the four splashes, each at 1.0. Heard by the owner, who heard the dark hats and RAVEN as off in sound, a question of their models, not of the pedal.
- **Also found, the DDTi's own:** it sends note 44 at velocity 127 at every full close (its pedal note), and 44 is also its hi-hat input's note with the pedal up. A row learned onto 44 strikes at every chick; the plugin plays the chick from the CC.

### The fast tap (FOOT)

Added 2026-11-26, with the foot splash, as part of the same approved spec.

- **The fault:** the pedal is smoothed with a 10 ms one-pole. When the CC touched closed (below `footClosedBelow`, 0.05) for less than about 15–20 ms and came back up, the smoothed openness never got below 0.05, so no FOOT fired and a fast tap played nothing. The project session's first splash renders, with a 5 ms tap, were silent in the plugin as it was.
- **The fix** (`setPedal`, `footTapLow_`): while FOOT is armed, if a pedal CC has gone below 0.05 since the last FOOT (or since arming), and a later CC is back at or above 0.05 before the smoothed openness crossed 0.05, FOOT fires at that later CC's sample. Its velocity comes from the smoothed openness, as before. A CC set at once (a new cymbal, MAX OPEN) clears it.
- **What stays the same:** every FOOT the smoothed crossing fires is exactly as before, at the same sample with the same velocity. Only the taps that played nothing gain a chick, a few ms late (the tap's dwell). The splash rule then applies to such a FOOT like any other. TIP and EDGE's choke and opening still follow the smoothed openness.

### The bell (inferred)

Added 2026-11-29: the bell's sound chosen by ear from the project session's renders through a prototype of this change in a copy of `FastEngine` ("version C"); the rows from the project session's mockup, drawn by the plugin's own editor code. The hats have no bell captures, so the bell is inferred, as DARK CRASH 18"'s is.

- **The data** (`presets/hihat/data/hihat_bell.json`, format `cymbalis-hihat-bell-1`, locked in `docs/BASELINE_MANIFEST.md`): per mode a gain (683) on the TIP strike, one row per knot of the TIP path: the closed TIP knots at velocity 0.3, 0.6 and 1.0 (rows 0–2) and the open EDGE knots at openness 0.25, 0.5, 0.75 and 1.0 (rows 3–6), whose weights an open TIP plays. Each row is the preset builder's inferred-bell rule applied to its knot's per-mode amplitude (weight × stick envelope peak in its band), with two changes chosen by ear: above 3 kHz the scatter only lowers a mode (otherwise one mode near 6.3 kHz carried the bell, which sounded small and bright), and the tilt and the scatter scale are fitted together. Each row is normalised to its knot's energy; the level comes from the entry's trim. The bake carries it as `hihat.bell` (the seven knot ids, 7 × 683 gains); `tools/bake_hihat.py` checks its format, its 683 modes, the knot ids against the bake's knots and that every gain is finite and non-negative.
- **The rule** (`FastEngine::strikeHiHat`): a BELL or BELL_SHOULDER strike is a TIP strike (the same envelope, knots, weights and openness rules: TIP OPEN LEVEL, TIP OPEN TICK and TIP MODES, the choke and the opening rule, RING FLOOR and the ring past the envelope, the end) whose coupling is multiplied, mode by mode, by a gain row, with the band gains and brightness, before the phase and the level. The row is the two rows of the knots whose mode weights the strike blends, linear with the same share a (`hiHatEnvelope` records the two knots and a; since 2026-12-03, "The pedal jump" above; before, the nearest knot's row, the upper from halfway): the closed side's, rows 0–2 linear in the strike's velocity (after HIT VARIATION, as the TIP path takes it) between 0.3, 0.6 and 1.0, clamped outside; an open knot's, rows 3, 4, 5 and 6 for the 0.25, 0.5, 0.75 and 1.0 knots. At a knot (a = 1) and closed (o = 0), that knot's row alone. The rows are interpolated into a buffer made at load; nothing is allocated at a strike. Checked in memory: a BELL strike's per-mode coupling is a TIP strike's (same velocity, openness, phases and trim) × the row, to 4 × 10⁻¹⁶ of the largest coupling, closed at 0.2, 0.3, 0.45, 0.6, 0.8 and 1.0 and open at 0.1, 0.2, 0.3, 0.6, 0.9 and 1.0.
- **The trim:** BELL +1.16 dB, +4.72 dB against TIP (closed, velocity 1.0, the first 500 ms, HIT VARIATION off): the file's level, the builder's level for an inferred bell. Its target against Nova's BOW is TIP's level + 4.72 dB (−17.60 dB); not capped (one hit peaks at 0.097 after the −11 dB, the 99th percentile of 1024 hits at 0.129). The project session had +1.16 dB too (TIP's −3.85 dB + 5.01 dB).
- **The figures** (in memory, HIT VARIATION off; level: RMS of the first 500 ms, both channels' power; brightness: the power-weighted geometric-mean frequency of the first 1.5 s, mono, no window; the same as the project session's prototype gave, to 0.1 dB and 0.01):

  | Closed, velocity | 0.3 | 0.45 | 0.6 | 0.8 | 1.0 |
  |---|---|---|---|---|---|
  | BELL − TIP | +5.0 dB | +3.8 dB | +5.1 dB | +6.8 dB | +4.7 dB |
  | BELL / TIP brightness | 0.52 | 0.78 | 0.57 | 0.40 | 0.76 |
  | BELL level (after the −11 dB) | −58.5 dB | −57.1 dB | −50.2 dB | −47.5 dB | −47.1 dB |

  | Open, velocity 0.8 (the pedal set 0.3 s before the hit), openness | 0.25 | 0.5 | 0.75 | 1.0 |
  |---|---|---|---|---|
  | BELL − TIP | +4.6 dB | +4.5 dB | +3.1 dB | +1.8 dB |
  | BELL / TIP brightness | 0.44 | 0.48 | 0.61 | 0.35 |

- **The pedal acts on the bell as on TIP:** an open BELL (pedal at 1.0) closed 1.0 s after the hit is 54.2 dB under one left open 0.3 s after the close (TIP 52.5 dB); a closed BELL whose pedal opens 0.2 s after the hit rings 21.8 dB louder 1 s after it than one left closed (TIP 5.7 dB).

### The shoulder copies and the rows (2026-11-29)

- **The copies:** BELL_SHOULDER (`bell_shoulder`, a copy of BELL, position 1.0) and BOW_SHOULDER (`bow_shoulder`, a copy of TIP, position 0.5) start as exact copies, trims included (BELL's +1.16 dB, TIP's −3.85 dB), and play bit for bit as their sources until they are tuned (checked closed and open, HIT VARIATION off and as baked). They strike on the TIP path; BELL_SHOULDER takes the bell gains. NOVA SHOULDER PROFILE works on them as on the other presets: the bell profile on `bell_shoulder`, the bow profile on `bow_shoulder`.
- **The rows:** HI-HAT has the cymbals' five rows. BELL plays BELL or BELL_SHOULDER and starts on TIP, on note 53 (F2); BOW plays TIP or BOW_SHOULDER and starts on TIP (it was fixed on TIP), on 42; EDGE plays EDGE, SHOULDER only, on 46; BELL2 and BOW2 play as BELL and BOW, start on SHOULDER and have no note. Each row strikes at its base position (BELL and BELL2 1.0, BOW and BOW2 0.5, EDGE 0.0). A session saved before the change keeps BOW on TIP, so it plays as before, and gets the new rows' defaults. FOOT and SPLASH still have no row.

### The blends (2026-12-19)

Live-engine decision 44. Both Blend Position controls act on 14" HI HATS, on the top hat's cross-section (`docs/UI_SPEC.md` sections 3 and 9).
- **BLEND POSITION 1** (BELL, BELL2): the bell gains fade linearly to 1 and the trim to the tip-path partner's, so at full BOW the bell rows play the plain tip.
- **BLEND POSITION 2** (BOW, BOW2): the TIP and EDGE captures mixed with the EDGE's share, closed and open, by the same rules as between openness knots.
- **Levels** (TIP or BELL at 0.7, first 0.5 s, dB at 0 / 25 / 50 / 75 / 100 %; scratch renders):
  - **Closed:** blend 2 −55.1, −53.6, −51.8, −49.9, −47.9; blend 1 −48.5, −50.9, −53.0, −54.4, −55.1.
  - **Half open:** blend 2 −45.9, −44.9, −43.9, −42.8, −41.8; blend 1 −41.6, −43.5, −44.9, −45.6, −45.9.
  - **Open:** blend 2 −41.9, −41.3, −40.7, −40.1, −39.5; blend 1 −40.2, −41.2, −41.7, −41.8, −41.9.
- **Checked:** the instrument test (BOW at 0.3 and 0.8 with BLEND POSITION 2 at 1 against the EDGE row, at 0.5 against both; BELL with BLEND POSITION 1 at 1 against BOW, bit for bit; BELL and EDGE unchanged by the other control); `CymbalPageTest` (both controls show on 14" HI HATS); the mouse test's `blendshown` on 14" HI HATS.

### Bake and plugin

- **Bake** (`tools/bake_hihat.py` → `resources/presets/hihat.bake.json`, packed like the others; `docs/BUILDS.md`). It runs the reference's preparation (stick envelopes, levels, band rates) and writes the plugin's bake format: the shared per-mode arrays (frequencies; each mode's T60 from the fully open knot's decay rate of its band, ln 1000 / rate, for what the engine still uses T60 for: the cascade component; `exc_norm` the fully open knot's weights, the cascade's share weights; position weights 1; pick vectors and LFO tables drawn as V19 draws them, seed 14), seven entries and a `hihat` block (per knot its stick envelope, the closed EDGE knots' and the splash knots' raw envelopes, its weights and its level per band; the band decay rates; the choke rate, the FOOT rules and the pedal smoothing; the inferred bell's gains, `hihat.bell`, since 2026-11-29). Entries: `TIP` (articulation `tip`, position 0.5), `EDGE` (`edge`, 0.0), `FOOT` (`foot`, 0.0), `SPLASH` (`splash`, 0.0; since 2026-11-26), then, since 2026-11-29, `BELL` (`bell`, 1.0), `BELL_SHOULDER` (`bell_shoulder`, 1.0, a copy of BELL) and `BOW_SHOULDER` (`bow_shoulder`, 0.5, a copy of TIP), with TIP's stick click. No contact, onset ramp, velocity table or NPZ data. Its tuning block: output gain −11 dB and HIT VARIATION on, as every preset.
- **Engine** (`FastEngine`; the other presets' paths are untouched): every hi-hat strike is an envelope strike whose envelopes are its own, interpolated at the strike (about 0.15–0.2 ms; `strikeHiHat`, `hiHatEnvelope`), not on the per-sample path. Each mode's coupling is its weight × the envelope's peak, with the strike's phase and level; the envelope, divided by its peak, scales it at every control point, times the choke. The shared oscillator carries no decay. The pool holds 48 hi-hat strikes (24 on the other presets) and never merges them: when it is full, the quietest strike's slot is taken. BELL, BELL_SHOULDER and BOW_SHOULDER strike on the TIP path (`hiHatTipPath`), BELL and BELL_SHOULDER with the bell gains ("The bell (inferred)").
- **Preset** 14" HI HATS (placeholder name until Kris names it), id `hihat`, after 18" MEDIUM-THIN CRASH (`shared/cymbal/SlotTable.h`; after 16" THIN CRASH until 2026-11-29, after KONSTAN CRASH 18" until 2026-11-22). Rows (since 2026-11-29; "The shoulder copies and the rows" above): the cymbals' five, BELL on note 53 (F2), BOW on TIP or BOW_SHOULDER and EDGE on General MIDI's closed and open hi-hat notes, 42 (F#1) and 46 (A#1), BELL2 and BOW2 unassigned; until 2026-11-29, BOW (TIP, fixed) and EDGE only. The hi-hat keeps its own notes, apart from the notes the cymbals share (`docs/UI_SPEC.md` sections 7–9). The Blend Position knobs do nothing on it (each row strikes at its base position), and the editor hides them on it; its wireframe (the two hats opening with the pedal), its pedal drawing and its PEDAL CC box came with part 2, the editor (`docs/UI_SPEC.md` sections 3 and 11, 2026-11-20).

### Levels and the stick click

- **Level trims** (`tools/cymbalis_trims`, `docs/BUILDS.md`): velocity 1.0, the first 500 ms, against Nova's BOW (tip), the hats closed. EDGE's target is 0 dB, capped where one hit (99th percentile of 1024) would peak above 0.9 before the output gain (`--peak-limit 0.25365`); TIP, FOOT and SPLASH take EDGE's trim (`--same-as`), so they keep their captured levels relative to EDGE. SPLASH (2026-11-26) was given EDGE's trim as stored; the other three trims were kept, not measured again. BELL (2026-11-29) is +4.72 dB against TIP ("The bell (inferred)"); BELL_SHOULDER takes BELL's trim and BOW_SHOULDER TIP's; the first four were kept.

  | Entry | Trim | Level vs Nova BOW (tip), first 500 ms | Peak of one hit with trim (99th percentile), after the −11 dB | Capped |
  |---|---|---|---|---|
  | EDGE | −3.85 dB | −9.88 dB | 0.254 | yes (+6.03 dB would match BOW) |
  | TIP | −3.85 dB (EDGE's) | −22.33 dB | 0.076 | no (EDGE's trim) |
  | FOOT | −3.85 dB (EDGE's) | −14.69 dB | 0.091 | no (EDGE's trim) |
  | SPLASH | −3.85 dB (EDGE's) | −20.72 dB (struck alone with the hats closed, from its envelope's start; the plugin strikes it only from the pedal) | 0.041 | no (EDGE's trim) |
  | BELL | +1.16 dB | −17.60 dB (TIP's + 4.72 dB) | 0.129 | no |
  | BELL_SHOULDER | +1.16 dB (BELL's) | −17.60 dB | 0.129 | no (BELL's trim) |
  | BOW_SHOULDER | −3.85 dB (TIP's) | −22.32 dB | 0.076 | no (TIP's trim) |

- **Stick click** (the per-articulation click values): TIP 1500–16000 Hz, 12 ms, decay 1.2 ms; EDGE 900–12000 Hz, 15 ms, decay 2.5 ms; FOOT and SPLASH none; BELL, BELL_SHOULDER and BOW_SHOULDER TIP's (2026-11-29); position weights 1. Each gain is set so that on a closed hit at velocity 1.0 the click's first-3 ms RMS is 3 dB under the cymbal's own (mean power over 256 hits, measured with FastEngine in memory): **TIP 0.1398, EDGE 0.4189**. They started at 6.0, which put the click 29.6 dB (TIP) and 20.1 dB (EDGE) above the hit's first 3 ms.

### What the Tuning window acts on

Per articulation (TIP, EDGE, FOOT, SPLASH, and since 2026-11-29 BELL, BELL_SHOULDER and BOW_SHOULDER): level, velocity curve, brightness vs velocity, excitation band gains, attack band gains and time, onset delay and speed (on the strike's band envelopes, as on an NPZ edge strike), stick click gain, band, length and decay. Hidden for the hi-hat: the stick click's position weights (they stay 1). Per cymbal, as on every preset: output gain, ring length and ring length per band (they scale each band's envelope time after the kept onset), kept onset, HIT VARIATION and its velocity spread, stereo, wander, MF and LF build-up, energy cascade, loud-band damping (their 0 dB reference: a closed velocity-1.0 TIP hit at its peak), re-hit damping. Its own (2026-11-21): TIP OPEN LEVEL, TIP OPEN TICK (the stick click of a strike on the TIP path raised by value × the strike's openness, dB) and RING FLOOR, starting at 60 %, +4 dB and 100 % (`docs/TUNING.md`, "14" HI HATS: the open tip and the ring floor"); FREE RING, TIP MODES and MAX OPEN, all off (`docs/TUNING.md`, "14" HI HATS: the open-hat options"); SPLASH WINDOW and SPLASH REOPEN, starting at 150 ms and 25 % (2026-11-26; `docs/TUNING.md`, "14" HI HATS: the foot splash"). TIP OPEN LEVEL, TIP OPEN TICK and TIP MODES act on the four entries on the TIP path, TIP, BELL, BELL_SHOULDER and BOW_SHOULDER, and the TUNING page names them (2026-11-29). NOVA SHOULDER PROFILE on `bell_shoulder` and `bow_shoulder` (2026-11-29). Hidden: POSITION SPREAD, the edge capture curve, `tau_ref`, EDGE VOICE FROM BOW and the edge envelope window and switches (`docs/TUNING.md`).

### Checked (in memory, 2026-11-20)

- **The envelopes follow the reference**: over 114 strikes (TIP and EDGE at openness 0, 0.1, 0.25, 0.4, 0.5, 0.6, 0.75, 0.9, 1.0 and FOOT, each at velocities 0.1, 0.3, 0.45, 0.6, 0.8, 1.0), the engine's band envelopes match `HiHat.envelope` to 6e-8 relative (float storage) wherever they are above −120 dB, and the mode weights to 3e-16.
- **Onset**: closed TIP and EDGE at velocity 1.0 peak at t = 0 (rendered without the click, mean of 64 hits: within 0.5 dB of their loudest from the first 0.25 ms); FOOT rises over 28 ms (−20 dB to its peak at 30 ms).
- **Opening** (in memory, 2026-11-21; stick clicks on, HIT VARIATION off; levels re full scale before the output gain, mean square over 50 ms): a closed EDGE hit at velocity 0.8, the pedal opening fully 0.1 s later over 0.15 s: −69.8 dB 0.5 s after the hit, against −83.5 dB kept closed (+13.7 dB; the prototype: about −48 against −65, +17 dB); three EDGE hits 0.2 s apart while the pedal opens over 0.6 s and stays open: −55.7 dB 1.8 s after the first, against −63.3 dB before the change (+7.6 dB; the prototype +8 dB). The plugin's absolute levels are lower than the prototype's figures (its trims and output gain differ); the direction and size agree. Opening never raises a band: over every control block of TIP and EDGE hits at velocity 0.3, 0.8 and 1.0 with the pedal swept open, half shut and open again (22,726 band steps each, 10,000–15,000 of them with the gain raised against the envelope's decay), no band's log step exceeded max(its envelope's, 0). The choke figures below are unchanged to the decimal. Every other preset's engine output is bit-identical (`tools/cymbalis_identity`).
- **The pedal bursts fix** (in memory, 2026-11-21; HIT VARIATION off). The burst case, an EDGE hit at velocity 0.9 struck at pedal 0.5 and the pedal rocked 0.2 ↔ 0.8 (period 0.5 s, a CC every 8 ms, sine and triangle, eight phases each; no FOOT fires): before the fix the loudest rise of the four bands (0–400 Hz, 400–2000 Hz, 2–8 kHz, 8–20 kHz) within 30 ms after the first 0.1 s was 70–94 dB in each of the sixteen runs; after it, at most 8.5 dB, measured from the modes' amplitudes summed in power (no beating between modes), at −104 dB re full scale or lower in the low bands, where the pedal crosses the strike's openness during a dropout. Measured from the output (STFT, 1024 points), at most 17.6 dB; the same hit with the pedal held, which the fix does not change, shows up to 14 dB the same way: beating between modes. Per control block no opened strike's band rises more than 1.26 dB (STEP_MAX × 2.9 ms), there and in 10 s of random fast playing (three seeds; before: up to 115 dB). Closed hits, and the choke on hits that never opened, are bit for bit as before (TIP and EDGE at 0.3–1.0; struck at 0.25–1.0 and closed in 60 ms). Hits with a held pedal match: struck 0.1 s or more after the pedal moved, within −77 dB of their peak, most bit for bit; struck while it still settles within OPEN_EPS (60 ms after a move), within 0.1 dB in level. The two opening expectations above are within 0.07 dB of before (−69.70 against −69.77 dB 0.5 s after the hit; −55.72 dB 1.8 s after the first of three, as before). Every other preset is bit-identical (`tools/cymbalis_identity`). Cost: `cymbalis_bench` 4.2–4.7 % of a core at 44.1 kHz and 6.7–6.8 % at 96 kHz; dense random playing with the pedal moving every 20–120 ms renders at 21–25× real time (before: 27–31×).
- **The ring tails fix** (in memory, 2026-11-21; HIT VARIATION off; band groups 89–700 Hz, 0.7–2.8 kHz and 2.8–18 kHz from the modes' amplitudes summed in power, re the strike's peak). The quick case, a TIP at velocity 0.7 struck closed at 1.00 s, the pedal opening to 0.9 over 1.00–1.05 s and closing over 1.20–1.26 s: before, −44, −30 and −26 dB at 2.0 s; after, −72, −72 and −60 dB at 1.5 s and −172, −185 and −207 dB at 2.0 s, all three under −120 dB from 1.75 s (before: still above it at 6 s). After the close every band decays at the full choke (at least CHOKE_RATE, about 200 dB/s), so at 2.0 s the two upper groups are far under the prompt's "about −70 and −60 dB"; those figures match a decay at the floored closed rate (7.3 per second) instead. A closed TIP at velocity 0.8 opened to 1 over 0.30–0.38 s and closed over 0.70–0.76 s: at 1.5 s −172, −185 and −207 dB (before: −62, −73 and −66), under −150 dB from 1.39 s. A closed EDGE at velocity 0.8 with the pedal held closed is bit for bit as before until its captured envelope ends (2.17 s), then its low tail is shorter (it ends before 2.3 s; before, it was at −122 dB at 2.3 s). Strikes with a held pedal (TIP and EDGE, openness 0–1) are bit for bit as before until their captured envelopes end, and FOOT (alone, and fired by a fast close) bit for bit throughout. An open EDGE hit closed in 60 ms is choked as before within 0.2 dB (10.2, 37.7 and 75.4 dB under the hit unchoked 0.1, 0.2 and 0.4 s after the close). Random fast playing until 3.0 s, then the pedal closed: the output 3.6–4.2 s, from −77 to −158 dB re its loudest 50 ms before (eight seeds), to −146 to −168 dB; played until 3.5 s with FOOT off, its last 0.2 s (4.0–4.2 s) from −70 to −123 dB to −109 to −127 dB. No new jumps: with FOOT off, the largest 30 ms rise of a group away from the hits is 0.7–2.6 dB with the pedal moving and 1.8–2.4 dB with the same hits and the pedal held (eight seeds); per control block no opened strike's band rises more than 1.21 dB; the pedal bursts check gives at most 2.6 dB (before: 8.1 dB). The two opening expectations above come out lower, as opened low bands now decay at least at the median rate: −70.23 dB 0.5 s after the hit (−0.5 dB; −77.92 at 1.0 s, −1.1; −85.94 at 1.5 s, −2.4) and −59.14 dB 1.8 s after the first of three (−3.4 dB; −46.02 at 1.0 s, −1.3; −65.07 at 2.2 s, −5.9). The engine's floored rates match `HiHat.rate` to four decimals. Every other preset is bit-identical (`tools/cymbalis_identity`). Cost: `cymbalis_bench` 3.2 % of a core at 44.1 kHz and 5.4–5.7 % at 96 kHz; dense random playing with the pedal moving every 20–120 ms renders at 35–41× real time (before: 28–31×; the tails end sooner).
- **TIP OPEN LEVEL, TIP OPEN TICK, RING FLOOR** (in memory, 2026-11-21; HIT VARIATION off). At 0 %, 0 dB and 100 % the hi-hat plays bit for bit as before them (`tools/cymbalis_identity`'s patterns, and open TIP and EDGE hits held at openness 0.25–1, closed hits opened and closed again, and 9 s of random fast playing with the pedal moving, against main). Closed hits (TIP and EDGE at 0.3, 0.8 and 1.0) are bit for bit the same at 0 % / 0 dB, 60 % / +4 dB and 100 % / +12 dB, and so are TIP strikes struck closed and opened later. A fully open TIP against a fully open EDGE at velocity 0.8 (stick clicks on, the first 300 ms): −8.5 dB at 0 % / 0 dB, −4.2 dB at the bake's 60 % / +4 dB (−5.5 dB at 60 % open), −2.7 dB at 80 % / +6 dB. The click rises by exactly value × o (+4.00 dB fully open and +2.00 dB half open at +4 dB). The open TIP's band envelopes match `HiHat.envelope(…, tip_open_level)` to 6e-8 relative at TIP OPEN LEVEL 0, 60 and 100 %. RING FLOOR, a closed EDGE at velocity 0.8 with the pedal closed, band 0 past its captured envelope (2.17 s): 0.87 per second at 0 % (the raw rate; the strike ends at 2.97 s), 3.5 at 50 %, 7.1 at 100 %, 14.1 at 200 % (ends at 2.36, 2.27 and 2.22 s). The PR #56 check points at 0 %, 100 % and 200 %: a closed EDGE opened fully, −69.70, −70.23 and −76.08 dB 0.5 s after the hit (−76.80, −77.92, −90.47 at 1.0 s; −83.59, −85.94, −105.32 at 1.5 s); three EDGE hits while the pedal opens, −55.72, −59.14 and −79.08 dB 1.8 s after the first (−44.73, −46.02, −54.81 at 1.0 s; −59.16, −65.07, −90.79 at 2.2 s). At 0 % they are the figures from before the ring tails fix. Every other preset is bit-identical (`tools/cymbalis_identity`). Cost: `cymbalis_bench` 3.2–3.3 % of a core at 44.1 kHz and 5.6–6.0 % at 96 kHz, at RING FLOOR 100 % and 0 % alike; dense random playing with the pedal moving every 20–120 ms renders at 32–39× real time at 0, 100 and 200 %.
- **The open-hat options** (in memory, 2026-11-21; HIT VARIATION off). At the defaults (FREE RING off, TIP MODES 0, MAX OPEN 100 %) the hi-hat plays bit for bit as before (open TIP and EDGE hits at openness 0.8–1.0, closed hits, a fast close firing FOOT, FOOT struck alone, a closed TIP opened and closed, 9 s of random fast playing with the pedal moving, three seeds; and `tools/cymbalis_identity`). With FREE RING on, TIP MODES 20 dB and MAX OPEN 75 %, closed hits (TIP and EDGE at 0.3–1.0) and FOOT struck alone are bit for bit as at the defaults (FOOT fired by a close from CC 127 changes with MAX OPEN, the pedal starting lower). FREE RING alone: TIP and EDGE at openness 0.25, 0.5 and 0.75 bit for bit, from 0.76 on changed (the strikes that use the 1.0 knot). TIP MODES alone: EDGE and a TIP on the closed side (openness 0.1) bit for bit; open TIP strikes' band norms as the knot's to 1e-15 (openness 0.3–1.0, velocity 0.45–1.0, 6 and 20 dB). MAX OPEN 80 %: CC 127 gives openness 0.800, set at once or smoothed. The engine's envelopes and weights match `HiHat.envelope(…, free_ring, tip_modes_db)` to 6e-8 and 5e-16 relative (576 strikes). The re-baked hi-hat reproduces every existing array of the bake bit for bit; it adds the 1.0 knot's `stick_free` and `weights_free` and the source's MD5. Every other preset is bit-identical. Cost: `cymbalis_bench` 3.4 % of a core at 44.1 kHz and 5.8 % at 96 kHz; dense playing with fast pedal moves at 37× real time at the defaults, 31–37× with the options on.
- **The open modes** (in memory, 2026-11-21; HIT VARIATION off). An open TIP minus an open EDGE at CC 127 (openness 1), velocity 0.9, 0.15–1.5 s, per excitation band, at TIP OPEN LEVEL 0: before, mean −9.0 dB, a line from −6.7 to −11.3 dB, a standard deviation around it of 3.1 dB and jumps of up to 11.7 dB between neighbouring bands (the output, STFT; from the modes' amplitudes 3.2 dB); after, mean −8.8 dB, a line from −6.8 to −10.7 dB, 0.02 dB around it (the two now ring the same modes with the same envelope, so only the fit remains). At the bake's 60 %: mean −3.5 dB, from −2.7 to −4.3 dB (before: −3.7 dB, 2.3 dB around its line). The engine's band envelopes still match `HiHat.envelope` to 6e-8 relative and its mode weights exactly (TIP, EDGE and FOOT at openness 0–1 and velocities 0.1–1.0, TIP OPEN LEVEL 0 and 60 %); every open strike's weights are exactly one knot's, except between closed and the 0.25 knot below its middle, where they are the closed knots' at v. An EDGE at CC 100 (openness 0.79, between the 0.75 and 1.0 knots), velocity 0.8, 0.05–1.0 s, per band against before: +0.9 to +1.0 dB in bands 0–6 and 8, +0.3 to +0.7 dB in 7 and 9–12, under +0.3 dB above (the modes' amplitudes; in the output up to +1.4 dB): the blend's lost norm. Closed hits (TIP and EDGE at 0.3–1.0), FOOT (fired by a fast close) and EDGE held at a knot's opening (0.25, 0.5 and 1.0, velocity 0.5–0.9) are bit for bit as before. Every other preset is bit-identical (`tools/cymbalis_identity`). Cost: `cymbalis_bench` 3.4 % of a core at 44.1 kHz and 5.9 % at 96 kHz; dense playing with the pedal moving every 20–120 ms at 33–34× real time (before: 35–38×).
- **The foot splash and the fast tap** (in memory, 2026-11-26; `tools/cymbalis_identity/run.sh --splash`: this engine against main's, 128-sample blocks, HIT VARIATION as baked).
  - **Every other preset** is bit for bit as main: the identity sequences at 44.1 and 96 kHz, 128- and 64-sample blocks, with the bake's tuning and with the cascade and both dampings on.
  - **HI-HAT without a splash or a fast tap** is bit for bit as main, 0 samples differing at 44.1 and 96 kHz:
    - TIP, EDGE and FOOT every 24 ms with the dense bench's pedal (20 FOOTs);
    - TIP and EDGE every 125 ms with the pedal opening and closing over 4 s (7 FOOTs);
    - open 1 s on EDGE, closed over 30 ms and held 2 s on TIP, repeated (6 FOOTs);
    - open/closed 8ths at 120 bpm: EDGE open on the "and", the pedal closing on the beat and reopening 200 ms after it (30 FOOTs, no splash).
    - None of these patterns, nor the benches' pedal patterns, has a splash gesture or a fast tap: each plays the same FOOTs as before and no splash.
  - **The 8ths by SPLASH WINDOW:** at 100 and 150 ms no splash, bit for bit; at 250 ms a splash after each of the 30 FOOTs.
  - **The gestures:** the table in "The foot splash" above, within 1 dB of the prototype's figures.
  - **The join:** see "The splash's join is a level rise, not a click" below.
  - **The fast taps,** from CC 25 to CC 0 and back:
    - 5 and 10 ms played no FOOT before and play one now;
    - 20 and 40 ms (the smoothed openness reaches 0.05) play one FOOT, bit for bit as before;
    - a 5 ms tap from CC 127 plays one FOOT and one SPLASH, at the same sample (below).
  - **Cost:** the splash gestures render at 65× real time on one thread. `cymbalis_bench` shows 3.3 % of a core at 44.1 kHz and 5.9 % at 96 kHz, every slot playing (SPLASH among them, struck directly) with the pedal moving; that is about 3.4 % and 5.9 % before. `--dense` (a strike every 24 ms, SPLASH every fourth, struck directly), 44.1 kHz / 128: median block 254 µs, p99 842 µs, strike() mean 295 µs. Main's engine and bake give 241, 787 and 250 µs; this engine with main's bake (no SPLASH) gives 246, 806 and 245 µs, the same within the runs' spread. SPLASH's strikes cost more: its envelopes are 9.6 s long.
- **The pedal jump fix** (in memory, 2026-12-03; single hits, HIT VARIATION off, a fresh engine per hit, the pedal set before the strike, MAX OPEN 100 %; "The pedal jump" above).
  - **One-CC steps:** CC 0–127 (openness CC/127), velocity 0.8; per step the RMS, over the 22 one-third-octave bands within 60 dB of the loudest, of the change in band level over the first 0.5 s (both channels' power).
    - Before, at CC 15→16, 47→48, 79→80 and 111→112: TIP 2.27, 2.78, 1.23 and 1.80 dB, EDGE 2.10, 2.76, 1.23 and 1.80 dB (with FREE RING 111→112: 2.37 and 2.38), BELL and BELL_SHOULDER 7.67, 7.13, 7.70 and 7.15 dB; 26–35 times the median of their six neighbours (BELL 71 times).
    - After, at the same steps: 0.10–0.75 dB on TIP, EDGE and BOW_SHOULDER, FREE RING off and on, TIP MODES 0 and 6 dB; BELL 0.17–0.73 dB. With FREE RING off no step stands out: at most 2.1 times the median of its neighbours.
    - The largest step after is at CC 30→31: 1.80 dB on TIP and 1.40 on EDGE, as before (1.79 and 1.38), in the ramp below the 0.25 knot ("Things in the hi-hat data or model that look wrong" below). Outside CC 26–31 the largest is 0.97 dB (TIP, CC 25→26, FREE RING off).
    - With FREE RING on, the last step, CC 126→127, is 1.63 dB (before 0.96), 3.9 times its neighbours. It is the 89 and 141 Hz bands, 50–60 dB under the loudest, where the free knot has far less weight energy than the 0.75 knot: the 0.75 knot's last 3 % of energy goes in that step (−7.2 dB at 141 Hz). Over the bands within 40 dB of the loudest the step is 0.30 dB, as before.
  - **At the knots:** openness 0, 0.25, 0.5, 0.75 and 1.0 (with MAX OPEN 100 % only 0 and 1.0 are CC values, CC 0 and 127; the others fall at CC 31.75, 63.5 and 95.25). TIP, EDGE, BELL, BELL_SHOULDER and BOW_SHOULDER at velocity 0.3, 0.8 and 1.0, FREE RING off and on, TIP MODES 0 and 6 dB: 300 hits of 3 s, bit for bit as before. Between the knots they differ.
  - **FOOT and SPLASH:** struck at openness 0, 0.1, 0.25, 0.4, 0.5, 0.6, 0.75, 0.9 and 1.0, velocity 0.3, 0.8 and 1.0, FREE RING off and on: 108 hits, bit for bit. `tools/cymbalis_identity/run.sh --splash`: the same FOOTs in every pattern (20, 7, 6 and 30), the splash gestures' levels as before in every window, the gesture held closed and the four fast taps bit for bit; its patterns that strike TIP and EDGE with the pedal between knots differ, as designed.
  - **Level across each gap** (the first 0.5 s; the knots' own levels at their exact openness): no dip in the middle of a gap from the weights, whose energy is linear across it. BELL dipped 2.1 dB under the lower end of the closed–0.25 gap and now stays above it. TIP and EDGE never fall more than 0.47 dB under a gap's lower end (TIP, 0.5–0.75, two ends 0.2 dB apart; before 0.51); EDGE 0.38 dB just above closed (before 0.54). The curve sags under the straight line in dB between the ends (up to 3 dB from closed to 0.25), as before: the envelopes' log blend.
  - **Every other preset** plays bit for bit (`tools/cymbalis_identity` against main: 44.1 and 96 kHz, 128- and 64-sample blocks, the bake's tuning and the cascade and both dampings on; its sequences play HI-HAT closed, also bit for bit). 20" MEDIUM NOVA RIDE, which the tool leaves out: every slot at 0.3, 0.7 and 1.0, 3 s single hits, bit for bit.
  - **Cost:** one square root per mode per strike. Callgrind on 10 s of `cymbalis_bench` on HI-HAT at 44.1 kHz: 3,709.9 M instructions before, 3,710.7 M after (+0.02 %).
- **Choke**: an open EDGE hit (openness 1, velocity 1.0), the pedal closed in 60 ms (CC 127 → 0 every 5 ms) at 0.5 s: 12 dB under the same hit unchoked 0.1 s after the close, 39 dB at 0.2 s, 77 dB at 0.4 s (the reference's formula: 77.6 dB for the open hit at 0.4 s); 98 dB under the hit's peak at 0.4 s, nothing above −120 dB of it from 0.55 s after the close, silence by 1 s. The FOOT the close fires (at 0.570 s, velocity 1.0) is choked too.
- **FOOT**: once per close, at the sample where the smoothed openness crosses 0.05 and with the velocity from the closing speed, as computed independently per sample (open then closed in 60 ms: velocity 1.0; closed over 1 s: 0.107; a jump; never above 0.12: none; a wobble under 0.15 after a close: one; reopened to 0.3 and closed: two, the second at 0.499).
- **The pedal CC** is saved and restored with the session (`pedalCc`), as are the hi-hat's notes (`note_hihat_BOW`, `note_hihat_EDGE`); an older session gets CC 1 and 42 / 46. Through `processBlock`: notes 42 and 46 play, the cymbals' BOW note (62) does not, another CC fires no FOOT, the pedal CC closing does (on any channel since 2026-11-21).
- **Every other preset plays bit for bit as before** (`tools/cymbalis_identity` against main: all six, 44.1 and 96 kHz, 128- and 64-sample blocks, with the default tuning and with the cascade and both dampings on), and the packed bakes round-trip (`tools/pack_bake`, at build time).
- **Cost** (`cymbalis_bench`, Linux container, Xeon 2.1 GHz): every slot playing with the pedal moving (a CC every 10 ms, open and closed every 1.5 s), 3.9 % of a core at 44.1 kHz and 7.1 % at 96 kHz (256-sample blocks); a strike every 24 ms with the pedal moving (`--dense`): blocks with a strike median 0.34–0.45 ms, strike() 0.18 ms mean. The pool is full in that dense case (48 strikes of up to 7 s), and the quietest strike is replaced.

### Things in the hi-hat data or model that look wrong (ported as they are)

- **The choke is stronger than the prompt's expectation.** The prompt expects an open EDGE hit, closed in 60 ms, to be "about 46 dB down 0.4 s after the close". The reference's formula (CHOKE_RATE, at least a 0.3 s T60 fully closed: about 200 dB/s) gives about 77 dB under the same hit unchoked at 0.4 s, in the reference and in the plugin alike, and about 100 dB under the hit's peak. The closest figure to 46 dB is the FOOT chick the close fires, *without* the choke: 50 dB under the open hit's peak at 0.4 s. With the choke, the FOOT is damped too.
- **The FOOT is choked by its own close.** It fires at openness 0.05 and the smoothed pedal goes on to 0, so (o_strike − o_now) / o_strike reaches 1 within about 30 ms, and its low bands (rate about 1/s) are damped at about 22/s: the FOOT's captured tail (2.2 s, a low body around 150–300 Hz) is gone 0.4 s after the close (107 dB under the open hit's peak, against 50 dB without the choke). If the FOOT should ring on, it would need to be exempt from the choke of the close that fired it.
- **Ring length is not monotonic in openness between every pair of knots.** Measured as the time for a strike's total energy to fall 40 or 60 dB under its peak (TIP and EDGE, velocities 0.3, 0.6 and 1.0, steps of 0.01): 36 of 48 knot intervals stay within their end knots' ring lengths (to 10 ms). The others dip or overshoot, the same in the reference (whose envelopes the plugin matches): closed → 0.25 at velocity 0.3, EDGE's −40 dB ring goes from 1.84 s down to 0.43 s at openness 0.03 and back up to 1.42 s (the soft closed knot's low body keeps the whole strike above −40 dB for 1.8 s; a little of the open knot's brighter, louder early part raises the peak); 0.75 → 1.0, the −60 dB ring dips 0.07–0.42 s under 6.3 s; 0.25 → 0.5 at velocity 1.0, 0.14 s under 3.33 s. Log interpolation of envelopes whose peaks and spectra differ does this.
- **The knots themselves do not ring longer as they open**: at −60 dB the 0.75 knot rings 6.9 s and the fully open one 6.3 s; at −40 dB the soft closed EDGE (1.84 s) outlasts the 0.25 opening (1.42 s). V4 and V5 (0.25 and 0.5) measure almost the same (`docs/BASELINE_MANIFEST.md`).
- **EDGE stays 9.9 dB under Nova's BOW** over the first 500 ms: the peak cap (0.9) holds it at −3.85 dB, against +6.03 dB to match. The stick firing puts a hit's peak at its very start, so its peak-to-RMS ratio is high. TIP is 22.3 dB under Nova's BOW (12.5 dB under EDGE, as captured).
- **The stick click's starting gain (6.0) was 20–30 dB too loud** against these hits (above): the hats' envelopes are absolute SPEAR amplitudes and their calibration scalar is 1, where V19's presets scale the click with a calibration of about 0.07.
- **What the pedal bursts fix left** (2026-11-21, reported). Each fast close fires a FOOT, as designed. A hit that rang past its captured data continued at its openness's band rates, the lowest band's 0.87 per second closed (T60 about 8 s): the ring tails fix floors the rates at the median (above). A strike that never opened still plays its envelope's dropouts as captured. An opened strike could still rise by up to 8.5 dB within 30 ms where the pedal crossed its openness during a dropout (the blend w fell between the dropout's fall and its return); since the ring tails fix, closing blends to the rate at the highest opening, and the same check gives at most 2.6 dB.
- **Dense playing fills the pool.** A strike every 24 ms keeps 48 strikes of up to 7 s ringing; the quietest is replaced without a fade. At ordinary playing (8–12 strikes per second, mostly closed) the pool holds them all.
- **A fast tap from wide open plays FOOT and SPLASH together** (2026-11-26, reported). With the pedal at CC 127, a 5 ms tap to closed brings the smoothed openness down only to about 0.6. The fast-tap FOOT fires at the rising CC; the openness is then still above SPLASH REOPEN, so SPLASH is struck at the same sample, its envelope from its start (the FOOT's time is now). Physically that is a very short splash, so it is left as the spec gives it. If a splash should need the openness to have dipped below REOPEN first, that would be a change to the trigger.
- **Steps of up to 1.8 dB per CC just below the 0.25 knot** (2026-12-03, reported). From CC 26 to 32 each one-CC step changes the spectrum by 1.04–1.80 dB on TIP (EDGE 0.95–1.40, BELL 0.95–1.69; first 0.5 s) and raises TIP's level by 0.4–0.9 dB, against about 0.1–0.6 dB between most other CCs. It is the envelopes' log blend, not the weights: the steps were the same before the pedal jump fix, when CC 16–31 took the 0.25 knot's weights alone (TIP 1.79 dB at CC 30→31). The closed knots' envelopes fall far faster than the 0.25 knot's, and in log the blend lifts each frame by 1/31.75 of the two knots' level gap per CC; the late frames only weigh in near the knot, so the steps grow towards it and stop there (CC 32→33: 0.3 dB). Left as it is.
- **The splash's captures outlast the strike's 8 s.** The captures are still 43–47 dB under their own peak at 8 s (9.6 s of data). A splash with the foot left up ends at `kHiHatMaxRingS` (8 s after its strike) with the 10 ms end fade, about 20 dB under its level at 2–3 s (−65 dB re full scale in the fully open gesture, so about −85 dB). This is as the spec gives it ("up to `kHiHatMaxRingS`"); a longer limit would be a change.
- **The splash's join is a level rise, not a click** (2026-11-26). In the fully open gesture the splash is struck 87.2 ms after the stomp (38.3 ms after the FOOT). Over 5 ms windows high-passed at 1 kHz, the output steps up by 2.7 dB where the splash enters (−38.8 to −36.1 dB re full scale). The prototype's check asked for 2 dB. The splash alone enters at about the FOOT's level (−39.7 dB in its first 5 ms, then −40.0, −39.6, −41.0, −41.3 and −41.6: no onset peak), so two sounds of about equal level add up to about +2.7 dB. The FOOT alone already steps by up to 2.6 dB between 5 ms windows over the 30 ms before.
- **The FOOT is still choked by its own close.** With a splash, the FOOT chick stays as it was, and the ring after it is the splash's.

## Sizzle chain

A bead chain resting on the ride, on six presets: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH, RAVEN and 24" EXTRA PAPERTHIN RIDE. The owner approved the sound by ear on 2026-11-26 from the project session's prototype. #81 built it on five presets; it was never merged, and the attempt on 20" MEDIUM NOVA RIDE was shelved when its "off is off" cases failed (decision 32). This section is the port onto today's engine (2026-12-04, live-engine decision 34). The owner's decisions for the port:
- The chain's eight values stay tuning values, not host parameters (`docs/TUNING.md`, "Sizzle chain").
- Its defaults are #81's except EDGE DRIVE (+4 dB, was +6) and VELOCITY EFFECT (1.25, was 1.00).
- It is off by default on all six, and off it plays exactly as without it.

It is switched on and off on the TUNING page (its SIZZLE CHAIN group), per preset, and saved with the session (`chain_<preset id>`, written only while on; none: off). On, the ride sizzles and is damped slightly. The chain is drawn on the cymbal (`docs/UI_SPEC.md`, section 6 and "Sizzle chain beads").

### What the captures showed

The project session measured the owner's captures of two sizzle cymbals, a 22″ and a 20″ (the captures never enter the repo):

- **It keeps the top end alive.** Without a chain a ride's top (above 5 kHz) dies 20–30 dB under its low end by 2 s; with one it stays level with the low end through the decay.
- **It follows plate displacement.** Bow and edge sizzle alike against displacement (within about 2 dB), not against low-band loudness (a 13 dB spread).
- **It stops at a fixed plate movement**, whatever the velocity.
- **It sounds on the cymbal's own resonances**, with a random flicker in time with the plate's swing.

### The model (`plugin/dsp/SizzleChain.h/.cpp`, inside each cymbal's `FastEngine`)

- **The drive, per strike.** Its displacement `disp_s(t)` is the root sum of squares of its modes under 1 kHz, each amplitude (the strike's coupling of the mode) weighted by 300 Hz / f, from the amplitudes and decay rates analytically (the onset ramps ignored). Its drive is `d_s(t) = W(position) · (v / 0.9)^VELOCITY EFFECT · disp_s(t) / disp_s(0.5 s)`.
  - `W` is linear in dB in the strike's position between EDGE DRIVE (0.0), BOW DRIVE (0.5) and BELL DRIVE (1.0), whatever the row's name, with one exception: 20" THIN FLAT RIDE's CENTER rows (at 1.0) count as the bow, 0.5 (since 2026-12-05; "The damping by strike position" below).
  - `v` is the velocity as the engine gets it.
  - Each strike is kept as a record (up to 32; then the weakest is replaced): its low modes' weighted squared amplitudes over its displacement² at 0.5 s, and their decay per block. The weights are applied when the drive is summed, so new settings act on ringing strikes too.
- **The total and the gate**, every 32 samples: `D = sqrt(Σ d_s²)`, `g = clamp((20 log10 D − STOPS AT) / 6 dB, 0, 1)`; linear across the 32 samples.
- **The swing.** `u(t)` is the plate's displacement waveform from its 16 largest low modes (by the bake's coupling × 300 Hz / f), each strike adding its own amplitudes and phases scaled as its drive; over its own RMS, clipped to ±3. `r(t)` is white noise through a 2nd-order Butterworth low-pass at 60 Hz, scaled to mean 1 and standard deviation 0.45 and clipped at 0 (25 Hz and 0.7 until 2026-12-19; "Finer, higher sizzle" below). The envelope is `env = D · g · max(0, 1 + SWING · u · r) / sqrt(E[max(0, 1 + SWING · u · r)²])`: the swing factor has mean square 1, so SWING changes the flicker but not the level (#81's level fix). The chain's drawing takes the factor as it is (`envelope()`).
- **The sizzle** rings on the preset's own modes from 3.5 to 16 kHz, a resonator each, 4 at a time in float SIMD. Re-measured on today's bakes:

  | Preset | Resonators | Of its modes |
  |---|---|---|
  | 20" MEDIUM NOVA RIDE | 1119 | 2304 (its 34 edge-only modes are under 1 kHz) |
  | 20" THIN FLAT RIDE | 397 | |
  | 20" PAPERTHIN RIDE | 297 | |
  | 22" SWISH | 291 | |
  | RAVEN | 384 | |
  | 24" EXTRA PAPERTHIN RIDE | 395 | |

  The five #81 presets have the same sets as then (the refits moved no frequency).
  - Each resonator has `t60 = min(its t60 under the damping's first term, 0.6 s)`, a fixed Rayleigh (σ = 1) weight and the engine's own left and right gains for the mode (with the stereo values), so the sizzle sits where the cymbal does.
  - One white noise × `env`, the same for both channels, excites them all, from the chain's own seeded generator (xorshift128+, the bake's `chain.seed`), so nothing else's draws move.
  - DOUBLETS' twins (decision 27) are left out of the resonators and the swing, so the sizzle and its random weights are the same whatever DOUBLETS is. They are in the drive: a parent and its twin share the parent's energy, so the drive is the same with or without them.
- **Level and colour.** At `env = 1` (on average: at `D · g = 1`) each third-octave band's power (mono mean of L and R, before the output gain, which the sizzle then passes through as the cymbal does) is `C_b · ref_ms · SIZZLE LEVEL`. The per-mode gains are set analytically from each resonator's response to white noise; within a band the modes follow `C(f)` interpolated in dB and their weights. `C_b`: 4 kHz −16.6, 5 kHz −10.4, 6.3 kHz −9.6, 8 kHz −10.1, 10 kHz −10.7, 12.5 kHz −10.7, 16 kHz −12.8 dB; none below 3.5 kHz. That is the 22″ capture's levels (approved level included: −12.1, −7.4, −8.1, −10.1, −12.2, −13.7, −17.3 dB, the table until 2026-12-19) tilted up 1.5 dB per band around 8 kHz ("Finer, higher sizzle" below).
- **`ref_ms`** is the preset's mean square of the output's 40–1000 Hz band (4th-order Butterworth, mono mean of L and R) over 0.3–1.0 s after a lone BOW strike at velocity 0.9 with the chain's damping on and HIT VARIATION off, before the output gain. `tools/cymbalis_trims --chain-ref` measures it in memory with the plugin's engine, and `tools/set_chain_ref.py` stores it in the bake's `chain` block, with the seed from `--init` (`docs/BUILDS.md`, "Sizzle chain"). Re-measured on today's bakes:

  | Preset | `ref_ms` |
  |---|---|
  | 20" MEDIUM NOVA RIDE | 0.000924255 |
  | 20" THIN FLAT RIDE | 0.000302972 |
  | 20" PAPERTHIN RIDE | 0.00161049 |
  | 22" SWISH | 0.00242915 |
  | RAVEN | 0.000753723 |
  | 24" EXTRA PAPERTHIN RIDE | 0.000487106 |

- **Damping.** With the chain on, every strike's modes take `t60 / (1 + s · (d − 1))`, `d = 1 + DAMPING · (f / 4 kHz)^1.5 + DAMPING · g`, `g` the gate ("The bounce damping" below) and `s` the strike's share by where it lands, 0.25 at the edge to 0.5 from the bow on ("The damping by strike position" below; both since 2026-12-05). With 0.35, the first term alone: about −2 % below 1 kHz, −6 % at 2 kHz, −20 % at 5 kHz and −41 % at 10 kHz at the bow and the bell, −1 %, −3 %, −11 % and −26 % at the edge; with the gate open both terms: −16 %, −19 %, −30 % and −46 % at the bow and the bell, −9 %, −11 %, −17 % and −30 % at the edge. (At the full share, as on #105 before: −4 %, −11 %, −33 %, −58 %; −28 %, −32 %, −46 %, −63 %.)
  - **It follows the switch** (#81, the owner, 2026-11-27): switched on, every ringing strike takes it; switched off, every one loses it, per mode: `epsK_on = (oscWash + epsK) · damp − oscWash`, `epsK_off = (oscWash + epsK_on) / damp − oscWash`. A new DAMPING while on, or a step of the gate, moves them all alike. Each component knows whether it carries the damping (`chainDamped`), so a strike made between the switch and the point where it applies is left as struck.
  - It is a rate change only: the strikes keep everything else. It applies at the next strike (after its rebase, before it can join or merge two) or the next free-phase control point (at most one control block: 2.5 ms at 48 and 96 kHz, 2.9 ms at 44.1 kHz, the six presets' 20 ms frame divided), where the decay so far is in the amplitudes, so there is no step (`FastEngine::applyChainDamping`). A strike made while on is damped from its start; so is the energy cascade's component.
  - The chain's drive records keep the decay rates their strike started with under the first term (the drive's modes are under 1 kHz, where the first term is at most 4 %); the gate's term doesn't reach them.
  - **Where it reaches an envelope strike.** EDGE on all six, and 20" MEDIUM NOVA RIDE's BOW2, are envelope strikes: in their window (9.2 s on RAVEN to 30 s on 20" THIN FLAT RIDE) their level follows their band envelope, so a rate reaches them there only through the in-frame decay where the 20 ms frame restart is on, and fully in their ring after the window (as on #81). Since 2026-12-05 both terms also reach them in the window through their coupling E ("The bounce damping").
  - **With decisions 29–31, MERGE FADE and DOUBLETS** (below).
- **Switching.** The sizzle fades in or out over 50 ms. Its drive is tracked whether the chain is on or off, so a ride already ringing sizzles at once. Switched off, its envelope freezes for the fade at the drive and gate it had at the switch (`D · g`, the envelope's RMS; #81, the owner, 2026-11-27), so strikes made in the fade add nothing to the sizzle. Off and faded, it adds nothing; its resonators are cleared then (no ring-out), or after 1.2 s with nothing going in.

The defaults are the same on all six presets: SIZZLE LEVEL 0 dB, EDGE DRIVE +4 dB, BOW DRIVE 0 dB, BELL DRIVE −10 dB, VELOCITY EFFECT 1.25, STOPS AT −28 dB, SWING 1.20, DAMPING 0.35.

### The port onto today's engine

What changed in the engine since #81, and how the chain fits each:

- **SHARED BLOOM** is gone (decision 33), so the chain has nothing to do with it. #81's bloom paths (a joined strike taking or losing the damping) are not ported.
- **Decision 29, the edge tail.** A per-mode gain over time inside an edge strike's bands. The damping is a rate on the component, the tail a gain on the envelope; they multiply and don't interact.
- **Decision 30, the window's end.** The ring continues from what the strike plays at its window's end. From there it decays at its component's rate, damped or not as the component carries it at that moment.
- **Decision 31, the forced merge's hand-over.** The handed-over envelope strikes ring from what they play, at their own rates, which carry the damping exactly as the component's do.
- **`mergeComponents`** takes the energy-weighted mean of the two components' per-mode rates (`epsK`). The two always carry the same damping, because the switch reaches every ringing strike before a strike can merge two (`strike()` applies a pending change after its rebase). So the merged rate is damped exactly when both were.
- **MERGE FADE** (on, a test). Its spares are components of the pool (`components_` past the pool's own slots), so the switch reaches them as every ringing strike: the spares and the merged component fade over each other at the same damping.
- **DOUBLETS** (decision 27). A twin is a lane of every component (modes `numBaseModes` on), so it takes its parent's damping factor (its per-mode values are its parent's) and loses it with the parent.
- **ZERO START** (on, a test). It sets where a strike's ring starts, not its rate. The chain works with it on and off (the cases below run both).
- **Decision 32, the wander phase.** Every mode's wander phase steps at every control block, ringing or not, so a mode's later phase no longer depends on when it went quiet. That is what failed 20" MEDIUM NOVA RIDE's cases B and F2 on #81 (−57 dB). With it, 20" MEDIUM NOVA RIDE passes them bit for bit: off is off on it too.
- **The 140 dB rule and skip thresholds** are unchanged. The strikes made while on fall under them sooner, being quieter.

### The bounce damping (2026-12-05)

The beads bouncing on the plate take energy from every band while the chain sizzles: the ride's ring is shorter while it sizzles, and the extra damping goes as the sizzle stops. The owner chose it by ear from the project session's prototype (its version C). It has no new tuning value, parameter or key: DAMPING sets both terms, and DAMPING 0 is no damping at all.

Since "The damping by strike position" below, each strike takes a share `s` of what this section describes (`(d − 1)` scaled by `s`); this section's figures are at the full share, as on #105's head 31e3cb7.

- **The divisor.** With the chain on, mode k's t60 divisor is `1 + DAMPING (f_k / 4 kHz)^1.5 + DAMPING g`. `g` is the chain's gate at each free-phase control point, rounded to 0.02 (`chainGate_`).
  - **Read where it is.** Before reading it, the engine brings the chain up to that sample: the stick clicks and the chain are added to the span up to the control point (`FastEngine::chainCatchUp`), then the rest at the span's end, in the same order as before. So the gate read there is the gate at that sample whatever the host's block size; the chain's output is the same sample for sample. The chain's drawing envelope (`envelope()`) is still the mean over the span (the host block, or from one MIDI event to the next), now summed over the pieces it is processed in (`beginSpan`).
  - **Ringing strikes** move to the new divisor when `g` has moved by 0.01 or more since the last time (`chainGateStep` queues `applyChainDamping`, which re-damps every component with `chainDampComponent`): a rate change where the decay so far is in the amplitudes, as a new DAMPING, so no step. A gate falling from 1 to 0 re-damps 50 times; one step moves a rate by at most 0.02 DAMPING / divisor (0.7 % at 0.35).
  - **New strikes** take the divisor in force (`chainDamp_`).
- **What keeps the first term only:** the drive (its records' rates, as before), and the resonators' ring time (their t60 under the first term, at most 0.6 s). `ref_ms` and the band levels are unchanged: every sizzle figure under "Levels" below is as on #105's head; only the cymbal's own level under the sizzle moves.
- **Envelope strikes.** In their window a rate can't reach their level, so their coupling takes the extra decay: per control block `E_k × exp(−(factor_k − 1) λ_k × K / SR)`, `λ_k = ln 1000 / T60_k` the mode's own decay rate (`−negLambda_`), `factor_k` the divisor above (`chainEnvRates`, `chainEnvAdvance`).
  - Played smoothly: the kernel that plays a block takes the block's factor at its end (`sumBlock`'s `x1`), and E takes it at the control point, so there is no step at a block's end. At a rebase or a strike between control points, E takes the part of the block since the last one, and the rebase's envelope share takes it as the kernel would play it.
  - **The hand-overs carry it:** the window-end hand-over (decision 30) and the forced merge's (31) start the ring from what the strike plays, E as it is. Twins take their own mode's factor; MERGE FADE's spares are components and take it as every one. A strike still pending at a free phase's start gets E = B there and loses from then on.
  - **The edge tail** (decision 29) is a gain inside the band envelope, which multiplies E: it takes the decay with E, with nothing separate, and its level bound (`emax · E`) falls with it.
  - **Already so before, and in the prototype:** the in-frame decay of an envelope strike uses its chain-damped rate (`epsK`) and restarts every 20 ms frame where the frame restart is on. So within a frame the chain deepens the frame's sawtooth by `8.686 (factor − 1) λ × 20 ms` dB: about 0.2 dB for a 2 s mode below 1 kHz with the gate open, more on short high modes (the frame restart itself gives `8.686 λ × 20 ms` there with no chain). Reported, not changed.
- **Switching** (#81's rules): off takes both terms off every component at the next strike or control point; what E lost stays lost, and E loses no more. On, envelope strikes start losing from the control point where it applies.
- **Off is the code before it.** The two loops that play the envelope strikes' share (`sumBlock`, `addEnvelopeShare`) take the chain as a template argument, so with the chain off they are the loops from before, instruction for instruction. With a test inside the loop instead, the arm64 build (`-ffp-contract=fast`) no longer fused the sums' multiply-adds, and NOVA RIDE bow shoulder v2's sequences, chain off, differed from `main` at −122 dB re the peak on CI's Mac (x86 has no fused multiply-add in this build, so it didn't show there). Checked in the arm64 assembly (clang 18, the plugin's flags): the chain-off instantiations' floating-point instructions are the old ones, register for register.

**Measured** (in memory, 44.1 kHz, DAMPING 0.35, a lone strike at velocity 0.9 at the row's position, HIT VARIATION as baked; level with the chain on against off, L + R power, below 1 kHz / 1–3.5 kHz, at 0.3–0.8 s and 1.3–2.8 s after the hit; #105's head gave 0.0 dB on EDGE everywhere):

| Preset | EDGE 0.3–0.8 s | EDGE 1.3–2.8 s | BOW 0.3–0.8 s | BOW 1.3–2.8 s (#105's head) |
|---|---|---|---|---|
| 20" THIN FLAT RIDE | −1.5 / −4.3 | −4.0 / −9.5 | −1.5 / −3.3 | −4.1 / −6.7 (−0.2 / −2.0) |
| 20" PAPERTHIN RIDE | −1.9 / −3.8 | −7.3 / −11.8 | −2.0 / −3.4 | −5.3 / −10.5 (−0.2 / −2.5) |
| 20" MEDIUM NOVA RIDE | −10.1 / −8.0 | −16.9 / −13.8 | −2.1 / −3.4 | −7.1 / −9.3 (−0.5 / −1.6) |
| 22" SWISH | −1.2 / −3.0 | −4.1 / −7.7 | −1.2 / −2.2 | −3.9 / −6.4 (−0.2 / −1.5) |
| 24" EXTRA PAPERTHIN RIDE | −2.7 / −4.2 | −7.3 / −10.2 | −1.9 / −2.7 | −4.5 / −6.8 (−0.2 / −2.1) |
| RAVEN | −4.2 / −9.2 | −9.5 / −19.5 | −1.6 / −3.7 | −5.4 / −9.2 (−0.3 / −2.0) |

The prototype's table is at DAMPING 0.5. EDGE at 0.5 here against it (0.3–0.8 s; 1.3–2.8 s): 20" THIN FLAT RIDE −2.0 / −5.7; −5.4 / −11.8 (prototype −2.3 / −4.2; −6.0 / −10.0), 20" PAPERTHIN RIDE −2.7 / −5.4; −10.1 / −16.1 (−2.6 / −4.5; −8.2 / −13.8), 20" MEDIUM NOVA RIDE −11.9 / −9.6; −19.9 / −15.0 (−10.2 / −9.2; −16.7 / −14.8), 22" SWISH −1.7 / −4.2; −5.6 / −10.5 (−1.6 / −3.5; −5.0 / −8.9), 24" EXTRA PAPERTHIN RIDE −3.5 / −5.6; −9.5 / −13.5 (−3.4 / −5.4; −8.3 / −12.0), RAVEN −5.4 / −11.7; −12.1 / −24.0 (−4.7 / −8.6; −10.7 / −20.0). Within 4.0 dB, mostly deeper here, most on RAVEN from 1 to 3.5 kHz late (−24.0 against −20.0). The prototype read the gate where the chain had last been processed and took E's decay in a step at each control point; here the gate is read at its sample and the decay is smooth. 20" MEDIUM NOVA RIDE takes the most, as in the prototype: its modes' own T60s are shorter, so the same factor takes more.

**After a crash** (the prototype's ride: 14 BOW strikes 0.3 s apart at 0.75 / 0.55, position 0.5, then EDGE 1.0 at 0.0 at 5 s; times from 5 s to the last 50 ms window above the peak − 20 / − 40 dB, full band, in brackets below 3.5 kHz (4th-order low-pass); 8.00: not reached in 8 s):

| Preset | Off | #105's head | This |
|---|---|---|---|
| 20" THIN FLAT RIDE | 1.32 / 5.24 (1.09 / 5.25) | 1.87 / 6.48 (1.09 / 5.25) | 1.85 / 5.96 (0.88 / 3.89) |
| 20" PAPERTHIN RIDE | 1.66 / 4.78 (1.65 / 4.78) | 2.21 / 5.19 (1.65 / 4.82) | 2.13 / 5.12 (1.14 / 3.16) |
| 20" MEDIUM NOVA RIDE | 1.77 / 4.15 (2.09 / 4.33) | 1.68 / 3.98 (2.07 / 4.32) | 1.33 / 2.99 (1.19 / 2.70) |
| 22" SWISH | 3.32 / 8.00 (3.58 / 8.00) | 4.26 / 8.00 (3.58 / 8.00) | 4.23 / 8.00 (2.64 / 7.29) |
| 24" EXTRA PAPERTHIN RIDE | 2.35 / 5.33 (2.34 / 5.36) | 2.36 / 5.77 (2.34 / 5.36) | 1.70 / 5.56 (1.51 / 3.53) |
| RAVEN | 2.07 / 5.28 (2.13 / 5.60) | 2.16 / 5.17 (2.13 / 5.57) | 1.71 / 4.82 (1.25 / 3.33) |

The prototype's 20" MEDIUM NOVA RIDE: off 1.92 / 4.28 s, #105's chain 1.73 / 3.98, version C 1.37 / 3.12. Where the sizzle carries the tail (20" THIN FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH) the full band hardly moves from #105's head, and can stand longer than with the chain off; the damping shows below 3.5 kHz, as the prototype found on 20" THIN FLAT RIDE.

**No clicks.** Ten BOW strikes 0.3 s apart (velocities v and 0.7 v, v 0.85 and 0.4), then 9 s with none, chain on: the gate opens, then falls from 1 to 0 in 50 re-damps. Against the same with the gate's term held (no re-damp), at the same samples, within 64 samples of each re-damp: the largest sample-to-sample step within 4 % of the held one's and the largest second difference within 1 %, on all six at 44.1 and 96 kHz (`FastEngine` with a probe hook, in memory; not in the repo).

### The damping by strike position (2026-12-05)

After playing the bounce damping, the owner: "Too much damping now"; the bow about half of it, the edge 75 % less; and 20" THIN FLAT RIDE's CENTER rows need both the bow's damping and its sizzle. No new tuning value, parameter or key: DAMPING 0 is still no damping at all.

- **The share.** Each strike takes a share `s` of the chain's damping: mode k's divisor is `1 + s (d_k − 1)`, `d_k = 1 + DAMPING (f_k / 4 kHz)^1.5 + DAMPING g` the divisor above. `s` is 0.25 at position 0.0, rising linearly to 0.5 at 0.5, and 0.5 from there to 1.0: the bell takes the bow's half until the owner says otherwise (`FastEngine::chainScale`, its two anchors `kChainScaleEdge` and `kChainScaleBow`). So the bow and the bell take half, the edge a quarter.
  - **Where it applies:** a strike's rates (`epsK`) at the strike, at switch-on and at every re-damp (`chainDampComponent`, which takes the old divisor off and puts the new one on at the component's own `s`), each strike keeping its own share; and the envelope strikes' coupling, `E_k × exp(−s (d_k − 1) λ_k × K / SR)` per control block (`Component::chainX`, from `chainEnvLn_`, the extra decay at the full share).
  - **Per mode, per component** (`Component::chainS`). A merge (forced, settled, MERGE FADE's spares, the hand-overs) weights the two components' `s` by each mode's energy, as it weights `epsK`, so the merged rate keeps each strike's share in proportion. The merge's own arithmetic is unchanged: `s` is merged in a loop of its own, before it. DOUBLETS' twins are lanes of their parent's component, so they take its `s`.
  - **BLEND POSITION:** the position played, so a blend between EDGE and BOW takes the share in between.
  - **The energy cascade's component** (amount 0 on all six) takes the bow's 0.5: its energy was struck nowhere in particular (the owner to confirm).
- **Unchanged:** the resonators' ring time (the first term at the full share, at most 0.6 s), the drive's records and so the gate (the first term only, as before), `ref_ms`, and DAMPING 0.
- **20" THIN FLAT RIDE's CENTER rows count as the bow, for the chain only.** Its slots `CENTER` and `CENTER_SHOULDER` (articulations `center` and `center_shoulder`, position 1.0) take position 0.5 for the chain: BOW DRIVE's weight and `s` 0.5 (`cymbalis::chainCountsAsBow` in `Bake.h`, decided by the articulation, not the preset). Everything else about them is unchanged. No other preset has those articulations.

**Measured** (in memory, 44.1 kHz, DAMPING 0.35, a lone strike at velocity 0.9 at the row's position, HIT VARIATION as baked; level with the chain on against off, L + R power, dB below 1 kHz / 1–3.5 kHz; #105's head 31e3cb7 → this; a probe build in memory, not in the repo):

| Preset | Row | 0.3–0.8 s: head → this | 1.3–2.8 s: head → this |
|---|---|---|---|
| 20" THIN FLAT RIDE | EDGE | −1.5 / −4.3 → −0.5 / −1.4 | −4.0 / −9.5 → −1.3 / −3.4 |
| 20" THIN FLAT RIDE | BOW | −1.5 / −3.3 → −0.8 / −1.7 | −4.1 / −6.7 → −2.1 / −3.6 |
| 20" THIN FLAT RIDE | CENTER | −1.5 / −3.2 → −0.8 / −1.6 | −3.9 / −6.5 → −2.0 / −3.6 |
| 20" PAPERTHIN RIDE | EDGE | −1.9 / −3.8 → −0.5 / −1.1 | −7.3 / −11.8 → −2.1 / −3.4 |
| 20" PAPERTHIN RIDE | BOW | −2.0 / −3.4 → −1.0 / −1.7 | −5.3 / −10.5 → −2.7 / −5.2 |
| 20" PAPERTHIN RIDE | BELL | −2.2 / −4.0 → −1.1 / −2.0 | −6.5 / −11.9 → −3.4 / −6.2 |
| 20" MEDIUM NOVA RIDE | EDGE | −10.1 / −8.0 → −4.8 / −4.3 | −16.9 / −13.8 → −10.1 / −8.0 |
| 20" MEDIUM NOVA RIDE | BOW | −2.1 / −3.4 → −1.1 / −1.7 | −7.1 / −9.3 → −3.6 / −4.9 |
| 20" MEDIUM NOVA RIDE | BELL | −2.1 / −4.8 → −1.1 / −2.5 | −7.1 / −11.8 → −3.6 / −6.1 |
| 22" SWISH | EDGE | −1.2 / −3.0 → −0.4 / −0.8 | −4.0 / −7.7 → −1.2 / −2.1 |
| 22" SWISH | BOW | −1.2 / −2.2 → −0.6 / −1.1 | −3.9 / −6.3 → −2.0 / −3.3 |
| 22" SWISH | BELL | −1.2 / −2.3 → −0.6 / −1.2 | −3.9 / −7.0 → −2.0 / −3.6 |
| 24" EXTRA PAPERTHIN RIDE | EDGE | −2.7 / −4.2 → −0.9 / −1.4 | −7.3 / −10.2 → −2.5 / −3.4 |
| 24" EXTRA PAPERTHIN RIDE | BOW | −1.9 / −2.7 → −1.0 / −1.4 | −4.5 / −6.8 → −2.3 / −3.5 |
| 24" EXTRA PAPERTHIN RIDE | BELL | −2.2 / −3.5 → −1.1 / −1.8 | −5.0 / −8.3 → −2.6 / −4.4 |
| RAVEN | EDGE | −4.2 / −9.2 → −1.5 / −3.3 | −9.5 / −19.5 → −3.5 / −8.2 |
| RAVEN | BOW | −1.6 / −3.7 → −0.8 / −1.9 | −5.4 / −9.2 → −2.7 / −4.7 |
| RAVEN | BELL | −1.9 / −4.3 → −1.0 / −2.3 | −5.2 / −9.9 → −2.6 / −5.1 |

- **The bow and the bell** lose half of what they lost (0.49 to 0.55 of the dB).
- **The edge** loses 0.27 to 0.59 of it, not a quarter. Each mode's extra decay is exactly a quarter of what it was, but a band's loss in dB is not linear in the share: the modes the damping takes most fall away first, and what is left is the ones it takes least, so a quarter of the damping takes more than a quarter of the dB, most where the band's modes decay at the most different rates (20" MEDIUM NOVA RIDE). Checked: #105's head with DAMPING at a quarter, 0.0875, gives EDGE within 0.1 dB of this (20" THIN FLAT RIDE −0.5 / −1.3; −1.3 / −3.4, 20" MEDIUM NOVA RIDE −4.7 / −4.2; −9.9 / −8.0, 24" EXTRA PAPERTHIN RIDE −0.9 / −1.3; −2.5 / −3.3, RAVEN −1.5 / −3.3; −3.5 / −8.2), and at half, 0.175, BOW alike. The rest is the gate: there the drive's first term is scaled too, here it isn't.
- **20" THIN FLAT RIDE's CENTER** takes BOW's damping, within 0.05 dB (it took the full share, as BOW did, on the head).

**After a crash** (a lone EDGE at 1.0, position 0.0; times to the last 50 ms window above the peak − 20 / − 40 dB, full band, in brackets below 3.5 kHz (4th-order low-pass)):

| Preset | Off | #105's head | This |
|---|---|---|---|
| 20" THIN FLAT RIDE | 1.35 / 4.39 (1.01 / 4.41) | 2.59 / 6.53 (0.91 / 3.57) | 2.59 / 6.53 (0.97 / 4.35) |
| 20" PAPERTHIN RIDE | 1.59 / 4.91 (1.56 / 4.93) | 2.61 / 5.40 (1.37 / 3.80) | 2.61 / 5.40 (1.52 / 4.44) |
| 20" MEDIUM NOVA RIDE | 1.42 / 3.76 (1.57 / 3.98) | 1.11 / 2.85 (1.04 / 2.33) | 1.22 / 2.92 (1.23 / 2.95) |
| 22" SWISH | 3.17 / 11.81 (3.63 / 12.00) | 5.12 / 9.56 (2.64 / 8.26) | 5.11 / 10.32 (3.36 / 11.74) |
| 24" EXTRA PAPERTHIN RIDE | 2.34 / 5.29 (2.34 / 5.38) | 1.84 / 5.84 (1.53 / 3.57) | 2.10 / 5.59 (2.07 / 4.71) |
| RAVEN | 1.93 / 5.89 (2.11 / 6.59) | 2.06 / 4.85 (1.10 / 3.42) | 2.06 / 4.85 (1.40 / 4.78) |

The full band is mostly the sizzle, which this doesn't change (on 20" THIN FLAT RIDE, 20" PAPERTHIN RIDE and RAVEN to the 0.01 s). Below 3.5 kHz the ring comes back most of the way to the chain off: 20" THIN FLAT RIDE 4.35 s to −40 dB (off 4.41, head 3.57), 22" SWISH 11.74 (12.00, 8.26), RAVEN 4.78 (6.59, 3.42).

**20" THIN FLAT RIDE's CENTER** with the chain on (`run.sh --chain`): sizzle at 0.9 −56.4 → −46.4 dB, BOW −48.3 dB; at 0.5 −62.8 → −52.8 dB, BOW −54.6 dB; its gate shuts at 5.37 s (was 3.01) and 3.79 s (1.82), BOW's at 5.90 and 4.28. So CENTER takes the bow's drive weight but sizzles 1.9 dB over BOW, not within the 1 dB the task asked: the drive is the strike's own low modes over their displacement at 0.5 s (normalised there, so the two are equal at 0.5 s), and the shape around it is the strike's: CENTER's falls faster than BOW's on this cymbal, so it is higher before 0.5 s, and its gate shuts sooner. A difference in the strike's own modes, not in the weight; the check reports it and fails above 3 dB. Every other row's sizzle and gate time is unchanged (below).

**No clicks.** The largest second difference within 64 samples after each event over the largest within 64 samples before it, against #105's head, on all six (in memory, 44.1 kHz): the gate's re-damps after ten BOW strikes (47–50 of them per preset, from 3.2 s, no strike near) 1.47–1.88, the same on both; the switch off and on at 2.05 s while they ring 0.80–1.21 (head 0.79–1.16); the merges in a dense roll of EDGE (`s` 0.25) and BOW (0.5) 50 ms apart, the 24 strikes made with the pool full, 1.22–2.75 (head 1.18–2.93), under the strikes' own (1.47–9.43).

**Off is off.** No new write reaches the cymbal: `s` only scales the two the chain already makes (a strike's rates and an envelope strike's E), both only while it is on, and taking the damping off at the switch divides by the same `1 + s (d − 1)` it multiplied by. (A component merged while on from strikes of different shares comes back to within a second-order difference, `w_a w_b (s_a − s_b)(ε_a − ε_b)(d − 1)`, the weights normalised: a merge of strikes made while on, already part of guarantee 2's residual.) `chainS` and `chainX` are written on the six bakes with a chain block whether it is on or off, and read only by those two. Checked:
- **Identity** (`tools/cymbalis_identity/run.sh`, against `main`, ffce584): 80 of 80 cases bit for bit, the six presets with a chain block included.
- **The arm64 build** (clang 18, the plugin's flags, generic and `-mcpu=apple-m1`): the chain-off instantiations of `sumBlock` and `addEnvelopeShare` have the same floating-point instructions as #105's head, and `mergeComponents`' and `strike()`'s old floating-point sequences are kept in order inside the new ones (the added work is separate). `computeBandRef`'s plain multiplies are vectorised differently (a member of the engine moved): no fused multiply-add changed.
- **`CymbalisChainOff`:** the reduced set 66 of 66, the full set 1,914 of 1,914 with case D's controls at the full share; case D's residual is lower than on #105's head on every preset ("Criteria changed in the port", "Results").

**Cost:** below, under "Cost".

### Finer, higher sizzle (2026-12-19)

The owner, on 20" THIN FLAT RIDE: the sizzle "sounds mostly correct", but like larger, lighter beads than the small metal beads it imitates, "like not enough is making contact"; it should be denser while still random, and a little higher in pitch, with the chain's behaviour and tuning values kept. From the project session's renders (now; SWING 0.6; a finer flutter; the finer flutter, higher; two versions made of separate impacts), the owner chose **"finer flicker, higher"** as the change for the chain on every preset that has one.

- **The flutter** `r(t)` (above, "The swing"): low-pass 60 Hz (was 25), standard deviation 0.45 (was 0.7). Faster and shallower: many small contacts instead of fewer large ones. `swingMeanSquare` uses the same 0.45, so SWING still changes the flicker and not the level. `kFlutterHz` and `kFlutterSd` in `plugin/dsp/SizzleChain.cpp`.
- **The colour** `C_b` (above, "Level and colour"): the 22″ capture's levels tilted up 1.5 dB per third octave around 8 kHz. 4 kHz −4.5, 5 kHz −3.0, 6.3 kHz −1.5, 8 kHz 0, 10 kHz +1.5, 12.5 kHz +3.0, 16 kHz +4.5 dB. `tools/cymbalis_identity/check.cpp` holds the same table for its calibration check.
- **Unchanged:**
  - the drive and its weights by position and velocity, and the gate (STOPS AT);
  - the swing's waveform `u(t)`, the resonators (the same modes, Rayleigh weights and t60 cap), and the seed;
  - the bounce damping and the damping by strike position;
  - `ref_ms`, the switch and its 50 ms fade, and off is off;
  - the eight tuning values: the same keys, ranges and defaults.
- **What it does** (20" THIN FLAT RIDE, BOW at 0.9, 1-3 s after the hit, 5-16 kHz):
  - level −54.6 dB against −54.2 before;
  - 10 ms frames more than 6 dB under their median: 1.0 % against 5.5 % (chain off: 29 %);
  - bands 4-5.6 kHz −3.6 dB, 5.6-8 kHz −1.7, 8-11 kHz +1.2, 11-16 kHz +3.3.

  The scratch build that made the chosen render plays the same as this change, bit for bit.
- **Checks:**
  - `tools/cymbalis_identity/run.sh --chain` passes on all six presets; each band's calibration is within 1.4 dB of the new table.
  - `CymbalisChainOff` passes, 66 of 66 cases.
  - `cymbalis_bench --chain --doublets 100` on 20" THIN FLAT RIDE: 11.2 % of one core at 48 kHz and 17.6 % at 96 kHz (before: 10.9 % and 17.6 %).
- **What differs in processor identity:** only cases with the chain on (`chain`, `session/ref_chain`).
- **The chain's drawing:** the beads' lift follows the chain's envelope (`docs/UI_SPEC.md`, "Sizzle chain beads"), so they flutter a little faster and less deeply. No UI code changes.
- **Merge impact for Modalis:** the kit's cymbals play this engine, so a kit cymbal with its chain on sizzles the same way once Modalis takes `plugin/dsp/SizzleChain.cpp`. Nothing else changes.

### Levels at the defaults (in memory, 2026-12-04)

`tools/cymbalis_identity/run.sh --chain` (`check.cpp`'s `--chain`, no audio written). The sizzle alone is chain on minus chain on with the sizzle muted, which keeps the damping. Mono mean, dB re full scale after the output gain, 0.3–0.8 s after a lone strike, HIT VARIATION off, velocities 0.9 / 0.5:

Re-measured with the bounce damping (2026-12-05): every sizzle level, gate time, calibration figure and switching figure below is as before, to the 0.1 dB and 0.01 s shown (the right channel's trace after switching off: 20" MEDIUM NOVA RIDE −101 dB). The sizzle is chain on minus chain on muted, and the drive keeps the first term only, so the bounce damping doesn't reach it. Only the cymbal's own sound under it moves: its level at 0.3–0.8 s, at EDGE 0.9, −36.6 → −39.9 dB on 20" PAPERTHIN RIDE, −35.5 → −44.1 on 20" MEDIUM NOVA RIDE, −32.1 → −37.0 on 24" EXTRA PAPERTHIN RIDE, −36.8 → −43.9 on RAVEN, −40.1 → −45.1 on 20" THIN FLAT RIDE, −32.3 → −35.3 on 22" SWISH; and its stereo (below).

Re-measured with the damping by strike position (2026-12-05): the same, except 20" THIN FLAT RIDE's CENTER, which takes BOW's drive weight: −56.4 → −46.4 dB at 0.9 and −62.8 → −52.8 at 0.5, 1.9 dB over BOW at both (the check reports it; it fails above 3 dB), its gate shutting at 5.37 / 3.79 s (was 3.01 / 1.82). The cymbal's own level under the sizzle, at EDGE 0.9, comes back most of the way: −37.6 dB on 20" PAPERTHIN RIDE, −40.3 on 20" MEDIUM NOVA RIDE, −33.6 on 24" EXTRA PAPERTHIN RIDE, −39.4 on RAVEN, −41.9 on 20" THIN FLAT RIDE, −33.2 on 22" SWISH.

| Row | 20" THIN FLAT RIDE | 20" PAPERTHIN RIDE | 20" MEDIUM NOVA RIDE | 24" EXTRA PAPERTHIN RIDE | RAVEN | 22" SWISH |
|---|---|---|---|---|---|---|
| EDGE | −43.1 / −49.8 | −36.9 / −43.3 | −38.8 / −45.0 | −41.8 / −48.2 | −39.6 / −46.3 | −35.5 / −41.8 |
| BOW | −48.3 / −54.6 | −41.0 / −47.4 | −42.6 / −48.9 | −46.2 / −52.6 | −42.8 / −49.2 | −39.6 / −46.0 |
| BELL (20" THIN FLAT RIDE: CENTER, as the bow) | −46.4 / −52.8 | −51.2 / −57.6 | −52.4 / −58.8 | −55.4 / −61.7 | −53.7 / −60.1 | −49.6 / −56.0 |

**Where the defaults miss the prototype's table.** The table has two presets, 20" THIN FLAT RIDE (EDGE −41 / −47, BOW −45 / −52, CENTER −55 / −61) and 20" PAPERTHIN RIDE (EDGE −40 / −45, BOW −44 / −50, BELL −52 / −60).
- **20" THIN FLAT RIDE** is under it on EDGE −2.1 / −2.8 dB and BOW −3.3 / −2.6. CENTER is now 8.6 / 8.2 dB over it, with the bow's drive (the owner, 2026-12-05); with BELL DRIVE it was −1.4 / −1.8.
- **20" PAPERTHIN RIDE** is over it on every row: EDGE +3.1 / +1.7 dB, BOW +3.0 / +2.6, BELL +0.8 / +2.4.
- The two presets' `ref_ms` are now 7.3 dB apart (2.7 dB on #81; in the table the two are 1 dB apart). Their bakes changed since #81 (the refits, decision 29, and 20" THIN FLAT RIDE's data version 3), and `ref_ms` follows the bake's own low band. SIZZLE LEVEL per preset would close it: a tuning value, the owner's call.
- **EDGE over BOW:** 2.9 to 5.2 dB on the six (the table's +4; EDGE DRIVE +4 dB). RAVEN is lowest (3.2 / 2.9), 20" THIN FLAT RIDE highest (5.2 / 4.8).
- **BOW over BELL:** 9.2 to 10.9 dB on the five with a BELL row; 20" THIN FLAT RIDE's CENTER, with the bow's drive, is 1.9 dB over its BOW.
- **0.5 against 0.9:** −6.2 to −6.7 dB on every row of every preset (the table's −5 to −8; VELOCITY EFFECT 1.25).

**When the gate shuts** (BOW at 0.9 / 0.5): 20" THIN FLAT RIDE 5.90 / 4.28 s (the task: about 5.8 s), 20" PAPERTHIN RIDE 4.23 / 3.24 s (about 4.5 s), 20" MEDIUM NOVA RIDE 3.48 / 3.03 s, 24" EXTRA PAPERTHIN RIDE 4.72 / 3.51 s, RAVEN 4.82 / 3.73 s, 22" SWISH 5.94 / 4.43 s. The soft hit stops sooner on every row of every preset (on #81, 20" THIN FLAT RIDE's soft EDGE stopped later; with EDGE DRIVE at +4 dB it no longer does). The sizzle 0.6 s after the gate shuts: 98 to 129 dB under its level at 0.3–0.8 s.

**Calibration per band** (BOW at 0.9, SWING 0, 0.3–0.8 s; measured against `C_b · ref_ms · SIZZLE LEVEL` × the mean `(D · g)²` over the window):

| Preset | 4 kHz | 5 | 6.3 | 8 | 10 | 12.5 | 16 kHz |
|---|---|---|---|---|---|---|---|
| 20" MEDIUM NOVA RIDE | +1.4 | −0.0 | +1.2 | +0.8 | +0.0 | −0.3 | −1.3 |
| 20" THIN FLAT RIDE | +1.0 | +1.2 | +1.8 | +1.0 | +1.6 | +0.1 | +0.0 |
| 20" PAPERTHIN RIDE | +0.3 | −0.6 | +0.8 | +0.3 | +1.3 | +1.0 | +0.8 |
| 22" SWISH | +0.4 | −0.1 | +0.4 | −0.1 | +0.1 | −0.1 | +0.2 |
| RAVEN | +0.2 | +0.3 | −0.1 | −0.5 | +0.4 | +0.1 | −0.7 |
| 24" EXTRA PAPERTHIN RIDE | +0.0 | +0.4 | +0.9 | +0.9 | −0.4 | +0.6 | +0.4 |

Within −1.3 to +1.8 dB, with no tilt; the positive part is the resonators' memory of a falling drive, as on #81.

**Stereo** (BOW at 0.9, 0.3–0.8 s): the sizzle's L/R balance is within 1 dB of the cymbal's own in the same band (3.5–16 kHz) on all six, and its L–R correlation is −0.05 to +0.07. On three presets the cymbal's own BOW correlation there is more than 0.1 away: 20" MEDIUM NOVA RIDE (−0.43 against −0.02), 20" THIN FLAT RIDE (+0.31 against −0.05) and 22" SWISH (−0.17 against −0.00); RAVEN's was too with the bounce damping at the full share (+0.20 against +0.07), and is +0.13 with the share (+0.16 before the bounce damping). The sizzle has one stereo image, from fixed random weights spread over every mode in its band; the cymbal's own high band moves with the strike and rests on fewer, stronger modes.

**Switching** at 1 s while a BOW hit at 0.9 rings, against the sizzle muted and switched alike:
- **Steps:** no sample-to-sample step in the fades larger than the sizzle's own before (switching off) or after (switching on), on all six.
- **After the fade:** after switching off and the 50 ms fade, both channels are bit for bit as the muted one, on all six (2026-12-08). Until then the right one kept a trace of the sizzle in the right-channel high-pass's state (within −102 dB re the peak on 20" MEDIUM NOVA RIDE, 22" SWISH −114, the others −132 to −145; bit for bit from 50 ms after the fade); the plugin has no high-pass since (decision 36).
- **Switching on:** before the switch nothing changes; switched on, it sizzles at once at the level a chain on from the start has, within the swing's flicker (−1.2 to +1.1 dB).

### Cost

`cymbalis_bench` (every slot playing, 20 s, 256-sample blocks, one core of the Linux build machine; the smallest of 5 interleaved runs, 15 on 20" MEDIUM NOVA RIDE), CPU % of one core, the chain off → on:

| Preset | 44.1 kHz | 96 kHz |
|---|---|---|
| 20" MEDIUM NOVA RIDE | 11.86 → 14.69 | 21.48 → 28.15 |
| 20" THIN FLAT RIDE | 5.63 → 6.71 | 9.88 → 12.00 |
| 20" PAPERTHIN RIDE | 4.75 → 5.65 | 8.50 → 10.27 |
| 22" SWISH | 5.66 → 6.29 | 9.87 → 11.78 |
| RAVEN | 4.65 → 5.75 | 8.82 → 10.87 |
| 24" EXTRA PAPERTHIN RIDE | 5.19 → 6.30 | 9.22 → 11.79 |

The chain adds 0.6–1.1 points at 44.1 kHz and 1.8–2.6 at 96 kHz on five presets; on 20" MEDIUM NOVA RIDE, with 1,119 resonators, 2.8 and 6.7. The slowest, 20" MEDIUM NOVA RIDE at 96 kHz with the chain on, is 3.6× faster than real time (`CLAUDE.md`: at least 3×). Off, its resonators don't run, but its swing's 16 modes still turn every sample (so that switched on it swings at once) and each strike is still recorded. Against the same bake without a `chain` block (7 interleaved runs): 20" THIN FLAT RIDE 5.00 → 5.35 % at 44.1 kHz and 8.66 → 9.43 % at 96 kHz, 24" EXTRA PAPERTHIN RIDE 4.92 → 5.06 and 8.49 → 9.18; 20" MEDIUM NOVA RIDE within its runs' noise (11.87 → 11.61, 21.34 → 21.72). So up to about 0.8 points at 96 kHz with the chain off. Turning the swing on only while the chain is on (its state brought forward in closed form at the switch) would remove it; not done, as the port keeps #81's chain. CI runs the bench with the chain on for the six, and the dense block times (`--dense --chain`) with `full_tests`.

**With the bounce damping** (2026-12-05; the same bench, chain on, #105's head (47316c8) → this, measured together in one session, so the head's figures differ from the table above's):

| Preset | 44.1 kHz | 96 kHz |
|---|---|---|
| 20" MEDIUM NOVA RIDE | 12.22 → 11.51 | 23.99 → 21.27 |
| 20" THIN FLAT RIDE | 5.74 → 5.53 | 9.99 → 9.88 |
| 20" PAPERTHIN RIDE | 4.76 → 4.64 | 7.89 → 8.29 |
| 22" SWISH | 5.41 → 5.50 | 9.69 → 9.31 |
| RAVEN | 4.42 → 4.73 | 8.83 → 8.48 |
| 24" EXTRA PAPERTHIN RIDE | 5.06 → 5.01 | 8.99 → 9.09 |

- **Playing:** −0.4 to +0.4 points on five presets, the bench's noise. 20" MEDIUM NOVA RIDE costs less (−0.7 and −2.7): with shorter rates its modes reach the skip test sooner. The slowest, 20" MEDIUM NOVA RIDE at 96 kHz, is 4.7× faster than real time.
- **A re-damp** (`applyChainDamping` over every component in use, a rate per mode): 40 strikes 0.075 s apart over every row, then 9 s with none, 256-sample blocks, the smallest of 5 runs (a timing probe in memory, not in the repo). The gate falls from 1 to 0 in 46–51 re-damps; one costs 372 µs on average on 20" MEDIUM NOVA RIDE at 44.1 kHz (at most 490 µs; 359 and 416 at 96 kHz) and 102–182 µs on the other five (at most 243 µs). Over a gate's fall that is about 19 ms in the 3–6 s it takes (0.5 % of a core at most). In one block it adds to whatever else the block does: at 96 kHz / 64 (667 µs) a block on 20" MEDIUM NOVA RIDE without a strike (121 µs at the median) with a re-damp stays under its budget; with a strike as well it doesn't, as a strike block there already doesn't without one (below).
- **Dense playing** (`cymbalis_bench --dense --chain`, a strike every 24 ms, 3 runs, the smallest per block; 44.1 / 96 kHz × 128 / 64): the block medians move by −11 % to +10 %, the p99s by −7 % to +19 %, the worst blocks by −16 % to +19 %, back and forth between the six presets and four cases, within the runs' spread. The worst blocks are strike blocks; the slowest, 20" MEDIUM NOVA RIDE at 96 kHz / 64, 1,359 → 1,444 µs (204 % → 217 % of its 667 µs budget), already over it on #105's head (the strike's own spike, "Cost of a strike").

**With the damping by strike position** (2026-12-05; the same bench, chain on, #105's head (31e3cb7) → this, measured together):

| Preset | 44.1 kHz | 96 kHz |
|---|---|---|
| 20" MEDIUM NOVA RIDE | 11.78 → 13.86 | 23.19 → 24.14 |
| 20" THIN FLAT RIDE | 5.62 → 6.09 | 10.44 → 9.85 |
| 20" PAPERTHIN RIDE | 4.82 → 4.71 | 8.83 → 9.06 |
| 22" SWISH | 5.67 → 6.00 | 9.53 → 9.36 |
| RAVEN | 4.56 → 4.96 | 8.96 → 9.04 |
| 24" EXTRA PAPERTHIN RIDE | 5.55 → 5.35 | 10.40 → 10.15 |

20" MEDIUM NOVA RIDE costs 2.1 points more at 44.1 kHz (1.0 at 96 kHz): with half the damping its modes ring longer before the skip test drops them, the bounce damping's saving going the other way. The other five move −0.6 to +0.5 points. The slowest, 20" MEDIUM NOVA RIDE at 96 kHz, is 4.1× faster than real time. The share adds no work per sample: a component's `s` is set at the strike and at a merge, and an envelope strike's factor per block at its start and at each new divisor (`chainEnvRates`), one exponential per mode per envelope strike where one per mode served them all before.

### Off is off: the guarantee and its checks

#81 settled this in code and in bits (the owner had heard 20" PAPERTHIN RIDE's edge change after switching the chain on and off; the project session found nothing, and #81 proved it). The port keeps #81's guarantee and its cases, now on six presets.

**The audit.** Every place the chain writes outside itself, or reads state that also shapes the cymbal's sound:

| Where | With the chain off | Why it can't change the output, or how it can |
|---|---|---|
| A bake without a `chain` block | the chain is not built; nothing below runs | the engine plays bit for bit as `main` (`cymbalis_identity`) |
| `strike()`: a new strike's `epsK` (the damping) | not applied: `epsK = eps`, as without a chain | applied only while on |
| Every ringing strike's `epsK` (`applyChainDamping`) | switched off, the damping comes off every one (spares and twins included), at the next strike or control point | a rate change only, where the decay so far is in the amplitudes: no step (Switch step). The strikes made while on keep what they lost, and from then on decay at the never-on rates |
| `chainRate_` | written at every strike | the chain's own scratch, read only by its drive |
| Each component's share of the damping (`chainS`) and an envelope strike's extra decay per block (`chainX`; since 2026-12-05) | written on a bake with a chain block whether on or off: `chainS` at every strike (its position's share), at a merge (weighted by energy, in a loop of its own before the merge's arithmetic) and for the cascade's component; `chainX` at an envelope strike's start and at every new divisor | read only by the two writes above (`chainDampComponent`, which runs only while on or to take the damping off, and `chainEnvAdvance` / the chain loops, only while `chainEnvOn_`). No new write: `s` only scales the two the chain already makes |
| The gate's term (`chainGateStep`, the gate's share in `applyChainDamping`; since 2026-12-05) | `chainGateStep` runs only while on; off, `applyChainDamping` writes the first-term factors only, and takes them off every component as above | the same rate change only, at the same points. `chainGate_` and `chainTarget_` are the engine's scratch for it, read nowhere else |
| Envelope strikes' coupling E (`chainEnvAdvance`; since 2026-12-05) | `chainEnvOn_` is false from the strike or control point where off applies (and in an engine never on, from `prepare`): E is not touched, and `sumBlock` and the rebase take no factor (`nullptr`, the kernel as before) | while on, E is multiplied by the extra decay. Switched off, what it lost stays lost, as a ringing strike's amplitude does (guarantee 2: the strikes made while on are quieter); from then on E plays as in an engine never on, apart from that loss. Case D's residual: almost all of it on 20" MEDIUM NOVA RIDE (below) |
| `processSpan`'s catch-up (`chainCatchUp`, `spanDone_`; since 2026-12-05) | not called (it runs from `chainGateStep`): the stick clicks and the chain are added once over the whole span at its end, as before | while on, the same additions in the same order, in pieces up to each control point; the stick clicks' and the chain's own state carry across the pieces |
| `chain_.beginSpan()`, the drawing envelope | every span | the chain's own state; read by the editor only |
| `chain_.strike` (drive records, swing) | takes every strike, on or off | writes only the chain's state |
| `mergeComponents` | its arithmetic unchanged; the two components always carry the same damping, each at its own share (merged by energy, as the rates) | the merged rate is the energy-weighted mean, and a strike made while on is quieter, so with all 24 slots full a merge with a strike made after the switch gives that strike a slightly different mean rate than with the chain never on. Part of case D's residual |
| `isSilent()` → `chain_.isSilent()` | off and faded, or nothing resonating: true, so silence is the components' alone | case G: the same block as a chain never on |
| `applyDecay`, `prepare`, `setTuning`'s stereo gains | the chain's own copies (its resonators' t60 and gains) | chain-private |
| Random draws | the chain draws from its own xorshift128+ (the bake's seed) | the engine's phase stream, the added modes' stream and HIT VARIATION's are never touched (A, B, C bit-identical with HIT VARIATION on) |
| LF and MF build-up | fed by velocity and position only | they act on the whole cymbal, so on the quieter strikes made while on as on any strike. Part of case D's residual |
| The wander | every mode's phase steps every block (decision 32) | independent of when modes drop out, so the chain no longer reaches later strikes' phases (B, F2 on 20" MEDIUM NOVA RIDE) |
| `process()`: `chain_.process` before the output gain | off and faded, it adds nothing | A, C. During the 50 ms fade-out its envelope is frozen at the switch, so a strike made in the fade adds nothing (Fade window) |
| The processor's per-block `setChain` | sets the flag; a change marks the damping to follow | processor A |
| Preset switching | a new cymbal: a new `FastEngine` with a fresh chain, off unless that preset's switch is on | E1, E2 |
| Session save and restore | `chain_<preset>` attributes (only while on); the chain's values in the tuning state | F1–F3 |
| The chain's values changed (`setSettings`) | its damping factors, drive weights and resonator gains; a new DAMPING moves the ringing strikes only while on | C, engine and processor |
| Energy cascade, loud-band and re-hit damping | off (amount 0) on all six presets | the cascade's component takes the damping as the strikes do; not covered by the cases |

**The guarantee** (#81's, unchanged):

1. **Off, never struck while on:** with the chain off, the engine plays bit for bit as one whose chain was never on, whatever was switched before, provided no strike was made while it was on. A strike made in the 50 ms fade-out is no exception.
2. **From 50 ms after switching off, the only difference from a chain never switched on is that the strikes made while it was on are quieter, by what they lost, and they decay at the normal rates.** Once they are silent, everything is bit for bit as with the chain never on. (Until 2026-12-08 the one exception was the right-channel high-pass's memory of the last ring; the plugin has no high-pass since, decision 36.) The quieter strikes are still part of the cymbal: the build-up, set by every strike, acts on them as on the rest, and with all 24 slots full a merge weights two strikes' rates by their energies. Case D measures what is left over, the residual.
3. **Strikes after the switch** sound exactly as with the chain never on, apart from what they add to the ring of the quieter strikes still sounding (2).

**The cases** (`tools/cymbalis_identity/ChainOff.cpp`, built as `CymbalisChainOff`, in memory). Each case renders an engine or a processor switched as it says against the same playing on one whose chain is never on, in lockstep, sample by sample. The playing: EDGE, BOW and BELL (20" THIN FLAT RIDE: CENTER) at velocities 0.3–1.0, with flams and rolls; and the dense merge roll (every slot full, strikes merged). The full list is the tool's header: engine A, B, C, D, G, the fade window (from silence and ringing), the switch step, dense B and G, the dense fade window, dense step and dense D; processor A, C, E1, E2, F1, F2 and F3: 22 cases per configuration.

**Criteria changed in the port** (the owner to confirm):
- **Case D on #105's first head** (47316c8; #81: in no 0.5 s window from the fade's end does the residual stand more than −45 dB re the playing). On today's bakes the engine alone doesn't meet that: with no chain at all, the same 24 s playing gives a residual of −32 to −56 dB (1 dB less level for the first 4 s) or −33 to −83 dB (the band above 4 kHz 3 dB lower for the first 4 s), from its merges, the skip test and the contact steps, the same mechanisms case D's residual measures. So where a window is above −45 dB, the case now passes if the worst window is no higher than that no-chain control (the band one; both are reported). In the full set case D is above −45 dB on three presets, in each of their 15 configurations, and under its control in every one: 20" THIN FLAT RIDE −38.3 to −37.6 dB (1.6 to 2.9 dB under it), 20" PAPERTHIN RIDE −44.0 to −42.4 dB (2.0 to 3.9 dB under) and 24" EXTRA PAPERTHIN RIDE −39.2 to −38.5 dB (6.2 to 8.0 dB under). The other three meet #81's −45 dB: 20" MEDIUM NOVA RIDE −73.4 to −71.6 dB, 22" SWISH −47.8 to −46.5 dB, RAVEN −85.0 to −82.8 dB. Dense D meets it everywhere (−111.9 to −77.3 dB).
- **Case D with the bounce damping** (2026-12-05; the owner to confirm). The envelope strikes made while the chain is on keep what their E lost, so they are quieter by design (guarantee 2), and the engine's own non-superposition acting on them now leaves a residual above −45 dB on all six presets: −28.5 to −17.4 dB in case D, −29.1 to −13.7 dB in Dense D. It is the engine's, not a leak: with E's scaling taken out (a scratch build, not committed) case D is −55.3 dB and Dense D −81.6 dB on 20" MEDIUM NOVA RIDE (48 kHz / 512), −62.9 and −88.6 dB on RAVEN (44.1 kHz / 64), within #81's −45 dB. So above −45 dB, case D now passes if it is no higher than the largest of three no-chain controls plus 3.5 dB, each the same playing with no chain and the strikes of the first 4 s changed by the chain's size:
  - **band** (as on the first head): every articulation's bands from 4 kHz up 3 dB lower;
  - **ring**: every band's ring length divided by the divisor with the gate open, `1 + DAMPING (f / 4 kHz)^1.5 + DAMPING` at the band's centre;
  - **aged**: each strike quieter, band by band, by what the chain's extra decay with the gate open takes in its time to the switch, `8.686 (DAMPING (f / 4 kHz)^1.5 + DAMPING) λ_j × age` dB, `λ_j` the band's median mode rate `ln 1000 / T60`. This is the chain's own loss, kept after the switch, which the ring control (shorter ringing) doesn't model.
  - The 3.5 dB is for the aged control's two approximations, the band's median rate and the gate open throughout: on five presets the residual stands at most 0.5 dB over the nearest control (20" MEDIUM NOVA RIDE −27.3 against the aged −27.2), on RAVEN 2.4 to 2.8 dB over the aged one in case D (0.8 dB in Dense D) in every configuration. The CI build reproduces this machine's case D figures to 0.1 dB (#105's first `full_tests` run).
  - Each control is as long as the case, so they run only as far as needed: the aged first, then the ring and the band ones while none is met. The 1 dB-quieter control (the first head's second) is reported only when none is.
  - In the full set: 20" MEDIUM NOVA RIDE D −27.3 to −24.1 dB (aged −27.2 to −24.0), Dense D −17.3 to −13.7 (aged −17.4 to −13.7); 20" THIN FLAT RIDE −26.1 to −25.7 (aged −26.1 to −25.3), Dense −23.4 to −22.0 (aged −21.7 to −20.6); 20" PAPERTHIN RIDE −28.5 to −27.6 (aged −28.3 to −27.2), Dense −23.0 to −21.6 (aged −23.0 to −22.1); 22" SWISH −21.2 to −20.8 (aged the same), Dense −29.1 to −28.9 (aged −28.9 to −28.7); RAVEN −37.7 to −34.1 (aged −40.5 to −36.9; ring −43.7 to −40.2; band −58.4 to −53.9), Dense −19.8 to −19.3 (aged −20.6 to −20.1); 24" EXTRA PAPERTHIN RIDE −18.1 to −17.4 (aged −19.6 to −18.5; ring −18.0 to −17.2), Dense −23.6 to −22.8 (aged −26.2 to −25.3).
- **Case D with the damping by strike position** (2026-12-05; the owner to confirm). The controls keep the chain's damping at the full share, not each strike's share. Scaled by the share, the full set failed RAVEN's case D in all 14 configurations: its residual (−37.0 to −40.5 dB, against −34.1 to −37.7 on #105's head) stood about 7 dB over the scaled aged control (−44.0 to −47.7). The residual doesn't fall in proportion to the share. RAVEN at 48 kHz / 512, with the share the same on every strike: at 1, D −37.4 dB (aged control −40.1); at 0.5, −38.3 (−43.1); at 0.05, −48.5; with this change's 0.25 / 0.5, −40.0 (−47.3). The gap grows with a uniform share too, so it isn't the merging of strikes with different shares. The engine's discrete decisions (which component a full pool merges, when a mode crosses the skip test) react to any loss at all, so a control scaled by the share understates the residual. At the full share the controls bound it as they did on #105's head, while the residual itself is lower on every preset (below).
- **The fade window's right channel** (#81: within −90 dB re the peak from one host block after the fade; **since 2026-12-08 bit-identical**, as the left: the plugin has no high-pass, decision 36, and the allowance below is gone). At 64-sample blocks the check starts 1.3 ms after the fade, while the right-channel high-pass (120 Hz) still settles: 20" MEDIUM NOVA RIDE's dense fade window measured −87.3 dB there. Where the right channel is above −90 dB, the case now checks that the trace is the high-pass's own: with the high-pass off (a tuning value) the right channel is bit-identical from the fade's end, and with it on the trace falls below −90 dB within 10 ms. 20" MEDIUM NOVA RIDE: bit-identical with it off, below −90 dB 3.6 ms after the fade.
- **+0 against −0 on the right channel** (**gone since 2026-12-08**: every bit is compared again, as on #81, and the 2 s cases B and dense B waited after the silence test for the filter's memory are gone too; the plugin has no high-pass, decision 36). #81 compared bits. The right-channel high-pass's state can rest at −0 in one engine and +0 in the other after their different pasts (its memory of the last ring, guarantee 2's one exception), and under ZERO START a strike's first sample is exactly 0, so the state's sign shows there, once: the first sample that is not 0 clears it. Bit-identical now counts a right-channel +0 against −0 as the same value, and the tool reports each such sample. In the full set this happened once: RAVEN, 48 kHz / 512 / HIT VARIATION on, ZERO START, case B, the first sample after the silence (−0 against +0); with the high-pass off, the same configurations are bit-identical.

**Results** (the full set: six presets × 44.1, 48 and 96 kHz × 64- and 512-sample blocks × HIT VARIATION on and off, with the bake's switches; and at 48 kHz / 512 / HIT VARIATION on, with ZERO START on, MERGE FADE on and, on the three presets with doublets, DOUBLETS at 100 %, each alone; 87 configurations):

| Preset | Configurations | Cases | Passed | With the bake's switches | ZERO START | MERGE FADE | DOUBLETS 100 % |
|---|---|---|---|---|---|---|---|
| 20" MEDIUM NOVA RIDE | 14 | 308 | 308 | 264 of 264 | 22 of 22 | 22 of 22 | — |
| 20" THIN FLAT RIDE | 15 | 330 | 330 | 264 of 264 | 22 of 22 | 22 of 22 | 22 of 22 |
| 20" PAPERTHIN RIDE | 15 | 330 | 330 | 264 of 264 | 22 of 22 | 22 of 22 | 22 of 22 |
| 22" SWISH | 14 | 308 | 308 | 264 of 264 | 22 of 22 | 22 of 22 | — |
| RAVEN | 14 | 308 | 308 | 264 of 264 | 22 of 22 | 22 of 22 | — |
| 24" EXTRA PAPERTHIN RIDE | 15 | 330 | 330 | 264 of 264 | 22 of 22 | 22 of 22 | 22 of 22 |

With the bounce damping (2026-12-05): 1,914 of 1,914 cases, 20" MEDIUM NOVA RIDE's B and F2 included, in 26 minutes (1,545 s) on the Linux build machine's 4 cores. That run had case D's tolerance at 1 dB and passed 1,900: the other 14 were RAVEN's case D, one in each configuration, 2.4 to 2.8 dB over the aged control. With 3.5 dB, RAVEN's and 24" EXTRA PAPERTHIN RIDE's 29 configurations (the two where the tolerance changes the result or which controls run) were run again: 638 of 638, in 6 minutes.

With the damping by strike position (2026-12-05): 1,900 of 1,914 in 30 minutes on 3 threads, case D's controls scaled by the share; the 14 were RAVEN's case D (above). With the controls at the full share, RAVEN's 14 configurations again: 308 of 308 (case D within 0.1 dB of the aged control); the other five passed with the scaled controls and can only pass more easily with the larger ones. Case D, #105's head → this, every configuration: 20" MEDIUM NOVA RIDE D −27.3 to −24.1 → −28.6 to −26.1 dB, Dense D −17.3 to −13.7 → −18.8 to −15.2; 20" THIN FLAT RIDE −26.1 to −25.7 → −31.6 to −31.0, Dense −23.4 to −22.0 → −28.9 to −28.1; 20" PAPERTHIN RIDE −28.5 to −27.6 → −36.0 to −35.1, Dense −23.0 to −21.6 → −31.4 to −30.0; 22" SWISH −21.2 to −20.8 → −29.2 to −28.9, Dense −29.1 to −28.9 → −35.8 to −35.5; RAVEN −37.7 to −34.1 → −40.5 to −37.0, Dense −19.8 to −19.3 → −24.4 to −23.3; 24" EXTRA PAPERTHIN RIDE −18.1 to −17.4 → −24.6 to −22.7, Dense −23.6 to −22.8 → −27.0 to −26.0. Every other case passed, bit for bit where it was before.

On #105's first head (47316c8): 1,914 of 1,914 in 23 minutes; compared bit for bit with no exception, 1,913 passed: the one more was RAVEN's ZERO START case B above (one right sample +0 against −0).

CI runs the reduced set (20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPERTHIN RIDE at 48 kHz / 512 / HIT VARIATION on, 66 cases) on every run and the full set in a job of its own with `full_tests` (`docs/BUILDS.md`).

With the chain off, every preset is bit for bit as `main` (`tools/cymbalis_identity/run.sh`), the six with a chain block included.

## NOVA RIDE edge v2

20" MEDIUM NOVA RIDE gets a real EDGE, built from Kris's new edge captures. Kris approved it by ear on 2026-11-27 from the project session's renders; the task prompt is the spec. NOVA never had edge captures: since 2026-10-17 its EDGE row played the bow shoulder at the edge (decision 13 above; `COPIED_ENTRIES`). Kris recorded four edge hits (Edge V1–V4, with some room noise; the captures stay out of the repo). The project session built the edge from them on NOVA's own modes, as RAVEN's and the others' edges were built. The data is `presets/nova/edge_v2/` (data branch `presets-nova-edge-v2`, commit `50168a8`; `docs/BASELINE_MANIFEST.md`, its note and MD5s).

### The data

- **The matching.** Each capture's partials go to their nearest NOVA mode within ±0.25 %; partials below 90 Hz and at 110–122 Hz (room, stand) are left out. The velocities come from the captures' levels: 0.30, 0.524, 0.932 and 1.0.
- **The added modes.** Half the edge's energy between 356 and 713 Hz had no NOVA mode, among them its strongest partials (652–665 Hz): NOVA's modes come from bow and bell captures, which have almost nothing there. So 34 edge-only modes are added, between 215 and 708 Hz (2270 → 2304). With them 84–94 % of each capture's energy lands on a NOVA mode, up from 66–88 %.
  - **Their own values** (`nova_edge_v2_modes.json`): frequency, T60, drift, mode id (900000 on), stereo picks, LFO rate and phase.
  - **Nothing from BOW and BELL:** `exc_norm`, `bell_weight` and the bow peak times are 0, and the bow and bell velocity tables give them nothing.
  - **From the nearest NOVA mode** (named in the file): every other per-mode value (edge weight, the LF / MF / HF masks and shapes, the tilt and onset bands), their contact-force rows, and their **stereo picks**, so the edge sits in the cymbal's stereo field. `mode_step` comes from their own frequency and T60.
  - **At their frequency:** they are inserted where they fall, so the modes stay in frequency order, as the NPZ envelope bands must rise with the mode index. Every NOVA mode keeps every value, in its order.
- **The edge NPZ** (`nova_edge_v2_npz.json`, in the final mode order):
  - **velw:** per mode, the peak amplitude of the partials assigned to it, ^0.8, normalised per velocity; level law 1.3.
  - **The envelopes:** the 22 plugin bands, 20 ms frames from the strike, 749 frames (15.0 s); the window (`onset_s`) 15.5 s.
  - **Their cleaning:** gaps filled; a 140 ms median and a 60 ms Gaussian after 150 ms; continued at their own slope past the noise floor; then decaying 1 / 0.85 as fast after 160 ms, **the ring 15 % shorter** (Kris).
  - **The rest:** the band index, the RMS correction from the velw norms as `build_preset.py` does, and per-mode edge peak times (no audible effect: NPZ edge strikes follow the envelopes).
- **The settings** (`nova_edge_v2_settings.json`):
  - **The 20 ms frame-decay restart is off.** On NOVA's fast-decaying modes it clicked at every 20 ms frame ("The in-frame decay is a 50 Hz sawtooth"). Off, the level follows the band envelope alone.
  - **The velocity settings:** the `edge` articulation's velocity curve −2 dB at 0.6 and at 0.3; the EDGE level trim −2.11 dB (matched to the shipped EDGE at velocity 0.9, 1 s RMS from the strike, then +2 dB: Kris, "the hardest hits a dB or two louder"; not re-measured).
  - **Every slot's edge parameters and flags:** `edge_npz` and `edge_band_env` on, the window, the RMS correction, velw on and normalised.

### The build step

`tools/apply_nova_edge_v2.py` takes `resources/presets/nova_ride.bake.json` as it was on `main` and writes it with the edge v2 changes, the stereo picks last (below). Nothing else changes: the other slots' trims, skip thresholds and the tuning block stay; only EDGE's skip threshold was measured again (`cymbalis_trims --skip-thresholds`, stored with `set_skip_thresholds.py --only EDGE`: 1.045e-7, was 8.749e-8). The bake records the step (`edge_v2`: when, the data's MD5s, the approval), and the step refuses to run twice. NOVA can no longer be re-baked from `presets/` alone: the order is `bake_preset.py`, edge v2, the level trims keeping EDGE's (`set_level_trims.py --keep EDGE`), the skip thresholds (`docs/BUILDS.md`).

Its output equals the approved test bake (`assemble_reference.py` run on `main`'s bake, picks included) array for array: all 62 arrays. The differences are only the step's own records (`added_modes`, `baked_picks`, `edge_v2`, the NPZ block's `source`), the EDGE trim's record (the same −2.11 dB), and `render_phase_uniform.per_strike`, which stays NOVA's own 2270 (below).

### The loader and the engine: added modes (general)

- **The bake lists them.** `added_modes.indices` names the added modes, written by the build step, not inferred from `mode_id` (`BakeData::addedModes`, `numOwnModes`).
- **Seeded values.** The loader checks the preset's own modes, in their order, against the streams drawn for their count, exactly as before: `pick_l` / `pick_r`, `lfo_rate_hz` / `lfo_phase` ("PCG64/numpy mismatch" otherwise). It takes the added modes' values as baked. A second list, `baked_picks.indices` (`BakeData::bakedPicks`), names the modes whose `pick_l` / `pick_r` are baked rather than seeded (the stereo picks below; an added mode can be in both lists): their picks are not checked, every other own mode's are, and `lfo_rate_hz` / `lfo_phase` stay checked for every own mode. `render_phase_uniform.per_strike` must equal the own modes' count. A hi-hat bake may not have added modes.
- **The strike phases.** A strike draws its phases in this order: the own modes first, in their order, from the render stream as before, so each gets exactly the draw it always got; then the added modes from a stream of their own (`addRng_`: two outputs of a copy of the render stream, after the two HIT VARIATION takes, mixed with constants), so the render stream's sequence is unchanged by them. That keeps BOW, BELL, BELL2 and BOW2's phases what they were in any sequence of strikes, not only a lone one. A literal reading of the task (`per_strike` set to 2304, one stream in index order, as the approved renders drew) would shift every strike after the first by 34 draws. The NPZ edge strike's second set of phases draws the same way; the energy cascade draws an added mode's phase from `addRng_`. EDGE is therefore not bit for bit with the approved renders (the task allows it).
- **Everything else** that runs over the modes takes 2304 as any count: the build-up, the silence rule, the stereo gains and `tools/apply_tuning.py`'s stereo block (a stereo tuning file writes 2304 gains on NOVA; checked). **Presets without added modes** load and play bit for bit as before: every other preset is bit for bit as `main` (`tools/cymbalis_identity/run.sh`).
- **For the kit:** the loader's support is general; any instrument whose captured articulations sound modes its bank lacks can use it.

### The stereo picks: the edge in the cymbal's stereo field (Kris, 2026-11-27)

Kris heard the edge sit dead centre, as a separate source, in the project session's renders; he approved the fix by ear the same day ("NOVA_all_articulations_v3_stereo").
- **The shared pattern.** NOVA's BOW, BOW2, BELL and BELL2 share a band-by-band left/right pattern, about 1.5–1.9 dB per third-octave band: around 560 Hz right, around 700 Hz and 1.4 kHz left, 1.8–2.3 kHz right (the mean pattern below).
- **Why the edge lost it.** The edge had under 0.5 dB in every band. Its energy is spread over hundreds of modes the bow and bell barely use, and those modes' random positions (`pick_l`, `pick_r`, from the seed) cancel out. The overall balance and correlation can't show this; the band-by-band measure does.
- **The picks file** (`presets/nova/edge_v2/nova_edge_v2_picks.json`, data branch commit `ea3aa8d`): 575 modes, by index in the final order, 21 of them added modes. Each is a mode the edge plays and bow and bell barely touch: 40 dB or more below their strongest mode, with the edge at least 10× stronger on it. Each takes the stereo picks of one of its band's 8 strongest bow/bell modes, drawn in proportion to their energy (seed 27). Fixed data: the build step applies it last and does not recompute it; nothing else changes. The loader takes those picks as baked (`baked_picks`, above).
- **The changed requirement.** BOW, BOW2, BELL and BELL2 stay bit for bit in everything but their stereo: with every pick as on `main` (and the NPZ block taken out, below) they are bit for bit; with the picks file each channel differs from `main` by at most −21.6 dB re that channel (−21.6 to −37.4 dB; the approved render −21 to −37), and the mono sum's level moves by 0.01 dB at most (velocities 0.3, 0.6, 0.9 and 1.0, HIT VARIATION off, 0.05–2.0 s).

| Row | Distance from the bow/bell pattern | Coherence | The approved render |
|---|---|---|---|
| BELL 0.9 | 0.37 dB | 0.65 | 0.27–0.52 dB, 0.54–0.70 (bow and bell) |
| BELL2 0.9 | 0.46 dB | 0.67 | |
| BOW 0.9 | 0.54 dB | 0.74 | |
| BOW2 0.9 | 0.31 dB | 0.59 | |
| EDGE 0.65 | 0.69 dB (1.29 before the picks) | 0.46 | 0.65 dB (0.79 or 1.33 before), 0.36–0.49 |
| EDGE 0.95 | 0.49 dB (0.85 before) | 0.34 | 0.41 dB |
| EDGE 1.0 | 0.54 dB (0.55 before) | 0.29 | |

The measure: a lone strike at 44.1 kHz (HIT VARIATION as baked); each third-octave band's (from 89.09 Hz × 2^(j/3), j = 0–22, named by its lower edge) left/right level difference over 0.05–2.0 s (STFT 4096, Hann, hop 1024); the reference is the mean of BELL, BELL2, BOW and BOW2 at 0.9; a row's distance is the energy-weighted mean of |its band difference − the reference|. Coherence: the energy-weighted mean over the bands of |Σ L·conj(R)| / √(Σ|L|² Σ|R|²). The mean pattern (dB, + left), bands 0–22: +3.2 −1.5 −1.9 −1.0 +2.1 −0.7 +0.3 −0.4 −2.5 +1.5 −0.1 +0.9 +2.0 −1.5 −1.1 +1.2 −1.1 −0.8 −1.1 −0.6 +0.2 −0.1 −1.0. The check allows EDGE at 0.65 and 0.95 0.8 dB.

The picks also move EDGE's mono level, since the 575 modes are the edge's own: −0.1 to −0.7 dB (the table below; the levels with the picks).

### NOVA is now a preset with NPZ edge data, and that reaches its other rows

**NOVA's BOW, BELL, BELL2 and BOW2 are not bit for bit as `main`, even in mono.** The task (with its stereo addition: bit for bit in everything but the stereo) asks for it; it cannot be had without an engine change:
- **The added modes alone change nothing.** With the bake's edge NPZ block taken out and every pick as on `main`, the four rows are bit for bit as `main`: lone strikes at 0.3, 0.6, 0.9 and 1.0, BOW2 at the bow end of BLEND POSITION, and the four rows in turn for 11 s, at 44.1 kHz / 128 and 96 kHz / 64, HIT VARIATION off and on.
- **The NPZ block gives NOVA the NPZ presets' engine structure** ("Swish", above: an NPZ preset's engine structure follows its NPZ data). The shared oscillator has no decay, so every strike carries its whole decay in its own component, because a strike following a band envelope cannot ride a decaying oscillator. The control block also divides the 20 ms frame (126 samples at 44.1 kHz instead of 128, 120 at 48 kHz, 240 at 96 kHz).
- **The difference:** at most −51.7 dB re the peak on lone strikes (−54 to −58 dB in the sequences), measured before the picks file (with it, the stereo change above dominates: −18.7 dB re the peak in a channel, the mono level within 0.01 dB). Nearly all of it is the oscillator: with only the control block changed it is −89 to −100 dB. It is the same arithmetic split differently: the decay interpolated linearly across each control block now carries the whole decay of the fast-decaying high modes. Every other NPZ preset (STINE, HAMMERED THIN, 22" SWISH, RAVEN, EXTRA PAPER THIN, KONSTAN, CRASH 16) has always played this way, and so did the approved test bake.
- **Kris decides:** accept it, or ask for an engine change so that a preset's structure no longer depends on having NPZ data (for instance, envelope strikes compensating the oscillator's decay and being re-referenced often enough): a separate task.

Also, as on the other NPZ presets, a strike towards the edge (edge fraction above 0.1: BOW and BOW2 with BLEND POSITION 2 past 20 %) now takes the new edge data.

### Checks (`tools/cymbalis_identity/run.sh --nova-edge-v2`, in memory)

The new EDGE, lone strikes at 44.1 kHz (mono mean, dB re full scale after the output gain, RMS of 0.05–0.55 s after the strike, HIT VARIATION as baked), and its stereo over the first 2 s:

| Velocity | 0.35 | 0.65 | 0.8 | 0.95 | 1.0 |
|---|---|---|---|---|---|
| Level | −41.5 | −38.7 | −31.5 | −30.8 | −28.2 |
| Approved | −40.9 | −37.6 | −30.1 | −29.4 | −27.6 |
| Difference | −0.6 | −1.1 | −1.4 | −1.4 | −0.6 |
| Before the picks | −41.4 | −38.5 | −31.0 | −30.1 | −27.5 |
| L/R balance | +0.27 dB | +0.07 dB | +0.10 dB | +0.14 dB | +0.26 dB |
| L–R correlation | +0.161 | +0.348 | +0.269 | +0.189 | +0.161 |
| 50 Hz share | 0.55 % | 0.52 % | 0.12 % | 0.07 % | 0.73 % |

- **Levels: 0.6 to 1.4 dB under the approved levels of the first renders** (the task expects about ±0.5 dB; those levels came before the stereo addition, whose render gave none); the check allows 1.5 dB. Before the picks it was 0.5 to 0.9 dB under (0.1 dB over at 1.0):
  - **The phases account for part of it.** With the approved renders' draw order (one stream, index order) the levels are −41.2, −38.1, −30.7, −30.1 and −28.4 dB: 0.3 to 0.8 dB under.
  - **Strike to strike, the level moves a lot.** Over 16 strikes, it moves 0.9 to 4.3 dB (at 0.65 from −40.0 to −38.5, at 1.0 from −31.8 to −27.5); the first strike is the loudest.
  - **What is left is not explained here.** At 0.65 and 0.8 the approved values lie above all 16 strikes.
- **Stereo.** The L/R balance is within 0.27 dB of centre at every velocity. EDGE's L–R correlation (+0.161 to +0.348) lies within NOVA's BOW, BELL and BOW2 at the same velocities (−0.240 to +0.404). At 0.35, 0.95 and 1.0 it is below the approved renders' +0.21 to +0.43, as BOW's own correlation is at 0.95 and 1.0 (−0.18 and −0.24). The band-by-band pattern is in the stereo subsection above.
- **No clicks.** The 50 Hz share is at most 0.73 % (the check allows 1.5 %). The measure is this check's own, near the project session's scale (approved 0.9 %, today's EDGE 0.7 %, the restart on 5.0 %): the 2–8 kHz band's power in 1 ms frames, over its own 100 ms moving average, minus 1, over 0.5–2.5 s; its spectrum (Hann window, 0.5 Hz bins); the power within 0.5 Hz of 50 Hz as a share of 1–450 Hz. With the frame-decay restart switched on it is 2.4 to 7.0 % at these velocities (3.58 % at 0.8; `main`'s EDGE 0.07 %). A window ±1 Hz wide also caught a beat between two partials 51 Hz apart at 1.0 (2.25 %, with nothing at 100 or 150 Hz): not the frame.
- **Bench** (`cymbalis_bench`, this repo's Linux machine, 48 kHz / 256):
  - **All slots playing:** NOVA 14.1 % of a core (13.3 % on `main`), about 7× real time.
  - **Dense** (`--dense`, a strike every 24 ms): blocks median 736 µs (780), worst 1771 µs (1616) of 5333.
  - **The single-strike spike moves.** `strike()` worst 496 µs (333), mean 319 µs (294), because an EDGE strike now does the NPZ coupling (a second set of phases, the velw tables); blocks with a strike worst 1920 µs (1669), 36 % of the budget. The 34 modes themselves add about 1.5 % to every strike.

### Merge impact

- **Engine:** no change to the threading model. NOVA plays 34 more modes; its EDGE strikes do the NPZ coupling, as every NPZ preset's do.
- **Bake pipeline:** NOVA's bake is `bake_preset.py`, then edge v2, then the trims (keeping EDGE's) and skip thresholds. The kit's bake pipeline must keep that order.
- **Loader:** it accepts baked stereo picks for listed original modes as well as for added ones. The kit's loader needs the same: a bank's positions are no longer purely seeded.
- **Saved state, parameters, MIDI, UI, dhpool:** none. The edge values are existing tuning values; the Tuning window shows NOVA the edge envelope values because its bake has NPZ data.
- **Bench:** NOVA's figures move slightly with the added modes and the NPZ edge.

## NOVA RIDE bow shoulder v2

Approved by ear on 2026-11-28 from the project session's test bake. New bow shoulder captures (Bow Shoulder V1-V3) put into BOW2's mode tables (the bow path) sounded like a bell; played through the edge's envelope path they sound like the bow shoulder, as NOVA's edge v2 did. BOW2 now plays them through that path with data of its own (live-engine decision 25).

### Revision 3 (2026-11-28): a level per velocity

Heard in revision 2: BOW2's timbre changes correctly with velocity, but its loudness barely rose over the top half of the range (BOW sounds correct). By the project session's loudness measure (below) BOW rose 5.9 dB from 0.6 to 1.0 and BOW2 0.5 dB. The envelope path peak-normalises each blend of the captures, so the harder blends, with their sharper attacks, come out with less body, and the shorter decay takes a little more; the two-point velocity curve (points at 0.3 and 0.6, 0 dB at 1.0) can't follow that; and the trims tool's 1 s RMS showed similar ranges for both, which is why the checks missed it. The fix (`presets-nova-bow-shoulder-v2` at `c0141b2`): a level per velocity in BOW2's envelope data, `level_db_by_velocity` (decision 25), in place of its velocity curve, fitted so BOW2 sounds 1 dB louder than BOW at every velocity. Timbre, attack and decay stay as in revision 2.

| Velocity | 0.1 | 0.2 | 0.3 | 0.45 | 0.6 | 0.75 | 0.825 | 0.875 | 0.9 | 0.95 | 1.0 |
|---|---|---|---|---|---|---|---|---|---|---|---|
| dB | 8.73 | 6.85 | 2.58 | 1.32 | 2.27 | 3.2 | 1.9 | −0.26 | 0.26 | 3.81 | 5.53 |

- **The bake** (from main's, again): the step writes the table into BOW2's block and no velocity curve (no `tuning.articulations.bow_shoulder`); BOW2's trim measured at 0.9 against BOW with no curve and the table off (`cymbalis_trims --no-level-table`: the table was fitted on top of that trim): **+1.17 dB, +2.17 dB stored** (as revision 2); its skip threshold factor **3.832e-8** (revision 2: 2.028e-8): the table's +5.53 dB at 1.0 raises a full hit's peak against the level.
- **Loudness** (the project session's measure: a lone strike at 0.5, 3 s, stereo, HIT VARIATION as baked, 44.1 kHz; ITU-R BS.1770 K-weighting designed at 44.1 kHz from its analogue values; power summed over both channels; momentary loudness over 400 ms windows every 100 ms, −0.691 + 10 log10 of the mean power; the highest window), LUFS:

  | Velocity | 0.15 | 0.2 | 0.25 | 0.3 | 0.4 | 0.45 | 0.5 | 0.6 | 0.7 | 0.75 | 0.8 | 0.85 | 0.8625 | 0.9 | 0.95 | 1.0 |
  |---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|---|
  | BOW | −42.0 | −39.6 | −37.7 | −36.2 | −34.1 | −33.5 | −32.6 | −30.9 | −29.2 | −28.4 | −28.6 | −28.1 | −27.9 | −27.1 | −26.0 | −25.0 |
  | BOW2 | −40.8 | −38.6 | −36.6 | −35.2 | −32.8 | −32.5 | −31.6 | −29.9 | −28.1 | −27.4 | −27.6 | −27.5 | −27.3 | −26.1 | −25.0 | −24.0 |
  | Difference | +1.18 | +1.00 | +1.12 | +1.00 | +1.33 | +1.00 | +1.02 | +1.00 | +1.07 | +1.01 | +0.99 | +0.59 | +0.53 | +1.00 | +1.00 | +1.00 |

  BOW2 is +1.0 dB re BOW within 0.5 dB at every checked velocity (at 0.85 and 0.8625, between table points, +0.59 and +0.53 dB, as the project session found: reported). The rows equal the project session's at 0.2, 0.4, 0.6, 0.8 and 1.0. `run.sh --nova-bow-shoulder-v2` checks it.
- **The table only scales the level:** BOW2 with its table removed is bit for bit revision 2's BOW2 with its velocity curve removed (with revision 2's skip threshold; lone at 0.2–1.0 and the five rows in turn, HIT VARIATION off and on).

### Revision 2 (2026-11-28)

Heard in #87's build, the owner chose two changes by ear from the project session's renders through this engine: **"attack A"**, more attack on soft hits, and **"shorter D"**, a shorter decay on hard hits. Only the data changed (`presets-nova-bow-shoulder-v2` at `2dcc471`): the envelopes of `nova_bow_shoulder_v2_npz.json` and its records. The softest capture's (0.21) envelope is raised 3 dB in its first frames (0–60 ms full, 60–80 ms half, 80–100 ms a quarter) in bands 11–21 (from 1131 Hz) and band 10 by half, before the decay shortening; the 0.792 and 1.0 captures are unchanged, so the lift fades out towards medium velocity through the engine's interpolation. The decay shortening after 100 ms is now k 1.0, 0.85, 0.65 (was 1.0, 0.95, 0.85). NOVA was baked again from main's bake (the step, BOW2's level, its skip threshold). The engine, the format and the build step are unchanged. The figures below are revision 3's, which keeps revision 2's envelopes; earlier figures are given where they changed.

### The data

`presets/nova/bow_shoulder_v2/` (merged from `presets-nova-bow-shoulder-v2`, `f64f8ae`; MD5s in `docs/BASELINE_MANIFEST.md`): `nova_bow_shoulder_v2_npz.json` in the edge NPZ's format on NOVA's 2304 modes (velocities 0.21, 0.792, 1.0; velw 3 x 2304; envelopes 3 x 478 x 22, 20 ms frames, 9.56 s; band index equal to the edge's; window 10.1 s; level law 1.3; remap exponent 0.5; frame-decay restart off), built with edge v2's steps (revision 2: the harder captures' decay after 100 ms 15 % and 35 % faster, the soft capture's attack raised 3 dB above 1 kHz); `nova_bow_shoulder_v2_settings.json` (BOW2's level and velocity-curve rules, the test bake's figures); `assemble_reference.py` (how the test bake was made: the data in the edge's place, played on EDGE at position 0.0; reference only).

### The build step (`tools/apply_nova_bow_shoulder_v2.py`)

- **It writes** BOW2's `envelope_npz` (every field of the NPZ file, arrays with checksums, and `source`: the file and its MD5) and the bake's `bow_shoulder_v2` record. It checks the files against the manifest, needs edge v2, refuses to run twice and changes nothing else. EDGE (`copy_of: BOW2`, a label) gets nothing.
- **Equivalence:** BOW2's block equals the new file's arrays and the test bake's `edge_npz` (`assemble_reference.py` on main's bake, revision 2's data) array for array, checksums included, and its window is the same 10.1 s.
- **BOW2's trim:** `cymbalis_trims` at 0.9 against BOW (1 s RMS), no curve: **+1.17 dB** (first version +0.72; the shorter decay lowers the 1 s level at 0.9 by 0.45 dB, the task expected about 0.4). Then +1.0 dB: **+2.17 dB** stored (first version +1.72). `tools/set_level_trims.py --boost` could not do this: its boost is for a slot whose curve takes it back off below 0.6 (EXTRA PAPER THIN's EDGE) and it refuses BOW2, so the step's `--level-offset 1.0` adds the offset and records it in `level_trim` (`offset_db`, `offset_reason`).
- **BOW2's velocity curve, revisions 1 and 2** (`tuning.articulations.bow_shoulder`; since revision 3 none, the level table replaces it): BOW2 needs +3.33 dB at 0.6 and +3.84 dB at 0.3 without a trim (first version 3.26 and 4.12; the lift raises the soft level by 0.28 dB, the task expected 0.1–0.2), so **`vel_0.6_db` 2.16, `vel_0.3_db` 2.67** (first version 2.54 and 3.40): +1.00 dB re BOW at both, measured again. In the first version the settings file expected about 2.1 and 3.0 and the test bake's EDGE measured the same way gave the same figures as BOW2, so its figures came from another measure. At 0.9 the curve adds 0.45 dB: BOW2 is +1.45 dB re BOW there by this measure.
- **BOW2's skip threshold factor:** 3.832e-8 in revision 3 (2.028e-8 in revisions 1 and 2, whose envelope strike's full-hit peak sat 13.9 dB below its level; 1.007e-7 on main).
- **NOVA's pipeline:** `tools/bake_preset.py`; edge v2; this step; the level trims keeping EDGE's (and BOW2's measured as above); the skip thresholds (`docs/BUILDS.md`).

### Checks (`tools/cymbalis_identity/run.sh --nova-bow-shoulder-v2`, in memory; on request with the long tests)

- **Bit for bit** against REF's engine (44.1 kHz / 128 and 96 kHz / 64, HIT VARIATION off and on): NOVA with BOW2's block removed (and its trim, curve and skip threshold as on main) in every row, lone at 0.3, 0.6, 0.9 and 1.0, and the five and four rows in turn; with the block, BOW, BELL, BELL2 and EDGE lone and in turn, and BOW2 at 0.0, 0.2 and 0.44 (edge fraction above 0.1). Since live-engine decision 31 the rows in turn (a strike every 24 ms) are bit for bit up to the first strike that finds the pool full (0.576 s), where a forced merge now hands its envelope strikes over first; from there the difference is reported. Every other preset: `run.sh` (NOVA is left out there, as for edge v2). Since live-engine decision 32 the sequences (the rows in turn, and e. below) are compared with the wander off on both engines (depth 0 in the bake's parameters and tuning): decision 32 changes a sequence from the first strike that wakes a mode REF left with a frozen wander phase. With the wander on they differ by −105.3 to −130.1 dB re the peak up to the pool's first fill, and by −14.6 to −15.1 dB from it, where decision 31's hand-over (which REF does not have) comes in (both reported); the lone strikes keep the wander and stay bit for bit.
- **Against the test bake** (its EDGE at 0.0, both through this engine): the same levels at every velocity once the trim and curve are taken out (0.00 dB left, HIT VARIATION off and on). The stick click and the edge wander scales (part 3's expected differences) make no measurable difference.
- **a. 50 Hz share** (limit 1.5 %): 0.11 % at 0.35, 0.10 % at 0.65, 0.09 % at 0.8, 0.01 % at 0.95, 0.03 % at 1.0.
- **b. Attack** (`tools/cymbalis_edgeclick`, which now also measures every slot with envelope data of its own): BOW2 median / 90 % / max 1.8 / 3.5 / 4.4 (L), 1.8 / 4.0 / 5.7 (R); EDGE 2.0 / 3.8 / 4.9, 2.0 / 3.1 / 3.9; limits 4 / 8 / 15.
- **c. The ring kept** (`tools/cymbalis_edgering`, likewise): BOW2 at 0.8 first, then BOW, BELL, BELL2, EDGE or BOW2 at 1e-6 0.8 s (and 0.801 s) later: the bands move −0.0, −0.4, −0.5, −0.7, −0.8, −0.1 and −0.5 to −0.8 dB (none below −1 dB), the 4 ms difference −36.4 dB (−37.4 dB); all 10 cases pass.
- **d. Stereo** (edge v2's band-by-band method and reference pattern; reported, no picks changed): 1.11 dB at 0.3, 0.20 at 0.65, 1.04 at 0.9, 1.66 at 0.95 (coherence 0.61, 0.70, 0.65, 0.71), against main's BOW2 0.31 dB at 0.9 (0.59) and the edge's 0.8 dB limit. The test bake measured 1.13, 0.20, 1.03 and 1.66.
- **e. Phases:** the five rows in turn (the wander off, since decision 32) are bit for bit as REF up to the first BOW2 strike; after it every later strike's phases shift (it draws a second set, as an EDGE strike does): 2.0-2.3 dB re the peak (1.8-2.1 dB since live-engine decision 31, which also changes that sequence from the pool's first fill).
- **f. Strike to strike** (16 strikes 6 s apart, 0.05-0.55 s, HIT VARIATION as baked): 1.2 dB at 0.35, 0.9 dB at 0.65, 0.9 dB at 1.0 (revision 2: 1.2, 0.5, 0.5 dB; HIT VARIATION moves the velocity by up to 3 %, and the level table is steep in places).
- **g. Levels** (mono, dB re full scale after the output gain, HIT VARIATION as baked; BOW / BOW2 / difference, 0.05-0.55 s, then 0-1 s):

  | Velocity | 0.05-0.55 s | 0-1 s |
  |---|---|---|
  | Velocity | 0.05-0.55 s | 0-1 s | Loudness difference |
  |---|---|---|---|
  | 0.30 | −43.5 / −42.3 / +1.15 | −44.7 / −43.9 / +0.73 | +1.00 |
  | 0.45 | −40.5 / −39.4 / +1.05 | −41.7 / −41.0 / +0.71 | +1.00 |
  | 0.60 | −37.8 / −36.5 / +1.28 | −39.0 / −38.0 / +1.02 | +1.00 |
  | 0.75 | −35.5 / −33.8 / +1.68 | −36.8 / −35.3 / +1.46 | +1.01 |
  | 0.90 | −36.2 / −32.5 / +3.77 | −37.4 / −34.1 / +3.29 | +1.00 |
  | 0.95 | −35.8 / −31.1 / +4.67 | −37.0 / −32.6 / +4.33 | +1.00 |
  | 1.00 | −35.2 / −30.1 / +5.15 | −36.4 / −31.4 / +4.98 | +1.00 |

  The RMS columns no longer show the hits' loudness: BOW2's harder hits put more of their level into their sharper attacks, which the loudness weighs as the ear does (revision 3, above).
- **h. Decay times** (lone strikes, 50 ms energy frames, to −20 / −40 / −60 dB re the peak frame):

  | | 0.3 | 0.6 | 0.9 | 1.0 |
  |---|---|---|---|---|
  | BOW2 | 2.15 / 5.65 / 10.10 s | 1.80 / 4.35 / 7.60 s | 1.50 / 3.40 / 5.95 s | 1.25 / 2.90 / 4.85 s |
  | BOW2, first version | 2.15 / 5.65 / 10.10 s | 2.10 / 4.65 / 8.50 s | 2.05 / 4.30 / 6.90 s | 1.60 / 3.80 / 6.35 s |
  | BOW | 2.20 / 4.80 / 7.85 s | 1.95 / 4.30 / 6.85 s | 1.75 / 3.75 / 6.35 s | 1.65 / 3.60 / 6.05 s |

  Revision 2's expected values (1.5 / 3.4 / 5.95 s at 0.9, 1.25 / 2.9 / 4.85 s at 1.0, 0.3 unchanged) are met exactly.
- **The attack** (revision 2): BOW2's level in 0–30 ms re 100–400 ms after a lone strike, mono, 1–4 kHz / 4–8 kHz / above 8 kHz: at 0.3 −0.0 / +6.6 / +14.5 → +2.2 / +9.1 / +16.8 dB; at 0.6 +1.9 / +8.0 / +15.6 → +2.9 / +9.1 / +16.6 dB; at 0.9 +2.1 / +9.3 / +16.6 → +2.6 / +10.0 / +17.5 dB. The project session measured 1–4 kHz 0.7 → 3.1, 2.5 → 3.4 and 2.7 → 2.7 dB: the same rises at 0.3 and 0.6 within 0.2 dB, about 0.6 dB lower in level here (the measure's band filters or window); at 0.9 it rises 0.5 dB here, where the shorter decay lowers the 100–400 ms window.
- **i. No build-up** (0.6 every 250 ms for 20 s, then 10 s of silence; the last second of playing, the first and last second of silence, and 20-300 Hz in those seconds of silence): BOW −37.9 / −45.1 / −101.7 dB, −61.9 → −107.6 dB; BOW2 −36.1 / −45.3 / −95.1 dB, −75.2 → −112.1 dB. Nothing rises.
- **j. The added modes** take their phases from their own stream on BOW2 strikes as on EDGE strikes: BOW at 0.9 after a near-silent EDGE and after a near-silent BOW2 differ by −124.7 dB re the peak (after a BOW, which draws no second set: 1.4 dB).

### Cost

`cymbalis_bench` on this repo's Linux machine (48 kHz / 256, all slots playing): NOVA 11.8 → 13.1 % of a core (7.7x real time), mean strike 242 → 269 µs; revision 2 the same (13.3 % against main's bake's 13.3 % in the same session). Dense playing (44.1 kHz / 128, 3 runs): block median 280 → 291 µs, p99 909 → 1011 µs, `strike()` mean 283 → 303 µs. BOW2 strikes now cost as much as EDGE strikes (the NPZ coupling and an envelope).

### Merge impact

- **Engine:** the strike path picks envelope data per slot; the edge's data and path are unchanged. Per instrument, no shared state; the kit's engine inherits it.
- **Bake format and loader:** the optional per-slot `envelope_npz`. The kit's loader and bake pipeline must carry it, and NOVA's order: `bake_preset.py`, edge v2, bow shoulder v2, trims, skip thresholds.
- **Bench:** BOW2 strikes cost as much as EDGE strikes.
- **Saved state, parameters, MIDI, UI, dhpool, threading:** none.

## Crash 18"

Added 2026-11-29. CRASH 18" (an 18" crash; id `crash18`) is a preset of its own: DARK CRASH 18" (named KONSTAN CRASH 18" until 2026-11-29) stays as it is, and nothing maps one onto the other (DARK CRASH 18" was removed on 2026-12-05; its sessions open on the first preset, never on CRASH 18"). It was built from the owner's SPEAR captures (`docs/BASELINE_MANIFEST.md`, Crash 18") in the Bettis format, as Raven, Dark Crash 18, Extra Paper Thin and Crash 16, by the documented builder and T60 refit only (`build_preset.py --low-wash`, then `refit_t60.py`, as `SPEAR_Preset_Builder.md` in the project describes; neither is in this repo), plus one change the owner asked for: the 260 Hz pair's decay (below). No calibration by rendering and no values from another preset. The owner chose it from the project session's plugin-engine renders. It needs no new engine code: every mechanism it uses is one Crash 16 and Extra Paper Thin already have, its uncapped T60s included. Its preset JSON differs from Crash 16's only in its data files, its edge envelope window (`edge_band_env_onset_s` 11.4 s) and its `edge_rms_correction`. It is baked with `nl_amount = 0`. Every other preset bakes and plays bit for bit as before: their bakes, re-baked on main and on this branch, are identical, and the engine is unchanged (`tools/cymbalis_identity`, every preset, 20" MEDIUM NOVA RIDE included).

### What Crash 18 uses

| | Crash 18 (`Crash18_Baseline1.json`) |
|---|---|
| Modes | 900, 30.4 Hz–20.4 kHz. 756 seen in at least 2 bow captures; 144 seen only in the edge captures, with `exc` 0, 120 of them below 400 Hz (the crash wash, below): they sound only on edge strikes, through the NPZ velw (every one has velw in some row) |
| Velocity response | `hertz_vel_scale`, `tau_ref_ms` 0.2 (no participation tables) |
| Edge strikes (`edge_frac > 0.1`) | NPZ velw coupling (3 rows, at velocities 0.09, 0.308 and 1.0: Edge V1, V2 and V3, from the captures' levels; each row its own mode weights) and the NPZ band envelope, switched on by the all-zero trigger file: 22 bands, exactly the plugin's thirds, 547 frames (10.94 s of data), 11.4 s window, `edge_rms_correction` per band, level exponent `vel_gain_power` 1.0 |
| Bow and bell strikes | standard coupling with the neutral edge ratios (all 1) and the measured bell ratios (Bell V1–V3 against the upper half of the bow captures, V2–V3, each normalised to its capture, then to the 95th percentile and clipped to 1) as position weights |
| Onset ramp data | bow pk_t, velocity-bracketed edge pk_t (3 velocities), edge velocity tilt |
| Contact | none (`permode_contact` false, `tip_contact_ms` 0): instantaneous strikes |
| MF / LF accumulators | as Raven, Dark Crash 18, Extra Paper Thin and Crash 16 (MF in boost mode, depth 0.4, tau 3 s, max 1.4, 500 Hz–4 kHz; bow 1, edge 1, bell 0.2. LF in boost mode, depth 0.2, tau 3 s, max 1.7, cutoff 1.5 kHz; bow 0.5, edge 1, bell 0.1) |
| Wander, `vel_len_tilt`, onset gains, bloom, sparkle, stick click, attack noise, NL, edge level boost, rate jitter, hammering tilt | off |

**The builder's steps** (the manifest; `data/crash18_build_info.json`):

- **The crash wash** (`--low-wash`): besides the modes seen in at least two bow captures, up to 24 edge modes in each band below 400 Hz, so a crash strike has its low wash. They are the 120 edge-only modes below 400 Hz.
- **T60 refit from the bow captures** (`refit_t60.py`, the KONSTAN method, as Extra Paper Thin): 645 of the 756 bow modes refitted (median ×2.37); the others keep their T60 after V19's cap. The fingerprint holds the result.
- **Meant to be baked without V19's cap** (`T60_UNCAPPED`): 225 of the final T60s are above it (decision 5).

**The 260 Hz pair, shortened** (the owner, 2026-11-29: "remove or greatly shorten"; `mode_260_shortened` in `data/crash18_build_info.json`). In the bow captures the 260 Hz partial is strong at the strike and drops about 20 dB in the first 0.5 s; then a quieter partial at the same pitch rings on for 10 s or more. One mode with one decay can't do both. As built, the two modes at 260.46 and 261.11 Hz had T60s of 65.5 and 67.0 s: they rang at full strike level, held almost all of a bow hit's tail after 3 s (in the captures about 8 % of it), and after a minute of bow playing they were nearly all that was left ringing. Both now take the first half second's decay, T60 1.65 s (Bow V2 1.70 s, Bow V3 1.60 s). In the bake both are at 1.65 s; checked in memory below (150–300 Hz is now 82 dB under what is left after a minute of playing).

**The edge rows and their velocities.** Three rows, Edge V1–V3 (CrashSoft, CrashMedium, CrashLoud, with the stick's shoulder), at velocities 0.09, 0.308 and 1.0, the captures' levels against the loudest. Each row has its own mode weights (velw: the peak amplitude of the strongest partial within ±0.25 % of each mode, ^0.8) and its own band envelopes (the SPEAR band levels, loudest band 1, 20 ms frames, smoothed after 200 ms, extended past each capture by its late decay). Below 0.09 an edge strike takes the V1 row. Every row's envelope peaks in band 7 (449–566 Hz), at frame 9 (V1), 4 (V2) and 1 (V3).

### Bake and plugin

- **Bake** (`tools/bake_preset.py --preset crash18`; `tools/ab_common.py` `PRESETS`): `BELL` (1.0), `BOW` (0.5) and `EDGE` (0.0), no overlays, no articulation folder, and the copies `BELL_SHOULDER` (`bell_shoulder`, from `BELL`) and `BOW_SHOULDER` (`bow_shoulder`, from `BOW`) (`COPIED_ENTRIES`), as Crash 16. No `ENVELOPE_ON` entry: the trigger file switches the envelope on (`edge_npz.envelope_active` true, `onset_s` 11.4). Its T60s are baked without V19's cap (`T60_UNCAPPED`; decision 5). Every entry has the same calibration scalar, 0.087111 (0.087333 with the capped T60s). 5 slots, 900 modes; every locked file matches the manifest.
- **Preset** 18" MEDIUM-THIN CRASH, id `crash18`, after 16" THIN CRASH and before 14" HI HATS (`shared/cymbal/SlotTable.h`): 16" THIN CRASH's rows (`docs/UI_SPEC.md` section 8); packed at build time (231,172 bytes packed, from 534,243 bytes of JSON; the pack tool checks that it unpacks to the same JSON, bit for bit, and loads). Its wireframe cymbal `kCrash18Shape` (section 11), drawn at the common radius, whose bell radius, 0.28, is the hit display's bell zone (section 10).

### Live-engine decisions for Crash 18

1. **Slots.** As Crash 16: BELL and BELL2 play `bell` (TIP) or `bell_shoulder` (SHOULDER); BOW and BOW2 play `bow` (TIP) or `bow_shoulder` (SHOULDER); EDGE plays `edge` (SHOULDER, fixed). BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER (`docs/UI_SPEC.md` section 8). There are no shoulder captures for the bell and bow: the copies are tip data, to be tuned by ear (`docs/TUNING.md`; they have the NOVA SHOULDER PROFILE button, the bell profile on `bell_shoulder` and the bow profile on `bow_shoulder`).
2. **Level trims**, as for Crash 16: velocity 1.0, the mean level of the first 500 ms. BOW is matched to Nova BOW (tip) and never capped. BELL and EDGE go to their SPEAR targets (`data/crash18_build_info.json`, the loudest captures against the loudest bow capture), capped where one hit (99th percentile of 1024 hits) would peak above 0.9 before the output gain. `bell_shoulder` takes BELL's target; the copies come out with their sources' trims. The tuning block (decision 3) was applied first, so the cap is `--peak-limit 0.25365` (0.9 × 10^(−11/20), `docs/BUILDS.md`): `tools/cymbalis_trims --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=1.54 --spear-target BELL_SHOULDER=1.54 --spear-target EDGE=14.96 --peak-limit 0.25365`. Each bake entry records its target, cap and reason (`slots[].level_trim`, with `target_reason`).

   | Entry | Target vs BOW | Trim | Level vs BOW | Peak of one hit with trim (99th percentile), before the output gain | Capped |
   |---|---|---|---|---|---|
   | BOW | 0 dB | −2.74 dB | 0 dB | 1.02 | no (BOW) |
   | BOW_SHOULDER | 0 dB (BOW's) | −2.74 dB | 0 dB | 1.02 | no (BOW's target) |
   | BELL | +1.54 dB | +9.93 dB | +0.20 dB | 0.90 | yes (+11.27 dB would peak at 1.06) |
   | BELL_SHOULDER | +1.54 dB (BELL's) | +9.93 dB | +0.20 dB | 0.90 | yes (as BELL) |
   | EDGE | +14.96 dB | +2.68 dB | +0.09 dB | 0.90 | yes (+17.55 dB would peak at 5.0) |

   **These differ from the project session's** (BELL +0.27, BOW −13.74, EDGE +2.68 dB capped, +11.09 dB above BOW) by 11 dB on BOW and by 9.66 dB on BELL; EDGE is the same. The project session's figures are exactly what the tool gives on this bake **without its tuning block** (so without the −11 dB output gain) and with the peak limit at 0.9 (checked: BELL +0.27, uncapped, at its target; BOW −13.74; EDGE +2.68, capped, +11.09 dB above BOW). The cap then comes out the same, since the peak and the limit both move by 11 dB, but BOW and BELL are matched against Nova BOW 11 dB too loud, and once the −11 dB is in place they would play 11 dB under Nova BOW and every other preset's BOW. That is the case `docs/BUILDS.md` warns about ("a new preset gets its tuning block before its trims are measured"). The stored trims follow the documented method, as Crash 16's: BOW at Nova BOW's level. As a consequence BELL and EDGE are both capped, EDGE 14.9 dB under its SPEAR target, so EDGE at velocity 1.0 is about as loud as BOW (with the project session's trims it was 11.09 dB above BOW, with BOW 11 dB quieter than the other presets). The owner's call; each trim is the bake's `gain_db`, to change by ear.
3. **Tuning block** (`tools/apply_tuning.py`), as Crash 16's: `output_gain_db` −11.0, `hit_variation` true, and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear (`vel_0.6_db` 4.437, `vel_0.3_db` 10.458). EDGE is not touched: its NPZ rows are already linear in velocity. EDGE VOICE FROM BOW is not in the block, so it starts at 0 %, as Crash 16's.
4. **Seed.** The strike-phase sequence starts from Crash 18's seed, 13 (Raven's, Dark Crash 18's, Extra Paper Thin's, Crash 16's and Stine's too).
5. **No T60 cap**, as Dark Crash 18, Extra Paper Thin, Crash 16 and Stine: `crash18` is in `T60_UNCAPPED`, so each mode's T60 is max(fingerprint `t60` × `t60_scale`, 0.02), the contact-phase mode step is recomputed from it, and so is the calibration scalar (0.087333 → 0.087111). 225 of the 900 T60s differ from the capped ones, the manifest's count. The task's figures, 227 and 0.08732822 → 0.08710581, are those of the data before the 260 Hz pair was shortened (checked by baking a copy with the pair's T60s set back to 65.458 and 66.9964 s: exactly 227 and those scalars): the pair was then above the cap. 11 modes ring longer than 12 s, the longest 31.6 s at 456.1 Hz (then 18.5 s at 380.9 Hz, 15.7 s at 854.2 Hz, 14.1 s at 1683.8 Hz).

Its skip threshold factors ("One silence rule: 140 dB below a full hit", above): BELL and BELL_SHOULDER 7.148e-8, BOW and BOW_SHOULDER 3.466e-7, EDGE 1.707e-7.

Its CPU cost (`cymbalis_bench`, 60 s, every slot playing, this container): 4.45 % of a core at 44.1 kHz with 256-sample blocks (about 22× real time; the project session measured 5.25 %), 4.80 % at 48 kHz with 64-sample blocks and 6.76 % at 96 kHz.

**Checked in memory** (FastEngine on the bake; nothing written):

- **Level against velocity** (RMS of the first 500 ms against velocity 1.0, HIT VARIATION off; the project session's values in brackets). It rises on all three:

  | | 0.15 | 0.3 | 0.45 | 0.6 | 0.8 |
  |---|---|---|---|---|---|
  | BOW | −18.2 (−18.2) | −11.6 (−11.5) | −7.7 (−7.7) | −4.9 (−4.9) | −2.1 (−2.1) |
  | BELL | −18.5 (−18.4) | −11.8 (−11.7) | −7.8 (−7.7) | −5.0 (−5.0) | −2.2 (−2.2) |
  | EDGE | −21.0 (−20.8) | −16.8 (−17.1) | −9.5 (−9.5) | −2.8 (−2.7) | −1.5 (−1.4) |

  Every value within 0.3 dB of the project session's. At velocity 1.0 BOW, BELL and EDGE are at −29.5, −29.3 and −29.4 dB full scale.
- **The edge's late brightness** (the spectral centroid of 0.4–0.8 s, power-weighted, L+R): 1.36 kHz at 0.15, 2.60 at 0.3, 3.25 at 0.45, 3.91 at 0.6, 4.64 at 0.8, 5.18 at 1.0 (the project session: about 1.4 to 5.2 kHz). Magnitude-weighted it is 2.46 to 5.36 kHz.
- **No low hum:** a minute of BOW hits (one every 0.3 s, velocities uniform 0.5–0.75, seeded, HIT VARIATION as baked), then 5 s of silence. In the last half second (4.5–5.0 s after the last hit) the level is −57.4 dB full scale, and 150–300 Hz is 82.3 dB under it: the 260 Hz pair is gone. What is left is the long mid partials: the bands 449–566 and 566–713 Hz (each −5.5 dB of it) and 1.43–1.80 kHz (−6.7 dB); the strongest peaks 456.2 Hz (−9.0 dB), 702.5 Hz, 1683.6 Hz, 1337.8 Hz and 2512.7 Hz. While playing, −26.1 dB full scale. The project session measured −75.9 dB full scale with 150–300 Hz at −37.6 dB of what was left; its level was measured with its trims (BOW 11 dB lower, decision 2) and its window and velocity sequence are not given, so the figures are not comparable directly. With V19's cap, as a test (not shipped), the same run leaves −70.8 dB full scale.

### Things in the Crash 18 data or engine that look wrong (ported as they are)

- **The 456.1 Hz mode rings for 31.6 s**, 3.5 × its band's measured decay (9.08 s, 449–566 Hz; `t60_band_measured_s`), and it is what is left loudest after a minute of bow playing (above), with the other long mid modes (380.9 Hz 18.5 s, 702 Hz, 854.2 Hz 15.7 s, 1683.8 Hz 14.1 s, 2513.3 Hz 13.1 s against 7.1 s). 204 of the 657 excited bow modes in the 22 bands ring longer than their band's measured decay.
- **The edge's level is not steady between its V2 and V3 rows.** RMS of the first 500 ms against velocity 1.0: −16.6 dB at 0.308 (the V2 row), −14.5 at 0.35, −12.0 at 0.4, −9.5 at 0.45, −6.8 at 0.5, −4.2 at 0.55, −2.8 at 0.6, −2.0 at 0.7, −1.5 at 0.8, −0.8 at 0.9. It climbs 14 dB from 0.308 to 0.6, then only 2.8 dB to 1.0 (BOW: 6.4 dB, then 4.9 dB). The rows peak in band 7 at different frames (V1 9, V2 4, V3 1) and the engine normalises a blend of two rows by the blend's own peak (`startEnvelope`), which lifts the blends, as Stine's and, before its rows were aligned, Crash 16's. The project session's values show the same.
- **The rows' mode weights differ widely in the low range:** the cosine similarity of the velw below 400 Hz is 0.14 between V1 and V3 and 0.22 between V2 and V3 (0.52 and 0.71 over all modes). Crash 16's loud edge sounded like another cymbal for the same reason, until its rows shared one set of velw.
- **Two modes below the lowest band (89 Hz), at 30.4 and 62.5 Hz**, both excited (`exc` 0.026 and 0.010, T60 11.7 s, bell ratios 1.0 and 0.85). A 30 Hz partial on an 18" crash is unusual; it may be rumble in the captures.
- **`edge_rms_correction` is at its cap in the four lowest bands** (×4, 89–178 Hz), as Crash 16's and Stine's.
- **73 modes have bell ratio 0**, 14 of them with `exc` above 0: a bell strike leaves those out; a bow strike plays them.
- **The NPZ envelopes are a little shorter than the window**: 10.94 s of data for an 11.4 s window; the last frame is held to the window's end, as for the other NPZ presets.
- **BELL and EDGE stay below their SPEAR targets** once capped (decision 2): BELL 1.34 dB under, EDGE 14.87 dB under (EDGE at its target would peak at 5.0 before the output gain).
- **BOW peaks at 1.02 at velocity 1.0** before the output gain (99th percentile, with its trim): BOW is never capped, by the rule.
- **The pk_t ramps have no effect** with the envelope on (as for the other NPZ presets): the edge pk_t and the edge velocity tilt are inaudible, and bow strikes never ramp.
- **The calibration does not see the envelope** (as for the other NPZ presets); the trims make up for the level.
- **`data/crash18_build_info.json` says the pair rang "for 40–66 s"**; the manifest says 65–67 s, and its `t60_before_s` 65.5 and 67.0 s.

### Merge impact (the rule from 2026-11-26)

- **Engine:** none new. CRASH 18" uses the mechanisms the NPZ rides have, in its own `FastEngine`: a preset like the others for the kit's engine pool, about 4.5 % of a core at 44.1 kHz here.
- **Bake pipeline:** one more preset in `bake_preset.py` (`COPIED_ENTRIES`, `T60_UNCAPPED`), which the kit's pipeline must carry.
- **UI:** one more shape for the shared wireframe renderer, no new fields.
- **Saved state:** a new preset id, `crash18`.
- **Parameters, MIDI, dhpool, threading:** none.
- **Bench:** the kit bench's preset list does not include it yet (its cases are 1 to 10 cymbals, ten in the list); the per-preset CPU benchmark and the dense block times do.

## 18" THIN DARK CRASH

Added 2026-12-16. One preset of one bake: **18" THIN DARK CRASH** (id `thin_dark_crash_18`), an 18" crash built from the owner's SPEAR captures of an 18" crash, last in the list after 18" CHINA LOW. The owner approved the sound by ear from the project session's renders on 2026-12-15, at the point the preset was named (the edge as built, bow version 4 and bell version Kc, heard together), and the drawing from the project session's page mockup (`docs/UI_SPEC.md` section 11). Its bake is the project session's, committed as a locked base file (`docs/BASELINE_MANIFEST.md`, "18" THIN DARK CRASH"), as PRIMAL STACK's bases are; the compiled-in bake is it with the owner's tuning of 2026-12-16 applied ("The owner's tuning" below; `docs/BUILDS.md`, "18" THIN DARK CRASH").

**No engine change.** The preset plays through the engine as 18" MEDIUM-THIN CRASH does ("Crash 18"" above): one engine copy, 900 modes, the edge on its recorded envelope data (`edge_npz`, its envelope on), the T60s without V19's cap. What changed: the `SlotTable.h` entry; the packed list (`CMakeLists.txt`); the drawing (`CymbalShapes.h`'s `kThinDarkCrash18Shape` and two additions to the dent model, off by default, `docs/UI_SPEC.md` section 11); the preset list, seventeen rows (section 6); the CPU benchmark step; and the test tools (the mouse test's `thindark`, `HitTiming.cpp`, `wire.cpp` and `wire.sh`).

### How it was built (outside the repo)

The project session built it from the captures with the standard SPEAR builder and then by ear; the captures, the SPEAR files and the builders' scripts are not in the repo, so the bake cannot be rebuilt from `presets/`.

- **Built** with the standard builder, `--low-wash` (the crash wash: edge modes below 400 Hz besides the bow's, as Crash 18), then the per-mode T60 refit, and baked with the T60s uncapped (`T60_UNCAPPED`; the bake's note: 207 of the 900 T60s differ from the capped ones, calibration scalar 0.081819 → 0.081243).
- **Bow, by ear (version 4):** a few short-lived bow modes below 1.5 kHz, which hummed in the attack, turned down; lingering highs above 1 kHz shortened to 1.5 times their neighbours' ring times; the bow thinned, its `exc_norm` raised to the power 1.5; ring times above 1 kHz held under V19's cap curve.
- **Bell, by ear (version Kc),** built the crashes' way: each mode's bell level from the bell captures; for the modes the bow doesn't sound, a bow `exc_norm` 20 dB under the bell level, so that the bell can sound them; the bell's six strongest own tones keep their captured ring times; the bell's band levels matched to its loud capture.
- **Edge:** as built. Three NPZ rows at velocities 0.121, 0.389 and 1.0, each with its own mode weights, and band envelopes in 22 bands, 650 frames of 20 ms (13.0 s of data) in a 13.5 s window, level exponent 1.0.
- **In the bake already:** the tuning block (`output_gain_db` −11, HIT VARIATION, FIXED PHASES and SPACED STEREO on, and on `bell`, `bow`, `bell_shoulder` and `bow_shoulder` the velocity curve that makes the Hertz law's v² linear, `vel_0.6_db` 4.437 and `vel_0.3_db` 10.458, as Crash 18's); the level trims (below); the skip thresholds, measured on this bake (`cymbalis_trims --skip-thresholds`, 16 hits, median: BELL and BELL_SHOULDER 2.707e-7, BOW and BOW_SHOULDER 2.051e-7, EDGE 1.967e-7); geometry, `diameter_in` 18. Baked with `nl_amount` 0, seed 13. Its `preset` field names `presets/thin_dark_crash_18/ThinDarkCrash18_Baseline1.json` and its `sources` the builder's data files; neither is in the repo, as PRIMAL STACK's bases name theirs.
- **Its modes:** 900, 30.2 Hz to 20.0 kHz; 97 with `exc_norm` 0 (87 of them below 400 Hz, the wash), 93 of which have edge weights in some row: they sound on edge strikes only. The longest ring times: 24.8 s at 297.0 Hz and 23.1 s at 300.4 Hz (both weak, 43 and 50 dB under the strongest mode's `exc_norm`), 18.0 s at 624.5 Hz, 15.0 s at 838.9 Hz, 14.6 s at 396.5 Hz.

### Rows and slots

18" MEDIUM-THIN CRASH's five rows exactly (`docs/UI_SPEC.md` section 8): BELL and BOW TIP or SHOULDER, starting on TIP; EDGE SHOULDER only; BELL2 and BOW2 the choice, starting on SHOULDER; the same entries, blend knobs and default notes (60, 62, 64, 61, 63). Its slots: `BELL` (position 1.0), `BOW` (0.5), `EDGE` (0.0) and the copies `BELL_SHOULDER` (of `BELL`) and `BOW_SHOULDER` (of `BOW`). Its four stick choices are saved per preset (`stick_thin_dark_crash_18_BELL`, `_BOW`, `_BELL2`, `_BOW2`).

### Level trims and the EDGE's headroom

The trims are the project session's, in the bake (`slots[].level_trim`): velocity 1.0, the mean level of the first 500 ms, BOW matched to Nova BOW, BELL and EDGE to their SPEAR targets against BOW, capped where one hit (99th percentile of 1024 hits) would peak above `peak_limit`.

| Entry | SPEAR target vs BOW | Trim | Peak of one hit with trim (99th percentile), as recorded | Capped |
|---|---|---|---|---|
| BOW | 0 dB | +2.06 dB | 0.234 | no (BOW) |
| BOW_SHOULDER | (BOW's) | +2.06 dB | 0.234 | no (the same as BOW) |
| BELL | −1.86 dB | −0.93 dB | 0.167 | no |
| BELL_SHOULDER | (BELL's) | −0.93 dB | 0.167 | no (the same as BELL) |
| EDGE | +19.76 dB | +14.97 dB (+21.33 dB at its target) | 0.899 | yes |

**The EDGE's cap was measured after the output gain** (`peak_limit` 0.9 on every entry; the other presets use 0.25365, which is 0.9 before the −11 dB output gain, `docs/BUILDS.md`, "Headroom"). Only the EDGE is capped: BELL's and BOW's peaks are under 0.25365 too, so the house limit would not have capped them either. So the EDGE sits about 11 dB hotter against the bow than the house cap allows: one EDGE hit at velocity 1.0 peaks at about 0.90 at the output, before Volume (18" MEDIUM-THIN CRASH's EDGE about 0.25), and `cymbalis_bench`, every slot playing, reports peaks of 1.09 to 1.15 over its 600 strikes. **The owner approved this balance by ear;** the trims are left as they are.

### The owner's tuning (2026-12-16): the preset's defaults

The compiled-in bake is not the base bake's copy: it is the base bake with the owner's tuning file of 2026-12-16 written into it by `tools/apply_tuning.py`, and the skip thresholds measured again on the result (`docs/BUILDS.md`, "18" THIN DARK CRASH", the rebuild rule and the values). MD5 `d78aab9a91a5b305292a5986d1fb85b2` (since 2026-12-17, with EDGE SWELL's D and loudness tables, `f0f06edc5881c356b4c00a7eb1ab9f87`: "EDGE SWELL" below); the base bake (`fee0479b…`) is unchanged, the record of the sound approved when the preset was named. The owner keeps a tuning file of the base bake's values to go back to.

**Why.** On the EDGE, from about half velocity up, a high hiss builds just after the attack and dies before the rest of the modes have decayed, at about 10.2 kHz (band 20, 9.05–11.4 kHz). It grows with the loud layer's share (row 3, velocity 1.0) and is not in a resynthesis of the loud capture's SPEAR partials. In the capture that band is carried by many partials that start 50–140 ms after the onset, peak at 0.1–0.25 s and are gone by 0.3–0.4 s; the engine plays the band's tones from one shared band envelope, all starting together, and cannot start some of a band's tones late. The data fits tried in the project session (onset smoothing, row and envelope reshaping, mode and attack refits, nearest-tone weights, per-layer band levels) all left it audible, so the owner tuned it out by ear on the TUNING page. The main fix is band 20's ring length, ×0.307 (cymbal-wide, so every row's band 20 rings shorter), with its neighbours' ring lengths lengthened (bands 19 and 21 ×1.106 and ×1.235); band 20's EDGE gain −3.99 dB helps. An engine that could give a band's tones their own onsets is a possible later change; nothing here changes the engine.

**What else the file holds:** EDGE level +11.04 dB (was +14.97); the cymbal's hit scatter, plate thickness, brightness spread and wander values; the shoulder rows voiced on their own (BELL_SHOULDER −5.57 dB, BOW_SHOULDER −2.13 dB, each with its own band and attack gains; before, each had its tip's level and voice). BELL and BOW are as in the base bake. The trims and skip thresholds now in the bake:

| Entry | Trim (base bake) | Trim (tuned) | Skip threshold (tuned) |
|---|---|---|---|
| BELL | −0.93 dB | −0.93 dB | 2.675e-7 |
| BOW | +2.06 dB | +2.06 dB | 2.016e-7 |
| EDGE | +14.97 dB | +11.04 dB | 2.101e-7 |
| BELL_SHOULDER | −0.93 dB | −5.57 dB | 9.329e-7 |
| BOW_SHOULDER | +2.06 dB | −2.13 dB | 4.3e-7 |

### Checks of the tuned bake (2026-12-16; scratch harnesses, nothing written to the repo)

1. **Its pack:** `cymbalis_pack_bake` 240,748 bytes from 577,649 bytes of JSON; the unpack check gives the same tree, 23 of 23 damaged copies the same, its lock `0x2c2af3803ae9836c` the same as `tools/bake_lock.py`'s.
2. **Levels** (single hits, the first 0.5 s, before Volume, 48 kHz, the mean of the two channels' dB; tuned, with the base bake's on the same harness in brackets, which match check 2 of the base bake below):

   | 48 kHz | 0.2 | 0.5 | 0.8 | 1.0 |
   |---|---|---|---|---|
   | BELL | −45.7 (−46.4) | −36.4 (−37.1) | −31.7 (−32.4) | −29.5 (−30.2) |
   | BOW | −45.1 (−45.9) | −36.1 (−36.9) | −31.4 (−32.3) | −29.3 (−30.2) |
   | EDGE | −39.1 (−35.4) | −28.1 (−25.1) | −21.0 (−18.4) | −18.7 (−16.2) |
   | BELL_SHOULDER | −42.5 (−46.4) | −32.4 (−37.1) | −27.3 (−32.4) | −24.8 (−30.2) |
   | BOW_SHOULDER | −43.5 (−45.9) | −34.8 (−36.9) | −30.3 (−32.3) | −28.2 (−30.2) |

   BELL and BOW are 0.7–0.9 dB louder with the same trims: the cymbal values (plate thickness, wander, hit scatter) move every row. The EDGE is 2.5–3.7 dB quieter, the shoulders 2.1–5.6 dB louder.
3. **Peaks** (velocity 1.0, 16 hits, the first second, both channels, before Volume; the largest and the median; on the scratch renderer, so the base bake's numbers differ a little from check 3 of the base bake below):

   | 48 kHz | Tuned | Base bake |
   |---|---|---|
   | BELL | 0.212 / 0.188 | 0.195 / 0.189 |
   | BOW | 0.239 / 0.215 | 0.233 / 0.229 |
   | EDGE | 0.845 / 0.644 | 0.914 / 0.903 |
   | BELL_SHOULDER | 0.424 / 0.368 | 0.195 / 0.189 |
   | BOW_SHOULDER | 0.319 / 0.258 | 0.233 / 0.229 |

4. **Cost:** `cymbalis_bench --bake`, 30 s, 256-sample blocks, one run: 5.35 % at 44.1 kHz, 6.07 % at 48 kHz, 9.55 % at 96 kHz of one core (10.5× real time at 96 kHz); the bench's peak 0.887–0.896. Within the 3× rule; CI's benchmark step runs it again.

### Checks (2026-12-16, of the base bake, before the owner's tuning; in memory; scratch harnesses, nothing written to the repo)

1. **The preset plays as its base bake:** the preset from its pack (through the instrument layer's preset library) against `presets/thin_dark_crash_18/base/thin_dark_crash_18.bake.json` loaded from the file, the float output sample for sample, 0 of 288,000 samples differing for each of EDGE at velocity 0.8 and BOW, BELL, BELL_SHOULDER and BOW_SHOULDER at 0.7, 3 s each at 48 kHz. At the time the compiled-in bake was the base bake's copy, the same MD5 (now it holds the owner's tuning, above).
2. **Levels** (single hits on a fresh engine, the first 0.5 s, before Volume, HIT VARIATION on as baked; dB full scale; the same at 44.1 kHz to 0.1 dB, and within 0.2 dB with HIT VARIATION off):

   | 48 kHz, both channels (the mean of the two channels' dB) | 0.2 | 0.5 | 0.8 | 1.0 |
   |---|---|---|---|---|
   | BELL, BELL_SHOULDER | −46.4 | −37.1 | −32.4 | −30.2 |
   | BOW, BOW_SHOULDER | −45.9 | −36.9 | −32.3 | −30.2 |
   | EDGE | −35.4 | −25.1 | −18.4 | −16.2 |
   | EDGE, the RMS of (L + R) / 2 | −36.9 | −27.5 | −21.3 | −19.1 |
   | EDGE, the project session's (44.1 kHz) | −36.9 | −27.5 | −21.3 | −19.1 |

   The project session's EDGE row is the RMS of the channels' mean, (L + R) / 2, exactly (0.0 dB at every velocity, at 44.1 and at 48 kHz), the measure 18" CHINA LOW's renders used too ("18" CHINA LOW", check 4). Measured on each channel the EDGE is 1.5, 2.4, 2.9 and 2.9 dB louder: the two channels are only partly alike (each mode has its own left and right pick-up gain), the less so the harder the hit. With SPACED STEREO off the gap is the same within 0.4 dB, and every level in the table moves by 0.3 dB at most. Not changed.
3. **Peaks** (each slot at velocity 1.0, 16 hits, each the next draw of the phase sequences, the first second, both channels, before Volume; the 99th percentile of 16 is the largest; in brackets the median and the first hit):

   | 48 kHz, HIT VARIATION as baked | 18" THIN DARK CRASH | 18" MEDIUM-THIN CRASH |
   |---|---|---|
   | BELL, BELL_SHOULDER | 0.190 (0.184; 0.169) | 0.225 (0.199; 0.198) |
   | BOW, BOW_SHOULDER | 0.210 (0.206; 0.175) | 0.192 (0.167; 0.173) |
   | EDGE | 0.883 (0.880; 0.753) | 0.252 (0.205; 0.204) |

   At 44.1 kHz: EDGE 0.898 (the bake's recorded 0.899, first hit 0.770 against its 0.773), BOW 0.213, BELL 0.196; 18" MEDIUM-THIN CRASH's EDGE 0.253. With HIT VARIATION off within 0.01. Reported, not changed.
4. **Every other preset as on `4011875`:** the processor identity tool, the reduced set, 120 cases bit for bit with the TUNING page and 102 without (output, editor reads and saved session; the session without the new preset's stick choices, "18" CHINA LOW", "The processor identity check"); `CymbalisSnapshot` byte for byte, every other preset and both page sizes; `tools/cymbalis_identity/wire.sh` every other shape's colours bit for bit.
5. **The instrument test, the unpack check (with the locks) and `CymbalPageTest`:** every check passed; they walk every preset and cover the new one (it loads, its rows' entries and twin bakes are its bake's; its pack unpacks to the same tree, its lock `0x2c2af3803ae9836c`; its page draws).
6. **The trims measured again** (`cymbalis_trims` on a scratch copy, the method above, `--peak-limit 0.9`; nothing written to the bake): EDGE +14.98 dB, capped, as stored; BOW +2.64 dB, against +2.06 stored; BELL −2.28 dB for its target, against −0.93 stored. See "Anything in the data that looks wrong".

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (one core, busy; two runs each, the range), % of one core:

| Preset | 44.1 kHz | 48 kHz | 96 kHz | Real time at 96 kHz |
|---|---|---|---|---|
| 18" MEDIUM-THIN CRASH | 6.32 % | 6.47 % | 10.49 % | 9.5× |
| 18" THIN DARK CRASH | 5.25–5.55 % | 5.91–6.02 % | 9.73–10.05 % | 10.0–10.3× |

The project session measured 7.0, 7.7 and 12.5 % (18" MEDIUM-THIN CRASH 8.0 % at 48 kHz). The 3× rule is CI's to judge: its CPU benchmark step runs the preset at 44.1, 48 and 96 kHz. Of the base bake: the pack was 239,832 bytes (240,748 with the owner's tuning); the Linux VST3 is 14,980,320 bytes with it (14,735,656 on `4011875`).

### Anything in the data that looks wrong

Nothing that stops the preset; reported, not changed:

- **BELL_SHOULDER's attack** (the owner's tuning): its attack gains (+12 dB on bands 12–14) make its full-hit peak 19.4 dB over its level (`cymbalis_trims`, peak 0.758 at velocity 1.0 in that tool's measure), and its peak at velocity 1.0 is about twice BELL's (check 3 of the tuned bake). Approved by ear; noted for the kit's headroom.

- **The EDGE's headroom** (above): one hit of the base bake at velocity 1.0 peaks at about 0.90 before Volume (0.85 at most with the owner's tuning, median 0.64), 11 dB over what the house cap allows, and dense playing goes over full scale (the bench: 1.09 to 1.15). At Volume's default, 0 dB, hard EDGE playing clips a host's master. Approved by the owner by ear.
- **The level trims' records describe an earlier bow and bell.** Each entry's `level_trim` records a measured gain and an RMS that do not give its stored trim (BOW: measured −1.95 dB, stored +2.06 dB; BELL: measured +6.72 dB, stored −0.93 dB), and measured again today (check 6) the method gives BOW +2.64 dB and BELL −2.28 dB: the bow and bell revisions (versions 4 and Kc) changed their levels after the trims were measured, and the trims were set again by hand. As it plays, BOW is 0.58 dB under Nova BOW, and BELL is at BOW's level (check 2: −30.2 dB both at velocity 1.0) rather than its target, 1.86 dB under. Small, and approved by ear.
- **The project session's level table** reads "the mean of the channels" as the RMS of (L + R) / 2 (check 2), which it matches exactly; measured on each channel the EDGE is up to 2.9 dB louder than the table reads. A note on the measure, not a fault in the data.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 18" THIN DARK CRASH, `thin_dark_crash_18`, one engine copy, as any cymbal; its type in the kit, a crash, is Modalis's call.
- **Preset indices:** `kNumPresets` 16 → 17, the new preset last. Every existing preset keeps its index and id.
- **Bakes:** the kit's preset pipeline carries one more full bake, 240,748 bytes packed (with the owner's tuning); it needs no other bake.
- **UI:** `kThinDarkCrash18Shape` and the two dent-model additions (`DentZone::dark` and `Dents::zonesWithSpiral`, both off by default, `docs/UI_SPEC.md` section 11) reach the shared page and the KIT page renderer. Every other cymbal draws exactly as before.
- **Headroom:** its EDGE peaks about 10 dB higher than the other cymbals' at velocity 1.0 (above), and BELL_SHOULDER about twice BELL. In a kit it is by far the loudest cymbal, so watch the kit's headroom.
- **Nothing else:** no host parameters, no tuning keys, no saved-state format change (the session saves its four stick choices as it saves every preset's), no engine or dhpool change; every other cymbal plays bit for bit.

## PRIMAL STACK

Added 2026-12-12 (part 1 of 2: the sound, the pieces in the instrument layer, the rows, the TUNING page and the tuning files; part 2, the drawing and the hit display, followed the same day: `docs/UI_SPEC.md` section 11). **20" 13" 9" PRIMAL STACK** (id `primal_stack`; the owner's working name, "for now") is a stack of three pieces on one stand: a china stack at the bottom (CHINA), closed hats sitting on it (HATS) and a 9" bell upside down on the hats (CHIME). The owner chose every setting by ear from the project session's renders (2026-12-11/12). The live-engine decisions are 38 to 42 above.

### Pieces and parts

A **piece** is what the owner sees and tunes. A **part** is one bake and one engine copy (`FastEngine`). Since 2026-12-14 (decision 42) **each piece is one part.**

- **Until then** each captured row of the china and the hats was built as its own bank (its TIP and its EDGE have slightly different modes), so those pieces had two parts each: `china_tip` and `china_edge`, `hats_tip` and `hats_edge`. That was five engine copies and 7,826 modes. Each copy had its own cymbal-wide state (re-hit damping, the LF/MF build-up, cascade, merges, wander), so a TIP hit never touched the EDGE row's ring.
- **Now** each of the china and the hats is its EDGE part's bake with one entry more, `TIP`. That entry is the TIP part's `EDGE` entry carrying the TIP part's `edge_npz` as its own envelope data (decision 25; `tools/merge_stack_part.py`, "The data" below). One copy plays both rows of a piece on the EDGE part's bank, as one plate would.
- **The two banks are index-aligned:** the same mode count, the same envelope bands mode for mode and the same frame-decay period. The tool checks this and prints the figures:

| Piece | Frequencies, TIP part against EDGE part | Ring times, TIP / EDGE |
|---|---|---|
| CHINA | within 0.049 % mode for mode (largest at mode 22) | median 1.021, extremes 0.23 and 3.55 |
| HATS | within 0.050 % (mode 423) | median 1.019, extremes 0.37 and 2.01 |

So the TIP row keeps its own attack (its envelope data, captures, gains and articulation values) and loses only its own bank. Check 2 below measures what that changes.

| Piece | Part (`resources/presets/primal_stack_<part>.bake.json`) | Modes | Default PITCH | Noise layer | Geometry (SPACED STEREO) |
|---|---|---|---|---|---|
| CHINA | `china` (entries `TIP` and `EDGE`) | 1,600 | −6 semitones | yes | 18" |
| HATS | `hats` (entries `TIP` and `EDGE`) | 1,513 | 0 | yes | 14" |
| CHIME | `chime` (one bank, both rows) | 1,600 | 0 | no | 8" |

Three engine copies, 4,713 modes in all, summed into one stereo output before Volume and Pan. The drawing's 20" / 13" / 9" is part 2's and changes no sound.

### Rows

| Slot | Label | Piece | Part | Entry | Position | Stick box | Captures (envelope velocity, `gain_db`) |
|---|---|---|---|---|---|---|---|
| 0 | CHINA TIP | CHINA | `china` | `TIP` | 0.0 | TIP, fixed | 4: 0.178 +16.20, 0.330 +9.98, 0.682 +5.98, 1.0 +1.03 |
| 1 | CHINA EDGE | CHINA | `china` | `EDGE` | 0.0 | SHOULDER, fixed | 2: 0.617 +9.29, 1.0 +6.40 |
| 2 | HATS TIP | HATS | `hats` | `TIP` | 0.0 | TIP, fixed | 1: 1.0 +5.67 |
| 3 | HATS EDGE | HATS | `hats` | `EDGE` | 0.0 | SHOULDER, fixed | 1: 1.0 +9.11 |
| 4 | CHIME TIP | CHIME | `chime` | `CTIP` | 0.5 | TIP, fixed | not round robin: +5.82 dB |
| 5 | CHIME EDGE | CHIME | `chime` | `CEDGE` | 0.5 | SHOULDER, fixed | not round robin: +5.69 dB |

- Every china and hats row plays an NPZ envelope strike at 0.0, which is how each was built.
  - The EDGE rows play their part's `EDGE` entry on the bake's `edge_npz`, as before.
  - The TIP rows play the `TIP` entry on its own envelope data (decision 42): the TIP part's `edge_npz`, the bow captures.
  - The parts' `BELL` and `BOW` entries are the builder's and play nowhere.
- The chime's rows are its two own-mode entries (decision 35), struck at 0.5, where they were fitted.
- For the hats the owner asked for one capture per row: their round robins changed pitch from hit to hit.
- The rows play the cymbals' shared notes, each slot's own default (60 to 65; slot 5's is RIM's, F3). No blend knobs, pedal or sizzle chain (`docs/UI_SPEC.md` section 8). Its drawing, each row striking its own piece, is part 2's (`docs/UI_SPEC.md` section 11).

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "PRIMAL STACK"): the five base bakes in `presets/primal_stack/base/` (still one per captured row) and the rows data `presets/primal_stack/data/primal_stack_rows.json`, from the project session, built from captures and recordings that are not in the repo. Each base bake has a tuning block (output gain −11 dB, the values chosen) and a geometry block; none has level trims or skip thresholds. Decision 42 changed none of it.
- **The build** (`docs/BUILDS.md`, "PRIMAL STACK"):
  1. Copy the five base bakes; `tools/add_stack_rows.py` on all five, as before (a `stack` block on each bake, a `stack_row` block on each entry a row plays, the piece's `pitch_semitones` and, with noise, `noise_level_db` in its tuning block). No level trims: the rows' gains carry the levels.
  2. `tools/merge_stack_part.py` merges each piece's TIP part into its EDGE part: `china` from `china_tip` and `china_edge`, `hats` from `hats_tip` and `hats_edge`.
  3. The skip thresholds and the geometry block on the three bakes as built.

  The four intermediate part bakes are not kept. Each of the three is packed and compiled in as any bake.
- **`add_stack_rows.py`'s checks:** each capture's velocity is one of its part's `edge_npz.velocities`; frame and band counts; finite values, share 0..1, noise ≥ 0; nothing else in the bake changes; a bake that already has the block is refused. The loader reads the block with checks of the same kind; a bake without it loads and plays as before.
- **`merge_stack_part.py`** writes the EDGE part's bake with one entry more, `TIP`, after its last entry:
  - The entry is a copy of the TIP part's `EDGE` entry (calibration, params, effective values, onset gains, `stack_row` and the rest), without a skip threshold (step 3 measures it).
  - Its `envelope_npz` is the TIP part's `edge_npz` fields, plus `remap_exponent` and `frame_decay_restart` from the TIP part's tuning block (0.5 and false for both pieces) and `source`, the TIP part's base bake and its MD5.
  - The tuning block is the EDGE part's, with a `tip` articulation from the TIP part's `edge` articulation where it has one (neither piece's has).
  - The stack block's `part` becomes the piece.
- **`merge_stack_part.py` refuses** anything unexpected:
  - two stack parts of the same preset and piece, each with a round-robin row on its `EDGE` entry, their stack blocks equal but for `part`;
  - index-aligned banks (above);
  - equal whole (`cymbal`) tuning values, and no edge value but the two the entry carries;
  - no `TIP` entry or `tip` articulation yet;
  - the TIP entry starting with exactly the per-articulation values the TIP part's `EDGE` entry had, the stick click included (printed);
  - the output, minus the new entry, the stack block's `part` and the `tip` articulation, equal to the EDGE bake number for number.
- **As built:**
  - Each bake minus its `TIP` entry is its EDGE part's bake as built before (all but `stack.part`).
  - The `TIP` entry is the TIP part's `EDGE` entry but for its name and skip threshold, and its envelope data are that part's `edge_npz`.
  - The skip thresholds of `BELL`, `BOW` and `EDGE` are as before. `TIP`'s is measured on the EDGE part's bank: china 5.009·10⁻⁷ (before, 4.999·10⁻⁷), hats 5.284·10⁻⁷ (5.279·10⁻⁷).
  - `primal_stack_chime.bake.json` is byte for byte as before.

### The china EDGE's tail, shorter (2026-12-28)

The owner, playing the plugin: CHINA EDGE "rings too long in the tail"; "I'm only trying to change the tail making it shorter". Chosen by ear from scratch renders of the plugin's engine (velocity ladders): a 20 % shorter decay overall and two tails that started later or stopped faster were too long; this one was kept ("Will use this setting").

- **What changed,** in `primal_stack_china.bake.json` only: the EDGE entry's band envelopes (`edge_npz.envelopes`, both capture rows) and both CHINA EDGE captures' noise envelopes (`stack_row.captures[].noise_rms`). Nothing else: CHINA TIP (its own envelope data), the mode share, the bank, the rows' gains and the other parts are as before.
- **The rule,** per capture row and band, on the envelope in dB against time t after the band's peak frame: up to 1.0 s after the peak, unchanged; from there the old envelope is read faster, time running at r(t) = 1 + 2 · smoothstep((t − 1.0 s) / 0.6 s) times real time (1 at 1.0 s, 3 from 1.6 s on), so the late tail falls three times as fast; where that reads past the old data's end, the band falls at three times its last second's rate. Values to 6 significant figures, each array's checksum written again. The script that applies it is kept out of the repo with the stack's other builders; the rule here is what it does.
- **What it gives** (the plugin's engine, CHINA EDGE alone, velocities 0.2, 0.5 and 1.0): the peak and the first second as before, sample for sample; 40 dB down at 1.75–1.80 s (2.62–2.77 s before), 50 dB at 2.17–2.46 s (3.87–4.74 s), 60 dB at 2.62–3.40 s (5.21–6.78 s).
- **Measured again:** the skip thresholds come out as before (a full hit's peak is unchanged); the loudness tables (`loudness_db_by_velocity`, EDGE's moves by up to 0.01 dB; the stack plays no EDGE SWELL).

### The noise layer (decision 39)

`plugin/dsp/StackNoise.*`, one per part with noise, inside the part's `FastEngine`.

- **The design: the reference's frames.** `tools/noise_reference.py` (the noise the owner heard) is a short-time synthesis: frames of 2048 samples (periodic Hann) every 512, centred at the strike and after it, Gaussian white noise from the strike on (zeros before it), each band of each frame's spectrum scaled to its target energy, inverse transform, the window again, overlap-added and divided by the summed squared windows (scipy's `istft`; the first hop has three frames, not four), nothing before the strike. The engine does exactly that, voice by voice: one complex FFT for left and right together (x_L + i x_R) per frame, frame k centred k·H after the strike. A band's target at frame k is the data at the band's envelope time for k·H after the strike (the onset shift and ring length as the band's envelope reads it), linear between the data's frames, 0 from one frame past its last, times the strike's amplitude. The data is per-channel RMS of the band's noise; its energy in a frame is that mean square times C[b], the reference's ratio of a band's STFT energy to its mean square (measured on unit white noise, numpy's seed 0), kept so the noise is the reference's to the hundredth of a dB. A filter bank with per-sample envelopes failed the check in the project session's own trial (up to 5 dB in the first 50 ms), so it was not tried again.
- **The bands:** the envelopes' 22; band 0 takes every bin below its upper edge (112 Hz), band 21 every bin above its lower edge (11.4 kHz) up to 24 kHz. `noise_rms` is 0 below 300 Hz.
- **Other sample rates.** Frames are in seconds and band edges in hertz: N = 2048 at 44.1 and 48 kHz, 4096 at 88.2 and 96 kHz (8192 above), hop N/4, so a frame lasts about as long at every rate; the bins above 24 kHz stay silent at the higher rates, so band 21 holds what it holds at 48 kHz. Checked within the `full` tolerances at 44.1 and 96 kHz (below).
- **Voices.** At most 16 sounding on a part (8 until decision 42); a seventeenth strike fades the oldest out over 30 ms in one of 4 spare voices; with none free, the oldest fading one stops at once. Everything is allocated in `prepare()`; `strike()` and `process()` neither allocate nor lock. The dense pattern below reaches 10 voices on `china` and 7 on `hats` (with five parts: 6 on `china_tip` and `hats_tip`, 4 on `china_edge`, 2 on `hats_edge`): the cap is never reached (no voice faded or cut).
- **Profile parts:** `strikeNoise` (a strike's noise set-up) and `stackNoise` (the voices' rendering).

### Pitch (decision 40)

- `tools/scratch/pitch.py` (the project session's) is the rule; the loader applies it to the parsed bake before its own derivations (`Bake.cpp`), at the part's build on the loader thread. A PITCH change rebuilds only that piece's parts when the slider is released (`CymbalInstrument`: `scheduledPitch`, `bakeAtPitch`; `PresetLibrary::atPitch` from the part's packed bake); the others ring on.
- **Checked** (scratch, in memory): the plugin's load of `pitch.py`'s output against the plugin at pitch p, every array, for `china_tip` and `china_edge` at −6, 0, +3 and −12 and for the chime at 0 and +2: equal (0, or within 2.2·10⁻¹⁶). The share and noise band moves exact for every part at 0, −6 and +2. The instrument test: a CHINA PITCH change while HATS and CHIME play leaves their output bit for bit the same, and CHINA struck after it plays at its new pitch; CHINA's parts at PITCH 0 are built at 0, their modes a half octave above −6.
- **Two things in the data** (ported as they are): `hats_tip`'s baked `edge_npz.band_index` for mode 542 (3,592.0069 Hz) is 15 where the band formula gives 16 (it sits on a band edge), so at PITCH 0 the bake's own band plays and at any other pitch the recomputed one; and the chime's baked `mode_step` phases differ from the loader's own recomputation by up to 5·10⁻⁴, which the pitch rule follows exactly.
- **Above 0 the top modes pass Nyquist.** The china and hats banks reach 21.1 and 21.5 kHz: at +3 semitones 78 modes of the china's bank and 86 of the hats' are above 22.05 kHz (at +6: 183 and 185; the chime from +6; while each piece had two banks, the same counts held for each), and the engine plays them folded back below it, as it would any mode there. Not changed: the rule is "exactly as `pitch.py`", and the owner tunes by ear.

### Checks (2026-12-12, in memory; scratch harnesses, nothing written to the repo)

1. **Data.** Each written bake's blocks equal a fresh `add_stack_rows.py` run on the base bakes; a second run is refused (exit 1, nothing written); each part bake minus its blocks equals its base bake, apart from the skip thresholds and the geometry block's `set_by` (the build's steps 4 and 5).
2. **The reference figures** (the package's `reference/primal_stack_reference.json` and `refcheck.py`), through the instrument layer: each entry a lone strike on a new `CymbalInstrument` at 48 kHz, velocity 1.0, Velocity Sensitivity 100 %, at 0.1 s, HIT VARIATION off and the stick click off; the capture forced (`forceCapture`, tests only); `modes_only` with the noise off and eight `full` strikes per capture, each with its own noise (`testStackNoise`, tests only); the chime rows once. **"all within tolerance."** The deterministic entries (`modes_only`, the chime) 0.00 dB. The `full` entries within 0.76 dB in the first 50 ms (HATS EDGE) and 0.68 dB later (CHINA TIP capture 2, 0.05–0.3 s); RMS within 0.03 dB. The project session's own trial: 1.3 and 0.6 dB.
3. **Round robins** (2,000 strikes per row): CHINA TIP's four captures 517 / 479 / 529 / 475 times, CHINA EDGE's two 1,000 each, never the same capture twice in a row; HATS TIP and HATS EDGE always their one; the same sequence with HIT VARIATION on.
4. **Pitch:** above.
5. **Other sample rates** (rendered at the rate, resampled to 48 kHz, every entry against the `full` tolerances): **"all within tolerance"** at both. 44.1 kHz: the deterministic entries' RMS within 0.01 dB and their bands within 0.08 dB; the `full` entries within 1.92 dB in the first 50 ms (CHINA TIP capture 3; tolerance 3.0), 1.20 dB to 0.3 s and 0.68 dB after it (1.5). 96 kHz: deterministic RMS within 0.01 dB, early bands within 0.32 dB; `full` within 1.33 dB in the first 50 ms (HATS EDGE) and 0.45 dB later.
6. **The instrument test** (`cymbalis_instrument_test`), every check passed, among them three for the stack: each row strikes its part's entry at its own position with its fixed stick; a CHINA PITCH change leaves HATS and CHIME bit for bit as they were; CHINA at PITCH 0 a half octave above −6. **The unpack check:** every part's packed bake the same tree, and its damaged copies the same errors. Every other preset: the processor identity tool bit for bit against `main` (the reduced set with the TUNING page, 99 cases; the lean build, 81), and its sessions byte for byte.
7. **The hats' tails** (the project session heard them cut at 1.2 s in its renders): in the plugin they ring on until the engine's silence, at 2.2 s (HATS TIP) and 3.0 s (HATS EDGE) after a velocity-1.0 strike. At 1.2 s they are already 93 dB (HATS TIP) and 76 dB (HATS EDGE) under their loudest 20 ms (−115 and −96 dBFS over 100 ms, before Volume); they pass 60 dB under at 0.40 and 0.60 s. The cut was inaudible, and the longer ring adds nothing audible.
8. **CI's edge ring check** (`tools/cymbalis_edgering`, decision 24) failed on the HATS parts with the first push, the other three parts and every other preset passing: HATS EDGE 12–22 kHz −2.3 to −26.2 dB after a BOW or BELL at 1e-6 and its 4 ms difference −31.0 to −31.7 dB, HATS TIP 12–22 kHz −20.6 and −21.2 dB after BELL and its difference −29.9 dB (limit −30). Neither is the envelope ring, and neither is new in the engine:
    - **The 12–22 kHz band is under the silence floor.** The HATS captures are short: 0.85–2.8 s after the strike the edge alone is at −95 and −99 dBFS, and its 12–22 kHz band 176–216 dB below a full hit, under the engine's silence rule (140 dB below a full hit on the slot struck last), which may drop any mode there at any strike. What it drops follows the threshold alone: with BOW's and BELL's thresholds set to EDGE's the band changes by +0.7 to +2.0 dB; with every threshold at 1e-20, by +4.1 to +46.1 dB (the second strike's own 1e-6 tones are louder than that band). The noise layer off, or STICK SCATTER and BRIGHTNESS SPREAD at 0, removes none of it.
    - **The 4 ms difference is the LF/MF rise** (decision 24, "The rise at any second strike"): the HATS parts' bakes raise the ring by up to 2.9 dB at 700–1.5 kHz (the presets before them 1–2.3 dB), and the ramp's first 4 ms alone reached −29.9 dB. With `lf_sens_depth` and `mf_sens_depth` 0 the difference is −52.2 to −75.5 dB and every band below 12 kHz within 0.2 dB.
    - **The check now holds the LF and MF scales and judges a band only above the floor** (decision 24, "The check holds the LF and MF scales"): 62 cases, all passed. 26 bands are under the floor and not judged: the HATS parts' 12–22 kHz, CHINA TIP's 6–22 kHz (it rises, +34 to +70 dB, the second strike's own tones) and 20" MEDIUM NOVA RIDE's 12–22 kHz with BOW2 first (+0.3 dB at most). The HATS parts' judged bands change by 0.2 dB at most and their 4 ms difference is −52.2 to −75.5 dB.
    - In PRIMAL STACK the HATS parts are only ever struck on their own row (EDGE), so their BOW and BELL never sound; a HATS TIP after a HATS TIP plays the same LF/MF rise as any second strike on any preset, up to the 2.9 dB above.

### One engine copy per piece: checks (2026-12-14, in memory; scratch harnesses, nothing written to the repo)

Two harness builds strike through the instrument layer: `2301d79`'s tree, with five parts, and this one, with three. Their output was compared in memory.

1. **The EDGE rows are unchanged.**
   - Each case is a lone 12 s strike on CHINA EDGE or HATS EDGE, on a new `CymbalInstrument`.
   - Conditions: 48 kHz; velocity 0.3, 0.6 and 1.0; HIT VARIATION off; stick click off; each capture forced; at the piece's default PITCH, at 0 and at +3.
   - **27 of 27 cases are bit for bit** against the EDGE part before.
2. **The TIP rows: only the bank differs.**
   - **(a) Control.** The TIP part's bake with its `EDGE` entry's data in a `TIP` entry with own envelope data, on the TIP part's own bank, struck as in 1: **45 of 45 cases are bit for bit** against the TIP part before. A to C play the data exactly.
   - **(b) The merged TIP row against the TIP part before,** on the same 45 cases: 1/3-octave band envelopes (20 ms frames, left and right power), over the cells within 50 dB of the part's loudest.

| Row | PITCH | Cases | Mean band difference | Overall level difference | 95th percentile of the band difference |
|---|---|---|---|---|---|
| CHINA TIP | −6 (default) | 12 | −0.055 dB | +0.011 dB | 1.86 dB |
| | 0 | 12 | −0.005 dB | +0.025 dB | 1.93 dB |
| | +3 | 12 | −0.014 dB | −0.000 dB | 2.08 dB |
| HATS TIP | 0 (default) | 3 | −0.049 dB | −0.008 dB | 0.98 dB |
| | +3 | 3 | −0.019 dB | +0.001 dB | 1.12 dB |

   - The band differences are beating between the slightly different mode frequencies. The project session's scratch version gave china −0.07 dB (95 % within 2.45 dB) and hats −0.09 dB (1.60 dB).
3. **Pitch.**
   - At −6, 0 and +3, for both pieces, the TIP entry's envelope data equal what the loader made of the TIP part's `edge_npz` at that pitch, array for array. That covers the velocities, `velw`, envelopes, frame and band counts, band index, RMS correction and flags.
   - The only array that differs is EDGE VOICE FROM BOW's per-mode weight (`voiceAlpha`). The loader computes it from the bank's ring times, and the TIP row now uses its piece's (decision 42, E).
4. **Round robins.** Over 2,000 strikes per row the counts and the sequence are the same as before.
   - CHINA TIP: 517 / 479 / 529 / 475. CHINA EDGE: 1,000 each. Never the same capture twice in a row.
   - HATS TIP and HATS EDGE always play their one capture.
5. **Interaction** (figures only). CHINA EDGE at 0.9, then CHINA TIP at 0.6 every second from 1.0 s, HIT VARIATION on. The table gives the level in the 0.18 s before each TIP hit, relative to the crash's first 0.5 s:

| Before the TIP hit at | 1 s | 2 s | 3 s | 4 s | 5 s | 6 s |
|---|---|---|---|---|---|---|
| Two engine copies (before) | −22.59 dB | −30.56 | −36.53 | −42.18 | −47.03 | −50.17 |
| One engine copy | −22.59 dB | −30.08 | −35.88 | −41.27 | −46.40 | −49.28 |
| Difference | 0.00 | +0.48 | +0.66 | +0.91 | +0.63 | +0.89 |

   - The crash alone plays bit for bit. The TIP train alone differs by −0.24 to +0.70 dB, which is its bank. HIT VARIATION off moves the differences by 0.05 dB at most.
   - The one copy is up to 0.9 dB louder in these windows, so the TIP hits do not cut the tail. The project session's scratch version gave "within 0.8 dB through 6 s".
6. **Every other preset bit for bit.**
   - The processor identity tool against `2301d79`, with PRIMAL STACK left out (`-- --presets` with the other eleven): 105 cases bit for bit in output, editor reads and saved sessions.
   - With PRIMAL STACK, its three cases differ, all of them: `rows/primal_stack` at 44.1 kHz / 37, 44.1 kHz / 4096 and 96 kHz / 128. Output and editor reads differ; the saved sessions are the same.
7. **CPU:** "Cost" below.
8. **Sessions and tuning files,** through the plugin's own code: a scratch console app with the processor, built in both trees as the processor identity tool is (`-DCMAKE_PROJECT_Cymbalis_INCLUDE`).
   - `2301d79`'s build tuned the five parts and saved a session (`getStateInformation`) and a tuning file (`toJsonStack`). The changes: each piece's PITCH, RING LENGTH, and NOISE LEVEL and OUTPUT GAIN on the CHINA; each row's level, CHINA TIP's brightness and the re-hit damping weights; an unplayed BELL level. In the session the CHINA's two parts' OUTPUT GAIN and BELL level differ (`china_tip` +2.0 dB and −6 dB, `china_edge` +1.5 dB and −3 dB), as no TUNING page writes them.
   - This build loaded the session (`setStateInformation`) and read the file (`fromJsonStack`). Each of the three parts' tuning, every value as `tuning::toJson` writes it, equals the expected tuning set by hand on the part's bake: the whole values and the BELL level from the EDGE part (`china_edge`'s +1.5 dB and −3 dB), CHINA TIP's level, brightness and re-hit weight on the `TIP` entry. Saved again and loaded again, the session names `china`, `hats` and `chime` and gives the same values.
   - `tools/apply_tuning.py` with the five-part file, and with the three-part file this build wrote, on copies of the three bakes: the bakes are the same but for the file's name and the times in the `set_by` stamps.
   - The committed test of the same rule is `instrument_test`'s (struct level, no JUCE); a committed test through the JUCE reader would need a test target of its own.

Also passed: the instrument test (`cymbalis_instrument_test`), with the three-part checks and the former-part migration, and the unpack check. The sessions and tuning files from before: `docs/INSTRUMENT.md` section 1.5 and `docs/TUNING.md`, "Presets made of parts".

### Cost (`cymbalis_bench --stack`)

The dense pattern at 100 BPM, 60 s: eighth notes on HATS TIP with HATS EDGE on every fourth, CHINA EDGE on beat 1 of every bar, CHINA TIP on beats 2–4 of every other bar, the CHIME on beat 1 of every other bar (TIP and EDGE in turn); 274 strikes, velocities 0.55 to 1.0 in turn; 256-sample blocks; each part an engine copy of its own, as the instrument plays them. On the x86 Linux build machine (one core; single runs, before and after in the same session, 2026-12-14), % of one core. Before is 2301d79 (five parts), after is decision 42 (three):

| | Rate | Whole preset | `china` | `hats` | `chime` | Real time |
|---|---|---|---|---|---|---|
| With the noise, before | 44.1 kHz | 38.6 % | 9.6 + 10.7 | 9.6 + 7.7 | 1.1 | 2.6× |
| | 48 kHz | 41.8 % | 10.5 + 11.7 | 10.1 + 8.4 | 1.2 | 2.4× |
| | 96 kHz | 79.0 % | 19.5 + 22.3 | 19.1 + 16.0 | 2.2 | 1.3× |
| With the noise, after | 44.1 kHz | 24.0 % | 12.2 | 10.7 | 1.1 | 4.2× |
| | 48 kHz | 26.6 % | 13.6 | 11.8 | 1.2 | 3.8× |
| | 96 kHz | 50.2 % | 24.8 | 23.3 | 2.1 | 2.0× |
| Without it, before | 44.1 kHz | 32.6 % | 8.5 + 8.8 | 7.3 + 6.9 | 1.1 | 3.1× |
| | 48 kHz | 35.6 % | 9.3 + 9.6 | 8.0 + 7.6 | 1.2 | 2.8× |
| | 96 kHz | 67.6 % | 17.5 + 18.3 | 15.1 + 14.6 | 2.2 | 1.5× |
| Without it, after | 44.1 kHz | 18.9 % | 9.6 | 8.3 | 1.1 | 5.3× |
| | 48 kHz | 20.6 % | 10.4 | 9.0 | 1.2 | 4.9× |
| | 96 kHz | 37.5 % | 18.8 | 16.6 | 2.1 | 2.7× |

Before, each piece's figure is its two parts' (`china_tip` + `china_edge`, `hats_tip` + `hats_edge`). The chime is the same part before and after. This section's figures before decision 42 (earlier single runs on this machine) were 31.2 % / 33.0 % / 68.7 % with the noise; the table's before and after come from one session so that they compare.

- **Against one cymbal:** 20" MEDIUM NOVA RIDE (2,304 modes) on the same machine and day, `cymbalis_bench`: 18.0 % at 44.1 kHz, 18.8 % at 48 and 31.5 % at 96. Without the noise the stack's three engine copies (4,713 modes) now cost about one NOVA (five parts, 7,826 modes, cost about 1.8); with the noise about 1.3 (2.1 before). The noise costs about what it did (5.1 / 6.0 / 12.7 points after, 6.0 / 6.2 / 11.4 before): 16 noise voices per piece now, 8 per part before. The most that sounded together: china 10, hats 7 (before, per part: 6 and 4, 6 and 2); none faded by the cap or cut.
- **The 3× rule is CI's to judge** (as for the sizzle chain above: this machine runs about 2.4× slower than CI's Apple Silicon runner, where 20" MEDIUM NOVA RIDE at 96 kHz with its chain gave 15.6 % against 37.6 % here). CI's CPU benchmark step runs `--stack` with and without the noise, at 44.1, 48 and 96 kHz; its figures are in the pull request.
- **Headroom** (the same pattern, the peak of the summed parts before Volume; 48 kHz): every strike at velocity 1.0, 0.549 (−5.2 dBFS) with the noise and 0.472 (−6.5 dBFS) without; at 0.8, 0.440 (−7.1 dBFS) and 0.373 (−8.6 dBFS). With five parts: 0.555 (−5.1 dBFS) and 0.430 (−7.3 dBFS); 0.444 (−7.1 dBFS) and 0.342 (−9.3 dBFS). Without the noise the peak is 0.8 dB higher at 1.0 and 0.7 dB at 0.8; with it, 0.1 dB lower and the same. With the pattern's velocities in turn the peak is 0.498 at 48 kHz with the noise (0.554 before) and 0.375 without (0.345 before).

### Merge impact (Modalis)

The instrument layer grows presets made of parts, and the preset list grows by one (last). Modalis gets both at its next pin move of the Cymbalis submodule:

- **Its kit** can place PRIMAL STACK as one cymbal, with three engine copies inside that one instrument (rendered one after another on the worker that renders the instrument; five until decision 42). Its CPU budget should count it as 4,713 modes on one instrument (the modes of about two 20" MEDIUM NOVA RIDEs), plus the noise; in CPU on this machine it costs about one NOVA without the noise and 1.3 with it (the table above). With five parts it was 7,826 modes; the budget for the stack drops by about the bench's difference (at 48 kHz on this machine, 41.8 % → 26.6 % of one core with the noise).
- **Its cymbal page** (the shared components) draws the stack: part 2 is in the same pull request, so it arrives at the same pin move (`docs/CYMBAL_PAGE.md`, section 7).
- **Any Modalis code that calls the layer's tuning** (`tuning (preset)`, `setTuning (preset, t)`, `onsetPeaks (preset, entry, ...)`) must be checked at the pin move against the per-part form: the old calls remain and act on part 0, which on this preset is `china` (both CHINA rows; `china_tip` only until decision 42).
- **Decision 42** (2026-12-14) changes the preset's parts, not its interface. The preset list, the rows, their notes and the layer's calls stay as they were, and `kMaxParts` stays 5.
  - **Sessions:** a session saved with the five-part layout loads through the shared migration in `SessionState.h`: `formerParts`, `formerPart`, `formerArticulationIds` and `fromFormerParts` (`docs/INSTRUMENT.md` section 1.5). Modalis gets it at the same pin move. If Modalis stores PRIMAL STACK's tuning per part, its own session reader must call it as Cymbalis's `readTuningState` does.
  - **The former part ids** `china_tip`, `china_edge`, `hats_tip` and `hats_edge` remain in the shared code only in `SessionState.cpp`'s table of former parts and the instrument test. Any Modalis code that names those parts must move to `china` and `hats` (entries `TIP` and `EDGE`). The same strings as row ids (CHINA TIP is `china_tip` in tuning files) are unchanged.
  - The packed PRIMAL STACK bakes are 288 kB smaller: 1,421,586 → 1,133,102 bytes.
- **Nothing else** changes for Modalis's other cymbals: they play bit for bit.

## CHIME STACKS

Added 2026-12-13. Two presets made of parts (decision 41), each a stack of two chimes on one stand: the larger chime bell up, the smaller flipped onto it, bell to bell, with a felt between.

- **9" 6" CHIME STACK** (id `chime_stack_9_6`);
- **10" 7" CHIME STACK** (id `chime_stack_10_7`).

The 9" chime is PRIMAL STACK's chime; the 10", 7" and 6" are derived from it (below). The owner approved the sound by ear from the project session's renders and the drawing from its mockups (option A, true size; `docs/UI_SPEC.md` section 11), 2026-12-13.

**No engine change.** Everything the presets use was already on `main`: presets made of parts and their pieces (decision 41, `docs/INSTRUMENT.md` section 1.5), own-mode entries (decision 35), the `stack` / `stack_row` blocks (decision 38) and PITCH per piece (decision 40). There is no noise layer (decision 39) on either preset. What changed besides the data: the two `SlotTable.h` entries, the packed list (`CMakeLists.txt`), the rows column's row tops for rows in slot order (`docs/UI_SPEC.md` section 3), `cymbalis_bench --stack --preset` and its CI step, the drawing (`CymbalShapes.h`, the reference) and the test tools' lists of shapes (`HitTiming.cpp`, `wire.cpp`).

### Pieces and parts

Each chime is a piece of one part: one bake and one `FastEngine`.

| Preset | Piece | Part (`resources/presets/<preset>_<part>.bake.json`) | Its base bake | Modes | Own modes CTIP / CEDGE | Default PITCH | Noise | Geometry (SPACED STEREO) |
|---|---|---|---|---|---|---|---|---|
| `chime_stack_9_6` | 9" CHIME | `chime_9` (a part delta of PRIMAL STACK's `chime`, below) | PRIMAL STACK's chime, `presets/primal_stack/base/primal_stack_chime.bake.json` | 1,600 | 329 / 457 | 0 | no | 9" |
| | 6" CHIME | `chime_6` (a part delta of PRIMAL STACK's `chime`, derived at load, below) | `presets/chime_stack_9_6/base/` | 1,600 (219 unexcited) | 251 / 424 | 0 | no | 6" |
| `chime_stack_10_7` | 10" CHIME | `chime_10` (the same) | `presets/chime_stack_10_7/base/` | 1,600 | 329 / 457 | 0 | no | 10" |
| | 7" CHIME | `chime_7` (the same) | `presets/chime_stack_10_7/base/` | 1,600 (94 unexcited) | 298 / 457 | 0 | no | 7" |

Two engines per preset, 3,200 modes, summed into one stereo output before Volume and Pan.

- **The 9" part** is PRIMAL STACK's chime base bake with this preset's rows data. Its rows' gains are PRIMAL STACK's CHIME gains. It differs from PRIMAL STACK's `chime` bake only in the names in its `stack` and `stack_row` blocks, its geometry (9" here, where PRIMAL STACK's chime stays at 8", as heard) and the skip thresholds measured with it. With SPACED STEREO on (the default) that spacing is the only difference in sound: its rows play 0.015 dB (TIP) and 0.022 dB (EDGE) under PRIMAL STACK's CHIME rows (checks, below). Since 2026-12-14 it is committed as a part delta of PRIMAL STACK's `chime` bake ("The 9" part as a delta", below).
- **Geometry:** each chime its own diameter, as drawn. The derived base bakes carry the scratch build's 8" geometry block; `tools/set_geometry.py` replaces it (`docs/BUILDS.md`, "CHIME STACKS").

### Rows

| Slot | `chime_stack_9_6` | `chime_stack_10_7` | Piece | Entry | Position | Stick box | Default note | `gain_db` (9_6 / 10_7) |
|---|---|---|---|---|---|---|---|---|
| 0 | `9" TIP` | `10" TIP` | the larger | `CTIP` | 0.5 | TIP, fixed | 60 (C3) | 5.822 / 5.129 |
| 1 | `9" EDGE` | `10" EDGE` | the larger | `CEDGE` | 0.5 | SHOULDER, fixed | 62 (D3) | 5.687 / 5.054 |
| 2 | `6" TIP` | `7" TIP` | the smaller | `CTIP` | 0.5 | TIP, fixed | 64 (E3) | 9.358 / 7.631 |
| 3 | `6" EDGE` | `7" EDGE` | the smaller | `CEDGE` | 0.5 | SHOULDER, fixed | 61 (C#3) | 8.642 / 7.435 |

- Each row plays its chime's own-mode entry (decision 35) at 0.5, where it was fitted, as PRIMAL STACK's CHIME rows do. No row is a round robin.
- **The gains:** PRIMAL STACK's CHIME gains (TIP 5.822, EDGE 5.687 dB) plus the level that matches each chime's single hit to the 9" chime's (velocity 0.8, the first 0.5 s, RMS), from the project session's scratch `make_chime_stack_rows.py`:

  | Chime | TIP | EDGE |
  |---|---|---|
  | 9" | 0 | 0 |
  | 10" | −0.693 dB | −0.633 dB |
  | 7" | +1.809 dB | +1.748 dB |
  | 6" | +3.536 dB | +2.955 dB |

  So every chime plays at the 9" chime's level. The smaller chimes need more gain: their modes are higher and ring shorter (below), and the own-mode weights are unchanged.
- The rows play the cymbals' shared notes, each slot's own default. No blend knobs, pedal or sizzle chain (`docs/UI_SPEC.md` section 8).

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "CHIME STACKS"): the three derived base bakes and the two rows data files, `presets/chime_stack_9_6/` and `presets/chime_stack_10_7/`, from the project session. The 9" part has no base bake of its own: its rows data names PRIMAL STACK's chime base bake (MD5 `522459ad5d791b823ba10611a38e9d10`). The derived base bakes are PRIMAL STACK's chime base bake with the derivation below applied, their own `preset` name and `notes` (how each was derived), and nothing else changed: each has its tuning block (output gain −11 dB) and the scratch 8" geometry block; none has level trims or skip thresholds.
- **The build** (`docs/BUILDS.md`, "CHIME STACKS"): as PRIMAL STACK's, with the geometry block before the skip thresholds.
- **The derivation** is the project session's scratch `derive_chime.py`, not in the repo. It was checked here by re-deriving each base bake from PRIMAL STACK's (checks, below). Since 2026-12-14 the plugin's loader applies the same rule to PRIMAL STACK's chime bake when it loads the 6", 10" and 7" parts ("The derived chimes at load", below), and `tools/make_part_delta.py` mirrors it; neither runs `derive_chime.py`.

### The 9" part as a delta (2026-12-14)

The 9" part's bake is PRIMAL STACK's compiled-in `chime` bake but for a few values, so `resources/presets/chime_stack_9_6_chime_9.bake.json` is a **part delta** of it (`docs/BUILDS.md`, "Part deltas"; `plugin/dsp/PartDelta.h`): 4,073 bytes of JSON in place of 955,012, 1,402 bytes packed in place of 238,049.

- **What it carries:** `base`, `primal_stack_chime.bake.json` with its 1,600 modes and its `shared.freq_hz` checksum (`0x8ad4ef0b5169de2e`); `replace`, the geometry block (9") and the `stack` block (`chime_stack_9_6` / `chime_9`); `entries`, the skip thresholds of BELL, BOW, EDGE, CTIP and CEDGE (measured with the 9" geometry) and CTIP's and CEDGE's `stack_row` (9" TIP and 9" EDGE). Everything else is the base's: the mode bank, the own-mode entries, the tuning block (PITCH 0, as on PRIMAL STACK's chime), the top-level `preset` and `notes`.
- **Made** by `tools/make_part_delta.py` from the full part bake, built from the base data in a work folder as before (`docs/BUILDS.md`, "CHIME STACKS", step 6).
- **It follows PRIMAL STACK's chime:** a re-tune, a re-bake or new skip thresholds of `primal_stack_chime` change the 9" part too, all but the values the delta carries; a new mode bank makes it refuse to load until it is made again. `tools/apply_tuning.py` prints a note when it writes a bake that a delta builds on. It refused to write an entry's level trim, band gains, onset shift or attack band gains into a delta until 2026-12-15; since then such a value tuned on the part goes into its delta, which carries it from then on (format version 2; `docs/BUILDS.md`, "Part deltas").
- **The 6", 10" and 7" parts** are part deltas of the same bake too, derived from it at load ("The derived chimes at load", below).
- **Checks** (2026-12-14): the delta resolved by the plugin's loader equals the full bake committed until then, every value bit for bit and the keys in order (83,278 values); so does `tools/make_part_delta.py`'s resolver. The steps of `docs/BUILDS.md` from the base data give that full bake (MD5 `979f9e78433114c96de727cc149b1422`) and then the committed delta, byte for byte. The processor identity tool against `2301d79` (the reduced set, every preset): 9" 6" CHIME STACK's rows case (its four rows, at 44.1 kHz with blocks of 37 and 4,096 and at 96 kHz with 128) plays bit for bit, as does every other case but PRIMAL STACK's three rows cases, which decision 42 changes. The instrument test covers resolving, `atPitch` on a delta, a missing base and the refusals.

### The derivation: a chime of another size

- **The model.** The recorded chime is taken as a flat bronze plate, 9" across and 1/4" thick (h). A flat 9" × 1/4" bronze disc's lowest mode is 423 Hz in the Kirchhoff plate model (E 100 GPa, ρ 8,600 kg/m³, ν 0.34); the recording's lowest own mode is 436 Hz. The plate speed is calibrated on it: c = √(E / (ρ (1 − ν²))) × 436 / 423.
- **Size.** Every size keeps the same 1/4" thickness. Each mode keeps its shape, scaled to the new diameter d, so its wavenumber k goes to k × 9/d.
- **Dispersion.** The thick-plate (Mindlin, Rayleigh–Timoshenko form) bending dispersion: ω(k) = k² h c / √12 / √(1 + C (kh)²), with C = (1 + 2 / (κ² (1 − ν))) / 12 and κ² = π²/12. Each mode's k is solved from its recorded frequency (by bisection: ω rises with k), scaled by 9/d, and its new frequency read off. Low modes (kh small) move by (9/d)², as in a thin plate; high modes, whose wavelength nears the thickness, move a little less, because shear and rotary inertia slow them.

  | Chime | Lowest bank mode | Lowest own mode | Shift: the body / 10 kHz | (9/d)² |
  |---|---|---|---|---|
  | 9" (recorded) | 118.0 Hz | 435.7 Hz | 0 | 0 |
  | 10" | 95.6 Hz | 353.1 Hz | −3.65 / −3.42 semitones | −3.65 |
  | 7" | 194.9 Hz | 718.8 Hz | +8.69 / +7.97 | +8.70 |
  | 6" | 265.2 Hz | 976.5 Hz | +14.02 / +12.70 | +14.04 |

- **Ring times: each mode keeps its Q.** With r = f′/f for each mode: T60′ = T60 / r (T60 × f constant); drift × r; `mode_step` recomputed from f′ and T60′ at the bake's sample rate; the own-mode entries' `ring_time_s` each divided by its mode's r.
- **Per-mode bands, recomputed from the new frequencies,** as PITCH does (decision 40): `vel_tilt_mode_band` (500, 2,000 and 8,000 Hz), `bow_onset_mode_band` (the band edges) and `edge_npz.band_index` (floor(3 log2(f / 89.0899)), clipped).
- **Modes above 20 kHz** leave the own-mode entries (their indices, weights and ring times) but stay in the bank, unexcited (`exc_norm` 0): 219 on the 6" (78 from CTIP, 33 from CEDGE), 94 on the 7" (31 from CTIP, none from CEDGE), none on the 10". **Why they stay:** the loader checks a bank's seeded values (`pick_l` / `pick_r`, `lfo_rate_hz` / `lfo_phase`) against the streams drawn for its count of modes ("Seeded values", in "NOVA RIDE edge v2" above), so the mode count must not change. No row strikes them.
- **Unchanged:** the own-mode weights, the mode count and order, and everything else in the bake.

### The derived chimes at load (2026-12-14)

The 6", 10" and 7" parts are PRIMAL STACK's chime derived to their size by the rule above, so they too are **part deltas** of PRIMAL STACK's `chime` bake, carrying the rule in place of the derived arrays (`derive`, rule `chime-size`; `docs/BUILDS.md`, "Part deltas"; `plugin/dsp/PartDelta.h`). `delta::resolve` applies the rule to the base's tree, then puts in the delta's own values, as for the 9" part; everything after it (the loader, `atPitch`, the tools) sees the derived bake. `atPitch` derives first, then pitches.

| Part | Delta (JSON) | Full bake until then | Packed delta | Packed full bake until then |
|---|---|---|---|---|
| `chime_6` | 5,979 bytes | 958,325 | 2,287 | 250,337 |
| `chime_10` | 5,992 | 1,006,639 | 2,289 | 253,417 |
| `chime_7` | 5,982 | 994,041 | 2,291 | 252,473 |

- **What a derived delta carries:** `derive`, the rule's values: `diameter_in` (6, 10 or 7), `reference_diameter_in` 9, `thickness_m` 0.00635 (1/4"), `shear_c` 0.39036722315859934 (C above), `plate_speed_m_s` 3,737.425370157072 (c above), `f_max_hz` 20,000, and a description with the formulas; `replace`, the derived base bake's `preset` and `notes`, the geometry and `stack` blocks; `entries`, the five entries' skip thresholds and CTIP's and CEDGE's rows. The base is checked as for the 9" part (its 1,600 modes and the checksum of its frequencies), and every base array the rule reads by its shape and checksum.
- **The rule at load,** in `derive_chime.py`'s order of operations, so that its numbers come out as it wrote them. Per mode: ω = 2πf; k by 200 steps of bisection on ω(k) between 10⁻³ and 10⁵ at the geometric midpoint √(lo·hi), k the last midpoint; f′ = ω(k · 9/d) / 2π (the new frequencies must keep the modes' order, rising, or the delta is refused); r = f′/f; T60′ = T60 / r; drift × r; `mode_step` from f′ and T60′ at the bake's rate (magnitude exp(−6.907755278982137 / (T60′ · rate)), angle 2πf′/rate); the three band arrays from f′; `exc_norm` 0 above 20 kHz; each own-mode entry's ring times / r, and the modes above 20 kHz out of its indices, weights and ring times. The arrays go back into the tree with their checksums, and the loader reads it as any bake. Refused: a base with a mode at or below 0 Hz, with added modes, doublets, an edge tail, a hi-hat block or a sizzle chain (the blocks PITCH refuses, and the chain), an entry with its own envelope data, a rule other than `chime-size`, a missing or non-positive value. `cymbalis_engine` is compiled without FMA contraction (`-ffp-contract=off`), and the frequencies, ring times and drifts use only +, −, ×, ÷ and √, which IEEE 754 rounds correctly, so they come out the same on every platform.
- **Exactness** (2026-12-14), each delta resolved by the plugin's loader against the full bake committed until then (the project session's numbers): every value bit for bit and the keys in order, but `mode_step`, which differs in the last bit of the maths library's `exp`, `cos` and `sin` (the project session's numpy against the C library):

  | Part | Values compared | `mode_step_re`, 1,600 values | `mode_step_im` |
  |---|---|---|---|
  | `chime_6` | 80,683 | 82 differ, by 1 unit in the last place | 77, by 1 |
  | `chime_10` | 83,236 | 126, by 1 | 94, by 1 |
  | `chime_7` | 82,523 | 110, by 1 | 103, by 1 |

  The frequencies, ring times and drifts, bit for bit, are what the engine plays: the loader recomputes every mode's step from its frequency and ring time (the ring length, `Tuning.cpp`), so the stored steps reach nothing. `loadBake` of each delta and of its full bake give the same bake data, bit for bit (frequencies, ring times, drifts, excitations, steps; the load reports line for line). `tools/make_part_delta.py` checks its own resolver the same way (`mode_step` within 4 units in the last place, the rest bit for bit) before it writes a delta.
- **Identity** (2026-12-14, against `2301d79`). The processor identity tool, the reduced set and every preset: both CHIME STACKs' rows cases (at 44.1 kHz with blocks of 37 and 4,096 and at 96 kHz with 128) play bit for bit, as does every other case but PRIMAL STACK's three rows cases, which decision 42 changes; no identity case differs for the derived chimes. In memory at 48 kHz (scratch harness, both trees through the instrument layer): each of the eight rows of the two presets alone at velocity 0.3, 0.6 and 1.0, at PITCH 0 and +3, and a phrase on all four rows of each: 50 of 50 cases bit for bit (the residual against `2301d79` is zero).
- **Made** by `tools/make_part_delta.py --derive-chime 6` (10, 7) from the full part bake, built from the base data in a work folder as before (`docs/BUILDS.md`, "CHIME STACKS", step 6); the steps give the three committed deltas byte for byte. The full bakes are no longer committed; the base data is unchanged (`docs/BASELINE_MANIFEST.md`, "CHIME STACKS").
- **They follow PRIMAL STACK's chime,** as the 9" part does: a re-tune of `primal_stack_chime` changes the derived chimes too (its tuning block, through the delta, as `tools/apply_tuning.py`'s note says), and a re-bake of its modes changes their modes with it; a new mode bank makes them refuse to load until they are made again. `tools/apply_tuning.py` writes a derived delta back with its rule as it was.
- The instrument test covers the rule (the diameters, the library against `loadBake`, the lowest mode, the own-mode and unexcited counts, Q kept, the geometry, `atPitch` +3) and its refusals.

### Pitch

Each piece shows PITCH (decision 40), default 0, and no NOISE LEVEL (`docs/TUNING.md`, "Presets made of parts"). **Above 0, the smaller chimes' top modes pass Nyquist soonest:** the derivation keeps own modes up to 20 kHz (6" up to 19,955 Hz, 7" up to 19,999 Hz), so at 44.1 kHz they pass 22.05 kHz from PITCH +1.7 semitones (6" and 7"), and at 48 kHz from +3.2. The 9" chime's own modes (up to 15.65 kHz) pass from +5.93 at 44.1 kHz, the 10" chime's (up to 12.93 kHz) from +9.24. The engine plays them folded back below Nyquist, as it would any mode there (as on PRIMAL STACK, "Pitch" above). Not changed: the owner tunes by ear.

### Checks (2026-12-13, in memory; scratch harnesses, nothing written to the repo)

1. **The derivation.** Each derived base bake re-derived from PRIMAL STACK's chime base bake by the rule above (scratch, written here from its description and `derive_chime.py`'s text, not by running it): frequencies, T60, drift, `mode_step`, the three band arrays, the own-mode indices, weights and ring times, and `exc_norm` all equal the base bake's (relative difference 0); 1,600 modes each; nothing else differs but the `preset` name and `notes`.
2. **The data.** Each part bake's `stack` and `stack_row` blocks equal a fresh `tools/add_stack_rows.py` run on its base bake and rows data; each part bake without them is its base bake but for the skip thresholds and the geometry block (and `pitch_semitones` 0 in its tuning block, which the tool writes). The bakes after the rows data and geometry, before the skip thresholds, have the project session's MD5s (`docs/BASELINE_MANIFEST.md`).
3. **The row levels** (velocity 0.8 at 0.5, the first 0.5 s, RMS over both channels; each part's own engine against PRIMAL STACK's `chime`, CHIME TIP or CHIME EDGE):

   | Part | TIP, 44.1 / 48 kHz | EDGE, 44.1 / 48 kHz |
   |---|---|---|
   | `chime_9` | −0.015 / −0.015 dB | −0.022 / −0.022 dB |
   | `chime_6` | +0.000 / −0.000 dB | +0.000 / +0.000 dB |
   | `chime_10` | +0.000 / +0.000 dB | −0.000 / −0.000 dB |
   | `chime_7` | +0.001 / +0.000 dB | +0.000 / +0.000 dB |

   Within 0.05 dB. The 9" part's −0.02 dB is its SPACED STEREO spacing (9" against PRIMAL STACK's 8").
4. **The instrument test** (`cymbalis_instrument_test`), the unpack check (every packed bake the same tree, its damaged copies the same errors), `CymbalPageTest` and the chain-off check (66 of 66): every check passed; they walk every preset and so cover the new ones. A tuning file of each preset round-trips; `tools/apply_tuning.py --bakes resources/presets --dry-run` writes each preset's two bakes; the TUNING page shows two pieces, each with PITCH and no NOISE LEVEL.
5. **Every other preset as on `1fbf620`:** the processor identity tool, bit for bit (output, editor reads and saved session), and `CymbalisSnapshot` pixel for pixel (`docs/CYMBAL_PAGE.md` section 8).

### Cost (`cymbalis_bench --stack --preset`)

The dense pattern at 100 BPM, 60 s: eighth notes on the four rows in turn (larger TIP, larger EDGE, smaller TIP, smaller EDGE); 200 strikes, velocities 0.55 to 1.0 in turn; 256-sample blocks; each part an engine of its own. On the x86 Linux build machine (one core, busy; single runs), % of one core:

| Preset | Rate | Whole preset | Larger chime | Smaller chime | Real time |
|---|---|---|---|---|---|
| 9" 6" CHIME STACK | 44.1 kHz | 6.2 % | 3.6 | 2.6 | 16.2× |
| | 48 kHz | 6.9 % | 4.0 | 2.9 | 14.4× |
| | 96 kHz | 10.9 % | 6.3 | 4.6 | 9.1× |
| 10" 7" CHIME STACK | 44.1 kHz | 6.7 % | 3.6 | 3.1 | 15.0× |
| | 48 kHz | 7.3 % | 3.9 | 3.4 | 13.7× |
| | 96 kHz | 12.0 % | 6.5 | 5.5 | 8.3× |

- About a fifth of PRIMAL STACK's cost (31.2 % at 44.1 kHz with its own pattern, "PRIMAL STACK", "Cost") and under half of 20" MEDIUM NOVA RIDE's (15.3 %) on the same machine. The peak of the summed parts before Volume: 0.26 to 0.30 (−11.6 to −10.5 dBFS).
- The 3× rule is CI's to judge: its CPU benchmark step runs `--stack --preset` for both at 44.1, 48 and 96 kHz.

### Anything in the data that looks wrong

Nothing that stops the presets; reported, not changed:

- **f × T60.** The derivation's notes say the 9" recording's f × T60 is about 1–2 × 10⁴ from 0.7 to 9 kHz. The bake's bank modes there have a median of 4,690 (10th to 90th percentile 1,717 to 10,985); the own modes CTIP 5,250 (1,528 to 20,193) and CEDGE 11,747 (6,923 to 21,454). The rule keeps each mode's own Q whatever it is, so this changes nothing; the note describes the recording loosely.
- **The 9" part's top-level `preset`** reads `primal_stack_chime`, as in the base bake it is copied from; its `stack` block names `chime_stack_9_6` / `chime_9`. Nothing reads the top-level field (the loader and `apply_tuning.py` read the `stack` block).
- **The edge envelopes stay where they were.** The derivation recomputes `edge_npz.band_index` from the new frequencies but leaves the NPZ envelopes and their RMS correction as recorded on the 9" chime; PITCH moves them too (by −3·log2(r) bands, decision 40). Only the bakes' `EDGE` entry reads them, the builder's, which no row plays, so nothing heard changes.
- **The per-mode arrays the rule leaves as the 9" chime's:** the onset times `pk_t_bow_s` and `pk_t_edge_by_vel_s` (every entry has `band_env_onset` on), `lf_sigmoid`, `mf_bandpass` and the NL masks; PITCH leaves them too (decision 40). As `derive_chime.py` makes them, and the loader mirrors it.
- **The `params` paths** in all four bakes name `presets/hats/...`, inherited from PRIMAL STACK's chime base bake. Provenance only; nothing reads them.
- **Nyquist above PITCH 0** on the smaller chimes (above, "Pitch").

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **Two more presets made of parts**, two parts each. They need no new engine or layer code: presets made of parts came with PRIMAL STACK.
- **Preset indices:** `kNumPresets` 10 → 12, the two new ones last. Every existing preset keeps its index and id; Modalis's kit stores preset ids.
- **Bakes:** the kit's preset pipeline carries four more part bakes, about 1 MB packed (994,276 bytes) as first committed; since 2026-12-14 all four are part deltas of PRIMAL STACK's `chime` bake, 8,269 bytes packed (the 6", 10" and 7" derived at load). Modalis's packer must pack a delta as it is (`tools/pack_bake` does), and its `PackedLookup` must answer for `primal_stack_chime.bake.pack` by name, even in a kit without PRIMAL STACK (`docs/INSTRUMENT.md` section 1.5).
- **CPU:** each about two 1,600-mode cymbals with own-mode rows (the table above), well under one 20" MEDIUM NOVA RIDE.
- **UI:** the cymbal page draws the stacks through the shared stack drawing (`docs/CYMBAL_PAGE.md`, section 7). The KIT page renderer needs the pieces, as for PRIMAL STACK.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change; every other cymbal plays bit for bit.

## SPLASHES

Added 2026-12-15. Three presets of one bake each, made from 16" THIN CRASH ("Crash 16"" above):

- **10" SPLASH** (id `splash_10`);
- **8" SPLASH** (id `splash_8`);
- **6" SPLASH** (id `splash_6`).

Each splash's bake is a **delta of the crash's bake** with the derive rule `splash` (`docs/BUILDS.md`, "Part deltas" and "SPLASHES"): the plugin builds each splash from the crash's bake when it loads, as it builds the derived chimes ("CHIME STACKS", "The derived chimes at load"). The owner approved the sound by ear from the project session's renders (EDGE saved at round 4, TIP at round 5), the drawing from its mockups (true size, as every preset; `docs/UI_SPEC.md` section 11), and the delta with tuning of its own, all on 2026-12-15. A splash sounds as its full bake; tuning a splash never touches the crash, and tuning the crash never reaches a splash.

**No engine change.** The splashes play through the engine as the crash does: one engine copy each, 900 modes, the crash's strike paths, recorded edge envelopes (`edge_npz`) and edge tail. What changed: the delta format (version 2: the splash rule, an entry's tunable values, the lock on the base and null; `docs/BUILDS.md`, "Part deltas"), in `plugin/dsp/PartDelta.*`, `tools/make_part_delta.py`, `tools/apply_tuning.py` and the new `tools/bake_lock.py`; the three `SlotTable.h` entries; the packed list (`CMakeLists.txt`); the drawing (`CymbalShapes.h`'s `splashShape`, the reference); the preset list's 32-unit rows (`docs/UI_SPEC.md` section 6); the CPU benchmark step; and the test tools (the instrument test's "splashes", the unpack check's locks, the mouse test, `HitTiming.cpp`, `wire.cpp`).

### Rows

The same two rows on all three, in their slots, on the notes the cymbals share; no blend knobs, no pedal, no sizzle chain:

| Slot | Row | Entry | Position | Stick box | Default note |
|---|---|---|---|---|---|
| 1 | BOW | `BOW` | 0.5 (the slot's) | TIP, fixed | 62 (D3) |
| 2 | EDGE | `EDGE` | 0.0 (the slot's) | SHOULDER, fixed | 64 (E3) |

BOW and EDGE play on the crashes' BOW and EDGE notes and draw at their row heights. The bakes keep the crash's five entries (BELL, BOW, EDGE, BELL_SHOULDER, BOW_SHOULDER); BELL and the shoulders are in the bake, and on the TUNING page, but no row plays them.

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "SPLASHES"): for each splash its full bake, `presets/splash_<d>/base/splash_<d>.bake.json`, and its rule data, `presets/splash_<d>/data/splash_<d>_rule.json`, from the project session.
- **The full bakes** are the sounds the owner approved: the crash's bake at `703c7a5` (MD5 `54c61b732f67b71b067b49f850ab81c3`) derived by the splash rule (below), and besides that only its `preset`, `notes`, geometry (10, 8 and 6), the BOW entry's `calib_scalar` and the tuning block's `output_gain_db` ("Levels", below). The entries' level trims, band gains and attack gains are the crash's.
- **The rule data** (format `cymbalis-splash-rule-data`) holds the rule's values and its three scatter arrays of 900 values:

  | | 10" | 8" | 6" |
  |---|---|---|---|
  | `f_ratio` (every frequency ×) | 1.3333333333333333 (+5.0 semitones) | 1.6 (+8.1) | 1.7777777777777777 (+10.0) |
  | `t_ratio` (time this many times faster) | 1.6 | 1.92 | 2.1333333 |
  | `tilt_db_oct` (above `tilt_from_hz` 1,000) | −0.4 | −0.2 | +0.2 |
  | `env_fade_db_s` (after `env_fade_from_s` 0.3) | 3 | 6 | 9 |
  | `tip_tilt_db_oct` (about `tip_pivot_hz` 2,000) | 2.5 | 2.5 | 3.0 |
  | scatter seed | 12 | 10 | 8 |

  Common to all three: `tail_exp` 0.7, `f_max_hz` 20,000 and `tip_t60_scale` 0.7.
- **The scatter is stored, not drawn.** The project session drew it with numpy's `default_rng(seed).normal`, in this order: frequency (sd 0.006), ring time (sd 0.15), level (sd 2.5 dB). `freq_scatter` and `t60_scatter` are the exp() of the draws as numpy computed them, `level_scatter_db` the draws themselves. The delta carries the three arrays as bake arrays (`shape`, `fnv1a64`, `data`); neither resolver draws them again, so neither depends on numpy's generator or its `exp`.
- **The sizes were chosen by ear.** The splashes were built and heard as 12", 10" and 8" and renamed 10", 8" and 6" afterwards; their notes say so. Only the geometry differs from what was heard: the full bakes' geometry blocks hold 10, 8 and 6 (`tools/set_geometry.py`), which narrows SPACED STEREO's spread a little and changes the level by under 0.1 dB.

### The splash rule

The rule makes a smaller, faster cymbal from the base's bank. Both resolvers, `delta::resolve` (`plugin/dsp/PartDelta.cpp`) and `tools/make_part_delta.py`, apply it in the order of operations of the project session's `splash_rule_ref.py` (plain Python, no numpy; not in the repo), step by step:

1. **Frequency and ring time.** Each mode's frequency becomes `(f × f_ratio) × freq_scatter[i]`, and the whole array is sorted, rising. Each ring time becomes `(T60 / t_ratio) × t60_scatter[i]`, keeping its index, not sorted again.
2. **The tail.** The median of the new ring times is the mean of the two middle values (900 modes). Every ring time above it becomes `T × (med / T)^(1 − tail_exp)`.
3. **Per-mode level.** `lvl_jit[i] = 10^(level_scatter_db[i] / 20)`; `lvl[i] = 10^((level_scatter_db[i] + tilt_db_oct × log2(max(f′[i], tilt_from_hz) / tilt_from_hz)) / 20)`.
4. **The bank.** `drift_hz` × `f_ratio`; `pk_t_bow_s`, `pk_t_edge_s` and `pk_t_edge_by_vel_s` / `t_ratio`; `vel_tilt_mode_band` and `bow_onset_mode_band` recomputed from the new frequencies, as PITCH does (decision 40); `exc_norm`, `edge_weight` and `bell_weight` × `lvl`, and 0 for every mode at or above `f_max_hz`. Those modes stay in the bank, unexcited, so the seeded stereo picks still match ("CHIME STACKS", "The derivation"): 64 on the 10", 111 on the 8", 138 on the 6" (the crash has 2 there).
5. **The recorded edge envelopes (`edge_npz`).** `band_index` recomputed: `clip(floor(3·log2(max(f, 1) / 89.0899)), 0, bands − 1)`. Every row moved up the bands by `s = −3·log2(f_ratio)` with the engine's `shiftBands` rule (`plugin/dsp/Bake.cpp`). Then, in log (`ln max(e, 1e−30)`), frame k reads the old frame at k × `t_ratio`, linear between frames; past the last frame each band keeps falling at its last ten frames' slope. Then each band subtracts the fade `max(k × frame_dur_s − env_fade_from_s, 0) × env_fade_db_s / 20 × ln 10` and adds the tilt `tilt_db_oct × log2(max(fc, tilt_from_hz) / tilt_from_hz) / 20 × ln 10`, with `fc = 89.0899 × 2^((b + 0.5) / 3)`; then `exp`. Also: `rms_correction` moved by the same `shiftBands`; `onset_s` / `t_ratio`; `velw` × `lvl_jit` (the scatter only, no tilt), and 0 at or above `f_max_hz`.
6. **The edge tail.** `start_s` and `times_s` / `t_ratio`. `ln_gain` unchanged.
7. **The TIP.** `exc_norm` × `10^(tip_tilt_db_oct × log2(max(f′, 20) / tip_pivot_hz) / 20)`; every ring time × `tip_t60_scale`; `mode_step_re` and `mode_step_im` from the final frequencies and ring times, as the loader computes them.

The rule refuses a base without `edge_npz` or `edge_tail`, with added modes, doublets, a hi-hat block or a sizzle chain, or with an entry with its own modes or envelope data; and a base whose arrays are not all `n_modes` long.

With the rule, the splashes go from the crash's 56.6 Hz to 20.27 kHz (median ring time 3.9 s) to 75.5 Hz to 26.9 kHz (10", 1.8 s), 90.0 Hz to 32.5 kHz (8", 1.4 s) and 99.6 Hz to 35.7 kHz (6", 1.3 s), the modes above 20 kHz unexcited (before the TIP's ring times × 0.7).

**How close.** The frequencies, drifts, peak times, the band and mode-band integers, `rms_correction`, `onset_s` and the edge tail's times are the full bakes' bit for bit. `t60_s`, `exc_norm`, `edge_weight`, `bell_weight`, `mode_step_re` and `_im`, `velw` and the envelopes go through `log`, `exp` and `pow` and differ from numpy's by a few units in the last place: the largest here 3 (10"), 12 (8") and 3 (6"), in the plugin's loader and in `tools/make_part_delta.py` alike. The tool allows those eight arrays 64 units in the last place for this rule and prints the largest; every other value must match bit for bit and every integer exactly. The stored `mode_step` reaches nothing: the loader recomputes every mode's step from its frequency and ring time.

### Levels

- **The output gain** (the tuning block's `output_gain_db`): the crash's −11.0 dB plus the level the project session's renders played each splash at, which matched its EDGE at 0.8 to the crash's EDGE at 0.8 over the first 0.3 s: −0.64, +5.81 and +0.11 dB, so −11.64 dB (10"), −5.19 dB (8") and −10.89 dB (6").
- **The BOW calibration** (the BOW entry's `calib_scalar`), which puts TIP 4 dB under EDGE at velocity 0.7: 0.0492805 (10"), 0.0212361 (8") and 0.0402972 (6"). Every other entry keeps the crash's 0.0835362.
- **No level trims:** the levels are in the full bakes as heard, and the delta carries both values.

### The lock

The splash deltas carry the crash's lock, `base.lock_fnv1a64` `0xb087d728271f12dc` (`docs/BUILDS.md`, "Part deltas"): the checksum of everything in the crash's bake the rule builds on, but its `generator`, `created_utc`, `python`, `preset`, `notes`, geometry, `stack` and tuning blocks and the entries' tunable values. A re-tune of the crash changes none of that and goes through, and reaches no splash: each delta carries its own tuning block and every entry's tunable values (null where the full bake's entry has none). A refit or re-bake of the crash changes the lock, and both resolvers refuse the splashes with a message that names each and says to rebuild it on purpose: a new full bake from the new crash, heard by the owner, then a new delta (`docs/BUILDS.md`, "SPLASHES"). CI compares the Python and C++ lock of every bake (`CymbalisUnpackCheck --locks`).

### Checks (2026-12-15, in memory; scratch harnesses, nothing written to the repo)

1. **Each delta resolves to its full bake** (after the skip thresholds) in both resolvers: every value bit for bit and the keys in order, but the eight arrays above, within 3, 12 and 3 units in the last place. The instrument test's "splashes" section checks the same against the locked full bakes on every CI run.
2. **Each splash loaded from its delta plays as its full bake:** the float output sample for sample, 0 of 144,000 samples differing, for EDGE at velocity 0.8 and BOW at 0.7, 3 s each at 48 kHz.
3. **Levels** (the first 0.3 s, RMS over both channels, 48 kHz, HIT VARIATION on as the bakes have it):

   | | 10" | 8" | 6" | The project session's |
   |---|---|---|---|---|
   | EDGE 0.8 against 16" THIN CRASH's EDGE 0.8 | +0.07 dB | −0.03 dB | +0.25 dB | +0.14, +0.07, +0.38 |
   | BOW 0.7 against its EDGE 0.7 (target −4) | −3.56 dB | −3.85 dB | −3.68 dB | −3.7, −4.1, −3.8 |

   With HIT VARIATION off: +0.07, −0.02, +0.20 and −3.57, −3.89, −3.75 dB.
4. **Peaks** (the 99th percentile of 16 hits at velocity 1.0, the first second, both channels, before Volume; the trims' limit is 0.25):

   | | 16" THIN CRASH | 10" | 8" | 6" |
   |---|---|---|---|---|
   | EDGE | 0.256 | 0.254 | 0.268 | 0.224 |
   | BOW | 0.187 | 0.122 | 0.137 | 0.160 |

   The project session measured EDGE 0.23, 0.26 and 0.25, BOW 0.13, 0.14 and 0.16, and the crash's EDGE 0.29. Nothing changed.
5. **Every other preset as on `703c7a5`:** the processor identity tool, 108 cases bit for bit (output, editor reads and saved session; the reduced set, the TUNING build), on the presets and on the drawing commits alike; `CymbalisSnapshot` pixel for pixel; `tools/cymbalis_identity/wire.sh` every shape's colours bit for bit. The tree's identity program plays the splashes' rows cases too (peaks 0.22 to 0.29).
6. **The instrument test, the unpack check (with the locks) and `CymbalPageTest`:** every check passed; they walk every preset and cover the splashes. The four chime deltas resolve as before, value for value.
7. **Tuning:** `tools/apply_tuning.py` on a splash writes its delta (its own tuning block and entry values) and leaves the crash's bake as it is; on the crash it leaves the splashes as they are, its note naming them. The instrument test tunes each splash on its own and the crash without reaching it; the mouse test (CI, `full_tests`) saves 10" SPLASH's tuning file and loads it back. The TUNING page shows a splash's bake's five articulations (BELL, BOW, EDGE, BELL_SHOULDER and BOW_SHOULDER), as for the crash, though only BOW and EDGE have rows; not changed.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (one core, busy; single runs), % of one core; each a 900-mode engine, as the crash:

| Preset | 44.1 kHz | 48 kHz | 96 kHz | Real time at 96 kHz |
|---|---|---|---|---|
| 16" THIN CRASH | 7.32 % | 8.32 % | 12.85 % | 7.8× |
| 10" SPLASH | 6.20 % | 6.62 % | 10.94 % | 9.1× |
| 8" SPLASH | 6.21 % | 7.04 % | 10.99 % | 9.1× |
| 6" SPLASH | 5.88 % | 6.14 % | 10.59 % | 9.4× |

A little under the crash; their modes ring about half as long ("The splash rule", above). The 3× rule is CI's to judge: its CPU benchmark step runs each splash at 44.1, 48 and 96 kHz. The plugin grew by 130,824 bytes (the Linux VST3, 14,517,240 to 14,648,064; the three packed deltas are 73,137 bytes).

### Anything in the data that looks wrong

Nothing that stops the presets; reported, not changed:

- **The 8"'s level.** Its output gain is −5.19 dB, where the 10" and 6" are near the crash's −11 (−11.64, −10.89): the renders played it 5.81 dB over the crash. Its BOW calibration is 0.0212361, about half the others' (0.049, 0.040), against 0.0835362 for its other entries. Together they hold its two rows level with the other splashes (checks 3 and 4), but leave its unplayed entries hot: the first hit at velocity 1.0 peaks at 0.746 on BELL and BELL_SHOULDER and 0.524 on BOW_SHOULDER, against 0.177 on EDGE (the 10" 0.287 and 0.207, the 6" 0.545 and 0.329; the crash 0.185 and 0.178). No row plays them; `cymbalis_bench`, which plays every slot, peaks at 1.28 to 1.33 on the 8" (0.54 on the 10", 0.82 to 0.91 on the 6", 0.59 on the crash). A row added on those entries would need its level set first.
- **The 8"'s EDGE peak,** 0.268, is over the trims' 0.25 limit, as the crash's own EDGE is (0.256 here, 0.29 in the project session).
- **The 6"'s frequency ratio.** The 10" and 8" have `f_ratio` 16/12 and 16/10, the crash's 16" over the size each was built as (12" and 10"); the 6", built as the 8", has 16/9 (1.778), not 16/8. The sizes were chosen by ear, and nothing reads the diameter but SPACED STEREO and the drawing.
- **The notes** keep the crash's first note (its T60s without V19's cap); their own second note names the sizes each was built and heard as.
- **The hit display's flashes** are drawn in design units, not scaled to the cymbal (`docs/UI_SPEC.md` section 11): on the 6" a full-velocity EDGE flash covers about half its radius and spills past its rim, as on the 6" chime of 9" 6" CHIME STACK.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **Three more one-bake presets,** the splashes. Each runs one engine copy, as any cymbal.
- **Preset indices:** `kNumPresets` 12 → 15, the three new ones last. Every existing preset keeps its index and id; Modalis's kit stores preset ids.
- **Bakes:** the kit's preset pipeline carries three deltas, 73,137 bytes packed. The splashes need 16" THIN CRASH's packed bake in the same bundle: the instrument layer's `PackedLookup` resolves each delta against `azcrash.bake.pack` by name. Modalis already ships it.
- **Layer code:** the `splash` rule, the entries' tunable values, null and the lock come with the instrument layer's delta resolver (`plugin/dsp/PartDelta.*`), with no new interface; packing once per bundle (the merge plan, item 4h) does not change this.
- **UI:** the cymbal page draws the splashes through the shared shapes (`splashShape`, `docs/CYMBAL_PAGE.md`); the KIT page renderer needs `splashShape` too. The preset list's 32-unit rows are Cymbalis's own editor code.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change; every other cymbal plays bit for bit.

## 18" CHINA LOW

Added 2026-12-15. One preset of one bake, made from 22" SWISH ("Swish (22" China)" above): **18" CHINA LOW** (id `china_18_low`). Its bake is a **delta of SWISH's bake** with the derive rule `china` (`docs/BUILDS.md`, "Part deltas" and "18" CHINA LOW"): the plugin builds the china from SWISH's bake when it loads, as it builds the splashes from 16" THIN CRASH's ("SPLASHES" above). The owner approved the sound by ear from the project session's renders (round 8: its L1 voicing with +9 dB at velocity 1.0, "will do 9db I think"), the drawing from its mockup C1 (true size, as every preset; `docs/UI_SPEC.md` section 11), all on 2026-12-15. The china sounds as its full bake; tuning the china never touches SWISH, and tuning SWISH never reaches the china.

**No engine change but VELOCITY RANGE.** The china plays through the engine as SWISH does: one engine copy, 900 modes, SWISH's strike paths, contact, recorded edge envelopes (`edge_npz`), edge tail, accumulators and stick click. The engine gained one gain term with it, VELOCITY RANGE (`docs/TUNING.md`, "VELOCITY RANGE"): a per-articulation TUNING value on every preset, 0 dB by default, where every preset plays bit for bit as before; the china's EDGE has +9 dB. What changed besides: the delta format's `china` rule (`plugin/dsp/PartDelta.*`, `tools/make_part_delta.py`; `docs/BUILDS.md`, "Part deltas"); the `SlotTable.h` entry; the packed list (`CMakeLists.txt`); the drawing (`CymbalShapes.h`'s `kChina18LowShape`, the reference); the preset list, sixteen rows (`docs/UI_SPEC.md` section 6); the CPU benchmark step; and the test tools (the instrument test's "china", the mouse test's `velrange` and `china`, `HitTiming.cpp`, `wire.cpp`, and the processor identity driver's session comparison, below).

### Rows

SWISH's five rows exactly, in their slots, on the notes the cymbals share: the same entries, stick choices and blend knobs (`docs/UI_SPEC.md` section 8, "22" SWISH"):

| Slot | Row | Entries (TIP / SHOULDER) | Stick box | Default stick | Default note |
|---|---|---|---|---|---|
| 1 | BELL | `BELL` / `BELL_SHOULDER` | TIP / SHOULDER | TIP | 60 (C3) |
| 2 | BOW | `BOW` / `BOW_SHOULDER` | TIP / SHOULDER | TIP | 62 (D3) |
| 3 | EDGE | `EDGE` | SHOULDER, fixed | | 64 (E3) |
| 4 | BELL2 | `BELL` / `BELL_SHOULDER` | TIP / SHOULDER | SHOULDER | 61 (C#3) |
| 5 | BOW2 | `BOW` / `BOW_SHOULDER` | TIP / SHOULDER | SHOULDER | 63 (D#3) |

The four stick choices are saved in the session, per preset, as SWISH's are (`stick_china_18_low_BELL`, `_BOW`, `_BELL2`, `_BOW2`). The bake keeps SWISH's five entries, their calibration and level trims; only the china's EDGE has a VELOCITY RANGE.

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "18" CHINA LOW"): the full bake, `presets/china_18_low/base/china_18_low.bake.json`, and the rule data, `presets/china_18_low/data/china_18_low_rule.json`, from the project session.
- **The full bake** is the sound the owner approved: SWISH's bake at `af3159c` (MD5 `4016ccee7776ecd02700db8757e65de5`; the same at `703c7a5`, where the project session took it) derived by the china rule (below), without SWISH's sizzle chain block, and besides that only its `preset`, `notes`, geometry (18), the tuning block's `output_gain_db` (−12.21 dB) and EDGE's `velocity_range_db` (+9 dB) ("Level and VELOCITY RANGE", below). The entries' calibration, level trims, band gains and attack gains are SWISH's.
- **The rule data** (format `cymbalis-china-rule-data`, version 1):

  | Value | | What it does |
  |---|---|---|
  | `f_ratio` | 1.2222222222222223 (22/18, +3.5 semitones) | every frequency × |
  | `t_ratio` | 1.5 | every ring time and the edge's time this many times faster |
  | `tail_exp` | 0.7 | ring times above the median pulled toward it |
  | `f_max_hz` | 20,000 | modes moved at or above it are not excited |
  | `attack` | 2.5 | the edge envelopes' rise to each band's peak this many times faster again |
  | `peak_search_s` | 0.8 | where that peak is looked for |
  | `env_fade_from_s`, `env_fade_db_s` | 0.3 s, 3 dB/s | the edge envelopes fade this much more after this time |
  | `voice_gains` | [300, 900, −4], [2000, 6000, +3] (Hz, Hz, dB) | the voicing's two bands |
  | `detune` | 12 pairs [mode index, factor], factors 0.942 to 1.049 | the 12 strongest modes below 2.5 kHz moved by up to 6 % |
  | `explode` | `v_from` 0.45, `f_from_hz` 800, `f_full_hz` 3,000, `band_f_scale` 1.2222, `attack` 1.0, `fall` 0.75, `swell_db` 9, `swell_rise_s` 0.08, `swell_hold_s` 0.45, `swell_tau_s` 0.8 | the explosive edge |

- **The scatter is stored, not drawn,** as for the splashes. The project session drew it with numpy's `default_rng(18).normal`, in this order: frequency (sd 0.006), ring time (sd 0.15), level (sd 2.5 dB); `freq_scatter` and `t60_scatter` are the exp() of the draws as numpy computed them, `level_scatter_db` the draws themselves; the detune factors are `default_rng(7).uniform(−0.06, 0.06)`, exp() as numpy computed it, stored with their mode indices. The delta carries the three arrays as bake arrays and the detune pairs as numbers; neither resolver draws anything.

### The china rule

The rule makes a smaller, higher, faster china from the base's bank and recorded edge. Both resolvers, `delta::resolve` (`plugin/dsp/PartDelta.cpp`) and `tools/make_part_delta.py`, apply it in the order of operations of the project session's `china_rule_ref.py` (plain Python, no numpy; not in the repo), step by step:

1. **Frequency and ring time,** as the splash rule's: each mode's frequency becomes `(f × f_ratio) × freq_scatter[i]`, and the whole array is sorted, rising (f′); each ring time becomes `(T60 / t_ratio) × t60_scatter[i]`, keeping its index; the median of the new ring times is the mean of the two middle values, and every ring time above it becomes `T × (med / T)^(1 − tail_exp)`.
2. **Per-mode level:** `lvl[i] = 10^(level_scatter_db[i] / 20)`. No tilt.
3. **The bank.** `drift_hz` × `f_ratio`; `pk_t_bow_s` / `t_ratio`, `pk_t_edge_s` and `pk_t_edge_by_vel_s` / (`t_ratio` × `attack`); `exc_norm`, `edge_weight` and `bell_weight` × `lvl`, and 0 for every mode at or above `f_max_hz`. Those modes stay in the bank, unexcited, so the seeded stereo picks still match: 71 of the china's 900 (SWISH has 33 above 20 kHz, all excited).
4. **The recorded edge envelopes (`edge_npz`), each band in its place.** `band_index` and `rms_correction` stay as they are and no envelope moves between bands (below, "Why each mode keeps its band"). In log (`ln max(e, 1e−30)`), for each velocity row and band, `tp` is the frame of the band's largest value in the first `round(peak_search_s / frame_dur_s)` frames (40 of SWISH's 20 ms frames). New frame k reads the old position `k × t_ratio × attack` while that is below `tp`, else `tp + (k − tp / (t_ratio × attack)) × t_ratio`, linear between frames; past the last frame the band keeps falling at its last ten frames' slope. So the rise to each band's peak runs 3.75 times faster and the rest 1.5 times faster. Then the fade, `max(k × frame_dur_s − env_fade_from_s, 0) × env_fade_db_s / 20 × ln 10`, is subtracted; then `exp`. Also: `onset_s` / `t_ratio`; the edge's `velw` × `lvl`, and 0 at or above `f_max_hz`; the edge tail's `start_s` and `times_s` / `t_ratio` (`ln_gain` unchanged).
5. **The voicing.** Each mode's gain in dB is the sum over `voice_gains` of `db × (0.5 − 0.5 cos(π × min(up, dn)))`, with `x = log2(max(f′, 1))`, `up = clip((x − (log2 lo − 0.25)) / 0.5, 0, 1)` and `dn = clip(((log2 hi + 0.25) − x) / 0.5, 0, 1)`: raised-cosine edges half an octave wide, on the frequencies of step 1. `exc_norm`, `edge_weight`, `bell_weight` and `velw` × `10^(gain / 20)`. Then each `detune` pair's mode: its frequency × the factor, not sorted again, its `band_index` kept. The ring times go in, `mode_step_re` and `_im` are computed from the detuned frequencies and the ring times, and `vel_tilt_mode_band` and `bow_onset_mode_band` are recomputed from the detuned frequencies, as PITCH does (decision 40).
6. **The explosive edge,** on the envelopes as step 4 wrote them (`exp`, then `ln max(e, 1e−30)` again, as the project session's scripts did). Row weight `w = smoothstep((velocity − v_from) / (1 − v_from))`, band weight `h = smoothstep((log2 fc − log2 f_from_hz) / (log2 f_full_hz − log2 f_from_hz))` with `fc = 10^((b + 20.5) / 10) × band_f_scale` (SWISH's edge bands are a tenth of a decade each, from 100 Hz; the centre is moved by `f_ratio` since the modes in it were). For every row and band with `x = w × h > 0`: `tp` is the frame of the largest value in the first 0.5 s; `fa = 1 + (attack − 1) x` and `fd = 1 + (fall − 1) x`; new frame k reads `k × fa` while that is below `tp`, else `tp + (k − tp / fa) × fd`, linear, the same slope past the end; plus the swell, `swell_db × x × shape(t) / 20 × ln 10` with `t = k × frame_dur_s`, `shape(t) = smoothstep(t / swell_rise_s)` up to `swell_hold_s`, then `exp(−(t − swell_hold_s) / swell_tau_s)`. Every other row and band stays as read; then `exp`. With `attack` 1 the rise is as step 4 left it; with `fall` 0.75 the fall after the peak is 1.33 times slower at full weight.
7. **The sizzle chain block is removed.** SWISH's chain was measured on SWISH's bank and the china has none; a delta cannot remove a top-level block, so the rule does.

The rule refuses a base without `edge_npz` or `edge_tail`; with added modes, doublets or a hi-hat block; with an entry with its own modes or envelope data; whose arrays are not all `n_modes` long; or whose edge envelopes have other than 20 bands.

With the rule, the bank goes from SWISH's 19.0 Hz to 23.7 kHz (median ring time 3.29 s, the longest 20.0 s) to 23.1 Hz to 29.1 kHz (median 2.26 s, the longest 9.43 s), the modes above 20 kHz unexcited.

**Why each mode keeps its band.** The splash rule moves the edge envelopes up the bands with the modes (its step 5). On SWISH that fails: its edge's per-mode weights (`velw`) are absolute per mode, matched to the recorded edge partials in their own bands, so modes moved into the louder bands of a moved envelope come out far too loud: the project session heard a hum near 400 Hz, 20 dB over its surroundings, and measured it. With every mode's band and band correction kept, each mode keeps the envelope it was matched with, only faster.

**How close.** The frequencies, drifts, peak times, the band and mode-band integers, `rms_correction`, `onset_s` and the edge tail's times are the full bake's bit for bit. `t60_s`, `exc_norm`, `edge_weight`, `bell_weight` and the edge's `velw` (2 units in the last place), `mode_step_re` and `_im` (1) and the envelopes (11) go through `log`, `exp` and `pow` and differ from numpy's by that much, in the plugin's loader and in `tools/make_part_delta.py` alike; the two resolvers agree exactly. The tool allows those arrays 64 units in the last place, as for the splash rule, and prints the largest; every other value must match bit for bit and every integer exactly.

### The voicing and the explosive edge

The derived china (steps 1 to 4) sounded like SWISH made smaller. The voicing (step 5) takes 4 dB off its 300–900 Hz body and adds 3 dB at 2–6 kHz, and moves its twelve strongest tones below 2.5 kHz by up to 6 %, so that they sit elsewhere than SWISH's and the china has a voice of its own. The explosive edge (step 6) acts on hard edge hits only, from velocity 0.45 up, and on the edge's highs only, from 800 Hz up, both at full weight from 1.0 and 3 kHz: their fall after the peak is 1.33 times slower and they swell by up to 9 dB, rising over 80 ms, held to 0.45 s, then fading with a 0.8 s time constant. The china's hard edge hits open up and spread; soft hits and the lows are as the derived china has them.

**Tried and rejected** (the project session's rounds, by ear; neither is in the rule):

- **The highs' fall shortened** (`fall` above 1, the highs dying away faster after their peak): the lows took over the sound.
- **A lift at the first instant** (the peak raised at once and fading from there, in place of the swell): it sounded like a stick attack, not an edge opening up. The swell that rises over 80 ms and holds replaced it.

### Level and VELOCITY RANGE

- **The output gain** (the tuning block's `output_gain_db`): SWISH's −11.0 dB plus the level the project session's renders played the china at, which matched its EDGE at 0.8 (without VELOCITY RANGE) to SWISH's EDGE at 0.8 over the first 0.5 s: −1.21 dB, so −12.21 dB.
- **EDGE's VELOCITY RANGE, +9 dB** (`tuning.articulations.edge.velocity_range_db`). The project session first made the china's wider range by scaling the edge's velocity rows; the owner chose +9 dB at velocity 1.0 (round 8), and asked for it as a TUNING value rather than in the data: "build the parameter in the preset as well. This may be needed for all, because right now I'm raising the edge level on most presets, which isn't the correct way to do it." So the rows are SWISH's and the range is the new value, on every preset (`docs/TUNING.md`, "VELOCITY RANGE"): +0 dB up to velocity 0.4, +2.33 at 0.6, +6.67 at 0.8, +9 at 1.0.
- **No level trims:** the levels are in the full bake as heard; the delta carries the tuning block.

### The sizzle chain dropped

SWISH has a sizzle chain block (off by default); the china has none: the chain's reference levels and drive were measured on SWISH's bank and edge, which the rule changes, and a china of this kind carries no chain. Its page draws no beads and the TUNING page has no SIZZLE CHAIN group for it.

### The lock

The china's delta carries SWISH's lock, `base.lock_fnv1a64` `0xfc2c469b54c0bfa3`, and the checksum of SWISH's frequencies, `0x337918b3a3bebc1f` (`docs/BUILDS.md`, "Part deltas"). A re-tune of SWISH changes neither and goes through without reaching the china (the delta carries its own tuning block and every entry's tunable values); a refit or re-bake of SWISH changes the lock, and both resolvers refuse the china with a message that names it and says to rebuild it on purpose (`docs/BUILDS.md`, "18" CHINA LOW"). CI compares the Python and C++ lock of every bake (`CymbalisUnpackCheck --locks`: 20 of 20 the same).

### Checks (2026-12-15, in memory; scratch harnesses, nothing written to the repo)

1. **The delta resolves to its full bake** (after the skip thresholds) in both resolvers: every value bit for bit and the keys in order, but the arrays above, within 11 units in the last place (the envelopes; 2 and 1 for the others). The instrument test's "china" section checks the same against the locked full bake on every CI run, with the five rows' peaks and the output gain. The chime and splash deltas resolve as before, value for value.
2. **The china loaded from its delta plays as its full bake:** the float output sample for sample, 0 of 144,000 samples differing, for EDGE at velocity 0.8, BOW at 0.7 and BELL at 0.7, 3 s each at 48 kHz.
3. **VELOCITY RANGE's law:** the china's EDGE with +9 dB against 0 dB, HIT VARIATION off, single hits, the first 0.5 s: +0.00, +2.33, +6.67 and +9.00 dB at velocity 0.3, 0.6, 0.8 and 1.0, the law to 0.01 dB. At 0 dB every preset is bit for bit as on `af3159c` (check 6).
4. **Levels** (single hits, the first 0.5 s, RMS over both channels, 48 kHz, HIT VARIATION on as the bake has it; SWISH's EDGE at 0.8 is the reference, −28.91 dB here):

   | China EDGE against SWISH's EDGE 0.8 | 0.3 | 0.6 | 0.8 | 1.0 |
   |---|---|---|---|---|
   | VELOCITY RANGE +9 dB (as committed) | −8.20 dB | +0.05 dB | +6.29 dB | +10.29 dB |
   | VELOCITY RANGE 0 dB | −8.20 dB | −2.39 dB | −0.52 dB | +1.29 dB |
   | The project session's, with the range (its −38.8, −30.4, −24.5 and −20.7 dB, its EDGE 0.8 at 0 dB matched to SWISH's) | −7.5 | +0.9 | +6.8 | +10.6 |

   Its steps are the project session's within 0.35 dB (8.25, 6.24 and 4.00 dB from 0.3 to 0.6, 0.8 and 1.0, against 8.4, 5.9 and 3.8); the whole ladder sits 0.3 to 0.85 dB lower here, the EDGE at 0.8 without the range 0.52 dB under SWISH's where the renders matched them. The absolute figures differ more (here −37.11, −28.86, −22.63 and −18.62 dB): the level measure is not the same (the RMS of the channels' mean, (L + R) / 2, −31.74 dB for SWISH's EDGE 0.8, gives −39.94, −31.82, −25.54 and −21.77). Not changed: the owner judges the level by ear.
5. **Peaks** (the 99th percentile of 16 hits at velocity 1.0, the first second, both channels, before Volume): the china's EDGE 1.003 (the lowest of the 16: 0.621), 0.356 without its VELOCITY RANGE; BOW 0.161, BELL 0.233, BOW_SHOULDER 0.163, BELL_SHOULDER 0.233. SWISH's EDGE 0.372, BOW 0.208, BELL 0.164. The project session measured about 0.76 for the EDGE with the range; SWISH's EDGE limit is 0.9 ("Swish (22" China)", decision 2). Reported, not changed.
6. **Every other preset as on `af3159c`:** the processor identity tool, the reduced set, 117 cases bit for bit with the TUNING page and 99 without (output, editor reads and saved session; the session without the china's stick choices, below); `CymbalisSnapshot` pixel for pixel, every preset and both page sizes; `tools/cymbalis_identity/wire.sh` every shape's colours bit for bit.
7. **The instrument test, the unpack check (with the locks) and `CymbalPageTest`:** every check passed; they walk every preset and cover the china.
8. **Tuning:** `tools/apply_tuning.py` on the china writes its delta (its own tuning block and entry values) and leaves SWISH's bake as it is; on SWISH it leaves the china as it is, its note naming it. A VELOCITY RANGE of 12 dB on the china's EDGE round-trips through a tuning file. The mouse test (CI, `full_tests`) chooses the china in the list (`china`) and sets, saves and loads a VELOCITY RANGE (`velrange`).

**The processor identity check and a new preset's session keys.** The tool compares only REF's presets' rows cases and onset peaks, so that a preset the working tree adds is left out. A session saves every preset's stick choices, so the china's four (`stick_china_18_low_*`, 130 bytes) made every case's saved session differ from REF's, though its output and editor reads were bit for bit: the presets added since the tool was written (the stacks and the splashes) have fixed sticks and save none. Since 2026-12-15 the driver hashes the saved session without what it holds for the presets REF does not have: their stick choices, their own notes, their sizzle chain switch and their Tuning elements (`comparedSession`, `tools/cymbalis_identity/processor/main.cpp`; `docs/INSTRUMENT.md` section 8). It cuts them out of the saved bytes rather than writing the XML again: JUCE's parser reads a tuning file's CR LF line ends as LF, so a session written again from its XML is not the saved one (tried first: 24 of 117 cases differed, every one with a Tuning element). Everything the session holds for REF's presets is compared as before, byte for byte; with no preset added, the session is hashed exactly as saved.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (one core, busy; single runs), % of one core; a 900-mode engine, as SWISH:

| Preset | 44.1 kHz | 48 kHz | 96 kHz | Real time at 96 kHz |
|---|---|---|---|---|
| 22" SWISH, chain off | 6.99 % | 8.04 % | 12.37 % | 8.1× |
| 18" CHINA LOW | 6.37 % | 6.77 % | 10.21 % | 9.8× |

SWISH's cost without its chain, a little under: the china's modes ring shorter. The 3× rule is CI's to judge: its CPU benchmark step runs the china at 44.1, 48 and 96 kHz. The packed delta is 25,220 bytes; the Linux VST3 is 14,735,656 bytes with it.

### Anything in the data that looks wrong

Nothing that stops the preset; reported, not changed:

- **The EDGE's peak at velocity 1.0,** 1.003 (check 5), is over SWISH's 0.9 limit, and over the project session's 0.76. Without the range it is 0.356; the +9 dB range takes it to about 2.8 times that. At Volume's default, 0 dB, a hard EDGE hit reaches about full scale at the plugin's output.
- **The levels** sit 0.3 to 0.85 dB under the project session's against SWISH (check 4); its EDGE at 0.8 without the range is 0.52 dB under SWISH's, where the renders matched them.
- **The notes:** the first note is SWISH's, with the owner's name replaced by "the owner" in the build steps (`docs/BUILDS.md`); the second, the china's, says it was made from SWISH's bake at "main 703c7a5", which is SWISH's bake at `af3159c` too (the same MD5). SWISH's `edge_npz.envelope_set_by`, which the china shares through its base, still names the owner, in `swish.bake.json` and in the locked full bake; neither is changed here.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 18" CHINA LOW, `china_18_low`, one engine copy, as any cymbal. Its type in the kit is Modalis's call: a china, or a ride as SWISH counts today.
- **Preset indices:** `kNumPresets` 15 → 16, the china last. Every existing preset keeps its index and id; Modalis's kit stores preset ids.
- **Bakes:** the kit's preset pipeline carries one delta, 25,220 bytes packed. It needs 22" SWISH's packed bake in the same bundle: the instrument layer's `PackedLookup` resolves the delta against `swish.bake.pack` by name, so a kit that leaves 22" SWISH out must still ship that pack for the china (`docs/INSTRUMENT.md` section 1.5).
- **Layer code:** the `china` rule comes with the instrument layer's delta resolver (`plugin/dsp/PartDelta.*`), with no new interface. VELOCITY RANGE is one more per-articulation tuning key, `velocity_range_db`, through the layer's tuning hand-over; 0 by default, so no kit cymbal sounds different until it is set.
- **UI:** the cymbal page draws the china through the shared shapes (`kChina18LowShape`, `docs/CYMBAL_PAGE.md`); the KIT page renderer needs it too. The preset list's sixteen rows are Cymbalis's own editor code.
- **Nothing else:** no parameters, no saved-state format change but the one tuning key (the session saves the china's four stick choices as it saves every preset's), no dhpool change; every other cymbal plays bit for bit.

## EDGE SWELL

Added 2026-12-17, the owner's design (live-engine decision 43; `docs/TUNING.md`, "EDGE SWELL"; `docs/UI_SPEC.md` section 9). BLEND POSITION 2 swells a bow hit into the edge: the bow strike keeps its attack, then fades as a strike of the bake's `EDGE` entry rises in its place. It acts on the BOW and BOW2 rows of every preset of one bake that has a BOW and an EDGE row and no pedal (`swellKnob`): the five rides, 22" SWISH, the three crashes, the three splashes and 18" CHINA LOW; not 14" HI HATS, PRIMAL STACK or the chime stacks, where the knob stays hidden. Six TUNING values per bow articulation set it (amount, from, start, end, level, cap); the owner's values D are on the bow articulations of all thirteen presets. With the knob at 0, its default, every preset plays bit for bit as on `53de9ec`.

What changed, one commit each: the engine (`FastEngine::strike (slot, v, pos, swell)`, the held edge strike, its gains; decision 43); the loudness tables (`cymbalis_trims --loudness`, `tools/set_loudness_tables.py`, the loader, part deltas version 2 carrying them); the instrument layer and the knob (`SlotTable.h`'s `swellKnob` and `rowSwell`, BLEND POSITION 2 no longer moving the BOW rows' position); the TUNING page, tuning files and `tools/apply_tuning.py`; the data (tables in every bake, D on the bow articulations); the tests and `cymbalis_bench --swell`; the docs.

### D on the bow articulations

| Preset | Articulations with D (amount 100 %, from 0.40, start 15 ms, end 90 ms, level +5.75 dB, cap 1.00) |
|---|---|
| 20" MEDIUM NOVA RIDE, 22" SWISH, 18" CHINA LOW | `bow_tip`, `bow_shoulder` |
| 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH, 18" THIN DARK CRASH | `bow`, `bow_shoulder` |
| 10" SPLASH, 8" SPLASH, 6" SPLASH | `bow` (their only bow row; no BOW2) |

Written straight into each bake's tuning block (`docs/BUILDS.md`, "EDGE SWELL", the D step), then the loudness tables measured last. Every bake's MD5 before and since is in `docs/BUILDS.md`.

### Checks (2026-12-17, in memory; scratch harnesses, nothing written to the repo)

1. **The knob at 0 plays as `53de9ec`:** the engine identity tool (`tools/cymbalis_identity/run.sh --ref 53de9ec`), 168 cases bit for bit (the 21 bakes at 44.1 and 96 kHz, blocks of 128 and 64, the default tuning and with the cascade and the dampings on). The processor identity tool, the full set: with the TUNING page 240 of 410 cases bit for bit in output, editor reads and saved session; without it (lean, no tuning cases) 220 of 350. The cases that differ do so by design, none for another reason: the `rows` cases of the thirteen presets with the knob (130 in each build), which turn BLEND POSITION 2 up between rows, so that their BOW rows swell, and on the rides, the crashes and 18" CHINA LOW strike at 0.5 where they moved toward the edge before: the output differs, and so do the editor reads (the hit display's position on those ten presets, the TUNING page's meters on all thirteen; the splashes' BOW position never moved with the knob); the saved sessions are the same; and the four cases whose saved session holds a preset's Tuning element (`session/actions`, `session/actions_reloaded`, `tuning/live`, `tuning/stick_scatter`; 40), whose output and editor reads are bit for bit but whose saved session is not: a Tuning element saves every value of its articulations, and the six swell keys of each bow articulation with D are now among them (+1,158 bytes in `session/actions`). The rows cases of 14" HI HATS, PRIMAL STACK and the chime stacks are bit for bit. `CymbalisSnapshot`, both page sizes and every preset: pixel for pixel but the three splash pages, which differ only in BLEND POSITION 2 and its end labels (the box (1249, 783)–(1451, 969), 10,629 pixels each). `tools/cymbalis_identity/wire.sh`: every shape's colours bit for bit.
2. **The formula** on 18" THIN DARK CRASH at D, BOW and BOW_SHOULDER at 0.45, 0.6, 0.8 and 1.0, 2 s each: the swelling hit against bow × cos + edge × L × sin made from two single-strike engines, with edge wander depth and rate, the build-up weights and the wander rate at 0. Largest difference under the hit's peak: −93.4 to −64.4 dB at 48 kHz, −88.5 to −57.7 dB at 44.1 kHz (largest at 1.0, where the edge's share is largest: the gains move at the control points, the reference every sample); after 0.3 s −110 to −114 dB; the late level (0.3–1.5 s) the same to 0.001 dB. With the bake's own values (the cymbal-wide wander and build-up shared by the two strikes): −33.4 to −10.5 dB under the peak, the late level +0.00 to +0.50 dB over the two engines'.
3. **Nothing of the edge before start:** the first sample that differs from the bow strike alone is the join's, 720 at 48 kHz (15.0 ms) on every case of check 2; at 44.1 kHz it is 756, the first control point at or after 15 ms (662).
4. **No swell where none is due, bit for bit** against the three-argument strike: on all 21 bakes, every entry, eight hits 0.23 s apart with HIT VARIATION as baked, 48 kHz (316 cases): the knob at 0 with D on every entry; the knob at 1 on every entry the swell does not apply to (EDGE, BELL, the hi-hat's, the stacks' and chimes'); on the bow entries, the amount at 0, velocities up to 0.30 (and up to `from` itself, 0.40, with HIT VARIATION off), no table on the entry, no table on EDGE.
5. **The cap:** at cap 0.6 the edge strikes at min(v, 0.6): the swelling hit matches bow × cos + the edge struck at 0.6 × L × sin to −65.4 dB (v 0.8) and −62.0 dB (v 1.0) under the peak, L rising to −1.18 and +0.93 dB (from −5.18 and −4.99 at cap 1) to keep the level.
6. **L(v):** the edge part's late level over the bow strike alone (the hit less the bow alone × cos(θ r), HIT VARIATION off, 48 kHz), against the swell level + 20 log10 sin θmax (at 1.0 the full handover, +5.75 dB; at 0.8, share 0.741, +5.01 dB):

   | Preset | Entry | 0.8, 0.3–1.5 s | 1.0, 0.3–1.5 s | 0.8, 0.2–1.5 s | 1.0, 0.2–1.5 s |
   |---|---|---|---|---|---|
   | 18" THIN DARK CRASH | BOW | +0.62 (+0.00) | +0.07 (−0.02) | +0.47 | −0.00 |
   | | BOW_SHOULDER | +0.33 (−0.23) | −0.17 (−0.26) | +0.41 | −0.00 |
   | 16" THIN CRASH | BOW, BOW_SHOULDER | −0.24 (−0.35) | −0.45 (−0.43) | +0.13 | −0.00 |
   | 22" SWISH | BOW, BOW_SHOULDER | +0.00 (−0.13) | −0.19 (−0.21) | +0.09 | −0.02 |

   dB from the expected, with the bake's own values (in brackets: edge wander, build-up and wander rate at 0). At full handover every one is within 0.5 dB; at 0.8 every one but 18" THIN DARK CRASH's BOW with the bake's own values (+0.62), which is +0.00 with the cymbal-wide values at 0: the shared build-up, not L. Over 0.2–1.5 s, the window the tables measure, all within 0.47 dB. 16" THIN CRASH's and 22" SWISH's BOW_SHOULDER play as their BOW at the same position (their tables are the same, number for number). The whole hit at 0.8 is louder than the two parts' powers added (+0.36 to +0.75 dB): the bow and the edge ring the same modes.
6b. **The levels move as the addendum says** (18" THIN DARK CRASH at D, BOW, HIT VARIATION off, 0.3–1.5 s, 48 and 44.1 kHz alike): at 1.0 (full handover) EDGE LEVEL +3 dB raises the hit +3.00 dB; EDGE VELOCITY RANGE +6 dB raises it +6.00 dB; BOW LEVEL +3 dB raises it +3.00 dB, the first 15 ms +3.00 dB, the edge over the bow unchanged (−0.00). At 0.7 (share 0.5): EDGE LEVEL +3 and VELOCITY RANGE +6 (+3 there) both raise the edge part +2.75 dB and the whole hit +2.31 dB (+3.00 and +2.29 with the cymbal-wide values at 0); BOW LEVEL +3 raises both parts +3.00 dB.
7. **The tables:** on every entry of every bake, 106 entries (the instrument test checks it on every CI run); the unpack check with the locks, 21 of 21 the same as `tools/bake_lock.py`'s; the instrument test (its EDGE SWELL section: the values on exactly the bow entries the BOW and BOW2 rows play on the presets with the knob; bit for bit up to the join and a swell after it; nothing on BELL, EDGE, 14" HI HATS or at velocity 0.4) and `CymbalPageTest`: every check passed.
8. **Tuning files:** the six round-trip through `toJson` / `fromJson`; MODIFIED follows them; an amount of 0 writes no `swell_` key and an absent key reads as its default; an end less than 5 ms after the start, a value out of range and a swell key on EDGE are refused; `keepSwellGap` moves the other end. The mouse test (CI, `full_tests`) moves the amount slider, saves and loads a tuning file with the six (`swellamount`), and shows and drags BLEND POSITION 2 on 6" SPLASH (`blendswell`).
9. **Dense playing, no click at a merge:** a roll on the bow entries with D (BOW and BOW_SHOULDER, or BOW and BOW2, in turn; velocities 1.0, 0.85, 0.95, 0.7, 0.9, 0.6; HIT VARIATION as baked; 6 s), the knob at 1 and at 0; the merges found with the profile build's counts; at each, the largest second difference within 64 samples after it over the largest within 64 samples before it (the measure of "The damping by strike position" above):

   | Preset, roll | Knob 1: strikes with a merge (max) | Knob 1: merges at a swell join, no strike (max) | Knob 0: strikes with a merge (max) |
   |---|---|---|---|
   | 20" MEDIUM NOVA RIDE, 40 ms, 48 kHz | 127 (3.07) | 134 (1.26) | 122 (4.39) |
   | 20" MEDIUM NOVA RIDE, 100 ms, 48 kHz | 43 (9.54) | 44 (1.30) | 32 (15.78) |
   | 18" THIN DARK CRASH, 40 ms, 48 kHz | 134 (2.28) | 134 (1.70) | 122 (2.91) |
   | 18" THIN DARK CRASH, 100 ms, 48 kHz | 37 (2.13) | 44 (1.50) | 32 (3.62) |
   | 18" THIN DARK CRASH, 40 ms, 44.1 kHz | 134 (1.93) | 134 (1.90) | 122 (2.60) |

   The largest step at a merge with the swell is under the largest without it on every roll; a merge at a join, where no strike is, stays within the joins without a merge (1.07–1.85). Every hit swells (146 of 146 at 40 ms, 56 of 56 at 100 ms): before the bow strike was kept out of the merge's choice until its edge joined (decision 43, "Merges"), 18" THIN DARK CRASH's 40 ms roll lost the swell on 67 of its 146 hits and its 100 ms roll on 8 of 56. A 40 ms roll of full-velocity hits on 18" THIN DARK CRASH peaks at +1.75 dBFS with the swell (−5.52 without; below).
10. **CPU:** below.
11. **`full_tests`:** CI (the PR).

### Cost (`cymbalis_bench --bake ... --swell`, every slot playing, BLEND POSITION 2 at 1 on every strike)

20 s, 256-sample blocks, on the x86 Linux build machine (busy; single runs, a few % either way), % of one core, with the swell / without:

| Preset | 44.1 kHz | 48 kHz | 96 kHz | Real time at 96 kHz, swell | Swells of 200 strikes |
|---|---|---|---|---|---|
| 20" MEDIUM NOVA RIDE | 15.76 / 16.30 | 16.22 / 15.78 | 28.28 / 25.49 | 3.5× | 69 |
| 20" THIN FLAT RIDE | 6.25 / 5.65 | 7.52 / 6.57 | 11.48 / 10.90 | 8.7× | 57 |
| 20" PAPER-THIN RIDE | 5.93 / 5.41 | 6.01 / 5.27 | 10.60 / 9.75 | 9.4× | 69 |
| 22" SWISH | 7.73 / 6.60 | 8.16 / 7.10 | 11.85 / 12.58 | 8.4× | 69 |
| 22" RAVEN MEDIUM-THIN RIDE | 5.56 / 5.35 | 6.34 / 6.12 | 10.25 / 10.00 | 9.8× | 69 |
| 24" EXTRA PAPER-THIN RIDE | 6.51 / 5.55 | 6.93 / 6.67 | 10.63 / 10.42 | 9.4× | 69 |
| 16" THIN CRASH | 6.50 / 6.08 | 6.63 / 6.25 | 10.63 / 10.47 | 9.4× | 69 |
| 18" MEDIUM-THIN CRASH | 5.23 / 5.66 | 6.69 / 5.85 | 11.32 / 11.80 | 8.8× | 69 |
| 10" SPLASH | 7.23 / 5.09 | 6.37 / 7.18 | 10.07 / 10.50 | 9.9× | 35 |
| 8" SPLASH | 5.59 / 5.00 | 5.86 / 6.19 | 9.17 / 8.76 | 10.9× | 35 |
| 6" SPLASH | 5.35 / 4.87 | 5.68 / 5.05 | 8.47 / 7.95 | 11.8× | 35 |
| 18" CHINA LOW | 6.88 / 5.43 | 7.68 / 6.04 | 9.21 / 9.44 | 10.9× | 69 |
| 18" THIN DARK CRASH | 5.35 / 5.16 | 5.45 / 5.46 | 9.32 / 9.11 | 10.7× | 69 |

A swelling hit costs a second strike (its edge, built at the hit) and a second component while it rings: up to about a tenth more CPU here, the mean strike() time up by about a third (20" MEDIUM NOVA RIDE at 96 kHz: 337 → 445 µs). The tightest is 20" MEDIUM NOVA RIDE at 96 kHz, 3.5× real time with the swell on every bow hit; the 3× rule is CI's to judge, its CPU benchmark step running `--swell` on every preset with an edge at 44.1, 48 and 96 kHz. The loudness tables and D add 10,913 bytes to the packed bakes (7,699,945 → 7,710,858 bytes, all 21).

### Anything that looks wrong

Reported, not changed:

- **An old tuning file or session takes D away.** A tuning file or session from before EDGE SWELL has no swell keys, and a missing key reads as its default, amount 0 (as a file from before DOUBLETS takes 20" THIN FLAT RIDE's bow to 0 %). Loaded on a preset at D, its swell is off until the amounts are set again; `tools/apply_tuning.py` with such a file takes D out of the bake (`docs/BUILDS.md`, "EDGE SWELL", puts it back).
- **Sessions with BLEND POSITION 2 above 0 on the rides and crashes play differently:** it no longer moves the BOW rows' strike position (0.5 → 0.0 before); it swells them. On the hi-hat and the stacks nothing changes (the knob was hidden there and stays so).
- **Dense full-velocity playing gets loud:** D's +5.75 dB edge over the bow builds up in a roll; 18" THIN DARK CRASH's 40 ms roll at velocities 0.6–1.0 peaks at +1.75 dBFS with the swell (−5.52 without), its 100 ms roll at −1.96 dBFS (−2.54).
- **The cymbal-wide effects move L a little:** with the bake's own wander and build-up the two strikes share them, so the edge part reads up to 0.62 dB over its target at 0.8 on 18" THIN DARK CRASH's BOW (check 6) and 0.25 dB under in check 6b at 0.7; with them at 0 the parts are exact.
- **10" SPLASH's EDGE table falls at the top:** −44.75 dB at 0.9, −45.33 at 1.0 (its EDGE is quieter at 1.0 than at 0.9 by 0.59 dB), so L rises there. The tables are measured as the engine plays; not changed.
- **14" HI HATS' FOOT table is its EDGE's,** number for number. No swell reads either (the hi-hat takes none).

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **The strike call carries the swell scale:** `FastEngine::strike (slot, velocity, position, swell)` and the instrument layer's strike with the row's swell (`rowSwell`); the three-argument call is the same with 0. Modalis passes each kit cymbal's own BLEND POSITION 2 (its five knob values are session state there; `docs/INSTRUMENT.md` section 4). With 0, no kit cymbal sounds different.
- **BLEND POSITION 2 no longer moves the BOW rows' position** (`rowPosition`): a kit session with it above 0 on a ride or crash plays the BOW at 0.5 and swells it.
- **Bakes:** every bake carries its loudness tables (a few hundred bytes each) and the thirteen presets D in their tuning blocks; the part deltas are format version 2. The kit's preset pipeline packs them as before.
- **Tuning:** six per-articulation keys (`swell_amount_pct`, `swell_from`, `swell_start_ms`, `swell_end_ms`, `swell_level_db`, `swell_edge_cap`) through the layer's tuning hand-over; a file without them reads amount 0.
- **Engine:** a swelling hit is two components and two strikes inside the cymbal's own `FastEngine`; no shared state, safe as a parallel job. The kit's CPU per bow hit rises while the knob is up (check 10).
- **Nothing else:** no host parameters (BLEND POSITION 2 keeps its ID, range and default 0), no dhpool change.

## 15" RAVEN HIHATS

Added 2026-12-19. One preset of one bake, made from 14" HI HATS ("Hi-hat" above): **15" RAVEN HIHATS** (id `raven_hihats_15`), a pair of 15" hats re-voiced from the 14" hats at their own pitch: more low-mid, other modes coming forward, less beating, a lighter stick. Its bake is a **delta of 14" HI HATS' bake** with the derive rule `hats` (`docs/BUILDS.md`, "Part deltas" and "15" RAVEN HIHATS"): the plugin builds the 15" hats from the 14" hats' bake when it loads, as it builds the china from SWISH's ("18" CHINA LOW" above). The owner chose the sound by ear from the project session's renders (voicing round 6, version B), and approved the drawing from its mockups (option A revised: RAVEN's power hammering, at RAVEN's size in inches; `docs/UI_SPEC.md` section 11), the name and the spec line, all on 2026-12-19. Tuning the 15" hats never touches the 14" hats, and tuning the 14" hats never reaches the 15".

**No engine change.** The 15" hats play through the hi-hat strike model as the 14" hats do: one engine copy, the 14" hats' 683 modes at their frequencies, bands and ring times, the same knots, pedal, FOOT and SPLASH rules, choke and Blend Position controls (decision 44); the rule changes only the knots' weights, envelopes and levels. What changed besides: the delta format's `hats` rule (`plugin/dsp/PartDelta.*`, `tools/make_part_delta.py`); the `SlotTable.h` entry, right after 14" HI HATS, so that every preset after it moves one place down (ids, bakes and sessions unchanged); the note sets, one per preset with notes of its own (below); the packed list (`CMakeLists.txt`); the drawing (`CymbalShapes.h`'s `kRavenHiHatTopShape` and `kRavenHiHatBottomShape`); the spec line's second weight (`CymbalSpec.h`, `bottomGrams`); the preset list, eighteen names with seventeen in view and a scroll bar (`PopupPanel`'s `visibleRows`; `docs/UI_SPEC.md` section 6); the CPU benchmark step; and the test tools (the instrument test's "15" raven hihats", "notes", "categories" and "spec line"; the mouse test's `thindark` and `ravenhats`; `HitTiming.cpp`; `wire.cpp`; and the processor identity driver, which hashes the chosen preset by its id since presets moved in the list, below).

### Rows and notes

14" HI HATS' rows exactly, in their slots: the same entries, stick choices, default notes (BELL 53, BOW 42, EDGE 46, BELL2 and BOW2 none), pedal and Blend Position controls (`docs/UI_SPEC.md` section 8, "14" HI HATS"). **Its notes are its own:** until now one preset had notes of its own and one note set held them (`noteSet`, `SlotTable.h`); since 2026-12-19 every preset with notes of its own has a set of its own, in `kPresets`'s order (14" HI HATS set 1, 15" RAVEN HIHATS set 2; `kNumNoteSets` 3). A session saves the 15" hats' notes as `note_raven_hihats_15_BELL`, `_BOW` and `_EDGE`, its stick choices as `stick_raven_hihats_15_*`; a session from before has none and opens with the defaults. Moving a 14" HI HATS note leaves the 15" hats' where it is, and the other way round.

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "15" RAVEN HIHATS"): the full bake, `presets/raven_hihats_15/base/raven_hihats_15.bake.json`, and the rule data, `presets/raven_hihats_15/data/raven_hihats_15_rule.json`, from the project session.
- **The full bake** is the sound the owner chose: 14" HI HATS' bake at `6dcfde7` (MD5 `03887c761b6d8b774c822c91c810a896`) derived by the hats rule (below), and besides that only its `preset`, `notes`, geometry (15), its tuning block (`output_gain_db` −11.94 dB, `hh_tip_open_tick_db` 5.25 dB) and five entries' ATTACK GAIN ("Level, tick and stick", below). Its entries' skip thresholds and loudness tables are the 14" hats'; the compiled-in preset gets its own when it is built (`docs/BUILDS.md`, "15" RAVEN HIHATS").
- **The rule data** (format `cymbalis-hats-rule-data`, version 1):

  | Value | | What it does |
  |---|---|---|
  | `flatten_exponent` | 0.6 | each mode weight ^ this in the flattened bands: the weaker modes raised toward the strongest |
  | `flatten_from_hz`, `flatten_to_hz` | 250 Hz, 1,500 Hz | the bands flattened: those whose centre lies between |
  | `smooth_sigma_frames` | 30 (300 ms) | the band envelopes smoothed in dB after their peak |
  | `smooth_keep_frames`, `smooth_fade_frames` | 6, 6 | the peak's first 6 frames kept, the smoothing faded in over the next 6 |
  | `band_gains_db` | 22 values | +3 dB at 300 Hz – 1 kHz, −2 dB at 2–5 kHz, down to −4 dB above 5 kHz, smooth in log frequency (0 dB below about 220 Hz) |
  | `pair_hz`, `pair_within_db` | 12 Hz, 12 dB | a neighbour pair this close and of this similar a strength loses its weaker mode |

### The hats rule

Both resolvers, `delta::resolve` (`plugin/dsp/PartDelta.cpp`) and `tools/make_part_delta.py`, apply it knot by knot, in this order (the delta's `derive.description` says the same); the bank (`shared`) and `hihat.mode_band` are the base's:

1. **The weights flattened.** The knot's `weights` and `weights_free` (where it has them): |w|; in the bands whose centre (lower edge 11404 × 2^((j − 21) / 3), × 2^(1/6)) lies between `flatten_from_hz` and `flatten_to_hz`, w^`flatten_exponent`; each band (`hihat.mode_band`) back to unit energy.
2. **The envelopes smoothed and voiced.** The knot's `stick`, `raw` and `stick_free` band envelopes (where it has them), each band after its peak (the first frame of its largest value) in dB, `d = 20 log10(max(e, peak × 1e−6))`, smoothed by a Gaussian of `smooth_sigma_frames` frames (taps `exp(−0.5 x² / σ²)` for |x| up to `int(4σ + 0.5)`, summed to 1, the ends held), frame `peak + k` taking `(1 − u) d + u × smoothed` with `u = clip((k − smooth_keep_frames) / smooth_fade_frames, 0, 1)`, back to amplitude, 0 where the envelope is at or below `peak × 1e−6`; then × 10^(`band_gains_db`[band] / 20). Its `level_db` + `band_gains_db`.
3. **The close pairs.** In the knot's `weights` and `weights_free`, each mode's amplitude is its weight × the largest value of its band's `stick` envelope (step 2's). From the lowest, the first neighbour pair of the modes still sounding (weight above 0) less than `pair_hz` apart whose weaker amplitude is above the stronger × 10^(−`pair_within_db` / 20) loses its weaker mode (the later one when equal), and the search starts again, until no such pair is left; then each band back to unit energy. About 230–260 modes per knot are removed (of 683).

The rule refuses a base without a hi-hat block (`cymbalis-hihat-1`, 22 bands, knots) or with added modes, doublets, an edge tail or a sizzle chain, band gains for other than 22 bands, a `flatten_exponent`, `flatten_from_hz`, `flatten_to_hz`, `smooth_fade_frames` or `pair_hz` of 0 or less, and a `flatten_to_hz` at or below `flatten_from_hz`.

**Why each step.** The owner first heard the 14" hats pitched down (the session's rounds 1 to 4) and turned it down: the bank moved, and modes crossing a band edge took a neighbouring band's envelope, which made the open hats' pitch rise as they opened. The re-voice keeps every mode where it is. Step 1 brings other modes forward in the low-mids; step 2's gains give the larger cymbal's low-mid weight. The beating had two sources, and only both steps together take it down: the open captures' band envelopes pulse at about 1 and 4 Hz (the bottom cymbal in the recording; step 2's 300 ms smoothing), and close pairs of similar strength beat against each other (step 3; raising the weaker modes in step 1 made more of them). In the session's renders, the fully open TIP's slow envelope modulation (0.5–8 Hz) went down 6 to 16 dB in most bands from 280 Hz to 3.6 kHz; either step alone barely changed it. What remains is faster shimmer (8–40 Hz), as in any cymbal.

**How close.** The bank, `mode_band` and levels are the full bake's bit for bit; the knots' envelopes and weights go through `log10`, `exp` and `pow`, and the tool and the instrument test allow them 4096 units in the last place (about 1e-12 relative; the splash and china rules' arrays 64). The smoothing sums dozens of dB values and `pow` amplifies their last bits, most where a band's envelope sits just above its floor: on the Linux build machine both resolvers give the full bake exactly (0 units), on CI's macOS runner one value of `edge_open_25`'s envelope (band 1, 112 dB under its peak) came out 65 units apart.

### Level, tick and stick

- **The output gain:** 14" HI HATS' −11.0 dB minus 0.94 dB, which level-matched a closed TIP at velocity 0.6 (0.1–0.6 s) to the 14" hats' in the session's renders: −11.94 dB.
- **TIP OPEN TICK:** 5.25 dB (the 14" hats' 4 dB), the open tip's stick click.
- **ATTACK GAIN** (`attack_band_gains`, `docs/TUNING.md`) on TIP, EDGE, BELL, BELL_SHOULDER and BOW_SHOULDER: +4.5 dB over 1.8–9 kHz (0.5-octave ramps at the band centres), +2.25 dB on the soft layer, fading over 25 ms. FOOT and SPLASH have none. The owner asked for the stick about 25 % lighter than the session's first 15" voicings (+6 dB and 7 dB); both are TUNING values.

In the session's renders: the fully open TIP's spectral centroid 3,785 → 2,969 Hz, its share below 700 Hz −8.9 → −5.7 dB of the total; the closed TIP's 1,264 → 906 Hz.

### The lock

The delta carries 14" HI HATS' lock, `base.lock_fnv1a64` `0xfe1c1bf94dad1203`. A re-tune of the 14" hats changes nothing it covers and never reaches the 15" (the delta carries its own tuning block and every entry's tunable values); a refit or re-bake of the 14" hats changes the lock, and both resolvers refuse the 15" hats with a message that names them and says to rebuild them on purpose (`docs/BUILDS.md`, "15" RAVEN HIHATS").

### Tried and not taken (the session's rounds, 2026-12-19)

- **The 14" hats pitched down** (× 0.85 to 0.9 below 2.5 kHz, tapering to × 1 at 10 kHz, or evenly), with each mode taking the band of its new frequency or keeping its own: the owner, "I don't know that pitching down is correct. I was hoping to re-voice."
- **A noise layer** from the 14" hats' own SPEAR captures (what the modes drop: tracks under 150 ms or not within 0.25 % of a mode; 60–90 % of a closed hit's first 300 ms, 20–30 % of an open one), split from each band at the same level: heard in the session's rounds 5 and 6, not taken this time (version B has none). The measurement and the split are in the project session's notes, for a later look.

### Checks (2026-12-19; on the Linux build machine, in memory)

1. **The delta resolves to its full bake** (skip thresholds and loudness tables aside) in both resolvers, every value bit for bit on Linux (0 units in the last place in the loose arrays; within 4096 allowed, "How close" above); the instrument test's "15" raven hihats" section checks it against the locked full bake on every CI run, with the 14" hats' bank as it is, its five rows playing through the note map, its own tuning (OUTPUT GAIN and TIP OPEN TICK) apart from the 14" hats', a re-tune of the 14" hats not reaching it, a re-bake refused, and the rule's refusals.
2. **The full bake is the sound the owner chose:** against the project session's version B bake, the same modes removed in every knot, the levels bit for bit, the envelopes and weights within 3.1·10⁻¹⁴ relative (the session's numpy against the rule's plain arithmetic).
3. **The 15" hats loaded from the delta play as the full bake:** the output sample for sample, 0 of 312,000 samples differing (pedal chick and splash, TIP, EDGE and BELL open and half open, 6.5 s at 48 kHz).
4. **Every other preset as on `6dcfde7`:** the instrument test; the processor identity tool against main (reduced set, lean build: 105 cases bit for bit; the 15" hats are not in main, so the driver compares main's presets, by id); `CymbalisSnapshot` every page; `tools/cymbalis_identity/wire.sh` every shape's colours.

### Cost (`cymbalis_bench --bake`, every slot playing)

30 s, 256-sample blocks, on the x86 Linux build machine (busy; single runs), % of one core:

| Preset | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 14" HI HATS | 3.88 % | 4.14 % | 6.25 % |
| 15" RAVEN HIHATS | 3.21 % | 4.07 % | 7.81 % |

The same engine work as the 14" hats (fewer modes sound, a third of each knot's removed). The 3× rule is CI's to judge: its CPU benchmark step runs the 15" hats at 44.1, 48 and 96 kHz. The packed delta is 4,476 bytes (the rule's values only; no arrays).

### Anything in the data that looks wrong

Reported, not changed:

- **The benchmark's peak** (before Volume) is higher than the 14" hats': 0.38–0.40 against 0.25–0.27 (+3.5 dB), while a closed TIP at 0.6 is level-matched. The flattened weights and removed modes change how the modes add up at the peak; well under full scale.
- **The 14" hats' preset file name** (`presets/hihat/HiHat_A60.json`, locked) and the source note in it still carry the maker's model code, which this change took out of the code and docs; the file name is in the 14" bake's `preset` and `sources` and in the 15" bake's `sources`. Renaming it means changing locked data, so it is left for the owner to decide.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 15" RAVEN HIHATS, `raven_hihats_15`, a HI HAT (`CymbalCategory::hiHat`), one engine copy, with its pedal, as 14" HI HATS.
- **Preset indices:** `kNumPresets` 17 → 18, the 15" hats at index 9, right after 14" HI HATS: **every preset after the 14" hats moves one index down** (20" 13" 9" PRIMAL STACK 9 → 10, … 18" THIN DARK CRASH 16 → 17). Ids, bakes and saved sessions are unchanged; Modalis's kit stores preset ids, but any code of Modalis's that holds a preset index as a number must look it up by id.
- **Note sets:** one per preset with notes of its own (`kNumNoteSets` 2 → 3; `noteSet` constexpr). Where Modalis uses `noteSet`, the 15" hats get set 2.
- **Bakes:** one delta, 4,476 bytes packed. It needs 14" HI HATS' packed bake in the same bundle (`docs/INSTRUMENT.md` section 1.5), as the china needs SWISH's.
- **Layer code:** the `hats` rule comes with the instrument layer's delta resolver (`plugin/dsp/PartDelta.*`), with no new interface; the spec line's `PresetSpec` has a new field, `bottomGrams` (0 for a single cymbal).
- **UI:** the cymbal page draws the 15" hats through the shared shapes (`kRavenHiHatTopShape`, its bottom cymbal under it, `docs/CYMBAL_PAGE.md`); the KIT page renderer needs it too. `PopupPanel` has an optional `visibleRows`: a list longer than that scrolls (Cymbalis's CYMBAL list, seventeen in view); every other popup, Modalis's included, is as it was.
- **Nothing else:** no parameters, no saved-state format change (the 15" hats' notes and stick choices are keys of their own), no dhpool change; every other cymbal plays bit for bit.

## JINGLE RING

Added 2026-12-20 (live-engine decision 45). The owner asked for "this jingle type instrument similar to sizzle change behavior on/off" from seven close tambourine shakes he recorded, to try on PRIMAL STACK first; then asked to hear it on the hats at various openings, with damping "similar" to the sizzle's, then chose "B, clash" and the parts: 14" HI HATS and PRIMAL STACK's china and hats ("Chime won't get jingles"), the damping on all three, and SWING as a fifth value. Reviewing PR #134 he asked for the stack's two rings to switch independently, for the china's rattle to be about as long as the hats' and the 14" hats' shorter ("They ring too long on china", "The ring lasts too long on hiatus 14""), and for 15" RAVEN HIHATS to have the ring too. Then (2026-12-21): "I want the jingles only to apply to primal stack so will remove from both hi hats for now, with the ability to apply to other cymbals in the future just as it is here." The ring's look is his picture: a thin flat ring, about 5" across, around the bell, five pairs riveted on it.

### The recordings

Seven mono shakes at 44.1 kHz (measurement only; nothing of them is in the repo). Under 1 kHz everything is 40 dB under the peak. The spectrum's peak clusters, as ratios to the strongest pair's first mode (about 4.12 kHz), with their levels (dB re the strongest): 1.000 (−11), 1.165 (−12), 1.500 (−3), 2.380 (−13), 2.460 (0, 10.1 kHz), 2.560 (−6), 2.630 (−11), 4.020 (−14); ring times (T60) 0.17 to 0.48 s, mostly 0.25 to 0.33; 4 to 13 clashes per shake, 5 to 130 ms apart, dense at the start.

### The engine (`plugin/dsp/JingleLayer.*`)

- **The drive:** the plate's displacement, each mode under 1 kHz weighted 300 Hz / f, root sum of squares, over the part's `driveRef`. Off the hi-hat, from each strike's coupling and decay rates, tracked as the sizzle chain tracks them (32 strikes, every 32 samples) but at their own level, so a harder hit drives harder (the chain normalises each strike to its position and velocity instead). On the hi-hat, from its band envelopes at each control block (each band's modes under 1 kHz at the strike, times the band's level now), so closing the pedal chokes the drive with the sound; the jingles there are caught up at each control point.
- **The settling:** each hit's drive also falls as exp(−t / 0.2 s) (`JingleLayer::kSettleS`; off the hi-hat on each tracked strike's decay rate, on the hi-hat on each band's drive since the strike): the ring is thrown by the hit and settles back on the plate while the plate still rings. Without it the rattle followed the plate's own decay, so it lasted as long as the cymbal rang: a lone EDGE at 0.9 rattled 3.0 s on 14" HI HATS and 3.6 s on the china against 0.4 s on the stack's hats. With it (STOPS AT −40 dB, the hats fully open, DAMPING 0.35, 48 kHz): 14" HI HATS 37 clashes over 0.38 s, 15" RAVEN HIHATS 39 over 0.38 s, CHINA 72 over 0.62 s, HATS 32 over 0.29 s; at EDGE 0.4, 6, 10, 46 and 19 clashes. Tried first and set aside: weighting the drive towards the higher modes (as acceleration, all modes) still left the china 1.0–1.3 s; per-part STOPS AT defaults (−24 dB on the hats, −10 dB on the china) left soft hits a clash or two.
- **The gate:** g = clamp((20 log10 D − STOPS AT) / −STOPS AT, 0, 1).
- **The swing,** as the sizzle chain's: u(t) from the 16 largest low modes over its own RMS, clipped to ±3; r(t) a 60 Hz low-passed noise, mean 1, standard deviation 0.45, clipped at 0.
- **The clashes:** per pair, per sample, the chance DENSITY × g^1.5 × max(0, 1 + SWING u r) / E[max(0, 1 + SWING u r)] / sample rate, at least 5 ms apart; a clash's strength (g^0.8 × U(0.6, 1.15))^0.9 × U(0.75, 1.25) × levelRef × JINGLE LEVEL, U(0.3, 0.7) of it to the lower jingle and the rest to the upper one.
- **The jingles:** per pair, its first mode 4.12 kHz × U(0.95, 1.06); the upper jingle × U(1.006, 1.02); each mode at its ratio × U(0.985, 1.015), T60 U(0.2, 0.4) s (the top mode U(0.18, 0.3)), level × U(0.7, 1.3); all from the part's seed. 80 complex one-pole resonators, a clash added to each of its jingle's modes. Each mode takes the left and right levels of the cymbal's mode nearest it in frequency (their ratio and sign at unit level), with SPACED STEREO its ±φ/2 from the resonator's own quadrature.
- **The damping:** with the ring on, every mode's t60 / (1 + s (DAMPING (f / 4 kHz)^1.5 + DAMPING g)), s by where the strike landed (a quarter at the edge to half at the bow), exactly as the sizzle chain's: off the hi-hat through the same machinery (`FastEngine`'s `damper*()`: the chain's or the ring's; a part never has both); on the hi-hat on each band's level, by the band's centre frequency, from the strike's band rates (`jingleBand_`, `Component::jingleScale`).
- **Switching:** a 50 ms fade; off, no clash, and the resonators are cleared at the fade's end; the drive is tracked either way. The values from the next block.
- **The drawing:** each pair's shake, its latest clash's strength (without JINGLE LEVEL), held and falling with an 80 ms time constant; the instrument publishes the shown preset's (`jingleShake (ring, pair)`).

### Calibration (`shared/cymbal/Jingles.h`)

Per part, at 48 kHz at the bake's tuning, a lone EDGE at 0.9 (the hats fully open), the ring on: `driveRef` its largest drive over the first 0.2 s (CHINA 0.0917141, HATS 0.212654; the spares 14" HI HATS 0.11433, 15" RAVEN HIHATS 0.155837); `levelRef` the clash gain that puts the jingles' RMS over the first second 6 dB under the cymbal's, the jingles taken as the difference from the same strike with the ring off at DAMPING 0 (0.0422224, 0.0406315, 0.052854, 0.122086), before the settling was added (it shortens the rattle, not a clash's level). The owner heard that level as "the jingles 6 dB under the hats" in the project session's renders. Measure again if a part's bake or its EDGE level changes.

### Checks (2026-12-20; the Linux build machine, in memory)

- With the ring off, 14" HI HATS (the pedal open, EDGE, TIP, eighths, the pedal closed) and PRIMAL STACK (CHINA EDGE at three velocities, CHINA TIP, HATS EDGE, CHIME TIP, a groove) through `CymbalInstrument` bit for bit as `main` (`b127e01`).
- After the owner's review (2026-12-20): with the ring off, every part bit for bit as before (the chain-off identity, 66 of 66 cases); the instrument test's "jingles" on all three presets, with each stack ring switched on alone; the cymbal page's test.
- The instrument test's "jingles": the parts (none on the chime); switched on and off while silent, and the values moved to their ends while off, bit for bit; on, the jingles play, finite, the same twice; a hard hit shakes the ring, none while off, none once switched off; the stack's china ring on alone plays its hats as with both off; the session's `jingles_primal_stack_hats` only while on, restored; since 2026-12-21 also no ring on either hi-hat.
- With the ring on, the jingles' RMS over the first second of a lone EDGE at 0.9 6.0 dB under the cymbal on 14" HI HATS, 6.3 dB under on CHINA (its damping included).

### Cost (`cymbalis_bench --bake ... --jingles`, every slot playing, 48 kHz / 256, the Linux build machine)

| Part | Off | On |
|---|---|---|
| 14" HI HATS (the pedal moving) | 4.80 % | 5.45 % |
| CHINA | 18.1–18.8 % | 20.8–21.6 % |
| HATS | 13.6 % | 17.3 % |

The CHINA part with the ring on is 4.6× faster than real time on one core of this machine (the rule: at least 3×). With the settling (the machine busier, its runs varying by ±3 points): 14" HI HATS 5.1 → 5.7 %, 15" RAVEN HIHATS 5.0 → 6.1 %, CHINA 19–23 → 24–27 %, still about 4× real time. CI's benchmark runs the stack's two with `--jingles` at 44.1, 48 and 96 kHz (the hi-hats' spares still run by hand: `--jingles` finds them).

### Anything that looks wrong

- The hats' drive is largest in the strike's first block and falls before the band envelopes' attack peak, so `driveRef` is that first block's.
- The damping's gate term moves in the chain's steps of 0.02; the ring's gate runs across 40 dB (the chain's across 6), so off the hi-hat it re-damps the ringing strikes more often (the CHINA's p99 block 1.5 → 2.1 ms at 48 kHz / 256).

### Merge impact (Modalis)

- **Engine:** `JingleLayer` in the `FastEngine` of each part with a ring; per instrument, no shared state, safe as a parallel job. Off, every part plays bit for bit as before.
- **Instrument layer:** `shared/cymbal/Jingles.h` (the parts and their references); `PresetLibrary` gives those parts' bakes their ring (a copy, `BakeData::jingle`) and `hasJingles`; `CymbalInstrument` gets a switch per ring (`setJinglesOn (preset, ring, on)`, `jinglesOn (preset, ring)`, `presetHasJingles`; `jingleRing (preset, part)` gives a part's ring) taken by its part at every block, and `jingleShake (ring, pair)`. The kit's PRIMAL STACK gets its rings with the pin move, off by default.
- **Saved state:** the session's `jingles_<preset id>`, on a preset made of parts `jingles_<preset id>_<part id>` (only while on; Cymbalis's own `toAttributes` / `fromAttributes`); the tuning values `jingle_level_db`, `jingle_stop_db`, `jingle_density`, `jingle_swing`, `jingle_damping` (`CymbalTuning` now also derives from `JingleSettings`), written into tuning files and sessions only where they differ from the bake's, so untouched files read as before in older builds. The kit's tuning hand-over carries them with the rest of `CymbalTuning`.
- **UI:** `CymbalPageModel` gets `presetHasJingles`, `jinglesOn (preset, ring)` and `jingleShake`, with defaults (no ring), so Modalis builds as before and draws no ring until its model gives them. The rings' drawing (`shared/cymbal_ui/JingleDrawing.*`) is the cymbal page's; the KIT page draws none.
- **Parameters, MIDI, dhpool, bake format, bakes, locks:** none.

## CHOKE

Added 2026-12-21 (live-engine decision 46). The owner asked for a choke on every cymbal, held by MIDI CC 1 ("this would be a new articulation slot for all except primal stack and hi hats. Hit cc default would be changed to cc4 eventually"), with the modes not simply cut off and the CC setting how fast they go. Prototyped first on the 18" crash's EDGE at a medium velocity in the project session (renders only; nothing of the prototype is in the repo), then ported.

### The prototype's rounds (2026-12-21)

1. Four ways of stopping the modes (a uniform rate, a rate rising with frequency, a hand with a nodal grip, a two-stage grip) at CC 32, 64, 96 and 127: "Most sound too abrupt, try with residual ring".
2. With residual ring (each mode's grip from a floor, so some ring on under the hand): R1 chosen, "correct up to 64 ish. Beyond that it seems too abrupt", and "CC 0 should be no choke".
3. CC 0 none; CC 1 to 127 from 1.2 s to R1's old CC 64 (0.2651 s), log: approved on the crash and on NOVA RIDE's bow.
4. The owner: "Bell hits would choke less overall I think, bow hits would get slightly more residual ring maybe 3-5 % more than edge and both bell and bow would have overall slower damping than edge maybe 5 %. The same choke CC1 would apply to all articulations": "I think it sounds mostly correct".

### The engine (`plugin/dsp/FastEngine.*`)

- **The hand:** `setChoke (cc)`; CC 0 no hand, CC c in 1..127 a rate λ = ln(1000) / T60, T60 = 1.2 s × (0.2651 / 1.2)^((c − 1) / 126). Its rate moves to a new target over a smoothstep of clamp(0.3 T60, 12 ms, 120 ms) (closing) or 30 ms (lifting), from where it is; it is applied at control points, in steps (each re-damps every ringing strike): when it has moved by 10 % of the larger of its old and new rate, by 0.3 per second, or reached its target (`kChokeStepRel`, `kChokeStepAbs`; a rate step bends the decay, it does not step the level).
- **The grip per mode:** w = (0.12 + 0.88 sin²(π h)) × clamp((f / 1 kHz)^0.25, 0.6, 1.6), h the mode's hash (`laneHash01 (k × 7919 + 17)`), f its frequency: the hand sits somewhere on each mode's nodal pattern, the higher modes held a little more. The mode's rate factor f = 1 + λ w / its own rate.
- **The shares (`chokeS`), by where the strike landed:** the edge (position under 0.25) 1; the bow (0.25 to 0.75) 0.95, and on the residual modes (sin² under 0.25) 0.95 × 0.96; the bell (from 0.75) 0.95 × 0.7. The sizzle chain's own articulation classes decide for the rows it names (bow, edge). Merged strikes weight their shares by energy, as the chain's; a held swell carries the hand it was damped with; the cascade takes the bow's.
- **Envelope strikes** (bakes with onset envelopes): their coupling E decays through the chain's per-block factor (`chainX`), now the chain's term and the hand's together.
- **20" HEAVY EARTH RIDE** (merged to `main` while this was open) has the CHOKE row too: `presetHasChoke` goes by id, so a new preset has it unless it is a hi-hat or PRIMAL STACK.
- **The instrument layer:** `presetHasChoke` (`shared/cymbal/SlotTable.h`); `CymbalInstrument::setChoke (value, sample)` on every part; the same preset's cymbal rebuilt takes the value held, a switch to another preset clears it (2026-12-22: the PR's identity run showed the hi-hat pedal's CC 1 at 90 choking the next preset; the owner chose to clear it and to move the pedal's default to CC 4); `NoteMap`'s `chokeCc` (default 1, `kDefaultChokeCc`; read on any channel, as the PEDAL's CC); the session's `chokeCc` (only when not 1).

### Checks (2026-12-22; the Linux build machine, in memory)

- The ported engine against the prototype's: within 0.1 dB on NOVA RIDE's BELL, BOW and EDGE at CC 64 and 127; with no hand, bit for bit. The stepped rate against applying it every control block: within 0.2 dB from 0.2 to 1.8 s on NOVA RIDE's three rows and the 18" crash's EDGE at CC 20, 64 and 127.
- The 18" crash's EDGE at 0.6, the hand on 0.2 s after: 16.4 dB down at +0.3 s at CC 64, 23.7 dB at CC 127, against no hand.
- The chain-off identity: 66 of 66 cases.
- The instrument test's "choke": the presets; CC 0 bit for bit as none; 0.8 s after the hand, about −11 / −23 / −45 dB (none / CC 1 / CC 127); the lift rings on; its own CC; 14" HI HATS unchanged; a chime stack's parts choke; the session's `chokeCc`.
- The cymbal page's test: the CHOKE box on each preset with a choke, the PEDAL box on the hats, never both; drawn from `chokeCc`; its grid opens in the owner's layer.

### Cost (`cymbalis_bench --bake ... --choke`, every slot playing, the hand moving from CC 0 to 127 and back every 2 s, 48 kHz / 256)

With the rate applied at every control block, NOVA RIDE took 17.7 % → 39.7 % of a core and the 18" crash 6.4 → 13.3 %; applied in steps, neither measurably more than with no hand (NOVA RIDE 18–24 %, the crash 6–7 %, within this machine's run-to-run spread). CI's full tests run both with `--choke` at 44.1 and 96 kHz.

### Anything that looks wrong

- With its default CC 1, the CHOKE shared the PEDAL's CC (then also CC 1): a pedal held open on the hats choked the next preset after a switch (the identity check's `preset_switch`), and in a kit on one MIDI input the pedal would grip the other cymbals. Fixed 2026-12-22, the owner's choice: a switch to another preset clears the hand, and the PEDAL's default is CC 4.

### Merge impact (Modalis)

- **Engine:** per `FastEngine`, no shared state, safe as a parallel job. With the CC at 0, every part plays bit for bit as before.
- **Instrument layer:** `presetHasChoke`, `kDefaultChokeCc`; `CymbalInstrument::setChoke (value, sample)` and `chokeValueNow()`; `NoteMap::chokeCc` / `setChokeCc` and its routing in `controlChange`. The kit's note map would route its own choke CC to each cymbal's instrument.
- **Saved state:** the session's `chokeCc`, written only when not 1, so older builds read new sessions as before.
- **UI:** `CymbalPageModel` gets `chokeCc` / `setChokeCc` with defaults (CC 1), so Modalis builds as before; the rows column's CHOKE row and its CC box (`RowsColumn::chokeBox`) are the cymbal page's, and the rows are now 74 apart on the standard layouts.
- **Parameters, dhpool, bake format, bakes, locks:** none.

## 20" HEAVY EARTH RIDE

Added 2026-12-22. One preset of one bake, re-voiced from 22" RAVEN MEDIUM-THIN RIDE without a recording: **20" HEAVY EARTH RIDE** (id `heavy_earth_ride`), a RIDE. The owner asked for "very heavy, slightly lower pitch, much more focused but larger sounding bell, ultra dry clear stick articulation, edge would move to slightly lower pitch with more 'clang' than wash". He chose the sound by ear from the project session's velocity ladders (rounds 1–10). After playing a first build, a semitone lower through PITCH, he asked for it lower by voicing instead, "not use pitch detune", and for a stronger, lower edge; he chose round 10's B1 and E2 (2026-12-22). Playing that build he heard "this very faint static sound in edge"; it is the 20 ms frame-decay restart on the dried highs, and he chose it off (2026-12-22). He also approved the drawing from its mockups (option C3, the raw finish; bell profile 1), the name and the spec line ("B20 · 3150 G", "RAW"), all on 2026-12-22. Its bake is a full bake of its own (not a delta): tuning it never touches RAVEN, and tuning RAVEN never reaches it.

**No engine change.** The preset is data only: RAVEN's bank at RAVEN's pitch, re-voiced. What changed besides the data: the `SlotTable.h` entry, fourth with the other 20" rides (index 3, the owner: "list the ride with the other 20\" rides in the preset menu"; every preset from 22" SWISH on moves one place, index 3 to 17 becoming 4 to 18; sessions name presets by id, so none changes); its category (RIDE) and spec line (`CymbalSpec.h`); the packed list (`CMakeLists.txt`); the drawing (`CymbalShapes.h`'s `kHeavyEarthRideShape`, a raw finish and three new shape settings in `CymbalModel.cpp` and `KnobRow.cpp`, below); the preset list, nineteen names with seventeen in view; the CPU benchmark step; and the test tools (the instrument test's categories and spec line, and its presets named by id where it named them by number; the mouse test's list rows; `HitTiming.cpp`; `wire.cpp` and `wire.sh`).

### Rows and notes

RAVEN's rows exactly: BELL and BELL_SHOULDER on the tip, BOW and BOW_SHOULDER on the tip, EDGE on the shoulder, BELL2 and BOW2 on the shoulder; the shared ride notes (no note set of its own); EDGE SWELL on the bow articulations with RAVEN's values; no sizzle chain.

### The data

- **Base data** (locked, `docs/BASELINE_MANIFEST.md`, "20" HEAVY EARTH RIDE"): the full bake, `presets/heavy_earth_ride/base/heavy_earth_ride.bake.json`, built in the project session from RAVEN's compiled-in bake at `d89deaa` (MD5 `f3d51d2ff5add4353ffd3989ba53a2ba`). Its builder is not in the repo.
- **What the builder changed** (data only; every changed array rounded to 9 significant digits and its checksum recomputed):

  | Part | Change | What it is for |
  |---|---|---|
  | Bow weights | per third octave, each mode weight ^ 2, each band's energy kept | focus: fewer, stronger tones |
  | Bow lower | then each weight × (f / 1 kHz)^−0.4 below 2 kHz, (2 kHz / 1 kHz)^−0.4 above, the bow's energy kept | lower without detuning (round 10, B1) |
  | Bow ring times | from 1 kHz up, the non-dominant modes × 0.5, the dominant (the top quarter of each band) × 0.85; above 6 kHz × 0.6; then every mode × 0.75 | heavy and dry |
  | Bow tick | `attack_band_gains` +9 dB (HARD) / +4.5 dB (SOFT) over 2.26–9 kHz, 10 ms | a clear stick |
  | Build-up | LF and MF build-up depth 0 | no swell of the low end under the stick |
  | Bell weights | on the bow's: tilted by (f / 2 kHz)^−0.4, then ^ 1.5, energy kept | larger, focused and lower |
  | Bell ring | its 40 strongest modes below 2 kHz × 1.4 | the bell's body rings on |
  | 3639 Hz | silent on the bell (its weight 0 there; mode 512) | a high tone that rang on (the owner, round 6) |
  | The highs | above 1.5 kHz, no mode rings longer than 1.3 × the median of its half-octave neighbours | the lingering high tones on bow and bell (round 9, Q1) |
  | Edge velocity weights | ^ 3, every velocity row the middle row's, then × (f / 1 kHz)^−0.6 | clang, no rise in pitch at harder hits, lower (round 10, E2) |
  | Edge bands | 0.5–2 kHz +3 dB, above 4.5 kHz −1 dB; the wash from 2.26 kHz fading from 60 ms to −3 dB at 400 ms | more clang than wash |
  | Edge decay | after each band's peak, 0.5× as long at velocity 0.3, rising to 1.0× at 1.0 | shorter on soft hits |
  | Edge lower | its band data two third octaves lower | a lower edge (round 10, E2) |
  | Levels | the bow and bell level-matched to the first build's (RMS 0–0.5 s at velocity 0.8); the edge 6 dB stronger against the bow than in the first build | the edge was weak (the owner, round 10) |
  | Frame-decay restart | the tuning block's `edge_frame_decay_restart` false, as NOVA's | a faint static in the edge (below) |

- **The faint static and the frame-decay restart.** The edge's in-frame decay restarts every 20 ms and follows the modes' T60 (TUNING.md, "20 ms frame-decay restart"). With the highs dried for this preset (ring times × 0.5, × 0.6 above 6 kHz, then × 0.75), its high modes fall far within each frame and jump back at every restart: a 50 Hz pulsing in the edge's 5–10 kHz tail, about 25 dB under its 2–5 kHz tail, heard as a faint static (the owner, 2026-12-22). Measured on EDGE at 0.8, 1–4 s after the hit, the 5–10 kHz envelope's roughness (its spread about a 0.2 s average) is 4.3 with the restart and 0.4 without (RAVEN 0.5), its 50 Hz line 8 dB lower; the edge's level changes by 0.4 dB or less. NOVA's restart is off for the same cause (its fast-decaying modes clicked at every frame, "NOVA RIDE edge v2"). With it off, the engine fault found with the first build (restarts moving after an off-grid strike) cannot reach this preset either.
- **The compiled-in bake** is the full bake with geometry 20 in and its own skip thresholds and loudness tables (`docs/BUILDS.md`, "20" HEAVY EARTH RIDE"). No chain reference (`tools/set_chain_ref.py` covers the six original rides and crashes).

### Tried and not taken (the session's rounds, 2026-12-22)

- **A semitone lower through PITCH** (the tuning block's `pitch_semitones` −1, which needed an engine change letting any bake carry PITCH): the first build of this pull request. The owner played it and asked for the pitch lowered by voicing instead; round 10's B1 is about as low (late centroid at 0.8: bow 648 Hz, bell 448 Hz, against 670 and 521 at −1 semitone).
- **Killing single high tones on the bell** (3639 Hz, then the 4.3 kHz group, at −1 semitone) did not stop the lingering highs (the owner: "Still there in all"): they came from the bell's ring boost reaching above 2 kHz and the dominant modes ringing long while their neighbours were dried. The 40-mode boost below 2 kHz and the highs cap (Q1) fixed it; the 3639 Hz mode stays silent on the bell.
- **A steeper edge level curve by velocity** (H2, `level_vel_gain_power` 1.7): not taken. The edge's per-row levels cannot be set in its velocity weights: the engine normalises each row to its peak (`npzCouplingOf`).
- **Round 10's other versions:** the bow and bell lowered more (B2, B3) and the edge at other shifts and tilts (E1, E3).

### The raw finish (the drawing)

A raw, unlathed, unhammered B20 cymbal, buried for its patina; approved first as mockup C3, then redrawn the same day (mockups R9, A, U2, V3: "fewer rings and all evenly spaced except for the bell", "represent it as a thicker cymbal", "a bit steeper more umbrella shaped", "Less green more brown"). `CymbalShape::raw` (`CymbalShapes.h`), off on every other shape; on, `Geometry::buildMesh` (`CymbalModel.cpp`) draws:

- **Patina patches:** a value noise over the plate (two octaves, a fixed hash, so the drawing never changes); where it is above 0.66 a segment takes the shape's copper colour, a darker oxide green #4C6A52, at 0.85 + 1.0 × (n − 0.66).
- **The bow between them:** light brown, the tint metal at 1.2 × (0.85 + 0.3 n) (`RawFinish::tan`), but where a second noise is above 0.36 (`RawFinish::roseFrom`) the plain rose bronze, the original browns.
- **Mottling:** each vertex's light factor clamp(1 + 0.3 (2n − 1), 0.85, 1.9), outside the bell (`RawFinish::mottleFloor`: the dark areas lifted).
- **The bell worn bright:** gold at 1.2 × (0.55 + 0.45 w), fading over 0.04 R past the bell's edge.

And three shape settings, unused by every other shape (their defaults keep every other drawing bit for bit, `wire.sh`):

- **`bowRings` 9:** the bow's rings evenly spaced from the bell to the rim, nine of them (the standard layout: linspace to 0.92, then 0.94, 0.96, 0.98, 1.0).
- **`edgeWall` 0.01:** the edge's thickness, a second rim 0.01 R below the rim (the last ring, `Geometry::wallRing`), 2 units wide as the rim, joined to it on every second sample; its slopes (its light) the rim's.
- **`sectionThickness` 1.2:** the cross-section under the Blend Position controls 1.2 times as thick (`KnobRow`).

The profile is a heavy one, umbrella-shaped (bell profile 1 raised 0.3" with the bow at the bell, U2: 0 1.60 … 3.2 0.87, 5.0 0.79, 7.0 0.60, 8.8 0.32, 10 0), a 0.28 R bell, no hammering, no bell line. The branch's snapshot matches mockup V3 in the cross-section and the name and spec line pixel for pixel, and in the cymbal but for the rim and wall's light (the mockup's scratch wall gave the rim a wrong slope).

### Checks (2026-12-22; on the Linux build machine, in memory)

1. **The full bake is the sound the owner chose:** played by the branch's engine (no JUCE build), against the project session's round 10 renders: BOW, BELL and both shoulder copies 150–160 dB under the signal (the 9-digit rounding). The EDGE with the restart on was 57–59 dB under E2's render, which was made with the first build's bow (the bow's re-weighting reaches the edge's ring); with it off, it is the edge ladder the owner chose it from (`Heavy_Earth_Edge_Static.zip`, B), 132 dB or more under.
2. **Edge ring kept** (`tools/cymbalis_edgering`): every preset passes. (The engine fault found with the first build, an edge's frame-decay restarts moving after an off-grid strike, is still there; it is the to-do's, not this preset's.)
3. **Every other preset as on `d89deaa`:** the instrument test; `CymbalPageTest`; `tools/cymbalis_identity/wire.sh` every shape's colours bit for bit, the new shape's rose ends #704A3A / #DEB096 and copper #686246.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, 48 kHz, on the x86 Linux build machine (single runs, same session), % of one core:

| Preset | Plain | EDGE SWELL (BLEND POSITION 2 at 1) |
|---|---|---|
| 22" RAVEN MEDIUM-THIN RIDE | 4.90 % | |
| 20" HEAVY EARTH RIDE | 4.38 % | 4.56 % |

The same bank; more modes stay above their skip thresholds (the sharper weights). The 3× rule is CI's to judge: its CPU benchmark step runs it at 44.1, 48 and 96 kHz, plain and with EDGE SWELL.

### Anything in the data that looks wrong

Reported, not changed:

- **The name.** "Earth Ride" is the model name in the owner's reference photos. The owner chose the name; it stays as given, and is flagged here only because the repo keeps maker names out.
- **The base bake's `preset` and `sources`** name RAVEN's preset file and data (`presets/raven/`), since its bank is RAVEN's; its geometry (22 in), skip thresholds and loudness tables are RAVEN's until the compiled-in bake replaces them.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 20" HEAVY EARTH RIDE, `heavy_earth_ride`, a RIDE (`CymbalCategory::ride`), one engine copy. Modalis's category table needs a line for it (its copy of the category list).
- **Preset indices:** `kNumPresets` 18 → 19, the new preset fourth (index 3), with the other 20" rides: every preset from 22" SWISH on moves one place (3 → 4 … 17 → 18). Saved state names presets by id (Cymbalis's session and Modalis's kit cymbals), and Modalis's category table and kit defaults look them up by id; but Modalis's `tools/modalis_hosttest/main.cpp` sets kit cymbals by number (`setKitCymbalPreset (7, 7)`, 18" MEDIUM-THIN CRASH, and `(kStine, 4)`, 22" RAVEN), which become 8 and 5: look them up by id at the pin move.
- **Bakes:** one full bake, 363,393 bytes packed (926,224 bytes of JSON).
- **UI:** the shared shapes gain `CymbalShape::raw` (off by default), `bowRings`, `edgeWall` and `sectionThickness` (defaults: none), and `kHeavyEarthRideShape`; `Geometry::buildMesh` draws them only where set (and `Geometry::wallRing` is −1 elsewhere), every other shape as before. The KIT page renderer draws it through the same shape; a renderer that walks the rings itself should treat the wall ring (the last, where `wallRing` ≥ 0) as the rim's.
- **Nothing else:** no engine change, no parameters, no saved-state format change, no dhpool change.

## 14" THIN DARK HI HATS

Added 2026-12-25. One preset of one bake: **14" THIN DARK HI HATS** (id `thin_dark_hihats_14`), a pair of 14" thin dark hats made from the owner's WAV recordings of them, a full hi-hat bake of its own (not a delta), from `presets/thin_dark_hihats_14/` by the hi-hat bake (`tools/bake_hihat.py --preset-dir presets/thin_dark_hihats_14`; `docs/BUILDS.md`, "14" THIN DARK HI HATS"). The owner chose the sound by ear from the project session's velocity ladders (rounds 1–3), the drawing from its mockup page and the name (2026-12-25).

**No engine change.** The hats play through the hi-hat strike model as 14" HI HATS do ("Hi-hat" above): one engine copy, the same ten knots (closed tip v1–v3, closed edge v1–v3, open edge 0.25–1.0), FOOT and SPLASH rules, pedal, choke and Blend Position controls (decision 44), on a bank of 2042 modes. What changed besides the data: `tools/bake_hihat.py` takes `--preset-dir` (its default, `presets/hihat`, bakes 14" HI HATS as before, but for its `python` block and its first note's wording, "the owner"); the `SlotTable.h` entry, right after 15" RAVEN HIHATS, so that every preset after it moves one place down (ids, bakes and sessions unchanged); its category (HI HAT); a note set of its own (set 3; `kNumNoteSets` 4); the packed list (`CMakeLists.txt`); its drawing (`kThinDarkHiHatTopShape`, `docs/UI_SPEC.md` section 11); the checks (instrument test, wire identity, hit timing, the mouse test's preset steps, the CPU benchmark).

### Rows and notes

14" HI HATS' rows exactly, in their slots: the same entries, stick choices, default notes (BELL 53, BOW 42, EDGE 46, BELL2 and BOW2 none), pedal and Blend Position controls. Its notes are its own (note set 3), saved as `note_thin_dark_hihats_14_BELL`, `_BOW` and `_EDGE`; its stick choices as `stick_thin_dark_hihats_14_<row>`. No CHOKE row (a hi-hat: the pedal chokes it). No sizzle chain, no jingles, no spec line (the owner has given none).

### The data (`docs/BASELINE_MANIFEST.md`, "14" THIN DARK HI HATS")

- **From recordings, as SPEAR data.** The recordings (one hit each: Bow 1–3, Edge Shoulder 4–9 closed, 10 half open, 11 fully open, Bell Open, Bell Shoulder, Foot) were analysed as the chime stacks' were: an STFT written as SPEAR's par-text-frame-format, then made into the hi-hat format as 14" HI HATS' SPEAR captures were. Neither the recordings nor the partial files are in this repo.
- **The modes:** 2042, the partial frequencies of all fourteen recordings merged within 0.1 %, the strongest per band (up to 24 below 449 Hz, up to 150 above). Three times 14" HI HATS' 683: at that density the first round sounded thin, synthesized and phasey on open hats (the owner), with about 40 modes per third octave where the recordings are close to continuous.
- **The knots:** closed tip from Bow 1–3, closed edge from Edge Shoulder 4, 5 and 8, open edge 0.5 and 1.0 from Edge Shoulder 10 and 11 with their ring after the first 30 ms 0.8× as long (the owner: 15–20 % too long), 0.25 and 0.75 halfway in log amplitude between their neighbours.
- **The bell from the recordings,** not inferred: per-mode gains on the TIP strike (the format of 14" HI HATS' `hihat_bell.json`), the closed rows from Bell Shoulder and the open rows from Bell Open, at the recordings' bell-vs-tip level (−0.49 dB).
- **The foot splash:** a placeholder, the fully open edge knot at three velocities (no splash recording). FOOT plays the closed edge knots' rise, as on 14" HI HATS.

### Levels (`docs/BUILDS.md`, "14" THIN DARK HI HATS")

Measured as 14" HI HATS': EDGE matched to NOVA's BOW, capped at the 0.25365 peak (−2.42 dB, 14.13 dB under BOW), TIP, FOOT, SPLASH and BOW_SHOULDER at EDGE's trim (so they keep the recordings' levels against EDGE: TIP 14.4 dB under it); BELL and BELL_SHOULDER at TIP's level plus the bell's (−0.49 dB): −2.94 dB. Tuning block as 14" HI HATS' (output gain −11 dB, HIT VARIATION on, the hi-hat values).

### Checks (2026-12-25; the Linux build machine, in memory)

1. **The bake tool:** `tools/bake_hihat.py` without `--preset-dir` gives 14" HI HATS' bake as `main`'s tool does, every key but `python` and the first note's wording.
2. **The data is what the owner heard:** the five data files byte for byte those of the scratch build the round 3 renders were made from (D2, ring 0.8).
3. **Against the recordings** (velocity 1.0, the round 1 analysis; the band shape after removing the overall level): tip and edge, closed and open, 0.9–2.0 dB rms over 0.05–1 s; the bell's spectrum from its first 300 ms but its decay the tip path's (`docs/BASELINE_MANIFEST.md`).
4. **Every other preset as on `main` (`8fbd471`):** the instrument test (every check passed); `CymbalisSnapshot` every page pixel for pixel as `main`'s, the new page pixel for pixel the approved mockup; `tools/cymbalis_identity/wire.sh` every shape's colours bit for bit; `CymbalPageTest` passed; the pack round trip (3,642,534 bytes of JSON, 1,049,204 packed).

### Cost (`cymbalis_bench --bake`, every slot playing)

30 s, 256-sample blocks, on the x86 Linux build machine (single runs), % of one core:

| Preset | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 14" HI HATS | 3.40 % | 3.93 % | 7.18 % |
| 14" THIN DARK HI HATS | 10.43 % | 11.32 % | 19.84 % |

About three times 14" HI HATS' (three times the modes): 9.6× real time at 44.1 kHz, 5.0× at 96 kHz. The 3× rule is CI's to judge: its CPU benchmark step runs the new hats at 44.1, 48 and 96 kHz.

### Anything that looks wrong

Reported, not changed:

- **Quieter than 14" HI HATS** at the same settings: the EDGE cap holds it 4.3 dB lower against BOW (14.13 dB under, against 9.88), as its peaks stand higher above its level; TIP is 6.2 dB under 14" HI HATS' TIP. The owner judges the level by ear; VOLUME or OUTPUT GAIN (TUNING) raise it.
- **The bell keeps the tip's timing** (the hi-hat bell is gains on the TIP strike): the open bell's highs ring longer than in Bell Open. Its own timing would need bell knots in the engine.
- **The foot splash is a placeholder** (the fully open edge); there is no splash recording.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 14" THIN DARK HI HATS, `thin_dark_hihats_14`, a HI HAT (`CymbalCategory::hiHat`), one engine copy with its pedal, as 14" HI HATS. Modalis's own category table (its copy of the list) needs a line for it.
- **Preset indices:** `kNumPresets` 19 → 20, the new hats at index 11, right after 15" RAVEN HIHATS: every preset from 20" 13" 9" PRIMAL STACK on moves one index down (11 → 12 … 18 → 19). Ids, bakes and saved sessions are unchanged; anything of Modalis's that holds a preset index as a number must look it up by id (its hosttest's preset numbers among them).
- **Note sets:** `kNumNoteSets` 3 → 4; the new hats play set 3.
- **Bakes:** one full bake, 1,186,703 bytes packed (4,365,406 bytes of JSON; 1,049,204 and 3,642,534 before its raw envelopes went in for 15" RAVEN HIHATS' rule): the plugin grows by about 1.2 MB, less the 1.34 MB 15" RAVEN HIHATS no longer carries.
- **UI:** the shared shapes gain `kThinDarkHiHatTopShape` and `kThinDarkHiHatBottomShape` (14" HI HATS' shape in 18" CHINA LOW's finish), drawn by the cymbal page and needed by the KIT page renderer too.
- **CPU:** about three times 14" HI HATS' per voice (2042 modes).
- **Nothing else:** no engine change, no parameters, no saved-state format change, no dhpool change; every other cymbal plays bit for bit.

## 15" RAVEN HIHATS from 14" THIN DARK HI HATS

2026-12-25. 15" RAVEN HIHATS (`raven_hihats_15`) re-made from 14" THIN DARK HI HATS' data in place of 14" HI HATS' sound and the hats rule ("15" RAVEN HIHATS" above). The owner asked for more clang, a low bell character, and a thicker, less dense top than the 14" hats derivative had, chose SMV in the project session's round 2 ("fairly close"), sent a reference recording of the hats he is after, and had round 3's R3E put into the plugin to try. Its id, rows, notes, pedal, Blend Position controls, drawing and spec line are as they were; sessions are unchanged.

**No engine change.** The 15" hats are a part delta of 14" THIN DARK HI HATS' bake with a new rule, `hats-voice`, derived from it when the plugin loads (`docs/BUILDS.md`, "Part deltas" and "15" RAVEN HIHATS since 2026-12-25"), with a tuning of their own (the owner: "Lets make Raven a true derivative, with independent tuning"). For the first hour of 2026-12-25 they were a full hi-hat bake made once from a hi-hat folder derived in the project session; the folder is removed, and the delta plays as that bake did (below). The engine is unchanged: the rule is in the delta loader (`plugin/dsp/PartDelta.cpp`, `deriveHatsVoice`) and its mirror in `tools/make_part_delta.py` (`derive_hats_voice`, plain Python but for numpy's random draws).

### The derivation (the hats-voice rule; `presets/raven_hihats_15/dark/raven_hihats_15_voice.json`)

From 14" THIN DARK HI HATS' bake, every knot's raw envelope in it (`tools/bake_hihat.py --raw-all`, since 2026-12-25: until then the bake carried the closed EDGE knots' only, which FOOT plays; the engine plays no other knot's, so the dark hats sound as they did), in this order:

1. **Fewer overtones** (round 1, V2). Above 2.8 kHz each band keeps its strongest 35 % of modes, by mean weight over the knots. Every weight is squared and renormalised per band, so a few modes stand out.
2. **Thicker.** The band envelopes get +4.5 dB over 280 Hz – 1.1 kHz, and fall from 0 at 2.8 kHz to −3.6 dB at 4.5 kHz and −6 dB from 11 kHz.
3. **Clang.** The open knots' and the splash's 700 Hz – 3 kHz bands ring 1.4× as long after the first 30 ms.
4. **A lower bell.** Each gain row is tilted by (f / 1 kHz)^−0.7, row energy kept, then +4.5 dB.
5. **15" size** (round 2, S). Every mode × 0.871, (14/15)²: a 15" plate of the same thickness, about −2.4 semitones. The band envelopes move down with the modes, each mode goes to its new band, and the weights are renormalised.
6. **Heavier** (round 2, M). After the first 30 ms the band envelopes play 1.35× as long on the open knots and the splash, 1.2× on the closed.
7. **Toward the reference** (round 3). These band gains go on every knot's envelopes: three quarters of the measured difference against the reference's single hits, smoothed over three bands, the lowest two bands left as they were. Steps 1–6 had left 280–450 Hz and about 900 Hz too strong, 180–280 Hz and the top above 4.5 kHz too weak.
8. **The bake again,** as `tools/bake_hihat.py` bakes a hi-hat folder (`docs/hihat_reference.py`): each knot's stick envelope from its raw one, its levels, the rate knots' band rates, each mode's ring time from its band's fully open rate, FREE RING's envelope and weights, the pick vectors and LFO tables drawn again for the 1471 modes from the dark hats' own random streams.
9. **A softer stick** (round 3, R3E). Every stick click 6 dB softer: a tuning value, in the preset's own tuning block, not the rule.

1471 modes, 15". Steps 1–7's values are the rule data's (`keep_from_hz` 2800, `keep_fraction` 0.35, `weight_exponent` 2, `voice_gains_db`, `open_stretch`, `bell_tilt` −0.7, `bell_gain_db` 4.5, `freq_scale` 0.871, `ring_open` 1.35, `ring_closed` 1.2, `keep_frames` 3 (30 ms), `final_gains_db`); the steps themselves, in the delta's `derive.description`.

### What the live derivative changes

- **A change to 14" THIN DARK HI HATS:** a re-tune of the dark hats never reaches the 15" (the delta carries its own tuning block and every entry's values); a re-bake or refit of the dark hats stops the build at the 15" hats' lock, which names them: rebuild them on purpose (`docs/BUILDS.md`).
- **Tuning:** the 15" hats tune on their own, from the Tuning window or a tuning file, and `tools/apply_tuning.py` writes their delta.
- **Load:** the delta is resolved when the preset library loads, about 0.1 s on the Linux build machine; the plugin carries 3,896 bytes for the 15" hats in place of 1,343,946, and the dark hats' packed bake grows by 137,499 bytes with their raw envelopes (1,049,204 → 1,186,703).
- **The same sound:** the resolved bake is the full bake the hour before's to within 64 units in the last place in every array the engine plays (the ring times, weights, envelopes and bell gains from the same steps in another order of rounding), with the same tuning, trims, skip thresholds and loudness tables; on the Linux build machine the plugin's resolve gives the locked full bake bit for bit.

### Against the reference (an MP3 of the hats in a mix and on their own; not in this repo)

- **Band balance:** 4.5–7 dB rms against its single hits, 6–10 before step 7.
- **Decay at −10 / −20 / −30 / −40 dB:**

  | Hit | Plugin | Reference |
  |---|---|---|
  | Closed tip | 0.03 / 0.07 / 0.13 / 0.21 s | 0.04 / 0.07 / 0.13 / 0.20 s |
  | Open edge | 0.04 / 0.40 / 1.00 / 2.5 s | 0.10 / 0.36 / 0.92 / 1.9 s |

- **Without step 8** the hits' first 20 ms dropped 10 dB at once (the click). More early body by stretching each band's first 0.2 s rang too long, and was not taken.

### Levels

- **Tuning block:** 14" HI HATS' (output gain −11 dB, TIP OPEN TICK 4 dB, no ATTACK GAIN), with the stick clicks of step 9. This is the sound of R3E: rendered with the full bake of the hour before, its trims set to the scratch build's, a closed and an open pattern were identical sample for sample.
- **Trims:** as 14" HI HATS'. BELL sits at −1.22 dB against TIP, where R3E played it (the bell's rows were tilted and raised in the data, so the 14" dark hats' bell level would not carry over). The values: TIP, EDGE, FOOT, SPLASH and BOW_SHOULDER +3.63 dB (EDGE capped, 10.7 dB under BOW), BELL and BELL_SHOULDER +2.87 dB. Skip thresholds: TIP and BOW_SHOULDER 2.98e-09, EDGE 1.128e-08, FOOT 4.38e-09, SPLASH 4.489e-09, BELL and BELL_SHOULDER 3.307e-09.

### Checks (2026-12-25; the Linux build machine, in memory)

1. **The rule is what the owner heard:** `tools/make_part_delta.py`'s rule on the dark hats gives the full bake of the hour before (its knot files byte for byte those of the scratch build of R3E) to within 64 units in the last place in every array, every other value the same; that bake played sample for sample as R3E (above).
2. **The plugin's rule is the tool's:** the instrument test resolves the delta against the dark hats' bake and compares it with the locked full bake: bit for bit on the Linux build machine (4096 units in the last place allowed, for other maths libraries).
3. **The instrument test:** every check passed. The 15" hats' checks cover the delta (its rule, base and lock), its resolve, the library's load (1471 modes, 15"), the tuning of its own (the dark hats' never moves with it, nor it with theirs), a re-tune of the dark hats leaving it as it was, a re-bake of them refused, and the rule refusing a base without the raw envelopes, a base with a shared array it would not make and rule data it does not know. The hats rule's checks run on the kept delta (`presets/raven_hihats_15/delta/`), as before.
4. **Tuning:** `tools/apply_tuning.py` with a tuning file for the 15" hats writes their delta, its rule and lock as they were, and leaves the dark hats' bake byte for byte.
5. **Every other preset** plays as on `main`; 14" THIN DARK HI HATS as before (only its unplayed raw envelopes added).

### Cost (`cymbalis_bench --bake`, every slot playing, 30 s, 256-sample blocks, the x86 Linux build machine)

| Preset | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 15" RAVEN HIHATS (the full bake of the hour before) | 8.26 % | 8.12 % | 15.60 % |
| 15" RAVEN HIHATS (the delta, resolved: the same bake) | 7.55 % | 6.96 % | 12.72 % |

That is about 12× real time at 44.1 kHz and 6× at 96 kHz (the two runs differ by the build machine's load, not the bake); the delta of 14" HI HATS was about 3–8 %.

### Anything that looks wrong

Reported, not changed:

- **The reference's file name** names a pair of 14" hats (1073 g and 1076 g). The preset is 15", and its spec line gives 1198 g and 1264 g (the owner's, 2026-12-19). The owner may want the size or the spec line looked at.
- **The bell** keeps the tip path's timing, as 14" THIN DARK HI HATS' does.

### Merge impact (Modalis)

- **15" RAVEN HIHATS' bake is a part delta of 14" THIN DARK HI HATS' now** (3,896 bytes packed, a new rule, `hats-voice`): Modalis's packed-bake lookup must answer for `thin_dark_hihats_14.bake.pack` whenever its kit has the 15" hats, and its copy of the delta loader comes with the Cymbalis engine at the pin move. It no longer needs 14" HI HATS' packed bake.
- **14" THIN DARK HI HATS' packed bake** is 137,499 bytes larger (its raw envelopes).
- **About twice its former CPU** per voice (1471 modes against 683).
- **Same id, rows, notes and drawing.** No engine, parameter or saved-state change.

## 14" MEDIUM-THIN HI HATS

Added 2026-12-29. One preset of one bake: **14" MEDIUM-THIN HI HATS** (id `medium_thin_hihats_14`), a pair of 14" medium-thin hats (938 g top, 1220 g bottom, lathed top and bottom) made from the owner's multisampled recordings of them: closed, Open 1–5 and fully open, tip and shoulder, seven velocities each; foot and foot splash, seven velocities each. A full hi-hat bake of its own (not a delta), `resources/presets/medium_thin_hihats_14.bake.json`, made in the project session (`docs/BUILDS.md`, "14" MEDIUM-THIN HI HATS"; `docs/BASELINE_MANIFEST.md`, "14" MEDIUM-THIN HI HATS"). The owner chose the sound by ear from the project session's velocity ladders (rounds 1–3, the compact bake, the bell's A3), the drawing from its mockups (the P1 cross-section, the even lathing) and the name and spec line (2026-12-29). It works as the other hi-hats do; what the recordings add is a far more complete sample base for the open settings, for the tip and the shoulder.

### The engine

The other hats play bit for bit as before (14" HI HATS, 15" RAVEN HIHATS, 14" THIN DARK HI HATS and PRIMAL STACK's hats: `tools/cymbalis_identity`, below): each addition is taken only when a bake has the data for it.

1. **Open TIP knots.** A bake may hold TIP knots at the open EDGE knots' openings (`HiHatData::grid[0]`, at `gridOpenness[0]`, which must be the EDGE's). A TIP strike at an opening then plays the tip's own open knots, not the EDGE's with the tip's offset. With BLEND POSITION 2, a TIP strike mixes the open TIP and EDGE knots (shares 1 − k and k) as it mixes the closed ones; on a bake without open TIP knots it moves the tip's offset from the EDGE's knots by 1 − k, as before.
2. **Several velocities per opening.** Each opening may hold knots at several velocities (`grid[a][i]`, by velocity ascending). A strike blends the two around its velocity in log; outside their range the nearest is moved from its velocity to the strike's by the closed level law (the TIP's for the tip's own knots, else the EDGE's). `HiHatData::open` keeps each opening's loudest EDGE knot, for what reads it as before (the pedal's rates, FREE RING).
3. **FOOT knots of its own** (articulation 3, `foot`): FOOT plays its own knots at the closed velocities (0.3, 0.6, 1.0; all three or none) when the bake has them, else the closed EDGE's rise, as before.
4. **A tail per knot** (`tail_rate`, optional): each band's decay rate past the knot's last frame, so a stored envelope can stop once the band is a steady decay. Blended with a longer knot, a shorter one goes on at its tail (until now: zero past its end). A strike whose knots all have tails rings on past its envelope at their blend of the tails (`comp.hhTail`, RING FLOOR applied as to the openness's rate); else at its openness's rate, as before. The openness's rate (`hhRate0`) stays the reference for what the pedal does to a ringing strike.
5. **The longest ring per bake** (`hihat.max_ring_s`, 8 to 30 s, 8 when absent): an open strike fades out over the end fade before it (until now 8 s for every bake, `kHiHatMaxRingS`). The new hats' is 20 s: fully open they ring past 8 s.

The loader checks each: open TIP knots at the EDGE's openings only, FOOT knots all three or none, a `tail_rate` of the bands' length, `max_ring_s` within 8–30 s.

### Rows and notes

14" HI HATS' rows exactly, in their slots: the same entries, stick choices, default notes (BELL 53, BOW 42, EDGE 46, BELL2 and BOW2 none), pedal and Blend Position controls. Its notes are its own (note set 4), saved as `note_medium_thin_hihats_14_<row>`; its stick choices as `stick_medium_thin_hihats_14_<row>`. No CHOKE row (the pedal chokes it). Last in the list (index 20), so no other preset moves. Its spec line: B20, 938 g top / 1220 g bottom, LATHED TOP / LATHED BOTTOM (`CymbalSpec.h`).

### The data

- **From recordings, as SPEAR-format partials** (the analysis of 14" THIN DARK HI HATS', `docs/BASELINE_MANIFEST.md`). Neither the recordings nor the partial files are in this repo.
- **The modes:** 1946 in one bank, as every cymbal's: the partials of the 48 hits used, merged within 0.1 %, up to 24 per band in bands 0–6 and up to 150 above.
- **The knots (48):** closed TIP and EDGE at 0.3, 0.6 and 1.0 (layers 2, 4 and 7 of the seven); open TIP and EDGE at six openings (Open 1–5 at 0.17, 0.33, 0.5, 0.67 and 0.83, evenly spaced; fully open at 1.0), three velocities each; FOOT and SPLASH, three velocities each, from their own recordings. The open ring as recorded.
- **The level law:** a band silent in a knot's first 100 ms (the closed shoulder at 0.3, 112–141 Hz) takes its velocity neighbours' level, for the level law only: without it the 0.45 splash played a low "drum" (the owner).
- **Compact:** envelopes stored to 1.5 s (closed, FOOT), 2.5 s (Open 1–5) and 3.5 s (fully open, SPLASH), each band on along its tail after (a log-linear fit from 0.3 s before the cut to 4 s); every stored value rounded to a 12-bit mantissa (at most 0.001 dB), so the packed bake is 0.90 MB, against 14" HI HATS' 0.91 MB. Against the full envelopes: 0 dB over the first 2 s, 0.6–2.2 dB on the edge's ring at 2–4 s.
- **The bell, inferred** (no bell recordings): the closed rows as 14" HI HATS' inferred bell (version C) on these hats' closed TIP knots; each open row the closed bell's tone over a bed of the open TIP itself, gain² = (1 − bed) × bell² + bed by energy, the bed rising from 0.20 at Open 1 to 0.40 fully open (the owner: the more closed, the more bell; the more open, the more bow under it; A3 after "a little too exposed").

### Levels (`docs/BUILDS.md`, "14" MEDIUM-THIN HI HATS")

As 14" HI HATS': EDGE matched to NOVA's BOW, capped at the 0.25365 peak; TIP and BOW_SHOULDER at EDGE's trim, FOOT 5 dB and SPLASH 3 dB over it (as the recordings set them against the edge); BELL and BELL_SHOULDER 4.72 dB over TIP (closed, 1.0, the first 500 ms). Tuning block as the other hats' (OUTPUT GAIN −11 dB, HIT VARIATION on, the hi-hat values, FOOT RE-ARM 30 %), its splash since 2026-12-29 SPLASH WINDOW 80 ms and SPLASH REOPEN 30 % ("The splash" below).

### Checks (2026-12-29; the Linux build machine, in memory)

1. **Every other preset as on `main` (`61141aa`):** `tools/cymbalis_identity/run.sh` every preset bit for bit at 44.1 and 96 kHz, blocks of 128 and 64; `CymbalisSnapshot` every other page pixel for pixel as the mockup build's (14" THIN DARK HI HATS' page there drew the trial shape), and `tools/cymbalis_identity/wire.sh` every other shape's colours bit for bit, 14" THIN DARK HI HATS' included.
2. **The new page** pixel for pixel the approved mockup (P1).
3. **The instrument test:** its rows, notes and bake (48 knots: 18 open TIP, 18 open EDGE, 3 FOOT, 3 SPLASH; a tail on every knot; `max_ring_s` 20); fully open, a TIP hit still rings at 9–10 s (−71 dB re its peak) where 14" HI HATS' has ended at 8 s; the pedal closing fires FOOT and it sounds.
4. **The pack round trip and the unpack check** (900,927 bytes packed, from 8,003,455 bytes of JSON); `CymbalPageTest` passed; `cymbalis_edgering` passed (no edge data: skipped).

### Cost (`cymbalis_bench --bake`, every slot playing)

20 s, 256-sample blocks, on the x86 Linux build machine (single runs), % of one core:

| Preset | 48 kHz | 96 kHz |
|---|---|---|
| 14" HI HATS | 6.20 % | 9.87 % |
| 14" THIN DARK HI HATS | 19.20 % | 34.80 % |
| 14" MEDIUM-THIN HI HATS | 19.47 % | 31.78 % |

As the dark hats' (1946 modes against 2042): 5.1× real time at 48 kHz, 3.1× at 96 kHz. CI's CPU benchmark step runs it at 44.1, 48 and 96 kHz.

### The splash (2026-12-29)

- **Double attack on a soft splash** (the owner, on the pedal ladder: the first, softest splash had a double attack the others don't): FOOT fired before the hats shut on a slow close and the splash stepped in mid-envelope 36 ms after it. Live-engine decisions 48 and 49: the splash swells in, and FOOT is struck when the hats shut. The stored splash hits themselves are clean: struck directly, with no FOOT, every velocity has one attack (the owner: "Its clean here").
- **Easier to trigger** (the owner: "hard to trigger"): SPLASH WINDOW 50 → 80 ms, SPLASH REOPEN 50 → 30 % in its tuning block (`tools/apply_tuning.py`; `docs/BUILDS.md`). Reopening to 40 % within about 35 ms, or to 35–60 % starting 30 ms late, now fires a splash; before, none of them did. The loudest splash peaks about 0.6 dB lower (it fires a few ms earlier in the reopen). The other hats keep 50 ms and 50 %.

### Anything that looks wrong

Reported, not changed:

- **The bake's JSON is 8.0 MB in the repo** (14" HI HATS' 2.2 MB): the rounded values compress in the pack but not as text. Open (the to-do): integer envelopes would need a loader change.
- **The bell is inferred,** not recorded: it keeps the tip's timing, as every hi-hat bell does.
- **96 kHz is near the 3× line** (3.1×), as the dark hats are.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 14" MEDIUM-THIN HI HATS, `medium_thin_hihats_14`, a HI HAT (`CymbalCategory::hiHat`), one engine copy with its pedal, as the other hats. Modalis's own category table needs a line for it.
- **Preset indices:** `kNumPresets` 20 → 21, the new hats last (index 20). No preset moves.
- **Note sets:** `kNumNoteSets` 4 → 5; the new hats play set 4.
- **The engine** (`plugin/dsp`, built into Modalis's kit cymbals): the five additions above. Every existing bake plays bit for bit, Modalis's kit cymbals with them; `kHiHatMaxRingS` is gone (each bake's `maxRingS`), and `HiHatKnot` and `HiHatData` gain fields.
- **Bakes:** one full bake, 900,927 bytes packed: the plugin grows by about 0.9 MB.
- **UI:** the shared shapes gain `kMediumThinHiHatTopShape` and `kMediumThinHiHatBottomShape`, drawn by the cymbal page and needed by the KIT page renderer too.
- **Spec:** `kPresetSpecs` grows to 6.
- **CPU:** as 14" THIN DARK HI HATS' per voice.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change.

## 14" MEDIUM TURK HI HATS

Added 2026-12-30. One preset of one bake: **14" MEDIUM TURK HI HATS** (id `medium_turk_hihats_14`), a pair of 14" hats made from the owner's multisampled recordings of them: tip closed, shoulder closed, shoulder at Open 1–5 and fully open, and the foot splash, seven velocities each, and one foot hit. A full hi-hat bake of its own (not a delta), `resources/presets/medium_turk_hihats_14.bake.json`, made in the project session (`docs/BUILDS.md`, "14" MEDIUM TURK HI HATS"; `docs/BASELINE_MANIFEST.md`, "14" MEDIUM TURK HI HATS"). The owner chose the sound by ear from the project session's velocity ladders (the build from these recordings, option A, over a derivative of 14" MEDIUM-THIN HI HATS voiced toward them; the fully open ring as one cymbal; bell b4), its UI (14" HI HATS', "Use the UI for 14" Hats (original)") and its name (2026-12-30); no spec line yet. No engine change: the engine of 14" MEDIUM-THIN HI HATS (above) plays it.

### Rows and notes

14" HI HATS' rows exactly, in their slots: the same entries, stick choices, default notes (BELL 53, BOW 42, EDGE 46, BELL2 and BOW2 none), pedal, Blend Position controls and wireframe (`kHiHatTopShape`). Its notes are its own (note set 5), saved as `note_medium_turk_hihats_14_<row>`; its stick choices as `stick_medium_turk_hihats_14_<row>`. No CHOKE row (the pedal chokes it). Last in the list (index 21), so no other preset moves. No spec line (none in `CymbalSpec.h`).

### The data

- **From recordings, as SPEAR-format partials** (the analysis of 14" THIN DARK HI HATS', `docs/BASELINE_MANIFEST.md`). Neither the recordings nor the partial files are in this repo.
- **What the recordings held:** their tip open files were copies of the shoulder open files, and their foot hits 1–6 copies of the splash hits 1–6 (an export mix-up), so neither was used: the open tip comes from the engine's rule, and FOOT from the one real foot hit.
- **The modes:** 1973 in one bank: the partials of the 22 hits used, merged within 0.1 %, up to 24 per band in bands 0–6 and up to 150 above.
- **The knots (30):** closed TIP and EDGE at 0.3, 0.6 and 1.0 (layers 2, 4 and 7 of the seven); open EDGE at six openings (Open 1–5 at 0.17, 0.33, 0.5, 0.67 and 0.83, evenly spaced; fully open at 1.0), three velocities each; no open TIP knots: a TIP strike at an opening plays the open EDGE knots with the tip's offset (TIP OPEN LEVEL 60 %, TIP OPEN TICK +4 dB, TIP MODES 0 dB, as 14" HI HATS'), which the owner preferred to open TIP knots derived from 14" MEDIUM-THIN HI HATS' tip/shoulder difference. FOOT from the foot hit at 1.0, its 0.3 and 0.6 knots moved from it by the closed EDGE's level law (−22.8 and −15.9 dB on average); SPLASH at 0.3, 0.6 and 1.0 from its own recordings.
- **The fully open ring as one cymbal** (the owner: no slosh in the fully open strike, as 14" MEDIUM-THIN HI HATS'): in the three fully open EDGE knots, each cluster of strong modes (within 12 dB of their band's loudest) closer than 25 Hz below 2 kHz keeps its strongest, which takes the others' energy (79–119 modes merged per knot), and their band envelopes past 0.3 s a smooth decay. The open ring's wobble went from 1.37 dB to 0.71–1.02 dB (14" MEDIUM-THIN HI HATS' 0.89–1.04 dB).
- **Compact:** as 14" MEDIUM-THIN HI HATS': envelopes stored to 1.5 s (closed, FOOT), 2.5 s (Open 1–5) and 3.5 s (fully open, SPLASH), each band on along its tail after; values rounded to a 12-bit mantissa; packed 0.70 MB.
- **The bell, inferred** (no bell recordings): 14" HI HATS' inferred bell (version C) on the closed TIP knots with no low keep and no darkening (BELL_LOW_KEEP 1.0, BELL_CENTROID 1.0), the closed rows then 12 dB more under 800 Hz (the owner: the first bell "much too low pitched"); each open row the closed bell's tone over a bed of that opening's tip (the open EDGE knot the TIP path plays), as 14" MEDIUM-THIN HI HATS' A3 (0.20 at Open 1 to 0.40 fully open). The closed bell centres on 2.85 kHz, 1 % of its energy under 800 Hz.
- **Stick clicks** (the hats' rule: 3 dB under the cymbal's first 3 ms on a closed hit at 1.0): TIP 0.0323, EDGE 0.0599.
- **`max_ring_s`** 20, as 14" MEDIUM-THIN HI HATS'.

### Levels (`docs/BUILDS.md`, "14" MEDIUM TURK HI HATS")

As 14" MEDIUM-THIN HI HATS': EDGE matched to NOVA's BOW, capped at the 0.25365 peak (+13.93 dB, 8.30 dB under BOW); TIP and BOW_SHOULDER at EDGE's trim; FOOT 9.95 dB and SPLASH 2.02 dB over it (the recordings' levels against the closed shoulder, the first 0.5 s); BELL and BELL_SHOULDER 4.72 dB over TIP (closed, 1.0, the first 500 ms; +18.75 dB). Tuning block as the other hats' on `main` (OUTPUT GAIN −11 dB, HIT VARIATION on, the hi-hat values, SPLASH WINDOW 50 ms, SPLASH REOPEN 50 %, FOOT RE-ARM 30 %): the owner heard it with these.

### Checks (2026-12-30; the Linux build machine, in memory)

1. **Every other preset as on `main` (`af39e99`):** no engine or shape change, the new bake and slot table entry only, last in the list; `tools/cymbalis_identity/run.sh` every preset bit for bit at 44.1 and 96 kHz, blocks of 128 and 64.
2. **The instrument test:** its rows, notes (set 5), wireframe and bake (30 knots: 6 closed, 18 open EDGE, no open TIP, 3 FOOT, 3 SPLASH; a tail on every knot; `max_ring_s` 20); no spec line; fully open, a TIP hit still rings at 9–10 s (−91 dB re its peak) where 14" HI HATS' has ended at 8 s; the pedal closing fires FOOT and it sounds. 14" MEDIUM-THIN HI HATS' checks now find it the twenty-first preset.
3. **The pack round trip and the unpack check** (699,954 bytes packed, from 6,046,431 bytes of JSON).
4. **`CymbalPageTest`** passed.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (single runs), % of one core:

| Preset | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 14" MEDIUM-THIN HI HATS | 9.25 % | 9.51 % | 16.60 % |
| 14" MEDIUM TURK HI HATS | 9.42 % | 12.46 % | 19.62 % |

8.0× real time at 48 kHz, 5.1× at 96 kHz. CI's CPU benchmark step runs it at 44.1, 48 and 96 kHz.

### Anything that looks wrong

Reported, not changed:

- **The bake's JSON is 6.0 MB in the repo:** as 14" MEDIUM-THIN HI HATS' (the to-do).
- **The bell is inferred,** not recorded, as every hi-hat bell is.
- **The open tip is the engine's rule,** not recorded: the recordings' tip open files were copies of the shoulder's.
- **96 kHz's worst block** in one run (3.46 ms against a 2.67 ms block) is over the budget; the 99th percentile (1.03 ms) and the mean are far under it, as 14" MEDIUM-THIN HI HATS' (2.20 ms worst).

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 14" MEDIUM TURK HI HATS, `medium_turk_hihats_14`, a HI HAT (`CymbalCategory::hiHat`), one engine copy with its pedal, as the other hats. Modalis's `MODALIS_CYMBAL_PRESETS` (its root `CMakeLists.txt`) needs `medium_turk_hihats_14` (with `medium_thin_hihats_14`, if that pin move brings it too): its host test fails on a preset of `kPresets` it doesn't pack.
- **Preset indices:** `kNumPresets` 21 → 22, the new hats last (index 21). No preset moves.
- **Note sets:** `kNumNoteSets` 5 → 6; the new hats play set 5.
- **The engine:** unchanged.
- **Bakes:** one full bake, 699,954 bytes packed: the plugin grows by about 0.7 MB.
- **UI:** no new shape: it uses `kHiHatTopShape`, so the KIT page draws it as 14" HI HATS.
- **Spec:** none: `kPresetSpecs` unchanged.
- **CPU:** as 14" MEDIUM-THIN HI HATS' per voice, a little more at 48 and 96 kHz.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change.

## Hi-hats removed (2026-12-30)

14" HI HATS (`hihat`), 15" RAVEN HIHATS (`raven_hihats_15`) and 14" THIN DARK HI HATS (`thin_dark_hihats_14`) are removed from the plugin: the owner, 2026-12-30, "They should stay on their own branch for future use, but in the plugin only medium thin and medium turk hi hats", all three (20" 13" 9" PRIMAL STACK, whose hats part is a part of its own, stays as it is).

- **Kept:** the plugin as it was, the three included, is on the branch `archive/hihats-14-raven-thin-dark` (main at `bfc53f5`). Their data in `presets/` stays, locked (`docs/BASELINE_MANIFEST.md`, "Hi-hats removed from the plugin"); their bakes left `resources/presets/` (`git rm`; the archive branch has them, MD5s in the manifest). Their sections above stay as the record.
- **The list** (`shared/cymbal/SlotTable.h`): nineteen presets, in the same order without the three: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 20" HEAVY EARTH RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH, 20" 13" 9" PRIMAL STACK, 9" 6" CHIME STACK, 10" 7" CHIME STACK, 10" SPLASH, 8" SPLASH, 6" SPLASH, 18" CHINA LOW, 18" THIN DARK CRASH, 14" MEDIUM-THIN HI HATS, 14" MEDIUM TURK HI HATS (indices 0–18). CMake packs nineteen presets' bakes. The spec line has five entries (15" RAVEN HIHATS' gone, `shared/cymbal/CymbalSpec.h`).
- **Note sets:** three (`kNumNoteSets` 6 → 3): the shared set 0, 14" MEDIUM-THIN HI HATS set 1, 14" MEDIUM TURK HI HATS set 2; both hats keep their default notes (14" HI HATS' defaults, BOW 42, EDGE 46, BELL 53, …).
- **Saved sessions:** a session saved on one of the three opens on the first preset, its sticks and notes for it passed over and the shared notes kept, as for any preset the plugin no longer has (konstan, DARK CRASH 18"); its tuning for it is ignored. Not mapped to a hats preset in its place (`kFormerPresets` unchanged): no preset is in their place.
- **What stays in the code, unused by any packed preset:** the three wireframes (`CymbalShapes`; 14" HI HATS' `kHiHatTopShape` is 14" MEDIUM TURK HI HATS' drawing), their jingle specs (`shared/cymbal/Jingles.h`), the hats and hats-voice part-delta rules (`plugin/dsp/PartDelta.cpp`), whose checks the instrument test ran on 15" RAVEN HIHATS (removed with it), and `tools/bake_hihat.py`.
- **The engine:** unchanged; the identity check is bit-identical on every remaining preset against main.
- **Tools and tests:** the kit bench's and the processor identity tool's hi-hat is 14" MEDIUM-THIN HI HATS (it was 14" HI HATS); CI's four CPU loops (the plain bench, the chain with the switches off, hit variation, and the dense block times) run `medium_thin_hihats_14` in `hihat`'s place; its own bench line (now in the loop) and the two removed hats' are gone. The instrument test's hi-hat checks run on 14" MEDIUM-THIN HI HATS (the two hats' rows against each other; the swell, velocity range, VELOCITY MAP, jingle and choke checks), and the 15" RAVEN HIHATS checks are gone. The mouse test (`CymbalisUiTest`) picks every preset in the list by its id (wheel to the list's top or end, then its row), its hi-hat steps on 14" MEDIUM-THIN HI HATS; its `ravenhats` and `darkhats` steps are gone.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **Three presets fewer:** `hihat`, `raven_hihats_15` and `thin_dark_hihats_14` are gone from `kPresets`. Modalis's kit hi-hat (`plugin/KitCymbals.h`, `cymbal9`, `"hihat"`) must move to a remaining hats id (`medium_thin_hihats_14` or `medium_turk_hihats_14`; the owner's choice), its type table's `"hihat"` row goes, its `MODALIS_CYMBAL_PRESETS` drops the three, and its host test's `"hihat"` checks (notes, sticks, the busy kit) move with the kit hi-hat. A saved kit naming `hihat` opens as Modalis opens an id it does not know.
- **Preset indices:** `kNumPresets` 22 → 19; every preset after 18" MEDIUM-THIN CRASH moves: 20" 13" 9" PRIMAL STACK 12 → 9, the chime stacks 13, 14 → 10, 11, the splashes 15–17 → 12–14, 18" CHINA LOW 18 → 15, 18" THIN DARK CRASH 19 → 16, the two hats 20, 21 → 17, 18. Modalis's kit stores preset ids.
- **Note sets:** `kNumNoteSets` 6 → 3; the two hats play sets 1 and 2.
- **The engine:** unchanged. **Bakes:** three fewer, about 2.1 MB packed: the plugin shrinks by about that.
- **UI:** the three shapes stay defined; `kHiHatTopShape` is still drawn (14" MEDIUM TURK HI HATS).
- **Spec:** `kPresetSpecs` 6 → 5 entries.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change.


## 21" MEDIUM TURK RIDE

Added 2026-12-30. One preset of one bake: **21" MEDIUM TURK RIDE** (id `medium_turk_ride_21`), a 21" ride made from the owner's multisampled recordings of it: bell tip, bell shoulder, bow tip, bow shoulder and edge, seven velocities each. A full bake of its own (not a delta), `resources/presets/medium_turk_ride_21.bake.json`, made in the project session (`docs/BUILDS.md`, "21" MEDIUM TURK RIDE"; `docs/BASELINE_MANIFEST.md`, "21" MEDIUM TURK RIDE"). Its sound approved by the owner by ear from the project session's velocity ladders ("Sound is good as is"), its drawing from its mockups (`docs/UI_SPEC.md`, section 11).

### Rows and notes

The rides' five rows (22" RAVEN MEDIUM-THIN RIDE's and 20" HEAVY EARTH RIDE's): BELL and BOW on TIP, EDGE SHOULDER only, BELL2 and BOW2 on SHOULDER, RIM none; the cymbals' shared notes; stick choices its own (`stick_medium_turk_ride_21_<row>`). Fifth in the list (index 4), after the 20" rides: every preset from 22" SWISH on is one place further down. A sizzle chain (off by default) and the SIZZLE panel. Its spec line: B20, 2200 g, TURK TOP / LATHED BOTTOM.

### The data

- **From recordings, as SPEAR-format partials** (the analysis of 14" MEDIUM-THIN HI HATS'). Neither the recordings nor the partial files are in this repo. The export's edge file was a copy of its bow shoulder file; the owner sent the real edge.
- **The bank:** the preset builder on the bell tip, bow tip and edge takes, 900 modes, then the T60 refit (529 of 732 bow modes), as 18" THIN DARK CRASH's; `T60_UNCAPPED` at bake.
- **Every row on its own envelope data** (decision 25, the format of 20" MEDIUM NOVA RIDE's BOW2, played when the strike's edge fraction is 0.1 or less: BELL and BELL2 at position 1.0, BOW and BOW2 at 0.5). BELL, BOW, BELL_SHOULDER and BOW_SHOULDER from their own seven takes on the bank by the builder's edge method (velw from the takes' levels, the 22 bands' envelopes in 20 ms frames); EDGE as the builder made it. On the bank's own envelopes, BELL and BOW rang far too long (the bell 20 dB down at 1.96 s, the takes at 0.16–0.42 s), which the takes' own envelopes do not.
- **A level per velocity** on each row's data (`level_db_by_velocity`): each row's level (RMS, the first 500 ms) at v lies 20 log10 v under its level at 1.0 (corrections up to ±7 dB). No velocity curve on any row.
- **Against the takes** (each row's render at the take's velocity against the take, the first 2 s): band shapes within 2.4–5.9 dB RMS on every row; decay times close.

### Levels (`docs/BUILDS.md`, "21" MEDIUM TURK RIDE")

Every row matched to NOVA's BOW plus its take's level against the bow tip's, each capped at the house's 0.25365 peak (BELL, EDGE and both shoulders capped). Measured with a 20" size before the owner gave its size; kept as heard (the values at 21": within 0.26 dB, BOW2 +1.05 dB). Tuning block: OUTPUT GAIN −11 dB, HIT VARIATION on, EDGE SWELL D on `bow` and `bow_shoulder`.

### Checks (2026-12-30; the Linux build machine, in memory)

1. **Every other preset as on `main`:** no engine change; the new bake, slot table entry, spec, shape and SIZZLE panel entry; `tools/cymbalis_identity/run.sh --ref origin/main` every preset bit for bit at 44.1 and 96 kHz, blocks of 128 and 64. Every other wireframe bit for bit (`wire.sh`; the new shape field is 0 on them).
2. **The instrument test:** its rows, category (a ride), spec rows, bake; every check passed.
3. **The pack round trip and the unpack check** (1,811,113 bytes packed, from 4,631,563 bytes of JSON).
4. **`CymbalPageTest`** passed (the SIZZLE panel shows on it).
5. **The chain off** (`CymbalisChainOff --full --preset medium_turk_ride_21`): 330 of 330 cases, every configuration, the processor bit for bit with the chain off.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (single runs, a build running beside them), % of one core:

| Preset | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| 20" HEAVY EARTH RIDE | 5.78 % | 6.07 % | 10.01 % |
| 21" MEDIUM TURK RIDE | 5.18 % | 6.19 % | 11.91 % |

16× real time at 48 kHz, 8.4× at 96 kHz. CI's CPU benchmark step runs it at 44.1, 48 and 96 kHz.

### Anything that looks wrong

Reported, not changed:

- **The trims were measured at 20",** as heard; at 21" BOW2 would be 1.05 dB louder (each slot records the value).
- **EDGE is capped** at the peak limit: +1.4 dB over BOW, where the recordings have the edge 11.8 dB over the bow tip (as other rides' edges).
- **96 kHz's worst block** in one run (5.26 ms against a 2.67 ms block) is over the budget, with a build running beside it; 20" HEAVY EARTH RIDE's was 5.51 ms in the same conditions; the 99th percentile (0.67 ms) and the mean are far under it.
- **The packed bake is 1.8 MB,** the second largest after 20" MEDIUM NOVA RIDE's (four rows with their own envelope data).

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 21" MEDIUM TURK RIDE, `medium_turk_ride_21`, a RIDE (`CymbalCategory::ride`). Modalis's `MODALIS_CYMBAL_PRESETS` (its root `CMakeLists.txt`) needs `medium_turk_ride_21`: its host test fails on a preset of `kPresets` it doesn't pack.
- **Preset indices:** `kNumPresets` 19 → 20, the new ride at index 4: every preset from 22" SWISH on moves one place down. Modalis's kit stores preset ids.
- **The engine:** unchanged.
- **Bakes:** one full bake, 1,811,113 bytes packed: the plugin grows by about 1.8 MB.
- **UI:** a new shape, `kMediumTurkRideShape`, which the KIT page draws as any shape; the shape model's arrays grow (`CopperZone` 3 → 4, `DentZone` 3 → 5) and gain `patinaMottle` and `patinaFloor` (0 and 0.08 by default; every other shape draws as before). The SIZZLE panel's list (`kSizzlePanelPresets`) gains it.
- **Spec:** `kPresetSpecs` 5 → 6 entries.
- **Chain:** a seventh preset with a chain block.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change.

## 24" MEDIUM SWISH

Added 2027-01-01 (kept as the pending bake `newswish` on this pull request first, `docs/PENDING_PRESETS.md`). One preset of one bake: **24" MEDIUM SWISH** (id `medium_swish_24`), a 24" swish made from the owner's multisampled recordings of it: bow tip, edge and bell shoulder, seven velocities each (hits at 2.40 + 6.6 k s, 48 kHz). A full bake of its own (not a delta), `resources/presets/medium_swish_24.bake.json`, made in the project session (`docs/BUILDS.md`, "24" MEDIUM SWISH"; `docs/BASELINE_MANIFEST.md`, "24" MEDIUM SWISH"). Neither the recordings, their partial data nor the build scripts are in this repo. The owner chose the sound by ear from the project session's velocity ladders (round 3: "Better overall"; the bell tip: "It sounds like the correct articulation", then its sizzle fixed; the bow shoulder: "good enough"), and gave its name, size, weight, spec line and drawing.

### Rows and notes

22" SWISH's five rows: BELL and BOW on TIP, EDGE SHOULDER only, BELL2 and BOW2 on SHOULDER, RIM none; the cymbals' shared notes; stick choices its own (`stick_medium_swish_24_<row>`). Ninth in the list (index 8), after 24" EXTRA PAPER-THIN RIDE: every preset from 16" THIN CRASH on is one place further down. A CHINA (`CymbalCategory::china`), as 22" SWISH and 18" CHINA LOW. No sizzle chain. EDGE SWELL's knob (BLEND POSITION 2), as on every preset with a BOW and an EDGE row. The spec line **B8 · 2995 G / HAND HAMMERED / LATHED TOP / BOTTOM**.

| Row | Position | Data |
|---|---|---|
| BELL | 1.0 | a bell tip derived from the recorded bell shoulder (no bell tip was recorded): its own envelope data, with a level per velocity ("The bell tip", below) |
| BOW | 0.5 | its own envelope data from the seven bow tip takes, with a level per velocity |
| EDGE | 0.0 | `edge_npz` from the seven edge takes |
| BELL_SHOULDER | 1.0 | its own envelope data from the seven bell shoulder takes, with a level per velocity and a constant gain per band for each layer (round 3, below) |
| BOW_SHOULDER | 0.5 | a bow shoulder derived from the recorded bow tip (no bow shoulder was recorded): its own envelope data, with a level per velocity ("The bow shoulder", below) |

On the swish's strike positions (BELL and BELL2 at 1.0, BOW and BOW2 at 0.5) the engine plays a row's own data (decision 25; edge fraction 0.1 or less).

### The data

- **Partial data and bank:** each hit's partials (Hann 1024 samples for the first 0.12 s, 2048 to 0.3 s, then 4096; 4096 always below 450 Hz; 10 ms hop). The bank is 900 modes, with clusters within ±0.15 % kept where at least two captures support them. Velocities were placed by level: bow 0.077 / 0.124 / 0.299 / 0.347 / 0.516 / 0.632 / 1.0; edge 0.096 / 0.194 / 0.283 / 0.369 / 0.485 / 0.608 / 1.0; bell shoulder 0.099 / 0.145 / 0.234 / 0.326 / 0.423 / 0.563 / 1.0.
- **Bake:** each mode's T60 refitted from the bow takes (baked uncapped), then `bake_preset.py` with `{"nl_amount": 0.0}`. BOW and BELL_SHOULDER each carry their own envelope data (decision 25).
- **Round 3:** BELL_SHOULDER's balance between bands corrected per layer. Each layer's envelope takes a constant gain per band: the take's energy share over 0.06–1.5 s against the plugin's, 5 passes. Each gain is the same at every frame, so the envelopes' frame-to-frame changes are untouched. The level per velocity was kept through the row's level table. Against the takes, band shape 1.0–1.7 dB at layers 3, 5 and 7 (3.3–7.5 dB before). (A round 2 that fitted the envelopes frame by frame to the takes copied their wobble into them and beat; the owner rejected it.)
- **Tuning block:** output gain −11 dB, HIT VARIATION on, fixed phases, spaced stereo, and EDGE SWELL D on `bow` and `bow_shoulder` (100 %, from 0.4, 15–90 ms, +5.75 dB, cap 1.0).

### The bell tip

- **Its character is the swish's own.** The two softest bell shoulder takes sound like tip strikes. Against layers 4–7 they have much less low-mid body (225–900 Hz, −3 to −16 dB) and more top (3.6 kHz up, +3 to +5 dB). So BELL's envelope data is BELL_SHOULDER's layer 2 (envelope shape and mode weights) at all seven layers, with the shoulder's velocities and band correction.
- **Soft to loud, as a real bell tip changes.** 21" MEDIUM TURK RIDE's recorded bell tip takes, each layer against its layers 1–2, are measured in four windows: 0–40 ms, 40–100 ms, 0.1–0.5 s and 0.5–1.5 s. Each window's band level is taken relative to the hit's own 0–0.5 s total. This gives a gain per band and window, smoothed ¼ ½ ¼ over bands and layers, clamped to ±12 dB, with layers 1–2 unchanged. It is applied to each band's envelope as a smooth gain over time: interpolated in log time between the windows' centres (0.02, 0.07, 0.3 and 1.0 s) and held outside them. Nothing is fitted frame by frame, so the envelopes are as smooth as the shoulder's (frame-to-frame jumps over 0.2–3 s: median 0.26 dB, 95th percentile 1.17).
- **Level:** 9.5 dB under BELL_SHOULDER at every velocity from 0.1 to 1.0 (the Turk ride's tip against its shoulder, mean of its seven layers), through the row's level table and trim; peak well under the cap.
- **The sizzle fix: a derived change with velocity must follow time.** A first version applied the Turk tip's soft-to-loud change as one constant gain per band, from its 0–0.5 s energy. But the Turk tip brightens with velocity only in its first half-second: at layer 7 against layers 1–2, 9–11 kHz are +5 to +11 dB over 0–0.5 s, then −11 to −16 dB over 0.5–1.5 s. The constant gain kept the highs up through the ring: a high sizzle after the attack, growing with velocity (the owner). Followed over time, the bright attack is kept and from 0.3 s it is no brighter than the shoulder. Rule: measure any change borrowed from another take or cymbal in several time windows and apply it as a smooth curve over time; never average a window into one gain for the whole hit, and never fit it frame by frame.

### The bow shoulder

- **Base:** BOW's own envelope data, each layer its own recorded bow tip take, with BOW's velocities, mode weights and band correction. The swish has no shoulder-sounding bow take, so its character comes from the relation below alone.
- **The change:** 21" MEDIUM TURK RIDE's recorded bow shoulder against its bow tip, same rank, measured in the same four windows and applied as the same smooth gain over time per band. Early, the shoulder is darker (7–11 kHz −5 to −16 dB in the first 100 ms at soft and medium hits); more body around 450 Hz at soft and medium hits; at the loudest hit its upper mids come up later (2.9 kHz +4 to +6 dB after 0.1 s). Frame-to-frame jumps over 0.2–3 s: median 0.29 dB, 95th percentile 1.03, equal to BOW's.
- **Level:** BOW's at each velocity plus the Turk shoulder-vs-tip level of the same rank (−3.2 / −2.1 / +1.0 / +3.9 / +5.6 / +7.6 / +10.6 dB, smoothed over layers), through the row's level table; the peak cap then holds it at 1.0 (below).

### Levels (`docs/BUILDS.md`, "24" MEDIUM SWISH")

Against NOVA's BOW at 1.0, capped at the house's 0.25365 peak after the output gain. The trims are the ones heard by the owner, measured with a placeholder 22" size, except where the 24" size's spaced stereo puts a row's peak over the cap: BOW and BOW_SHOULDER, lowered to it (−0.41 and −0.37 dB). Each slot's `level_trim` records the trim heard (`heard_gain_db`) and the one measured at 24" (`measured_at_24in_db`).

| Row | Trim | Heard (22") | Measured at 24" | Note |
|---|---|---|---|---|
| BELL | −0.74 dB | −0.74 | −0.02 (for −11.0 dB against BOW) | 9.5 dB under BELL_SHOULDER as heard at 22"; at 24", −11.3 dB against BOW, 10.3 under BELL_SHOULDER |
| BOW | +5.99 dB | +6.40 | +6.42 | lowered to the cap (0.266 at the heard trim) |
| EDGE | +6.41 dB | +6.41 | +6.93 (capped) | +1.7 dB over BOW at 24"; the recordings have it 4.7 dB over the bow |
| BELL_SHOULDER | +9.30 dB | +9.30 | +9.23 | −1.0 dB against BOW at 24" (recorded −1.54; BOW lowered) |
| BOW_SHOULDER | +2.61 dB | +2.98 | +2.61 (capped) | lowered to the cap (0.265 at the heard trim); +0.7 dB over BOW |

### Checks (2027-01-01; the Linux build machine, in memory)

1. **Every other preset as on `main`:** no engine change (nothing under `plugin/` differs from `main`); the new bake, slot table entry, category, spec and shape. Every other wireframe bit for bit (`tools/cymbalis_identity/wire.sh`; the new shape new in the working tree).
2. **The instrument test:** its rows, category (a china), spec rows, bake; every check passed.
3. **The pack:** 2,701,750 bytes packed, from 7,017,113 bytes of JSON (`CymbalisPackBake`).

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (single runs), % of one core: 6.64 % at 44.1 kHz, 7.40 % at 48 kHz, 11.85 % at 96 kHz (13.5× real time at 48 kHz, 8.4× at 96 kHz). CI's CPU benchmark step runs it at 44.1, 48 and 96 kHz, and with EDGE SWELL.

### Anything that looks wrong

Reported, not changed:

- **The strike's impact is weaker than the takes'.** In the takes the bell shoulder's impact peaks 8–11 dB over its level at 50–100 ms; here it is 3–5 dB. Its ring from there matches its takes.
- **EDGE is held under its recorded level** against the bow by the peak cap (as other presets' edges).
- **The 24" size moved BELL's level more than the other rows'.** With the trims as heard, BELL is 10.3 dB under BELL_SHOULDER at 24" where it was 9.5 at 22" (the spaced stereo's spread follows the size). Kept as heard; a BELL trim of −0.02 dB would put it back at 9.5 under.
- **BOW_SHOULDER at 1.0 is held by the cap** to about +0.7 dB over BOW, where the derivation asks +10.6; the whole row keeps its trend with velocity (21" MEDIUM TURK RIDE's own BOW_SHOULDER is capped too).
- **The packed bake is 2.7 MB,** the largest in the plugin (four rows with their own envelope data and the edge's).

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **One more one-bake preset,** 24" MEDIUM SWISH, `medium_swish_24`, a CHINA (`CymbalCategory::china`). Modalis's `MODALIS_CYMBAL_PRESETS` (its root `CMakeLists.txt`) needs `medium_swish_24`: its host test fails on a preset of `kPresets` it doesn't pack.
- **Preset indices:** `kNumPresets` 20 → 21, the new swish at index 8: every preset from 16" THIN CRASH on moves one place down. Modalis's kit stores preset ids.
- **The engine:** unchanged.
- **Bakes:** one full bake, 2,701,750 bytes packed: the plugin grows by about 2.7 MB.
- **UI:** a new shape, `kMediumSwish24Shape`, which the KIT page draws as any shape (no new shape field).
- **Spec:** `kPresetSpecs` 6 → 7 entries.
- **Nothing else:** no parameters, no saved-state format change, no dhpool change, no chain.

## Mode sharing, and 24" EXTRA PAPER-THIN RIDE from a recording (2026-12-30)

Live-engine decision 51 (`docs/TUNING.md`, "Mode sharing"). The owner heard the high tones of 24" EXTRA PAPER-THIN RIDE's tail as "the sound of tinnitus ringing", tones that did not belong to the rest of the cymbal, and none of the single-mode removals the project session tried removed them: in each high band a few clean modes carried the tail (4–10 tones within 10 dB of each 1.8–9 kHz band's loudest, 1–2.5 s after a BOW hit), where a recording of the real cymbal has dozens (13–59). Mode sharing hands a loud mode's excess to its band's other modes as the plate rings. The owner chose it by ear ("D4") over a data-only fit of each mode to the recording ("Fitted doesn't sound right").

### 24" EXTRA PAPER-THIN RIDE's data

From the owner's recording of the real cymbal (five clips: two bow, two bell, one edge; not in the repo), in the project session (`claude/Extra_Paper_Thin_Mode_Moves.md` in the project; the scripts are not in the repo):

- **87 modes moved** to the recording's strong tones, each within its third-octave band and keeping every other value of its own (ring time, weights, envelopes, edge weights): the bow clip's tones up to 3.6 kHz, the edge clip's above.
- **The bow's ring times** scaled per band (356 Hz–5.7 kHz) to the bow clip's decay; the edge keeps its own envelopes (an edge decay fitted to the edge clip was heard as worse, and dropped).
- **Nine long-ringing modes silenced** (2227.1, 2777.5, 4503.3, 2044.4, 1617.5, 1629.3, 1632.9, 1645.5 and 1229.6 Hz; strike, edge and bell weights 0, and their edge weights).
- **2877.9 Hz brought in line with its band** (T60 4.0 → 3.13 s, `exc_norm` 0.706 → 0.252, bell weight 0.32 → 0.187: its band's medians).
- **13 moves that landed within 1.5 Hz of another mode undone** (two modes on one pitch beat or swell).
- **Its tuning:** MODE SHARING on (Amount 1, Edge amount 1, Limit 0 dB, Speed 333 ms, by ring time, bands 11 to 21). Its other values, trims and rows are as before.

The bake's arrays changed: `shared.freq_hz`, `t60_s`, `exc_norm`, `edge_weight`, `bell_weight`, `mode_step_re/im` (recomputed as the engine does) and `edge_npz.velw`; a note records it. The C++ engine with the bake renders the ladders the owner approved bit for bit (the project session's scratch engine, BOW, BELL and EDGE at 0.25–1.0).

### Checks (2026-12-30; the Linux build machine, in memory)

1. **Every other preset as on `main`:** `tools/cymbalis_identity/run.sh --ref origin/main` every other preset bit for bit at 44.1 and 96 kHz, blocks of 128 and 64, with the bakes' tuning and with the cascade and dampings on (186 cases); 24" EXTRA PAPER-THIN RIDE differs by design. With MODE SHARING off on the new bake, the engine plays it bit for bit as `main`'s engine does.
   - The check does not build against `main` as it is: both engines' headers define `PedalStrengthTables` (since decision 50), so check.cpp's includes clash. It was run with that struct renamed in the reference copy (a local change to the script, not in this PR). Reported below.
2. **The instrument test:** every check passed.
3. **`CymbalPageTest`:** passed.
4. **The pack round trip and the unpack check:** every preset the same (24" EXTRA PAPER-THIN RIDE 305,198 bytes packed); every lock the same as `tools/bake_lock.py`'s.
5. **The processor identity (CI):** a preset whose bake a change makes different on purpose (its own file, a part's, or a part delta's base) is now left out of the per-preset cases of both runs and named (`tools/cymbalis_identity/processor/run.sh`), as a preset the working tree adds already was; the three cases that switched to 24" EXTRA PAPER-THIN RIDE by name (`preset_switch`, `prepare_again`, `tuning/live`) switch to 20" PAPER-THIN RIDE. Every other case must stay bit for bit.

### Cost (`cymbalis_bench --bake`, every slot playing)

60 s, 256-sample blocks, on the x86 Linux build machine (single runs), % of one core:

| 24" EXTRA PAPER-THIN RIDE | 44.1 kHz | 48 kHz | 96 kHz |
|---|---|---|---|
| Before (main) | 4.55 % | 5.03 % | 8.72 % |
| With its new data and MODE SHARING | 5.05 % | 5.49 % | 8.74 % |

18× real time at 48 kHz, 11× at 96 kHz.

### Anything that looks wrong

Reported, not changed:

- **The identity tool against `main`** fails to compile (`PedalStrengthTables` defined in both engines' headers since decision 50); a fix to `tools/cymbalis_identity/run.sh` (rename it in the reference copy) is a change of its own.
- **Edge amount goes by time, not by strike** (`docs/TUNING.md`, "Mode sharing", Limits).
- **24" EXTRA PAPER-THIN RIDE's levels:** a velocity-1.0 hit's peak is about 1 dB lower on BOW and 1.3 dB higher on BELL than before (the ladders at one gain); the trims are unchanged.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule, Modalis gets:

- **The engine:** mode sharing in FastEngine, off unless a preset's tuning sets `share_amount`: every kit cymbal on another preset plays bit for bit as before.
- **Kit cymbal 6's default preset, 24" EXTRA PAPER-THIN RIDE (`paperthin`), sounds different:** its new data and MODE SHARING on (its bake's tuning, which the kit's cymbals load with the preset).
- **Tuning:** seven new cymbal values (`share_*`), read from bakes and tuning files; left out of tuning files and sessions while they equal the bake's, so Modalis's saved sessions read as before.
- **CPU:** 24" EXTRA PAPER-THIN RIDE about 0.5 % of a core more at 44.1/48 kHz.
- **Presets, ids, UI:** unchanged (the TUNING window is Cymbalis's own).

## The MODES view (2026-12-31)

Live-engine decision 52 (`docs/TUNING.md`, "MODES view").

- **Why:** the owner hears tones in 24" EXTRA PAPER-THIN RIDE that a real cymbal does not have and could not find them by band. The view shows every mode, estimates which stand out of the ring, which pairs beat and which are stacked on one pitch, and lets him find a tone by ear while playing (a muted window swept across the range) and then mute, lower or shorten that mode or span.
- **The engine:** mode levels, mutes, muted ranges and the audition on the modes' output gains; ring factors on their T60s. No new host parameters; no change without edits.
- **The view's estimates** are made in the UI from the bake (the strike's coupling at the articulation's base position, the output gains, the T60s), not from the audio: they point at candidates, the ear decides.

### Checks (2026-12-31; the Linux build machine)

1. **Nothing changes without edits:** the engine identity against the branch before this commit, every preset bit for bit (no tuning sets mode edits); against `main`, every preset but 24" EXTRA PAPER-THIN RIDE (its new data, decision 51).
2. **The edits act:** on 22" RAVEN MEDIUM-THIN RIDE, a tuning file through `tools/apply_tuning.py` with a muted range 3300–3450 Hz, one mode at −6 dB and one at ring ×0.3, rendered through the loader in memory: the range falls 88 dB (from +27.7 to −60.2 dB at 0.3–1 s), the mode at −6 dB by 6.0 dB, the shortened mode by 49 dB at 1.5–3 s, and 1–1.4 kHz is unchanged to 0.01 dB.
3. **Tuning files and sessions:** the lists round-trip through SAVE.../LOAD... and the session; a file whose `hz` does not match the bake is refused.
4. **The instrument test, `CymbalPageTest`:** passed.

### Anything that looks wrong

- `CymbalTuning` grew by about 1.2 kB (the fixed arrays), `CymbalInstrument` with it (100 tunings). A first try with 256 edits of 20 bytes made the instrument test's two instruments on the stack overflow it; 64 edits of 16 bytes and ranges for spans keep it well inside.

### Merge impact (Modalis)

At its next pin move of the Cymbalis submodule:
- **Sound:** nothing changes for a kit cymbal: no preset or kit tuning has mode edits or muted ranges.
- **Tuning:** `mode_edits` and `muted_ranges` are new keys of a tuning file's and session's cymbal block, written only when set. `CymbalTuning` and `CymbalInstrument` are about 1.2 kB per tuning larger: a Modalis test that holds instruments on the stack should be checked.
- **UI:** the MODES view (`plugin/tuning/ModesView.*`) is Cymbalis's TUNING page's own; no shared component changes.

