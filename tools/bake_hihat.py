#!/usr/bin/env python3
"""
bake_hihat.py — the HI-HAT preset's bake, from presets/hihat/ (docs/PORT_MAP.md, "Hi-hat").

The hi-hat is not a V19 preset: the V19 engine cannot load it. Its strike model is the
approved reference, docs/hihat_reference.py (Kris, 2026-11-20), whose preparation this tool
runs: the stick envelopes (each band's SPEAR rise replaced by its decay after the peak, at most
+9 dB above it), each knot's level per band (the closed level law) and the band decay rates
(the pedal choke). The plugin's engine (FastEngine) does the per-strike part: the knots
interpolated at the strike's openness and velocity.

The bake has the format of tools/bake_preset.py, so the plugin's loader reads it as any other:
  * the shared per-mode arrays: the 683 mode frequencies; each mode's T60 from the fully open
    knot's decay rate of its band (ln 1000 / rate); exc_norm the fully open knot's mode
    weights (the energy cascade's share weights); position weights 1; no drift; the pick
    vectors and LFO tables drawn as V19 draws them, from SEED;
  * seven entries: TIP (articulation tip, position 0.5, the BOW row with TIP), EDGE (edge, position
    0.0, the EDGE row), FOOT (foot, the pedal; no row), SPLASH (splash, the pedal's foot splash;
    no row), then BELL (bell, position 1.0, the BELL rows with TIP: the TIP path with the bell
    gains), BELL_SHOULDER (bell_shoulder, a copy of BELL) and BOW_SHOULDER (bow_shoulder, 0.5, a
    copy of TIP), the shoulder copies tuned on their own in the plugin; each with its stick click
    (STICK_CLICK; BELL and the copies TIP's, FOOT and SPLASH none) and no contact, onset ramp,
    velocity table or NPZ data;
  * the "hihat" block: per knot its stick envelope, its raw envelope (the closed EDGE knots:
    FOOT plays them), its mode weights and its level per band (the fully open knot also its FREE
    RING weights, from hihat_weights_free.json, and its smoothed stick envelope); the foot splash
    knots (articulation splash, from hihat_splash.json: their envelope as both stick and raw, as
    FOOT keeps SPEAR's rise, their weights and level per band); the band decay rates at
    openness 0 (the closed EDGE V3) to 1; the choke rate, the FOOT rules, the pedal smoothing;
    and the inferred bell (2026-11-29, from hihat_bell.json): per mode a gain on the TIP strike,
    one row per knot of the TIP path (the closed TIP knots at velocity 0.3, 0.6 and 1.0, the open
    EDGE knots), which BELL's and BELL_SHOULDER's strikes take (docs/PORT_MAP.md, "Hi-hat");
  * a tuning block: the output gain of every preset (-11 dB), HIT VARIATION on, and the hi-hat's
    TIP OPEN LEVEL 60 %, TIP OPEN TICK +4 dB and RING FLOOR 100 %, FREE RING off, TIP MODES 0 dB
    and MAX OPEN 100 %, and SPLASH WINDOW 150 ms and SPLASH REOPEN 25 % (docs/TUNING.md).

Level trims and skip threshold factors are measured afterwards with tools/cymbalis_trims and
stored with tools/set_level_trims.py and tools/set_skip_thresholds.py (docs/BUILDS.md);
re-baking drops them.

Usage:
    python tools/bake_hihat.py --out resources/presets/hihat.bake.json
    python tools/bake_hihat.py --preset-dir presets/thin_dark_hihats_14 --out resources/presets/thin_dark_hihats_14.bake.json

--preset-dir (2026-12-25, 14" THIN DARK HI HATS): any folder of the hi-hat format (HiHat_A60.json and data/ with the
same five files), its mode count its own; presets/hihat by default, whose bake is unchanged by it.
"""
import argparse
import json
import os
import platform
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(REPO, 'docs'))
from bake_preset import (AMP_SKIP_THRESHOLD, BAKE_FORMAT, BAKE_FORMAT_VERSION, BakeError, dump_json,  # noqa: E402
                         enc, manifest_md5s, md5, rng_block)
import hihat_reference as ref  # noqa: E402

SR = 44100
LOG1000 = float(np.log(1000.0))
SEED = 14                      # the pick vectors' and LFO tables' seed (any fixed value)
WANDER_RATE_HZ = 1.5
TAU_REF_MS = 0.2               # unused: the hi-hat's strikes do not take the hertz velocity law
PRESET_DIR = 'presets/hihat'   # set by --preset-dir (use_preset_dir)
RAW_ALL = False                # set by --raw-all
SOURCES = []
BELL_FILE = ''


def use_preset_dir(preset_dir):
    """The preset folder (relative to the repo) the bake reads, and its source files, in the order they always had."""
    global PRESET_DIR, SOURCES, BELL_FILE
    d = preset_dir.rstrip('/')
    PRESET_DIR = d
    SOURCES = [f'{d}/HiHat_A60.json', f'{d}/data/hihat_envelopes.json', f'{d}/data/hihat_weights.json',
               'docs/hihat_reference.py', f'{d}/data/hihat_weights_free.json', f'{d}/data/hihat_splash.json',
               f'{d}/data/hihat_bell.json']
    BELL_FILE = f'{d}/data/hihat_bell.json'


use_preset_dir('presets/hihat')
# The stick click per articulation (Kris, 2026-11-20): gain, band (Hz), length and decay (ms).
# The gains are set so that on a closed hit at velocity 1.0 the click's first-3 ms RMS is 3 dB
# under the cymbal's own (mean power over 256 hits, measured with FastEngine; docs/PORT_MAP.md,
# "Hi-hat"). They started at 6.0, which put the click about 30 dB (TIP) and 20 dB (EDGE) above
# the hit. FOOT has none.
STICK_CLICK = {
    'tip': dict(stick_gain=0.1398, stick_bp_lo=1500.0, stick_bp_hi=16000.0, stick_len_ms=12.0, stick_decay_ms=1.2),
    'edge': dict(stick_gain=0.4189, stick_bp_lo=900.0, stick_bp_hi=12000.0, stick_len_ms=15.0, stick_decay_ms=2.5),
    'foot': dict(stick_gain=0.0),
    'splash': dict(stick_gain=0.0),
}
# (entry name, articulation id, position, its stick click's articulation, the entry it copies): the
# BOW rows play TIP or BOW_SHOULDER, the EDGE row EDGE, the BELL rows BELL or BELL_SHOULDER; FOOT and
# SPLASH have no row (the pedal plays them). BELL, BELL_SHOULDER and BOW_SHOULDER (2026-11-29) come
# after the first four, which keep their order; they play the TIP path, BELL and its copy with the
# bell gains, and start with TIP's stick click. The copies start as exact copies of their sources.
ENTRIES = [('TIP', 'tip', 0.5, 'tip', None), ('EDGE', 'edge', 0.0, 'edge', None), ('FOOT', 'foot', 0.0, 'foot', None),
           ('SPLASH', 'splash', 0.0, 'splash', None), ('BELL', 'bell', 1.0, 'tip', None),
           ('BELL_SHOULDER', 'bell_shoulder', 1.0, 'tip', 'BELL'), ('BOW_SHOULDER', 'bow_shoulder', 0.5, 'tip', 'TIP')]
# The bell's gains (<preset dir>/data/hihat_bell.json: 14" HI HATS' inferred, 14" THIN DARK HI HATS' from its bell
# recordings): one row per knot of the TIP path, in this order (the plugin picks the row as the TIP path picks its weights).
BELL_KNOTS = ['tip_closed_v1', 'tip_closed_v2', 'tip_closed_v3', 'edge_open_25', 'edge_open_50', 'edge_open_75',
              'edge_open_100']


def effective(stick_gain):
    """The engine-wide switches the loader reads (tools/bake_preset.py effective_params), with
    V19's defaults where the hi-hat has nothing of its own: no contact, wander, accumulators,
    onset ramp, NPZ data or noise."""
    return {
        'articulation': 'stick', 'seed': SEED, 'vel_participation': False, 'bell_vel_participation': False,
        'vel_gain_power': 1.0, 'contact_tau_ms': 0.0, 'edge_level_boost': 1.0, 'hammering_tilt': 0.0,
        'tip_contact_ms': 0.0, 'shld_contact_ms': 1.2, 'permode_contact': False, 'tip_tau0': 3.0,
        'tip_tau_max': 10.0, 'shld_tau0': 10.0, 'shld_tau_max': 35.0, 'sigma_ratio': 0.35, 'release_gain': 0.0,
        'wander_depth': 0.0, 'wander_rate_hz': WANDER_RATE_HZ, 'edge_wander_depth': 0.0, 'edge_wander_rate': 0.0,
        'rate_jitter': 0.0, 'lf_sens_depth': 0.0, 'lf_sens_tau': 5.0, 'lf_min_scale': 0.3, 'lf_max_scale': 1.0,
        'lf_edge_weight': 1.0, 'lf_bow_weight': 0.5, 'lf_bell_weight': 0.1, 'lf_cutoff_hz': 2000.0,
        'lf_wander_rate_boost': 0.0, 'mf_sens_depth': 0.0, 'mf_sens_tau': 5.0, 'mf_min_scale': 0.3,
        'mf_max_scale': 1.0, 'mf_edge_weight': 1.0, 'mf_bow_weight': 0.5, 'mf_bell_weight': 0.1,
        'mf_lo_hz': 500.0, 'mf_hi_hz': 4000.0, 'vel_len_tilt': 0.0, 'vel_len_tilt_ref': 0.787,
        'band_env_onset': False, 'band_env_birth_frac': 0.5, 'vel_tilt': False, 'bow_onset_gains_active': False,
        'nl_amount': 0.0, 'hf_bloom_modes': 0, 'hf_bloom_gain': 0.0, 'sparkle_clusters': 0, 'sparkle_depth': 0.0,
        'stick_gain': float(stick_gain), 'atk_noise': 0.0, 'edge_band_env': False, 'edge_npz': False,
        'tau_ref_ms': TAU_REF_MS,
    }


def provenance():
    manifest = manifest_md5s()
    out, bad = {}, []
    for rel in SOURCES:
        digest = md5(os.path.join(REPO, rel))
        locked = manifest.get(rel)
        out[rel] = {'md5': digest, 'manifest_md5': locked, 'matches_manifest': None if locked is None else digest == locked}
        if locked is not None and digest != locked:
            bad.append(rel)
    if bad:
        raise BakeError('FAIL: locked files differ from docs/BASELINE_MANIFEST.md: ' + ', '.join(bad))
    for rel in SOURCES[:3]:
        if out[rel]['manifest_md5'] is None:
            raise BakeError(f'FAIL: {rel} is not in docs/BASELINE_MANIFEST.md')
    return out


def bake():
    from scipy.signal import butter
    import scipy

    h = ref.HiHat(os.path.join(REPO, PRESET_DIR))
    n = len(h.freq)
    nb = ref.NB
    band = h.band.astype(np.int64)
    if not (np.all(np.diff(h.freq) > 0) and np.all(np.diff(band) >= 0)):
        raise BakeError('FAIL: the modes must rise in frequency and band')
    # Each mode's band is its one-third-octave band (the plugin's excitation bands).
    calc = np.clip(np.searchsorted(ref.E22[1:], h.freq, side='right'), 0, nb - 1)
    if not np.array_equal(calc, band):
        raise BakeError('FAIL: a mode is not in the one-third-octave band the preset gives it')

    # Each mode's T60 from the fully open knot's decay rate of its band (amplitude, 1/s).
    open_full = h.rates[[x for _, x in h.rate_knots].index(1.0)]
    t60 = LOG1000 / open_full[band]
    sos = butter(2, 120 / (SR / 2), btype='high', output='sos')
    pick = np.random.default_rng(SEED)        # __init__ lines 205-207, as V19
    pick_l = pick.uniform(0.6, 1.0, n) * pick.choice([-1., 1.], n)
    pick_r = pick.uniform(0.6, 1.0, n) * pick.choice([-1., 1.], n)
    wander = np.random.default_rng(SEED + 0xA2A2A2)   # lines 209-211
    lfo_rate = wander.uniform(0.7, 1.3, n) * WANDER_RATE_HZ
    lfo_phase = wander.uniform(0., 2. * np.pi, n)
    step = np.exp(1j * 2.0 * np.pi * h.freq / SR) * np.exp(-LOG1000 / (t60 * SR))
    null_keys = ('mode_id', 'nl_lf_mask', 'nl_mf_mask', 'nl_hf_mask', 'lf_sigmoid', 'mf_bandpass', 'pk_t_bow_s',
                 'pk_t_edge_s', 'vel_tilt_velocities', 'vel_tilt_fractions', 'vel_tilt_reference',
                 'vel_tilt_mode_band', 'bow_onset_mode_band', 'bow_onset_band_edges_hz')
    shared = {
        'freq_hz': enc(h.freq), 't60_s': enc(t60), 'drift_hz': enc(np.zeros(n)),
        'exc_norm': enc(h.w['edge_open_100']), 'edge_weight': enc(np.ones(n)), 'bell_weight': enc(np.ones(n)),
        'pick_l': enc(pick_l), 'pick_r': enc(pick_r), 'lfo_rate_hz': enc(lfo_rate), 'lfo_phase': enc(lfo_phase),
        'mode_step_re': enc(step.real), 'mode_step_im': enc(step.imag),
        **{k: None for k in null_keys},
    }

    knots = []
    for k in h.knots.values():
        kid = k['id']
        closed_edge = k['articulation'] == 'edge' and k['openness'] == 0.0
        knots.append({
            'id': kid, 'capture': k['capture'], 'articulation': k['articulation'],
            'openness': float(k['openness']), 'velocity': float(k['velocity']),
            'frames': int(h.raw[kid].shape[1]),
            'stick': enc(h.stick[kid]),                       # bands x frames
            # FOOT plays the closed EDGE's own rise; --raw-all (2026-12-25) writes every knot's, for a part delta's
            # rule that bakes its hats again from them (the hats-voice rule, plugin/dsp/PartDelta.h)
            'raw': enc(h.raw[kid]) if closed_edge or RAW_ALL else None,
            'weights': enc(h.w[kid]),
            'level_db': enc(h.lvl[kid]),
            # FREE RING (a Tuning window option): the fully open knot as a single free cymbal.
            **({'stick_free': enc(h.stick_free[kid]), 'weights_free': enc(h.w_free[kid])} if kid in h.w_free else {}),
        })
    # The foot splash knots (Kris, 2026-11-25): their envelope as both stick and raw (the splash
    # keeps SPEAR's rise, as FOOT does), their weights and their level per band (_lvl100).
    splash = json.load(open(os.path.join(REPO, PRESET_DIR, 'data', 'hihat_splash.json')))
    if splash.get('format') != 'cymbalis-hihat-splash-1' or splash['bands'] != nb or splash['n_modes'] != n:
        raise BakeError('FAIL: hihat_splash.json: unknown format, or not the hi-hat\'s bands and modes')
    for k in splash['knots']:
        env = np.array(k['envelope'], dtype=np.float64).T     # bands x frames
        w = np.array(k['weights'], dtype=np.float64)
        if env.shape != (nb, int(k['frames'])) or w.shape != (n,):
            raise BakeError(f'FAIL: hihat_splash.json knot {k["id"]}: envelope or weights of the wrong size')
        knots.append({
            'id': k['id'], 'capture': k['capture'], 'articulation': 'splash',
            'openness': float(k['openness']), 'velocity': float(k['velocity']),
            'frames': int(env.shape[1]),
            'stick': enc(env), 'raw': enc(env), 'weights': enc(w),
            'level_db': enc(ref.HiHat._lvl100(env)),
        })
    # The inferred bell (2026-11-29): its seven rows of per-mode gains, checked against the knots.
    bell = json.load(open(os.path.join(REPO, BELL_FILE)))
    if bell.get('format') != 'cymbalis-hihat-bell-1' or bell.get('modes') != n:
        raise BakeError(f'FAIL: {BELL_FILE}: unknown format, or not the hi-hat\'s {n} modes')
    if bell.get('knots') != BELL_KNOTS:
        raise BakeError(f'FAIL: {BELL_FILE}: its knots must be {BELL_KNOTS}')
    by_id = {k['id']: k for k in knots}
    for row, kid in enumerate(BELL_KNOTS):
        k = by_id.get(kid)
        want = ('tip', 0.0, (0.3, 0.6, 1.0)[row]) if row < 3 else ('edge', (0.25, 0.5, 0.75, 1.0)[row - 3], None)
        if k is None or k['articulation'] != want[0] or k['openness'] != want[1] or (want[2] is not None and k['velocity'] != want[2]):
            raise BakeError(f'FAIL: {BELL_FILE}: row {row} ({kid}) is not the bake\'s knot it names')
    rows = bell.get('gains')
    bad = f'FAIL: {BELL_FILE}: gains must be {len(BELL_KNOTS)} rows of {n} finite, non-negative numbers'
    if not isinstance(rows, list) or len(rows) != len(BELL_KNOTS) or any(
            not isinstance(r, list) or len(r) != n or not all(isinstance(x, (int, float)) and not isinstance(x, bool) for x in r)
            for r in rows):
        raise BakeError(bad)
    gains = np.array(rows, dtype=np.float64)
    if not np.all(np.isfinite(gains)) or np.any(gains < 0.0):
        raise BakeError(bad)
    hihat = {
        'format': 'cymbalis-hihat-1',
        'reference': 'docs/hihat_reference.py',
        'frame_s': float(ref.FR), 'bands': nb,
        'mode_band': enc(band, True),
        'knots': knots,
        'rate_knots': {'ids': [kid for kid, _ in h.rate_knots],
                       'openness': enc(np.array([x for _, x in h.rate_knots], dtype=np.float64)),
                       'rates': enc(h.rates)},
        'choke_rate': float(ref.CHOKE_RATE),
        'stick_firing': {'look_frames': ref.IMPULSE_LOOK, 'max_db': ref.IMPULSE_MAX_DB},
        'foot': {k: float(v) for k, v in ref.FOOT.items()},
        'pedal_smoothing_s': 0.01,
        'end_fade_s': float(ref.FR),
        'bell': {'knots': list(BELL_KNOTS), 'gains': enc(gains)},
    }

    slots = []
    for name, art, pos, click_art, copy_of in ENTRIES:
        click = STICK_CLICK[click_art]
        slots.append({
            'name': name, 'articulation': art, **({'copy_of': copy_of} if copy_of else {}),
            'overlay': None, 'overlay_file': None,
            'position': float(pos), 'calib_scalar': 1.0, 'bow_vp': None, 'bell_vp': None,
            'onset_gains': None, 'onset_tau_s': 0.08,
            'effective': effective(click['stick_gain']),
            'params': {'seed': SEED, 'tau_ref_ms': TAU_REF_MS, 'wander_rate_hz': WANDER_RATE_HZ, 'wander_depth': 0.0,
                       **click},
            'contact_force_python': None,
        })

    return {
        'format': BAKE_FORMAT,
        'format_version': BAKE_FORMAT_VERSION,
        'generator': 'tools/bake_hihat.py',
        'python': {'version': platform.python_version(), 'numpy': np.__version__, 'scipy': scipy.__version__,
                   'platform': platform.platform()},
        'preset': PRESET_DIR + '/HiHat_A60.json',
        'overrides': {},
        'sample_rate': SR,
        'constants': {'log1000': LOG1000, 'two_pi': float(2. * np.pi), 'amp_skip_threshold': AMP_SKIP_THRESHOLD,
                      'segment_skip_s': 1e-4},
        'n_modes': int(n),
        'hp_right': {'cutoff_hz': 120.0, 'order': 2, 'sos': enc(sos)},
        'shared': shared,
        'rng': rng_block(SEED, int(n)),
        'slots': slots,
        'sources': provenance(),
        'hihat': hihat,
        'notes': ['Not a V19 preset: the strike model of docs/hihat_reference.py (the owner, 2026-11-20), '
                  'interpolated per strike by FastEngine.',
                  'T60 of each mode: ln(1000) / the fully open knot\'s decay rate of its band; exc_norm: the fully '
                  'open knot\'s mode weights. Position weights 1, no drift.'],
        'tuning': {'format': 'cymbalis-tuning', 'version': 1, 'applied_by': 'tools/bake_hihat.py',
                   'cymbal': {'output_gain_db': -11.0, 'hit_variation': True, 'hh_tip_open_level': 60.0,
                              'hh_tip_open_tick_db': 4.0, 'hh_ring_floor': 100.0, 'hh_free_ring': False,
                              'hh_tip_modes_db': 0.0, 'hh_max_open': 100.0, 'hh_splash_window_ms': 150.0,
                              'hh_splash_reopen': 25.0}},
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('--out', required=True, help='output bake JSON path')
    ap.add_argument('--preset-dir', default='presets/hihat', help='the hi-hat preset folder, relative to the repo')
    ap.add_argument('--raw-all', action='store_true',
                    help="every knot's raw envelope in the bake (the hats-voice rule's base; default: the closed EDGE's only)")
    args = ap.parse_args()
    use_preset_dir(args.preset_dir)
    global RAW_ALL
    RAW_ALL = args.raw_all
    data = bake()
    os.makedirs(os.path.dirname(os.path.abspath(args.out)), exist_ok=True)
    with open(args.out, 'w') as f:
        f.write(dump_json(data) + '\n')
    print(f'baked {len(data["slots"])} entries, {data["n_modes"]} modes, {len(data["hihat"]["knots"])} knots -> '
          f'{args.out} ({os.path.getsize(args.out) / 1e6:.1f} MB)')


if __name__ == '__main__':
    main()
