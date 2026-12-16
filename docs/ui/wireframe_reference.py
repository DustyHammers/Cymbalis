"""Approved reference for the wireframe cymbal (docs/UI_SPEC.md section 11). Documentation
only: Python (numpy, scipy, OpenCV), not built, not run in CI. Colours are OpenCV BGR;
coordinates are 1536x1024 design units. Keys: nova = 20" MEDIUM NOVA RIDE, hammered = 20" PAPER-THIN
RIDE, smoke = SMOKE FLAT RIDE, swish = 22" SWISH, raven = 22" RAVEN MEDIUM-THIN RIDE.

History:
- 2026-10-27: shapes, lathe zones and hammering approved by Kris (PR #44).
- 2026-10-28, approved by Kris:
  - NOVA RIDE: a bell like Raven's (edge 2.2"), a longer, shallower bow down to the flat ring;
    gold lathing measured from Nova.png.
  - HAMMERED THIN RIDE: the hammering pressed into the mesh as dents (class Cymbal2 below,
    DENTED); gold lathing measured from its photo.
  - SMOKE FLAT RIDE: the hammered body in a lighter gold ('tint'), the dark lathed edge band
    measured from its photo.
  - HAMMERED THIN RIDE's dented mesh is simplified once per preset (Cymbal2._simplify_lines):
    about 12,000 segments instead of 32,300, with no visible change.
  SWISH and RAVEN are unchanged.
- 2026-10-28, approved by Kris (round 3): SWISH from his new photos: gold lathing (2.1-5.7" and
  8.2" to the rim), a copper bell (edge 2.1", top 1.85") and a copper hammered band (5.7-8.2"),
  the hammering pressed into the mesh in three packed zones (dent_zones), shallow (dent_depth
  1.5), with the flange's lathe lines following the dents (lines_follow_dents).
- 2026-10-28, approved by Kris (round 4): RAVEN. Lathing measured from Raven.png (the photo's bell
  zones scaled onto the wireframe's smaller bell); the power-hammer marks pressed into the mesh as
  shallow dents along a regular spiral (dent_spiral), each running along the radius and growing
  toward the edge, with only slight variation. Raven and Nova are power-hammered; Smoke and
  Hammered are hand-hammered.
- 2026-10-28, approved by Kris: KONSTAN CRASH 18" (new preset). Fully lathed (gold lathe lines
  every 0.028 R over the whole cymbal, following the dents), a small rounded bell (edge 2.25", top
  1.6"), hand-hammered all over the bow in shallow random dents (dent_zones), larger towards the
  edge. Its photo brightness is compressed (lum_gamma 0.35) so the evenly lathed metal stays bright.
- 2026-11-22, approved by Kris: CRASH 16" (azcrash, new preset), from his photos and the project
  session's mockups (round 2). Drawn at its true size: draw_scale 0.8 (16/20 of the common
  on-screen radius, the camera distance in radii scaled by 1 / 0.8; other presets 1). Fully lathed
  with a few faint shallow dents in the bow; a wide band of deep lathe grooves from 5.8" to 7.3" in
  dark bronze (copper zone, copper_k 0.5), its grooves drawn in the band's colour; the bell, the
  inner bow and the outer band an even light gold (flat photo table); no zone-edge rings
  (edge_lines empty).
- 2026-11-26, approved by Kris: the felt, washer and wing nut on top of the bell of every preset
  but the hi-hat (bell_hardware), from the project session's mockups.
- 2026-11-27, approved from the project session's mockups ("Darker 2"): NOVA RIDE's rose bronze
  darker, both ends scaled by rose_k 0.62 (#452E24 to #8A6D5D) wherever they are used; rose_k is
  1.0 on every other preset.
- 2026-11-28, approved from the project session's mockup (NOVA_hardware_sizes.png, the 75 % row):
  the felt, washer and wing nut drawn at 75 % of their true size (BELL_HARDWARE_SCALE), every
  size and offset; at true size the stack covered much of the bell and made the cymbals look
  smaller than they are.
- 2026-11-29: CRASH 18" (crash18, new preset, separate from KONSTAN CRASH 18"), from the owner's photos
  (1678_hole_big, 1678_stamp_big, 1678_top_big) and the project session's mockup
  (CRASH18_ui_mockup.png). The bell darkened, hammered and unlathed (copper zone, copper_k 0.35, with
  dents); a bright ring around the hole (0.081 R) and at the bell's edge (0.285 R), a dark groove
  outside it; the bow lathed all over in gold and hand-hammered all over, the lathe lines through
  the dents. Drawn at the common radius (draw_scale 1).
- 2026-11-29: KONSTAN CRASH 18" renamed DARK CRASH 18" in the plugin (its key stays 'konstan', its
  title here and KONSTAN_PHOTO_LUM as they were); its drawing is unchanged.
- 2026-12-04: NOVA RIDE, HAMMERED THIN RIDE, SWISH and EXTRA PAPER THIN 24" renamed 20" MEDIUM NOVA
  RIDE, 20" PAPERTHIN RIDE, 22" SWISH and 24" EXTRA PAPERTHIN RIDE in the plugin, and STINE FLAT RIDE
  (drawn with smoke) 20" THIN FLAT RIDE (keys and titles here as they were); no drawing changed.
- 2026-12-04: 20" THIN FLAT RIDE's own drawing (stine, in DENTED), approved from the project
  session's mockups (Cymbal_UI_final_mockup.png): smoke's profile, R and bell 0.16; gold from the hole
  to 0.858 R and two narrow gold rings, hand-hammered in 560 small dents to 0.85 R, three copper bands
  (copper_k 0.6) at the edge, edge lines at 0.885 and 0.9635. A rod and sleeve on its bell
  (rod_and_sleeve, chosen by the shape's `hardware`; cymbal_hardware) in place of the felt stack.
  smoke's entry stays as the history of the drawing it had until then.
- 2026-12-04: 20" PAPERTHIN RIDE's drawing (hammered), approved from the project session's mockups
  (Cymbal_UI_final_mockup.png): a flatter bell, its top 1.06" (1.50" before); a dark band 0.205-0.230 R
  (copper, copper_k 0.28) with the gold split around it; edge lines only at 0.405 and 0.90 (edge_lines);
  the rim band at full brightness (0.6 before). Bell 0.19, the dents and the photo table unchanged.
- 2026-12-05: DARK CRASH 18" (konstan) removed from the plugin with its preset; its entry and
  KONSTAN_PHOTO_LUM stay here as history (removed: no preset draws them).
- 2026-12-05: six presets renamed in the plugin (keys unchanged): raven = 22" RAVEN MEDIUM-THIN RIDE,
  hammered = 20" PAPER-THIN RIDE, paperthin = 24" EXTRA PAPER-THIN RIDE, azcrash = 16" THIN CRASH,
  crash18 = 18" MEDIUM-THIN CRASH, the hi-hat = 14" HI HATS; their titles here follow.
- 2026-12-05, approved by the owner (UI_mockup_sizes_rods.png): every ride on the rod and sleeve
  (hardware='rod_sleeve' on nova, hammered, swish, raven and paperthin, as stine); the crashes keep
  the felt stack, the hi-hat its clutch.
- 2026-12-05, approved by the owner (UI_mockup_sizzler.png): while the chain is on, the sizzler
  (felt, plastic housing, the chain's clip) in place of the rod and sleeve, and the chain from the
  clip's tip (sizzler, chain_strand; cymbal_hardware(..., chain=True)).
- 2026-12-05, approved by the owner (UI_mockup_sizes_rods.png): every cymbal at its true size against
  the others: draw_scale = R / 12 on every entry (24" at the old common radius, 22" 0.917, 20" 0.833,
  18" 0.75, 16" 0.667, was 0.8), the undented Cymbal taking draw_scale as Cymbal2; RAVEN 22" (R 11,
  its profile's radii x 1.1); the hi-hat at HIHAT_SCALE = 345 x 7 / 12 (was 270), its pedal drawn at
  the same ratio. The centres stay.
- 2026-12-05, approved by the owner (STINE_rim_band_mockup.png): 20" THIN FLAT RIDE's rim zone
  (0.970-1.0 R) at a copper level of 0.33, the same dark brown as its edge band (the band 0.6): a
  copper zone (a, b, k) takes k in place of copper_k, as gold zones take their third value.
- 2026-12-05, approved by the owner from the project session's mockups (RIM_hit_display_mockup.png,
  RIM_vs_EDGE_wobble.mp4): the rim strike's zone, 'rim' (20" THIN FLAT RIDE's RIM row). "A rim strike
  will light the very outer rim of the cymbal, and make it wobble much less than an edge hit." Its
  wobble MOT['rim'] (a fifth of the edge's tilt, settling in less than half its time, a little spin);
  its flex an edge hit's weights taken at r = RIM_FLEX_R (every mode is zero at r = 1.0) x RIM_FLEX,
  with the bow's and bell's tau; no round flash: rim_flash lights the outermost rim instead.
- 2026-12-12, approved by the owner from the project session's mockups (STACK_drawing_mockup.png,
  STACK_20in_B_page.png, STACK_hits_mockup.mp4): 20" 13" 9" PRIMAL STACK, four pieces on one stand
  (st_china, st_hh_bot, st_hh_top, st_bell; stack_draw). Raw and unlathed, in colour B: a shape's
  copper_colour replaces COPPER for its copper zones and grooves, on the stack's pieces only (every
  other entry keeps COPPER). Each row lands on its own piece at STACK_POS; one wobble for the whole
  stack (STACK_MOT, stack_wobble). The mockups' angles: the reference gives each hit one angle, for
  its flash, its flex and the wobble alike (the mockup drew the wobble's angles separately).
- 2026-12-13, approved by the owner from the project session's mockups (CHIME_STACKS_mockup.png, option A):
  9" 6" CHIME STACK and 10" 7" CHIME STACK, two chimes each on one stand (cs_9 and cs_6, cs_10 and cs_7;
  chime_stack_draw), the larger bell up, the smaller upside down on it across a felt, every chime
  st_bell's profile scaled to its size at its true size, the smaller one's bowl a touch lighter (0.34).
  Each row lands on its own chime as PRIMAL STACK's chime rows, with their wobble for the whole stack.
- 2026-12-15, approved by the owner from the project session's mockups (SPLASHES_mockup.png, true size):
  10" SPLASH, 8" SPLASH and 6" SPLASH (splash_10, splash_8 and splash_6; _splash), from the owner's photos of
  hand-hammered splashes: a large raw bell to 0.40 R, a tall dome, a dark patina bow covered in dense small
  hammer marks out to the edge, a slightly lighter thin edge; raw and unlathed, every zone a copper zone in
  SPLASH_COPPER (the splashes only). The felt, washer and wing nut on the bell; BOW and EDGE land as on any
  one-cymbal preset.
- 2026-12-15, approved by the owner from the project session's mockup C1 (CHINA18_mockup5_edge.png):
  18" CHINA LOW (china_18_low), true size: fully lathed in an even light gold; a short, squared-off bell
  sloping into the bow; a narrow profile, the bow lower over the lip than 22" SWISH's, the lip turned up to
  0.58" at the rim; no rings, no hammering. The felt, washer and wing nut on the bell; its rows land on it as
  on any one-cymbal preset.
- 2026-12-15, approved by the owner from the project session's mockup, from the owner's reference photo of an 18" crash:
  18" THIN DARK CRASH (thin_dark_crash_18), true size: 18" MEDIUM-THIN CRASH's profile and bell; lathed all over,
  bell included, in wide lathe lines (gold_step 0.034); large, even dimples in regular rows (dent_spiral) with
  small hammering between them, the zones placed as well as the spiral (zones_with_spiral); small dents left
  dark, crust not lathed away (a dent zone's seventh value, dark), thickest in a ring near the edge, none on the
  bell. The felt, washer and wing nut on the bell; its rows land on it as on any one-cymbal preset.
"""
import math
import numpy as np
import cv2
from scipy.special import jv, jn_zeros
from scipy.interpolate import PchipInterpolator

# ---------------------------------------------------------------- cymbal shapes
# profile: (radius in inches, height in inches) from the centre to the rim, smoothed between points.
# lathe: radial zones (fraction of R) drawn in the bright lathed colour, with fine lathe lines.
# hammer: the surface texture on the bow: 'scale' (fish-scale arcs), 'dimple' (large irregular
# dents), 'radial' (short radial strokes), None (lathed only).
# Each photo's mean brightness by radius, measured 2026-10-28 from resources/ui/<photo>.png:
# 200 values, 0.005 R steps from the centre hole (rim radius: Nova 354, Hammered 354.5, Smoke
# 356.5 px = 10"). They shade the gold lathing (Cymbal.lum).
NOVA_PHOTO_LUM = [4.7, 5.1, 6.1, 6.9, 7.7, 60.5, 121.6, 110.4, 112.0, 109.3, 110.9, 111.9, 108.7, 107.5, 117.0, 92.3, 98.7, 97.3, 95.5, 95.1, 93.8, 94.1, 93.4, 92.3, 93.8, 92.6, 93.7, 91.8, 92.4, 89.3, 91.6, 92.1, 93.9, 92.9, 96.1, 99.1, 101.5, 104.0, 106.7, 110.1, 112.7, 116.4, 123.9, 118.9, 102.3, 97.4, 96.7, 97.1, 98.7, 98.6, 98.0, 101.7, 100.2, 101.5, 103.2, 102.8, 103.0, 105.6, 105.7, 105.2, 108.0, 108.3, 108.5, 109.8, 110.7, 110.4, 110.0, 111.2, 114.5, 115.2, 128.3, 108.1, 77.0, 79.6, 80.5, 109.5, 120.5, 115.0, 119.5, 94.6, 64.8, 62.6, 60.5, 58.4, 57.0, 56.1, 55.0, 54.9, 54.8, 55.0, 55.0, 55.6, 55.7, 55.7, 55.6, 55.3, 54.8, 55.4, 54.7, 54.9, 55.7, 56.0, 56.2, 56.3, 56.6, 57.0, 57.5, 57.9, 58.8, 59.4, 59.7, 60.4, 60.5, 61.5, 62.2, 63.0, 63.4, 64.3, 65.3, 65.3, 65.5, 66.6, 67.9, 68.6, 69.7, 70.2, 71.0, 72.5, 73.0, 72.8, 73.8, 74.2, 75.9, 76.2, 78.5, 80.6, 80.6, 81.8, 82.7, 83.9, 83.2, 83.0, 82.4, 81.8, 81.5, 80.8, 81.0, 82.3, 83.2, 82.3, 82.3, 82.7, 83.6, 82.7, 83.7, 82.9, 84.1, 83.1, 83.9, 83.6, 83.9, 83.0, 82.4, 81.7, 81.1, 81.1, 80.5, 80.2, 78.8, 78.5, 77.6, 76.7, 76.6, 76.0, 75.6, 73.9, 73.1, 71.4, 73.0, 72.6, 72.1, 71.3, 72.6, 71.3, 71.3, 69.7, 69.4, 68.6, 68.6, 67.9, 67.7, 67.6, 73.4, 93.1, 93.8, 92.2, 91.5, 89.9, 87.3, 90.4]
HAMMERED_PHOTO_LUM = [0, 0, 0, 0, 0, 83.2, 81.7, 77.1, 79.7, 76.9, 76.9, 76.2, 79.3, 76.0, 81.8, 77.0, 66.3, 72.0, 71.3, 68.9, 70.3, 66.7, 67.7, 72.4, 70.2, 63.4, 65.0, 62.7, 64.5, 64.6, 65.1, 64.5, 65.8, 66.5, 69.8, 68.5, 73.5, 76.0, 76.8, 78.6, 79.7, 84.0, 80.3, 78.7, 77.7, 77.9, 78.5, 80.1, 80.4, 78.2, 78.6, 78.9, 77.2, 77.6, 76.1, 72.7, 73.6, 72.7, 73.7, 73.1, 71.9, 71.3, 76.6, 77.1, 76.5, 77.4, 75.8, 73.3, 71.6, 71.8, 72.4, 73.3, 75.2, 72.7, 73.7, 72.1, 71.6, 70.4, 71.9, 73.4, 71.5, 67.3, 62.9, 59.8, 56.2, 52.6, 54.8, 55.2, 54.5, 55.9, 55.1, 55.8, 54.9, 52.9, 53.6, 52.6, 53.1, 52.7, 51.1, 52.2, 50.7, 50.7, 51.9, 51.2, 53.6, 54.7, 54.7, 54.6, 54.2, 54.4, 55.3, 54.3, 55.1, 55.2, 55.3, 54.9, 54.5, 55.9, 56.3, 55.9, 55.2, 55.6, 55.3, 55.8, 56.0, 57.4, 57.0, 56.6, 57.5, 57.5, 57.4, 57.6, 57.6, 56.7, 56.6, 57.4, 59.3, 58.7, 58.9, 60.0, 59.3, 59.5, 59.5, 60.1, 58.8, 57.8, 57.0, 57.2, 56.7, 56.7, 56.8, 57.8, 57.9, 58.2, 59.2, 59.0, 59.2, 61.7, 62.6, 63.2, 63.7, 63.6, 64.6, 63.3, 63.8, 64.6, 62.9, 62.1, 61.9, 60.4, 60.5, 60.3, 58.6, 57.9, 57.5, 56.7, 57.8, 57.9, 57.9, 58.3, 60.8, 64.2, 65.2, 66.5, 67.4, 70.8, 70.5, 70.0, 69.7, 69.8, 69.8, 69.4, 68.9, 67.6, 66.8, 66.4, 66.5, 66.7, 63.8, 68.0]
SMOKE_PHOTO_LUM = [0, 0, 0, 0, 0, 68.1, 100.8, 100.0, 89.0, 79.4, 81.0, 82.2, 82.5, 82.4, 79.8, 78.0, 76.7, 77.0, 77.1, 81.6, 83.3, 85.9, 88.0, 90.2, 95.5, 101.5, 102.0, 102.3, 99.8, 99.4, 102.5, 106.7, 106.4, 106.9, 107.6, 109.4, 112.4, 114.3, 115.3, 114.6, 115.1, 116.9, 118.9, 119.8, 119.4, 120.7, 119.9, 121.0, 122.9, 123.4, 122.8, 118.9, 119.1, 118.6, 119.9, 119.7, 119.6, 120.0, 120.0, 119.9, 122.6, 121.6, 121.3, 121.4, 123.0, 120.4, 122.2, 120.5, 120.5, 118.7, 116.7, 116.2, 116.7, 115.6, 113.9, 113.3, 112.6, 113.4, 115.0, 115.0, 114.3, 114.9, 113.6, 114.7, 113.5, 114.0, 112.6, 113.0, 112.3, 111.6, 111.3, 111.7, 110.6, 108.7, 106.9, 107.3, 107.2, 108.2, 106.2, 104.3, 104.1, 103.2, 102.4, 102.5, 103.0, 103.7, 103.4, 102.0, 101.4, 100.5, 99.9, 98.6, 98.8, 97.9, 97.5, 96.5, 95.6, 94.7, 95.0, 93.3, 92.0, 90.5, 89.7, 89.6, 89.3, 89.1, 87.5, 87.6, 87.1, 86.6, 85.7, 85.5, 85.7, 84.0, 82.7, 80.7, 79.2, 79.4, 78.5, 78.4, 77.5, 76.9, 75.8, 76.0, 75.3, 76.1, 76.7, 76.6, 76.4, 74.6, 74.4, 74.0, 73.7, 73.3, 72.9, 72.8, 71.7, 70.8, 70.5, 70.4, 71.3, 71.4, 70.6, 69.5, 70.1, 69.7, 69.0, 69.3, 70.0, 70.2, 69.3, 68.4, 56.3, 44.3, 39.1, 59.7, 87.6, 99.7, 91.3, 68.5, 47.7, 40.5, 39.5, 39.2, 38.5, 37.7, 37.3, 37.6, 37.5, 37.7, 38.3, 48.2, 79.2, 91.0, 73.0, 49.8, 40.9, 39.4, 39.5, 43.5]

SWISH_PHOTO_LUM = [83.9, 85.2, 85.7, 89.1, 85.2, 71.3, 66.8, 73.0, 69.6, 68.4, 61.0, 62.6, 67.2, 65.9, 61.9, 61.0, 66.8, 75.4, 75.4, 73.7, 68.6, 66.7, 70.7, 72.5, 72.5, 74.3, 75.8, 76.5, 77.5, 84.6, 89.1, 90.4, 91.1, 90.1, 96.8, 93.6, 94.9, 102.8, 119.7, 118.6, 118.2, 121.1, 118.2, 121.4, 121.3, 119.3, 117.1, 116.3, 116.2, 116.6, 118.5, 115.6, 119.1, 117.6, 118.2, 117.8, 116.6, 118.9, 116.9, 117.6, 117.8, 117.2, 115.4, 116.9, 115.0, 114.9, 114.2, 114.6, 116.4, 114.9, 117.6, 117.5, 117.7, 115.8, 116.5, 116.0, 117.7, 119.6, 121.0, 120.0, 120.4, 120.2, 119.1, 120.3, 119.9, 119.6, 120.1, 120.8, 121.5, 120.2, 120.9, 118.6, 117.9, 119.4, 121.4, 120.0, 118.0, 116.2, 115.6, 116.2, 114.6, 117.9, 114.8, 99.2, 73.9, 68.5, 68.7, 67.3, 70.2, 72.0, 67.8, 64.8, 66.0, 66.9, 69.4, 67.0, 69.5, 72.5, 73.1, 74.4, 71.5, 72.6, 72.7, 72.7, 69.6, 71.8, 70.8, 69.4, 69.0, 69.2, 69.3, 75.9, 67.8, 70.3, 68.8, 64.2, 69.4, 67.0, 64.6, 64.1, 69.6, 74.5, 73.6, 68.1, 67.3, 69.5, 71.5, 72.9, 82.6, 97.5, 108.9, 109.0, 107.2, 107.8, 108.1, 105.8, 105.1, 107.1, 106.5, 106.8, 107.5, 111.5, 118.2, 115.4, 117.9, 122.4, 127.1, 133.6, 132.4, 130.0, 126.4, 122.1, 119.5, 120.6, 120.5, 119.7, 117.7, 121.3, 125.2, 134.1, 128.0, 133.8, 127.2, 128.9, 131.4, 130.7, 129.9, 124.9, 122.7, 118.4, 122.8, 122.9, 126.4, 120.6, 118.5, 115.8, 114.3, 115.3, 127.6, 56.2]   # from Kris's 2026-10-28 photo, left and right radii

# RAVEN.png's brightness by radius (rim centre, rim 353.75 px = 10"), measured 2026-10-28 and
# remapped to the wireframe: the photo's bell (edge 2.85") scaled onto the wireframe's smaller bell
# (edge 2.2"), the bow and edge kept.
RAVEN_PHOTO_LUM = [33.6, 32.7, 35.9, 45.0, 51.5, 50.5, 44.5, 48.2, 81.6, 93.9, 101.9, 114.0, 114.1, 107.3, 95.2, 94.3, 88.0, 90.9, 85.7, 83.3, 86.1, 86.2, 74.9, 95.0, 76.9, 85.6, 78.8, 84.6, 83.0, 79.6, 88.8, 69.8, 75.7, 77.9, 108.7, 111.8, 110.7, 110.0, 108.2, 109.3, 111.5, 110.5, 112.6, 114.3, 87.5, 79.0, 70.4, 64.8, 59.8, 54.8, 49.7, 44.7, 42.6, 43.4, 44.3, 45.1, 45.9, 46.7, 47.5, 48.2, 50.5, 54.1, 55.7, 55.4, 55.2, 55.9, 55.8, 56.6, 57.0, 56.7, 56.1, 56.0, 55.7, 56.3, 56.3, 56.0, 55.6, 54.7, 54.9, 56.7, 58.1, 58.3, 57.6, 56.8, 56.9, 57.0, 56.9, 57.4, 57.3, 57.6, 56.9, 56.2, 56.9, 57.0, 58.2, 59.4, 59.7, 60.8, 60.3, 60.4, 60.7, 61.3, 62.1, 62.1, 62.2, 63.1, 62.9, 63.7, 64.0, 64.7, 65.4, 65.6, 64.9, 64.7, 64.5, 64.6, 63.8, 64.8, 64.5, 65.0, 66.1, 66.9, 66.5, 67.5, 68.5, 69.6, 70.5, 70.8, 71.3, 72.0, 71.6, 70.8, 70.8, 71.8, 72.0, 73.1, 74.5, 74.8, 74.6, 75.1, 74.9, 75.5, 76.8, 77.3, 77.2, 78.0, 77.5, 76.4, 74.9, 74.1, 73.7, 73.7, 74.0, 75.3, 76.7, 77.7, 78.4, 79.1, 79.3, 79.9, 79.7, 78.8, 77.8, 77.9, 77.4, 76.8, 76.8, 76.6, 76.2, 75.8, 75.9, 75.7, 75.9, 75.9, 74.5, 73.0, 72.4, 73.2, 73.5, 72.5, 71.8, 71.4, 71.8, 72.3, 72.3, 72.9, 74.1, 74.8, 74.6, 81.3, 122.3, 107.5, 94.0, 85.2, 71.9, 99.3, 130.5, 141.3, 140.9, 140.4]

# DARK CRASH 18"'s reference photo (KONSTAN CRASH 18" until 2026-11-29): brightness by radius (2026-10-28;
# left and right radii, rim 374.5 px).
KONSTAN_PHOTO_LUM = [255.0, 255.0, 255.0, 254.9, 254.2, 211.6, 82.0, 90.5, 91.9, 92.2, 90.8, 87.1, 85.2, 85.2, 84.7, 84.7, 85.7, 85.7, 85.5, 85.3, 93.4, 87.3, 85.3, 90.9, 80.9, 88.1, 91.6, 84.7, 92.7, 93.9, 99.3, 96.1, 103.2, 108.5, 112.0, 110.3, 108.0, 113.1, 116.5, 120.0, 118.7, 118.1, 125.1, 127.8, 131.7, 123.6, 123.6, 132.6, 120.8, 114.2, 117.2, 112.2, 101.9, 98.8, 94.8, 93.8, 90.1, 86.5, 83.8, 82.6, 82.8, 83.7, 81.4, 80.2, 79.5, 82.9, 80.1, 76.7, 77.6, 75.4, 75.0, 74.1, 81.8, 76.0, 77.7, 78.4, 75.8, 75.2, 76.4, 82.6, 76.8, 79.1, 79.7, 78.1, 78.8, 81.8, 81.6, 81.1, 79.2, 77.0, 76.2, 78.9, 80.7, 77.9, 78.2, 79.4, 79.4, 81.4, 82.2, 83.2, 81.6, 84.8, 85.5, 83.7, 85.1, 86.1, 85.3, 84.9, 82.6, 82.4, 82.7, 81.0, 78.2, 79.1, 80.1, 81.6, 81.8, 80.1, 80.3, 82.1, 82.3, 81.4, 83.6, 86.3, 83.8, 82.4, 84.6, 81.5, 82.4, 81.2, 79.4, 77.6, 80.6, 79.7, 80.2, 80.5, 81.1, 79.5, 85.3, 83.3, 81.2, 81.8, 86.4, 87.3, 89.7, 86.4, 85.2, 85.2, 86.5, 86.8, 85.8, 83.0, 85.2, 83.6, 83.0, 85.0, 88.9, 87.1, 87.5, 84.7, 88.6, 89.2, 86.3, 86.6, 88.1, 92.6, 94.9, 89.0, 95.9, 96.1, 92.0, 88.5, 95.6, 94.7, 91.2, 87.2, 87.8, 93.3, 91.5, 89.3, 88.0, 90.8, 91.5, 90.9, 87.6, 88.0, 95.0, 95.0, 91.4, 90.7, 91.7, 91.8, 93.9, 89.9, 87.5, 91.2, 91.4, 93.8, 90.0, 109.7]

CYMBALS = {
    'nova': dict(title='NOVA RIDE', R=10.0, bell=0.22, hammer='scale', hammer_zone=(0.43, 0.925),
                 # (Kris 2026-10-28: a bell like Raven's; the bow falls in a longer, shallower slope to
                 # the flat ring.) Ring radii measured from Nova.png (rim 354 px = 10"): bell edge 2.2",
                 # a small step around the hole at 0.72", wide gold ring 2.2-3.55", dark groove
                 # 3.55-3.73", narrow gold ring 3.73-3.97", dark hammered bow from 4.0", gold rim band
                 # from 9.58".
                 profile=[(0.0, 0.90), (0.5, 0.88), (1.3, 0.74), (1.8, 0.53), (2.05, 0.41), (2.25, 0.35),
                          (2.45, 0.33), (4.1, 0.33), (5.0, 0.40), (6.0, 0.55), (7.0, 0.71), (7.85, 0.80),
                          (8.45, 0.75), (9.2, 0.45), (10.0, 0.0)],
                 # Line brightness in the gold zones follows the photo's measured brightness at each
                 # radius (NOVA_PHOTO_LUM).
                 # (Kris 2026-10-28: one large lathed area that includes the bell, out to 3.55"; a small
                 # unlathed ring 3.55-3.73"; a small lathed ring 3.73-3.97"; then the hammered bow.)
                 lathe=[], fine_lathe=[], gold=[(0.025, 0.355), (0.373, 0.397), (0.958, 1.0)],
                 gold_step=0.006, photo_lum=NOVA_PHOTO_LUM, bell_line=False,
                 # (2026-11-27, "Darker 2": the rose bronze's two ends scaled by rose_k, #452E24 to #8A6D5D.)
                 rose_k=0.62,
                 hardware='rod_sleeve',
                 draw_scale=10 / 12),
    # (Kris: the bell is the darker centre, about 4" across; the bright lathed disc around it, to 4",
    # is the bow's lathed inner zone.)
    # Lathing measured from HammeredThinRide.png (hole centre, rim 354.5 px = 10"): one lathed area
    # from the hole to 4.05", the bell (the darker centre) included, and a lathed band at the rim from
    # 9.0". Since 2026-12-04 (approved from the project session's mockups, Cymbal_UI_final_mockup.png)
    # a flatter bell, its top 1.06", a dark band 0.205-0.230 R in that area (copper, copper_k 0.28),
    # edge lines only at 0.405 and 0.90, the rim band at full brightness. Until then: profile
    # (0.0, 1.50), (0.5, 1.47), (1.0, 1.36), (1.4, 1.14), (1.7, 0.88), (1.9, 0.75), (2.0, 0.71), then as
    # now from (2.3, 0.68) on; gold [(0.025, 0.405), (0.90, 1.0, 0.6)], no copper, the zones' edges.
    'hammered': dict(title='20" PAPER-THIN RIDE', R=10.0, bell=0.19, hammer='dimple', hammer_zone=(0.43, 0.92),
                     profile=[(0.0, 1.06), (0.6, 1.055), (1.0, 1.03), (1.3, 0.98), (1.55, 0.91), (1.75, 0.83),
                              (1.9, 0.76), (2.0, 0.72), (2.3, 0.68), (4.0, 0.58), (5.5, 0.48), (7.5, 0.30),
                              (9.3, 0.10), (10.0, 0.0)],
                     lathe=[], fine_lathe=[], gold=[(0.025, 0.205), (0.230, 0.405), (0.90, 1.0, 1.0)],
                     copper=[(0.205, 0.230)], copper_k=0.28, edge_lines=[0.405, 0.90],
                     gold_step=0.006, photo_lum=HAMMERED_PHOTO_LUM, bell_line=False,
                 hardware='rod_sleeve',
                 draw_scale=10 / 12),
    # 602 flat ride, 20": no bell, a very low profile, dense radial hammering, a lathed edge band
    # set off by two rings.
    # Lathing measured from SmokeFlatRide.png (hole centre, rim 356.5 px = 10"): hammered all the
    # way in to the hole, with no bell or ring at the centre; the hammering ends at 8.55"; from
    # there to the rim a dark lathed band: a dark groove 8.58-8.75", a bright narrow ring
    # 8.77-8.93", dark lathing 8.97-9.52", a bright narrow ring 9.57-9.70", dark lathing to the rim.
    'smoke': dict(title='SMOKE FLAT RIDE', R=10.0, bell=0.16, hammer='radial', hammer_zone=(0.03, 0.855),
                  profile=[(0.0, 0.42), (1.0, 0.39), (3.0, 0.31), (6.0, 0.19), (8.8, 0.07), (9.4, 0.04), (10.0, 0.0)],
                  # (Kris 2026-10-28: most of the cymbal is the lighter gold, the dark bands at the edge.)
                  tint=[(0.0, 0.857)],
                  lathe=[], fine_lathe=[], gold=[(0.858, 1.0)], gold_lines=[0.885, 0.965],
                  zone_edges=False, gold_step=0.004, photo_lum=SMOKE_PHOTO_LUM, lum_smooth=1, bell_line=False),
    # 20" THIN FLAT RIDE (2026-12-04, approved from the project session's mockups,
    # Cymbal_UI_final_mockup.png; drawn with smoke from 2026-11-23 until then): smoke's profile, R and
    # centre zone; lathed in an even gold from the hole to the edge band and hand-hammered there in
    # small, nearly round dents (Cymbal2), the lathe lines following them; at the edge three dark
    # patina bands (copper, copper_k 0.6) with two narrow gold rings between them, a bright edge line
    # in each. A rod and sleeve on the bell (rod_and_sleeve) in place of the felt stack.
    # 2026-12-07: the hammering less deep, dent_depth 0.9 (1.8 until then), option B of the project
    # session's mockup STINE_dents_mockup.png, chosen by the owner; contrast and the dents themselves unchanged.
    'stine': dict(title='20" THIN FLAT RIDE', R=10.0, bell=0.16, hammer=None, hammer_zone=(0.03, 0.855),
                  profile=[(0.0, 0.42), (1.0, 0.39), (3.0, 0.31), (6.0, 0.19), (8.8, 0.07), (9.4, 0.04), (10.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.02, 0.858), (0.877, 0.893), (0.957, 0.970)], gold_step=0.022,
                  photo_lum=[0.0] * 4 + [100.0] * 196, lum_gamma=1.0, bell_line=False, zone_edges=False,
                  ring_step=3, dent_depth=0.9, dent_contrast=11.0, lines_follow_dents=True,
                  dent_zones=[(0.045, 0.85, 560, (0.016, 0.022), (0.85, 1.0), 1.0)],
                  copper=[(0.858, 0.877), (0.893, 0.957), (0.970, 1.0, 0.33)], copper_k=0.6,
                  edge_lines=[0.885, 0.9635],
                  hardware='rod_sleeve',
                 draw_scale=10 / 12),
    # 22" china: a small squat bell with steep sides, a straight bow sloping down, then the outer
    # flange (last ~2.5") turned up. Lathed all over, no hammering.
    # Lathing measured 2026-10-28 from Kris's new top-down photo (hole centre, horizontal radii,
    # rim 238 px = 11"): the bell is unlathed dark copper to 2.1"; a gold lathed ring 2.1-5.7"; a dark
    # hammered copper band 5.7-8.2"; the outer flange gold and lathed from 8.2" to the rim, with
    # hammer marks near the rim. The hammering is pressed into the mesh (Cymbal2, dent_zones).
    'swish': dict(title='SWISH', R=11.0, bell=0.19, hammer=None, hammer_zone=(0, 0),
                  # the bell's edge at 2.1", where the photo's copper dome ends (Kris 2026-10-28)
                  profile=[(0.0, 1.85), (0.6, 1.81), (1.2, 1.63), (1.6, 1.33), (1.9, 1.02), (2.1, 0.86), (2.3, 0.79), (4.5, 0.66),
                           (7.0, 0.42), (8.4, 0.24), (8.75, 0.22), (9.4, 0.30), (10.2, 0.50), (11.0, 0.78)],
                  lathe=[], fine_lathe=[], gold=[(0.19, 0.52), (0.745, 1.0)],
                  gold_step=0.014, photo_lum=SWISH_PHOTO_LUM, bell_line=False, dent_contrast=6.0, dent_depth=1.5,
                  ring_step=5, lines_follow_dents=True,
                  copper=[(0.0, 0.19), (0.52, 0.745)],      # the hammered copper patina: the bell and the band
                  # dents: (from, to, how many to try to place, size range a, b/a range, depth scale)
                  dent_zones=[(0.04, 0.185, 60, (0.017, 0.024), (0.6, 0.95), 1.0),     # the bell
                              (0.525, 0.74, 400, (0.019, 0.027), (0.55, 0.95), 1.0),   # the dark band
                              (0.83, 0.985, 160, (0.022, 0.034), (0.45, 0.8), 0.8)],  # near the rim
                 hardware='rod_sleeve',
                 draw_scale=11 / 12),
    # (Kris: smaller, shorter bell with its own deep lathing; larger hammer scales running in a
    # spiral around the surface.)
    # Lathing measured 2026-10-28 from Raven.png (rim centre), the bell's zones scaled onto the
    # wireframe's smaller bell: a dark ring at the hole; a smooth lathed ring; deep wavy lathe grooves;
    # a smooth lathed flange to the bell's edge; then the power-hammered bow, its dents pressed into the
    # mesh along a spiral (Cymbal2, dent_spiral), running along the radius and growing toward the edge,
    # in a regular pattern with only slight variation, as a power hammer leaves (Kris 2026-10-28);
    # at the rim a narrow bright lathed ring, a dark groove and a lathed band.
    'raven': dict(title='22" RAVEN MEDIUM-THIN RIDE', R=11.0, bell=0.22, hammer=None, hammer_zone=(0.235, 0.935),
                  # 22" since 2026-12-05: R 11 (was 10), the profile's radii x 1.1 (was 0.0, 0.5, 1.3, 1.85,
                  # 2.1, 2.3, 5.0, 7.0, 9.0, 10.0), its heights as they were; dents and lathing in R as before
                  profile=[(0.0, 1.22), (0.55, 1.20), (1.43, 1.06), (2.035, 0.86), (2.31, 0.76), (2.53, 0.73),
                           (5.5, 0.58), (7.7, 0.40), (9.9, 0.14), (11.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.039, 0.073), (0.170, 0.22), (0.945, 0.965), (0.975, 1.0)],
                  bell_grooves=(0.073, 0.166), gold_step=0.006, photo_lum=RAVEN_PHOTO_LUM, bell_line=False,
                  ring_step=4, dent_depth=1.2, dent_contrast=12.0,
                  # spiral of dents: zone, size k from 0.6 to 1.5 across it; per dent a = 0.032 k, b = 0.018 k,
                  # one every 0.05 k along the spiral (pitch 0.065 k a turn); randomness: position, size,
                  # rotation, b/a and an occasional skipped dent
                  dent_spiral=dict(zone=(0.24, 0.93), k=(0.6, 1.5), a=0.032, b=0.018, spacing=0.05, pitch=0.065,
                                   jitter_along=0.06, jitter_across=0.04, size=(0.95, 1.05), rot=0.05, skip=0.0,
                                   step_var=0.02, depth_var=0.05),
                 hardware='rod_sleeve',
                 draw_scale=11 / 12),
    # DARK CRASH 18" (named KONSTAN CRASH 18" until 2026-11-29; Kris 2026-10-28, from his reference
    # photo; REMOVED from the plugin with its preset on 2026-12-05, kept here as history): fully lathed, a small rounded
    # bell (edge 2.25"), a gently falling bow; hand-hammered all over the bow in shallow, random dents
    # (shallower than HAMMERED THIN RIDE's), larger and more numerous towards the edge; the lathe
    # lines run through the dents.
    'konstan': dict(title='KONSTAN CRASH 18"', R=9.0, bell=0.25, hammer=None, hammer_zone=(0.30, 0.97),
                  profile=[(0.0, 1.60), (0.5, 1.56), (1.1, 1.39), (1.6, 1.08), (2.0, 0.81), (2.3, 0.70),
                           (3.5, 0.58), (5.5, 0.38), (7.5, 0.16), (9.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.03, 1.0)], gold_step=0.028, photo_lum=KONSTAN_PHOTO_LUM,
                  bell_line=False, zone_edges=False, ring_step=5, dent_depth=1.5, dent_contrast=9.0, lum_gamma=0.35,
                  lines_follow_dents=True,
                  dent_zones=[(0.30, 0.70, 300, (0.016, 0.024), (0.5, 0.9), 0.8),
                              (0.70, 0.97, 260, (0.020, 0.032), (0.45, 0.85), 1.0)]),
    # EXTRA PAPER THIN RIDE 24" (Kris 2026-11-21, from his photos 2106_top_big, 2106_db_big,
    # 2106_profile_big and 2106_stamp_big): conical, a small defined bell (edge 2.4"), the bow a
    # nearly straight cone to the rim; lathed all over in an even gold; hand-hammered in sparse,
    # deep dents (a few on the bell, more towards the edge); the lathe lines run through them. At the
    # edge two dark patina bands with a thin bright lathed ring between them.
    # Profile from the side photo (rim to rim 960 px = 24"): bell top 2.55" above the rim, the bell's
    # edge at 2.4" and 1.83" high, then a near-straight cone to the rim.
    # Edge bands from the top-down photo: dark 0.945-0.975 R, a thin bright ring 0.975-0.982 R, dark
    # 0.982 R to the rim.
    'paperthin': dict(title='24" EXTRA PAPER-THIN RIDE', R=12.0, bell=0.20, hammer=None, hammer_zone=(0.04, 0.94),
                  profile=[(0.0, 2.60), (0.5, 2.50), (1.0, 2.31), (1.5, 2.11), (2.0, 1.94), (2.6, 1.79), (3.2, 1.70),
                           (4.8, 1.45), (6.6, 1.15), (8.4, 0.78), (10.2, 0.37), (11.4, 0.12), (12.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.02, 0.945), (0.975, 0.982)], gold_step=0.022,
                  photo_lum=[0.0] * 4 + [100.0] * 196, bell_line=False, zone_edges=False, ring_step=5,
                  dent_depth=2.6, dent_contrast=12.0, lum_gamma=1.0, lines_follow_dents=True,
                  copper=[(0.945, 0.975), (0.982, 1.0)], copper_k=0.6, edge_lines=[0.9785],
                  dent_zones=[(0.05, 0.18, 25, (0.014, 0.020), (0.55, 0.9), 0.8),      # a few on the bell
                              (0.22, 0.60, 120, (0.020, 0.030), (0.5, 0.85), 1.0),
                              (0.60, 0.93, 170, (0.024, 0.036), (0.45, 0.8), 1.0)],
                 hardware='rod_sleeve',
                 draw_scale=12 / 12),
    # 16" CRASH (Kris 2026-11-22, from his photos 950_top_big, 950_profile_big and 950_dc_big): a
    # medium bell (edge 2.0"), a gently falling bow; lathed all over in bright gold, a few faint shallow
    # hammer marks in the bow; a wide band of deep, bold lathe grooves from 5.8" to 7.3"; a smooth
    # lathed band from there to the rim. Profile from the side photo (rim to rim 625 px = 16"): bell
    # top 1.6" above the rim, the bell's edge at 2.0" and 0.88" high.
    # Drawn at its true size (Kris 2026-11-22): draw_scale 0.8 = 16/20 of the common on-screen radius;
    # since 2026-12-05 8 / 12, as every preset at R / 12 (true sizes).
    # The groove band dark bronze (copper, copper_k 0.5) with its grooves in the band's colour, the
    # bell, the inner bow and the outer band an even light gold (Kris 2026-11-22).
    'azcrash': dict(title='16" THIN CRASH', R=8.0, bell=0.25, hammer=None, hammer_zone=(0.28, 0.70), draw_scale=8 / 12,
                  profile=[(0.0, 1.60), (0.5, 1.56), (1.0, 1.42), (1.5, 1.14), (2.0, 0.88), (2.6, 0.78),
                           (4.0, 0.60), (5.5, 0.40), (7.0, 0.17), (8.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.02, 0.725), (0.915, 1.0)], gold_step=0.02,
                  bell_grooves=(0.725, 0.915),          # the wide band of deep lathe grooves (not on the bell here)
                  copper=[(0.725, 0.915)], copper_k=0.5, edge_lines=[],
                  photo_lum=[0.0] * 4 + [100.0] * 196, bell_line=False, zone_edges=False, ring_step=5,
                  dent_depth=0.7, dent_contrast=4.0, lum_gamma=1.0, lines_follow_dents=True,
                  dent_zones=[(0.28, 0.70, 90, (0.012, 0.018), (0.55, 0.9), 0.7)]),
    # CRASH 18" (2026-11-29, from the owner's photos 1678_hole_big, 1678_stamp_big and 1678_top_big; an
    # 18" crash): a darkened bell, hammered and unlathed (the hole's own small bright ring at
    # 0.081 R), a bright lathed ring at the bell's edge (0.285 R) with a dark groove outside it, then the
    # bow lathed all over in gold and hand-hammered all over, the lathe lines through the dents. Rings
    # measured from 1678_stamp_big with its rim ellipse made round (rim 18"): the hole 0.03 R, the bell
    # 0.088-0.278 R, the bright ring 0.278-0.292 R, the groove 0.292-0.302 R, the bow from 0.302 R.
    'crash18': dict(title='18" MEDIUM-THIN CRASH', R=9.0, bell=0.28, hammer=None, hammer_zone=(0.30, 0.97),
                  profile=[(0.0, 1.60), (0.5, 1.56), (1.2, 1.38), (1.8, 1.06), (2.3, 0.80), (2.55, 0.72),
                           (3.5, 0.60), (5.5, 0.38), (7.5, 0.16), (9.0, 0.0)],
                  lathe=[], fine_lathe=[], gold=[(0.302, 1.0)], gold_step=0.022,
                  copper=[(0.02, 0.278), (0.292, 0.302)], copper_k=0.35, edge_lines=[0.081, 0.285],
                  photo_lum=[0.0] * 4 + [100.0] * 196, bell_line=False, zone_edges=False, ring_step=5,
                  dent_depth=1.4, dent_contrast=8.0, lum_gamma=1.0, lines_follow_dents=True,
                  dent_zones=[(0.10, 0.27, 70, (0.014, 0.020), (0.55, 0.9), 0.9),     # the hammered bell
                              (0.31, 0.97, 420, (0.018, 0.030), (0.45, 0.85), 1.0)],  # the bow
                 draw_scale=9 / 12),
}

ROSE_DARK = np.array([58, 74, 112], np.float32)     # BGR: deep rose bronze
ROSE_LIGHT = np.array([150, 176, 222], np.float32)  # BGR: light rose gold (top, under the spotlight)
# A cymbal's rose_k (default 1.0; NOVA RIDE 0.62) scales both, wherever they are used (rose()).
LATHE = np.array([110, 160, 205], np.float32)       # BGR: lathed bright bronze
GOLD = np.array([140, 200, 236], np.float32)        # BGR: pale gold of a deep-lathed bell
COPPER = np.array([66, 110, 196], np.float32)       # BGR: hammered copper patina (SWISH)
HOT = np.array([215, 238, 255], np.float32)         # warm white for the lit pattern
ARC_T = np.linspace(0, 1, 6)


def rose(c):
    """The rose bronze's two ends for a cymbal's CYMBALS entry: ROSE_DARK and ROSE_LIGHT x rose_k."""
    k = c.get('rose_k', 1.0)
    return ROSE_DARK * k, ROSE_LIGHT * k

MODES = [(m, n, z) for m in range(0, 7) for n, z in enumerate(jn_zeros(m, 3))]
MOT = {'edge': (0.025, 1.3, 1.4, 0.15), 'bow': (0.006, 0.5, 2.0, 0.0), 'bell': (0.002, 0.3, 2.6, 0.0),
       'rim': (0.005, 0.6, 1.4, 0.03)}
# The rim strike's flex (set_hits): the edge preference's weights at RIM_FLEX_R, x RIM_FLEX.
RIM_FLEX_R, RIM_FLEX = 0.975, 0.3
# The flash colour (BGR), as the round flash's.
FLASH = np.array([230, 245, 255], np.float32)


def rim_flash(c, img, t):
    """A rim strike's flash (2026-12-05): no round flash; the outermost rim itself lights, at the cymbal's
    rest position as the round flash, in an arc of +-40 degrees around where it was struck: along r = 1.0
    (3 units wide) and r = 0.992 (2 units wide, at 0.45), each segment at exp(-(dtheta / 11 deg)^2 / 2) of the
    flash colour, drawn at 0.8 with its Gaussian blur (sigma 3) added at 1.6, the whole x (0.4 + 0.6 v)
    (1 - age / T)^2 for T = 0.25 + 0.25 v."""
    for (th, art, v, ang, w) in c.pre:
        age = t - th; T_ = 0.25 + 0.25 * v
        if art != 'rim' or not (0 <= age < T_):
            continue
        kk = (1 - age / T_) ** 2
        span = math.radians(40); sig = math.radians(11)
        q = np.linspace(ang - span, ang + span, 121)
        lay = np.zeros_like(img)
        for rr, wgt, thick in ((1.0, 1.0, 3), (0.992, 0.45, 2)):
            px, py, _ = c.project(rr * np.cos(q), rr * np.sin(q), c.height(np.full_like(q, rr)))
            for i in range(len(q) - 1):
                b = math.exp(-0.5 * ((0.5 * (q[i] + q[i + 1]) - ang) / sig) ** 2) * wgt
                cv2.line(lay, (int(px[i] * 4), int(py[i] * 4)), (int(px[i + 1] * 4), int(py[i + 1] * 4)),
                         tuple(float(x) for x in FLASH * b), thick, cv2.LINE_AA, shift=2)
        glow = cv2.GaussianBlur(lay, (0, 0), 3.0) * 1.6 + lay * 0.8
        img = img + glow * kk * (0.4 + 0.6 * v)
    return img


class Cymbal:
    def __init__(self, key, elev_deg=38, cx=787, cy=400, scale=345, camd=5.0):
        c = CYMBALS[key]; self.c = c; self.key = key
        R = c['R']
        pr = np.array([p[0] for p in c['profile']]) / R; pz = np.array([p[1] for p in c['profile']]) / R
        self._prof = PchipInterpolator(pr, pz)
        self.bell = c['bell']
        b = self.bell
        rings = [np.linspace(0.03, b, max(4, int(b / 0.04))), np.linspace(b + 0.035, 0.92, max(6, int((0.92 - b) / 0.035))),
                 [0.94, 0.96, 0.98, 1.0]]
        self.rings = np.concatenate(rings); self.NR = len(self.rings); self.NT = 80
        th = np.linspace(0, 2 * np.pi, self.NT, endpoint=False)
        self.RR, self.TT = np.meshgrid(self.rings, th, indexing='ij')
        self.X0, self.Y0, self.Z0 = self.RR * np.cos(self.TT), self.RR * np.sin(self.TT), self.height(self.RR)
        ds = c.get('draw_scale', 1.0); scale = scale * ds; camd = camd / ds   # as Cymbal2 (true sizes, 2026-12-05)
        self.ELEV = math.radians(elev_deg); self.CX, self.CY, self.SCALE, self.CAMD = cx, cy, scale, camd
        self.bell_ring = int(np.argmin(np.abs(self.rings - b)))
        self.pos_r = {'bell': 0.6 * b, 'bow': (b + 0.95) / 2, 'edge': 0.97}
        self._build_texture()

    def height(self, r):
        return self._prof(np.clip(np.asarray(r, float), 0, 1))

    def in_lathe(self, r):
        return any(a <= r <= b for a, b in self.c['lathe'])

    def lum(self, r):
        if not hasattr(self, '_lum'):
            import json
            p = self.c.get('photo_lum')
            self._lum = (np.array(json.load(open(p))) if isinstance(p, str) else np.array(p, float)) if p else None
            if self._lum is not None:
                n = self.c.get('lum_smooth', 9)
                self._lum = np.convolve(np.pad(self._lum, n // 2, mode='edge'), np.ones(n) / n, mode='valid')
                self._lum = self._lum / np.percentile(self._lum[5:80], 98)
        if self._lum is None:
            return 1.0
        return float(np.clip(self._lum[min(int(r / 0.005), len(self._lum) - 1)] ** self.c.get('lum_gamma', 1.0), 0.3, 1.15))

    def gold_k(self, r):
        # a gold zone's optional third value dims it (HAMMERED's rim band: 0.6)
        for z in self.c.get('gold', []):
            if z[0] <= r <= z[1]:
                return z[2] if len(z) > 2 else 1.0
        return 1.0

    def in_gold(self, r):
        # gold colour: lathed gold zones, and 'tint' zones (gold metal without lathe lines)
        return any(z[0] <= r <= z[1] for z in self.c.get('gold', []) + self.c.get('tint', []))

    def _build_texture(self):
        rng = np.random.default_rng(11)
        self.tex = []    # list of (kind, polar point arrays (r, th))
        h = self.c['hammer']; z0, z1 = self.c['hammer_zone']
        if h == 'scale':
            r = z0
            while r < z1 - 0.01:
                step = 0.05 / r; t0 = rng.uniform(0, step)
                while t0 < 2 * np.pi:
                    t = t0 + step * 0.82 * ARC_T
                    self.tex.append(('h', r + rng.uniform(-0.004, 0.004) + 0.014 * np.sin(np.pi * ARC_T), t))
                    t0 += step * rng.uniform(0.92, 1.08)
                r += 0.03
        elif h == 'dimple':
            # irregular dents, placed at random, growing larger towards the edge
            area = np.pi * (z1 ** 2 - z0 ** 2); n = int(area / 0.011)
            u = np.linspace(0, 2 * np.pi, 13)
            for _ in range(n):
                r = math.sqrt(rng.uniform(z0 ** 2, z1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                grow = (r - z0) / (z1 - z0)
                a = rng.uniform(0.012, 0.026) * (0.8 + 1.6 * grow); bb = a * rng.uniform(0.35, 0.9); rot = rng.uniform(0, np.pi)
                wob = 1 + 0.25 * np.sin(2 * u + rng.uniform(0, 6.3)) * rng.uniform(0.3, 1) + 0.15 * np.sin(3 * u + rng.uniform(0, 6.3))
                wob[-1] = wob[0]
                dx = wob * (a * np.cos(u) * math.cos(rot) - bb * np.sin(u) * math.sin(rot))
                dy = wob * (a * np.cos(u) * math.sin(rot) + bb * np.sin(u) * math.cos(rot))
                x = r * math.cos(t) + dx; y = r * math.sin(t) + dy
                self.tex.append(('h', np.hypot(x, y), np.arctan2(y, x)))
        elif h == 'spiral':
            # large scale-shaped marks laid along an Archimedean spiral (pitch 0.055 R)
            pitch, width = 0.065, 0.105
            th = 0.0; r = z0
            while r < z1:
                step = width / r
                t = th + step * 0.85 * ARC_T
                rr = z0 + pitch * t / (2 * np.pi) + 0.032 * np.sin(np.pi * ARC_T) + rng.uniform(-0.005, 0.005)
                self.tex.append(('h', rr, t))
                th += step * rng.uniform(0.95, 1.05); r = z0 + pitch * th / (2 * np.pi)
        elif h == 'radial':
            area = np.pi * (z1 ** 2 - z0 ** 2); n = int(area / 0.0025)
            for _ in range(n):
                r = math.sqrt(rng.uniform(max(z0, 0.05) ** 2, z1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                L = rng.uniform(0.015, 0.035)
                self.tex.append(('h', np.array([r - L / 2, r + L / 2]), np.array([t, t + rng.uniform(-0.01, 0.01)])))
        # fine lathe lines: thin full rings, every 0.012 R
        if 'bell_grooves' in self.c:
            # deep lathe grooves on the bell: irregular spacing, bold, in a paler gold
            a, b = self.c['bell_grooves']; r = a
            while r < b:
                t = np.linspace(0, 2 * np.pi, 97)
                self.tex.append(('g', np.full_like(t, r), t, rng.uniform(0.55, 1.0)))
                r += rng.uniform(0.011, 0.026)
        edges = sorted(({r for z in self.c.get('gold', []) for r in z[:2] if 0.02 < r < 0.999} if self.c.get('zone_edges', True) else set())
                       | set(self.c.get('gold_lines', [])))
        for r in edges:
            if True:
                    t = np.linspace(0, 2 * np.pi, 97)
                    self.tex.append(('e', np.full_like(t, r), t))
        for a, b in self.c['fine_lathe']:
            for r in np.arange(a, b, 0.012):
                t = np.linspace(0, 2 * np.pi, 97)
                self.tex.append(('l', np.full_like(t, r), t))
        for z in self.c.get('gold', []):
            for r in np.arange(z[0], z[1], self.c.get('gold_step', 0.012)):
                t = np.linspace(0, 2 * np.pi, 97)
                self.tex.append(('l', np.full_like(t, r), t))

    def project(self, X, Y, Z):
        yv = Y * math.sin(self.ELEV) - Z * math.cos(self.ELEV)
        zv = Y * math.cos(self.ELEV) + Z * math.sin(self.ELEV)
        persp = self.CAMD / (self.CAMD - zv)
        return self.CX + self.SCALE * X * persp, self.CY + self.SCALE * yv * persp, zv

    # ------------------------------------------------------------ motion
    def set_hits(self, hits, seed=3):
        rng = np.random.default_rng(seed); ang = math.radians(45)
        self.hits = hits
        self.pre = []
        for (t, art, v) in hits:
            a = ang + math.radians(rng.uniform(-12, 12)); r = RIM_FLEX_R if art == 'rim' else self.pos_r[art]
            w = []
            for (m, n, z) in MODES:
                amp = abs(jv(m, z * r)) / max(np.abs(jv(m, z * np.linspace(0, 1, 50))).max(), 1e-6)
                pref = {'bell': 1.0 / (1 + m), 'bow': 1.0 / (1 + abs(m - 2)), 'edge': (1 + m) / 7.0}['edge' if art == 'rim' else art]
                w.append(amp * pref * math.exp(-(m + 1.5 * n) / (2.0 + 6.0 * v)))
            w = np.array(w); w = w / w.max()
            self.pre.append((t, art, v, a, w * RIM_FLEX if art == 'rim' else w))

    def modal(self, t):
        disp = np.zeros_like(self.RR)
        for (th, art, v, ang, w) in self.pre:
            age = t - th
            if age < 0:
                continue
            for k, (m, n, z) in enumerate(MODES):
                if w[k] < 0.05:
                    continue
                tau = 0.25 + 1.2 / (1 + m + 2 * n) * (1.6 if art == 'edge' else 1.0)
                a = v * w[k] * math.exp(-age / tau) * (1 - math.exp(-age / 0.03))
                if a < 1e-3:
                    continue
                s = jv(m, z * self.RR) * np.cos(m * (self.TT - ang)); s /= max(np.abs(s).max(), 1e-6)
                disp += a * s * math.cos(2 * math.pi * (2.0 + 0.8 * (m + n)) * age)
        return disp

    def wobble(self, t):
        T = np.zeros(2); spin = 0.0
        for (th, art, v, ang, w) in self.pre:
            age = t - th
            if age < 0:
                continue
            A, tau, f, sp = MOT[art]
            ramp = (1 - math.exp(-age / 0.02)) * math.exp(-age / tau)
            u = np.array([math.cos(ang), math.sin(ang)]); p = np.array([-u[1], u[0]])
            d = math.cos(2 * math.pi * f * age) * u + 0.85 * math.sin(2 * math.pi * f * age) * p
            T += A * v * ramp * d; spin += sp * v * ramp * math.cos(2 * math.pi * f * age)
        return T, spin

    # ------------------------------------------------------------ drawing
    def draw(self, img, t=0.0, animate=True):
        """Draws the cymbal (and the hit flashes) onto img (float32 BGR, full size)."""
        RR, TT, NR, NT = self.RR, self.TT, self.NR, self.NT
        if animate and getattr(self, 'pre', None):
            disp = self.modal(t); T, spin = self.wobble(t)
        else:
            disp = np.zeros_like(RR); T, spin = np.zeros(2), 0.0
        k = np.linalg.norm(T); cs, sn = math.cos(math.radians(spin)), math.sin(math.radians(spin))
        X = self.X0 * cs - self.Y0 * sn; Y = self.X0 * sn + self.Y0 * cs
        stiff = np.clip((RR - (self.bell - 0.1)) / 0.15, 0.12, 1.0)
        Z = self.Z0 + 0.010 * disp * stiff
        if k > 1e-6:
            Z = Z - 2.2 * (X * T[0] + Y * T[1])
        sx, sy, sz = self.project(X, Y, Z)
        ad = np.abs(disp) * stiff; mx = ad.max()
        lvl = min(1.0, mx / 0.35) ** 0.5 if mx > 1e-4 else 0.0
        g = (ad / max(mx, 1e-6)) ** 1.8 * lvl
        layer = np.zeros_like(img)
        ytop, ybot = sy.min(), sy.max()
        dzr = np.gradient(Z, self.rings, axis=0); dzt = np.gradient(Z, axis=1) / (2 * np.pi / NT) / np.maximum(RR, 1e-3)
        nx_ = -(dzr * np.cos(TT) - dzt * np.sin(TT)); ny_ = -(dzr * np.sin(TT) + dzt * np.cos(TT))
        nn = np.sqrt(nx_ ** 2 + ny_ ** 2 + 1); LGT = np.array([0.0, -0.55, 0.83])
        shade = np.clip((ny_ * LGT[1] + LGT[2]) / nn, 0, 1)
        rose_dark, rose_light = rose(self.c)

        def colour(rr, sh, yy, gg=0.0):
            ytl = 1 - (yy - ytop) / max(ybot - ytop, 1)
            light = np.clip(((sh - 0.86) / 0.14) * 0.8 + 0.2 * ytl, 0, 1)
            c = rose_dark + (rose_light - rose_dark) * (0.25 + 0.75 * light) ** 1.4
            if any(z[0] <= rr <= z[1] for z in self.c.get('tint', [])):
                c = c * 0.15 + GOLD * (0.62 + 0.38 * light) * self.lum(rr)      # lighter gold metal
            elif self.in_gold(rr):
                c = c * 0.25 + GOLD * (0.42 + 0.48 * light) * self.lum(rr) * self.gold_k(rr)
            elif self.in_lathe(rr):
                c = c * 0.55 + LATHE * (0.30 + 0.35 * light)
            return c + (HOT - c) * gg

        def col(i0, j0, i1, j1):
            c = colour(0.5 * (RR[i0, j0] + RR[i1, j1]), 0.5 * (shade[i0, j0] + shade[i1, j1]),
                       0.5 * (sy[i0, j0] + sy[i1, j1]), 0.5 * (g[i0, j0] + g[i1, j1]))
            return tuple(float(x) for x in c)

        for i in range(NR):
            thick = 2 if (i == NR - 1 or (i == self.bell_ring and self.c.get('bell_line', True))) else 1
            for j in range(NT):
                j2 = (j + 1) % NT
                cv2.line(layer, (int(sx[i, j] * 4), int(sy[i, j] * 4)), (int(sx[i, j2] * 4), int(sy[i, j2] * 4)),
                         col(i, j, i, j2), thick, cv2.LINE_AA, shift=2)
        for j in range(0, NT, 2):
            for i in range(NR - 1):
                cv2.line(layer, (int(sx[i, j] * 4), int(sy[i, j] * 4)), (int(sx[i + 1, j] * 4), int(sy[i + 1, j] * 4)),
                         col(i, j, i + 1, j), 1, cv2.LINE_AA, shift=2)
        # texture (fixed to the surface: follows spin and tilt; not the modal flex)
        tex_layer = np.zeros_like(img)
        for item in self.tex:
            kind, r, th = item[:3]
            x = r * np.cos(th); y = r * np.sin(th)
            X2, Y2 = x * cs - y * sn, x * sn + y * cs
            Z2 = self.height(r) + 0.0015
            if k > 1e-6:
                Z2 = Z2 - 2.2 * (X2 * T[0] + Y2 * T[1])
            px, py, pz = self.project(X2, Y2, Z2)
            if kind == 'g':
                ytl = 1 - (py - ytop) / max(ybot - ytop, 1)
                for q in range(0, len(px) - 2, 2):
                    c = GOLD * (0.30 + 0.32 * ytl[q]) * item[3]
                    cv2.line(tex_layer, (int(px[q] * 4), int(py[q] * 4)), (int(px[q + 2] * 4), int(py[q + 2] * 4)),
                             tuple(float(v) for v in c), 2, cv2.LINE_AA, shift=2)
            elif kind == 'e':
                ytl = 1 - (py - ytop) / max(ybot - ytop, 1)
                for q in range(0, len(px) - 2, 2):
                    c = GOLD * (0.55 + 0.40 * ytl[q]) * self.gold_k(float(r[q]))
                    cv2.line(tex_layer, (int(px[q] * 4), int(py[q] * 4)), (int(px[q + 2] * 4), int(py[q + 2] * 4)),
                             tuple(float(v) for v in c), 2, cv2.LINE_AA, shift=2)
            elif kind == 'l':
                # lathe lines: per-segment brightness from the screen height (lighter at the top)
                ytl = 1 - (py - ytop) / max(ybot - ytop, 1)
                for q in range(0, len(px) - 1, 2):
                    c = colour(float(r[q]), 0.9, float(py[q])) * ((0.50 + 0.35 * ytl[q]) * self.lum(float(r[q])) if self.in_gold(float(r[q])) else (0.30 + 0.25 * ytl[q]))
                    cv2.line(tex_layer, (int(px[q] * 4), int(py[q] * 4)), (int(px[q + 2 if q + 2 < len(px) else q + 1] * 4), int(py[q + 2 if q + 2 < len(px) else q + 1] * 4)),
                             tuple(float(v) for v in c), 1, cv2.LINE_AA, shift=2)
            else:
                c = colour(float(np.mean(r)), 0.9, float(py.mean())) * (1.0 if self.c['hammer'] == 'spiral' else 0.8)
                pts = np.stack([px * 4, py * 4], 1).astype(np.int32)
                cv2.polylines(tex_layer, [pts], False, tuple(float(v) for v in c), 1, cv2.LINE_AA, shift=2)
        layer = np.maximum(layer, tex_layer)
        bloom = cv2.GaussianBlur(layer, (0, 0), 3.0)
        img = np.maximum(img, layer) + 0.5 * bloom * (layer.max(axis=2, keepdims=True) > 150)
        if animate and getattr(self, 'pre', None):
            for (th, art, v, ang, w) in self.pre:
                age = t - th; T_ = 0.25 + 0.25 * v
                if 0 <= age < T_ and art != 'rim':   # a rim strike: rim_flash, below
                    r = self.pos_r[art]
                    hx, hy, hz = self.project(np.array(r * math.cos(ang)), np.array(r * math.sin(ang)), self.height(np.array(r)))
                    kk = (1 - age / T_) ** 2; rad = int((10 + 22 * v) * (1 - 0.3 * age / T_))
                    spot = np.zeros_like(img); cv2.circle(spot, (int(hx), int(hy)), rad, (230, 245, 255), -1, cv2.LINE_AA)
                    img = img + cv2.GaussianBlur(spot, (0, 0), rad * 0.6) * kk * (0.4 + 0.6 * v)
            img = rim_flash(self, img, t)
        return img

    def profile_strip(self, w=1100, h=230):
        img = np.full((h, w, 3), 15, np.uint8); R = self.c['R']
        half = (w - 100) / 2 / 11.0      # pixels per inch, same scale for every cymbal (22" fits)
        cx = w // 2
        r = np.linspace(-1, 1, 900); z = self.height(np.abs(r)) * R
        pts = np.stack([cx + r * R * half, h - 50 - z * half], 1).astype(np.int32)
        cv2.polylines(img, [pts], False, (140, 170, 215), 2, cv2.LINE_AA)
        for xin in range(-(int(R) // 2) * 2, int(R) + 1, 2):
            x = int(cx + xin * half); cv2.line(img, (x, h - 35), (x, h - 28), (90, 90, 90), 1)
            cv2.putText(img, f'{abs(xin)}"', (x - 12, h - 12), cv2.FONT_HERSHEY_SIMPLEX, 0.45, (120, 120, 120), 1, cv2.LINE_AA)
        cv2.putText(img, f'{self.c["title"]}  ({2 * R:.0f}" across; height to the same scale)', (20, 26),
                    cv2.FONT_HERSHEY_SIMPLEX, 0.55, (170, 170, 170), 1, cv2.LINE_AA)
        return img


# =====================================================================================
# Cymbal2: the hammering pressed into the surface as dents (HAMMERED THIN RIDE). The mesh is
# sampled finely (197 radial x 480 around) so the rings and spokes bend through each dent; the
# lighting picks out the dent walls. The defaults are the approved values.
# =====================================================================================
DENTED = {'hammered', 'swish', 'raven', 'konstan', 'paperthin', 'azcrash', 'crash18', 'stine'}



class Cymbal2:
    def __init__(self, key, elev_deg=38, cx=787, cy=400, scale=345, camd=5.0, dent_depth=2.4,
                 ring_step=4, nt=480, spoke_every=12, dent_size=2.0, lip=0.0, dent_light=0.0, dent_contrast=5.0, small_dents=110, simplify=0.25):
        c = CYMBALS[key]; self.c = c; self.key = key
        R = c['R']
        pr = np.array([p[0] for p in c['profile']]) / R; pz = np.array([p[1] for p in c['profile']]) / R
        self._prof = PchipInterpolator(pr, pz)
        self.bell = b = c['bell']
        # fine polar grid: 0.005 R radially, 480 samples around
        self.rf = np.linspace(0.02, 1.0, 197); self.NTf = nt
        self.tf = np.linspace(0, 2 * np.pi, nt, endpoint=False)
        self.RR, self.TT = np.meshgrid(self.rf, self.tf, indexing='ij')
        self.XX, self.YY = self.RR * np.cos(self.TT), self.RR * np.sin(self.TT)
        self.dent_depth = dent_depth; self.dent_size = dent_size; self.lip = lip
        dent_contrast = c.get('dent_contrast', dent_contrast)
        self.dent_depth = c.get('dent_depth', self.dent_depth); self.dent_light = dent_light; self.dent_contrast = dent_contrast; self.small_dents = small_dents; self.simplify = simplify
        self.dents = self._make_dents()
        self.DZ = self._dz(self.XX, self.YY)
        self.DK = self._dk(self.XX, self.YY)   # dark dents (18" THIN DARK CRASH); 0 on other shapes
        self.Z0 = self.height(self.RR) + self.DZ
        # rings drawn: every ring_step-th radial sample, plus the bell edge and the rim
        ring_step = c.get('ring_step', ring_step)
        idx = set(range(0, len(self.rf), ring_step)) | {len(self.rf) - 1}
        self.bell_ring = int(np.argmin(np.abs(self.rf - b))); idx.add(self.bell_ring)
        self.ring_idx = sorted(idx)
        self.spoke_idx = list(range(0, nt, spoke_every))
        # draw_scale (R / 12 since 2026-12-05, every preset at its true size; 16" CRASH 0.8 before): the
        # on-screen radius as a share of the common one (scale); the camera distance, in cymbal radii,
        # scaled by its inverse, so the cymbal is drawn smaller in the same place, seen from the same
        # camera (default 1)
        ds = c.get('draw_scale', 1.0); scale = scale * ds; camd = camd / ds
        self.ELEV = math.radians(elev_deg); self.CX, self.CY, self.SCALE, self.CAMD = cx, cy, scale, camd
        self.pos_r = {'bell': 0.6 * b, 'bow': (b + 0.95) / 2, 'edge': 0.97}
        self.lathe_mask = np.zeros_like(self.RR, bool)
        for a, bb in c['lathe']:
            self.lathe_mask |= (self.RR >= a) & (self.RR <= bb)
        self.gold_mask = np.zeros_like(self.RR, bool)
        for z in c.get('gold', []):
            self.gold_mask |= (self.RR >= z[0]) & (self.RR <= z[1])
        self.lumR = np.array([self.lum(r) * self.gold_k(r) for r in self.rf])[:, None] * np.ones((1, nt))
        self.copper_mask = np.zeros_like(self.RR, bool)
        for z in c.get('copper', []):
            self.copper_mask |= (self.RR >= z[0]) & (self.RR <= z[1])
        self._lines()
        # modal shapes: radial parts precomputed on the fine grid
        self.Jr = [jv(m, z * self.rf) for (m, n, z) in MODES]
        self.Jn = [max(np.abs(jv(m, z * np.linspace(0, 1, 50))).max(), 1e-6) for (m, n, z) in MODES]
        self._simplify_lines()

    # ------------------------------------------------------------ fewer segments (2026-10-28)
    def _simplify_lines(self):
        """Once per preset: along each drawn ring and spoke keep only the samples needed to follow
        the dents (Douglas-Peucker, tolerance `simplify` design units, on the rest position in
        design units plus 4 x the dent-light factor f, so a brightness step of 0.06 also counts).
        A ring keeps at least every 6th sample (80 around) and a spoke every 5th, so the flex
        stays smooth. simplify=None keeps every sample."""
        nr, nt = len(self.rf), self.NTf
        LGT = np.array([0.0, -0.55, 0.83])
        def shade_of(Zs):
            dzr = np.gradient(Zs, self.rf, axis=0)
            dzt = np.gradient(Zs, axis=1) / (2 * np.pi / nt) / np.maximum(self.RR, 1e-3)
            ny_ = -(dzr * np.sin(self.TT) + dzt * np.cos(self.TT))
            return np.clip((ny_ * LGT[1] + LGT[2]) / np.sqrt(dzr ** 2 + dzt ** 2 + 1), 0, 1)
        f = np.clip(1 + self.dent_contrast * (shade_of(self.Z0) - shade_of(self.Z0 - self.DZ)), 0.25, 1.9) * (1 - self.DK)
        self.f_rest = f
        U = self.SCALE
        if not self.simplify:
            self.ring_keep = {i: np.arange(nt) for i in self.ring_idx}
            self.spoke_keep = {j: np.arange(nr) for j in self.spoke_idx}
        def keep(P, floor):
            k = np.zeros(len(P), bool); k[0] = k[-1] = True; k[::floor] = True; st = [(0, len(P) - 1)]
            while st:
                a, b = st.pop()
                if b <= a + 1:
                    continue
                t = np.linspace(0, 1, b - a + 1)[1:-1, None]
                d = np.abs(P[a + 1:b] - (P[a] + (P[b] - P[a]) * t)).max(1); m = int(np.argmax(d))
                if d[m] > self.simplify:
                    i = a + 1 + m; k[i] = True; st += [(a, i), (i, b)]
            return np.nonzero(k)[0]
        self.ring_keep, self.spoke_keep = {}, {}
        for i in self.ring_idx:
            P = np.stack([self.XX[i] * U, self.YY[i] * U, self.Z0[i] * U, 4 * f[i]], 1)
            k = keep(np.vstack([P, P[:1]]), 6); self.ring_keep[i] = k[k < nt]   # closed: the last joins the first
        for j in self.spoke_idx:
            P = np.stack([self.XX[:, j] * U, self.YY[:, j] * U, self.Z0[:, j] * U, 4 * f[:, j]], 1)
            self.spoke_keep[j] = keep(P, 5)
        if self.simplify:
            self.segments = sum(len(v) for v in self.ring_keep.values()) + sum(len(v) - 1 for v in self.spoke_keep.values())
        # surface lines (lathe rings, edge lines, bell grooves) follow the dents: sampled on the
        # mesh's 480 angles at the nearest mesh radius, with the dent height and dent light,
        # simplified like the rings (80 points at least)
        self.tex_fit = []
        for (kind, r, inten) in self.tex:
            ir = int(np.argmin(np.abs(self.rf - r)))
            dz = self.DZ[ir]; fr = f[ir]
            if not self.c.get('lines_follow_dents', False):
                ks = np.arange(0, nt, 10); self.tex_fit.append((kind, r, inten, ks, np.zeros(len(ks)), np.ones(len(ks)))); continue
            if self.simplify and np.abs(dz).max() > 1e-6:
                P = np.stack([r * np.cos(self.tf) * U, r * np.sin(self.tf) * U, dz * U, 4 * fr], 1)
                ks = keep(np.vstack([P, P[:1]]), 6); ks = ks[ks < nt]
            else:
                ks = np.arange(0, nt, 6)
            self.tex_fit.append((kind, r, inten, ks, dz[ks], fr[ks]))
        self.segments_lines = sum(len(t[3]) for t in self.tex_fit)

    def lum(self, r):
        if not hasattr(self, '_lum'):
            import json
            p = self.c.get('photo_lum')
            self._lum = (np.array(json.load(open(p))) if isinstance(p, str) else np.array(p, float)) if p else None
            if self._lum is not None:
                self._lum = np.convolve(np.pad(self._lum, 4, mode='edge'), np.ones(9) / 9, mode='valid')
                self._lum = self._lum / np.percentile(self._lum[5:80], 98)
        if self._lum is None:
            return 1.0
        return float(np.clip(self._lum[min(int(r / 0.005), len(self._lum) - 1)] ** self.c.get('lum_gamma', 1.0), 0.3, 1.15))

    def gold_k(self, r):
        for z in self.c.get('gold', []):
            if z[0] <= r <= z[1]:
                return z[2] if len(z) > 2 else 1.0
        return 1.0

    def height(self, r):
        return self._prof(np.clip(np.asarray(r, float), 0, 1))

    # ------------------------------------------------------------ hammering as dents
    def _make_dents(self):
        """(x, y, a (along), b (across), rot, depth) in units of R. Each dent's darkness (0 .. 1, 0 but in a
        dark zone) goes to self.dent_dark, one value per dent (2026-12-15, 18" THIN DARK CRASH)."""
        rng = np.random.default_rng(11)
        c = self.c; h = c['hammer']; z0, z1 = c['hammer_zone']; D = []
        # zones_with_spiral (18" THIN DARK CRASH): the dent zones are placed as well as the spiral, after it;
        # without it a spiral replaces them. Only such a shape draws a darkness number for each zone dent, so
        # every other shape draws the numbers it did before and its dents stay where they were.
        with_spiral = c.get('zones_with_spiral', False); self.dent_dark = []
        if 'dent_spiral' in c:
            # power-hammer dents along a spiral (RAVEN): each runs along the radius (its a axis) and
            # they grow toward the edge, with some randomness
            sp = c['dent_spiral']; q0, q1 = sp['zone']; k0, k1 = sp['k']
            th, r = 0.0, q0
            while r < q1:
                k = k0 + (k1 - k0) * (r - q0) / (q1 - q0)
                step = sp['spacing'] * k / max(r, 0.05)
                if rng.uniform() >= sp['skip']:
                    tm = th + rng.uniform(-1, 1) * sp['jitter_along'] * step
                    rm = r + rng.uniform(-1, 1) * sp['jitter_across'] * sp['pitch'] * k
                    g = rng.uniform(*sp['size'])
                    a = sp['a'] * k * g; bb = sp['b'] * k * g
                    dv = sp.get('depth_var', 0.2)
                    D.append((rm * math.cos(tm), rm * math.sin(tm), a, bb, tm + rng.uniform(-1, 1) * sp['rot'],
                              0.0042 * (a / 0.03) ** 0.7 * rng.uniform(1 - dv, 1 + dv)))
                sv = sp.get('step_var', 0.1)
                th += step * rng.uniform(1 - sv, 1 + sv); r += sp['pitch'] * k * step / (2 * np.pi)
            self.dent_dark = [0.0] * len(D)
            if not with_spiral:
                return D
        if 'dent_zones' in c:
            # packed zones of dents (SWISH): random places, no overlap, as many as fit up to n; a zone's
            # optional seventh value, dark (0 .. 1, 18" THIN DARK CRASH), draws its dents dark, as crust left
            # in them, and lets them sit in other dents
            for zone in c['dent_zones']:
                (q0, q1, n, (amin, amax), (bmin, bmax), dk), dark = zone[:6], (zone[6] if len(zone) > 6 else 0.0)
                placed, tries = 0, 0
                while placed < n and tries < 40 * n:
                    tries += 1
                    r = math.sqrt(rng.uniform(q0 ** 2, q1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                    a = rng.uniform(amin, amax); bb = a * rng.uniform(bmin, bmax)
                    x, y = r * math.cos(t), r * math.sin(t)
                    if dark <= 0 and any(math.hypot(x - d[0], y - d[1]) < 0.85 * (a + d[2]) for d in D):
                        continue
                    D.append((x, y, a, bb, t + rng.uniform(-0.6, 0.6), 0.0042 * (a / 0.03) ** 0.7 * rng.uniform(0.7, 1.1) * dk))
                    self.dent_dark.append(dark * rng.uniform(0.75, 1.0) if with_spiral else 0.0)
                    placed += 1
            return D
        if h == 'dimple':
            area = np.pi * (z1 ** 2 - z0 ** 2); n = int(area / 0.011 / self.dent_size ** 1.5)
            for _ in range(n):
                r = math.sqrt(rng.uniform(z0 ** 2, z1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                grow = (r - z0) / (z1 - z0)
                a = rng.uniform(0.012, 0.026) * (0.8 + 1.6 * grow) * self.dent_size; bb = a * rng.uniform(0.45, 0.9)
                D.append((r * math.cos(t), r * math.sin(t), a, bb, rng.uniform(0, np.pi), 0.0042 * (a / 0.03) ** 0.7 * rng.uniform(0.6, 1.2)))
            # smaller dents in the gaps between the large ones (no overlap)
            tries = 0; added = 0
            while added < self.small_dents and tries < 20000:
                tries += 1
                r = math.sqrt(rng.uniform(z0 ** 2, z1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                grow = (r - z0) / (z1 - z0)
                a = rng.uniform(0.018, 0.028) * (0.85 + 0.5 * grow); bb = a * rng.uniform(0.5, 0.9)
                x, y = r * math.cos(t), r * math.sin(t)
                if any(math.hypot(x - d[0], y - d[1]) < 0.9 * (a + d[2]) for d in D):
                    continue
                D.append((x, y, a, bb, rng.uniform(0, np.pi), 0.0042 * (a / 0.03) ** 0.7 * rng.uniform(0.6, 1.1))); added += 1
        elif h in ('scale', 'spiral'):
            if h == 'scale':
                r = z0
                while r < z1 - 0.01:
                    step = 0.05 / r; t0 = rng.uniform(0, step)
                    while t0 < 2 * np.pi:
                        tm = t0 + step * 0.41; rr = r + rng.uniform(-0.004, 0.004)
                        D.append((rr * math.cos(tm), rr * math.sin(tm), 0.022, 0.011, tm + np.pi / 2, 0.0032))
                        t0 += step * rng.uniform(0.92, 1.08)
                    r += 0.03
            else:
                pitch, width = 0.065, 0.105; th = 0.0; r = z0
                while r < z1:
                    step = width / r; tm = th + step * 0.42
                    rr = z0 + pitch * tm / (2 * np.pi) + rng.uniform(-0.005, 0.005)
                    D.append((rr * math.cos(tm), rr * math.sin(tm), 0.042, 0.022, tm + np.pi / 2, 0.0045))
                    th += step * rng.uniform(0.95, 1.05); r = z0 + pitch * th / (2 * np.pi)
        elif h == 'radial':
            area = np.pi * (z1 ** 2 - z0 ** 2); n = int(area / 0.0025)
            for _ in range(n):
                r = math.sqrt(rng.uniform(max(z0, 0.05) ** 2, z1 ** 2)); t = rng.uniform(0, 2 * np.pi)
                L = rng.uniform(0.015, 0.035)
                D.append((r * math.cos(t), r * math.sin(t), L / 2, 0.006, t, 0.0016))
        return D

    def _dz(self, X, Y):
        dz = np.zeros_like(X)
        for (x, y, a, b, rot, d) in self.dents:
            dx = X - x; dy = Y - y
            near = (np.abs(dx) < 3 * a) & (np.abs(dy) < 3 * a)
            if not near.any():
                continue
            u = dx[near] * math.cos(rot) + dy[near] * math.sin(rot)
            v = -dx[near] * math.sin(rot) + dy[near] * math.cos(rot)
            q = (u / a) ** 2 + (v / b) ** 2
            # a dish with a slight raised lip where the metal is pushed out
            dz[near] += d * self.dent_depth * (-np.exp(-1.6 * q) + self.lip * np.exp(-((np.sqrt(q) - 1.15) ** 2) / 0.08))
        return dz

    def _dk(self, X, Y):
        """The dark dents' darkness on the grid (18" THIN DARK CRASH, 2026-12-15): the crust left in a dent,
        darkest at its centre, with a firm edge: dk = max(dk, dark x clip(1.6 (1 - q), 0, 1)), within 3 a of
        its centre in x and y as _dz. The dent light f is multiplied by (1 - dk). 0 everywhere on other shapes."""
        dk = np.zeros_like(X)
        for (x, y, a, b, rot, d), dark in zip(self.dents, getattr(self, 'dent_dark', [])):
            if dark <= 0:
                continue
            dx = X - x; dy = Y - y
            near = (np.abs(dx) < 3 * a) & (np.abs(dy) < 3 * a)
            if not near.any():
                continue
            u = dx[near] * math.cos(rot) + dy[near] * math.sin(rot)
            v = -dx[near] * math.sin(rot) + dy[near] * math.cos(rot)
            q = (u / a) ** 2 + (v / b) ** 2
            dk[near] = np.maximum(dk[near], dark * np.clip(1.6 * (1 - q), 0, 1))
        return dk

    def _lines(self):
        """Lathe lines and bell grooves: thin surface rings (no dents in lathed zones)."""
        rng = np.random.default_rng(5); self.tex = []
        if 'bell_grooves' in self.c:
            a, b = self.c['bell_grooves']; r = a
            while r < b:
                self.tex.append(('g', r, rng.uniform(0.55, 1.0))); r += rng.uniform(0.011, 0.026)
        for a, b in self.c['fine_lathe']:
            for r in np.arange(a, b, 0.012):
                self.tex.append(('l', r, 1.0))
        for z in self.c.get('gold', []):
            for r in np.arange(z[0], z[1], self.c.get('gold_step', 0.012)):
                self.tex.append(('G', r, self.lum(r) * self.gold_k(r)))
        # edge_lines (EXTRA PAPER THIN): the bright zone-edge rings to draw, in place of every gold zone's edges
        edges = self.c['edge_lines'] if 'edge_lines' in self.c else sorted({r for z in self.c.get('gold', []) for r in z[:2] if 0.03 < r < 0.999} | set(self.c.get('gold_lines', [])))
        for r in edges:
            self.tex.append(('E', r, self.gold_k(r)))

    def project(self, X, Y, Z):
        yv = Y * math.sin(self.ELEV) - Z * math.cos(self.ELEV)
        zv = Y * math.cos(self.ELEV) + Z * math.sin(self.ELEV)
        persp = self.CAMD / (self.CAMD - zv)
        return self.CX + self.SCALE * X * persp, self.CY + self.SCALE * yv * persp, zv

    # ------------------------------------------------------------ motion
    def set_hits(self, hits, seed=3):
        rng = np.random.default_rng(seed); ang = math.radians(45); self.pre = []
        for (t, art, v) in hits:
            a = ang + math.radians(rng.uniform(-12, 12)); r = RIM_FLEX_R if art == 'rim' else self.pos_r[art]; w = []
            for k, (m, n, z) in enumerate(MODES):
                amp = abs(jv(m, z * r)) / self.Jn[k] if hasattr(self, 'Jn') else 0
                pref = {'bell': 1.0 / (1 + m), 'bow': 1.0 / (1 + abs(m - 2)), 'edge': (1 + m) / 7.0}['edge' if art == 'rim' else art]
                w.append(amp * pref * math.exp(-(m + 1.5 * n) / (2.0 + 6.0 * v)))
            w = np.array(w); w = w / w.max()
            self.pre.append((t, art, v, a, w * RIM_FLEX if art == 'rim' else w))

    def modal(self, t):
        disp = np.zeros_like(self.RR)
        for (th, art, v, ang, w) in self.pre:
            age = t - th
            if age < 0:
                continue
            for k, (m, n, z) in enumerate(MODES):
                if w[k] < 0.05:
                    continue
                tau = 0.25 + 1.2 / (1 + m + 2 * n) * (1.6 if art == 'edge' else 1.0)
                a = v * w[k] * math.exp(-age / tau) * (1 - math.exp(-age / 0.03))
                if a < 1e-3:
                    continue
                s = np.outer(self.Jr[k], np.cos(m * (self.tf - ang)))
                s /= max(np.abs(s).max(), 1e-6)
                disp += a * s * math.cos(2 * math.pi * (2.0 + 0.8 * (m + n)) * age)
        return disp

    def wobble(self, t):
        T = np.zeros(2); spin = 0.0
        for (th, art, v, ang, w) in self.pre:
            age = t - th
            if age < 0:
                continue
            A, tau, f, sp = MOT[art]
            ramp = (1 - math.exp(-age / 0.02)) * math.exp(-age / tau)
            u = np.array([math.cos(ang), math.sin(ang)]); p = np.array([-u[1], u[0]])
            d = math.cos(2 * math.pi * f * age) * u + 0.85 * math.sin(2 * math.pi * f * age) * p
            T += A * v * ramp * d; spin += sp * v * ramp * math.cos(2 * math.pi * f * age)
        return T, spin

    # ------------------------------------------------------------ drawing
    def draw(self, img, t=0.0, animate=True):
        RR, TT = self.RR, self.TT
        live = animate and getattr(self, 'pre', None)
        disp = self.modal(t) if live else np.zeros_like(RR)
        T, spin = self.wobble(t) if live else (np.zeros(2), 0.0)
        k = np.linalg.norm(T); cs, sn = math.cos(math.radians(spin)), math.sin(math.radians(spin))
        X = self.XX * cs - self.YY * sn; Y = self.XX * sn + self.YY * cs
        stiff = np.clip((RR - (self.bell - 0.1)) / 0.15, 0.12, 1.0)
        Z = self.Z0 + 0.010 * disp * stiff
        if k > 1e-6:
            Z = Z - 2.2 * (X * T[0] + Y * T[1])
        sx, sy, sz = self.project(X, Y, Z)
        ad = np.abs(disp) * stiff; mx = ad.max()
        lvl = min(1.0, mx / 0.35) ** 0.5 if mx > 1e-4 else 0.0
        g = (ad / max(mx, 1e-6)) ** 1.8 * lvl
        ytop, ybot = sy.min(), sy.max()
        # surface normal from the full height field (profile + dents + flex), in the cymbal's frame
        LGT = np.array([0.0, -0.55, 0.83])
        def shade_of(Zs):
            dzr = np.gradient(Zs, self.rf, axis=0)
            dzt = np.gradient(Zs, axis=1) / (2 * np.pi / self.NTf) / np.maximum(RR, 1e-3)
            ny_ = -(dzr * np.sin(TT) + dzt * np.cos(TT))
            return np.clip((ny_ * LGT[1] + LGT[2]) / np.sqrt(dzr ** 2 + dzt ** 2 + 1), 0, 1)
        shade_s = shade_of(Z - self.DZ)                 # the smooth surface: the overall lighting
        dshade = shade_of(Z) - shade_s                  # what the dents add: lit and shadowed walls
        ytl = 1 - (sy - ytop) / max(ybot - ytop, 1)
        light = np.clip(((shade_s - 0.86) / 0.14) * 0.8 + 0.2 * ytl + self.dent_light * dshade, 0, 1)
        rose_dark, rose_light = rose(self.c)
        C = rose_dark + (rose_light - rose_dark) * ((0.25 + 0.75 * light) ** 1.4)[..., None]
        Cl = C * 0.55 + LATHE * (0.30 + 0.35 * light)[..., None]
        C = np.where(self.lathe_mask[..., None], Cl, C)
        Cg = C * 0.25 + GOLD * ((0.42 + 0.48 * light) * self.lumR)[..., None]
        C = np.where(self.gold_mask[..., None], Cg, C)
        # copper_k (EXTRA PAPER THIN 0.6): a darker patina than SWISH's copper
        # a copper zone (a, b, k) takes k in place of copper_k (20" THIN FLAT RIDE's rim, 2026-12-05)
        kk = np.full(self.RR.shape, self.c.get('copper_k', 1.0))
        for z in self.c.get('copper', []):
            if len(z) > 2: kk = np.where((self.RR >= z[0]) & (self.RR <= z[1]), z[2], kk)
        # copper_colour (PRIMAL STACK's pieces, 2026-12-12): the shape's own copper colour in place of COPPER
        Cc = np.minimum(self.c.get('copper_colour', COPPER) * kk[..., None] * (0.95 + 0.55 * light)[..., None], 255)
        C = np.where(self.copper_mask[..., None], Cc, C)
        # dent walls: shadowed sides fade, lit sides brighten toward the highlight
        f = (np.clip(1 + self.dent_contrast * dshade, 0.25, 1.9) * (1 - self.DK))[..., None]   # dark dents: x (1 - dk)
        C = np.where(f > 1, C + (rose_light * 1.15 - C) * np.clip(f - 1, 0, 1), C * f)
        C = C + (HOT - C) * g[..., None]
        P = np.stack([sx * 4, sy * 4], -1).astype(np.int32)
        layer = np.zeros_like(img)
        NT = self.NTf
        for i in self.ring_idx:
            thick = 2 if (i == len(self.rf) - 1 or (i == self.bell_ring and self.c.get('bell_line', True))) else 1
            ks = self.ring_keep[i]; Pi = P[i]
            for q in range(len(ks)):
                j, j2 = ks[q], ks[(q + 1) % len(ks)]
                col = 0.5 * (C[i, j] + C[i, j2])
                cv2.line(layer, tuple(Pi[j]), tuple(Pi[j2]), tuple(float(x) for x in col), thick, cv2.LINE_AA, shift=2)
        for j in self.spoke_idx:
            ks = self.spoke_keep[j]; Pj = P[:, j]
            for q in range(len(ks) - 1):
                i, i2 = ks[q], ks[q + 1]
                col = 0.5 * (C[i, j] + C[i2, j])
                cv2.line(layer, tuple(Pj[i]), tuple(Pj[i2]), tuple(float(x) for x in col), 1, cv2.LINE_AA, shift=2)
        # lathe lines and bell grooves (follow the tilt, spin and profile)
        for (kind, r, inten, ks, dzl, frl) in self.tex_fit:
            tq = np.append(self.tf[ks], self.tf[ks[0]] + 2 * np.pi); dzl = np.append(dzl, dzl[0]); frl = np.append(frl, frl[0])
            x = r * np.cos(tq); y = r * np.sin(tq)
            X2, Y2 = x * cs - y * sn, x * sn + y * cs
            Z2 = self.height(r) + 0.0015 + dzl
            if k > 1e-6:
                Z2 = Z2 - 2.2 * (X2 * T[0] + Y2 * T[1])
            px, py, pz = self.project(X2, Y2, Z2)
            yt = 1 - (py - ytop) / max(ybot - ytop, 1)
            for q in range(0, len(px) - 1):
                fq = 0.5 * (frl[q] + frl[q + 1]) if kind != 'E' else 1.0   # zone edges stay whole
                zk = [z for z in self.c.get('copper', []) if z[0] <= r <= z[1]]
                if kind == 'g' and zk:
                    # grooves in a copper (dark) zone take the zone's colour (16" CRASH)
                    k = zk[-1][2] if len(zk[-1]) > 2 else self.c.get('copper_k', 1.0)
                    c = self.c.get('copper_colour', COPPER) * k * (0.45 + 0.35 * yt[q]) * inten; th = 2
                elif kind == 'g':
                    c = GOLD * (0.30 + 0.32 * yt[q]) * inten; th = 2
                elif kind == 'G':
                    c = GOLD * (0.50 + 0.35 * yt[q]) * inten; th = 1
                elif kind == 'E':
                    c = GOLD * (0.55 + 0.40 * yt[q]) * inten; th = 2
                else:
                    lt = np.clip(0.2 * yt[q], 0, 1); base_c = rose_dark + (rose_light - rose_dark) * (0.25 + 0.75 * lt) ** 1.4
                    c = (base_c * 0.55 + LATHE * (0.30 + 0.35 * lt)) * (0.30 + 0.25 * yt[q]); th = 1
                c = c + (HOT * 0.95 - c) * min(fq - 1, 1) if fq > 1 else c * fq     # the dent walls, as the mesh
                cv2.line(layer, (int(px[q] * 4), int(py[q] * 4)), (int(px[q + 1] * 4), int(py[q + 1] * 4)),
                         tuple(float(v) for v in c), th, cv2.LINE_AA, shift=2)
        bloom = cv2.GaussianBlur(layer, (0, 0), 3.0)
        img = np.maximum(img, layer) + 0.5 * bloom * (layer.max(axis=2, keepdims=True) > 150)
        if live:
            for (th, art, v, ang, w) in self.pre:
                age = t - th; T_ = 0.25 + 0.25 * v
                if 0 <= age < T_ and art != 'rim':   # a rim strike: rim_flash, below
                    r = self.pos_r[art]
                    hx, hy, hz = self.project(np.array(r * math.cos(ang)), np.array(r * math.sin(ang)), self.height(np.array(r)))
                    kk = (1 - age / T_) ** 2; rad = int((10 + 22 * v) * (1 - 0.3 * age / T_))
                    spot = np.zeros_like(img); cv2.circle(spot, (int(hx), int(hy)), rad, (230, 245, 255), -1, cv2.LINE_AA)
                    img = img + cv2.GaussianBlur(spot, (0, 0), rad * 0.6) * kk * (0.4 + 0.6 * v)
            img = rim_flash(self, img, t)
        return img


# =====================================================================================
# HI-HAT (2026-11-20, approved by Kris from mockups): 14" hats. The top cymbal over the bottom
# cymbal (bell down), the rod and the clutch on the top cymbal; the top cymbal, clutch and rod rise
# with the pedal's opening (up to a 0.7" gap). The pedal is a separate side-profile wireframe in the
# editor's left column (not joined to the cymbals). Clutch, rod and pedal in grey and silver.
# Top cymbal from Kris's photo (Hi_hat_top): partly lathed, heavily hammered. Bottom (Hi_Hat_bottom):
# lathed all over with the hammering showing through, an unlathed band at the rim.
# Hits (approved by Kris, 2026-11-21; hihat_draw draws the hats at rest): the hits' wobble (wobble():
# the tilt T and the spin) is scaled by 0.15 + 0.85 x openness, the pedal's smoothed openness at each
# frame (15 % closed, all of it fully open), so closing the pedal on a swinging top cymbal calms it.
# Only the top cymbal swings: the top cymbal, clutch and rod tilt and spin together; the bottom
# cymbal stays still. The modal flex and the hit flashes are as on the other cymbals.
# =====================================================================================

R_IN = 7.0     # 14" hats
PROFILE = [(0.0, 1.10), (0.5, 1.07), (1.2, 0.95), (1.9, 0.72), (2.4, 0.52), (2.6, 0.47), (3.0, 0.44),
           (4.5, 0.30), (6.0, 0.12), (7.0, 0.0)]
CYMBALS['hh_top'] = dict(
    title='14" HI HATS TOP', R=R_IN, bell=0.37, hammer=None, hammer_zone=(0, 0), profile=PROFILE,
    # measured from Kris's top photo (rim 457 px): a lathed disc around the hole to 0.15 R, a lathed
    # ring at the bell's edge 0.355-0.385 R, a narrow lathed ring 0.80-0.82 R and a wider one
    # 0.85-0.93 R, an unlathed dark band to the rim; heavy hammering on the bell and the bow
    lathe=[], fine_lathe=[], gold=[(0.03, 0.15), (0.355, 0.385), (0.80, 0.82), (0.85, 0.93)],
    gold_step=0.012, bell_line=False, ring_step=5, dent_depth=2.6, dent_contrast=9.0,
    lines_follow_dents=True,
    dent_zones=[(0.16, 0.35, 90, (0.022, 0.030), (0.6, 0.95), 1.0),
                (0.40, 0.79, 420, (0.028, 0.042), (0.55, 0.95), 1.1)])
CYMBALS['hh_bottom'] = dict(
    title='14" HI HATS BOTTOM', R=R_IN, bell=0.37, hammer=None, hammer_zone=(0, 0), profile=PROFILE,
    # lathed all over with the hammering showing through, an unlathed band at the rim (0.93-1.0 R)
    lathe=[], fine_lathe=[], gold=[(0.03, 0.93)], gold_step=0.03, bell_line=False, zone_edges=False,
    ring_step=5, dent_depth=1.2, dent_contrast=6.0, lines_follow_dents=True,
    dent_zones=[(0.10, 0.92, 500, (0.022, 0.034), (0.5, 0.9), 0.8)])
for k in ('hh_top', 'hh_bottom'):
    DENTED.add(k)

STEEL = np.array([168, 170, 174], np.float32)      # BGR: the rod and clutch, silver grey
STEEL_D = np.array([128, 130, 136], np.float32)


def _hh_make(key, cx, cy, scale, z_off, invert):
    c = Cymbal2(key, cx=cx, cy=cy, scale=scale)
    orig = c.height
    s = -1.0 if invert else 1.0
    c.Z0 = s * c.Z0 + z_off
    c.DZ = s * c.DZ
    c.height = (lambda r, o=orig, s=s, z=z_off: s * o(r) + z)
    c.tex_fit = [(k, r, i, ks, s * dz, fr) for (k, r, i, ks, dz, fr) in c.tex_fit]
    return c


_HH_CACHE = {}


def hihat_cymbals(cx, cy, scale):
    key = (cx, cy, scale)
    if key not in _HH_CACHE:
        bot = _hh_make('hh_bottom', cx, cy, scale, 0.0, True)
        top0 = Cymbal2('hh_top', cx=cx, cy=cy, scale=scale)
        _HH_CACHE[key] = (bot, top0)
    return _HH_CACHE[key]


def hh_draw_cyl(img, proj, x, y, z0, z1, r, col, n=48, rings=(), th=2):
    """A vertical cylinder (axis at x, y) from z0 to z1 of radius r, as a wireframe: the two end
    circles, any extra rings, and the side silhouette lines."""
    t = np.linspace(0, 2 * np.pi, n + 1)
    def ring(z, c, th=1):
        px, py, _ = proj(x + r * np.cos(t), y + r * np.sin(t), np.full_like(t, z))
        pts = np.stack([px * 4, py * 4], 1).astype(np.int32)
        cv2.polylines(img, [pts], False, tuple(float(v) for v in c), th, cv2.LINE_AA, shift=2)
    ring(z0, col * 0.8, th); ring(z1, col, th)
    for z in rings:
        ring(z, col * 0.6)
    for sx in (-1, 1):
        a, b, _ = proj(np.array([x + sx * r]), np.array([y]), np.array([z0]))
        c2, d, _ = proj(np.array([x + sx * r]), np.array([y]), np.array([z1]))
        cv2.line(img, (int(a[0] * 4), int(b[0] * 4)), (int(c2[0] * 4), int(d[0] * 4)),
                 tuple(float(v) for v in col), th, cv2.LINE_AA, shift=2)


HIHAT_SCALE = 345 * 7 / 12                         # 14" at R / 12 of the common scale (2026-12-05; 270 before)


def hihat_draw(openness=0.0, cx=787, cy=430, scale=HIHAT_SCALE, max_gap_in=0.7):
    """The hi-hat at an opening (0 closed .. 1 fully open, from the pedal CC), as a BGR float image."""
    img = np.zeros((1024, 1536, 3), np.float32)
    bot, _ = hihat_cymbals(cx, cy, scale)
    gap = openness * max_gap_in / R_IN
    top = _hh_make('hh_top', cx, cy, scale, gap, False)
    # the bottom cymbal, hidden wherever the top cymbal is in front of it (the cymbals are opaque):
    # only the band between the two rims shows, at the front, when the hats open
    bl = bot.draw(np.zeros_like(img), 0, animate=False)
    sx, sy, _ = top.project(top.XX, top.YY, top.Z0)
    hull = cv2.convexHull(np.stack([sx.ravel(), sy.ravel()], 1).astype(np.float32) * 4).astype(np.int32)
    mask = np.zeros(img.shape[:2], np.uint8); cv2.fillPoly(mask, [hull], 255, cv2.LINE_AA, shift=2)
    mask = cv2.GaussianBlur(mask.astype(np.float32) / 255, (0, 0), 1.0)[..., None]
    img = bl * (1 - mask)
    proj = top.project
    h0 = top.height(0.0) - gap                     # the top cymbal's bell top, closed
    zb = h0 + gap
    lay = np.zeros_like(img)
    rod_r = 0.014
    # the rod, above the top cymbal (below it, it is hidden by the cymbals), rising with the top
    hh_draw_cyl(lay, proj, 0, 0, zb + 0.36, zb + 0.66, rod_r, STEEL_D * 0.55, th=1)
    # the clutch on the top cymbal: the upper felt, the clutch body with its locking screw, the nut
    hh_draw_cyl(lay, proj, 0, 0, zb + 0.005, zb + 0.065, 0.075, STEEL_D * 0.9)           # upper felt
    hh_draw_cyl(lay, proj, 0, 0, zb + 0.07, zb + 0.30, 0.058, STEEL, rings=(zb + 0.12, zb + 0.25))  # body
    hh_draw_cyl(lay, proj, 0, 0, zb + 0.30, zb + 0.36, 0.045, STEEL)                     # top nut
    t = np.linspace(0, 2 * np.pi, 25)
    for xx in (0.058, 0.13):
        px, py, _ = proj(np.full_like(t, xx), 0.018 * np.cos(t), zb + 0.2 + 0.018 * np.sin(t))
        cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False,
                      tuple(float(v) for v in STEEL), 1, cv2.LINE_AA, shift=2)
    for s_ in (-1, 1):
        a, b, _ = proj(np.array([0.058, 0.13]), np.array([0.0, 0.0]), np.array([zb + 0.2 + s_ * 0.018] * 2))
        cv2.line(lay, (int(a[0] * 4), int(b[0] * 4)), (int(a[1] * 4), int(b[1] * 4)),
                 tuple(float(v) for v in STEEL), 1, cv2.LINE_AA, shift=2)
    img = top.draw(img, 0, animate=False)
    # the clutch and rod hide the cymbal lines behind them: their silhouettes are cleared first
    sil = np.zeros(img.shape[:2], np.uint8)
    def sil_cyl(z0, z1, r):
        t2 = np.linspace(0, 2 * np.pi, 49)
        pa = np.stack(proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, z0))[:2], 1)
        pb = np.stack(proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, z1))[:2], 1)
        hull = cv2.convexHull(np.vstack([pa, pb]).astype(np.float32) * 4).astype(np.int32)
        cv2.fillPoly(sil, [hull], 255, cv2.LINE_AA, shift=2)
    sil_cyl(zb + 0.005, zb + 0.065, 0.075); sil_cyl(zb + 0.07, zb + 0.30, 0.058); sil_cyl(zb + 0.30, zb + 0.36, 0.045); sil_cyl(zb + 0.36, zb + 0.66, 0.014)
    img = img * (1 - sil[..., None] / 255.0 * 0.92)
    img = np.maximum(img, lay)
    return img


# =====================================================================================
# PRIMAL STACK (2026-12-12, approved by the owner from the project session's mockups STACK_drawing_mockup.png,
# STACK_20in_B_page.png and STACK_hits_mockup.mp4, made with stack_mock.py and stack_motion.py): on one
# stand, from the bottom up, a 20" china, a pair of 13" hats closed on it (the bottom hat bell down onto
# the china, the top hat bell up, their rims together) and a 9" bell upside down on the hats, its centre
# resting on the top hat's bell; felts of 0.12" between the pieces; the felt, washer and wing nut on the
# bell (bell_hardware, as on the crashes) hold it all. Raw, unlathed and hand-hammered: no gold, no lathe
# lines, no photo shading (the flat table); each piece's copper zones in colour B (copper_colour,
# STACK_COPPER), a greyer, darker raw bronze than SWISH's COPPER, which every other preset keeps. Every piece
# at its true size (draw_scale R / 12), seen from the hi-hat's camera (787, 430; scale 345). Each piece hides
# what is behind it, drawn in order: the china, the bottom hat, the top hat, the bell.
# =====================================================================================

STACK_COPPER = np.array([88, 104, 128], np.float32)   # BGR: colour B, the stack's raw bronze (its pieces only)
STACK_GAP = 0.12                                       # the felt between two pieces, inches


def _stack_china(R):
    """The china: 22" SWISH's profile scaled to R (radii and heights x R / 11). The bell and bow darkest,
    the turned-up flange a lighter raw bronze."""
    k = R / 11.0
    prof = [(r * k, z * k) for r, z in [(0.0, 1.85), (0.6, 1.81), (1.2, 1.63), (1.6, 1.33), (1.9, 1.02), (2.1, 0.86), (2.3, 0.79),
                                      (4.5, 0.66), (7.0, 0.42), (8.4, 0.24), (8.75, 0.22), (9.4, 0.30), (10.2, 0.50), (11.0, 0.78)]]
    return dict(title=f'{2*R:.0f}" CHINA', R=R, bell=0.19, hammer=None, hammer_zone=(0, 0), profile=prof,
                lathe=[], fine_lathe=[], gold=[], gold_step=0.02, photo_lum=[0.0] * 4 + [100.0] * 196, bell_line=False,
                zone_edges=False, ring_step=5, dent_depth=1.6, dent_contrast=8.0, lum_gamma=1.0, lines_follow_dents=True,
                copper=[(0.0, 0.19, 0.30), (0.19, 0.78, 0.33), (0.78, 1.0, 0.55)], copper_k=0.35,
                edge_lines=[0.19, 0.78, 0.985],
                dent_zones=[(0.04, 0.18, 50, (0.016, 0.024), (0.6, 0.95), 1.0),
                            (0.21, 0.77, 520, (0.018, 0.028), (0.5, 0.9), 1.0),
                            (0.80, 0.98, 160, (0.020, 0.030), (0.45, 0.8), 0.7)],
                draw_scale=R / 12, copper_colour=STACK_COPPER)


STACK_HAT_R = 6.5                                      # 13" hats: the hi-hat's PROFILE x 6.5 / 7
STACK_HAT_PROFILE = [(r * STACK_HAT_R / 7.0, z * STACK_HAT_R / 7.0) for r, z in PROFILE]


def _stack_hat(top):
    """A 13" hat: the bell copper darker on the top hat than on the bottom one, the bow the same."""
    return dict(title='13" HATS ' + ('TOP' if top else 'BOTTOM'), R=STACK_HAT_R, bell=0.37, hammer=None, hammer_zone=(0, 0),
                profile=STACK_HAT_PROFILE, lathe=[], fine_lathe=[], gold=[], gold_step=0.03, photo_lum=[0.0] * 4 + [100.0] * 196,
                bell_line=False, zone_edges=False, ring_step=5, dent_depth=2.4, dent_contrast=10.0, lum_gamma=1.0, lines_follow_dents=True,
                copper=[(0.0, 0.37, 0.50 if top else 0.40), (0.37, 1.0, 0.38)], copper_k=0.38, edge_lines=[0.37, 0.985],
                dent_zones=[(0.06, 0.35, 70, (0.024, 0.034), (0.6, 0.95), 1.0),
                            (0.40, 0.95, 330, (0.030, 0.046), (0.55, 0.95), 1.1)],
                draw_scale=STACK_HAT_R / 12, copper_colour=STACK_COPPER)


STACK_BELL_R = 4.5                                     # the 9" bell: a deep bowl to about 2.5" out, then a nearly flat flange
STACK_BELL_PROFILE = [(0.0, 1.45), (0.5, 1.42), (1.0, 1.30), (1.5, 1.05), (1.9, 0.72), (2.2, 0.42), (2.45, 0.20), (2.65, 0.11),
                      (3.5, 0.05), (4.5, 0.0)]
CYMBALS['st_china'] = _stack_china(10.0)
CYMBALS['st_hh_bot'] = _stack_hat(False)
CYMBALS['st_hh_top'] = _stack_hat(True)
CYMBALS['st_bell'] = dict(
    title='9" BELL', R=STACK_BELL_R, bell=0.57, hammer=None, hammer_zone=(0, 0), profile=STACK_BELL_PROFILE,
    lathe=[], fine_lathe=[], gold=[], gold_step=0.03, photo_lum=[0.0] * 4 + [100.0] * 196, bell_line=False, zone_edges=False,
    ring_step=4, dent_depth=1.8, dent_contrast=9.0, lum_gamma=1.0, lines_follow_dents=True,
    # the bowl dark and hammered, the flange a lighter raw bronze
    copper=[(0.0, 0.57, 0.28), (0.57, 1.0, 0.62)], copper_k=0.4, edge_lines=[0.57, 0.985],
    dent_zones=[(0.08, 0.55, 110, (0.030, 0.042), (0.6, 0.95), 1.0)],
    draw_scale=STACK_BELL_R / 12, copper_colour=STACK_COPPER)
for k in ('st_china', 'st_hh_bot', 'st_hh_top', 'st_bell'):
    DENTED.add(k)

# The stack's heights (inches, the china's rim at 0): each piece raised so that it rests on the one under it
# across a felt. The bottom hat's rim at z_hb (bell down, its bell top a felt above the china's), the top
# hat's rim on it (closed), the bell's rim at z_bl (bell down, its centre a felt above the top hat's bell).
STACK_Z_HATS = STACK_HAT_PROFILE[0][1] + STACK_GAP + _stack_china(10.0)['profile'][0][1]
STACK_Z_BELL = STACK_Z_HATS + STACK_HAT_PROFILE[0][1] + STACK_GAP + STACK_BELL_PROFILE[0][1]

# The hit display (stack_motion.py). Each row lands on its piece ('china'; 'hats', the top hat; 'bell'), its
# TIP at the bow ('bow') and its EDGE at the edge ('edge'), at STACK_POS, a fraction of that piece's R: the
# china's bow is mostly under the hats, so its tip lands on the bow left showing; the bell's tip on its
# flange. The bottom hat is never struck: no flash, no flex. The angle is chosen as on every preset.
STACK_POS = {'china': {'bow': 0.76, 'edge': 0.97}, 'hats': {'bow': 0.70, 'edge': 0.97}, 'bell': {'bow': 0.78, 'edge': 0.97}}
STACK_ROWS = {'CHINA TIP': ('china', 'bow'), 'CHINA EDGE': ('china', 'edge'), 'HATS TIP': ('hats', 'bow'),
              'HATS EDGE': ('hats', 'edge'), 'CHIME TIP': ('bell', 'bow'), 'CHIME EDGE': ('bell', 'edge')}
# One wobble for the whole stack (the wing nut clamps it): every piece and the hardware tilt and spin
# together, from every hit, per row (tilt A, settle tau s, sway f Hz, spin degrees) x v, in MOT's sway shape
# with its 20 ms ramp; most on CHINA EDGE, but less than other presets' edges (a crash's edge is MOT['edge'],
# (0.025, 1.3, 1.4, 0.15)).
STACK_MOT = {('china', 'edge'): (0.010, 0.9, 1.4, 0.05), ('china', 'bow'): (0.003, 0.4, 2.0, 0.0),
             ('hats', 'edge'): (0.004, 0.5, 1.8, 0.02), ('hats', 'bow'): (0.0015, 0.3, 2.2, 0.0),
             ('bell', 'edge'): (0.002, 0.4, 2.0, 0.0), ('bell', 'bow'): (0.001, 0.3, 2.4, 0.0)}


def stack_wobble(hits, t):
    """The stack's wobble at t from all its hits (t_hit, piece, art, v, angle): the tilt T and the spin, as
    Cymbal2.wobble with STACK_MOT for MOT."""
    T = np.zeros(2); spin = 0.0
    for (th, piece, art, v, a) in hits:
        age = t - th
        if age < 0:
            continue
        A, tau, f, sp = STACK_MOT[(piece, art)]
        ramp = (1 - math.exp(-age / 0.02)) * math.exp(-age / tau)
        u = np.array([math.cos(a), math.sin(a)]); p = np.array([-u[1], u[0]])
        d = math.cos(2 * math.pi * f * age) * u + 0.85 * math.sin(2 * math.pi * f * age) * p
        T += A * v * ramp * d; spin += sp * v * ramp * math.cos(2 * math.pi * f * age)
    return T, spin


_STACK_CACHE = {}


def stack_cymbals(cx=787, cy=430, scale=345):
    """The stack's four pieces, from the bottom up: 'china', 'hb' (the bottom hat), 'hats' (the top hat) and
    'bell', each raised by its height (_hh_make's z_off, in its own R) and the hats' bottom and the bell bell
    down."""
    key = (cx, cy, scale)
    if key not in _STACK_CACHE:
        _STACK_CACHE[key] = {'china': Cymbal2('st_china', cx=cx, cy=cy, scale=scale),
                             'hb': _hh_make('st_hh_bot', cx, cy, scale, STACK_Z_HATS / STACK_HAT_R, True),
                             'hats': _hh_make('st_hh_top', cx, cy, scale, STACK_Z_HATS / STACK_HAT_R, False),
                             'bell': _hh_make('st_bell', cx, cy, scale, STACK_Z_BELL / STACK_BELL_R, True)}
        for k in ('china', 'hats', 'bell'):
            _STACK_CACHE[key][k].pos_r = STACK_POS[k]
    return _STACK_CACHE[key]


def stack_draw(hits=(), t=0.0, cx=787, cy=430, scale=345):
    """PRIMAL STACK at time t (seconds) with its hits, each (t_hit, row, v) with row a key of STACK_ROWS (none:
    at rest), as a BGR float image. Each hit flexes and flashes its own piece, at STACK_POS, and every hit
    wobbles the whole stack (stack_wobble); a hit's angle (45 degrees +- 12, seeded as set_hits) is the same
    for its flash, its flex and its wobble. Each piece hides what is behind it: the convex hull of its points
    at rest (blurred with a sigma of 1), as hihat_draw. The felt, washer and wing nut on the bell, at rest
    (bell_hardware, as on every preset here)."""
    P = stack_cymbals(cx, cy, scale)
    rng = np.random.default_rng(3)
    struck = [(th, *STACK_ROWS[row], v, math.radians(45 + rng.uniform(-12, 12))) for (th, row, v) in hits]
    for name, c in P.items():
        own = [h for h in struck if h[1] == name]          # the bottom hat ('hb') has none
        c.set_hits([(th, art, v) for (th, _, art, v, _) in own])
        c.pre = [(th, art, v, h[4], w) for (th, art, v, _, w), h in zip(c.pre, own)]
        if struck:                                         # moving with the stack: a hit of v 0 long past
            c.pre.append((-100.0, 'bow', 0.0, 0.0, np.zeros(len(MODES))))
        c.wobble = (lambda tt, h=struck: stack_wobble(h, tt))
    img = np.zeros((1024, 1536, 3), np.float32)
    for k in ('china', 'hb', 'hats', 'bell'):
        c = P[k]
        if k != 'china':
            sx, sy, _ = c.project(c.XX, c.YY, c.Z0)
            hull = cv2.convexHull(np.stack([sx.ravel(), sy.ravel()], 1).astype(np.float32) * 4).astype(np.int32)
            m = np.zeros(img.shape[:2], np.uint8); cv2.fillPoly(m, [hull], 255, cv2.LINE_AA, shift=2)
            img = img * (1 - cv2.GaussianBlur(m.astype(np.float32) / 255, (0, 0), 1.0)[..., None])
        img = c.draw(img, t, animate=bool(struck))
    return bell_hardware(P['bell'], img)


# =====================================================================================
# CHIME STACKS (2026-12-13, approved by the owner from the project session's mockups CHIME_STACKS_mockup.png,
# option A: true size, as every preset; made with chime_stack_mock.py's chime() and drawing()): 9" 6" CHIME
# STACK and 10" 7" CHIME STACK, two chimes on one stand: the larger bell up ('cs_9', 'cs_10'), the smaller
# upside down on it ('cs_6', 'cs_7'), bell to bell, its centre a felt (STACK_GAP) above the larger one's. Every
# chime is PRIMAL STACK's 9" chime ('st_bell') with its profile's radii and heights x d / 9, at its true size
# (draw_scale R / 12), in colour B, seen from PRIMAL STACK's camera; the smaller chime's bowl a touch lighter
# (its underside, 0.34 for 0.28). The felt, washer and wing nut on the smaller chime (bell_hardware). Each row
# lands on its own chime, TIP on the flange and EDGE at the edge (STACK_POS['bell']), with PRIMAL STACK's
# CHIME TIP and CHIME EDGE wobble for the whole stack (STACK_MOT).
# =====================================================================================

CHIME_STACKS = {'chime_stack_9_6': (9, 6), 'chime_stack_10_7': (10, 7)}   # preset: (larger, smaller) chime, inches


def _chime(d, flipped):
    """A d-inch chime: PRIMAL STACK's 9" chime scaled to its size (chime_stack_mock.py's chime(), mag 1)."""
    R = d / 2; k = R / STACK_BELL_R
    c = dict(CYMBALS['st_bell'])
    c.update(title=f'{d}" CHIME', R=R, profile=[(r * k, z * k) for r, z in STACK_BELL_PROFILE], draw_scale=R / 12,
             copper=[(0.0, 0.57, 0.34 if flipped else 0.28), (0.57, 1.0, 0.62)])
    return c


for _big, _small in CHIME_STACKS.values():
    CYMBALS[f'cs_{_big}'] = _chime(_big, False)
    CYMBALS[f'cs_{_small}'] = _chime(_small, True)
    DENTED.update((f'cs_{_big}', f'cs_{_small}'))


def chime_stack_rows(preset):
    """The preset's four rows, in slot order: row label -> (chime, 'bow' or 'edge'), 'big' the larger chime."""
    big, small = CHIME_STACKS[preset]
    return {f'{big}" TIP': ('big', 'bow'), f'{big}" EDGE': ('big', 'edge'),
            f'{small}" TIP': ('small', 'bow'), f'{small}" EDGE': ('small', 'edge')}


_CHIME_CACHE = {}


def chime_stack_cymbals(preset, cx=787, cy=430, scale=345):
    """The preset's two chimes: 'big', bell up at z 0, and 'small', bell down, its rim at the larger chime's centre
    height, a felt and its own centre height (chime_stack_mock.py's drawing())."""
    key = (preset, cx, cy, scale)
    if key not in _CHIME_CACHE:
        big, small = CHIME_STACKS[preset]
        hB = CYMBALS[f'cs_{big}']['profile'][0][1]; hS = CYMBALS[f'cs_{small}']['profile'][0][1]
        z_small = hB + STACK_GAP + hS
        _CHIME_CACHE[key] = {'big': Cymbal2(f'cs_{big}', cx=cx, cy=cy, scale=scale),
                             'small': _hh_make(f'cs_{small}', cx, cy, scale, z_small / (small / 2), True)}
        for c in _CHIME_CACHE[key].values():
            c.pos_r = STACK_POS['bell']
    return _CHIME_CACHE[key]


def chime_stack_draw(preset, hits=(), t=0.0, cx=787, cy=430, scale=345):
    """A CHIME STACK at time t (seconds) with its hits, each (t_hit, row, v) with row a key of chime_stack_rows
    (none: at rest), as a BGR float image, as stack_draw: each hit flexes and flashes its own chime and wobbles the
    whole stack (STACK_MOT's CHIME rows); the smaller chime hides the larger one inside the convex hull of its
    points at rest (blurred with a sigma of 1); the felt, washer and wing nut on the smaller chime."""
    P = chime_stack_cymbals(preset, cx, cy, scale)
    rows = chime_stack_rows(preset)
    rng = np.random.default_rng(3)
    struck = [(th, *rows[row], v, math.radians(45 + rng.uniform(-12, 12))) for (th, row, v) in hits]
    # the stack's wobble: STACK_MOT's CHIME rows (('bell', art)) for either chime
    moving = [(th, 'bell', art, v, a) for (th, _, art, v, a) in struck]
    for name, c in P.items():
        own = [h for h in struck if h[1] == name]
        c.set_hits([(th, art, v) for (th, _, art, v, _) in own])
        c.pre = [(th, art, v, h[4], w) for (th, art, v, _, w), h in zip(c.pre, own)]
        if struck:                                         # moving with the stack: a hit of v 0 long past
            c.pre.append((-100.0, 'bow', 0.0, 0.0, np.zeros(len(MODES))))
        c.wobble = (lambda tt, h=moving: stack_wobble(h, tt))
    img = np.zeros((1024, 1536, 3), np.float32)
    img = P['big'].draw(img, t, animate=bool(struck))
    c = P['small']
    sx, sy, _ = c.project(c.XX, c.YY, c.Z0)
    hull = cv2.convexHull(np.stack([sx.ravel(), sy.ravel()], 1).astype(np.float32) * 4).astype(np.int32)
    m = np.zeros(img.shape[:2], np.uint8); cv2.fillPoly(m, [hull], 255, cv2.LINE_AA, shift=2)
    img = img * (1 - cv2.GaussianBlur(m.astype(np.float32) / 255, (0, 0), 1.0)[..., None])
    img = c.draw(img, t, animate=bool(struck))
    return bell_hardware(c, img)


# =====================================================================================
# SPLASHES (2026-12-15, approved by the owner from the project session's mockups SPLASHES_mockup.png, true
# size): 10" SPLASH, 8" SPLASH and 6" SPLASH, from the owner's photos of hand-hammered splashes. A large raw
# bell (matte, unlathed, a light grey-brown, to 0.40 R, a tall dome), a dark patina bow covered in dense small
# hammer marks out to the edge, no lathing, a slightly lighter thin edge. No makers' logos. Raw as PRIMAL
# STACK's pieces: no gold, no photo shading (the flat table); every zone a copper zone (bell_k on the bell,
# bow_k on the bow, bow_k x 1.5 at the edge) in SPLASH_COPPER, a warm grey-brown that only the splashes use.
# Each at its true size (draw_scale R / 12), with the default felt, washer and wing nut (bell_hardware); its
# rows, BOW and EDGE, land on it as on any one-cymbal preset, with the slots' wobble.
# =====================================================================================

SPLASH_COPPER = np.array([102, 128, 154], np.float32)   # BGR: the splashes' warm grey-brown (RGB #9A8066)


def _splash(d, bell_k=0.80, bow_k=0.30):
    """A d-inch splash (CymbalShapes.h's splashShape (d, key, bellK, bowK)): its profile in fractions of R."""
    R = d / 2
    prof = [(f * R, z * R) for f, z in [(0.0, 0.29), (0.10, 0.285), (0.20, 0.262), (0.28, 0.218), (0.35, 0.162),
                                        (0.40, 0.127), (0.46, 0.107), (0.60, 0.080), (0.80, 0.045), (1.0, 0.0)]]
    return dict(title=f'{d}" SPLASH', R=R, bell=0.40, hammer=None, hammer_zone=(0, 0), profile=prof,
                lathe=[], fine_lathe=[], gold=[], gold_step=0.02, photo_lum=[0.0] * 4 + [100.0] * 196, lum_gamma=1.0,
                bell_line=False, zone_edges=False, ring_step=5, dent_depth=1.4, dent_contrast=8.0, lines_follow_dents=True,
                copper=[(0.0, 0.40, bell_k), (0.40, 0.965, bow_k), (0.965, 1.0, bow_k * 1.5)], copper_k=0.35,
                edge_lines=[0.40, 0.985],
                dent_zones=[(0.08, 0.37, 24, (0.020, 0.030), (0.6, 0.95), 0.35),     # a few soft marks on the bell
                            (0.42, 0.955, 620, (0.022, 0.034), (0.55, 0.95), 1.0)],  # the bow, densely hammered
                draw_scale=R / 12, copper_colour=SPLASH_COPPER)


for _d in (10, 8, 6):
    CYMBALS[f'splash_{_d}'] = _splash(_d)
    DENTED.add(f'splash_{_d}')


# =====================================================================================
# 18" CHINA LOW (2026-12-15, approved by the owner from the project session's mockup C1,
# CHINA18_mockup5_edge.png; CymbalShapes.h's kChina18LowShape): fully lathed in an even light gold (one gold
# zone over the whole cymbal, no zone edges); a short, squared-off bell (0.17 R) sloping into the bow; a narrow
# profile, the bow lower over the lip than 22" SWISH's, the lip turned up to 0.58" at the rim; no rings
# (edge_lines empty), no hammering, no copper. The paper-thin rides' flat photo table. True size (R / 12),
# with the default felt, washer and wing nut; its rows land on it as on any one-cymbal preset.
# =====================================================================================

CYMBALS['china_18_low'] = dict(
    title='18" CHINA LOW', R=9.0, bell=0.17, hammer=None, hammer_zone=(0, 0),
    profile=[(0.0, 1.06), (1.15, 1.05), (1.30, 1.00), (1.45, 0.89), (1.65, 0.76), (1.90, 0.66), (2.25, 0.59),
             (2.80, 0.53), (4.50, 0.43), (6.40, 0.30), (7.30, 0.22), (7.80, 0.20), (8.30, 0.28), (8.70, 0.42),
             (9.00, 0.58)],
    lathe=[], fine_lathe=[], gold=[(0.0, 1.0)], zone_edges=False, gold_step=0.014,
    photo_lum=[0.0] * 4 + [100.0] * 196, lum_gamma=1.0, bell_line=False, edge_lines=[],
    draw_scale=9.0 / 12)


# =====================================================================================
# 18" THIN DARK CRASH (2026-12-15, approved by the owner from the project session's mockup, from the owner's reference
# photo of an 18" crash; CymbalShapes.h's kThinDarkCrash18Shape): 18" MEDIUM-THIN CRASH's profile and bell;
# lathed all over, bell included (one gold zone from the hole, no zone edges), in wide lathe lines (gold_step
# 0.034, crash18's 0.022); one ring, at the bell's edge (0.285 R). Large, even dimples in regular rows along a
# spiral, and the dent zones placed as well (zones_with_spiral): small dents left dark (crust not lathed away,
# the zones' seventh value), thickest in a ring near the edge, a few further in, none on the bell; and small
# hammering between the dimples. The paper-thin rides' flat photo table. True size (R / 12), with the default
# felt, washer and wing nut; its rows land on it as on any one-cymbal preset.
# =====================================================================================

CYMBALS['thin_dark_crash_18'] = dict(
    title='18" THIN DARK CRASH', R=9.0, bell=0.28, hammer=None, hammer_zone=(0.05, 0.97),
    profile=[(0.0, 1.60), (0.5, 1.56), (1.2, 1.38), (1.8, 1.06), (2.3, 0.80), (2.55, 0.72),
             (3.5, 0.60), (5.5, 0.38), (7.5, 0.16), (9.0, 0.0)],   # 18" MEDIUM-THIN CRASH's
    lathe=[], fine_lathe=[], gold=[(0.02, 1.0, 1.0)], zone_edges=False, gold_step=0.034, edge_lines=[0.285],
    photo_lum=[0.0] * 4 + [100.0] * 196, lum_gamma=1.0, bell_line=False,
    ring_step=4, dent_depth=1.4, dent_contrast=10.0, lines_follow_dents=True,
    # large, even dimples in regular rows
    dent_spiral=dict(zone=(0.34, 0.90), k=(1.0, 1.15), a=0.055, b=0.036, spacing=0.115, pitch=0.105,
                     jitter_along=0.10, jitter_across=0.10, size=(0.92, 1.08), rot=0.12, skip=0.0,
                     step_var=0.05, depth_var=0.12),
    zones_with_spiral=True,
    dent_zones=[(0.74, 0.96, 85, (0.010, 0.026), (0.45, 0.9), 0.7, 0.95),    # the dark marks, mostly near the edge
                (0.42, 0.74, 22, (0.009, 0.020), (0.45, 0.9), 0.6, 0.95),    # a few further in; none on the bell
                (0.34, 0.95, 120, (0.012, 0.018), (0.55, 0.9), 0.6, 0.0)],   # small hammering between the dimples
    draw_scale=9.0 / 12)
DENTED.add('thin_dark_crash_18')


BELL_HARDWARE_SCALE = 0.75                        # the felt, washer and wing nut drawn at 75 % of their true size (2026-11-28)
FELT = np.array([138, 140, 144], np.float32)       # BGR of #908C8A: the felt; its fibres at 0.8 (#73706E)
WASHER = np.array([93, 93, 96], np.float32)        # #605D5D
STEEL_NUT = np.array([168, 170, 174], np.float32)  # #AEAAA8: the wing nut, the clutch's steel
HIGHLIGHT = np.array([212, 216, 222], np.float32)  # #DED8D4: the wings' highlights


def bell_hardware(c, img):
    """The felt, washer and wing nut on top of a cymbal's bell, at the centre (every preset but
    the hi-hat, which keeps its clutch and rod): approved by Kris on 2026-11-26 from the project
    session's mockups (1_felt_and_wing_nut_closeup.png, 2_felt_and_wing_nut_all_rides.png). Sizes in
    inches, converted with the cymbal's radius R and drawn at BELL_HARDWARE_SCALE (75 % of true
    size since 2026-11-28, from the project session's mockup NOVA_hardware_sizes.png: at true size
    the stack covered much of the bell). c is a drawn Cymbal or Cymbal2 at rest, img its drawing
    (float BGR); returns img with the hardware: the hardware's silhouettes clear the cymbal lines
    behind them (to 0.08), and its own lines are drawn over all, its back lines included (as
    hihat_draw's clutch)."""
    lay = np.zeros_like(img)
    inch = BELL_HARDWARE_SCALE / c.c['R']; z0 = float(c.height(0.0))   # one inch drawn at the scale
    f_r, f_h = 0.75 * inch, 0.55 * inch           # felt: 1.5" across, 0.55" tall
    w_r, w_h = 0.62 * inch, 0.07 * inch           # washer: 1.24" across, 0.07" thick
    b_r, b_h = 0.22 * inch, 0.42 * inch           # wing nut's boss: 0.44" across, 0.42" tall
    zf1 = z0 + f_h; zw1 = zf1 + w_h; zb1 = zw1 + b_h
    proj = c.project

    def line3d(p, q, col, th=1):
        a, b, _ = proj(np.array([p[0], q[0]]), np.array([p[1], q[1]]), np.array([p[2], q[2]]))
        cv2.line(lay, (int(a[0] * 4), int(b[0] * 4)), (int(a[1] * 4), int(b[1] * 4)),
                 tuple(float(v) for v in col), th, cv2.LINE_AA, shift=2)

    def outline(X, y, Z, col, th=1):
        px, py, _ = proj(X, np.full_like(X, y), Z)
        cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False,
                      tuple(float(v) for v in col), th, cv2.LINE_AA, shift=2)

    hh_draw_cyl(lay, proj, 0, 0, z0, zf1, f_r, FELT, n=64, rings=(z0 + 0.5 * f_h,), th=1)
    # the felt's fibres: 70 short vertical strokes over its front half (y > 0 faces the camera),
    # each from 5-30 % up the felt, 30-60 % of its height long, at a fixed seeded spread
    rng = np.random.default_rng(4)
    for a in np.linspace(0.05 * np.pi, 0.95 * np.pi, 70) + rng.uniform(-0.02, 0.02, 70):
        zz = z0 + rng.uniform(0.05, 0.3) * f_h
        line3d((f_r * math.cos(a), f_r * math.sin(a), zz), (f_r * math.cos(a), f_r * math.sin(a), zz + rng.uniform(0.3, 0.6) * f_h), FELT * 0.8)
    hh_draw_cyl(lay, proj, 0, 0, zf1, zw1, w_r, WASHER, n=64, th=1)
    hh_draw_cyl(lay, proj, 0, 0, zw1, zb1, b_r, STEEL_NUT, n=48, rings=(zw1 + 0.5 * b_h,), th=1)
    # the wings: a rounded paddle each side along x, a plate 0.09" thick, its outline an ellipse
    # 0.54" wide and 0.8" tall, centred 0.27" out from the boss's side and 0.5" above the washer,
    # tilted 18 degrees outward; its back outline (y < 0) at 0.7, and highlights across the plate at
    # its outermost and topmost points
    wings = []
    for s in (-1, 1):
        t = np.linspace(-0.5 * np.pi, 1.5 * np.pi, 60)
        xe = b_r + 0.27 * inch + 0.27 * inch * np.cos(t); ze = zw1 + 0.5 * inch + 0.4 * inch * np.sin(t)
        tilt = math.radians(18); xr = b_r + (xe - b_r) * math.cos(tilt) + (ze - zw1) * math.sin(tilt) * 0.6
        X = s * np.maximum(xr, 0.9 * b_r); Z = ze
        outline(X, -0.045 * inch, Z, STEEL_NUT * 0.7); outline(X, +0.045 * inch, Z, STEEL_NUT)
        for i in (int(np.argmax(np.abs(X))), int(np.argmax(Z))):
            line3d((X[i], -0.045 * inch, Z[i]), (X[i], 0.045 * inch, Z[i]), HIGHLIGHT)
        wings.append((X, Z))
    # the silhouettes: the felt, washer and boss cylinders and each wing's convex hull clear the
    # cymbal lines behind them
    sil = np.zeros(img.shape[:2], np.uint8)
    def fill_hull(px, py):
        hull = cv2.convexHull(np.stack([px, py], 1).astype(np.float32) * 4).astype(np.int32)
        cv2.fillPoly(sil, [hull], 255, cv2.LINE_AA, shift=2)
    t2 = np.linspace(0, 2 * np.pi, 49)
    for (za, zb_, r) in ((z0, zf1, f_r), (zf1, zw1, w_r), (zw1, zb1, b_r)):
        pa = proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, za))
        pb = proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, zb_))
        fill_hull(np.concatenate([pa[0], pb[0]]), np.concatenate([pa[1], pb[1]]))
    for (X, Z) in wings:
        p = proj(np.concatenate([X, X]), np.concatenate([np.full_like(X, -0.045 * inch), np.full_like(X, 0.045 * inch)]), np.concatenate([Z, Z]))
        fill_hull(p[0], p[1])
    img = img * (1 - sil[..., None] / 255.0 * 0.92)
    return np.maximum(img, lay)


PLASTIC = np.array([70, 70, 76], np.float32)       # BGR: the sleeve (20" THIN FLAT RIDE, 2026-12-04)
ROD = np.array([178, 182, 190], np.float32)        # the threaded rod
THREAD = np.array([200, 204, 210], np.float32)     # its thread


def rod_and_sleeve(c, img):
    lay = np.zeros_like(img); proj = c.project
    inch = BELL_HARDWARE_SCALE / c.c['R']; z0 = float(c.height(0.0))
    s_r, s_h = 0.21 * inch, 0.35 * inch          # the sleeve
    r_r, r_h = 0.155 * inch, 1.0 * inch          # the rod
    hh_draw_cyl(lay, proj, 0, 0, z0 - 0.05 * inch, z0 + s_h, s_r, PLASTIC, n=48, th=1)
    hh_draw_cyl(lay, proj, 0, 0, z0 + s_h, z0 + r_h, r_r, ROD, n=40, th=1)
    for z in np.arange(z0 + s_h + 0.03 * inch, z0 + r_h - 0.02 * inch, 0.05 * inch):   # the thread
        t = np.linspace(0.05 * np.pi, 0.95 * np.pi, 12)
        px, py, _ = proj(r_r * np.cos(t), r_r * np.sin(t), z + 0.02 * inch * (t - t[0]) / (t[-1] - t[0]))
        cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False, tuple(float(v) for v in THREAD), 1, cv2.LINE_AA, shift=2)
    sil = np.zeros(img.shape[:2], np.uint8); t2 = np.linspace(0, 2 * np.pi, 49)
    for (za, zb, r) in ((z0, z0 + s_h, s_r), (z0 + s_h, z0 + r_h, r_r)):
        pa = proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, za)); pb = proj(r * np.cos(t2), r * np.sin(t2), np.full_like(t2, zb))
        hull = cv2.convexHull(np.stack([np.concatenate([pa[0], pb[0]]), np.concatenate([pa[1], pb[1]])], 1).astype(np.float32) * 4).astype(np.int32)
        cv2.fillPoly(sil, [hull], 255, cv2.LINE_AA, shift=2)
    img = img * (1 - sil[..., None] / 255.0 * 0.92)
    return np.maximum(img, lay)


SIZZLER_FELT = np.array([176, 178, 182], np.float32)  # BGR of #B6B2B0: the sizzler's felt (2026-12-05)
HOUSING = np.array([112, 112, 120], np.float32)       # #787070: its plastic housing
HOUSING_TOP = np.array([150, 150, 160], np.float32)   # #A09696: the ring round the housing's top
CHAIN_THETA = math.radians(118)                       # the clip and the chain, toward the front left
BEAD = np.array([168, 170, 174], np.float32)          # #AEAAA8: a bead's outline (UI spec section 11)
BEAD_HI = np.array([202, 204, 208], np.float32)       # #D0CCCA: its highlight dot
LINK = np.array([92, 93, 95], np.float32)             # #5F5D5C: the link wire


def sizzler(c, img):
    """The sizzler, in place of the rod and sleeve while the chain is on (the six presets with a
    chain), approved by the owner on 2026-12-05 from the project session's mockup
    UI_mockup_sizzler.png: a round plastic housing 1.44" across and 0.55" tall on its felt (0.08"
    thick, 0.96 x the housing's radius) on the bell top, a ring at 0.86 x its radius round its top, a
    0.25" hole through it, and the chain's clip on its side toward the chain (at 118 degrees): a box
    0.22" wide from 0.95 x the housing's radius to 0.30" beyond its side, 0.10" to 0.40" above the
    felt. At BELL_HARDWARE_SCALE, as the other hardware; no lettering. Returns img with the sizzler
    (its silhouette, the housing's from the bell top up, clears the cymbal lines behind it to 0.08;
    its own lines are drawn over all, as bell_hardware's) and the chain's start, the clip's tip
    (x, y, z in the cymbal's frame)."""
    lay = np.zeros_like(img); proj = c.project
    inch = BELL_HARDWARE_SCALE / c.c['R']; z0 = float(c.height(0.0))
    hr, fh, hh = 0.72 * inch, 0.08 * inch, 0.55 * inch      # the housing's radius, the felt, the housing
    zt = z0 + fh + hh
    hh_draw_cyl(lay, proj, 0, 0, z0, z0 + fh, hr * 0.96, SIZZLER_FELT, n=64, th=1)
    hh_draw_cyl(lay, proj, 0, 0, z0 + fh, zt, hr, HOUSING, n=64, th=1)
    t = np.linspace(0, 2 * np.pi, 65)
    for rr, col in ((hr * 0.86, HOUSING_TOP), (0.125 * inch, HOUSING)):   # the top's ring, the hole
        px, py, _ = proj(rr * np.cos(t), rr * np.sin(t), np.full_like(t, zt))
        cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False, tuple(float(v) for v in col), 1, cv2.LINE_AA, shift=2)
    # the clip: its outline at its bottom and top, then its four upright edges
    ca, sa = math.cos(CHAIN_THETA), math.sin(CHAIN_THETA); w2 = 0.11 * inch
    r0, r1 = hr * 0.95, hr + 0.30 * inch
    za, zb = z0 + fh + 0.10 * inch, z0 + fh + 0.40 * inch
    corners = [(r * ca - w * sa, r * sa + w * ca) for r in (r0, r1) for w in (-w2, w2)]
    for z in (za, zb):
        pts = [corners[k] for k in (0, 1, 3, 2, 0)]
        px, py, _ = proj(np.array([p[0] for p in pts]), np.array([p[1] for p in pts]), np.full(5, z))
        cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False, tuple(float(v) for v in HOUSING), 1, cv2.LINE_AA, shift=2)
    for p in corners:
        px, py, _ = proj(np.array([p[0]] * 2), np.array([p[1]] * 2), np.array([za, zb]))
        cv2.line(lay, (int(px[0] * 4), int(py[0] * 4)), (int(px[1] * 4), int(py[1] * 4)), tuple(float(v) for v in HOUSING), 1, cv2.LINE_AA, shift=2)
    # the silhouette: the housing's end circles (49 points each, as the other hardware's)
    sil = np.zeros(img.shape[:2], np.uint8); t2 = np.linspace(0, 2 * np.pi, 49)
    pa = proj(hr * np.cos(t2), hr * np.sin(t2), np.full_like(t2, z0)); pb = proj(hr * np.cos(t2), hr * np.sin(t2), np.full_like(t2, zt))
    hull = cv2.convexHull(np.stack([np.concatenate([pa[0], pb[0]]), np.concatenate([pa[1], pb[1]])], 1).astype(np.float32) * 4).astype(np.int32)
    cv2.fillPoly(sil, [hull], 255, cv2.LINE_AA, shift=2)
    img = img * (1 - sil[..., None] / 255.0 * 0.92)
    return np.maximum(img, lay), (r1 * ca, r1 * sa, 0.5 * (za + zb))


def chain_strand(c, img, start):
    """The sizzle chain at rest (UI spec section 11, "Sizzle chain beads"; approved by the owner on
    2026-11-26, its start at the sizzler's clip since 2026-12-05, mockup UI_mockup_sizzler.png). The
    path: from the clip's tip `start` straight to the surface at 1.9 x the housing's drawn radius,
    then on the surface (its dents included), raised by the bead's radius, out to r = 0.62 along
    theta(r) = 118 degrees + 0.06 sin(9r) r + 0.03 sin(23r) r. Beads 1/8" across (at true size), one
    every 0.16" along the path from its start; each a circle outline with a highlight dot up-left of
    its centre (0.35 x its radius out on each axis, 0.3 x its radius in radius), a link wire from bead
    to bead; the beads clear what is behind them to 0.08. The plugin moves each bead with the sound
    (its lift; the spec). Returns img and the beads' centres (x, y, z in the cymbal's frame)."""
    R = c.c['R']; proj = c.project; br = 0.0625 / R; step = 0.16 / R
    land = 1.9 * 0.72 * BELL_HARDWARE_SCALE / R
    r = np.linspace(land, 0.62, 4001)
    th = CHAIN_THETA + 0.06 * np.sin(9 * r) * r + 0.03 * np.sin(23 * r) * r
    X, Y = r * np.cos(th), r * np.sin(th)
    Z = c.height(r) + (c._dz(X, Y) if hasattr(c, '_dz') else 0.0) + br
    P = np.concatenate([np.array([start]), np.stack([X, Y, Z], 1)])
    s = np.concatenate([[0.0], np.cumsum(np.linalg.norm(np.diff(P, axis=0), axis=1))])
    at = np.arange(0.0, s[-1], step)
    B = np.stack([np.interp(at, s, P[:, k]) for k in range(3)], 1)
    px, py, zv = proj(B[:, 0], B[:, 1], B[:, 2])
    rad = c.SCALE * br * c.CAMD / (c.CAMD - zv)
    lay = np.zeros_like(img)
    cv2.polylines(lay, [np.stack([px * 4, py * 4], 1).astype(np.int32)], False, tuple(float(v) for v in LINK), 1, cv2.LINE_AA, shift=2)
    img = np.maximum(img, lay)
    disc = np.zeros(img.shape[:2], np.uint8); lay = np.zeros_like(img)
    for x, y, q in zip(px, py, rad):
        cv2.circle(disc, (int(x * 4), int(y * 4)), int(q * 4), 255, -1, cv2.LINE_AA, shift=2)
        cv2.circle(lay, (int(x * 4), int(y * 4)), int(q * 4), tuple(float(v) for v in BEAD), 1, cv2.LINE_AA, shift=2)
        cv2.circle(lay, (int((x - 0.35 * q) * 4), int((y - 0.35 * q) * 4)), max(1, int(0.3 * q * 4)), tuple(float(v) for v in BEAD_HI), -1, cv2.LINE_AA, shift=2)
    img = img * (1 - disc[..., None] / 255.0 * 0.92)
    return np.maximum(img, lay), B


def cymbal_hardware(c, img, chain=False):
    """The hardware on a cymbal's bell, by its shape's `hardware` (2026-12-04): 'rod_sleeve' the rod
    and sleeve (20" THIN FLAT RIDE; every ride since 2026-12-05), otherwise the felt stack
    (bell_hardware: the crashes). The hi-hat keeps its clutch and rod (hihat_draw). chain=True (the
    chain on, on the six presets with a chain, since 2026-12-05): the sizzler and the chain from its
    clip (sizzler, chain_strand) in place of the rod and sleeve."""
    if chain:
        img, start = sizzler(c, img)
        return chain_strand(c, img, start)[0]
    return rod_and_sleeve(c, img) if c.c.get('hardware') == 'rod_sleeve' else bell_hardware(c, img)


def hihat_pedal(openness=0.0, x0=58, y0=735, length=230, size=HIHAT_SCALE / 270):
    """The pedal in side profile, a simple wireframe (BGR float image, design units): base plate,
    heel plate and hinge, the footboard (its toe rising with the opening: 4 deg closed, 20 deg open),
    the front frame with the spring, and the strap from the toe over the sprocket. Not joined to the
    cymbals. Drawn at `size` of the sizes below about the base plate's bottom left corner (x0 - 6,
    y0): since 2026-12-05 the hats' own change of scale (HIHAT_SCALE / 270, 0.745), its lines 1 wide
    as before."""
    img = np.zeros((1024, 1536, 3), np.float32)
    col = np.array([118, 121, 127], np.float32)    # grey
    hi = np.array([170, 173, 178], np.float32)     # silver
    dim = col * 0.55
    ax, ay = x0 - 6, y0                            # the anchor of `size`
    def S(p):
        return (ax + (p[0] - ax) * size, ay + (p[1] - ay) * size)
    def L(p, q, c=col, th=1):
        p, q = S(p), S(q)
        cv2.line(img, (int(p[0] * 4), int(p[1] * 4)), (int(q[0] * 4), int(q[1] * 4)), tuple(float(v) for v in c), th,
                 cv2.LINE_AA, shift=2)
    def C(p, r, c=col):
        p = S(p)
        cv2.circle(img, (int(p[0] * 4), int(p[1] * 4)), int(r * size * 4), tuple(float(v) for v in c), 1, cv2.LINE_AA, shift=2)
    dx, dy = 12, -8                                # depth: the far side, offset up and right
    def box(p0, p1, p2, p3, c=col, back=True):
        pts = [p0, p1, p2, p3]
        for a, b in zip(pts, pts[1:] + pts[:1]):
            L(a, b, c)
        if back:
            q = [(p[0] + dx, p[1] + dy) for p in pts]
            for a, b in zip(q, q[1:] + q[:1]):
                L(a, b, dim)
            for a, b in zip(pts, q):
                L(a, b, dim)
    fx = x0 + length + 12                          # the front frame
    # base plate
    box((x0 - 6, y0), (fx + 34, y0), (fx + 34, y0 - 5), (x0 - 6, y0 - 5))
    # heel plate and hinge
    hx, hy = x0 + 10, y0 - 15
    box((x0 - 4, y0 - 5), (x0 + 26, y0 - 5), (x0 + 26, y0 - 12), (x0 - 4, y0 - 12), dim)
    C((hx, hy), 6, hi); C((hx, hy), 2, hi)
    # footboard, hinged at the heel
    ang = math.radians(4 + 16 * openness)
    ca, sa = math.cos(ang), math.sin(ang)
    th = 8
    p0 = (hx, hy); p1 = (hx + length * ca, hy - length * sa)
    n = (-sa * th, -ca * th)
    p3 = (p0[0] + n[0], p0[1] + n[1]); p2 = (p1[0] + n[0], p1[1] + n[1])
    box(p0, p1, p2, p3, hi)
    for k in range(1, 10):                         # grip ridges across the footboard's top
        f = k / 10
        a = (p3[0] + (p2[0] - p3[0]) * f, p3[1] + (p2[1] - p3[1]) * f)
        L(a, (a[0] + dx, a[1] + dy), dim)
    # front frame: two posts with the spring between, a top bar and the sprocket
    top = y0 - 165
    for xx in (fx, fx + 22):
        L((xx, y0 - 5), (xx, top), col); L((xx + dx, y0 - 5 + dy), (xx + dx, top + dy), dim)
    L((fx - 4, top), (fx + 26, top), col); L((fx - 4, top), (fx - 4 + dx, top + dy), dim)
    L((fx + 26, top), (fx + 26 + dx, top + dy), dim); L((fx - 4 + dx, top + dy), (fx + 26 + dx, top + dy), dim)
    sp = (fx + 11, top - 9)
    C(sp, 9, hi); C(sp, 3, hi)                      # the sprocket
    for yy in range(int(top + 20), int(y0 - 30), 10):   # the spring, inside the frame
        L((fx + 4, yy), (fx + 18, yy + 5), dim)
    # the strap from the toe up over the sprocket (rising with the toe)
    toe = (p2[0] - 4, p2[1] + 2)
    L(toe, (sp[0] - 9, sp[1]), hi)
    return img
