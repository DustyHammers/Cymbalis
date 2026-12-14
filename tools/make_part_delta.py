#!/usr/bin/env python3
"""Make a part delta: a bake file that names a base bake and carries only what differs from it (docs/BUILDS.md,
"Part deltas"; plugin/dsp/PartDelta.h).

    python3 tools/make_part_delta.py FULL BASE OUT
    python3 tools/make_part_delta.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json \\
        resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_9_6_chime_9.bake.json

FULL is the part's full bake, built as docs/BUILDS.md says (a build intermediate, not committed); BASE the full bake
it builds on; OUT the delta, written next to BASE (the plugin resolves a delta against the base bake of that name in
its own folder, or the base's packed bake by name). The delta holds:

  * base: BASE's file name, its n_modes and its shared.freq_hz checksum (fnv1a64), which the loader checks;
  * replace: the top-level values (preset, notes, geometry, stack, tuning) where FULL's differ from BASE's;
  * entries: per entry by name, its stack_row and skip_threshold where FULL's differ from BASE's.

Anything else FULL has that BASE has not, the same, is refused, as is a value FULL lacks and BASE has (a delta
cannot remove one). The delta is written, read back and resolved against BASE as read from its file, and the
result must be FULL value for value (every number bit for bit, the keys in the same order), or nothing is written.

The same rules as the loader's (plugin/dsp/PartDelta.cpp), for tools/apply_tuning.py, which reads and writes a
part delta through load() and make() here.
"""
import argparse
import json
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402

FORMAT = 'cymbalis-part-delta'
VERSION = 1
BAKE_FORMAT = 'cymbalis-bake'
DELTA_KEYS = ('format', 'format_version', 'description', 'generator', 'base', 'replace', 'entries')
BASE_KEYS = ('file', 'n_modes', 'freq_hz_fnv1a64')
TOP_LEVEL = ('preset', 'notes', 'geometry', 'stack', 'tuning')
ENTRY_KEYS = ('stack_row', 'skip_threshold')
SUFFIX = '.bake.json'


class DeltaError(Exception):
    pass


def fail(msg):
    raise SystemExit('make_part_delta: ' + msg)


def bits(x):
    return struct.pack('<d', x) if isinstance(x, float) else x


def same(a, b, where):
    """a == b with every number compared bit for bit and the keys in the same order; the first difference's path,
    or None."""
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


def is_delta(bake):
    return isinstance(bake, dict) and bake.get('format') == FORMAT


def freq_checksum(bake):
    return ((bake.get('shared') or {}).get('freq_hz') or {}).get('fnv1a64')


def check_object(value, what, allowed, name):
    if not isinstance(value, dict):
        raise DeltaError(f'{name}: the part delta\'s {what} must be an object')
    for key, v in value.items():
        if key not in allowed:
            raise DeltaError(f'{name}: a part delta may hold only {", ".join(allowed)} in {what}, not {key!r}')
        if v is None:
            raise DeltaError(f'{name}: the part delta\'s {what}.{key} is null (a delta cannot remove a value)')


def base_file(delta, name):
    """The base bake's file name a delta names (plugin/dsp/PartDelta.cpp, delta::baseFile)."""
    if not is_delta(delta):
        raise DeltaError(f'{name}: not a part delta')
    if delta.get('format_version') != VERSION:
        raise DeltaError(f'{name}: part delta format_version {delta.get("format_version")!r}, this tool reads version {VERSION}')
    check_object(delta, 'the file', DELTA_KEYS, name)
    check_object(delta.get('base'), 'base', BASE_KEYS, name)
    f = delta['base'].get('file')
    if not isinstance(f, str):
        raise DeltaError(f'{name}: the part delta names no base bake (base.file)')
    if len(f) <= len(SUFFIX) or not f.endswith(SUFFIX) or any(c in f for c in '/\\:') or f.startswith('.'):
        raise DeltaError(f'{name}: the part delta must name its base by the bake file\'s name (<name>{SUFFIX}, no '
                         f'folder), not {f!r}')
    return f


def resolve(delta, base, name):
    """The bake a delta stands for: base with the delta's own values (plugin/dsp/PartDelta.cpp, delta::resolve)."""
    file = base_file(delta, name)
    b = delta['base']
    if is_delta(base):
        raise DeltaError(f'{name}: its base {file} is a part delta itself; a delta\'s base must be a full bake '
                         f'(no chains of deltas)')
    if not isinstance(base, dict) or base.get('format') != BAKE_FORMAT:
        raise DeltaError(f'{name}: its base {file} is not a cymbalis bake')
    if not isinstance(b.get('n_modes'), (int, float)) or isinstance(b.get('n_modes'), bool):
        raise DeltaError(f'{name}: the part delta gives no base.n_modes')
    if base.get('n_modes') != b['n_modes']:
        raise DeltaError(f'{name}: made for a base with {b["n_modes"]} modes; {file} has {base.get("n_modes")}')
    if not isinstance(b.get('freq_hz_fnv1a64'), str):
        raise DeltaError(f'{name}: the part delta gives no base.freq_hz_fnv1a64')
    if freq_checksum(base) != b['freq_hz_fnv1a64']:
        raise DeltaError(f'{name}: made for a base whose shared.freq_hz checksum is {b["freq_hz_fnv1a64"]}; {file}\'s '
                         f'is {freq_checksum(base)} (rebuild the delta from its full part bake, docs/BUILDS.md)')
    out = json.loads(json.dumps(base))
    if 'replace' in delta:
        check_object(delta['replace'], 'replace', TOP_LEVEL, name)
        for key, value in delta['replace'].items():
            out[key] = json.loads(json.dumps(value))
    if 'entries' in delta:
        if not isinstance(delta['entries'], dict):
            raise DeltaError(f'{name}: the part delta\'s entries must be an object')
        slots = {s.get('name'): s for s in out.get('slots') or [] if isinstance(s, dict)}
        for entry, values in delta['entries'].items():
            if entry not in slots:
                raise DeltaError(f'{name}: its base {file} has no entry {entry}')
            check_object(values, f'entry {entry}', ENTRY_KEYS, name)
            for key, value in values.items():
                slots[entry][key] = json.loads(json.dumps(value))
    return out


def read_json(path):
    with open(path) as f:
        return json.load(f)


def load(path):
    """The bake at path, a part delta resolved against its base in the same folder: (bake, base path or None)."""
    bake = read_json(path)
    if not is_delta(bake):
        return bake, None
    name = os.path.basename(path)
    base_path = os.path.join(os.path.dirname(path), base_file(bake, name))
    return resolve(bake, read_json(base_path), name), base_path


def make(full, base, file):
    """The part delta that makes `full` from `base`, named `file` (its file name). Raises DeltaError, listing the
    differences, when full differs from base in anything a delta cannot carry."""
    for what, bake in (('the full bake', full), ('the base', base)):
        if not isinstance(bake, dict) or bake.get('format') != BAKE_FORMAT:
            raise DeltaError(f'{what} is not a full cymbalis bake' + (' (it is a part delta)' if is_delta(bake) else ''))
    other = []
    replace = {}
    for key in full:
        if key in TOP_LEVEL:
            if key not in base or same(full[key], base[key], key):
                replace[key] = full[key]
        elif key != 'slots' and (key not in base or same(full[key], base[key], key)):
            other.append(same(full[key], base.get(key), key) if key in base else f'{key} (not in the base)')
    for key in base:
        if key not in full:
            other.append(f'{key} (in the base, not in the full bake)')
    entries = {}
    fs, bs = full.get('slots'), base.get('slots')
    if [s.get('name') for s in fs or []] != [s.get('name') for s in bs or []]:
        other.append('slots (the entries, by name and order)')
    else:
        for f, b in zip(fs, bs):
            mine = {}
            for key in f:
                if key in ENTRY_KEYS:
                    if key not in b or same(f[key], b[key], key):
                        mine[key] = f[key]
                elif key not in b or same(f[key], b[key], key):
                    other.append(f'slots[{f["name"]}].' + (same(f[key], b[key], key) if key in b else f'{key} (not in the base)'))
            for key in b:
                if key not in f:
                    other.append(f'slots[{f["name"]}].{key} (in the base, not in the full bake)')
            if mine:
                entries[f['name']] = mine
    if other:
        raise DeltaError('the full bake differs from the base in what a part delta cannot carry (only '
                         + ', '.join(TOP_LEVEL) + ' and each entry\'s ' + ' and '.join(ENTRY_KEYS) + '): '
                         + '; '.join(other[:12]) + (f'; and {len(other) - 12} more' if len(other) > 12 else ''))
    delta = {
        'format': FORMAT,
        'format_version': VERSION,
        'description': f'A part delta (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"): the bake {file} with '
                       'the values below in place of its own. Resolving it gives back the full part bake it was made '
                       'from, value for value.',
        'generator': 'tools/make_part_delta.py',
        'base': {'file': file, 'n_modes': base['n_modes'], 'freq_hz_fnv1a64': freq_checksum(base)},
    }
    if replace:
        delta['replace'] = replace
    if entries:
        delta['entries'] = entries
    return delta


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('full', help='the part\'s full bake (a build intermediate)')
    ap.add_argument('base', help='the full bake it builds on')
    ap.add_argument('out', help='the delta to write, next to BASE')
    args = ap.parse_args()

    if os.path.dirname(os.path.abspath(args.out)) != os.path.dirname(os.path.abspath(args.base)):
        fail(f'{args.out} must be next to {args.base}: a delta is resolved against the base of that name in its own folder')
    if os.path.abspath(args.out) in (os.path.abspath(args.base), os.path.abspath(args.full)):
        fail('OUT must be a file of its own, not FULL or BASE')
    full, base = read_json(args.full), read_json(args.base)
    file = os.path.basename(args.base)
    try:
        delta = make(full, base, file)
        text = dump_json(delta) + '\n'
        # The check: the delta as written, read back and resolved against BASE as read from its file, is FULL.
        back = resolve(json.loads(text), read_json(args.base), os.path.basename(args.out))
    except DeltaError as e:
        fail(str(e))
    d = same(back, full, 'bake')
    if d:
        fail(f'the delta resolved against {file} differs from {args.full} at {d}; nothing written')
    with open(args.out, 'w') as f:
        f.write(text)
    if same(load(args.out)[0], full, 'bake'):
        fail(f'{args.out} as written does not resolve to {args.full}')
    print(f'{os.path.basename(args.out)}: a part delta of {file}, {len(text)} bytes ({os.path.getsize(args.full)} '
          f'bytes in full); resolves to {os.path.basename(args.full)} value for value')
    print('  replace: ' + (', '.join(delta.get('replace', {})) or 'nothing'))
    for entry, values in delta.get('entries', {}).items():
        print(f'  {entry}: {", ".join(values)}')


if __name__ == '__main__':
    main()
