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

# The notices that ship next to the sandbox, generated from the pinned SDL3
# source (cmake/third_party_notices.cmake).
set(OT_NOTICES ${CMAKE_CURRENT_BINARY_DIR}/THIRD_PARTY_NOTICES.txt)
file(GLOB OT_WAYLAND_PROTOCOLS ${sdl3_SOURCE_DIR}/wayland-protocols/*.xml)
add_custom_command(
  OUTPUT ${OT_NOTICES}
  COMMAND ${CMAKE_COMMAND}
    -DOUT=${OT_NOTICES}
    -DPROJECT_NOTICES=${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    -DSDL_SRC=${sdl3_SOURCE_DIR}
    -P ${PROJECT_SOURCE_DIR}/cmake/third_party_notices.cmake
  DEPENDS
    ${PROJECT_SOURCE_DIR}/cmake/third_party_notices.cmake
    ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    ${sdl3_SOURCE_DIR}/LICENSE.txt
    ${sdl3_SOURCE_DIR}/src/video/yuv2rgb/LICENSE
    ${sdl3_SOURCE_DIR}/src/hidapi/LICENSE-bsd.txt
    ${sdl3_SOURCE_DIR}/src/hidapi/linux/hid.c
    ${sdl3_SOURCE_DIR}/src/events/imKStoUCS.c
    ${sdl3_SOURCE_DIR}/src/video/x11/edid-parse.c
    ${sdl3_SOURCE_DIR}/src/video/x11/xsettings-client.c
    ${OT_WAYLAND_PROTOCOLS}
  VERBATIM
)
add_custom_target(third_party_notices ALL DEPENDS ${OT_NOTICES})
