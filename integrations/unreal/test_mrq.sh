#!/bin/sh
# Builds the Ray Path Tracer plugin against an Unreal Engine 5 source build and
# renders a short Sequencer shot through the Movie Render Queue with it,
# headless, then checks the frames:
#
#     integrations/unreal/test_mrq.sh [engine dir]      (default ~/UnrealEngine)
#
# It stages RayCore (stage_raycore.sh), makes a host project
# (integrations/unreal/HostProject, not committed) with the plugin linked in,
# builds the plugin's module, makes the test level, sequence and Movie Render
# Queue config with tests/make_mrq_test.py, renders three frames of
# scenes/scan_test.ray at 160x120 (4 rays a pixel, Ray's color model, AOVs)
# and compares: frame 0 must be raythrower's image byte for byte (2x2
# stratified grid), frames 1 and 2 must differ from it only by their own
# noise, and the AOV passes must be there. Needs Python 3 with Pillow.
set -eu
ENGINE=${1:-$HOME/UnrealEngine}
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
HOST=$HERE/HostProject
OUT=$HOST/Saved/RayTest
SCENE=$ROOT/scenes/scan_test.ray

"$HERE/stage_raycore.sh" "$ROOT/build-raycore"
cmake --build "$ROOT/build-raycore" --target raythrower --parallel | tail -1

mkdir -p "$HOST/Plugins"
ln -sfn ../../RayRenderer "$HOST/Plugins/RayRenderer"
cat > "$HOST/RayHost.uproject" <<'PROJECT'
{
	"FileVersion": 3,
	"EngineAssociation": "",
	"Description": "Ray's test host for the Movie Render Queue pass (made by test_mrq.sh)",
	"Plugins": [
		{ "Name": "RayRenderer", "Enabled": true },
		{ "Name": "MovieRenderPipeline", "Enabled": true },
		{ "Name": "PythonScriptPlugin", "Enabled": true }
	]
}
PROJECT

"$ENGINE/Engine/Build/BatchFiles/Linux/Build.sh" UnrealEditor Linux Development -Project="$HOST/RayHost.uproject" \
    -Module=RayRenderer | tail -5

rm -rf "$OUT"
RAY_TEST_SCENE=$SCENE RAY_TEST_OUTPUT=$OUT RAY_TEST_WIDTH=160 RAY_TEST_HEIGHT=120 RAY_TEST_FRAMES=3 RAY_TEST_SAMPLES=4 \
RAY_TEST_AOVS=1 RAY_TEST_COLOR_MODEL=1 \
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
    -script="$HERE/tests/make_mrq_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_test.log" 2>&1

"$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/Map -game \
    -LevelSequence=/Game/RayTest/Seq -MoviePipelineConfig=/Game/RayTest/Config -RenderOffscreen -Unattended \
    -NoTextureStreaming -nosplash -windowed -resx=160 -resy=120 -stdout > "$HOST/Saved/render_mrq_test.log" 2>&1
grep LogRayRenderer "$HOST/Saved/render_mrq_test.log" || true

"$ROOT/build-raycore/raythrower" "$SCENE" -q --size 160x120 --aa stratified:grid=2 -o "$OUT/raythrower.raw" --png "$OUT/raythrower.png"
python3 - "$OUT" <<'CHECK'
import sys
from PIL import Image, ImageChops
out = sys.argv[1]
expected = Image.open(f"{out}/raythrower.png").convert("RGB")
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
frames = [Image.open(f"{out}/Ray.{n:04d}.png").convert("RGB") for n in range(3)]
check(all(f.size == (160, 120) for f in frames), "three 160x120 frames came out of the Movie Render Queue")
check(ImageChops.difference(frames[0], expected).getbbox() is None, "frame 0 is raythrower's image, byte for byte")
for n in (1, 2):
    diff = ImageChops.difference(frames[n], expected)
    mean = sum(sum(px) for px in diff.getdata()) / (160 * 120 * 3)
    check(diff.getbbox() is not None and mean < 3.0, f"frame {n} has noise of its own (mean difference {mean:.2f} of 255)")
for name in ("Ray_Albedo", "Ray_Normal", "Ray_Depth"):
    try:
        check(Image.open(f"{out}/{name}.0000.png").size == (160, 120), f"the {name} pass was written")
    except OSError:
        check(False, f"the {name} pass was written")
print("MRQ test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK
