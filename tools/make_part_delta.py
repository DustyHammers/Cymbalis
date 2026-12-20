#!/usr/bin/env python3
"""Make a part delta: a bake file that names a base bake and carries only what differs from it (docs/BUILDS.md,
"Part deltas"; plugin/dsp/PartDelta.h). A delta may stand for a stack part (the CHIME STACKS' chimes) or for a whole
preset (the SPLASHES, 18" CHINA LOW, 15" RAVEN HIHATS).

    python3 tools/make_part_delta.py FULL BASE OUT [--derive-chime DIAMETER_IN | --derive-splash RULE.json |
                                                    --derive-china RULE.json | --derive-hats RULE.json]
    python3 tools/make_part_delta.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json \\
        resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_9_6_chime_9.bake.json

FULL is the full bake, built as docs/BUILDS.md says (a build intermediate, not committed); BASE the full bake it
builds on; OUT the delta, written next to BASE (the plugin resolves a delta against the base bake of that name in its
own folder, or the base's packed bake by name). The delta holds:

  * base: BASE's file name, its n_modes and its shared.freq_hz checksum (fnv1a64), which the loader checks; with the
    splash and china rules also its lock (lock_fnv1a64, tools/bake_lock.py), which the loader checks too;
  * replace: the top-level values (preset, notes, geometry, stack, tuning) where FULL's differ from BASE's;
  * entries: per entry by name, the values an entry may carry (ENTRY_KEYS: stack_row, skip_threshold, the tunable
    values calib_scalar, level_trim, excitation_band_gains_db, onset_shift and attack_band_gains, and the loudness
    table loudness_db_by_velocity) where FULL's differ from BASE's.

A value FULL lacks and BASE has is written as null ("this entry has none", format version 2) where it is an entry's
tunable value, skip threshold or loudness table, or the tuning block; anything else FULL has that BASE has not, the same, is refused,
as is any other value FULL lacks and BASE has. The delta is written, read back and resolved against BASE as read from
its file, and the result must be FULL value for value (every number bit for bit, the keys in the same order), or
nothing is written.

The format's version: 1 for a delta that holds only what version 1 had (the chime rule; entries' stack_row and
skip_threshold; no null, no lock), else 2. Both are read.

--derive-chime D: FULL is a chime of D inches derived from BASE's chime by the chime rule (the project session's
derive_chime.py; docs/PORT_MAP.md, "CHIME STACKS"). The delta then carries the rule (`derive`: its constants and
D) in place of the derived arrays, which the loader computes, and FULL is compared with BASE as the rule derives it.
The rule's arrays come out bit for bit but for mode_step_re and _im, made with exp, cos and sin: there the maths
library may differ from the one that made FULL in the last bits, so they may differ by up to 4 units in the last
place (the tool prints the largest); every other value must match bit for bit.

--derive-splash RULE.json: FULL is a splash made from BASE (16" THIN CRASH) by the splash rule with the rule data
file RULE.json (presets/splash_<d>/data/, format cymbalis-splash-rule-data; docs/PORT_MAP.md, "SPLASHES"). The delta
carries the rule (`derive`: its values and the three scatter arrays) and BASE's lock. FULL's t60_s, exc_norm,
edge_weight, bell_weight, mode_step_re and _im, edge velw and edge envelopes go through log, exp and pow, and may differ
from the rule's by up to 64 units in the last place (the tool prints the largest); every other value must match bit
for bit. The delta's replace holds FULL's preset, notes, geometry and tuning, and its entries every entry's
skip_threshold, tunable values and loudness table (or null where it has none), whether or not they equal BASE's: so a
re-tune of BASE never reaches the splash.

--derive-china RULE.json: FULL is a china made from BASE (22" SWISH) by the china rule with the rule data file
RULE.json (presets/china_18_low/data/, format cymbalis-china-rule-data; docs/PORT_MAP.md, "18\" CHINA LOW"): every
mode keeps its own edge envelope band, the edge envelopes are made faster (the rise to each band's peak faster again),
the bank is voiced (band gains, a few modes detuned), the edge's highs explode at high velocities, and the base's sizzle
chain block is removed. As with the splash rule, the delta carries the rule (`derive`: its values, voice_gains,
detune, explode and the three scatter arrays) and BASE's lock, the same arrays may differ by up to 64 units in the last
place, and replace and entries hold the same.

--derive-hats RULE.json: FULL is a pair of hi-hats made from BASE (14" HI HATS) by the hats rule with the rule data
file RULE.json (presets/raven_hihats_15/data/, format cymbalis-hats-rule-data; docs/PORT_MAP.md, "15\" RAVEN
HIHATS"): the bank pitched down below pitch_to_hz, each mode's envelope band taken again from its new frequency, the
weaker mode of each close strong pair lowered, the knots' band envelopes smoothed after their peak and voiced. As with
the splash rule, the delta carries the rule (`derive`: its values, its reference knot and its 22 band gains) and BASE's
lock; mode_step_re and _im and the knots' envelopes and weights go through log, exp and pow and may differ by up to 64
units in the last place; replace and entries hold the same.

The same rules as the loader's (plugin/dsp/PartDelta.cpp), for tools/apply_tuning.py, which reads and writes a
part delta through load() and make() here.
"""
import argparse
import bisect
import json
import math
import os
import re
import struct
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import bake_lock  # noqa: E402

FORMAT = 'cymbalis-part-delta'
VERSIONS = (1, 2)
BAKE_FORMAT = 'cymbalis-bake'
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DELTA_KEYS = ('format', 'format_version', 'description', 'generator', 'base', 'derive', 'replace', 'entries')
BASE_KEYS = ('file', 'n_modes', 'freq_hz_fnv1a64', 'lock_fnv1a64')
TOP_LEVEL = ('preset', 'notes', 'geometry', 'stack', 'tuning')
# The values an entry may carry: its stack row, its skip threshold, its tunable values (the values
# tools/apply_tuning.py writes into an entry: DELTA_SLOT_KEYS there, and calib_scalar) and its loudness table
# (EDGE SWELL's, tools/set_loudness_tables.py; docs/TUNING.md, "EDGE SWELL").
TUNABLE_KEYS = ('calib_scalar', 'level_trim', 'excitation_band_gains_db', 'onset_shift', 'attack_band_gains')
LOUDNESS_KEY = 'loudness_db_by_velocity'
ENTRY_KEYS = ('stack_row', 'skip_threshold') + TUNABLE_KEYS + (LOUDNESS_KEY,)
# What a delta may give as null, "none" (format version 2): an entry's skip threshold, tunable values and loudness
# table, the tuning block.
NULLABLE_ENTRY_KEYS = ('skip_threshold',) + TUNABLE_KEYS + (LOUDNESS_KEY,)
NULLABLE_TOP_LEVEL = ('tuning',)
VERSION_1_ENTRY_KEYS = ('stack_row', 'skip_threshold')
assert ENTRY_KEYS == bake_lock.ENTRY_KEYS

CHIME_RULE = 'chime-size'
CHIME_KEYS = ('rule', 'description', 'diameter_in', 'reference_diameter_in', 'thickness_m', 'shear_c',
              'plate_speed_m_s', 'f_max_hz')
NOT_FOR_CHIME_RULE = ('added_modes', 'doublets', 'edge_tail', 'hihat', 'chain')
SPLASH_RULE = 'splash'
SPLASH_FORMAT = 'cymbalis-splash-rule-data'
SPLASH_POSITIVE = ('f_ratio', 't_ratio', 'tilt_from_hz', 'f_max_hz', 'tip_t60_scale', 'tip_pivot_hz')
SPLASH_FINITE = ('tail_exp', 'env_fade_from_s', 'env_fade_db_s', 'tilt_db_oct', 'tip_tilt_db_oct')
SPLASH_VALUES = ('f_ratio', 't_ratio', 'tail_exp', 'env_fade_from_s', 'env_fade_db_s', 'tilt_db_oct', 'tilt_from_hz',
                 'f_max_hz', 'tip_t60_scale', 'tip_tilt_db_oct', 'tip_pivot_hz')
SPLASH_ARRAYS = ('freq_scatter', 't60_scatter', 'level_scatter_db')
SPLASH_KEYS = ('rule', 'description') + SPLASH_VALUES + SPLASH_ARRAYS
NOT_FOR_SPLASH_RULE = ('added_modes', 'doublets', 'hihat', 'chain')
CHINA_RULE = 'china'
CHINA_FORMAT = 'cymbalis-china-rule-data'
CHINA_POSITIVE = ('f_ratio', 't_ratio', 'f_max_hz', 'attack', 'peak_search_s')
CHINA_VALUES = ('f_ratio', 't_ratio', 'tail_exp', 'f_max_hz', 'attack', 'peak_search_s', 'env_fade_from_s',
                'env_fade_db_s')
# The explosive edge's values: those above 0, and the rest (finite; v_from below 1).
CHINA_EXPLODE_POSITIVE = ('f_from_hz', 'f_full_hz', 'band_f_scale', 'attack', 'fall', 'swell_rise_s', 'swell_tau_s')
CHINA_EXPLODE = ('v_from', 'f_from_hz', 'f_full_hz', 'band_f_scale', 'attack', 'fall', 'swell_db', 'swell_rise_s',
                 'swell_hold_s', 'swell_tau_s')
CHINA_ARRAYS = SPLASH_ARRAYS
CHINA_KEYS = ('rule', 'description') + CHINA_VALUES + ('voice_gains', 'detune', 'explode') + CHINA_ARRAYS
# The edge envelopes' bands the china rule reads: SWISH's, a tenth of a decade each from 100 Hz.
CHINA_BANDS = 20
NOT_FOR_CHINA_RULE = ('added_modes', 'doublets', 'hihat')
HATS_RULE = 'hats'
HATS_FORMAT = 'cymbalis-hats-rule-data'
HATS_POSITIVE = ('pitch_ratio_low', 'pitch_from_hz', 'pitch_to_hz', 'beat_hz', 'pair_floor', 'smooth_fade_frames')
HATS_VALUES = ('pitch_ratio_low', 'pitch_from_hz', 'pitch_to_hz', 'beat_hz', 'pair_within_db', 'pair_floor', 'pair_cut_db',
               'smooth_sigma_frames', 'smooth_keep_frames', 'smooth_fade_frames')
HATS_KEYS = ('rule', 'description') + HATS_VALUES + ('pair_knot', 'band_gains_db')
HATS_BANDS = 22
# A base the hats rule cannot derive from: blocks of more than the one bank and its hi-hat block.
NOT_FOR_HATS_RULE = ('added_modes', 'doublets', 'edge_tail', 'chain')
HATS_ENVELOPES = ('stick', 'raw', 'stick_free')
HATS_WEIGHTS = ('weights', 'weights_free')
# With the splash and china rules (a delta that is a whole preset) the delta's replace always holds these (the tuning
# block as null where FULL has none).
SPLASH_REPLACE = ('preset', 'notes', 'geometry', 'tuning')
WHOLE_PRESET_RULES = (SPLASH_RULE, CHINA_RULE, HATS_RULE)
# The arrays each rule computes with the maths library (log, exp, pow, cos, sin), whose last bits depend on it: the
# check against the full bake allows them up to the rule's units in the last place. Every other value bit for bit.
LOOSE = {
    CHIME_RULE: (('shared.mode_step_re', 'shared.mode_step_im'), 4),
    SPLASH_RULE: (('shared.t60_s', 'shared.exc_norm', 'shared.edge_weight', 'shared.bell_weight',
                   'shared.mode_step_re', 'shared.mode_step_im', 'edge_npz.velw', 'edge_npz.envelopes'), 64),
    CHINA_RULE: (('shared.t60_s', 'shared.exc_norm', 'shared.edge_weight', 'shared.bell_weight',
                  'shared.mode_step_re', 'shared.mode_step_im', 'edge_npz.velw', 'edge_npz.envelopes'), 64),
    HATS_RULE: (('shared.mode_step_re', 'shared.mode_step_im') + tuple(f'].{k}' for k in HATS_ENVELOPES + HATS_WEIGHTS), 64),
}
SUFFIX = '.bake.json'


class DeltaError(Exception):
    pass


class Loose:
    """The arrays a rule's check allows to differ in their last bits, by how much, and the largest difference found
    in each (worst, by path)."""

    def __init__(self, rule):
        self.arrays, self.max_ulps = LOOSE[rule]
        self.worst = {}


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
    or None. With `loose` (a Loose), its arrays may differ by up to its max_ulps in each value (their checksums then
    differ too); loose.worst[path] collects the largest difference found."""
    if loose is not None and isinstance(a, dict) and isinstance(b, dict) and where.endswith(loose.arrays):
        if list(a) != list(b) or same(a.get('shape'), b.get('shape'), where + '.shape'):
            return where + ' (shape)'
        x, y = a.get('data'), b.get('data')
        if not isinstance(x, list) or not isinstance(y, list) or len(x) != len(y):
            return where + '.data (length)'
        worst = 0
        for i, (u, v) in enumerate(zip(x, y)):
            n = ulps(float(u), float(v)) if isinstance(u, float) and isinstance(v, float) else None
            if n is None or n > loose.max_ulps:
                return f'{where}.data[{i}] ({u!r} against {v!r}: more than {loose.max_ulps} units in the last place)'
            worst = max(worst, n)
        key = where.split('.', 1)[1] if where.startswith('bake.') else where
        loose.worst[key] = max(loose.worst.get(key, 0), worst)
        if worst == 0:
            return same(a, b, where)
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


def check_object(value, what, allowed, name, nullable=()):
    if not isinstance(value, dict):
        raise DeltaError(f'{name}: the part delta\'s {what} must be an object')
    for key, v in value.items():
        if key not in allowed:
            raise DeltaError(f'{name}: a part delta may hold only {", ".join(allowed)} in {what}, not {key!r}')
        if v is None and key not in nullable:
            raise DeltaError(f'{name}: the part delta\'s {what}.{key} is null (a delta cannot remove a value)')


def base_file(delta, name):
    """The base bake's file name a delta names (plugin/dsp/PartDelta.cpp, delta::baseFile)."""
    if not is_delta(delta):
        raise DeltaError(f'{name}: not a part delta')
    v = delta.get('format_version')
    if isinstance(v, bool) or v not in VERSIONS:
        raise DeltaError(f'{name}: part delta format_version {v!r}, this tool reads versions 1 and 2')
    check_object(delta, 'the file', DELTA_KEYS, name)
    check_object(delta.get('base'), 'base', BASE_KEYS, name)
    f = delta['base'].get('file')
    if not isinstance(f, str):
        raise DeltaError(f'{name}: the part delta names no base bake (base.file)')
    if len(f) <= len(SUFFIX) or not f.endswith(SUFFIX) or any(c in f for c in '/\\:') or f.startswith('.'):
        raise DeltaError(f'{name}: the part delta must name its base by the bake file\'s name (<name>{SUFFIX}, no '
                         f'folder), not {f!r}')
    return f


def needs_version_2(delta):
    """What in a delta version 1 had not (so the delta is format version 2), or None."""
    if 'lock_fnv1a64' in (delta.get('base') or {}):
        return 'a lock on its base (base.lock_fnv1a64)'
    if isinstance(delta.get('derive'), dict) and delta['derive'].get('rule') == SPLASH_RULE:
        return 'the splash rule'
    if isinstance(delta.get('derive'), dict) and delta['derive'].get('rule') == CHINA_RULE:
        return 'the china rule'
    if isinstance(delta.get('derive'), dict) and delta['derive'].get('rule') == HATS_RULE:
        return 'the hats rule'
    for key, value in (delta.get('replace') or {}).items():
        if value is None:
            return f'replace.{key} null'
    for entry, values in (delta.get('entries') or {}).items():
        for key, value in values.items():
            if key not in VERSION_1_ENTRY_KEYS:
                return f'entry {entry}\'s {key}'
            if value is None:
                return f'entry {entry}\'s {key} null'
    return None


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
    check_object(rule, 'derive', CHIME_KEYS, name)
    if rule.get('rule') != CHIME_RULE:
        raise DeltaError(f'{name}: the part delta\'s derive.rule is {rule.get("rule")!r}, not the chime rule {CHIME_RULE!r}')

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


def splash_rule(data, source):
    """The derive block of the splash rule from a rule data file's tree (presets/splash_<d>/data/<preset>_rule.json,
    format cymbalis-splash-rule-data), named `source`: its values and its three scatter arrays as bake arrays."""
    if not isinstance(data, dict) or data.get('format') != SPLASH_FORMAT or data.get('format_version') != 1:
        raise DeltaError(f'{source}: not splash rule data ({SPLASH_FORMAT}, version 1)')
    rule = {
        'rule': SPLASH_RULE,
        'description': (
            f'The splash rule (docs/PORT_MAP.md, "SPLASHES") with the values of {source}: a smaller, faster cymbal '
            'from the base\'s bank, in this order. (1) Each frequency (f x f_ratio) x freq_scatter[i], the whole array '
            'sorted rising; each ring time (T60 / t_ratio) x t60_scatter[i], by index. (2) Every ring time above their '
            'median (the mean of the two middle values) T x (median / T)^(1 - tail_exp). (3) Per mode, lvl_jit = '
            '10^(level_scatter_db / 20) and lvl = 10^((level_scatter_db + tilt_db_oct log2(max(f\', tilt_from_hz) / '
            'tilt_from_hz)) / 20). (4) drift x f_ratio; the onset peak times / t_ratio; the velocity tilt and bow onset '
            'bands from f\'; exc_norm, edge_weight and bell_weight x lvl, 0 at or above f_max_hz (those modes stay in '
            'the bank). (5) The edge envelopes: each mode\'s band from f\'; every row moved -3 log2(f_ratio) bands as '
            'PITCH moves them; in ln(max(e, 1e-30)), frame k reads the old frame at k t_ratio (linear between frames, '
            'past the last at its last ten frames\' slope), minus the fade max(k frame_dur_s - env_fade_from_s, 0) '
            'env_fade_db_s / 20 ln 10, plus the tilt tilt_db_oct log2(max(fc, tilt_from_hz) / tilt_from_hz) / 20 ln 10 '
            '(fc = 89.0899 x 2^((b + 0.5) / 3)), then exp; rms_correction moved the same; onset_s / t_ratio; velw x '
            'lvl_jit, 0 at or above f_max_hz. (6) The edge tail\'s start_s and times_s / t_ratio. (7) The TIP: '
            'exc_norm x 10^(tip_tilt_db_oct log2(max(f\', 20) / tip_pivot_hz) / 20); every ring time x tip_t60_scale; '
            'mode_step from the final frequencies and ring times. The scatter is stored as drawn (numpy default_rng '
            'in the project session) and never drawn again.'),
    }
    for key in SPLASH_VALUES:
        v = data.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
            raise DeltaError(f'{source}: {key} must be a number')
        rule[key] = float(v)
    for key in SPLASH_ARRAYS:
        v = data.get(key)
        if not isinstance(v, list) or not v or any(isinstance(x, bool) or not isinstance(x, (int, float)) for x in v):
            raise DeltaError(f'{source}: {key} must be a list of numbers')
        values = [float(x) for x in v]
        rule[key] = array_value([len(values)], values)
    return rule


def derive_splash(base, rule, name, file):
    """base with the splash rule applied (plugin/dsp/PartDelta.cpp, deriveSplash, in the same order of operations:
    the project session's splash_rule_ref.py): a new tree; base is not changed."""
    check_object(rule, 'derive', SPLASH_KEYS, name)
    if rule.get('rule') != SPLASH_RULE:
        raise DeltaError(f'{name}: the part delta\'s derive.rule is {rule.get("rule")!r}, not the splash rule {SPLASH_RULE!r}')

    def number(key, positive):
        v = rule.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or (positive and not v > 0):
            raise DeltaError(f'{name}: the part delta\'s derive.{key} must be a number' + (' above 0' if positive else ''))
        return float(v)
    val = {key: number(key, key in SPLASH_POSITIVE) for key in SPLASH_VALUES}
    for key in NOT_FOR_SPLASH_RULE:
        if base.get(key) is not None:
            raise DeltaError(f'{name}: the splash rule derives a cymbal of one bank; its base {file} has a {key} block')
    out = json.loads(json.dumps(base))
    sh, z, et = out.get('shared'), out.get('edge_npz'), out.get('edge_tail')
    if not isinstance(out.get('n_modes'), int) or not isinstance(out.get('sample_rate'), (int, float)) \
            or not isinstance(sh, dict) or not isinstance(out.get('slots'), list) \
            or not isinstance((out.get('constants') or {}).get('log1000'), (int, float)):
        raise DeltaError(f'{name}: the splash rule needs its base {file}\'s n_modes, sample_rate, constants.log1000, '
                         f'shared and slots')
    if not isinstance(z, dict) or not z or not isinstance(et, dict) or not et:
        raise DeltaError(f'{name}: the splash rule needs its base {file}\'s recorded edge (edge_npz and edge_tail)')
    n, sr, l1000 = out['n_modes'], float(out['sample_rate']), float(out['constants']['log1000'])

    def array(v, where, rank, of=None):
        """A checked bake array's data: its shape's rank, its last dimension `of` if given, its checksum."""
        if not isinstance(v, dict) or not isinstance(v.get('shape'), list) or not isinstance(v.get('data'), list):
            raise DeltaError(f'{name}: the splash rule needs {where}')
        if len(v['shape']) != rank or len(v['data']) != math.prod(v['shape']) or (of is not None and v['shape'][-1] != of):
            raise DeltaError(f'{name}: {where} does not match its shape' + ('' if of is None else ' (n_modes per row)'))
        if fnv(v['data']) != v.get('fnv1a64'):
            raise DeltaError(f'{name}: {where} does not match its checksum')
        return v['data']

    def bank(key):
        return array(sh.get(key), f'{file}\'s shared.{key}', 1, n)

    def scatter(key, positive):
        data = array(rule.get(key), f'the part delta\'s derive.{key}', 1, n)
        if any(isinstance(x, bool) or not isinstance(x, (int, float)) or not math.isfinite(x) or (positive and not x > 0)
               for x in data):
            raise DeltaError(f'{name}: the part delta\'s derive.{key} must hold finite numbers' + (' above 0' if positive else ''))
        return data
    rf, rt = val['f_ratio'], val['t_ratio']
    fj, tj, dbj = scatter('freq_scatter', True), scatter('t60_scatter', True), scatter('level_scatter_db', False)
    f, t60 = bank('freq_hz'), bank('t60_s')
    # 1. Frequency x f_ratio, the scatter, sorted rising; ring time / t_ratio, the scatter, by index.
    f2 = sorted((f[i] * rf) * fj[i] for i in range(n))
    t2 = [(t60[i] / rt) * tj[i] for i in range(n)]
    # 2. Ring times above the median pulled toward it.
    srt = sorted(t2)
    med = (srt[n // 2 - 1] + srt[n // 2]) / 2 if n % 2 == 0 else srt[n // 2]
    e = 1 - val['tail_exp']
    t2 = [t * math.pow(med / t, e) if t > med else t for t in t2]
    # 3. Per-mode level: the scatter, and the tilt above tilt_from_hz.
    tf, tilt = val['tilt_from_hz'], val['tilt_db_oct']
    lvl_jit = [math.pow(10, d / 20) for d in dbj]
    lvl = [math.pow(10, (dbj[i] + tilt * math.log2(max(f2[i], tf) / tf)) / 20) for i in range(n)]
    # 4. The bank.
    sh['freq_hz'] = array_value([n], f2)
    sh['drift_hz'] = array_value([n], [d * rf for d in bank('drift_hz')])
    for key in ('pk_t_bow_s', 'pk_t_edge_s', 'pk_t_edge_by_vel_s'):
        if sh.get(key) is not None:
            shape = sh[key].get('shape') if isinstance(sh[key], dict) else None
            data = array(sh[key], f'{file}\'s shared.{key}', len(shape) if isinstance(shape, list) else 1, n)
            sh[key] = array_value(shape, [v / rt for v in data])
    if sh.get('vel_tilt_mode_band') is not None:
        bank('vel_tilt_mode_band')
        sh['vel_tilt_mode_band'] = array_value([n], [int(x >= 500.0) + int(x >= 2000.0) + int(x >= 8000.0) for x in f2])
    if sh.get('bow_onset_mode_band') is not None and sh.get('bow_onset_band_edges_hz') is not None:
        edges = array(sh['bow_onset_band_edges_hz'], f'{file}\'s shared.bow_onset_band_edges_hz', 1)
        if len(edges) < 2:
            raise DeltaError(f'{name}: {file}\'s shared.bow_onset_band_edges_hz needs two edges or more')
        bank('bow_onset_mode_band')
        sh['bow_onset_mode_band'] = array_value(
            [n], [min(max(bisect.bisect_right(edges, x) - 1, 0), len(edges) - 2) for x in f2])
    fmax = val['f_max_hz']
    hi = [x >= fmax for x in f2]
    for key in ('exc_norm', 'edge_weight', 'bell_weight'):
        v = bank(key)
        sh[key] = array_value([n], [0.0 if hi[i] else v[i] * lvl[i] for i in range(n)])
    # 5. The recorded edge envelopes: up the bands as PITCH moves them, faster in time, the fade and the tilt.
    env = array(z.get('envelopes'), f'{file}\'s edge_npz.envelopes', 3)
    nv, nfr, nb = z['envelopes']['shape']
    if nb == 0 or nfr < 11:
        raise DeltaError(f'{name}: the splash rule needs {file}\'s edge envelopes with bands and 11 frames or more')
    array(z.get('band_index'), f'{file}\'s edge_npz.band_index', 1, n)
    z['band_index'] = array_value(
        [n], [int(min(max(math.floor(3 * math.log2(max(x, 1.0) / 89.0899)), 0), nb - 1)) for x in f2])
    s = -3.0 * math.log2(rf)

    def shift(row):  # the engine's shiftBands rule (plugin/dsp/Bake.cpp)
        out_row = []
        for b in range(len(row)):
            pos = min(max(b + s, 0.0), len(row) - 1)
            lo = int(math.floor(pos))
            h = min(lo + 1, len(row) - 1)
            w = pos - lo
            out_row.append(row[lo] * (1 - w) + row[h] * w)
        return out_row
    for key in ('frame_dur_s', 'onset_s'):
        if isinstance(z.get(key), bool) or not isinstance(z.get(key), (int, float)):
            raise DeltaError(f'{name}: the splash rule needs {file}\'s edge_npz.{key}')
    lg = [[[math.log(max(x, 1e-30)) for x in shift(env[(v * nfr + k) * nb:(v * nfr + k + 1) * nb])]
           for k in range(nfr)] for v in range(nv)]
    fd, f0, fdb, ln10 = float(z['frame_dur_s']), val['env_fade_from_s'], val['env_fade_db_s'], math.log(10)
    fc = [89.0899 * math.pow(2, (b + 0.5) / 3) for b in range(nb)]
    tiltb = [tilt * math.log2(max(c, tf) / tf) / 20 * ln10 for c in fc]
    env2 = []
    for v in range(nv):
        last, early = lg[v][nfr - 1], lg[v][nfr - 11]
        slope = [(last[b] - early[b]) / 10.0 for b in range(nb)]
        for k in range(nfr):
            pos = k * rt
            lo = min(int(math.floor(pos)), nfr - 1)
            h = min(lo + 1, nfr - 1)
            w = min(max(pos - lo, 0), 1)
            if pos > nfr - 1:
                row = [last[b] + slope[b] * (pos - (nfr - 1)) for b in range(nb)]
            else:
                row = [lg[v][lo][b] * (1 - w) + lg[v][h][b] * w for b in range(nb)]
            fade = max(k * fd - f0, 0) * fdb / 20 * ln10
            env2 += [math.exp((row[b] - fade) + tiltb[b]) for b in range(nb)]
    z['envelopes'] = array_value([nv, nfr, nb], env2)
    if z.get('rms_correction') is not None:
        rc = array(z['rms_correction'], f'{file}\'s edge_npz.rms_correction', 1)
        z['rms_correction'] = array_value([len(rc)], shift(rc))
    z['onset_s'] = z['onset_s'] / rt
    vw = array(z.get('velw'), f'{file}\'s edge_npz.velw', 2, n)
    z['velw'] = array_value(z['velw']['shape'], [0.0 if hi[i] else vw[r * n + i] * lvl_jit[i]
                                                 for r in range(len(vw) // n) for i in range(n)])
    # 6. The edge tail, faster in time.
    if isinstance(et.get('start_s'), bool) or not isinstance(et.get('start_s'), (int, float)):
        raise DeltaError(f'{name}: the splash rule needs {file}\'s edge_tail.start_s')
    et['start_s'] = et['start_s'] / rt
    times = array(et.get('times_s'), f'{file}\'s edge_tail.times_s', 1)
    et['times_s'] = array_value([len(times)], [t / rt for t in times])
    # 7. The TIP: the bow's excitation tilted about tip_pivot_hz, every ring time x tip_t60_scale, the steps.
    tt, pv = val['tip_tilt_db_oct'], val['tip_pivot_hz']
    ex = sh['exc_norm']['data']
    sh['exc_norm'] = array_value([n], [ex[i] * math.pow(10, tt * math.log2(max(f2[i], 20.0) / pv) / 20) for i in range(n)])
    t3 = [t * val['tip_t60_scale'] for t in t2]
    sh['t60_s'] = array_value([n], t3)
    bank('mode_step_re')
    bank('mode_step_im')
    mag = [math.exp(-l1000 / (t3[i] * sr)) for i in range(n)]
    ang = [2 * math.pi * f2[i] / sr for i in range(n)]
    sh['mode_step_re'] = array_value([n], [mag[i] * math.cos(ang[i]) for i in range(n)])
    sh['mode_step_im'] = array_value([n], [mag[i] * math.sin(ang[i]) for i in range(n)])
    for slot in out['slots']:
        for key in ('own_modes', 'envelope_npz'):
            if isinstance(slot, dict) and slot.get(key) is not None:
                raise DeltaError(f'{name}: the splash rule moves the bank only; its base {file} has an entry with {key}')
    return out


def china_rule(data, source):
    """The derive block of the china rule from a rule data file's tree (presets/china_18_low/data/<preset>_rule.json,
    format cymbalis-china-rule-data), named `source`: its values, its voicing (voice_gains, detune) and explosive edge
    (explode) as given, and its three scatter arrays as bake arrays."""
    if not isinstance(data, dict) or data.get('format') != CHINA_FORMAT or data.get('format_version') != 1:
        raise DeltaError(f'{source}: not china rule data ({CHINA_FORMAT}, version 1)')
    rule = {
        'rule': CHINA_RULE,
        'description': (
            f'The china rule (docs/PORT_MAP.md, "18\\" CHINA LOW") with the values of {source}: a smaller, higher, '
            'faster china from the base\'s bank and recorded edge, every mode keeping its own edge band, in this order. '
            '(1) Each frequency (f x f_ratio) x freq_scatter[i], the whole array sorted rising (f\'); each ring time '
            '(T60 / t_ratio) x t60_scatter[i], by index; every ring time above their median (the mean of the two middle '
            'values) T x (median / T)^(1 - tail_exp). (2) Per mode, lvl = 10^(level_scatter_db / 20). (3) drift x '
            'f_ratio; pk_t_bow_s / t_ratio, pk_t_edge_s and pk_t_edge_by_vel_s / (t_ratio x attack); exc_norm, '
            'edge_weight and bell_weight x lvl, 0 at or above f_max_hz. (4) The edge envelopes, each band in its place '
            '(band_index and rms_correction unchanged): in ln(max(e, 1e-30)), per velocity row and band, tp the first '
            'frame of the band\'s largest value in the first round(peak_search_s / frame_dur_s) frames; frame k reads '
            'the old frame at k t_ratio attack while that is below tp, else at tp + (k - tp / (t_ratio attack)) '
            't_ratio (linear between frames, past the last at its last ten frames\' slope), minus the fade max(k '
            'frame_dur_s - env_fade_from_s, 0) env_fade_db_s / 20 ln 10; onset_s / t_ratio; velw x lvl, 0 at or above '
            'f_max_hz; the edge tail\'s start_s and times_s / t_ratio. (5) The voicing: per mode the sum over '
            'voice_gains [lo_hz, hi_hz, db] of db (0.5 - 0.5 cos(pi min(up, dn))), x = log2(max(f\', 1)), up = '
            'clip((x - (log2 lo_hz - 0.25)) / 0.5, 0, 1), dn = clip(((log2 hi_hz + 0.25) - x) / 0.5, 0, 1); '
            'exc_norm, edge_weight, bell_weight and velw x 10^(gain / 20); each detune [mode, factor]\'s frequency '
            'f\' x factor (not sorted again); the ring times, mode_step and the velocity tilt and bow onset bands from '
            'the detuned frequencies. (6) The explosive edge, on the envelopes of (4) (exp, then ln(max(e, 1e-30))): '
            'row weight w = smoothstep((velocity - v_from) / (1 - v_from)), band weight h = smoothstep((log2 fc - '
            'log2 f_from_hz) / (log2 f_full_hz - log2 f_from_hz)), fc = 10^((b + 20.5) / 10) band_f_scale; where x = '
            'w h > 0, tp the first frame of the largest value in the first round(0.5 / frame_dur_s) frames, fa = 1 + '
            '(attack - 1) x, fd = 1 + (fall - 1) x, frame k reads k fa while below tp, else tp + (k - tp / fa) fd '
            '(linear, the same slope past the end), plus swell_db x shape(k frame_dur_s) / 20 ln 10, shape(t) = '
            'smoothstep(t / swell_rise_s) up to swell_hold_s, then exp(-(t - swell_hold_s) / swell_tau_s); then exp. '
            '(7) The sizzle chain block removed. The scatter and detune are stored as drawn (numpy in the project '
            'session) and never drawn again.'),
    }
    for key in CHINA_VALUES:
        v = data.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
            raise DeltaError(f'{source}: {key} must be a number')
        rule[key] = float(v)
    gains = data.get('voice_gains')
    if not isinstance(gains, list) or any(not isinstance(g, list) or len(g) != 3 for g in gains):
        raise DeltaError(f'{source}: voice_gains must be a list of [lo_hz, hi_hz, db]')
    rule['voice_gains'] = [[float(x) for x in g] for g in gains]
    detune = data.get('detune')
    if not isinstance(detune, list) or any(
            not isinstance(d, list) or len(d) != 2 or isinstance(d[0], bool) or not isinstance(d[0], int)
            or isinstance(d[1], bool) or not isinstance(d[1], (int, float)) for d in detune):
        raise DeltaError(f'{source}: detune must be a list of [mode index, factor]')
    rule['detune'] = [[d[0], float(d[1])] for d in detune]
    explode = data.get('explode')
    if not isinstance(explode, dict):
        raise DeltaError(f'{source}: explode must be an object')
    rule['explode'] = {}
    for key in CHINA_EXPLODE:
        v = explode.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
            raise DeltaError(f'{source}: explode.{key} must be a number')
        rule['explode'][key] = float(v)
    for key in CHINA_ARRAYS:
        v = data.get(key)
        if not isinstance(v, list) or not v or any(isinstance(x, bool) or not isinstance(x, (int, float)) for x in v):
            raise DeltaError(f'{source}: {key} must be a list of numbers')
        values = [float(x) for x in v]
        rule[key] = array_value([len(values)], values)
    return rule


def smoothstep(x):
    """0 at or below 0, 1 at or above 1, x^2 (3 - 2x) between (the china rule's smooth)."""
    return 0.0 if x <= 0 else 1.0 if x >= 1 else x * x * (3 - 2 * x)


def derive_china(base, rule, name, file):
    """base with the china rule applied (plugin/dsp/PartDelta.cpp, deriveChina, in the same order of operations: the
    project session's china_rule_ref.py): a new tree; base is not changed."""
    check_object(rule, 'derive', CHINA_KEYS, name)
    if rule.get('rule') != CHINA_RULE:
        raise DeltaError(f'{name}: the part delta\'s derive.rule is {rule.get("rule")!r}, not the china rule {CHINA_RULE!r}')

    def number(v, where, positive):
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or (positive and not v > 0):
            raise DeltaError(f'{name}: the part delta\'s {where} must be a number' + (' above 0' if positive else ''))
        return float(v)
    val = {key: number(rule.get(key), f'derive.{key}', key in CHINA_POSITIVE) for key in CHINA_VALUES}
    gains = rule.get('voice_gains')
    if not isinstance(gains, list) or any(not isinstance(g, list) or len(g) != 3 for g in gains):
        raise DeltaError(f'{name}: the part delta\'s derive.voice_gains must be a list of [lo_hz, hi_hz, db]')
    gains = [(number(g[0], 'derive.voice_gains lo_hz', True), number(g[1], 'derive.voice_gains hi_hz', True),
              number(g[2], 'derive.voice_gains db', False)) for g in gains]
    xr = rule.get('explode')
    if not isinstance(xr, dict):
        raise DeltaError(f'{name}: the part delta\'s derive.explode must be an object')
    check_object(xr, 'derive.explode', CHINA_EXPLODE, name)
    xe = {key: number(xr.get(key), f'derive.explode.{key}', key in CHINA_EXPLODE_POSITIVE) for key in CHINA_EXPLODE}
    if not xe['v_from'] < 1.0:
        raise DeltaError(f'{name}: the part delta\'s derive.explode.v_from must be below 1')
    if not xe['f_full_hz'] > xe['f_from_hz']:
        raise DeltaError(f'{name}: the part delta\'s derive.explode.f_full_hz must be above its f_from_hz')
    for key in NOT_FOR_CHINA_RULE:
        if base.get(key) is not None:
            raise DeltaError(f'{name}: the china rule derives a cymbal of one bank; its base {file} has a {key} block')
    out = json.loads(json.dumps(base))
    sh, z, et = out.get('shared'), out.get('edge_npz'), out.get('edge_tail')
    if not isinstance(out.get('n_modes'), int) or not isinstance(out.get('sample_rate'), (int, float)) \
            or not isinstance(sh, dict) or not isinstance(out.get('slots'), list) \
            or not isinstance((out.get('constants') or {}).get('log1000'), (int, float)):
        raise DeltaError(f'{name}: the china rule needs its base {file}\'s n_modes, sample_rate, constants.log1000, '
                         f'shared and slots')
    if not isinstance(z, dict) or not z or not isinstance(et, dict) or not et:
        raise DeltaError(f'{name}: the china rule needs its base {file}\'s recorded edge (edge_npz and edge_tail)')
    for slot in out['slots']:
        for key in ('own_modes', 'envelope_npz'):
            if isinstance(slot, dict) and slot.get(key) is not None:
                raise DeltaError(f'{name}: the china rule moves the bank only; its base {file} has an entry with {key}')
    n, sr, l1000 = out['n_modes'], float(out['sample_rate']), float(out['constants']['log1000'])
    detune = rule.get('detune')
    if not isinstance(detune, list) or any(
            not isinstance(d, list) or len(d) != 2 or isinstance(d[0], bool) or not isinstance(d[0], int)
            or not 0 <= d[0] < n for d in detune):
        raise DeltaError(f'{name}: the part delta\'s derive.detune must be a list of [mode index (0 to n_modes - 1), '
                         f'factor]')
    detune = [(d[0], number(d[1], 'derive.detune factor', True)) for d in detune]

    def array(v, where, rank, of=None):
        """A checked bake array's data: its shape's rank, its last dimension `of` if given, its checksum."""
        if not isinstance(v, dict) or not isinstance(v.get('shape'), list) or not isinstance(v.get('data'), list):
            raise DeltaError(f'{name}: the china rule needs {where}')
        if len(v['shape']) != rank or len(v['data']) != math.prod(v['shape']) or (of is not None and v['shape'][-1] != of):
            raise DeltaError(f'{name}: {where} does not match its shape' + ('' if of is None else ' (n_modes per row)'))
        if fnv(v['data']) != v.get('fnv1a64'):
            raise DeltaError(f'{name}: {where} does not match its checksum')
        return v['data']

    def bank(key):
        return array(sh.get(key), f'{file}\'s shared.{key}', 1, n)

    def scatter(key, positive):
        data = array(rule.get(key), f'the part delta\'s derive.{key}', 1, n)
        if any(isinstance(x, bool) or not isinstance(x, (int, float)) or not math.isfinite(x) or (positive and not x > 0)
               for x in data):
            raise DeltaError(f'{name}: the part delta\'s derive.{key} must hold finite numbers' + (' above 0' if positive else ''))
        return data
    rf, rt, atk = val['f_ratio'], val['t_ratio'], val['attack']
    fj, tj, dbj = scatter('freq_scatter', True), scatter('t60_scatter', True), scatter('level_scatter_db', False)
    f, t60 = bank('freq_hz'), bank('t60_s')
    # 1. Frequency x f_ratio, the scatter, sorted rising; ring time / t_ratio, the scatter, by index; ring times above
    #    the median pulled toward it.
    f2 = sorted((f[i] * rf) * fj[i] for i in range(n))
    t2 = [(t60[i] / rt) * tj[i] for i in range(n)]
    srt = sorted(t2)
    med = (srt[n // 2 - 1] + srt[n // 2]) / 2 if n % 2 == 0 else srt[n // 2]
    e = 1 - val['tail_exp']
    t2 = [t * math.pow(med / t, e) if t > med else t for t in t2]
    # 2. Per-mode level: the scatter (no tilt).
    lvl = [math.pow(10, d / 20) for d in dbj]
    # 3. The bank: drift, the onset peak times (the edge's faster by attack), the excitations x lvl, 0 at or above
    #    f_max_hz (the modes stay in the bank).
    drift = [d * rf for d in bank('drift_hz')]
    for key in ('pk_t_bow_s', 'pk_t_edge_s', 'pk_t_edge_by_vel_s'):
        if sh.get(key) is not None:
            shape = sh[key].get('shape') if isinstance(sh[key], dict) else None
            data = array(sh[key], f'{file}\'s shared.{key}', len(shape) if isinstance(shape, list) else 1, n)
            sh[key] = array_value(shape, [v / (rt * (atk if 'edge' in key else 1.0)) for v in data])
    sh['drift_hz'] = array_value([n], drift)
    fmax = val['f_max_hz']
    hi = [x >= fmax for x in f2]
    exc = {}
    for key in ('exc_norm', 'edge_weight', 'bell_weight'):
        v = bank(key)
        exc[key] = [0.0 if hi[i] else v[i] * lvl[i] for i in range(n)]
    # 4. The recorded edge envelopes, every band in its place: each band's rise to its peak t_ratio x attack faster,
    #    the rest t_ratio faster; the fade.
    env = array(z.get('envelopes'), f'{file}\'s edge_npz.envelopes', 3)
    nv, nfr, nb = z['envelopes']['shape']
    if nb != CHINA_BANDS:
        raise DeltaError(f'{name}: the china rule reads {CHINA_BANDS} edge envelope bands (a tenth of a decade each '
                         f'from 100 Hz); {file}\'s edge envelopes have {nb}')
    if nfr < 11:
        raise DeltaError(f'{name}: the china rule needs {file}\'s edge envelopes with 11 frames or more')
    array(z.get('band_index'), f'{file}\'s edge_npz.band_index', 1, n)
    for key in ('frame_dur_s', 'onset_s'):
        if isinstance(z.get(key), bool) or not isinstance(z.get(key), (int, float)):
            raise DeltaError(f'{name}: the china rule needs {file}\'s edge_npz.{key}')
    vel = array(z.get('velocities'), f'{file}\'s edge_npz.velocities', 1)
    if len(vel) != nv:
        raise DeltaError(f'{name}: {file}\'s edge_npz.velocities does not have one velocity per envelope row')
    fd = float(z['frame_dur_s'])
    if not fd > 0:
        raise DeltaError(f'{name}: the china rule needs {file}\'s edge_npz.frame_dur_s above 0')
    nsearch = max(1, int(round(val['peak_search_s'] / fd)))
    ns2 = int(round(0.5 / fd))
    if nsearch > nfr or not 1 <= ns2 <= nfr:
        raise DeltaError(f'{name}: the china rule\'s peak searches ({nsearch} and {ns2} frames) need {file}\'s edge '
                         f'envelopes to have that many frames, one or more (they have {nfr})')
    L = [[[math.log(max(env[(v * nfr + k) * nb + b], 1e-30)) for b in range(nb)] for k in range(nfr)] for v in range(nv)]
    f0, fdb, ln10 = val['env_fade_from_s'], val['env_fade_db_s'], math.log(10)
    D = [[[0.0] * nb for _ in range(nfr)] for _ in range(nv)]
    fast = rt * atk
    for v in range(nv):
        for b in range(nb):
            col = [L[v][k][b] for k in range(nsearch)]
            tp = float(col.index(max(col)))
            slope = (L[v][nfr - 1][b] - L[v][nfr - 11][b]) / 10.0
            for k in range(nfr):
                pos = k * fast if k * fast < tp else tp + (k - tp / fast) * rt
                lo = min(int(math.floor(pos)), nfr - 1)
                h = min(lo + 1, nfr - 1)
                w = min(max(pos - lo, 0), 1)
                x = L[v][nfr - 1][b] + slope * (pos - (nfr - 1)) if pos > nfr - 1 else L[v][lo][b] * (1 - w) + L[v][h][b] * w
                D[v][k][b] = x - max(k * fd - f0, 0) * fdb / 20 * ln10
    z['onset_s'] = z['onset_s'] / rt
    vw = array(z.get('velw'), f'{file}\'s edge_npz.velw', 2, n)
    nvw = len(vw) // n
    vw = [0.0 if hi[i] else vw[r * n + i] * lvl[i] for r in range(nvw) for i in range(n)]
    if isinstance(et.get('start_s'), bool) or not isinstance(et.get('start_s'), (int, float)):
        raise DeltaError(f'{name}: the china rule needs {file}\'s edge_tail.start_s')
    et['start_s'] = et['start_s'] / rt
    times = array(et.get('times_s'), f'{file}\'s edge_tail.times_s', 1)
    et['times_s'] = array_value([len(times)], [t / rt for t in times])
    # 5. The voicing: the band gains on every excitation, then the listed modes detuned; the ring times, the steps and
    #    the bands from the detuned frequencies.
    def band_gain(fr):
        x = math.log2(max(fr, 1.0))
        total = 0.0
        for lo_hz, hi_hz, db in gains:
            up = min(max((x - (math.log2(lo_hz) - 0.25)) / 0.5, 0), 1)
            dn = min(max(((math.log2(hi_hz) + 0.25) - x) / 0.5, 0), 1)
            total += db * (0.5 - 0.5 * math.cos(math.pi * min(up, dn)))
        return total
    g = [math.pow(10, band_gain(f2[i]) / 20) for i in range(n)]
    for key in ('exc_norm', 'edge_weight', 'bell_weight'):
        sh[key] = array_value([n], [exc[key][i] * g[i] for i in range(n)])
    z['velw'] = array_value(z['velw']['shape'], [vw[r * n + i] * g[i] for r in range(nvw) for i in range(n)])
    f3 = list(f2)
    for i, r in detune:
        f3[i] = f2[i] * r
    sh['freq_hz'] = array_value([n], f3)
    sh['t60_s'] = array_value([n], t2)
    bank('mode_step_re')
    bank('mode_step_im')
    sh['mode_step_re'] = array_value([n], [math.exp(-l1000 / (t2[i] * sr)) * math.cos(2 * math.pi * f3[i] / sr)
                                           for i in range(n)])
    sh['mode_step_im'] = array_value([n], [math.exp(-l1000 / (t2[i] * sr)) * math.sin(2 * math.pi * f3[i] / sr)
                                           for i in range(n)])
    if sh.get('vel_tilt_mode_band') is not None:
        bank('vel_tilt_mode_band')
        sh['vel_tilt_mode_band'] = array_value([n], [int(x >= 500.0) + int(x >= 2000.0) + int(x >= 8000.0) for x in f3])
    if sh.get('bow_onset_mode_band') is not None and sh.get('bow_onset_band_edges_hz') is not None:
        edges = array(sh['bow_onset_band_edges_hz'], f'{file}\'s shared.bow_onset_band_edges_hz', 1)
        if len(edges) < 2:
            raise DeltaError(f'{name}: {file}\'s shared.bow_onset_band_edges_hz needs two edges or more')
        bank('bow_onset_mode_band')
        sh['bow_onset_mode_band'] = array_value(
            [n], [min(max(bisect.bisect_right(edges, x) - 1, 0), len(edges) - 2) for x in f3])
    # 6. The explosive edge, on the envelopes of step 4 as written (exp, then ln again): in the upper velocity rows and
    #    bands, the highs' fall slower and a swell on top.
    wv = [smoothstep((v - xe['v_from']) / (1.0 - xe['v_from'])) for v in vel]
    fc = [math.pow(10, (b + 20.5) / 10) * xe['band_f_scale'] for b in range(nb)]
    hb = [smoothstep((math.log2(c) - math.log2(xe['f_from_hz'])) / (math.log2(xe['f_full_hz']) - math.log2(xe['f_from_hz'])))
          for c in fc]
    E = [[[math.log(max(math.exp(D[v][k][b]), 1e-30)) for b in range(nb)] for k in range(nfr)] for v in range(nv)]
    O = [[list(E[v][k]) for k in range(nfr)] for v in range(nv)]
    rise, hold, tau = xe['swell_rise_s'], xe['swell_hold_s'], xe['swell_tau_s']
    for v in range(nv):
        for b in range(nb):
            x = wv[v] * hb[b]
            if x <= 0:
                continue
            fa = 1 + (xe['attack'] - 1) * x
            fdc = 1 + (xe['fall'] - 1) * x
            col = [E[v][k][b] for k in range(ns2)]
            tp = float(col.index(max(col)))
            slope = (E[v][nfr - 1][b] - E[v][nfr - 11][b]) / 10.0
            for k in range(nfr):
                pos = k * fa if k * fa < tp else tp + (k - tp / fa) * fdc
                lo = min(int(math.floor(pos)), nfr - 1)
                h = min(lo + 1, nfr - 1)
                w = min(max(pos - lo, 0), 1)
                c = E[v][nfr - 1][b] + slope * (pos - (nfr - 1)) if pos > nfr - 1 else E[v][lo][b] * (1 - w) + E[v][h][b] * w
                t = k * fd
                u = min(max(t / rise, 0), 1)
                shape = (u * u * (3 - 2 * u)) if t <= hold else math.exp(-(t - hold) / tau)
                O[v][k][b] = c + (xe['swell_db'] * x * shape + 0.0 * x) / 20 * ln10
    z['envelopes'] = array_value([nv, nfr, nb], [math.exp(O[v][k][b]) for v in range(nv) for k in range(nfr)
                                                 for b in range(nb)])
    # 7. The sizzle chain, measured on the base's bank: removed.
    out.pop('chain', None)
    return out


def hats_rule(data, source):
    """The derive block of the hats rule from a rule data file's tree (presets/raven_hihats_15/data/<preset>_rule.json,
    format cymbalis-hats-rule-data), named `source`: its values, its reference knot and its band gains as given."""
    if not isinstance(data, dict) or data.get('format') != HATS_FORMAT or data.get('format_version') != 1:
        raise DeltaError(f'{source}: not hats rule data ({HATS_FORMAT}, version 1)')
    rule = {
        'rule': HATS_RULE,
        'description': (
            f'The hats rule (docs/PORT_MAP.md, "15\\" RAVEN HIHATS") with the values of {source}: a pair of hi-hats '
            'from the base\'s bank and hi-hat block, in this order. (1) Each frequency f x r, r = pitch_ratio_low + (1 - '
            'pitch_ratio_low) smoothstep(ln(f / pitch_from_hz) / ln(pitch_to_hz / pitch_from_hz)) (smoothstep 0 at or '
            'below 0, 1 at or above 1, x^2 (3 - 2x) between): f\', which must still rise; drift x r; mode_step from f\' '
            'and the ring times as they are; the velocity tilt band from f\' where there is one; hihat.mode_band each '
            'mode\'s one-third-octave band of f\' (the engine\'s, lower edges 11404 x 2^((j - 21) / 3)). (2) The close '
            'pairs, judged in the knot pair_knot with the frequencies f\': per mode its amplitude |w| x the largest '
            'value of its base band\'s stick envelope; for each neighbour pair i, i + 1 less than beat_hz apart whose '
            'smaller amplitude / larger is above 10^(-pair_within_db / 20) and whose larger is above pair_floor x the '
            'largest amplitude, the smaller one (the later one when equal) is weak. (3) In every knot, its stick, raw '
            'and stick_free band envelopes (where it has them), each band: after its peak (the first frame of its '
            'largest value) in dB, d = 20 log10(max(e, peak x 1e-6)), smoothed by a Gaussian of smooth_sigma_frames '
            'frames (taps exp(-0.5 x^2 / sigma^2) for |x| up to int(4 sigma + 0.5), summed to 1, from the lowest; the '
            'ends held), the peak frame + k taking (1 - u) d + u smoothed, u = clip((k - smooth_keep_frames) / '
            'smooth_fade_frames, 0, 1), as 10^(dB / 20), 0 where e is at or below peak x 1e-6 (no smoothing where '
            'smooth_sigma_frames is 0); then x 10^(band_gains_db[band] / 20); its level_db + band_gains_db; its weights '
            'and weights_free (where it has them) |w|, each weak mode\'s x 10^(-pair_cut_db / 20), each base band then '
            'back to unit energy (sum of squares from the lowest mode, divided by its square root; a band of zeros '
            'left).'),
    }
    for key in HATS_VALUES:
        v = data.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
            raise DeltaError(f'{source}: {key} must be a number')
        rule[key] = float(v)
    if not isinstance(data.get('pair_knot'), str):
        raise DeltaError(f'{source}: pair_knot must be a knot\'s id')
    rule['pair_knot'] = data['pair_knot']
    g = data.get('band_gains_db')
    if not isinstance(g, list) or len(g) != HATS_BANDS or any(isinstance(x, bool) or not isinstance(x, (int, float)) for x in g):
        raise DeltaError(f'{source}: band_gains_db must be {HATS_BANDS} numbers')
    rule['band_gains_db'] = [float(x) for x in g]
    return rule


def excitation_band(f):
    """A frequency's one-third-octave band, 0 .. 21 (plugin/dsp/Tuning.cpp, excitationBand)."""
    band = 0
    while band + 1 < HATS_BANDS and f >= 11404.0 * 2.0 ** ((band + 1 - 21) / 3.0):
        band += 1
    return band


def gaussian_taps(sigma):
    """The smoothing's taps: exp(-0.5 x^2 / sigma^2) for x from -r to r, r = int(4 sigma + 0.5), summed to 1."""
    r = int(4.0 * sigma + 0.5)
    taps = [math.exp(-0.5 / (sigma * sigma) * float(x * x)) for x in range(-r, r + 1)]
    total = 0.0
    for t in taps:
        total += t
    return [t / total for t in taps]


def smooth_envelope_row(row, taps, keep, fade):
    """One band envelope smoothed in dB after its peak (the hats rule, step 3)."""
    top = max(abs(x) for x in row) if row else 0.0
    if not top > 0.0:
        return list(row)
    i = next(k for k, x in enumerate(row) if abs(x) == top)
    floor = top * 1e-6
    d = [20.0 * math.log10(max(abs(x), floor)) for x in row[i:]]
    m, r = len(d), len(taps) // 2
    out = list(row[:i])
    for k in range(m):
        acc = 0.0
        for j, t in enumerate(taps):
            acc += t * d[min(max(k + j - r, 0), m - 1)]
        u = min(max((k - keep) / fade, 0.0), 1.0)
        x = row[i + k]
        if abs(x) <= floor:
            out.append(0.0)
        else:
            v = 10.0 ** (((1.0 - u) * d[k] + u * acc) / 20.0)
            out.append(v if x > 0 else -v)
    return out


def derive_hats(base, rule, name, file):
    """base with the hats rule applied (plugin/dsp/PartDelta.cpp, deriveHats, in the same order of operations): a new
    tree; base is not changed."""
    check_object(rule, 'derive', HATS_KEYS, name)
    if rule.get('rule') != HATS_RULE:
        raise DeltaError(f'{name}: the part delta\'s derive.rule is {rule.get("rule")!r}, not the hats rule {HATS_RULE!r}')

    def value(key):
        v = rule.get(key)
        if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v) or v < 0 or (
                key in HATS_POSITIVE and not v > 0):
            raise DeltaError(f'{name}: the part delta\'s derive.{key} must be a number ' + (
                'above 0' if key in HATS_POSITIVE else '0 or above'))
        return float(v)
    vals = {key: value(key) for key in HATS_VALUES}
    if not vals['pitch_ratio_low'] <= 1.0:
        raise DeltaError(f'{name}: the part delta\'s derive.pitch_ratio_low must be 1 or below')
    if not vals['pitch_to_hz'] > vals['pitch_from_hz']:
        raise DeltaError(f'{name}: the part delta\'s derive.pitch_to_hz must be above its pitch_from_hz')
    gains = rule.get('band_gains_db')
    if not isinstance(gains, list) or len(gains) != HATS_BANDS or any(
            isinstance(x, bool) or not isinstance(x, (int, float)) or not math.isfinite(x) for x in gains):
        raise DeltaError(f'{name}: the part delta\'s derive.band_gains_db must be {HATS_BANDS} numbers')
    for key in NOT_FOR_HATS_RULE:
        if base.get(key) is not None:
            raise DeltaError(f'{name}: the hats rule derives hi-hats of one bank; its base {file} has a {key} block')
    n, sr, shared, hihat = base.get('n_modes'), base.get('sample_rate'), base.get('shared'), base.get('hihat')
    if not isinstance(n, int) or not isinstance(sr, (int, float)) or not isinstance(shared, dict) or not isinstance(hihat, dict):
        raise DeltaError(f'{name}: the hats rule needs its base {file}\'s n_modes, sample_rate, shared and hihat block')
    if hihat.get('format') != 'cymbalis-hihat-1' or hihat.get('bands') != HATS_BANDS or not isinstance(hihat.get('knots'), list):
        raise DeltaError(f'{name}: the hats rule needs its base {file}\'s hi-hat block (cymbalis-hihat-1, {HATS_BANDS} bands, knots)')

    def array(v, where, rank):
        if not isinstance(v, dict) or not isinstance(v.get('shape'), list) or not isinstance(v.get('data'), list):
            raise DeltaError(f'{name}: the hats rule needs {file}\'s {where}')
        if len(v['shape']) != rank or math.prod(v['shape']) != len(v['data']):
            raise DeltaError(f'{name}: {file}\'s {where} does not match its shape')
        if v.get('fnv1a64') != fnv([float(x) for x in v['data']]):
            raise DeltaError(f'{name}: {file}\'s {where} does not match its checksum')
        return v

    def bank(key):
        a = array(shared.get(key), f'shared.{key}', 1)
        if a['shape'] != [n]:
            raise DeltaError(f'{name}: {file}\'s shared.{key} has not its {n} modes')
        return a['data']
    out = json.loads(json.dumps(base))
    sh, hh = out['shared'], out['hihat']
    f, t60, drift = bank('freq_hz'), bank('t60_s'), bank('drift_hz')
    band0 = array(hihat.get('mode_band'), 'hihat.mode_band', 1)['data']
    if len(band0) != n or any(isinstance(b, bool) or b != int(b) or not 0 <= b < HATS_BANDS for b in band0):
        raise DeltaError(f'{name}: {file}\'s hihat.mode_band must give each of its {n} modes a band 0 .. {HATS_BANDS - 1}')
    band0 = [int(b) for b in band0]

    # 1. The pitch.
    lo, hi, rl = vals['pitch_from_hz'], vals['pitch_to_hz'], vals['pitch_ratio_low']
    span = math.log(hi / lo)
    ratio = [rl + (1.0 - rl) * smoothstep(math.log(x / lo) / span) for x in f]
    f2 = [x * r for x, r in zip(f, ratio)]
    for i in range(1, n):
        if not f2[i] > f2[i - 1]:
            raise DeltaError(f'{name}: the hats rule changes the order of {file}\'s modes (mode {i})')
    ln1000 = 6.907755278982137
    step_re, step_im = [], []
    for i in range(n):
        mag = math.exp(-ln1000 / (t60[i] * sr))
        ang = 2.0 * math.pi * f2[i] / sr
        step_re.append(mag * math.cos(ang))
        step_im.append(mag * math.sin(ang))
    sh['freq_hz'] = array_value([n], f2)
    sh['drift_hz'] = array_value([n], [x * r for x, r in zip(drift, ratio)])
    sh['mode_step_re'] = array_value([n], step_re)
    sh['mode_step_im'] = array_value([n], step_im)
    if shared.get('vel_tilt_mode_band') is not None:
        tilt = bank('vel_tilt_mode_band')
        sh['vel_tilt_mode_band'] = array_value([n], [type(tilt[i])(int(x >= 500.0) + int(x >= 2000.0) + int(x >= 8000.0))
                                                     for i, x in enumerate(f2)])
    hh['mode_band'] = array_value([n], [excitation_band(x) for x in f2])

    # 2. The close pairs.
    ref = [k for k in hihat['knots'] if isinstance(k, dict) and k.get('id') == rule.get('pair_knot')]
    if len(ref) != 1:
        raise DeltaError(f'{name}: the part delta\'s derive.pair_knot {rule.get("pair_knot")!r} is not one of {file}\'s knots')
    w_ref = array(ref[0].get('weights'), f'hihat knot {ref[0]["id"]} weights', 1)['data']
    s_ref = array(ref[0].get('stick'), f'hihat knot {ref[0]["id"]} stick', 2)
    nb, nf = s_ref['shape']
    if nb != HATS_BANDS or len(w_ref) != n:
        raise DeltaError(f'{name}: {file}\'s hihat knot {ref[0]["id"]} has not {HATS_BANDS} bands and {n} weights')
    peak = [max(s_ref['data'][b * nf:(b + 1) * nf]) if nf else 0.0 for b in range(nb)]
    amp = [abs(w_ref[i]) * peak[band0[i]] for i in range(n)]
    amax = max(amp) if amp else 0.0
    within = 10.0 ** (-vals['pair_within_db'] / 20.0)
    weak = set()
    for i in range(n - 1):
        if f2[i + 1] - f2[i] < vals['beat_hz']:
            a, c = amp[i], amp[i + 1]
            big = max(a, c)
            if big > 0.0 and min(a, c) / big > within and big > vals['pair_floor'] * amax:
                weak.add(i if a < c else i + 1)

    # 3. The knots.
    g = [float(x) for x in gains]
    gl = [10.0 ** (x / 20.0) for x in g]
    cut = 10.0 ** (-vals['pair_cut_db'] / 20.0)
    sigma = vals['smooth_sigma_frames']
    taps = gaussian_taps(sigma) if sigma > 0 else None
    for k in hh['knots']:
        kid = k.get('id')
        for key in HATS_ENVELOPES:
            if k.get(key) is None:
                continue
            e = array(k[key], f'hihat knot {kid} {key}', 2)
            rows, frames = e['shape']
            if rows != HATS_BANDS:
                raise DeltaError(f'{name}: {file}\'s hihat knot {kid} {key} has not {HATS_BANDS} bands')
            data = []
            for b in range(rows):
                row = e['data'][b * frames:(b + 1) * frames]
                if taps is not None:
                    row = smooth_envelope_row(row, taps, vals['smooth_keep_frames'], vals['smooth_fade_frames'])
                data.extend(x * gl[b] for x in row)
            k[key] = array_value([rows, frames], data)
        lv = array(k.get('level_db'), f'hihat knot {kid} level_db', 1)['data']
        if len(lv) != HATS_BANDS:
            raise DeltaError(f'{name}: {file}\'s hihat knot {kid} level_db has not {HATS_BANDS} bands')
        k['level_db'] = array_value([HATS_BANDS], [x + y for x, y in zip(lv, g)])
        for key in HATS_WEIGHTS:
            if k.get(key) is None:
                continue
            w = [abs(float(x)) for x in array(k[key], f'hihat knot {kid} {key}', 1)['data']]
            if len(w) != n:
                raise DeltaError(f'{name}: {file}\'s hihat knot {kid} {key} has not its {n} modes')
            for i in sorted(weak):
                w[i] *= cut
            energy = [0.0] * HATS_BANDS
            for i in range(n):
                energy[band0[i]] += w[i] * w[i]
            norm = [math.sqrt(x) for x in energy]
            k[key] = array_value([n], [w[i] / norm[band0[i]] if norm[band0[i]] > 0.0 else w[i] for i in range(n)])
    return out


def derive(base, rule, name, file):
    """base derived by the delta's rule (chime-size, splash, china or hats): a new tree."""
    which = rule.get('rule') if isinstance(rule, dict) else None
    if which == CHIME_RULE:
        return derive_chime(base, rule, name, file)
    if which == SPLASH_RULE:
        return derive_splash(base, rule, name, file)
    if which == CHINA_RULE:
        return derive_china(base, rule, name, file)
    if which == HATS_RULE:
        return derive_hats(base, rule, name, file)
    raise DeltaError(f'{name}: the part delta\'s derive.rule is {which!r}; this tool knows the rules {CHIME_RULE!r}, '
                     f'{SPLASH_RULE!r}, {CHINA_RULE!r} and {HATS_RULE!r}')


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
    if 'replace' in delta:
        check_object(delta['replace'], 'replace', TOP_LEVEL, name, NULLABLE_TOP_LEVEL)
    if 'entries' in delta:
        if not isinstance(delta['entries'], dict):
            raise DeltaError(f'{name}: the part delta\'s entries must be an object')
        for entry, values in delta['entries'].items():
            check_object(values, f'entry {entry}', ENTRY_KEYS, name, NULLABLE_ENTRY_KEYS)
    why = needs_version_2(delta)
    if why is not None and delta['format_version'] == 1:
        raise DeltaError(f'{name}: a part delta of format_version 1 cannot hold {why} (format_version 2)')
    if 'lock_fnv1a64' in b:
        if not isinstance(b['lock_fnv1a64'], str):
            raise DeltaError(f'{name}: the part delta\'s base.lock_fnv1a64 must be a string')
        have = bake_lock.lock(base)
        if have != b['lock_fnv1a64']:
            raise DeltaError(f'{name}: made for a base whose lock is {b["lock_fnv1a64"]}; {file}\'s is {have}: {file} has '
                             f'changed in what {name} builds on (a refit or re-bake, not a re-tune). Rebuild {name} on '
                             f'purpose: a new full bake from the new {file}, heard by the owner, then a new delta '
                             f'(docs/BUILDS.md, "Part deltas")')
    out = derive(base, delta['derive'], name, file) if 'derive' in delta else json.loads(json.dumps(base))
    for key, value in (delta.get('replace') or {}).items():
        if value is None:
            out.pop(key, None)
        else:
            out[key] = json.loads(json.dumps(value))
    if 'entries' in delta:
        slots = {s.get('name'): s for s in out.get('slots') or [] if isinstance(s, dict)}
        for entry, values in delta['entries'].items():
            if entry not in slots:
                raise DeltaError(f'{name}: its base {file} has no entry {entry}')
            for key, value in values.items():
                if value is None:
                    slots[entry].pop(key, None)
                else:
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


def carries_everything(delta, base):
    """Whether a delta carries its own tuning block and every entry's skip threshold, tunable values and loudness
    table (a value or null): then no re-tune of its base reaches it."""
    entries = delta.get('entries') or {}
    return 'tuning' in (delta.get('replace') or {}) and all(
        all(key in entries.get(s.get('name'), {}) for key in NULLABLE_ENTRY_KEYS) for s in base.get('slots') or [])


def make(full, base, file, derive_block=None, carry=None):
    """The part delta that makes `full` from `base`, named `file` (its file name), with the derive block
    `derive_block` (chime_rule(), splash_rule(), china_rule() or hats_rule()) if given: then `full` is compared with the base as the rule derives
    it, the rule's loose arrays to within its units in the last place. `carry` ({entry: keys}) names entry values the
    delta carries even where they equal the base's (tools/apply_tuning.py: values once tuned). Raises DeltaError,
    listing the differences, when full differs from base in anything a delta cannot carry."""
    for what, bake in (('the full bake', full), ('the base', base)):
        if not isinstance(bake, dict) or bake.get('format') != BAKE_FORMAT:
            raise DeltaError(f'{what} is not a full cymbalis bake' + (' (it is a part delta)' if is_delta(bake) else ''))
    rule = derive_block.get('rule') if derive_block is not None else None
    whole = rule in WHOLE_PRESET_RULES  # a whole preset (the splash, china and hats rules)
    base_file_name, base_checksum, base_lock = file, freq_checksum(base), bake_lock.lock(base)
    if derive_block is not None:
        base = derive(base, derive_block, 'the delta', file)
    loose = Loose(rule) if derive_block is not None else None
    carry = carry or {}

    def differs(a, b, where):
        return same(a, b, where, loose)
    other = []
    replace = {}
    for key in full:
        if key in TOP_LEVEL:
            if (whole and key in SPLASH_REPLACE) or key not in base or differs(full[key], base[key], key):
                replace[key] = full[key]
        elif key != 'slots' and (key not in base or differs(full[key], base[key], key)):
            other.append(differs(full[key], base.get(key), key) if key in base else f'{key} (not in the base)')
    for key in base:
        if key not in full:
            if key in NULLABLE_TOP_LEVEL:
                replace[key] = None
            else:
                other.append(f'{key} (in the base, not in the full bake)')
    if whole and 'tuning' not in full and 'tuning' not in base:
        replace['tuning'] = None
    entries = {}
    fs, bs = full.get('slots'), base.get('slots')
    if [s.get('name') for s in fs or []] != [s.get('name') for s in bs or []]:
        other.append('slots (the entries, by name and order)')
    else:
        for f, b in zip(fs, bs):
            mine = {}
            keep = carry.get(f['name'], ())
            for key in f:
                if key in ENTRY_KEYS:
                    if (whole and key in NULLABLE_ENTRY_KEYS) or key in keep or key not in b or differs(f[key], b[key], key):
                        mine[key] = f[key]
                elif key not in b or differs(f[key], b[key], key):
                    other.append(f'slots[{f["name"]}].' + (differs(f[key], b[key], key) if key in b else f'{key} (not in the base)'))
            for key in b:
                if key not in f:
                    if key in NULLABLE_ENTRY_KEYS:
                        mine[key] = None
                    else:
                        other.append(f'slots[{f["name"]}].{key} (in the base, not in the full bake)')
            for key in NULLABLE_ENTRY_KEYS:
                if key not in f and key not in b and (whole or key in keep):
                    mine[key] = None
            if mine:
                entries[f['name']] = mine
    if other:
        raise DeltaError('the full bake differs from the base in what a part delta cannot carry (only '
                         + ', '.join(TOP_LEVEL) + ' and each entry\'s ' + ', '.join(ENTRY_KEYS) + '): '
                         + '; '.join(other[:12]) + (f'; and {len(other) - 12} more' if len(other) > 12 else ''))
    delta = {
        'format': FORMAT,
        'format_version': 1,
        'description': f'A part delta (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"): the bake {file} with '
                       'the values below in place of its own. Resolving it gives back the full part bake it was made '
                       'from, value for value.',
        'generator': 'tools/make_part_delta.py',
        'base': {'file': base_file_name, 'n_modes': base['n_modes'], 'freq_hz_fnv1a64': base_checksum},
    }
    if rule == CHIME_RULE:
        delta['description'] = (f'A part delta (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"): the bake {file} '
                                 'derived by the rule below, with the values below in place of its own. Resolving it '
                                 'gives back the full part bake it was made from, value for value but for the last '
                                 'bits of mode_step (the maths library\'s exp, cos and sin).')
    elif whole:
        delta['description'] = (f'A delta that is a whole preset (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas"): '
                                 f'the bake {file} derived by the {rule} rule below, with the values below in place of '
                                 'its own: its preset, notes, geometry and tuning block, and every entry\'s skip '
                                 'threshold and tunable values (null: the entry has none), so that a re-tune of the base '
                                 'never reaches it. The lock on the base (base.lock_fnv1a64, tools/bake_lock.py) stops '
                                 'a refit or re-bake of the base from changing it. Resolving it gives back the full bake '
                                 'it was made from, value for value but for the last bits of the arrays the rule '
                                 'computes with log, exp and pow.')
        delta['base']['lock_fnv1a64'] = base_lock
    if derive_block is not None:
        delta['derive'] = derive_block
    if replace:
        delta['replace'] = replace
    if entries:
        delta['entries'] = entries
    if needs_version_2(delta) is not None:
        delta['format_version'] = 2
    return delta


def main():
    from bake_preset import dump_json  # numpy, through bake_preset: only for writing

    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('full', help='the full bake (a build intermediate)')
    ap.add_argument('base', help='the full bake it builds on')
    ap.add_argument('out', help='the delta to write, next to BASE')
    rules = ap.add_mutually_exclusive_group()
    rules.add_argument('--derive-chime', type=float, metavar='DIAMETER_IN',
                       help='FULL is BASE\'s chime derived to this diameter by the chime rule: the delta carries the rule')
    rules.add_argument('--derive-splash', metavar='RULE.json',
                       help='FULL is a splash made from BASE by the splash rule with this rule data file: the delta '
                            'carries the rule and a lock on BASE')
    rules.add_argument('--derive-china', metavar='RULE.json',
                       help='FULL is a china made from BASE by the china rule with this rule data file: the delta '
                            'carries the rule and a lock on BASE')
    rules.add_argument('--derive-hats', metavar='RULE.json',
                       help='FULL is a pair of hi-hats made from BASE by the hats rule with this rule data file: the '
                            'delta carries the rule and a lock on BASE')
    args = ap.parse_args()

    if os.path.dirname(os.path.abspath(args.out)) != os.path.dirname(os.path.abspath(args.base)):
        fail(f'{args.out} must be next to {args.base}: a delta is resolved against the base of that name in its own folder')
    if os.path.abspath(args.out) in (os.path.abspath(args.base), os.path.abspath(args.full)):
        fail('OUT must be a file of its own, not FULL or BASE')
    full, base = read_json(args.full), read_json(args.base)
    file = os.path.basename(args.base)
    try:
        derive_block = None
        if args.derive_chime is not None:
            derive_block = chime_rule(args.derive_chime)
        elif args.derive_splash is not None or args.derive_china is not None or args.derive_hats is not None:
            rule_path = next(p for p in (args.derive_splash, args.derive_china, args.derive_hats) if p is not None)
            path = os.path.abspath(rule_path)
            source = os.path.relpath(path, REPO) if path.startswith(REPO + os.sep) else os.path.basename(path)
            make_rule = (splash_rule if args.derive_splash is not None else china_rule if args.derive_china is not None
                         else hats_rule)
            derive_block = make_rule(read_json(rule_path), source)
        delta = make(full, base, file, derive_block)
        text = dump_json(delta) + '\n'
        # The check: the delta as written, read back and resolved against BASE as read from its file, is FULL.
        loose = Loose(derive_block['rule']) if derive_block is not None else None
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
    print(f'{os.path.basename(args.out)}: a part delta of {file} (format_version {delta["format_version"]}), '
          f'{len(text)} bytes ({os.path.getsize(args.full)} bytes in full); resolves to {os.path.basename(args.full)} '
          'value for value' + (f' (the rule\'s arrays to within {loose.max_ulps} units in the last place)' if loose else ''))
    if derive_block is not None and derive_block['rule'] == CHIME_RULE:
        print(f'  derive: the chime rule, {derive_block["diameter_in"]:g}" from {derive_block["reference_diameter_in"]:g}"')
    elif derive_block is not None and derive_block['rule'] == HATS_RULE:
        print(f'  derive: the hats rule, f x {derive_block["pitch_ratio_low"]!r} below '
              f'{derive_block["pitch_from_hz"]:g} Hz; base lock {delta["base"]["lock_fnv1a64"]}')
    elif derive_block is not None:
        print(f'  derive: the {derive_block["rule"]} rule, f x {derive_block["f_ratio"]!r}, time / '
              f'{derive_block["t_ratio"]!r}; base lock {delta["base"]["lock_fnv1a64"]}')
    if loose is not None:
        worst = {}  # by array, every knot's alike as one (hihat.knots[*].stick)
        for k, v in loose.worst.items():
            k = re.sub(r'\[\d+\]', '[*]', k)
            worst[k] = max(worst.get(k, 0), v)
        print('  ' + ', '.join(f'{k} within {v} unit{"" if v == 1 else "s"} in the last place'
                               for k, v in sorted(worst.items()))
              + f'; largest {max(loose.worst.values(), default=0)}; every other value bit for bit')
    print('  replace: ' + (', '.join(f'{k}' + (' (null)' if v is None else '') for k, v in delta.get('replace', {}).items())
                           or 'nothing'))
    for entry, values in delta.get('entries', {}).items():
        print(f'  {entry}: ' + ', '.join(k + (' (null)' if v is None else '') for k, v in values.items()))


if __name__ == '__main__':
    main()
