# cmake -DOUT=<file> -DPROJECT_NOTICES=<THIRD_PARTY_NOTICES.md> -DLICENSES_DIR=<dir>
#       -P third_party_notices.cmake
#
# Writes the notices file that ships next to old-tale-sandbox: the repo's
# THIRD_PARTY_NOTICES.md followed by every license text in
# third_party/licenses/, in name order. It reads only files committed to this
# repository, never third-party source (AGENTS.md: third-party code is a
# black box). An empty licenses folder fails the build.

file(READ "${PROJECT_NOTICES}" text)
file(GLOB licenses "${LICENSES_DIR}/*")
list(SORT licenses)
if(NOT licenses)
  message(FATAL_ERROR "no license texts found in ${LICENSES_DIR}")
endif()
# Every file in the folder ships, so a license saved under another name
# can't be skipped without notice.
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
