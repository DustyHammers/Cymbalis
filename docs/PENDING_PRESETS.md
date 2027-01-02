# Pending presets

Bakes kept in the repo before they become presets, so that their settings are not lost. A pending bake lives in
`resources/pending/`, not `resources/presets/`. Nothing builds, packs or checks it: CMake packs only the presets it
lists, and CI's bake checks (`bake_lock.py`, the unpack check, `cymbalis_edgering`, `cymbalis_edgeclick`, the identity
script) read `resources/presets/*.bake.json` only. The plugin and Modalis are unchanged by it.

To make one a preset:
1. Move it into `resources/presets/` under its preset's name.
2. Register it as any new preset: CMake's preset list, `SlotTable.h`, `CymbalSpec.h`, its drawing (mockup first), the
   tests and docs that list every preset.
3. Set its geometry to its real size (`tools/set_geometry.py`), then redo its trims, skip thresholds and loudness tables
   (`cymbalis_trims`).

## None pending

`newswish`, the swish from the owner's recordings, became **24" MEDIUM SWISH** (`medium_swish_24`) on 2027-01-01: its
bake is `resources/presets/medium_swish_24.bake.json`, its record in `docs/PORT_MAP.md`, "24" MEDIUM SWISH", and
`docs/BUILDS.md`, "24" MEDIUM SWISH".
