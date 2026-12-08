include(${CMAKE_CURRENT_LIST_DIR}/sdl3/pin.cmake)

set(OT_SDL3_LICENSE ${PROJECT_SOURCE_DIR}/third_party/licenses/SDL3-${OT_SDL3_VERSION}.txt)
if(NOT EXISTS ${OT_SDL3_LICENSE})
  message(FATAL_ERROR "missing ${OT_SDL3_LICENSE}: add the license text of SDL3 ${OT_SDL3_VERSION}")
endif()

# The default comes from the environment so that CI jobs reach the configure inside tools/lint/ scripts too.
set(OT_SDL3_PREFIX "$ENV{OT_SDL3_PREFIX}" CACHE PATH
  "An SDL3 that cmake/sdl3/install.cmake installed for this preset (ADR 0016)")
if(NOT OT_SDL3_PREFIX)
  ot_fetch_sdl3(OFF)
  return()
endif()

find_package(SDL3 CONFIG REQUIRED PATHS ${OT_SDL3_PREFIX} NO_DEFAULT_PATH)
if(NOT SDL3_VERSION VERSION_EQUAL OT_SDL3_VERSION)
  message(FATAL_ERROR "OT_SDL3_PREFIX (${OT_SDL3_PREFIX}) holds SDL3 ${SDL3_VERSION}, but cmake/sdl3/pin.cmake "
    "pins ${OT_SDL3_VERSION}. Build a new prefix with cmake/sdl3/install.cmake.")
endif()
# The installed SDL3 exports its headers as non-system. SYSTEM keeps our warning set and linters out of them,
# as the SYSTEM option in cmake/sdl3/pin.cmake does for a fetched SDL3.
set_target_properties(SDL3::Headers PROPERTIES SYSTEM TRUE)
