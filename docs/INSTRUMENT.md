# The cymbal instrument layer

`shared/cymbal/` holds what a plugin needs to play one cymbal besides the engine itself (`plugin/dsp`): the presets, the cymbal that plays one of them, Cymbalis's way of turning MIDI into strikes, and the settings a session saves. It is plain C++17 with no JUCE: no JUCE header, type, thread or lock.

- **The library.** It builds as the static library `cymbalis_instrument`, which links `cymbalis_fast` (the engine) and the system zlib (`find_package(ZLIB)`; it is in the macOS SDK).
- **Cymbalis.** Its processor (`plugin/PluginProcessor.*`) is a JUCE shell around the layer (section 5).
- **Modalis.** It uses the layer from Cymbalis as a git submodule, one instrument per cymbal of its kit, all sharing one preset library (plan step 3).
- **The cymbal page.** The editor's cymbal page is shared too, bound to the selected cymbal through an interface: `shared/cymbal_ui/`, `docs/CYMBAL_PAGE.md`.

The layer moved out of Cymbalis's processor unchanged (2026-12-08): every preset, row and setting plays bit for bit as it did, through the processor, and the saved session is byte for byte the same (section 8).

## 1. The parts

| File | What it is |
|---|---|
| `SlotTable.h` | The presets (`kPresets`), the rows (`kSlots`), their default notes and sticks, the note sets, the hi-hat's own notes, each preset's category (section 1.6). Moved from `plugin/`; the editor and the tools include it from here. |
| `BakeUnpack.h` | A packed bake (format 1, `docs/BUILDS.md`, "The presets") unpacked with the system zlib: the same JSON tree, and for damaged data the same error text, as the JUCE unpack in `plugin/PackedBake.h`. |
| `PresetLibrary.h` | Every preset parsed once, then only read (section 1.1); a preset made of parts, each part's bake (section 1.5). |
| `CymbalInstrument.h` | One cymbal playing one preset of a library (section 1.2): one engine, or one per part (section 1.5). |
| `NoteMap.h` | Cymbalis's note map: MIDI channel, notes per row, MIDI learn, pedal CC, sticks (section 1.3). |
| `SessionState.h` | The settings a session saves, as plain data (section 1.4). |
| `CymbalVelocityMap.h`, `.cpp` | The cymbal VELOCITY MAP: its lanes, ranges, which presets have which, and its saved text (section 6). |
| `CymbalSpec.h` | Each preset's spec (alloy, weight, finish) and its rows' text for the spec line (section 1.7). |
| `test/instrument_test.cpp` | The layer's own test, without JUCE (section 8). |

### 1.1 The preset library

`PresetLibrary::load (lookup)` parses every preset in `kPresets`:

- it unpacks the preset's packed bake and loads it;
- it finds each row's TIP and SHOULDER entries (-1: the row is silent, as a `mayBeMissing` row whose bake lacks it);
- it builds the twin bake when the bake has doublets;
- it keeps the error text of a preset that fails. That preset plays nothing, and `load` does not throw.

**The packed bytes come from the owner.** `lookup` is a callback: given a packed name (`nova_ride.bake.pack`), it returns the bytes and their size, or null when the owner has none. It is also asked for a part delta's base bake by name (section 1.5). Cymbalis's callback reads the packs from its bundle's resources folder, `Contents/Resources/presets`, through a `dhbundle::FileFolder` kept until `load` returns (since 2026-12-26; until then it looked in its binary data; `shared/dhbundle/README-bundle.md`, `docs/BUILDS.md`, "Packed presets in the bundle"). The bytes need only stay valid until `load` returns.

**One library, many cymbals.** The library is held as `std::shared_ptr<const PresetLibrary>` and nothing in it changes after `load`. Any number of instruments may share it, on any threads; a kit of ten cymbals holds one copy of each bake. `load` allocates and takes a few hundred milliseconds: never on an audio thread.

### 1.2 The cymbal instrument

`CymbalInstrument` is one engine (`FastEngine`) playing one preset of a library. It is what Cymbalis's processor did for its cymbal, moved as it was.

- **Cymbals built off the audio thread.** `setPreset` chooses a preset. The owner's background thread calls `loaderTick()`, which builds that preset's cymbal at the prepared rate and frees the one the audio thread retired. With `CYMBALIS_TUNING`, it also rebuilds the cymbal when its ring length changes, or when DOUBLETS leaves or reaches 0 everywhere.
- **The swap.** The audio thread takes a new cymbal at the start of a block, without a lock. A ringing cymbal fades out over 30 ms (a raised cosine). The new cymbal continues the old one's engine clock, and the hi-hat takes the pedal where it is.
- **`prepare (sampleRate)`.** It loads and prepares the chosen preset's cymbal. A new rate stops the ring; the same rate keeps it. The clock continues either way.
- **Rows, not notes.** The core call is `strikeRow (row, stick, velocity, sample)`: strike row `row` at incoming velocity `velocity` (0..1, the MIDI velocity / 127) at sample `sample` of the block.
  - The block is rendered up to that sample first.
  - The row plays its preset's entry for `stick` where the preset offers a choice on it, else its fixed entry. A silent row does nothing.
  - The position comes from Blend Position 1 on the bell rows where the preset has its blend knobs, else it is the row's base position (or the row's own, `PresetSlot::position`). Since 2026-12-17 Blend Position 2 moves no row: the bow rows strike at 0.5 and it is their swell scale (below).
  - **The swell scale** (EDGE SWELL, since 2026-12-17; `docs/TUNING.md`, "EDGE SWELL"; `docs/PORT_MAP.md`, live-engine decision 43). On the bow rows (`Blend::bowToEdge`: BOW and BOW2) of a preset where Blend Position 2 swells (`swellKnob` in `SlotTable.h`: one bake, no pedal, a BOW row and an EDGE row; the rides, the crashes, 22" SWISH, 18" CHINA LOW and the splashes), the strike carries Blend Position 2 as its scale k (`rowSwell`): `FastEngine::strike (entry, velocity, position, k)`. On 14" HI HATS (since 2026-12-19; `hatBlend`, live-engine decision 44) the bow rows carry Blend Position 2 the same way, and the hi-hat's strike takes it as the EDGE capture's share in its TIP strike (no swell); its bell rows take Blend Position 1 through their position, as on the other presets with blend knobs. Every other row, and every row of the stacks and the chimes, carries 0 and calls the three-argument `strike`, as before; k = 0 plays the hit as before, bit for bit. The engine finds the bake's `EDGE` entry and the loudness tables itself and hands over where the entry's tuning has the swell on. It is still one hit: one hit event and one strike report, the bow's.
  - The engine velocity follows the Velocity Sensitivity law, vf + s (v − vf) with vf = 100/127 (section 6).
- **The hi-hat's pedal.** `setPedal (value, sample)` takes 0 (closed) to 127 (open), from that sample on. `pedalOpenness()` is the engine's smoothed openness at the end of the last block, for the editor.
- **The CHOKE** (since 2026-12-21; `docs/PORT_MAP.md`, "CHOKE", live-engine decision 46). `setChoke (value, sample)` takes 0 (no hand) to 127 (the firmest grip), from that sample on, on every part of the playing preset; the same preset's cymbal rebuilt takes the value held (`chokeValueNow()`); a switch to another preset clears it to 0 (since 2026-12-22, the owner's choice), so a cymbal never starts choked by a CC sent for the one before. `presetHasChoke (preset)` (`SlotTable.h`) gives the presets with one: all but the hi-hats and 22" 20" 13" 9" PRIMAL STACK; on the others it does nothing.
- **The sizzle chain.** `setChainOn (preset, on)` is a switch per preset, which the cymbal of that preset takes at every block. `chainEnvelope()` gives its envelope for the editor.
- **The jingle ring** (section 1.8). `setJinglesOn (preset, ring, on)` is a switch per ring (`jingleRing (preset, part)`, `Jingles.h`), which its part takes at every block; `presetHasJingles (preset)` whether its parts carry one; `jingleShake (ring, pair)` each ring's pairs' shakes at the end of the last block, for the editor (0 while off).
- **Hit events.** Each strike pushes a `HitEvent` (row, stick, rim, position, engine velocity) into a 64-event single-producer, single-consumer FIFO (`popHit`, `clearHits`). A full FIFO drops the event.
- **Strike reports.** A `StrikeObserver` (`setStrikeObserver`) hears each strike's row, entry, engine velocity, sample and part (section 1.5), on the audio thread. Cymbalis's LAST HIT meter uses it.
- **Tuning** (`CYMBALIS_TUNING`, `docs/TUNING.md`).
  - `tuning (preset)` and `setTuning (preset, t)` hold a `Tuning` per preset. `setTuning` does its work off the audio thread: the excitation gains, stereo gains, SPACED STEREO's half angles, the EDGE VOICE FROM BOW table and the per-band decay coefficients. It hands them to the audio thread through a triple buffer, which the next block takes.
  - `onsetPeaks` gives when each band of an entry's last strike peaked.
  - On a preset made of parts each of these is per part (section 1.5).
  - The tuning file's text (`tuning::toJson` / `fromJson`) is JUCE code, outside the layer: the layer exchanges `Tuning` structs only. Since 2026-12-26 it is shared, in `shared/cymbal_tuning` (`cymbalis_tuning_files`, JUCE, tuning builds only), with the tuning files in the plugin bundle (`BundleTuning.h`; `docs/TUNING.md`, "Tuning files in the bundle"). An owner that wants them: `bundle_tuning::read` once after the library (from its bundle's `Contents/Resources/tuning`, e.g. a `dhbundle::FileFolder`), `applyTo` each instrument it makes, and `fillMissing` on each session's state before `session::apply`, so that a session without a preset's tuning plays the file's, not the bake's (`apply` takes every preset not given back to its bake).

### 1.3 Cymbalis's note map

`NoteMap` turns MIDI into rows of one instrument, the way Cymbalis does it:

- **Channel.** Notes are read only on the MIDI channel (default 16).
- **Notes.** The notes are kept per note set. The cymbals share theirs; each preset with notes of its own, the hi-hats (14" HI HATS, since 2026-12-19 15" RAVEN HIHATS and since 2026-12-25 14" THIN DARK HI HATS), keeps its own set, apart from the cymbals' and from each other's (`noteSet`: 0 the shared set, then 1, 2, … in `kPresets`'s order; `kNumNoteSets`, `defaultNote`). Several rows on one note all strike, in row order.
- **MIDI learn.** The next note-on on the channel goes to the learning row of the chosen preset.
- **Pedal CC.** The hi-hat's pedal CC is read on every channel (default CC 4, `kDefaultPedalCc`, since 2026-12-22; CC 1, the mod wheel, until then).
- **Choke CC** (since 2026-12-21). The CHOKE's CC (`chokeCc`, `setChokeCc`, 1–127; default `kDefaultChokeCc`, CC 1) is read on every channel too and goes to `setChoke`. The pedal's default moved to CC 4 on 2026-12-22 so that the two don't share a controller; a session saved before keeps its pedal on CC 1.
- **Sticks.** The stick chosen for each row of each preset.

The owner parses its MIDI and hands over note-ons with a velocity above 0 (`noteOn`, any channel) and control changes (`controlChange`), between the instrument's `beginBlock` and `endBlock`. `beginBlock()` takes the channel, the pedal CC and the choke CC once per block.

Another owner need not use it. Modalis maps its kit's notes its own way and calls `strikeRow`, `setPedal` and `setChoke` itself.

### 1.4 Saved state as plain data

`SessionState` holds the cymbal settings a session saves:

- the chosen preset;
- the MIDI channel and the pedal CC;
- the notes per note set and row;
- the sticks per preset and row;
- the chain switches;
- the jingle ring switches;
- with `CYMBALIS_TUNING`, each preset's tuning.

The functions in `namespace session`:

- **`capture`** reads the settings from an instrument and its note map.
- **`apply`** sets them through the setters, in a fixed order (channel, pedal CC, notes, sticks, chain switches, jingle switches, preset, tuning). It is safe while the audio thread plays.
- **`toAttributes`** gives the settings as the named text values Cymbalis writes on its session's `Session` element: the same names, values and order as before (`preset`, `midiChannel`, `pedalCc`, `note_...`, `stick_...`, `chain_<id>` only when on, `jingles_<id>` only when on); since 2026-12-21 also `chokeCc`, only when not CC 1, so a session that never changed it reads as before in older builds.
- **`fromAttributes`** reads such values back, the first of a name counting, with the fall-backs sessions have always had:
  - a missing value takes its default;
  - numbers are read as JUCE reads them;
  - a former preset id (`kFormerPresets`: `smoke_flat_ride`) opens the preset in its place, with the old id's notes and sticks;
  - an unknown preset id (DARK CRASH 18"'s `konstan`) opens the first preset, its sticks and chain switch passed over and the shared notes kept;
  - NOVA's stick keys from before the other presets had a choice (`stick_BELL`) are kept.

The owner writes and reads the text. Cymbalis writes it as XML, and writes the tuning as tuning files, only where they differ from the bake.

### 1.5 Presets made of parts

Since 2026-12-12 (`docs/PORT_MAP.md`, live-engine decision 41 and "PRIMAL STACK") a preset may be made of **parts**: several bakes, each played by an engine copy (`FastEngine`) of its own, grouped into **pieces**, the cymbals of a stack. The first is 20" 13" 9" PRIMAL STACK: pieces CHINA, HATS and CHIME. Since 2026-12-14 (decision 42) each piece is one part, `china`, `hats` and `chime`, and each china and hats row plays its own entry of its piece's bake: CHINA TIP and HATS TIP the `TIP` entry, CHINA EDGE and HATS EDGE the `EDGE` entry. Until then it had five parts, `china_tip`, `china_edge`, `hats_tip`, `hats_edge` and `chime`, each china and hats row on its own part's `EDGE` entry; sessions and tuning files saved then still load ("Sessions" below). Since 2026-12-13 9" 6" CHIME STACK and 10" 7" CHIME STACK follow it (`docs/PORT_MAP.md`, "CHIME STACKS"): two pieces each, a chime each, one part per piece (`chime_9` and `chime_6`, `chime_10` and `chime_7`), and four rows. The layer needed no change for them.

- **The table** (`SlotTable.h`). `PresetInfo::numParts` and `parts` (each a `PresetPart`: id, bake file, piece) and `numPieces` and `pieces` (each a `PresetPiece`: id, name); its `bakeFile` is null. Each row (`PresetSlot`) names its `part` and may give its own strike `position` (the stack's rows strike where their data was fitted, not at their slot's base position). Since 2026-12-28 a row may also strike a second part with the same hit (`alsoPart`, −1 for none; `alsoTipEntry` and `alsoShoulderEntry` for the stick chosen, `alsoVelocity`, `alsoPosition`): 18" 14" CHINA STACK's rows ring both its chinas, or its bell and the 14" china (`docs/PORT_MAP.md`, "18" 14" CHINA STACK"); the library resolves its entries when the preset loads (`PresetData::alsoEntry`; a missing one is the preset's load error). At most `kMaxParts` 5 parts (PRIMAL STACK uses 3 since decision 42; the limit stays) and `kMaxPieces` 3 pieces. Helpers: `partCount`, `partBakeFile`, `rowPart`, `rowPosition`. A preset with one bake has `numParts` 0 and is part 0 of itself: everything below is then exactly as before.
- **The library.** `PresetData::parts` holds each part's bake (`bake` and `twinBake` stay part 0's). Each row's TIP and SHOULDER entries are looked up in its part's bake. A preset fails, and plays nothing, if any of its parts fails. A stack part keeps its packed bytes, from which `atPitch (preset, part, semitones)` builds its bake at another PITCH (decision 40; it allocates and takes a while, so the loader calls it, never the audio thread).
- **Part deltas** (since 2026-12-14; `plugin/dsp/PartDelta.h`, `docs/BUILDS.md`, "Part deltas"). A part's packed bake may be a part delta: a few values over a base bake named by its file, and optionally a rule that derives the base's bank first (the CHIME STACKS' four chimes, over PRIMAL STACK's `primal_stack_chime.bake.json`; the 6", 10" and 7" derived from it by the chime rule, `docs/PORT_MAP.md`, "CHIME STACKS"). The library asks the owner's `PackedLookup` for the base's packed bake by name (`primal_stack_chime.bake.pack`), resolves the delta against it with `delta::resolve` (the same resolver as `loadBake`; it applies the rule, then the values) and loads the result as any bake. The delta's checks (the base's mode count and the checksum of its frequencies, and since format version 2 the lock on its base where the delta carries one, `base.lock_fnv1a64`) refuse a delta made for another base, or for a base since refitted or re-baked, and that part's preset fails with the message.
  - **A whole preset** (since 2026-12-15: 10" SPLASH, 8" SPLASH and 6" SPLASH; `docs/PORT_MAP.md`, "SPLASHES"). A one-bake preset's packed bake may be a delta too, read the same way: the library resolves any packed delta, whatever the preset. The splashes' are deltas of 16" THIN CRASH's `azcrash.bake.json` with the splash rule, which derives a smaller cymbal's mode bank from the crash's, and they carry every value of their own: the tuning block, the notes and geometry, and each entry's tunable values (format version 2; null where the entry has none). They lock the crash's bake (`0xb087d728271f12dc`), so a refit or re-bake of the crash fails them with a message saying to rebuild them on purpose, while a re-tune of the crash goes through and reaches none of them.
  - The lookup must answer for `azcrash.bake.pack` too: a kit without 16" THIN CRASH still needs it for the splashes. Without it a splash fails: "10" SPLASH: its base bake azcrash.bake.json is missing from the plugin".
  - A splash keeps no packed bytes after `load` (it has no PITCH and no stack block), so it holds one bake, its own, as any one-bake preset. Its sessions, TUNING page and tuning files are a one-bake preset's (`docs/TUNING.md`, "Tuning files"). The layer's only change for them is in the resolver (`delta::resolve`: the rule, the version 2 keys and the lock); no new interface.
  - **18" CHINA LOW** (since 2026-12-15; `docs/PORT_MAP.md`, "18" CHINA LOW") is a whole preset of the same kind: a delta of 22" SWISH's `swish.bake.json` with the china rule, which derives an 18" china's mode bank, its recorded edge envelopes and its voicing from SWISH's, carrying every value of its own as the splashes' do. It locks SWISH's bake (`0xfc2c469b54c0bfa3`). The lookup must answer for `swish.bake.pack` too: a kit without 22" SWISH still needs it for the china. Without it the china fails: "18" CHINA LOW: its base bake swish.bake.json is missing from the plugin". The layer's only change for it is the rule in the resolver.
  - **15" RAVEN HIHATS** (since 2026-12-19; `docs/PORT_MAP.md`, "15" RAVEN HIHATS from 14" THIN DARK HI HATS") is a whole preset of the same kind: since 2026-12-25 a delta of 14" THIN DARK HI HATS' `thin_dark_hihats_14.bake.json` with the hats-voice rule, which makes larger, heavier hats from the dark hats' knots (fewer modes, every mode lower) and bakes them again, carrying every value of its own. It locks the dark hats' bake (`0x1478bc0bf704f804`). The lookup must answer for `thin_dark_hihats_14.bake.pack` too: a kit without 14" THIN DARK HI HATS still needs it for the 15" hats. From 2026-12-19 to 2026-12-25 it was a delta of 14" HI HATS' `hihat.bake.json` with the hats rule (its lock `0xfe1c1bf94dad1203`), and for an hour on 2026-12-25 a full bake. The layer's only changes for it: the resolver's rules, and a note set of its own (section 1.3, "Notes").
  - **18" THIN DARK CRASH** (since 2026-12-16; `docs/PORT_MAP.md`, "18" THIN DARK CRASH") is not a delta: its packed bake is a full bake of its own, as 18" MEDIUM-THIN CRASH's, with no base and no lock. The lookup needs only its own `thin_dark_crash_18.bake.pack` for it. The layer has no change for it.
  - The lookup must answer for a base by name whether or not the base's own preset is among the owner's presets (a kit without PRIMAL STACK still needs `primal_stack_chime.bake.pack` for both CHIME STACKs). A base it does not have fails the preset: "9" 6" CHIME STACK (chime_9): its base bake primal_stack_chime.bake.json is missing from the plugin", and 10" 7" CHIME STACK likewise.
  - The owner packs a delta as it is: `tools/pack_bake` checks that it resolves against its base and loads, and writes the delta's own tree.
  - `PartData::basePacked` keeps the base's packed bytes, one copy shared by the parts on that base, for `atPitch`, which resolves (and derives) the delta again and then pitches.
- **The cymbal.** One `Cymbal` holds every part's engine; all are built, prepared, swapped and faded together, and rendered into the same block: part 0 into the owner's buffer, each other part into a scratch buffer and added. `strikeRow` strikes the row's part's engine at `rowPosition`, and a row's second strike (`alsoPart`) that part's engine with the same hit: its velocity the row's after the VELOCITY MAP's HIT STRENGTH times `alsoVelocity`, through the Velocity Sensitivity law, at `alsoPosition`; the observer gets its report before the row's own. Hit events carry the row (part 2's hit display finds the piece from it); strike reports also carry the part (`StrikeReport::part`, 0 on a preset with one bake).
- **Rebuilds per part.** A new ring length, DOUBLETS leaving or reaching 0, or a stack part's new PITCH rebuilds only the parts it touches: the loader builds new engines for them (`buildCymbal (preset, rate, parts)`), the audio thread takes them into the playing cymbal at the start of a block and fades their old engines out over 30 ms, and the other parts ring on untouched.
- **Tuning per part.** `tuning (preset, part)`, `setTuning (preset, part, t)` and `onsetPeaks (preset, part, entry, out)`; the calls without a part are part 0's. A tuning message through the triple buffer carries every part of the preset. The TUNING page and tuning files work per piece and write a piece's values to each of its parts (`docs/TUNING.md`, "Presets made of parts").
- **Sessions.** `SessionState::tuning` is per preset and part. Cymbalis writes a `Tuning` element per part that differs from its bake, with a `part` attribute naming it (`preset="primal_stack" part="hats"`); a part without one loads its bake's values.
- **Sessions saved with PRIMAL STACK's five parts** (before 2026-12-14) load into the three, through the shared migration in `SessionState.h` (`FormerPart`, the table `kFormerParts` in `SessionState.cpp`):
  - `formerParts (preset, part)` names a part's former parts (`china`: `china_tip` and `china_edge`; `hats`: `hats_tip` and `hats_edge`; none for `chime` or any other preset); `formerPart (preset, id)` finds one by its id.
  - A part with no `Tuning` element of its own reads its former parts' elements, each as a tuning file against the part's bake, with its row's articulation (`edge`) taken as the one that plays the row now (`formerArticulationIds`: `edge` as `tip` for a TIP part, `edge` as `edge` for an EDGE part).
  - `fromFormerParts (bake, read)` makes the part's tuning: the whole values (PITCH, NOISE LEVEL, OUTPUT GAIN, RING LENGTH ...) and the entries no row plays from the EDGE part (`FormerPart::whole`); each row's articulation values and re-hit damping weight from its former part. The TUNING page wrote a piece's whole values to both its parts alike, so the TIP part's are the same; if they differ (a session edited by hand), the EDGE part's win. A former part the session does not name leaves its values at the bake's.
  - Cymbalis's `readTuningState` calls them; an owner with a session reader of its own calls them the same way. A session saved again names the three parts.
  - The former part ids appear in the shared code only in `kFormerParts` and the instrument test. Tuning files with the five-part lists load too (`docs/TUNING.md`, "Presets made of parts").
- **Tests only.** `forceCapture (k)` (every round-robin strike plays capture k) and `testStackNoise (on, k)` (the noise layer off or on, its streams restarted as sequence k), between blocks, for the stack's reference check (`docs/PORT_MAP.md`, "PRIMAL STACK", "Checks"). Nothing in the plugin calls them.

### 1.6 Categories

Since 2026-12-17 each preset has a **category**, in `SlotTable.h`, moved there from Modalis's kit (`plugin/KitCymbals.h` at Modalis `8b988e5`) so a preset declares its own where it is added:

- **The six, in order:** `CymbalCategory` (`ride`, `crash`, `hiHat`, `multi`, `china`, `splash`) and their names, `kCymbalCategoryNames`: RIDE, CRASH, HI HAT, MULTI, CHINA, SPLASH (singular: Modalis's lists' headers and the line under its CYMBAL tab's dropdown).
- **Each preset's:** `kPresetCategories`, one line per preset in `kPresets`'s order, by id; a `static_assert` stops the build when a preset has no line or the lines are out of order. 22" SWISH and 18" CHINA LOW are CHINA, the stacks and the chimes MULTI, 18" THIN DARK CRASH a CRASH, 14" HI HATS and 15" RAVEN HIHATS HI HAT.
- **Reading:** `presetCategory (preset)` (RIDE for an index out of range, as Modalis's `cymbalType`) and `categoryName (category)`.
- **Not here:** which category may take another's place in a kit stays Modalis's rule (`cymbalCanReplace`). Cymbalis's own editor doesn't use the categories.
- **For Modalis:** at its pin move it can delete its own `CymbalType`, `kCymbalTypes`, `kPresetTypes` and `cymbalType` and read these. Its own table has 16 lines; if it keeps it, it must add 18" THIN DARK CRASH, because its 17th line would otherwise have a null id, which `cymbalType` reads for a preset it doesn't list.

### 1.7 The spec line's rows

Since 2026-12-17 (`CymbalSpec.h`) a preset may have a **spec**, the owner's: its alloy, its weight in grams and up to two finish rows; since 2026-12-19 a pair of hi-hats may give both cymbals' weights (`bottomGrams`), its first row then "B20  ·  1198 G TOP / 1264 G BOTTOM" (15" RAVEN HIHATS). `specRows (preset)` gives its rows as UTF-8 text: none for a preset without a spec, else the alloy and weight ("B20  ·  2169 G", the separator two spaces, U+00B7 and two spaces, as Modalis's) and then the finish rows, in capitals. Three presets have one (20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE); the others none until the owner gives theirs, each one line in `kPresetSpecs`. The drawing is the owner's: Cymbalis draws the rows under its CYMBAL box (`docs/UI_SPEC.md` section 4), and Modalis can draw them on its CYMBAL tab.

### 1.8 Jingle rings

Since 2026-12-20 (`docs/PORT_MAP.md`, live-engine decision 45, "JINGLE RING"): a ring of five jingle pairs on some parts, listed in `Jingles.h` (`kJingleParts`: 20" 13" 9" PRIMAL STACK's `china` and `hats`; `kJingleSpares` keeps the hi-hats' measured entries, given to no bake), each with its drive and level references and its seed (`JingleSpec`, `plugin/dsp/JingleSettings.h`).

- **Not in the bakes.** `PresetLibrary::load` gives each listed part's bake its ring on a copy (`BakeData::jingle`), and `atPitch` does the same for a stack part rebuilt at another pitch; a tuned copy keeps it. No bake file changes, so no part delta's lock moves (a delta's part would take its own entry, with its own references and seed). `jingleSpec (preset, part)`, `presetHasJingles (preset)` and `jingleSpecForBake (file)` read the table.
- **The switch** is the instrument's, one per ring (section 1.2): on the stack the china's and the hats' are separate; `PresetLibrary::hasJingles` tells whether a preset's parts carry one and loaded.
- **Rings for the drawing:** a preset's parts with a ring, in part order (each hi-hat: ring 0; PRIMAL STACK: ring 0 the china's, ring 1 the hats'), the same numbers as the switch's, `CymbalInstrument::kMaxJingleRings` at most.

## 2. Threads

The owner drives everything. The layer creates no thread and has nothing static or global: several instruments may live in one process, each rendering on whatever thread calls it.

| Calls | Thread |
|---|---|
| `PresetLibrary::load` | Any thread but an audio thread (it allocates); once, before the instruments. |
| `CymbalInstrument` constructor and destructor | Off the audio thread. Before the destructor, the owner has stopped calling `loaderTick` and the block calls. |
| `loaderTick` | One background thread at a time (Cymbalis: its loader thread, every 10 ms). It allocates and may take a while. |
| `prepare`, `setStrikeObserver` | While no block runs (Cymbalis: `prepareToPlay`). `prepare` allocates. |
| `beginBlock`, `strikeRow`, `setPedal`, `endBlock`, `isPlaying`, `playingPreset`; `NoteMap::beginBlock`, `noteOn`, `controlChange` | One audio thread at a time, during a block. Nothing here allocates, frees or locks. |
| `setPreset`, `presetIndex`, `setChainOn`, `chainOn`, `chainEnvelope`, `setJinglesOn`, `jinglesOn`, `jingleShake`, `pedalOpenness`; the note map's settings | Any thread (atomics). |
| `popHit`, `clearHits` | One reader (Cymbalis: the editor's message thread). |
| `presetError` | Any thread but the audio thread (it returns a `std::string`). |
| `tuning`, `setTuning` (`CYMBALIS_TUNING`; per part, section 1.5) | Off the audio thread (Cymbalis: the message thread). `setTuning` takes a mutex that the audio thread never takes. |
| `onsetPeaks` (per part, section 1.5) | Any thread (a reader may see two strikes' values mixed for a moment). |
| `session::capture`, `session::apply`, `toAttributes`, `fromAttributes` | Off the audio thread (they allocate). |

Inside the instrument, `std::mutex` guards only the loader against `prepare` (`buildLock`) and the tuning writer against the loader (`tuningLock`). The audio thread takes neither; it hands cymbals over through atomic pointers and tuning through the triple buffer.

## 3. How an owner drives it

```cpp
auto library    = cymbalis::PresetLibrary::load (lookup);          // once, off the audio thread
auto instrument = std::make_unique<cymbalis::CymbalInstrument> (library);
auto noteMap    = std::make_unique<cymbalis::NoteMap> (*instrument); // if the owner plays Cymbalis's way

// A background thread, until the instrument goes away:
//     instrument->loaderTick();   then wait about 10 ms

// prepareToPlay:
instrument->prepare (sampleRate);

// Each block (audio thread):
instrument->beginBlock (left, right, numSamples, { velocitySensitivity, blend1, blend2 });
noteMap->beginBlock();
//     for each MIDI event, in order:
//         note-on, velocity > 0:  noteMap->noteOn (channel, note, velocity, sample);
//         control change:         noteMap->controlChange (controller, value, sample);
//     or, without the note map:   instrument->strikeRow (row, stick, velocity / 127.0, sample);
//                                 instrument->setPedal (value, sample);
//                                 instrument->setChoke (value, sample);
instrument->endBlock();          // left and right now hold the cymbal

// The editor (message thread):
//     while (instrument->popHit (e)) ...;   instrument->pedalOpenness();  instrument->chainEnvelope();

// Saving and loading:
auto attributes = cymbalis::session::toAttributes (cymbalis::session::capture (*instrument, *noteMap));
//     ... write them; read them back ...
cymbalis::session::apply (cymbalis::session::fromAttributes (attributes), *instrument, *noteMap);
```

- **Silent blocks.** `endBlock` writes the whole block. While no cymbal is built yet, or its preset failed, `isPlaying()` is false: strikes and the pedal do nothing, and the block holds silence (or the fade of the cymbal switched away from).
- **Several cymbals.** Each instrument renders into its own buffer. An owner that renders several on a job pool (Modalis: dhpool) runs each instrument's block on one worker at a time.

## 4. Per-block inputs

The owner passes Velocity Sensitivity (0..1) and the two Blend Position values (0..1) at each `beginBlock`. Cymbalis reads them from its host parameters. The instrument reads nothing else from the owner during a block. Blend Position 1 moves the bell rows; Blend Position 2 is EDGE SWELL's scale on the bow rows (section 3, since 2026-12-17). Modalis passes each kit cymbal's own Blend Position 2, the kit's control for that cymbal, so a kit cymbal swells as the plugin does; an owner that passes 0 plays every hit as before.

## 5. What stays in a plugin's shell

Cymbalis's processor keeps what is JUCE's or the plugin's own:

- **The plugin itself.** The `juce::AudioProcessor`, the five host parameters (`createParameterLayout`, unchanged) and the bus layout.
- **MIDI parsing.** The shell reads the `juce::MidiBuffer`'s raw bytes: no allocation, sysex skipped, note-ons with a velocity above 0 and control changes handed to the note map at their sample.
- **The output stage.** Volume smoothing and the Pan law come last, as before. In Modalis the kit's mixer does level and pan.
  - When no cymbal plays a block, the shell clears its buffer before `endBlock`, as the processor always did. JUCE then marks the buffer clear and skips the gain (section 9).
- **The TUNING meters.** `meterBlock`, `startHitMeter` (fed by the instrument's strike observer) and `readMeters`.
- **The loader thread.** A `juce::Thread` calling `loaderTick` every 10 ms.
- **The resources.** The lookup of the packed bakes: files in the plugin bundle's resources folder since 2026-12-26 (`shared/dhbundle`, which Modalis can use for its own bundles), in the binary data until then.
- **The editor.** Its size and page, and `createEditor`.
- **The session XML.** The `Session` element's attributes from `toAttributes`, then `editorWidth`, `editorHeight` and `editorPage`, the `Tuning` children (tuning files' JSON, only where a preset differs from its bake), the parameters' state, and the missing-Pan fix for old sessions.
- **The public methods.** Every method the editor and the TUNING page call stays, as a forward to the instrument, the note map or the library.

## 6. The velocity map

`CymbalInstrument::strikeRow` plays each preset's VELOCITY MAP (`CymbalVelocityMap.h`, built on the shared map `shared/velmap`) just before the Velocity Sensitivity law: the struck row's HIT STRENGTH, the BELL 1 and BELL 2 offsets, a bow row's edited EDGE SWELL share; `setPedal` plays the PEDAL lane. `velocityMap (preset)` and `setVelocityMap (preset, map)` (message thread; lock-free tables for the audio thread), `standardSwell (preset, slot)` (a bow row's tuned swell, which the window draws); the session saves each map that isn't standard as `velmap_<preset id>` (`SessionState::velocityMaps`). A standard map plays bit for bit as before it existed. Details: `docs/VELOCITY_MAP.md` section 8.

## 7. Building

The root `CMakeLists.txt` adds `shared/dhpool`, `plugin/dsp` and `shared/cymbal` before anything that needs JUCE. So `cmake -DCYMBALIS_BUILD_PLUGIN=OFF` builds the layer and its test without fetching JUCE, which proves the layer is free of it.

- **The rules.** The layer builds in C++17, with and without `CYMBALIS_TUNING` (a public definition of `cymbalis_fast`), and without AVX in the x86_64 slice, as the plugin.
- **FP contraction.** It keeps the compiler's default FP contraction, as the processor's own code did, so the arithmetic that moved (the velocity law, the strike position, the fade) rounds as before.
- **Another project.** A project using the layer from the submodule adds `shared/dhpool`, `plugin/dsp` and `shared/cymbal`, in that order as Cymbalis's root `CMakeLists.txt` does (`plugin/dsp`'s engine pool and the layer's test link `dhpool`), and links `cymbalis_instrument`.

## 8. Checks

- **The layer's own test.** `cymbalis_instrument_test <resources/presets>` runs without JUCE, a few seconds, in CI's JUCE-free build on every run (`docs/BUILDS.md`). It checks:
  - every preset loads from its packed bake (a test packer using the system zlib), 18" THIN DARK CRASH (since 2026-12-16) with its rows' entries, as any one-bake preset;
  - three instruments sharing one library each play bit for bit what they play alone, on one thread and with their blocks on a dhpool job pool of 2 and 3 threads;
  - the note map's rules;
  - the saved state's round trip and its fall-backs, numbers read as JUCE reads them included (a VELOCITY RANGE value among them);
  - VELOCITY RANGE (since 2026-12-15; `docs/TUNING.md`): single hits on five strike paths (20" MEDIUM NOVA RIDE's recorded edge, 22" SWISH's BOW, 20" THIN FLAT RIDE's RIM, 14" HI HATS' TIP, PRIMAL STACK's CHINA EDGE with its noise layer off), 9 dB against 0, HIT VARIATION off: +9.0 dB at velocity 1.0 and +4.5 at 0.7 (the first 0.5 s, RMS of both channels), the same bits at 0.4 and 0.3;
  - 20" 13" 9" PRIMAL STACK (since 2026-12-12): each row strikes its part's entry at its own position with its fixed stick; a CHINA PITCH change while HATS and CHIME play leaves their output bit for bit the same, and CHINA struck after it plays at its new pitch; CHINA's parts at PITCH 0 a half octave above −6;
  - 9" 6" CHIME STACK and 10" 7" CHIME STACK (since 2026-12-13): their parts load, with every preset, their rows' entries in their parts (the first check above); the strike and PITCH checks run on PRIMAL STACK, whose paths the chime stacks share.
  - 10" SPLASH, 8" SPLASH and 6" SPLASH (since 2026-12-15): each delta resolves to its full bake in `presets/splash_<d>/base/` (the rule's arrays within a few units in the last place, every other value bit for bit) and carries its tuning block, notes and every entry's tunable values; the library resolves it from the crash's packed bake as `loadBake` does from the folder; BOW and EDGE play through the note map; a splash tunes on its own, and a re-tune of the crash leaves the splashes as they were; a re-bake of the crash is refused by its lock.
  - 18" CHINA LOW (since 2026-12-15): its delta resolves to its full bake in `presets/china_18_low/base/` (the rule's arrays within 64 units in the last place, every other value bit for bit; no sizzle chain block) and carries its tuning block, notes, geometry and every entry's tunable values; VELOCITY RANGE +9 dB on its EDGE and 0 on the others; the library resolves it from SWISH's packed bake as `loadBake` does from the folder; its five rows play through the note map; it tunes on its own, a re-tune of SWISH leaves it as it was and a re-bake of SWISH is refused by its lock; the china rule refuses a base it cannot derive from and rule data it does not know, each with its reason.
  - the categories (since 2026-12-17): the six names in order, every preset's category preset by preset, RIDE out of range;
  - the spec line's rows (since 2026-12-17): the three presets' rows exactly, none for every other preset or an index out of range;
  - the jingle ring (since 2026-12-20; section 1.8): rings on PRIMAL STACK's china and hats only (none on the hi-hats); on the stack, the ring switched on and off while silent, and its values moved to their ends while off, bit for bit as never on; on, the jingles play, finite, the same twice, a hard hit shakes the ring and none once switched off; the stack's china ring on alone leaves its hats as with both off; the session's `jingles_<id>` (on the stack `jingles_<id>_<part>`) only while on, restored;
  - the CHOKE (since 2026-12-21; `docs/PORT_MAP.md`, "CHOKE"): the presets with one; the 18" crash's EDGE with the CC at 0 bit for bit as without, and nothing changed before the CC; 0.8 s after the hand, CC 1 and CC 127 each at least 10 dB under the one before; back at 0 what is left rings on; the note map's own CC; 14" HI HATS unchanged by it; a chime stack's parts choke; the session's `chokeCc` only when changed, restored.
- **The unpack check.** `CymbalisUnpackCheck` runs on every run: every packed preset, and damaged copies of each, unpacked by the layer and by the JUCE unpack, must give the same tree bit for bit or the same error text.
- **The processor identity check.** `tools/cymbalis_identity/processor/run.sh` builds Cymbalis's processor at a REF (default `origin/main`) and at the working tree, as two programs with the same driver (`main.cpp`, `target.cmake`). Both run the same scripted sessions through `processBlock`. For each case they print a hash of every output sample's bits, of what the editor reads after each block, and of the session `getStateInformation` then saves (with each tuning file's save time masked). The two must print the same. Both run REF's presets only (`--presets`, REF's list): a preset the working tree adds is left out, its rows' cases and onset peaks, and since 2026-12-15 what the saved session holds for it (its stick choices, own notes, sizzle chain switch and Tuning elements), cut out of the saved bytes before the hash; the rest of the session is hashed byte for byte as saved, and with no preset added the whole session is.
  - **The cases:**
    - every preset and row, TIP and SHOULDER, velocities across the range, Velocity Sensitivity at 100, 50 and 0 %, the blend knobs moving, Volume and Pan;
    - 14" HI HATS with the pedal moving, FOOT, SPLASH, the pedal CC on another channel and a CC that is not the pedal's;
    - preset switches while ringing and during a fade;
    - the sizzle chain on, off and switched while ringing;
    - MIDI learn, a note shared by two rows, notes and other messages on other channels;
    - `prepareToPlay` again at the same rate and at another;
    - the session after the same actions;
    - REF's saved sessions loaded and played: a tuned preset, the chain on, NOVA's old stick keys, `smoke_flat_ride`, `konstan`, no Pan.
  - **With the TUNING page:** a value changed live, a ring-length rebuild, DOUBLETS from 0 to above and back, STICK SCATTER on, SPACED STEREO and FIXED PHASES off.
  - **The sets.** The reduced set runs 44.1 kHz at 37- and 4096-sample blocks and 96 kHz at 128 (117 cases with the TUNING page, 99 without, since 2026-12-15). The full set (`--full`) runs 44.1 and 96 kHz at blocks of 1, 37, 64, 128 and 4096.
  - **Options.** `--lean` builds both without the TUNING page (no tuning cases). `--work DIR` keeps the builds for a second run.
  - **In CI.** It runs on pull requests (`docs/BUILDS.md`).

## 9. Known quirks (unchanged, reported 2026-12-08)

Both were there before the move and are kept as they were. The task was no change to the sound.

- **A session load and the current cymbal's tuning.** After a session load, Cymbalis publishes every preset's tuning through the triple buffer one after the other, and only the last message (14" HI HATS) reaches the audio thread. A cymbal that is playing one of the other presets keeps its old tuning until a new cymbal is built for that preset (a switch away and back, or a ring-length or DOUBLETS rebuild).
- **A fade and a steady Volume.** When no cymbal plays a block while the cymbal switched away from fades, the shell clears the buffer first. JUCE's clear flag then makes `applyGain` skip that block, so the fade ignores a steady Volume.
