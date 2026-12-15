# Cymbal VELOCITY MAP: mockup (saved for later)

**This branch is never merged.** The owner asked for the mockup to be saved here for later (2026-12-15). It holds only the mockup: the pictures, and the scratch code that drew them in `CymbalisSnapshot`. The real work starts from `main` when it is picked up.

**Branched from** `main` `703c7a5`.

## What it shows

Option A (the drum map for each cymbal), with the hi-hats' PEDAL curve. The window copies Modalis's drum VELOCITY MAP (`plugin/PluginEditor.cpp`, `VelocityMapWindow`; `plugin/VelocityMap.h`), drawn with Cymbalis's page look. The curves are made-up examples.

- **`VELMAP_closed_nova.png`:** VELOCITY MAP  > under the CYMBAL box (61,473, 277 × 38), clear of the hi-hat pedal.
- **`VELMAP_nova_ride.png`** (rides and crashes, the presets with blend knobs). The window sits in the cymbal's place (466,60, 700 × 680), clear of the subtitle; the button reads VELOCITY MAP  < and is lit. Three lanes on one velocity axis:
  - **HIT STRENGTH:** one curve for every row.
  - **BELL 2 POSITION** round BLEND POSITION 1.
  - **BOW 2 POSITION** round BLEND POSITION 2.
  - **The EDGE threshold** (`EDGE 112+`), dashed through HIT STRENGTH only: the BOW row's notes at that velocity and up play EDGE.
- **`VELMAP_hihat.png`:** two lanes, each on its own axis:
  - HIT STRENGTH, with the EDGE threshold off (`EDGE OFF`, parked at the right);
  - **PEDAL:** the pedal CC in (0–127) against openness, CLOSED to OPEN. The dotted diagonal is today's behaviour; a glow marks where the pedal is now.
- **`VELMAP_primal_stack.png`:** HIT STRENGTH only, for the stacks: their rows are pieces, so they have no EDGE threshold.
- **The splashes**, not drawn (they weren't on `main`): HIT STRENGTH and the EDGE threshold, with no blend lanes.

## The owner's answers (2026-12-15)

1. **The threshold's label:** `EDGE 112+` (`EDGE OFF` when off). Already used in these pictures.
2. **Which rows the threshold affects (BOW only, or BOW2 too), and the blend lanes:** the real velocity blend (BLEND POSITION 2 as a true blend, `Velocity_Blend_Prototype.md` in the project) is built first. The velocity map waits for it.
3. **The window's place and size:** fine for now; it is fitted to Modalis's size when the map moves there.

## How it was drawn

`VELMAP=1 xvfb-run -a CymbalisSnapshot OUT vm` on this branch. The changes:

- `tools/cymbalis_snapshot/main.cpp`: with `VELMAP` set, it draws the default page plus NOVA, the hi-hats and PRIMAL STACK with the mock window, and nothing else;
- `tools/cymbalis_snapshot/velmap_mock/VelMapMock.h`: the window and button;
- `tools/cymbalis_snapshot/velmap_mock/ModalisVelocityMap.h`: Modalis's `VelocityMap.h` as it was at Modalis `main` `3468241`.

## When it is picked up

- **Order:** Cymbalis builds the shared map first, a copy of the drum map in its shared folder, bit for bit; then the cymbal map and this window. Modalis then switches its drums to the shared map and turns on its CYMBAL tab's VELOCITY MAP  >.
- **Before that:** the velocity blend.
- **Planning:** Modalis merge plan section 6, and the Cymbalis to-do's "VELOCITY MAP for cymbals".
