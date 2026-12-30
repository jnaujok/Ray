# Fails if a file of scene_core includes a header of ray_render's.
#
#   cmake -DROOT=<source dir> -DSOURCES=<scene_core's sources>
#         -DDRIVER=<ray_render's headers> -P LintCoreLine.cmake
#
# scene_core (the scene library) is linked by renderers that have none of
# Ray's own render driver, so nothing in it may need a tile, a task, the farm
# or a backend. Every header under core/ that isn't one of ray_render's is
# scene_core's, and is checked with its sources. CMakeLists.txt has the lists.

cmake_policy(VERSION 3.18)

foreach(NEEDED ROOT SOURCES DRIVER)
    if(NOT ${NEEDED})
        message(FATAL_ERROR "${NEEDED} is not set")
    endif()
endforeach()

set(DRIVER_NAMES "")
foreach(HEADER IN LISTS DRIVER)
    if(NOT EXISTS "${ROOT}/${HEADER}")
        message(FATAL_ERROR "RAY_RENDER_HEADERS names ${HEADER}, which isn't there")
    endif()
    get_filename_component(NAME "${HEADER}" NAME)
    list(APPEND DRIVER_NAMES "${NAME}")
endforeach()

file(GLOB HEADERS RELATIVE "${ROOT}" "${ROOT}/core/include/*.h" "${ROOT}/core/shared/*.h" "${ROOT}/core/src/simd/*")
list(REMOVE_ITEM HEADERS ${DRIVER})

set(FOUND "")
foreach(FILE IN LISTS SOURCES HEADERS)
    file(STRINGS "${ROOT}/${FILE}" LINES REGEX "^[ \t]*#[ \t]*include")
    foreach(LINE IN LISTS LINES)
        if(LINE MATCHES "[<\"]([^>\"]*/)?([A-Za-z0-9_]+\\.h)[>\"]" AND CMAKE_MATCH_2 IN_LIST DRIVER_NAMES)
            string(APPEND FOUND "  ${FILE} includes ${CMAKE_MATCH_2}\n")
        endif()
    endforeach()
endforeach()

if(FOUND)
    message(FATAL_ERROR "The scene library (scene_core) uses Ray's render driver (ray_render):\n${FOUND}"
                        "Move what it needs into a file of scene_core's own, or the code into ray_render.")
endif()
message(STATUS "scene_core includes nothing of ray_render's.")
