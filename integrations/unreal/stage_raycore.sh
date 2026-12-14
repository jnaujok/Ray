#!/bin/sh
# Builds RayCore (the core as a shared library) and stages it into the Unreal
# plugin, where RayRenderer.Build.cs looks for it:
#
#     integrations/unreal/stage_raycore.sh [build dir]
#
# RayRenderer/Source/ThirdParty/RayCore/include/RayCoreApi.h and
# lib/<Linux|Mac>/libRayCore.{so,dylib}, with Intel Open Image Denoise's
# libraries beside it (RAY_OIDN; set RAY_OIDN=OFF in the environment to
# build without it). Nothing staged is committed (see .gitignore). On
# Windows, build the RayCore target with CMake (-DRAY_OIDN=ON) and copy
# RayCore.dll, RayCore.lib and Open Image Denoise's DLLs into lib/Win64 the
# same way.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BUILD=${1:-$ROOT/build-raycore}
case "$(uname -s)" in
    Darwin) PLATFORM=Mac;   LIB=libRayCore.dylib ;;
    *)      PLATFORM=Linux; LIB=libRayCore.so ;;
esac
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_TESTS=OFF -DRAY_BUILD_LIBRARY=ON -DRAY_OIDN="${RAY_OIDN:-ON}" >/dev/null
cmake --build "$BUILD" --target RayCore --parallel
STAGE=$HERE/RayRenderer/Source/ThirdParty/RayCore
mkdir -p "$STAGE/include" "$STAGE/lib/$PLATFORM"
cp "$ROOT/core/include/RayCoreApi.h" "$STAGE/include/"
rm -f "$STAGE/lib/$PLATFORM/"*
cp "$BUILD/$LIB" "$STAGE/lib/$PLATFORM/"
if [ -d "$BUILD/_deps/oidn-src/lib" ] && [ "${RAY_OIDN:-ON}" = "ON" ]; then
    # Its core, its CPU device and TBB; the GPU devices (CUDA, HIP, SYCL)
    # are large and left out.
    for NAME in "libOpenImageDenoise.*" "libOpenImageDenoise_core.*" "libOpenImageDenoise_device_cpu.*" "libtbb.*"; do
        cp -P "$BUILD"/_deps/oidn-src/lib/$NAME "$STAGE/lib/$PLATFORM/" 2>/dev/null || true
    done
fi
echo "staged $LIB and RayCoreApi.h into $STAGE"
