# cymbalis_tuning_files — the tuning file format (TuningFields: what the TUNING page shows for each value, and how a
# tuning file is written and read, docs/TUNING.md) and the tuning files in the plugin bundle (BundleTuning:
# Contents/Resources/tuning, read when the plugin starts). Shared so that Modalis reads a tuning file saved by
# Cymbalis by exactly the same rules. Tuning code only: build it with CYMBALIS_WITH_TUNING (cymbalis_fast's
# CYMBALIS_TUNING). It needs JUCE's core module (juce::String, juce::JSON) and the cymbal instrument layer
# (cymbalis_instrument). An INTERFACE library, as cymbalis_cymbal_ui: its sources are compiled into each target that
# links it, with that target's JUCE modules and flags. Cymbalis links it; Modalis can do the same from its Cymbalis
# submodule.

add_library(cymbalis_tuning_files INTERFACE)
target_include_directories(cymbalis_tuning_files INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cymbalis_tuning_files INTERFACE
    cymbalis_instrument
    juce::juce_core
)
target_sources(cymbalis_tuning_files INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/TuningFields.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/BundleTuning.cpp
)
