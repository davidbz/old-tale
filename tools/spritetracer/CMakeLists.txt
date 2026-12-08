add_library(ot_tracer STATIC model.c hit.c camera.c palette.c png.c shade.c material.c sheet.c)
ot_configure_target(ot_tracer)
target_include_directories(ot_tracer PUBLIC ${PROJECT_SOURCE_DIR}/tools)
target_link_libraries(ot_tracer PUBLIC ot_core)
target_link_libraries(ot_tracer PRIVATE SDL3::SDL3)
if(UNIX)
  target_link_libraries(ot_tracer PRIVATE m)
endif()

# A fused multiply-add rounds once where a multiply and an add round twice, so contraction would
# change the tracer's output from one compiler to the next (docs/design/M01-asset-pipeline.md).
set(ot_fp_contract_off -ffp-contract=off)
if(CMAKE_C_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
  set(ot_fp_contract_off /clang:-ffp-contract=off)
endif()
target_compile_options(ot_tracer PRIVATE ${ot_fp_contract_off})

add_executable(old-tale-spritetracer main.c)
ot_configure_target(old-tale-spritetracer)
target_link_libraries(old-tale-spritetracer PRIVATE ot_tracer SDL3::SDL3)
