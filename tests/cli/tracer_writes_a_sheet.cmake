# cmake -DEXE=<tracer> -DPALETTE=<palette.tbl> -DOUT=<dir> -DMODELS=<a.model|b.model> -P tracer_writes_a_sheet.cmake
# The second run writes over the first run's files.

set(runs 2)
set(outputs "sheet.png;sheet.shadow.png;sheet.sheet")

file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
string(REPLACE "|" ";" models "${MODELS}")
foreach(run RANGE 1 ${runs})
  execute_process(
    COMMAND "${EXE}" "${PALETTE}" "${OUT}" sheet ${models}
    RESULT_VARIABLE result
    OUTPUT_VARIABLE out
    ERROR_VARIABLE err
  )
  if(NOT "${result}" STREQUAL "0" OR NOT "${out}${err}" STREQUAL "")
    message(FATAL_ERROR "expected run ${run} of ${EXE} to exit 0 quietly, but it exited ${result}:\n${out}${err}")
  endif()
  file(GLOB written RELATIVE "${OUT}" "${OUT}/*")
  list(SORT written)
  if(NOT "${written}" STREQUAL "${outputs}")
    message(FATAL_ERROR "expected run ${run} to leave '${outputs}' in ${OUT}, but it left '${written}'")
  endif()
endforeach()
