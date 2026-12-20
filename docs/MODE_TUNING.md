# Mode tuning: reaching the modes inside a band

**Status (2026-12-20):** option 1, the BAND RULES, approved by the owner ("Let's try and implement option 1. All presets") and built on the same pull request as this spec: `plugin/dsp/ModeRules.*`, live-engine decision 45 (`docs/PORT_MAP.md`), `docs/TUNING.md`, "Band rules". Option 2, the MODES view, is **parked**: it is recorded below exactly as the owner saw it, so the work can come back to it, and it is not to be built without the owner's go-ahead.

## Why

The TUNING page reaches the modes a band at a time: an articulation's excitation band gains raise or lower every mode of a band together (they are coupling gains on the modes, not a filter), and RING LENGTH PER BAND scales every mode's T60 in a band together. What happens *inside* a band (which modes carry it, which neighbours beat against each other, which modes die first) is set by the bake and can't be changed by ear.

That came up on 15" RAVEN HIHATS (`docs/PORT_MAP.md`, "15" RAVEN HIHATS"): fully open it sounds wobbly and phasey, and the measured cause is neighbouring modes 4–30 Hz apart beating in the bands from about 0.7 to 2.8 kHz (in the 1.43–1.80 kHz band of the fully open EDGE knot, the 26 modes within 24 dB of the band's strongest form 13 neighbouring pairs 12–19 Hz apart). FREE RING stops it only by playing another cymbal's weights at the fully open knot, and band gains can't reach it. The same applies to every preset: every one is a bank of modes, each with its own frequency, coupling and T60, grouped in the same 22 one-third-octave bands (`excitationBand`), from 683 modes on the hats to 2,304 on 20" MEDIUM NOVA RIDE.

## Option 1: BAND RULES (approved, built)

### What the owner sees

A new group on the TUNING page, in the whole-cymbal values (WHOLE CYMBAL; WHOLE CHINA, HATS and so on on a preset made of parts, per piece), right after RING LENGTH PER BAND. It is drawn with the panel's existing rows: two value rows (`ValueRow`) and three 22-band groups (`BandRow`, each with its FLAT button, value boxes, band labels and per-band resets), and a row of numbers under CLOSE PAIRS drawn like the onset PEAK row (`PeakRow`). The project session's mockup `Option1_band_rules_mockup.png` (15" RAVEN HIHATS; the slider positions there are examples, not proposed values).

Header: **MODES (one-third octave): CLOSE PAIRS, FOCUS AND RING SPREAD** (as built, the group's header alone, as the page's other groups; the pairs row's title says which articulation it counts).

| Row | Key (tuning file, `cymbal`) | Range | Default | What it does |
|---|---|---|---|---|
| Close pairs: spacing | `mode_pair_hz` | 1–60 Hz, 1 Hz steps | 30 Hz | Two neighbouring modes of a band closer than this count as a pair that beats |
| Close pairs: level | `mode_pair_within_db` | 1–24 dB | 12 dB | ... if they are also within this of each other in level |
| CLOSE PAIRS | `mode_pairs_db` | 0–24 dB per band | 0 | How far the weaker mode of each pair is turned down |
| (pairs found) | — | read-only | — | Under CLOSE PAIRS, per band: how many pairs the two rows above find, for the articulation chosen in the BANDS group's Articulation box (on the hats at the pedal's opening at the moment), drawn in an orange `#C0714B` |
| FOCUS | `mode_focus_pct` | −100 to +100 % per band | 0 | Above 0 the band's strongest modes carry more of it (clearer, more defined); below 0 the band evens out (denser). The band's total stays |
| RING SPREAD | `mode_ring_spread_pct` | 0–100 % per band | 0 | The weaker modes of the band ring shorter than the strong ones |

At the defaults (every band 0) the engine plays **bit for bit as before** on every preset; the spacing and level alone change nothing. Tuning values, not host parameters.

### The rules

All three work on each mode's **reference level**: the magnitude of the coupling a velocity-1.0 strike gives the mode, before the excitation band gains, the brightness tilt and HIT VARIATION. For a bank articulation that is `exc × velocity law × position weight` at its base position, as in `strike()`'s coupling loop; for an entry with its own modes, its own weights at 1.0; for an NPZ (edge) strike, its NPZ coupling at 1.0; on the hats, each knot's weights times its band envelope's peak (as in the part delta's pairing, `docs/PORT_MAP.md`). L is that level in dB, M_b the highest L in band b. A mode counts as **audible** within 24 dB of M_b. Pairs and levels are taken from the reference levels as baked, not from the result of the other rules, so the rules don't feed each other.

- **CLOSE PAIRS.** In each band, the audible modes in frequency order; each neighbouring two (i, j) with f_j − f_i < spacing and |L_i − L_j| < level is a pair. The weaker of the two (the lower L; on a tie the higher frequency) is turned down by the band's CLOSE PAIRS dB. A mode that is the weaker in two pairs is turned down once. Pairs don't cross band edges.
- **FOCUS.** In band b, each mode's reference amplitude a (linear) goes to a^e with e = 2^(F_b / 100) (so +100 % squares it, −100 % takes its square root), then the band is scaled so that its energy (the sum of a²) is what it was. For comparison, the hats rule's flattening (exponent 0.6) is about −74 %.
- **The coupling factor.** CLOSE PAIRS and FOCUS give each mode a factor r (FOCUS's ratio a^e / a, times CLOSE PAIRS' 10^(−dB/20) where it applies). Per articulation, from that articulation's reference levels: each articulation's own pairs and strongest modes. r multiplies the articulation's per-mode excitation gains (`excGain_`, which hold its band gains today), so every strike path that takes those gains takes r with them: the bank and own-modes strikes (`strike`), NPZ strikes, the swell edge (`holdSwellEdge`), the twins with their parents, and the hi-hat's strikes. The stick click, the noise layer and the sizzle chain have no modes and are untouched.
- **The hats.** A strike's mode weights are the knots' weights blended at its opening (`HiHat.envelope`), so the rules are applied knot by knot: each knot's `weights` (and `weights_free`, for FREE RING) get the factors from that knot's own levels, and the strike blends the adjusted knots as now. So the pairs at fully open are the fully open knot's, as the pairs-found row shows.
- **RING SPREAD.** One T60 per mode serves every articulation, so it uses one level per mode: its reference levels averaged in energy over the preset's articulations (on the hats over the knots). A mode's T60 is multiplied by 1 − 0.75 × (R_b / 100) × min(1, (M_b − L) / 24): at 100 % a mode 24 dB or more under the band's strongest rings a quarter as long, the strongest as long as before. It goes into `tunedT60` with RING LENGTH and RING LENGTH PER BAND (the three multiply), and acts as RING LENGTH PER BAND does: at the next control point for ringing modes. **As built:** a strike that follows band envelopes (the hats, the round-robin rows of a preset made of parts, an edge strike's envelope window) doesn't take it while it does, since there the band envelope sets the level and its modes don't decay by their T60; an edge strike takes it after its window. Making it act inside the envelopes would be a further engine change.

### Where the work happens

- The factors are computed on the message thread when one of the five values changes (a few thousand multiplications per articulation), and travel to the audio thread with the tuning, as `applyTuning`'s precomputed mode gains do now: no locks or allocation on the audio thread. A strike costs what it does now (`excGain_` is already multiplied in when an articulation has band gains; it is then on whenever an articulation has a band gain or a rule above 0).
- Real time: no per-sample work is added; `cymbalis_bench` checks it stays above 3×.
- Tuning files: the five keys in `cymbal`, written only when they differ from the bake (the three per-band ones as all 22 bands, lowest first, as `ring_length_bands`); as built, left out of both blocks while all five are at their defaults, so files and sessions read as before. A file or session without them loads as now. `tools/apply_tuning.py` writes them into the bake's tuning block as it does the other cymbal values (on a part delta, into the delta's).
- Presets made of parts: per piece, as every whole-cymbal value.
- A lean build (no tuning code) has none of it.

### Checks

- Every preset at the defaults: bit for bit as before (the existing identity and engine checks).
- FOCUS alone keeps every band's energy to 1e-12 on every articulation and knot; CLOSE PAIRS alone only lowers modes, only the weaker of each pair, only in bands above 0; RING SPREAD alone leaves each band's strongest mode's T60 as it was.
- The pairs-found numbers match a count over the bake for a few presets (the hats' open EDGE knot: 13 pairs in the 1.43–1.80 kHz band at 30 Hz, 12 dB and 24 dB audible, as in the mockup's orange row).
- Build, pluginval/auval, `cymbalis_bench`. It touches the editor (new rows), so the long tests (`full_tests`) on the owner's request.

### Merge impact for Modalis

New tuning keys and rows in the shared engine and the TUNING page code (`Tuning`, `FastEngine`'s mode gains and T60s, `plugin/tuning/`); no host parameters, no change to presets at their defaults. Modalis takes them with the next engine merge; its cymbal pages get the rows with the TUNING code.

### Open for the owner

- Built with the ranges and defaults above and the 24 dB "audible" floor fixed; a row of its own if wanted.
- Whether CLOSE PAIRS should also offer muting the weaker mode outright (24 dB is close to that already).
- Whether RING SPREAD should act inside band envelopes (the hats above all), a further engine change.

## Option 2: the MODES view (parked)

Recorded on 2026-12-20 exactly as shown to the owner in the project session's mockups `Mode_View_hats_mockup.png` (15" RAVEN HIHATS, EDGE, fully open, the 1.43–1.80 kHz band) and `Mode_View_nova_mockup.png` (20" MEDIUM NOVA RIDE, BOW_TIP, the 2.26–2.85 kHz band zoomed ×4), both drawn over the plugin's own TUNING page with the presets' real modes. An earlier draft, `Mode_View_mockup.png`, had an invented header; the two named here replace it.

- **A second view of the TUNING page.** Two buttons in the panel's header, **VALUES** and **MODES**, left of SAVE…, LOAD… and RESET ALL: VALUES is the page as it is, unchanged; MODES is this view. The preset name, the output meter and SAVE… / LOAD… are shared.
- **Controls row:** Articulation (follows the one chosen in VALUES), Opening (the hats only: which knot), Applies to (All articulations, or this one), Show COUPLING or RING.
- **ALL MODES strip:** every mode of the preset as a line over 60 Hz–16 kHz (log), its height the mode's level, band edges ticked, the open band shaded; a click opens a band.
- **The band:** each mode a line with a dot, height in dB under the band's strongest (0 to −48); modes more than 24 dB down drawn faint without a dot. Orange arcs join neighbouring modes close enough to beat (within 30 Hz and 12 dB), with the beat rate in Hz. Drag a dot up or down for its coupling, shift-drag for its ring, double-click for the preset's value; drag across the band to select a range, then − / + or MUTE all of it. An edited mode keeps a dotted ring at its old level and shows its change (e.g. −9.0); a muted one a dotted line and "muted". ‹ and › step to the bands either side.
- **Many modes:** a band too full to read opens zoomed: a small strip of the whole band above the plot, with the zoom window (drag it, or the scroll wheel) and an orange dot under each beating pair; ZOOM ×N at its left.
- **MODE panel (right):** the selected mode's frequency, coupling (dB, − / +) and ring (seconds and factor, − / +), the modes it beats with and their beat rates, MUTE, SOLO (the mode alone), RESET, and SOLO BAND.
- **EDITED:** every changed mode as a chip (frequency and change), RESET BAND, RESET ALL; three or four lines of help in the secondary colour.
- **How it would sit with VALUES:** band gains, RING LENGTH and RING LENGTH PER BAND keep working on whole bands and the mode edits multiply on top; VALUES' RESET and FLAT leave mode edits alone and MODES' resets leave VALUES alone; the edits go into the tuning file as one more entry, written only when there are any, and `apply_tuning.py` puts them into the preset's data. Not host parameters; with no edits every preset plays as now.
- **Questions left open when it was parked:** on the hats, whether an edit applies at every opening (suggested) or only from the one shown; whether SOLO BAND and the beat arcs earn their place (the arcs were felt to be what makes it useful for beating).

The mockup images are kept outside the repo (CI and pull requests carry no UI renders): in the project's records and an artifact page of the project session.
