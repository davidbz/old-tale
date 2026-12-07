ot_add_test(test_harness unit/test_harness.c)

# The harness must report a failed expectation: a non-zero exit code, the
# failed expression, and the failing case.
ot_add_failing_test(test_harness_reports_failure
  "expected 1 == 2, got 1 and 2.*FAIL test_fails_on_purpose"
  unit/test_harness_reports_failure.c
)

ot_add_test(test_ot_err unit/test_ot_err.c)
target_link_libraries(test_ot_err PRIVATE ot_core)

ot_add_test(test_plat_args unit/test_plat_args.c)
target_link_libraries(test_plat_args PRIVATE ot_platform_args)

# The sandbox must exit non-zero with the SDL reason when SDL fails, both in
# SDL_Init (an unknown video driver) and after it (an unknown render driver).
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

# OT_MUST_USE must turn an ignored ot_err into a build error. The test builds
# a file that ignores one and passes only on the unused-result error, as an
# error and not a warning: [-Werror=unused-result] on GCC,
# [-Werror,-Wunused-result] on Clang and clang-cl.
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
