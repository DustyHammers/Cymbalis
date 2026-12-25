# Builds and installation

Cymbalis is proprietary: see `LICENSE` at the repo root, which also lists the third-party components and where their licences are (Kris, 2026-11-24).

## Builds

Every push to `main` and every pull request runs **Actions → Build macOS (VST3 + AU)**. Since 2026-11-26 the long tests in it run only on request or on a release tag ("What CI runs" below). It builds one plugin, **Cymbalis**, with everything: the editor, with its CYMBAL and TUNING pages (the TUNING tab shows the tuning panel, `docs/TUNING.md`). It produces:

- Universal binaries (Apple Silicon + Intel), minimum macOS 11: the build fails if either slice of the VST3 or the AU has another minimum (`LC_BUILD_VERSION` minos)
- JUCE 7.0.12, built on GitHub's `macos-15` runner with Xcode 16.4 (macOS 15.5 SDK), pinned (see "The runner and Xcode" below)
- No "Made with JUCE" splash screen: the plugin is built with `JUCE_DISPLAY_SPLASH_SCREEN=0` (`target_compile_definitions` of the plugin target in `CMakeLists.txt`, public, so it reaches the JUCE modules compiled into it, as `JUCE_WEB_BROWSER=0` does). JUCE 7 allows this only under a licence that permits it; Kris has confirmed his does (2026-11-23). Nothing else about JUCE changes: the version stays 7.0.12, and nothing reports app usage (JUCE 7.0.12 has no `JUCE_REPORT_APP_USAGE` setting; the build never set one). The splash hides itself from accessibility, so the mouse test cannot see it; instead the build fails unless every compile of the plugin's `juce_gui_basics` (the splash) and `juce_audio_processors` (the editor that puts it up) carries the flag
- The Intel slice capped at SSE4.1, and the build fails if any AVX instructions appear
- Validation with pluginval (VST3) and auval (AU, native and under Rosetta; the step installs Rosetta if the runner lacks it)
- An editor mouse test in an AU and a VST3 host (`tools/cymbalis_uitest`; on request only, "What CI runs" below): a new instance's editor must open at its opening size (1104×736, smaller on a small display such as the runner's, `docs/UI_SPEC.md` section 2); real mouse events change the MIDI channel, notes, a stick, the preset and a stick of that preset, checked in the plugin's saved state, and the scroll wheel over the knobs and boxes must change nothing; on 14" HI HATS, its Blend Position controls must be hidden (and shown again on 16" THIN CRASH), MIDI notes 42 and 46 and the pedal CC played into the plugin through the host must sound (an open hit ringing on, a FOOT when the pedal closes), the hats and the pedal drawing must follow the pedal CC (their accessibility descriptions give their opening), also with MIDI CHANNEL 16 and the CC sent on channel 1, as a keyboard's controller (the pedal CC, CC 4 by default since 2026-12-22, is read on every channel), where a sweep from closed to open and back must play one FOOT, on the close; a BOW hit with the pedal closed and one with it open must swing the top cymbal at 15 % and all of its wobble, the bottom cymbal not at all (the hats' last frame, through their accessibility description), a pedal CC picked in the PEDAL box (below BOW2 since 2026-11-29) must be saved, and restored with the state, its five rows (2026-11-29) must take their stick choices and notes and BELL's note must sound, MIDI learn on BELL2 and BOW2 must set their notes and both must sound, a session saved before the five rows must reopen with BOW on TIP and the new rows at their defaults, and its TUNING page must show the values that act on it and hide the others (its own values moved with the mouse, the foot splash's SPLASH WINDOW and SPLASH REOPEN among them, and NOVA SHOULDER PROFILE on its bell_shoulder and bow_shoulder, must be saved in a tuning file and loaded back); DOUBLETS must show once per articulation on 24" EXTRA PAPER-THIN RIDE, 20" PAPER-THIN RIDE and 20" THIN FLAT RIDE and nowhere on 18" MEDIUM-THIN CRASH, 20" MEDIUM NOVA RIDE or 14" HI HATS, a value set on 20" THIN FLAT RIDE's first articulation must reach the saved state on that articulation only and be saved in a tuning file and loaded back, and that file without DOUBLETS (a file from before it) must load with every DOUBLETS at 0 % and leave no `doublets_pct` in the saved state but a 0 on the bow, whose bake has it at 100 % (since 2026-12-05); on 20" THIN FLAT RIDE's CYMBAL page (since 2026-12-05) its rows must sit where `docs/UI_SPEC.md` section 3 puts them (five since 2026-12-19: CENTER, BOW, BOW2, RIM, EDGE; six 64 apart until then), RIM's note box must show 65 on a new instance (67 until 2026-12-07) and go to NONE and back with RESET DEFAULT, a click on RIM's stick box (SHOULDER, fixed, since 2026-12-07; a dash until then) must open nothing and save no stick, BOW2's stick box in its place (CENTER2's in its six-row place until 2026-12-19) must take TIP and SHOULDER, and note 65 through the host must sound (the rim strike); its TUNING page must name RIM in the whole-cymbal labels that act on it ("Bow brightness vs velocity (tau_ref): BOW, CENTER, BOW_SHOULDER, CENTER_SHOULDER, RIM"); dragging, double-clicking and automating LEVEL and PAN, the two Blend Position controls on the blend cross-section (dragged along their travel, found for the preset's shape; knobs until 2026-12-19), and the VELOCITY MAP window's VELOCITY SENSITIVITY slider (a knob until 2026-12-19; the window opened with its button), must move its parameter and the value the control shows (its accessibility value), which it is drawn from (`docs/UI_SPEC.md` sections 6 and 12); then a real click on the TUNING tab must show the TUNING page (its panel in the page area, the knobs hidden, the page saved in the session), the wheel over the panel's sliders and numeric boxes must change nothing, 20" THIN FLAT RIDE chosen in the CYMBAL box on that page must show in the panel, a session saved on the page must reopen on it (VST3), the editor resized from the host must keep the panel's text size and fit it to the page area (VST3: in the AU host such a resize does not reach the plugin's editor), and a click on the CYMBAL tab must show the CYMBAL page again (on 16" THIN CRASH and on 14" HI HATS); last, on the CYMBAL page, the editor's resizer dragged far in and far out must stop at 960×640 and 1536×1024, keeping 3:2 in between, and a session saved at another size must reopen at it (VST3; JUCE's AU wrapper hands back the old editor on a quick reopen). Until 2026-11-24 the panel was a Tuning window that opened below the editor's top right and, on a screen as narrow as the `macos-15` runner's, covered the editor's CYMBAL box; JUCE ignores a click where another window is in front, as it would a user's, so the test moved the window aside before each such click (it still moves any window of its own that covers a click). The log gives the editor's and the screen's size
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
  - the instrument layer without JUCE (since 2026-12-08; `docs/INSTRUMENT.md`): a build of its own with `CYMBALIS_BUILD_PLUGIN=OFF`, both slices, which fails if it fetches JUCE, then `cymbalis_instrument_test` (a few seconds): every preset loaded from its packed bake, three cymbals sharing one preset library each bit for bit as alone (on one thread and on a dhpool job pool), the note map and the saved state; then since 2026-12-17 `velmap_test` (well under a second; `docs/VELOCITY_MAP.md`): the shared velocity map's header against Modalis's copy at `8b988e5`, bit for bit, and the ranges as settings;
  - the cymbal page with a fake owner (`CymbalPageTest`, a few seconds; since 2026-12-09, `docs/CYMBAL_PAGE.md` section 8): its groups built against a fake model, placed in a layout of their own and drawn off screen on every preset, with nothing of Cymbalis's shell compiled in; no images are written;
  - the packed presets unpacked the same without JUCE (`CymbalisUnpackCheck`, about two seconds): every packed preset, and damaged copies of each, through the layer's unpack and the JUCE one, the same tree bit for bit or the same error text; since 2026-12-15 also every bake's lock as the plugin computes it against `tools/bake_lock.py`'s (`--locks`; "Part deltas" above);
  - the edge ring check (`tools/cymbalis_edgering`, a few seconds; `docs/PORT_MAP.md`, "An envelope strike keeps its ring when another strike follows"; the wander, LF and MF scales held, and a band judged only above the silence floor);
  - the edge attack check (`tools/cymbalis_edgeclick`, about 15 seconds; `docs/PORT_MAP.md`, "An envelope strike's contact plays at its envelope level"), on EDGE and on any slot with envelope data of its own (20" MEDIUM NOVA RIDE's BOW2);
  - the brightness unit test (`tools/cymbalis_brightness`, well under a second; `docs/PORT_MAP.md`, live-engine decision 26): below velocity 0.3 brightness never raises a mode above its gain at the 0.3 tilt, and at 0.3 and above it is the old law, bit for bit;
  - the CPU benchmark (about 2 minutes, about 3 with the sizzle chain's runs: the six presets with a chain, with it on, `--chain`; since 2026-12-20 the two parts with a jingle ring with it on, `--jingles` (PRIMAL STACK's china and hats, at 44.1, 48 and 96 kHz / 256; `docs/PORT_MAP.md`, "JINGLE RING", "Cost"); all with FIXED PHASES and SPACED STEREO as the bakes have them, on by default since 2026-12-08; about two minutes more with both off, the old behaviour: every preset, `--switches-off`, and the six with the chain on; and since 2026-12-08 about a minute and a half more with HIT VARIATION's stick scatter and brightness spread at STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct: every preset, `--hit-scatter 1 --brightness-spread 1`, and the six with the chain on; at 44.1 and 96 kHz / 256; and since 2026-12-12 20" 13" 9" PRIMAL STACK, its three parts (five until 2026-12-14) in a dense stack pattern at 100 BPM, with its noise layer and without it, `--stack resources/presets` and `--no-noise`, at 44.1, 48 and 96 kHz / 256 (both 2.4 minutes on the Linux build machine), each printing the whole preset and each part, `docs/PORT_MAP.md`, "PRIMAL STACK", "Cost"; and since 2026-12-13 9" 6" CHIME STACK and 10" 7" CHIME STACK, each its two parts with its four rows in turn on eighth notes at 100 BPM, `--stack resources/presets --preset chime_stack_9_6` and `--preset chime_stack_10_7`, at 44.1, 48 and 96 kHz / 256 (they have no noise layer; 15 seconds each on the Linux build machine), `docs/PORT_MAP.md`, "CHIME STACKS", "Cost"; and since 2026-12-15 10" SPLASH, 8" SPLASH and 6" SPLASH, each its delta resolved against 16" THIN CRASH's bake, every slot playing, `--bake resources/presets/splash_<d>.bake.json`, at 44.1, 48 and 96 kHz / 256, `docs/PORT_MAP.md`, "SPLASHES", "Cost"; and since 2026-12-15 18" CHINA LOW, its delta resolved against 22" SWISH's bake, every slot playing, `--bake resources/presets/china_18_low.bake.json`, at 44.1, 48 and 96 kHz / 256, `docs/PORT_MAP.md`, "18" CHINA LOW", "Cost"; and since 2026-12-16 18" THIN DARK CRASH, every slot playing, `--bake resources/presets/thin_dark_crash_18.bake.json`, at 44.1, 48 and 96 kHz / 256, `docs/PORT_MAP.md`, "18" THIN DARK CRASH", "Cost"; and since 2026-12-19 15" RAVEN HIHATS (its delta resolved against 14" HI HATS' bake until 2026-12-25, its own bake since), every slot playing, `--bake resources/presets/raven_hihats_15.bake.json`, at 44.1, 48 and 96 kHz / 256, `docs/PORT_MAP.md`, "15" RAVEN HIHATS", "Cost"; the 3× real-time check in `CLAUDE.md`);
  - the sizzle chain off, its reduced set (`CymbalisChainOff`: 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE at 48 kHz, 512-sample blocks, HIT VARIATION on; 66 cases, about two minutes on the Linux build machine, as case D's no-chain controls run on all three since the bounce damping; `docs/PORT_MAP.md`, "Sizzle chain", "Off is off");
  - the bundle checks: both architectures, minimum macOS 11.0, no AVX in the Intel slice, the JUCE splash screen off;
  - ad-hoc code signing;
  - pluginval and auval (native and Rosetta);
  - the two zips, packaged and uploaded as before.
- **Every pull request and every manual run** (not a push to `main`, which would compare main with itself), in a job of its own (`processor-identity`), once with the TUNING page and once without, each on its own runner alongside the build job, arm64 only: **the processor identity check** (since 2026-12-08; `tools/cymbalis_identity/processor/run.sh`, `docs/INSTRUMENT.md` section 8). It builds Cymbalis's processor at `main` and at the pull request as two programs with the same driver, plays the same scripted sessions through `processBlock`, loads `main`'s saved sessions, and fails unless both print the same hash per case: every output sample's bits, what the editor reads, and the saved session (without what it holds for a preset the pull request adds; `docs/INSTRUMENT.md` section 8). The reduced set (44.1 kHz at 37- and 4096-sample blocks, 96 kHz at 128; 117 cases with the TUNING page, 99 without, since 2026-12-15) on every run; the full set (44.1 and 96 kHz, blocks of 1, 37, 64, 128 and 4096) with "full tests". Printed to the log and the job summary.
- **The test tools are still built every time** (`dhpool_selftest`, `CymbalisUiTest`, the bench, `CymbalisChainOff`, `CymbalPageTest`), so a broken one is still a build error. They compile alongside the plugin and finish before its link, so they add well under a minute to the build (2.3–2.8 minutes in all with the compiler cache).
- **On request only, or on a `v*` release tag:**
  - the job pool self-test (dhpool);
  - the engine block times in dense playing (about 11 minutes; more with the sizzle chain's cases, the six presets with it on, `--dense --chain`, and with HIT VARIATION's stick scatter and brightness spread, every preset at 44.1 kHz / 128 with STICK SCATTER 1.00 in and BRIGHTNESS SPREAD 1 dB/oct, one run each, whose `strike()` times against the first table's are the scatter's cost per strike; `docs/PORT_MAP.md`, live-engine decision 37);
  - the kit benchmark (about 14 minutes);
  - the editor mouse test (about 7 minutes; with the sizzle chain's steps: its switch and two values on 20" THIN FLAT RIDE, in the session and a tuning file, and none on 14" HI HATS; since 2026-12-05 20" THIN FLAT RIDE's RIM row, `stinerim`; and since 2026-12-08 HIT VARIATION's STICK SCATTER, PLATE THICKNESS and BRIGHTNESS SPREAD rows on 20" MEDIUM NOVA RIDE and 14" HI HATS, each clicked and the three keys in the next saved tuning file, `hitscatter`; since 2026-12-15 10" SPLASH, 8" SPLASH and 6" SPLASH chosen in the CYMBAL box's list, of 32-unit rows, and 10" SPLASH's EDGE VOICE FROM BOW moved and its tuning saved and loaded back, `splash10`, `splash8` and `splash6`: 113 steps; VELOCITY RANGE's row on 20" MEDIUM NOVA RIDE's first articulation set, saved and loaded back, `velrange`: 114; and 18" CHINA LOW chosen in the list, its sixteenth row, `china`: 115 steps; and 18" THIN DARK CRASH chosen there, its seventeenth row, `thindark`: 116 steps);
  - the hit display timing (about 9 minutes; about 1.5 more with the six presets with a sizzle chain, the chain on and its beads drawn; since 2026-12-15 also with 10" SPLASH, 8" SPLASH, 6" SPLASH and 18" CHINA LOW, and since 2026-12-16 18" THIN DARK CRASH);
  - the sizzle chain off, its full set (93 configurations, 2,046 cases: the bakes' switches, FIXED PHASES and SPACED STEREO on since 2026-12-08, and at 48 kHz / 512 each of ZERO START, MERGE FADE and DOUBLETS 100 % on and FIXED PHASES and SPACED STEREO off, the old behaviour; 87 and 1,914 took 26 minutes on the Linux build machine's 4 cores), in a job of its own (`chain-off-full`) on its own runner alongside the build job, which it would otherwise take past its 90-minute limit;
  - the NOVA RIDE bow shoulder v2 check (`tools/cymbalis_identity/run.sh --nova-bow-shoulder-v2` against the commit before live-engine decision 25, about 3 minutes on the Linux build machine; `docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2").

  Their steps and timeouts are as they were; only when they run has changed (`if:` on each: a manual run with `full_tests`, or a `v*` tag). The sizzle chain's additions raised two timeouts: the dense block times to 18 minutes, the hit display timing to 15. The bounce damping raised the build job's own, 60 → 75 minutes: with `full_tests` it took 59.9 minutes on the chain's first run, and its reduced off-is-off set now takes about a minute more. 18" CHINA LOW's pull request raised it again, 75 → 90 minutes: its `full_tests` run (2026-12-16) reached 75 minutes in the hit display timing, with the build 13.0 minutes (the compiler cache cold after `Tuning.h` changed; 3.1 with it) and the CPU benchmark 11.8 (the china's three runs); 10" SPLASH's had taken 66.6 minutes in all, the CPU benchmark 8.8 and the hit display timing 11.8.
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

The plugin plays twenty presets: eight baked from the Python engine's data with NL off; 14" HI HATS, baked from its captures by its own tool (it is not a V19 preset); since 2026-12-12, 20" 13" 9" PRIMAL STACK, made of three parts' bakes from the project session (five until 2026-12-14) ("PRIMAL STACK" below); and since 2026-12-13, 9" 6" CHIME STACK and 10" 7" CHIME STACK, two parts' bakes each ("CHIME STACKS" below; since 2026-12-14 each a part delta of PRIMAL STACK's chime bake, the 6", 10" and 7" chimes' derived from it at load, "Part deltas" below); and since 2026-12-15, 10" SPLASH, 8" SPLASH and 6" SPLASH, each one bake that is a delta of 16" THIN CRASH's bake, derived from it at load by the splash rule ("SPLASHES" and "Part deltas" below); and since 2026-12-15, 18" CHINA LOW, one bake that is a delta of 22" SWISH's bake, derived from it at load by the china rule ("18" CHINA LOW" and "Part deltas" below); and since 2026-12-16, 18" THIN DARK CRASH, one bake built outside the repo, a copy of its locked base bake ("18" THIN DARK CRASH" below); and since 2026-12-19, 15" RAVEN HIHATS, one bake that was a delta of 14" HI HATS' bake, derived from it at load by the hats rule, and since 2026-12-25 a full hi-hat bake of its own from data derived from 14" THIN DARK HI HATS' ("15" RAVEN HIHATS" below); and since 2026-12-22, 20" HEAVY EARTH RIDE, one bake built outside the repo from 22" RAVEN MEDIUM-THIN RIDE's, its locked base bake with its size, skip thresholds and loudness tables ("20" HEAVY EARTH RIDE" below); and since 2026-12-25, 14" THIN DARK HI HATS, baked from its own hi-hat data (made from the owner's recordings) by the hi-hat's tool ("14" THIN DARK HI HATS" below). Choose one in the CYMBAL box:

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
| 15" RAVEN HIHATS | `resources/presets/raven_hihats_15.bake.json` (since 2026-12-25 a full bake; a delta of `hihat.bake.json` until then) | `presets/raven_hihats_15/from_dark/` (`tools/bake_hihat.py --preset-dir`; "15" RAVEN HIHATS" below) |
| 14" THIN DARK HI HATS | `resources/presets/thin_dark_hihats_14.bake.json` | `presets/thin_dark_hihats_14/` (`tools/bake_hihat.py --preset-dir`; "14" THIN DARK HI HATS" below) |
| 20" 13" 9" PRIMAL STACK | `resources/presets/primal_stack_<part>.bake.json`, three parts (`china`, `hats`, `chime`) | `presets/primal_stack/` (`tools/add_stack_rows.py`, `tools/merge_stack_part.py`; "PRIMAL STACK" below) |
| 9" 6" CHIME STACK | `resources/presets/chime_stack_9_6_<part>.bake.json`, two parts (`chime_9` and `chime_6`, part deltas of `primal_stack_chime.bake.json`, `chime_6` derived at load) | `presets/chime_stack_9_6/` and PRIMAL STACK's chime base bake (`tools/add_stack_rows.py`; "CHIME STACKS" below) |
| 10" 7" CHIME STACK | `resources/presets/chime_stack_10_7_<part>.bake.json`, two parts (`chime_10` and `chime_7`, part deltas of `primal_stack_chime.bake.json`, derived at load) | `presets/chime_stack_10_7/` and PRIMAL STACK's chime base bake (`tools/add_stack_rows.py`; "CHIME STACKS" below) |
| 10" SPLASH | `resources/presets/splash_10.bake.json` (a delta of `azcrash.bake.json`, derived at load) | `presets/splash_10/` and 16" THIN CRASH's bake (`tools/make_part_delta.py --derive-splash`; "SPLASHES" below) |
| 8" SPLASH | `resources/presets/splash_8.bake.json` (the same) | `presets/splash_8/` and 16" THIN CRASH's bake (the same) |
| 6" SPLASH | `resources/presets/splash_6.bake.json` (the same) | `presets/splash_6/` and 16" THIN CRASH's bake (the same) |
| 18" CHINA LOW | `resources/presets/china_18_low.bake.json` (a delta of `swish.bake.json`, derived at load) | `presets/china_18_low/` and 22" SWISH's bake (`tools/make_part_delta.py --derive-china`; "18" CHINA LOW" below) |
| 18" THIN DARK CRASH | `resources/presets/thin_dark_crash_18.bake.json` (its base bake with the owner's tuning of 2026-12-16 applied) | `presets/thin_dark_crash_18/base/` (built outside the repo; "18" THIN DARK CRASH" below) |

The JSON bakes are the source: `tools/bake_preset.py`, `tools/apply_tuning.py` and the tuning files read and write them. The plugin embeds each bake in a packed form instead (in its binary, through BinaryData): when CMake builds the plugin's binary data, `tools/pack_bake` packs every bake into `<build>/presets/<preset>.bake.pack`. A packed bake (`plugin/PackedBake.h`) is the bake's JSON tree in binary, compressed with zlib: every number as its exact double (or int32 where it is exactly one), so the plugin loads exactly the values the JSON gives. It carries a format version and an FNV-1a checksum; a packed preset that does not match them fails to load with a message, like a bake with another format version. The tool checks each packed bake before writing it: it must unpack to the same JSON, bit for bit, and load as a bake, and 20" THIN FLAT RIDE and 22" SWISH must give EDGE VOICE FROM BOW's check values at 100 % (`docs/TUNING.md`), and every bake must have its geometry block ("Geometry" below), or the build stops. Re-baking one of them from new data calls for that table to be updated (in `tools/pack_bake/main.cpp` and the doc). Since 2026-12-08 the plugin unpacks them with the instrument layer (`shared/cymbal/BakeUnpack.h`: the system zlib, no JUCE); `plugin/PackedBake.*` stays for `tools/pack_bake`, which packs with JUCE, and for the check that both unpacks give the same tree ("What CI runs").

**Part deltas** (2026-12-14; `plugin/dsp/PartDelta.h`; `docs/INSTRUMENT.md` section 1.5). A stack part or a preset whose bake is another bake but for a few values, or another bake derived by a rule, is committed as a part delta (the format keeps that name for a delta that is a whole preset): a small file in `resources/presets/` that names its base bake and carries only what differs from it, and the rule. The four chimes of the CHIME STACKS are part deltas of PRIMAL STACK's chime bake, `primal_stack_chime.bake.json` ("CHIME STACKS" below): `chime_9` is that bake with its own geometry and `stack` blocks, rows and skip thresholds (4,073 bytes; 955,012 in full); `chime_6`, `chime_10` and `chime_7` are that bake's chime derived to their size by the chime rule, with their own `preset`, `notes`, geometry and `stack` blocks, rows and skip thresholds (5,979, 5,992 and 5,982 bytes; 958,325, 1,006,639 and 994,041 in full). Since 2026-12-15 the three SPLASHES are whole presets whose bakes are deltas of 16" THIN CRASH's bake, `azcrash.bake.json` ("SPLASHES" below): `splash_10`, `splash_8` and `splash_6` are that bake derived by the splash rule, with their own `preset`, `notes`, geometry and tuning block and every entry's skip threshold and tunable values (64,132, 64,187 and 64,130 bytes; 1,065,939, 1,065,230 and 1,075,343 in full). Since 2026-12-15 too, 18" CHINA LOW is a whole preset whose bake is a delta of 22" SWISH's bake, `swish.bake.json` ("18" CHINA LOW" below): that bake derived by the china rule, with its own `preset`, `notes`, geometry and tuning block and every entry's skip threshold and tunable values (65,864 bytes; 3,757,502 in full).

- **What a delta holds** (format `cymbalis-part-delta`, versions 1 and 2): `base`, the base bake's file name, its `n_modes` and the checksum of its `shared.freq_hz` (`fnv1a64`), which the loader checks, so a delta made for another mode bank refuses to load, and (version 2, optional) the lock on the base, `lock_fnv1a64` (below); `replace`, top-level values that replace the base's, only `preset`, `notes`, `geometry`, `stack` and `tuning`; `entries`, per entry by name, only `stack_row` and `skip_threshold` and (version 2) the entry's tunable values, `calib_scalar`, `level_trim`, `excitation_band_gains_db`, `onset_shift` and `attack_band_gains` (`tools/apply_tuning.py`'s per-entry values and the calibration); `derive` (optional), a rule applied to the base before the values above go in. Each value replaces the base's whole, or is added where the base has none. The base is a full bake in the same folder: no chains of deltas. Anything else, an unknown key, a duplicate key or a null where none may be, is refused with a message naming the file.
- **The rules.** `chime-size` (`docs/PORT_MAP.md`, "CHIME STACKS", "The derivation"): the delta holds its values (the diameter, the reference diameter, the thickness, the shear term, the plate speed and the 20 kHz limit) and the loader computes the chime's arrays from them, in the order of operations of the project session's `derive_chime.py`, so that the frequencies, ring times and drifts are the full bake's bit for bit and `mode_step` to within the last bit of the maths library's `exp`, `cos` and `sin` (`docs/PORT_MAP.md`, "CHIME STACKS", "The derived chimes at load"). `splash` (version 2; 2026-12-15): a smaller, faster cymbal from the base's bank and recorded edge. The delta holds the rule data's eleven values (`f_ratio`, `t_ratio`, `tail_exp`, `env_fade_from_s`, `env_fade_db_s`, `tilt_db_oct`, `tilt_from_hz`, `f_max_hz`, `tip_t60_scale`, `tip_tilt_db_oct`, `tip_pivot_hz`) and its three scatter arrays (`freq_scatter`, `t60_scatter`, `level_scatter_db`, as drawn in the project session, never drawn again) as bake arrays, checked as any bake array; the loader computes the bank, the edge envelopes and the edge tail from them in the order of operations of the project session's `splash_rule_ref.py` (`derive.description` in the delta spells it out). The arrays it computes with `log`, `exp` and `pow` (`t60_s`, `exc_norm`, `edge_weight`, `bell_weight`, `mode_step_re` and `_im`, the edge's `velw` and `envelopes`) are the full bake's to within the last bits of the maths library; every other value bit for bit. A base with added modes, doublets, a hi-hat block, a sizzle chain or an entry with its own modes or envelopes is refused for the rule. `china` (version 2; 2026-12-15; `docs/PORT_MAP.md`, "18" CHINA LOW"): a smaller, higher, faster china from the base's bank and recorded edge, every mode keeping its own edge envelope band. The delta holds the rule data's eight values (`f_ratio`, `t_ratio`, `tail_exp`, `f_max_hz`, `attack`, `peak_search_s`, `env_fade_from_s`, `env_fade_db_s`), its voicing (`voice_gains`, band gains as `[lo_hz, hi_hz, db]`, and `detune`, `[mode index, factor]` pairs) and explosive edge (`explode`, ten values) as the rule data gives them, and its three scatter arrays (`freq_scatter`, `t60_scatter`, `level_scatter_db`, as drawn in the project session, never drawn again) as bake arrays; the loader computes the bank, the edge envelopes and the edge tail from them in the order of operations of the project session's `china_rule_ref.py` (`derive.description` spells it out) and removes the base's sizzle chain block (the china has none; a delta cannot remove a top-level block). The same eight arrays as the splash rule's are the full bake's to within the last bits of the maths library; every other value bit for bit. A base with added modes, doublets, a hi-hat block, an entry with its own modes or envelopes, or edge envelopes of other than 20 bands is refused for the rule; it needs the base's recorded edge.
- **Version 2 and null** (2026-12-15): what version 1 cannot hold, a delta holds as version 2: the entries' tunable values, the lock, the splash, china and hats rules and null. Null means "none": `replace.tuning` null takes the base's tuning block away (the delta's preset has none), and an entry's `skip_threshold` or tunable value null takes that value away from the entry (it has none, where the base's entry has one). Nothing else may be null. A delta of version 1 that holds any of these is refused. `tools/make_part_delta.py` writes version 1 where the delta holds only what version 1 had (the four chime deltas as they are, unchanged) and version 2 otherwise; the plugin and the tools read both.
- **The lock** (`base.lock_fnv1a64`, 2026-12-15): the checksum of what the base bake holds that the delta builds on: FNV-1a 64 over a walk of the base's JSON tree in file order that skips the top-level `generator`, `created_utc`, `python`, `preset`, `notes`, `geometry`, `stack` and `tuning`, and in each entry the values an entry of a delta may carry (above). The walk: each object key as its UTF-8 bytes and a 0 byte; each number as `n` and its double's 8 little-endian bytes; each string as `s`, its UTF-8 bytes and a 0 byte; `t`, `f` and `z` for true, false and null; arrays and objects bracketed by `[` `]` and `{` `}`. Both resolvers compute the base's lock wherever a delta carries one and refuse the delta when it differs: a refit or re-bake of the base stops the build with a message that names the delta and says to rebuild it on purpose (a new full bake from the new base, heard by the owner, then a new delta), instead of silently changing the preset built on it. A re-tune of the base (its tuning block, its entries' tunable values) changes nothing the lock covers and goes through. `tools/bake_lock.py` computes it in Python (the standard library only) and prints every bake's; CI compares that list with the plugin's own value of every packed preset in the unpack check (`CymbalisUnpackCheck --locks`). `tools/make_part_delta.py` writes the lock with the splash, china and hats rules only.
- **A delta that is a whole preset** (2026-12-15): a preset of one bake may have a delta for its bake, as a stack part may; the instrument layer resolves any packed delta against its base's packed bake by name, for a preset of one bake as for a part, and the preset then loads, plays and tunes as any preset. With the splash, china and hats rules the delta carries, whether or not they equal the base's, the preset's `preset`, `notes`, `geometry` and tuning block (`replace.tuning`, null where the full bake has none) and every entry's skip threshold and tunable values (null where the entry has none), so a re-tune of the base never reaches it, and the lock on the base.
- **Where it is resolved:** in one place, `delta::resolve` (`plugin/dsp/PartDelta.cpp`), and its mirror in `tools/make_part_delta.py` (`resolve`) for the tools. `loadBake (path)` resolves a delta against the base of that name in the delta's folder; the instrument layer's preset library against the base's packed bake, which it asks the owner's `PackedLookup` for by name (`docs/INSTRUMENT.md` section 1.5). `loadBakeFromText` and `loadBakeFromJson` refuse a delta. Everything after loading (the engine, `atPitch`, the tools that load bakes) sees the resolved bake: the same values as the full bake (for a derived chime the same bake data, as the loader recomputes `mode_step` from the frequencies and ring times). `atPitch` resolves (and derives) first, then pitches.
- **Packing:** `tools/pack_bake` packs a delta as it is (`<preset>_<part>.bake.pack`, 1,402 bytes for `chime_9`; 2,287, 2,289 and 2,291 for `chime_6`, `chime_10` and `chime_7`, the rule and its description included; 24,378, 24,374 and 24,385 for `splash_10`, `splash_8` and `splash_6`, the rule data's three scatter arrays of 900 values included, against 320,156, 311,372 and 318,661 for their full bakes; 25,220 for `china_18_low`, its three scatter arrays included, against 997,894 for its full bake), after checking that it resolves against its base in the same folder and loads; CMake packs it again when its base changes. The unpack check covers it as any pack.
- **Making one:** build the part's or the preset's full bake in a work folder, as its steps say (a build intermediate, never committed), then `python tools/make_part_delta.py FULL BASE OUT`, OUT next to BASE; with `--derive-chime DIAMETER_IN` for a chime of another size, `--derive-splash RULE.json` for a splash with the rule data file `RULE.json`, `--derive-china RULE.json` for a china with its rule data file, or `--derive-hats RULE.json` for a pair of hi-hats with its rule data file, FULL is compared with BASE as the rule derives it, and the delta carries the rule. The tool writes only the allowed values that differ from BASE (or the derived BASE), and with the splash, china and hats rules all of them as above; it refuses any other difference. Then it reads the delta back, resolves it against BASE as read from its file and checks that the result is FULL value for value (every number bit for bit, the keys in order; with the chime rule, `mode_step` to within 4 units in the last place, and with the splash and china rules their `log`, `exp` and `pow` arrays to within 64, with the hats rule its knots' arrays to within 4096; it prints the largest), or it writes nothing. Its output has no date in it: the same inputs give the same file.
- **When the base changes,** the delta's part or preset changes with it, all but the values the delta carries: a re-tune of PRIMAL STACK's chime bake changes the four chimes too (`tools/apply_tuning.py` prints a note naming each delta), and a re-bake of its modes changes the derived chimes' with it. A delta with the splash or china rule carries its own tuning block and every entry's tunable values, so no re-tune of its base reaches it (the note says so), and its lock stops the build at a refit or re-bake of the base. A new mode bank (another `n_modes` or other frequencies) makes any delta refuse to load, so the build stops; make it again from its full bake.
- **Tuning:** `tools/apply_tuning.py` reads a delta resolved and writes it back as a delta against the same base, its rule as it was (`docs/TUNING.md`, "Presets made of parts"). The tuning block is the delta's own, so every value it holds applies as to any bake. An entry's level trim, band gains, onset shift and attack band gains: a value the file changes goes into the delta's entries and stays there (null where the file takes it away), and the delta becomes version 2 if it was 1; a value the file leaves stays as it was. So a chime delta follows PRIMAL STACK's chime in each of these values until the value is tuned on the chime, and carries it from then on; a splash or the china carries all of them from the start. A tool run that would change what a delta's lock covers in its base writes nothing.

**20" THIN FLAT RIDE as it was on 2026-12-05 (the backup).** `resources/presets/archive/stine_flat_ride_2026-12-05.bake.json` is a byte-for-byte copy of 20" THIN FLAT RIDE's bake before its rim strike (RIM) and its bow update: main at `a92f6de`, MD5 `d8da762fd4e3e97b736bc2b60ac51fc3`, with refit data version 2, doublet data version 1 (DOUBLETS 0 %) and the chain block. Like the rest of `resources/presets/archive/`, nothing builds, packs or tests it. Three ways back to that sound:

- **Revert** the bow update's commit, the rim strike's commit, or both. The bow update alone takes BOW, CENTER, EDGE and the shoulders back and keeps RIM; the rim strike's takes RIM away (its bake entry, row and hit display). The rim strike's data versions 2 and 3 (2026-12-06) are commits of their own too: reverting version 3's alone takes RIM back to data version 2, and reverting both takes it back to version 1. So is the refit data version 4 (2026-12-06, the capture fit): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to refit data version 3 and keeps RIM. So is the rim strike's data version 4 (2026-12-06), with the tool change that reads its velocity rules: reverting it alone takes RIM back to data version 3. So are the refit data versions 5 (2026-12-06, the bow's attack) and 6 (2026-12-06, the centre's highs): reverting version 6's alone takes CENTER and CENTER_SHOULDER back to version 5, and reverting both takes BOW's attack band gains back to version 4's as well. Version 6's file carries version 5's attack gains, so reverting version 5's alone, with version 6 in, does not apply (the bake's edge tail source record and these docs conflict): revert version 6's first, then version 5's (both apply cleanly; the bake is then the rim strike version 4's, `765b7e0eabf936330c7a95c698a63bef`). Reverting the rim strike's version 4 alone reverts the tool, its data file and the bake cleanly (the bake is then `dbd2243f133b1e8ce5feb072dfcbefa8`, the full order below with strike data version 3); this file conflicts in two lines that also name the later versions (this revert note and the full order): keep refit data version 9 and strike data version 3 there. So is the refit data version 7 (2026-12-06, the bow back to version 3's): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to version 6 and keeps RIM (the bake is then `6bc1b3a1bebbb85409b859df04f23001`). With version 7 in, revert it before the earlier refit versions (each later version first). So is the refit data version 8 (2026-12-06, the bow's high tones): reverting it alone takes BOW and BOW_SHOULDER back to version 7 and keeps CENTER, CENTER_SHOULDER, EDGE and RIM (the bake is then `35d08234af3f330cbaeeb397b021c022`); it comes out before version 7. So is the rim strike's data version 5 (2026-12-06, its level): reverting it alone takes RIM back to data version 4 (the bake is then `c09a001e2c81a03e38e05dc9fe360e1d`). With it in, refit data version 8 still reverts on its own for the bake and the other files (the bake is then `555388c83dc9b6061dde45303c449c22`, the full order below with refit data version 7 and strike data version 5); this file conflicts in two lines (this revert note and the full order): keep refit data version 7 and strike data version 5 there, and leave out version 8's sentence above. So is the refit data version 9 (2026-12-06, a band that hangs on late): reverting it alone takes BOW, CENTER, EDGE and the shoulders back to version 8 and keeps RIM (the bake is then `0b333f8ba57c67ff25d25e3560095b2c`, refit data version 8 with strike data version 5); with it in, revert it before version 8 and the earlier refit versions (each later version first).
- **Copy** the archived bake over `resources/presets/stine_flat_ride.bake.json`, give it its geometry block (`python tools/set_geometry.py resources/presets/stine_flat_ride.bake.json --diameter-in 20`: since 2026-12-07 the build refuses a bake without one, "Geometry" below) and build. The plugin plays the old sound. The archived bake has no RIM entry, so RIM's note (65 by default) and the RIM row play nothing. It has no loudness tables either, so it plays without EDGE SWELL until they are measured on it ("EDGE SWELL" below).
- **Rebuild** from the untouched files under `presets/stine/`, in the order the bake was made (the commands below): `tools/bake_preset.py --preset stine`, the tuning block, the trims, `tools/apply_refit.py` with `presets/stine/data/stine_flat_ride_refit.json` (refit data version 2), the skip thresholds, `tools/add_doublets_data.py` with `presets/stine/data/stine_flat_ride_doublets.json` (doublet data version 1), then the chain block; for the plugin to build it, the geometry block too ("Geometry" below); and last the loudness tables ("EDGE SWELL" below).

**20" THIN FLAT RIDE before FIT2 (2026-12-18).** Its bake before refit data version 10 (FIT2, `docs/PORT_MAP.md`, "FIT2") is `main` at `3c934e1`, kept on the branch `backup/thin-flat-ride-before-fit2`: `resources/presets/stine_flat_ride.bake.json` there (1,610,054 bytes, MD5 `fd0b74daf7f438d2efe5aae52aa32dd0`). Copying it back gives the old sound; the rebuild order with the `v9` refit data and without the companion tuning file gives it too, but for the skip thresholds of BOW, CENTER, BOW_SHOULDER and CENTER_SHOULDER, the chain block's `ref_ms` and the loudness tables, which come from measurement.

**FIT2 on the shipped bake (2026-12-18).** Applied in place to the bake at `3c934e1`: `tools/apply_refit.py` with the `v10` refit data, `tools/apply_tuning.py` with its companion tuning file, the skip thresholds measured on the result and stored for BOW, CENTER, BOW_SHOULDER and CENTER_SHOULDER only (`set_skip_thresholds.py ... --only BOW --only CENTER --only BOW_SHOULDER --only CENTER_SHOULDER`: 4.734e-7 → 5.976e-7, 4.101e-7 → 3.134e-7, 6.019e-7 → 5.976e-7, 4.101e-7 → 4.586e-7; EDGE and RIM, whose strikes do not change, keep theirs), the chain block measured again (`set_chain_ref.py --init`, then `--chain-ref`: `ref_ms` 0.000302972 → 0.00022981; the chain's reference is BOW at 0.9), and the loudness tables. The bake is then 1,615,511 bytes, MD5 `50d86819cf2dbb34e9dfdfa4088dd021`.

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

**20" MEDIUM NOVA RIDE can no longer be re-baked from `presets/` alone** (since 2026-11-27, edge v2: `docs/PORT_MAP.md`, "NOVA RIDE edge v2"). Its real EDGE is a step after `tools/bake_preset.py`, like the trims and skip thresholds: `tools/apply_nova_edge_v2.py` inserts the 34 edge-only modes, the edge NPZ block, the edge settings, the EDGE trim and, last, the stereo picks of 575 modes from `presets/nova/edge_v2/` (checked against `docs/BASELINE_MANIFEST.md`), records that it ran, and refuses to run twice. Since 2026-11-28 BOW2 has envelope data of its own, a step after edge v2 (`tools/apply_nova_bow_shoulder_v2.py`, from `presets/nova/bow_shoulder_v2/`; `docs/PORT_MAP.md`, "NOVA RIDE bow shoulder v2"; it also refuses to run twice). The order is `bake_preset.py`, then edge v2, then bow shoulder v2, then the level trims keeping EDGE's (`--keep EDGE`: edge v2 sets it) with BOW2's measured at 0.9 with its level table off (`cymbalis_trims --no-level-table`: the table was fitted on top of that trim) and then given its +1 dB offset (the step's `--level-offset`), then the skip thresholds. Then the chain block, the geometry block and, last, the loudness tables ("Sizzle chain", "Geometry" and "EDGE SWELL" below). BOW2 has no velocity curve (revision 3: its envelope data's level per velocity replaces it):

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

**The hi-hat's bake** comes from `tools/bake_hihat.py` (numpy and scipy; the same environment): it runs the approved strike model's preparation (`docs/hihat_reference.py`: the stick envelopes, each knot's level per band, the band decay rates; `docs/PORT_MAP.md`, "Hi-hat") on `presets/hihat/`, checks those files against `docs/BASELINE_MANIFEST.md`, and writes the plugin's bake format with a `hihat` block (the foot splash's knots from `presets/hihat/data/hihat_splash.json` among them, since 2026-11-26, and the inferred bell's gains from `presets/hihat/data/hihat_bell.json`, `hihat.bell`, since 2026-11-29: the tool checks its format, its 683 modes, its knot ids against the bake's knots and that every gain is finite and non-negative), its entries TIP, EDGE, FOOT and SPLASH, then BELL, BELL_SHOULDER and BOW_SHOULDER (2026-11-29), with their stick clicks, and its tuning block (output gain −11 dB, HIT VARIATION on, the hi-hat's own values), which it writes itself. The plugin's engine does the per-strike interpolation. Then its trims, as below, its skip thresholds, its geometry block and, last, its loudness tables ("EDGE SWELL" below; the hi-hat plays no EDGE SWELL, but every bake carries them):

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

**Refit data** (2026-12-02; `docs/PORT_MAP.md`, live-engine decision 29; `docs/BASELINE_MANIFEST.md`, "Refit data"). A preset with a refit data file, `presets/<folder>/data/<bake id>_refit.json`, or its later versions `presets/<folder>/data/v2/<bake id>_refit.json`, `presets/<folder>/data/v3/<bake id>_refit.json`, `presets/<folder>/data/v4/<bake id>_refit.json`, `presets/<folder>/data/v5/<bake id>_refit.json`, `presets/<folder>/data/v6/<bake id>_refit.json`, `presets/<folder>/data/v7/<bake id>_refit.json`, `presets/<folder>/data/v8/<bake id>_refit.json`, `presets/<folder>/data/v9/<bake id>_refit.json` and `presets/<folder>/data/v10/<bake id>_refit.json` where there are (format `cymbalis-refit-2`; the manifest's "Refit data, version 2" to "version 10"; the latest one applies), plays its bake with that data written into it: its bow bank, ring times and steps, its strike weights at position 1.0, its edge weights (and on some presets a level factor per edge row and band, or a gain over time on some edge rows and bands), the edge tail block (`edge_tail`) and some tuning values (wander, and where the file has them the bell's or centre's attack gains, the bow's attack gains, the stick click gain, the build-up weights and DOUBLETS). `tools/apply_refit.py BAKE.json REFIT.json` writes it in place. It checks the data first (format, file name, mode count, every mode's frequency within 1e-3 Hz, the edge velocity rows) and refuses a bank that differs, and it checks that nothing else in the bake changes. Run again (with the same file or a later one), it gives the bake that file makes: the envelope factors and the envelope gain it applied are recorded in the bake (`edge_npz.envelope_scale_applied`, `edge_npz.envelope_gain_applied`) and divided out before the next run applies its own (`docs/PORT_MAP.md`, live-engine decision 29).

- **The rebuild rule:** a re-bake of such a preset drops the refit, so apply it again, with the latest version of its data (the commands below: the `v2` files for 16" THIN CRASH and 18" MEDIUM-THIN CRASH, the `v3` files for 22" SWISH and 24" EXTRA PAPER-THIN RIDE, the `v10` file for 20" THIN FLAT RIDE, with its companion tuning file right after it): `tools/bake_preset.py`, the tuning block, the trims, then `tools/apply_refit.py`, then the skip thresholds, then the doublets block where the preset has one, and the loudness tables last, after the chain and geometry blocks ("EDGE SWELL" below). 20" THIN FLAT RIDE's doublets block comes before its refit (since 2026-12-05): its refit data versions 3 to 10 set the bow's DOUBLETS (`doublets_tuning`), which `tools/apply_refit.py` refuses on a bake without the block. The trims are measured before the refit, as the shipped ones were: the owner heard the refits at those trims (measured after it, `cymbalis_trims` gives other values; the pull request that added the refits lists them).
- **Skip thresholds:** measured again after the refit (it moves slots' levels against their calibration by up to 5 dB).
- **Level trims and headroom.** The stored trims are kept: the refits were approved at them. So some slots now peak above the cap `cymbalis_trims` would set at velocity 1.0 (a peak of 0.9 before the output gain): 22" SWISH EDGE by 3.8 dB, 20" THIN FLAT RIDE EDGE 3.8 (3.3 with its refit data version 3, until 2026-12-06), 24" EXTRA PAPER-THIN RIDE BELL and BELL_SHOULDER 2.5 dB. The crashes' BELL and BELL_SHOULDER were over it with their data version 1 (16" THIN CRASH by 1.7 dB, 18" MEDIUM-THIN CRASH by 0.7) and are under it with version 2 (2026-12-03: by 1.1 and 0.8 dB). Dense full-velocity playing on each of those slots peaks below full scale (22" SWISH EDGE with its data version 3 was 2.7 dB above it until a forced merge handed its envelope strikes over first, `docs/PORT_MAP.md`, live-engine decision 31).
  - **The test:** 40 hits 0.25 s apart at velocity 1.0, then 3 s of ring, at 44.1 kHz, set up as the plugin sets up a cymbal (the bake's tuning, its −11 dB output gain included, HIT VARIATION as baked), VOLUME 0 dB and PAN centre; the worst of 16 phase sequences, in memory.
  - **Peaks, with the refits (before them):** 22" SWISH EDGE −1.6 dBFS (−6.9; with its data version 2, −1.7; with version 3 before decision 31, +2.7: the forced merges brought back the tones its envelopes had silenced, louder with the new ring times); 20" THIN FLAT RIDE EDGE −5.0 (−8.0; with its data versions 4 to 6, −4.8; with version 3, −5.5), its BOW −8.4, CENTER and CENTER_SHOULDER −10.8 and BOW_SHOULDER −7.4 (with version 7, −8.2, −10.9 and −7.2; with version 6, −8.4, −6.5 and −3.8; with version 4, BOW −5.3, CENTER and CENTER_SHOULDER −6.3; with version 3, −8.2, −7.4 and −7.2); 24" EXTRA PAPER-THIN RIDE BELL and BELL_SHOULDER −5.1 (−7.1), its EDGE −3.3 (−3.0); 16" THIN CRASH BELL and BELL_SHOULDER −9.1 (−6.7; with its data version 1, −6.6), its BOW −9.9 (with version 1, −4.4: its bow strikes no longer build up); 18" MEDIUM-THIN CRASH BELL and BELL_SHOULDER −8.3 (−6.9; with version 1, −6.5), its BOW −9.2 (with version 1, −6.3); 20" PAPER-THIN RIDE EDGE −10.1 (−5.4).
  - **What protects the output:** nothing in the plugin limits it. After the cymbal's −11 dB output gain come only VOLUME and PAN; a hard pan sums both channels, up to 6 dB more. The output is float, so above 0 dBFS it is not clipped in the plugin or on a float host bus; it clips only where the host converts it to fixed point (a fixed-point export, the audio interface). VOLUME is the control: in this test 22" SWISH EDGE has 1.6 dB of headroom at VOLUME 0 dB (1.7 dB with its data version 2).
- Every tool that rewrites a bake in place keeps the `edge_tail` block, as it keeps `doublets`; a later tuning file (`tools/apply_tuning.py`) sets the refit's tuning values as it sets any.

```
python tools/add_doublets_data.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v2/stine_flat_ride_doublets.json
python tools/apply_refit.py resources/presets/stine_flat_ride.bake.json presets/stine/data/v10/stine_flat_ride_refit.json
python tools/apply_tuning.py presets/stine/data/v10/stine_flat_ride_fit2.tuning.json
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
- **Order:** after the doublets block, the refit and the skip thresholds, then RIM's skip threshold (measured for every slot, stored for RIM only), then the chain block, and the loudness tables last (RIM's among them; "EDGE SWELL" below). A re-bake drops the entry, so run all three again.
- `tools/apply_tuning.py`, `tools/set_skip_thresholds.py`, `tools/apply_refit.py` and `tools/add_doublets_data.py` keep the entry as they keep any slot (checked: run on today's bake, the latter two leave it equal, RIM's entry and tuning included). The trims are measured before it exists; a later trims run would store RIM a trim of its own unless kept (`set_level_trims.py --keep`).
- **20" THIN FLAT RIDE's full order** (since 2026-12-05): `tools/bake_preset.py --preset stine`, the tuning block, the trims, `tools/add_doublets_data.py` (its latest doublet data, version 2), `tools/apply_refit.py` (its latest refit data, version 10) and its companion tuning file (`tools/apply_tuning.py presets/stine/data/v10/stine_flat_ride_fit2.tuning.json`: the band gains of `bow`, `bow_shoulder` and `center`, since 2026-12-18), the skip thresholds, `tools/add_strike_data.py` (its latest strike data, version 5) and RIM's skip threshold, then the chain block, the geometry block (since 2026-12-07; it changes no sound, so it can come anywhere after the bake) and, last, the loudness tables (since 2026-12-17, after the geometry block; "EDGE SWELL" below).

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

- **The rebuild rule:** the block is the last step of a preset's bake that sets its sound (only the geometry block and EDGE SWELL's loudness tables come after it, "Geometry" and "EDGE SWELL" below), after everything else that sets it: `tools/bake_preset.py`, the tuning block, the trims, the refit (`tools/apply_refit.py`) where the preset has one, the skip thresholds, the doublets block where it has one (20" THIN FLAT RIDE's before its refit), the strike data and its skip threshold where it has one (20" THIN FLAT RIDE's RIM), then the chain block. 20" MEDIUM NOVA RIDE's: `bake_preset.py`, edge v2, bow shoulder v2, the trims, the skip thresholds, then the chain block. A re-bake drops it, as it drops the trims, so add it again (`--init`, then measure). The seed comes from the preset id, so it is the same every time.
- **When to measure again:** `ref_ms` is stored, not recomputed. Measure it again after any change to the bake that moves BOW's low band at velocity 0.9 (a re-bake, new data, a refit, BOW's trim or velocity curve); without that, the sizzle keeps the level it had. 20" THIN FLAT RIDE's bow update (2026-12-05) kept its `ref_ms` (0.000302972): the owner decides by ear. On the new bake `--chain-ref` measures 0.000204 (−1.72 dB; −1.79 dB with the twin lanes), on the bake before it 0.000257 (−0.71 dB). Its refit data versions 4 to 9 (2026-12-06) kept it too: with versions 4 to 6 `--chain-ref` measures 0.000335–0.000336, with versions 7 to 9 0.000204 again. A tuning file applied later (`tools/apply_tuning.py`) leaves the block as it is.
- Every tool that rewrites a bake in place keeps the block, as it keeps `doublets` and `edge_tail`; `tools/apply_tuning.py` writes the chain's eight values into the tuning block and refuses them for a bake without a `chain` block.
- The block's presets are listed in `tools/set_chain_ref.py` (`CHAIN_PRESETS`); `--init` refuses any other.

**Geometry** (2026-12-07; `docs/TUNING.md`, "Spaced stereo (test)"; `docs/PORT_MAP.md`, "SPACED STEREO"). Every bake in `resources/presets/` carries an optional top-level `geometry` block with the cymbal's diameter in inches (`diameter_in`), written in place by `tools/set_geometry.py BAKE.json --diameter-in N` (6 to 30 inches; it checks that nothing else in the bake changes, and run again, it replaces the block where it is). SPACED STEREO, a test switch, spaces its pair of mics by it. The plugin's loader reports the diameter; a bake without the block plays as a 20" cymbal and the loader says so (the archived bakes in `resources/presets/archive/` have none and stay as they are).

- **The sizes:** 20" MEDIUM NOVA RIDE, 20" THIN FLAT RIDE and 20" PAPER-THIN RIDE 20; 22" SWISH and 22" RAVEN MEDIUM-THIN RIDE 22; 24" EXTRA PAPER-THIN RIDE 24; 16" THIN CRASH 16; 18" MEDIUM-THIN CRASH 18; 14" HI HATS 14; 20" 13" 9" PRIMAL STACK's parts as heard, the china's 18, the hats' 14, the chime 8 ("PRIMAL STACK" below); the chime stacks' parts each its chime's size, 9" 6" CHIME STACK's 9 and 6, 10" 7" CHIME STACK's 10 and 7 ("CHIME STACKS" below); 10" SPLASH 10, 8" SPLASH 8 and 6" SPLASH 6, in their full bakes from the project session and so in their deltas' `replace` ("SPLASHES" below); 18" CHINA LOW 18, the same ("18" CHINA LOW" below); 18" THIN DARK CRASH 18, in its base bake from the project session and so in its compiled-in copy ("18" THIN DARK CRASH" below).
- **The build check:** `tools/pack_bake` refuses a bake in `resources/presets/` without the block, so the build stops ("The compiled-in presets", above).
- **The rebuild rule:** `tools/bake_preset.py` and `tools/bake_hihat.py` write a new bake without it, as they drop the trims, so it is a step after the bake. It sets no sound, so it can come anywhere after the bake; the last step, after the chain block, keeps it with the other in-place steps. EDGE SWELL's loudness tables come after it (since 2026-12-17): SPACED STEREO, on by default, spaces the mics by it, and the tables are measured with it ("EDGE SWELL" below).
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

**EDGE SWELL** (2026-12-17; `docs/TUNING.md`, "EDGE SWELL"; `docs/PORT_MAP.md`, live-engine decision 43 and "EDGE SWELL"). Every entry of every bake in `resources/presets/`, full bake or part delta, carries its loudness table, `loudness_db_by_velocity`: the level of one strike of the entry at velocity 0.1, 0.2 … 1.0, measured with the plugin's engine (what it holds and how it is measured: `docs/TUNING.md`, "EDGE SWELL", "The loudness tables"). And the bow articulations that the BOW and BOW2 rows play carry EDGE SWELL's six values at D in the tuning block.

- **The step:** `cymbalis_trims --bake B --loudness --json L.json`, then `python tools/set_loudness_tables.py B L.json`, which stores each entry's table in B in place. A part delta is measured as it resolves and gets its own tables, in its entries, written back through `tools/make_part_delta.py` against the same base (a delta of format version 1, a chime's, becomes version 2).
- **The rebuild rule:** the tables are the last step of every preset's bake, in every rebuild rule on this page: after everything that sets its sound (the tuning block, the refit, the doublets block, the strike data, the chain block) and after the geometry block (SPACED STEREO, on by default, spaces the mics by it, and the tables are measured with it); for a part delta, after the delta is made. The level trims, velocity curves and VELOCITY RANGE are not in them (they are measured at 0 dB), so the trims may come before or after them; the skip thresholds set no level. `tools/bake_preset.py`, `tools/bake_hihat.py` and the other tools that write a new bake write it without them, so measure them again; the tools that rewrite a bake in place keep them, as they keep the geometry block, and `tools/apply_tuning.py` and `tools/make_part_delta.py` keep a delta's. When else to measure them again: `docs/TUNING.md`, "EDGE SWELL", "When to measure them again".
- **A bake without them** still builds and plays: EDGE SWELL is off on an articulation whose bow entry or `EDGE` entry has no table, and its TUNING page rows say so ("(off: no loudness table)"). The instrument test (`shared/cymbal/test/instrument_test.cpp`, run in CI) checks that every entry of every compiled-in preset has a table of ten points, so a rebuild without them stops CI.
- **The lock** on a base ("Part deltas" above) skips them, as it skips the entries' other tunable values: measuring them again on 16" THIN CRASH, 22" SWISH or PRIMAL STACK's chime never stops the build at their deltas.
- **D**, the owner's values (amount 100 %, from 0.40, start 15 ms, end 90 ms, level +5.75 dB, cap 1.00), in the tuning block's `articulations` (a delta's `replace.tuning`), on the articulations the BOW and BOW2 rows play: `bow_tip` and `bow_shoulder` on 20" MEDIUM NOVA RIDE, 22" SWISH and 18" CHINA LOW; `bow` and `bow_shoulder` on 20" THIN FLAT RIDE, 20" PAPER-THIN RIDE, 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH, 18" MEDIUM-THIN CRASH and 18" THIN DARK CRASH; `bow` on 10" SPLASH, 8" SPLASH and 6" SPLASH. They play only with BLEND POSITION 2 above 0. They are tuning values, so a tuning file saved from the plugin with them holds them and `tools/apply_tuning.py` writes them. But a tuning file without them (one saved before 2026-12-17, such as the owner's of 18" THIN DARK CRASH) sets every amount to 0 (`docs/TUNING.md`, "Tuning files"), so a step that applies one takes D away; and a tuning file that holds only D would also set what it leaves out to its default (DOUBLETS, VELOCITY RANGE). So D goes in by the D step, which writes the six values into the tuning block and changes nothing else, after the tuning (from the repo root; the bake or delta, then its articulations):

```
python3 - resources/presets/thin_dark_crash_18.bake.json bow bow_shoulder <<'EOF'
import json, sys
sys.path.insert(0, 'tools')
from bake_preset import dump_json
import make_part_delta
path, arts = sys.argv[1], sys.argv[2:]
bake = json.load(open(path))
block = bake['replace']['tuning'] if make_part_delta.is_delta(bake) else bake['tuning']
D = {'swell_amount_pct': 100.0, 'swell_from': 0.4, 'swell_start_ms': 15.0, 'swell_end_ms': 90.0,
     'swell_level_db': 5.75, 'swell_edge_cap': 1.0}
for a in arts:
    block.setdefault('articulations', {}).setdefault(a, {}).update(D)
open(path, 'w').write(dump_json(bake) + '\n')
EOF
```

- **The commands** for every compiled-in bake (on a rebuild, the rebuilt bake's or delta's line; a delta's base in the same folder):

```
for p in nova_ride stine_flat_ride hammered_thin_ride swish raven paperthin azcrash crash18 hihat \
         primal_stack_china primal_stack_hats primal_stack_chime \
         chime_stack_9_6_chime_9 chime_stack_9_6_chime_6 chime_stack_10_7_chime_10 chime_stack_10_7_chime_7 \
         splash_10 splash_8 splash_6 china_18_low thin_dark_crash_18 raven_hihats_15; do
  build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/$p.bake.json --loudness --json loudness_$p.json
  python tools/set_loudness_tables.py resources/presets/$p.bake.json loudness_$p.json
done
```

- **Checked** (2026-12-17): from the bakes at `53de9ec`, the D step on the thirteen presets with D and then these commands give every bake in `resources/presets/` byte for byte. The bakes' MD5s, before and since (every one changes; the base bakes under `presets/` stay as they are, 18" THIN DARK CRASH's `fee0479b12637320da6fa30d8bcb30bf` among them):

| Bake (`resources/presets/`) | Preset | Before (53de9ec): bytes, MD5 | Since 2026-12-17: bytes, MD5 |
|---|---|---|---|
| `nova_ride.bake.json` | 20" MEDIUM NOVA RIDE | 6,513,653, `9a2c94e3ad01e90dbfb2266919021753` | 6,515,762, `aa670efabb77233be8cfa2a5066f8723` |
| `stine_flat_ride.bake.json` | 20" THIN FLAT RIDE | 1,607,665, `a466d7813dd127cdbc18f76e842aaef9` | 1,610,054, `fd0b74daf7f438d2efe5aae52aa32dd0` |
| `hammered_thin_ride.bake.json` | 20" PAPER-THIN RIDE | 1,657,366, `4f284670f04fc262b952242b0987a065` | 1,659,418, `1f69e8be517f7b505dcb2523043168a7` |
| `swish.bake.json` | 22" SWISH | 2,995,003, `4016ccee7776ecd02700db8757e65de5` | 2,997,088, `ac8b3f5d5b8ffe84e592710061e4fe95` |
| `raven.bake.json` | 22" RAVEN MEDIUM-THIN RIDE | 823,227, `63df5308b61da80456cec4a23419f9fa` | 825,278, `f3d51d2ff5add4353ffd3989ba53a2ba` |
| `paperthin.bake.json` | 24" EXTRA PAPER-THIN RIDE | 736,468, `33644493c0125e56365f1ed20b48dcf7` | 738,515, `1ee73af87891a62975c490e37549d876` |
| `azcrash.bake.json` | 16" THIN CRASH | 556,801, `54c61b732f67b71b067b49f850ab81c3` | 558,856, `82c3618f4d8052eadccf004ce634684b` |
| `crash18.bake.json` | 18" MEDIUM-THIN CRASH | 617,373, `f8dda7d77b744c442c3f3e38b098f531` | 619,432, `0e222b9cb37d659129d57e0be79ea256` |
| `hihat.bake.json` | 14" HI HATS | 2,188,627, `cf50c90f1fbbb7f12d3465e17a6f3d03` | 2,190,976, `03887c761b6d8b774c822c91c810a896` |
| `primal_stack_china.bake.json` | 20" 13" 9" PRIMAL STACK, `china` | 2,198,959, `3cf3919ee6ec43f106474a6ba4f25a1f` | 2,200,304, `6ac04f4d5a64c78a0e6504f6c92e2da5` |
| `primal_stack_hats.bake.json` | 20" 13" 9" PRIMAL STACK, `hats` | 569,255, `0ea3ae0dfdae7803edeec3f00792d45c` | 570,606, `945c0cbbd34d9e71ade0d9ac01f5dbb5` |
| `primal_stack_chime.bake.json` | 20" 13" 9" PRIMAL STACK, `chime` | 955,003, `7e503369e3f48439c494f9d7d1455479` | 956,689, `f7ceec4d3475a213ba42c69bbdeec913` |
| `chime_stack_9_6_chime_9.bake.json` | 9" 6" CHIME STACK, `chime_9` | 4,073, `4682e791b08ce70c72c3dfd7467c3a0b` | 5,757, `01daca98d5d2a1995e298d80c7d4f578` |
| `chime_stack_9_6_chime_6.bake.json` | 9" 6" CHIME STACK, `chime_6` | 5,979, `3578a06e691e7e1e231be863297656d4` | 7,666, `ab8d50a5fb70237cbbdd9f86c4a21b26` |
| `chime_stack_10_7_chime_10.bake.json` | 10" 7" CHIME STACK, `chime_10` | 5,992, `46e7194c9fbb6a3138096ba109d9416f` | 7,675, `1278d52310dca93c76362875f4d0e0f3` |
| `chime_stack_10_7_chime_7.bake.json` | 10" 7" CHIME STACK, `chime_7` | 5,982, `10e2089e3cfd211b18658d4b55cffce3` | 7,672, `bc8e5b4a140c2d94783dca6b79c283b7` |
| `splash_10.bake.json` | 10" SPLASH | 64,132, `dc03b1f04389b984b166b5c706d411b6` | 66,015, `9cd567addfb25cdbc764bd5eebfdf90d` |
| `splash_8.bake.json` | 8" SPLASH | 64,187, `c85b765ab8c0b506354f0707eda06fff` | 66,067, `83c8858d806cf257417089b885adf095` |
| `splash_6.bake.json` | 6" SPLASH | 64,130, `e9f254ac2259724a7b06e828a994e671` | 66,011, `eec00bd3fe1faa1084618f8257848b5a` |
| `china_18_low.bake.json` | 18" CHINA LOW | 65,864, `dc9cbd017a3991488be89e7a13a41b00` | 67,981, `66552422d430f10f934c4af3dcddee3d` |
| `thin_dark_crash_18.bake.json` | 18" THIN DARK CRASH | 577,649, `d78aab9a91a5b305292a5986d1fb85b2` | 579,699, `f0f06edc5881c356b4c00a7eb1ab9f87` |

**PRIMAL STACK** (2026-12-12; `docs/PORT_MAP.md`, live-engine decisions 38 to 42 and "PRIMAL STACK"; `docs/BASELINE_MANIFEST.md`, "PRIMAL STACK"). 20" 13" 9" PRIMAL STACK is made of three parts, one per piece, each a bake of its own: `resources/presets/primal_stack_<part>.bake.json` for `china`, `hats` and `chime` (`docs/INSTRUMENT.md` section 1.5). Until 2026-12-14 (decision 42) it had five, the china and the hats two each (`china_tip`, `china_edge`, `hats_tip`, `hats_edge`). Their base bakes, `presets/primal_stack/base/`, are still five: locked files from the project session, one per captured row, built outside the repo from captures and recordings that are not in it, so `tools/bake_preset.py` cannot remake them. The three bakes are made in this order:

1. **Copy** the five base bakes: `presets/primal_stack/base/primal_stack_<part>.bake.json` to a work folder (they are intermediates: only the three bakes the build ends with are in `resources/presets/`).
2. **The rows data:** `tools/add_stack_rows.py` with `presets/primal_stack/data/primal_stack_rows.json` and the five bakes, all in one run (below). It writes each part's `stack` block, each played entry's `stack_row` block (round-robin captures with their gains, mode share and noise, or a row gain) and the piece's `pitch_semitones` and `noise_level_db` into the tuning block. It checks the data and that nothing else in the bake changes, and refuses a bake that already has a `stack` block, so it runs once, on fresh copies.
3. **One part per piece:** `tools/merge_stack_part.py` merges each piece's TIP part into its EDGE part (decision 42): `primal_stack_china` from `china_tip` and `china_edge`, `primal_stack_hats` from `hats_tip` and `hats_edge`. The output is the EDGE part's bake with one entry more, `TIP`, a copy of the TIP part's `EDGE` entry with that part's `edge_npz` as its own envelope data. It refuses parts whose mode banks are not index-aligned, whose whole tuning values differ, or that it has merged already (`docs/PORT_MAP.md`, "PRIMAL STACK", "The data"). The chime is one part already.
4. **No level trims.** The rows' gains carry the levels: the bakes have no `level_trim` (`docs/PORT_MAP.md`, live-engine decision 38). Never run `tools/set_level_trims.py` on them.
5. **The skip thresholds**, measured as for any preset, with the rows data in place, on the three bakes (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry of each bake, the builder's BELL and BOW, which play nowhere, included).
6. **The geometry block** as heard (`tools/set_geometry.py`): the china 18", the hats 14", the chime 8". SPACED STEREO uses them. The drawing's 20" / 13" / 9" (part 2) changes no sound.
7. **The loudness tables** on the three bakes, last (since 2026-12-17; "EDGE SWELL" above). No D: a preset made of parts plays no EDGE SWELL.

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
for p in china hats chime; do
  build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/primal_stack_$p.bake.json --loudness --json loudness_$p.json
  python tools/set_loudness_tables.py resources/presets/primal_stack_$p.bake.json loudness_$p.json
done
```

- **Packing:** each part is packed by `tools/pack_bake` and compiled in as the other bakes are (`primal_stack_<part>.bake.pack`); the unpack check covers all three. Packed, the three are 1,133,102 bytes (the five before decision 42: 1,421,586).
- **Tuning:** `tools/apply_tuning.py` writes the preset's one tuning file into the three bakes (`--bakes resources/presets`; `docs/TUNING.md`, "Presets made of parts"); a file saved with the five parts applies the same. The tools that rewrite a bake in place keep the `stack` and `stack_row` blocks and the `TIP` entry's envelope data.
- **Checked** (2026-12-14): these steps from the base bakes give the three bakes in `resources/presets/` byte for byte. Before decision 42 (`docs/PORT_MAP.md`, "PRIMAL STACK", check 1): the five bakes' `stack` and `stack_row` blocks were those of a fresh `tools/add_stack_rows.py` run, and each bake without them was its base bake but for the skip thresholds and the geometry block's `set_by`.

**CHIME STACKS** (2026-12-13; `docs/PORT_MAP.md`, "CHIME STACKS"; `docs/BASELINE_MANIFEST.md`, "CHIME STACKS"). 9" 6" CHIME STACK and 10" 7" CHIME STACK are made of two parts each, one per chime: `resources/presets/chime_stack_9_6_<part>.bake.json` for `chime_9` and `chime_6`, `resources/presets/chime_stack_10_7_<part>.bake.json` for `chime_10` and `chime_7`. Their base bakes are locked files from the project session: the 6", 10" and 7" chimes' in `presets/chime_stack_9_6/base/` and `presets/chime_stack_10_7/base/`, derived from PRIMAL STACK's chime outside the repo; the 9" chime has none of its own and is PRIMAL STACK's chime base bake, `presets/primal_stack/base/primal_stack_chime.bake.json`. Each part's bake is made as PRIMAL STACK's are, with the geometry block before the skip thresholds, in a work folder, `build/chime_stack_parts/`; since 2026-12-14 each is committed as a part delta of PRIMAL STACK's chime bake ("Part deltas" above), the 6", 10" and 7" parts' derived from it at load by the chime rule:

1. **Copy** the base bakes to the work folder, the 9" part's under its own name: `presets/primal_stack/base/primal_stack_chime.bake.json` to `build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json`.
2. **The rows data:** `tools/add_stack_rows.py` with the preset's rows data (`presets/<preset>/data/<preset>_rows.json`) and its two bakes, one run per preset. The rows data names each part's base bake and its MD5 (the 9" part's is PRIMAL STACK's); the tool takes the part from the bake's file name, `<preset>_<part>`. As for PRIMAL STACK, it runs once, on fresh copies.
3. **No level trims.** The rows' gains carry the levels (`docs/PORT_MAP.md`, "CHIME STACKS", "Rows").
4. **The geometry block,** each chime its own size: `chime_9` 9", `chime_6` 6", `chime_10` 10", `chime_7` 7". The base bakes carry the scratch build's 8"; SPACED STEREO is on by default and spaces its mics by the size, so it is set before the skip thresholds are measured. PRIMAL STACK's chime stays at 8".
5. **The skip thresholds,** measured with the rows data and the geometry in place (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry of each bake, the builder's BELL, BOW and EDGE, which play nowhere, included).
6. **The part deltas:** `tools/make_part_delta.py` with each part's full bake and PRIMAL STACK's chime bake, `resources/presets/primal_stack_chime.bake.json` (built first, "PRIMAL STACK" above), writes the part's file in `resources/presets/`. The 9" part's: `replace` holds the geometry and `stack` blocks, `entries` the skip thresholds of all five entries and the rows of CTIP and CEDGE. The 6", 10" and 7" parts' with `--derive-chime` and the chime's size: the delta carries the chime rule (`derive`), and `replace` also the `preset` and `notes` of the derived base bake. Until 2026-12-14 the full bakes were committed there:

   | Part | Full bake (bytes) | MD5 | Delta (bytes) |
   |---|---|---|---|
   | `chime_9` | 955,012 | `979f9e78433114c96de727cc149b1422` | 4,073 |
   | `chime_6` | 958,325 | `ae74df70fbd0e8490e15db3f10985782` | 5,979 |
   | `chime_10` | 1,006,639 | `2de464a5df135011c33d4748c7bf4bd9` | 5,992 |
   | `chime_7` | 994,041 | `e65e42d8f9bddb4224461f08175d18a5` | 5,982 |

7. **The loudness tables** on the four deltas, last, each measured as it resolves (since 2026-12-17; "EDGE SWELL" above). They go into the deltas' entries, so the deltas become format version 2, with 5,757, 7,666, 7,675 and 7,672 bytes (`chime_9`, `chime_6`, `chime_10`, `chime_7`; the table above gives them before). No D: a preset made of parts plays no EDGE SWELL.

```
mkdir -p build/chime_stack_parts
cp presets/primal_stack/base/primal_stack_chime.bake.json build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json
cp presets/chime_stack_9_6/base/chime_stack_9_6_chime_6.bake.json build/chime_stack_parts/
cp presets/chime_stack_10_7/base/chime_stack_10_7_chime_10.bake.json build/chime_stack_parts/
cp presets/chime_stack_10_7/base/chime_stack_10_7_chime_7.bake.json build/chime_stack_parts/
python tools/add_stack_rows.py presets/chime_stack_9_6/data/chime_stack_9_6_rows.json \
    build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json build/chime_stack_parts/chime_stack_9_6_chime_6.bake.json
python tools/add_stack_rows.py presets/chime_stack_10_7/data/chime_stack_10_7_rows.json \
    build/chime_stack_parts/chime_stack_10_7_chime_10.bake.json build/chime_stack_parts/chime_stack_10_7_chime_7.bake.json
python tools/set_geometry.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json --diameter-in 9
python tools/set_geometry.py build/chime_stack_parts/chime_stack_9_6_chime_6.bake.json --diameter-in 6
python tools/set_geometry.py build/chime_stack_parts/chime_stack_10_7_chime_10.bake.json --diameter-in 10
python tools/set_geometry.py build/chime_stack_parts/chime_stack_10_7_chime_7.bake.json --diameter-in 7
for p in chime_stack_9_6_chime_9 chime_stack_9_6_chime_6 chime_stack_10_7_chime_10 chime_stack_10_7_chime_7; do
  build/tools/cymbalis_trims/cymbalis_trims --bake build/chime_stack_parts/$p.bake.json --skip-thresholds --json skip_$p.json
  python tools/set_skip_thresholds.py build/chime_stack_parts/$p.bake.json skip_$p.json
done
python tools/make_part_delta.py build/chime_stack_parts/chime_stack_9_6_chime_9.bake.json \
    resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_9_6_chime_9.bake.json
python tools/make_part_delta.py --derive-chime 6 build/chime_stack_parts/chime_stack_9_6_chime_6.bake.json \
    resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_9_6_chime_6.bake.json
python tools/make_part_delta.py --derive-chime 10 build/chime_stack_parts/chime_stack_10_7_chime_10.bake.json \
    resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_10_7_chime_10.bake.json
python tools/make_part_delta.py --derive-chime 7 build/chime_stack_parts/chime_stack_10_7_chime_7.bake.json \
    resources/presets/primal_stack_chime.bake.json resources/presets/chime_stack_10_7_chime_7.bake.json
for p in chime_stack_9_6_chime_9 chime_stack_9_6_chime_6 chime_stack_10_7_chime_10 chime_stack_10_7_chime_7; do
  build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/$p.bake.json --loudness --json loudness_$p.json
  python tools/set_loudness_tables.py resources/presets/$p.bake.json loudness_$p.json
done
```

- **Checked** (`docs/PORT_MAP.md`, "CHIME STACKS", check 2): after step 4 the four bakes have the project session's MD5s; the `stack` and `stack_row` blocks are those of a fresh `tools/add_stack_rows.py` run, and each bake without them is its base bake but for the skip thresholds, the geometry block and `pitch_semitones` 0 in its tuning block.
- **Checked** (2026-12-14): these steps from the base bakes give the four full bakes as committed until then (the MD5s above) and the four committed deltas byte for byte. The 9" delta resolves to its full bake, every value bit for bit and the keys in order, in the plugin's loader and in `tools/make_part_delta.py`; each derived delta too, but for `mode_step`, within 1 unit in the last place on 77 to 126 of its 1,600 values (`docs/PORT_MAP.md`, "CHIME STACKS", "The derived chimes at load"), and the plugin loads the same bake data from it as from the full bake. Every CHIME STACK case of the processor identity tool plays bit for bit as before.
- **Packing and tuning** as PRIMAL STACK's: each part packed and compiled in (`<preset>_<part>.bake.pack`, 8,269 bytes for the four as deltas since 2026-12-14, the 9" part's 1,402 and the derived parts' 2,287, 2,289 and 2,291; 994,276 in full before, 757,629 with only the 9" part's a delta), the unpack check covering them; `tools/apply_tuning.py --bakes resources/presets` writes a preset's one tuning file into its two bakes (`docs/TUNING.md`, "Presets made of parts").

**SPLASHES** (2026-12-15; `docs/PORT_MAP.md`, "SPLASHES"; `docs/BASELINE_MANIFEST.md`, "SPLASHES"). 10" SPLASH, 8" SPLASH and 6" SPLASH are one bake each, `resources/presets/splash_<d>.bake.json` (`d` 10, 8 and 6), a delta of 16" THIN CRASH's bake, `resources/presets/azcrash.bake.json`, with the splash rule ("Part deltas" above). Their full bakes are locked files from the project session, `presets/splash_<d>/base/splash_<d>.bake.json`: the crash's bake at `703c7a5` (MD5 `54c61b732f67b71b067b49f850ab81c3`) derived by the splash rule, with its own `preset`, `notes`, geometry (10, 8 and 6, already set), BOW `calib_scalar` and tuning block output gain, as the owner heard them. The rule data, `presets/splash_<d>/data/splash_<d>_rule.json` (format `cymbalis-splash-rule-data`), holds the rule's values and its three scatter arrays. Each delta is made in a work folder, `build/splash/` (a build intermediate, never committed):

1. **Copy** the full bake to the work folder.
2. **No level trims.** The levels are in the full bakes as heard: the BOW entry's `calib_scalar` and the tuning block's `output_gain_db` (`docs/PORT_MAP.md`, "SPLASHES", "Levels").
3. **The skip thresholds,** measured with the geometry in place (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry, the BELL and the shoulders that no row plays included).
4. **The delta:** `tools/make_part_delta.py` with the full bake, 16" THIN CRASH's bake and `--derive-splash` with the rule data file writes `resources/presets/splash_<d>.bake.json` (format version 2): `derive` the splash rule's values and its scatter arrays; `base` the crash's bake, its 900 modes, the checksum of its frequencies and its lock (`0xb087d728271f12dc`); `replace` the full bake's `preset`, `notes`, geometry and tuning block; `entries` every entry's skip threshold and tunable values, whether or not they equal the crash's.

   | Splash | Full bake after step 3 (bytes) | MD5 | Delta (bytes) | Delta MD5 | Packed delta (bytes) | Packed full bake |
   |---|---|---|---|---|---|---|
   | `splash_10` | 1,065,939 | `456c6c04337d109bdfaf785bd82b2dec` | 64,132 | `dc03b1f04389b984b166b5c706d411b6` | 24,378 | 320,156 |
   | `splash_8` | 1,065,230 | `6496c26f060f20351cb7fb7741e8577d` | 64,187 | `c85b765ab8c0b506354f0707eda06fff` | 24,374 | 311,372 |
   | `splash_6` | 1,075,343 | `2112aa0991c1d594281189b6f0ba2129` | 64,130 | `e9f254ac2259724a7b06e828a994e671` | 24,385 | 318,661 |

5. **EDGE SWELL** (since 2026-12-17; "EDGE SWELL" above): D on the delta's `bow` (the D step), then the loudness tables on the delta, last, measured as it resolves. Both go into the delta (D into `replace.tuning`, the tables into its entries); the full bakes under `presets/` stay as they are. The table above gives the deltas before; their bytes and MD5s since are in "EDGE SWELL" above.

```
mkdir -p build/splash
for d in 10 8 6; do
  cp presets/splash_$d/base/splash_$d.bake.json build/splash/
  build/tools/cymbalis_trims/cymbalis_trims --bake build/splash/splash_$d.bake.json --skip-thresholds --json build/splash/skip_$d.json
  python tools/set_skip_thresholds.py build/splash/splash_$d.bake.json build/splash/skip_$d.json
  python tools/make_part_delta.py build/splash/splash_$d.bake.json resources/presets/azcrash.bake.json \
      resources/presets/splash_$d.bake.json --derive-splash presets/splash_$d/data/splash_${d}_rule.json
  # the D step ("EDGE SWELL" above) on resources/presets/splash_$d.bake.json, articulation bow
  build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/splash_$d.bake.json --loudness --json build/splash/loudness_$d.json
  python tools/set_loudness_tables.py resources/presets/splash_$d.bake.json build/splash/loudness_$d.json
done
```

- **Checked** (2026-12-15): each delta resolves to its full bake after step 3 in the plugin's loader and in `tools/make_part_delta.py`: every value bit for bit and the keys in order but the rule's `log`, `exp` and `pow` arrays, within 3, 12 and 3 units in the last place (`splash_10`, `splash_8`, `splash_6`; the tool allows 64). Each splash loaded from its delta plays as from its full bake, sample for sample (`docs/PORT_MAP.md`, "SPLASHES", "Checks").
- **Packing:** each delta packed and compiled in (`splash_<d>.bake.pack`, the table above), CMake packing it again when `azcrash.bake.json` changes; the unpack check covers them. A splash needs 16" THIN CRASH's packed bake in the same bundle: the instrument layer resolves it against that by name (`docs/INSTRUMENT.md` section 1.5).
- **Tuning:** `tools/apply_tuning.py` on a splash writes its delta, with its own tuning block and entry values, and leaves the crash's bake as it is; a tuning file for 16" THIN CRASH writes the crash's bake and leaves the splashes as they are (the tool's note names them and says that none of the change reaches them; `docs/TUNING.md`, "Presets made of parts").
- **When the crash changes:** a re-tune reaches no splash. A refit or re-bake of the crash changes what the splashes' lock covers, so the build stops at them with a message ("Part deltas" above): rebuild each on purpose, a new full bake from the new crash, heard by the owner, then a new delta by these steps.

**18" CHINA LOW** (2026-12-15; `docs/PORT_MAP.md`, "18" CHINA LOW"; `docs/BASELINE_MANIFEST.md`, "18" CHINA LOW"). 18" CHINA LOW is one bake, `resources/presets/china_18_low.bake.json`, a delta of 22" SWISH's bake, `resources/presets/swish.bake.json`, with the china rule ("Part deltas" above). Its full bake is a locked file from the project session, `presets/china_18_low/base/china_18_low.bake.json` (MD5 `09637fc164e224fe02958dcb1c518816`): SWISH's bake as at `af3159c` (MD5 `4016ccee7776ecd02700db8757e65de5`, unchanged since `703c7a5`, where the project session took it) derived by the china rule, without SWISH's sizzle chain block, with its own `preset`, `notes`, geometry (18, already set), the tuning block's output gain and EDGE's VELOCITY RANGE, as the owner heard it. The rule data, `presets/china_18_low/data/china_18_low_rule.json` (format `cymbalis-china-rule-data`), holds the rule's values, its voicing and explosive edge, and its three scatter arrays. The delta is made in a work folder, `build/china/` (a build intermediate, never committed):

1. **Copy** the full bake to the work folder.
2. **The notes:** its first note, SWISH's, names the owner; that name becomes "the owner" (the command below), as everywhere in the repo, and nothing else changes.
3. **No level trims.** The level is in the full bake as heard: the tuning block's `output_gain_db`, −12.21 dB, and EDGE's VELOCITY RANGE, +9 dB (`docs/PORT_MAP.md`, "18" CHINA LOW", "Level and VELOCITY RANGE").
4. **The skip thresholds,** measured with the geometry in place (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry, the shoulders included): BELL and BELL_SHOULDER 2.189e-07, BOW and BOW_SHOULDER 1.204e-07, EDGE 2.711e-06.
5. **The delta:** `tools/make_part_delta.py` with the full bake, SWISH's bake and `--derive-china` with the rule data file writes `resources/presets/china_18_low.bake.json` (format version 2): `derive` the china rule's values, voicing, explosive edge and scatter arrays; `base` SWISH's bake, its 900 modes, the checksum of its frequencies (`0x337918b3a3bebc1f`) and its lock (`0xfc2c469b54c0bfa3`); `replace` the full bake's `preset`, `notes`, geometry and tuning block; `entries` every entry's skip threshold and tunable values, whether or not they equal SWISH's.

   | | Bytes | MD5 |
   |---|---|---|
   | Full bake after step 4 | 3,757,502 | `ed990cb0373b0c76d5a39e7d4adfe50b` |
   | Delta | 65,864 | `dc9cbd017a3991488be89e7a13a41b00` |
   | Packed delta | 25,220 | |
   | Packed full bake (for comparison) | 997,894 | |

6. **EDGE SWELL** (since 2026-12-17; "EDGE SWELL" above): D on the delta's `bow_tip` and `bow_shoulder` (the D step), then the loudness tables on the delta, last, measured as it resolves. Both go into the delta; the full bake under `presets/` stays as it is. The table above gives the delta before; its bytes and MD5 since are in "EDGE SWELL" above.

```
mkdir -p build/china
cp presets/china_18_low/base/china_18_low.bake.json build/china/
python3 - build/china/china_18_low.bake.json <<'EOF'
import re, sys
p = sys.argv[1]; t = open(p).read(); i = t.index('"notes"')
m = re.compile(r'\(\w+, 2026-10-17\)').search(t, i)
open(p, 'w').write(t[:m.start()] + '(the owner, 2026-10-17)' + t[m.end():])
EOF
build/tools/cymbalis_trims/cymbalis_trims --bake build/china/china_18_low.bake.json --skip-thresholds --json build/china/skip.json
python tools/set_skip_thresholds.py build/china/china_18_low.bake.json build/china/skip.json
python tools/make_part_delta.py build/china/china_18_low.bake.json resources/presets/swish.bake.json \
    resources/presets/china_18_low.bake.json --derive-china presets/china_18_low/data/china_18_low_rule.json
# the D step ("EDGE SWELL" above) on resources/presets/china_18_low.bake.json, articulations bow_tip bow_shoulder
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/china_18_low.bake.json --loudness --json build/china/loudness.json
python tools/set_loudness_tables.py resources/presets/china_18_low.bake.json build/china/loudness.json
```

- **Checked** (2026-12-15): the delta resolves to its full bake after step 4 in the plugin's loader and in `tools/make_part_delta.py`: every value bit for bit and the keys in order but the rule's `log`, `exp` and `pow` arrays, within 11 units in the last place (the envelopes; `t60_s`, `exc_norm`, `edge_weight`, `bell_weight` and `velw` 2, `mode_step_re` and `_im` 1; the tool allows 64); the two resolvers agree exactly. The china loaded from its delta plays as from its full bake, sample for sample (`docs/PORT_MAP.md`, "18" CHINA LOW", "Checks").
- **Packing:** the delta packed and compiled in (`china_18_low.bake.pack`, the table above), CMake packing it again when `swish.bake.json` changes; the unpack check covers it, with its lock. The china needs 22" SWISH's packed bake in the same bundle: the instrument layer resolves it against that by name (`docs/INSTRUMENT.md` section 1.5).
- **Tuning:** `tools/apply_tuning.py` on the china writes its delta, with its own tuning block and entry values, and leaves SWISH's bake as it is; a tuning file for 22" SWISH writes SWISH's bake and leaves the china as it is (the tool's note names it and says that none of the change reaches it; `docs/TUNING.md`, "Presets made of parts").
- **When SWISH changes:** a re-tune of SWISH does not reach the china. A refit or re-bake of SWISH changes what the china's lock covers, so the build stops at it with a message ("Part deltas" above): rebuild it on purpose, a new full bake from the new SWISH, heard by the owner, then a new delta by these steps.

**15" RAVEN HIHATS since 2026-12-25** (`docs/PORT_MAP.md`, "15" RAVEN HIHATS from 14" THIN DARK HI HATS"; `docs/BASELINE_MANIFEST.md`, "15" RAVEN HIHATS, re-made from 14" THIN DARK HI HATS"). 15" RAVEN HIHATS is one bake, `resources/presets/raven_hihats_15.bake.json`, a full hi-hat bake (no longer a delta) from its locked source data, `presets/raven_hihats_15/from_dark/`, derived from 14" THIN DARK HI HATS' data in the project session. The delta below, compiled in until then, is kept at `presets/raven_hihats_15/delta/` for the hats rule's checks; the full bake it was made from stays in `presets/raven_hihats_15/base/`.

- **The rebuild rule:** bake; its tuning block's stick click (the owner's R3E: every click 6 dB softer, `stick_gain` TIP, BELL, BELL_SHOULDER and BOW_SHOULDER 0.0699, EDGE 0.20945) through a tuning file and `tools/apply_tuning.py`, before the trims; the trims as 14" HI HATS' (EDGE at 0 dB against BOW, capped; TIP, FOOT, SPLASH and BOW_SHOULDER at EDGE's; BELL at TIP's level plus the bell file's `level.target_db_vs_tip`, −1.22 dB, where R3E played it: TIP's level, a first pass, −25.20 dB, so BELL's target −26.42 dB; BELL_SHOULDER at BELL's); the skip thresholds; the size (15); last, the loudness tables.

```
python3 tools/bake_hihat.py --preset-dir presets/raven_hihats_15/from_dark --out resources/presets/raven_hihats_15.bake.json
cat > raven_hihats_15.tuning.json <<'JSON'
{"format": "cymbalis-tuning", "version": 1, "preset": "raven_hihats_15", "bake_format_version": 1,
 "articulations": {"tip": {"stick_gain": 0.0699}, "edge": {"stick_gain": 0.20945}, "bell": {"stick_gain": 0.0699},
                   "bell_shoulder": {"stick_gain": 0.0699}, "bow_shoulder": {"stick_gain": 0.0699}}}
JSON
python3 tools/apply_tuning.py raven_hihats_15.tuning.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/raven_hihats_15.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=0 --peak-limit 0.25365 --same-as TIP=EDGE --same-as FOOT=EDGE --same-as SPLASH=EDGE --same-as BOW_SHOULDER=EDGE --spear-target BELL=-26.42 --same-as BELL_SHOULDER=BELL --json trims.json
python3 tools/set_level_trims.py resources/presets/raven_hihats_15.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/raven_hihats_15.bake.json --skip-thresholds --json skip.json
python3 tools/set_skip_thresholds.py resources/presets/raven_hihats_15.bake.json skip.json
python3 tools/set_geometry.py resources/presets/raven_hihats_15.bake.json --diameter-in 15
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/raven_hihats_15.bake.json --loudness --json loudness.json
python3 tools/set_loudness_tables.py resources/presets/raven_hihats_15.bake.json loudness.json
```

  The result is MD5 `ee3180342e25b395bb8fa9d5aa97e12f` (5,142,168 bytes), made by these steps (2026-12-25, the Linux build machine; the loudness tables were measured before the bell's level was set, which they do not depend on).
- **Level trims:** TIP, EDGE, FOOT, SPLASH and BOW_SHOULDER +3.63 dB (EDGE capped, 10.7 dB under BOW), BELL and BELL_SHOULDER +2.87 dB. Skip thresholds: TIP and BOW_SHOULDER 2.98e-09, EDGE 1.128e-08, FOOT 4.38e-09, SPLASH 4.489e-09, BELL and BELL_SHOULDER 3.307e-09
- **Packing:** packed and compiled in as any bake (`raven_hihats_15.bake.pack`, 1,343,946 bytes from 5,142,168 bytes of JSON); it no longer needs 14" HI HATS' packed bake; the unpack check covers it.
- **Tuning:** `tools/apply_tuning.py` with a tuning file for `raven_hihats_15` writes its bake, as for any one-bake preset.

**15" RAVEN HIHATS until 2026-12-25** (2026-12-19; `docs/PORT_MAP.md`, "15" RAVEN HIHATS"; `docs/BASELINE_MANIFEST.md`, "15" RAVEN HIHATS"). Until 2026-12-25, 15" RAVEN HIHATS was one bake, `resources/presets/raven_hihats_15.bake.json`, a delta of 14" HI HATS' bake, `resources/presets/hihat.bake.json`, with the hats rule ("Part deltas" above). Its full bake is a locked file from the project session, `presets/raven_hihats_15/base/raven_hihats_15.bake.json` (MD5 `32aa9513083655a5e69b737de1e265ac`): 14" HI HATS' bake at `6dcfde7` (MD5 `03887c761b6d8b774c822c91c810a896`) re-voiced by the hats rule, with its own `preset`, `notes`, geometry (15), tuning block (output gain −11.94 dB, TIP OPEN TICK 5.25 dB) and the ATTACK GAIN of TIP, EDGE, BELL, BELL_SHOULDER and BOW_SHOULDER, as the owner heard it; its entries' skip thresholds and loudness tables are the 14" hats'. The rule data, `presets/raven_hihats_15/data/raven_hihats_15_rule.json` (format `cymbalis-hats-rule-data`), holds the rule's values and its 22 band gains. The delta is made in a work folder, `build/raven_hihats_15/` (a build intermediate, never committed):

1. **Copy** the full bake to the work folder.
2. **No level trims.** The level is in the full bake as heard: the tuning block's `output_gain_db`, −11.94 dB (`docs/PORT_MAP.md`, "15" RAVEN HIHATS", "Level, tick and stick").
3. **The skip thresholds,** measured on the full bake (`cymbalis_trims --skip-thresholds`, then `tools/set_skip_thresholds.py`; every entry): TIP and BOW_SHOULDER 8.564e-09, EDGE 3.234e-08, FOOT 8.733e-09, SPLASH 4.395e-09, BELL and BELL_SHOULDER 7.569e-09.
4. **The loudness tables,** measured after them (`cymbalis_trims --loudness`, then `tools/set_loudness_tables.py`).
5. **The delta:** `tools/make_part_delta.py` with the full bake, 14" HI HATS' bake and `--derive-hats` with the rule data file writes `resources/presets/raven_hihats_15.bake.json` (format version 2): `derive` the hats rule's values and band gains; `base` 14" HI HATS' bake, its 683 modes, the checksum of its frequencies and its lock (`0xfe1c1bf94dad1203`); `replace` the full bake's `preset`, `notes`, geometry and tuning block; `entries` every entry's skip threshold, tunable values and loudness table, whether or not they equal the 14" hats'.

   | | Bytes | MD5 |
   |---|---|---|
   | Delta | 19,490 | `0dfbb9af60d31ef1b035543cca42d536` |
   | Packed delta | 4,476 | |
   | Packed full bake of 14" HI HATS (for comparison) | 911,176 | |

```
mkdir -p build/raven_hihats_15
cp presets/raven_hihats_15/base/raven_hihats_15.bake.json build/raven_hihats_15/
build/tools/cymbalis_trims/cymbalis_trims --bake build/raven_hihats_15/raven_hihats_15.bake.json --skip-thresholds --json build/raven_hihats_15/skip.json
python3 tools/set_skip_thresholds.py build/raven_hihats_15/raven_hihats_15.bake.json build/raven_hihats_15/skip.json
build/tools/cymbalis_trims/cymbalis_trims --bake build/raven_hihats_15/raven_hihats_15.bake.json --loudness --json build/raven_hihats_15/loudness.json
python3 tools/set_loudness_tables.py build/raven_hihats_15/raven_hihats_15.bake.json build/raven_hihats_15/loudness.json
python3 tools/make_part_delta.py build/raven_hihats_15/raven_hihats_15.bake.json resources/presets/hihat.bake.json \
    resources/presets/raven_hihats_15.bake.json --derive-hats presets/raven_hihats_15/data/raven_hihats_15_rule.json
```

- **Packing:** the delta packed and compiled in (`raven_hihats_15.bake.pack`, the table above), CMake packing it again when `hihat.bake.json` changes; the unpack check covers it, with its lock. The 15" hats need 14" HI HATS' packed bake in the same bundle: the instrument layer resolves the delta against it by name.
- **Tuning:** `tools/apply_tuning.py` on the 15" hats writes their delta, with its own tuning block and entry values, and leaves 14" HI HATS' bake as it is; a tuning file for 14" HI HATS writes their bake and leaves the 15" hats as they are.
- **When 14" HI HATS change:** a re-tune of the 14" hats does not reach the 15". A refit or re-bake of the 14" hats changes what the 15" hats' lock covers, so the build stops at them with a message ("Part deltas" above): rebuild them on purpose, a new full bake from the new 14" hats, heard by the owner, then a new delta by these steps.

**18" THIN DARK CRASH** (2026-12-16; `docs/PORT_MAP.md`, "18" THIN DARK CRASH"; `docs/BASELINE_MANIFEST.md`, "18" THIN DARK CRASH"). 18" THIN DARK CRASH is one bake, `resources/presets/thin_dark_crash_18.bake.json`. Its source is a locked file from the project session, `presets/thin_dark_crash_18/base/thin_dark_crash_18.bake.json` (MD5 `fee0479b12637320da6fa30d8bcb30bf`): the full bake, built outside the repo from the owner's SPEAR captures with the standard builder, the T60 refit and by ear (`docs/PORT_MAP.md`), with its tuning block, level trims, skip thresholds and geometry (18) in it, as the owner heard it. `tools/bake_preset.py` cannot remake it: its builder data is not in the repo, as PRIMAL STACK's base bakes' is not.

- **The rebuild rule:** copy the base bake to `resources/presets/`, apply the owner's tuning file of 2026-12-16 to it with `tools/apply_tuning.py`, then measure and write the skip thresholds again; since 2026-12-17, then D (the D step) and, last, the loudness tables ("EDGE SWELL" above). There is no `tools/bake_preset.py` step and no geometry to add: it is in the base bake. The tuning file (`thin_dark_crash_18.tuning.json`, saved 2026-12-16T16:12:14.230-08:00) is the owner's and is not in the repo; the values it wrote are listed below, and the bake's tuning block records its name and date.

```
cp presets/thin_dark_crash_18/base/thin_dark_crash_18.bake.json resources/presets/thin_dark_crash_18.bake.json
python3 tools/apply_tuning.py thin_dark_crash_18.tuning.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/thin_dark_crash_18.bake.json --skip-thresholds --json skip.json
python3 tools/set_skip_thresholds.py resources/presets/thin_dark_crash_18.bake.json skip.json
# the D step ("EDGE SWELL" above) on resources/presets/thin_dark_crash_18.bake.json, articulations bow bow_shoulder
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/thin_dark_crash_18.bake.json --loudness --json loudness.json
python3 tools/set_loudness_tables.py resources/presets/thin_dark_crash_18.bake.json loudness.json
```

  The result is MD5 `f0f06edc5881c356b4c00a7eb1ab9f87` (579,699 bytes); until 2026-12-17, without the last three steps, it was `d78aab9a91a5b305292a5986d1fb85b2` (577,649 bytes). The base bake stays as it is, the record of the sound approved when the preset was named.
- **The owner's tuning (2026-12-16), the preset's defaults:** it tunes out a hiss of the EDGE's loud layer near 10.2 kHz (band 20, 9.05–11.4 kHz), mainly by shortening band 20's ring length (×0.307), with its EDGE gain lowered too (−3.99 dB). The hiss comes from how the engine plays that band's data, not from the data (`docs/PORT_MAP.md`, "18" THIN DARK CRASH", "The owner's tuning"). The values, as the Tuning page shows them (the Tuning page compares against this bake, so they show as unmodified; the owner keeps a tuning file of the base bake's values to go back to):
  - **Cymbal:** HIT SCATTER IN 0.199, plate thickness 0.718 mm, hit brightness spread 0.114 dB, wander depth 0.300 and rate 0.648 Hz, edge wander depth 0.602 and rate 0.270, ring length bands 19, 20 and 21 ×1.106, ×0.307 and ×1.235.
  - **EDGE:** level +11.04 dB (was +14.97); band 20's gain −3.99 dB; band 20's attack +0.198 (both layers).
  - **BELL_SHOULDER:** level −5.57 dB (was BELL's −0.93), brightness −0.88 dB/oct, attack time 300 ms, band gains on bands 6–21 and attack gains on bands 12–21.
  - **BOW_SHOULDER:** level −2.13 dB (was BOW's +2.06), band gains on all 22 bands and attack gains on all 22 bands.
  - BELL and BOW are as in the base bake.
- **Skip thresholds** measured again on the tuned bake: BELL 2.675e-7, BOW 2.016e-7, EDGE 2.101e-7, BELL_SHOULDER 9.329e-7, BOW_SHOULDER 4.3e-7.

- **Packing:** packed and compiled in as any bake (`thin_dark_crash_18.bake.pack`, 240,748 bytes from 577,649 bytes of JSON); it has its geometry block, so `tools/pack_bake` takes it; the unpack check covers it, with its lock.
- **Tuning:** `tools/apply_tuning.py` with a tuning file for `thin_dark_crash_18` writes `resources/presets/thin_dark_crash_18.bake.json`, as for any one-bake preset (the owner's tuning above was applied that way); the base bake stays as it is, the record of the approved sound.
- **Its EDGE trim** was capped at a peak of 0.9 measured after the −11 dB output gain (`level_trim.peak_limit` 0.9), not at 0.25365 as the other presets' ("Headroom" below; `docs/PORT_MAP.md`, "18" THIN DARK CRASH", "Level trims and the EDGE's headroom"). Approved by the owner by ear. The owner's tuning took it to +11.04 dB (above).

**20" HEAVY EARTH RIDE** (2026-12-22; `docs/PORT_MAP.md`, "20" HEAVY EARTH RIDE"; `docs/BASELINE_MANIFEST.md`, "20" HEAVY EARTH RIDE"). 20" HEAVY EARTH RIDE is one bake, `resources/presets/heavy_earth_ride.bake.json`. Its source is a locked file from the project session, `presets/heavy_earth_ride/base/heavy_earth_ride.bake.json` (MD5 `e9a7dc5af780617a13bdb76e04d955c1`): the full bake, re-voiced as data from 22" RAVEN MEDIUM-THIN RIDE's compiled-in bake at `d89deaa` (MD5 `f3d51d2ff5add4353ffd3989ba53a2ba`) at RAVEN's pitch, with RAVEN's tuning block (plus the 20 ms frame-decay restart off) and level trims and the levels set in the data. `tools/bake_preset.py` cannot remake it, and its builder is not in the repo. Its bank is RAVEN's but it is a full bake, not a part delta: a refit or re-bake of RAVEN does not reach it, and nothing stops the build when RAVEN changes.

- **The rebuild rule:** copy the base bake, give it its size, then measure and write the skip thresholds and, last, the loudness tables. RAVEN's EDGE SWELL values are already in its tuning block (the D step is not run again); no chain reference (`tools/set_chain_ref.py` covers the six original rides and crashes).

```
cp presets/heavy_earth_ride/base/heavy_earth_ride.bake.json resources/presets/heavy_earth_ride.bake.json
python3 tools/set_geometry.py --diameter-in 20 resources/presets/heavy_earth_ride.bake.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/heavy_earth_ride.bake.json --skip-thresholds --json skip.json
python3 tools/set_skip_thresholds.py resources/presets/heavy_earth_ride.bake.json skip.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/heavy_earth_ride.bake.json --loudness --json loudness.json
python3 tools/set_loudness_tables.py resources/presets/heavy_earth_ride.bake.json loudness.json
```

  The result is MD5 `3cdcc60f03973791d7f093aee6a277b3` (926,224 bytes), made by these steps (2026-12-22, the Linux build machine).
- **Skip thresholds** measured on it: BELL 3.5e-8, BOW 4.353e-7, EDGE 3.227e-7; BELL_SHOULDER and BOW_SHOULDER the same as BELL and BOW.
- **Packing:** packed and compiled in as any bake (`heavy_earth_ride.bake.pack`, 363,393 bytes from 926,224 bytes of JSON); the unpack check covers it, with its lock.
- **Tuning:** `tools/apply_tuning.py` with a tuning file for `heavy_earth_ride` writes `resources/presets/heavy_earth_ride.bake.json`, as for any one-bake preset, and leaves RAVEN's bake as it is; the base bake stays as it is, the record of the approved sound.

A new preset gets its tuning block (the output gain below, and any velocity curve) before its trims are measured: the trims tool measures the reference, Nova, with its −11 dB, so a bake without it would come out 11 dB too quiet once the block is added (Raven, `docs/PORT_MAP.md`, "Raven"; Paper Thin, "Extra Paper Thin Ride 24""; Crash 16, "Crash 16""; Stine, "Stine Flat Ride"; Crash 18, "Crash 18"").

The tuning block also holds EDGE VOICE FROM BOW (`edge_voice_from_bow`, `docs/TUNING.md`), which changes an edge strike's level, and 22" SWISH's edge click and attack, so EDGE is measured with them in place. SMOKE FLAT RIDE was at 0 % (Kris, 2026-10-31), and its bake was main's, unchanged. 20" THIN FLAT RIDE's block does not hold the value, so it starts at 0 %, and its EDGE trim was measured that way. 22" SWISH's EDGE trim was left as it was (measured again it would be −3.88 dB instead of −3.44, under 1 dB). A new value in the block calls for EDGE to be measured again.

Every preset's tuning block also switches HIT VARIATION on (`hit_variation`, with the default spreads, 2026-10-31; `docs/TUNING.md`, "Hit variation"), which moves each strike's position and velocity a little. A trim is the level at the slot's own position, so `tools/cymbalis_trims` switches HIT VARIATION off while it measures, and the trims did not change. On average over many strikes the variation leaves the rows within 0.3 dB of their trims, except the bell rows, which it makes louder: NOVA's BELL2 +1.8 dB and BELL +1.0 dB, 22" RAVEN MEDIUM-THIN RIDE's +0.75 dB.

**14" THIN DARK HI HATS** (2026-12-25; `docs/PORT_MAP.md`, "14" THIN DARK HI HATS"; `docs/BASELINE_MANIFEST.md`, "14" THIN DARK HI HATS"). 14" THIN DARK HI HATS is one bake, `resources/presets/thin_dark_hihats_14.bake.json`, a full hi-hat bake (not a delta) from its locked source data, `presets/thin_dark_hihats_14/`, in the hi-hat format of `presets/hihat/` (made from the owner's recordings in the project session; the recordings are not in this repo). `tools/bake_hihat.py --preset-dir presets/thin_dark_hihats_14` bakes it as it bakes 14" HI HATS (the default folder, whose bake the option leaves as it was), checking the folder's files against the manifest. Since 2026-12-25 the tool's first note names "the owner" where it named him; nothing else in its output changed.

- **The rebuild rule:** bake; the trims as 14" HI HATS' (EDGE at its SPEAR target 0 dB against BOW, capped; TIP, FOOT, SPLASH and BOW_SHOULDER at EDGE's trim; BELL at TIP's level plus the bell file's `level.target_db_vs_tip`, −0.49 dB, so a first measuring pass gives TIP's level, −28.51 dB, and the second the trims, BELL's target −29.0 dB; BELL_SHOULDER at BELL's); the skip thresholds; the size; last, the loudness tables. No EDGE SWELL values (a hi-hat), no chain reference.

```
python3 tools/bake_hihat.py --preset-dir presets/thin_dark_hihats_14 --out resources/presets/thin_dark_hihats_14.bake.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/thin_dark_hihats_14.bake.json --reference resources/presets/nova_ride.bake.json --velocity 1.0 --window 0.5 --spear-target EDGE=0 --peak-limit 0.25365 --same-as TIP=EDGE --same-as FOOT=EDGE --same-as SPLASH=EDGE --same-as BOW_SHOULDER=EDGE --spear-target BELL=-29.0 --same-as BELL_SHOULDER=BELL --json trims.json
python3 tools/set_level_trims.py resources/presets/thin_dark_hihats_14.bake.json trims.json
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/thin_dark_hihats_14.bake.json --skip-thresholds --json skip.json
python3 tools/set_skip_thresholds.py resources/presets/thin_dark_hihats_14.bake.json skip.json
python3 tools/set_geometry.py resources/presets/thin_dark_hihats_14.bake.json --diameter-in 14
build/tools/cymbalis_trims/cymbalis_trims --bake resources/presets/thin_dark_hihats_14.bake.json --loudness --json loudness.json
python3 tools/set_loudness_tables.py resources/presets/thin_dark_hihats_14.bake.json loudness.json
```

  The result is MD5 `e6e1a3f5fa19dc5083f3edcc5fb131ca` (3,642,534 bytes), made by these steps (2026-12-25, the Linux build machine; its `python` block names that machine's versions).
- **Level trims:** TIP, EDGE, FOOT, SPLASH and BOW_SHOULDER −2.42 dB (EDGE capped, 14.13 dB under BOW), BELL and BELL_SHOULDER −2.94 dB. **Skip thresholds:** TIP and BOW_SHOULDER 6.017e-09, EDGE 2.048e-08, FOOT 5.288e-09, SPLASH 5.956e-09, BELL and BELL_SHOULDER 6.204e-09.
- **Packing:** packed and compiled in as any bake (`thin_dark_hihats_14.bake.pack`, 1,049,204 bytes from 3,642,534 bytes of JSON); the unpack check covers it.
- **Tuning:** `tools/apply_tuning.py` with a tuning file for `thin_dark_hihats_14` writes its bake, as for any one-bake preset.

**Headroom (2026-10-25).** The trims match single hits to Nova's BOW (tip) with no headroom, and hits add up while the cymbal rings, so a host's master clipped in normal playing. Every preset therefore has the same cymbal output gain, −11 dB (`output_gain_db` in its tuning block, set with `tools/apply_tuning.py`); the trims, velocity curves and everything else are unchanged. 22" RAVEN MEDIUM-THIN RIDE, 24" EXTRA PAPER-THIN RIDE, 16" THIN CRASH and 18" MEDIUM-THIN CRASH, added later (2026-10-27, 2026-11-21, 2026-11-22 and 2026-11-29), have the same −11 dB; they are not in the table below. 20" THIN FLAT RIDE (2026-11-23), which took SMOKE FLAT RIDE's place, has the same −11 dB; its row was measured the same way when it was added, with HIT VARIATION on as baked, the 16 phase sequences made by playing 0 to 15 silent strikes first. SMOKE FLAT RIDE's row stays as it was measured. 18" THIN DARK CRASH (2026-12-16) has the same −11 dB, but its EDGE's trim was capped at a peak of 0.9 measured after it, so its EDGE sits about 11 dB hotter against its bow than the 0.25365 cap below allows: one hit at velocity 1.0 peaks at about 0.90 before Volume ("18" THIN DARK CRASH" above). Measured in memory through the plugin at 44.1 kHz, Volume 0 dB, velocity 1.0, with a stress pattern (8 s of BOW (tip) eighth notes at 120 BPM with EDGE on every beat 1, then 4 s of EDGE alone on every quarter note), first run after loading:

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
