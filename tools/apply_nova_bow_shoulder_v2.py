#!/usr/bin/env python3
"""NOVA RIDE bow shoulder v2: give NOVA's BOW2 its own envelope data, from the Bow Shoulder V1-V3 captures.

    python tools/apply_nova_bow_shoulder_v2.py [resources/presets/nova_ride.bake.json] [--out OUT]
    python tools/apply_nova_bow_shoulder_v2.py [BAKE] --level-offset DB --velocity-curve V06 V03

Approved by ear on 2026-11-28 from the project session's test bake (docs/PORT_MAP.md, "NOVA RIDE
bow shoulder v2"). The data is presets/nova/bow_shoulder_v2/ (checked against
docs/BASELINE_MANIFEST.md); presets/nova/bow_shoulder_v2/assemble_reference.py documents how the
approved test bake was made (the shoulder data in the edge's place, played on EDGE at position
0.0). Here BOW2 gets its own set instead (docs/PORT_MAP.md, live-engine decision 25): a BOW2
strike with an edge fraction of 0.1 or less plays it through the edge's envelope path. The bake
is rewritten in place unless --out is given. The step changes nothing but:

  * BOW2's "envelope_npz": every field of nova_bow_shoulder_v2_npz.json the engine reads (its
    velocities, velw, envelopes, band index and RMS correction, each array with its fnv1a64
    checksum; frame_dur_s, onset_s 10.1, frame_decay_period_s, level_vel_gain_power 1.3,
    use_velw, velw_normalize, envelope_active, remap_exponent 0.5, frame_decay_restart false),
    plus "source" (the file and its MD5). EDGE's "copy_of": "BOW2" stays a label: EDGE gets
    nothing. Nothing is shared with edge_npz; NOVA's peak-time table stays the edge's;
  * "bow_shoulder_v2": the record that this step ran (when, the three files' MD5s, the
    approval). It refuses to run twice, and on a bake without edge v2 (the data is on NOVA's
    2304 modes).

After BOW2's trim is measured and stored (below), --level-offset DB adds DB to it (a plain
offset at every velocity, recorded in its level_trim) and --velocity-curve V06 V03 writes its
velocity curve, tuning.articulations.bow_shoulder vel_0.6_db and vel_0.3_db; nothing else
changes. (tools/set_level_trims.py's --boost is not this: it is for a slot whose velocity curve
takes the boost back off below 0.6, EXTRA PAPER THIN 24"'s EDGE, and refuses BOW2 here.)

NOVA's pipeline (docs/BUILDS.md): tools/bake_preset.py --preset nova; edge v2
(tools/apply_nova_edge_v2.py); this step; the level trims, keeping EDGE's (edge v2 sets it)
and measuring BOW2's as below; the skip thresholds. On the bake as it was on main (trims and
skip thresholds already there):

    python tools/apply_nova_bow_shoulder_v2.py resources/presets/nova_ride.bake.json
    # BOW2's trim: velocity 0.9 against BOW (1 s RMS from the strike), BOW2's curve not yet set
    build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --json trims.json
    python tools/set_level_trims.py resources/presets/nova_ride.bake.json trims.json --keep BELL --keep BOW \\
        --keep EDGE --keep BELL2
    # then +1 dB (nova_bow_shoulder_v2_settings.json: the shoulder a bit louder than the tip), and BOW2's
    # velocity curve: +1.0 dB re BOW at 0.6 and at 0.3 (same measure): V = trim(v) - trim(0.9), trim(v)
    # from cymbalis_trims --velocity v on the bake before the curve (1.17, 3.33, 3.84 dB at 0.9, 0.6, 0.3)
    python tools/apply_nova_bow_shoulder_v2.py resources/presets/nova_ride.bake.json --level-offset 1.0 \\
        --velocity-curve 2.16 2.67
    build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --skip-thresholds --json skip.json
    python tools/set_skip_thresholds.py resources/presets/nova_ride.bake.json skip.json --only BOW2

The measured values (2026-11-28, this repo's Linux machine; revision 2 of the data): BOW2's trim
+1.17 dB measured, +2.17 dB stored; the velocity curve 2.16 dB at 0.6 and 2.67 dB at 0.3; BOW2's
skip threshold factor 2.028e-08 (was 1.007e-07). (The first version of the data: +0.72 dB, 2.54
and 3.40 dB; the approved test bake's EDGE, measured the same way, gave the same figures.)
"""
import argparse
import datetime
import hashlib
import json
import os
import re
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json, enc  # noqa: E402

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DATA = os.path.join(ROOT, 'presets', 'nova', 'bow_shoulder_v2')
FILES = ('nova_bow_shoulder_v2_npz.json', 'nova_bow_shoulder_v2_settings.json', 'assemble_reference.py')
NPZ = 'nova_bow_shoulder_v2_npz.json'
SLOT = 'BOW2'
ARTICULATION = 'bow_shoulder'


def manifest_md5():
    """The locked MD5s of presets/nova/bow_shoulder_v2/ (docs/BASELINE_MANIFEST.md)."""
    out = {}
    with open(os.path.join(ROOT, 'docs', 'BASELINE_MANIFEST.md')) as f:
        for line in f:
            m = re.match(r'\| `presets/nova/bow_shoulder_v2/([^`]+)` \| `([0-9a-f]{32})` \|', line)
            if m:
                out[m.group(1)] = m.group(2)
    return out


def md5(path):
    with open(path, 'rb') as f:
        return hashlib.md5(f.read()).hexdigest()


def slot_of(b, name):
    found = [s for s in b['slots'] if s['name'] == name]
    if len(found) != 1:
        raise SystemExit(f'the bake has {len(found)} slots named {name}')
    return found[0]


def level_offset(args, b):
    s = slot_of(b, SLOT)
    if 'bow_shoulder_v2' not in b or 'envelope_npz' not in s:
        raise SystemExit(f'{args.bake}: bow shoulder v2 is not applied yet: run the step first')
    lt = s.get('level_trim') or {}
    if 'offset_db' in lt:
        raise SystemExit(f'{SLOT}\'s level trim already has its offset: measure and store it again first')
    if lt.get('velocity') != 0.9 or lt.get('reference_slot') != 'BOW' or 'measured_gain_db' not in lt:
        raise SystemExit(f'{SLOT}\'s level trim is not a measured one at 0.9 against BOW (tools/set_level_trims.py)')
    db = args.level_offset
    lt['offset_db'] = db
    lt['offset_from_gain_db'] = lt['gain_db']
    lt['offset_reason'] = 'the bow shoulder a bit louder than the tip (nova_bow_shoulder_v2_settings.json)'
    lt['gain_db'] = round(float(lt['measured_gain_db']) + db, 2)
    return f'{SLOT} level trim {lt["gain_db"]:+.2f} dB ({float(lt["measured_gain_db"]):+.2f} measured, {db:+.2f} offset)'


def velocity_curve(args, b):
    s = slot_of(b, SLOT)
    if 'bow_shoulder_v2' not in b or 'envelope_npz' not in s:
        raise SystemExit(f'{args.bake}: bow shoulder v2 is not applied yet: run the step first')
    v06, v03 = args.velocity_curve
    if not (abs(v06) <= 12.0 and abs(v03) <= 12.0):
        raise SystemExit('the velocity curve must stay within 12 dB')
    tun = b.setdefault('tuning', {})
    tun.setdefault('articulations', {})[ARTICULATION] = {'vel_0.6_db': round(v06, 2), 'vel_0.3_db': round(v03, 2)}
    b['bow_shoulder_v2']['velocity_curve'] = {
        'vel_0.6_db': round(v06, 2), 'vel_0.3_db': round(v03, 2),
        'rule': 'BOW2 +1.0 dB re BOW at 0.6 and at 0.3 (cymbalis_trims --velocity, 1 s RMS), within 0.3 dB',
    }
    return f'{SLOT} velocity curve: {v06:+.2f} dB at 0.6, {v03:+.2f} dB at 0.3'


def apply_step(b):
    if 'edge_v2' not in b or 'added_modes' not in b or not b.get('edge_npz'):
        raise SystemExit('the bake has no edge v2: run tools/apply_nova_edge_v2.py first (the data is on its 2304 modes)')
    if 'bow_shoulder_v2' in b or any('envelope_npz' in s for s in b['slots']):
        raise SystemExit(f'bow shoulder v2 is already applied ({b.get("bow_shoulder_v2", {}).get("applied_utc", "a slot has envelope_npz")})')
    locked = manifest_md5()
    md5s = {}
    for name in FILES:
        md5s[name] = md5(os.path.join(DATA, name))
        if locked.get(name) != md5s[name]:
            raise SystemExit(f'{name}: MD5 {md5s[name]} does not match docs/BASELINE_MANIFEST.md ({locked.get(name)})')
    with open(os.path.join(DATA, NPZ)) as f:
        Z = json.load(f)
    n = int(b['n_modes'])
    velw = np.array(Z['velw'], dtype=np.float64)
    env = np.array(Z['envelopes'], dtype=np.float64)
    band = np.array(Z['band_index'])
    nv = len(Z['velocities'])
    if velw.shape != (nv, n) or env.shape[0] != nv or band.shape != (n,):
        raise SystemExit(f'{NPZ}: shapes {velw.shape}, {env.shape}, {band.shape} do not fit the bake\'s {n} modes')
    edge_band = np.array(b['edge_npz']['band_index']['data'])
    if not np.array_equal(band, edge_band):
        raise SystemExit(f'{NPZ}: band_index differs from edge_npz\'s (the engine lays its modes out by those bands)')
    if Z['frame_decay_period_s'] != b['edge_npz']['frame_decay_period_s']:
        raise SystemExit(f'{NPZ}: frame_decay_period_s differs from edge_npz\'s (the engine\'s control grid)')
    s = slot_of(b, SLOT)
    s['envelope_npz'] = {
        'velocities': enc(np.array(Z['velocities'], dtype=np.float64)),
        'velw': enc(velw),
        'envelopes': enc(env),
        'band_index': enc(band, integer=True),
        'frame_dur_s': Z['frame_dur_s'],
        'use_velw': Z['use_velw'],
        'velw_normalize': Z['velw_normalize'],
        'level_vel_gain_power': Z['level_vel_gain_power'],
        'rms_correction': enc(np.array(Z['rms_correction'], dtype=np.float64)),
        'envelope_active': Z['envelope_active'],
        'onset_s': Z['onset_s'],
        'frame_decay_period_s': Z['frame_decay_period_s'],
        'remap_exponent': Z['remap_exponent'],
        'frame_decay_restart': Z['frame_decay_restart'],
        'source': {'file': 'presets/nova/bow_shoulder_v2/' + NPZ, 'md5': md5s[NPZ]},
    }
    now = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    b['bow_shoulder_v2'] = {
        'applied_by': 'tools/apply_nova_bow_shoulder_v2.py',
        'applied_utc': now,
        'source': 'presets/nova/bow_shoulder_v2',
        'md5': md5s,
        'slot': SLOT,
        'approved': 'by ear 2026-11-28, docs/PORT_MAP.md ("NOVA RIDE bow shoulder v2")',
    }
    return (f'{SLOT} envelope npz: {nv} velocities ({", ".join(f"{v:g}" for v in Z["velocities"])}), '
            f'{env.shape[1]} frames x {env.shape[2]} bands, window {Z["onset_s"]} s')


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', nargs='?', default=os.path.join(ROOT, 'resources', 'presets', 'nova_ride.bake.json'),
                    help='NOVA RIDE bake (rewritten in place unless --out)')
    ap.add_argument('--out', help='write here instead')
    ap.add_argument('--level-offset', type=float, metavar='DB',
                    help='add DB to BOW2\'s measured trim (a plain offset at every velocity)')
    ap.add_argument('--velocity-curve', nargs=2, type=float, metavar=('V06', 'V03'),
                    help='write BOW2\'s velocity curve (dB at 0.6 and 0.3) after its trim is measured')
    args = ap.parse_args()
    with open(args.bake) as f:
        b = json.load(f)
    if 'nova' not in str(b.get('preset', '')).lower():
        raise SystemExit(f'{args.bake}: not NOVA RIDE\'s bake (preset {b.get("preset")!r})')
    if args.level_offset is None and args.velocity_curve is None:
        what = apply_step(b)
    else:
        what = '; '.join(([level_offset(args, b)] if args.level_offset is not None else [])
                         + ([velocity_curve(args, b)] if args.velocity_curve is not None else []))
    out = args.out or args.bake
    with open(out, 'w') as f:
        f.write(dump_json(b) + '\n')
    print(f'bow shoulder v2: {os.path.relpath(out, ROOT)}: {what}')


if __name__ == '__main__':
    main()
