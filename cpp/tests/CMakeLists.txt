# Tests for the C++ side.
#
# GoogleTest is pulled in with FetchContent and pinned to a release tag, so a
# clean checkout and CI resolve the same source. SYSTEM keeps its headers out of
# our warning surface.

include(FetchContent)

FetchContent_Declare(googletest
  GIT_REPOSITORY https://github.com/google/googletest.git
  GIT_TAG        v1.17.0
  GIT_SHALLOW    TRUE
  SYSTEM
)

# Match the MSVC runtime of the rest of the build; skip GMock and installation.
set(gtest_force_shared_crt ON  CACHE BOOL "" FORCE)
set(BUILD_GMOCK           OFF CACHE BOOL "" FORCE)
set(INSTALL_GTEST         OFF CACHE BOOL "" FORCE)

FetchContent_MakeAvailable(googletest)

include(GoogleTest)

add_executable(deep-pricer-tests
  "harness_test.cpp"
  "analytic_test.cpp"
  "golden_test.cpp"
  "golden.cpp"
  "golden.h"
  "tolerance.h"
  "mc_stats_test.cpp"
  "mc_stats.h"
  "gate_grid.h"
  "mc_test.cpp"
  "barrier_test.cpp"
  "cli_test.cpp"
)
target_link_libraries(deep-pricer-tests PRIVATE
  GTest::gtest_main
  deep_pricer_analytic
  deep_pricer_mc
  deep_pricer_cli
  deep_pricer_warnings
)

# Reference tables are read from the source tree, not copied into the build tree,
# so a regenerated table takes effect without reconfiguring.
target_compile_definitions(deep-pricer-tests PRIVATE
  DEEP_PRICER_TEST_DATA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/data"
)

# Registers each TEST() as its own CTest entry, so a failure names itself.
gtest_discover_tests(deep-pricer-tests)

# End-to-end smoke: the built executable, not the library cli_test.cpp links.
# smoke.cmake runs it and checks the exit code and both streams itself, so each
# test ends in a plain pass/fail exit status that ctest, CI and Visual Studio's
# Test Explorer all read the same way.
set(smoke_script "${CMAKE_CURRENT_SOURCE_DIR}/smoke.cmake")

# Haug (2007), Table 4-13, the first c_uo row, 2.6789 to the table's four
# decimals: the pattern accepts [2.6788, 2.6790) and nothing else on stdout.
# stderr must be empty, so an error printed after a price cannot pass.
add_test(NAME smoke_prices_haug_row COMMAND ${CMAKE_COMMAND}
  -DEXE=$<TARGET_FILE:deep-pricer> -DEXIT_CODE=0
  "-DSTDOUT_REGEX=^2\\.678[89][0-9]*$" "-DSTDERR_REGEX=^$"
  -P ${smoke_script} -- price up-and-out-call
  --spot 100 --strike 90 --barrier 105 --rebate 3 --expiry 0.5
  --rate 0.08 --carry 0.04 --vol 0.25)

add_test(NAME smoke_help COMMAND ${CMAKE_COMMAND}
  -DEXE=$<TARGET_FILE:deep-pricer> -DEXIT_CODE=0
  "-DSTDOUT_REGEX=^Usage: deep-pricer price" "-DSTDERR_REGEX=^$"
  -P ${smoke_script} -- --help)

add_test(NAME smoke_rejects_bad_command_line COMMAND ${CMAKE_COMMAND}
  -DEXE=$<TARGET_FILE:deep-pricer> -DEXIT_CODE=2
  "-DSTDOUT_REGEX=^$" "-DSTDERR_REGEX=^deep-pricer: unknown product 'swaption'"
  -P ${smoke_script} -- price swaption)
