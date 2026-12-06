# cmake -DOUT=<file> -DPROJECT_NOTICES=<THIRD_PARTY_NOTICES.md> -DSDL_SRC=<dir>
#       -P third_party_notices.cmake
#
# Writes the notices file that ships next to old-tale-sandbox. It is built
# from the pinned SDL3 source, so it always matches the code in the binary:
# SDL3's own license, the bundled code whose licenses ask for their notice
# in binary distributions, and the copyright of each Wayland protocol that
# SDL3 generates code from. A missing license file or header fails the build.
# src/CMakeLists.txt lists the same SDL3 files as the build's dependencies.

function(append_file title path)
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "license file not found: ${path}")
  endif()
  file(READ "${path}" body)
  string(APPEND text "\n\n==== ${title} ====\n\n${body}")
  set(text "${text}" PARENT_SCOPE)
endfunction()

# Appends the comment block that opens a source file: its license header.
function(append_header title path)
  if(NOT EXISTS "${path}")
    message(FATAL_ERROR "source file not found: ${path}")
  endif()
  file(READ "${path}" source)
  string(FIND "${source}" "/*" start)
  string(FIND "${source}" "*/" end)
  if(NOT start EQUAL 0 OR end LESS 0)
    message(FATAL_ERROR "no license comment at the top of ${path}")
  endif()
  math(EXPR length "${end} + 2")
  string(SUBSTRING "${source}" 0 ${length} header)
  string(APPEND text "\n\n==== ${title} ====\n\n${header}\n")
  set(text "${text}" PARENT_SCOPE)
endfunction()

file(READ "${PROJECT_NOTICES}" text)
append_file("SDL3 (zlib)" "${SDL_SRC}/LICENSE.txt")
append_file("SDL3: src/video/yuv2rgb (BSD-3-Clause)" "${SDL_SRC}/src/video/yuv2rgb/LICENSE")
append_file("SDL3: src/hidapi (BSD-3-Clause, chosen from its three license options)" "${SDL_SRC}/src/hidapi/LICENSE-bsd.txt")
append_header("SDL3: src/hidapi copyright header" "${SDL_SRC}/src/hidapi/linux/hid.c")
append_header("SDL3: src/events/imKStoUCS.c (MIT)" "${SDL_SRC}/src/events/imKStoUCS.c")
append_header("SDL3: src/video/x11/edid-parse.c (MIT)" "${SDL_SRC}/src/video/x11/edid-parse.c")
append_header("SDL3: src/video/x11/xsettings-client.c (HPND)" "${SDL_SRC}/src/video/x11/xsettings-client.c")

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
    string(APPEND text "\n\n==== SDL3: Wayland protocol ${name} ====\n
This protocol file is part of wayland-protocols
(https://gitlab.freedesktop.org/wayland/wayland-protocols) and carries no
copyright block of its own. wayland-protocols is distributed under the MIT
license.
")
    continue()
  endif()
  set(block "${CMAKE_MATCH_1}")
  string(REPLACE "&lt;" "<" block "${block}")
  string(REPLACE "&gt;" ">" block "${block}")
  string(REPLACE "&amp;" "&" block "${block}")
  string(APPEND text "\n\n==== SDL3: Wayland protocol ${name} ====\n${block}")
endforeach()

file(WRITE "${OUT}" "${text}")
