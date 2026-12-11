# Renders an animation three ways and checks they agree, frame by frame,
# byte for byte:
#
#   threads     raythrower --frames, its threads stepping one copy of the
#               scene from frame to frame;
#   fresh       raythrower --frame for each frame, reading the scene afresh;
#   network     raythrower --frames with engines that read the scene once
#               and step it by frame messages (two engines of two threads).
#
# Then the last frame must match the reference render.
#
#   cmake -DRAYTHROWER=... -DCOMPARE=... -DSCENE=... -DDIR=... -DFIRST=0 -DLAST=2
#         [-DREFERENCE=...] -P AnimationTest.cmake

function(run_raythrower)
    execute_process(COMMAND "${RAYTHROWER}" "${SCENE}" -q ${ARGN}
                    RESULT_VARIABLE RESULT
                    OUTPUT_VARIABLE STDOUT
                    ERROR_VARIABLE  STDERR
                    TIMEOUT 900)
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "raythrower failed (${RESULT}):\n${STDOUT}\n${STDERR}")
    endif()
endfunction()

file(MAKE_DIRECTORY "${DIR}")
run_raythrower(-N4 --tile 16 --frames ${FIRST}-${LAST} -o "${DIR}/threads_####.raw")
run_raythrower(-N4 --spawn --listen 0 --engine-threads 2 --timeout 60 --tile 16 --frames ${FIRST}-${LAST}
               -o "${DIR}/network_####.raw" --stats-json "${DIR}/network_stats.json")

foreach(frame RANGE ${FIRST} ${LAST})
    string(LENGTH "${frame}" digits)
    set(padded "${frame}")
    while(digits LESS 4)
        string(PREPEND padded "0")
        math(EXPR digits "${digits} + 1")
    endwhile()
    run_raythrower(-N3 --tile 16 --frame ${frame} -o "${DIR}/fresh_${padded}.raw")
    foreach(way threads network)
        execute_process(COMMAND "${COMPARE}" "${DIR}/${way}_${padded}.raw" "${DIR}/fresh_${padded}.raw" --exact
                        RESULT_VARIABLE RESULT)
        if(NOT RESULT EQUAL 0)
            message(FATAL_ERROR "Frame ${frame} rendered by ${way} is not the frame rendered afresh")
        endif()
    endforeach()
    set(last "${DIR}/fresh_${padded}.raw")
endforeach()

file(READ "${DIR}/network_stats.json" stats)
if(NOT stats MATCHES "\"engines\": \\[" OR NOT stats MATCHES "\"tasks\": 2")
    message(FATAL_ERROR "The stats don't list the engines:\n${stats}")
endif()

if(REFERENCE)
    execute_process(COMMAND "${COMPARE}" "${last}" "${REFERENCE}" RESULT_VARIABLE RESULT)
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "The last frame does not match ${REFERENCE}")
    endif()
endif()
