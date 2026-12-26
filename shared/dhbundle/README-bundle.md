# dhbundle: data files in a plugin bundle's resources folder

Plain C++17, no JUCE, no dependency on the project that includes it (`add_subdirectory(shared/dhbundle)`, link `dhbundle`). Cymbalis reads its packed presets with it (since 2026-12-26). Modalis is to read its drums' packed kit and the kit cymbals' presets the same way, with this code, after a pin move (the merge plan, item 4h step 2).

## Why

A plugin's compiled-in data (JUCE's BinaryData) is part of its code. A macOS plugin's code is a universal binary with one slice per architecture (arm64 and x86_64), so compiled-in data is carried twice in every bundle, and once more in every format's bundle (VST3, AU). Data kept as files in the bundle's resources folder is carried once per bundle, shared by both slices. Cymbalis's packed presets are about 9.3 MB, so each universal bundle is about 9.3 MB smaller, about 18.5 MB across the VST3 and AU.

## Where the files are

A plugin bundle is a folder. Its code and its resources folder:

| Bundle | Code | Resources |
|---|---|---|
| macOS VST3 `<name>.vst3` | `Contents/MacOS/<name>` (universal) | `Contents/Resources` |
| macOS AU `<name>.component` | `Contents/MacOS/<name>` (universal) | `Contents/Resources` |
| Linux VST3 `<name>.vst3` | `Contents/<arch>-linux/<name>.so` | `Contents/Resources` |

Each format's bundle carries its own copy: the AU cannot read the VST3's files, since either may be installed without the other. The files stay inside the bundle, never elsewhere on the machine: the plugin is still one `.vst3` and one `.component`, installed as before, and the code signature (ad-hoc, or Developer ID later) seals the resources folder with the code.

## The interface (`DhBundle.h`)

- **`resourcesFolderOf (const void* addressInCode)`**: the resources folder of the bundle whose code holds that address. The plugin passes the address of one of its own objects. `dladdr` gives the path of the loaded binary that holds it: the plugin's, even though the code doing the asking is a static library linked into it, and not the host's. The path is resolved (`realpath`) and must end in `Contents/MacOS/<file>` or `Contents/<arch>-linux/<file>`; its resources folder is then `Contents/Resources`. Anything else, such as a console tool, gives an empty string. On Windows (no `dladdr`; not built today) it gives an empty string too.
- **`resourcesFolderForBinary (path)`**: that rule on a path alone, for tests.
- **`FileFolder (folder)` / `find (name, size)`**: the files of one folder, each read whole the first time it is asked for and kept, unchanged, while the object lives. The bytes stay valid for as long as the object does. It is thread-safe, refuses a name with a folder in it, `.` or `..`, and gives null for a missing or unreadable file. It allocates and reads files, so it is never used on an audio thread.

## How Cymbalis uses it

- **Build (`CMakeLists.txt`):** `tools/pack_bake` packs every bake into `<build>/presets/<preset>.bake.pack` (target `CymbalisPacks`). For each format, a copy step empties `<bundle>/Contents/Resources/presets` and copies every pack into it, whenever a pack changes. The step runs before the format's plugin target links, so the plugin's ad-hoc signature (JUCE's, and CI's `codesign --force --deep`) covers the packs. The packs are no longer in BinaryData; the UI artwork and fonts still are.
- **Plugin (`plugin/PluginProcessor.cpp`):** when an instance is made, a `FileFolder` on `<resources>/presets` serves the preset library's pack lookup (`PresetLibrary::load`; `docs/INSTRUMENT.md` section 1.5), and is dropped once the library has loaded. Every preset is read from that one folder. A missing pack (or a missing folder) leaves its preset silent, with its error text on the CYMBAL page ("the ... preset is missing from the plugin"), as a damaged pack does, and every other preset loads.
- **Tools that compile the processor in** (`CymbalisSnapshot`, `cymbalis_chain_off`, `CymbalisUiTest`'s `hits` mode, the processor identity driver) are not in a plugin bundle. They read `<build>/presets` instead: `CYMBALIS_TOOL_PACK_DIR`, which CMake defines for those targets only (`CYMBALIS_TOOL_DEFINITIONS`), never for the plugin.

## Checks

- **`dhbundle_selftest`** (`test/selftest.cpp`, well under a second; CI on every build):
  - the rule on paths;
  - the test library (`test/testlib.cpp`) copied into a fake VST3 bundle, loaded, and finding that bundle's resources folder from its own code;
  - the program itself, not in a bundle, finding none;
  - `FileFolder` reading a file, keeping it (the same bytes when the file changes after), an empty file, a missing one and refused names.
- **`cymbalis_bundlecheck`** (`tools/cymbalis_bundlecheck`; CI on every build, after signing):
  - each bundle's `Contents/Resources/presets` holds exactly the build's packs, byte for byte;
  - the plugin, hosted with JUCE's plugin hosting as a DAW hosts it, plays its first preset from them (a plugin that finds no packs is silent; the instrument test and the unpack check cover each pack loading);
  - VST3 and AU, and the VST3 again on its x86_64 slice under Rosetta.

## For Modalis (merge plan, item 4h step 2)

At the pin move that brings this folder:

- `add_subdirectory(third_party/cymbalis/shared/dhbundle)` and link `dhbundle`.
- Take the cymbal presets out of Modalis's BinaryData and copy its packs (Cymbalis's presets, packed with Cymbalis's packer, as today) into each of its own bundles' `Contents/Resources`. Then do the same for its drums' packed kit, in a folder of its own, e.g. `Contents/Resources/kit`.
- Read them with a `FileFolder` on the folder `resourcesFolderOf` gives for one of Modalis's own objects.
- The instrument layer's `PackedLookup` (by name) is unchanged, so only Modalis's shell changes.
- Its tools that compile the processor in read its build's folders, as Cymbalis's do.
- Add a bundle check of its own: each bundle's packs byte for byte against its build's, and the plugin hosted, playing.
