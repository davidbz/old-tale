ot_add_test(test_harness unit/test_harness.c)

# The harness must report a failed expectation. This executable fails on
# purpose; the test passes only when its output names the failing case and
# the failed expression.
add_executable(test_harness_reports_failure unit/test_harness_reports_failure.c)
ot_set_warnings(test_harness_reports_failure)
target_include_directories(test_harness_reports_failure PRIVATE ${PROJECT_SOURCE_DIR}/tests)
add_test(NAME test_harness_reports_failure COMMAND test_harness_reports_failure)
set_tests_properties(test_harness_reports_failure PROPERTIES
  PASS_REGULAR_EXPRESSION "expected 1 == 2, got 1 and 2.*FAIL test_fails_on_purpose"
)
