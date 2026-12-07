#!/usr/bin/env python3
"""Give a baked preset its size: the optional top-level geometry block.

SPACED STEREO (a test on the TUNING page; docs/TUNING.md, "Spaced stereo (test)") gives each tone a
fixed left/right phase difference as a spaced pair of mics hears it, and the pair's spread follows
the cymbal's diameter. The bake carries the diameter in its geometry block:

    python tools/set_geometry.py resources/presets/stine_flat_ride.bake.json --diameter-in 20

The bake is rewritten in place; nothing else in it changes (every other key keeps its value and its
place, and a block already there is replaced where it is). Without the block the plugin assumes 20"
and its loader reports it (the archived bakes in resources/presets/archive/ have none); the build
(tools/pack_bake) refuses a bake in resources/presets/ without it. Re-baking (tools/bake_preset.py,
tools/bake_hihat.py) drops the block, as it drops the trims: the step comes after the bake, with the
other in-place steps (docs/BUILDS.md). The nine presets' sizes:

    nova_ride 20, stine_flat_ride 20, hammered_thin_ride 20, swish 22, raven 22, paperthin 24,
    azcrash 16, crash18 18, hihat 14
"""
import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402

# The loader's range (plugin/dsp/Bake.cpp): a cymbal from 6 to 30 inches.
MIN_IN, MAX_IN = 6.0, 30.0


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('bake', help='bake JSON to update in place')
    ap.add_argument('--diameter-in', type=float, required=True, help='the cymbal\'s diameter in inches')
    args = ap.parse_args()
    d = args.diameter_in
    if not math.isfinite(d) or not MIN_IN <= d <= MAX_IN:
        raise SystemExit(f'--diameter-in {d} is not from {MIN_IN:g} to {MAX_IN:g} inches')
    with open(args.bake) as f:
        bake = json.load(f)
    if not isinstance(bake, dict) or 'slots' not in bake:
        raise SystemExit(f'{args.bake} is not a bake')
    value = int(d) if d == int(d) else d
    before = {k: v for k, v in bake.items() if k != 'geometry'}
    bake['geometry'] = {'diameter_in': value, 'set_by': 'tools/set_geometry.py'}
    after = {k: v for k, v in bake.items() if k != 'geometry'}
    if list(before) != list(after) or before != after:
        raise SystemExit('internal error: a key other than geometry changed')
    with open(args.bake, 'w') as f:
        f.write(dump_json(bake) + '\n')
    print(f'  {os.path.basename(args.bake)}: geometry diameter_in {value}')


if __name__ == '__main__':
    main()
