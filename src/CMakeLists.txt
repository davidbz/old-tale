add_library(ot_core STATIC core/ot_err.c)
ot_configure_target(ot_core)
# Callers include headers by module path, such as "core/ot_err.h".
target_include_directories(ot_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})

# The argument parser has no SDL dependency, so its tests and fuzz target
# build without SDL.
add_library(ot_platform_args STATIC platform/args.c)
ot_configure_target(ot_platform_args)
target_link_libraries(ot_platform_args PUBLIC ot_core)

add_executable(old-tale-sandbox platform/main.c)
ot_configure_target(old-tale-sandbox)
target_link_libraries(old-tale-sandbox PRIVATE ot_platform_args SDL3::SDL3)

# The notices that ship next to the sandbox: THIRD_PARTY_NOTICES.md plus the
# committed license texts in third_party/licenses/
# (cmake/third_party_notices.cmake).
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
    # The folder itself, so deleting a license file also rebuilds the notices.
    ${PROJECT_SOURCE_DIR}/third_party/licenses
    ${OT_LICENSE_TEXTS}
  VERBATIM
)
add_custom_target(third_party_notices ALL DEPENDS ${OT_NOTICES})
