#!/usr/bin/env python3
"""Write 20" 13" 9" PRIMAL STACK's rows data into its part bakes, in place (docs/PORT_MAP.md, live-engine
decisions 38 to 40; docs/BUILDS.md, "PRIMAL STACK").

    python3 tools/add_stack_rows.py presets/primal_stack/data/primal_stack_rows.json \\
        resources/presets/primal_stack_china_tip.bake.json resources/presets/primal_stack_china_edge.bake.json \\
        resources/presets/primal_stack_hats_tip.bake.json resources/presets/primal_stack_hats_edge.bake.json \\
        resources/presets/primal_stack_chime.bake.json

PRIMAL STACK's rows data names five part bakes, each piece's TIP and EDGE as captured; tools/merge_stack_part.py
then makes each of the china's and the hats' two into one part (docs/BUILDS.md, "PRIMAL STACK"; live-engine
decision 42).

The rows data (format cymbalis-stack-rows-1, docs/BASELINE_MANIFEST.md, "PRIMAL STACK") names the preset's
pieces (CHINA, HATS, CHIME), their parts (one bake each) and its six rows. Each bake is named
<preset>_<part>.bake.json; the tool writes, into each:

  * a top-level `stack` block: the preset, the part and its piece, the pitch the share and noise data are at
    (`data_pitch_semitones`, the piece's default), whether the piece has noise, the output gain the noise data
    was measured at (`noise_output_gain_db`, the bake's own), the band edges and the data file's MD5;
  * a `stack_row` block on each entry a row plays: the row's label and slot; for a round-robin row
    (`round_robin` true) its captures, each with its envelope velocity row (`velocity`), `gain_db`, `mode_share`
    (frames x 22 bands) and `noise_rms` (frames x 22 bands, where the piece has noise); for another row its
    `gain_db`;
  * in its tuning block's `cymbal` values: the piece's `pitch_semitones`, and `noise_level_db` where the piece
    has noise.

The data is checked first: its format, preset, pieces and parts, every row (a known part and an entry of its
bake; a round-robin row's entry an NPZ envelope strike), each capture's velocity one of the part's
`edge_npz.velocities`, the frame and band counts, every value finite, each share in 0..1 and each noise value
0 or more. Anything else is refused.

Nothing else in the bake changes: the tool checks that the bake parsed before and after is equal, number for
number, outside the blocks it writes. A bake that already has a `stack` block is refused: run it once, on a
copy of the base bake (docs/BUILDS.md).
"""
import argparse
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
DATA_FORMAT = 'cymbalis-stack-rows-1'
PART_FORMAT = 'cymbalis-stack-part-1'
BANDS = 22
PITCH_RANGE = (-12.0, 12.0)    # pitch_semitones (docs/TUNING.md, "PITCH")
NOISE_RANGE = (-24.0, 6.0)     # noise_level_db (docs/TUNING.md, "NOISE LEVEL")


def fail(msg):
    raise SystemExit('add_stack_rows: ' + msg)


def number(x):
    return not isinstance(x, bool) and isinstance(x, (int, float)) and math.isfinite(x)


def table(t, where, lo, hi):
    """A frames x 22 table: its frame length and data, checked."""
    if not isinstance(t, dict) or not number(t.get('frame_dur_s')) or not t['frame_dur_s'] > 0.0:
        fail(f'{where}: frame_dur_s missing or not above 0')
    a = t.get('data')
    if not isinstance(a, list) or not a or any(not isinstance(r, list) or len(r) != BANDS for r in a):
        fail(f'{where}: data must be frames x {BANDS} bands, at least one frame')
    if any(not number(x) for r in a for x in r):
        fail(f'{where}: a value is not a finite number')
    a = np.asarray(a, dtype=np.float64)
    if a.min() < lo or (hi is not None and a.max() > hi):
        fail(f'{where}: values must lie in {lo} to {hi if hi is not None else "any"} ({a.min()!r} .. {a.max()!r})')
    return float(t['frame_dur_s']), a


def check_data(data, path):
    if data.get('format') != DATA_FORMAT:
        fail(f'{path}: format {data.get("format")!r}, not {DATA_FORMAT!r}')
    preset = data.get('preset')
    if not isinstance(preset, str) or not preset:
        fail(f'{path}: no preset id')
    edges = data.get('band_edges_hz')
    if not isinstance(edges, list) or len(edges) != BANDS + 1 or not all(number(x) for x in edges) \
            or any(b <= a for a, b in zip(edges, edges[1:])):
        fail(f'{path}: band_edges_hz must be {BANDS + 1} rising numbers')
    parts = data.get('parts')
    if not isinstance(parts, dict) or not parts:
        fail(f'{path}: no parts')
    piece_of = {}
    for p in data.get('pieces', []):
        if not isinstance(p.get('id'), str) or not isinstance(p.get('parts'), list) or not p['parts']:
            fail(f'{path}: a piece without an id or parts')
        if not number(p.get('pitch_semitones')) or not PITCH_RANGE[0] <= p['pitch_semitones'] <= PITCH_RANGE[1]:
            fail(f'{path}: piece {p["id"]}: pitch_semitones {p.get("pitch_semitones")!r} outside {PITCH_RANGE}')
        if not isinstance(p.get('noise'), bool):
            fail(f'{path}: piece {p["id"]}: noise must be true or false')
        if p['noise'] and (not number(p.get('noise_level_db'))
                           or not NOISE_RANGE[0] <= p['noise_level_db'] <= NOISE_RANGE[1]):
            fail(f'{path}: piece {p["id"]}: noise_level_db {p.get("noise_level_db")!r} outside {NOISE_RANGE}')
        for q in p['parts']:
            if q not in parts:
                fail(f'{path}: piece {p["id"]} names part {q!r}, which the data does not list')
            if q in piece_of:
                fail(f'{path}: part {q!r} is in two pieces')
            piece_of[q] = p
    if sorted(piece_of) != sorted(parts):
        fail(f'{path}: every part must be in exactly one piece')
    rows = data.get('rows')
    if not isinstance(rows, list) or not rows:
        fail(f'{path}: no rows')
    slots = set()
    for r in rows:
        where = f'{path}: row {r.get("label")!r}'
        if r.get('part') not in parts:
            fail(f'{where}: unknown part {r.get("part")!r}')
        if r.get('piece') != piece_of[r['part']]['id']:
            fail(f'{where}: piece {r.get("piece")!r}, but its part is in {piece_of[r["part"]]["id"]!r}')
        if not isinstance(r.get('slot'), int) or isinstance(r['slot'], bool) or not 0 <= r['slot'] < 6 \
                or r['slot'] in slots:
            fail(f'{where}: slot {r.get("slot")!r} is not a free row 0..5')
        slots.add(r['slot'])
        if not isinstance(r.get('entry'), str) or not isinstance(r.get('label'), str):
            fail(f'{where}: entry or label missing')
        if not isinstance(r.get('round_robin'), bool):
            fail(f'{where}: round_robin must be true or false')
        if r['round_robin']:
            caps = r.get('captures')
            if not isinstance(caps, list) or not caps:
                fail(f'{where}: a round-robin row needs captures')
            for k, c in enumerate(caps):
                w = f'{where} capture {k}'
                if not number(c.get('velocity')) or not 0.0 < c['velocity'] <= 1.0:
                    fail(f'{w}: velocity {c.get("velocity")!r} not in (0, 1]')
                if not number(c.get('gain_db')):
                    fail(f'{w}: gain_db {c.get("gain_db")!r} is not a finite number')
                table(c.get('mode_share'), w + ' mode_share', 0.0, 1.0)
                noisy = piece_of[r['part']]['noise']
                if noisy != ('noise_rms' in c):
                    fail(f'{w}: noise_rms ' + ('missing' if noisy else 'on a piece without noise'))
                if noisy:
                    table(c['noise_rms'], w + ' noise_rms', 0.0, None)
        elif not number(r.get('gain_db')) or 'captures' in r:
            fail(f'{where}: a row that is not round robin has a gain_db and no captures')
    return piece_of


def stack_row(r, bake, slot, where):
    """The `stack_row` block for row r on the bake's entry `slot`, checked against the bake."""
    out = {'label': r['label'], 'slot': r['slot'], 'round_robin': r['round_robin']}
    if not r['round_robin']:
        out['gain_db'] = float(r['gain_db'])
        return out
    if slot.get('envelope_npz') or slot.get('own_modes') or not bake.get('edge_npz') or slot.get('position') != 0.0:
        fail(f'{where}: a round-robin row needs an entry that strikes the bake\'s NPZ edge envelopes (EDGE)')
    z = bake['edge_npz']
    vel = list(z['velocities']['data'])
    nb = z['envelopes']['shape'][2]
    if nb != BANDS:
        fail(f'{where}: the bake\'s envelopes have {nb} bands, not {BANDS}')
    caps = []
    for k, c in enumerate(r['captures']):
        if not any(c['velocity'] == v for v in vel):
            fail(f'{where} capture {k}: velocity {c["velocity"]!r} is not one of the bake\'s envelope rows {vel}')
        cap = {'source': c.get('source', ''), 'velocity': float(c['velocity']), 'gain_db': float(c['gain_db'])}
        dt, a = table(c['mode_share'], f'{where} capture {k} mode_share', 0.0, 1.0)
        cap['mode_share'] = {'frame_dur_s': dt, 'data': enc(a)}
        if 'noise_rms' in c:
            dt, a = table(c['noise_rms'], f'{where} capture {k} noise_rms', 0.0, None)
            cap['noise_rms'] = {'frame_dur_s': dt, 'data': enc(a)}
        caps.append(cap)
    out['captures'] = caps
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('data', help='the rows data (presets/primal_stack/data/primal_stack_rows.json)')
    ap.add_argument('bakes', nargs='+', help='the part bakes to write (resources/presets/<preset>_<part>.bake.json)')
    args = ap.parse_args()

    with open(args.data, 'rb') as f:
        data_bytes = f.read()
    data = json.loads(data_bytes)
    piece_of = check_data(data, args.data)
    preset = data['preset']
    source = {'file': os.path.relpath(os.path.abspath(args.data), REPO), 'md5': hashlib.md5(data_bytes).hexdigest()}

    work = []
    for path in args.bakes:
        base = os.path.basename(path)
        if not base.startswith(preset + '_') or not base.endswith('.bake.json'):
            fail(f'{path}: not a {preset}_<part>.bake.json file')
        part = base[len(preset) + 1:-len('.bake.json')]
        if part not in data['parts']:
            fail(f'{path}: the data has no part {part!r} (its parts: {sorted(data["parts"])})')
        with open(path) as f:
            text = f.read()
        bake = json.loads(text)
        if bake.get('format') != 'cymbalis-bake':
            fail(f'{path} is not a cymbalis bake')
        if 'stack' in bake:
            fail(f'{path} already has a stack block: run the tool once, on a copy of the base bake (docs/BUILDS.md)')
        if any('stack_row' in s for s in bake['slots']):
            fail(f'{path} already has a stack_row block')
        if bake.get('hihat') or bake.get('doublets') or bake.get('edge_tail') or bake.get('added_modes'):
            fail(f'{path}: a stack part has no hi-hat, doublets, edge tail or added modes (PITCH shifts its modes)')
        tun = bake.get('tuning')
        if not isinstance(tun, dict) or not isinstance(tun.get('cymbal'), dict):
            fail(f'{path}: no tuning block with cymbal values')
        if 'pitch_semitones' in tun['cymbal'] or 'noise_level_db' in tun['cymbal']:
            fail(f'{path}: its tuning block already has pitch_semitones or noise_level_db')
        if not number(tun['cymbal'].get('output_gain_db')):
            fail(f'{path}: its tuning block has no output_gain_db (the noise data was measured on that output)')
        base_md5 = data['parts'][part].get('md5')
        work.append((path, part, text, bake, hashlib.md5(text.encode()).hexdigest() == base_md5))

    for path, part, text, bake, is_base in work:
        piece = piece_of[part]
        before = json.loads(text)
        names = [s['name'] for s in bake['slots']]
        written = []
        for r in data['rows']:
            if r['part'] != part:
                continue
            if r['entry'] not in names:
                fail(f'{path}: row {r["label"]}: the bake has no entry {r["entry"]!r} ({names})')
            slot = bake['slots'][names.index(r['entry'])]
            if 'stack_row' in slot:
                fail(f'{path}: two rows play entry {r["entry"]}')
            slot['stack_row'] = stack_row(r, bake, slot, f'{path}: row {r["label"]}')
            written.append(f'{r["label"]} on {r["entry"]}' + (f' ({len(r["captures"])} captures)' if r['round_robin'] else ''))
        if not written:
            fail(f'{path}: no row plays part {part}')
        bake['stack'] = {
            'format': PART_FORMAT,
            'description': 'Live-engine decisions 38 to 40 (docs/PORT_MAP.md): one part of a preset made of parts. Its '
                           'entries\' stack_row blocks are the rows that play them: a round-robin row strikes one capture '
                           'at a time (never the one it played last), at the capture\'s envelope velocity row, its output '
                           'times 10^(gain_db/20) x the engine velocity, each band\'s envelope times the capture\'s mode '
                           'share and, on a piece with noise, band noise from noise_rms; another row\'s output times '
                           '10^(gain_db/20). The share and noise data are at data_pitch_semitones; the noise data on the '
                           'output after noise_output_gain_db.',
            'preset': preset,
            'part': part,
            'piece': piece['id'],
            'data_pitch_semitones': float(piece['pitch_semitones']),
            'noise': bool(piece['noise']),
            'noise_output_gain_db': float(bake['tuning']['cymbal']['output_gain_db']),
            'band_edges_hz': enc(np.asarray(data['band_edges_hz'], dtype=np.float64)),
            'source': source,
        }
        cy = bake['tuning']['cymbal']
        cy['pitch_semitones'] = float(piece['pitch_semitones'])
        if piece['noise']:
            cy['noise_level_db'] = float(piece['noise_level_db'])
        out = dump_json(bake) + '\n'

        # Nothing else changes: parsed before and after, every value outside the blocks is the same.
        after = json.loads(out)
        if list(before) != [k for k in after if k != 'stack']:
            fail(f'{path}: refusing to write: the bake\'s keys would change')
        for k in before:
            if k in ('slots', 'tuning'):
                continue
            d = same(before[k], after[k], k)
            if d:
                fail(f'{path}: refusing to write: {d} would change')
        d = same(before['slots'], [{k: v for k, v in s.items() if k != 'stack_row'} for s in after['slots']], 'slots')
        if d:
            fail(f'{path}: refusing to write: {d} would change')
        t = json.loads(json.dumps(after['tuning']))
        for k in ('pitch_semitones', 'noise_level_db'):
            t['cymbal'].pop(k, None)
        d = same(before['tuning'], t, 'tuning')
        if d:
            fail(f'{path}: refusing to write: {d} would change')
        with open(path, 'w') as f:
            f.write(out)
        noise = f', noise_level_db {piece["noise_level_db"]:g}' if piece['noise'] else ', no noise'
        print(f'{os.path.basename(path)}: part {part} of {piece["name"]} ({"the base bake" if is_base else "not the base bake"}): '
              f'{"; ".join(written)}; pitch_semitones {piece["pitch_semitones"]:g}{noise}; '
              f'{len(text)} -> {len(out)} bytes of JSON; everything else unchanged')


if __name__ == '__main__':
    main()
