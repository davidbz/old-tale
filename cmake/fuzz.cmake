# Fuzz targets (docs/BRIEF.md §9.5). ot_add_fuzz_target(<name> <source> LIBS <lib>...)
# builds tests/fuzz/<source>, which defines LLVMFuzzerTestOneInput:
#   - in the fuzz preset (OT_FUZZ), with libFuzzer, ASan, and UBSan, for
#     .github/scripts/run-fuzzers.sh;
#   - in every other build, with tests/fuzz/replay_main.c, which runs it once
#     on each input.
# Either way, ctest replays every file in tests/fuzz/corpus/<name>/, so the
# seed corpus and every crash saved there are regression tests on every OS.

# OT_FUZZ is declared here, before cmake/sanitizers.cmake uses it to
# instrument every target of ours for coverage (-fsanitize=fuzzer-no-link).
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
  # The libraries are instrumented by ot_configure_target; only the fuzz
  # target links libFuzzer and its main().
  if(OT_FUZZ)
    target_link_options(${target} PRIVATE -fsanitize=fuzzer)
  endif()
  add_test(NAME fuzz_replay_${name} COMMAND ${target} ${inputs})
endfunction()
