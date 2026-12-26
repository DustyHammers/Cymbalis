# dhbundle: data files kept once in a plugin bundle's resources folder instead of compiled into its code
# (README-bundle.md). Plain C++17, no JUCE, no dependency on the project that includes it:
# add_subdirectory(shared/dhbundle) and link dhbundle.

add_library(dhbundle STATIC
    DhBundle.cpp
)
target_include_directories(dhbundle PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_features(dhbundle PUBLIC cxx_std_17)
target_link_libraries(dhbundle PUBLIC ${CMAKE_DL_LIBS})
set_target_properties(dhbundle PROPERTIES POSITION_INDEPENDENT_CODE ON)
if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
    target_compile_options(dhbundle PRIVATE -O2 -Wall -Wextra)
endif()
if(APPLE)
    target_compile_options(dhbundle PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
endif()

# dhbundle_selftest: the bundle rule, a library copied into a fake VST3 bundle finding its resources folder
# from its own code, the file reading (test/selftest.cpp, well under a second). Exit status 1 on a failure.
option(DHBUNDLE_BUILD_TESTS "Build dhbundle's self-test" ON)
if(DHBUNDLE_BUILD_TESTS AND (APPLE OR UNIX))
    add_library(dhbundle_testlib MODULE test/testlib.cpp)
    target_link_libraries(dhbundle_testlib PRIVATE dhbundle)
    add_executable(dhbundle_selftest test/selftest.cpp)
    target_link_libraries(dhbundle_selftest PRIVATE dhbundle ${CMAKE_DL_LIBS})
    add_dependencies(dhbundle_selftest dhbundle_testlib)
    # The test library's path, built in, so the self-test runs with no argument.
    target_compile_definitions(dhbundle_selftest PRIVATE DHBUNDLE_TESTLIB="$<TARGET_FILE:dhbundle_testlib>")
    foreach(t dhbundle_testlib dhbundle_selftest)
        if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
            target_compile_options(${t} PRIVATE -O2 -Wall -Wextra)
        endif()
        if(APPLE)
            target_compile_options(${t} PRIVATE "SHELL:-Xarch_x86_64 -msse4.1")
        endif()
    endforeach()
endif()
