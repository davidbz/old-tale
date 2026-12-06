# SDL3, fetched from one pinned release and built as a static library
# (docs/decisions/0002-sdl3-fetched-and-pinned.md). The version and hash are
# also recorded in third_party/VERSIONS.md. SYSTEM makes SDL's headers system
# headers, so our warning set doesn't fire inside them.

include(FetchContent)

set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SDL_INSTALL OFF CACHE BOOL "" FORCE)

FetchContent_Declare(SDL3
  URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
  URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
  SYSTEM
)
FetchContent_MakeAvailable(SDL3)
