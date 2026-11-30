#!/usr/bin/env python3
"""Add a preset's noise layer data to its bake, in place (docs/PORT_MAP.md, live-engine decision 27).

    python3 tools/add_noise_data.py resources/presets/stine_flat_ride.bake.json \\
        presets/stine/data/stine_flat_ride_noise.json

The data file (format cymbalis-noise-1, docs/BASELINE_MANIFEST.md, "Noise layer data") holds, per
articulation and capture, the energy per band (the plugin's 22) and 10 ms frame of every SPEAR
partial of the capture (`all`) and of the partials the modal bank drops (`dropped`). This tool
writes a top-level `noise` block into the bake:

  * fmin_hz: 300 (the layer's lowest frequency: below it nearly everything counts as dropped);
  * source: the data file's path and MD5;
  * sets: one per articulation of the data file, keyed by its name, each with its home slot (the
    row whose strike it was captured from), its path (`modal`, `edge` or `own_envelope`: the path
    FastEngine::strike takes for that strike) and its captures in rising velocity, each with
    `capture`, `velocity`, `frame_s`, `dropped` (22 x frames, the bake's array format) and
    `kept_ref` (22: the mean over the first 30 frames, 300 ms, of `all - dropped` for a modal set,
    whose modes carry the kept part only; of `all` for an edge or own-envelope set, whose envelope
    carries each band's whole captured level), and `gain_db` (null: tools/cymbalis_trims
    --noise-gains writes it).

The data is checked first: its format, its file name (<bake id>_noise.json), its band edges
against the plugin's 22, its articulations against this bake's sets, and every array (the shape,
finite and non-negative values). Anything else is refused.

Nothing else in the bake changes: no preset is re-baked, and every value outside `noise` stays
as it is. The tool checks that before writing: the bake parsed before and after must be equal,
number for number, outside `noise` (every fnv1a64 the same). Run again, it replaces the block
(its gains with it: run tools/cymbalis_trims --noise-gains after it, docs/BUILDS.md).
"""
import argparse
import hashlib
import json
import math
import os
import struct
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json, enc  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA_FORMAT = 'cymbalis-noise-1'
N_BANDS = 22
FMIN_HZ = 300.0
FRAME_S = 0.01
KEPT_REF_FRAMES = 30  # 300 ms
# The plugin's bands (plugin/dsp/Tuning.h, excitationBandEdge): edge j at 11404 x 2^((j - 21) / 3) Hz.
BAND_EDGES_HZ = [11404.0 * 2.0 ** ((j - 21) / 3.0) for j in range(N_BANDS + 1)]
# Each preset's sets (bake id -> data articulation -> (home slot, path)). DARK CRASH 18" and the
# hi-hat have no data yet.
_STANDARD = {'bow': ('BOW', 'modal'), 'bell': ('BELL', 'modal'), 'edge': ('EDGE', 'edge')}
SETS = {
    'stine_flat_ride': {'bow': ('BOW', 'modal'), 'edge': ('EDGE', 'edge')},  # no bell: CENTER has no data
    'hammered_thin_ride': _STANDARD,
    'swish': _STANDARD,
    'raven': _STANDARD,
    'paperthin': _STANDARD,
    'azcrash': _STANDARD,
    'crash18': _STANDARD,
    # NOVA RIDE: BOW plays bow_tip, BELL2 bell_tip; BOW2 (bow_shoulder) plays its own envelope data.
    'nova_ride': {'bow': ('BOW', 'modal'), 'bell': ('BELL2', 'modal'), 'edge': ('EDGE', 'edge'),
                  'bow_shoulder': ('BOW2', 'own_envelope')},
}
# The base position a set's home slot must have for its path (FastEngine::strike): the edge path is
# an edge fraction above 0.1; the modal sets' bow at 0.5 (bell fraction 0) and bell at 1.0 (1).
PATH_POSITIONS = {('modal', 'bow'): 0.5, ('modal', 'bell'): 1.0, ('edge', 'edge'): 0.0, ('own_envelope', 'bow_shoulder'): 0.5}


def fail(msg):
    raise SystemExit('add_noise_data: ' + msg)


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


def md5(path):
    with open(path, 'rb') as f:
        return hashlib.md5(f.read()).hexdigest()


def band_array(c, key, frames, where):
    a = c.get(key)
    if not isinstance(a, list) or len(a) != N_BANDS:
        fail(f'{where}.{key}: needs {N_BANDS} bands')
    for b, row in enumerate(a):
        if not isinstance(row, list) or len(row) != frames:
            fail(f'{where}.{key}[{b}]: needs {frames} frames')
        for x in row:
            if isinstance(x, bool) or not isinstance(x, (int, float)):
                fail(f'{where}.{key}[{b}]: not a number')
    arr = np.array(a, dtype=np.float64)
    if not np.all(np.isfinite(arr)):
        fail(f'{where}.{key}: a value is not finite')
    if np.any(arr < 0.0):
        fail(f'{where}.{key}: a value is negative')
    return arr


def noise_block(bake, bake_id, data, data_path):
    sets_for = SETS.get(bake_id)
    if sets_for is None:
        fail(f'no noise sets are defined for bake {bake_id!r} (known: {sorted(SETS)})')
    if data.get('format') != DATA_FORMAT:
        fail(f'{data_path}: format {data.get("format")!r}, not {DATA_FORMAT!r}')
    edges = data.get('bands_hz')
    if not isinstance(edges, list) or len(edges) != N_BANDS + 1:
        fail(f'{data_path}: bands_hz needs {N_BANDS + 1} edges')
    for j, (got, want) in enumerate(zip(edges, BAND_EDGES_HZ)):
        if not isinstance(got, (int, float)) or not math.isfinite(got) or abs(got / want - 1.0) > 1e-5:
            fail(f'{data_path}: band edge {j} is {got!r}, the plugin\'s is {want:.4f} Hz')
    arts = data.get('articulations')
    if not isinstance(arts, dict) or sorted(arts) != sorted(sets_for):
        fail(f'{data_path}: articulations {sorted(arts) if isinstance(arts, dict) else arts!r}; '
             f'bake {bake_id!r} takes {sorted(sets_for)}')
    slots = {s['name']: s for s in bake['slots']}
    sets = {}
    for name, (home, path) in sets_for.items():
        slot = slots.get(home)
        if slot is None:
            fail(f'set {name!r}: the bake has no slot {home!r}')
        want_pos = PATH_POSITIONS[(path, name)]
        if float(slot['position']) != want_pos:
            fail(f'set {name!r}: home slot {home} is at position {slot["position"]}, the {path} path needs {want_pos}')
        if path == 'edge':
            z = bake.get('edge_npz')
            if not isinstance(z, dict) or not z.get('use_velw', True):
                fail(f'set {name!r}: the bake has no NPZ edge data with velw (the edge path)')
        if path == 'own_envelope':
            z = slot.get('envelope_npz')
            if not isinstance(z, dict) or not z.get('use_velw', True):
                fail(f'set {name!r}: home slot {home} has no envelope data of its own (decision 25)')
        caps = arts[name].get('captures') if isinstance(arts[name], dict) else None
        if not isinstance(caps, list) or not caps:
            fail(f'{data_path}: {name} has no captures')
        out = []
        for c in caps:
            where = f'{data_path}: {name} {c.get("capture")!r}'
            v = c.get('velocity')
            if isinstance(v, bool) or not isinstance(v, (int, float)) or not 0.0 < v <= 1.0:
                fail(f'{where}: velocity {v!r} is not in (0, 1]')
            if c.get('frame_s') != FRAME_S:
                fail(f'{where}: frame_s {c.get("frame_s")!r}, not {FRAME_S}')
            frames = c.get('frames')
            if isinstance(frames, bool) or not isinstance(frames, int) or frames < KEPT_REF_FRAMES:
                fail(f'{where}: frames {frames!r} (at least {KEPT_REF_FRAMES})')
            all_ = band_array(c, 'all', frames, where)
            dropped = band_array(c, 'dropped', frames, where)
            if np.any(dropped > all_):
                fail(f'{where}: dropped is above all somewhere')
            head = slice(0, KEPT_REF_FRAMES)
            kept = (all_[:, head] - dropped[:, head]) if path == 'modal' else all_[:, head]
            kept_ref = kept.mean(axis=1)
            out.append({
                'capture': c.get('capture'),
                'velocity': float(v),
                'frame_s': FRAME_S,
                'dropped': enc(dropped),
                'kept_ref': enc(kept_ref),
                'gain_db': None,
            })
        out.sort(key=lambda c: c['velocity'])
        vs = [c['velocity'] for c in out]
        if len(set(vs)) != len(vs):
            fail(f'{data_path}: {name} has two captures at the same velocity')
        sets[name] = {'home_slot': home, 'path': path, 'captures': out}
    return {
        'description': 'Noise layer (docs/PORT_MAP.md, live-engine decision 27): per set and capture, the energy '
                       'per band and 10 ms frame of the partials the modal bank drops, from the capture\'s onset '
                       '(SPEAR units), and each band\'s kept reference over its first 300 ms; gain_db (written by '
                       'tools/cymbalis_trims --noise-gains) turns them into the engine\'s units.',
        'fmin_hz': FMIN_HZ,
        'source': {'path': os.path.relpath(os.path.abspath(data_path), REPO), 'md5': md5(data_path)},
        'sets': sets,
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='the bake to add the block to (resources/presets/<id>.bake.json)')
    ap.add_argument('noise', help='its noise data (presets/.../<id>_noise.json)')
    args = ap.parse_args()

    base = os.path.basename(args.bake)
    if not base.endswith('.bake.json'):
        fail(f'{args.bake}: not a <id>.bake.json file')
    bake_id = base[:-len('.bake.json')]
    if os.path.basename(args.noise) != bake_id + '_noise.json':
        fail(f'{args.noise}: the data for bake {bake_id!r} is {bake_id}_noise.json')
    with open(args.bake) as f:
        before_text = f.read()
    bake = json.loads(before_text)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{args.bake} is not a cymbalis bake')
    if bake.get('hihat'):
        fail(f'{args.bake}: the hi-hat has no noise sets (its knots need their own mapping)')
    with open(args.noise) as f:
        data = json.load(f)

    block = noise_block(bake, bake_id, data, args.noise)
    before = json.loads(before_text)
    replaced = 'noise' in bake
    bake['noise'] = block  # in place when it is there (its position kept), else at the end
    text = dump_json(bake) + '\n'

    # Nothing else changes: parsed before and after, every value outside `noise` is the same.
    after = json.loads(text)
    keys_before = [k for k in before if k != 'noise']
    keys_after = [k for k in after if k != 'noise']
    if keys_before != keys_after:
        fail('refusing to write: the keys outside noise would change')
    for k in keys_before:
        d = same(before[k], after[k], k)
        if d:
            fail(f'refusing to write: {d} would change')
    if same(after['noise'], json.loads(json.dumps(block)), 'noise'):
        fail('refusing to write: the noise block does not read back as written')
    with open(args.bake, 'w') as f:
        f.write(text)
    n_caps = sum(len(s['captures']) for s in block['sets'].values())
    frames = sum(len(c['dropped']['data']) // N_BANDS for s in block['sets'].values() for c in s['captures'])
    print(f'{base}: noise block {"replaced" if replaced else "added"}: '
          + ', '.join(f'{k} -> {s["home_slot"]} ({s["path"]}, {len(s["captures"])} captures)' for k, s in block['sets'].items())
          + f'; {n_caps} captures, {frames} frames; {len(before_text)} -> {len(text)} bytes of JSON; '
          'everything outside noise unchanged')


if __name__ == '__main__':
    main()
