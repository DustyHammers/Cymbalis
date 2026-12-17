#!/usr/bin/env python3
"""The lock on a delta's base bake (docs/BUILDS.md, "Part deltas"; plugin/dsp/PartDelta.h, delta::lock).

    python3 tools/bake_lock.py resources/presets/*.bake.json

A delta may carry base.lock_fnv1a64: the checksum of what its base bake holds that the delta builds on. Both
resolvers (plugin/dsp/PartDelta.cpp and tools/make_part_delta.py) compute it from the base they are given and refuse
the delta when it differs, so a refit or re-bake of the base stops the build instead of silently changing the presets
built on it. A re-tune of the base changes nothing the lock covers.

The checksum: FNV-1a 64 over a walk of the base's JSON tree in file order, which skips the top-level values a delta
replaces or that only record how the bake was made (SKIPPED_TOP_LEVEL), and in each entry (slots[]) the values an
entry of a delta may carry (ENTRY_KEYS). The walk: each object key as its UTF-8 bytes and a 0 byte; each number as
"n" and its double's 8 little-endian bytes; each string as "s", its UTF-8 bytes and a 0 byte; "t", "f" and "z" for
true, false and null; arrays and objects bracketed by "[" "]" and "{" "}".

Run on bake files, it prints each full bake's file name and lock, one a line (a delta is not a full bake: it is
listed with no lock). CI compares the list with the plugin's own values (tools/pack_bake/unpack_check.cpp --locks).
Only the standard library: no numpy.
"""
import json
import os
import struct
import sys

SKIPPED_TOP_LEVEL = ('generator', 'created_utc', 'python', 'preset', 'notes', 'geometry', 'stack', 'tuning')
# The values an entry of a delta may carry (tools/make_part_delta.py ENTRY_KEYS; PartDelta.cpp kEntry).
ENTRY_KEYS = ('stack_row', 'skip_threshold', 'calib_scalar', 'level_trim', 'excitation_band_gains_db',
              'onset_shift', 'attack_band_gains', 'loudness_db_by_velocity')

_OFFSET = 0xcbf29ce484222325
_PRIME = 0x100000001b3
_MASK = 0xFFFFFFFFFFFFFFFF


def lock(bake):
    """The lock (FNV-1a 64, '0x' and 16 hex digits) of a bake's JSON tree, as delta::lock computes it."""
    out = bytearray()

    def walk(v, skip=()):
        if isinstance(v, dict):
            out.extend(b'{')
            for key, x in v.items():
                if key in skip:
                    continue
                out.extend(key.encode('utf-8') + b'\0')
                walk(x)
            out.extend(b'}')
        elif isinstance(v, list):
            out.extend(b'[')
            for x in v:
                walk(x)
            out.extend(b']')
        elif v is True:
            out.extend(b't')
        elif v is False:
            out.extend(b'f')
        elif v is None:
            out.extend(b'z')
        elif isinstance(v, (int, float)):
            out.extend(b'n' + struct.pack('<d', float(v)))
        elif isinstance(v, str):
            out.extend(b's' + v.encode('utf-8') + b'\0')
        else:
            raise TypeError(f'not a JSON value: {type(v).__name__}')

    if not isinstance(bake, dict):
        raise TypeError('a bake is a JSON object')
    out.extend(b'{')
    for key, x in bake.items():
        if key in SKIPPED_TOP_LEVEL:
            continue
        out.extend(key.encode('utf-8') + b'\0')
        if key == 'slots' and isinstance(x, list):
            out.extend(b'[')
            for slot in x:
                walk(slot, ENTRY_KEYS if isinstance(slot, dict) else ())
            out.extend(b']')
        else:
            walk(x)
    out.extend(b'}')
    h = _OFFSET
    for byte in out:
        h = ((h ^ byte) * _PRIME) & _MASK
    return '0x%016x' % h


def main():
    if len(sys.argv) < 2:
        raise SystemExit('usage: bake_lock.py BAKE.bake.json ...')
    for path in sys.argv[1:]:
        with open(path) as f:
            bake = json.load(f)
        name = os.path.basename(path)
        if isinstance(bake, dict) and bake.get('format') == 'cymbalis-bake':
            print(f'{name} {lock(bake)}')
        else:
            print(f'{name} -')


if __name__ == '__main__':
    main()
