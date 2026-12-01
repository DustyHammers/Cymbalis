#!/usr/bin/env python3
"""Add a preset's doublet data to its bake, in place (docs/PORT_MAP.md, live-engine decision 27).

    python3 tools/add_doublets_data.py resources/presets/stine_flat_ride.bake.json \\
        presets/stine/data/stine_flat_ride_doublets.json

The data file (format cymbalis-doublets-1, docs/BASELINE_MANIFEST.md, "Doublet data") lists twin
partners for modes of the preset's bank: each twin's parent mode (`parent_index`, in the bake's mode
order; `parent_hz` to check it), how far from the parent it sits (`split_hz`, the beat rate; the sign
says above or below) and its amplitude against the parent (`ratio`). This tool writes a top-level
`doublets` block into the bake:

  * parent_index, split_hz, ratio: one entry per twin, in the data file's order (the bake's array
    format, with checksums);
  * source: the data file's path and MD5; fitted_on: the engine and bake MD5 the data was fitted on.

The data is checked first: its format, its file name (<bake id>_doublets.json), each parent index
(it exists, and its frequency equals parent_hz within 1e-6 relative), every twin's frequency (no
twin within 0.05 Hz of another mode or twin) and every ratio (in (0, 1]). Anything else is refused.
When the bake's MD5 (without any doublets block) is not the one the data was fitted on, the block is
written anyway and the tool says so: the twins depend only on the modes, which tuning does not change.

Nothing else in the bake changes: no preset is re-baked, and every value outside `doublets` stays as
it is. The tool checks that before writing: the bake parsed before and after must be equal, number for
number, outside `doublets` (every fnv1a64 the same). Run again, it replaces the block.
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
DATA_FORMAT = 'cymbalis-doublets-1'
MIN_GAP_HZ = 0.05     # no twin this close to another mode or twin
PARENT_REL_TOL = 1e-6  # parent_hz against the bake's frequency


def fail(msg):
    raise SystemExit('add_doublets_data: ' + msg)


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


def md5_bytes(data):
    return hashlib.md5(data).hexdigest()


def number(x):
    return not isinstance(x, bool) and isinstance(x, (int, float)) and math.isfinite(x)


def doublets_block(bake, bake_id, data, data_path):
    if data.get('format') != DATA_FORMAT:
        fail(f'{data_path}: format {data.get("format")!r}, not {DATA_FORMAT!r}')
    if data.get('bake_id') not in (None, bake_id):
        fail(f'{data_path}: made for bake {data.get("bake_id")!r}, not {bake_id!r}')
    twins = data.get('twins')
    if not isinstance(twins, list) or not twins:
        fail(f'{data_path}: no twins')
    freq = np.asarray(bake['shared']['freq_hz']['data'], dtype=np.float64)
    n = int(bake['n_modes'])
    if freq.shape != (n,):
        fail(f'the bake has {n} modes but {freq.size} frequencies')
    parents, splits, ratios = [], [], []
    for i, t in enumerate(twins):
        where = f'{data_path}: twin {i}'
        if not isinstance(t, dict):
            fail(f'{where}: not an object')
        p = t.get('parent_index')
        if isinstance(p, bool) or not isinstance(p, int) or not 0 <= p < n:
            fail(f'{where}: parent_index {p!r} is not a mode of the bake (0 .. {n - 1})')
        ph = t.get('parent_hz')
        if not number(ph) or abs(ph / freq[p] - 1.0) > PARENT_REL_TOL:
            fail(f'{where}: parent_hz {ph!r}, but mode {p} is at {freq[p]!r} Hz')
        s = t.get('split_hz')
        if not number(s) or s == 0.0:
            fail(f'{where}: split_hz {s!r} is not a non-zero number')
        r = t.get('ratio')
        if not number(r) or not 0.0 < r <= 1.0:
            fail(f'{where}: ratio {r!r} is not in (0, 1]')
        parents.append(p)
        splits.append(float(s))
        ratios.append(float(r))
    if len(set(parents)) != len(parents):
        fail(f'{data_path}: a mode has two twins (the energy split takes one per parent)')
    # No twin within MIN_GAP_HZ of another mode or another twin.
    twin_hz = freq[parents] + np.asarray(splits)
    for i, f in enumerate(twin_hz):
        gap_modes = np.min(np.abs(freq - f))
        others = np.delete(twin_hz, i)
        gap_twins = np.min(np.abs(others - f)) if others.size else math.inf
        if gap_modes < MIN_GAP_HZ or gap_twins < MIN_GAP_HZ:
            fail(f'{data_path}: twin {i} at {f:.4f} Hz is within {MIN_GAP_HZ} Hz of another '
                 f'{"mode" if gap_modes < MIN_GAP_HZ else "twin"}')
    fitted = data.get('fitted_on') if isinstance(data.get('fitted_on'), dict) else {}
    return {
        'description': 'Doublets (docs/PORT_MAP.md, live-engine decision 27): twin partners for modes of the bank, '
                       'each a second lane for its parent mode at its frequency + split_hz with amplitude ratio to '
                       'its parent; everything else of a twin is its parent\'s. The DOUBLETS tuning value sets how much '
                       'of each ratio a strike plays (0 %: none, and no twin lanes are built).',
        'source': {'path': os.path.relpath(os.path.abspath(data_path), REPO),
                   'md5': md5_bytes(open(data_path, 'rb').read())},
        'fitted_on': fitted,
        'parent_index': enc(np.asarray(parents, dtype=np.int64), integer=True),
        'split_hz': enc(np.asarray(splits, dtype=np.float64)),
        'ratio': enc(np.asarray(ratios, dtype=np.float64)),
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='the bake to add the block to (resources/presets/<id>.bake.json)')
    ap.add_argument('doublets', help='its doublet data (presets/.../<id>_doublets.json)')
    args = ap.parse_args()

    base = os.path.basename(args.bake)
    if not base.endswith('.bake.json'):
        fail(f'{args.bake}: not a <id>.bake.json file')
    bake_id = base[:-len('.bake.json')]
    if os.path.basename(args.doublets) != bake_id + '_doublets.json':
        fail(f'{args.doublets}: the data for bake {bake_id!r} is {bake_id}_doublets.json')
    with open(args.bake) as f:
        before_text = f.read()
    bake = json.loads(before_text)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{args.bake} is not a cymbalis bake')
    if bake.get('hihat'):
        fail(f'{args.bake}: the hi-hat takes no doublets (its knots need their own mapping)')
    with open(args.doublets) as f:
        data = json.load(f)

    block = doublets_block(bake, bake_id, data, args.doublets)
    before = json.loads(before_text)
    replaced = 'doublets' in bake

    # The bake the data was fitted on: its MD5 without any doublets block (the file as it was before
    # the first run, since dump_json writes every bake exactly as it reads).
    plain = {k: v for k, v in bake.items() if k != 'doublets'}
    plain_md5 = md5_bytes((dump_json(plain) + '\n').encode())
    fitted_md5 = block['fitted_on'].get('bake_md5')

    bake['doublets'] = block  # in place when it is there (its position kept), else at the end
    text = dump_json(bake) + '\n'

    # Nothing else changes: parsed before and after, every value outside `doublets` is the same.
    after = json.loads(text)
    keys_before = [k for k in before if k != 'doublets']
    keys_after = [k for k in after if k != 'doublets']
    if keys_before != keys_after:
        fail('refusing to write: the keys outside doublets would change')
    for k in keys_before:
        d = same(before[k], after[k], k)
        if d:
            fail(f'refusing to write: {d} would change')
    if same(after['doublets'], json.loads(json.dumps(block)), 'doublets'):
        fail('refusing to write: the doublets block does not read back as written')
    with open(args.bake, 'w') as f:
        f.write(text)
    t = len(block['ratio']['data'])
    note = ('fitted on this bake' if plain_md5 == fitted_md5 else
            f'NOTE: the data was fitted on another bake (MD5 {fitted_md5}; this one without the block is {plain_md5}): '
            'written anyway, the twins depend only on the modes')
    print(f'{base}: doublets block {"replaced" if replaced else "added"}: {t} twins on {bake["n_modes"]} modes; '
          f'{note}; {len(before_text)} -> {len(text)} bytes of JSON; everything outside doublets unchanged')


if __name__ == '__main__':
    main()
