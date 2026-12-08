# Static and pinned (ADR 0002). SYSTEM keeps our warning set out of SDL's headers. A version bump also updates
# third_party/VERSIONS.md and third_party/licenses/. CI's cached SDL3 prefixes are keyed on this folder (ADR 0016).

include(FetchContent)

set(OT_SDL3_VERSION 3.4.22)
set(OT_SDL3_SHA256 60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427)

macro(ot_fetch_sdl3 install)
  set(SDL_SHARED OFF CACHE BOOL "" FORCE)
  set(SDL_STATIC ON CACHE BOOL "" FORCE)
  set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
  set(SDL_TESTS OFF CACHE BOOL "" FORCE)
  set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
  set(SDL_INSTALL ${install} CACHE BOOL "" FORCE)

  FetchContent_Declare(SDL3
    URL https://github.com/libsdl-org/SDL/releases/download/release-${OT_SDL3_VERSION}/SDL3-${OT_SDL3_VERSION}.tar.gz
    URL_HASH SHA256=${OT_SDL3_SHA256}
    SYSTEM
  )
  FetchContent_MakeAvailable(SDL3)
endmacro()
