#!/usr/bin/env python3
"""Store each entry's loudness table (EDGE SWELL's) in a baked preset or a part delta.

The tables come from tools/cymbalis_trims --loudness, which measures with FastEngine, the plugin's engine, one strike
per entry at each velocity 0.1, 0.2 ... 1.0 (the rms over 0.2-1.5 s after it, the mean of the two channels' power,
with HIT VARIATION off and the entry's level trim and velocity curve at 0 dB):

    cymbalis_trims --bake resources/presets/thin_dark_crash_18.bake.json --loudness --json loudness.json
    python tools/set_loudness_tables.py resources/presets/thin_dark_crash_18.bake.json loudness.json

docs/BUILDS.md has the step in every preset's rebuild rule, after the tuning is applied; docs/TUNING.md, "EDGE SWELL",
says what the tables are for and when to measure them again. Each entry gets a "loudness_db_by_velocity" object.
FastEngine uses only its "velocities" and "db" (linear in dB between the points; below the first velocity its value);
the other fields record the measurement. The levels are rounded to 0.001 dB.

A part delta (docs/BUILDS.md, "Part deltas") is measured as it resolves (cymbalis_trims loads it so) and carries its
own tables: they go into its entries, and the delta is written back against the same base, its rule as it was,
through tools/make_part_delta.py (which checks that it resolves to the bake with the tables, value for value). The
tables are not in the lock on a base (tools/bake_lock.py): measuring them again on a base never stops the build at its
deltas. Nothing else in the file changes.
"""
import argparse
import json
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402
import make_part_delta as part_delta  # noqa: E402

KEY = part_delta.LOUDNESS_KEY
VELOCITIES = [round(0.1 * i, 1) for i in range(1, 11)]


def table(measured, m):
    db = [round(float(x), 3) for x in m['db']]
    if len(db) != len(VELOCITIES):
        raise SystemExit(f'{len(db)} levels for {len(VELOCITIES)} velocities')
    for x in db:
        if not (-200.0 <= x <= 200.0):
            raise SystemExit(f'a level of {x} dB is out of range')
    return {
        'velocities': list(VELOCITIES),
        'db': db,
        'window_s': [float(w) for w in measured['window_s']],
        'measured_by': measured['measured_by'],
        'sample_rate': measured['sample_rate'],
    }


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='bake JSON (or part delta) to update in place')
    ap.add_argument('loudness', help='JSON written by cymbalis_trims --loudness --json')
    args = ap.parse_args()

    with open(args.bake) as f:
        on_disk = json.load(f)
    with open(args.loudness) as f:
        measured = json.load(f)
    if [round(float(v), 1) for v in measured['velocities']] != VELOCITIES:
        raise SystemExit(f'the tables are for velocities {measured["velocities"]}, this tool stores {VELOCITIES}')

    delta = part_delta.is_delta(on_disk)
    try:
        bake = part_delta.load(args.bake)[0] if delta else on_disk
    except part_delta.DeltaError as e:
        raise SystemExit(str(e))
    if float(measured['sample_rate']) != float(bake['sample_rate']):
        raise SystemExit(f'measured at {measured["sample_rate"]} Hz, the bake is at {bake["sample_rate"]} Hz')
    names = [s['name'] for s in bake['slots']]
    if sorted(names) != sorted(measured['slots']):
        raise SystemExit(f'the tables are for entries {sorted(measured["slots"])}, the bake has {sorted(names)}')
    for s in bake['slots']:
        m = measured['slots'][s['name']]
        if float(m['position']) != float(s['position']):
            raise SystemExit(f'entry {s["name"]}: measured at position {m["position"]}, the bake has {s["position"]}')
        s[KEY] = table(measured, m)

    if delta:
        # Written back against its base, its rule as it was, carrying what it carried and the tables.
        base_name = on_disk['base']['file']
        with open(os.path.join(os.path.dirname(args.bake), base_name)) as f:
            base = json.load(f)
        carried = on_disk.get('entries') or {}
        carry = {}
        for s in bake['slots']:
            keep = [k for k in carried.get(s['name'], {}) if k in part_delta.NULLABLE_ENTRY_KEYS]
            if KEY not in keep:
                keep.append(KEY)
            carry[s['name']] = keep
        name = os.path.basename(args.bake)
        try:
            out = part_delta.make(bake, base, base_name, on_disk.get('derive'), carry)
            # The check: the delta as written, read back and resolved against its base as read from its file, is
            # the bake with the tables.
            text = dump_json(out) + '\n'
            derive = on_disk.get('derive')
            loose = part_delta.Loose(derive['rule']) if isinstance(derive, dict) else None
            with open(os.path.join(os.path.dirname(args.bake), base_name)) as f:
                back = part_delta.resolve(json.loads(text), json.load(f), name)
        except part_delta.DeltaError as e:
            raise SystemExit(f'{name}: {e}; nothing written')
        d = part_delta.same(back, bake, 'bake', loose)
        if d:
            raise SystemExit(f'{name}: the delta with the tables does not resolve to the bake with them, at {d}; nothing written')
    else:
        text = dump_json(bake) + '\n'
    with open(args.bake, 'w') as f:
        f.write(text)
    for s in bake['slots']:
        db = s[KEY]['db']
        print(f'  {s["name"]:16s} {db[0]:8.2f} dB at 0.1 .. {db[-1]:8.2f} dB at 1.0')


if __name__ == '__main__':
    main()
