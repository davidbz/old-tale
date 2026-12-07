# cmake -DOUT=<file> -DPROJECT_NOTICES=<THIRD_PARTY_NOTICES.md> -DLICENSES_DIR=<dir>
#       -P third_party_notices.cmake
# Reads only committed files, never third-party source: that code is a black box.

file(READ "${PROJECT_NOTICES}" text)
file(GLOB licenses "${LICENSES_DIR}/*")
list(SORT licenses)
if(NOT licenses)
  message(FATAL_ERROR "no license texts found in ${LICENSES_DIR}")
endif()
foreach(license IN LISTS licenses)
  if(NOT license MATCHES "\\.txt$")
    message(FATAL_ERROR "${license}: license texts must be .txt files")
  endif()
endforeach()
foreach(license IN LISTS licenses)
  file(READ "${license}" body)
  string(APPEND text "\n\n${body}")
endforeach()
file(WRITE "${OUT}" "${text}")
