#!/usr/bin/env python3
"""Add a strike with its own modes to a preset's bake, in place (docs/PORT_MAP.md, live-engine decision 35).

    python3 tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json \\
        presets/stine/data/stine_flat_ride_rim_strike.json

The data file (format cymbalis-strike-1, docs/BASELINE_MANIFEST.md, "Strike data") describes one strike
of the preset (20" THIN FLAT RIDE's rim strike, RIM) as the modes it plays: each listed mode's index in the
bake's mode order, its weight at the reference velocity, its role (`main`: rings at the main ring time;
`ring`: at its own `ring_time_s`), the velocity rules and the strike's level. Its reference renders were
made on the preset's BOW entry (position 0.5, BOW's velocity law and attack) with the listed weights in
place of the bank's excitation (every other mode silent) and the listed ring times in place of the bank's.

This tool writes that strike as an entry of its own, at the end of `slots` (named by the data's
`working_name`, articulation id its lower case):

  * a copy of BOW's entry ("copy_of": "BOW", a label), its position, calibration, level trim, velocity
    law, onset gains and skip threshold, without BOW's tuned band gains, onset shifts and attack band
    gains (the strike starts with none of its own);
  * `own_modes`: the listed modes (`indices`) and, per velocity row (0.0 to 1.0 in steps of 0.1), each
    one's coupling weight and ring time. The weight is the data's weight with its velocity rules (the
    ring modes' and the top modes' gains) and the strike's level (`level.gain_db` plus its velocity
    rule) folded in; BOW's velocity law stays the engine's. The engine interpolates the weights in dB and
    the ring times in log between rows, which reproduces the data's rules exactly (each is linear in dB,
    or in log, in the velocity);
  * `tuning.articulations.<id>`: the velocity curve the reference renders were made with (BOW's then,
    `vel_0.6_db` 4.437, `vel_0.3_db` 10.458), as the strike's own starting values.

The velocity rules, per unit of velocity above the data's reference velocity (d = velocity - reference):
the strike's level + level_db_per_unit x d dB, the ring modes' weights + ring_db_per_unit x d dB, every
listed mode at or above 1131 Hz + top_db_per_unit x d dB, and the main ring time x 2^(main_ring_octaves_per_unit
x d). The data's optional `velocity_rules` entry gives them; a rule it leaves out, or a file without the entry
(data versions 1 to 3 of the rim strike), takes the tool's own: 8, 18 and 12 dB and 2 octaves.

The data is checked first: its format, its bake id, its mode count and frequencies (each within 1e-3 Hz of
the bake's), each listed mode (an index of the bank, its frequency the bake's, a known role, a weight
above 0, a ring time above 0 for a ring mode) and that no two are the same, and its `velocity_rules` (an
object, each of the four a finite number, no other key but `note`). Anything else is refused.

Nothing else in the bake changes: the tool checks that the bake parsed before and after is equal, number
for number, outside the entry and its tuning (every fnv1a64 the same). Run again, it replaces both in place.
The skip threshold is BOW's until it is measured for the entry (tools/cymbalis_trims --skip-thresholds,
tools/set_skip_thresholds.py).
"""
import argparse
import copy
import hashlib
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json, enc  # noqa: E402
from add_doublets_data import same  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA_FORMAT = 'cymbalis-strike-1'
FREQ_TOL_HZ = 1e-3            # the data's frequencies against the bake's
VELOCITIES = [round(0.1 * k, 10) for k in range(11)]  # the rows: 0.0 to 1.0
TOP_HZ = 1131.0               # the top gain's modes: at or above this frequency
# The velocity rules a data file without `velocity_rules` (or without one of them) takes: dB, or octaves of
# the main ring time, per unit of velocity above the reference (data versions 1 to 3 were made with these).
VELOCITY_RULES = {'level_db_per_unit': 8.0, 'ring_db_per_unit': 18.0, 'top_db_per_unit': 12.0,
                  'main_ring_octaves_per_unit': 2.0}
SOURCE_ENTRY = 'BOW'          # the entry the reference renders were made on
# The velocity curve the reference renders were made with (BOW's then; docs/TUNING.md): the strike's own.
VELOCITY_CURVE = {'vel_0.6_db': 4.437, 'vel_0.3_db': 10.458}
# BOW's tuned values that the strike does not take (tools/apply_tuning.py's slot keys).
NOT_COPIED = ('excitation_band_gains_db', 'onset_shift', 'attack_band_gains')


def fail(msg):
    raise SystemExit('add_strike_data: ' + msg)


def number(x):
    return not isinstance(x, bool) and isinstance(x, (int, float)) and math.isfinite(x)


def velocity_rules(data, data_path):
    """The four velocity rules: the data's `velocity_rules` where it gives them, else the tool's own."""
    vr = data.get('velocity_rules', {})
    if not isinstance(vr, dict):
        fail(f'{data_path}: velocity_rules is not an object')
    other = sorted(k for k in vr if k not in VELOCITY_RULES and k != 'note')
    if other:
        fail(f'{data_path}: velocity_rules has unknown entries {other} (known: {sorted(VELOCITY_RULES)}, note)')
    rules = dict(VELOCITY_RULES)
    for k in VELOCITY_RULES:
        if k in vr:
            if not number(vr[k]):
                fail(f'{data_path}: velocity_rules.{k} {vr[k]!r} is not a finite number')
            rules[k] = float(vr[k])
    return rules


def rows(bake, data, data_path):
    """The listed modes (rising) and their weights and ring times per velocity row, and the velocity rules."""
    if data.get('format') != DATA_FORMAT:
        fail(f'{data_path}: format {data.get("format")!r}, not {DATA_FORMAT!r}')
    n = int(bake['n_modes'])
    freq = np.asarray(bake['shared']['freq_hz']['data'], dtype=np.float64)
    if data.get('n_modes') != n or len(data.get('freq_hz', [])) != n:
        fail(f'{data_path}: made on {data.get("n_modes")!r} modes, the bake has {n}')
    if not np.allclose(freq, np.asarray(data['freq_hz'], dtype=np.float64), rtol=0.0, atol=FREQ_TOL_HZ):
        fail(f'{data_path}: its modes are not the bake\'s (a frequency differs by more than {FREQ_TOL_HZ} Hz)')
    ref_v = data.get('reference_velocity')
    main_t = data.get('main_ring_time_s_at_reference')
    gain_db = data.get('level', {}).get('gain_db')
    if not (number(ref_v) and 0.0 <= ref_v <= 1.0 and number(main_t) and main_t > 0.0 and number(gain_db)):
        fail(f'{data_path}: reference_velocity, main_ring_time_s_at_reference or level.gain_db missing or out of range')
    modes = data.get('modes')
    if not isinstance(modes, list) or not modes:
        fail(f'{data_path}: no modes')
    listed = {}
    for k, m in enumerate(modes):
        where = f'{data_path}: mode {k}'
        i = m.get('index')
        if isinstance(i, bool) or not isinstance(i, int) or not 0 <= i < n:
            fail(f'{where}: index {i!r} is not a mode of the bake (0 .. {n - 1})')
        if i in listed:
            fail(f'{where}: mode {i} is listed twice')
        if not number(m.get('freq_hz')) or abs(m['freq_hz'] - freq[i]) > FREQ_TOL_HZ:
            fail(f'{where}: freq_hz {m.get("freq_hz")!r}, but mode {i} is at {freq[i]!r} Hz')
        if m.get('role') not in ('main', 'ring'):
            fail(f'{where}: role {m.get("role")!r} is not main or ring')
        if not number(m.get('weight')) or not m['weight'] > 0.0:
            fail(f'{where}: weight {m.get("weight")!r} is not above 0')
        if m['role'] == 'ring' and not (number(m.get('ring_time_s')) and m['ring_time_s'] > 0.0):
            fail(f'{where}: ring_time_s {m.get("ring_time_s")!r} is not above 0')
        listed[i] = m
    rules = velocity_rules(data, data_path)
    level_db, ring_db, top_db, octaves = (rules['level_db_per_unit'], rules['ring_db_per_unit'],
                                          rules['top_db_per_unit'], rules['main_ring_octaves_per_unit'])
    idx = sorted(listed)
    w = np.zeros((len(VELOCITIES), len(idx)))
    t = np.zeros((len(VELOCITIES), len(idx)))
    for r, v in enumerate(VELOCITIES):
        d = v - ref_v
        level = 10.0 ** ((gain_db + level_db * d) / 20.0)  # the strike's level and its velocity rule
        for j, i in enumerate(idx):
            m = listed[i]
            g = m['weight']
            if m['role'] == 'main':
                t[r, j] = main_t * 2.0 ** (octaves * d)
            else:
                t[r, j] = m['ring_time_s']
                g *= 10.0 ** (ring_db * d / 20.0)
            if freq[i] >= TOP_HZ:
                g *= 10.0 ** (top_db * d / 20.0)
            w[r, j] = g * level
    return idx, w, t, sum(1 for m in modes if m['role'] == 'main'), rules


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='the bake to add the entry to (resources/presets/<id>.bake.json)')
    ap.add_argument('data', help='its strike data (presets/.../<id>_<strike>_strike.json)')
    args = ap.parse_args()

    base = os.path.basename(args.bake)
    if not base.endswith('.bake.json'):
        fail(f'{args.bake}: not a <id>.bake.json file')
    bake_id = base[:-len('.bake.json')]
    with open(args.bake) as f:
        before_text = f.read()
    bake = json.loads(before_text)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{args.bake} is not a cymbalis bake')
    if bake.get('hihat'):
        fail(f'{args.bake}: the hi-hat takes no strikes with their own modes')
    if not bake.get('edge_npz'):
        fail(f'{args.bake}: an entry\'s own ring times need the bake\'s edge_npz (each strike carries its whole decay)')
    with open(args.data, 'rb') as f:
        data_bytes = f.read()
    data = json.loads(data_bytes)
    if data.get('bake_id') != bake_id:
        fail(f'{args.data}: made for bake {data.get("bake_id")!r}, not {bake_id!r}')
    name = data.get('working_name')
    if not isinstance(name, str) or not name.isupper() or not name.isalpha():
        fail(f'{args.data}: working_name {name!r} is not an entry name (capital letters)')
    aid = name.lower()

    idx, w, t, n_main, rules = rows(bake, data, args.data)
    slots = bake['slots']
    src = [s for s in slots if s['name'] == SOURCE_ENTRY]
    if len(src) != 1:
        fail(f'{args.bake}: no single {SOURCE_ENTRY} entry to copy')
    src = src[0]
    if src.get('envelope_npz') or src.get('own_modes'):
        fail(f'{args.bake}: {SOURCE_ENTRY} has envelope data or modes of its own')
    if src['position'] != 0.5 or src.get('bow_vp') is not None:
        fail(f'{args.bake}: {SOURCE_ENTRY} is not the entry the reference renders were made on '
             '(position 0.5, the Hertz velocity law)')
    entry = {'name': name, 'articulation': aid, 'copy_of': SOURCE_ENTRY}
    for k, v in src.items():
        if k not in entry and k not in NOT_COPIED and k not in ('articulation', 'copy_of'):
            entry[k] = copy.deepcopy(v)
    entry['own_modes'] = {
        'description': 'Live-engine decision 35 (docs/PORT_MAP.md): the entry\'s own mode weights and ring times. A strike '
                       'couples only the listed modes, each with its weight in place of the bank\'s excitation (the entry\'s '
                       'velocity law, position weight and level act on it as on any strike), and rings each at its ring time '
                       '(s, to -60 dB) in place of the bank\'s; the ring lengths scale them as they scale the bank\'s. Rows are '
                       'velocities: weights interpolate in dB and ring times in log between rows, the end row outside them.',
        'indices': enc(np.asarray(idx, dtype=np.int64), integer=True),
        'velocities': enc(np.asarray(VELOCITIES, dtype=np.float64)),
        'weight': enc(w),
        'ring_time_s': enc(t),
        'source': {'file': os.path.relpath(os.path.abspath(args.data), REPO),
                   'md5': hashlib.md5(data_bytes).hexdigest()},
    }

    before = json.loads(before_text)
    at = [k for k, s in enumerate(slots) if s.get('articulation') == aid or s['name'] == name]
    replaced = bool(at)
    if replaced:
        slots[at[0]] = entry
    else:
        slots.append(entry)
    arts = bake.setdefault('tuning', {}).setdefault('articulations', {})
    arts[aid] = dict(VELOCITY_CURVE)
    text = dump_json(bake) + '\n'

    # Nothing else changes: parsed before and after, every value outside the entry and its tuning is the same.
    after = json.loads(text)
    if list(before) != list(after):
        fail('refusing to write: the bake\'s keys would change')
    for k in before:
        if k in ('slots', 'tuning'):
            continue
        d = same(before[k], after[k], k)
        if d:
            fail(f'refusing to write: {d} would change')
    keep = [s for s in before['slots'] if s['name'] != name]
    if same(keep, [s for s in after['slots'] if s['name'] != name], 'slots'):
        fail('refusing to write: another entry would change')
    bt = {k: v for k, v in before['tuning'].items() if k != 'articulations'}
    if same(bt, {k: v for k, v in after['tuning'].items() if k != 'articulations'}, 'tuning'):
        fail('refusing to write: the tuning block would change outside its articulations')
    ba = {k: v for k, v in before['tuning']['articulations'].items() if k != aid}
    if same(ba, {k: v for k, v in after['tuning']['articulations'].items() if k != aid}, 'tuning.articulations'):
        fail('refusing to write: another articulation\'s tuning would change')
    with open(args.bake, 'w') as f:
        f.write(text)
    own = '' if 'velocity_rules' in data else " (the tool's own)"
    print(f'{base}: entry {name} ({aid}) {"replaced" if replaced else "added"}: {len(idx)} own modes ({n_main} main, '
          f'{len(idx) - n_main} ring) x {len(VELOCITIES)} velocity rows, a copy of {SOURCE_ENTRY} without its tuned band '
          f'gains, onset shifts and attack gains; tuning.articulations.{aid} {VELOCITY_CURVE}; velocity rules per unit '
          f'{rules["level_db_per_unit"]:g} dB level, {rules["ring_db_per_unit"]:g} dB ring, {rules["top_db_per_unit"]:g} dB '
          f'top, {rules["main_ring_octaves_per_unit"]:g} octaves main ring time{own}; '
          f'{len(before_text)} -> {len(text)} bytes of JSON; everything else unchanged')


if __name__ == '__main__':
    main()
