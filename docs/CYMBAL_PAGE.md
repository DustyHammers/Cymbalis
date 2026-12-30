# The cymbal page as shared components

`shared/cymbal_ui/` holds the cymbal page: the selected cymbal's wireframe with its hit display, the hi-hat's pedal, the rows column and the knob row. They are JUCE components, laid out in groups that a plugin places on a page of its own, and they read and change the cymbal through one interface, `CymbalPageModel`.

- **Who uses it.** Cymbalis's editor hosts it today. Modalis will host it on its CYMBAL tab (section 7).
- **The move.** It moved out of Cymbalis's editor and `plugin/ui/` unchanged (2026-12-09). The editor draws pixel for pixel as before, on every preset at every size, and behaves the same (section 8).
- **What it needs.** JUCE 7.0.12 (`juce_gui_basics`, `juce_opengl`, and `juce_audio_processors` for the knobs' parameters) and the cymbal instrument layer (`cymbalis_instrument`, `docs/INSTRUMENT.md`) for `SlotTable.h`, `HitEvent` and `Stick`. It has no fonts, images or binary data of its own.

Below, **the hosting plugin** is the plugin that places the page (the code's comments call it the owner).

## 1. The parts

| File | What it is |
|---|---|
| `CymbalPageModel.h` | The interface: the selected cymbal as the page sees it (section 2). |
| `CymbalPage.*` | The page: makes the groups on a model, keeps them up to date (`refresh`), shows and hides them (`setShown`), ends MIDI learn on a click elsewhere (`clicked`). |
| `CymbalView.*` | The cymbal area: the OpenGL wireframe and its still drawing (`docs/UI_SPEC.md` section 11), and each preset's cymbal, built once (section 3). |
| `HitDisplay.*` | `HitTracker`: the hits, read through the model, that move the cymbal and light their rows (UI_SPEC section 10). |
| `CymbalModel.*`, `CymbalShapes.h`, `CymbalHardware.*`, `ChainDrawing.*` | The wireframe's geometry, colour and motion; the shapes per preset; the bell hardware; the sizzle chain's beads (plain C++). |
| `HiHatPedal.*` | The hi-hat's pedal drawing. |
| `HiHatPedalModel.h` | The pedal's wireframe model (no JUCE): Modalis's remote pedal, its lines from the drawing's view. |
| `JinglePanel.*` | The JINGLES panel (since 2026-12-21): the jingle ring drawn flat and a slide switch per ring, on a preset with rings (`docs/UI_SPEC.md` section 3). |
| `RowsColumn.*` | The rows column: headers, rows, the PEDAL row (the hi-hats), the CHOKE row (every preset with a choke; `chokeBox()`), LEVEL (the Volume knob) and Pan, and the menus they open. |
| `KnobRow.*` | The knob row: BLEND POSITION 1 and 2 as one cross-section of the selected cymbal, each control shown with the preset (`KnobRow::showPreset`) (two knobs, and Velocity Sensitivity, until 2026-12-19). |
| `SizzlePanel.*` | The SIZZLE panel (since 2026-12-21): the sizzler and its chain drawn flat and a slide switch, on 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 22" RAVEN (`kSizzlePanelPresets`; `docs/UI_SPEC.md` section 3). |
| `PageWidgets.*` | The controls: `Knob`, `NoteBox`, `StickBox`, `PedalBox`, `SlideSwitch` (the panels' switch, since 2026-12-21), `NoteMenu`, `PopupPanel`; `PageGroup` and `KnobGroup`, which the groups are made of. |
| `PageLook.*` | The palette, the font sizes, `Fonts` (the typeface the hosting plugin gives) and the drawing helpers for labels, values and boxes. |
| `CMakeLists.txt` | `cymbalis_cymbal_ui`, an `INTERFACE` library: its sources compile inside each target that links it, with that target's JUCE modules and flags. |

## 2. The interface: `CymbalPageModel`

What the page reads and changes, and nothing else. The hosting plugin implements it.

| Part | Methods | What they are |
|---|---|---|
| The preset | `presetIndex`, `presetName`, `presetError` | Its index in `kPresets` (its shape, rows and labels come from there), its name, why it failed to load (empty when it loaded). |
| The rows | `slotNote`, `setSlotNote`, `startMidiLearn`, `cancelMidiLearn`, `midiLearnSlot`, `shownStick`, `stickSelectable`, `slotStick`, `setSlotStick` | Each row's MIDI note (−1: none), MIDI learn (−1: none learning), the stick its box shows, whether the box offers a choice, the choice. |
| The hi-hat | `pedalCc`, `setPedalCc`, `pedalOpenness` | The pedal's MIDI CC (1–127) and its smoothed openness, 0 closed to 1 open. |
| The CHOKE | `chokeCc`, `setChokeCc` | The CHOKE row's MIDI CC (1–127; since 2026-12-21). Defaults (CC 1, setting does nothing), so an owner without a choke builds as before. |
| The sizzle chain | `presetHasChain`, `chainOn`, `setChainOn`, `chainEnvelope` | Whether a preset has a chain, whether it is on, the SIZZLE panel's switch (since 2026-12-21; a default that does nothing), and its envelope (0 at rest, 1 a full hit's drive) for the beads. |
| The jingle ring | `presetHasJingles`, `jinglesOn (preset, ring)`, `setJinglesOn (preset, ring, on)`, `jingleShake` | Whether a preset carries jingle rings, whether each is on, the JINGLES panel's switches (since 2026-12-21), and each ring's pairs' shakes (0 at rest, about 1 on a full hit) for the jingles' motion (`docs/UI_SPEC.md` section 11, "Jingle ring"). Not pure: an owner without rings (Modalis, until it takes them) draws none. |
| Hits | `popHit`, `clearHits` | The oldest hit (false when none is left); drop them all. |
| The knobs | `knobParameter (KnobId)` | The five controls' `juce::RangedAudioParameter`: Velocity Sensitivity (the VELOCITY MAP window's slider since 2026-12-19), Volume, Pan, Blend Position 1 and 2. |
| WIDTH inside PAN | `hasPanWidth`, `panWidth`, `setPanWidth` | Since 2026-12-27: the cymbal's stereo image before Pan, 0 .. 2 (100 % the default), session state, not a parameter (`docs/UI_SPEC.md` section 9, "WIDTH"). Not pure: an owner that leaves `hasPanWidth` false has PAN as before, with no wedge and no drag inside it. The page reads `panWidth` to draw the wedge and at each refresh, and calls `setPanWidth` while it is dragged (message thread); the owner applies it to its output. |
| Popups | `showPopup`, `closePopup` | Open a popup (the note menu, the TIP / SHOULDER popup, the PEDAL grid, the CHOKE grid) in the hosting plugin's popup layer; close the open one (section 4). |
| The hi-hat's pedal values | `hasPedalValues`, `pedalValue`, `pedalValueBaked`, `setPedalValue` | Since 2026-12-30: the VELOCITY MAP window's FOOT and SPLASH tabs' sliders (FOOT RE-ARM, FOOT AT SHUT, SPLASH WINDOW, SPLASH REOPEN, SPLASH SOFTEN; `PedalValue`), the current preset's tuning values and their baked ones. Not pure: an owner that leaves `hasPedalValues` false shows the tabs' curves alone. Cymbalis's are its TUNING page's values (`CymbalisPageModel`). |
| The VELOCITY MAP | `velocityMap`, `setVelocityMap`, `standardSwell`, `rowStandardSwell` | The current preset's map and its bow rows' tuned swells (`rowStandardSwell (slot)`, BOW 1 or BOW2 4; it defaults to `standardSwell ()`, the BOW row's) (`docs/VELOCITY_MAP.md` section 8). Not pure: an owner without the map keeps a standard one. |

## 3. The groups

Each group is a component laid out in design units (the 1536 × 1024 reference page, UI_SPEC section 3) relative to its own top left corner. Each one's size is its `designWidth` × `designHeight`, and `frameOrigin()` is where it sits on the reference page, which is where Cymbalis places it.

| Group | Class (`CymbalPage` accessor) | Size | Cymbalis's place | What it holds |
|---|---|---|---|---|
| The cymbal area | `CymbalView` (`cymbal()`) | 780 × 710 | (400, 40) | The wireframe and its hit display. |
| The hi-hat's pedal | `HiHatPedal` (`pedal()`) | 324 × 125 (228 × 146 until 2026-12-25) | (59, 674) ((48, 594) until 2026-12-25) | The pedal drawing (the remote pedal, `HiHatPedalModel.h`, since 2026-12-25); shown only on a preset with a pedal. It draws in its own area, so an owner may place it anywhere: Cymbalis puts its ink's left edge on its left column (x 61) and the pedal at rest midway between VELOCITY MAP and the DHammers logo; Modalis's CYMBAL tab the same way in its own column (approved by the owner on 2026-12-25: ink left on x 36, at rest midway between VELOCITY MAP's bottom, 532, and the logo's ink top, 935: the component at 34,661, 324×125). |
| The SIZZLE panel | `SizzlePanel` (`sizzle()`) | 312 × 310 | (44, 584) | Since 2026-12-21: SIZZLE, the sizzler from above with one strand of beads, and a slide switch that calls `setChainOn`; shown only on the presets in `kSizzlePanelPresets` that have a chain (add it with `addChildComponent`). The JINGLES panel's place: no preset has both. |
| The JINGLES panel | `JinglePanel` (`jingles()`) | 312 × 310 | (44, 584) | Since 2026-12-21: JINGLES, the ring drawn flat, and per ring its piece's name and a slide switch that calls `setJinglesOn`; shown only on a preset with jingle rings (add it with `addChildComponent`). An owner that leaves it off its page, or whose model has no rings, shows none. |
| The rows column | `RowsColumn` (`rows()`) | 344 × 896 | (1192, 88) | STICK ARTICULATION and MIDI NOTE headers, row labels, stick and note boxes, the PEDAL or CHOKE row, and below them LEVEL (the Volume knob; its host parameter keeps its name) and Pan, their headers, LEVEL's − and + marks and Pan's L and R, on every preset (since 2026-12-17; until then the Blend Position knobs were here). |
| The knob row | `KnobRow` (`knobs()`) | 840 × 224 | (344, 760) | On a stack without Blend Position controls (since 2026-12-21), the stack's pieces in section, nothing to drag. Since 2026-12-19 the blend cross-section: the selected cymbal's section from its wireframe profile (or its own cross-section profile, `CymbalShape::sectionProfile`: 20" MEDIUM NOVA RIDE since 2026-12-24), BLEND POSITION 1's travel on its left half and BLEND POSITION 2's on its right, each a slider (`KnobRow::blend (i)`) with its header, ticks and end words (`docs/UI_SPEC.md` section 3). Until then the two Blend Position knobs (with Velocity Sensitivity at their left from 2026-12-17; Volume and Pan before), their headers and end labels. Each Blend Position knob shows on its own, with its header and end labels, and a hidden one leaves its place empty: Blend Position 1 where the preset's blend knobs move its bell rows (`PresetInfo::blendKnobs`), Blend Position 2 where it swells the bow rows or mixes the hi-hat's (`blend2Shown` in `shared/cymbal/SlotTable.h`: EDGE SWELL on the rides, the crashes, 22" SWISH, 18" CHINA LOW and the splashes; since 2026-12-19 the TIP-to-EDGE mix on 14" HI HATS, which shows both; not the stacks or the chimes). Both followed `blendKnobs` until the swell (2026-12-17). |

- **Drawing.** A group draws in reference-page units, through its frame origin (`PageGroup`). Its drawing code is the same as when it was part of Cymbalis's editor; placed at its frame origin, it draws exactly as it did there.
- **Placing.** The hosting plugin may put a group anywhere: `setBounds (x, y, designWidth, designHeight)` in its own page's design units. It scales its whole page with a transform, as Cymbalis does.
- **Visibility.** The page sets each group's visibility: after a preset change while it shows (`refresh`) and on `setShown`. There too it shows the preset's rows and Blend Position knobs (`RowsColumn::showPreset`, `KnobRow::showPreset`). The pedal starts hidden (add it with `addChildComponent`).
- **Mouse.** The groups take no clicks themselves; their controls do.
- **The cymbal area is drawn by OpenGL, on top of the other components.** Nothing may overlap it: no other group, and no popup.
- **Each preset's cymbal is built once** (2026-12-10). Its geometry, the pieces under it (the hi-hat's bottom cymbal; since 2026-12-12 20" 13" 9" PRIMAL STACK's hats and china under its bell, and since 2026-12-13 each chime stack's larger chime under its smaller, `CymbalShape::lower`) and the hardware on its bell take 6 to about 165 ms to build on the message thread (measured on Linux; 20" 13" 9" PRIMAL STACK's four pieces the longest, 14" HI HATS about 100 ms; the chime stacks about 100 ms each on 2026-12-13, when PRIMAL STACK took 255 ms on the same, busier machine; the splashes about 65–90 ms each on 2026-12-15; 18" CHINA LOW about 10 ms, the same day; 18" THIN DARK CRASH about 45 ms on 2026-12-16). `CymbalView` builds them the first time a preset shows and keeps them: shown again, the preset builds nothing. Only a page that shows builds (section 4, "Pages").
  - **Where they are kept.** In the view, one entry per preset (`CymbalView::built`), as `std::shared_ptr<const ...>`: not static or global, so each page has its own and frees it with the page. The render thread may hold the shown preset's too; nothing changes them once built.
  - **Memory.** What one preset's entry holds (measured on Linux, 2026-12-10; 20" 13" 9" PRIMAL STACK 2026-12-12, the chime stacks 2026-12-13 and the splashes and 18" CHINA LOW 2026-12-15, the others measured again then and unchanged; 18" THIN DARK CRASH 2026-12-16: the bytes allocated for its geometry, the pieces under it and its hardware). A page holds the presets it has shown since it was made, 61.6 MB with all seventeen (58.4 MB with the sixteen before 18" THIN DARK CRASH, 57.8 MB with the fifteen before 18" CHINA LOW, 49.9 MB with the twelve before the splashes, 39.6 MB with the ten before the chime stacks, 29.3 MB without PRIMAL STACK); until 2026-12-10 the view held only the shown preset's.

    | Preset | MB |
    |---|---|
    | 20" MEDIUM NOVA RIDE | 1.44 |
    | 20" THIN FLAT RIDE | 4.14 |
    | 20" PAPER-THIN RIDE | 1.33 |
    | 22" SWISH | 3.75 |
    | 22" RAVEN MEDIUM-THIN RIDE | 2.13 |
    | 24" EXTRA PAPER-THIN RIDE | 3.74 |
    | 16" THIN CRASH | 2.72 |
    | 18" MEDIUM-THIN CRASH | 3.79 |
    | 14" HI HATS (both cymbals) | 6.23 |
    | 20" 13" 9" PRIMAL STACK (four pieces) | 10.34 |
    | 9" 6" CHIME STACK (two chimes) | 5.13 |
    | 10" 7" CHIME STACK (two chimes) | 5.13 |
    | 10" SPLASH | 2.65 |
    | 8" SPLASH | 2.65 |
    | 6" SPLASH | 2.65 |
    | 18" CHINA LOW | 0.60 |
    | 18" THIN DARK CRASH | 3.19 |

  - **What is not kept.** The sizzle chain's beads and its sizzler are built when the chain first switches on for the shown preset, as before. The OpenGL upload is unchanged: the render thread uploads a preset's geometry each time it becomes the shown one.

## 4. What the hosting plugin provides

- **The model** (section 2), alive as long as the page.
- **The fonts.** A `Fonts` (`PageLook.h`) with the typeface made from the font file's data: `setTypeface (typeface, data, size)` also measures the typeface's em size per unit of JUCE font height. Cymbalis gives Calibri Light, or Carlito Regular standing in, from its binary data (`plugin/ui/UiAssets.*`, whose `Assets` is a `Fonts`).
- **The cymbal area's backdrop.** An image at the area's design size (780 × 710) that the still drawing and the preset error text are drawn over. Cymbalis gives its background artwork cut to the area.
- **The popup layer.** `showPopup (popup, from, bounds, onClose)` puts the popup in a layer over the hosting plugin's page.
  - `bounds` is in the coordinates of `from`.
  - The layer closes the popup on a click outside it, and then calls `onClose`. `closePopup` closes it too.
  - The popup's own items call `closePopup` from inside their mouse callbacks, so the layer must delete the popup later, not at once (Cymbalis defers it with `MessageManager::callAsync`).
  - A popup stays inside the page and off the cymbal area (section 3).
- **The timer.** `refresh()` about 30 times a second. It brings the page up to date: the preset, the notes, the sticks, the pedal's CC and opening, the sizzle chain and the MIDI learn pulse, and it reads the hits while none is moving. While hits move, the hit display's own 30 Hz timer reads them. While the page is hidden it only takes the hits and drops them.
- **Clicks.** A mouse listener on the hosting plugin's page calls `clicked (e.eventComponent)` while no popup is open. A click anywhere but the learning row's note box ends MIDI learn.
- **Pages.** `setShown (false)` when the hosting plugin shows another page (Cymbalis's TUNING page): the groups hide, the cymbal stops and the hits are taken and dropped. Then `setShown (true)` and `refresh()` when it shows again.
  - **A hidden page builds nothing** (2026-12-10). A preset or load error that changes while the page is hidden is only left for later: no cymbal is built, and nothing reads the view's geometry (the hits are dropped). `setShown (true)` shows the preset and its error as they are then (the cymbal, the hits on it, the preset's rows, knobs and pedal), building the cymbal only if that preset has not shown before; the `refresh()` after it brings the rest up to date. The page then looks as if it had shown throughout, at rest as after any return to it.
  - **A page that is never shown builds no cymbal.** A page starts shown, so a hosting plugin that opens on another page calls `setShown (false)` before its first `refresh()`. Cymbalis's editor does when it opens on the TUNING page.
- **The knobs' parameters.** Any `juce::RangedAudioParameter`. The knobs attach to them as `SliderParameterAttachment`s with no undo manager, as Cymbalis's knobs always did; a double-click returns a knob to its parameter's default. A drag sends the parameter's change gestures, and JUCE asserts in a debug build when the parameter belongs to no processor (`AudioProcessorParameter::beginChangeGesture`).
- **OpenGL.** The cymbal area attaches its own OpenGL context once it is on screen. If no context has started 3 s later, it draws the cymbal still, with JUCE's drawing. A tool drawing off screen calls `CymbalView::setOpenGLAllowed (false)` first.

## 5. Threads

- **The message thread only.** The page calls the model, and the hosting plugin calls the page, on the message thread.
- **Hits.** They come from the audio thread. The hosting plugin queues them (the instrument's `HitFifo`, a single-producer, single-consumer queue), and the page reads them on the message thread through `popHit`.
- **Values the audio thread writes.** `pedalOpenness` and `chainEnvelope` are read on the message thread. The instrument publishes them as atomics (`CymbalInstrument::pedalOpenness`, `chainEnvelope`).
- **The cymbal area's render thread.** `CymbalView` hands the hits, the opening and the chain to its OpenGL render thread under its own locks; nothing outside it touches that thread.

## 6. Cymbalis as the hosting plugin

- **The model.** `CymbalisPageModel` (`plugin/CymbalisPageModel.*`) forwards each call to the processor, which keeps all its public methods. Its popups open in the editor's popup layer.
- **The places.** The editor adds the four groups at their frame origins (it asserts the places), so nothing moves on screen.
- **What stays the editor's.** The window, its 3:2 scaling and resizing, the background image, the left column (the CYMBAL preset box, the CYMBAL and TUNING tabs, the logo), the MIDI CHANNEL box, the TUNING page, the 30 Hz timer and the popup layer.
- **The look.** The editor's own boxes and their menus use the page's look and `PopupPanel` too.

## 7. How Modalis is expected to host it

- **Building.** Add `shared/cymbal_ui` after `shared/cymbal` (from the Cymbalis submodule) and link `cymbalis_cymbal_ui` into the plugin target.
- **The model.** Implement `CymbalPageModel` over the cymbal its CYMBAL tab shows: that kit instrument's preset, rows and sticks, its pedal and chain, its hit FIFO (`popHit`, `clearHits`), and five parameters of Modalis's own, host parameters or not (its plan, section 5).
- **The rest.** Give the fonts (from its own binary data), the cymbal area's backdrop and a popup layer. Place the groups after its own mockups. Call `refresh` on its timer, `setShown` when its tabs change, and `clicked` from its mouse listener.
- **20" 13" 9" PRIMAL STACK's drawing** (2026-12-12; `docs/UI_SPEC.md` section 11) arrives with its sound at the same pin move of the submodule: four pieces at their true sizes, the bell 9" across, each row striking its own piece. It needs nothing new from the model (its hits are `HitEvent`s as before). A kit page that draws its cymbals smaller than Cymbalis does should check that the stack still reads: the bell is drawn at 0.375 of the common radius (129 design units), and the hats and china largely hide one another. Building it takes about 160 ms on the message thread the first time it shows (Linux), and it keeps 10.3 MB (section 3).
- **9" 6" CHIME STACK's and 10" 7" CHIME STACK's drawings** (2026-12-13; `docs/UI_SPEC.md` section 11) arrive with their sound at the same pin move: two chimes each, at their true sizes, through the same stack drawing (`CymbalShape::lower`, `stackRows`), each row striking its own chime. Nothing new from the model. The 6" chime is drawn at 0.25 of the common radius (86 design units), the smallest piece of any preset; a kit page that draws its cymbals smaller should check that it still reads. Each keeps 5.13 MB and builds in about 100 ms the first time it shows (section 3).
- **10" SPLASH's, 8" SPLASH's and 6" SPLASH's drawings** (2026-12-15; `docs/UI_SPEC.md` section 11) arrive with their sound at the same pin move: one cymbal each, at its true size, from one shape at three sizes (`splashShape` in `CymbalShapes.h`, which a KIT page renderer needs too), each row landing as on any one-cymbal preset. Nothing new from the model. The 6" is drawn at 0.25 of the common radius (86 design units), as the 6" chime; a hit's flash keeps its size in design units, so on it a full-velocity EDGE flash covers about half its radius. Each keeps 2.65 MB and builds in about 65–90 ms the first time it shows (section 3). The preset list's 32-unit rows are Cymbalis's own editor code, not the page's.
- **18" CHINA LOW's drawing** (2026-12-15; `docs/UI_SPEC.md` section 11) arrives with its sound at the same pin move: one cymbal at its true size (`kChina18LowShape` in `CymbalShapes.h`, which a KIT page renderer needs too), lathed, with no edge lines, each row landing as on any one-cymbal preset. Nothing new from the model. It keeps 0.60 MB, the least of any preset, and builds in about 10 ms the first time it shows (section 3).
- **18" THIN DARK CRASH's drawing** (2026-12-16; `docs/UI_SPEC.md` section 11) arrives with its sound at the same pin move: one cymbal at its true size (`kThinDarkCrash18Shape` in `CymbalShapes.h`, which a KIT page renderer needs too), each row landing as on any one-cymbal preset. It brings two additions to the dent model (`CymbalShapes.h`, `CymbalModel.cpp`): `DentZone::dark`, dark dents, and `Dents::zonesWithSpiral`, zones placed as well as a spiral. Both are off by default, so every other cymbal draws exactly as before, a KIT page's included. Nothing new in the page's interface. It keeps 3.19 MB and builds in about 45 ms the first time it shows (section 3).
- **Later, with mockups.** The CYMBAL tab's sizzle-chain button and hit-variation knob(s), and how the tab chooses a kit cymbal and its preset.

## 8. Checks

- **Pixel for pixel, locally.** `CymbalisSnapshot` at `main` and on the branch that moved the page: every preset at 1536 × 1024 and 960 × 640, with each popup open, a knob dragged, a row lit by a hit and a box learning. Every pixel was equal. No images are kept anywhere.
  - Again for the hidden page and the cache (2026-12-10), at 1536 × 1024, 1104 × 736, 1000 × 666 and 960 × 640: also the TUNING page, a preset changed while the TUNING page shows and then the CYMBAL page shown again, and an editor opened on the TUNING page. Every pixel was equal.
- **Independent of Cymbalis's shell (CI, every build).** A step fails if anything under `shared/cymbal_ui/` includes or names Cymbalis's processor, editor, page model, assets or binary data.
- **With another owner (CI, every build).** `CymbalPageTest` (`tools/cymbal_page_test/main.cpp`) builds the groups against a fake model with fixed values, places them in a layout of its own and draws them off screen, on every preset. It checks:
  - every group draws (the knob row where the preset has a Blend Position knob, since 2026-12-19), and the pedal and each Blend Position knob show or hide with the preset (Blend Position 1 with `blendKnobs`, Blend Position 2 with `swellKnob`, checked one by one since 2026-12-17; in the knob row since the knob swap, the same day), and LEVEL and Pan show on every preset;
  - each group holds its controls: the knob row's blend 0 and 1 are Blend Position 1 and 2 (the cross-section's controls since 2026-12-19; knobs, with Velocity Sensitivity first, from 2026-12-17), the rows column's knobs 0 and 1 Volume, its header LEVEL, and Pan (since 2026-12-17);
  - `VelocityMapWindow` has the VELOCITY SENSITIVITY slider, which follows its parameter and moves it (since 2026-12-19);
  - WIDTH inside PAN (since 2026-12-27): PAN carries it and LEVEL doesn't, the wedge is drawn from `panWidth`, a drag inside the rings sets it (and not Pan) and stops at 0 %, PAN's header reads WIDTH while it is dragged, a double-click inside resets it to 100 %, and a drag outside leaves it;
  - the model's values reach the drawing: a note, a stick, the pedal's CC and opening, the sizzle chain, each knob's parameter;
  - a hit is read through `popHit`, handed to the cymbal and lights its row;
  - each menu opens in the layer, inside the page, and draws;
  - a click elsewhere ends MIDI learn;
  - a hidden page drops its hits;
  - a hidden page's preset changes build no cymbal (`CymbalView::presetsBuilt` counts the builds), and shown again it shows the last preset, and its load error, as a page shown throughout does: the same groups shown, each drawn pixel for pixel the same;
  - each preset's cymbal is built once: every preset shown a second time builds nothing.

  Since 2026-12-12 its presets include 20" 13" 9" PRIMAL STACK, which draws its four pieces (`docs/UI_SPEC.md` section 11), and since 2026-12-13 the two chime stacks, two chimes each, and since 2026-12-15 the three splashes and 18" CHINA LOW, and since 2026-12-16 18" THIN DARK CRASH.
- **The knob swap, pixel for pixel, locally** (2026-12-17). `CymbalisSnapshot` at `707d407` and with the swap: all seventeen presets, and the default shots at 1536 × 1024 and 960 × 640. Every pixel outside the knob row's frame and the rows column at y 500 and below is equal, and so is Velocity Sensitivity's part of the knob row. The pages equal the approved mockups that read LEVEL (20" MEDIUM NOVA RIDE, 14" HI HATS) pixel for pixel; the other approved mockups still read VOLUME, and differ only in that header. No images are kept anywhere.
- **18" THIN DARK CRASH, pixel for pixel, locally** (2026-12-16). `CymbalisSnapshot` at `4011875` and with the new preset: every shot of the other presets byte for byte the same; the new preset's page equals the approved page mockup pixel for pixel; the open preset list shows seventeen rows of 32 units, the new preset last, ending at y 997. `tools/cymbalis_identity/wire.sh --ref 4011875` (in memory): every existing shape bit for bit. No images are kept anywhere.
- **18" CHINA LOW, pixel for pixel, locally** (2026-12-15). `CymbalisSnapshot` at `af3159c` and with the china: every shot of the other presets the same in decoded pixels; the china's page equals the approved page mockup pixel for pixel; the open preset list shows sixteen rows of 32 units, the china last. `tools/cymbalis_identity/wire.sh --ref af3159c` (in memory): every existing shape bit for bit. No images are kept anywhere.
- **The splashes, pixel for pixel, locally** (2026-12-15). `CymbalisSnapshot` at `703c7a5` and with the splashes: every shot of the other presets the same in decoded pixels; the splashes' pages equal the approved mockup pages pixel for pixel, and the open preset list, fifteen rows of 32 units, the approved list mockup. `tools/cymbalis_identity/wire.sh --ref 703c7a5` (in memory): every existing shape bit for bit. No images are kept anywhere.
- **The chime stacks, pixel for pixel, locally** (2026-12-13). `CymbalisSnapshot` at `1fbf620` and with the chime stacks: every other preset (PRIMAL STACK included) equal at both default sizes, before and after the drawing; the chime stacks' shots differ from the commit before the drawing only in the cymbal area. `tools/cymbalis_identity/wire.sh --ref 1fbf620` (in memory): every existing shape bit for bit. No images are kept anywhere.
- **PRIMAL STACK's drawing, pixel for pixel, locally** (2026-12-12). `CymbalisSnapshot` at the branch head before the drawing and with it: every preset but 20" 13" 9" PRIMAL STACK equal at both default sizes. In memory, against the same head: every other preset's still drawing at 1, 1.5 and 2 times, and the hi-hat's at five openings, equal; their hit model (hits and frames) bit for bit. No images are kept anywhere.

  Nothing of Cymbalis's shell is compiled into it (no processor, editor, `plugin/` include path or binary data).
- **Behaviour.** The mouse test, the UI test in every mode and the hit display timing (`docs/BUILDS.md`, "What CI runs") pass unchanged.

## 9. The VELOCITY MAP's window

`VelocityMapWindow` (with its button, `MapButton`) is a component of its own, not one of the four groups: the owner places it over the cymbal area, opens it with the button, hides the cymbal with `CymbalPage::setCymbalCovered (true)` while it is open, and passes it each hit (`showHit`; Cymbalis's model forwards each hit `popHit` hands out). Its look and handling: `docs/UI_SPEC.md` section 12. Since 2026-12-19 it holds the VELOCITY SENSITIVITY slider, bound to `knobParameter (KnobId::velocitySensitivity)`: an owner that places the window gives its users Velocity Sensitivity there, and the knob row no longer has it.

