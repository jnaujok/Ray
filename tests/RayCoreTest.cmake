# RayCore's C interface (raycore_test.cpp) against raythrower: renders the
# scene with raythrower to a PPM, then has raycore_test render it through the
# library and compare.
#
#   cmake -DRAYTHROWER=... -DRAYCORE_TEST=... -DSCENE=... -DSIZE=<w>x<h>
#         -DNOISY=<scene> -DANIMATED=<scene> -DOUTPUT=<dir> -P RayCoreTest.cmake

file(MAKE_DIRECTORY "${OUTPUT}")
string(REPLACE "x" ";" dims "${SIZE}")
list(GET dims 0 width)
list(GET dims 1 height)

execute_process(COMMAND "${RAYTHROWER}" "${SCENE}" -q --size ${SIZE} -o "${OUTPUT}/raythrower.raw"
                        --ppm "${OUTPUT}/raythrower.ppm"
                RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 600)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "raythrower failed (${result}):\n${out}\n${err}")
endif()

execute_process(COMMAND "${RAYTHROWER}" "${SCENE}" -q --size ${SIZE} --aa stratified:grid=2 -o "${OUTPUT}/raythrower_aa.raw"
                        --ppm "${OUTPUT}/raythrower_aa.ppm"
                RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 600)
if(NOT result EQUAL 0)
    message(FATAL_ERROR "raythrower failed (${result}):\n${out}\n${err}")
endif()

execute_process(COMMAND "${RAYCORE_TEST}" "${SCENE}" "${OUTPUT}/raythrower.ppm" ${width} ${height} "${NOISY}" "${ANIMATED}"
                        "${OUTPUT}/raythrower_aa.ppm"
                RESULT_VARIABLE result OUTPUT_VARIABLE out ERROR_VARIABLE err TIMEOUT 600)
message("${out}${err}")
if(NOT result EQUAL 0)
    message(FATAL_ERROR "raycore_test failed (${result})")
endif()
