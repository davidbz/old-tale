# cmake -DPRESET=<configure preset> -DPREFIX=<dir> -P cmake/sdl3/install.cmake
# Builds the pinned SDL3 with the preset's compiler, build type, and C settings, and installs it into PREFIX
# for OT_SDL3_PREFIX (ADR 0016). The install lands in a staging folder that is then renamed, so PREFIX exists
# only once it is complete, and a second run returns at once.

if(NOT PRESET OR NOT PREFIX)
  message(FATAL_ERROR "usage: cmake -DPRESET=<configure preset> -DPREFIX=<dir> -P ${CMAKE_SCRIPT_MODE_FILE}")
endif()

cmake_path(ABSOLUTE_PATH PREFIX NORMALIZE)
if(EXISTS ${PREFIX})
  return()
endif()

cmake_path(SET build NORMALIZE ${CMAKE_CURRENT_LIST_DIR}/../../build/sdl3/${PRESET})
set(staging ${PREFIX}.partial)
file(REMOVE_RECURSE ${build} ${staging})

# A fixed LIBDIR, so the install puts SDL3's CMake config at the same path on every Linux distribution.
execute_process(
  COMMAND ${CMAKE_COMMAND} --preset ${PRESET} -S ${CMAKE_CURRENT_LIST_DIR} -B ${build} -DCMAKE_INSTALL_LIBDIR=lib
  COMMAND_ERROR_IS_FATAL ANY
)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${build} COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --install ${build} --prefix ${staging} COMMAND_ERROR_IS_FATAL ANY)
file(RENAME ${staging} ${PREFIX})
