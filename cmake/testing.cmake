function(ot_add_test name)
  add_executable(${name} ${ARGN})
  ot_configure_target(${name})
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
  add_test(NAME ${name} COMMAND ${name})
endfunction()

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
