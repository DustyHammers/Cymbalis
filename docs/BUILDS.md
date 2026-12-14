# Builds and installation

Cymbalis is proprietary: see `LICENSE` at the repo root, which also lists the third-party components and where their licences are (Kris, 2026-11-24).

## Builds

Every push to `main` and every pull request runs **Actions → Build macOS (VST3 + AU)**. Since 2026-11-26 the long tests in it run only on request or on a release tag ("What CI runs" below). It builds one plugin, **Cymbalis**, with everything: the editor, with its CYMBAL and TUNING pages (the TUNING tab shows the tuning panel, `docs/TUNING.md`). It produces:

- Universal binaries (Apple Silicon + Intel), minimum macOS 11: the build fails if either slice of the VST3 or the AU has another minimum (`LC_BUILD_VERSION` minos)
- JUCE 7.0.12, built on GitHub's `macos-15` runner with Xcode 16.4 (macOS 15.5 SDK), pinned (see "The runner and Xcode" below)
- No "Made with JUCE" splash screen: the plugin is built with `JUCE_DISPLAY_SPLASH_SCREEN=0` (`target_compile_definitions` of the plugin target in `CMakeLists.txt`, public, so it reaches the JUCE modules compiled into it, as `JUCE_WEB_BROWSER=0` does). JUCE 7 allows this only under a licence that permits it; Kris has confirmed his does (2026-11-23). Nothing else about JUCE changes: the version stays 7.0.12, and nothing reports app usage (JUCE 7.0.12 has no `JUCE_REPORT_APP_USAGE` setting; the build never set one). The splash hides itself from accessibility, so the mouse test cannot see it; instead the build fails unless every compile of the plugin's `juce_gui_basics` (the splash) and `juce_audio_processors` (the editor that puts it up) carries the flag
- The Intel slice capped at SSE4.1, and the build fails if any AVX instructions appear
- Validation with pluginval (VST3) and auval (AU, native and under Rosetta; the step installs Rosetta if the runner lacks it)
- An editor mouse test in an AU and a VST3 host (`tools/cymbalis_uitest`; on request only, "What CI runs" below): a new instance's editor must open at its opening size (1104×736, smaller on a small display such as the runner's, `docs/UI_SPEC.md` section 2); real mouse events change the MIDI channel, notes, a stick, the preset and a stick of that preset, checked in the plugin's saved state, and the scroll wheel over the knobs and boxes must change nothing; on 14" HI HATS, its Blend Position knobs must be hidden (and shown again on 16" THIN CRASH), MIDI notes 42 and 46 and the pedal CC played into the plugin through the host must sound (an open hit ringing on, a FOOT when the pedal closes), the hats and the pedal drawing must follow the pedal CC (their accessibility descriptions give their opening), also with MIDI CHANNEL 16 and the CC sent on channel 1, as a keyboard's mod wheel (the pedal CC is read on every channel), where a sweep from closed to open and back must play one FOOT, on the close; a BOW hit with the pedal closed and one with it open must swing the top cymbal at 15 % and all of its wobble, the bottom cymbal not at all (the hats' last frame, through their accessibility description), a pedal CC picked in the PEDAL box (below BOW2 since 2026-11-29) must be saved, and restored with the state, its five rows (2026-11-29) must take their stick choices and notes and BELL's note must sound, MIDI learn on BELL2 and BOW2 must set their notes and both must sound, a session saved before the five rows must reopen with BOW on TIP and the new rows at their defaults, and its TUNING page must show the values that act on it and hide the others (its own values moved with the mouse, the foot splash's SPLASH WINDOW and SPLASH REOPEN among them, and NOVA SHOULDER PROFILE on its bell_shoulder and bow_shoulder, must be saved in a tuning file and loaded back); DOUBLETS must show once per articulation on 24" EXTRA PAPER-THIN RIDE, 20" PAPER-THIN RIDE and 20" THIN FLAT RIDE and nowhere on 18" MEDIUM-THIN CRASH, 20" MEDIUM NOVA RIDE or 14" HI HATS, a value set on 20" THIN FLAT RIDE's first articulation must reach the saved state on that articulation only and be saved in a tuning file and loaded back, and that file without DOUBLETS (a file from before it) must load with every DOUBLETS at 0 % and leave no `doublets_pct` in the saved state but a 0 on the bow, whose bake has it at 100 % (since 2026-12-05); on 20" THIN FLAT RIDE's CYMBAL page (since 2026-12-05) its six rows must sit 64 apart (`docs/UI_SPEC.md` section 3), RIM's note box must show 65 on a new instance (67 until 2026-12-07) and go to NONE and back with RESET DEFAULT, a click on RIM's stick box (SHOULDER, fixed, since 2026-12-07; a dash until then) must open nothing and save no stick, CENTER2's stick box in its six-row place must take TIP and SHOULDER, and note 65 through the host must sound (the rim strike); its TUNING page must name RIM in the whole-cymbal labels that act on it ("Bow brightness vs velocity (tau_ref): BOW, CENTER, BOW_SHOULDER, CENTER_SHOULDER, RIM"); dragging, double-clicking and automating each of the five knobs must move its parameter and the value the knob shows (its accessibility value), which its position arc is drawn from (`docs/UI_SPEC.md` section 6); then a real click on the TUNING tab must show the TUNING page (its panel in the page area, the knobs hidden, the page saved in the session), the wheel over the panel's sliders and numeric boxes must change nothing, 20" THIN FLAT RIDE chosen in the CYMBAL box on that page must show in the panel, a session saved on the page must reopen on it (VST3), the editor resized from the host must keep the panel's text size and fit it to the page area (VST3: in the AU host such a resize does not reach the plugin's editor), and a click on the CYMBAL tab must show the CYMBAL page again (on 16" THIN CRASH and on 14" HI HATS); last, on the CYMBAL page, the editor's resizer dragged far in and far out must stop at 960×640 and 1536×1024, keeping 3:2 in between, and a session saved at another size must reopen at it (VST3; JUCE's AU wrapper hands back the old editor on a quick reopen). Until 2026-11-24 the panel was a Tuning window that opened below the editor's top right and, on a screen as narrow as the `macos-15` runner's, covered the editor's CYMBAL box; JUCE ignores a click where another window is in front, as it would a user's, so the test moved the window aside before each such click (it still moves any window of its own that covers a click). The log gives the editor's and the screen's size
- A hit display timing (`CymbalisUiTest hits`; on request only): processBlock at 44.1 kHz, with 256- and 128-sample blocks and the audio thread at normal priority and real-time, with the editor closed, open and idle, open with 16 hits moving the wireframe cymbal, and open with the same hits on the TUNING page (the cymbal hidden: it must draw no frame and take no hit), each case three times, then the three cases once more with 20" PAPER-THIN RIDE selected, and once each with 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH (the heaviest cymbals to draw: their dented meshes, with the size of each cymbal and how long it took to build) and 14" HI HATS (its two dented cymbals and its clutch and rod, with its notes 42 and 46 and its pedal CC sweeping from closed to open and back); with the CPU used besides, the message thread's CPU, the editor's paint calls and the cymbal's OpenGL frames, and once a check that nothing is drawn after every hit is older than 6 s; printed to the log and the job summary. The runner's Mac has no GPU: it draws OpenGL with the Apple Software Renderer (the step prints the renderer), so its OpenGL frame times are a CPU's, not a GPU's
- Ad-hoc code signing

**The cymbal instrument layer** (`shared/cymbal/`, the static library `cymbalis_instrument`; `docs/INSTRUMENT.md`, since 2026-12-08) is what plays the cymbal inside the plugin: the preset library, the cymbal instrument, the note map and the saved state as plain data, free of JUCE. The plugin's processor is a JUCE shell around it, and Modalis uses it from Cymbalis as a submodule. It links the system zlib (in the macOS SDK), which unpacks the compiled-in presets.

The run's **Artifacts** section has one artifact, `Cymbalis-macOS-<shortsha>`, with two zips and nothing else: `Cymbalis-VST3-macOS-<shortsha>.zip` and `Cymbalis-AU-macOS-<shortsha>.zip`.

The job summary also shows the CPU cost of the engine on the runner for each preset (`cymbalis_bench`, every slot playing, and on 14" HI HATS the pedal moving: a CC every 10 ms, open and closed every 1.5 s; it fails if the output is not finite), and, on request only, its block times in dense playing (`cymbalis_bench --dense`: a strike every 24 ms, 14" HI HATS' pedal moving too, every preset at 44.1 and 96 kHz with 128- and 64-sample blocks on a real-time thread, each case three times; then `cymbalis_bench_profile`, the time of the engine's parts; docs/PORT_MAP.md, "Cost of a strike"). The runner is a virtual machine: a block that is slow in one run only is the machine's, not the engine's, which is why the dense mode reports the smallest of the three runs per block. Pushing a `v*` tag also creates a GitHub Release with the two zips attached.

The job summary's **Kit benchmark (engine pool)** section (on request only; `cymbalis_bench --kit`; `docs/PORT_MAP.md`, "Multi-cymbal rendering (step 1)") shows several cymbals rendered together, on one thread and on several, through the engine pool the plugin will use for a kit (it doesn't use it yet). The kit is 20" MEDIUM NOVA RIDE, 14" HI HATS (its pedal moving), 16" THIN CRASH, 18" MEDIUM-THIN CRASH, 20" THIN FLAT RIDE, 22" RAVEN MEDIUM-THIN RIDE, 22" SWISH, 24" EXTRA PAPER-THIN RIDE, 20" PAPER-THIN RIDE and SMOKE FLAT RIDE (from `resources/presets/archive/`, read as a file), the first N playing. It runs:

- **Two patterns.** In the groove, the ride plays 8ths at 140 bpm, the hi-hat 8ths, and the other cymbals crash in turn; on bar 1 of every 4, three cymbals land on the same sample. In the stress pattern, every cymbal is hit every 200 ms, and every fourth hit lands on the same sample for all of them.
- **The cases:** 1, 2, 4, 6 and 10 cymbals; 1 to 3 threads (the runner's performance cores); 44.1 and 96 kHz; 128- and 64-sample blocks.
- **How each case runs:** on a real-time thread, each block at its deadline, three times; the smallest of the three times per block is kept.

The tables:

- **One per pattern.** Each row gives the block time's mean, p99, p99.9 and worst as a percentage of the block's duration, and the blocks over 100 % and over 70 %. Then the speed-up against one thread. Then the workers' CPU per second of audio (all the workers, spinning included) and the part of it spent rendering. Then the wake-up delay (dispatch to a worker starting, median and p99) and how often a worker had to be woken from sleep. Last, since step 2, the caller's wait: in a shared block, the time from the hand-out running out to the last engine still on a worker finishing (median, p99, max).
- **Quiet cymbals.** 10 cymbals with only the ride playing: what a silent cymbal costs per block.
- **Workers spinning through.** The 10-cymbal cases again, at 44.1 kHz / 128 and 96 kHz / 64, with the workers spinning through each block instead of sleeping between blocks.

Each run is 2 s of audio, not the bench's default 60 s, to keep the job within its hour; the step takes about 15 minutes. The step fails only if a threaded mix differs from the one-thread mix by a single bit, if a one-thread mix differs from step 1's pool's (a copy of it is kept in the bench), or if a sample is not finite. It never fails on timing: the runner is a virtual machine.

Before the benchmarks, the **job pool self-test** step (on request only) runs `dhpool_selftest` (`shared/dhpool/README-pool.md`). It uses dummy jobs at 1 to 4 threads, and it fails the job unless:

- every job runs exactly once per run;
- the results are the same bits at every thread count, with flush to zero on and off;
- several runs per block work;
- a workgroup hook change reaches every worker;
- prepare / release cycles leave no thread behind.

It prints to the log only.

If Configure or Build fails, its error lines also appear as the job's annotations (`.github/scripts/annotate_errors.sh`), and Configure prints the toolchain (CMake, Xcode, SDK, deployment target) as a notice, so a failure can be read without the job's log.

### What CI runs

Since 2026-11-26 CI is lean while the presets are being developed (Kris: "we are still developing presets… right now we know the mouse works"; the dhpool self-test had been failing builds at random). Nothing was removed: the long tests are still in the workflow and run on request.

- **Every push to `main`, every pull request, and a manual run without "full tests":**
  - checkout, then the cymbal page's independence check (since 2026-12-09; `docs/CYMBAL_PAGE.md` section 8): it fails if anything under `shared/cymbal_ui/` includes or names Cymbalis's processor, editor, page model, assets or binary data;
  - Xcode, Ninja, the caches, configure and build;
  - the instrument layer without JUCE (since 2026-12-08; `docs/INSTRUMENT.md`): a build of its own with `CYMBALIS_BUILD_PLUGIN=OFF`, both slices, which fails if it fetches JUCE, then `cymbalis_instrument_test` (a few seconds): every preset loaded from its packed bake, three cymbals sharing one preset library each bit for bit as alone (on one thread and on a dhpool job pool), the note map and the saved state;
  - the cymbal page with a fake owner (`CymbalPageTest`, a few seconds; since 2026-12-09, `docs/CYMBAL_PAGE.md` section 8): its groups built against a fake model, placed in a layout of their own and drawn off screen on every preset, with nothing of Cymbalis's shell compiled in; no images are written;
  - the packed presets unpacked the same without JUCE (`CymbalisUnpackCheck`, about two seconds): every packed preset, and damaged copies of each, through the layer's unpack and the JUCE one, the same tree bit for bit or the same error text;
  - the edge ring check (`tools/cymbalis_edgering`, a few seconds; `docs/PORT_MAP.md`, "An envelope strike keeps its ring when another strike follows"; the wander, LF and MF scales held, and a band judged only above the silence floor);
  - the edge attack check (`tools/cymbalis_edgeclick`, about 15 seconds; `docs/PORT_MAP.md`, "An envelope strike's contact plays at its envelope level"), on EDGE and on any slot with envelope data of its own (20" MEDIUM NOVA RIDE's BOW2);
  - the brightness unit test (`tools/cymbalis_brightness`, well under a second; `docs/PORT_MAP.md`, live-engine decision 26): below velocity 0.3 brightness never raises a mode above its gain at the 0.3 tilt, and at 0.3 and above it is the old law, bit for bit;
  - the CPU benchmark (about 2 minutes, about 3 with the sizzle chain's runs: the six presets with a chain, with it on, `--chain`; all with FIXED PHASES and SPACED STEREO as the bakes have them, on by default since 2026-12-08; about two minutes more with both off, the old behaviour: every preset, `--switches-off`, and the six with the chain on; and since 2026-12-08 about a minute and a half more with HIT VARIATION's stick scatter and brightness spread at STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct: every preset, `--hit-scatter 1 --brightness-spread 1`, and the six with the chain on; at 44.1 and 96 kHz / 256; and since 2026-12-12 20" 13" 9" PRIMAL STACK, its three parts (five until 2026-12-14) in a dense stack pattern at 100 BPM, with its noise layer and without it, `--stack resources/presets` and `--no-noise`, at 44.1, 48 and 96 kHz / 256 (both 2.4 minutes on the Linux build machine), each printing the whole preset and each part, `docs/PORT_MAP.md`, "PRIMAL STACK", "Cost"; and since 2026-12-13 9" 6" CHIME STACK and 10" 7" CHIME STACK, each its two parts with its four rows in turn on eighth notes at 100 BPM, `--stack resources/presets --preset chime_stack_9_6` and `--preset chime_stack_10_7`, at 44.1, 48 and 96 kHz / 256 (they have no noise layer; 15 seconds each on the Linux build machine), `docs/PORT_MAP.md`, "CHIME STACKS", "Cost"; the 3× real-time check in `CLAUDE.md`);
  - the sizzle chain off, its reduced set (`CymbalisChainOff`: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE at 48 kHz, 512-sample blocks, HIT VARIATION on; 66 cases, about two minutes on the Linux build machine, as case D's no-chain controls run on all three since the bounce damping; `docs/PORT_MAP.md`, "Sizzle chain", "Off is off");
  - the bundle checks: both architectures, minimum macOS 11.0, no AVX in the Intel slice, the JUCE splash screen off;
  - ad-hoc code signing;
  - pluginval and auval (native and Rosetta);
  - the two zips, packaged and uploaded as before.
- **Every pull request and every manual run** (not a push to `main`, which would compare main with itself), in a job of its own (`processor-identity`), once with the TUNING page and once without, each on its own runner alongside the build job, arm64 only: **the processor identity check** (since 2026-12-08; `tools/cymbalis_identity/processor/run.sh`, `docs/INSTRUMENT.md` section 8). It builds Cymbalis's processor at `main` and at the pull request as two programs with the same driver, plays the same scripted sessions through `processBlock`, loads `main`'s saved sessions, and fails unless both print the same hash per case: every output sample's bits, what the editor reads, and the saved session. The reduced set (44.1 kHz at 37- and 4096-sample blocks, 96 kHz at 128; 99 cases with the TUNING page, 81 without) on every run; the full set (44.1 and 96 kHz, blocks of 1, 37, 64, 128 and 4096) with "full tests". Printed to the log and the job summary.
- **The test tools are still built every time** (`dhpool_selftest`, `CymbalisUiTest`, the bench, `CymbalisChainOff`, `CymbalPageTest`), so a broken one is still a build error. They compile alongside the plugin and finish before its link, so they add well under a minute to the build (2.3–2.8 minutes in all with the compiler cache).
- **On request only, or on a `v*` release tag:**
  - the job pool self-test (dhpool);
  - the engine block times in dense playing (about 11 minutes; more with the sizzle chain's cases, the six presets with it on, `--dense --chain`, and with HIT VARIATION's stick scatter and brightness spread, every preset at 44.1 kHz / 128 with STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct, one run each, whose `strike()` times against the first table's are the scatter's cost per strike; `docs/PORT_MAP.md`, live-engine decision 37);
  - the kit benchmark (about 14 minutes);
  - the editor mouse test (about 7 minutes; with the sizzle chain's steps: its switch and two values on 20" THIN FLAT RIDE, in the session and a tuning file, and none on 14" HI HATS; since 2026-12-05 20" THIN FLAT RIDE's RIM row, `stinerim`; and since 2026-12-08 HIT VARIATION's STICK SCATTER, PLATE THICKNESS and BRIGHTNESS SPREAD rows on 20" MEDIUM NOVA RIDE and 14" HI HATS, each clicked and the three keys in the next saved tuning file, `hitscatter`);
  - the hit display timing (about 9 minutes; about 1.5 more with the six presets with a sizzle chain, the chain on and its beads drawn);
  - the sizzle chain off, its full set (93 configurations, 2,046 cases: the bakes' switches, FIXED PHASES and SPACED STEREO on since 2026-12-08, and at 48 kHz / 512 each of ZERO START, MERGE FADE and DOUBLETS 100 % on and FIXED PHASES and SPACED STEREO off, the old behaviour; 87 and 1,914 took 26 minutes on the Linux build machine's 4 cores), in a job of its own (`chain-off-full`) on its own runner alongside the build job, which it would otherwise take past its 75-minute limit;
  - the NOVA RIDE bow shoulder v2 check (`tools/cymbalis_identity/run.sh --nova-bow-shoulder-v2` against the commit before live-engine decision 25, about 3 minutes on the Linux build machine; `docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2").

  Their steps and timeouts are as they were; only when they run has changed (`if:` on each: a manual run with `full_tests`, or a `v*` tag). The sizzle chain's additions raised two timeouts: the dense block times to 18 minutes, the hit display timing to 15. The bounce damping raised the build job's own, 60 → 75 minutes: with `full_tests` it took 59.9 minutes on the chain's first run, and its reduced off-is-off set now takes about a minute more.
- **To run the full tests:** Actions → "Build macOS (VST3 + AU)" → Run workflow → pick the branch → tick "full tests".
- **A release tag** (`v*`) runs everything, then publishes the release.
- **Build time:** about 6 minutes for the lean build (6 min 6 s in this change's own run: the build 2.8 minutes, the CPU benchmark 2.3, the rest under a minute), against about 46 minutes with everything.
- **Before threads go on in the plugin** (step 3 of the kit plan), the dhpool self-test, the kit benchmark and the dense block times must run, and pass, on every pull request again. They are the multi-core checks the merge with Tympanis relies on. Tympanis needs the same change in its own workflow (done in the Tympanis session).

### The runner and Xcode

GitHub retires the `macos-14` runner images on 2026-11-02, with scheduled brownouts before that ([changelog](https://github.blog/changelog/2026-10-01-github-actions-macos-14-runner-image-retirement)), so the build runs on `macos-15` (2026-10-31). That image has no Xcode 15: the build selects `/Applications/Xcode_16.4.app` (`XCODE_VERSION` in the workflow) and fails if the image doesn't have it, rather than taking the image's default, which may move to Xcode 26.

JUCE 7.0.12 predates the macOS 15 SDK, and the plugin stays on it (JUCE 8 is a licence decision). Its helper program juceaide is built during configure in a CMake build of JUCE's own, which doesn't get the deployment target from `CMakeLists.txt`. Without one, juceaide targets the SDK's macOS 15.5, where `CGWindowListCreateImage` (in JUCE's macOS windowing code) is obsoleted and fails to compile; at macOS 11 it is only deprecated. The job therefore sets `MACOSX_DEPLOYMENT_TARGET=11.0`, which that build's CMake and clang take as their deployment target. The plugin's own targets get 11.0 from `CMakeLists.txt` as before. The JUCE cache (`.deps`, which holds juceaide's build) is keyed by the Xcode version, so a cache made with another Xcode isn't reused.

**Cymbalis Tuning** (plugin code `CymT`), the separate tuning build of earlier versions, is no longer built; Cymbalis now does everything it did. Its plugin ID differs from Cymbalis's, so a host does not swap one for the other: to carry tuning from a Cymbalis Tuning session over, **SAVE...** it there as a tuning file and **LOAD...** it in Cymbalis. The old Cymbalis Tuning bundles can then be deleted.

## Playing it

The plugin is an instrument. Note-ons on MIDI channel 16 (selectable in the editor) strike the slots: BELL C3 (60), BELL2 C#3 (61), BOW D3 (62), BOW2 D#3 (63), EDGE E3 (64). Note-off and sustain are ignored. Click a note box to pick a note from the list, learn one from MIDI, reset it or unassign it; click a stick box to choose TIP or SHOULDER (20" MEDIUM NOVA RIDE; the other presets' sticks are fixed). `docs/UI_SPEC.md` describes the controls.

## The compiled-in presets

The plugin plays twelve presets: eight baked from the Python engine's data with NL off; 14" HI HATS, baked from its captures by its own tool (it is not a V19 preset); since 2026-12-12, 20" 13" 9" PRIMAL STACK, made of three parts' bakes from the project session (five until 2026-12-14) ("PRIMAL STACK" below); and since 2026-12-13, 9" 6" CHIME STACK and 10" 7" CHIME STACK, two parts' bakes each ("CHIME STACKS" below; since 2026-12-14 the 9" chime's is a part delta of PRIMAL STACK's chime bake, "Part deltas" below). Choose one in the CYMBAL box:

| Preset | Bake | Source |
|---|---|---|
| 20" MEDIUM NOVA RIDE | `resources/presets/nova_ride.bake.json` | `presets/nova/` |
| 20" THIN FLAT RIDE | `resources/presets/stine_flat_ride.bake.json` | `presets/stine/` |
| 20" PAPER-THIN RIDE | `resources/presets/hammered_thin_ride.bake.json` | `presets/bettis/` |
| 22" SWISH | `resources/presets/swish.bake.json` | `presets/swish/` |
| 22" RAVEN MEDIUM-THIN RIDE | `resources/presets/raven.bake.json` | `presets/raven/` |
| 24" EXTRA PAPER-THIN RIDE | `resources/presets/paperthin.bake.json` | `presets/paperthin/` |
| 16" THIN CRASH | `resources/presets/azcrash.bake.json` | `presets/azcrash/` |
| 18" MEDIUM-THIN CRASH | `resources/presets/crash18.bake.json` | `presets/crash18/` |
| 14" HI HATS | `resources/presets/hihat.bake.json` | `presets/hihat/` (`tools/bake_hihat.py`) |
| 20" 13" 9" PRIMAL STACK | `resources/presets/primal_stack_<part>.bake.json`, three parts (`china`, `hats`, `chime`) | `presets/primal_stack/` (`tools/add_stack_rows.py`, `tools/merge_stack_part.py`; "PRIMAL STACK" below) |
| 9" 6" CHIME STACK | `resources/presets/chime_stack_9_6_<part>.bake.json`, two parts (`chime_9`, a part delta of `primal_stack_chime.bake.json`; `chime_6`) | `presets/chime_stack_9_6/` and PRIMAL STACK's chime base bake (`tools/add_stack_rows.py`; "CHIME STACKS" below) |
| 10" 7" CHIME STACK | `resources/presets/chime_stack_10_7_<part>.bake.json`, two parts (`chime_10`, `chime_7`) | `presets/chime_stack_10_7/` (`tools/add_stack_rows.py`; "CHIME STACKS" below) |

The JSON bakes are the source: `tools/bake_preset.py`, `tools/apply_tuning.py` and the tuning files read and write them. The plugin embeds each bake in a packed form instead (in its binary, through BinaryData): when CMake builds the plugin's binary data, `tools/pack_bake` packs every bake into `<build>/presets/<preset>.bake.pack`. A packed bake (`plugin/PackedBake.h`) is the bake's JSON tree in binary, compressed with zlib: every number as its exact double (or int32 where it is exactly one), so the plugin loads exactly the values the JSON gives. It carries a format version and an FNV-1a checksum; a packed preset that does not match them fails to load with a message, like a bake with another format version. The tool checks each packed bake before writing it: it must unpack to the same JSON, bit for bit, and load as a bake, and 20" THIN FLAT RIDE and 22" SWISH must give EDGE VOICE FROM BOW's check values at 100 % (`docs/TUNING.md`), and every bake must have its geometry block ("Geometry" below), or the build stops. Re-baking one of them from new data calls for that table to be updated (in `tools/pack_bake/main.cpp` and the doc). Since 2026-12-08 the plugin unpacks them with the instrument layer (`shared/cymbal/BakeUnpack.h`: the system zlib, no JUCE); `plugin/PackedBake.*` stays for `tools/pack_bake`, which packs with JUCE, and for the check that both unpacks give the same tree ("What CI runs").

**Part deltas** (2026-12-14; `plugin/dsp/PartDelta.h`; `docs/INSTRUMENT.md` section 1.5). A stack part whose bake is another part's bake but for a few values is committed as a part delta: a small file in `resources/presets/` that names its base bake and carries only what differs from it. 9" 6" CHIME STACK's `chime_9` is one: PRIMAL STACK's chime bake, `primal_stack_chime.bake.json`, with its own geometry and `stack` blocks, rows and skip thresholds (4,073 bytes; 955,012 in full; "CHIME STACKS" below).

- **What a delta holds** (format `cymbalis-part-delta`, version 1): `base`, the base bake's file name, its `n_modes` and the checksum of its `shared.freq_hz` (`fnv1a64`), which the loader checks, so a delta made for another mode bank refuses to load; `replace`, top-level values that replace the base's, only `preset`, `notes`, `geometry`, `stack` and `tuning`; `entries`, per entry by name, only `stack_row` and `skip_threshold`. The base is a full bake in the same folder: no chains of deltas. Anything else, an unknown key, a duplicate key or a null (a delta cannot remove a value), is refused with a message naming the file.
- **Where it is resolved:** in one place, `delta::resolve` (`plugin/dsp/PartDelta.cpp`). `loadBake (path)` resolves a delta against the base of that name in the delta's folder; the instrument layer's preset library against the base's packed bake, which it asks the owner's `PackedLookup` for by name (`docs/INSTRUMENT.md` section 1.5). `loadBakeFromText` and `loadBakeFromJson` refuse a delta. Everything after loading (the engine, `atPitch`, the tools that load bakes) sees the resolved bake: the same values as the full bake.
- **Packing:** `tools/pack_bake` packs a delta as it is (`<preset>_<part>.bake.pack`, 1,402 bytes for `chime_9`), after checking that it resolves against its base in the same folder and loads; CMake packs it again when its base changes. The unpack check covers it as any pack.
- **Making one:** build the part's full bake in a work folder, as its preset's steps say (a build intermediate, never committed), then `python tools/make_part_delta.py FULL BASE OUT`, OUT next to BASE. The tool writes only the allowed values that differ from BASE and refuses any other difference; then it reads the delta back, resolves it against BASE as read from its file and checks that the result is FULL value for value (every number bit for bit, the keys in order), or it writes nothing. Its output has no date in it: the same inputs give the same file.
- **When the base changes,** the delta's part changes with it, all but the values the delta carries: a re-tune of PRIMAL STACK's chime bake changes `chime_9` too (`tools/apply_tuning.py` prints a note naming the delta). A new mode bank (another `n_modes` or other frequencies) makes the delta refuse to load, so the build stops; make it again from its part's full bake.
- **Tuning:** `tools/apply_tuning.py` reads a delta resolved and writes it back as a delta (`docs/TUNING.md`, "Presets made of parts"). The tuning block is the delta's own, so every value it holds applies as to any bake. An entry's level trim, band gains, onset shift and attack band gains are the base's, outside the format, so a file that changes one of them for a delta part is refused, and nothing is written.

**20" THIN FLAT RIDE as it was on 2026-12-05 (the backup).** `resources/presets/archive/stine_flat_ride_2026-12-05.bake.json` is a byte-for-byte copy of 20" THIN FLAT RIDE's bake before its rim strike (RIM) and its bow update: main at `a92f6de`, MD5 `d8da762fd4e3e97b736bc2b60ac51fc3`, with refit data version 2, doublet data version 1 (DOUBLETS 0 %) and the chain block. Like the rest of `resources/presets/archive/`, nothing builds, packs or tests it. Three ways back to that sound:

- **Revert** the bow update's commit, the rim strike's commit, or both. The bow update alone takes BOW, CENTER, EDGE and the shoulders back and keeps RIM; the rim strike's takes RIM away (its bake entry, row and hit display). The rim strike's data versions 2 and 3 (2026-12-06) are commits of their own too: reverting version 3's alone takes RIM back to data version 2, and reverting both takes it back to version 1. So is the refit data version 4 (2026-12-06, the capture fit): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to refit data version 3 and keeps RIM. So is the rim strike's data version 4 (2026-12-06), with the tool change that reads its velocity rules: reverting it alone takes RIM back to data version 3. So are the refit data versions 5 (2026-12-06, the bow's attack) and 6 (2026-12-06, the centre's highs): reverting version 6's alone takes CENTER and CENTER_SHOULDER back to version 5, and reverting both takes BOW's attack band gains back to version 4's as well. Version 6's file carries version 5's attack gains, so reverting version 5's alone, with version 6 in, does not apply (the bake's edge tail source record and these docs conflict): revert version 6's first, then version 5's (both apply cleanly; the bake is then the rim strike version 4's, `765b7e0eabf936330c7a95c698a63bef`). Reverting the rim strike's version 4 alone reverts the tool, its data file and the bake cleanly (the bake is then `dbd2243f133b1e8ce5feb072dfcbefa8`, the full order below with strike data version 3); this file conflicts in two lines that also name the later versions (this revert note and the full order): keep refit data version 9 and strike data version 3 there. So is the refit data version 7 (2026-12-06, the bow back to version 3's): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to version 6 and keeps RIM (the bake is then `6bc1b3a1bebbb85409b859df04f23001`). With version 7 in, revert it before the earlier refit versions (each later version first). So is the refit data version 8 (2026-12-06, the bow's high tones): reverting it alone takes BOW and BOW_SHOULDER back to version 7 and keeps CENTER, CENTER_SHOULDER, EDGE and RIM (the bake is then `35d08234af3f330cbaeeb397b021c022`); it comes out before version 7. So is the rim strike's data version 5 (2026-12-06, its level): reverting it alone takes RIM back to data version 4 (the bake is then `c09a001e2c81a03e38e05dc9fe360e1d`). With it in, refit data version 8 still reverts on its own for the bake and the other files (the bake is then `555388c83dc9b6061dde45303c449c22`, the full order below with refit data version 7 and strike data version 5); this file conflicts in two lines (this revert note and the full order): keep refit data version 7 and strike data version 5 there, and leave out version 8's sentence above. So is the refit data version 9 (2026-12-06, a band that hangs on late): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to version 8 and keeps RIM (the bake is then `0b333f8ba57c67ff25d25e3560095b2c`, refit data version 8 with strike data version 5); with it in, revert it before version 8 and the earlier refit versions (each later version first).
- **Copy** the archived bake over `resources/presets/stine_flat_ride.bake.json`, give it its geometry block (`python tools/set_geometry.py resources/presets/stine_flat_ride.bake.json --diameter-in 20`: since 2026-12-07 the build refuses a bake without one, "Geometry" below) and build. The plugin plays the old sound. The archived bake has no RIM entry, so RIM's note (65 by default) and the RIM row play nothing.
- **Rebuild** from the untouched files under `presets/stine/`, in the order the bake was made (the commands below): `tools/bake_preset.py --preset stine`, the tuning block, the trims, `tools/apply_refit.py` with `presets/stine/data/stine_flat_ride_refit.json` (refit data version 2), the skip thresholds, `tools/add_doublets_data.py` with `presets/stine/data/stine_flat_ride_doublets.json` (doublet data version 1), then the chain block last; for the plugin to build it, the geometry block too ("Geometry" below).

After a change to a preset's data, regenerate its bake (`--preset nova`, `stine`, `bettis`, `swish`, `raven`, `paperthin`, `azcrash` or `crash18`). 24" EXTRA PAPER-THIN RIDE's, 16" THIN CRASH's, 20" THIN FLAT RIDE's and 18" MEDIUM-THIN CRASH's T60s are baked without V19's T60 cap (`T60_UNCAPPED` in `tools/bake_preset.py`; `docs/PORT_MAP.md`, "Dark Crash 18"", decision 5, "Extra Paper Thin Ride 24"", "Crash 16"", "Stine Flat Ride" and "Crash 18""); the other presets keep it. `--preset 602` re-bakes SMOKE FLAT RIDE, which the plugin no longer plays: its bake is kept, unchanged, in `resources/presets/archive/`, which nothing builds, packs or tests (`docs/PORT_MAP.md`, "Stine Flat Ride"):

```
python tools/bake_preset.py --preset nova --overrides '{"nl_amount": 0.0}' --out resources/presets/nova_ride.bake.json
python tools/bake_preset.py --preset stine --overrides '{"nl_amount": 0.0}' --out resources/presets/stine_flat_ride.bake.json
python tools/bake_preset.py --preset bettis --overrides '{"nl_amount": 0.0}' --out resources/presets/hammered_thin_ride.bake.json
python tools/bake_preset.py --preset swish --overrides '{"nl_amount": 0.0}' --out resources/presets/swish.bake.json
python tools/bake_preset.py --preset raven --overrides '{"nl_amount": 0.0}' --out resources/presets/raven.bake.json
python tools/bake_preset.py --preset paperthin --overrides '{"nl_amount": 0.0}' --out resources/presets/paperthin.bake.json
python tools/bake_preset.py --preset azcrash --overrides '{"nl_amount": 0.0}' --out resources/presets/azcrash.bake.json
python tools/bake_preset.py --preset crash18 --overrides '{"nl_amount": 0.0}' --out resources/presets/crash18.bake.json
python tools/bake_preset.py --preset 602 --overrides '{"nl_amount": 0.0}' --out resources/presets/archive/smoke_flat_ride.bake.json
```

**20" MEDIUM NOVA RIDE can no longer be re-baked from `presets/` alone** (since 2026-11-27, edge v2: `docs/PORT_MAP.md`, "NOVA RIDE edge v2"). Its real EDGE is a step after `tools/bake_preset.py`, like the trims and skip thresholds: `tools/apply_nova_edge_v2.py` inserts the 34 edge-only modes, the edge NPZ block, the edge settings, the EDGE trim and, last, the stereo picks of 575 modes from `presets/nova/edge_v2/` (checked against `docs/BASELINE_MANIFEST.md`), records that it ran, and refuses to run twice. Since 2026-11-28 BOW2 has envelope data of its own, a step after edge v2 (`tools/apply_nova_bow_shoulder_v2.py`, from `presets/nova/bow_shoulder_v2/`; `docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2"; it also refuses to run twice). The order is `bake_preset.py`, then edge v2, then bow shoulder v2, then the level trims keeping EDGE's (`--keep EDGE`: edge v2 sets it) with BOW2's measured at 0.9 with its level table off (`cymbalis_trims --no-level-table`: the table was fitted on top of that trim) and then given its +1 dB offset (the step's `--level-offset`), then the skip thresholds. BOW2 has no velocity curve (revision 3: its envelope data's level per velocity replaces it):

```
python tools/bake_preset.py --preset nova --overrides '{"nl_amount": 0.0}' --out resources/presets/nova_ride.bake.json
python tools/apply_nova_edge_v2.py resources/presets/nova_ride.bake.json
python tools/apply_nova_bow_shoulder_v2.py resources/presets/nova_ride.bake.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --no-level-table --json trims.json
python tools/set_level_trims.py resources/presets/nova_ride.bake.json trims.json --keep EDGE
python tools/apply_nova_bow_shoulder_v2.py resources/presets/nova_ride.bake.json --level-offset 1.0
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --skip-thresholds --json skip.json
python tools/set_skip_thresholds.py resources/presets/nova_ride.bake.json skip.json
```

On the shipped bake (2026-11-28) bow shoulder v2 was applied after edge v2, BOW2's trim measured and stored keeping the other four (`--keep BELL --keep BOW --keep EDGE --keep BELL2`), and only BOW2's skip threshold measured again (`--only BOW2`): +1.17 dB measured with the level table off, +2.17 dB stored, no velocity curve, skip threshold factor 3.832e-8 (revision 3 of the data, baked again from main's bake).

The shipped bake had its trims and skip thresholds when edge v2 was applied to it; only EDGE's skip threshold was measured again (`set_skip_thresholds.py ... --only EDGE`). Its tuning block (`tools/apply_tuning.py`) works as on any bake, with the 2304 modes.

**The hi-hat's bake** comes from `tools/bake_hihat.py` (numpy and scipy; the same environment): it runs the approved strike model's preparation (`docs/hihat_reference.py`: the stick envelopes, each knot's level per band, the band decay rates; `docs/PORT_MAP.md`, "Hi-hat") on `presets/hihat/`, checks those files against `docs/BASELINE_MANIFEST.md`, and writes the plugin's bake format with a `hihat` block (the foot splash's knots from `presets/hihat/data/hihat_splash.json` among them, since 2026-11-26, and the inferred bell's gains from `presets/hihat/data/hihat_bell.json`, `hihat.bell`, since 2026-11-29: the tool checks its format, its 683 modes, its knot ids against the bake's knots and that every gain is finite and non-negative), its entries TIP, EDGE, FOOT and SPLASH, then BELL, BELL_SHOULDER and BOW_SHOULDER (2026-11-29), with their stick clicks, and its tuning block (output gain −11 dB, HIT VARIATION on, the hi-hat's own values), which it writes itself. The plugin's engine does the per-strike interpolation. Then its trims, as below:

```
python tools/bake_hihat.py --out resources/presets/hihat.bake.json
```

Each bake also holds its slots' level trims, in `slots[].level_trim.gain_db`. The plugin uses only that number; edit it to adjust a slot's level by ear. Re-baking drops the trims. Nova Ride's trims give a velocity-0.9 hit at each slot's base position the same 1-second RMS as one on BOW (tip). The Stine, 602, Bettis, Swish, Raven, Paper Thin, Dark Crash 18, Crash 16 and Crash 18 trims work at velocity 1.0 over the first 500 ms. BOW, Stine's and the 602's CENTER (a copy of BOW) and Swish's BOW_SHOULDER are matched to Nova's BOW (tip); Swish's, Raven's, Paper Thin's, Dark Crash 18's, Crash 16's and Crash 18's BELL_SHOULDER take BELL's SPEAR target. The shoulder copies of Stine, the 602, Bettis, Raven, Paper Thin, Dark Crash 18, Crash 16 and Crash 18 start with their sources' trims. Nova's EDGE has edge v2's trim (−2.11 dB, not measured: `--keep EDGE`). EDGE and BELL go to the level their SPEAR captures have relative to BOW, capped where one hit would peak above 0.9 before the output gain and the Volume knob (`docs/PORT_MAP.md`, "602 and Bettis", decision 5). To measure trims again with the plugin's engine and store them (`--peak-limit 0.25365` is that 0.9 after the −11 dB output gain, see "Headroom" below):

```
cmake --build build --target cymbalis_trims
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --json trims.json
python tools/set_level_trims.py resources/presets/nova_ride.bake.json trims.json --keep EDGE
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/stine_flat_ride.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=19.25 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/stine_flat_ride.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/archive/smoke_flat_ride.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=2.8 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/archive/smoke_flat_ride.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/hammered_thin_ride.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=2.7 --spear-target EDGE=14.2 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/hammered_thin_ride.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/swish.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=5.3 --spear-target BELL_SHOULDER=5.3 --spear-target EDGE=4.7 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/swish.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/raven.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=4.72 --spear-target BELL_SHOULDER=4.72 --spear-target EDGE=16.23 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/raven.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/paperthin.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=8.69 --spear-target BELL_SHOULDER=8.69 --spear-target EDGE=15.77 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/paperthin.bake.json trims.json --boost EDGE=4 --boost-reason 'Kris, 2026-11-21: louder at high velocity, without clipping. +4 dB on the capped trim (+5 dB asked for, lowered in 0.5 dB steps until one EDGE hit and a dense run peaked below 0.9 after the output gain); the EDGE velocity curve, -4 dB at 0.6 and 0.3, takes it off at 0.6 and below (docs/PORT_MAP.md, Extra Paper Thin, decision 6)'
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/azcrash.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=-0.7 --spear-target BELL_SHOULDER=-0.7 --spear-target EDGE=18.1 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/azcrash.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/crash18.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target BELL=1.54 --spear-target BELL_SHOULDER=1.54 --spear-target EDGE=14.96 --peak-limit 0.25365 --json trims.json
python tools/set_level_trims.py resources/presets/crash18.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/hihat.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=0 --peak-limit 0.25365 --same-as TIP=EDGE --same-as FOOT=EDGE --same-as SPLASH=EDGE --same-as BOW_SHOULDER=EDGE --spear-target BELL=-17.604868 --same-as BELL_SHOULDER=BELL --json trims.json
python tools/set_level_trims.py resources/presets/hihat.bake.json trims.json
```

14" HI HATS' trims are measured with the hats closed: EDGE matched to Nova's BOW (tip), capped at the 0.9 peak (−3.85 dB, 9.9 dB under BOW: the cap holds it), and TIP, FOOT and SPLASH take EDGE's trim (`--same-as`), so they keep their captured levels relative to EDGE (`docs/PORT_MAP.md`, "Hi-hat"). SPLASH was added later (2026-11-26) with EDGE's trim as stored, and its skip threshold factor measured as below; the other three entries' trims and factors were kept as they were. BELL, BELL_SHOULDER and BOW_SHOULDER were added on 2026-11-29 (`docs/PORT_MAP.md`, "Hi-hat", "The bell (inferred)"): BELL is set 4.72 dB above TIP (closed, velocity 1.0, the first 500 ms; the target above is TIP's level against Nova's BOW, −22.32 dB, + 4.72 dB) and comes out at +1.16 dB, not capped; BELL_SHOULDER takes BELL's trim and BOW_SHOULDER TIP's (EDGE's, as TIP's is: the tool's `--same-as` takes a source without one of its own). Only those three were stored (`set_level_trims.py ... --keep TIP --keep EDGE --keep FOOT --keep SPLASH`), each with its rule in `level_trim.rule`, and only their skip threshold factors measured (`set_skip_thresholds.py ... --only BELL --only BELL_SHOULDER --only BOW_SHOULDER`: BELL and BELL_SHOULDER 7.581e-9, BOW_SHOULDER TIP's 8.828e-9); the first four entries' trims and factors were kept.

24" EXTRA PAPER-THIN RIDE's EDGE is boosted after its trims are measured (`docs/PORT_MAP.md`, "Extra Paper Thin Ride 24"", decision 6; Kris, 2026-11-21): `--boost EDGE=4` stores its trim 4 dB above the capped one (+5.19 → +9.19 dB), and its tuning block gives it the velocity curve that takes the 4 dB back off at velocity 0.6 and below (`vel_0.6_db` and `vel_0.3_db` −4.0), so the extra level comes in between 0.6 and 1.0. `tools/set_level_trims.py` refuses the boost without that curve, so apply the tuning file first, as for every new preset (below). The boost is what keeps one EDGE hit at velocity 1.0 and a dense run of EDGE and BOW hits below a peak of 0.9 at the plugin's output (0.40 and 0.86, 99th percentiles; Kris asked for +5 dB, which took the dense run to 0.95). Its `level_trim` records the capped trim, the boost and why. Measuring the trims again drops the boost unless the command gives it again.

16" THIN CRASH's BELL target, −0.7 dB against BOW, is not the level of its loudest bell capture against the loudest bow, as the others' are: its only bell capture is soft (Bell V1, −9.66 dB against Bow V2, about level with the soft Bow V1), so the target is the level the renders Kris heard had (`docs/BASELINE_MANIFEST.md`, Crash 16"). BELL reaches it uncapped (+16.81 dB); EDGE is capped at +1.02 dB, 2.56 dB under BOW (`docs/PORT_MAP.md`, "Crash 16"").

18" MEDIUM-THIN CRASH's targets are its SPEAR levels (`data/crash18_build_info.json`): BELL +1.54 dB and EDGE +14.96 dB against BOW, the loudest captures. With its tuning block applied first, as above, both are capped: BELL at +9.93 dB (+0.20 dB against BOW, 1.34 dB under its target) and EDGE at +2.68 dB (+0.09 dB against BOW, 14.87 dB under); BOW −2.74 dB (`docs/PORT_MAP.md`, "Crash 18"", decision 2). Each `level_trim` also records why its target is what it is (`target_reason`, written after `tools/set_level_trims.py`; measuring again drops it).

Every slot also carries its **skip threshold factor**, `skip_threshold.rel` (2026-11-25; `docs/PORT_MAP.md`, "One silence rule: 140 dB below a full hit").
- **What it does:** `FastEngine` stops rendering a mode or component once it is below `rel` × calibration × trim, 140 dB under a velocity-1.0 hit on that slot.
- **How it is measured:** with the same tool, from the median peak of 16 velocity-1.0 hits at the slot's base position, with HIT VARIATION off.
- **When to measure:** a trim scales the peak and the level alike, so the factor does not depend on the trims, and it can be measured before or after them. Measure it again after a tuning change that moves a slot's level against its calibration (its band gains, its stereo gains) by more than a few dB.

For every preset, archive included:

```
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/nova_ride.bake.json --skip-thresholds --json skip.json
python tools/set_skip_thresholds.py resources/presets/nova_ride.bake.json skip.json
```

**Doublets** (2026-12-01; `docs/PORT_MAP.md`, live-engine decision 27; DOUBLETS in `docs/TUNING.md`). Three presets have doublet data (`docs/BASELINE_MANIFEST.md`, "Doublet data"): 20" THIN FLAT RIDE (its version 2, `presets/stine/data/v2/`, since 2026-12-05), 20" PAPER-THIN RIDE and 24" EXTRA PAPER-THIN RIDE. Their bakes carry it in a top-level `doublets` block (each twin's parent mode, split and ratio), added in place by `tools/add_doublets_data.py BAKE.json DOUBLETS.json`. It checks the data (format, every parent index and its frequency against the bake within 1e-6, no twin within 0.05 Hz of another mode or twin, every ratio in (0, 1], one twin per parent) and that nothing else in the bake changes; run again, it replaces the block. It writes the block even when the bake is not the one the data was fitted on, and says so: the twins depend only on the bake's modes.

- **Order and re-runs:** it runs after the bake steps (tuning block, trims, skip factors); a re-bake drops the block, so run it again. The trims, tuning and skip factors need nothing new: at 0 % the plugin plays the bake as without the block. 20" THIN FLAT RIDE's comes before its refit (since 2026-12-05): its refit data version 3 sets the bow's DOUBLETS, which needs the block ("Refit data", below).
- **20" THIN FLAT RIDE's bow plays at 100 %** (its bake, since 2026-12-05). The tools load a bake without its twin lanes, as the plugin does at 0 %: `cymbalis_trims` (trims, skip thresholds, `--chain-ref`), `cymbalis_identity` and `cymbalis_bench` without `--doublets`. Their figures for that preset leave the 531 twins out (the pair keeps the parent's energy, so its level stays where it was: with the twins, the BOW's chain reference measures 0.07 dB lower).
- Every tool that rewrites a bake in place keeps the block: `tools/apply_tuning.py`, `tools/set_level_trims.py`, `tools/set_skip_thresholds.py`, `tools/apply_nova_edge_v2.py` and `tools/apply_nova_bow_shoulder_v2.py` read the whole bake and write it back with its other keys; `cymbalis_trims` writes only its own JSON.
- `tools/cymbalis_bench --doublets PCT` measures the twins' cost: DOUBLETS at PCT % on every slot, the bake played with its twin lanes built.

**Refit data** (2026-12-02; `docs/PORT_MAP.md`, live-engine decision 29; `docs/BASELINE_MANIFEST.md`, "Refit data"). A preset with a refit data file, `presets/<folder>/data/<bake id>_refit.json`, or its later versions `presets/<folder>/data/v2/<bake id>_refit.json`, `presets/<folder>/data/v3/<bake id>_refit.json`, `presets/<folder>/data/v4/<bake id>_refit.json`, `presets/<folder>/data/v5/<bake id>_refit.json`, `presets/<folder>/data/v6/<bake id>_refit.json`, `presets/<folder>/data/v7/<bake id>_refit.json`, `presets/<folder>/data/v8/<bake id>_refit.json` and `presets/<folder>/data/v9/<bake id>_refit.json` where there are (format `cymbalis-refit-2`; the manifest's "Refit data, version 2" to "version 9"; the latest one applies), plays its bake with that data written into it: its bow bank, ring times and steps, its strike weights at position 1.0, its edge weights (and on some presets a level factor per edge row and band, or a gain over time on some edge rows and bands), the edge tail block (`edge_tail`) and some tuning values (wander, and where the file has them the bell's or centre's attack gains, the bow's attack gains, the stick click gain, the build-up weights and DOUBLETS). `tools/apply_refit.py BAKE.json REFIT.json` writes it in place. It checks the data first (format, file name, mode count, every mode's frequency within 1e-3 Hz, the edge velocity rows) and refuses a bank that differs, and it checks that nothing else in the bake changes. Run again (with the same file or a later one), it gives the bake that file makes: the envelope factors and the envelope gain it applied are recorded in the bake (`edge_npz.envelope_scale_applied`, `edge_npz.envelope_gain_applied`) and divided out before the next run applies its own (`docs/PORT_MAP.md`, live-engine decision 29).

- **The rebuild rule:** a re-bake of such a preset drops the refit, so apply it again, with the latest version of its data (the commands below: the `v2` files for 16" THIN CRASH and 18" MEDIUM-THIN CRASH, the `v3` files for 22" SWISH and 24" EXTRA PAPER-THIN RIDE, the `v9` file for 20" THIN FLAT RIDE): `tools/bake_preset.py`, the tuning block, the trims, then `tools/apply_refit.py`, then the skip thresholds, then the doublets block where the preset has one. 20" THIN FLAT RIDE's doublets block comes before its refit (since 2026-12-05): its refit data versions 3 to 9 set the bow's DOUBLETS (`doublets_tuning`), which `tools/apply_refit.py` refuses on a bake without the block. The trims are measured before the refit, as the shipped ones were: the owner heard the refits at those trims (measured after it, `cymbalis_trims` gives other values; the pull request that added the refits lists them).
- **Skip thresholds:** measured again after the refit (it moves slots' levels against their calibration by up to 5 dB).
- **Level trims and headroom.** The stored trims are kept: the refits were approved at them. So some slots now peak above the cap `cymbalis_trims` would set at velocity 1.0 (a peak of 0.9 before the output gain): 22" SWISH EDGE by 3.8 dB, 20" THIN FLAT RIDE EDGE 3.8 (3.3 with its refit data version 3, until 2026-12-06), 24" EXTRA PAPER-THIN RIDE BELL and BELL_SHOULDER 2.5 dB. The crashes' BELL and BELL_SHOULDER were over it with their data version 1 (16" THIN CRASH by 1.7 dB, 18" MEDIUM-THIN CRASH by 0.7) and are under it with version 2 (2026-12-03: by 1.1 and 0.8 dB). Dense full-velocity playing on each of those slots peaks below full scale (22" SWISH EDGE with its data version 3 was 2.7 dB above it until a forced merge handed its envelope strikes over first, `docs/PORT_MAP.md`, live-engine decision 31).
  - **The test:** 40 hits 0.25 s apart at velocity 1.0, then 3 s of ring, at 44.1 kHz, set up as the plugin sets up a cymbal (the bake's tuning, its −11 dB output gain included, HIT VARIATION as baked), VOLUME 0 dB and PAN centre; the worst of 16 phase sequences, in memory.
  - **Peaks, with the refits (before them):** 22" SWISH EDGE −1.6 dBFS (−6.9; with its data version 2, −1.7; with version 3 before decision 31, +2.7: the forced merges brought back the tones its envelopes had silenced, louder with the new ring times); 20" THIN FLAT RIDE EDGE −5.0 (−8.0; with its data versions 4 to 6, −4.8; with version 3, −5.5), its BOW −8.4, CENTER and CENTER_SHOULDER −10.8 and BOW_SHOULDER −7.4 (with version 7, −8.2, −10.9 and −7.2; with version 6, −8.4, −6.5 and −3.8; with version 4, BOW −5.3, CENTER and CENTER_SHOULDER −6.3; with version 3, −8.2, −7.4 and −7.2); 24" EXTRA PAPER-THIN RIDE BELL and BELL_SHOULDER −5.1 (−7.1), its EDGE −3.3 (−3.0); 16" THIN CRASH BELL and BELL_SHOULDER −9.1 (−6.7; with its data version 1, −6.6), its BOW −9.9 (with version 1, −4.4: its bow strikes no longer build up); 18" MEDIUM-THIN CRASH BELL and BELL_SHOULDER −8.3 (−6.9; with version 1, −6.5), its BOW −9.2 (with version 1, −6.3); 20" PAPER-THIN RIDE EDGE −10.1 (−5.4).
  - **What protects the output:** nothing in the plugin limits it. After the cymbal's −11 dB output gain come only VOLUME and PAN; a hard pan sums both channels, up to 6 dB more. The output is float, so above 0 dBFS it is not clipped in the plugin or on a float host bus; it clips only where the host converts it to fixed point (a fixed-point export, the audio interface). VOLUME is the control: in this test 22" SWISH EDGE has 1.6 dB of headroom at VOLUME 0 dB (1.7 dB with its data version 2).
- Every tool that rewrites a bake in place keeps the `edge_tail` block, as it keeps `doublets`; a later tuning file (`tools/apply_tuning.py`) sets the refit's tuning values as it sets any.

```
python tools/add_doublets_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v2/stine_flat_ride_doublets.json
python tools/apply_refit.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v9/stine_flat_ride_refit.json
python tools/apply_refit.py resources/presets/paperthin.bake.json presets/paperthin/data/v3/paperthin_refit.json
python tools/apply_refit.py resources/presets/azcrash.bake.json presets/azcrash/data/v2/azcrash_refit.json
python tools/apply_refit.py resources/presets/crash18.bake.json presets/crash18/data/v2/crash18_refit.json
python tools/apply_refit.py resources/presets/swish.bake.json presets/swish/data/v3/swish_refit.json
python tools/apply_refit.py resources/presets/hammered_thin_ride.bake.json presets/bettis/data/hammered_thin_ride_refit.json
```

```
python tools/add_doublets_data.py resources/presets/hammered_thin_ride.bake.json presets/bettis/data/hammered_thin_ride_doublets.json
python tools/add_doublets_data.py resources/presets/paperthin.bake.json presets/paperthin/data/paperthin_doublets.json
```

**Strike data** (2026-12-05; `docs/PORT_MAP.md`, "Rim strike", and live-engine decision 35; `docs/BASELINE_MANIFEST.md`, "Strike data"). 20" THIN FLAT RIDE's rim strike, RIM, is an entry of its own with its own modes, written into the bake from its data file by `tools/add_strike_data.py BAKE.json STRIKE.json`: a copy of BOW's entry with an `own_modes` block (the listed modes' indices, their weights and ring times per velocity row) and RIM's own starting tuning values (`tuning.articulations.rim`). It checks the data (format, bake id, mode count, every listed mode's frequency within 1e-3 Hz of the bake's, no repeats, the optional `velocity_rules`) and that nothing else in the bake changes; run again, it replaces the entry and its tuning in place. The strike's four velocity rules (its level's, the ring modes', the modes' from 1131 Hz up, in dB per unit of velocity, and the main ring time's, in octaves) come from the data's `velocity_rules` (since 2026-12-06, strike data version 4); a file without it, or a rule it leaves out, takes the tool's own: 8, 18 and 12 dB and 2 octaves, which versions 1 to 3 were made with. Every older file gives the same bake through the tool as before it read them, byte for byte (checked with versions 1 to 3).

- **Which data:** its latest strike data, version 5 (`presets/stine/data/v5/stine_flat_ride_rim_strike.json`, version 4's 809 listed modes and velocity rules at a level 0.936 dB higher, since 2026-12-06). Versions 1 (`presets/stine/data/stine_flat_ride_rim_strike.json`, 62 modes), 2 (`presets/stine/data/v2/stine_flat_ride_rim_strike.json`, 676 modes), 3 (`presets/stine/data/v3/stine_flat_ride_rim_strike.json`, 809 modes) and 4 (`presets/stine/data/v4/stine_flat_ride_rim_strike.json`, 809 modes and its velocity rules) stay as they were: the same commands with version 1's path give back the bake as it was before version 2, with version 2's path the bake as it was before version 3, with version 3's the bake as it was before version 4, and with version 4's the bake as it was before version 5, byte for byte (each checked, RIM's skip threshold measured again included).
- **Order:** after the doublets block, the refit and the skip thresholds, then RIM's skip threshold (measured for every slot, stored for RIM only), then the chain block. A re-bake drops the entry, so run all three again.
- `tools/apply_tuning.py`, `tools/set_skip_thresholds.py`, `tools/apply_refit.py` and `tools/add_doublets_data.py` keep the entry as they keep any slot (checked: run on today's bake, the latter two leave it equal, RIM's entry and tuning included). The trims are measured before it exists; a later trims run would store RIM a trim of its own unless kept (`set_level_trims.py --keep`).
- **20" THIN FLAT RIDE's full order** (since 2026-12-05): `tools/bake_preset.py --preset stine`, the tuning block, the trims, `tools/add_doublets_data.py` (its latest doublet data, version 2), `tools/apply_refit.py` (its latest refit data, version 9), the skip thresholds, `tools/add_strike_data.py` (its latest strike data, version 5) and RIM's skip threshold, then the chain block last, and the geometry block (since 2026-12-07; it changes no sound, so it can come anywhere after the bake).

```
python tools/add_strike_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v5/stine_flat_ride_rim_strike.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/stine_flat_ride.bake.json --skip-thresholds --json skip.json
python tools/set_skip_thresholds.py resources/presets/stine_flat_ride.bake.json skip.json --only RIM
```

**Sizzle chain** (2026-12-04; `docs/PORT_MAP.md`, "Sizzle chain", and live-engine decision 34; its values in `docs/TUNING.md`). The six presets with a sizzle chain, 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" SWISH, 22" RAVEN MEDIUM-THIN RIDE and 24" EXTRA PAPER-THIN RIDE, carry a top-level `chain` block: its random generator's seed and `ref_ms`, the reference level the sizzle is calibrated to (the output's 40–1000 Hz band 0.3–1.0 s after a lone BOW hit at velocity 0.9, with the chain's damping on and HIT VARIATION off, before the output gain). Without the block a preset has no chain: the engine builds none and plays bit for bit as before. `tools/set_chain_ref.py --init` adds the block (the seed, from the preset id; `ref_ms` null: no sizzle until measured), `cymbalis_trims --chain-ref` measures `ref_ms` with the plugin's engine, and the second step stores it with a record of the measurement:

```
python tools/set_chain_ref.py resources/presets/stine_flat_ride.bake.json --init
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/stine_flat_ride.bake.json --chain-ref --json chain.json
python tools/set_chain_ref.py resources/presets/stine_flat_ride.bake.json chain.json
```

- **The rebuild rule:** the block is the last step of a preset's bake, after everything that sets its sound: `tools/bake_preset.py`, the tuning block, the trims, the refit (`tools/apply_refit.py`) where the preset has one, the skip thresholds, the doublets block where it has one (20" THIN FLAT RIDE's before its refit), the strike data and its skip threshold where it has one (20" THIN FLAT RIDE's RIM), then the chain block. 20" MEDIUM NOVA RIDE's: `bake_preset.py`, edge v2, bow shoulder v2, the trims, the skip thresholds, then the chain block. A re-bake drops it, as it drops the trims, so add it again (`--init`, then measure). The seed comes from the preset id, so it is the same every time.
- **When to measure again:** `ref_ms` is stored, not recomputed. Measure it again after any change to the bake that moves BOW's low band at velocity 0.9 (a re-bake, new data, a refit, BOW's trim or velocity curve); without that, the sizzle keeps the level it had. 20" THIN FLAT RIDE's bow update (2026-12-05) kept its `ref_ms` (0.000302972): the owner decides by ear. On the new bake `--chain-ref` measures 0.000204 (−1.72 dB; −1.79 dB with the twin lanes), on the bake before it 0.000257 (−0.71 dB). Its refit data versions 4 to 9 (2026-12-06) kept it too: with versions 4 to 6 `--chain-ref` measures 0.000335–0.000336, with versions 7 to 9 0.000204 again. A tuning file applied later (`tools/apply_tuning.py`) leaves the block as it is.
- Every tool that rewrites a bake in place keeps the block, as it keeps `doublets` and `edge_tail`; `tools/apply_tuning.py` writes the chain's eight values into the tuning block and refuses them for a bake without a `chain` block.
- The block's presets are listed in `tools/set_chain_ref.py` (`CHAIN_PRESETS`); `--init` refuses any other.

**Geometry** (2026-12-07; `docs/TUNING.md`, "Spaced stereo (test)"; `docs/PORT_MAP.md`, "SPACED STEREO"). Every bake in `resources/presets/` carries an optional top-level `geometry` block with the cymbal's diameter in inches (`diameter_in`), written in place by `tools/set_geometry.py BAKE.json --diameter-in N` (6 to 30 inches; it checks that nothing else in the bake changes, and run again, it replaces the block where it is). SPACED STEREO, a test switch, spaces its pair of mics by it. The plugin's loader reports the diameter; a bake without the block plays as a 20" cymbal and the loader says so (the archived bakes in `resources/presets/archive/` have none and stay as they are).

- **The sizes:** 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE 20; 22" SWISH and 22" RAVEN MEDIUM-THIN RIDE 22; 24" EXTRA PAPER-THIN RIDE 24; 16" THIN CRASH 16; 18" MEDIUM-THIN CRASH 18; 14" HI HATS 14; 20" 13" 9" PRIMAL STACK's parts as heard, the china's 18, the hats' 14, the chime 8 ("PRIMAL STACK" below); the chime stacks' parts each its chime's size, 9" 6" CHIME STACK's 9 and 6, 10" 7" CHIME STACK's 10 and 7 ("CHIME STACKS" below).
- **The build check:** `tools/pack_bake` refuses a bake in `resources/presets/` without the block, so the build stops ("The compiled-in presets", above).
- **The rebuild rule:** `tools/bake_preset.py` and `tools/bake_hihat.py` write a new bake without it, as they drop the trims, so it is a step after the bake. It sets no sound, so it can come anywhere after the bake; the last step, after the chain block, keeps it with the other in-place steps.
- Every tool that rewrites a bake in place keeps the block, as it keeps `doublets`, `edge_tail` and `chain`: `tools/apply_tuning.py`, `tools/set_level_trims.py`, `tools/set_skip_thresholds.py`, `tools/apply_refit.py`, `tools/add_doublets_data.py`, `tools/add_strike_data.py`, `tools/set_chain_ref.py`, `tools/apply_nova_edge_v2.py` and `tools/apply_nova_bow_shoulder_v2.py` read the whole bake and write it back with its other keys (checked: run again on copies of today's bakes, `tools/apply_refit.py`, `tools/add_doublets_data.py` and `tools/add_strike_data.py` leave the block as it is, in its place).

```
python tools/set_geometry.py resources/presets/nova_ride.bake.json --diameter-in 20
python tools/set_geometry.py resources/presets/stine_flat_ride.bake.json --diameter-in 20
python tools/set_geometry.py resources/presets/hammered_thin_ride.bake.json --diameter-in 20
python tools/set_geometry.py resources/presets/swish.bake.json --diameter-in 22
python tools/set_geometry.py resources/presets/raven.bake.json --diameter-in 22
python tools/set_geometry.py resources/presets/paperthin.bake.json --diameter-in 24
python tools/set_geometry.py resources/presets/azcrash.bake.json --diameter-in 16
python tools/set_geometry.py resources/presets/crash18.bake.json --diameter-in 18
python tools/set_geometry.py resources/presets/hihat.bake.json --diameter-in 14
```

**PRIMAL STACK** (2026-12-12; `docs/PORT_MAP.md`, live-engine decisions 38 to 42 and "PRIMAL STACK"; `docs/BASELINE_MANIFEST.md`, "PRIMAL STACK"). 20" 13" 9" PRIMAL STACK is made of three parts, one per piece, each a bake of its own: `resources/presets/primal_stack_<part>.bake.json` for `china`, `hats` and `chime` (`docs/INSTRUMENT.md` section 1.5). Until 2026-12-14 (decision 42) it had five, the china and the hats two each (`china_tip`, `china_edge`, `hats_tip`, `hats_edge`). Their base bakes, `presets/primal_stack/base/`, are still five: locked files from the project session, one per captured row, built outside the repo from captures and recordings that are not in it, so `tools/bake_preset.py` cannot remake them. The three bakes are made in this order:

1. **Copy** the five base bakes: `presets/primal_stack/base/primal_stack_<part>.bake.json` to a work folder (they are intermediates: only the three bakes the build ends with are in `resources/presets/`).
2. **The rows data:** `tools/add_stack_rows.py` with `presets/primal_stack/data/primal_stack_rows.json` and the five bakes, all in one run (below). It writes each part's `stack` block, each played entry's `stack_row` block (round-robin captures with their gains, mode share and noise, or a row gain) and the piece's `pitch_semitones` and `noise_level_db` into the tuning block. It checks the data and that nothing else in the bake changes, and refuses a bake that already has a `stack` block, so it runs once, on fresh copies.
3. **One part per piece:** `tools/merge_stack_part.py` merges each piece's TIP part into its EDGE part (decision 42): `primal_stack_china` from `china_tip` and `china_edge`, `primal_stack_hats` from `hats_tip` and `hats_edge`. The output is the EDGE part's bake with one entry more, `TIP`, a copy of the TIP part's `EDGE` entry with that part's `edge_npz` as its own envelope data. It refuses parts whose mode banks are not index-aligned, whose whole tuning values differ, or that it has merged already (`docs/PORT_MAP.md`, "PRIMAL STACK", "The data"). The chime is one part already.
4. **No level trims.** The rows' gains carry the levels: the bakes have no `level_trim` (`docs/PORT_MAP.md`, live-engine decision 38). Never run `tools/set_level_trims.py` on them.
5. **The skip thresholds**, measured as for any preset, with the rows data in place, on the three bakes (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry of each bake, the builder's BELL and BOW, which play nowhere, included).
6. **The geometry block** as heard (`tools/set_geometry.py`): the china 18", the hats 14", the chime 8". SPACED STEREO uses them. The drawing's 20" / 13" / 9" (part 2) changes no sound.

```
W=build/primal_stack_parts && mkdir -p $W
for p in china_tip china_edge hats_tip hats_edge chime; do
  cp presets/primal_stack/base/primal_stack_$p.bake.json $W/
done
python tools/add_stack_rows.py presets/primal_stack/data/primal_stack_rows.json \
    $W/primal_stack_china_tip.bake.json $W/primal_stack_china_edge.bake.json \
    $W/primal_stack_hats_tip.bake.json $W/primal_stack_hats_edge.bake.json \
    $W/primal_stack_chime.bake.json
python tools/merge_stack_part.py $W/primal_stack_china_tip.bake.json $W/primal_stack_china_edge.bake.json \
    resources/presets/primal_stack_china.bake.json --piece china
python tools/merge_stack_part.py $W/primal_stack_hats_tip.bake.json $W/primal_stack_hats_edge.bake.json \
    resources/presets/primal_stack_hats.bake.json --piece hats
cp $W/primal_stack_chime.bake.json resources/presets/
for p in china hats chime; do
  build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/primal_stack_$p.bake.json --skip-thresholds --json skip_$p.json
  python tools/set_skip_thresholds.py resources/presets/primal_stack_$p.bake.json skip_$p.json
done
python tools/set_geometry.py resources/presets/primal_stack_china.bake.json --diameter-in 18
python tools/set_geometry.py resources/presets/primal_stack_hats.bake.json --diameter-in 14
python tools/set_geometry.py resources/presets/primal_stack_chime.bake.json --diameter-in 8
```

- **Packing:** each part is packed by `tools/pack_bake` and compiled in as the other bakes are (`primal_stack_<part>.bake.pack`); the unpack check covers all three. Packed, the three are 1,133,102 bytes (the five before decision 42: 1,421,586).
- **Tuning:** `tools/apply_tuning.py` writes the preset's one tuning file into the three bakes (`--bakes resources/presets`; `docs/TUNING.md`, "Presets made of parts"); a file saved with the five parts applies the same. The tools that rewrite a bake in place keep the `stack` and `stack_row` blocks and the `TIP` entry's envelope data.
- **Checked** (2026-12-14): these steps from the base bakes give the three bakes in `resources/presets/` byte for byte. Before decision 42 (`docs/PORT_MAP.md`, "PRIMAL STACK", check 1): the five bakes' `stack` and `stack_row` blocks were those of a fresh `tools/add_stack_rows.py` run, and each bake without them was its base bake but for the skip thresholds and the geometry block's `set_by`.

**CHIME STACKS** (2026-12-13; `docs/PORT_MAP.md`, "CHIME STACKS"; `docs/BASELINE_MANIFEST.md`, "CHIME STACKS"). 9" 6" CHIME STACK and 10" 7" CHIME STACK are made of two parts each, one per chime: `resources/presets/chime_stack_9_6_<part>.bake.json` for `chime_9` and `chime_6`, `resources/presets/chime_stack_10_7_<part>.bake.json` for `chime_10` and `chime_7`. Their base bakes are locked files from the project session: the 6", 10" and 7" chimes' in `presets/chime_stack_9_6/base/` and `presets/chime_stack_10_7/base/`, derived from PRIMAL STACK's chime outside the repo; the 9" chime has none of its own and is PRIMAL STACK's chime base bake, `presets/primal_stack/base/primal_stack_chime.bake.json`. Each part's bake is made as PRIMAL STACK's are, with the geometry block before the skip thresholds; since 2026-12-14 the 9" part's full bake is made in a work folder and committed as a part delta ("Part deltas" above):

1. **Copy** the base bake to `resources/presets/`, the 9" part's under its own name to the work folder: `presets/primal_stack/base/primal_stack_chime.bake.json` to `build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json`.
2. **The rows data:** `tools/add_stack_rows.py` with the preset's rows data (`presets/<preset>/data/<preset>_rows.json`) and its two bakes, one run per preset. The rows data names each part's base bake and its MD5 (the 9" part's is PRIMAL STACK's); the tool takes the part from the bake's file name, `<preset>_<part>`. As for PRIMAL STACK, it runs once, on fresh copies.
3. **No level trims.** The rows' gains carry the levels (`docs/PORT_MAP.md`, "CHIME STACKS", "Rows").
4. **The geometry block,** each chime its own size: `chime_9` 9", `chime_6` 6", `chime_10` 10", `chime_7` 7". The base bakes carry the scratch build's 8"; SPACED STEREO is on by default and spaces its mics by the size, so it is set before the skip thresholds are measured. PRIMAL STACK's chime stays at 8".
5. **The skip thresholds,** measured with the rows data and the geometry in place (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry of each bake, the builder's BELL, BOW and EDGE, which play nowhere, included).
6. **The 9" part delta:** `tools/make_part_delta.py` with the 9" part's full bake and PRIMAL STACK's chime bake, `resources/presets/primal_stack_chime.bake.json` (built first, "PRIMAL STACK" above), writes `resources/presets/chime_stack_9_6_chime_9.bake.json`: `replace` holds the geometry and `stack` blocks, `entries` the skip thresholds of all five entries and the rows of CTIP and CEDGE. Until 2026-12-14 the full bake was committed there (955,012 bytes, MD5 `979f9e78433114c96de727cc149b1422`).

```
mkdir -p build/chime_stack_parts
cp presets/primal_stack/base/primal_stack_chime.bake.json build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json
cp presets/chime_stack_9_6/base/chime_stack_9_6_chime_6.bake.json resources/presets/
cp presets/chime_stack_10_7/base/chime_stack_10_7_chime_10.bake.json resources/presets/
cp presets/chime_stack_10_7/base/chime_stack_10_7_chime_7.bake.json resources/presets/
python tools/add_stack_rows.py presets/chime_stack_9_6/data/chime_stack_9_6_rows.json \
    build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json resources/presets/chime_stack_9_6_chime_6.bake.json
python tools/add_stack_rows.py presets/chime_stack_10_7/data/chime_stack_10_7_rows.json \
    resources/presets/chime_stack_10_7_chime_10.bake.json resources/presets/chime_stack_10_7_chime_7.bake.json
python tools/set_geometry.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json --diameter-in 9
python tools/set_geometry.py resources/presets/chime_stack_9_6_chime_6.bake.json --diameter-in 6
python tools/set_geometry.py resources/presets/chime_stack_10_7_chime_10.bake.json --diameter-in 10
python tools/set_geometry.py resources/presets/chime_stack_10_7_chime_7.bake.json --diameter-in 7
for b in build/chime_stack_parts/chime_stack_9_6_chime_9 resources/presets/chime_stack_9_6_chime_6 \
         resources/presets/chime_stack_10_7_chime_10 resources/presets/chime_stack_10_7_chime_7; do
  build/tools/cymbalis_trims/cymbalis_trims --bake $b.bake.json --skip-thresholds --json skip_$(basename $b).json
  python tools/set_skip_thresholds.py $b.bake.json skip_$(basename $b).json
done
python tools/make_part_delta.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json \
    resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_9_6_chime_9.bake.json
```

- **Checked** (`docs/PORT_MAP.md`, "CHIME STACKS", check 2): after step 4 the four bakes have the project session's MD5s; the `stack` and `stack_row` blocks are those of a fresh `tools/add_stack_rows.py` run, and each bake without them is its base bake but for the skip thresholds, the geometry block and `pitch_semitones` 0 in its tuning block.
- **Checked** (2026-12-14): these steps from the base bakes give the 9" part's full bake as committed until then (MD5 `979f9e78…`), the committed delta byte for byte, and the other three bakes as committed. The delta resolves to that full bake, every value bit for bit and the keys in order, in the plugin's loader and in `tools/make_part_delta.py`; every CHIME STACK case of the processor identity tool plays bit for bit as before.
- **Packing and tuning** as PRIMAL STACK's: each part packed and compiled in (`<preset>_<part>.bake.pack`, 757,629 bytes for the four since 2026-12-14, the 9" part's 1,402 as a delta; 994,276 before, its 238,049 in full), the unpack check covering them; `tools/apply_tuning.py --bakes resources/presets` writes a preset's one tuning file into its two bakes (`docs/TUNING.md`, "Presets made of parts").

A new preset gets its tuning block (the output gain below, and any velocity curve) before its trims are measured: the trims tool measures the reference, Nova, with its −11 dB, so a bake without it would come out 11 dB too quiet once the block is added (Raven, `docs/PORT_MAP.md`, "Raven"; Paper Thin, "Extra Paper Thin Ride 24""; Crash 16, "Crash 16""; Stine, "Stine Flat Ride"; Crash 18, "Crash 18"").

The tuning block also holds EDGE VOICE FROM BOW (`edge_voice_from_bow`, `docs/TUNING.md`), which changes an edge strike's level, and 22" SWISH's edge click and attack, so EDGE is measured with them in place. SMOKE FLAT RIDE was at 0 % (Kris, 2026-10-31), and its bake was main's, unchanged. 20" THIN FLAT RIDE's block does not hold the value, so it starts at 0 %, and its EDGE trim was measured that way. 22" SWISH's EDGE trim was left as it was (measured again it would be −3.88 dB instead of −3.44, under 1 dB). A new value in the block calls for EDGE to be measured again.

Every preset's tuning block also switches HIT VARIATION on (`hit_variation`, with the default spreads, 2026-10-31; `docs/TUNING.md`, "Hit variation"), which moves each strike's position and velocity a little. A trim is the level at the slot's own position, so `tools/cymbalis_trims` switches HIT VARIATION off while it measures, and the trims did not change. On average over many strikes the variation leaves the rows within 0.3 dB of their trims, except the bell rows, which it makes louder: NOVA's BELL2 +1.8 dB and BELL +1.0 dB, 22" RAVEN MEDIUM-THIN RIDE's +0.75 dB.

**Headroom (2026-10-25).** The trims match single hits to Nova's BOW (tip) with no headroom, and hits add up while the cymbal rings, so a host's master clipped in normal playing. Every preset therefore has the same cymbal output gain, −11 dB (`output_gain_db` in its tuning block, set with `tools/apply_tuning.py`); the trims, velocity curves and everything else are unchanged. 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH, added later (2026-10-27, 2026-11-21, 2026-11-22 and 2026-11-29), have the same −11 dB; they are not in the table below. 20" THIN FLAT RIDE (2026-11-23), which took SMOKE FLAT RIDE's place, has the same −11 dB; its row was measured the same way when it was added, with HIT VARIATION on as baked, the 16 phase sequences made by playing 0 to 15 silent strikes first. SMOKE FLAT RIDE's row stays as it was measured. Measured in memory through the plugin at 44.1 kHz, Volume 0 dB, velocity 1.0, with a stress pattern (8 s of BOW (tip) eighth notes at 120 BPM with EDGE on every beat 1, then 4 s of EDGE alone on every quarter note), first run after loading:

| Preset | Stress peak before | After −11 dB | Worst of 16 phase sequences, after | Loudest single hit (worst of 128), before → after |
|---|---|---|---|---|
| 20" MEDIUM NOVA RIDE | −1.2 dBFS | −12.2 dBFS | −12.2 dBFS | +1.6 → −9.4 dBFS (BELL2) |
| SMOKE FLAT RIDE | +4.2 dBFS | −6.8 dBFS | −6.8 dBFS | +0.2 → −10.8 dBFS (BOW, CENTER and their shoulders) |
| 20" THIN FLAT RIDE | +4.7 dBFS | −6.3 dBFS | −6.2 dBFS | −1.3 → −12.3 dBFS (BOW, CENTER and their shoulders) |
| 20" PAPER-THIN RIDE | +5.1 dBFS | −6.0 dBFS | −2.2 dBFS | +1.9 → −9.1 dBFS (EDGE) |
| 22" SWISH | +7.4 dBFS | −3.6 dBFS | −3.0 dBFS | +3.6 → −7.4 dBFS (BOW tip: 1.51 → 0.43) |

−11 dB is the offset that puts the loudest stress peak (Swish, +7.35 dBFS) at −3 dBFS (−10.35 dB), rounded down to a whole dB. Each strike draws its own random phases, so a peak varies from run to run; Hammered Thin Ride's varies most. `tools/cymbalis_trims` measures with the bake's tuning block, output gain included. Its RMS matching is unaffected, since every preset has the same gain, but its peak limit now applies after the −11 dB, hence 0.25365 (0.9 × 10^(−11/20)) in the commands above, which gives the same trims as 0.9 did before.

## The compiled-in fonts

The plugin carries its fonts in its binary data (`CYMBALIS_RESOURCES` in `CMakeLists.txt`); each font's licence file stays next to it in `resources/ui/`.

| Font | File | Use | Licence |
|---|---|---|---|
| Carlito Regular | `resources/ui/Carlito-Regular.ttf` | All drawn text, standing in for Calibri Light (`docs/UI_SPEC.md` section 1) | SIL Open Font License 1.1 (`Carlito-OFL.txt`) |
| Pinyon Script Regular, Version 1.008 (Google Fonts release) | `resources/ui/PinyonScript-Regular.ttf` (148,956 bytes) | The DHammers logo (`docs/UI_SPEC.md` section 4), since 2026-11-17 | SIL Open Font License 1.1 (`PinyonScript-OFL.txt`) |

The OFL allows embedding the fonts in the plugin and distributing them with it; the fonts themselves may not be sold on their own. Pinyon Script adds about 150 KB to the plugin. Calibri Light (`resources/ui/calibril.ttf`) is compiled in too, and used for the text, when the file exists; it is not in the repository.

## Installing a CI build

1. Unzip.
2. Move `Cymbalis.vst3` to `~/Library/Audio/Plug-Ins/VST3/` and `Cymbalis.component` to `~/Library/Audio/Plug-Ins/Components/`.
3. Clear the download quarantine flag once per build, because the builds are not notarized yet:

   ```
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/VST3/Cymbalis.vst3
   xattr -dr com.apple.quarantine ~/Library/Audio/Plug-Ins/Components/Cymbalis.component
   ```

4. Rescan plugins in your DAW. For Logic, you may need to run `killall -9 AudioComponentRegistrar` first.

## Local build (Mac)

```
export MACOSX_DEPLOYMENT_TARGET=11.0
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_OSX_ARCHITECTURES="arm64;x86_64"
cmake --build build --target Cymbalis_VST3 Cymbalis_AU
```

`MACOSX_DEPLOYMENT_TARGET=11.0` is needed with Xcode 16 or later (macOS 15 SDK or later) for JUCE's juceaide, as in CI (see "The runner and Xcode"); it makes no difference with Xcode 15. Start from a new build directory if one was configured without it.

The CMake option `CYMBALIS_WITH_TUNING` (ON by default) builds the tuning code in: the TUNING page (its tab in the editor's left column), live tuning, tuning files and tuning in the session. `-DCYMBALIS_WITH_TUNING=OFF` builds a lean Cymbalis without any of it, under the same identity. It plays the same bakes the same way; tuning stored in a session is ignored when it loads one and is not saved with it. CI builds only the full plugin.

## Plugin identity

| Field | Value |
|---|---|
| Company | DHammers |
| Product name | Cymbalis |
| Manufacturer code | `Dham` |
| Plugin code | `Cymb` |
| Bundle ID | `com.dhammers.cymbalis` |

These values are set in `CMakeLists.txt`. Changing a code changes the plugin ID that DAWs store.
