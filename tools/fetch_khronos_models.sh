#!/bin/sh
# Downloads the characters scenes/khronos_poses.ray reads into models/khronos/
# (not in git), from Khronos' glTF sample models,
# https://github.com/KhronosGroup/glTF-Sample-Assets:
#
#   Fox
#     Model by PixelMannen (CC0); rigged and animated by @tomkranis (CC BY 4.0);
#     made into glTF by @AsoboStudio and @scurest (CC BY 4.0)
#   Cesium Man
#     Cesium (CC BY 4.0; the Cesium logo on it is a trademark)
#
# Run from the repository root: sh tools/fetch_khronos_models.sh
set -eu

dest=models/khronos
mkdir -p "$dest"
cd "$dest"

for name in Fox CesiumMan; do
    if [ ! -s "$name.glb" ]; then
        echo "fetching $name.glb"
        curl -fL --retry 5 --retry-delay 5 -o "$name.glb.part" \
            "https://raw.githubusercontent.com/KhronosGroup/glTF-Sample-Assets/main/Models/$name/glTF-Binary/$name.glb"
        mv "$name.glb.part" "$name.glb"
    fi
done
