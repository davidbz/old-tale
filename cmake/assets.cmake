option(OT_ASSETS "Add the assets target, which needs Python 3.12" OFF)

if(NOT OT_ASSETS)
  return()
endif()

find_package(Python3 3.12 REQUIRED COMPONENTS Interpreter)
if(NOT TARGET old-tale-spritetracer)
  message(FATAL_ERROR "OT_ASSETS needs the old-tale-spritetracer target from tools/spritetracer.")
endif()

add_custom_target(assets
  COMMAND ${PROJECT_SOURCE_DIR}/tools/assets/build.sh
    ${Python3_EXECUTABLE}
    $<TARGET_FILE:old-tale-spritetracer>
    ${PROJECT_SOURCE_DIR}/data/palette.tbl
    ${CMAKE_BINARY_DIR}/assets
  COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/tools/assets/seams.py
    ${PROJECT_SOURCE_DIR}/data/palette.tbl
    ${CMAKE_BINARY_DIR}/assets/sprites/terrain/terrain.item
  VERBATIM
  USES_TERMINAL
)
