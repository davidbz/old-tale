add_library(ot_core STATIC core/ot_err.c core/str.c core/tbl.c core/fx.c core/rng.c core/arena.c core/time.c core/log.c core/palette.c)
ot_configure_target(ot_core)
target_include_directories(ot_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(ot_sim STATIC sim/sim.c sim/command.c sim/data.c sim/path.c sim/stream.c)
ot_configure_target(ot_sim)
target_link_libraries(ot_sim PUBLIC ot_core)

add_library(ot_platform_args STATIC platform/args.c)
ot_configure_target(ot_platform_args)
target_link_libraries(ot_platform_args PUBLIC ot_core)

add_library(ot_platform_clock STATIC platform/clock.c)
ot_configure_target(ot_platform_clock)
target_include_directories(ot_platform_clock PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

add_library(ot_platform_input STATIC platform/input_sdl.c)
ot_configure_target(ot_platform_input)
target_link_libraries(ot_platform_input PUBLIC ot_core ot_platform_clock SDL3::SDL3)

add_executable(old-tale-sandbox platform/main.c)
ot_configure_target(old-tale-sandbox)
target_link_libraries(old-tale-sandbox PRIVATE ot_platform_args ot_platform_input ot_sim SDL3::SDL3)

set(OT_NOTICES ${CMAKE_CURRENT_BINARY_DIR}/THIRD_PARTY_NOTICES.txt)
file(GLOB OT_LICENSE_TEXTS CONFIGURE_DEPENDS ${PROJECT_SOURCE_DIR}/third_party/licenses/*.txt)
add_custom_command(
  OUTPUT ${OT_NOTICES}
  COMMAND ${CMAKE_COMMAND}
    -DOUT=${OT_NOTICES}
    -DPROJECT_NOTICES=${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    -DLICENSES_DIR=${PROJECT_SOURCE_DIR}/third_party/licenses
    -P ${PROJECT_SOURCE_DIR}/cmake/third_party_notices.cmake
  DEPENDS
    ${PROJECT_SOURCE_DIR}/cmake/third_party_notices.cmake
    ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    # The folder, so deleting a license also rebuilds the notices.
    ${PROJECT_SOURCE_DIR}/third_party/licenses
    ${OT_LICENSE_TEXTS}
  VERBATIM
)
add_custom_target(third_party_notices ALL DEPENDS ${OT_NOTICES})
