ot_add_test(test_harness unit/test_harness.c)

# The harness must report a failed expectation: a non-zero exit code, the
# failed expression, and the failing case.
ot_add_failing_test(test_harness_reports_failure
  "expected 1 == 2, got 1 and 2.*FAIL test_fails_on_purpose"
  unit/test_harness_reports_failure.c
)
