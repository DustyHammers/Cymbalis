cmake_minimum_required(VERSION 3.22)

# Must be set before project() so it applies to every target, including JUCE's helpers.
set(CMAKE_OSX_DEPLOYMENT_TARGET "11.0" CACHE STRING "Minimum macOS version")

project(Cymbalis VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# OFF builds only the DSP engine and its console tools, without fetching JUCE
# (used by the A/B render job).
option(CYMBALIS_BUILD_PLUGIN "Build the JUCE plugin (VST3/AU)" ON)

# ON (the default): Cymbalis has the TUNING page, live tuning, tuning files and tuning in
# the session (docs/TUNING.md). OFF builds a lean Cymbalis without any of the tuning code,
# under the same identity. The code tests the macro CYMBALIS_TUNING, which the engine
# library (plugin/dsp) passes on to everything that links it.
option(CYMBALIS_WITH_TUNING "Build Cymbalis with the TUNING page" ON)

# ---------------------------------------------------------------------------
# DSP engine (C++ port of the Python V19 engine) and the A/B console renderer
# ---------------------------------------------------------------------------
# dhpool: the real-time job pool shared with Tympanis (shared/dhpool/README-pool.md)
add_subdirectory(shared/dhpool)
# velmap: the VELOCITY MAP's maths, shared by the drums (Modalis) and the cymbals (docs/VELOCITY_MAP.md)
add_subdirectory(shared/velmap)
# dhbundle: data files kept once in a plugin bundle's resources folder, shared with Modalis
# (shared/dhbundle/README-bundle.md): the packed presets since 2026-12-26
add_subdirectory(shared/dhbundle)
add_subdirectory(plugin/dsp)
# cymbalis_instrument: the cymbal instrument layer, free of JUCE (docs/INSTRUMENT.md)
add_subdirectory(shared/cymbal)
add_subdirectory(tools/cymbalis_render)
add_subdirectory(tools/cymbalis_bench)
add_subdirectory(tools/cymbalis_trims)
add_subdirectory(tools/cymbalis_edgering)
add_subdirectory(tools/cymbalis_edgeclick)
add_subdirectory(tools/cymbalis_brightness)

if(NOT CYMBALIS_BUILD_PLUGIN)
    return()
endif()

# ---------------------------------------------------------------------------
# JUCE (pinned)
# ---------------------------------------------------------------------------
include(FetchContent)
FetchContent_Declare(
    JUCE
    GIT_REPOSITORY https://github.com/juce-framework/JUCE.git
    GIT_TAG        7.0.12
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(JUCE)

# cymbalis_cymbal_ui: the cymbal page as shared components, bound to the selected cymbal through an interface
# (docs/CYMBAL_PAGE.md); an INTERFACE library whose sources the editor's targets compile in.
add_subdirectory(shared/cymbal_ui)

# cymbalis_tuning_files: the tuning file format and the tuning files in the plugin bundle (docs/TUNING.md, "Tuning
# files in the bundle"); shared so Modalis reads a tuning file by the same rules. Tuning code only.
set(CYMBALIS_TUNING_LIBS)
if(CYMBALIS_WITH_TUNING)
    add_subdirectory(shared/cymbal_tuning)
    set(CYMBALIS_TUNING_LIBS cymbalis_tuning_files)
endif()

# ---------------------------------------------------------------------------
# Plugin identity
#   Codes are 4 characters. AU rules: manufacturer code needs an upper-case
#   first letter; plugin code needs exactly one upper-case letter.
#   Changing either code changes the plugin's ID as seen by DAWs.
# ---------------------------------------------------------------------------
if(APPLE)
    set(CYMBALIS_FORMATS VST3 AU)
else()
    set(CYMBALIS_FORMATS VST3)   # Linux is only used for local compile checks
endif()

juce_add_plugin(Cymbalis
    COMPANY_NAME                "DHammers"
    BUNDLE_ID                   "com.dhammers.cymbalis"
    PLUGIN_MANUFACTURER_CODE    Dham
    PLUGIN_CODE                 Cymb
    PRODUCT_NAME                "Cymbalis"
    FORMATS                     ${CYMBALIS_FORMATS}
    IS_SYNTH                    TRUE
    NEEDS_MIDI_INPUT            TRUE
    NEEDS_MIDI_OUTPUT           FALSE
    IS_MIDI_EFFECT              FALSE
    EDITOR_WANTS_KEYBOARD_FOCUS FALSE
    COPY_PLUGIN_AFTER_BUILD     FALSE
    VST3_CATEGORIES             Instrument Drum
    AU_MAIN_TYPE                kAudioUnitType_MusicDevice
)

# ---------------------------------------------------------------------------
# Packed presets. The JSON bakes in resources/presets/ (nl_amount 0, written by
# tools/bake_preset.py; the hi-hat's by tools/bake_hihat.py; 20" 13" 9" PRIMAL STACK's three parts' by
# tools/add_stack_rows.py and tools/merge_stack_part.py) are the source; at build time tools/pack_bake
# packs each into the compact form the plugin reads (plugin/PackedBake.h, docs/BUILDS.md). Since 2026-12-26
# the packs are files in each plugin bundle's resources, Contents/Resources/presets, once for every
# architecture (docs/BUILDS.md, "Packed presets in the bundle"); until then they were compiled into the code.
# ---------------------------------------------------------------------------
juce_add_console_app(CymbalisPackBake PRODUCT_NAME "cymbalis_pack_bake")
target_sources(CymbalisPackBake PRIVATE tools/pack_bake/main.cpp plugin/PackedBake.cpp)
target_include_directories(CymbalisPackBake PRIVATE plugin)
target_compile_definitions(CymbalisPackBake PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(CymbalisPackBake
    PRIVATE
        cymbalis_engine
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# cymbalis_unpack_check: the instrument layer's unpack (shared/cymbal/BakeUnpack.h, the system zlib) against
# the JUCE unpack above, on every packed preset and damaged copies of each: the same tree or the same error
# (docs/INSTRUMENT.md). CI runs it on the packed presets of every build.
juce_add_console_app(CymbalisUnpackCheck PRODUCT_NAME "cymbalis_unpack_check")
target_sources(CymbalisUnpackCheck PRIVATE tools/pack_bake/unpack_check.cpp plugin/PackedBake.cpp)
target_include_directories(CymbalisUnpackCheck PRIVATE plugin)
target_compile_definitions(CymbalisUnpackCheck PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(CymbalisUnpackCheck
    PRIVATE
        cymbalis_instrument
        juce::juce_core
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

set(CYMBALIS_PACKED_PRESETS)
foreach(preset nova_ride stine_flat_ride hammered_thin_ride swish raven paperthin azcrash crash18
               primal_stack_china primal_stack_hats primal_stack_chime
               chime_stack_9_6_chime_9 chime_stack_9_6_chime_6 chime_stack_10_7_chime_10 chime_stack_10_7_chime_7
               splash_10 splash_8 splash_6 china_18_low thin_dark_crash_18
               medium_thin_hihats_14 medium_turk_hihats_14
               heavy_earth_ride medium_turk_ride_21 medium_swish_24)
    set(json "${CMAKE_CURRENT_SOURCE_DIR}/resources/presets/${preset}.bake.json")
    set(packed "${CMAKE_CURRENT_BINARY_DIR}/presets/${preset}.bake.pack")
    # A part delta (plugin/dsp/PartDelta.h; docs/BUILDS.md, "Part deltas") is packed as it is and checked
    # against its base bake, which it names: packed again when either changes.
    set(base_json)
    file(READ "${json}" head LIMIT 200)
    if(head MATCHES "\"format\": *\"cymbalis-part-delta\"")
        file(READ "${json}" delta_text)
        string(JSON base_file GET "${delta_text}" base file)
        set(base_json "${CMAKE_CURRENT_SOURCE_DIR}/resources/presets/${base_file}")
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${json}")
    endif()
    add_custom_command(OUTPUT "${packed}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/presets"
        COMMAND CymbalisPackBake "${json}" "${packed}"
        DEPENDS CymbalisPackBake "${json}" ${base_json}
        COMMENT "Packing ${preset}.bake.json"
        VERBATIM)
    list(APPEND CYMBALIS_PACKED_PRESETS "${packed}")
endforeach()
# Every pack, made by building this target (the plugin's formats and the tools below depend on it).
add_custom_target(CymbalisPacks DEPENDS ${CYMBALIS_PACKED_PRESETS})
# The tools that compile the processor in (not in a plugin bundle) read the packs from the build's folder:
# CYMBALIS_TOOL_PACK_DIR (plugin/PluginProcessor.cpp). Never set for the plugin.
set(CYMBALIS_TOOL_DEFINITIONS CYMBALIS_TOOL_PACK_DIR="${CMAKE_CURRENT_BINARY_DIR}/presets")

# ---------------------------------------------------------------------------
# Compiled-in resources: the UI artwork and fonts (the packed presets until 2026-12-26). The presets' photos
# in resources/ui/ are references only: the editor draws a wireframe cymbal instead
# (docs/UI_SPEC.md section 11). Calibri Light is used when resources/ui/calibril.ttf exists;
# Carlito Regular stands in until then. Pinyon Script draws the DHammers logo (UI_SPEC
# section 4). Both fonts are under the SIL Open Font License 1.1 (their licence files are next
# to them in resources/ui/; docs/BUILDS.md).
# ---------------------------------------------------------------------------
set(CYMBALIS_RESOURCES
    resources/ui/CYMBALIS_Background_logo.png
    resources/ui/Carlito-Regular.ttf
    resources/ui/PinyonScript-Regular.ttf
)
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/resources/ui/calibril.ttf")
    list(APPEND CYMBALIS_RESOURCES resources/ui/calibril.ttf)
endif()
juce_add_binary_data(CymbalisBinaryData
    HEADER_NAME BinaryData.h
    NAMESPACE BinaryData
    SOURCES ${CYMBALIS_RESOURCES}
)
set_target_properties(CymbalisBinaryData PROPERTIES POSITION_INDEPENDENT_CODE ON)

set(CYMBALIS_PLUGIN_SOURCES
    plugin/PluginProcessor.cpp
    plugin/CymbalisPageModel.cpp
    plugin/PluginEditor.cpp
    plugin/ui/UiAssets.cpp
)
set(CYMBALIS_INCLUDE_DIRS plugin)
if(CYMBALIS_WITH_TUNING)
    list(APPEND CYMBALIS_PLUGIN_SOURCES
        plugin/tuning/TuningProcessor.cpp
        plugin/tuning/TuningWindow.cpp
        plugin/tuning/ModesView.cpp
    )
    list(APPEND CYMBALIS_INCLUDE_DIRS plugin/tuning)
endif()
target_sources(Cymbalis PRIVATE ${CYMBALIS_PLUGIN_SOURCES})
target_include_directories(Cymbalis PRIVATE ${CYMBALIS_INCLUDE_DIRS})

target_compile_definitions(Cymbalis PUBLIC
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    JUCE_VST3_CAN_REPLACE_VST2=0
    # No "Made with JUCE" splash: Kris's JUCE licence permits it (2026-11-23; docs/BUILDS.md).
    JUCE_DISPLAY_SPLASH_SCREEN=0
)

# ---------------------------------------------------------------------------
# Architecture flags
#   x86_64 slice is capped at SSE4.1 so the plugin never emits AVX
#   (port spec risk: AVX under Rosetta 2 = hard crash).
#   -Xarch_x86_64 applies the flag to the Intel slice only in universal builds.
# ---------------------------------------------------------------------------
if(APPLE)
    target_compile_options(Cymbalis PRIVATE -Xarch_x86_64 -msse4.1)
endif()

target_link_libraries(Cymbalis
    PRIVATE
        CymbalisBinaryData
        cymbalis_cymbal_ui # the cymbal page's sources (shared/cymbal_ui), before the instrument layer it needs
        ${CYMBALIS_TUNING_LIBS} # the tuning file format and the bundle's tuning files (shared/cymbal_tuning)
        cymbalis_instrument # before cymbalis_fast, which it links: one copy on the link line
        cymbalis_fast
        dhbundle
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_lto_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# The packed presets in each format's bundle (docs/BUILDS.md, "Packed presets in the bundle"):
# <bundle>/Contents/Resources/presets/<preset>.bake.pack, one copy for every architecture, beside the code
# (<bundle>/Contents/MacOS on macOS, Contents/<arch>-linux on Linux). Each format's copy step runs before its
# plugin target, so its ad-hoc signature (JUCE's, and CI's) covers them, and again whenever a pack changes; the
# folder is emptied first, so a pack no longer built doesn't stay. The same step makes the bundle's empty tuning
# folder, Contents/Resources/tuning (docs/TUNING.md, "Tuning files in the bundle"), where the owner puts a tuning
# file to override a preset's bake; nothing is copied into it and it is never emptied.
# ---------------------------------------------------------------------------
foreach(format IN LISTS CYMBALIS_FORMATS)
    set(plugin_target Cymbalis_${format})
    set(dest "$<TARGET_FILE_DIR:${plugin_target}>/../Resources/presets")
    set(tuning_dest "$<TARGET_FILE_DIR:${plugin_target}>/../Resources/tuning")
    set(stamp "${CMAKE_CURRENT_BINARY_DIR}/presets/${format}.copied")
    add_custom_command(OUTPUT "${stamp}"
        COMMAND "${CMAKE_COMMAND}" -E rm -rf "${dest}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${dest}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${tuning_dest}"
        COMMAND "${CMAKE_COMMAND}" -E copy ${CYMBALIS_PACKED_PRESETS} "${dest}"
        COMMAND "${CMAKE_COMMAND}" -E touch "${stamp}"
        DEPENDS ${CYMBALIS_PACKED_PRESETS}
        COMMENT "Copying the packed presets into the ${format} bundle"
        VERBATIM)
    add_custom_target(${plugin_target}_Presets DEPENDS "${stamp}")
    add_dependencies(${plugin_target} ${plugin_target}_Presets)
endforeach()

# ---------------------------------------------------------------------------
# cymbalis_bundlecheck: a built bundle carries the build's packs and every preset plays from them, the bundle
# hosted with JUCE's plugin hosting (tools/cymbalis_bundlecheck/main.cpp; docs/BUILDS.md, "Packed presets in the
# bundle"). CI runs it on both formats of every build.
# ---------------------------------------------------------------------------
juce_add_console_app(CymbalisBundleCheck PRODUCT_NAME "cymbalis_bundlecheck")
target_sources(CymbalisBundleCheck PRIVATE tools/cymbalis_bundlecheck/main.cpp)
target_include_directories(CymbalisBundleCheck PRIVATE shared/cymbal)
target_compile_definitions(CymbalisBundleCheck PRIVATE
    JUCE_PLUGINHOST_VST3=1
    JUCE_PLUGINHOST_AU=1
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)
if(APPLE)
    target_compile_options(CymbalisBundleCheck PRIVATE -Xarch_x86_64 -msse4.1)
endif()
target_link_libraries(CymbalisBundleCheck
    PRIVATE
        cymbalis_instrument
        juce::juce_audio_processors
        juce::juce_audio_utils
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# CymbalisSnapshot: renders the editor to PNG, 1536x1024 and 960x640 and one 1536x1024 PNG per
# preset (not run in CI; the cymbal drawn still, without OpenGL)
# ---------------------------------------------------------------------------
juce_add_console_app(CymbalisSnapshot)
target_sources(CymbalisSnapshot PRIVATE tools/cymbalis_snapshot/main.cpp ${CYMBALIS_PLUGIN_SOURCES})
target_include_directories(CymbalisSnapshot PRIVATE ${CYMBALIS_INCLUDE_DIRS})
target_compile_definitions(CymbalisSnapshot PRIVATE
    JucePlugin_Name="Cymbalis"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
    ${CYMBALIS_TOOL_DEFINITIONS}
)
add_dependencies(CymbalisSnapshot CymbalisPacks)
if(APPLE)
    target_compile_options(CymbalisSnapshot PRIVATE -Xarch_x86_64 -msse4.1)
endif()
target_link_libraries(CymbalisSnapshot
    PRIVATE
        CymbalisBinaryData
        cymbalis_cymbal_ui
        ${CYMBALIS_TUNING_LIBS}
        cymbalis_instrument
        cymbalis_fast
        dhbundle
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# CymbalPageTest: the cymbal page (shared/cymbal_ui, docs/CYMBAL_PAGE.md) with another owner: its groups
# against a fake CymbalPageModel, placed in a layout of their own and drawn off screen
# (tools/cymbal_page_test/main.cpp). Nothing of Cymbalis's shell is compiled in: no processor, editor,
# plugin/ include path or binary data. CI runs it on every build.
# ---------------------------------------------------------------------------
juce_add_console_app(CymbalPageTest)
target_sources(CymbalPageTest PRIVATE tools/cymbal_page_test/main.cpp)
target_compile_definitions(CymbalPageTest PRIVATE JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
if(APPLE)
    target_compile_options(CymbalPageTest PRIVATE -Xarch_x86_64 -msse4.1)
endif()
target_link_libraries(CymbalPageTest
    PRIVATE
        cymbalis_cymbal_ui
        juce::juce_gui_basics
        juce::juce_opengl
        juce::juce_audio_processors
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)

# ---------------------------------------------------------------------------
# cymbalis_chain_off: the sizzle chain cannot change the sound once it is off, its engine and
# its processor paths against a chain never on, sample by sample (tools/cymbalis_identity/
# ChainOff.cpp; docs/PORT_MAP.md, "Sizzle chain"). In memory; CI runs its reduced set on every
# pull request and its full set with full_tests. The processor is compiled in (with the tuning
# code, which the cases use), as for CymbalisSnapshot.
# ---------------------------------------------------------------------------
if(CYMBALIS_WITH_TUNING)
    juce_add_console_app(CymbalisChainOff PRODUCT_NAME "cymbalis_chain_off")
    target_sources(CymbalisChainOff PRIVATE tools/cymbalis_identity/ChainOff.cpp ${CYMBALIS_PLUGIN_SOURCES})
    target_include_directories(CymbalisChainOff PRIVATE ${CYMBALIS_INCLUDE_DIRS})
    target_compile_definitions(CymbalisChainOff PRIVATE
        JucePlugin_Name="Cymbalis"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        ${CYMBALIS_TOOL_DEFINITIONS}
    )
    add_dependencies(CymbalisChainOff CymbalisPacks)
    if(APPLE)
        target_compile_options(CymbalisChainOff PRIVATE -Xarch_x86_64 -msse4.1)
    endif()
    target_link_libraries(CymbalisChainOff
        PRIVATE
            CymbalisBinaryData
            cymbalis_cymbal_ui
            ${CYMBALIS_TUNING_LIBS}
            cymbalis_instrument
            cymbalis_fast
            dhbundle
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_opengl
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

# ---------------------------------------------------------------------------
# CymbalisWidthCheck: WIDTH, the stereo image before Pan, on the processor in memory against one at 100 %, sample by
# sample, and its session value (tools/cymbalis_width_check/main.cpp; docs/UI_SPEC.md section 9). CI runs it on every
# build. The processor is compiled in, as for CymbalisChainOff.
# ---------------------------------------------------------------------------
if(CYMBALIS_WITH_TUNING)
    juce_add_console_app(CymbalisWidthCheck PRODUCT_NAME "cymbalis_width_check")
    target_sources(CymbalisWidthCheck PRIVATE tools/cymbalis_width_check/main.cpp ${CYMBALIS_PLUGIN_SOURCES})
    target_include_directories(CymbalisWidthCheck PRIVATE ${CYMBALIS_INCLUDE_DIRS})
    target_compile_definitions(CymbalisWidthCheck PRIVATE
        JucePlugin_Name="Cymbalis"
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        ${CYMBALIS_TOOL_DEFINITIONS}
    )
    add_dependencies(CymbalisWidthCheck CymbalisPacks)
    if(APPLE)
        target_compile_options(CymbalisWidthCheck PRIVATE -Xarch_x86_64 -msse4.1)
    endif()
    target_link_libraries(CymbalisWidthCheck
        PRIVATE
            CymbalisBinaryData
            cymbalis_cymbal_ui
            ${CYMBALIS_TUNING_LIBS}
            cymbalis_instrument
            cymbalis_fast
            dhbundle
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_opengl
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()

# ---------------------------------------------------------------------------
# CymbalisUiTest (macOS): hosts the built AU or VST3 with JUCE's hosting code,
# posts real mouse events to its editor window and checks the result in the
# plugin's saved state. CI runs it on both formats.
# ---------------------------------------------------------------------------
if(APPLE)
    # Its "hits" mode times Cymbalis's own processor and editor, so their sources are
    # compiled in too (as CymbalisSnapshot does).
    juce_add_gui_app(CymbalisUiTest)
    target_sources(CymbalisUiTest PRIVATE
        tools/cymbalis_uitest/main.cpp
        tools/cymbalis_uitest/MacEvents.mm
        tools/cymbalis_uitest/HitTiming.cpp
        ${CYMBALIS_PLUGIN_SOURCES}
    )
    target_include_directories(CymbalisUiTest PRIVATE tools/cymbalis_uitest ${CYMBALIS_INCLUDE_DIRS})
    target_compile_definitions(CymbalisUiTest PRIVATE
        JucePlugin_Name="Cymbalis"
        JUCE_PLUGINHOST_VST3=1
        JUCE_PLUGINHOST_AU=1
        JUCE_WEB_BROWSER=0
        JUCE_USE_CURL=0
        ${CYMBALIS_TOOL_DEFINITIONS} # its "hits" mode's processor; the plugins it hosts read their own bundles
    )
    add_dependencies(CymbalisUiTest CymbalisPacks)
    target_compile_options(CymbalisUiTest PRIVATE -Xarch_x86_64 -msse4.1)
    target_link_libraries(CymbalisUiTest
        PRIVATE
            CymbalisBinaryData
            cymbalis_cymbal_ui
            ${CYMBALIS_TUNING_LIBS}
            cymbalis_instrument
            cymbalis_fast
            dhbundle
            juce::juce_audio_utils
            juce::juce_audio_processors
            juce::juce_dsp
            juce::juce_opengl
        PUBLIC
            juce::juce_recommended_config_flags
            juce::juce_recommended_warning_flags
    )
endif()
