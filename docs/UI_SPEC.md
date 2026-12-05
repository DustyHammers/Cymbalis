# UI specification — Cymbalis

Approved by Kris, 2026-10-13; presets SMOKE FLAT RIDE and HAMMERED THIN RIDE added 2026-10-15, SWISH 2026-10-17, RAVEN 2026-10-27, KONSTAN CRASH 18" 2026-10-28, HI-HAT 2026-11-20 (its sound and rows; its own UI the same day, below), EXTRA PAPER THIN 24" 2026-11-21 (its wireframe approved by Kris the same day, from the project session's mockups, round 2; section 11), CRASH 16" 2026-11-22 (its sound chosen by Kris by ear from the project session's renders, its wireframe, drawn at its true size, approved from that session's mockups, round 2, the same day; section 11), STINE FLAT RIDE 2026-11-23 (chosen by Kris by ear from the project session's renders, in SMOKE FLAT RIDE's place with its rows and its drawing; sections 8 and 11), CRASH 18" 2026-11-29 (an 18" crash, a preset of its own beside DARK CRASH 18"; its sound from the project session's plugin-engine renders, its wireframe approved the same day from that session's mockup `CRASH18_ui_mockup.png`; sections 8, 10 and 11); KONSTAN CRASH 18" renamed DARK CRASH 18" 2026-11-29, its inferred bell's ratios scaled so that a hit slightly off the bell still sounds like the bell (chosen by ear from the project session's renders; section 8); HI-HAT's five rows 2026-11-29 (an inferred BELL on the TIP path and the shoulder copies of BELL and TIP; the bell's sound chosen by ear from the project session's renders, "version C"; the rows and the PEDAL row below BOW2 from the project session's mockup `HIHAT_rows_v2_ui_mockup.png`, drawn by the plugin's own editor code; sections 3, 6, 8, 9 and 10); NOVA RIDE, STINE FLAT RIDE, HAMMERED THIN RIDE, SWISH and EXTRA PAPER THIN 24" renamed 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH and 24" EXTRA PAPERTHIN RIDE 2026-12-04 (display names only: ids, bake files and saved sessions unchanged; sections 3 and 8). Layout v2 (mockup v2: a larger, higher photo area, MIDI CHANNEL under CYMBAL, Velocity Sensitivity and Volume in a bottom row) approved by Kris 2026-10-25; the Pan parameter and its knob added 2026-10-25 at Kris's request; the hit display (section 10) approved by Kris 2026-10-25. Layout v3 (mockup v3: the MIDI CHANNEL box and the TUNING button swapped) approved by Kris 2026-10-25. The wireframe cymbal (section 11), replacing the photos and the 2D hit marks, approved by Kris 2026-10-27; its second round (NOVA RIDE, HAMMERED THIN RIDE and SMOKE FLAT RIDE) 2026-10-28, and its third (SWISH) and fourth (RAVEN) the same day. The bottom row moved under the cymbal (section 3), a position arc on all five knobs (section 6) and the DHammers logo (section 4) approved by Kris 2026-11-17. The hi-hat's own UI (section 11, "HI-HAT" and "The pedal": the two hats, their clutch and rod, the opening with the pedal, the pedal drawing; section 3: its PEDAL row, its Blend Position knobs hidden) and the TUNING button replaced by a click on the CYMBALIS title (sections 3 and 6) approved by Kris 2026-11-20, from mockups made in the project session. The knob drawn by the plugin (section 6, "The knob") in place of the `knob.png` filmstrip approved by Kris 2026-11-24, from the project session's mockup. The Tuning window made a TUNING page in the editor, with CYMBAL and TUNING tabs (sections 3 and 6, "Pages"), approved by Kris 2026-11-24 from the project session's mockups (`Cymbalis_tabs_A_cymbal_page.png`, `Cymbalis_tabs_B_tuning_page_1536.png`, `Cymbalis_tabs_C_tuning_page_1104.png`). The felt, washer and wing nut on the bell of every preset but HI-HAT (section 11, "Bell hardware") approved by Kris 2026-11-26 from the project session's mockups. NOVA RIDE's darker rose bronze (section 11) approved 2026-11-27 from the project session's mockups ("Darker 2"). The felt, washer and wing nut drawn at 75 % of their true size (section 11, "Bell hardware") approved 2026-11-28 from the project session's mockup (`NOVA_hardware_sizes.png`, the 75 % row). 20" THIN FLAT RIDE's own wireframe, hand-hammered and lathed with three dark bands at the edge, and a rod and sleeve on its bell in place of the felt stack (section 11), approved by the owner on 2026-12-04 from the project session's mockups (`Cymbal_UI_final_mockup.png`). 20" PAPERTHIN RIDE's new look, a flatter bell, a dark band in its inner gold, edge lines only at 0.405 and 0.90 R and its rim band at full brightness (section 11), approved by the owner on 2026-12-04 from the project session's mockups (`Cymbal_UI_final_mockup.png`). The sizzle chain's SIZZLE CHAIN group on the TUNING page (section 6, "Pages") and its beads on the cymbal (section 11, "Sizzle chain beads"), approved by the owner on 2026-11-26 from the project session's mockups (`4A_tuning_switch_in_group.png`, `3A_chain_one_strand.png`) for #81, which was not merged, and added on 2026-12-04 on six presets, 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPERTHIN RIDE, 22" SWISH, RAVEN and 24" EXTRA PAPERTHIN RIDE. Six presets renamed on 2026-12-05 (ids, bakes and session keys unchanged): RAVEN is 22" RAVEN MEDIUM-THIN RIDE, HI-HAT 14" HI HATS, CRASH 16" 16" THIN CRASH, CRASH 18" 18" MEDIUM-THIN CRASH, 20" PAPERTHIN RIDE 20" PAPER-THIN RIDE and 24" EXTRA PAPERTHIN RIDE 24" EXTRA PAPER-THIN RIDE, every preset name drawn one size smaller (section 4); every ride on the rod and sleeve, and the sizzler in its place while the chain is on, the chain hanging from its clip, and every cymbal drawn at its true size against the others, RAVEN as a 22" in its drawing too, the hi-hat's pedal drawing with the hats, and 20" THIN FLAT RIDE's rim the same dark brown as its edge band (sections 3 and 11). Approved by the owner on 2026-12-05 from the project session's mockups (`UI_mockup_sizes_rods.png`, `UI_mockup_sizzler.png`, `STINE_rim_band_mockup.png`). All coordinates are in 1536×1024 design units. `docs/ui/reference_mockup.png` shows the original artwork (layout v1). DARK CRASH 18" (id `konstan`) was removed on 2026-12-05: a session saved with it opens on the first preset, 20" MEDIUM NOVA RIDE, as a session naming any preset the plugin doesn't have does (its sticks, chain switch and tuning are passed over; the shared notes kept).

## 1. Assets (`resources/ui/`)

| File | Use |
|---|---|
| `CYMBALIS_Background_logo.png` (1536×1024) | Background. The CYMBALIS logo and "BRONZE MODELING INSTRUMENT" are part of it; **do not draw them**. Everything else on this page is drawn by JUCE. |
| `Nova.png` (707×713, transparent) | 20" MEDIUM NOVA RIDE photo: reference only |
| `SmokeFlatRide.png` (714×718) | SMOKE FLAT RIDE photo (602): reference only |
| `HammeredThinRide.png` (709×713) | 20" PAPER-THIN RIDE photo (Bettis): reference only |
| `Swish.png` (737×747) | 22" SWISH photo: reference only |
| `Raven.png` (712×712, transparent) | 22" RAVEN MEDIUM-THIN RIDE photo, a top-down view made from Kris's angled photo (`docs/BASELINE_MANIFEST.md`, Raven): reference only |
| `calibril.ttf` | Calibri Light, used for all drawn text. If it is missing, use Carlito Regular (SIL OFL, include its licence file) until Kris adds it |
| `Carlito-Regular.ttf`, `Carlito-OFL.txt` | Carlito Regular (same metrics as Calibri), drawing all text until `calibril.ttf` is added; SIL Open Font License 1.1, its licence file next to it |
| `PinyonScript-Regular.ttf`, `PinyonScript-OFL.txt` | Pinyon Script Regular (Version 1.008, the Google Fonts release), the DHammers logo only (section 4); SIL Open Font License 1.1, which allows embedding it in the plugin, its licence file next to it. Added 2026-11-17 |

The fonts compiled into the plugin are Carlito Regular and Pinyon Script Regular (and Calibri Light once `calibril.ttf` exists); `docs/BUILDS.md` lists them with their licences.

Since 2026-10-27 the five photos are references only: they stay in `resources/ui/` (their MD5s in `docs/BASELINE_MANIFEST.md` are unchanged) but are not compiled into the plugin. The editor draws each preset's cymbal as a wireframe instead (section 11).

## 2. Window

- Resizable, aspect ratio fixed at 3:2. **Maximum 1536×1024 — never larger.** Minimum 960×640.
- **Opening size** (Kris, 2026-11-23). A new editor with no saved size opens at **1104×736** (3:2, 0.71875 of the 1536×1024 design). On a primary display whose user area is too small for that plus room for a host's window around it, it opens smaller: its width at most the user area's width − 40, and its height at most the user area's height − 200 (title bars, a host's preset bar), never below the 960×640 minimum (`cymbalis::ui::editorOpeningWidth`, `plugin/ui/EditorSize.h`). Until then it opened at the largest size that fit the screen (its height − 80), which in REAPER, with its own title and preset bar, ran off the bottom of Kris's screen at about 1455×970, cutting off the knob labels and the logo; he wanted new instances to open close to the 1090×727 he dragged it to.
- Size is saved with the session: a session's saved size wins over the opening size.
- If a host gives the editor a size that is not 3:2, the whole design is scaled to fit and centred, so no control is cut off.
- Paint everything in design units and scale with one transform.

## 3. Layout

Layout v3, approved by Kris 2026-10-25 (mockup v3): layout v2 with the MIDI CHANNEL box and the TUNING button swapped. Left column: the CYMBAL box and, under it, on 14" HI HATS, the hi-hat's pedal (since 2026-11-20; until then the TUNING button was there on every preset). Top right: the MIDI CHANNEL box. Centre: the cymbal (the photo until 2026-10-27; now the wireframe cymbal, section 11). Bottom row: Velocity Sensitivity, Volume and Pan, under the cymbal since 2026-11-17, with the DHammers logo in the left column. Right column: the rows and the blend knobs, as in layout v1; on 14" HI HATS its five rows (two until 2026-11-29), its PEDAL row below them and no blend knobs. With the tuning code, two tabs in the left column, CYMBAL and TUNING, choose between this page and the TUNING page (section 6, "Pages"); until 2026-11-24 a click on the CYMBALIS title opened the Tuning window instead.

| Element | Position | Notes |
|---|---|---|
| Cymbal area | 400,40 to 1180,750 (780×710), inside the right column's divider (x 1188) and above the bottom row's (y 757) | The wireframe cymbal of the preset (section 11), drawn over the background and under every control; it replaces the photo. The photo was at 447,50, 680×680 (centre 787,390), each photo fitted into it with its aspect ratio kept; layout v1: 434,94, 707×713 |
| CYMBAL preset dropdown | box 61,371, 277×62 | Shows the preset name, e.g. **20" MEDIUM NOVA RIDE**. Changing preset changes the name, the cymbal and the sound. A name too wide to sit centred clear of the arrow is centred between the box's left edge and the arrow, with tighter letter spacing where it needs it. Preset names are drawn at 16.1 units since 2026-12-05 (section 4), the largest size at which the longest, 22" RAVEN MEDIUM-THIN RIDE, fits: at 0.70 units of letter spacing, its ink 222.7 of the 223 units between the inset and the arrow. 20" MEDIUM NOVA RIDE (ink 222.8) and 20" PAPER-THIN RIDE (196.6) at the full 3.2, 24" EXTRA PAPER-THIN RIDE at 1.45 (219.6) and 18" MEDIUM-THIN CRASH at 2.7 (222.6) also sit between the inset and the arrow; 20" THIN FLAT RIDE, 22" SWISH, 16" THIN CRASH and 14" HI HATS sit centred. Before (2026-12-04, at 17.1): 20" MEDIUM NOVA RIDE at 2.45, 20" PAPERTHIN RIDE at 3.2, 24" EXTRA PAPERTHIN RIDE at 1.2 (218.6 of 223), the others centred; HAMMERED THIN RIDE, EXTRA PAPER THIN 24", and KONSTAN CRASH 18" until its rename on 2026-11-29) |
| MIDI CHANNEL dropdown | box 1404,30, 110×36 (centred on x 1459), top right, above the column headers | Channels 1–16, in a 4×4 grid that opens below the box (box bottom + 3), right-aligned with its right edge, so it stays inside the window. The channel number is left-aligned, its ink 12 units in from the box's left edge (where a long preset name starts), in the preset name's font, size and colour. Its label is on the same line, to the left (section 4). Layout v2: 61,501, 277×62 under the CYMBAL box, grid above it; layout v1: 632,936 |
| CYMBALIS title | its ink box in the background image, 66,97 to 405,133 (339×36, measured from `CYMBALIS_Background_logo.png`) | Part of the background, not drawn and not clickable, in every build (since 2026-11-24: the TUNING tab replaced it). From 2026-11-20 to 2026-11-24, with the tuning code, a click within 6 units of its ink (60,91, 351×48; the pointer a pointing hand) opened and closed the Tuning window, which opened below 1404,30, 110×36 (the MIDI CHANNEL box), right-aligned with it. Until 2026-11-20 the **TUNING button** did this, on every preset: box 61,501, 277×62 (the CYMBAL box's size) under the CYMBAL box, outlined like the preset and channel boxes, **TUNING** centred and drawn like the preset name (layout v2: 1404,30, 110×36) |
| Tabs CYMBAL and TUNING (tuning code only) | their ink's top at y 258: CYMBAL from x 66, TUNING 42 units after CYMBAL's ink; the active tab's bronze line y 283–284, as wide as its ink; each tab's component 6 units above its ink, 36 high | As Tympanis's tabs: the header font, size 17.1, letter spacing 3.3; the active one in the label colour with a 2-unit bronze line under it, the other in the row-label colour (brighter under the pointer); over them the pointer is a pointing hand. A click shows its page (section 6, "Pages"). In the left column between the subtitle (its ink to about y 205) and the CYMBAL label (y 348), which they clear. Since 2026-11-24; a lean build has none |
| TUNING page area (tuning code only) | 460,100 to 1500,1000 (1040×900) | The TUNING page's panel (section 6, "Pages"), clear of the subtitle (to about x 450), drawn at its own size on screen, not scaled |
| Hi-hat pedal (14" HI HATS only) | the drawing from x 52 to 271 and y 599 to 735 (reference `x0` 58, `y0` 735, length 230, drawn at 0.745 of that size about 52,735 since 2026-12-05, as the hats; from x 52 to 346 and y 552 until then), in the left column under the CYMBAL box, where the TUNING button was; its component 48,594, 228×146 (48,548, 302×192 until then) | Section 11, "The pedal". Not joined to the cymbal, takes no clicks; hidden on the other presets |
| Bottom row | under the divider at y 757 (x 39–1161), knob centres at y 881 (the height of Blend Position 2) | Since 2026-11-17 the three knobs are 300 apart, grouped under the cymbal and centred on its centre x 787 (the wireframe cymbal's camera centre, section 11), Volume under it. Each label and its −/+ or L/R marks moved with its knob. Until then (layouts v2 and v3) each knob was centred in a third of x 39–1161 (39–413, 413–787, 787–1161) |
| Velocity Sensitivity knob | centre 487,881 | See section 9. Until 2026-11-17: 226,881; layout v1: 201,641 |
| Volume knob | centre 787,881, under the cymbal's centre | See section 9. Until 2026-11-17: 600,881; layout v1: 199,881 |
| Pan knob | centre 1087,881 | See section 9. The pointer at 12 o'clock at centre, 7 o'clock at full left, 5 o'clock at full right. End labels L and R (section 4) instead of −/+ marks. Until 2026-11-17: 974,881 |
| Knob position arcs | around each of the five knobs, radius 63 from its centre | Section 6. They reach 64.25 from the centre, past the knob's 128×128 |
| DHammers logo | ink centred at 199.5,950: in the left column under the CYMBAL box (its centre x 199.5), level with the bottom row's −/+ and L/R marks | Section 4. Not clickable, drawn above the background; it stays decorative (the TUNING tab opens the TUNING page) |
| Hit display | on the wireframe cymbal, under every control | Each strike moves the cymbal and flashes where it struck, and the row that played it lights (sections 10 and 11) |
| Blend Position 1 knob (BELL ↔ BOW) | centre 1349,642 | Hidden on 14" HI HATS, with its label and end labels (below) |
| Blend Position 2 knob (BOW ↔ EDGE) | centre 1350,881 | Hidden on 14" HI HATS, with its label and end labels (below) |
| Articulation rows | box tops at y 140 / 220 / 300 / 380 / 460 (BELL, BOW, EDGE, BELL2, BOW2) | Each row has a stick box and a MIDI note box. 14" HI HATS has all five since 2026-11-29 (until then only BOW, 220, and EDGE, 300), section 8 |
| PEDAL row (14" HI HATS only) | below the hi-hat's five rows, under BOW2: label at 1201,547; box 1265,540, 99×25 (since 2026-11-29; until then below its BOW and EDGE rows, in the fourth row's place: label at 1201,387, box 1265,380) | The hi-hat pedal's MIDI CC (section 9), read on every MIDI channel (since 2026-11-21: a keyboard's mod wheel sends on its own channel, usually 1, whatever the MIDI CHANNEL box says); the notes are read on MIDI CHANNEL only. The label **PEDAL** is drawn like the row labels (section 4). The box is drawn like a stick box (2 px border `#463C30`, hover `#76624C`, open `#A5A299`) and shows **CC 1** … **CC 127** in the stick boxes' font; a click opens a grid of CC 1–127 (section 6). It has no note box and never lights (the pedal plays no hit) |
| Stick box (under STICK ARTICULATION) | x1265, 99×25, 2 px border `#463C30` | Shows **TIP** or **SHOULDER** (section 8); selectable where the preset has both (section 6) |
| MIDI note box (under MIDI NOTE) | x1424, 66×25, 2 px border `#463C30` | Note name + number, e.g. `C3 60` |
| Preset and channel boxes | 2 px border `#534739` | Dropdown arrow: 13×9 triangle `#999489` at 306,398 (CYMBAL) and 1484,44 (MIDI CHANNEL) |
| Divider lines (1 px, `#353231`) | horizontal 39→1161 at y757, above the bottom row; vertical x1188, y110→850 | Layout v1's lines at y869 (338→1161 and the short 39→58) are gone |
| −/+ marks (1 px, `#695E52`) | Under each bottom-row knob, at fixed offsets from its centre (cx, cy): − at cx−81, cy+81 (11 px); + centred at cx+73, cy+82 (10×9). Vel: − at 406,962; + centred 560,963. Vol: − at 706,962; + centred 860,963 | The offsets are layout v1's. Until 2026-11-17: Vel − at 145,962, + centred 299,963; Vol − at 519,962, + centred 673,963 |

The artwork had the BELL note box at y138 and the BELL2/BOW2 stick boxes at x1266. These are aligned to y140 and x1265 in the drawn version.

All dropdowns, pop-up menus and value text are drawn by JUCE (custom LookAndFeel) in the palette below.

## 4. Drawn labels (Calibri Light)
(Calibri Light, design units)

Measured from Kris's original artwork. "Top-left" is the top-left corner of the ink. Sizes and spacing were derived with Carlito (same metrics as Calibri) and should be checked once in JUCE against the original artwork.

Layout v2 (2026-10-25) moved VELOCITY SENSITIVITY, VOLUME and MIDI CHANNEL, and layout v3 (2026-10-25) moved MIDI CHANNEL again, to the left of its box at the top right; their text, font, size, spacing and colour are unchanged. Each is centred horizontally (the editor centres it by its ink width, so it stays centred with Calibri Light too; the left edges given are Carlito's). PAN, L and R (2026-10-25) are centred the same way; PAN is drawn like VOLUME. On 2026-11-17 VELOCITY SENSITIVITY, VOLUME, PAN, L and R moved with their knobs (section 3), keeping their offsets; their text, font, size, spacing and colour are unchanged.

The CYMBALIS logo and "BRONZE MODELING INSTRUMENT" are part of the background image and are not drawn.

| Text | Ink top-left | Font size (px) | Letter spacing (px) | Colour |
|---|---|---|---|---|
| CYMBAL | 160, 348 | 17.1 | 3.45 | `#A7A7A4` |
| VELOCITY SENSITIVITY | centred on x 487 (left 381.1), top 784. Until 2026-11-17: x 226 (left 120.1) | 17.1 | 3.09 | `#A09C99` |
| VOLUME | centred on x 787 (left 747.8), top 784. Until 2026-11-17: x 600 (left 560.8) | 17.1 | 3.40 | `#A09C99` |
| PAN | centred on x 1087, top 784. Until 2026-11-17: x 974 | 17.1 | 3.40 | `#A09C99` |
| L · R (under Pan) | centred on x 1014 · 1160 (Pan's centre ∓ 73), top 958. Until 2026-11-17: x 901 · 1047 | 15.6 | — | `#695E52` |
| MIDI CHANNEL | on its box's line, to its left: ink right edge at x 1384, centred vertically on the box (centre y 48). Layout v2: centred over its box at x 199.5, top 478 | 17.1 | 3.11 | `#A7A7A4` |
| STICK ARTICULATION | 1201, 98 | 17.1 | 3.29 | `#A7A7A4` |
| MIDI NOTE | 1424, 98 | 17.1 | 3.00 | `#A7A7A4` |
| BELL / BOW / EDGE / BELL2 / BOW2 (rows) | x1201; y 148 / 228 / 307 / 387 / 468 | 15.6 | 3.33 / 2.88 / 2.83 / 3.50 / 3.25 | `#695E52` |
| CENTER / CENTER2 (rows 1 and 4 on 20" THIN FLAT RIDE, section 8) | x1201; y 148 / 387 | 15.6 | 1.5 / 0.0 | `#695E52` |
| PEDAL (14" HI HATS' PEDAL row, 2026-11-20) | 1201, 547 (1201, 387 until 2026-11-29) | 15.6 | 3.00 (its ink ends about 12.5 units clear of the box at x 1265) | `#695E52` |
| BLEND POSITION 1 | 1269, 545 | 17.1 | 3.18 | `#A7A7A4` |
| BELL · BOW (under Blend 1; CENTER · BOW on 20" THIN FLAT RIDE) | 1249, 720 · 1409, 720 | 15.6 | 3.33 · 2.88 | `#695E52` |
| BLEND POSITION 2 | 1270, 783 | 17.1 | 2.98 | `#A7A7A4` |
| BOW · EDGE (under Blend 2) | 1249, 958 · 1409, 958 | 15.6 | 2.88 · 2.83 | `#695E52` |

Values drawn inside boxes use the same font in `#A7A7A4`; secondary values (note number) use `#695E52`. The PEDAL box's value (**CC 1**) is drawn like a stick box's: 15.6, spacing 2.0, `#A7A7A4`, centred. On 14" HI HATS the BLEND POSITION 1 and 2 labels and their end labels are not drawn (their knobs are hidden). Until 2026-11-20 the TUNING button's text was drawn like the preset name: 17.1, spacing 3.2, `#A7A7A4`, centred.

**Preset names** (approved by the owner on 2026-12-05 from the project session's mockups, `UI_mockup_sizes_rods.png`): one size smaller than the other values, the same for every preset: **16.1** in the CYMBAL box and **14.7** in its open list (17.1 and 15.6 until then; `kPresetNameSize`, `kPresetRowSize` in `plugin/PluginEditor.cpp`), the largest sizes at which the longest name, 22" RAVEN MEDIUM-THIN RIDE, fits in both with the margins as they are: in the box at its tightest letter spacing, 0.70, its ink 222.7 of 223 units (at 17.1 it would be 235.5); in the list (rows 261 units wide, letter spacing 2.5) 249.9, 11.1 to spare (261.4 at 15.6). Font, layout and boxes are unchanged; the other boxes and popups keep 17.1 and 15.6. The TUNING page's header keeps its 17 pixels: 22" RAVEN MEDIUM-THIN RIDE is 218.2 of its 260, and MODIFIED after it ends at x 303, clear of SAVE (x 340 at the smallest editor).

**DHammers logo** (approved by Kris 2026-11-17): the text "DHammers" in Pinyon Script Regular (section 1), not Calibri Light, at em size 48 (the font's units per em scaled to 48 design units). Its ink measures about 215 × 34 (Pinyon Script's outlines give 214.9 × 33.6; the approved mockup about 216 × 34) and is centred at 199.5, 950, so it spans about x 92–307 and y 933–967. It is filled with a vertical gradient over the ink's height, from `#8E7550` at the top to `#4A3D2D` at the bottom: a dark bronze gold, darker than the other gold accents. It is drawn above the background with the other labels, takes no clicks and has no hover state.

CENTER and CENTER2 are drawn like the other row labels but with tighter letter spacing. At the other labels' spacing (about 3), CENTER2 would reach x 1277, into the stick box at x 1265; at 1.5 and 0.0 both end about 7.5 units clear of it.

## 5. Palette
(sampled from the background artwork)

| Use | Colour |
|---|---|
| Background | `#0F0E0F` |
| Main labels, headers, values | `#A7A7A4` (labels `#A8A8A5`) |
| Knob labels (Velocity Sensitivity, Volume) | `#A09C99` |
| Row labels, knob end labels, secondary text | `#695E52` / `#62574C` / `#60554A` |
| Bronze accent | `#76624C` |
| Box outlines | `#534739` (preset and channel boxes), `#463C30` (row boxes) |
| Dropdown arrow | `#999489` |
| Divider lines | `#353231` |
| Title gradient | `#665E53` → `#A5A299` |
| "BRONZE" subtitle gradient | `#4C433B` → `#76624C` |
| Subtitle "MODELING INSTRUMENT" | `#5C5F5F` |
| Wireframe cymbal (section 11) | rose dark `#704A3A`, rose light `#DEB096`, lathe `#CDA06E`, gold `#ECC88C`, hot `#FFEED7`, flash `#FFF5E6` |
| The knob (section 6, "The knob") | body `#555555` to `#191919`; rim `#969696`, `#606060`, `#3C3C3C`, `#1A1A1A`, `#060606`, `#000000`; pointer `#B8B8B8`, its shadow black at alpha 0.48 |
| Knob position arcs (section 6) | track `#1C1A18`; the lit part from dark bronze `#5A4A36` to bright gold `#ECC88C` |
| Tabs (section 6, "Pages") | the active tab `#A7A7A4` with a `#76624C` line under it; the other `#695E52`, under the pointer `#A5A299` at 0.8 × its brightness (as Tympanis's) |
| DHammers logo (section 4) | gradient `#8E7550` (top) → `#4A3D2D` (bottom) |
| Bell hardware (section 11, 2026-11-26) | felt `#908C8A`, its fibres `#73706E`; washer `#605D5D`; wing nut `#AEAAA8`, its wings' back outlines 0.7 ×, highlights `#DED8D4` |
| Rod and sleeve (section 11, 2026-12-04) | sleeve `#4C4646`; rod `#BEB6B2`; thread `#D2CCC8` |
| Sizzle chain beads (section 11, 2026-12-04) | beads' outlines `#AEAAA8`, their highlight dots `#D0CCCA`; link wire `#5F5D5C` |
| SIZZLE CHAIN group's OFF \| ON boxes (section 6, "Pages", 2026-12-04) | border `#463C30` (`#76624C` under the pointer); the active box's border `#A5A299`, its text `#A7A7A4`; the other's text `#695E52` |
| 14" HI HATS' clutch and rod (section 11, 2026-11-20) | silver grey `#AEAAA8` (the reference's BGR `STEEL` 168, 170, 174) and `#888280` (`STEEL_D`); the rod 0.55 × `#888280` |
| 14" HI HATS' pedal (section 11, 2026-11-20) | lines `#7F7976` (BGR 118, 121, 127), highlights `#B2ADAA` (BGR 170, 173, 178); its far side 0.55 × `#7F7976` |
| Hit display (section 10) | a lit row's label `#A5A299`, its stick and note box borders `#76624C`. The 2D marks' colours (spot `#FFFFFF` → `#FFF1D6` → `#E9C88F` → `#C29A5B`, rings, edge arcs) went with the marks on 2026-10-27 |

Hover, open and selected states use only colours from this table.

## 6. Interactions
- **Knobs:** vertical drag; double-click resets to the default.
- **The knob** (approved by Kris 2026-11-24, from the project session's mockup, which showed the filmstrip and the drawn knob at the opening size on a Retina screen and 4× enlarged): all five knobs (Velocity Sensitivity, Volume, Pan, Blend Position 1 and Blend Position 2) are drawn by the plugin, in place of the `knob.png` filmstrip (91 frames of 128×128, about 7 o'clock to 5 o'clock, frame 45 at 12 o'clock).
  - Why: the filmstrip was 128 pixels a frame, scaled with the editor, so it was soft on Retina screens and at every editor size but 1536×1024 on a 1× screen. Drawn as vectors in design units under the editor's one transform (section 2), the knob is drawn at the screen's own resolution and sharp at any size. The plugin is 350 KB smaller without `knob.png`.
  - Size and centre: as the filmstrip's. c is the centre of the knob's 136×136 component, and the knob fits the 128×128 square inside it; only that square takes the mouse.
  - The pointer's angle: a = −150° + 300°·p, clockwise from 12 o'clock, where p is the knob's position 0–1 (the value that lights the arc), continuous (the filmstrip rounded it to one of 91 frames); at p = 0.5 it is at 12 o'clock, as frame 45 was.
  - Light: from the top left, and it stays fixed as the knob turns. The rim and the pointer's shadow do not rotate.
  - Drawn in this order, in design units:
    1. Body: a filled circle of radius 50.0 at c, a linear gradient from c + (−35.36, −35.36), `#555555`, to c + (35.36, 35.36), `#191919`.
    2. Rim: a circle of radius 49.9 at c, stroked 1.8 wide, a linear gradient between the same two points with stops at 0 `#969696`, 0.06 `#606060`, 0.14 `#3C3C3C`, 0.5 `#1A1A1A`, 0.8 `#060606` and 1.0 `#000000`.
    3. The pointer's shadow: the pointer's segment (below) moved by (+1.3, +1.3) in screen directions, not rotated; width 1.6, black at alpha 0.48, butt ends.
    4. Pointer: a line from c + 28·u to c + 45·u, with u = (sin a, −cos a); width 2.0, `#B8B8B8`, butt ends.
    5. The position arcs (below), after the knob.
  - Its colours are in the `palette` namespace (`plugin/ui/UiAssets.h`) with the others. Nothing is cached to an image: it is a few vector shapes, drawn at the screen's resolution. A knob repaints only its own component.
  - Checked in memory against the filmstrip (2026-11-24): one knob painted into a 136×136 image at scale 1 on `#0F0E0F` at p = f/90, against main's filmstrip frame f drawn the same way, for f = 0, 22, 45, 68 and 90: the mean absolute difference over the 128×128 square is 2.04–2.06 levels out of 255 per channel (the most is on the rim's anti-aliased outer edge at the top left and along the pointer's edges), and the arcs' pixels are identical.
- **Knob position arcs** (approved by Kris 2026-11-17): each of the five knobs (Velocity Sensitivity, Volume, Pan, Blend Position 1 and Blend Position 2) has a thin arc around it that shows its position. It is a second indicator; the knob's pointer stays.
  - Geometry: centred on the knob, radius 63 to the middle of the line, line width 2.5, butt (flat) ends. Angles are measured clockwise from 12 o'clock; the sweep is 300°, from −150° (7 o'clock) to +150° (5 o'clock), the knob's own range.
  - Track: the whole sweep in `#1C1A18`, drawn first, just above the background, so it is barely visible.
  - Lit part, unipolar knobs (Velocity Sensitivity, Volume, Blend Position 1 and 2): from −150° to −150° + 300°·p, where p is the knob's position 0–1, the value that turns the knob's pointer (for Volume the knob position, not the dB). Its colour at angle a goes from `#5A4A36` at −150° to `#ECC88C` at +150°, interpolated in sRGB by (a + 150)/300, so the line brightens toward its lit end and a full knob ends in bright gold.
  - Lit part, bipolar knob (Pan): from 0° (12 o'clock) to 300°·(p − 0.5), to the left or right. Its colour at angle a goes from `#5A4A36` at the centre to `#ECC88C` at full left or right, by |a|/150. At the centre nothing is lit.
  - Drawing: the line's stroked outline is the clip; inside it, wedges of at most 1°, each filled with the colour at its middle angle and overlapping the next by half a step, so the colour changes continuously with no steps or gaps; the first and last wedges reach 1° past the ends, so the clip alone makes the anti-aliased edges and the flat ends. It is drawn as vectors in design units under the editor's one transform (section 2), so at the screen's own resolution, Retina included.
  - Behaviour: drawn from the knob's value, so it follows a drag, a double-click to the default, the host's automation and preset and session loads. A knob repaints only its own component.
  - Not clipped: the line's outer edge is at radius 64.25, past the knob's 128×128 square. Each knob's component is 136×136 (4 units around the knob's 128×128 square, at the same centre); only the knob's 128×128 square takes the mouse, as before.
- **No mouse wheel:** the mouse wheel and trackpad scrolling change no value anywhere in the editor: not the knobs, the note boxes or the dropdowns. A value changes only by a deliberate click and drag, a menu choice or MIDI learn (and the host's automation of the five parameters). The wheel still scrolls the note list.
- **MIDI note box:** vertical drag changes the note. A click opens a menu: MIDI LEARN, RESET DEFAULT, NONE (unassign) and a scrollable list of every note, C-2 (0) to G8 (127), each with its number; the current note is outlined and in view. No separate Learn button is added.
- **Stick box:** where the preset has both stick versions, a click opens a TIP / SHOULDER popup. In every preset the bell and bow rows (BELL, BOW, BELL2, BOW2) have both; section 8 lists what each plays. EDGE is SHOULDER only in every preset: its box shows SHOULDER and opens nothing. In every preset BELL and BOW start on TIP and BELL2 and BOW2 on SHOULDER (section 8, "Default sticks"). Which rows offer the choice comes from the slot table (`StickDisplay::choice` in `plugin/SlotTable.h`). Each preset keeps its own choices: picking SHOULDER on a row in one preset leaves the other presets' rows as they are. The choices are saved with the session (section 9); they are not automatable parameters.
- **Dropdowns:** the preset dropdown is a list of 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH and 14" HI HATS, below its box (nine rows of 40 units, to y 813); the channel dropdown is a 4×4 grid below its box, right-aligned with it. A choice sets the preset or the channel.
- **PEDAL box** (14" HI HATS, 2026-11-20): a click opens a grid of CC 1–127 drawn like the MIDI CHANNEL box's (the same padding, text and hover outline): items 40×24 showing the number, 8 a row (16 rows, the last short), its left edge at x 1196 (the right column's) and its top just below the box (box bottom + 3): x 1196 to 1532, y 568 to 968 (y 408 to 808 until the PEDAL row moved below BOW2, 2026-11-29), over the blend knobs' area, empty on 14" HI HATS. The current CC is bright and the others in `#695E52`. A choice sets the pedal's CC (section 9), saved with the session; a click elsewhere closes the grid. Until 2026-11-21 the grid had items 61×40, 10 a row, right-aligned with the box (x 738 to 1364, y 408 to 944): it reached over the cymbal area, which drew over it.
- **Pages** (tuning code only; approved by Kris 2026-11-24 from the project session's mockups): the editor has two pages, **CYMBAL** and **TUNING**, as Tympanis has DRUM / KIT / TUNING. The two tabs (section 3) choose them: a click shows that page.
  - **Common to both:** the background with its title and subtitle, the tabs, the CYMBAL label and box, the MIDI CHANNEL label and box, and the DHammers logo. Changing the preset in the CYMBAL box on the TUNING page works as on the CYMBAL page, and the panel then shows the new preset's values.
  - **The CYMBAL page:** everything else in the editor, exactly as before the tabs: the wireframe cymbal and the hit display, the rows, the knobs and their arcs, the dividers and the −/+ and L/R marks, the column headers, and on 14" HI HATS the pedal. Apart from the tabs it draws as the editor did before them, bit for bit, at every size.
  - **The TUNING page:** the tuning panel (`docs/TUNING.md`; `TuningPanel`, unchanged in its contents, order, look, meters and buttons) in the page area, 460,100 to 1500,1000; everything that belongs only to the CYMBAL page is hidden.
  - **The panel's text is not scaled with the editor** (Kris chose this from the mockups): the panel is laid out and drawn at one physical pixel per pixel, as in the Tuning window, in the page area's rectangle on screen (whole pixels): 1040 × 900 pixels at 1536 × 1024, about 748 × 647 at the opening size 1104 × 736, about 650 × 563 at 960 × 640. So its text keeps the size it had in the window at every editor size; scaled with the editor it would shrink to 0.625 of that at the smallest size. Its transform is chosen so that, combined with the design's, it is exactly a translation by whole pixels in JUCE's float arithmetic wherever such a transform exists (84 of 97 editor sizes from 960 to 1536 in steps of 6, 1536 × 1024 and 1104 × 736 among them; at the others the scale is one float step from 1). On macOS this does not change how JUCE draws it: CoreGraphics combines the transforms itself, and JUCE's text path depends only on each glyph's own transform. Its list scrolls, and its layout follows the rectangle's width, as the window's did when resized. On a Retina display JUCE draws it at the display's scale, so it is sharp.
  - **The hidden page rests.** While the TUNING page shows, the wireframe cymbal is hidden: it draws nothing, its OpenGL context does not render (JUCE closes it while the view is hidden and opens it again when it shows), and its timer stops. The hits are still taken from the processor's queue, so it never fills, but dropped: not drawn, and the rows are not lit. Back on the CYMBAL page the cymbal shows as it is then (at rest, the hi-hat at the pedal's opening); the hits it missed are not replayed, and the rows' lights follow the same rule. While the TUNING page shows, the editor's 30 Hz update also skips the CYMBAL page's work (its notes, sticks, the hi-hat's opening and pedal CC, the MIDI learn pulse), which it catches up when the CYMBAL page shows again; the panel's timer, at 30 Hz, makes its meter text only when the readings it shows have changed. While the CYMBAL page shows, the panel's timer (its meters and refresh) stops; back on the TUNING page it shows the current preset (rebuilt if it changed), its values and its meters at once. The panel is made the first time the TUNING page opens and kept until the editor closes. This is also the groundwork for several cymbals: a KIT tab and a selected cymbal can be added later as Tympanis does.
  - **The SIZZLE CHAIN group** (approved by the owner on 2026-11-26 for #81, mockup `4A_tuning_switch_in_group.png`; added 2026-12-04; `docs/TUNING.md`, "Sizzle chain"): on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE only (hidden on the others), at the top of the panel's list, above ARTICULATIONS.
    - **Its header** is drawn like the part headers (ARTICULATIONS, WHOLE CYMBAL): a filled band (`#141313`) under a 2-unit bronze rule, **SIZZLE CHAIN** at 19 units in `#A7A7A4`, then the subtitle naming the six presets ("20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE only") in the subtitle colour (the part headers' bronze, `#76624C`). At its right, **CHAIN** (`#A7A7A4`) and an **OFF | ON** pair of boxes, each 56 × 26 with 4 between them, the right one in line with the rows' reset buttons, drawn like the stick boxes: a 2-unit border `#463C30` (`#76624C` under the pointer), the active box with border `#A5A299` and bright text (`#A7A7A4`), the other with dim text (`#695E52`). (The mockup was not in the repo; this follows #81's task description of it.)
    - **The subtitle does not fit** (reported, not redesigned). Measured in memory with the panel's font, it is 921 pixels wide with the 2026-12-05 names (761 before); the space between SIZZLE CHAIN and CHAIN is 333 pixels at the smallest editor and 723 at the largest. So it ends in "..." at every size: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" P... at the smallest, cut before "RIDE only" at the largest. #81's shorter subtitle (five nicknames, 467 pixels) was cut at the smallest size too. A shorter text needs a mockup.
    - **The boxes** show and set the preset's chain switch, at once (the sizzle fades in or out over 50 ms). It is session state, saved with the session (`chain_<preset id>`, only while on); the panel follows a session restored while it shows.
    - **Its rows:** the chain's eight values as slider rows like the others, each with its reset button: SIZZLE LEVEL, EDGE DRIVE, BOW DRIVE, BELL DRIVE, VELOCITY EFFECT (0 = none), STOPS AT (below a full hit), SWING (with the cymbal's motion), DAMPING (mostly high frequencies).
    - The group is Cymbalis's only for now: the chain's values live in their own small struct with their own keys (`plugin/dsp/ChainSettings.h`), not in the panel's code.
  - **The open page** is kept by the processor while the plugin instance lives (a new editor opens on it) and saved in the session as `editorPage` (0 CYMBAL, 1 TUNING), as Tympanis saves its page; a session without it opens on CYMBAL, and a lean build ignores it and has no tabs.
  - **History:** until 2026-11-24 the panel was the separate Tuning window, which a click within 6 units of the CYMBALIS title's ink opened and closed (since 2026-11-20); the title is part of the background again, as in a lean build. Until 2026-11-20 the TUNING button opened and closed the window (its outline `#A5A299` while open and `#76624C` on hover; and Cmd-click on the logo opened it too). The DHammers logo takes no clicks.
- **Preset switch:** the chosen preset's data is loaded into the one cymbal engine and plays from the next audio block (PORT_MAP, "602 and Bettis", decision 6). If the old cymbal is still ringing it fades out over 30 ms; it does not carry over. Notes, the MIDI channel and the knobs stay as they are; the rows play the stick choices of the chosen preset. 14" HI HATS plays its own notes (section 8) and takes the pedal where it is.
- Knob value readout while dragging: Velocity "100%", Volume "+0.0 dB", Pan "C" (or "L 35", "R 35"), Blend 1 "BELL 100 · 0 BOW", Blend 2 "BOW 100 · 0 EDGE".
- MIDI LEARN: the next note-on on the selected channel is assigned; the box pulses "LEARN" until then; clicking elsewhere cancels.
- Popups: background `#141313`, 2 px border `#534739`; hover outline `#76624C`; open outline `#A5A299`.
- **Popups never overlap the cymbal area** (400,40 to 1180,750; section 3): it is drawn with OpenGL, on top of other components, so it would hide them. Each popup also stays inside the window. Where they open (2026-11-21): the CYMBAL list x 61–338, y 437–733; the MIDI CHANNEL grid x 1254–1514, y 69–245; a note box's menu x 1320–1490, from 3 below its box (at most y 874, under BOW2); the TIP / SHOULDER popup x 1265–1411, from 3 below its box (at most y 568); the PEDAL grid x 1196–1532, y 408–808. The editor checks this in debug builds (`Content::showPopup`).

## 7. Nova Ride defaults
| Setting | Default |
|---|---|
| MIDI channel | 16 |
| BELL | TIP, C3 (60) |
| BOW | TIP, D3 (62) |
| EDGE | SHOULDER (fixed), E3 (64) |
| BELL2 | SHOULDER, C#3 (61) |
| BOW2 | SHOULDER, D#3 (63) |
| Blend Position 1 | Full BELL |
| Blend Position 2 | Full BOW |

Note naming uses the Logic/Ableton convention (60 = C3). The note number is always shown alongside the name.

The default notes are the same in every cymbal preset (section 8); 14" HI HATS has notes of its own (section 8, "14" HI HATS"). A new instance starts with them, and RESET DEFAULT in a note box's menu returns that row to the current preset's default. A saved session keeps the notes it stored: an EDGE saved unassigned, as every session from before 2026-10-24 has it unless a note was given, stays unassigned.

**Blend knobs have no MIDI notes of their own.** They change the character of the existing slots:
- Blend 1 moves the BELL notes from full bell toward a bell/bow mix.
- Blend 2 moves the BOW notes from full bow toward a bow/edge mix.

Blend 2 inherits the engine's hard bow-to-edge switch near position 0.45 (PORT_MAP, engine as-is).

## 8. Slots

The rows, their base positions, blends and default notes are the same in every cymbal preset; what each row plays depends on the preset. Notes are per row and are kept across the cymbal presets. 14" HI HATS is the exception: notes of its own (below); it has the five rows too since 2026-11-29 (two until then).

A preset can name a row: 20" THIN FLAT RIDE labels its bell rows CENTER and CENTER2 (`PresetSlot::label` in `plugin/SlotTable.h`). The name is shown only. The row keeps its notes, its MIDI behaviour and its session keys (`note_BELL`, `note_BELL2`).

| Slot | Base position | Blend | Default note |
|---|---|---|---|
| BELL | 1.0 | Blend 1: 1.0 → 0.5 | C3 (60) |
| BOW | 0.5 | Blend 2: 0.5 → 0.0 | D3 (62) |
| EDGE | 0.0 | — | E3 (64) |
| BELL2 | 1.0 | Blend 1: 1.0 → 0.5 | C#3 (61) |
| BOW2 | 0.5 | Blend 2: 0.5 → 0.0 | D#3 (63) |

**Default sticks** (approved by Kris, 2026-10-31), the same in every preset:

| Row | Starts on |
|---|---|
| BELL (CENTER on 20" THIN FLAT RIDE) | TIP |
| BOW | TIP |
| EDGE | SHOULDER (fixed) |
| BELL2 (CENTER2 on 20" THIN FLAT RIDE) | SHOULDER |
| BOW2 | SHOULDER |

These are a new instance's sticks (`defaultStick` in `plugin/SlotTable.h`); a saved session keeps the sticks it stored (section 9). Until 2026-10-31 every row with a choice started on TIP, except on NOVA RIDE (now 20" MEDIUM NOVA RIDE), whose BELL started on SHOULDER and BELL2 on TIP.

**20" MEDIUM NOVA RIDE** (`resources/presets/nova_ride.bake.json`; named NOVA RIDE until 2026-12-04)

| Slot | Default (stick) | Other stick choice | Stick box |
|---|---|---|---|
| BELL | `bell_tip` (TIP) | `bell_shoulder` (SHOULDER) | TIP / SHOULDER popup |
| BOW | `bow_tip` (TIP) | `bow_shoulder` (SHOULDER) | TIP / SHOULDER popup |
| EDGE | `edge` (SHOULDER) | — | SHOULDER (fixed) |
| BELL2 | `bell_shoulder` (SHOULDER) | `bell_tip` (TIP) | TIP / SHOULDER popup |
| BOW2 | `bow_shoulder` (SHOULDER) | `bow_tip` (TIP) | TIP / SHOULDER popup |

The bell and bow articulations are the four overlays (`bell_shoulder.json` and so on), so any bell or bow row can play either stick. **edge** is a copy of `bow_shoulder` played at the edge position, 0.0 (bake entry `EDGE`, `"copy_of": "BOW2"`). It is tuned on its own (`docs/TUNING.md`) and starts with bow_shoulder's level trim. Nova had no edge captures; until 2026-10-17 its EDGE row played the base preset at the edge position, which is gone from the bake. Since 2026-11-27 it plays Kris's edge captures (edge v2, `docs/PORT_MAP.md`, "NOVA RIDE edge v2"); the row and its stick box are unchanged.

**20" THIN FLAT RIDE** (`resources/presets/stine_flat_ride.bake.json`; named STINE FLAT RIDE until 2026-12-04; since 2026-11-23 in the place of SMOKE FLAT RIDE, the 602, with its rows: `docs/PORT_MAP.md`, "Stine Flat Ride"): no bell. Its bell rows play **center**, a copy of its bow that is tuned on its own (`docs/TUNING.md`). The existing bow and center are TIP. Their SHOULDER versions, **bow_shoulder** and **center_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | Label | TIP | SHOULDER | Stick box |
|---|---|---|---|---|
| BELL | CENTER | center (`CENTER`: a copy of `BOW`) | center_shoulder (`CENTER_SHOULDER`: a copy of `CENTER`) | TIP / SHOULDER popup |
| BOW | BOW | bow (`BOW`: the base preset at the bow) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | EDGE | — | edge (`EDGE`: the base preset at the edge) | SHOULDER (fixed) |
| BELL2 | CENTER2 | center | center_shoulder | TIP / SHOULDER popup |
| BOW2 | BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

Each copy has its own level trim, initialised to its source's.

CENTER and CENTER2 strike where the bell rows do, at 1.0 − 0.5·blend_1. STINE's position weights are flat (no bell ratios, neutral edge ratios), so position does not change its excitation, and untuned, CENTER plays the bow's level at any Blend 1 setting. The only effect of position is through the MF/LF build-up, which STINE has on (as Bettis and Swish): a strike at 0.75 or above counts with the bell weights. (SMOKE FLAT RIDE, the 602, played the same way, with its build-up off.)

**20" PAPER-THIN RIDE** (Bettis, `resources/presets/hammered_thin_ride.bake.json`; named HAMMERED THIN RIDE until 2026-12-04): no overlays. The existing bell and bow are TIP. Their SHOULDER versions, **bell_shoulder** and **bow_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow (`BOW`) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

Each copy has its own level trim, initialised to its source's. In both presets BELL and BOW (CENTER and BOW on 20" THIN FLAT RIDE) start on TIP, BELL2 and BOW2 (CENTER2 and BOW2) on SHOULDER ("Default sticks" above). The blend knobs move whichever rows play, with either stick. In 20" THIN FLAT RIDE, Blend 1 moves CENTER and CENTER2, and its end labels read CENTER · BOW.

**22" SWISH** (22" China, `resources/presets/swish.bake.json`; named SWISH until 2026-12-04): the bell is the base preset at the bell position with the v11 bell ratios (TIP); its SHOULDER version, **bell_shoulder**, is a copy of it, tuned on its own. The bow has two overlays, **bow_tip** (with the stick click) and **bow_shoulder** (without it). They are not separate captures: the overlays only set the stick click gain (6.0 and 0.0), so the two play the same data apart from the click and their level trims (+8.86 and +8.96 dB). The edge is the base preset at the edge position (SHOULDER).

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`: no overlay, position 1.0) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow_tip (`BOW`: `bow_tip.json`) | bow_shoulder (`BOW_SHOULDER`: `bow_shoulder.json`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`: no overlay, position 0.0) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow_tip | bow_shoulder | TIP / SHOULDER popup |

BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER ("Default sticks" above). bell_shoulder has its own level trim, measured with BELL's target (`docs/PORT_MAP.md`, "Swish").

**22" RAVEN MEDIUM-THIN RIDE** (20" dry ride, `resources/presets/raven.bake.json`): as 20" PAPER-THIN RIDE, no overlays. The existing bell and bow are TIP. Their SHOULDER versions, **bell_shoulder** and **bow_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow (`BOW`) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER ("Default sticks" above). Each copy starts with its source's level trim (`docs/PORT_MAP.md`, "Raven").

**24" EXTRA PAPER-THIN RIDE** (`resources/presets/paperthin.bake.json`, added 2026-11-21, named EXTRA PAPER THIN 24" until 2026-12-04; a 24" extra paper thin ride): as 22" RAVEN MEDIUM-THIN RIDE, no overlays (`docs/PORT_MAP.md`, "Extra Paper Thin Ride 24""). The existing bell and bow are TIP. Their SHOULDER versions, **bell_shoulder** and **bow_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow (`BOW`) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER ("Default sticks" above), with every preset's default notes; the Blend Position knobs act as on the other rides. Each copy starts with its source's level trim (`docs/PORT_MAP.md`, "Extra Paper Thin Ride 24"").

**16" THIN CRASH** (`resources/presets/azcrash.bake.json`, added 2026-11-22; a 16" crash): as 24" EXTRA PAPER-THIN RIDE, no overlays (`docs/PORT_MAP.md`, "Crash 16""). The existing bell and bow are TIP. Their SHOULDER versions, **bell_shoulder** and **bow_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow (`BOW`) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER ("Default sticks" above), with every preset's default notes; the Blend Position knobs act as on the other rides. Each copy starts with its source's level trim (`docs/PORT_MAP.md`, "Crash 16"").

**18" MEDIUM-THIN CRASH** (`resources/presets/crash18.bake.json`, added 2026-11-29; an 18" crash, a preset of its own; a session with DARK CRASH 18", removed on 2026-12-05, never maps onto it): as 16" THIN CRASH, no overlays (`docs/PORT_MAP.md`, "Crash 18""). The existing bell and bow are TIP. Their SHOULDER versions, **bell_shoulder** and **bow_shoulder**, are copies of them, tuned on their own; untuned they play exactly as their TIP versions.

| Slot | TIP | SHOULDER | Stick box |
|---|---|---|---|
| BELL | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`: a copy of `BELL`) | TIP / SHOULDER popup |
| BOW | bow (`BOW`) | bow_shoulder (`BOW_SHOULDER`: a copy of `BOW`) | TIP / SHOULDER popup |
| EDGE | — | edge (`EDGE`) | SHOULDER (fixed) |
| BELL2 | bell | bell_shoulder | TIP / SHOULDER popup |
| BOW2 | bow | bow_shoulder | TIP / SHOULDER popup |

BELL and BOW start on TIP, BELL2 and BOW2 on SHOULDER ("Default sticks" above), with every preset's default notes; the Blend Position knobs act as on the other rides. Each copy starts with its source's level trim (`docs/PORT_MAP.md`, "Crash 18"").

**14" HI HATS** (`resources/presets/hihat.bake.json`, made by `tools/bake_hihat.py`; added 2026-11-20; a placeholder name until Kris names it): a pair of 14" hats with a pedal (`docs/PORT_MAP.md`, "Hi-hat"). Since 2026-11-29 it has the cymbals' five rows (until then two, BOW on TIP and EDGE, each with a fixed stick, and the editor hid BELL, BELL2 and BOW2):

| Row | TIP plays | SHOULDER plays | Stick box | Default note |
|---|---|---|---|---|
| BELL | bell (`BELL`, the inferred bell) | bell_shoulder (`BELL_SHOULDER`) | TIP / SHOULDER, starts on TIP | F2 (53) |
| BOW | tip (`TIP`) | bow_shoulder (`BOW_SHOULDER`) | TIP / SHOULDER, starts on TIP (fixed on TIP until 2026-11-29) | F#1 (42) |
| EDGE | edge (`EDGE`) | — | SHOULDER (fixed) | A#1 (46) |
| BELL2 | bell (`BELL`) | bell_shoulder (`BELL_SHOULDER`) | TIP / SHOULDER, starts on SHOULDER | none |
| BOW2 | tip (`TIP`) | bow_shoulder (`BOW_SHOULDER`) | TIP / SHOULDER, starts on SHOULDER | none |

- **The bell and the shoulder entries** (2026-11-29): BELL is inferred (the hats have no bell captures) and strikes on TIP's path; BELL_SHOULDER and BOW_SHOULDER start as exact copies of BELL and TIP, to be tuned in the plugin with NOVA SHOULDER PROFILE (`docs/TUNING.md`; `docs/PORT_MAP.md`, "Hi-hat", "The bell (inferred)").
- **Notes of its own.** The default notes are General MIDI's closed and open hi-hat for BOW and EDGE, F2 for BELL, none for BELL2 and BOW2. The hi-hat keeps its notes apart from the cymbals' (choosing it does not change the cymbals' notes, and the reverse); RESET DEFAULT gives 53, 42, 46 and none. They are saved with the session as `note_hihat_BELL`, `note_hihat_BOW`, `note_hihat_EDGE`, `note_hihat_BELL2` and `note_hihat_BOW2` (section 9).
- **FOOT** (the hats closed by the pedal) and **SPLASH** (the foot splash: the pedal closed and quickly reopened, since 2026-11-26) have no row and no note: the pedal plays them. The pedal is a MIDI CC (section 9), taken on every MIDI channel: its value / 127 is the openness, 0 closed, 127 open; every strike takes the openness at its note-on, closing the pedal chokes what rings, opening it opens up the hits that ring on the TIP path (TIP, BELL and their shoulder copies) and EDGE (since 2026-11-21; `docs/PORT_MAP.md`, "Hi-hat", "Opening"), closing it from 0.15 or more to below 0.05 plays FOOT (also a tap to closed too short for the smoothed openness to get there, since 2026-11-26), and reopening it to SPLASH REOPEN within SPLASH WINDOW of a FOOT plays SPLASH (`docs/TUNING.md`, "14" HI HATS: the foot splash").
- **Its UI** (2026-11-20): the wireframe area draws the pair of hats, which open with the pedal (section 11, "14" HI HATS"); the hits flash on the top cymbal (BELL and BELL2 on its bell, BOW and BOW2 at the bow, EDGE at the edge; FOOT and SPLASH draw no hit); the left column shows the pedal (section 11, "The pedal"); the right column has a PEDAL row below its rows (section 3; below BOW2 since 2026-11-29). The Blend Position knobs do nothing on it (each row strikes at its base position), so the editor hides them, their labels and their end labels while 14" HI HATS is chosen; their host parameters stay and keep their values. Until 2026-11-20 the wireframe area drew nothing on 14" HI HATS, its hits were not drawn and its blend knobs showed.

## 9. Parameters — exactly these five, no others
Placeholder ranges until Kris revises them. At the defaults the plugin sounds the same as the Python engine.

| Parameter ID | Knob | Range | Default | Behaviour | Readout |
|---|---|---|---|---|---|
| `velocity_sensitivity` | Velocity Sensitivity | 0–1 (shown 0–100%) | **1.0 (100%)** | Engine velocity = vf + s·(v_in − vf), where v_in = MIDI velocity / 127, vf = 100/127 and s is this parameter. At 100% this is the engine's own velocity response; at 0% every hit plays at velocity 100 | `100%` |
| `volume_db` | Volume | −60 to +6 dB | **0 dB** | Output gain. Knob curve dB = 6 − 66·(1 − p)², p = knob position 0–1, so 0 dB sits at p ≈ 0.70. Smoothed (no zipper noise) | `+0.0 dB` |
| `blend_1` | Blend Position 1 (BELL → BOW) | 0–1 (shown 0–100%) | **0 (full BELL)** | BELL and BELL2 strike at position 1.0 − 0.5·blend_1 (1.0 = bell, 0.5 = bow). Read at strike time | `BELL 100 · 0 BOW` |
| `blend_2` | Blend Position 2 (BOW → EDGE) | 0–1 (shown 0–100%) | **0 (full BOW)** | BOW and BOW2 strike at position 0.5 − 0.5·blend_2 (0.5 = bow, 0.0 = edge). Read at strike time. The engine's bow-to-edge excitation switches abruptly near position 0.45 (engine as-is) | `BOW 100 · 0 EDGE` |
| `pan` | Pan | −1 to +1 | **0 (centre)** | Overall stereo pan of the cymbal, to place it in a mix (added 2026-10-25 at Kris's request). Applied after Volume, as the last stage, smoothed over 20 ms like the volume (linearly: it runs through 0). At centre the output is exactly as without it | `C`; else `L n` / `R n`, n = round(\|p\| × 100), e.g. `L 35` |

**Pan law.** Each input channel is placed at a position and panned at constant power; both move together:
- p ≤ 0: posL = −1, posR = 1 + 2p; p > 0: posL = −1 + 2p, posR = +1.
- A channel at pos goes to the left output with cos((pos + 1)·π/4) and to the right with sin((pos + 1)·π/4).
- outL = L·gL(posL) + R·gL(posR); outR = L·gR(posL) + R·gR(posR).

At p = 0 that is L to L and R to R, unchanged (the stage is skipped). At −1 everything goes to the left output and the right output is 0; at +1 everything goes to the right. A hard-panned output is the sum of both channels, so its peak can be up to twice a channel's. The output meter of the TUNING page reads after Pan.

EDGE always strikes at position 0.0. All five are automatable. No other parameters. Their host-visible names and value texts are the same in every preset; on 20" THIN FLAT RIDE, Blend Position 1 still reads BELL → BOW in the host, although its knob labels read CENTER · BOW.

Pan is saved with the session like the other four; a session saved before it existed loads with pan at centre.

Non-automatable state saved with the session: MIDI channel, note per slot (the cymbals' `note_BELL` …, the hi-hat's own `note_hihat_BOW` and `note_hihat_EDGE`, and since 2026-11-29 `note_hihat_BELL`, `note_hihat_BELL2` and `note_hihat_BOW2`), stick per slot and preset (rows with a choice), current preset, editor size, with the tuning code the editor's page (`editorPage`, 0 CYMBAL or 1 TUNING, section 6; a session without it opens on CYMBAL), and the hi-hat's pedal CC (`pedalCc`, 1–127, default 1, the mod wheel; read on every MIDI channel since 2026-11-21, until then only on the MIDI channel; per instance; set in 14" HI HATS' PEDAL box, section 3, since 2026-11-20). A session without a row's note key gives the row its default note, and one without `pedalCc` CC 1. 20" MEDIUM NOVA RIDE's sticks keep the session keys they had before the other presets offered a choice (`stick_BELL`, …); the other presets' keys name the preset (`stick_smoke_flat_ride_BELL`, `stick_hammered_thin_ride_BOW2`, `stick_swish_BOW`, …; 14" HI HATS' `stick_hihat_BELL`, `stick_hihat_BOW`, `stick_hihat_BELL2` and `stick_hihat_BOW2` since 2026-11-29: a session saved before has none of them, nor the three new notes, so it gets the defaults, BOW on TIP as it played). A session without a key gives the row its default stick (section 8): a session saved before 2026-10-14 has no stick keys, and one saved from 2026-10-14 to 2026-10-17 only 20" MEDIUM NOVA RIDE's, so their other rows start as a new instance's do.

## 10. Hit display

Approved by Kris, 2026-10-25. UI only: it changes nothing in the sound and adds no parameter. Each strike shows on the cymbal, where it landed, and the row that played it lights up for a moment. Until 2026-10-27 a strike was a short 2D mark drawn over the photo; since then it is drawn on the wireframe cymbal (section 11): the cymbal flexes and tilts and flashes where it was struck.

**From the audio thread to the editor.**
- At each strike that a note-on plays, the processor writes one event into a lock-free single-producer, single-consumer FIFO, preallocated with room for 64 events: the row, the strike position (0 edge, 0.5 bow, 1 bell, after the blend knobs), the engine velocity (after Velocity Sensitivity) and the stick (TIP or SHOULDER, as the row's stick box shows it). See `CymbalisProcessor::pushHit` and its call in `strikeSlots` (`plugin/PluginProcessor.cpp`).
- That write is all the audio thread does for the display. It never repaints, triggers an async update, posts a message, locks or allocates. When the FIFO is full the event is dropped. With no editor open nothing reads the FIFO, so it fills and later events are dropped; an editor that opens discards what waited.
- The editor reads the FIFO on its timer and keeps up to 16 hits (`HitTracker`, `plugin/ui/HitDisplay.h`); when full, the oldest is dropped, and a hit is dropped once it is older than 6 s. The tracker's own timer runs at 30 Hz only while it keeps a hit and stops when it keeps none; each tick hands the hits to the cymbal, which draws a frame. While it keeps none, the editor's existing 30 Hz timer (notes, MIDI learn) reads the FIFO, and a hit starts the tracker's timer.

**Where a strike lands.**
- Each preset has a bell (or centre) zone as a fraction of the cymbal's radius: its shape's bell radius (`CymbalShape::bell` in `plugin/ui/CymbalShapes.h`, the slot table's `PresetInfo::shape`): 20" MEDIUM NOVA RIDE 0.22, 20" THIN FLAT RIDE 0.16 (centre zone; unchanged with its own shape, 2026-12-04), 20" PAPER-THIN RIDE 0.19 (unchanged with its 2026-12-04 look), 22" SWISH 0.19, 22" RAVEN MEDIUM-THIN RIDE 0.22, 24" EXTRA PAPER-THIN RIDE 0.20, 16" THIN CRASH 0.25, 18" MEDIUM-THIN CRASH 0.28 (its bell up to the bright ring at its edge, 0.278–0.292), 14" HI HATS 0.37 (its top cymbal, which the hits strike: BELL and BELL2 on its bell, 0.6 × 0.37 = 0.22, since 2026-11-29, as a bell row's hits on the cymbals; BOW and BOW2 at its bow, (0.37 + 0.95) / 2 = 0.66; EDGE at 0.97; FOOT and SPLASH, played by the pedal, draw no hit). 20" MEDIUM NOVA RIDE's was 0.40 until its new bell (2026-10-28, section 11); 22" SWISH's was 0.22 until its new shape (round 3, 2026-10-28, section 11). Until 2026-10-27 they were the slot table's `bellRadius`, measured on the photos: 20" PAPER-THIN RIDE 0.40 and 22" RAVEN MEDIUM-THIN RIDE 0.29, the others as then.
- Radius fraction from strike position p, linear between p = 1.0 → 0.6 × bell radius, p = 0.5 → (bell radius + 0.95) / 2, and p = 0.0 → 0.97.
- Angle: 4 to 5 o'clock, 45° clockwise from 3 o'clock plus a random offset uniform in ±12°. The editor draws the random number, never the audio thread.
- Zone: bell when the radius fraction is below the bell radius, edge when it is 0.9 or more, bow otherwise. How the cymbal moves and flashes: section 11, "Motion on hits".

**How a strike looks.** The 2D marks (a spot with a ripple ring and a bell ring, or an arc on the rim, over the photo) were removed on 2026-10-27. A strike now moves the wireframe cymbal and flashes where it struck (section 11).

**Row highlight.** For T = 0.25 + 0.25·v seconds after a row's latest strike (v its engine velocity; as long as the mark lasted, and as the flash lasts now), the row's label is drawn in `#A5A299` and its stick and note box borders in `#76624C` (hover and open outlines still win). Then they return to their normal colours.

**Drawing.** The 2D marks' cached images (the part "Drawing cheaply") went with them. How the cymbal is drawn and kept clear of the audio: section 11, "Rendering".

## 11. Wireframe cymbal

Approved by Kris, 2026-10-27, from mockups made with `docs/ui/wireframe_reference.py` (Python, documentation only: not built, not run in CI); its second round approved 2026-10-28 (below: NOVA RIDE's new bell and bow, gold lathing measured from the photos, HAMMERED THIN RIDE's dents, SMOKE FLAT RIDE's lighter gold body); its third round, SWISH, approved by Kris on 2026-10-28 from mockups made from new photos of the cymbal (below: its new bell and profile, gold lathing, a copper bell and band, dents in three zones, lathe lines that follow the dents); its fourth round, 22" RAVEN MEDIUM-THIN RIDE, approved by Kris on 2026-10-28 (below: lathing measured from its photo, power-hammer dents along a spiral pressed into the mesh); and the new preset KONSTAN CRASH 18", approved by Kris on 2026-10-28 (below: fully lathed, shallow hand-hammered dents in the mesh, the lathe lines following them, its photo brightness compressed by `lumGamma`). UI only: the sound is unchanged and there are no new parameters. It replaces the photos and the 2D hit marks: each preset's cymbal is drawn as a rose-bronze wireframe in three-quarter view. When struck, the cymbal tilts in a slow circle, its plate-mode patterns light up and flex, and a flash appears where it was hit. Each preset has its own shape, lathed zones and hammering.

The reference's numbers are the specification; its colours are OpenCV BGR, given here as RGB. Code: `plugin/ui/CymbalShapes.h` (the shapes), `plugin/ui/CymbalModel.*` (geometry, colour, motion; plain C++), `plugin/ui/CymbalView.*` (drawing), `plugin/ui/HitDisplay.*` (`HitTracker`: the hits and the lit rows).

**Where it is drawn.**
- The cymbal area: 400,40 to 1180,750 (section 3), over the background image and under every control.
- **Every cymbal at its true size against the others** (since 2026-12-05, approved by the owner from the project session's mockup `UI_mockup_sizes_rods.png`): each is drawn at R / 12 of the common on-screen radius (345 design units), its `drawScale` (below): 24" EXTRA PAPER-THIN RIDE 1 (345), 22" SWISH and 22" RAVEN MEDIUM-THIN RIDE 0.917 (316.25), the three 20" rides 0.833 (287.5), 18" MEDIUM-THIN CRASH 0.75 (258.75), 16" THIN CRASH 0.667 (230); 14" HI HATS 0.583 (201.25, its own scale, below). The centre stays where it was for every preset. Before, every cymbal was drawn at the same radius (22" SWISH the size of the 20" cymbals, as its photo was, and so 24" EXTRA PAPER-THIN RIDE and 18" MEDIUM-THIN CRASH), but 16" THIN CRASH at 0.8 of it (Kris, 2026-11-22) and the hi-hat at 270. Their rims on screen at rest, measured in memory (left to right, design units): 24" 699 wide (as before), 22" SWISH 645 (705 before) and RAVEN 639 (699), 20" 580 (699), 18" 521 (699), 16" 463 (556), 14" HI HATS 408 (547). Heights are fractions of each cymbal's own R.
- Camera, as the reference's `project()`: elevation 38°, centre 787,400, scale 345 design units per cymbal radius, perspective distance 5 radii. A point X, Y, Z (radius 1) goes to yv = Y sin e − Z cos e, zv = Y cos e + Z sin e, p = 5 / (5 − zv), screen 787 + 345·X·p, 400 + 345·yv·p. 14" HI HATS' centre and scale are its own: 787,430 and 201.25, 345 × 7 / 12 (270 until 2026-12-05; `CymbalShape::cx`, `cy`, `scale`; the reference's `hihat_draw` and `HIHAT_SCALE`), the same view and distance (5 radii); its 14" hats are drawn at their true size against the other cymbals.

**20" THIN FLAT RIDE has its own shape since 2026-12-04** (`kStineShape`, the reference's `stine`; below). From 2026-11-23 until then it was drawn with SMOKE FLAT RIDE's shape ("Same wireframe render as smoke"), `kSmokeShape`, which the plugin no longer has; the reference keeps SMOKE's entry as history. The approvals of SMOKE FLAT RIDE's drawing (2026-10-27 and 2026-10-28) and its photo stay as they were; where this section describes SMOKE's drawing (its tint, its radial strokes) it names SMOKE FLAT RIDE.

**Geometry per preset.** `plugin/ui/CymbalShapes.h` holds one entry per preset, copied from the reference's `CYMBALS` table: R in inches, the profile points (radius and height in inches; up to 15), the bell radius fraction, the lathe and fine-lathe zones, the hammering style and zone, 22" RAVEN MEDIUM-THIN RIDE's bell grooves, and the 2026-10-28 fields below. The slot table's `PresetInfo::shape` points to it.

| Preset | Shape | R (in) | Bell | Hammering, zone | Lathe zones | Fine lathe |
|---|---|---|---|---|---|---|
| 20" MEDIUM NOVA RIDE | `nova` | 10 | 0.22 | scale, 0.43–0.925 (drawn) | — | — |
| 20" THIN FLAT RIDE | `stine` (`smoke` until 2026-12-04) | 10 | 0.16 | one dent zone, 0.045–0.85 (dents in the mesh; hammer zone 0.03–0.855) | — | — |
| 20" PAPER-THIN RIDE | `hammered` | 10 | 0.19 | dimple, 0.43–0.92 (dents in the mesh) | — | — |
| 22" SWISH | `swish` | 11 | 0.19 | three dent zones (dents in the mesh) | — | — |
| 22" RAVEN MEDIUM-THIN RIDE | `raven` | 10 | 0.22 | power-hammer dents along a spiral, 0.24–0.93 (dents in the mesh; hammer zone 0.235–0.935) | — | — (bell grooves 0.073–0.166) |
| 24" EXTRA PAPER-THIN RIDE | `paperthin` | 12 | 0.20 | three dent zones, 0.05–0.93 (dents in the mesh; hammer zone 0.04–0.94) | — | — |
| 16" THIN CRASH | `azcrash` | 8 | 0.25 | one dent zone, 0.28–0.70 (dents in the mesh; hammer zone 0.28–0.70) | — | — (grooves 0.725–0.915, in its copper band) |
| 18" MEDIUM-THIN CRASH | `crash18` | 9 | 0.28 | two dent zones, the bell 0.10–0.27 and the bow 0.31–0.97 (dents in the mesh; hammer zone 0.30–0.97) | — | — |

The 2026-10-28 fields (20" MEDIUM NOVA RIDE, 20" PAPER-THIN RIDE and SMOKE FLAT RIDE in round 2, 22" SWISH in round 3, 22" RAVEN MEDIUM-THIN RIDE in round 4, 24" EXTRA PAPER-THIN RIDE with the two 2026-11-21 fields below, 16" THIN CRASH with the 2026-11-22 field below, 18" MEDIUM-THIN CRASH (2026-11-29, no new field), 20" THIN FLAT RIDE (2026-12-04: three copper zones, and its `hardware`, below), and 20" PAPER-THIN RIDE's 2026-12-04 look (no new field); the defaults are no gold, no tint, no copper, edges on, gold step 0.012, no photo table, `lumGamma` 1, the bell ring 2 units, not dented):

| Field | 20" MEDIUM NOVA RIDE | 20" PAPER-THIN RIDE | 20" THIN FLAT RIDE | 22" SWISH | 22" RAVEN MEDIUM-THIN RIDE | 24" EXTRA PAPER-THIN RIDE | 16" THIN CRASH | 18" MEDIUM-THIN CRASH |
|---|---|---|---|---|---|---|---|---|
| `gold` zones (from, to, strength; default strength 1) | 0.025–0.355, 0.373–0.397, 0.958–1.0 | 0.025–0.205, 0.230–0.405, 0.90–1.0 (until 2026-12-04: 0.025–0.405, 0.90–1.0 at 0.6) | 0.02–0.858, 0.877–0.893, 0.957–0.970 | 0.19–0.52, 0.745–1.0 | 0.039–0.073, 0.170–0.22, 0.945–0.965, 0.975–1.0 | 0.02–0.945, 0.975–0.982 | 0.02–0.725, 0.915–1.0 | 0.302–1.0 (the bow) |
| `tint` (gold metal, no lathe lines) | — | — | — (SMOKE's shape: 0.0–0.857) | — | — | — | — | — |
| `copper` (copper patina, round 3; up to three zones since 2026-12-04) | — | 0.205–0.230 (the dark band, 2026-12-04; `copperK` 0.28) | 0.858–0.877, 0.893–0.957, 0.970–1.0 (the three dark bands at the edge; the rim zone at its own level 0.33 since 2026-12-05) | 0.0–0.19 (the bell), 0.52–0.745 (the band) | — | 0.945–0.975, 0.982–1.0 (the two dark bands at the edge) | 0.725–0.915 (the groove band, dark bronze) | 0.02–0.278 (the bell, darkened), 0.292–0.302 (the dark groove outside its ring) |
| `goldLines` (extra edge lines) | — | — | — (SMOKE's shape: 0.885, 0.965) | — | — | — | — | — |
| `zoneEdges` (edge lines at the gold zones' bounds) | yes | yes (since 2026-12-04 its `edgeLines` instead: 0.405, 0.90) | no (its `edgeLines` instead: 0.885, 0.9635) | yes | yes | no (its `edgeLines` instead) | no (its `edgeLines`, empty: no rings at all) | no (its `edgeLines` instead: 0.081, 0.285) |
| `goldStep` (lathe lines in the gold zones) | 0.006 | 0.006 | 0.022 | 0.014 | 0.006 | 0.022 | 0.02 | 0.022 |
| photo brightness table, `lumSmooth` | `kNovaPhotoLum`, 9 | `kHammeredPhotoLum`, 9 | `kPaperThinPhotoLum` (the flat table), 9 | `kSwishPhotoLum`, 9 | `kRavenPhotoLum`, 9 | `kPaperThinPhotoLum` (flat: 0 for the first four entries, 100 for the rest), 9 | `kPaperThinPhotoLum` (the same flat table), 9 | `kPaperThinPhotoLum` (the same flat table), 9 |
| `lumGamma` (lum_gamma: the brightness compressed toward 1) | 1 | 1 | 1 | 1 | 1 | 1 | 1 | 1 |
| `bellLine` | no: the bell ring is 1 unit | no | no | no | no | no | no | no |
| `dented` | no | yes (`Dents`, below) | yes (`Dents`, below: one dent zone, the lines following the dents) | yes (`Dents`, below: three dent zones, the lines following the dents) | yes (`Dents`, below: dents along a spiral) | yes (`Dents`, below: three dent zones, the lines following the dents) | yes (`Dents`, below: one dent zone, the lines following the dents) | yes (`Dents`, below: two dent zones, the bell and the bow, the lines following the dents) |

20" MEDIUM NOVA RIDE's profile (2026-10-28: a bell like 22" RAVEN MEDIUM-THIN RIDE's, its edge at 2.2", and a longer, shallower bow down to the flat ring), in inches: 0.0 0.90, 0.5 0.88, 1.3 0.74, 1.8 0.53, 2.05 0.41, 2.25 0.35, 2.45 0.33, 4.1 0.33, 5.0 0.40, 6.0 0.55, 7.0 0.71, 7.85 0.80, 8.45 0.75, 9.2 0.45, 10.0 0.0. The gold zones are measured from the photos (rim radius: Nova 354 px, Hammered 354.5, Smoke 356.5 = 10"): NOVA one lathed area from the hole to 3.55", a narrow ring 3.73–3.97", a band at the rim from 9.58"; HAMMERED one area from the hole to 4.05" (the bell included) and a dimmer band at the rim from 9.0"; SMOKE the lighter gold body to 8.57", then the dark lathed edge band, with bright narrow rings at 8.85" and 9.65".

20" MEDIUM NOVA RIDE's rose bronze (2026-11-27, approved from the project session's mockups, "Darker 2"): 0.62 × the common colour, `#452E24` to `#8A6D5D` (ROSE_DARK and ROSE_LIGHT, `#704A3A` and `#DEB096`, both scaled by 0.62: `roseK` in `CymbalShapes.h`, the reference's `rose_k`). It applies wherever the rose bronze is used: the bow's hammered mesh and its scale hammering, the rose share of the gold, tint and lathe colours (25 %, 15 % and 55 %), and the dent highlight, in the still drawing (`wire::bronze`) and the shaders (`uRoseK`) alike. 20" MEDIUM NOVA RIDE's gold, lathe, copper and hot colours are unchanged, and every other preset's `roseK` is 1.

20" PAPER-THIN RIDE since 2026-12-04 (approved by the owner on 2026-12-04 from the project session's mockups (`Cymbal_UI_final_mockup.png`); the reference's `hammered`): a flatter bell, its top 1.06" above the rim (1.50" before), the bell's edge where it was; a dark band 0.205–0.230 R (2.05"–2.3") in the inner gold, a copper zone with `copperK` 0.28, darker than every other patina, the gold split around it (0.025–0.205 and 0.230–0.405); edge lines only at 0.405 and 0.90 (`edgeLines`; the gold zones' bounds would add 0.205 and 0.230); the rim band 0.90–1.0 at full brightness (strength 1, 0.6 before). Unchanged: R, the bell radius 0.19 (the hit display's bell zone), the dents, the gold step, the photo table and the felt stack, which stands on the lower bell top. Its profile, in inches (14 points): 0.0 1.06, 0.6 1.055, 1.0 1.03, 1.3 0.98, 1.55 0.91, 1.75 0.83, 1.9 0.76, 2.0 0.72, 2.3 0.68, 4.0 0.58, 5.5 0.48, 7.5 0.30, 9.3 0.10, 10.0 0.0 (until then 0.0 1.50, 0.5 1.47, 1.0 1.36, 1.4 1.14, 1.7 0.88, 1.9 0.75, 2.0 0.71, then as now).

22" SWISH (round 3, 2026-10-28, measured by Kris from his new top-down photo of the cymbal, rim 238 px = 11"): an unlathed copper bell to 2.1", a gold lathed ring 2.1–5.7", a dark hammered copper band 5.7–8.2", and the outer flange gold and lathed from 8.2" to the rim, with hammer marks near the rim. Its brightness table `kSwishPhotoLum` is from that photo (left and right radii), not from `Swish.png`. Its profile, in inches (14 points, as the reference's `CYMBALS['swish']`): 0.0 1.85, 0.6 1.81, 1.2 1.63, 1.6 1.33, 1.9 1.02, 2.1 0.86, 2.3 0.79, 4.5 0.66, 7.0 0.42, 8.4 0.24, 8.75 0.22, 9.4 0.30, 10.2 0.50, 11.0 0.78: the bell's edge at 2.1" and its top at 1.85", a straight bow sloping down, the outer flange turned up. Until round 3 22" SWISH was lathed all over (fine lathe 0.03–0.21, 0.24–0.78, 0.80–1.0), its bell radius 0.22, its bell ring 2 units wide.

22" RAVEN MEDIUM-THIN RIDE (round 4, 2026-10-28, lathing measured from `Raven.png`, rim centre, rim 353.75 px = 10"; the photo's bell zones scaled onto the wireframe's smaller bell): a dark ring at the hole, a smooth gold lathed ring (0.039–0.073), deep wavy lathe grooves (the bell grooves, 0.073–0.166), a smooth lathed flange to the bell's edge (0.170–0.22); then the power-hammered bow (dents along a spiral, below); at the rim a narrow bright lathed ring (0.945–0.965), a dark groove and a lathed band (0.975–1.0). Its brightness table `kRavenPhotoLum` is the reference's `RAVEN_PHOTO_LUM`, already remapped to the wireframe's radii (the photo's bell, its edge at 2.85", scaled onto the wireframe's bell, its edge at 2.2"; the bow and edge kept), used as it is. Its bell radius is unchanged. 22" in its drawing since 2026-12-05 (approved from the project session's mockup `UI_mockup_sizes_rods.png`): R 11" (10" until then), its profile's radii × 1.1 and its heights as they were, in inches: 0.0 1.22, 0.55 1.20, 1.43 1.06, 2.035 0.86, 2.31 0.76, 2.53 0.73, 5.5 0.58, 7.7 0.40, 9.9 0.14, 11.0 0.0; its dents, lathing and zones in units of R as before. Until round 4 22" RAVEN MEDIUM-THIN RIDE was a ring mesh with lathe zones 0.0–0.225 and 0.935–1.0, bell grooves 0.035–0.215, scale-shaped `spiral` hammer marks drawn from 0.25 to 0.93, and its bell ring 2 units wide.

24" EXTRA PAPER-THIN RIDE (2026-11-21, approved by Kris from the project session's mockups, round 2, made from his photos of the cymbal; the reference's `paperthin`): R 12" (24"), drawn at the same on-screen radius as every preset; conical: a small defined bell (its edge at 2.4", its top 2.6" above the rim, bell radius 0.20, also the hit display's bell zone), then a nearly straight cone to the rim. Lathed all over in an even gold: two gold zones, 0.02–0.945 and 0.975–0.982, lathe lines every 0.022 R that run through the dents; a flat brightness table (`kPaperThinPhotoLum`: 0 for the first four entries, 100 for the rest; `lumGamma` 1); no zone edge lines, no bell line. Hand-hammered in sparse, deep dents pressed into the mesh (three dent zones, below: a few on the bell, then sparse and deep towards the edge; `dent_depth` 2.6, contrast 12; ring step 5). At the edge two dark patina bands, copper zones 0.945–0.975 and 0.982–1.0, darker than 22" SWISH's copper (`copperK` 0.6), with one thin bright ring between them (`edgeLines` 0.9785). Its profile, in inches (13 points): 0.0 2.60, 0.5 2.50, 1.0 2.31, 1.5 2.11, 2.0 1.94, 2.6 1.79, 3.2 1.70, 4.8 1.45, 6.6 1.15, 8.4 0.78, 10.2 0.37, 11.4 0.12, 12.0 0.0. No photo: the plugin draws only the wireframe.

Two fields since 2026-11-21 (24" EXTRA PAPER-THIN RIDE; their defaults keep every other preset as before, its geometry and colours checked in memory against main):
- **`copperK`** (the reference's `copper_k`, default 1): the copper colour scaled by it, min(COPPER·copperK·(0.95 + 0.55·light), 1). 24" EXTRA PAPER-THIN RIDE 0.6, a darker patina than 22" SWISH's copper; 20" THIN FLAT RIDE 0.6 too and 20" PAPER-THIN RIDE 0.28, its dark band (2026-12-04). In the engine it is the copper metal's `factor` (`Geometry::metalAt`, `wire::bronze`, the shader's `bronze`).
- **A copper zone's own level** (2026-12-05, approved by the owner from `STINE_rim_band_mockup.png`): a copper zone (a, b, k) takes k in place of `copperK`, as gold zones take their third value (the reference's `(a, b, k)` in `copper`; `CopperZone::k` in the plugin, 0 for `copperK`). It sets the zone's mesh lines, its surface lines and the grooves in it (`Geometry::metalAt` gives it as the copper `factor`; `copperGroove` takes that factor). Only 20" THIN FLAT RIDE's rim zone has one, 0.33.
- **`edgeLines`** (`edge_lines`, default unset; `hasEdgeLines`, `numEdgeLines`): when set, the bright zone-edge rings drawn are exactly this list, in place of every gold zone's edges and the `goldLines`. 24" EXTRA PAPER-THIN RIDE [0.9785], the thin bright ring between its two bands; 20" THIN FLAT RIDE [0.885, 0.9635] (2026-12-04), one in each narrow gold ring between its three bands; 20" PAPER-THIN RIDE [0.405, 0.90] (2026-12-04), its zones' outer bounds as before, without the dark band's.

16" THIN CRASH (2026-11-22, approved by Kris from the project session's mockups, round 2, made from his photos of the cymbal; the reference's `azcrash`): R 8" (16"), drawn at its true size (`drawScale` 8 / 12 since 2026-12-05, 0.8 until then, below); a medium bell (its edge at 2.0" and 0.88" high, its top 1.6" above the rim, bell radius 0.25, also the hit display's bell zone), a gently falling bow. Lathed all over in an even light gold: two gold zones, 0.02–0.725 and 0.915–1.0, lathe lines every 0.02 R that run through the dents; the flat brightness table (`kPaperThinPhotoLum`; `lumGamma` 1); no zone edge lines and `edgeLines` set and empty, so no bright zone-edge rings at all (set but empty is not unset, which would draw the gold zones' bounds); ring step 5; no bell line. A wide band of deep lathe grooves (`bellGrooves`, as 22" RAVEN MEDIUM-THIN RIDE's, here not on the bell) from 0.725 to 0.915 (5.8" to 7.3"), over a copper zone of the same span with `copperK` 0.5: that band dark bronze, the rest light gold (Kris: the colours inverted from the first mockup). A few faint, shallow hammer marks pressed into the bow (one dent zone, 0.28–0.70, above; `dent_depth` 0.7, contrast 4), the lathe lines following them. Its profile, in inches (10 points): 0.0 1.60, 0.5 1.56, 1.0 1.42, 1.5 1.14, 2.0 0.88, 2.6 0.78, 4.0 0.60, 5.5 0.40, 7.0 0.17, 8.0 0.0. No photo: the plugin draws only the wireframe.

18" MEDIUM-THIN CRASH (2026-11-29, approved from the project session's mockup `CRASH18_ui_mockup.png`, made from the owner's photos of the cymbal, 1678_hole_big, 1678_stamp_big and 1678_top_big; the reference's `crash18`; an 18" crash): R 9" (18"), drawn at its true size (`drawScale` 9 / 12 since 2026-12-05; at the common on-screen radius, 1, until then); a bell to 2.55" (bell radius 0.28, also the hit display's bell zone; its edge 0.72" high, its top 1.6" above the rim), a gently falling bow. Rings measured from 1678_stamp_big with its rim ellipse made round: the hole 0.03 R, the bell 0.088–0.278 R, a bright ring 0.278–0.292 R, a groove 0.292–0.302 R, the bow from 0.302 R. The bell darkened, hammered and unlathed: a copper zone 0.02–0.278 (`copperK` 0.35, darker than 24" EXTRA PAPER-THIN RIDE's patina) with the first dent zone (0.10–0.27, below). Two bright rings, `edgeLines` 0.081 (around the hole) and 0.285 (the bell's edge), drawn as the zone-edge rings; no other zone edges, no bell line. The dark groove outside the bell's ring is a second copper zone, 0.292–0.302. The bow lathed all over in an even gold: one gold zone 0.302–1.0, lathe lines every 0.022 R, the flat brightness table (`kPaperThinPhotoLum`; `lumGamma` 1); hand-hammered all over (the second dent zone, 0.31–0.97), `dent_depth` 1.4, contrast 8, ring step 5, the lathe lines following the dents. Its profile, in inches (10 points): 0.0 1.60, 0.5 1.56, 1.2 1.38, 1.8 1.06, 2.3 0.80, 2.55 0.72, 3.5 0.60, 5.5 0.38, 7.5 0.16, 9.0 0.0. It uses only fields the other presets have; every other preset draws as before (checked in memory against main: `tools/cymbalis_identity/wire.sh`, and the geometry). No photo: the plugin draws only the wireframe.

20" THIN FLAT RIDE (approved by the owner on 2026-12-04 from the project session's mockups (`Cymbal_UI_final_mockup.png`); the reference's `stine`, `kStineShape`; drawn with SMOKE FLAT RIDE's shape from 2026-11-23 until then): SMOKE's profile, R 10" and centre zone 0.16 (also the hit display's bell zone), unchanged. Lathed in an even gold from the hole to the edge band: gold zone 0.02–0.858, lathe lines every 0.022 R that run through the dents; the flat brightness table (`kPaperThinPhotoLum`; `lumGamma` 1); no zone edge lines, no bell line. Hand-hammered there in small, nearly round dents pressed into the mesh (one dent zone, 0.045–0.85, 560 dents, below; `dent_depth` 1.8, contrast 11; ring step 3, so 68 rings). At the edge three dark patina bands, copper zones 0.858–0.877, 0.893–0.957 and 0.970–1.0 (`copperK` 0.6, as 24" EXTRA PAPER-THIN RIDE's; since 2026-12-05 the rim zone, 0.970–1.0, at its own copper level 0.33, the same dark brown as the edge band, `STINE_rim_band_mockup.png`), with two narrow gold rings between them (0.877–0.893 and 0.957–0.970) and a bright edge line in each (`edgeLines` 0.885 and 0.9635). On its bell a rod and sleeve in place of the felt stack (below, "Bell hardware: the rod and sleeve"). Its profile, in inches (7 points, SMOKE's): 0.0 0.42, 1.0 0.39, 3.0 0.31, 6.0 0.19, 8.8 0.07, 9.4 0.04, 10.0 0.0. No photo: the plugin draws only the wireframe.

One change and one field since 2026-12-04 (20" THIN FLAT RIDE; every other preset draws as before, its geometry, colours and hardware checked in memory against main):
- **`copper`** holds up to three zones (two until then; `CymbalShape::copper`, `numCopper`).
- **`hardware`** (the reference's `hardware`, default the felt stack): the hardware on the bell, `Hardware::feltStack` (the felt, washer and wing nut, below) or `Hardware::rodSleeve` (the rod and sleeve, below: every ride since 2026-12-05, 20" THIN FLAT RIDE since 2026-12-04). The crashes keep the felt stack; 14" HI HATS keeps its clutch and rod.

One field and one rule since 2026-11-22 (16" THIN CRASH; every other preset draws as before, its geometry, colours and camera checked in memory against main):
- **`drawScale`** (the reference's `draw_scale`, default 1): the cymbal is drawn at `drawScale` × the common on-screen radius, and the camera distance in cymbal radii (5) is divided by it, so the cymbal is drawn smaller in the same place, as seen from the same camera (`Cymbal2.__init__`, and `Cymbal.__init__` since 2026-12-05; in the plugin `wire::Camera`: scale × `drawScale`, distance 5 / `drawScale`, also the shader's `uCam`). Everything drawn on the cymbal follows, since it is placed in cymbal radii: the mesh, lathe lines, grooves, dents, the hit display, the hit flashes, the hardware and the chain's beads. Since 2026-12-05 every cymbal's is R / 12 (`kTrueSize` in `CymbalShapes.h`; above, "Every cymbal at its true size"); until then 16" THIN CRASH's alone was set, 0.8 (16/20), its rim 276 design units from the centre, the others' 345.
- **Grooves in a copper zone** (`Cymbal2.draw`, the `'g'` branch): a groove line whose radius lies in a copper zone (from ≤ r ≤ to) is drawn in the copper colour, COPPER·`copperK` (the zone's own level where it has one, since 2026-12-05)·(0.45 + 0.35·yt)·its intensity, 2 units wide, in place of the gold groove colour (`SurfaceKind::copperGroove`; on the CPU `wire::surfaceColour`, on the GPU the surface shader). Grooves outside copper zones (22" RAVEN MEDIUM-THIN RIDE's) draw as before.

How the presets are hammered (Kris, 2026-10-28): 22" RAVEN MEDIUM-THIN RIDE and 20" MEDIUM NOVA RIDE are power-hammered, in regular patterns (22" RAVEN MEDIUM-THIN RIDE's dents along a spiral in the mesh; NOVA's drawn scale arcs); SMOKE FLAT RIDE and 20" PAPER-THIN RIDE are hand-hammered (SMOKE's drawn radial strokes; HAMMERED's random dents in the mesh), and so are 20" THIN FLAT RIDE (small, nearly round random dents in the mesh, 2026-12-04), 24" EXTRA PAPER-THIN RIDE (sparse, deep random dents in the mesh, 2026-11-21), 16" THIN CRASH (a few faint, shallow random dents in the bow, 2026-11-22) and 18" MEDIUM-THIN CRASH (random dents on the bell and all over the bow, 2026-11-29).

- **Height** between the profile points (r/R, z/R): monotone cubic, PCHIP (Fritsch–Carlson, as scipy's `PchipInterpolator`, its end slopes included); r is clipped to 0–1.
- **Mesh** (`Cymbal.__init__`, 20" MEDIUM NOVA RIDE, and 20" THIN FLAT RIDE until 2026-12-04; the dented meshes of 20" PAPER-THIN RIDE, 20" THIN FLAT RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH below): rings at `linspace(0.03, bell, max(4, int(bell/0.04)))`, then `linspace(bell + 0.035, 0.92, max(6, int((0.92 − bell)/0.035)))`, then 0.94, 0.96, 0.98 and 1.0; 80 samples around each ring, closed; a spoke on every second sample (40 spokes) from the first ring to the rim. Lines are 1 design unit wide; the rim is 2 units, and so is the ring nearest the bell radius where `bellLine` (no preset since round 4; until then 22" SWISH and 22" RAVEN MEDIUM-THIN RIDE).
- **Surface lines** (`_build_texture`), on the profile's surface (+0.0015), from a fixed-seed generator (`std::mt19937_64`, seed 11; the pattern matches the mockups in size, spacing and spread, not mark for mark):
  - `scale`: rows of arcs every 0.03 R through the zone; each arc spans 0.82 of a step 0.05/r, steps of 0.92–1.08 × that, rising 0.014 R in the middle, jittered ±0.004 R.
  - `spiral` (22" RAVEN MEDIUM-THIN RIDE until round 4; no preset draws it now): scale-shaped marks along an Archimedean spiral of pitch 0.065 R, each 0.105 R wide (0.85 of it drawn), rising 0.032 R in the middle, jittered ±0.005 R per mark.
  - `dimple` (20" PAPER-THIN RIDE): one irregular dent per 0.011 of the zone's area, at random, its half axes 0.012–0.026 R (× 0.35–0.9 across), growing 0.8 to 2.4 × towards the edge, wobbled by its 2nd and 3rd harmonics.
  - `radial` (SMOKE's shape, 20" THIN FLAT RIDE until 2026-12-04; no preset draws it now): one short radial stroke per 0.0025 of the zone's area (from r 0.05), 0.015–0.035 R long.
  - Fine lathe: full rings every 0.012 R through each fine-lathe zone.
  - 22" RAVEN MEDIUM-THIN RIDE's bell grooves: full rings from 0.073 to 0.166 (0.035 to 0.215 until round 4), spaced 0.011–0.026 R at random, each with an intensity 0.55–1.0; 2 units wide.
  - Gold lathing (2026-10-28): full rings every `goldStep` across each gold zone (numpy's `arange`, value for value), 1 unit wide.
  - Edge lines (2026-10-28): full rings at each gold zone's bounds that lie between 0.02 and 0.999 (unless `zoneEdges` is off), and at each `goldLines` radius; 2 units wide.
  - 20" PAPER-THIN RIDE, 20" THIN FLAT RIDE (since 2026-12-04), 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH draw no hammer marks: their dents are in the mesh (below). 20" MEDIUM NOVA RIDE keeps its drawn.

**Colour and light** (`draw()`).
- Normal from the height field (profile, flex and tilt); light direction (0, −0.55, 0.83); shade = clip(n·light, 0, 1).
- light = clip(((shade − 0.86)/0.14)·0.8 + 0.2·ytl, 0, 1), ytl being 1 at the cymbal's top on screen and 0 at its bottom.
- Base colour c = ROSE_DARK + (ROSE_LIGHT − ROSE_DARK)·(0.25 + 0.75·light)^1.4; then, in this order (the first zone that holds r):
  - copper zone (22" SWISH, round 3): min(COPPER·(0.95 + 0.55·light), 1) per channel (255 in the reference), in place of the bronze or gold colour. The reference applies it after the gold zones (`Cymbal2.draw()`), so where a copper and a gold zone meet (0.19, 0.52, 0.745) the copper wins;
  - tint zone: c·0.15 + GOLD·(0.62 + 0.38·light)·lum(r) (the lighter gold metal);
  - gold zone: c·0.25 + GOLD·(0.42 + 0.48·light)·lum(r)·strength;
  - lathe zone: c·0.55 + LATHE·(0.30 + 0.35·light);
  - then, on the dented meshes (20" PAPER-THIN RIDE, 20" THIN FLAT RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH), the dent light (below); then mixed toward HOT by the glow g: c + (HOT − c)·g.
- A mesh segment takes its ends' average shade, ytl and g, and the zone at its middle radius (the reference's `col()`); on the dented meshes each end's colour is computed at its own radius and the segment takes their average (`Cymbal2`).
- **Photo brightness lum(r)** (`Cymbal.lum`), once per preset: the 200-value table (the photo's mean brightness by radius, 0.005 R steps from the centre, measured 2026-10-28; `kNovaPhotoLum`, `kHammeredPhotoLum`, `kSwishPhotoLum`, `kRavenPhotoLum`, `kPaperThinPhotoLum` in `CymbalShapes.h`; `kSmokePhotoLum` until 2026-12-04) smoothed with a moving average of `lumSmooth` samples (padded with the edge values), divided by the 98th percentile of entries 5 to 79 (numpy's linear interpolation). lum(r) is entry floor(r/0.005), at most 199, raised to `lumGamma` (1 on every preset since DARK CRASH 18", the one at 0.35, was removed on 2026-12-05; the reference's `lum_gamma`), clipped to 0.3–1.15; 1 without a table.
- Colours (RGB): ROSE_DARK `#704A3A`, ROSE_LIGHT `#DEB096`, LATHE `#CDA06E`, GOLD `#ECC88C`, COPPER `#C46E42` (round 3; the reference's BGR 66, 110, 196), HOT `#FFEED7`, flash `#FFF5E6`.
- Surface lines (shade 0.9, no glow): hammer marks the surface colour (at the mark's mean radius) × 0.8 (the `spiral` marks × 1.0); fine-lathe rings the surface colour × (0.30 + 0.25·ytl); bell grooves GOLD × (0.30 + 0.32·ytl) × the groove's intensity; gold lathing the surface colour × (0.50 + 0.35·ytl) × lum(r) (on the dented meshes, as `Cymbal2`: GOLD × (0.50 + 0.35·ytl) × lum(r) × strength); edge lines GOLD × (0.55 + 0.40·ytl) × the zone's strength. On 22" SWISH the lines then take the dent light (below, "Lines that follow the dents").
- The lines are combined as the reference's `draw()` combines them, in a layer of their own: the surface lines over one another in their drawing order (where two cross, the later one shows: SMOKE's shape's dense lathe lines mostly covered its two edge lines, as in its mockup), and the mesh lightening them (max); on the dented meshes (`Cymbal2`) the surface lines are drawn over the mesh. The layer then lightens the background (max).
- Glow: around every mesh line brighter than 150/255 (its brightest channel), a soft halo is added: Gaussian across the line, sigma 3 design units, out to 9, peak 0.0665 × the line's colour per unit of its width. That is the reference's 3-unit blur added at 0.5, drawn as a halo instead of blurring the image.

**Dents in the mesh: 20" PAPER-THIN RIDE, 20" THIN FLAT RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH** (2026-10-28, the reference's `Cymbal2`, `DENTED = {'hammered', 'swish', 'raven', 'konstan', 'paperthin', 'azcrash', 'crash18', 'stine'}`; 20" THIN FLAT RIDE since 2026-12-04; `CymbalShape::dents`; 22" SWISH since round 3, 22" RAVEN MEDIUM-THIN RIDE since round 4).
- Mesh: a fine grid of 197 radial samples from 0.02 to 1.0 (0.005 R apart) by 480 around. Rings are drawn on every `ringStep`-th radial sample (20" PAPER-THIN RIDE 4: 51 rings; 22" SWISH 5: 42 rings; 22" RAVEN MEDIUM-THIN RIDE 4: 50 rings, its bell ring falling on every 4th; 24" EXTRA PAPER-THIN RIDE 5: 42 rings; 16" THIN CRASH 5: 42 rings; 18" MEDIUM-THIN CRASH 5: 42 rings; 20" THIN FLAT RIDE 3: 68 rings), the bell ring and the rim; spokes on every 12th sample around (40), through every radial sample.
- Dents, from a fixed-seed generator (`std::mt19937_64`, seed 11; the pattern matches in count, sizes and spread, not dent for dent):
  - 20" PAPER-THIN RIDE (`_make_dents`, 'dimple'): large ones: int(area/0.011/2^1.5), area that of the hammer zone 0.43–0.92 (66); at r = sqrt(U(z0², z1²)), a random angle; a = U(0.012, 0.026)·(0.8 + 1.6·grow)·2, b = a·U(0.45, 0.9), a random rotation, depth 0.0042·(a/0.03)^0.7·U(0.6, 1.2); grow = (r − z0)/(z1 − z0);
  - then 110 small ones in the gaps: a = U(0.018, 0.028)·(0.85 + 0.5·grow), b = a·U(0.5, 0.9), depth 0.0042·(a/0.03)^0.7·U(0.6, 1.1); a candidate is rejected when its centre is closer than 0.9·(its a + the other's a) to any dent placed (at most 20,000 tries). 176 dents in all.
  - 22" SWISH (`dent_zones`, round 3), 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH and 20" THIN FLAT RIDE (`dent_zones`): zones (`Dents::zones`), each packed at random without overlap, in this order. 22" SWISH:

    | Zone | From–to (R) | Number | a | b/a | Depth scale |
    |---|---|---|---|---|---|
    | the bell | 0.04–0.185 | 60 | 0.017–0.024 | 0.6–0.95 | 1.0 |
    | the copper band | 0.525–0.74 | 400 | 0.019–0.027 | 0.55–0.95 | 1.0 |
    | near the rim | 0.83–0.985 | 160 | 0.022–0.034 | 0.45–0.8 | 0.8 |

    24" EXTRA PAPER-THIN RIDE:

    | Zone | From–to (R) | Number | a | b/a | Depth scale |
    |---|---|---|---|---|---|
    | a few on the bell | 0.05–0.18 | 25 | 0.014–0.020 | 0.55–0.9 | 0.8 |
    | the bow | 0.22–0.60 | 120 | 0.020–0.030 | 0.5–0.85 | 1.0 |
    | towards the edge | 0.60–0.93 | 170 | 0.024–0.036 | 0.45–0.8 | 1.0 |

    16" THIN CRASH:

    | Zone | From–to (R) | Number | a | b/a | Depth scale |
    |---|---|---|---|---|---|
    | a few faint marks in the bow | 0.28–0.70 | 90 | 0.012–0.018 | 0.55–0.9 | 0.7 |

    18" MEDIUM-THIN CRASH:

    | Zone | From–to (R) | Number | a | b/a | Depth scale |
    |---|---|---|---|---|---|
    | the hammered bell | 0.10–0.27 | 70 | 0.014–0.020 | 0.55–0.9 | 0.9 |
    | the bow | 0.31–0.97 | 420 | 0.018–0.030 | 0.45–0.85 | 1.0 |

    20" THIN FLAT RIDE:

    | Zone | From–to (R) | Number | a | b/a | Depth scale |
    |---|---|---|---|---|---|
    | small, nearly round, from the hole to the edge band | 0.045–0.85 | 560 | 0.016–0.022 | 0.85–1.0 | 1.0 |

    In each zone: r = sqrt(U(from², to²)), an angle t uniform in 0–2π; a = U(a), b = a·U(b/a); rotation t + U(−0.6, 0.6); depth 0.0042·(a/0.03)^0.7·U(0.7, 1.1)·the depth scale. A candidate is rejected when its centre is closer than 0.85·(its a + the other's a) to any dent placed (in any zone); a zone stops at its number or after 40 × that many tries. All fit, as in the reference: 22" SWISH's 620, 24" EXTRA PAPER-THIN RIDE's 315, 16" THIN CRASH's 90, 18" MEDIUM-THIN CRASH's 490 and 20" THIN FLAT RIDE's 560. No 'dimple' hammering.
  - 22" RAVEN MEDIUM-THIN RIDE (`dent_spiral`, round 4; `Dents::spiral`): power-hammer marks in a regular pattern, along a spiral through the zone 0.24–0.93. The size factor k runs linearly from 0.6 at the zone's inner radius to 1.5 at its outer radius. From θ = 0, r = 0.24, while r < 0.93: k from r; step = 0.05·k/max(r, 0.05); one dent (unless U < skip; skip is 0, so never skipped) at angle θ + U(−1, 1)·0.06·step and radius r + U(−1, 1)·0.04·0.065·k, its size g = U(0.95, 1.05), a = 0.032·k·g along the radius and b = 0.018·k·g across (its rotation its angle + U(−1, 1)·0.05, so its a axis runs along the radius), depth 0.0042·(a/0.03)^0.7·U(0.95, 1.05); then θ += step·U(0.98, 1.02) and r += 0.065·k·step/(2π) (a pitch of 0.065·k a turn). 716 dents, as in the reference; the spacing stays regular (a power hammer's pattern, not hand hammering). No 'dimple' hammering or zones.
  - each dent's height: dz = −depth·dent_depth·exp(−1.6·q), q = (u/a)² + (v/b)² in the dent's rotated frame, within 3a of its centre in x and y. No lip. dent_depth 2.4 (`Dents::depth`); 22" SWISH 1.5 and 22" RAVEN MEDIUM-THIN RIDE 1.2 (shallow: their deepest dents are about 0.06–0.08", in units of R as before); 24" EXTRA PAPER-THIN RIDE 2.6 (sparse and deep); 16" THIN CRASH 0.7 (faint); 18" MEDIUM-THIN CRASH 1.4; 20" THIN FLAT RIDE 1.8.
- Rest height: height(r) + dz. The flex, tilt, spin, glow and flashes work as on the other presets, on this mesh.
- Light: the base light uses the smooth surface (profile, flex and tilt; no dents). The dents add the dent light factor f = clip(1 + contrast·dshade, 0.25, 1.9), contrast 5 (`Dents::contrast`; 22" SWISH 6, 22" RAVEN MEDIUM-THIN RIDE 12, 24" EXTRA PAPER-THIN RIDE 12, 16" THIN CRASH 4, 18" MEDIUM-THIN CRASH 8, 20" THIN FLAT RIDE 11), dshade = shade with the dents − shade without, computed once at rest per vertex: where f > 1, c + (ROSE_LIGHT·1.15 − c)·min(f − 1, 1); else c·f. After the copper and gold, before the glow mix.
- Fewer segments (`_simplify_lines`), once per preset: each drawn ring and spoke is simplified with Douglas–Peucker on its rest position in design units (the cymbal's scale per radius, 345 × its `drawScale`: 287.5 for the 20" rides since 2026-12-05) plus 4·f (so a brightness step of 0.06 counts too), tolerance 0.25 design units: a sample splits a span when its largest coordinate difference from the span's chord, interpolated by sample index, exceeds it. A ring always keeps every 6th sample (80 around) and a spoke every 5th, so the flex stays smooth; rings are closed. At the true sizes (2026-12-05; the figures at the common radius until then in brackets) this takes 20" PAPER-THIN RIDE from 32,320 segments to 11,642 (the reference 11,570, from 11,028 kept samples; [11,966, the reference 11,920]), with no visible change (Kris approved the comparison on 2026-10-28), 22" SWISH from 28,000 to 12,367 (the reference: 12,468; from 10,749 kept samples; [12,501]), 22" RAVEN MEDIUM-THIN RIDE from 31,840 to 19,669 (the reference: 19,594; from 18,824 kept samples: its many regular dents keep more; [19,785]), 24" EXTRA PAPER-THIN RIDE from 28,000 to 12,959 (the reference 12,970, as before), 16" THIN CRASH from 28,000 to 7,541 (the reference 7,539; from 5,941 kept samples: its few faint dents keep fewer; [7,775]), 18" MEDIUM-THIN CRASH from 28,000 to 12,198 (the reference 12,217; from 10,589 kept samples; [12,538]), and 20" THIN FLAT RIDE, its rings on every 3rd sample, from 40,480 to 19,423 (the reference: 19,606; from 18,203 kept samples; [19,754]). A smaller cymbal keeps a few fewer samples: the tolerance is in design units. Only the kept samples are vertices.
- Gold lathing as `Cymbal2` (above); its edge lines count the gold zones' bounds from 0.03, not 0.02 (20" PAPER-THIN RIDE 0.405 and 0.90 at 0.6 until 2026-12-04, since then exactly its `edgeLines`, the same two at full strength; 22" SWISH 0.19, 0.52 and 0.745; 22" RAVEN MEDIUM-THIN RIDE 0.039, 0.073, 0.17, 0.22, 0.945, 0.965 and 0.975). 22" RAVEN MEDIUM-THIN RIDE's bell grooves are drawn here too, as `Cymbal2._lines` draws them (first, before the gold lathing). 24" EXTRA PAPER-THIN RIDE draws exactly its `edgeLines`: one ring at 0.9785, in place of its zones' bounds; 16" THIN CRASH's `edgeLines` is set and empty, so it draws none; 18" MEDIUM-THIN CRASH draws exactly its two, 0.081 and 0.285; 20" THIN FLAT RIDE its two, 0.885 and 0.9635, one in each narrow gold ring between its dark bands. 16" THIN CRASH's grooves (0.725–0.915) are drawn first, as 22" RAVEN MEDIUM-THIN RIDE's, in its copper band's colour (below).
- **Lines that follow the dents** (22" SWISH, round 3, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH and 20" THIN FLAT RIDE; `lines_follow_dents`, `Dents::linesFollowDents`): each gold lathe ring and edge line is sampled on the mesh's 480 angles at the nearest mesh radius, at height(r) + 0.0015 + that radius's dent height there, and simplified once as the mesh rings are (Douglas–Peucker at 0.25 design units on the position in design units plus 4·f, every 6th sample kept, closed); a radius with no dents keeps every 6th sample (80 around). Each segment, after its colour above, takes the dent light from its ends' average f: where f > 1, c + (HOT·0.95 − c)·min(f − 1, 1); else c·f. The zone edge lines follow the dents' height but stay whole (f = 1). Without `lines_follow_dents` (20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE, and the ring-mesh presets) the surface lines stay flat, as before.

**14" HI HATS** (approved by Kris, 2026-11-20, from mockups made with the reference's `hihat_draw`, `CYMBALS['hh_top']` and `CYMBALS['hh_bottom']`; `kHiHatTopShape` and `kHiHatBottomShape` in `CymbalShapes.h`, the clutch and rod `wire::hiHatHardware` in `CymbalModel.*`). Two 14" cymbals: the top cymbal over the bottom cymbal, bell down; the clutch and rod on the top cymbal; the top cymbal, clutch and rod rise with the pedal. UI only: the sound is part 1's.
- **Shapes.** Both: R 7", bell 0.37 (also the hit display's bell zone), the profile in inches 0.0 1.10, 0.5 1.07, 1.2 0.95, 1.9 0.72, 2.4 0.52, 2.6 0.47, 3.0 0.44, 4.5 0.30, 6.0 0.12, 7.0 0.0; no hammer marks drawn, no photo table (lum 1), dented meshes (`Dents`, above) with rings on every 5th radial sample (42 rings) and the lathe lines following the dents; the bell ring 1 unit.

  | Field | top cymbal (`hh_top`, from Kris's photo Hi_hat_top, rim 457 px) | bottom cymbal (`hh_bottom`, from Hi_Hat_bottom) |
  |---|---|---|
  | `gold` zones | 0.03–0.15 (a lathed disc around the hole), 0.355–0.385 (a ring at the bell's edge), 0.80–0.82, 0.85–0.93; unlathed from 0.93 to the rim | 0.03–0.93 (lathed all over, the hammering showing through); unlathed from 0.93 |
  | `goldStep` | 0.012 | 0.03 |
  | edge lines | 0.15, 0.355, 0.385, 0.80, 0.82, 0.85, 0.93 | 0.93 (`Cymbal2._lines` does not read its `zone_edges` False) |
  | dent depth, contrast | 2.6, 9.0 (heavy hammering) | 1.2, 6.0 (shallow) |
  | dent zones (from–to, number, a, b/a, depth scale) | the bell 0.16–0.35, 90, 0.022–0.030, 0.6–0.95, 1.0; the bow 0.40–0.79, 420, 0.028–0.042, 0.55–0.95, 1.1 | 0.10–0.92, 500, 0.022–0.034, 0.5–0.9, 0.8 |
  | dents placed (the reference) | 398: the bell's 90, and the bow full before its 420 (the reference: 90 and 310, 400) | 500 (500) |
  | segments (at 201.25 since 2026-12-05; at 270 until then: mesh 13,610 and 10,729, surface lines 4,475 and 6,491) | mesh 13,192 (27,520 before simplifying; the reference 13,216), surface lines 4,333 (4,418) | mesh 10,435 (10,580), surface lines 6,359 (6,455) |

- **Bell down** (`CymbalShape::inverted`, the reference's `_hh_make` with `invert`): the bottom cymbal's heights and dents are mirrored, z → −z, so it hangs below z 0 and its rim meets the top cymbal's when the hats are closed. As the reference, its lines are simplified on the cymbal as built (bell up, before the mirroring), its mesh is coloured with the mirrored surface's light and dent light, and its lathe lines lie at −(height + dent) + 0.0015 with the dent light of the cymbal as built (the reference's `tex_fit`).
- **Placement.** Centre 787,430, scale 201.25 design units per radius, 345 × 7 / 12 (270 until 2026-12-05; above, "Where it is drawn").
- **Opaque cymbals.** The bottom cymbal is hidden wherever the top cymbal is in front of it, so only the band between the two rims shows, at the front, when the hats open. The reference fills the convex hull of the top cymbal's projected points (blurred with a sigma of 1 unit) and multiplies the bottom cymbal's drawing by 1 − that; the plugin fills the polygon of the top cymbal's rim as it is drawn (its kept rim vertices, with its flex, tilt, spin and opening, each frame), which is that hull (at this view every other point of the top cymbal falls inside its rim on screen), antialiased by the multisampling instead of blurred.
- **Opening.** o is the pedal's smoothed openness, 0 closed to 1 open, as the engine plays it (part 1; the processor's `pedalOpenness`, taken at the end of each audio block). The gap is o × 0.7", o × 0.1 R: the top cymbal, the clutch and the rod rise by it; the bottom cymbal stays. The geometry is built once per preset; the opening is a vertical offset of the top cymbal's drawing (`Frame::lift`, the shaders' `uLift`), not a rebuild. The editor reads o on its 30 Hz timer and draws a new frame only when o has moved by 0.002 or more since the last one it drew (while hits move, their next 30 Hz frame draws it).
- **Clutch and rod** (the reference's `hh_draw_cyl` calls), on the top cymbal's axis, standing on its bell top zb (its height at the centre, 1.1/7 R, plus the gap). Each part a vertical cylinder from z0 to z1 above zb: its lower circle at 0.8 × its colour, its upper circle in its colour (each 48 segments), any rings at 0.6 × its colour (1 unit) and its two side lines at x ±r:

  | Part | z0–z1 above zb | radius | colour | width |
  |---|---|---|---|---|
  | the rod, above the clutch (below it, the cymbals hide it) | 0.36–0.66 | 0.014 | 0.55 × `#888280` | 1 |
  | the upper felt | 0.005–0.065 | 0.075 | 0.9 × `#888280` | 2 |
  | the clutch body, rings at 0.12 and 0.25 | 0.07–0.30 | 0.058 | `#AEAAA8` | 2 |
  | the top nut | 0.30–0.36 | 0.045 | `#AEAAA8` | 2 |

  and the locking screw: two circles of radius 0.018 across the axis at x 0.058 and 0.13, at height 0.2 (24 segments each), their tops and bottoms joined; `#AEAAA8`, 1 unit. 538 line segments in all. Since 2026-11-21 they tilt and spin with the top cymbal (below, "Hits"); until then they stayed still, as the reference draws them.
- **Solid.** The cymbal lines behind the felt, body, nut and rod are cleared: each part's silhouette (the convex hull of its two end circles, 49 points each) multiplies them by 0.08 (the reference's × (1 − 0.92)); then the clutch and rod's lines lighten what is there (max).
- **Hits.** As on the other presets, on the top cymbal: it flexes, tilts, spins and glows, and the flash shows where it was struck, at its rest height plus the gap. BELL and BELL2 strike on the bell, 0.6 × 0.37 = 0.22 R (since 2026-11-29), BOW and BOW2 at the bow, (0.37 + 0.95)/2 = 0.66 R, EDGE at the edge, 0.97 R (the reference's `pos_r`; the rows strike at their base positions, section 8). FOOT and SPLASH (the pedal) draw no hit. The bottom cymbal never moves.
- **The wobble follows the opening** (approved by Kris, 2026-11-21): the hits' wobble on the hi-hat (the tilt and spin of "Motion on hits" below, T and spin) is scaled by 0.15 + 0.85 o, with o the pedal's smoothed openness at each frame (the value that lifts the top cymbal): 15 % closed, all of it fully open. As it is the openness at each frame, not at the hit, closing the pedal on a swinging top cymbal calms it within the pedal's smoothing. Only the top cymbal swings: the top cymbal, the clutch and the rod tilt and spin together (the clutch and rod take the top cymbal's spin and tilt plane, `wire::projectHardware`); the bottom cymbal, which sits on the stand, stays still. The modal flex, the flashes and the other presets are unchanged (`Frame::wobble`). The hats carry the last frame's wobble for screen readers too ("wobble 0.150, top tilt … of …, bottom tilt 0"), which `tools/cymbalis_uitest` reads.
- **Drawing order** (as `hihat_draw`): in the lines' layer, the bottom cymbal (its mesh, its lathe lines over it, its glow); the top cymbal's outline clears it; the top cymbal (mesh, lathe lines, glow); the silhouettes; the clutch and rod. Then the layer lightens the background and the flashes are added. Each cymbal's glow goes into the layer with it (the reference blooms each cymbal as it draws it), so the bottom cymbal's is hidden with it; on the other presets the glow is added after the layer, as before. The bottom cymbal never moves, so it is drawn once (per preset and size) into a layer of its own, which the lines' layer starts from each frame. Without a layer (a driver that refuses it), what is hidden shows the background instead. The still drawing (no OpenGL) draws the same at the hats' opening, without glow.
- **Size**: 34,857 line segments in all (both cymbals' mesh and lathe lines, the clutch and rod; 35,843 at 270, until 2026-12-05); per frame the top cymbal's state (11,592 vertices) and the clutch and rod (when the opening changed) are uploaded, and its outline and silhouettes computed. Built in about 33 ms (top) and 23 ms (bottom) on CI's runner; there, with 16 hits moving the top cymbal and the pedal sweeping, its OpenGL frames take about as long as the other dented presets' (Apple Software Renderer: 14" HI HATS 265 ms, 22" RAVEN MEDIUM-THIN RIDE 302 ms).
- The reference's other entries are unchanged.

**The pedal** (approved by Kris, 2026-11-20; the reference's `hihat_pedal`; `plugin/ui/HiHatPedal.*`): a side-profile wireframe of the hi-hat's pedal in the editor's left column, on 14" HI HATS only, placed at the reference's x0 58, y0 735 (the floor), footboard length 230 (section 3), and drawn at 0.745 of the sizes below (201.25 / 270, the hats' own change of scale, the reference's `size`) about the base plate's bottom left corner (52, 735), its lines and circles still 1 unit wide (since 2026-12-05, with the hats at their true size). It is not joined to the cymbals and takes no clicks.
- Colours: lines `#7F7976`, highlights `#B2ADAA`, the far side (dim) 0.55 × `#7F7976`. Every line and circle is 1 unit wide.
- Depth: the far side is offset by dx 12, dy −8 (up and right). A box is a quadrilateral, its far side and the edges joining them in the dim colour.
- Parts, with fx = x0 + 242 = 300 the front frame:
  - the base plate: a box (52,735), (334,735), (334,730), (52,730), in the line colour;
  - the heel plate: a box (54,730) to (84,723), dim; the hinge at (68,720), circles of radius 6 and 2, highlights;
  - the footboard, hinged at the heel: from the hinge at 4 + 16·o degrees (4 closed, 20 open), 230 long, 8 thick (its top side offset by (−8 sin a, −8 cos a)), a box in the highlight colour; 9 grip ridges across its top, at tenths of its length, each a depth line, dim;
  - the front frame: posts at x fx and fx + 22 from y 730 up to top = 570, and their far sides, dim; a top bar from fx − 4 to fx + 26 at y 570, its far side and its ends dim; the sprocket at (fx + 11, 561), circles of radius 9 and 3, highlights; the spring inside the frame, dim strokes from (fx + 4, y) to (fx + 18, y + 5) for y 590 to 700 every 10;
  - the strap, from the toe (the footboard's top far corner, 4 left and 2 down) up to the sprocket's left side (fx + 2, 561), a highlight.
- Behaviour: it follows o live, as the hats do (redrawn when o moves by 0.002 or more), and repaints only its own area. The hats and the pedal carry their opening for screen readers ("open 0.504"; the hats add their wobble, above), which `tools/cymbalis_uitest` reads.

**Bell hardware: the felt, washer and wing nut** (approved by Kris, 2026-11-26, from the project session's mockups `1_felt_and_wing_nut_closeup.png` and `2_felt_and_wing_nut_all_rides.png`; drawn at 75 % since 2026-11-28, approved from the project session's mockup `NOVA_hardware_sizes.png`, the 75 % row; the reference's `bell_hardware`; `wire::bellHardware` in `plugin/ui/CymbalHardware.*`). UI only: no sound, parameter or layout change.
- **Which cymbals:** 16" THIN CRASH and 18" MEDIUM-THIN CRASH. Every ride has a rod and sleeve instead (below): 20" THIN FLAT RIDE since 2026-12-04, the others since 2026-12-05; 14" HI HATS keeps its clutch and rod as they are. Chosen per shape: `CymbalShape::hardware`, default `Hardware::feltStack` (`wire::hardwareFor`).
- **Where:** on the bell top at the centre, standing at the cymbal's height at r = 0. Sizes are in inches, divided by the cymbal's R in inches, drawn at the cymbal's draw scale, as the cymbal (since 2026-12-05 the hardware is the same true size on every cymbal, drawn smaller on a smaller one).
- **At 75 % of true size** (2026-11-28): one scale, `kBellHardwareScale` 0.75 in `CymbalHardware.cpp` (the reference's `BELL_HARDWARE_SCALE`), on every size and offset of the felt, washer and wing nut: the parts below, the wings' offsets from the boss and their thickness, and the felt's ring at half its height. Why: at true size the stack covered much of the bell and made the cymbals look smaller than they are. The silhouettes shrink with the parts. Unchanged: the felt's 70 fibres (the same seeded spread over its front half, at the same fractions of its height), the colours, the wings' 18° tilt, the line widths, and the hardware standing on the bell top.
- **Parts** (each a wireframe like the hi-hat's clutch: a cylinder is its lower circle at 0.8 × its colour, its upper circle, any rings at 0.6 ×, and its two side lines at x −r and +r; every line 1 unit wide):

  | Part | Shape | Colour |
  |---|---|---|
  | Felt | A cylinder 1.125" across, 0.4125" tall (true size 1.5" × 0.55"), standing on the bell, 64 segments around, a ring at half height. Its fibres: 70 short vertical strokes on its surface over the front half (angles 0.05 π to 0.95 π, each moved by up to ±0.02), each starting 5–30 % up the felt and 30–60 % of its height long, at a fixed seeded spread (the reference's numpy `default_rng(4)`, the same values in the plugin) | `#908C8A`; fibres `#73706E` (0.8 ×) |
  | Washer | A cylinder 0.93" across, 0.0525" thick (true size 1.24" × 0.07"), on the felt, 64 segments around | `#605D5D` |
  | Wing nut: boss | A cylinder 0.33" across, 0.315" tall (true size 0.44" × 0.42"), on the washer, 48 segments around, a ring at half height | `#AEAAA8` (the clutch's steel) |
  | Wing nut: wings | Two rounded paddles, one each side along the cymbal's x axis: each a flat plate 0.0675" thick, its outline an ellipse 0.405" wide and 0.6" tall (60 points), centred 0.2025" out from the boss's side and 0.375" above the washer (true size 0.09", 0.54" × 0.8", 0.27" and 0.5"), tilted 18° outward (x' = boss + (x − boss) cos 18° + (z − washer top) sin 18° × 0.6, never nearer the axis than 0.9 × the boss's radius). Its front outline (y +0.03375") and back outline (y −0.03375"; true size ±0.045"), and short highlight lines across the plate at its outermost and topmost points | outlines `#AEAAA8`, the back one at 0.7 ×; highlights `#DED8D4` |

- **Solid.** The cymbal lines behind the felt, washer, boss and each wing are cleared through their silhouettes: the convex hull of each cylinder's two end circles (49 points each) and of each wing's two outlines multiplies them by 0.08 (the reference's × (1 − 0.92)), as the clutch's do. Each part's own back lines stay drawn. With OpenGL the glow of the lines behind is hidden too (the reference blooms the cymbal before the hardware clears it): inside the silhouettes the view shows the background lightened by the lines' layer, as before the glow; outside them nothing changes.
- **Motion.** It sits on the bell and moves with the cymbal when it is struck, in the cymbal's frame: it takes the cymbal's spin and tilt plane, as the hi-hat's clutch takes its top cymbal's. It does not flex.
- **Cost.** Static geometry in the cymbal's frame, built once per preset with the cymbal's geometry: 780 lines (the felt 264, its 70 fibres included; the washer 130; the boss 146; the wings 240) and 5 silhouettes. With OpenGL the lines are uploaded once per preset and projected in their vertex shader with the cymbal's tilt and spin; the silhouettes are made again on the CPU only when the cymbal's tilt or spin has changed since the last frame (while a hit moves it). The still drawing (no OpenGL) draws them at rest.
- **Drawing order:** in the lines' layer, the cymbal (as before), the silhouettes, then the hardware's lines (max); the layer lightens the background; the glow is added; the silhouettes are drawn again from the background and the layer; then the flashes. Without a layer, the cymbal and its glow over the background, the background inside the silhouettes, then the hardware's lines.
- **For the kit:** a piece of its own ("cymbal hardware": lines and silhouettes in a cymbal's frame, plain C++), not part of the cymbal's mesh, so the shared wireframe renderer planned for the kit can draw it, and Tympanis's stands and hardware could later be added the same way.

**Bell hardware: the rod and sleeve** (20" THIN FLAT RIDE, approved by the owner on 2026-12-04 from the project session's mockups (`Cymbal_UI_final_mockup.png`); every ride since 2026-12-05: 20" MEDIUM NOVA RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE too, approved by the owner on 2026-12-05 from the project session's mockups (`UI_mockup_sizes_rods.png`); the reference's `rod_and_sleeve`; `wire::rodAndSleeve` in `plugin/ui/CymbalHardware.*`, chosen by the shape's `hardware`). UI only: no sound, parameter or layout change. A plastic sleeve on the bell with a threaded rod standing out of it, in place of the felt, washer and wing nut.
- **Where and how large:** on the bell top at the centre, as the felt stack, in inches divided by the cymbal's R, at the same 75 % (`kBellHardwareScale`); the sizes below are true size, then as drawn.
- **Parts** (each a wireframe cylinder as the felt stack's: its lower circle at 0.8 × its colour, its upper circle, its two side lines at x −r and +r; every line 1 unit wide):

  | Part | Shape | Colour |
  |---|---|---|
  | Sleeve | A cylinder 0.42" across (0.315" drawn), from 0.05" below the bell top to 0.35" above it (−0.0375" to 0.2625"), 48 segments around | plastic `#4C4646` |
  | Rod | A cylinder 0.31" across (0.2325"), from the sleeve's top to 1.0" above the bell top (0.75"), 40 segments around | `#BEB6B2` |
  | Thread | A stroke every 0.05" (0.0375") up the rod, from 0.03" above the sleeve's top to 0.02" below the rod's top (12 strokes), each across the rod's front half (angles 0.05 π to 0.95 π, 12 points) and rising 0.02" (0.015") across it | `#D2CCC8` |

- **Solid.** The cymbal lines behind the sleeve and the rod are cleared through their silhouettes, the convex hull of each one's two end circles (49 points each), multiplied by 0.08, as the felt stack's; the sleeve's silhouette runs from the bell top, so the part of it below the surface clears nothing there. The mesh still starts at 0.02 R.
- **Motion, drawing order:** as the felt stack's.
- **Cost.** 312 lines (the sleeve 98, the rod 82, the thread 132) and 2 silhouettes, static in the cymbal's frame, built once per preset.

**Bell hardware: the sizzler** (approved by the owner on 2026-12-05 from the project session's mockup `UI_mockup_sizzler.png`; the reference's `sizzler`; `wire::sizzler` in `plugin/ui/CymbalHardware.*`). UI only: no sound, parameter or layout change. On the six presets with a chain, while the chain is on, in place of the rod and sleeve: a round plastic housing on a felt, with the chain's clip on its side; the chain hangs from the clip (below, "Sizzle chain beads"). With the chain off the rod and sleeve are back.
- **Where and how large:** on the bell top at the centre, as the rod and sleeve, in inches divided by the cymbal's R, at the same 75 % (`kBellHardwareScale`); the sizes below are true size, then as drawn. No lettering.
- **Parts** (wireframe cylinders as the felt stack's: the lower circle at 0.8 × the colour, the upper circle, the two side lines at x −r and +r; every line 1 unit wide):

  | Part | Shape | Colour |
  |---|---|---|
  | Felt | A cylinder 0.96 × the housing's radius (1.3824" across, 1.0368" drawn), 0.08" thick (0.06"), on the bell top, 64 segments around | `#B6B2B0` |
  | Housing | A cylinder 1.44" across (1.08"), 0.55" tall (0.4125"), on the felt, 64 segments around | `#787070` |
  | Its top | A ring at 0.86 × the housing's radius round its top, and a hole 0.25" across (0.1875") through it, 64 segments each | ring `#A09696`, hole `#787070` |
  | Clip | A box on the housing's side at 118° (toward the front left, where the chain goes): from 0.95 × the housing's radius to 0.30" (0.225") beyond its side, 0.22" (0.165") wide, from 0.10" to 0.40" (0.075" to 0.3") above the felt; its outline at its bottom and its top, and its four upright edges | `#787070` |

- **Solid.** The cymbal lines behind the housing are cleared through its silhouette, the convex hull of its end circles at the bell top and its top (49 points each), multiplied by 0.08, as the other hardware's. The felt (narrower) and the clip are inside it or drawn over.
- **Switching:** built for the preset with the chain, the first time the chain is switched on; with OpenGL the hardware's lines are uploaded again when the chain switches (the rod and sleeve, or the sizzler), and the silhouettes follow.
- **Motion, drawing order:** as the felt stack's.
- **Cost.** 400 lines (the felt 130, the housing 130, the ring 64, the hole 64, the clip 12) and 1 silhouette, static in the cymbal's frame.

**Sizzle chain beads** (approved by the owner on 2026-11-26 for #81, from the project session's mockup `3A_chain_one_strand.png`: one silver strand; added 2026-12-04; `wire::chainDrawing` in `plugin/ui/ChainDrawing.*`). On 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE, drawn only while the chain is on (its switch on the TUNING page; `docs/TUNING.md`, "Sizzle chain"), hanging from the sizzler's clip (above; since 2026-12-05, approved from the project session's mockup `UI_mockup_sizzler.png`).
- **The path,** in the cymbal's frame (units of R; sizes in inches over the cymbal's R in inches): from the sizzler's clip as drawn (at `kBellHardwareScale`), its tip, 0.765" from the centre at 118° and halfway up the clip (0.2475" above the bell top), straight to the surface at 1.9 × the housing's drawn radius (r = 1.026"), then on the surface out to r = 0.62, at θ(r) = 118° (toward the front left) + 0.06·sin(9r)·r + 0.03·sin(23r)·r (radians for the wander). On the surface it follows the dents (`Geometry::surfaceHeight`: the dented mesh's own dents at any point), raised by the bead's radius. The straight part stays above the surface all the way (at least 0.0002" above the bead's radius, at its landing). The beads keep their true size. (#81 started the chain from the felt stack's washer; 2026-12-04 to 2026-12-05 it started where the washer would be, beside the rod.)
- **Beads:** 1/8" across, one every 0.16" along the path, each a circle outline at its radius in `#AEAAA8` (1 unit wide, 16 segments) with a highlight dot up-left of its centre (0.35 × its radius out on each axis, 0.3 × its radius across) in `#D0CCCA`; a link wire from each bead's centre to the next in `#5F5D5C`, 1 unit wide. The beads hide what is behind them (the cymbal's lines, the hardware's and the wire within them) to 0.08, and with OpenGL the glow behind them too, as the hardware's silhouettes do. Measured in memory on today's drawings (every bead on the surface within 1.3e-6" of its radius above it):

  | Preset | Beads | On the surface | The last bead |
  |---|---|---|---|
  | 20" MEDIUM NOVA RIDE | 36 | 33 | r 0.610 R |
  | 20" THIN FLAT RIDE | 35 | 32 | r 0.608 R |
  | 20" PAPER-THIN RIDE | 36 | 33 | r 0.618 R |
  | 22" SWISH | 42 | 39 | r 0.616 R |
  | 22" RAVEN MEDIUM-THIN RIDE | 40 | 37 | r 0.615 R |
  | 24" EXTRA PAPER-THIN RIDE | 46 | 42 | r 0.620 R |

- **Motion:** the chain moves with the cymbal, in its frame (its spin and tilt plane), as the sizzler does; it does not flex. Each bead also lifts off the surface, straight up in the cymbal's frame, by 0.12" × e(t) × n_b(t): e(t) is the sound's chain envelope (`env`, `docs/PORT_MAP.md`, "Sizzle chain") relative to 1, published by the processor per block (its mean over the block) and smoothed by the editor on its 30 Hz timer (a rise at once, a fall with a 60 ms release), at most 1.5; n_b(t) is a smooth random value from 0 to 1 per bead (value noise: a random value per step, steps 1/f_b apart joined by a smoothstep, f_b from 8 to 20 Hz per bead, all from a fixed seed). At rest (e = 0) the beads lie still.
- **Frames:** with OpenGL a new frame is drawn on the editor's timer while e is above 0 (unless hits are moving the cymbal: their frames show it), and once more when it falls to 0 or the switch changes; then none. On the TUNING page nothing is drawn (the cymbal rests).
- **Cost:** the path and beads are built once per preset, the first time the chain is switched on (under 5 ms); with OpenGL the links, outlines, discs and dots are uploaded once and projected in their vertex shaders with the cymbal's tilt and spin and each bead's lift, so per frame only the beads' lifts (one float each) change. CI's hit display timing measures the frames of each of the six with the chain on (`docs/BUILDS.md`, "What CI runs").
- **Drawing order:** in the lines' layer after the hardware: the wire (max), the beads' discs (× 0.08), their outlines and dots (max); after the glow, the discs again from the background and the layer. Without a layer, after the glow: the wire, the background inside the discs, the outlines and dots. The still drawing (no OpenGL) draws the chain at rest while it is on.
- **For the kit:** a drawing piece of its own (plain C++, beads in a cymbal's frame), as the felt and nut are, for the shared wireframe renderer.

**Motion on hits**, from the hit FIFO's events (section 10); v is the event's engine velocity.
- Strike point: angle 45° + uniform ±12° (the editor draws it); radius fraction and zone as in section 10, with the bell radii above.
- Plate modes m = 0…6, n = 0…2, z the n-th zero of J_m:

  | m | n = 0 | n = 1 | n = 2 |
  |---|---|---|---|
  | 0 | 2.4048 | 5.5201 | 8.6537 |
  | 1 | 3.8317 | 7.0156 | 10.1735 |
  | 2 | 5.1356 | 8.4172 | 11.6198 |
  | 3 | 6.3802 | 9.7610 | 13.0152 |
  | 4 | 7.5883 | 11.0647 | 14.3725 |
  | 5 | 8.7715 | 12.3386 | 15.7002 |
  | 6 | 9.9361 | 13.5893 | 17.0038 |

- Weights, per hit (`set_hits`): |J_m(z r)| / N_k × the zone's preference (bell 1/(1 + m), bow 1/(1 + |m − 2|), edge (1 + m)/7) × the reach exp(−(m + 1.5n)/(2 + 6v)), then divided by the largest of the 21. N_k, the mode's normalisation, is the largest |J_m(z r)| for r in [0, 1] (201 points).
- Displacement (`modal`): for every mode with weight 0.05 or more, a = v·w·exp(−age/τ)·(1 − exp(−age/0.03)), skipped below 0.001, with τ = 0.25 + 1.2/(1 + m + 2n), the second term × 1.6 on the edge (τ = 0.25 + 1.92/(1 + m + 2n) there; the reference's code); it adds a·J_m(z r)/N_k·cos(m(θ − angle))·cos(2π(2 + 0.8(m + n))·age). The mesh height is the profile's + 0.010·disp·stiff, stiff = clip((r − (bell − 0.1))/0.15, 0.12, 1).
- Glow g (`draw()`): with d = |disp|·stiff and D its largest value over the mesh, g = (d/D)^1.8 × min(1, D/0.35)^0.5 (none when D is below 0.0001).
- J_m(x) = (1/π)∫₀^π cos(mτ − x sin τ) dτ, a 64-point midpoint sum (Apple's libc++ has no `std::cyl_bessel_j`). The radial part J_m(z r)/N_k is computed once per preset for every ring and mode (on the dented meshes for every fine radius, with its slope z·J_m′(z r)/N_k, J_m′ = (J_(m−1) − J_(m+1))/2); the angular part per hit and frame.
- Wobble (`wobble()`, the `MOT` table): per zone amplitude A, decay τ (s), frequency f (Hz) and spin S (degrees): bell 0.002, 0.3, 2.6, 0; bow 0.006, 0.5, 2.0, 0; edge 0.025, 1.3, 1.4, 0.15. ramp = (1 − exp(−age/0.02))·exp(−age/τ); with u the strike direction and p ⟂ u, T += A·v·ramp·(cos(2πf·age)·u + 0.85·sin(2πf·age)·p) and spin += S·v·ramp·cos(2πf·age), summed over the hits. The cymbal is spun by spin degrees and tilted: Z −= 2.2·(X·T₀ + Y·T₁).
- Flash at the strike point, at the cymbal's rest position: a soft round spot in `#FFF5E6`, added on top: as the reference, a filled disc of its radius blurred with a Gaussian of sigma 0.6 × its radius (0.75 of the opacity at its centre, half that at 1.0 radius, nothing left by 3). Since sigma follows the radius, its shape is the same at every radius: a 49-point table out to 3 radii (`wire::flashProfile`), computed once. Radius (10 + 22v) design units, × 1.3 for SHOULDER, shrinking linearly to 0.7 × over T = 0.25 + 0.25v; opacity (0.4 + 0.6v)·k, k = (1 − age/T)².
- Row highlight: unchanged (section 10). Up to 16 hits, the oldest dropped; a hit is dropped once it is older than 6 s.

**Rendering.**
- The audio thread is unchanged: it only writes the FIFO.
- `CymbalView` covers the cymbal area only. An `juce::OpenGLContext` (OpenGL 3.2 core, 4× multisampling, component painting off, no continuous repainting) draws it on the context's own thread: the area's part of the background image as a texture (with mipmaps), then the mesh and the surface lines, the glow and the flashes. JUCE's software renderer never draws the moving cymbal, and the message thread paints nothing per frame.
- Buffers: the static geometry is uploaded once per preset: the mesh's segments (each its two mesh vertices and their metal), its vertices (radius, angle, dent light factor: a float texture), and the surface lines (each segment its two ends, kind and dent light factor). Per frame only the mesh's heights, the smooth surface's slopes and the glow (4 floats per vertex, in a second float texture: 2,320 vertices on the ring meshes, about 11,000 on 20" PAPER-THIN RIDE, 18,200 on 20" THIN FLAT RIDE, 10,700 on 22" SWISH and 18,800 on 22" RAVEN MEDIUM-THIN RIDE at the true sizes) and a few uniforms (tilt, spin, camera, the cymbal's screen extent) change. On the dented meshes the flex is summed per frame from a per-radius table (Σ over m of A_m(r)·cos mθ + B_m(r)·sin mθ, and its slopes) at the kept vertices only. The surface lines follow the tilt and spin, not the flex (22" SWISH's carry its dents, fixed at rest).
- Size: about 3,440 mesh segments and 2,700 to 10,700 surface line segments on the ring-mesh preset (20" MEDIUM NOVA RIDE; 20" THIN FLAT RIDE until 2026-12-04); on 20" PAPER-THIN RIDE about 11,600 mesh segments and 3,800 surface line segments (4,000 until 2026-12-04); on 20" THIN FLAT RIDE about 19,400 and 10,100 (29,500 in all); on 22" SWISH about 12,400 and 8,300 (20,700 in all); on 22" RAVEN MEDIUM-THIN RIDE about 19,700 and 1,700 (21,400 in all), at the true sizes (2026-12-05; a little more at the common radius before). The static geometry, dents included, is built once per preset.
- Lines: each segment is drawn as a thin quad (two triangles), 1 or 2 design units wide (the surface lines' widths per vertex, so they draw in one call, in order) and scaled with the editor, built in the vertex shader from its two ends (the core profile has no wide lines); multisampling antialiases them. No geometry shader is used.
- The lines' layer is a multisampled framebuffer the size of the view, cleared to black: the surface lines drawn over one another (no blending) and the mesh with `GL_MAX` (on the dented meshes the mesh first, then the surface lines over it). It is resolved into a texture, which is drawn over the background with `GL_MAX`; then the glow and the flashes are added. Where the driver refuses the framebuffer, all the lines lighten the background directly. The still drawing builds the same layer with JUCE's drawing.
- Frames: the hit tracker asks for one at 30 Hz while it keeps a hit (any hit younger than 6 s); otherwise none is drawn until the next hit, a resize or a preset change.
- Fallback: if no OpenGL context starts within 3 s of the view showing, or its shaders fail, the cymbal is drawn at rest (no motion, no glow) with JUCE's drawing, once per preset or size, as an image: the background and the lines at rest (20" PAPER-THIN RIDE, 22" SWISH and 22" RAVEN MEDIUM-THIN RIDE dented, 22" SWISH's surface lines following the dents), lightening it. Hits then show only as the lit row. `tools/cymbalis_snapshot` (which cannot capture OpenGL) always draws this still cymbal.
- A preset that fails to load shows its message in the cymbal area, drawn with JUCE, as before.

**Where the plugin differs from the reference's code**, all within the specification above:
- Glow: the reference adds its blurred layer only on pixels where the layer is already brighter than 150, which brightens the bright lines rather than surrounding them; the plugin draws the halo the specification describes, around the mesh lines only. Since 2026-10-28 some surface lines are that bright too (the gold lathing and edge lines at the top of 20" MEDIUM NOVA RIDE and 20" PAPER-THIN RIDE): the reference brightens them by up to half again, the plugin does not, so the lit top of their gold zones is dimmer than in the mockups, and the halo of the bright mesh lines under 20" PAPER-THIN RIDE's lathing still shows near its bell. On 22" SWISH (round 3) nearly every copper mesh line is brighter than 150 (its red channel), so its copper bell and band carry a faint copper haze between their lines, where the reference's stay dark between them. On 22" RAVEN MEDIUM-THIN RIDE (round 4) the gold bell zones and the rim band are a little dimmer than in the mockups for the same reason, and the bright dent walls on the bow carry a faint halo.
- Normalisation: the reference divides each mode's displacement by its largest value on the mesh, and the weights by the largest |J_m| at 50 points of [0, 1]; the plugin uses N_k for both.
- The slope around a ring wraps around (numpy's `gradient` is one-sided at the seam), and the mode zeros are the 4-decimal table above.
- The dented meshes' flex slopes are exact (from J_m′) where the reference differentiates its fine grid numerically (0.005 R apart: the same to the eye), and its glow's largest value D is taken over the kept vertices, not the whole fine grid.
- 14" HI HATS: the bottom cymbal is hidden by the top cymbal's rim polygon, antialiased, not by its blurred convex hull (the same outline, a softer edge in the reference); where two silhouettes of the clutch and rod overlap (thin slivers where the felt meets the body, the body the nut and the nut the rod) the lines behind are multiplied by 0.08 twice, not once (both invisible); the clutch and rod's lines lighten one another where they cross (the reference draws each over those before it); and each cymbal's glow is the halo described above, drawn with it.
