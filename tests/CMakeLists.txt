ot_add_test(test_harness unit/test_harness.c)

ot_add_failing_test(test_harness_reports_failure
  "expected 1 == 2, got 1 and 2.*FAIL test_fails_on_purpose"
  unit/test_harness_reports_failure.c
)

ot_add_test(test_ot_err unit/test_ot_err.c)
target_link_libraries(test_ot_err PRIVATE ot_core)

ot_add_test(test_plat_args unit/test_plat_args.c)
target_link_libraries(test_plat_args PRIVATE ot_platform_args)

ot_add_test(test_plat_clock unit/test_plat_clock.c)
target_link_libraries(test_plat_clock PRIVATE ot_platform_clock)

ot_add_test(test_plat_input_sdl unit/test_plat_input_sdl.c)
target_link_libraries(test_plat_input_sdl PRIVATE ot_platform_input)

ot_add_test(test_core_tbl unit/test_core_tbl.c)
target_link_libraries(test_core_tbl PRIVATE ot_core)

ot_add_test(test_core_fx unit/test_core_fx.c)
target_link_libraries(test_core_fx PRIVATE ot_core)
if(UNIX)
  target_link_libraries(test_core_fx PRIVATE m)
endif()

ot_add_test(test_core_rng unit/test_core_rng.c)
target_link_libraries(test_core_rng PRIVATE ot_core)

ot_add_test(test_core_arena unit/test_core_arena.c)
target_link_libraries(test_core_arena PRIVATE ot_core)

ot_add_test(test_core_time unit/test_core_time.c)
target_link_libraries(test_core_time PRIVATE ot_core)

ot_add_test(test_core_log unit/test_core_log.c)
target_link_libraries(test_core_log PRIVATE ot_core)

ot_add_test(test_sim_state unit/test_sim_state.c)
target_link_libraries(test_sim_state PRIVATE ot_sim)

ot_add_test(test_sim_command unit/test_sim_command.c)
target_link_libraries(test_sim_command PRIVATE ot_sim)

ot_add_test(test_sim_stream unit/test_sim_stream.c)
target_link_libraries(test_sim_stream PRIVATE ot_sim)

ot_add_test(test_sim_tables unit/test_sim_tables.c)
target_link_libraries(test_sim_tables PRIVATE ot_sim SDL3::SDL3)
target_compile_definitions(test_sim_tables PRIVATE OT_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

ot_add_test(test_sim_map unit/test_sim_map.c)
target_link_libraries(test_sim_map PRIVATE ot_sim SDL3::SDL3)
target_compile_definitions(test_sim_map PRIVATE OT_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

ot_add_test(test_sim_path unit/test_sim_path.c)
target_link_libraries(test_sim_path PRIVATE ot_sim SDL3::SDL3)
target_compile_definitions(test_sim_path PRIVATE OT_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

ot_add_test(test_sim_move unit/test_sim_move.c)
target_link_libraries(test_sim_move PRIVATE ot_sim SDL3::SDL3)
target_compile_definitions(test_sim_move PRIVATE OT_DATA_DIR="${PROJECT_SOURCE_DIR}/data")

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
  OT_OUT_DIR="${CMAKE_CURRENT_BINARY_DIR}"
)

ot_add_test(test_determinism determinism/test_determinism.c)
target_link_libraries(test_determinism PRIVATE ot_sim SDL3::SDL3)
target_compile_definitions(test_determinism PRIVATE
  OT_DETERMINISM_DIR="${CMAKE_CURRENT_SOURCE_DIR}/determinism"
  OT_DETERMINISM_GOLDEN_DIR="${CMAKE_CURRENT_SOURCE_DIR}/golden/determinism"
)

add_test(NAME tracer_cli_prints_its_usage
  COMMAND ${CMAKE_COMMAND}
    -DEXE=$<TARGET_FILE:old-tale-spritetracer>
    "-DPATTERN=OT_ERR_ARGS[\r\n]+usage: old-tale-spritetracer PALETTE OUTDIR NAME MODEL"
    -P ${PROJECT_SOURCE_DIR}/cmake/expect_failure.cmake
)

add_test(NAME tracer_cli_rejects_a_name_with_a_slash
  COMMAND ${CMAKE_COMMAND}
    -DEXE=$<TARGET_FILE:old-tale-spritetracer>
    "-DARGS=${PROJECT_SOURCE_DIR}/data/palette.tbl ${CMAKE_CURRENT_BINARY_DIR} sub/sheet ${CMAKE_CURRENT_SOURCE_DIR}/cli/hull.model"
    "-DPATTERN=OT_ERR_ARGS[\r\n]+usage: "
    -P ${PROJECT_SOURCE_DIR}/cmake/expect_failure.cmake
)

# MODELS are paths under tests/, joined with | because ; would split the argument.
function(ot_add_tracer_cli_test name script)
  cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "MODELS;ARGS")
  list(TRANSFORM arg_MODELS PREPEND ${CMAKE_CURRENT_SOURCE_DIR}/)
  string(JOIN "|" models ${arg_MODELS})
  add_test(NAME ${name}
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:old-tale-spritetracer>
      -DPALETTE=${PROJECT_SOURCE_DIR}/data/palette.tbl
      -DOUT=${CMAKE_CURRENT_BINARY_DIR}/${name}
      -DMODELS=${models}
      ${arg_ARGS}
      -P ${CMAKE_CURRENT_SOURCE_DIR}/cli/${script}
  )
endfunction()

ot_add_tracer_cli_test(tracer_cli_writes_a_sheet_twice tracer_writes_a_sheet.cmake MODELS cli/hull.model cli/hull.model)
ot_add_tracer_cli_test(tracer_cli_writes_the_golden_sheet_twice tracer_writes_a_sheet.cmake
  MODELS golden/tracer/sheet.00.model golden/tracer/sheet.01.model
  ARGS -DCHECK=$<TARGET_FILE:test_tracer_golden>
)
ot_add_tracer_cli_test(tracer_cli_rejects_a_bad_model tracer_fails_cleanly.cmake
  MODELS cli/hull.model cli/unknown_shape.model
  ARGS "-DPATTERN=OT_ERR_MODEL_UNKNOWN_SHAPE: [^\r\n]*unknown_shape[.]model:16[\r\n]"
)
ot_add_tracer_cli_test(tracer_cli_rejects_frames_that_differ tracer_fails_cleanly.cmake
  MODELS cli/hull.model cli/lowered_ground.model
  ARGS "-DPATTERN=OT_ERR_SHEET_GROUND: [^\r\n]*lowered_ground[.]model: differs from [^\r\n]*hull[.]model[\r\n]"
)
ot_add_tracer_cli_test(tracer_cli_rejects_frames_in_other_directions tracer_fails_cleanly.cmake
  MODELS cli/hull.model cli/one_direction.model
  ARGS "-DPATTERN=OT_ERR_SHEET_DIRECTIONS: [^\r\n]*one_direction[.]model: differs from [^\r\n]*hull[.]model[\r\n]"
)
ot_add_tracer_cli_test(tracer_cli_writes_a_one_direction_sheet_twice tracer_writes_a_sheet.cmake
  MODELS cli/one_direction.model cli/one_direction.model
)
ot_add_tracer_cli_test(tracer_cli_removes_its_files_when_a_rename_fails tracer_fails_cleanly.cmake
  MODELS cli/hull.model
  ARGS -DBLOCK=sheet.sheet "-DPATTERN=OT_ERR_FILE_RENAME: [^\r\n]*sheet[.]sheet: [^\r\n]"
)
ot_add_tracer_cli_test(tracer_cli_removes_its_files_when_a_save_fails tracer_fails_cleanly.cmake
  MODELS cli/hull.model
  ARGS -DBLOCK=sheet.sheet.part "-DPATTERN=OT_ERR_SHEET_SAVE: [^\r\n]*sheet[.]sheet[.]part: [^\r\n]"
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

set(OT_BROKEN_DATA ${PROJECT_SOURCE_DIR}/tests/cli/broken_data)
foreach(case IN ITEMS
    "a_missing_map;--map nowhere --assets ${PROJECT_SOURCE_DIR}/data --data ${PROJECT_SOURCE_DIR}/data;OT_ERR_FILE_READ;nowhere[.]map"
    "a_missing_assets_folder;--map crossroads_small --assets ${PROJECT_SOURCE_DIR}/nowhere --data ${PROJECT_SOURCE_DIR}/data;OT_ERR_FILE_READ;nowhere: "
    "a_file_as_assets_folder;--map crossroads_small --assets ${PROJECT_SOURCE_DIR}/data/terrain.tbl --data ${PROJECT_SOURCE_DIR}/data;OT_ERR_FILE_READ;terrain[.]tbl: not a folder"
    "a_missing_data_folder;--map crossroads_small --assets ${PROJECT_SOURCE_DIR}/data --data ${PROJECT_SOURCE_DIR}/nowhere;OT_ERR_FILE_READ;nowhere/terrain[.]tbl"
    "a_broken_map;--map broken --assets ${PROJECT_SOURCE_DIR}/data --data ${OT_BROKEN_DATA};OT_ERR_SIM_MAP_ROW_LENGTH;broken[.]map:10")
  list(GET case 0 name)
  list(GET case 1 args)
  list(GET case 2 err)
  list(GET case 3 pattern)
  add_test(NAME sandbox_rejects_${name}
    COMMAND ${CMAKE_COMMAND}
      -DEXE=$<TARGET_FILE:old-tale-sandbox>
      "-DARGS=${args}"
      "-DPATTERN=${err}: [^\r\n]*${pattern}"
      -P ${PROJECT_SOURCE_DIR}/cmake/expect_failure.cmake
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
