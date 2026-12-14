#!/usr/bin/env python3
"""Merge a stack piece's TIP part into its EDGE part's bake: one bake, one engine copy per piece
(docs/PORT_MAP.md, live-engine decision 42 and "PRIMAL STACK"; docs/BUILDS.md, "PRIMAL STACK").

    python3 tools/merge_stack_part.py resources/presets/primal_stack_china_tip.bake.json \\
        resources/presets/primal_stack_china_edge.bake.json resources/presets/primal_stack_china.bake.json \\
        --piece china

The inputs are the piece's two part bakes as tools/add_stack_rows.py writes them. The output is the EDGE part's
bake with one entry more, `TIP`, after its last entry:

  * a copy of the TIP part's `EDGE` entry (its calibration, params, effective values, onset gains, `stack_row`
    and the rest), named `TIP`, at position 0.0, without a skip threshold (the build measures it);
  * its own envelope data (`envelope_npz`, live-engine decision 25): the TIP part's `edge_npz` fields, its
    `remap_exponent` and `frame_decay_restart` (the TIP part's edge velocity remap exponent and edge frame-decay
    restart, from its tuning block, else the engine's defaults 0.5 and true), and `source`, the TIP part's base
    bake file and its MD5 (from the rows data the stack block names).

The tuning block is the EDGE part's; its `tip` articulation gets the TIP part's `edge` articulation values, if
it has any. The stack block's `part` becomes the piece. Nothing else changes.

Checked first, anything else refused:
  * both are stack part bakes (format cymbalis-stack-part-1) of the same preset and the piece given, the TIP part
    and the EDGE part different, each with a round-robin row on its `EDGE` entry (at 0.0, an NPZ envelope strike
    on the bake's edge_npz, no own modes, no envelope data of its own), and their stack blocks equal but for
    `part`;
  * the banks are index-aligned: the same n_modes, edge_npz.band_index equal, frame_decay_period_s equal, the
    frequencies within 0.1 % mode for mode (the largest difference and the ring times' median and extreme ratios
    are printed), the same bow onset band edges (the attack band gains come from them);
  * the tuning blocks' whole (`cymbal`) values are equal, and neither has an edge value other than the remap
    exponent and the frame-decay restart (the TIP entry's data carries those two);
  * the EDGE bake has no `TIP` entry and no `tip` articulation yet;
  * the TIP entry starts with exactly the per-articulation values the TIP part's EDGE entry has: the entry is the
    same but for its name and skip threshold (the stick click included, printed), on the same onset band edges,
    with the same tuning block articulation values;
  * the output parsed, minus the new entry, the stack block's `part` and the `tip` articulation, equals the EDGE
    bake number for number.
"""
import argparse
import hashlib
import json
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402
from add_doublets_data import same  # noqa: E402

REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PART_FORMAT = 'cymbalis-stack-part-1'
FREQ_TOLERANCE = 1e-3          # 0.1 % mode for mode
REMAP_KEY = 'edge_velocity_remap_exponent'
RESTART_KEY = 'edge_frame_decay_restart'
REMAP_DEFAULT = 0.5            # CymbalTuning::edgeRemapExponent (plugin/dsp/Tuning.h)
RESTART_DEFAULT = True         # CymbalTuning::frameDecayRestart
STICK_KEYS = ('stick_bp_lo', 'stick_bp_hi', 'stick_len_ms', 'stick_decay_ms', 'stick_bow_weight',
              'stick_bell_weight', 'stick_edge_weight')


def fail(msg):
    raise SystemExit('merge_stack_part: ' + msg)


def arr(block, where):
    if not isinstance(block, dict) or not isinstance(block.get('data'), list) or not isinstance(block.get('shape'), list):
        fail(f'{where}: not an array block')
    return np.asarray(block['data'], dtype=np.float64).reshape(block['shape'])


def read(path):
    with open(path, 'rb') as f:
        data = f.read()
    bake = json.loads(data)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{path} is not a cymbalis bake')
    return bake


def edge_entry(bake, path):
    """The part's EDGE entry: a round-robin row striking the bake's edge_npz."""
    names = [s['name'] for s in bake['slots']]
    if 'EDGE' not in names:
        fail(f'{path}: no EDGE entry ({names})')
    s = bake['slots'][names.index('EDGE')]
    row = s.get('stack_row')
    if not isinstance(row, dict) or row.get('round_robin') is not True:
        fail(f'{path}: its EDGE entry has no round-robin row')
    if s.get('position') != 0.0 or s.get('own_modes') or s.get('envelope_npz'):
        fail(f'{path}: its EDGE entry must be at 0.0 without own modes or envelope data of its own')
    if not isinstance(bake.get('edge_npz'), dict):
        fail(f'{path}: no edge_npz')
    return s


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('tip', help="the piece's TIP part bake (after tools/add_stack_rows.py)")
    ap.add_argument('edge', help="the piece's EDGE part bake (after tools/add_stack_rows.py)")
    ap.add_argument('out', help="the piece's bake to write (resources/presets/<preset>_<piece>.bake.json)")
    ap.add_argument('--piece', required=True, help='the piece id (china, hats)')
    args = ap.parse_args()

    tip, edge = read(args.tip), read(args.edge)
    edge_text = json.dumps(edge)

    # Both stack parts of the same piece.
    st, se = tip.get('stack'), edge.get('stack')
    for b, path in ((st, args.tip), (se, args.edge)):
        if not isinstance(b, dict) or b.get('format') != PART_FORMAT:
            fail(f'{path}: no stack block (run tools/add_stack_rows.py first)')
        if b.get('piece') != args.piece:
            fail(f'{path}: its stack block is of piece {b.get("piece")!r}, not {args.piece!r}')
    if st['part'] == se['part'] or args.piece in (st['part'], se['part']):
        fail(f'the TIP part ({st["part"]!r}) and the EDGE part ({se["part"]!r}) must be two parts of the piece')
    d = same({k: v for k, v in st.items() if k != 'part'}, {k: v for k, v in se.items() if k != 'part'}, 'stack')
    if d:
        fail(f'the two stack blocks differ outside part: {d}')
    tip_slot = edge_entry(tip, args.tip)
    edge_entry(edge, args.edge)
    if any(s['name'] == 'TIP' for s in edge['slots']):
        fail(f'{args.edge} already has a TIP entry')
    if 'tip' in (edge.get('tuning') or {}).get('articulations', {}):
        fail(f'{args.edge}: its tuning block already has a tip articulation')
    if any(isinstance(s.get('stack_row'), dict) and s['stack_row'].get('label') == tip_slot['stack_row'].get('label')
           for s in edge['slots']):
        fail(f'{args.edge}: a row labelled {tip_slot["stack_row"].get("label")!r} is already there')
    for b, path in ((tip, args.tip), (edge, args.edge)):
        if b.get('hihat') or b.get('doublets') or b.get('edge_tail') or b.get('added_modes'):
            fail(f'{path}: a stack part has no hi-hat, doublets, edge tail or added modes')

    # The banks: index-aligned.
    zt, ze = tip['edge_npz'], edge['edge_npz']
    if tip['n_modes'] != edge['n_modes']:
        fail(f'n_modes differ: {tip["n_modes"]} and {edge["n_modes"]}')
    if not np.array_equal(arr(zt['band_index'], 'TIP edge_npz.band_index'), arr(ze['band_index'], 'EDGE edge_npz.band_index')):
        fail('edge_npz.band_index differs')
    if zt['frame_decay_period_s'] != ze['frame_decay_period_s']:
        fail('edge_npz.frame_decay_period_s differs')
    ft, fe = arr(tip['shared']['freq_hz'], 'TIP freq_hz'), arr(edge['shared']['freq_hz'], 'EDGE freq_hz')
    rel = np.abs(ft - fe) / fe
    if not rel.max() <= FREQ_TOLERANCE:
        k = int(np.argmax(rel))
        fail(f'mode {k}: {ft[k]!r} Hz against {fe[k]!r} Hz, {100 * rel[k]:.4f} % apart (more than 0.1 %)')
    tt, te = arr(tip['shared']['t60_s'], 'TIP t60_s'), arr(edge['shared']['t60_s'], 'EDGE t60_s')
    ratio = tt / te
    if not np.array_equal(arr(tip['shared']['bow_onset_band_edges_hz'], 'TIP bow_onset_band_edges_hz'),
                          arr(edge['shared']['bow_onset_band_edges_hz'], 'EDGE bow_onset_band_edges_hz')):
        fail('shared.bow_onset_band_edges_hz differs (the TIP entry\'s attack band gains come from them)')

    # The tuning blocks.
    tut, tue = tip.get('tuning'), edge.get('tuning')
    if not isinstance(tut, dict) or not isinstance(tue, dict):
        fail('both bakes need a tuning block')
    d = same(tut.get('cymbal'), tue.get('cymbal'), 'tuning.cymbal')
    if d:
        fail(f'the tuning blocks\' whole values differ: {d}')
    extra = sorted(k for k in tut['cymbal'] if k.startswith('edge_') and k not in (REMAP_KEY, RESTART_KEY))
    if extra:
        fail(f'the tuning blocks set edge values the TIP entry\'s data does not carry: {extra}')
    remap = tut['cymbal'].get(REMAP_KEY, REMAP_DEFAULT)
    restart = tut['cymbal'].get(RESTART_KEY, RESTART_DEFAULT)
    if 'remap_exponent' in zt or 'frame_decay_restart' in zt:
        fail(f'{args.tip}: its edge_npz carries remap_exponent or frame_decay_restart (expected from the tuning block)')
    if isinstance(remap, bool) or not isinstance(remap, (int, float)) or not math.isfinite(remap) or not remap > 0.0:
        fail(f'{REMAP_KEY} {remap!r} is not a number above 0')
    if not isinstance(restart, bool):
        fail(f'{RESTART_KEY} {restart!r} is not true or false')

    # The TIP part's base bake, from the rows data its stack block names.
    src = st.get('source') or {}
    rows_path = os.path.join(REPO, src.get('file', ''))
    if not os.path.isfile(rows_path):
        fail(f'the rows data {src.get("file")!r} is not in the repo')
    with open(rows_path, 'rb') as f:
        rows_bytes = f.read()
    if hashlib.md5(rows_bytes).hexdigest() != src.get('md5'):
        fail(f'{src["file"]}: its MD5 is not the stack block\'s')
    part_info = json.loads(rows_bytes).get('parts', {}).get(st['part'])
    if not isinstance(part_info, dict) or not part_info.get('base_bake') or not part_info.get('md5'):
        fail(f'{src["file"]}: no base bake for part {st["part"]!r}')
    with open(os.path.join(REPO, part_info['base_bake']), 'rb') as f:
        if hashlib.md5(f.read()).hexdigest() != part_info['md5']:
            fail(f'{part_info["base_bake"]}: its MD5 is not the rows data\'s')

    # The TIP entry.
    entry = {k: v for k, v in json.loads(json.dumps(tip_slot)).items() if k != 'skip_threshold'}
    entry['name'] = 'TIP'
    entry['position'] = 0.0
    z = json.loads(json.dumps(zt))
    z['remap_exponent'] = float(remap)
    z['frame_decay_restart'] = restart
    z['source'] = {'file': part_info['base_bake'], 'md5': part_info['md5']}
    entry['envelope_npz'] = z

    out_bake = json.loads(edge_text)
    out_bake['slots'].append(entry)
    out_bake['stack']['part'] = args.piece
    tip_art = (tut.get('articulations') or {}).get('edge')
    if tip_art is not None:
        out_bake['tuning'].setdefault('articulations', {})['tip'] = json.loads(json.dumps(tip_art))
    out = dump_json(out_bake) + '\n'

    # The TIP entry starts with exactly the TIP part's EDGE entry's per-articulation values.
    after = json.loads(out)
    new = after['slots'][-1]
    d = same({k: v for k, v in tip_slot.items() if k not in ('name', 'skip_threshold')},
             {k: v for k, v in new.items() if k not in ('name', 'envelope_npz')}, 'TIP entry')
    if d:
        fail(f'refusing to write: the TIP entry is not the TIP part\'s EDGE entry: {d}')
    d = same(tip_art, (after['tuning'].get('articulations') or {}).get('tip'), 'tuning.articulations.tip')
    if d:
        fail(f'refusing to write: {d}')
    d = same({k: v for k, v in zt.items()}, {k: v for k, v in new['envelope_npz'].items()
                                            if k not in ('remap_exponent', 'frame_decay_restart', 'source')},
             'TIP envelope_npz')
    if d:
        fail(f'refusing to write: the TIP entry\'s data is not the TIP part\'s edge_npz: {d}')

    # Nothing else changes: the output minus the TIP entry, stack.part and the tip articulation is the EDGE bake.
    back = json.loads(out)
    back['slots'].pop()
    back['stack']['part'] = se['part']
    arts = back['tuning'].get('articulations')
    if arts is not None and 'tip' in arts:
        del arts['tip']
    d = same(json.loads(edge_text), back, 'bake')
    if d:
        fail(f'refusing to write: {d} would change')
    with open(args.out, 'w') as f:
        f.write(out)

    prm = tip_slot.get('params', {})
    stick = ', '.join(f'{k} {prm[k]!r}' for k in STICK_KEYS if k in prm) or 'the engine defaults'
    eff = tip_slot.get('effective', {})
    print(f'{os.path.basename(args.out)}: piece {args.piece}: {os.path.basename(args.edge)} ({se["part"]}) with TIP from '
          f'{os.path.basename(args.tip)} ({st["part"]}): {len(tip_slot["stack_row"].get("captures", []))} captures, '
          f'window {zt["onset_s"]!r} s, remap ^{remap!r}, frame-decay restart {"on" if restart else "off"}, '
          f'calib {tip_slot.get("calib_scalar")!r}, stick click gain {eff.get("stick_gain")!r} ({stick}), '
          f'tip articulation {"values " + json.dumps(tip_art) if tip_art is not None else "none (none on the TIP part)"}')
    print(f'  banks: {int(tip["n_modes"])} modes, band_index equal, frame_decay_period_s {ze["frame_decay_period_s"]!r}; '
          f'frequencies within {100 * rel.max():.4f} % (mode {int(np.argmax(rel))}); ring times TIP/EDGE median '
          f'{float(np.median(ratio)):.4f}, from {float(ratio.min()):.4f} to {float(ratio.max()):.4f}')
    print(f'  {os.path.getsize(args.tip)} + {os.path.getsize(args.edge)} -> {len(out)} bytes of JSON; the EDGE part\'s '
          f'bake otherwise unchanged')


if __name__ == '__main__':
    main()
