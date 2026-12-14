# A render stopped part way (--stop-after, as if it crashed) and picked up
# from its checkpoint must come out byte for byte as one traced in one go,
# with the same rays counted, even when the checkpoint ends in a cut-short
# tile; and a checkpoint of another image size must be refused, not used.
#
#   cmake -DRAYTHROWER=... -DCOMPARE=... -DSCENE=... -DOUTPUT=<directory>
#         -DNAME=<name> [-DSIZE=<w>x<h>] [-DMODE=threads|network] [-DPORT=...]
#         [-DEXR=ON] [-DPROGRESSIVE=ON] -P CheckpointTest.cmake
#
# PROGRESSIVE traces every run coarse to fine (raythrower --progressive), so
# the checkpoint holds a progressive pass's sparse tiles.

if(NOT MODE)
    set(MODE threads)
endif()
if(NOT SIZE)
    set(SIZE 64x48)
endif()
set(base "${OUTPUT}/${NAME}")
set(checkpoint "${base}.checkpoint")
file(REMOVE "${checkpoint}")

function(run expect_ok output)
    set(extra)
    if(EXR)
        list(APPEND extra --exr "${output}.exr")
    endif()
    if(PROGRESSIVE)
        list(APPEND extra --progressive "${output}_preview.png")
    endif()
    execute_process(COMMAND "${RAYTHROWER}" "${SCENE}" -q --size ${SIZE} --tile 8 -o "${output}" ${extra} ${ARGN}
                    RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 600)
    if(expect_ok AND NOT result EQUAL 0)
        message(FATAL_ERROR "raythrower failed (${result}):\n${out}\n${err}")
    elseif(NOT expect_ok AND result EQUAL 0)
        message(FATAL_ERROR "raythrower should have failed:\n${out}\n${err}")
    endif()
    set(LAST_ERR "${err}" PARENT_SCOPE)
endfunction()

function(rays_of file var)
    file(READ "${file}" json)
    string(JSON rays GET "${json}" rays)
    set(${var} "${rays}" PARENT_SCOPE)
endfunction()

# In one go.
run(TRUE "${base}_whole.raw" -N4 --stats-json "${base}_whole.json")

# Stopped twice, the second time picking up the first's tiles, then a
# cut-short tile on the end, then finished.
run(FALSE "${base}_resumed.raw" -N4 --checkpoint "${checkpoint}" --stop-after 6)
if(NOT EXISTS "${checkpoint}")
    message(FATAL_ERROR "The stopped render left no checkpoint")
endif()
run(FALSE "${base}_resumed.raw" -N2 --checkpoint "${checkpoint}" --stop-after 5)
file(APPEND "${checkpoint}" "garbage: a tile cut short")

# Another size must not use it, nor delete it.
run(FALSE "${base}_other.raw" -N2 --checkpoint "${checkpoint}" --size 48x48)
if(NOT LAST_ERR MATCHES "another scene or image size")
    message(FATAL_ERROR "A checkpoint of another size wasn't refused as such:\n${LAST_ERR}")
endif()
if(NOT EXISTS "${checkpoint}")
    message(FATAL_ERROR "A refused checkpoint was deleted")
endif()

if(MODE STREQUAL "network")
    run(TRUE "${base}_resumed.raw" -N3 --spawn --listen ${PORT} --timeout 60 --checkpoint "${checkpoint}"
        --stats-json "${base}_resumed.json")
else()
    run(TRUE "${base}_resumed.raw" -N3 --checkpoint "${checkpoint}" --stats-json "${base}_resumed.json")
endif()
if(EXISTS "${checkpoint}")
    message(FATAL_ERROR "The finished render left its checkpoint")
endif()

execute_process(COMMAND "${COMPARE}" "${base}_resumed.raw" "${base}_whole.raw" --exact RESULT_VARIABLE result)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "The resumed render differs from the one traced in one go")
endif()
if(EXR)
    file(SHA256 "${base}_resumed.raw.exr" resumed_exr)
    file(SHA256 "${base}_whole.raw.exr" whole_exr)
    if(NOT resumed_exr STREQUAL whole_exr)
        message(FATAL_ERROR "The resumed render's OpenEXR file differs")
    endif()
endif()
rays_of("${base}_whole.json" whole_rays)
rays_of("${base}_resumed.json" resumed_rays)
if(NOT whole_rays STREQUAL resumed_rays)
    message(FATAL_ERROR "The resumed render counted other rays:\n${resumed_rays}\nnot\n${whole_rays}")
endif()
