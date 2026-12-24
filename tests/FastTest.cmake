# raythrower --fast (1.5.0) trades an exact image for speed: it must cast far
# fewer camera rays, and its image must stay close to the full render's.
#
#   cmake -DRAYTHROWER=... -DCOMPARE=... -DSCENE=... -DOUTPUT=<directory>
#         -DSIZE=<w>x<h> -DMEAN=<limit> -P FastTest.cmake
#
# Renders the scene as it is and with --fast, each writing --stats-json. The
# fast render must cast at most 45 camera rays for every 100 of the full one
# (a quarter; 4 of 9 for a grid of 3), and the mean difference of a channel
# between the two images must be under MEAN (of 255). The limit allows for
# Ray's own denoiser, the least of the three --fast may fall back to.

get_filename_component(NAME "${SCENE}" NAME_WE)
foreach(run full fast)
    set(JSON "${OUTPUT}/fast_${NAME}_${run}.json")
    set(ARGS "${SCENE}" -q -o "${OUTPUT}/fast_${NAME}_${run}.raw" --size ${SIZE} -N4 --stats-json "${JSON}")
    if(run STREQUAL "fast")
        list(APPEND ARGS --fast)
    endif()
    execute_process(COMMAND "${RAYTHROWER}" ${ARGS} RESULT_VARIABLE RESULT OUTPUT_VARIABLE OUT ERROR_VARIABLE ERR TIMEOUT 600)
    if(NOT RESULT EQUAL 0)
        message(FATAL_ERROR "raythrower (${run}) failed: ${RESULT}\n${OUT}\n${ERR}")
    endif()
    file(READ "${JSON}" TEXT)
    string(JSON RAYS GET "${TEXT}" rays)
    string(JSON CAMERA_${run} GET "${RAYS}" camera)
endforeach()

math(EXPR MOST "${CAMERA_full} * 45 / 100")
if(CAMERA_fast LESS_EQUAL 0 OR CAMERA_fast GREATER MOST)
    message(FATAL_ERROR "--fast cast ${CAMERA_fast} camera rays, the full render ${CAMERA_full}: not the quarter or so it should be")
endif()

execute_process(COMMAND "${COMPARE}" "${OUTPUT}/fast_${NAME}_fast.raw" "${OUTPUT}/fast_${NAME}_full.raw" --mean ${MEAN}
                RESULT_VARIABLE RESULT OUTPUT_VARIABLE OUT ERROR_VARIABLE ERR)
message(STATUS "${OUT}")
if(NOT RESULT EQUAL 0)
    message(FATAL_ERROR "--fast's image is too far from the full render's (mean limit ${MEAN}):\n${OUT}\n${ERR}")
endif()
