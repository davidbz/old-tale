cmake_minimum_required(VERSION 3.28)

project(old_tale_sdl3 LANGUAGES C)

include(${CMAKE_CURRENT_LIST_DIR}/../c_settings.cmake)
include(${CMAKE_CURRENT_LIST_DIR}/pin.cmake)
ot_fetch_sdl3(ON)
