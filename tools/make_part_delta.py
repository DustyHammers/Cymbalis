#!/usr/bin/env python3
"""Make a part delta: a bake file that names a base bake and carries only what differs from it (docs/BUILDS.md,
"Part deltas"; plugin/dsp/PartDelta.h).

    python3 tools/make_part_delta.py FULL BASE OUT [--derive-chime DIAMETER_IN]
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

--derive-chime D: FULL is a chime of D inches derived from BASE's chime by the chime rule (the project session's
derive_chime.py; docs/PORT_MAP.md, "CHIME STACKS"). The delta then carries the rule (`derive`: its constants and
D) in place of the derived arrays, which the loader computes, and FULL is compared with BASE as the rule derives it.
The rule's arrays come out bit for bit but for mode_step_re and _im, made with exp, cos and sin: there the maths
library may differ from the one that made FULL in the last bits, so they may differ by up to MAX_ULPS units in the
last place (the tool prints the largest); every other value must match bit for bit.

The same rules as the loader's (plugin/dsp/PartDelta.cpp), for tools/apply_tuning.py, which reads and writes a
part delta through load() and make() here.
"""
import argparse
import bisect
import json
import math
import os
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402

FORMAT = 'cymbalis-part-delta'
VERSION = 1
BAKE_FORMAT = 'cymbalis-bake'
DELTA_KEYS = ('format', 'format_version', 'description', 'generator', 'base', 'derive', 'replace', 'entries')
BASE_KEYS = ('file', 'n_modes', 'freq_hz_fnv1a64')
TOP_LEVEL = ('preset', 'notes', 'geometry', 'stack', 'tuning')
ENTRY_KEYS = ('stack_row', 'skip_threshold')
DERIVE_KEYS = ('rule', 'description', 'diameter_in', 'reference_diameter_in', 'thickness_m', 'shear_c',
               'plate_speed_m_s', 'f_max_hz')
CHIME_RULE = 'chime-size'
NOT_FOR_CHIME_RULE = ('added_modes', 'doublets', 'edge_tail', 'hihat', 'chain')
# The arrays the chime rule computes with exp, cos and sin, whose last bits depend on the maths library: the check
# against the full bake allows them MAX_ULPS units in the last place. Every other value must match bit for bit.
LIBM_ARRAYS = ('shared.mode_step_re', 'shared.mode_step_im')
MAX_ULPS = 4
SUFFIX = '.bake.json'


class DeltaError(Exception):
    pass


def fail(msg):
    raise SystemExit('make_part_delta: ' + msg)


def bits(x):
    return struct.pack('<d', x) if isinstance(x, float) else x


def ulps(x, y):
    """How many doubles apart x and y are (both finite, the same sign)."""
    ix, iy = struct.unpack('<q', struct.pack('<d', x))[0], struct.unpack('<q', struct.pack('<d', y))[0]
    return abs(ix - iy) if (ix < 0) == (iy < 0) else None


def same(a, b, where, loose=None):
    """a == b with every number compared bit for bit and the keys in the same order; the first difference's path,
    or None. With `loose` (a dict), the arrays in LIBM_ARRAYS may differ by up to MAX_ULPS in each value (their
    checksums then differ too); loose[path] collects the largest difference found."""
    if loose is not None and isinstance(a, dict) and isinstance(b, dict) and where.endswith(LIBM_ARRAYS):
        if list(a) != list(b) or same(a.get('shape'), b.get('shape'), where + '.shape'):
            return where + ' (shape)'
        x, y = a.get('data'), b.get('data')
        if not isinstance(x, list) or not isinstance(y, list) or len(x) != len(y):
            return where + '.data (length)'
        worst = 0
        for i, (u, v) in enumerate(zip(x, y)):
            n = ulps(float(u), float(v)) if isinstance(u, float) and isinstance(v, float) else None
            if n is None or n > MAX_ULPS:
                return f'{where}.data[{i}] ({u!r} against {v!r}: more than {MAX_ULPS} units in the last place)'
            worst = max(worst, n)
        if worst == 0:
            return same(a, b, where)
        loose[where] = max(loose.get(where, 0), worst)
        return None
    if isinstance(a, dict) and isinstance(b, dict):
        if list(a) != list(b):
            return where + ' (keys)'
        for k in a:
            d = same(a[k], b[k], f'{where}.{k}', loose)
            if d:
                return d
        return None
    if isinstance(a, list) and isinstance(b, list):
        if len(a) != len(b):
            return where + ' (length)'
        for i, (x, y) in enumerate(zip(a, b)):
            d = same(x, y, f'{where}[{i}]', loose)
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


def fnv(values):
    """The bake arrays' checksum (FNV-1a 64 over each value's little-endian double), as tools/bake_preset.py writes it."""
    h = 0xcbf29ce484222325
    for byte in struct.pack(f'<{len(values)}d', *values):
        h = ((h ^ byte) * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '0x%016x' % h


def array_value(shape, data):
    return {'shape': list(shape), 'fnv1a64': fnv(data), 'data': data}


def chime_rule(diameter_in):
    """The derive block of the chime rule for a chime of diameter_in inches, its constants computed as the project
    session's derive_chime.py computes them."""
    nu, kappa2 = 0.34, math.pi ** 2 / 12
    return {
        'rule': CHIME_RULE,
        'description': (
            'A chime of diameter_in from the base\'s chime, taken as a flat bronze plate reference_diameter_in across and '
            'thickness_m (h) thick at every size (docs/PORT_MAP.md, "CHIME STACKS"; the project session\'s '
            'derive_chime.py). Thick-plate bending: w(k) = k^2 h c / sqrt(12) / sqrt(1 + C (k h)^2), with C (shear_c) '
            '= (1 + 2 / (kappa^2 (1 - nu))) / 12, kappa^2 = pi^2 / 12, nu = 0.34, and c (plate_speed_m_s) = '
            'sqrt(E / (rho (1 - nu^2))) x 436 / 423, E = 1e11 Pa, rho = 8600 kg/m^3, calibrated on the lowest mode '
            '(436 Hz recorded, 423 Hz in the plate model). Each mode: k from f by bisection on w(k) = 2 pi f (200 steps '
            'from 1e-3 to 1e5, the midpoint sqrt(lo hi)), then f\' = w(k reference_diameter_in / diameter_in) / 2 pi '
            'and r = f\' / f; T60 / r, drift x r, mode_step from f\' and T60\', the velocity tilt, bow onset and edge '
            'bands from f\', each entry\'s own ring times / r. Modes above f_max_hz leave the entries\' own modes and '
            'are unexcited (exc_norm 0), but stay in the bank.'),
        'diameter_in': float(diameter_in),
        'reference_diameter_in': 9.0,
        'thickness_m': 0.25 * 0.0254,
        'shear_c': (1 + 2 / (kappa2 * (1 - nu))) / 12,
        'plate_speed_m_s': math.sqrt(1.0e11 / (8600 * (1 - nu ** 2))) * 436.0 / 423.0,
        'f_max_hz': 20000.0,
    }


def derive_chime(base, rule, name, file):
    """base with the chime rule applied to its bank (plugin/dsp/PartDelta.cpp, deriveChime, in the same order of
    operations): a new tree; base is not changed."""
    check_object(rule, 'derive', DERIVE_KEYS, name)
    if rule.get('rule') != CHIME_RULE:
        raise DeltaError(f'{name}: the part delta\'s derive.rule is {rule.get("rule")!r}; this tool knows the rule {CHIME_RULE!r}')

    def positive(key):
        v = rule.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or not v > 0:
            raise DeltaError(f'{name}: the part delta\'s derive.{key} must be a number above 0')
        return float(v)
    d, d0, h = positive('diameter_in'), positive('reference_diameter_in'), positive('thickness_m')
    shear_c, c, f_max = positive('shear_c'), positive('plate_speed_m_s'), positive('f_max_hz')
    for key in NOT_FOR_CHIME_RULE:
        if base.get(key) is not None:
            raise DeltaError(f'{name}: the chime rule derives a plain chime; its base {file} has a {key} block')
    out = json.loads(json.dumps(base))
    sh = out.get('shared')
    if not isinstance(out.get('n_modes'), int) or not isinstance(out.get('sample_rate'), (int, float)) \
            or not isinstance(sh, dict) or not isinstance(out.get('slots'), list):
        raise DeltaError(f'{name}: the chime rule needs its base {file}\'s n_modes, sample_rate, shared and slots')
    n, sr = out['n_modes'], float(out['sample_rate'])

    def array(v, where, rank):
        if not isinstance(v, dict) or not isinstance(v.get('shape'), list) or not isinstance(v.get('data'), list):
            raise DeltaError(f'{name}: the chime rule needs {where} in its base {file}')
        if len(v['shape']) != rank or len(v['data']) != math.prod(v['shape']):
            raise DeltaError(f'{name}: {file}\'s {where} does not match its shape')
        if fnv(v['data']) != v.get('fnv1a64'):
            raise DeltaError(f'{name}: {file}\'s {where} does not match its checksum')
        return v['data']

    def bank(key):
        data = array(sh.get(key), f'shared.{key}', 1)
        if len(data) != n:
            raise DeltaError(f'{name}: {file}\'s shared.{key} does not have n_modes values')
        return data
    f, t60, drift = bank('freq_hz'), bank('t60_s'), bank('drift_hz')

    root12 = math.sqrt(12.0)

    def omega(k):
        return k * k * h * c / root12 / math.sqrt(1.0 + shear_c * ((k * h) * (k * h)))
    f2, t602, drift2, r, keep = [], [], [], [], []
    for i, fi in enumerate(f):
        if not (fi > 0 and math.isfinite(fi)):
            raise DeltaError(f'{name}: the chime rule needs every mode of {file} above 0 Hz')
        w = 2.0 * math.pi * fi
        lo, hi = 1e-3, 1e5
        for _ in range(200):
            mid = math.sqrt(lo * hi)
            if omega(mid) > w:
                hi = mid
            else:
                lo = mid
        k = math.sqrt(lo * hi)
        f2.append(omega(k * d0 / d) / (2.0 * math.pi))
        if i > 0 and not f2[i] > f2[i - 1]:
            raise DeltaError(f'{name}: the chime rule changes the order of {file}\'s modes (mode {i})')
        r.append(f2[i] / fi)
        t602.append(t60[i] / r[i])
        drift2.append(drift[i] * r[i])
        keep.append(f2[i] <= f_max)
    ln1000 = 6.907755278982137
    step_re, step_im = [], []
    for i in range(n):
        mag = math.exp(-ln1000 / (t602[i] * sr))
        ang = 2.0 * math.pi * f2[i] / sr
        step_re.append(mag * math.cos(ang))
        step_im.append(mag * math.sin(ang))
    sh['freq_hz'] = array_value([n], f2)
    sh['t60_s'] = array_value([n], t602)
    sh['drift_hz'] = array_value([n], drift2)
    sh['mode_step_re'] = array_value([n], step_re)
    sh['mode_step_im'] = array_value([n], step_im)
    if sh.get('vel_tilt_mode_band') is not None:
        bank('vel_tilt_mode_band')
        sh['vel_tilt_mode_band'] = array_value([n], [int(x >= 500.0) + int(x >= 2000.0) + int(x >= 8000.0) for x in f2])
    if sh.get('bow_onset_mode_band') is not None and sh.get('bow_onset_band_edges_hz') is not None:
        e = array(sh['bow_onset_band_edges_hz'], 'shared.bow_onset_band_edges_hz', 1)
        if len(e) < 2:
            raise DeltaError(f'{name}: {file}\'s shared.bow_onset_band_edges_hz needs two edges or more')
        bank('bow_onset_mode_band')
        sh['bow_onset_mode_band'] = array_value(
            [n], [min(max(bisect.bisect_right(e, x) - 1, 0), len(e) - 2) for x in f2])
    if not all(keep):
        exc = bank('exc_norm')
        sh['exc_norm'] = array_value([n], [float(x) if kept else 0.0 for x, kept in zip(exc, keep)])
    z = out.get('edge_npz')
    if isinstance(z, dict) and z:
        env = z.get('envelopes')
        array(env, 'edge_npz.envelopes', 3)
        if env['shape'][2] == 0:
            raise DeltaError(f'{name}: {file}\'s edge_npz.envelopes has no bands')
        top = env['shape'][2] - 1
        if len(array(z.get('band_index'), 'edge_npz.band_index', 1)) != n:
            raise DeltaError(f'{name}: {file}\'s edge_npz.band_index does not have n_modes values')
        z['band_index'] = array_value(
            [n], [min(max(math.floor(3.0 * math.log2(max(x, 1.0) / 89.0899)), 0), top) for x in f2])
    for slot in out['slots']:
        if slot.get('envelope_npz') is not None:
            raise DeltaError(f'{name}: the chime rule derives a plain chime; its base {file} has an entry with its '
                             f'own envelope data')
        own = slot.get('own_modes')
        if own is None:
            continue
        where = f'own_modes of entry {slot.get("name")}'
        idx = array(own.get('indices'), where + ' (indices)', 1)
        weight = array(own.get('weight'), where + ' (weight)', 2)
        ring = array(own.get('ring_time_s'), where + ' (ring_time_s)', 2)
        m, rows = len(idx), own['ring_time_s']['shape'][0]
        if own['weight']['shape'][1] != m or own['ring_time_s']['shape'][1] != m:
            raise DeltaError(f'{name}: {file}\'s {where} does not match its indices')
        if any(not isinstance(x, int) or not 0 <= x < n for x in idx):
            raise DeltaError(f'{name}: {file}\'s {where} names a mode outside the bank')
        ring = [ring[row * m + j] / r[idx[j]] for row in range(rows) for j in range(m)]
        if not all(keep):
            kept = [j for j in range(m) if keep[idx[j]]]
            own['indices'] = array_value([len(kept)], [idx[j] for j in kept])
            wrows = own['weight']['shape'][0]
            own['weight'] = array_value([wrows, len(kept)], [weight[row * m + j] for row in range(wrows) for j in kept])
            ring = [ring[row * m + j] for row in range(rows) for j in kept]
            m = len(kept)
        own['ring_time_s'] = array_value([rows, m], ring)
    return out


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
    out = derive_chime(base, delta['derive'], name, file) if 'derive' in delta else json.loads(json.dumps(base))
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


def make(full, base, file, derive=None):
    """The part delta that makes `full` from `base`, named `file` (its file name), with the derive block `derive`
    (chime_rule()) if given: then `full` is compared with the base as the rule derives it, the arrays in LIBM_ARRAYS
    to within MAX_ULPS. Raises DeltaError, listing the differences, when full differs from base in anything a delta
    cannot carry."""
    for what, bake in (('the full bake', full), ('the base', base)):
        if not isinstance(bake, dict) or bake.get('format') != BAKE_FORMAT:
            raise DeltaError(f'{what} is not a full cymbalis bake' + (' (it is a part delta)' if is_delta(bake) else ''))
    base_file_name, base_checksum = file, freq_checksum(base)
    if derive is not None:
        base = derive_chime(base, derive, 'the delta', file)
    loose = {} if derive is not None else None

    def differs(a, b, where):
        return same(a, b, where, loose)
    other = []
    replace = {}
    for key in full:
        if key in TOP_LEVEL:
            if key not in base or differs(full[key], base[key], key):
                replace[key] = full[key]
        elif key != 'slots' and (key not in base or differs(full[key], base[key], key)):
            other.append(differs(full[key], base.get(key), key) if key in base else f'{key} (not in the base)')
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
                    if key not in b or differs(f[key], b[key], key):
                        mine[key] = f[key]
                elif key not in b or differs(f[key], b[key], key):
                    other.append(f'slots[{f["name"]}].' + (differs(f[key], b[key], key) if key in b else f'{key} (not in the base)'))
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
        'base': {'file': base_file_name, 'n_modes': base['n_modes'], 'freq_hz_fnv1a64': base_checksum},
    }
    if derive is not None:
        delta['description'] = (f'A part delta (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"): the bake {file} '
                                 'derived by the rule below, with the values below in place of its own. Resolving it '
                                 'gives back the full part bake it was made from, value for value but for the last '
                                 'bits of mode_step (the maths library\'s exp, cos and sin).')
        delta['derive'] = derive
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
    ap.add_argument('--derive-chime', type=float, metavar='DIAMETER_IN',
                    help='FULL is BASE\'s chime derived to this diameter by the chime rule: the delta carries the rule')
    args = ap.parse_args()

    if os.path.dirname(os.path.abspath(args.out)) != os.path.dirname(os.path.abspath(args.base)):
        fail(f'{args.out} must be next to {args.base}: a delta is resolved against the base of that name in its own folder')
    if os.path.abspath(args.out) in (os.path.abspath(args.base), os.path.abspath(args.full)):
        fail('OUT must be a file of its own, not FULL or BASE')
    full, base = read_json(args.full), read_json(args.base)
    file = os.path.basename(args.base)
    derive = chime_rule(args.derive_chime) if args.derive_chime is not None else None
    loose = {} if derive is not None else None
    try:
        delta = make(full, base, file, derive)
        text = dump_json(delta) + '\n'
        # The check: the delta as written, read back and resolved against BASE as read from its file, is FULL.
        back = resolve(json.loads(text), read_json(args.base), os.path.basename(args.out))
    except DeltaError as e:
        fail(str(e))
    d = same(back, full, 'bake', loose)
    if d:
        fail(f'the delta resolved against {file} differs from {args.full} at {d}; nothing written')
    with open(args.out, 'w') as f:
        f.write(text)
    if same(load(args.out)[0], full, 'bake', loose):
        fail(f'{args.out} as written does not resolve to {args.full}')
    print(f'{os.path.basename(args.out)}: a part delta of {file}, {len(text)} bytes ({os.path.getsize(args.full)} '
          f'bytes in full); resolves to {os.path.basename(args.full)} value for value'
          + (f' (mode_step to within {MAX_ULPS} units in the last place)' if derive is not None else ''))
    if derive is not None:
        print(f'  derive: the chime rule, {derive["diameter_in"]:g}" from {derive["reference_diameter_in"]:g}"; '
              + ', '.join(f'{k} within {v} unit{"" if v == 1 else "s"} in the last place' for k, v in sorted(loose.items()))
              + ('; every other value bit for bit' if loose else 'every value bit for bit'))
    print('  replace: ' + (', '.join(delta.get('replace', {})) or 'nothing'))
    for entry, values in delta.get('entries', {}).items():
        print(f'  {entry}: {", ".join(values)}')


if __name__ == '__main__':
    main()
