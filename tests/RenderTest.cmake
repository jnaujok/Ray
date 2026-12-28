# Renders a scene with raythrower and compares the result.
#
#   cmake -DRAYTHROWER=... -DCOMPARE=... -DSCENE=... -DOUTPUT=...
#         [-DREFERENCE=...] [-DMODE=threads|network] [-DEXACT_WITH=...]
#         [-DSELF_CHECK=ON] [-DAA=<sampler>] [-DCOLOR=<color model>]
#         [-DFILM=<film settings>] [-DSIZE=<w>x<h>] [-DTILE=<pixels>] [-DSTATS_JSON=<file>] [-DEXR=ON]
#         [-DENGINE_THREADS=<n>] [-DPROGRESSIVE=ON]
#         -P RenderTest.cmake
#
# MODE network renders with rayengine processes over TCP. EXACT_WITH names
# another render the output must match byte for byte; SELF_CHECK renders the
# scene with threads first, with the same options, and makes that the one to
# match. AA and COLOR pick the sampler and color model instead of the
# scene's; FILM changes the film's settings (raythrower --film); TILE the size of the tiles the tasks ask for. STATS_JSON has the
# render write its ray counts there (raythrower --stats-json). EXR has each
# render also write an OpenEXR file with its passes (raythrower --exr) beside
# its image, and with EXACT_WITH the two files must match byte for byte too.
# ENGINE_THREADS has MODE network start engines of that many threads each
# (sharing one copy of the scene), seven tasks in all, instead of three
# single-task engines. PROGRESSIVE has the render (not SELF_CHECK's) trace
# coarse to fine (raythrower --progressive), writing its preview PNG beside
# the output, which must then be there.

if(NOT MODE)
    set(MODE threads)
endif()

set(COMMON_ARGS "${SCENE}" -q)
if(AA)
    list(APPEND COMMON_ARGS --aa ${AA})
endif()
if(COLOR)
    list(APPEND COMMON_ARGS --color ${COLOR})
endif()
if(FILM)
    list(APPEND COMMON_ARGS --film ${FILM})
endif()
if(SIZE)
    list(APPEND COMMON_ARGS --size ${SIZE})
endif()
if(TILE)
    list(APPEND COMMON_ARGS --tile ${TILE})
endif()

set(STATS_ARGS)
if(STATS_JSON)
    set(STATS_ARGS --stats-json "${STATS_JSON}")
endif()

function(run_raythrower output)
    set(exr_args)
    if(EXR)
        string(REGEX REPLACE "\\.raw$" ".exr" exr_file "${output}")
        set(exr_args --exr "${exr_file}")
    endif()
    execute_process(COMMAND "${RAYTHROWER}" ${COMMON_ARGS} -o "${output}" ${exr_args} ${ARGN}
                    RESULT_VARIABLE RESULT
                    OUTPUT_VARIABLE STDOUT
                    ERROR_VARIABLE  STDERR
                    TIMEOUT 1800)  # the longest limit CMakeLists.txt gives a test; CTest enforces the shorter ones
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "raythrower failed (${RESULT}):\n${STDOUT}\n${STDERR}")
    endif()
endfunction()

if(SELF_CHECK)
    string(REGEX REPLACE "\\.raw$" "" BASE "${OUTPUT}")
    set(EXACT_WITH "${BASE}_threads.raw")
    run_raythrower("${EXACT_WITH}" -N4)
endif()

set(PROGRESSIVE_ARGS)
if(PROGRESSIVE)
    string(REGEX REPLACE "\\.raw$" "_preview.png" PREVIEW "${OUTPUT}")
    file(REMOVE "${PREVIEW}")
    list(APPEND STATS_ARGS --progressive "${PREVIEW}")
endif()

if(MODE STREQUAL "network")
    if(NOT PORT)
        set(PORT 0)     # let the system pick a free one
    endif()
    if(ENGINE_THREADS)
        run_raythrower("${OUTPUT}" -N7 --spawn --engine-threads ${ENGINE_THREADS} --listen ${PORT} --timeout 60 ${STATS_ARGS})
    else()
        run_raythrower("${OUTPUT}" -N3 --spawn --listen ${PORT} --timeout 60 ${STATS_ARGS})
    endif()
else()
    run_raythrower("${OUTPUT}" -N4 ${STATS_ARGS})
endif()

if(PROGRESSIVE AND NOT EXISTS "${PREVIEW}")
    message(FATAL_ERROR "The progressive render wrote no preview ${PREVIEW}")
endif()

if(REFERENCE)
    execute_process(COMMAND "${COMPARE}" "${OUTPUT}" "${REFERENCE}" RESULT_VARIABLE RESULT)
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "The render does not match ${REFERENCE}")
    endif()
endif()

if(EXACT_WITH)
    execute_process(COMMAND "${COMPARE}" "${OUTPUT}" "${EXACT_WITH}" --exact RESULT_VARIABLE RESULT)
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "The render is not identical to ${EXACT_WITH}")
    endif()
endif()

if(EXR AND EXACT_WITH)
    string(REGEX REPLACE "\\.raw$" ".exr" exr_out "${OUTPUT}")
    string(REGEX REPLACE "\\.raw$" ".exr" exr_with "${EXACT_WITH}")
    file(SHA256 "${exr_out}" exr_out_hash)
    file(SHA256 "${exr_with}" exr_with_hash)
    if(NOT exr_out_hash STREQUAL exr_with_hash)
        message(FATAL_ERROR "The OpenEXR file is not identical to ${exr_with}")
    endif()
endif()
