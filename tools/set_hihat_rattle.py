#!/usr/bin/env python3
"""Write the hi-hat's rattle block (hihat.rattle) into 14" HI HATS's bake, its gains calibrated with the plugin's engine.

docs/PORT_MAP.md, live-engine decision 45 ("Hi-hat", "The rattle"): after each stick hit, sparse random micro-hits of the
two cymbals chattering drive a small voice of the hat's own modes. The values per pedal openness are the owner's choice
(version C of the project session's prototype; the cheap voice, D, chosen 2026-12-19). This tool:

  1. picks the voice's modes: in each of the hat's 22 envelope bands, its strongest modes in a soft EDGE strike (the
     closed EDGE knot at 0.3 and the open knots at 0.25, 0.5 and 0.75, each knot's energy normalised, summed) until
     they hold VOICE_SHARE of the band's energy, at least 2 a band, each kept mode's gain the square root of the band's
     energy over the kept modes' (so the band keeps its energy);
  2. writes the block with every gain 1 and measures the rattle under the hit at each openness point with
     `cymbalis_trims --rattle` (TIP at 0.8, 20-300 ms after each of 16 hits, the bake as played);
  3. sets each gain so the level meets its target (the rattle is linear in its gain), writes the block again and
     measures it again: each point within TOLERANCE_DB, or it stops.

    python tools/set_hihat_rattle.py resources/presets/hihat.bake.json --trims build/tools/cymbalis_trims/cymbalis_trims

The rebuild rule (docs/BUILDS.md): after the hi-hat's trims, skip thresholds and geometry block (the rattle plays through
the hat's output gains, which SPACED STEREO spaces by the geometry), before its loudness tables. tools/bake_hihat.py
writes a new bake without it.
"""
import argparse
import json
import os
import subprocess
import sys
import tempfile

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json, enc  # noqa: E402

FORMAT = 'cymbalis-hihat-rattle-1'
# Per openness point: micro-hits per second at the hit's peak, each micro-hit's decay, the rattle's level under the hit.
OPENNESS = [0.0, 0.25, 0.5, 0.787, 1.0]          # CC 0, 32, 64, 100 and 127 / 127
RATE_PER_S = [250.0, 700.0, 1000.0, 300.0, 0.0]
DECAY_S = [0.030, 0.080, 0.080, 0.080, 0.080]
TARGET_DB = [-8.0, -4.0, -1.0, -8.0, -8.0]        # at 1.0 there are no micro-hits; the gain repeats 0.787's
MICRO_VELOCITY = 0.12
BAND_VELOCITY = 0.8                              # each band at the TIP strike's level at this velocity (choice C)
START_S = 0.002
STRENGTH_MIN = 0.3
PHASE_SETS = 4
SEED = 20261219
VOICE_SHARE = 0.6
VOICE_KNOTS = ['edge_closed_v1', 'edge_open_25', 'edge_open_50', 'edge_open_75']
TOLERANCE_DB = 0.5


def arr(o):
    return np.array(o['data'], dtype=float).reshape(o['shape'])


def voice(h):
    band = arr(h['mode_band']).astype(int)
    knots = {k['id']: k for k in h['knots']}
    n = len(band)
    energy = np.zeros(n)
    for kid in VOICE_KNOTS:
        if kid not in knots:
            raise SystemExit(f'hihat: no knot {kid}')
        k = knots[kid]
        e = (arr(k['weights']) * arr(k['stick']).max(axis=1)[band]) ** 2
        energy += e / e.sum()
    modes, gains = [], []
    for b in range(int(h['bands'])):
        idx = np.where(band == b)[0]
        if len(idx) == 0:
            continue
        order = idx[np.argsort(-energy[idx], kind='stable')]
        total = energy[order].sum()
        if not total > 0.0:
            continue
        share = np.cumsum(energy[order]) / total
        keep = min(len(order), max(2, int(np.searchsorted(share, VOICE_SHARE)) + 1))
        kept = np.sort(order[:keep])
        g = float(np.sqrt(total / energy[kept].sum()))
        modes += [int(i) for i in kept]
        gains += [g] * len(kept)
    order = np.argsort(modes)
    return [modes[i] for i in order], [gains[i] for i in order]


def block(modes, gains, gain):
    return {
        'format': FORMAT,
        'description': "The rattle (decision 45): after each stick hit, micro-hits at rate_per_s x e^2 (e the hit's level "
                       'against its peak), each sqrt(e) x uniform(strength_min, 1) x gain x the hit\'s scale, ringing '
                       "the voice's modes as the soft EDGE strike at micro_velocity weights them, each band at the TIP "
                       "strike's level at band_velocity, decaying with exp(-t / decay_s). "
                       'Values linear in openness between the points. Written by tools/set_hihat_rattle.py.',
        'openness': enc(np.array(OPENNESS)),
        'rate_per_s': enc(np.array(RATE_PER_S)),
        'decay_s': enc(np.array(DECAY_S)),
        'gain': enc(np.array(gain)),
        'target_db': enc(np.array(TARGET_DB)),
        'modes': enc(np.array(modes, dtype=float)),
        'mode_gain': enc(np.array(gains)),
        'micro_velocity': MICRO_VELOCITY,
        'band_velocity': BAND_VELOCITY,
        'start_s': START_S,
        'strength_min': STRENGTH_MIN,
        'phase_sets': PHASE_SETS,
        'seed': SEED,
        'voice': {'share': VOICE_SHARE, 'knots': VOICE_KNOTS, 'min_per_band': 2},
    }


def measure(trims, bake):
    with tempfile.TemporaryDirectory() as d:
        path = os.path.join(d, 'bake.json')
        with open(path, 'w') as f:
            f.write(dump_json(bake))
        out = os.path.join(d, 'rattle.json')
        r = subprocess.run([trims, '--bake', path, '--rattle', '--json', out], capture_output=True, text=True)
        if r.returncode != 0:
            raise SystemExit(r.stderr + r.stdout)
        print(r.stdout)
        with open(out) as f:
            return json.load(f)['rattle_db']


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake')
    ap.add_argument('--trims', required=True, help='the built tools/cymbalis_trims')
    a = ap.parse_args()
    with open(a.bake) as f:
        bake = json.load(f)
    h = bake.get('hihat')
    if not h:
        raise SystemExit(f'{a.bake}: not the hi-hat bake (no hihat block)')
    modes, gains = voice(h)
    print(f'voice: {len(modes)} of {len(arr(h["mode_band"]))} modes')
    gain = [1.0] * len(OPENNESS)
    h['rattle'] = block(modes, gains, gain)
    db = measure(a.trims, bake)
    for i, m in enumerate(db):
        gain[i] = gain[i] * 10.0 ** ((TARGET_DB[i] - m) / 20.0) if m is not None else gain[i - 1]
    h['rattle'] = block(modes, gains, gain)
    db = measure(a.trims, bake)
    for i, m in enumerate(db):
        if m is not None and abs(m - TARGET_DB[i]) > TOLERANCE_DB:
            raise SystemExit(f'openness {OPENNESS[i]}: {m:.2f} dB against {TARGET_DB[i]} after calibration')
    with open(a.bake, 'w') as f:
        f.write(dump_json(bake))
    print(f'{a.bake}: hihat.rattle written, gains ' + ', '.join(f'{g:.6g}' for g in gain))


if __name__ == '__main__':
    main()
