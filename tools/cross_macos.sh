#!/bin/sh
# Cross-compiles Ray for macOS on Linux, for both Apple silicon (arm64) and
# Intel (x86_64), to catch macOS errors during development without GitHub's
# macOS runners (which only a manual release uses). Each builds everything
# (the programs, RayCore, the tests) with Open Image Denoise, in an osxcross
# Docker image (Apple clang, libc++, the macOS 15.1 SDK), into
# build-macos-arm64/ and build-macos-x86_64/. Nothing is signed or run.
#
#     tools/cross_macos.sh [arm64|x86_64]...      (default: both)
#
# The image defaults to the osxcross image on Jeffrey's registry
# (RAY_OSXCROSS_IMAGE overrides it).
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
IMAGE=${RAY_OSXCROSS_IMAGE:-registry.naujok.com/games/epsilon/osxcross:sdk15.1}
ARCHES=${*:-arm64 x86_64}
for ARCH in $ARCHES; do
    case "$ARCH" in
        arm64|x86_64) ;;
        *) echo "unknown architecture $ARCH (arm64 or x86_64)"; exit 2 ;;
    esac
    DIR=build-macos-$ARCH
    mkdir -p "$ROOT/$DIR"
    docker run --rm -u "$(id -u):$(id -g)" -e HOME=/tmp -e ARCH="$ARCH" -e DIR="$DIR" -v "$ROOT:/src" -w /src "$IMAGE" sh -c '
        "$ARCH-apple-darwin24.1-cmake-clang-libc++" -S . -B "$DIR" -DCMAKE_BUILD_TYPE=Release -DRAY_OIDN=ON \
            -DRAY_USE_CCACHE=OFF > "$DIR/configure.log" 2>&1 || { tail -30 "$DIR/configure.log"; exit 1; }
        cmake --build "$DIR" --parallel "$(nproc)" > "$DIR/build.log" 2>&1 || { grep -E "error" "$DIR/build.log" | head -40; exit 1; }
    '
    echo "macOS ($ARCH) cross-build passed: $ROOT/$DIR"
done
