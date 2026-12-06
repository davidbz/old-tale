# SDL3, fetched from one pinned release and built as a static library
# (docs/decisions/0002-sdl3-fetched-and-pinned.md). The version and hash are
# also recorded in third_party/VERSIONS.md. SYSTEM makes SDL's headers system
# headers, so our warning set doesn't fire inside them.

include(FetchContent)

set(OT_SDL3_VERSION 3.4.22)
set(OT_SDL3_SHA256 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)

# The shipped notices come from a committed copy of SDL3's licenses, never
# from its source. A version bump must update that copy in the same PR.
set(OT_SDL3_LICENSE ${PROJECT_SOURCE_DIR}/third_party/licenses/SDL3-${OT_SDL3_VERSION}.txt)
if(NOT EXISTS ${OT_SDL3_LICENSE})
  message(FATAL_ERROR "missing ${OT_SDL3_LICENSE}: add the license text of SDL3 ${OT_SDL3_VERSION}")
endif()

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-${OT_SDL3_VERSION}/SDL3-${OT_SDL3_VERSION}.tar.gz
  URL_HASH SHA256=${OT_SDL3_SHA256}
  SYSTEM
)
FetchContent_MakeAvailable(SDL3)
