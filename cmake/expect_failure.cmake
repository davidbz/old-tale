# cmake -DEXE=<path> -DPATTERN=<regex> -P expect_failure.cmake
#
# Runs EXE and passes only when it exits non-zero and its combined output
# matches PATTERN. It checks the harness from outside, so a harness that
# reports a failure but exits 0 fails this test.

execute_process(
  COMMAND "${EXE}"
  RESULT_VARIABLE result
  OUTPUT_VARIABLE out
  ERROR_VARIABLE out
)
if("${result}" STREQUAL "0")
  message(FATAL_ERROR "expected ${EXE} to exit non-zero, but it exited 0:\n${out}")
endif()
if(NOT out MATCHES "${PATTERN}")
  message(FATAL_ERROR "output of ${EXE} does not match '${PATTERN}':\n${out}")
endif()
