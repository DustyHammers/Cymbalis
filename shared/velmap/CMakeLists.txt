# velmap — the VELOCITY MAP's maths, shared by the drums (Modalis) and the cymbals (docs/VELOCITY_MAP.md).
# Header-only, plain C++17, no JUCE, no dependency on the project that includes it:
# add_subdirectory(shared/velmap) and link velmap.

add_library(velmap INTERFACE)
target_include_directories(velmap INTERFACE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(velmap INTERFACE cxx_std_17)

# velmap_test — the header against Modalis's copy (test/modalis_VelocityMap_8b988e5.h), bit for bit, and the
# ranges as settings (test/velmap_test.cpp, well under a second). Exit status 1 on a failure.
option(VELMAP_TESTS "Build velmap's test" ON)
if(VELMAP_TESTS)
    add_executable(velmap_test test/velmap_test.cpp)
    target_link_libraries(velmap_test PRIVATE velmap)
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(velmap_test PRIVATE -O2 -fno-fast-math -Wall -Wextra)
    endif()
    # Same rule as the plugin: the x86_64 slice never uses AVX.
    if(APPLE)
        target_compile_options(velmap_test PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
    endif()
endif()
