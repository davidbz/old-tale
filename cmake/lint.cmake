# `cmake --build <dir> --target lint` runs every linter that CI runs, through
# the same scripts. The scripts configure their own build in build/lint.

add_custom_target(lint
  COMMAND ${PROJECT_SOURCE_DIR}/tools/lint/c_lint.sh
  COMMAND ${PROJECT_SOURCE_DIR}/tools/lint/py_lint.sh
  WORKING_DIRECTORY ${PROJECT_SOURCE_DIR}
  USES_TERMINAL
  VERBATIM
)
