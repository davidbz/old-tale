# ot_add_test(<name> <source>...) builds one test executable with the warning
# set and registers it with ctest. Test sources include "ot_test.h".

function(ot_add_test name)
  add_executable(${name} ${ARGN})
  ot_configure_target(${name})
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

# ot_add_failing_test(<name> <pattern> <source>...) builds an executable that
# must fail. The test passes only when it exits non-zero and its output
# matches <pattern> (cmake/expect_failure.cmake).
function(ot_add_failing_test name pattern)
  add_executable(${name} ${ARGN})
  ot_configure_target(${name})
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:${name}>
      -DPATTERN=${pattern}
      -P ${PROJECT_SOURCE_DIR}/cmake/expect_failure.cmake
  )
endfunction()
