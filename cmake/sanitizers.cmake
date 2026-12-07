# Our targets only. LeakSanitizer still sees the whole process, so a leak report
# can point into SDL3 or a system driver. UBSan otherwise prints and carries on.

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
  # So the fuzzer sees inside our libraries, not only the target's own file.
  if(OT_FUZZ)
    target_compile_options(${target} PRIVATE -fsanitize=fuzzer-no-link)
  endif()
endfunction()

function(ot_configure_target target)
  ot_set_warnings(${target})
  ot_set_sanitizers(${target})
  ot_set_coverage(${target})
endfunction()
