#!/usr/bin/env python3
"""Write a tuning file of Cymbalis's Tuning window into its preset's bake.

    python tools/apply_tuning.py nova_ride.tuning.json
    python tools/apply_tuning.py nova_ride.tuning.json --bake resources/presets/nova_ride.bake.json --dry-run
    python tools/apply_tuning.py primal_stack.tuning.json [--bakes resources/presets] [--dry-run]

A preset made of parts (20" 13" 9" PRIMAL STACK; docs/TUNING.md, "Presets made of parts") has one file with a
section per piece. Each piece's cymbal values go into each of its parts' bakes
(<bakes>/<preset>_<part>.bake.json, found by their stack blocks), its re-hit weights and each row's articulation
values into the row's part and entry (rows found by the bakes' stack_row labels: CHINA TIP is china_tip). Every
part is checked before any bake is written; a piece the file leaves out keeps its parts' bakes as they are. A file
written when PRIMAL STACK had five parts (its china and hats each a TIP part and an EDGE part, before live-engine
decision 42) names the former parts and the entries its rows played there (CHINA TIP: part china_tip, entry EDGE):
it applies the same, each row's values into the entry that plays it now (CHINA TIP: part china, entry TIP).

The tuning file is what the Tuning window's SAVE button writes (docs/TUNING.md). It is
validated before anything is written:

  * its format ("cymbalis-tuning") and version (1);
  * its preset id against the bake: resources/presets/<preset>.bake.json;
  * its bake format version against the bake's format_version;
  * every articulation and value it names.

The file's changes are applied on top of the bake's current values (its own values and any
tuning block it already has). Then:

  * each articulation's level at velocity 1.0 goes into slots[].level_trim.gain_db;
  * each articulation's excitation band gains go into its slot's excitation data,
    slots[].excitation_band_gains_db (band edges and 22 gains in dB); all 0 dB removes it;
  * each articulation's onset shift goes into its slot's onset data, slots[].onset_shift
    (band edges, 22 delays in ms and 22 speeds for the HARD layer, delay_ms_soft and
    speed_soft for the SOFT layer); delay 0 and speed 1 everywhere in both layers removes it;
  * each articulation's attack band gains and attack time go into its slot's attack data,
    slots[].attack_band_gains (band edges, 22 gains in dB for the HARD layer, gains_db_soft
    for the SOFT layer, time in ms); values equal to what the slot's onset gains give
    (bow_onset_band_gains in 22 bands, onset_tau_s) in both layers remove it;
  * a file from before the velocity layers (a layered value without its _soft key) gives
    both layers the same values;
  * each articulation's DOUBLETS (doublets_pct, 0 to 200 %), only on a bake with a doublets block
    (tools/add_doublets_data.py), goes into the tuning block where it is not 0; a file without it (from
    before it) gives 0 %;
  * each articulation's VELOCITY RANGE (velocity_range_db, 0 to 18 dB at velocity 1.0; docs/TUNING.md), on every
    bake, goes into the tuning block where it is not 0; a file without it (from before it, or saved with it at 0)
    gives 0 dB;
  * each articulation's EDGE SWELL (swell_amount_pct, swell_from, swell_start_ms, swell_end_ms, swell_level_db,
    swell_edge_cap; docs/TUNING.md, "EDGE SWELL"), only on a bow entry of a bake with an entry named EDGE (not the
    hi-hat or a part of a preset made of parts), goes into the tuning block, all six, where the amount is not 0; none
    of them where it is 0. A file without a key gives its default (0 %, 0.40, 15 ms, 90 ms, 0 dB, 1.00); the end
    must lie at least 5 ms after the start;
  * each articulation's stick click (stick_gain, stick_bp_lo, stick_bp_hi, stick_len_ms,
    stick_decay_ms, and its position weights stick_bow_weight, stick_bell_weight,
    stick_edge_weight) goes into the tuning block where it differs from the slot's own value
    (its stick_* parameters, Python's defaults where it has none);
  * the stereo values (stereo_pan_bands, stereo_width_bands, stereo_width) are engine-only, not on the
    TUNING page (docs/TUNING.md, "Engine-only stereo values"; docs/PORT_MAP.md, live-engine decision 36): a
    file's are ignored, with a note where they differ from centre and 100 %; the bake's own (its tuning block's,
    and its "stereo" block of gains, if any) stay as they are;
  * the right-channel high-pass's keys (right_highpass, right_highpass_hz) are ignored, with a note:
    the plugin has no right-channel high-pass since 2026-12-08 (docs/PORT_MAP.md, live-engine
    decision 36);
  * HIT VARIATION (hit_variation on / off, hit_position_spread, hit_velocity_spread_pct, hit_scatter_in,
    plate_thickness_mm, hit_brightness_spread_db) goes into the tuning block where it differs from off,
    0.04, 3 %, 0 in, 1.00 mm and 0 dB/oct;
  * ZERO START and MERGE FADE (zero_start, merge_fade: tests; docs/TUNING.md) go into the tuning block only
    when on; a file without one has it off;
  * FIXED PHASES and SPACED STEREO (fixed_phases, spaced_stereo: tests, on by default since 2026-12-08;
    docs/PORT_MAP.md, live-engine decision 36) always go into the tuning block, true or false; a file without
    one leaves the bake's value (on, unless its tuning block says off), with a note;
  * a stack part's PITCH (pitch_semitones, -12 to 12) and, where the part has noise, NOISE LEVEL
    (noise_level_db, -24 to 6 dB; bakes with a stack block only) go into the tuning block where they differ
    from 0;
  * the sizzle chain's values (chain_level_db, chain_edge_db, chain_bow_db, chain_bell_db,
    chain_velocity, chain_stop_db, chain_swing, chain_damping; bakes with a chain block only) go
    into the tuning block where they differ from their defaults (0, +4, 0, -10 dB, 1.25, -28 dB,
    1.2, 0.35); the chain's on/off switch is session state and no tuning file holds it;
  * the jingle ring's values (jingle_level_db, jingle_stop_db, jingle_density, jingle_swing, jingle_damping;
    the parts with a ring only: primal_stack_china.bake.json, primal_stack_hats.bake.json,
    shared/cymbal/Jingles.h; docs/PORT_MAP.md, live-engine decision 45) go into the tuning block where they
    differ from their defaults (0 dB, -40 dB, 60 /s, 1.0, 0.35); its switch is session state too;
  * every other value that differs from the bake's own value goes into the bake's
    "tuning" block, which the plugin's bake loader applies; per-band cymbal values
    (ring_length_bands) as 22 values. The plugin's own mechanisms (energy cascade
    cascade_*, mode sharing share_*, loud-band damping loud_damp_*, re-hit damping rehit_damp_* with its weights
    per articulation, rehit_damp_weights) have a neutral value as the bake's own (amount 0:
    off; weights 1), and so does the ring length's kept onset on edge envelopes
    (edge_ring_keep_ms, 60 ms) and EDGE VOICE FROM BOW (edge_voice_from_bow, 0 %; a file
    without it, from before it, gives 0 % on a bake with NPZ edge data). A value equal to the bake's own drops out of the block (FIXED PHASES and SPACED STEREO excepted), so applying the
    same file twice gives the same bake.

A part delta (tools/make_part_delta.py; docs/BUILDS.md, "Part deltas": the CHIME STACKS' chimes, the SPLASHES and
18" CHINA LOW) is read resolved against its base bake (its rule applied first where it carries one) and written back
as a delta against the same base, the rule kept as it was. It carries its own tuning block, so the cymbal values and
the articulation values the tuning block holds apply as to any bake. Its entries' level trims, band gains, onset shifts
and attack gains: a value this file changes (apart from its set_by stamp) goes into the delta's entries and stays
there, as a value or as null where the entry now has none (format version 2); a value it leaves is kept as it was, the
base's where the delta does not carry it. So a chime part follows PRIMAL STACK's chime in a value until the value is
tuned on the part; a splash or the china carries every one from the start. Writing a bake that a part delta in the
same folder builds on prints a note: the part plays the change too, all but the values its delta carries (a splash or
the china: none of it). If the new bake would no longer match the lock a delta in the same folder carries on it
(base.lock_fnv1a64), nothing is written.

Nothing else in the bake changes: its doublets block stays as it is. Running it on resources/presets is a separate task, done
only when Kris asks.
"""
import argparse
import datetime
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from bake_preset import dump_json  # noqa: E402
import make_part_delta as part_delta  # noqa: E402
import bake_lock  # noqa: E402

FORMAT = 'cymbalis-tuning'
VERSION = 1
REPO = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

# Per-cymbal values (plugin/dsp/Tuning.cpp cymbalKeys) and the bake's own value of each.
CYMBAL_KEYS = [
    'output_gain_db', 'edge_velocity_remap_exponent', 'tau_ref_ms', 'ring_length', 'edge_ring_keep_ms',
    'wander_depth', 'wander_rate_hz', 'edge_wander_depth', 'edge_wander_rate',
    'mf_sens_depth', 'mf_sens_tau', 'mf_min_scale', 'mf_max_scale',
    'mf_bow_weight', 'mf_edge_weight', 'mf_bell_weight', 'mf_lo_hz', 'mf_hi_hz',
    'lf_sens_depth', 'lf_sens_tau', 'lf_min_scale', 'lf_max_scale', 'lf_cutoff_hz',
    'lf_bow_weight', 'lf_edge_weight', 'lf_bell_weight', 'lf_wander_rate_boost',
    'edge_band_env_onset_s', 'edge_voice_from_bow', 'hit_position_spread', 'hit_velocity_spread_pct',
    'hit_scatter_in', 'plate_thickness_mm', 'hit_brightness_spread_db',
    'hh_tip_open_level', 'hh_tip_open_tick_db', 'hh_ring_floor', 'hh_tip_modes_db', 'hh_max_open',
    'hh_splash_window_ms', 'hh_splash_reopen', 'hh_foot_rearm', 'hh_foot_shut_ms', 'hh_splash_soften_db',
    'cascade_amount', 'cascade_threshold_db', 'cascade_speed_ms', 'cascade_release_ms',
    'cascade_spread', 'cascade_low_band', 'cascade_high_band',
    'share_amount', 'share_edge_amount', 'share_limit_db', 'share_speed_ms', 'share_by_ring',
    'share_low_band', 'share_high_band',
    'loud_damp_amount', 'loud_damp_threshold_db', 'loud_damp_tilt',
    'rehit_damp_amount', 'rehit_damp_time_ms',
    'chain_level_db', 'chain_edge_db', 'chain_bow_db', 'chain_bell_db',
    'chain_velocity', 'chain_stop_db', 'chain_swing', 'chain_damping',
    'jingle_level_db', 'jingle_stop_db', 'jingle_density', 'jingle_swing', 'jingle_damping',
    'pitch_semitones', 'noise_level_db',
]
# The plugin's own whole-cymbal mechanisms (plugin/dsp/Tuning.h): their neutral values (the
# bake's own) and allowed ranges; (lo, hi, whole) with whole = a whole number.
PLUGIN_KEYS = {
    'edge_ring_keep_ms': (60.0, (0.0, 300.0, False)),
    'edge_voice_from_bow': (0.0, (0.0, 100.0, False)),
    'hit_position_spread': (0.04, (0.0, 0.15, False)),
    'hit_velocity_spread_pct': (3.0, (0.0, 15.0, False)),
    'hit_scatter_in': (0.0, (0.0, 2.0, False)),
    'plate_thickness_mm': (1.0, (0.4, 3.0, False)),
    'hit_brightness_spread_db': (0.0, (0.0, 2.0, False)),
    'hh_tip_open_level': (0.0, (0.0, 100.0, False)),
    'hh_tip_open_tick_db': (0.0, (0.0, 12.0, False)),
    'hh_ring_floor': (100.0, (0.0, 200.0, False)),
    'hh_tip_modes_db': (0.0, (0.0, 20.0, False)),
    'hh_max_open': (100.0, (75.0, 100.0, False)),
    'hh_splash_window_ms': (150.0, (50.0, 400.0, False)),
    'hh_splash_reopen': (25.0, (5.0, 80.0, False)),
    'hh_foot_rearm': (15.0, (10.0, 80.0, False)),
    'hh_foot_shut_ms': (40.0, (0.0, 40.0, False)),
    'hh_splash_soften_db': (-30.0, (-40.0, 0.0, False)),
    'cascade_amount': (0.0, (0.0, 1.0, False)),
    'cascade_threshold_db': (-12.0, (-120.0, 40.0, False)),
    'cascade_speed_ms': (100.0, (0.1, 60000.0, False)),
    'cascade_release_ms': (150.0, (0.1, 60000.0, False)),
    'cascade_spread': (2.0, (1.0, 6.0, True)),
    'cascade_low_band': (0.0, (0.0, 21.0, True)),
    'cascade_high_band': (21.0, (0.0, 21.0, True)),
    'share_amount': (0.0, (0.0, 4.0, False)),
    'share_edge_amount': (1.0, (0.0, 4.0, False)),
    'share_limit_db': (0.0, (-60.0, 60.0, False)),
    'share_speed_ms': (1000.0 / 3.0, (1.0, 60000.0, False)),
    'share_by_ring': (1.0, (0.0, 1.0, True)),
    'share_low_band': (11.0, (0.0, 21.0, True)),
    'share_high_band': (21.0, (0.0, 21.0, True)),
    'loud_damp_amount': (0.0, (0.0, 4.0, False)),
    'loud_damp_threshold_db': (-12.0, (-120.0, 40.0, False)),
    'loud_damp_tilt': (0.0, (-1.0, 1.0, False)),
    'rehit_damp_amount': (0.0, (0.0, 1.0, False)),
    'rehit_damp_time_ms': (10.0, (1.0, 50.0, False)),
    # The sizzle chain (plugin/dsp/ChainSettings.h): its defaults, the same on every preset.
    'chain_level_db': (0.0, (-20.0, 12.0, False)),
    'chain_edge_db': (4.0, (-30.0, 12.0, False)),
    'chain_bow_db': (0.0, (-30.0, 12.0, False)),
    'chain_bell_db': (-10.0, (-30.0, 12.0, False)),
    'chain_velocity': (1.25, (0.0, 2.0, False)),
    'chain_stop_db': (-28.0, (-50.0, -10.0, False)),
    'chain_swing': (1.2, (0.0, 3.0, False)),
    'chain_damping': (0.35, (0.0, 1.0, False)),
    # The jingle ring (plugin/dsp/JingleSettings.h): its defaults, the same on every part with a ring.
    'jingle_level_db': (0.0, (-20.0, 12.0, False)),
    'jingle_stop_db': (-40.0, (-60.0, -10.0, False)),
    'jingle_density': (60.0, (10.0, 120.0, False)),
    'jingle_swing': (1.0, (0.0, 3.0, False)),
    'jingle_damping': (0.35, (0.0, 1.0, False)),
    # A part of a preset made of parts (its bake has a stack block; docs/PORT_MAP.md, live-engine decisions 39
    # and 40): its piece's PITCH and, on a piece with noise, NOISE LEVEL.
    'pitch_semitones': (0.0, (-12.0, 12.0, False)),
    'noise_level_db': (0.0, (-24.0, 6.0, False)),
}
# Re-hit damping weight of each articulation, {id: weight}; neutral 1.
WEIGHTS_KEY = 'rehit_damp_weights'
# MODES view (docs/TUNING.md, live-engine decision 52): the cymbal block's list of mode edits (and of muted ranges), written into the
# bake's tuning block as it is (the loader applies it: levels and mutes on the output gains, rings on the T60s).
MODE_EDITS_KEY = 'mode_edits'
MAX_MODE_EDITS = 64
MUTED_RANGES_KEY = 'muted_ranges'   # and its muted ranges, [{lo, hi}] in Hz: every mode between, whatever the modes
MAX_MUTED_RANGES = 16
WEIGHT_MIN, WEIGHT_MAX = 0.0, 2.0
RESTART_KEY = 'edge_frame_decay_restart'
ENVELOPE_KEY = 'edge_band_envelope'   # EDGE ONSET ENVELOPE: the bake's edge_npz.envelope_active
VOICE_KEY = 'edge_voice_from_bow'     # EDGE VOICE FROM BOW, %: 0 if a file has none
HITVAR_KEY = 'hit_variation'          # HIT VARIATION on or off (the bake's own: off)
ZERO_START_KEY = 'zero_start'         # ZERO START on or off (a test; the bake's own: off; written only when on)
MERGE_FADE_KEY = 'merge_fade'         # MERGE FADE on or off (a test; the same)
FIXED_PHASES_KEY = 'fixed_phases'     # FIXED PHASES on or off (a test; the bake's own: on; always written)
SPACED_KEY = 'spaced_stereo'          # SPACED STEREO on or off (a test; the same)
ALWAYS_WRITTEN_KEYS = (FIXED_PHASES_KEY, SPACED_KEY)
# Removed values (docs/PORT_MAP.md): read and ignored in a tuning file or a bake's block, never written.
# SHARED BLOOM's edge_shared_bloom (live-engine decision 33); the right-channel high-pass's right_highpass and
# right_highpass_hz (decision 36).
REMOVED_KEYS = ('edge_shared_bloom', 'right_highpass', 'right_highpass_hz')
# Engine-only stereo values (plugin/dsp/Tuning.h kEngineOnlyCymbalKeys; docs/TUNING.md, "Engine-only stereo values"):
# not on the TUNING page; a file's are ignored, the bake's tuning block's stay. Name -> neutral value (centre, 100 %).
ENGINE_ONLY_KEYS = {
    'stereo_pan_bands': [0.0] * 22,
    'stereo_width_bands': [100.0] * 22,
    'stereo_width': 100.0,
}
# The hi-hat's own values (bakes with a hihat block only): TIP OPEN LEVEL, TIP OPEN TICK, RING FLOOR,
# FREE RING (on / off; the bake's own: off), TIP MODES, MAX OPEN, SPLASH WINDOW (ms), SPLASH REOPEN (%), FOOT RE-ARM (%),
# FOOT AT SHUT (ms), SPLASH SOFTEN (dB).
FREE_RING_KEY = 'hh_free_ring'
HIHAT_KEYS = ('hh_tip_open_level', 'hh_tip_open_tick_db', 'hh_ring_floor', FREE_RING_KEY, 'hh_tip_modes_db', 'hh_max_open',
              'hh_splash_window_ms', 'hh_splash_reopen', 'hh_foot_rearm', 'hh_foot_shut_ms', 'hh_splash_soften_db')
# The sizzle chain's values (bakes with a chain block only: 20" MEDIUM NOVA RIDE, 20" THIN FLAT
# RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE). Its on/off switch is
# session state, not in tuning files.
CHAIN_KEYS = tuple(k for k in PLUGIN_KEYS if k.startswith('chain_'))
# The jingle ring's values: its parts are given in the instrument layer (shared/cymbal/Jingles.h), not in their bakes.
JINGLE_KEYS = tuple(k for k in PLUGIN_KEYS if k.startswith('jingle_'))
JINGLE_BAKES = ('primal_stack_china.bake.json', 'primal_stack_hats.bake.json')
# A stack part's values (bakes with a stack block only); NOISE LEVEL only where the part has noise.
NOISE_LEVEL_KEY = 'noise_level_db'
STACK_KEYS = ('pitch_semitones', NOISE_LEVEL_KEY)
# Per-band cymbal values (22 values, lowest band first): name -> (range, unit, neutral value).
CYMBAL_BAND_KEYS = {
    'ring_length_bands': ((0.25, 4.0), 'x', 1.0),
}
STEREO_KEY = 'stereo'                 # the bake's per-mode stereo gains (gain_l, gain_r), kept as they are
LEVEL_KEY, VEL06_KEY, VEL03_KEY = 'level_db', 'vel_0.6_db', 'vel_0.3_db'
BRIGHT_KEY = 'brightness_db_per_oct'   # with the velocity curve, in the tuning block
# DOUBLETS (%, docs/TUNING.md; docs/PORT_MAP.md, live-engine decision 27): on every articulation of a bake
# with a doublets block (not the hi-hat), in the tuning block; 0 % unless a file sets it, and a file without
# it (from before it) gives 0 %.
DOUBLETS_KEY = 'doublets_pct'
DOUBLETS_MAX = 200.0
# VELOCITY RANGE (dB at velocity 1.0, docs/TUNING.md): on every articulation of every bake, in the tuning block where
# it is not 0; a file without it gives 0 dB (the plugin writes it only when it is not 0).
VELRANGE_KEY = 'velocity_range_db'
VELRANGE_MAX = 18.0
# EDGE SWELL (docs/TUNING.md, plugin/dsp/Tuning.h): key -> (default, lo, hi), on a bow entry of a bake with an entry
# named EDGE (swell_applies). All six go into the tuning block where the amount is not 0, none where it is 0; a file
# without a key gives its default. The end lies at least SWELL_GAP_MS after the start.
SWELL_KEYS = {
    'swell_amount_pct': (0.0, 0.0, 100.0),
    'swell_from': (0.40, 0.0, 0.95),
    'swell_start_ms': (15.0, 0.0, 200.0),
    'swell_end_ms': (90.0, 5.0, 500.0),
    'swell_level_db': (0.0, -12.0, 18.0),
    'swell_edge_cap': (1.0, 0.05, 1.0),
}
SWELL_AMOUNT_KEY = 'swell_amount_pct'
SWELL_GAP_MS = 5.0
# Excitation band gains (plugin/dsp/Tuning.h): 22 one-third-octave bands, edge j at
# 11404 x 2^((j - 21) / 3) Hz, 89.1 Hz up to 14368 Hz.
BANDS_KEY, SLOT_BANDS_KEY = 'band_gains_db', 'excitation_band_gains_db'
N_BANDS = 22
BAND_MIN_DB, BAND_MAX_DB = -24.0, 12.0
BAND_EDGES_HZ = [round(11404.0 * 2.0 ** ((j - 21) / 3.0), 3) for j in range(N_BANDS + 1)]
# Onset shift per band (docs/TUNING.md): delay in ms and speed, in the same bands.
DELAY_KEY, SPEED_KEY, SLOT_SHIFT_KEY = 'onset_delay_ms', 'onset_speed', 'onset_shift'
# Their SOFT layers (velocity 0.3); the keys above are the HARD layers (velocity 1.0).
DELAY_SOFT_KEY, SPEED_SOFT_KEY, ATTACK_SOFT_KEY = 'onset_delay_ms_soft', 'onset_speed_soft', 'attack_band_gains_db_soft'
DELAY_MIN_MS, DELAY_MAX_MS = -50.0, 200.0
SPEED_MIN, SPEED_MAX = 0.25, 4.0
# Attack band gains per band (dB) and attack time (docs/TUNING.md).
ATTACK_KEY, ATTACK_TIME_KEY, SLOT_ATTACK_KEY = 'attack_band_gains_db', 'attack_time_ms', 'attack_band_gains'
ATTACK_MIN_DB, ATTACK_MAX_DB = -12.0, 12.0
ATTACK_MIN_MS, ATTACK_MAX_MS = 10.0, 1000.0
POSITIVE = ('ring_length', 'edge_velocity_remap_exponent', 'wander_rate_hz')
# Stick click per articulation (plugin/dsp/Tuning.h): key -> (Python's default, range). The
# gain is the slot's effective stick_gain; the rest Python reads with p.get and these defaults.
STICK_KEYS = {
    'stick_gain': (0.0, (0.0, 24.0)),
    'stick_bp_lo': (2500.0, (100.0, 16000.0)),
    'stick_bp_hi': (9000.0, (200.0, 20000.0)),
    'stick_len_ms': (8.0, (1.0, 50.0)),
    'stick_decay_ms': (3.0, (0.5, 50.0)),
    'stick_bow_weight': (1.0, (0.0, 1.0)),
    'stick_bell_weight': (1.0, (0.0, 1.0)),
    'stick_edge_weight': (1.0, (0.0, 1.0)),
}


def fail(msg):
    raise SystemExit('apply_tuning: ' + msg)


def load_bake(path):
    """The bake at path; a part delta resolved against its base bake (tools/make_part_delta.py)."""
    try:
        return part_delta.load(path)[0]
    except part_delta.DeltaError as e:
        fail(str(e))


# The per-entry values apply_one writes outside the tuning block: a part delta carries those it was tuned in.
DELTA_SLOT_KEYS = ('level_trim', 'excitation_band_gains_db', 'onset_shift', 'attack_band_gains')


def without_set_by(value):
    return {k: v for k, v in value.items() if k != 'set_by'} if isinstance(value, dict) else value


def as_written(path, bake):
    """What goes into the file at path: the new bake, or for a part delta its delta against its base. An entry value
    in DELTA_SLOT_KEYS changed only in its set_by stamp is kept as it was; one this file changes the delta carries from
    now on, with those it carried already."""
    with open(path) as f:
        on_disk = json.load(f)
    if not part_delta.is_delta(on_disk):
        return bake
    name = os.path.basename(path)
    old = load_bake(path)
    base_path = os.path.join(os.path.dirname(path), on_disk['base']['file'])
    with open(base_path) as f:
        base = json.load(f)
    carried = on_disk.get('entries') or {}
    carry = {}
    for was, slot in zip(old['slots'], bake['slots']):
        keep = [k for k in carried.get(slot['name'], {}) if k in part_delta.NULLABLE_ENTRY_KEYS]
        for key in DELTA_SLOT_KEYS:
            if part_delta.same(without_set_by(was.get(key)), without_set_by(slot.get(key)), key) is None:
                if key in was:
                    slot[key] = was[key]
                else:
                    slot.pop(key, None)
            elif key not in keep:
                keep.append(key)
        if keep:
            carry[slot['name']] = keep
    try:
        return part_delta.make(bake, base, on_disk['base']['file'], on_disk.get('derive'), carry)
    except part_delta.DeltaError as e:
        fail(f'{name}: {e}; nothing written')


def deltas_on(path):
    """The part deltas in path's folder that build on the bake at path: [(file name, delta)]."""
    folder, file = os.path.dirname(path), os.path.basename(path)
    out = []
    for name in sorted(os.listdir(folder or '.')):
        if name.endswith('.bake.json') and name != file:
            with open(os.path.join(folder, name)) as f:
                head = f.read(200)
            if part_delta.FORMAT in head:
                with open(os.path.join(folder, name)) as f:
                    delta = json.load(f)
                if (delta.get('base') or {}).get('file') == file:
                    out.append((name, delta))
    return out


def articulation_id(slot):
    """The entry's "articulation" key (a copied entry), else its overlay, else its name in lower case."""
    if slot.get('articulation'):
        return slot['articulation']
    return slot['overlay'] if slot.get('overlay') else slot['name'].lower()


def swell_applies(bake, slot):
    """Whether EDGE SWELL's values apply to the entry (plugin/dsp/Bake.cpp, swellApplies): an entry struck on the bow
    (position above 0.25 and below 0.75; not the rim strike) of a bake with an entry named EDGE, neither the hi-hat
    nor a part of a preset made of parts."""
    if bake.get('hihat') or bake.get('stack') or not any(s.get('name') == 'EDGE' for s in bake['slots']):
        return False
    return 0.25 < float(slot.get('position', -1.0)) < 0.75 and articulation_id(slot) != 'rim'


def own_values(bake):
    """The bake's values without a tuning block (what loadBake calls `untuned`)."""
    e = bake['slots'][0]['effective']
    own = {k: float(e[k]) for k in CYMBAL_KEYS if k in e}
    own['output_gain_db'] = 0.0
    own['edge_velocity_remap_exponent'] = 0.5
    own['ring_length'] = 1.0
    own.setdefault('tau_ref_ms', 0.0)
    npz = bake.get('edge_npz')
    own['edge_band_env_onset_s'] = float(npz['onset_s']) if npz else 1.5
    own[RESTART_KEY] = True
    own[ENVELOPE_KEY] = bool(npz['envelope_active']) if npz else False
    own[HITVAR_KEY] = False
    own[ZERO_START_KEY] = False
    own[MERGE_FADE_KEY] = False
    own[FIXED_PHASES_KEY] = True
    own[SPACED_KEY] = True
    own[FREE_RING_KEY] = False
    for key, (neutral, _) in PLUGIN_KEYS.items():
        own[key] = neutral
    for key, (_, _, neutral) in CYMBAL_BAND_KEYS.items():
        own[key] = [neutral] * N_BANDS
    for key, neutral in ENGINE_ONLY_KEYS.items():
        own[key] = neutral
    return own


def own_stick(slot):
    """The slot's own stick click values (plugin/dsp/Bake.cpp)."""
    own = {k: float(slot['params'].get(k, default)) for k, (default, _) in STICK_KEYS.items()}
    own['stick_gain'] = float(slot['effective']['stick_gain'])
    return own


def mode_edits(bake, v):
    """The MODES view's mode edits, checked against the bake: modes rising, each at its frequency (within
    0.05 Hz; a file for other data is refused), db -60..24, ring 0.05..8, muted true/false."""
    if not isinstance(v, list) or len(v) > MAX_MODE_EDITS:
        fail(f'{MODE_EDITS_KEY} must be a list of at most {MAX_MODE_EDITS} modes')
    freqs = bake['shared']['freq_hz']['data']
    out, last = [], -1
    for e in v:
        if not isinstance(e, dict) or 'mode' not in e or 'hz' not in e:
            fail(f'{MODE_EDITS_KEY}: each needs mode and hz')
        m = e['mode']
        if not isinstance(m, int) or isinstance(m, bool) or not last < m < len(freqs):
            fail(f'{MODE_EDITS_KEY}: modes must be the bake\'s, in rising order')
        hz = finite(f'{MODE_EDITS_KEY}.hz', e['hz'])
        if abs(hz - freqs[m]) > 0.05:
            fail(f'{MODE_EDITS_KEY}: mode {m} is at {freqs[m]:.3f} Hz in the bake, not {hz:.3f} Hz (a file for other data)')
        item = {'mode': m, 'hz': round(freqs[m], 3)}
        if 'db' in e:
            db = finite(f'{MODE_EDITS_KEY}.db', e['db'])
            if not -60.0 <= db <= 24.0:
                fail(f'{MODE_EDITS_KEY}.db must be in -60 to 24')
            if db != 0.0:
                item['db'] = db
        if 'ring' in e:
            ring = finite(f'{MODE_EDITS_KEY}.ring', e['ring'])
            if not 0.05 <= ring <= 8.0:
                fail(f'{MODE_EDITS_KEY}.ring must be in 0.05 to 8')
            if ring != 1.0:
                item['ring'] = ring
        if e.get('muted', False) is not False:
            if e['muted'] is not True:
                fail(f'{MODE_EDITS_KEY}.muted must be true or false')
            item['muted'] = True
        out.append(item)
        last = m
    return out


def muted_ranges(v):
    """The MODES view's muted ranges: at most 16, each lo < hi in Hz (up to 48 kHz)."""
    if not isinstance(v, list) or len(v) > MAX_MUTED_RANGES:
        fail(f'{MUTED_RANGES_KEY} must be a list of at most {MAX_MUTED_RANGES} ranges')
    out = []
    for r in v:
        if not isinstance(r, dict) or 'lo' not in r or 'hi' not in r:
            fail(f'{MUTED_RANGES_KEY}: each range needs lo and hi')
        lo, hi = finite(f'{MUTED_RANGES_KEY}.lo', r['lo']), finite(f'{MUTED_RANGES_KEY}.hi', r['hi'])
        if not 0.0 <= lo < hi <= 48000.0:
            fail(f'{MUTED_RANGES_KEY}: a range runs from lo up to hi (Hz)')
        out.append({'lo': lo, 'hi': hi})
    return out


def finite(name, v):
    if isinstance(v, bool) or not isinstance(v, (int, float)) or not math.isfinite(v):
        fail(f'{name} must be a finite number, got {v!r}')
    return float(v)


def slot_bands(slot):
    """The slot's current excitation band gains (22 dB values; 0 dB without the entry)."""
    entry = slot.get(SLOT_BANDS_KEY)
    if not entry:
        return [0.0] * N_BANDS
    edges, gains = entry.get('band_edges_hz'), entry.get('gains_db')
    if not isinstance(edges, list) or not isinstance(gains, list) \
            or len(edges) != N_BANDS + 1 or len(gains) != N_BANDS:
        fail(f'slot {slot["name"]}: {SLOT_BANDS_KEY} needs {N_BANDS + 1} band edges and {N_BANDS} gains')
    if any(abs(finite('band edge', e) - want) > 0.5 for e, want in zip(edges, BAND_EDGES_HZ)):
        fail(f'slot {slot["name"]}: {SLOT_BANDS_KEY} band edges differ from the engine\'s bands')
    return [finite(f'slot {slot["name"]} band gain', g) for g in gains]


def slot_shift(slot):
    """The slot's current onset shift: [HARD delays (ms), HARD speeds, SOFT delays, SOFT speeds],
    22 each; 0 and 1 without the entry, the SOFT layer the HARD one where the entry has none."""
    entry = slot.get(SLOT_SHIFT_KEY)
    if not entry:
        return [[0.0] * N_BANDS, [1.0] * N_BANDS, [0.0] * N_BANDS, [1.0] * N_BANDS]
    edges, delays, speeds = entry.get('band_edges_hz'), entry.get('delay_ms'), entry.get('speed')
    delays_soft, speeds_soft = entry.get('delay_ms_soft', delays), entry.get('speed_soft', speeds)
    if not all(isinstance(x, list) for x in (edges, delays, speeds, delays_soft, speeds_soft)) \
            or len(edges) != N_BANDS + 1 or any(len(x) != N_BANDS for x in (delays, speeds, delays_soft, speeds_soft)):
        fail(f'slot {slot["name"]}: {SLOT_SHIFT_KEY} needs {N_BANDS + 1} band edges, {N_BANDS} delays and {N_BANDS} speeds per layer')
    if any(abs(finite('band edge', e) - want) > 0.5 for e, want in zip(edges, BAND_EDGES_HZ)):
        fail(f'slot {slot["name"]}: {SLOT_SHIFT_KEY} band edges differ from the engine\'s bands')
    return [[finite(f'slot {slot["name"]} onset delay', d) for d in delays],
            [finite(f'slot {slot["name"]} onset speed', v) for v in speeds],
            [finite(f'slot {slot["name"]} onset delay', d) for d in delays_soft],
            [finite(f'slot {slot["name"]} onset speed', v) for v in speeds_soft]]


def onset_attack(bake, slot):
    """The attack gains and time a slot's onset gains give (plugin/dsp/Bake.cpp): each band the
    onset band that contains its centre, in dB; the time from onset_tau_s."""
    ms = round(float(slot['onset_tau_s']) * 1e9) / 1e6
    if not slot['effective'].get('bow_onset_gains_active') or slot.get('onset_gains') is None:
        return [0.0] * N_BANDS, ms
    gains = slot['onset_gains']['data']
    edges = bake['shared']['bow_onset_band_edges_hz']['data']
    out = []
    for j in range(N_BANDS):
        centre = 11404.0 * 2.0 ** ((j - 21 + 0.5) / 3.0)
        k = 0
        while k + 1 < len(gains) and centre >= edges[k + 1]:
            k += 1
        out.append(20.0 * math.log10(gains[k]))
    return out, ms


def slot_attack(bake, slot):
    """The slot's current attack gains and time: [HARD gains (dB), time (ms), SOFT gains], from
    its attack data, else from its onset gains (one layer for both)."""
    entry = slot.get(SLOT_ATTACK_KEY)
    if not entry:
        gains, ms = onset_attack(bake, slot)
        return [gains, ms, list(gains)]
    edges, gains = entry.get('band_edges_hz'), entry.get('gains_db')
    gains_soft = entry.get('gains_db_soft', gains)
    if not isinstance(edges, list) or not isinstance(gains, list) or not isinstance(gains_soft, list) \
            or len(edges) != N_BANDS + 1 or len(gains) != N_BANDS or len(gains_soft) != N_BANDS:
        fail(f'slot {slot["name"]}: {SLOT_ATTACK_KEY} needs {N_BANDS + 1} band edges and {N_BANDS} gains per layer')
    if any(abs(finite('band edge', e) - want) > 0.5 for e, want in zip(edges, BAND_EDGES_HZ)):
        fail(f'slot {slot["name"]}: {SLOT_ATTACK_KEY} band edges differ from the engine\'s bands')
    return [[finite(f'slot {slot["name"]} attack gain', g) for g in gains], finite('attack time', entry.get('time_ms')),
            [finite(f'slot {slot["name"]} attack gain', g) for g in gains_soft]]


def band_values(name, v, lo, hi, unit):
    """22 values of a band row from the tuning file, each within lo..hi."""
    if not isinstance(v, list) or len(v) != N_BANDS:
        fail(f'{name} needs {N_BANDS} values')
    vals = [finite(f'{name}[{j}]', g) for j, g in enumerate(v)]
    if any(g < lo or g > hi for g in vals):
        fail(f'{name} values must lie in {lo:g} to {hi:g} {unit}')
    return vals


def apply_one(tun, bake_path, source):
    """Applies one bake's tuning (a file for a preset with one bake, or a part's share of a stack file) to the bake
    at bake_path; returns the new bake (nothing written)."""
    preset = tun['preset']
    if os.path.basename(bake_path) != preset + '.bake.json':
        fail(f'the tuning file is for preset {preset!r}, but the bake is {os.path.basename(bake_path)}')
    bake = load_bake(bake_path)
    if bake.get('format') != 'cymbalis-bake':
        fail(f'{bake_path} is not a cymbalis bake')
    if tun.get('bake_format_version') != bake.get('format_version'):
        fail(f'the tuning file was made for bake format {tun.get("bake_format_version")!r}; '
             f'{os.path.basename(bake_path)} has format {bake.get("format_version")!r}')

    own = own_values(bake)
    block = bake.get('tuning') or {}
    ids = {articulation_id(s): i for i, s in enumerate(bake['slots'])}
    own[WEIGHTS_KEY] = {aid: 1.0 for aid in ids}
    current = dict(own)
    current.update(block.get('cymbal', {}))
    for key in REMOVED_KEYS:
        current.pop(key, None)
    current[WEIGHTS_KEY] = {**own[WEIGHTS_KEY], **(block.get('cymbal', {}).get(WEIGHTS_KEY) or {})}
    curves = {aid: dict(block.get('articulations', {}).get(aid, {})) for aid in ids}
    bands = {aid: slot_bands(bake['slots'][i]) for aid, i in ids.items()}
    shifts = {aid: slot_shift(bake['slots'][i]) for aid, i in ids.items()}
    attacks = {aid: slot_attack(bake, bake['slots'][i]) for aid, i in ids.items()}

    # The file's changes on top of the bake's current values. A file from before EDGE VOICE
    # FROM BOW has none (the Tuning window always writes it): 0 %, what it was tuned with.
    if bake.get('edge_npz') and VOICE_KEY not in (tun.get('cymbal') or {}):
        current[VOICE_KEY] = 0.0
    # ZERO START and MERGE FADE are written only when on: a file without one has it off.
    current[ZERO_START_KEY] = False
    current[MERGE_FADE_KEY] = False
    # FIXED PHASES and SPACED STEREO: a file without one leaves the bake's value.
    for key in ALWAYS_WRITTEN_KEYS:
        if key not in (tun.get('cymbal') or {}):
            print(f'note: the file has no {key}: the bake\'s value ({"on" if current[key] else "off"}) stays')
    for key, v in (tun.get('cymbal') or {}).items():
        if key in REMOVED_KEYS:
            print(f'note: {key} is ignored (a removed value: docs/PORT_MAP.md)')
            continue
        if key in ENGINE_ONLY_KEYS:
            if v != ENGINE_ONLY_KEYS[key]:
                print(f'note: {key} is ignored (an engine-only value, not on the TUNING page: docs/TUNING.md); '
                      'the bake keeps its own')
            continue
        if key == VOICE_KEY and not bake.get('edge_npz'):
            fail(f'{VOICE_KEY}: the bake has no NPZ edge data')
        if key in HIHAT_KEYS and not bake.get('hihat'):
            fail(f'{key}: the bake is not the hi-hat')
        if key in CHAIN_KEYS and not bake.get('chain'):
            fail(f'{key}: the bake has no sizzle chain')
        if key in JINGLE_KEYS and os.path.basename(bake_path) not in JINGLE_BAKES:
            fail(f'{key}: the part has no jingle ring')
        if key in STACK_KEYS and not bake.get('stack'):
            fail(f'{key}: the bake is not a part of a preset made of parts')
        if key == NOISE_LEVEL_KEY and not (bake.get('stack') or {}).get('noise'):
            fail(f'{key}: the part has no noise')
        if key in (RESTART_KEY, ENVELOPE_KEY, HITVAR_KEY, ZERO_START_KEY, MERGE_FADE_KEY, FIXED_PHASES_KEY,
                   SPACED_KEY, FREE_RING_KEY):
            if not isinstance(v, bool):
                fail(f'{key} must be true or false')
            if key == ENVELOPE_KEY and not bake.get('edge_npz'):
                fail(f'{key}: the bake has no NPZ edge data')
            current[key] = v
        elif key == MODE_EDITS_KEY:
            current[MODE_EDITS_KEY] = mode_edits(bake, v)
        elif key == MUTED_RANGES_KEY:
            current[MUTED_RANGES_KEY] = muted_ranges(v)
        elif key == WEIGHTS_KEY:
            if not isinstance(v, dict):
                fail(f'{WEIGHTS_KEY} must map articulation ids to weights')
            for aid, w in v.items():
                if aid not in ids:
                    fail(f'{WEIGHTS_KEY}: the bake has no articulation {aid!r} (it has {sorted(ids)})')
                w = finite(f'{WEIGHTS_KEY}.{aid}', w)
                if not WEIGHT_MIN <= w <= WEIGHT_MAX:
                    fail(f'{WEIGHTS_KEY} values must lie in {WEIGHT_MIN:g} to {WEIGHT_MAX:g}')
                current[WEIGHTS_KEY][aid] = w
        elif key in PLUGIN_KEYS:
            lo, hi, whole = PLUGIN_KEYS[key][1]
            current[key] = finite(key, v)
            if not lo <= current[key] <= hi or (whole and current[key] != round(current[key])):
                fail(f'{key} must be {"a whole number " if whole else ""}in {lo:g} to {hi:g}')
        elif key in CYMBAL_KEYS:
            current[key] = finite(key, v)
        elif key in CYMBAL_BAND_KEYS:
            (lo, hi), unit, _ = CYMBAL_BAND_KEYS[key]
            current[key] = band_values(key, v, lo, hi, unit)
        else:
            fail(f'unknown cymbal value {key!r}')
    for key in POSITIVE:
        if not current[key] > 0.0:
            fail(f'{key} must be above 0')
    levels = {}
    # DOUBLETS: a file without it for an articulation (from before it) gives 0 %.
    has_doublets = bool(bake.get('doublets')) and not bake.get('hihat')
    if has_doublets:
        for aid in ids:
            if DOUBLETS_KEY not in ((tun.get('articulations') or {}).get(aid) or {}):
                curves[aid][DOUBLETS_KEY] = 0.0
    # VELOCITY RANGE: a file without it for an articulation gives 0 dB.
    for aid in ids:
        if VELRANGE_KEY not in ((tun.get('articulations') or {}).get(aid) or {}):
            curves[aid][VELRANGE_KEY] = 0.0
    # EDGE SWELL: a file without one of its keys for an articulation it applies to gives the key's default.
    for aid, i in ids.items():
        if swell_applies(bake, bake['slots'][i]):
            for key, (default, _, _) in SWELL_KEYS.items():
                if key not in ((tun.get('articulations') or {}).get(aid) or {}):
                    curves[aid][key] = default
    for aid, vals in (tun.get('articulations') or {}).items():
        if aid not in ids:
            fail(f'the bake has no articulation {aid!r} (it has {sorted(ids)})')
        # A layered value without its SOFT layer (a file from before the layers): both layers.
        vals = dict(vals)
        for hard, soft in ((DELAY_KEY, DELAY_SOFT_KEY), (SPEED_KEY, SPEED_SOFT_KEY), (ATTACK_KEY, ATTACK_SOFT_KEY)):
            if hard in vals and soft not in vals:
                vals[soft] = vals[hard]
        for key, v in vals.items():
            if key == 'entry':
                continue
            if key == LEVEL_KEY:
                levels[aid] = finite(f'{aid}.{key}', v)
            elif key in (VEL06_KEY, VEL03_KEY, BRIGHT_KEY):
                curves[aid][key] = finite(f'{aid}.{key}', v)
            elif key == DOUBLETS_KEY:
                if not has_doublets:
                    fail(f'{aid}.{key}: the bake has no doublets block')
                curves[aid][key] = finite(f'{aid}.{key}', v)
                if not 0.0 <= curves[aid][key] <= DOUBLETS_MAX:
                    fail(f'{aid}.{key} must lie in 0 to {DOUBLETS_MAX:g} %')
            elif key == VELRANGE_KEY:
                curves[aid][key] = finite(f'{aid}.{key}', v)
                if not 0.0 <= curves[aid][key] <= VELRANGE_MAX:
                    fail(f'{aid}.{key} must lie in 0 to {VELRANGE_MAX:g} dB')
            elif key in SWELL_KEYS:
                if not swell_applies(bake, bake['slots'][ids[aid]]):
                    fail(f'{aid}.{key}: the articulation takes no EDGE SWELL (a bow entry of a bake with EDGE)')
                _, lo, hi = SWELL_KEYS[key]
                curves[aid][key] = finite(f'{aid}.{key}', v)
                if not lo <= curves[aid][key] <= hi:
                    fail(f'{aid}.{key} must lie in {lo:g} to {hi:g}')
            elif key in STICK_KEYS:
                lo, hi = STICK_KEYS[key][1]
                curves[aid][key] = finite(f'{aid}.{key}', v)
                if not lo <= curves[aid][key] <= hi:
                    fail(f'{aid}.{key} must lie in {lo:g} to {hi:g}')
            elif key in (ATTACK_KEY, ATTACK_SOFT_KEY):
                attacks[aid][0 if key == ATTACK_KEY else 2] = band_values(f'{aid}.{key}', v, ATTACK_MIN_DB, ATTACK_MAX_DB, 'dB')
            elif key == ATTACK_TIME_KEY:
                ms = finite(f'{aid}.{key}', v)
                if not ATTACK_MIN_MS <= ms <= ATTACK_MAX_MS:
                    fail(f'{aid}.{key} must lie in {ATTACK_MIN_MS:g} to {ATTACK_MAX_MS:g} ms')
                attacks[aid][1] = ms
            elif key == BANDS_KEY:
                bands[aid] = band_values(f'{aid}.{key}', v, BAND_MIN_DB, BAND_MAX_DB, 'dB')
            elif key in (DELAY_KEY, DELAY_SOFT_KEY):
                shifts[aid][0 if key == DELAY_KEY else 2] = band_values(f'{aid}.{key}', v, DELAY_MIN_MS, DELAY_MAX_MS, 'ms')
            elif key in (SPEED_KEY, SPEED_SOFT_KEY):
                shifts[aid][1 if key == SPEED_KEY else 3] = band_values(f'{aid}.{key}', v, SPEED_MIN, SPEED_MAX, 'x')
            else:
                fail(f'unknown articulation value {aid}.{key}')

    # The new tuning block: what differs from the bake's own values, and FIXED PHASES and SPACED STEREO always.
    new_cymbal = {k: current[k] for k in CYMBAL_KEYS + [RESTART_KEY, ENVELOPE_KEY, HITVAR_KEY, ZERO_START_KEY, MERGE_FADE_KEY,
                                                        FIXED_PHASES_KEY, SPACED_KEY, FREE_RING_KEY]
                  + list(CYMBAL_BAND_KEYS) + list(ENGINE_ONLY_KEYS)
                  + [WEIGHTS_KEY]
                  if k in current and (current[k] != own.get(k) or k in ALWAYS_WRITTEN_KEYS)}
    for k in (MODE_EDITS_KEY, MUTED_RANGES_KEY):
        if current.get(k):
            new_cymbal[k] = current[k]
    new_arts = {}
    for aid, vals in curves.items():
        stick = own_stick(bake['slots'][ids[aid]])
        lo = vals.get('stick_bp_lo', stick['stick_bp_lo'])
        if not lo < vals.get('stick_bp_hi', stick['stick_bp_hi']):
            fail(f'{aid}: stick_bp_lo must be below stick_bp_hi')
        # EDGE SWELL: all six where the amount is not 0, none where it is.
        swell = {k: vals.pop(k) for k in list(vals) if k in SWELL_KEYS}
        if swell and not swell['swell_end_ms'] >= swell['swell_start_ms'] + SWELL_GAP_MS:
            fail(f'{aid}: swell_end_ms must lie at least {SWELL_GAP_MS:g} ms after swell_start_ms')
        kept = {k: v for k, v in vals.items() if v != stick.get(k, 0.0)}
        if swell and swell[SWELL_AMOUNT_KEY] != 0.0:
            kept.update({k: swell[k] for k in SWELL_KEYS})
        if kept:
            new_arts[aid] = kept
    now = datetime.datetime.now(datetime.timezone.utc).strftime('%Y-%m-%dT%H:%M:%SZ')
    if new_cymbal or new_arts:
        bake['tuning'] = {
            'format': FORMAT,
            'version': VERSION,
            'applied_by': 'tools/apply_tuning.py',
            'applied_utc': now,
            'source': source,
            'source_date': tun.get('date'),
            'cymbal': new_cymbal,
            'articulations': new_arts,
        }
    else:
        bake.pop('tuning', None)

    for aid, db in levels.items():
        slot = bake['slots'][ids[aid]]
        lt = slot.get('level_trim') or {}
        lt['gain_db'] = round(db, 2)
        lt['set_by'] = f'tools/apply_tuning.py from {source} ({now}); the measurement ' \
                       'fields describe the trim before that'
        slot['level_trim'] = lt

    # Band gains: stored with the slot's excitation data; the loader applies them to every
    # coupling path of that articulation's strikes.
    for aid, gains in bands.items():
        slot = bake['slots'][ids[aid]]
        if any(g != 0.0 for g in gains):
            slot[SLOT_BANDS_KEY] = {
                'band_edges_hz': BAND_EDGES_HZ,
                'gains_db': [round(g, 3) for g in gains],
                'set_by': f'tools/apply_tuning.py from {source} ({now})',
            }
        else:
            slot.pop(SLOT_BANDS_KEY, None)

    # Onset shifts: stored with the slot's onset data; the engine applies them to that
    # articulation's band envelopes and onset peak times at each strike.
    for aid, (delays, speeds, delays_soft, speeds_soft) in shifts.items():
        slot = bake['slots'][ids[aid]]
        if any(d != 0.0 for d in delays + delays_soft) or any(v != 1.0 for v in speeds + speeds_soft):
            slot[SLOT_SHIFT_KEY] = {
                'band_edges_hz': BAND_EDGES_HZ,
                'delay_ms': [round(d, 3) for d in delays],
                'speed': [round(v, 4) for v in speeds],
                'delay_ms_soft': [round(d, 3) for d in delays_soft],
                'speed_soft': [round(v, 4) for v in speeds_soft],
                'set_by': f'tools/apply_tuning.py from {source} ({now})',
            }
        else:
            slot.pop(SLOT_SHIFT_KEY, None)

    # Attack band gains: stored with the slot; the loader uses them instead of the ones its
    # onset gains give.
    for aid, (gains, ms, gains_soft) in attacks.items():
        slot = bake['slots'][ids[aid]]
        if (gains, ms) != onset_attack(bake, slot) or gains_soft != gains:
            slot[SLOT_ATTACK_KEY] = {
                'band_edges_hz': BAND_EDGES_HZ,
                'gains_db': [round(g, 3) for g in gains],
                'gains_db_soft': [round(g, 3) for g in gains_soft],
                'time_ms': round(ms, 3),
                'set_by': f'tools/apply_tuning.py from {source} ({now})',
            }
        else:
            slot.pop(SLOT_ATTACK_KEY, None)

    print(f'{os.path.basename(bake_path)}:')
    for aid, i in ids.items():
        lt = bake['slots'][i].get('level_trim') or {}
        print(f'  {aid:14s} level {lt.get("gain_db", 0.0):+.2f} dB   curve {new_arts.get(aid, {})}')
        if SLOT_BANDS_KEY in bake['slots'][i]:
            gains = bake['slots'][i][SLOT_BANDS_KEY]['gains_db']
            print(f'  {"":14s} band gains {" ".join(f"{g:+g}" for g in gains)} dB')
        if SLOT_ATTACK_KEY in bake['slots'][i]:
            at = bake['slots'][i][SLOT_ATTACK_KEY]
            print(f'  {"":14s} attack {" ".join(f"{g:+g}" for g in at["gains_db"])} dB, {at["time_ms"]:g} ms')
            if at['gains_db_soft'] != at['gains_db']:
                print(f'  {"":14s} attack soft {" ".join(f"{g:+g}" for g in at["gains_db_soft"])} dB')
        if SLOT_SHIFT_KEY in bake['slots'][i]:
            sh = bake['slots'][i][SLOT_SHIFT_KEY]
            print(f'  {"":14s} onset delay {" ".join(f"{d:+g}" for d in sh["delay_ms"])} ms')
            print(f'  {"":14s} onset speed {" ".join(f"{v:g}" for v in sh["speed"])}')
            if sh['delay_ms_soft'] != sh['delay_ms'] or sh['speed_soft'] != sh['speed']:
                print(f'  {"":14s} onset delay soft {" ".join(f"{d:+g}" for d in sh["delay_ms_soft"])} ms')
                print(f'  {"":14s} onset speed soft {" ".join(f"{v:g}" for v in sh["speed_soft"])}')
    print('  tuning block: ' + (json.dumps(new_cymbal) if new_cymbal else 'no cymbal values'))
    print('  stereo gains: ' + ('the bake\'s own, kept (gain_l, gain_r)' if STEREO_KEY in bake else 'none (the pick vectors)'))
    return bake


# The parts a preset no longer has (shared/cymbal/SessionState.cpp, kFormerParts; docs/PORT_MAP.md, live-engine
# decision 42): (preset, former part) -> (the part in its place, the entry its row played, the entry that plays the
# row now).
FORMER_PARTS = {
    ('primal_stack', 'china_tip'): ('china', 'EDGE', 'TIP'),
    ('primal_stack', 'china_edge'): ('china', 'EDGE', 'EDGE'),
    ('primal_stack', 'hats_tip'): ('hats', 'EDGE', 'TIP'),
    ('primal_stack', 'hats_edge'): ('hats', 'EDGE', 'EDGE'),
}


def former_part_ids(preset, part):
    """The ids of a part's former parts (FORMER_PARTS), or [part] when it has none."""
    ids = sorted(old for (p, old), (now, _, _) in FORMER_PARTS.items() if p == preset and now == part)
    return ids or [part]


def row_id(label):
    """A stack row's id in tuning files: its label in lower case, spaces as underscores (CHINA TIP: china_tip)."""
    return label.lower().replace(' ', '_')


def stack_parts(tun, bake_dir):
    """A stack file's parts, by piece, from the parts' bakes (<bake_dir>/<preset>_<part>.bake.json, each with a stack
    block naming the preset, the part and its piece) and the file's piece sections: {piece: [(part, path, bake)]},
    and the rows {row id: (part, entry name)} from the bakes' stack_row blocks."""
    preset = tun['preset']
    pieces, rows = {}, {}
    for name in sorted(os.listdir(bake_dir)):
        if not (name.startswith(preset + '_') and name.endswith('.bake.json')):
            continue
        path = os.path.join(bake_dir, name)
        bake = load_bake(path)
        st = bake.get('stack') or {}
        if st.get('preset') != preset:
            continue
        part = name[len(preset) + 1:-len('.bake.json')]
        if st.get('part') != part:
            fail(f'{name}: its stack block names part {st.get("part")!r}')
        pieces.setdefault(st.get('piece'), []).append((part, path, bake))
        for slot in bake['slots']:
            if slot.get('stack_row'):
                rows[row_id(slot['stack_row']['label'])] = (part, slot['name'])
    if not pieces:
        fail(f'no bake in {bake_dir} is a part of {preset!r}')
    return pieces, rows


def apply_stack(tun, bake_dir, source):
    """A stack file (docs/TUNING.md, "Presets made of parts"): each piece's cymbal values into each of its parts'
    bakes, each row's values into its part's entry. Returns [(path, new bake)]; nothing written."""
    pieces, rows = stack_parts(tun, bake_dir)
    sections = tun.get('pieces')
    if not isinstance(sections, dict):
        fail('the stack file\'s pieces must be an object, a section per piece')
    out = []
    for piece, sec in sections.items():
        if piece not in pieces:
            fail(f'{tun["preset"]} has no piece {piece!r} (it has {sorted(pieces)})')
        if not isinstance(sec, dict):
            fail(f'{piece} must hold the piece\'s values')
        for key in sec:
            if key not in ('parts', 'cymbal', 'articulations'):
                fail(f'unknown value {key!r} for {piece}')
        parts = [p for p, _, _ in pieces[piece]]
        former = sorted(old for p in parts for old in former_part_ids(tun['preset'], p))
        if 'parts' in sec and sorted(sec['parts']) != sorted(parts) and sorted(sec['parts']) != former:
            fail(f'{piece}: the file names parts {sec["parts"]}, but the piece has {parts}')
        arts = sec.get('articulations') or {}
        for rid, vals in arts.items():
            if rid not in rows or rows[rid][0] not in parts:
                fail(f'{piece}: no row {rid!r} on this piece (its rows: '
                     f'{sorted(r for r, (p, _) in rows.items() if p in parts)})')
            part, entry = rows[rid]
            was = FORMER_PARTS.get((tun['preset'], vals.get('part')))
            if was is not None and was[0] == part and was[2] == entry and vals.get('entry', was[1]) == was[1]:
                continue  # a file from before decision 42: the row's former part and the entry it played there
            if vals.get('part', part) != part or vals.get('entry', entry) != entry:
                fail(f'{rid}: the file says part {vals.get("part")!r}, entry {vals.get("entry")!r}; '
                     f'the row plays {part!r}, {entry!r}')
        cymbal = dict(sec.get('cymbal') or {})
        weights = cymbal.pop(WEIGHTS_KEY, None)
        if weights is not None and not isinstance(weights, dict):
            fail(f'{piece}.{WEIGHTS_KEY} must map row ids to weights')
        for rid in weights or {}:
            if rid not in rows or rows[rid][0] not in parts:
                fail(f'{piece}.{WEIGHTS_KEY}: no row {rid!r} on this piece')
        for part, path, bake in pieces[piece]:
            ids = {s['name']: articulation_id(s) for s in bake['slots']}
            sub_cymbal = dict(cymbal)
            mine = {ids[rows[rid][1]]: w for rid, w in (weights or {}).items() if rows[rid][0] == part}
            if mine:
                sub_cymbal[WEIGHTS_KEY] = mine
            sub = {
                'format': FORMAT, 'version': VERSION, 'preset': f'{tun["preset"]}_{part}',
                'bake_format_version': tun.get('bake_format_version'), 'date': tun.get('date'),
                'cymbal': sub_cymbal,
                'articulations': {ids[rows[rid][1]]: {k: v for k, v in vals.items() if k not in ('part', 'entry')}
                                  for rid, vals in arts.items() if rows[rid][0] == part},
            }
            out.append((path, apply_one(sub, path, source)))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('tuning', help='tuning file written by the Tuning window (SAVE)')
    ap.add_argument('--bake', help='bake to update (default: resources/presets/<preset>.bake.json)')
    ap.add_argument('--bakes', help='a stack file\'s bakes: the directory with <preset>_<part>.bake.json '
                                    '(default: resources/presets)')
    ap.add_argument('--dry-run', action='store_true', help='print the changes without writing the bake')
    args = ap.parse_args()

    with open(args.tuning) as f:
        tun = json.load(f)
    if tun.get('format') != FORMAT:
        fail(f'{args.tuning} is not a Cymbalis tuning file (format {tun.get("format")!r})')
    if tun.get('version') != VERSION:
        fail(f'tuning file version {tun.get("version")!r}; this tool reads version {VERSION}')
    preset = tun.get('preset')
    if not isinstance(preset, str) or not preset:
        fail('the tuning file has no preset id')
    source = os.path.basename(args.tuning)
    if 'pieces' in tun:
        if args.bake:
            fail('a stack file names its bakes by part: use --bakes DIR, not --bake')
        results = apply_stack(tun, args.bakes or os.path.join(REPO, 'resources', 'presets'), source)
    else:
        if args.bakes:
            fail('--bakes is for a stack file (one with pieces); this file is for one bake')
        bake_path = args.bake or os.path.join(REPO, 'resources', 'presets', preset + '.bake.json')
        results = [(bake_path, apply_one(tun, bake_path, source))]
    # Every file's contents first (a part delta's checked), then the notes, then the writes.
    results = [(path, as_written(path, bake)) for path, bake in results]
    for path, bake in results:
        for name, delta in deltas_on(path):
            want = (delta.get('base') or {}).get('lock_fnv1a64')
            if want is not None and not part_delta.is_delta(bake) and bake_lock.lock(bake) != want:
                fail(f'{name} is a part delta of {os.path.basename(path)} with a lock on it ({want}); the new bake\'s lock '
                     f'would be {bake_lock.lock(bake)} (docs/BUILDS.md, "Part deltas"); nothing written')
            if part_delta.carries_everything(delta, bake):
                print(f'note: {name} is a delta of {os.path.basename(path)} that carries its own tuning block and every '
                      f'entry\'s tunable values: none of these changes reaches it (docs/BUILDS.md, "Part deltas")')
            else:
                print(f'note: {name} is a part delta of {os.path.basename(path)}: it plays these changes too, all but the '
                      f'values its delta carries (docs/BUILDS.md, "Part deltas")')
    if args.dry_run:
        print('(dry run: nothing written)')
        return
    for path, bake in results:
        with open(path, 'w') as f:
            f.write(dump_json(bake) + '\n')


if __name__ == '__main__':
    main()
