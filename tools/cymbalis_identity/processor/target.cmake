# The processor identity driver's target (tools/cymbalis_identity/processor/run.sh), added to any Cymbalis
# tree's build, REF's included, without changing its CMakeLists.txt: run.sh configures each tree with
# -DCMAKE_PROJECT_Cymbalis_INCLUDE=<this file>. CMake includes it at the end of project(Cymbalis), before the
# tree defines its targets, so the first include only defers a second one to the end of the top-level
# CMakeLists.txt, which adds CymbalisProcessorIdentity: main.cpp here with the tree's processor and editor
# sources (CYMBALIS_PLUGIN_SOURCES, and the cymbal page's, shared/cymbal_ui, where the tree has them), linked as
# the tree links its other tools that compile them in.
if(NOT CYMBALIS_PROCESSOR_IDENTITY_DEFERRED)
    set(CYMBALIS_PROCESSOR_IDENTITY_DEFERRED ON)
    set(CYMBALIS_PROCESSOR_IDENTITY_DIR "${CMAKE_CURRENT_LIST_DIR}")
    # A deferred call's arguments are evaluated when it runs: the file's path goes in as text.
    cmake_language(EVAL CODE "cmake_language(DEFER DIRECTORY \"${CMAKE_SOURCE_DIR}\" CALL include \"${CMAKE_CURRENT_LIST_FILE}\")")
    return()
endif()

juce_add_console_app(CymbalisProcessorIdentity)
target_sources(CymbalisProcessorIdentity PRIVATE "${CYMBALIS_PROCESSOR_IDENTITY_DIR}/main.cpp" ${CYMBALIS_PLUGIN_SOURCES})
target_include_directories(CymbalisProcessorIdentity PRIVATE ${CYMBALIS_INCLUDE_DIRS})
target_compile_definitions(CymbalisProcessorIdentity PRIVATE
    JucePlugin_Name="Cymbalis"
    JUCE_WEB_BROWSER=0
    JUCE_USE_CURL=0
)
# A tree whose processor reads its packed presets from files (since 2026-12-26: from the plugin bundle, and in
# a tool from the build's folder) says how; a tree before that compiles them in (CymbalisBinaryData).
if(DEFINED CYMBALIS_TOOL_DEFINITIONS)
    target_compile_definitions(CymbalisProcessorIdentity PRIVATE ${CYMBALIS_TOOL_DEFINITIONS})
endif()
if(TARGET CymbalisPacks)
    add_dependencies(CymbalisProcessorIdentity CymbalisPacks)
endif()
if(APPLE)
    target_compile_options(CymbalisProcessorIdentity PRIVATE -Xarch_x86_64 -msse4.1)
endif()
set(CYMBALIS_PROCESSOR_IDENTITY_LIBS CymbalisBinaryData)
if(TARGET cymbalis_cymbal_ui) # the cymbal page's sources (shared/cymbal_ui), in trees that have it
    list(APPEND CYMBALIS_PROCESSOR_IDENTITY_LIBS cymbalis_cymbal_ui)
endif()
if(TARGET cymbalis_tuning_files) # the tuning file format (shared/cymbal_tuning), in trees that have it
    list(APPEND CYMBALIS_PROCESSOR_IDENTITY_LIBS cymbalis_tuning_files)
endif()
if(TARGET cymbalis_instrument) # the cymbal instrument layer (shared/cymbal), in trees that have it
    list(APPEND CYMBALIS_PROCESSOR_IDENTITY_LIBS cymbalis_instrument)
endif()
list(APPEND CYMBALIS_PROCESSOR_IDENTITY_LIBS cymbalis_fast)
if(TARGET dhbundle) # the bundle reader (shared/dhbundle), in trees that read their packs from files
    list(APPEND CYMBALIS_PROCESSOR_IDENTITY_LIBS dhbundle)
endif()
target_link_libraries(CymbalisProcessorIdentity
    PRIVATE
        ${CYMBALIS_PROCESSOR_IDENTITY_LIBS}
        juce::juce_audio_utils
        juce::juce_audio_processors
        juce::juce_dsp
        juce::juce_opengl
    PUBLIC
        juce::juce_recommended_config_flags
        juce::juce_recommended_warning_flags
)
