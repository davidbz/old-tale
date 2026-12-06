add_library(ot_core STATIC core/ot_err.c)
ot_set_warnings(ot_core)
target_include_directories(ot_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/core)
