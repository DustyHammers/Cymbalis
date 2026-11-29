# cymbalis_brightness — brightness vs velocity never boosts a mode below velocity 0.3, and is
# unchanged at 0.3 and above (docs/PORT_MAP.md, live-engine decision 26). A unit test of
# brightnessGainLn (plugin/dsp/Tuning.cpp), the rule both of FastEngine's strike paths use.
# CI runs it on every build (well under a second).

add_executable(cymbalis_brightness main.cpp)
target_link_libraries(cymbalis_brightness PRIVATE cymbalis_engine)

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(cymbalis_brightness PRIVATE -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(cymbalis_brightness PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()
