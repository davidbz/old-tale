option(OT_COVERAGE "Build our targets with clang's source-based coverage" OFF)

set(OT_COVERAGE_FLAGS -fprofile-instr-generate -fcoverage-mapping)

if(OT_COVERAGE AND NOT CMAKE_C_COMPILER_ID MATCHES "Clang")
  message(FATAL_ERROR "OT_COVERAGE needs Clang. Use the coverage preset.")
endif()

function(ot_set_coverage target)
  if(NOT OT_COVERAGE)
    return()
  endif()
  target_compile_options(${target} PRIVATE ${OT_COVERAGE_FLAGS})
  target_link_options(${target} PRIVATE -fprofile-instr-generate)
endfunction()
