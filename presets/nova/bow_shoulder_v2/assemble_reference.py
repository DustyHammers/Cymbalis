#!/usr/bin/env python3
"""Reference only: how the project session's approved test bake for NOVA RIDE bow shoulder v2 was assembled.

    python3 assemble_reference.py SHIPPED_NOVA_BAKE OUT_BAKE

The engine on main lets only edge strikes (position below 0.45) use envelope data, and a preset has one
set. So the test put the bow shoulder's envelope data in the edge's place and played the EDGE row at
position 0.0. It was heard on 2026-11-28 next to BOW (bow tip) and approved by ear: it sounds like the
bow shoulder, levels as in nova_bow_shoulder_v2_settings.json. The plugin task gives BOW2 its own set
instead; this file only documents the test.

Revision 2 (2026-11-28): nova_bow_shoulder_v2_npz.json now has the soft-hit attack lift and the
shorter decay for harder hits, chosen by ear from renders through PR #87's engine. Steps 1-5 still
describe how the first test bake was assembled; on the new file they give the revised envelopes.

Steps, on the shipped nova_ride.bake.json (main 0e70201, after edge v2):
  1. edge_npz: velocities, velw, envelopes, band_index and rms_correction from nova_bow_shoulder_v2_npz.json;
     onset_s 10.1. Every other edge_npz field stays the edge's (they equal the file's values).
  2. shared.pk_t_edge_velocities = the three velocities; shared.pk_t_edge_by_vel_s = the edge's first three
     rows (the loader needs one row per velocity; envelope strikes don't use them).
  3. tuning.articulations.edge removed (the edge's own velocity curve, -2 dB at 0.6 and 0.3).
  4. The EDGE slot's level_trim.gain_db 1.85: 0.85 dB measured at 0.9 against BOW (1 s RMS), then +1 dB.
  5. tuning.articulations.edge (now the shoulder's curve): vel_0.6_db 2.1, vel_0.3_db 3.0.
Tuning on the test bake as shipped: edge_frame_decay_restart false; edge_velocity_remap_exponent and
ring_length at their defaults (0.5, 1.0).
"""
import json, os, struct, sys
import numpy as np


def fnv(vals):
    h = 0xcbf29ce484222325
    for x in vals:
        for byte in struct.pack('<d', float(x)):
            h ^= byte
            h = (h * 0x100000001b3) & 0xFFFFFFFFFFFFFFFF
    return '0x%016x' % h


def arr(a):
    a = np.asarray(a, float)
    flat = [float(x) for x in a.ravel()]
    return dict(shape=list(a.shape), fnv1a64=fnv(flat), data=flat)


def main(src, out):
    here = os.path.dirname(os.path.abspath(__file__))
    Z = json.load(open(os.path.join(here, 'nova_bow_shoulder_v2_npz.json')))
    b = json.load(open(src))
    z = b['edge_npz']
    for k in ('velocities', 'velw', 'envelopes', 'band_index', 'rms_correction'):
        z[k] = arr(Z[k])
    z['onset_s'] = Z['onset_s']
    sh = b['shared']
    pk = np.array(sh['pk_t_edge_by_vel_s']['data']).reshape(sh['pk_t_edge_by_vel_s']['shape'])
    sh['pk_t_edge_velocities'] = arr(Z['velocities'])
    sh['pk_t_edge_by_vel_s'] = arr(pk[:len(Z['velocities'])])
    b['tuning']['articulations'].pop('edge', None)
    [s for s in b['slots'] if s['name'] == 'EDGE'][0]['level_trim']['gain_db'] = 1.85
    b['tuning']['articulations']['edge'] = {'vel_0.3_db': 3.0, 'vel_0.6_db': 2.1}
    json.dump(b, open(out, 'w'))


if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2])
