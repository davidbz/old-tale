cmake_minimum_required(VERSION 3.28)

project(old_tale VERSION 0.1.0 LANGUAGES C)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# assert() guards invariants (docs/BRIEF.md §9.1), so it stays on in
# RelWithDebInfo, the build type that CI tests and ships.
string(REGEX REPLACE "[-/]DNDEBUG" "" CMAKE_C_FLAGS_RELWITHDEBINFO "${CMAKE_C_FLAGS_RELWITHDEBINFO}")

include(cmake/warnings.cmake)
include(cmake/fuzz.cmake)
include(cmake/sanitizers.cmake)
include(cmake/testing.cmake)
include(cmake/lint.cmake)
# Link the C runtime statically on Windows, for SDL3 and our code alike, so
# the sandbox runs on a machine without the Visual C++ runtime DLLs.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
include(cmake/sdl3.cmake)

enable_testing()
add_subdirectory(src)
add_subdirectory(tests)
