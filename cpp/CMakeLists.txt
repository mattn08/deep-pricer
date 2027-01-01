# C++ sources for deep-pricer.
#
add_subdirectory(analytic)
add_subdirectory(mc)
add_subdirectory(cli)
add_subdirectory(reports)

# The command-line pricer. main only hands argv to cli/, which the tests cover.
add_executable(deep-pricer "deep-pricer.cpp")
target_link_libraries(deep-pricer PRIVATE deep_pricer_cli deep_pricer_warnings)

add_subdirectory(tests)
