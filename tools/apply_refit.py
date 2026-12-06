#!/usr/bin/env python3
"""Write a preset's refit data into its bake, in place (docs/PORT_MAP.md, live-engine decision 29).

    python3 tools/apply_refit.py resources/presets/stine_flat_ride.bake.json \\
        presets/stine/data/stine_flat_ride_refit.json

The data file (format cymbalis-refit-2, docs/BASELINE_MANIFEST.md, "Refit data") holds a new fit of
the preset's bow bank, its strike weights at position 1.0, its edge data and its wander, and the edge
tail. It is checked first against the bake: its format, its file name (<bake id>_refit.json), the mode
count, every mode's frequency (within 1e-3 Hz of freq_hz) and the edge data's velocity rows. Anything
else is refused: the data is never adapted to another bank.

The tool writes, and changes nothing else:

  * shared.exc_norm and shared.t60_s from bow, and shared.mode_step_re / mode_step_im from the ring
    times, as the bake derives them: exp(-ln 1000 / (t60 x SR)) x exp(2 pi i f / SR). A bow marked
    "unchanged" (its values in the file for the layout's sake, rounded) is checked against the bake
    (within 1e-5 relative) and the bake's own values stay;
  * shared.drift_hz from wander.drift_hz;
  * shared.bell_weight from bell.bell_weight, or centre.bell_weight on a flat ride (marked "unchanged":
    checked, and the bake's own stays);
  * edge_npz.velw, velw_normalize and rms_correction from edge;
  * edge_npz.envelopes times edge.envelope_scale where the file has it (one factor per velocity row and
    band; the shapes are untouched), and edge_npz.envelope_scale_applied, the record of those factors with
    the data file's path and MD5. A bake that already carries factors (its record; or, on a bake this tool
    wrote before it kept the record, the factors of the data file its edge_tail.source names, checked by
    its MD5) has them divided out first; where they are the file's own, the envelopes stay as they are;
  * edge_npz.envelopes times 10^(gain/20) where the file has edge.envelope_gain_db (a gain over time, in
    dB per frame, on the velocity rows and bands it names; every other row and band stays), checked against
    the bake (its frame_dur_s, its frame count, the row and band indices), and edge_npz.envelope_gain_applied,
    the record of that gain with the data file's path and MD5. Applied once, like the factors: a gain the
    bake's record carries is divided out first, and where it is the file's own the envelopes stay as they are;
  * the edge_tail block (the engine's per-mode gain over time inside each envelope band of an edge
    strike): start_s, times_s and ln_gain (rows x snapshots x modes), with the data file's path and MD5;
  * tuning values, in the bake's tuning block as tools/apply_tuning.py writes them (a value equal to the
    bake's own drops out of the block): the cymbal's wander (wander.tuning), the build-up weights
    (buildup.tuning_cymbal), the stick click (stick_click.tuning_articulations) and DOUBLETS
    (doublets_tuning.tuning_articulations, doublets_pct only; like tools/apply_tuning.py, only on a bake
    with a doublets block, so tools/add_doublets_data.py runs first);
  * the attack band gains and attack time of the bell (bell.attack, or centre.attack) and of the bow
    (bow.attack), into slots[].attack_band_gains of the slots each names, as tools/apply_tuning.py stores
    them; a slot whose values are already these is left as it is.

The file's wander_more_top (an alternative the owner has not chosen) is never applied. The doublets
block and every other field stay as they are: the tool checks that before writing (the bake parsed
before and after must be equal, number for number, outside the fields above). Run again, it gives the
same bake: the envelope factors and the envelope gain are applied once, whatever the bake carried before.
"""
import argparse
import datetime
import hashlib
import json
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply_tuning as at  # noqa: E402
from bake_preset import dump_json, enc  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA_FORMAT = 'cymbalis-refit-2'
FREQ_TOL_HZ = 1e-3
VEL_TOL = 1e-9
UNCHANGED_RTOL = 1e-5  # a bank marked unchanged: its rounded copy in the data file against the bake
TAIL_BOUND = math.log(20.0)  # the loader's bound on a tail gain (26 dB either way)
ENV_RECORD = 'envelope_scale_applied'  # edge_npz: the envelope factors applied, with their data file
GAIN_RECORD = 'envelope_gain_applied'  # edge_npz: the envelope gain over time applied, with its data file
GAIN_BOUND_DB = 20.0 * math.log10(20.0)  # an envelope gain within the tail's bound (26 dB either way)
FRAME_TOL_S = 1e-12
NOTES = []  # what apply() found, for the report


def fail(msg):
    raise SystemExit('apply_refit: ' + msg)


def bits(x):
    return struct.pack('<d', x) if isinstance(x, float) else x


def same(a, b, where):
    """a == b with every number compared bit for bit; the first difference's path, or None."""
    if isinstance(a, dict) and isinstance(b, dict):
        if list(a) != list(b):
            return where + ' (keys)'
        for k in a:
            d = same(a[k], b[k], f'{where}.{k}')
            if d:
                return d
        return None
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return where + ' (length)'
        for i, (x, y) in enumerate(zip(a, b)):
            d = same(x, y, f'{where}[{i}]')
            if d:
                return d
        return None
    if type(a) is not type(b) or bits(a) != bits(b):
        return where
    return None


def arr(o):
    return np.asarray(o['data'], dtype=np.float64).reshape(o['shape'])


def vec(name, v, n=None, finite=True):
    a = np.asarray(v, dtype=np.float64)
    if n is not None and a.shape != n:
        fail(f'{name}: shape {a.shape}, expected {n}')
    if finite and not np.all(np.isfinite(a)):
        fail(f'{name}: not finite')
    return a


def number(name, v, lo, hi):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or not lo <= v <= hi:
        fail(f'{name}: {v!r} is not in {lo:g} to {hi:g}')
    return float(v)


def source_of(path):
    return {'path': os.path.relpath(os.path.abspath(path), REPO),
            'md5': hashlib.md5(open(path, 'rb').read()).hexdigest()}


def same_factors(a, b):
    """Two sets of envelope factors (None: none, all 1) equal, bit for bit."""
    if a is None or b is None:
        return a is None and b is None
    return a.shape == b.shape and bool(np.all(a == b))


def carried_scale(bake, z, env_shape):
    """The envelope factors the bake already carries (None: none) and where that comes from.

    The bake's record (ENV_RECORD) if it has one. A bake this tool wrote before it kept the record has
    edge_tail.source, the data file it was written from: its edge.envelope_scale, the file checked by its
    MD5. A bake the tool has not written carries none."""
    rec = z.get(ENV_RECORD)
    if rec is not None:
        f = arr(rec['factors'])
        if f.shape != (env_shape[0], env_shape[2]):
            fail(f'edge_npz.{ENV_RECORD}: shape {f.shape}, the envelopes have {env_shape[0]} rows x {env_shape[2]} bands')
        return f, f'the bake\'s record, from {rec["source"]["path"]}'
    tail = bake.get('edge_tail')
    if not tail:
        return None, 'none (no refit written before)'
    src = tail.get('source') or {}
    path = os.path.join(REPO, src.get('path', ''))
    if not src.get('path') or not os.path.isfile(path):
        fail(f'the bake has an edge tail from {src.get("path")!r}, which is not here: the envelope factors it '
             'carries cannot be known')
    if hashlib.md5(open(path, 'rb').read()).hexdigest() != src.get('md5'):
        fail(f'{src["path"]} is not the file the bake\'s edge tail was written from (MD5 differs): the envelope '
             'factors it carries cannot be known')
    with open(path) as f:
        old = json.load(f).get('edge', {}).get('envelope_scale')
    if old is None:
        return None, f'none ({src["path"]} has no envelope_scale)'
    o = vec(f'{src["path"]} edge.envelope_scale', old, (env_shape[0], env_shape[2]))
    return o, f'{src["path"]} (the bake\'s edge tail source)'


def gain_of(name, g, z, env_shape):
    """An envelope gain over time (edge.envelope_gain_db, or the bake's record of one), checked against the bake's
    envelopes: (rows, bands, gain_db as rows x frames x bands, in dB)."""
    def indices(key, n):
        v = g.get(key)
        if not isinstance(v, list) or not v or any(isinstance(i, bool) or not isinstance(i, int) or not 0 <= i < n
                                                    for i in v) or len(set(v)) != len(v):
            fail(f'{name}.{key}: {v!r} is not a list of distinct indices below {n}')
        return list(v)
    rows = indices('rows', env_shape[0])
    bands = indices('bands', env_shape[2])
    fd = g.get('frame_dur_s')
    if isinstance(fd, bool) or not isinstance(fd, (int, float)) or abs(fd - float(z['frame_dur_s'])) > FRAME_TOL_S:
        fail(f'{name}.frame_dur_s: {fd!r}, the envelopes\' frames are {z["frame_dur_s"]!r} s')
    if g.get('n_frames') != env_shape[1]:
        fail(f'{name}.n_frames: {g.get("n_frames")!r}, the envelopes have {env_shape[1]} frames')
    gain = g['gain_db']
    db = arr(gain) if isinstance(gain, dict) else vec(f'{name}.gain_db', gain)
    if db.shape != (len(rows), env_shape[1], len(bands)) or not np.all(np.isfinite(db)):
        fail(f'{name}.gain_db: shape {db.shape}, expected {(len(rows), env_shape[1], len(bands))} and finite')
    if np.max(np.abs(db)) > GAIN_BOUND_DB:
        fail(f'{name}.gain_db: a gain beyond {GAIN_BOUND_DB:.1f} dB')
    return rows, bands, db


def same_gain(a, b):
    """Two envelope gains (None: none) equal, bit for bit."""
    if a is None or b is None:
        return a is None and b is None
    return a[0] == b[0] and a[1] == b[1] and a[2].shape == b[2].shape and bool(np.all(a[2] == b[2]))


def gain_times(env, gain, divide=False):
    """env with gain applied (or divided out): each named row's named bands times 10^(gain_db/20), frame by frame."""
    rows, bands, db = gain
    env = env.copy()
    for i, r in enumerate(rows):
        f = 10.0 ** (db[i] / 20.0)
        env[r][:, bands] = env[r][:, bands] / f if divide else env[r][:, bands] * f
    return env


def apply(bake, bake_id, data, data_path):
    """The refit into bake (a parsed bake, changed in place); the fields written, for the check and the report."""
    if data.get('format') != DATA_FORMAT:
        fail(f'{data_path}: format {data.get("format")!r}, not {DATA_FORMAT!r}')
    if data.get('bake_id') != bake_id:
        fail(f'{data_path}: made for bake {data.get("bake_id")!r}, not {bake_id!r}')
    if bake.get('hihat'):
        fail('the hi-hat takes no refit')
    sh, z = bake['shared'], bake.get('edge_npz')
    if not z:
        fail('the bake has no edge envelope data')
    n = int(bake['n_modes'])
    if data.get('n_modes') != n:
        fail(f'the data has {data.get("n_modes")!r} modes, the bake {n}')
    freq = arr(sh['freq_hz'])
    dfreq = vec('freq_hz', data['freq_hz'], (n,))
    if freq.shape != (n,) or np.max(np.abs(freq - dfreq)) >= FREQ_TOL_HZ:
        fail(f'mode frequencies differ from the data\'s by up to {np.max(np.abs(freq - dfreq)):.3g} Hz: '
             'not the bank the data was fitted on')
    vels = arr(z['velocities'])
    dv = vec('edge.velocities', data['edge']['velocities'])
    if vels.shape != dv.shape or np.max(np.abs(vels - dv)) >= VEL_TOL:
        fail(f'the edge velocity rows differ: bake {vels.tolist()}, data {dv.tolist()}')
    nv = vels.size
    sr = float(bake['sample_rate'])
    written = []

    def put(where, key, value):
        where[key] = value
        written.append(key)

    # The bow bank, its ring times and per-sample steps (a bank marked unchanged: the bake's own, checked).
    bow = data['bow']
    exc = vec('bow.exc_norm', bow['exc_norm'], (n,))
    t60 = vec('bow.t60_s', bow['t60_s'], (n,))
    if np.any(t60 <= 0.0):
        fail('bow.t60_s: a ring time is not above 0')
    if bow.get('unchanged'):
        if not (np.allclose(exc, arr(sh['exc_norm']), rtol=UNCHANGED_RTOL, atol=0.0)
                and np.allclose(t60, arr(sh['t60_s']), rtol=UNCHANGED_RTOL, atol=0.0)):
            fail('bow is marked unchanged but differs from the bake')
    else:
        st = np.exp(-np.log(1000.0) / (t60 * sr)) * np.exp(2j * np.pi * freq / sr)
        put(sh, 'exc_norm', enc(exc))
        put(sh, 't60_s', enc(t60))
        put(sh, 'mode_step_re', enc(st.real))
        put(sh, 'mode_step_im', enc(st.imag))
    wander = data['wander']
    put(sh, 'drift_hz', enc(vec('wander.drift_hz', wander['drift_hz'], (n,))))
    pos = data.get('bell') or data.get('centre')
    if not pos or ('bell' in data and 'centre' in data):
        fail('the data needs one of bell and centre')
    bw = vec('bell_weight', pos['bell_weight'], (n,))
    if pos.get('unchanged'):
        if not np.allclose(bw, arr(sh['bell_weight']), rtol=UNCHANGED_RTOL, atol=0.0):
            fail('bell is marked unchanged but differs from the bake')
    else:
        put(sh, 'bell_weight', enc(bw))

    # The edge data.
    e = data['edge']
    velw = vec('edge.velw', e['velw'], (nv, n))
    if np.any(velw < 0.0):
        fail('edge.velw: a weight below 0')
    if not isinstance(e.get('velw_normalize'), bool):
        fail('edge.velw_normalize must be true or false')
    put(z, 'velw', enc(velw))
    put(z, 'velw_normalize', e['velw_normalize'])
    rms = vec('edge.rms_correction', e['rms_correction'], arr(z['rms_correction']).shape)
    put(z, 'rms_correction', enc(rms))
    env_shape = tuple(z['envelopes']['shape'])
    scale = None
    if 'envelope_scale' in e:
        scale = vec('edge.envelope_scale', e['envelope_scale'], (env_shape[0], env_shape[2]))
        if np.any(scale <= 0.0):
            fail('edge.envelope_scale: a factor not above 0')
    gain = gain_of('edge.envelope_gain_db', e['envelope_gain_db'], z, env_shape) if 'envelope_gain_db' in e else None
    carried, carried_from = carried_scale(bake, z, env_shape)
    rec = z.get(GAIN_RECORD)
    carried_gain = gain_of(f'edge_npz.{GAIN_RECORD}', rec, z, env_shape) if rec is not None else None
    if not (same_factors(carried, scale) and same_gain(carried_gain, gain)):
        env = arr(z['envelopes'])
        if carried_gain is not None:
            env = gain_times(env, carried_gain, divide=True)
        if carried is not None:
            env = env / carried[:, None, :]
        if scale is not None:
            env = env * scale[:, None, :]
        if gain is not None:
            env = gain_times(env, gain)
        put(z, 'envelopes', enc(env))
    if scale is not None:
        put(z, ENV_RECORD, {
            'description': 'The factors tools/apply_refit.py applied to envelopes (velocity rows x bands), from the '
                           'data file named; divided out before a later run applies its own.',
            'source': source_of(data_path),
            'factors': enc(scale),
        })
    elif ENV_RECORD in z:
        del z[ENV_RECORD]
        written.append(ENV_RECORD + ' (removed)')
    if gain is not None:
        put(z, GAIN_RECORD, {
            'description': 'The gain over time tools/apply_refit.py applied to envelopes (in dB; gain_db is rows x '
                           'frames x bands, on the velocity rows and bands named), from the data file named; '
                           'divided out before a later run applies its own.',
            'source': source_of(data_path),
            'rows': gain[0],
            'bands': gain[1],
            'frame_dur_s': float(e['envelope_gain_db']['frame_dur_s']),
            'n_frames': env_shape[1],
            'gain_db': enc(gain[2]),
        })
    elif GAIN_RECORD in z:
        del z[GAIN_RECORD]
        written.append(GAIN_RECORD + ' (removed)')
    NOTES.append(f'envelope factors the bake carried: {carried_from}')
    NOTES.append('envelope gain the bake carried: ' + (f'the bake\'s record, from {rec["source"]["path"]}'
                                                       if rec is not None else 'none'))

    # The edge tail.
    t = data['edge_tail']
    start = number('edge_tail.start_s', t['start_s'], 0.0, 60.0)
    times = vec('edge_tail.times_s', t['times_s'])
    if times.ndim != 1 or times.size == 0 or not np.all(np.diff(np.concatenate([[start], times])) > 0.0):
        fail('edge_tail.times_s: the snapshot times must rise, each after start_s')
    ln = vec('edge_tail.ln_gain', t['ln_gain'], (nv, times.size, n))
    if np.max(np.abs(ln)) > TAIL_BOUND:
        fail(f'edge_tail.ln_gain: a gain beyond {TAIL_BOUND:.3f} (26 dB)')
    tail = {
        'description': 'The edge tail (docs/PORT_MAP.md, live-engine decision 29): per edge velocity row, snapshot '
                       'and mode, ln of an amplitude gain on the band envelope of a strike that plays edge_npz. A '
                       'row\'s value is 0 up to start_s, linear from 0 to its first snapshot and between snapshots, '
                       'held after the last; a strike mixes its coupling\'s two velw rows, each row\'s gain with that '
                       'row\'s weight.',
        'source': source_of(data_path),
        'start_s': start,
        'times_s': enc(times),
        'ln_gain': enc(ln),
    }
    put(bake, 'edge_tail', tail)

    # Tuning values, as tools/apply_tuning.py keeps them: in the tuning block where they differ from the
    # bake's own.
    own = at.own_values(bake)
    ids = {at.articulation_id(s): i for i, s in enumerate(bake['slots'])}
    cymbal_vals = dict(wander['tuning'])
    cymbal_vals.update((data.get('buildup') or {}).get('tuning_cymbal', {}))
    art_vals = (data.get('stick_click') or {}).get('tuning_articulations', {})
    dbl_vals = (data.get('doublets_tuning') or {}).get('tuning_articulations', {})
    block = bake.get('tuning')
    if (cymbal_vals or art_vals or dbl_vals) and not block:
        fail('the bake has no tuning block to keep these values in')
    for key, v in cymbal_vals.items():
        if key not in at.CYMBAL_KEYS:
            fail(f'unknown cymbal tuning value {key!r}')
        v = number(key, v, 0.0 if key != 'wander_rate_hz' else 1e-9, 1e6)
        cym = block.setdefault('cymbal', {})
        if v == own.get(key):
            cym.pop(key, None)
        else:
            cym[key] = v
        written.append(f'tuning.cymbal.{key}')
    for aid, vals in art_vals.items():
        if aid not in ids:
            fail(f'the bake has no articulation {aid!r} (it has {sorted(ids)})')
        stick = at.own_stick(bake['slots'][ids[aid]])
        arts = block.setdefault('articulations', {})
        cur = arts.setdefault(aid, {})
        for key, v in vals.items():
            if key not in at.STICK_KEYS:
                fail(f'{aid}.{key}: only stick click values are taken from the refit')
            lo, hi = at.STICK_KEYS[key][1]
            v = number(f'{aid}.{key}', v, lo, hi)
            if v == stick.get(key):
                cur.pop(key, None)
            else:
                cur[key] = v
            written.append(f'tuning.articulations.{aid}.{key}')
        if not cur:
            arts.pop(aid)
    # DOUBLETS per articulation (doublets_tuning), as tools/apply_tuning.py takes it: only on a bake with a
    # doublets block (the plugin refuses the value without one), 0 % its own value.
    if dbl_vals and not (bake.get('doublets') and not bake.get('hihat')):
        fail('doublets_tuning: the bake has no doublets block (write it first: tools/add_doublets_data.py)')
    for aid, vals in dbl_vals.items():
        if aid not in ids:
            fail(f'the bake has no articulation {aid!r} (it has {sorted(ids)})')
        arts = block.setdefault('articulations', {})
        cur = arts.setdefault(aid, {})
        for key, v in vals.items():
            if key != at.DOUBLETS_KEY:
                fail(f'{aid}.{key}: only {at.DOUBLETS_KEY} is taken from doublets_tuning')
            v = number(f'{aid}.{key}', v, 0.0, at.DOUBLETS_MAX)
            if v == 0.0:
                cur.pop(key, None)
            else:
                cur[key] = v
            written.append(f'tuning.articulations.{aid}.{key}')
        if not cur:
            arts.pop(aid)

    # The attack band gains and time of the bell (or centre) and of the bow, with their slots.
    for label, attack in ((('bell' if 'bell' in data else 'centre') + '.attack', pos.get('attack')),
                          ('bow.attack', data['bow'].get('attack'))):
        if attack:
            write_attack(bake, label, attack, data_path, written)
    return written


def write_attack(bake, label, attack, data_path, written):
    """One attack entry (bell.attack, centre.attack or bow.attack) into slots[].attack_band_gains of the
    slots it names; its articulations, where it lists them, must be those slots'."""
    edges = [float(x) for x in attack['band_edges_hz']]
    if len(edges) != at.N_BANDS + 1 or any(abs(a - b) > 1e-6 for a, b in zip(edges, at.BAND_EDGES_HZ)):
        fail(f'{label}.band_edges_hz are not the tuning\'s 22 bands')
    gains = [number('attack_band_gains_db', g, at.ATTACK_MIN_DB, at.ATTACK_MAX_DB) for g in attack['gains_db']]
    soft = [number('attack_band_gains_db_soft', g, at.ATTACK_MIN_DB, at.ATTACK_MAX_DB) for g in attack['gains_db_soft']]
    if len(gains) != at.N_BANDS or len(soft) != at.N_BANDS:
        fail(f'{label}: 22 gains per layer')
    ms = number('attack_time_ms', attack['time_ms'], at.ATTACK_MIN_MS, at.ATTACK_MAX_MS)
    names = {s['name']: s for s in bake['slots']}
    aids = attack.get('articulations')
    if aids is not None and len(aids) != len(attack['slots']):
        fail(f'{label}: one articulation per slot')
    for k, name in enumerate(attack['slots']):
        aid = aids[k] if aids is not None else None
        if name not in names or (aid is not None and at.articulation_id(names[name]) != aid):
            fail(f'{label}: no slot {name!r}' + (f' with articulation {aid!r}' if aid is not None else ''))
        slot = names[name]
        old = slot.get(at.SLOT_ATTACK_KEY)
        if old and old.get('band_edges_hz') == edges and old.get('gains_db') == gains \
                and old.get('gains_db_soft') == soft and old.get('time_ms') == ms:
            continue  # these values already
        slot[at.SLOT_ATTACK_KEY] = {'band_edges_hz': edges, 'gains_db': gains, 'gains_db_soft': soft,
                                    'time_ms': ms, 'set_by': 'tools/apply_refit.py from ' + os.path.basename(data_path)}
        written.append(f'slots.{name}.{at.SLOT_ATTACK_KEY}')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='the bake (resources/presets/<id>.bake.json)')
    ap.add_argument('refit', help='its refit data (presets/<folder>/data/<id>_refit.json)')
    ap.add_argument('--out', help='write here instead of in place')
    args = ap.parse_args()

    base = os.path.basename(args.bake)
    if not base.endswith('.bake.json'):
        fail(f'{args.bake}: not a <id>.bake.json file')
    bake_id = base[:-len('.bake.json')]
    if os.path.basename(args.refit) != bake_id + '_refit.json':
        fail(f'{args.refit}: the data for bake {bake_id!r} is {bake_id}_refit.json')
    with open(args.bake) as f:
        before_text = f.read()
    bake = json.loads(before_text)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{args.bake} is not a cymbalis bake')
    with open(args.refit) as f:
        data = json.load(f)
    written = apply(bake, bake_id, data, args.refit)
    text = dump_json(bake) + '\n'

    # Nothing else changes: parsed before and after, every value outside the written fields is the same.
    before, after = json.loads(before_text), json.loads(text)
    keep = {'shared': {'exc_norm', 't60_s', 'mode_step_re', 'mode_step_im', 'drift_hz', 'bell_weight'},
            'edge_npz': {'velw', 'velw_normalize', 'rms_correction', 'envelopes', ENV_RECORD, GAIN_RECORD}}
    for k in before:
        if k in ('edge_tail', 'tuning'):
            continue
        if k not in after:
            fail(f'refusing to write: {k} would go')
        if k in keep:
            for kk in before[k]:
                if kk not in keep[k]:
                    d = same(before[k][kk], after[k][kk], f'{k}.{kk}')
                    if d:
                        fail(f'refusing to write: {d} would change')
        elif k == 'slots':
            for i, (sa, sb) in enumerate(zip(before[k], after[k])):
                for kk in set(sa) | set(sb):
                    if kk != at.SLOT_ATTACK_KEY and same(sa.get(kk), sb.get(kk), kk):
                        fail(f'refusing to write: slots[{i}].{kk} would change')
        else:
            d = same(before[k], after[k], k)
            if d:
                fail(f'refusing to write: {d} would change')
    tb, ta = before.get('tuning') or {}, after.get('tuning') or {}
    for k in tb:
        if k not in ('cymbal', 'articulations') and same(tb[k], ta.get(k), f'tuning.{k}'):
            fail(f'refusing to write: tuning.{k} would change')
    out = args.out or args.bake
    with open(out, 'w') as f:
        f.write(text)
    ln = bake['edge_tail']['ln_gain']['shape']
    print(f'{base}: refit from {os.path.basename(args.refit)} ({data.get("preset")}, data version '
          f'{data.get("data_version")}): {len(written)} fields; edge tail {ln[0]} rows x {ln[1]} snapshots x {ln[2]} modes; '
          f'tuning cymbal {json.dumps((bake.get("tuning") or {}).get("cymbal"))}; '
          f'{len(before_text)} -> {len(text)} bytes of JSON -> {out}')
    print('  written: ' + ', '.join(written))
    for note in NOTES:
        print('  ' + note)


if __name__ == '__main__':
    main()
