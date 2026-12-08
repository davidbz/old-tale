# cmake -DEXE=<tracer> -DPALETTE=<palette.tbl> -DOUT=<dir> -DMODELS=<a.model|b.model> -DPATTERN=<regex>
#   [-DBLOCK=<name>] -P tracer_fails_cleanly.cmake
# BLOCK names a folder made in OUT first, in the way of one of the tracer's outputs.

file(REMOVE_RECURSE "${OUT}")
file(MAKE_DIRECTORY "${OUT}")
if(BLOCK)
  file(MAKE_DIRECTORY "${OUT}/${BLOCK}")
endif()
string(REPLACE "|" ";" models "${MODELS}")
execute_process(
  COMMAND "${EXE}" "${PALETTE}" "${OUT}" sheet ${models}
  RESULT_VARIABLE result
  OUTPUT_VARIABLE out
  ERROR_VARIABLE err
)
if("${result}" STREQUAL "0")
  message(FATAL_ERROR "expected ${EXE} to exit non-zero, but it exited 0")
endif()
if(err MATCHES "(Address|Leak|UndefinedBehavior)Sanitizer|runtime error:")
  message(FATAL_ERROR "${EXE} failed with a sanitizer report:\n${err}")
endif()
string(REGEX MATCHALL "old-tale-spritetracer: " messages "${err}")
list(LENGTH messages message_count)
if(NOT "${out}" STREQUAL "" OR NOT message_count EQUAL 1 OR NOT err MATCHES "${PATTERN}")
  message(FATAL_ERROR "expected one message on stderr matching '${PATTERN}', got:\n${out}${err}")
endif()
file(GLOB left RELATIVE "${OUT}" "${OUT}/*")
if(NOT "${left}" STREQUAL "${BLOCK}")
  message(FATAL_ERROR "expected ${OUT} to hold only '${BLOCK}', but it holds '${left}'")
endif()
