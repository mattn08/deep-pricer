# The Monte Carlo engine (Steps 3 and 4). A library rather than part of the
# executable, like analytic/, so the tests can link against it.
add_library(deep_pricer_mc
  "philox.cpp"
  "philox.h"
  "uniform.cpp"
  "uniform.h"
  "inverse_normal.cpp"
  "inverse_normal.h"
  "european.cpp"
  "european.h"
  "barrier.cpp"
  "barrier.h"
)

target_include_directories(deep_pricer_mc PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(deep_pricer_mc PRIVATE deep_pricer_warnings)
