# Reports regenerated from the engine. Each program is built with everything else,
# so CI keeps it compiling, but its report is written only on demand, by a target of
# its own: run it from a release build. The report lands in reports/ in the source
# tree, where it is committed.

add_executable(monitoring-bias-report "monitoring_bias.cpp")
target_link_libraries(monitoring-bias-report PRIVATE
  deep_pricer_mc
  deep_pricer_analytic
  deep_pricer_warnings
)

add_custom_target(step-4-monitoring-bias-report
  COMMAND ${CMAKE_COMMAND} -E make_directory "${PROJECT_SOURCE_DIR}/reports"
  COMMAND monitoring-bias-report "${PROJECT_SOURCE_DIR}/reports/step-4-monitoring-bias.md"
  COMMENT "Writing reports/step-4-monitoring-bias.md"
  USES_TERMINAL
  VERBATIM
)
