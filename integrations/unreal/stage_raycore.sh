#!/bin/sh
# Builds RayCore (the core as a shared library) and stages it into the Unreal
# plugin, where RayRenderer.Build.cs looks for it:
#
#     integrations/unreal/stage_raycore.sh [build dir]
#
# RayRenderer/Source/ThirdParty/RayCore/include/RayCoreApi.h and
# lib/<Linux|Mac>/libRayCore.{so,dylib}. Nothing staged is committed (see
# .gitignore). On Windows, build the RayCore target with CMake and copy
# RayCore.dll and RayCore.lib into lib/Win64 the same way.
set -eu
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
BUILD=${1:-$ROOT/build-raycore}
case "$(uname -s)" in
    Darwin) PLATFORM=Mac;   LIB=libRayCore.dylib ;;
    *)      PLATFORM=Linux; LIB=libRayCore.so ;;
esac
cmake -S "$ROOT" -B "$BUILD" -DCMAKE_BUILD_TYPE=Release -DRAY_BUILD_TESTS=OFF -DRAY_BUILD_LIBRARY=ON >/dev/null
cmake --build "$BUILD" --target RayCore --parallel
STAGE=$HERE/RayRenderer/Source/ThirdParty/RayCore
mkdir -p "$STAGE/include" "$STAGE/lib/$PLATFORM"
cp "$ROOT/core/include/RayCoreApi.h" "$STAGE/include/"
cp "$BUILD/$LIB" "$STAGE/lib/$PLATFORM/"
echo "staged $LIB and RayCoreApi.h into $STAGE"
