# cymbalis_instrument — the cymbal instrument layer (docs/INSTRUMENT.md): what a plugin needs to play one
# cymbal besides its engine, free of JUCE. Plain C++17; it needs cymbalis_fast (plugin/dsp, add_subdirectory
# it first) and the system zlib (the packed presets). Cymbalis's processor is a JUCE shell around it; Modalis
# uses it, as a submodule of Cymbalis, for each of its cymbals.

find_package(ZLIB REQUIRED)

add_library(cymbalis_instrument STATIC
    BakeUnpack.cpp
    PresetLibrary.cpp
    CymbalInstrument.cpp
    NoteMap.cpp
    SessionState.cpp
    CymbalVelocityMap.cpp
)
target_include_directories(cymbalis_instrument PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cymbalis_instrument PUBLIC cxx_std_17)
target_link_libraries(cymbalis_instrument PUBLIC cymbalis_fast PRIVATE ZLIB::ZLIB)
set_target_properties(cymbalis_instrument PROPERTIES POSITION_INDEPENDENT_CODE ON)
# No -ffp-contract here: the processor's arithmetic that moved into this library (the velocity law, the
# strike position, the preset fade) keeps the compiler's default contraction, as in the plugin's own code,
# so that it rounds as it did there.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_instrument PRIVATE -O3 -fno-fast-math -Wall -Wextra)
endif()
# Same rule as the plugin: the x86_64 slice never uses AVX.
if(APPLE)
    target_compile_options(cymbalis_instrument PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()

# cymbalis_instrument_test — the layer's own checks, without JUCE (test/instrument_test.cpp): the preset
# library, several cymbals sharing it (on one thread and on a dhpool job pool), the note map and the saved
# state. Run it with the JSON bakes' directory (resources/presets). Exit status 1 on a failure.
option(CYMBALIS_INSTRUMENT_TESTS "Build the instrument layer's test" ON)
if(CYMBALIS_INSTRUMENT_TESTS AND TARGET dhpool)
    add_executable(cymbalis_instrument_test test/instrument_test.cpp)
    target_link_libraries(cymbalis_instrument_test PRIVATE cymbalis_instrument dhpool ZLIB::ZLIB)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(cymbalis_instrument_test PRIVATE -O2 -fno-fast-math -Wall -Wextra)
    endif()
    if(APPLE)
        target_compile_options(cymbalis_instrument_test PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
    endif()
endif()
