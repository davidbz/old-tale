# cmake -DOUT=<file> -DPROJECT_NOTICES=<THIRD_PARTY_NOTICES.md> -DSDL_SRC=<dir>
#       -P third_party_notices.cmake
#
# Writes the notices file that ships next to old-tale-sandbox. It is built
# from the pinned SDL3 source, so it always matches the code in the binary:
# SDL3's own license, the bundled code whose licenses ask for their notice
# in binary distributions, and the copyright of each Wayland protocol that
# SDL3 generates code from. A missing license file fails the build.

function(append_file title path)
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "license file not found: ${path}")
  endif()
  file(READ "${path}" body)
  string(APPEND text "\n\n==== ${title} ====\n\n${body}")
  set(text "${text}" PARENT_SCOPE)
endfunction()

file(READ "${PROJECT_NOTICES}" text)
append_file("SDL3 (zlib)" "${SDL_SRC}/LICENSE.txt")
append_file("SDL3: src/video/yuv2rgb (BSD-3-Clause)" "${SDL_SRC}/src/video/yuv2rgb/LICENSE")
append_file("SDL3: src/hidapi (BSD-3-Clause, chosen from its three license options)" "${SDL_SRC}/src/hidapi/LICENSE-bsd.txt")

string(APPEND text "\n\n==== SDL3: src/libm ====\n
Copyright (C) 1993 by Sun Microsystems, Inc. All rights reserved.

Developed at SunPro, a Sun Microsystems, Inc. business.
Permission to use, copy, modify, and distribute this
software is freely granted, provided that this notice
is preserved.
")

file(GLOB protocols "${SDL_SRC}/wayland-protocols/*.xml")
list(SORT protocols)
if(NOT protocols)
  message(FATAL_ERROR "no Wayland protocol files found in ${SDL_SRC}/wayland-protocols")
endif()
foreach(protocol IN LISTS protocols)
  get_filename_component(name "${protocol}" NAME)
  file(READ "${protocol}" xml)
  string(REGEX MATCH "<copyright>(.*)</copyright>" match "${xml}")
  if(NOT match)
    # Some protocol files carry no copyright block; there is nothing to reproduce.
    continue()
  endif()
  string(APPEND text "\n\n==== SDL3: Wayland protocol ${name} ====\n${CMAKE_MATCH_1}")
endforeach()

file(WRITE "${OUT}" "${text}")
