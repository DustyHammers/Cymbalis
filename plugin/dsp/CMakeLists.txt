# cymbalis_engine — the C++ port of the Python V19 engine (no JUCE dependency).

add_library(cymbalis_engine STATIC
    Json.cpp
    Bake.cpp
    PartDelta.cpp
    Tuning.cpp
    Engine.cpp
)

target_include_directories(cymbalis_engine PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(cymbalis_engine PUBLIC cxx_std_17)
set_target_properties(cymbalis_engine PROPERTIES POSITION_INDEPENDENT_CODE ON)

# The engine reproduces numpy's float64 arithmetic one operation at a time.
# Without -ffp-contract=off, the compiler may fuse a*b+c into one FMA, which
# rounds differently from numpy's separate multiply and add.
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_engine PRIVATE -ffp-contract=off -fno-fast-math -Wall -Wextra)
endif()

# Same rule as the plugin: the x86_64 slice never uses AVX.
if(APPLE)
    target_compile_options(cymbalis_engine PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()

# cymbalis_fast — the real-time engine used by the plugin (FastEngine.h). It needs the
# bake loader from cymbalis_engine but none of its bit-exactness rules, so it is built
# with FP contraction allowed (FMA on arm64). With CYMBALIS_WITH_TUNING (the default) it
# has FastEngine::setTuning and the onset peak readout for the Tuning window
# (CYMBALIS_TUNING, docs/TUNING.md), and so do the plugin and the tools that link it.
add_library(cymbalis_fast STATIC
    FastEngine.cpp
    SizzleChain.cpp
    HiHatRattle.cpp
    StackNoise.cpp
)
target_link_libraries(cymbalis_fast PUBLIC cymbalis_engine)
if(CYMBALIS_WITH_TUNING)
    target_compile_definitions(cymbalis_fast PUBLIC CYMBALIS_TUNING=1)
endif()
set_target_properties(cymbalis_fast PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_fast PRIVATE -O3 -ffp-contract=fast -fno-fast-math -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(cymbalis_fast PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()

# cymbalis_fast_profile — cymbalis_fast with its parts timed (EngineProfile.h), for
# cymbalis_bench_profile only. The plugin never links it.
add_library(cymbalis_fast_profile STATIC
    FastEngine.cpp
    SizzleChain.cpp
    HiHatRattle.cpp
    StackNoise.cpp
    EngineProfile.cpp
)
target_link_libraries(cymbalis_fast_profile PUBLIC cymbalis_engine)
target_compile_definitions(cymbalis_fast_profile PUBLIC CYMBALIS_ENGINE_PROFILE=1)
if(CYMBALIS_WITH_TUNING)
    target_compile_definitions(cymbalis_fast_profile PUBLIC CYMBALIS_TUNING=1)
endif()
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_fast_profile PRIVATE -O3 -ffp-contract=fast -fno-fast-math -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(cymbalis_fast_profile PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()

# cymbalis_pool — several FastEngines rendering one block on the calling thread and worker
# threads (EnginePool.h; docs/PORT_MAP.md, "Multi-cymbal rendering"), scheduled by dhpool
# (shared/dhpool). Only cymbalis_bench --kit uses it for now; the plugin does not link it.
add_library(cymbalis_pool STATIC
    EnginePool.cpp
)
target_link_libraries(cymbalis_pool PUBLIC cymbalis_fast dhpool)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_pool PRIVATE -O3 -fno-fast-math -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(cymbalis_pool PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()
