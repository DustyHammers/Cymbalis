# cymbalis_cymbal_ui — the cymbal page as shared components (docs/CYMBAL_PAGE.md): the cymbal area with its hit
# display, the hi-hat's pedal, the rows column and the knob row, bound to the selected cymbal through
# CymbalPageModel. It needs JUCE (juce_gui_basics, juce_opengl, and juce_audio_processors for the knobs'
# parameters) and the cymbal instrument layer (cymbalis_instrument: SlotTable.h, HitEvent, Stick). It has no
# fonts or images of its own: the owner gives them. An INTERFACE library: its sources are compiled into each
# target that links it, with that target's JUCE modules and flags, as Cymbalis's own editor sources are.
# Cymbalis links it; Modalis does the same from its Cymbalis submodule.

add_library(cymbalis_cymbal_ui INTERFACE)
target_include_directories(cymbalis_cymbal_ui INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(cymbalis_cymbal_ui INTERFACE
    cymbalis_instrument
    juce::juce_gui_basics
    juce::juce_opengl
    juce::juce_audio_processors
)
target_sources(cymbalis_cymbal_ui INTERFACE
    ${CMAKE_CURRENT_SOURCE_DIR}/ChainDrawing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/JingleDrawing.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/JinglePanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/SizzlePanel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CymbalHardware.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CymbalModel.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CymbalPage.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/CymbalView.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/HiHatPedal.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/HitDisplay.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/KnobRow.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PageLook.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/PageWidgets.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/RowsColumn.cpp
    ${CMAKE_CURRENT_SOURCE_DIR}/VelocityMapWindow.cpp
)
