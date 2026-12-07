# AddressSanitizer and UndefinedBehaviorSanitizer for our own targets
# (docs/BRIEF.md §9.5), turned on by the asan preset (OT_SANITIZE) and by the
# fuzz preset (OT_FUZZ, cmake/fuzz.cmake). Third-party code is not
# instrumented (AGENTS.md: third-party code is a black box), so ASan and UBSan
# findings point at our code. LeakSanitizer still sees every allocation in the
# process, so a leak report can point into SDL3 or a system driver.
# -fno-sanitize-recover=all makes every UBSan finding fatal; by default UBSan
# prints and carries on.

option(OT_SANITIZE "Build our targets with ASan and UBSan" OFF)

set(OT_SANITIZE_LINK_FLAGS -fsanitize=address,undefined)
set(OT_SANITIZE_FLAGS ${OT_SANITIZE_LINK_FLAGS} -fno-sanitize-recover=all -fno-omit-frame-pointer)

if((OT_SANITIZE OR OT_FUZZ) AND CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  message(FATAL_ERROR "OT_SANITIZE and OT_FUZZ are not supported with the MSVC frontend (clang-cl). Use the asan or fuzz preset on Linux.")
endif()

function(ot_set_sanitizers target)
  if(NOT OT_SANITIZE AND NOT OT_FUZZ)
    return()
  endif()
  target_compile_options(${target} PRIVATE ${OT_SANITIZE_FLAGS})
  target_link_options(${target} PRIVATE ${OT_SANITIZE_LINK_FLAGS})
  # In the fuzz preset every target of ours carries libFuzzer's coverage
  # instrumentation, so the fuzzer sees inside the libraries it calls, not
  # only the fuzz target's own file.
  if(OT_FUZZ)
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer-no-link)
  endif()
endfunction()

# Every target of ours calls this once: the warning set and, in the asan and
# fuzz presets, the sanitizers.
function(ot_configure_target target)
  ot_set_warnings(${target})
  ot_set_sanitizers(${target})
endfunction()
