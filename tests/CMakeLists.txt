ot_add_test(test_harness unit/test_harness.c)

ot_add_failing_test(test_harness_reports_failure
  "expected 1 == 2, got 1 and 2.*FAIL test_fails_on_purpose"
  unit/test_harness_reports_failure.c
)

ot_add_test(test_ot_err unit/test_ot_err.c)
target_link_libraries(test_ot_err PRIVATE ot_core)

ot_add_test(test_plat_args unit/test_plat_args.c)
target_link_libraries(test_plat_args PRIVATE ot_platform_args)

ot_add_test(test_core_tbl unit/test_core_tbl.c)
target_link_libraries(test_core_tbl PRIVATE ot_core)

ot_add_test(test_tracer_model unit/test_tracer_model.c)
target_link_libraries(test_tracer_model PRIVATE ot_tracer)

ot_add_test(test_tracer_hit unit/test_tracer_hit.c)
target_link_libraries(test_tracer_hit PRIVATE ot_tracer)

ot_add_test(test_tracer_palette unit/test_tracer_palette.c)
target_link_libraries(test_tracer_palette PRIVATE ot_tracer)

ot_add_test(test_tracer_png unit/test_tracer_png.c)
target_link_libraries(test_tracer_png PRIVATE ot_tracer SDL3::SDL3)
target_compile_definitions(test_tracer_png PRIVATE
  OT_PALETTE_PATH="${PROJECT_SOURCE_DIR}/data/palette.tbl"
  OT_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}"
)

ot_add_test(test_tracer_camera unit/test_tracer_camera.c)
target_link_libraries(test_tracer_camera PRIVATE ot_tracer)

ot_add_test(test_tracer_render unit/test_tracer_render.c)
target_link_libraries(test_tracer_render PRIVATE ot_tracer)

ot_add_test(test_tracer_material unit/test_tracer_material.c)
target_link_libraries(test_tracer_material PRIVATE ot_tracer)

ot_add_test(test_tracer_sheet unit/test_tracer_sheet.c)
target_link_libraries(test_tracer_sheet PRIVATE ot_tracer SDL3::SDL3)
target_compile_definitions(test_tracer_sheet PRIVATE OT_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}")

ot_add_test(test_tracer_golden golden/test_tracer_golden.c)
target_link_libraries(test_tracer_golden PRIVATE ot_tracer SDL3::SDL3)
target_compile_definitions(test_tracer_golden PRIVATE
  OT_PALETTE_PATH="${PROJECT_SOURCE_DIR}/data/palette.tbl"
  OT_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden/tracer"
)

foreach(case IN ITEMS "video;nosuchdriver;" "render;offscreen;nosuchdriver")
  list(GET case 0 name)
  list(GET case 1 video)
  list(GET case 2 render)
  add_test(NAME sandbox_reports_${name}_failure
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:old-tale-sandbox>
      "-DARGS=--max-frames 1"
      "-DPATTERN=OT_ERR_PLATFORM: [^ \r\n]"
      -P ${PROJECT_SOURCE_DIR}/cmake/expect_failure.cmake
  )
  set_tests_properties(sandbox_reports_${name}_failure PROPERTIES
    ENVIRONMENT "SDL_VIDEO_DRIVER=${video};SDL_RENDER_DRIVER=${render}"
  )
endforeach()

# GCC prints [-Werror=unused-result]; Clang and clang-cl print [-Werror,-Wunused-result].
add_executable(compile_fail_ignores_result EXCLUDE_FROM_ALL compile_fail/ignores_result.c)
ot_configure_target(compile_fail_ignores_result)
target_link_libraries(compile_fail_ignores_result PRIVATE ot_core)
add_test(NAME ot_must_use_rejects_ignored_result
  COMMAND ${CMAKE_COMMAND} --build ${CMAKE_BINARY_DIR} --config $<CONFIG> --target compile_fail_ignores_result
)
set_tests_properties(ot_must_use_rejects_ignored_result PROPERTIES
  PASS_REGULAR_EXPRESSION "Werror[=,](-W)?unused-result"
)

add_subdirectory(fuzz)
