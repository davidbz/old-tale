cmake_minimum_required(VERSION 3.28)

project(old_tale VERSION 0.1.0 LANGUAGES C)

# Also read by cmake/sdl3/, so a cached SDL3 prefix is built with the same settings (ADR 0016).
include(cmake/c_settings.cmake)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(cmake/warnings.cmake)
include(cmake/fuzz.cmake)
include(cmake/sanitizers.cmake)
include(cmake/coverage.cmake)
include(cmake/testing.cmake)
include(cmake/sdl3.cmake)

enable_testing()
add_subdirectory(src)
add_subdirectory(tools/spritetracer)
include(cmake/assets.cmake)
add_subdirectory(tests)
