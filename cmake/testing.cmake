# ot_add_test(<name> <source>...) builds one test executable with the warning
# set and registers it with ctest. Test sources include "ot_test.h".

function(ot_add_test name)
  add_executable(${name} ${ARGN})
  ot_set_warnings(${name})
  target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/tests)
  add_test(NAME ${name} COMMAND ${name})
endfunction()
