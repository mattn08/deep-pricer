# The command line, as a library so the tests can link against it; main in
# cpp/deep-pricer.cpp only hands it argv and the standard streams.
add_library(deep_pricer_cli
  "cli.cpp"
  "cli.h"
)

target_include_directories(deep_pricer_cli PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(deep_pricer_cli PRIVATE deep_pricer_analytic deep_pricer_warnings)
