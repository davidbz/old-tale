# The warning set from docs/BRIEF.md §9.5, as errors. Apply it to our own
# targets with ot_set_warnings(<target>); never through CMAKE_C_FLAGS, so
# third-party code keeps its own flags.

set(OT_WARNINGS_COMMON
  -Wextra
  -Wpedantic
  -Wshadow
  -Wconversion
  -Wsign-conversion
  -Wdouble-promotion
  -Wformat=2
  -Wnull-dereference
  -Wcast-qual
  -Wstrict-prototypes
  -Wmissing-prototypes
  -Wvla
  -Wswitch-enum
)

if(CMAKE_C_COMPILER_ID STREQUAL "MSVC")
  message(FATAL_ERROR "MSVC is not supported. Use clang-cl (docs/decisions/0003-windows-compiler-clang-cl.md).")
endif()

function(ot_set_warnings target)
  # clang-cl reads -Wall as /Wall, which means -Weverything. /W4 gives the
  # -Wall -Wextra baseline there, and the common list adds the rest.
  if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    target_compile_options(${target} PRIVATE /W4 /WX ${OT_WARNINGS_COMMON})
    return()
  endif()
  target_compile_options(${target} PRIVATE -Wall ${OT_WARNINGS_COMMON} -Werror)
endfunction()
