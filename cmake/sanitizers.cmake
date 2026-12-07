# AddressSanitizer and UndefinedBehaviorSanitizer for our own targets
# (docs/BRIEF.md §9.5), turned on by the asan preset (OT_SANITIZE). Third-party
# code is not instrumented (AGENTS.md: third-party code is a black box), so a
# finding always points at our code. -fno-sanitize-recover=all makes every
# UBSan finding fatal; by default UBSan prints and carries on.

option(OT_SANITIZE "Build our targets with ASan and UBSan" OFF)

set(OT_SANITIZE_FLAGS -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)

if(OT_SANITIZE AND CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  message(FATAL_ERROR "OT_SANITIZE runs on Linux with Clang (the asan preset), not clang-cl.")
endif()

function(ot_set_sanitizers target)
  if(NOT OT_SANITIZE)
    return()
  endif()
  target_compile_options(${target} PRIVATE ${OT_SANITIZE_FLAGS})
  target_link_options(${target} PRIVATE -fsanitize=address,undefined)
endfunction()

# Every target of ours calls this once: the warning set and, in the asan
# preset, the sanitizers.
function(ot_configure_target target)
  ot_set_warnings(${target})
  ot_set_sanitizers(${target})
endfunction()
