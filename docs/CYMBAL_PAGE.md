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
| `CymbalView.*` | The cymbal area: the OpenGL wireframe and its still drawing (`docs/UI_SPEC.md` section 11). |
| `HitDisplay.*` | `HitTracker`: the hits, read through the model, that move the cymbal and light their rows (UI_SPEC section 10). |
| `CymbalModel.*`, `CymbalShapes.h`, `CymbalHardware.*`, `ChainDrawing.*` | The wireframe's geometry, colour and motion; the shapes per preset; the bell hardware; the sizzle chain's beads (plain C++). |
| `HiHatPedal.*` | The hi-hat's pedal drawing. |
| `RowsColumn.*` | The rows column: headers, rows, the PEDAL row, the two Blend Position knobs, and the menus they open. |
| `KnobRow.*` | The knob row: Velocity Sensitivity, Volume and Pan. |
| `PageWidgets.*` | The controls: `Knob`, `NoteBox`, `StickBox`, `PedalBox`, `NoteMenu`, `PopupPanel`; `PageGroup` and `KnobGroup`, which the groups are made of. |
| `PageLook.*` | The palette, the font sizes, `Fonts` (the typeface the hosting plugin gives) and the drawing helpers for labels, values and boxes. |
| `CMakeLists.txt` | `cymbalis_cymbal_ui`, an `INTERFACE` library: its sources compile inside each target that links it, with that target's JUCE modules and flags. |

## 2. The interface: `CymbalPageModel`

What the page reads and changes, and nothing else. The hosting plugin implements it.

| Part | Methods | What they are |
|---|---|---|
| The preset | `presetIndex`, `presetName`, `presetError` | Its index in `kPresets` (its shape, rows and labels come from there), its name, why it failed to load (empty when it loaded). |
| The rows | `slotNote`, `setSlotNote`, `startMidiLearn`, `cancelMidiLearn`, `midiLearnSlot`, `shownStick`, `stickSelectable`, `slotStick`, `setSlotStick` | Each row's MIDI note (−1: none), MIDI learn (−1: none learning), the stick its box shows, whether the box offers a choice, the choice. |
| The hi-hat | `pedalCc`, `setPedalCc`, `pedalOpenness` | The pedal's MIDI CC (1–127) and its smoothed openness, 0 closed to 1 open. |
| The sizzle chain | `presetHasChain`, `chainOn`, `chainEnvelope` | Whether a preset has a chain, whether it is on, and its envelope (0 at rest, 1 a full hit's drive) for the beads. |
| Hits | `popHit`, `clearHits` | The oldest hit (false when none is left); drop them all. |
| The knobs | `knobParameter (KnobId)` | The five knobs' `juce::RangedAudioParameter`: Velocity Sensitivity, Volume, Pan, Blend Position 1 and 2. |
| Popups | `showPopup`, `closePopup` | Open a popup (the note menu, the TIP / SHOULDER popup, the PEDAL grid) in the hosting plugin's popup layer; close the open one (section 4). |

## 3. The groups

Each group is a component laid out in design units (the 1536 × 1024 reference page, UI_SPEC section 3) relative to its own top left corner. Each one's size is its `designWidth` × `designHeight`, and `frameOrigin()` is where it sits on the reference page, which is where Cymbalis places it.

| Group | Class (`CymbalPage` accessor) | Size | Cymbalis's place | What it holds |
|---|---|---|---|---|
| The cymbal area | `CymbalView` (`cymbal()`) | 780 × 710 | (400, 40) | The wireframe and its hit display. |
| The hi-hat's pedal | `HiHatPedal` (`pedal()`) | 228 × 146 | (48, 594) | The pedal drawing; shown only on a preset with a pedal. |
| The rows column | `RowsColumn` (`rows()`) | 344 × 896 | (1192, 88) | STICK ARTICULATION and MIDI NOTE headers, row labels, stick and note boxes, the PEDAL row, the Blend Position knobs with their labels and end labels (hidden on a preset without them). |
| The knob row | `KnobRow` (`knobs()`) | 840 × 224 | (344, 760) | Velocity Sensitivity, Volume and Pan, their headers, the − and + marks, L and R. |

- **Drawing.** A group draws in reference-page units, through its frame origin (`PageGroup`). Its drawing code is the same as when it was part of Cymbalis's editor; placed at its frame origin, it draws exactly as it did there.
- **Placing.** The hosting plugin may put a group anywhere: `setBounds (x, y, designWidth, designHeight)` in its own page's design units. It scales its whole page with a transform, as Cymbalis does.
- **Visibility.** The page sets each group's visibility: after a preset change (`refresh`) and on `setShown`. The pedal starts hidden (add it with `addChildComponent`).
- **Mouse.** The groups take no clicks themselves; their controls do.
- **The cymbal area is drawn by OpenGL, on top of the other components.** Nothing may overlap it: no other group, and no popup.

## 4. What the hosting plugin provides

- **The model** (section 2), alive as long as the page.
- **The fonts.** A `Fonts` (`PageLook.h`) with the typeface made from the font file's data: `setTypeface (typeface, data, size)` also measures the typeface's em size per unit of JUCE font height. Cymbalis gives Calibri Light, or Carlito Regular standing in, from its binary data (`plugin/ui/UiAssets.*`, whose `Assets` is a `Fonts`).
- **The cymbal area's backdrop.** An image at the area's design size (780 × 710) that the still drawing and the preset error text are drawn over. Cymbalis gives its background artwork cut to the area.
- **The popup layer.** `showPopup (popup, from, bounds, onClose)` puts the popup in a layer over the hosting plugin's page.
  - `bounds` is in the coordinates of `from`.
  - The layer closes the popup on a click outside it, and then calls `onClose`. `closePopup` closes it too.
  - The popup's own items call `closePopup` from inside their mouse callbacks, so the layer must delete the popup later, not at once (Cymbalis defers it with `MessageManager::callAsync`).
  - A popup stays inside the page and off the cymbal area (section 3).
- **The timer.** `refresh()` about 30 times a second. It brings the page up to date: the preset, the notes, the sticks, the pedal's CC and opening, the sizzle chain and the MIDI learn pulse, and it reads the hits while none is moving. While hits move, the hit display's own 30 Hz timer reads them.
- **Clicks.** A mouse listener on the hosting plugin's page calls `clicked (e.eventComponent)` while no popup is open. A click anywhere but the learning row's note box ends MIDI learn.
- **Pages.** `setShown (false)` when the hosting plugin shows another page (Cymbalis's TUNING page): the groups hide, the cymbal stops and the hits are taken and dropped. Then `setShown (true)` and `refresh()` when it shows again.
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
- **Later, with mockups.** The CYMBAL tab's sizzle-chain button and hit-variation knob(s), and how the tab chooses a kit cymbal and its preset.

## 8. Checks

- **Pixel for pixel, locally.** `CymbalisSnapshot` at `main` and on the branch that moved the page: every preset at 1536 × 1024 and 960 × 640, with each popup open, a knob dragged, a row lit by a hit and a box learning. Every pixel was equal. No images are kept anywhere.
- **Independent of Cymbalis's shell (CI, every build).** A step fails if anything under `shared/cymbal_ui/` includes or names Cymbalis's processor, editor, page model, assets or binary data.
- **With another owner (CI, every build).** `CymbalPageTest` (`tools/cymbal_page_test/main.cpp`) builds the groups against a fake model with fixed values, places them in a layout of its own and draws them off screen, on every preset. It checks:
  - every group draws, and the pedal and Blend Position knobs show or hide with the preset;
  - the model's values reach the drawing: a note, a stick, the pedal's CC and opening, the sizzle chain, each knob's parameter;
  - a hit is read through `popHit`, handed to the cymbal and lights its row;
  - each menu opens in the layer, inside the page, and draws;
  - a click elsewhere ends MIDI learn;
  - a hidden page drops its hits.

  Nothing of Cymbalis's shell is compiled into it (no processor, editor, `plugin/` include path or binary data).
- **Behaviour.** The mouse test, the UI test in every mode and the hit display timing (`docs/BUILDS.md`, "What CI runs") pass unchanged.
