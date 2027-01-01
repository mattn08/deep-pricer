# smoke.cmake : runs the built deep-pricer once and judges the run itself.
#
# The verdict is this script's own exit status, 0 for pass, so every test runner
# reads it the same way. CTest's PASS_REGULAR_EXPRESSION, used before, is honoured
# by ctest but not by every runner: Visual Studio's Test Explorer showed an
# expected usage error (exit code 2) as a failure, which means it never checked
# the patterns either.
#
#   cmake -DEXE=<deep-pricer> -DEXIT_CODE=<n> -DSTDOUT_REGEX=<re> -DSTDERR_REGEX=<re>
#         -P smoke.cmake -- <arguments for deep-pricer>...
#
# The exit code must match exactly and each stream must match its pattern.
# Trailing line breaks, \n or \r\n, are dropped first, so a pattern needs neither;
# "^$" demands an empty stream.

cmake_minimum_required(VERSION 3.25)

foreach(var IN ITEMS EXE EXIT_CODE STDOUT_REGEX STDERR_REGEX)
  if(NOT DEFINED ${var})
    message(FATAL_ERROR "smoke.cmake: -D${var}=... is required")
  endif()
endforeach()

# Everything after "--" goes to deep-pricer unchanged.
set(args "")
set(after_separator FALSE)
math(EXPR last "${CMAKE_ARGC} - 1")
foreach(i RANGE ${last})
  if(after_separator)
    list(APPEND args "${CMAKE_ARGV${i}}")
  elseif("${CMAKE_ARGV${i}}" STREQUAL "--")
    set(after_separator TRUE)
  endif()
endforeach()

execute_process(COMMAND "${EXE}" ${args}
  RESULT_VARIABLE exit_code
  OUTPUT_VARIABLE stdout
  ERROR_VARIABLE stderr
)
string(REGEX REPLACE "[\r\n]+$" "" stdout "${stdout}")
string(REGEX REPLACE "[\r\n]+$" "" stderr "${stderr}")

# A crash gives a description in place of a number, which fails the comparison.
set(problems "")
if(NOT "${exit_code}" STREQUAL "${EXIT_CODE}")
  string(APPEND problems "\n  exit code ${exit_code}, expected ${EXIT_CODE}")
endif()
if(NOT "${stdout}" MATCHES "${STDOUT_REGEX}")
  string(APPEND problems "\n  stdout does not match ${STDOUT_REGEX}")
endif()
if(NOT "${stderr}" MATCHES "${STDERR_REGEX}")
  string(APPEND problems "\n  stderr does not match ${STDERR_REGEX}")
endif()

if(NOT problems STREQUAL "")
  list(JOIN args " " command_line)
  message(FATAL_ERROR "smoke test failed: deep-pricer ${command_line}${problems}\n"
    "--- stdout ---\n${stdout}\n--- stderr ---\n${stderr}")
endif()
