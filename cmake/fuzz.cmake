# Outside the fuzz preset, replay_main.c runs each target over its corpus, so ctest
# replays every saved crash on every OS.

# Declared before cmake/sanitizers.cmake reads it.
option(OT_FUZZ "Build fuzz targets with libFuzzer" OFF)

function(ot_add_fuzz_target name source)
  cmake_parse_arguments(PARSE_ARGV 2 FUZZ "" "" "LIBS")
  set(corpus ${PROJECT_SOURCE_DIR}/tests/fuzz/corpus/${name})
  file(GLOB inputs CONFIGURE_DEPENDS ${corpus}/*)
  if(NOT inputs)
    message(FATAL_ERROR "fuzz target ${name} has no seed corpus in ${corpus}")
  endif()

  set(target fuzz_${name})
  set(sources ${source})
  if(NOT OT_FUZZ)
    list(APPEND sources replay_main.c)
  endif()
  add_executable(${target} ${sources})
  ot_configure_target(${target})
  target_link_libraries(${target} PRIVATE ${FUZZ_LIBS})
  if(OT_FUZZ)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer)
  endif()
  add_test(NAME fuzz_replay_${name} COMMAND ${target} ${inputs})
endfunction()
