# Writes the PTX file PTX as a C++ source OUT: the bytes as an array, so any
# compiler takes it however long it is.
file(READ "${PTX}" RAY_PTX_HEX HEX)
string(LENGTH "${RAY_PTX_HEX}" RAY_PTX_HEX_LENGTH)
math(EXPR RAY_PTX_BYTES "${RAY_PTX_HEX_LENGTH} / 2")
string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," RAY_PTX_ARRAY "${RAY_PTX_HEX}")
file(WRITE "${OUT}" "// Made by cmake/EmbedPtx.cmake from PathTracer.cu's PTX. Don't edit.\n#include <stddef.h>\n"
     "extern const char g_acRayPathTracerPtx[];\nextern const size_t g_nRayPathTracerPtx;\n"
     "const char g_acRayPathTracerPtx[] = { ${RAY_PTX_ARRAY} 0 };\n"
     "const size_t g_nRayPathTracerPtx = ${RAY_PTX_BYTES};\n")
