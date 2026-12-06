add_library(ot_core STATIC core/ot_err.c)
ot_set_warnings(ot_core)
# Callers include headers by module path, such as "core/ot_err.h".
target_include_directories(ot_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# The argument parser has no SDL dependency, so its tests and fuzz target
# build without SDL.
add_library(ot_platform_args STATIC platform/args.c)
ot_set_warnings(ot_platform_args)
target_link_libraries(ot_platform_args PUBLIC ot_core)

add_executable(old-tale-sandbox platform/main.c)
ot_set_warnings(old-tale-sandbox)
target_link_libraries(old-tale-sandbox PRIVATE ot_platform_args SDL3::SDL3)
