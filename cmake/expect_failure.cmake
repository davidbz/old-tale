# cmake -DEXE=<path> -DPATTERN=<regex> [-DARGS="<arg> ..."] -P expect_failure.cmake
#
# Runs EXE with the space-separated ARGS and passes only when it exits
# non-zero and its combined output matches PATTERN. It checks from outside
# the program, so a program that reports a failure but exits 0 fails this test.

separate_arguments(args NATIVE_COMMAND "${ARGS}")
execute_process(
  COMMAND "${EXE}" ${args}
  RESULT_VARIABLE result
  OUTPUT_VARIABLE out
  ERROR_VARIABLE out
)
if("${result}" STREQUAL "0")
  message(FATAL_ERROR "expected ${EXE} to exit non-zero, but it exited 0:\n${out}")
endif()
# A sanitizer report also exits non-zero, often after the expected message has
# printed, so it must fail the test on its own.
if(out MATCHES "(Address|Leak|UndefinedBehavior)Sanitizer|runtime error:")
  message(FATAL_ERROR "${EXE} failed with a sanitizer report:\n${out}")
endif()
if(NOT out MATCHES "${PATTERN}")
  message(FATAL_ERROR "output of ${EXE} does not match '${PATTERN}':\n${out}")
endif()
