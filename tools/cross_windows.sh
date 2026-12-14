#!/bin/sh
# Cross-compiles Ray for Windows (x86-64) on Linux with MinGW-w64
# (cmake/mingw-w64.cmake), with Open Image Denoise, into build-windows/, to
# catch Windows errors before GitHub's MSVC job does. With wine, it then
# renders scenes/scan_test.ray with the Windows raythrower and checks the
# image is byte for byte the Linux build's (build/raythrower, if built).
#
#     tools/cross_windows.sh
#
# Needs mingw-w64 (x86_64-w64-mingw32-g++-posix); wine is optional.
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$ROOT/build-windows"
cmake -S "$ROOT" -B "$ROOT/build-windows" -DCMAKE_TOOLCHAIN_FILE="$ROOT/cmake/mingw-w64.cmake" \
      -DCMAKE_BUILD_TYPE=Release -DRAY_OIDN=ON > "$ROOT/build-windows/cross.log" 2>&1 || { tail -30 "$ROOT/build-windows/cross.log"; exit 1; }
cmake --build "$ROOT/build-windows" --parallel "$(nproc)" >> "$ROOT/build-windows/cross.log" 2>&1 \
    || { grep -E "error" "$ROOT/build-windows/cross.log" | head -40; exit 1; }
echo "Windows (x86-64, MinGW) cross-build passed: $ROOT/build-windows"
if command -v wine >/dev/null 2>&1 && [ -x "$ROOT/build/raythrower" ]; then
    OUT=$(mktemp -d)
    trap 'rm -rf "$OUT"' EXIT
    GCC_DLLS=$(dirname "$(x86_64-w64-mingw32-g++-posix -print-libgcc-file-name)")
    cd "$ROOT/scenes"
    WINEPATH="$GCC_DLLS;/usr/x86_64-w64-mingw32/lib" WINEDEBUG=-all \
        wine "$ROOT/build-windows/raythrower.exe" scan_test.ray -q --size 160x120 -o "$OUT/windows.raw"
    "$ROOT/build/raythrower" scan_test.ray -q --size 160x120 -o "$OUT/linux.raw"
    if cmp -s "$OUT/windows.raw" "$OUT/linux.raw"; then
        echo "Windows raythrower (under wine) renders scan_test byte for byte as Linux's"
    else
        echo "Windows raythrower's scan_test differs from Linux's"; exit 1
    fi
fi
