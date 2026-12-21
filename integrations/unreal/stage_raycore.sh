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
# same way, or run stage_raycore.ps1 (1.0.0-rc4), which does.
#
# RAY_STAGE_DIR in the environment stages somewhere else than the plugin's
# Source/ThirdParty/RayCore (the release workflow's bundle does).
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BUILD=${1:-$ROOT/build-raycore}
case "$(uname -s)" in
    Darwin) PLATFORM=Mac;   LIB=libRayCore.dylib ;;
    *)      PLATFORM=Linux; LIB=libRayCore.so ;;
esac
# RAY_CUDA=ON in the environment builds it with the GPU backend (2026-alpha-
# 0.38.5.4; the CUDA toolkit is needed, and RAY_CUDA_HOST_COMPILER where nvcc
# wants an older compiler, g++-12 on pico-dev). The GPU code goes inside
# libRayCore as PTX; only NVIDIA's driver is needed where it runs. From
# 1.0.0-rc3 the CUDA runtime is linked in (RAY_CUDA_STATIC_RUNTIME, on unless
# the environment sets it OFF), so no libcudart goes beside it.
CUDA_FLAGS=""
if [ "${RAY_CUDA:-OFF}" = "ON" ]; then
    CUDA_FLAGS="-DRAY_CUDA=ON -DRAY_CUDA_STATIC_RUNTIME=${RAY_CUDA_STATIC_RUNTIME:-ON}"
    if [ -n "${RAY_CUDA_HOST_COMPILER:-}" ]; then
        CUDA_FLAGS="$CUDA_FLAGS -DRAY_CUDA_HOST_COMPILER=$RAY_CUDA_HOST_COMPILER"
    fi
else
    CUDA_FLAGS="-DRAY_CUDA=OFF"
fi
# shellcheck disable=SC2086
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_TESTS=OFF -DRAY_BUILD_LIBRARY=ON -DRAY_OIDN="${RAY_OIDN:-ON}" $CUDA_FLAGS >/dev/null
cmake --build "$BUILD" --target RayCore --parallel
STAGE=${RAY_STAGE_DIR:-$HERE/RayRenderer/Source/ThirdParty/RayCore}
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
if [ "${RAY_CUDA:-OFF}" = "ON" ] && [ "$PLATFORM" = Linux ]; then
    # The CUDA runtime RayCore links, beside it (only when it isn't linked in).
    CUDART=$(ldd "$BUILD/$LIB" | awk '/libcudart/ { print $3 }')
    if [ -n "$CUDART" ]; then
        cp -L "$CUDART" "$STAGE/lib/$PLATFORM/"
    fi
fi
# The licenses of what is staged (1.0.0-rc4, for Fab's third-party rule): Ray's
# own, and Open Image Denoise's and TBB's when they are there.
mkdir -p "$STAGE/licenses"
cp "$ROOT/LICENSE" "$STAGE/licenses/Ray_LICENSE.txt"
cp "$ROOT/NOTICE" "$STAGE/licenses/Ray_NOTICE.txt"
DOC="$BUILD/_deps/oidn-src/doc"
if [ -d "$DOC" ] && [ "${RAY_OIDN:-ON}" = "ON" ]; then
    cp "$DOC/LICENSE.txt" "$STAGE/licenses/OpenImageDenoise_LICENSE.txt"
    cp "$DOC/third-party-programs.txt" "$STAGE/licenses/OpenImageDenoise_third_party_programs.txt"
    cp "$DOC/third-party-programs-oneTBB.txt" "$STAGE/licenses/oneTBB_third_party_programs.txt"
fi
echo "staged $LIB and RayCoreApi.h into $STAGE"
