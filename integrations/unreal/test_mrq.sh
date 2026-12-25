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
# noise, and the AOV passes must be there. Then it renders a level
# (tests/make_mrq_level_test.py: a box, a sphere, a cone and a floor, a cine
# camera dollying in, the sphere sliding) through Ray and Unreal's own
# deferred pass together, and checks that Ray sees what Unreal does: the sky
# over each column of the image ends within a few pixels of where Unreal's
# does, the picture is as bright at the same exposure, and the red, blue and
# gold materials come over; then that the glowing cube lights the floor as a
# lamp and that light bounced between surfaces reaches the box's shaded side
# (Emissive Light Samples, Indirect Bounces); and the level path traced on the
# CPU, the GPU and both (0.38.5.4: with RAY_CUDA=ON in the environment,
# RAY_CUDA_HOST_COMPILER=g++-12 on pico-dev, RayCore is staged with the GPU
# backend and the GPU's frames are checked; without it they fall back to the
# CPU); and the level on a render farm of one engine, started here (1.7.2),
# whose frames must be the CPU's byte for byte, and with no engine left, where
# the CPU renders them. Needs Python 3 with Pillow, and a GPU for Unreal's pass.
set -eu
ENGINE=${1:-$HOME/UnrealEngine}
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../.." && pwd)
HOST=$HERE/HostProject
OUT=$HOST/Saved/RayTest
SCENE=$ROOT/scenes/scan_test.ray

"$HERE/stage_raycore.sh" "$ROOT/build-raycore"
cmake --build "$ROOT/build-raycore" --target raythrower rayengine --parallel | tail -1

mkdir -p "$HOST/Plugins" "$HOST/Saved"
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
    -Module=RayRenderer -NoUBA | tail -5
# A module-only build doesn't always copy a changed RayCore beside the
# plugin's binaries; copy it.
mkdir -p "$HERE/RayRenderer/Binaries/Linux"
cp -P "$HERE"/RayRenderer/Source/ThirdParty/RayCore/lib/Linux/* "$HERE/RayRenderer/Binaries/Linux/"
# Nor does a first module-only build (a fresh checkout) write the plugin's
# module list, without which the editor can't find the module: write it with
# the engine's build id.
MODULES=$HERE/RayRenderer/Binaries/Linux/UnrealEditor.modules
if [ ! -f "$MODULES" ]; then
    BUILD_ID=$(sed -n 's/.*"BuildId": *"\([^"]*\)".*/\1/p' "$ENGINE/Engine/Binaries/Linux/UnrealEditor.modules")
    printf '{\n\t"BuildId": "%s",\n\t"Modules":\n\t{\n\t\t"RayRenderer": "libUnrealEditor-RayRenderer.so"\n\t}\n}\n' "$BUILD_ID" > "$MODULES"
fi

rm -rf "$OUT"
# Each step makes all its own assets; clear the last step's first. Unreal 5.8
# won't delete a saved level from Python (5.5 did), so the scripts' own
# delete_asset calls can't be relied on.
fresh_assets() { rm -rf "$HOST/Content/RayTest"; }
fresh_assets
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

LEVEL=$HOST/Saved/RayLevelTest
rm -rf "$LEVEL"
fresh_assets
RAY_TEST_OUTPUT=$LEVEL RAY_TEST_WIDTH=320 RAY_TEST_HEIGHT=240 RAY_TEST_FRAMES=3 RAY_TEST_SAMPLES=4 RAY_TEST_UNREAL=1 \
RAY_TEST_DENOISE=1 RAY_TEST_EXR=1 \
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
    -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_level_test.log" 2>&1
"$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
    -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
    -nosplash -windowed -resx=320 -resy=240 -stdout > "$HOST/Saved/render_mrq_level_test.log" 2>&1
python3 - "$LEVEL" "$HOST/Saved/Logs/RayHost.log" <<'CHECK'
import glob, os, struct, sys
from PIL import Image
out = sys.argv[1]
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
def frame(prefix, n):
    found = sorted(glob.glob(f"{out}/{prefix}.*{n:04d}.png"))
    return Image.open(found[0]).convert("RGB") if found else None
def sky(image):
    """How far down each column the sky (black in Unreal's level, no surface in Ray's albedo) reaches."""
    w, h = image.size
    px = image.load()
    heights = []
    for x in range(w):
        y = 0
        while y < h and max(px[x, y]) <= 4:
            y += 1
        heights.append(y)
    return heights
unreal = [frame("FinalImage", n) for n in range(3)]
ray = [frame("Ray", n) for n in range(3)]
albedo = [frame("Ray_Albedo", n) for n in range(3)]
check(all(unreal) and all(ray) and all(albedo), "Unreal's and Ray's passes wrote three frames each")
if all(unreal) and all(albedo):
    off = [abs(a - b) for a, b in zip(sky(unreal[0]), sky(albedo[0]))]
    mean = sum(off) / len(off)
    within = sum(1 for d in off if d <= 4) / len(off)
    check(mean < 1.5 and within > 0.98, f"Ray sees the level as Unreal does (the sky's edge {mean:.2f} pixels off on average, "
          f"{within * 100:.1f}% of columns within 4)")
if all(unreal) and all(ray):
    # Lights, sky, exposure and materials: the picture as bright as
    # Unreal's, and each object its own color.
    from PIL import ImageStat
    mean_u = sum(ImageStat.Stat(unreal[0]).mean) / 3
    mean_r = sum(ImageStat.Stat(ray[0]).mean) / 3
    check(abs(mean_r - mean_u) < 0.12 * mean_u, f"Ray's picture is as bright as Unreal's at the same exposure ({mean_r:.1f} and {mean_u:.1f} of 255)")
    def region(image, box):
        return [round(v) for v in ImageStat.Stat(image.crop(box)).mean]
    red, cone, gold = region(ray[0], (150, 70, 185, 90)), region(ray[0], (40, 100, 60, 130)), region(ray[0], (235, 95, 260, 120))
    check(red[0] > 2 * red[1] and red[0] > 2 * red[2], f"the box's top is red plastic {red}")
    check(cone[2] > cone[0] and cone[2] > cone[1], f"the cone is blue {cone}")
    check(gold[0] > gold[1] > gold[2], f"the sphere is gold {gold}")
if all(unreal) and all(ray):
    # Open Image Denoise: 4 rays a pixel come out as smooth as Unreal's
    # floor (neighbouring pixels' differences, on the floor in front).
    def rough(image):
        px = image.load()
        total = 0
        for y in range(190, 235):
            for x in range(20, 300):
                total += sum(abs(a - b) for a, b in zip(px[x, y], px[x + 1, y]))
        return total / (45 * 280 * 3)
    check("with Open Image Denoise" in open(sys.argv[2], errors="replace").read(), "RayCore has Open Image Denoise")
    check(rough(ray[0]) < 1.5 * rough(unreal[0]) + 1.0,
          f"denoised, Ray's floor is as smooth as Unreal's ({rough(ray[0]):.2f} and {rough(unreal[0]):.2f} between neighbours)")
def exr_channels(path):
    """The channels in an OpenEXR file's header, with their pixel types (2: 32-bit float)."""
    with open(path, "rb") as f:
        if f.read(4) != b"\x76\x2f\x31\x01":
            return []
        f.read(4)
        while True:
            name = b""
            while (c := f.read(1)) not in (b"\0", b""):
                name += c
            if not name:
                return []
            kind = b""
            while (c := f.read(1)) not in (b"\0", b""):
                kind += c
            data = f.read(struct.unpack("<i", f.read(4))[0])
            if kind == b"chlist":
                channels, i = [], 0
                while data[i] != 0:
                    j = data.index(b"\0", i)
                    channels.append((data[i:j].decode(), struct.unpack("<i", data[j + 1:j + 5])[0]))
                    i = j + 17
                return channels
exrs = sorted(os.path.join(out, name) for name in os.listdir(out) if name.endswith(".exr"))
channels = dict(exr_channels(exrs[0])) if exrs else {}
check(len(exrs) == 3 and all(f"{layer}.{c}" in channels for layer in ("Ray_Albedo", "Ray_Normal", "Ray_Depth") for c in "RGB")
      and channels.get("Ray_Depth.R") == 2,
      f"MRQ wrote multi-layer EXRs, the AOVs as 32-bit float layers beside the beauty ({len(exrs)} files, {len(channels)} channels)")
if all(ray):
    moved = sum(sum(abs(a - b) for a, b in zip(p, q)) for p, q in zip(ray[0].getdata(), ray[2].getdata())) / (320 * 240 * 3)
    check(moved > 2.0, f"the dolly and the sliding sphere change frame 2 (mean difference {moved:.1f} of 255)")
print("MRQ level test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK

# The glowing cube as a light, and light bounced between surfaces: one frame
# of the level with Emissive Light Samples and Indirect Bounces, against the
# level test's frame 0 (the same view, rays and denoiser).
LIT=$HOST/Saved/RayBounceTest
rm -rf "$LIT"
fresh_assets
RAY_TEST_OUTPUT=$LIT RAY_TEST_WIDTH=320 RAY_TEST_HEIGHT=240 RAY_TEST_FRAMES=1 RAY_TEST_SAMPLES=4 RAY_TEST_UNREAL=0 \
RAY_TEST_DENOISE=1 RAY_TEST_GLOW_LIGHT=8 RAY_TEST_BOUNCES=1 RAY_TEST_BOUNCE_SAMPLES=2 \
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
    -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_bounce_test.log" 2>&1
"$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
    -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
    -nosplash -windowed -resx=320 -resy=240 -stdout > "$HOST/Saved/render_mrq_bounce_test.log" 2>&1
python3 - "$LIT" "$LEVEL" <<'CHECK'
import glob, sys
from PIL import Image, ImageStat
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
def frame(out):
    found = sorted(glob.glob(f"{out}/Ray.*0000.png"))
    return Image.open(found[0]).convert("RGB") if found else None
lit, plain = frame(sys.argv[1]), frame(sys.argv[2])
check(lit is not None and plain is not None, "the level rendered with the glowing cube as a light and bounced light")
if lit and plain:
    def mean(image, box):
        return [round(v) for v in ImageStat.Stat(image.crop(box)).mean]
    floor_lit, floor_plain = mean(lit, (235, 178, 295, 200)), mean(plain, (235, 178, 295, 200))
    check(sum(floor_lit) > sum(floor_plain) + 25, f"the glowing cube lights the floor round it ({floor_plain} to {floor_lit})")
    side_lit, side_plain = mean(lit, (150, 100, 180, 150)), mean(plain, (150, 100, 180, 150))
    check(side_lit[0] > 2 * side_plain[0] and side_lit[0] > 1.5 * side_lit[1],
          f"light bounced off the floor reaches the red box's shaded side ({side_plain} to {side_lit})")
print("MRQ bounce test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK

# A Ray Camera on the cine camera (0.36.6): Leica's Summicron 35 mm on
# Kodachrome 25 in place of Unreal's ideal lens, on a 36 x 24 mm filmback.
LOOK=$HOST/Saved/RayLookTest
rm -rf "$LOOK"
fresh_assets
RAY_TEST_OUTPUT=$LOOK RAY_TEST_WIDTH=240 RAY_TEST_HEIGHT=160 RAY_TEST_FRAMES=1 RAY_TEST_SAMPLES=4 RAY_TEST_UNREAL=0 \
RAY_TEST_LOOK=summicron RAY_TEST_STOPS=2 RAY_TEST_FILMBACK=full \
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
    -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_look_test.log" 2>&1
"$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
    -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
    -nosplash -windowed -resx=240 -resy=160 -stdout > "$HOST/Saved/render_mrq_look_test.log" 2>&1
python3 - "$LOOK" "$HOST/Saved/RayRenderer" <<'CHECK'
import glob, os, sys
from PIL import Image, ImageStat
out = sys.argv[1]
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
found = sorted(glob.glob(f"{out}/Ray.*0000.png"))
check(len(found) == 1, "the Ray pass rendered through the Ray Camera")
if found:
    image = Image.open(found[0]).convert("RGB")
    def mean(box):
        return sum(ImageStat.Stat(image.crop(box)).mean) / 3
    middle, corner = mean((100, 60, 140, 100)), mean((0, 140, 20, 160))
    check(middle > 30 and corner < middle * 0.6,
          f"the real lens frames it, its corners falling off (middle {middle:.0f}, corner {corner:.0f} of 255)")
print("MRQ Ray Camera test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK

# The print's layers on the Ray Camera (0.38.4.22.1): Technicolor with its
# cyan dye deepened and its silver key left out reaches Ray's scene, and the
# lab's processes (0.38.4.22.2), half bleach-bypassed and printed warmer.
PRINT=$HOST/Saved/RayPrintTest
rm -rf "$PRINT" "$HOST/Saved/RayRenderer"
fresh_assets
RAY_TEST_OUTPUT=$PRINT RAY_TEST_WIDTH=160 RAY_TEST_HEIGHT=120 RAY_TEST_FRAMES=1 RAY_TEST_SAMPLES=4 RAY_TEST_UNREAL=0 \
RAY_TEST_LOOK=technicolor RAY_TEST_STOPS=6 \
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
    -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_print_test.log" 2>&1
"$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
    -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
    -nosplash -windowed -resx=160 -resy=120 -stdout > "$HOST/Saved/render_mrq_print_test.log" 2>&1
python3 - "$PRINT" "$HOST/Saved/Logs/RayHost.log" <<'CHECK'
import glob, json, re, sys
out, log = sys.argv[1], sys.argv[2]
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
check(len(glob.glob(f"{out}/Ray.*0000.png")) == 1, "the Ray pass rendered Technicolor through the Ray Camera")
# The Ray Camera logs the film it was given when its print is remixed.
found = re.findall(r"Ray Camera film: (\{.*\})", open(log, errors="replace").read())
model = json.loads(found[-1]) if found else {}
check(model.get("stock") == "technicolor" and model.get("cyan") == 1.5 and model.get("key") == 0 and "magenta" not in model,
      f"the print's layers reached Ray's film ({model})")
check(model.get("bleachBypass") == 0.5 and model.get("printerBlue") == 28 and "printerRed" not in model and "cross" not in model,
      "the lab's processes reached Ray's film (0.38.4.22.2)")
print("MRQ print layers test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK

# The GPU (0.38.5.4): one frame of the level, path traced and (0.39.1) with Ray's
# own integrator, and (0.39.2) with it gathering bounced light, on the CPU's
# threads, the GPU and both, at 320x240 and 16 rays a pixel. Where RayCore has the GPU
# (staged with RAY_CUDA=ON, on a machine with an NVIDIA GPU) the GPU's frames
# must be the CPU's but for their noise, and the times go in a table;
# elsewhere the frames fall back to the CPU, saying why in the log.
for KIND in path whitted bounce; do
for DEVICE in cpu gpu hybrid; do
    GPUOUT=$HOST/Saved/RayGpuTest-$KIND-$DEVICE
    rm -rf "$GPUOUT"
    fresh_assets
    RAY_TEST_OUTPUT=$GPUOUT RAY_TEST_WIDTH=320 RAY_TEST_HEIGHT=240 RAY_TEST_FRAMES=1 RAY_TEST_SAMPLES=16 RAY_TEST_UNREAL=0 \
    RAY_TEST_PATH=$([ "$KIND" = path ] && echo 1 || echo 0) RAY_TEST_DEVICE=$DEVICE \
    RAY_TEST_BOUNCES=$([ "$KIND" = bounce ] && echo 1 || echo 0) RAY_TEST_BOUNCE_SAMPLES=2 \
        "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
        -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_gpu_test.log" 2>&1
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
        -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
        -nosplash -windowed -resx=320 -resy=240 -stdout > "$HOST/Saved/render_mrq_gpu_test.log" 2>&1
    cp "$HOST/Saved/Logs/RayHost.log" "$GPUOUT/RayHost.log"
done
python3 - "$HOST/Saved/RayGpuTest-$KIND" "$KIND" <<'CHECK'
import glob, re, sys
from PIL import Image, ImageStat
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
frames, runs = {}, {}
for device in ("cpu", "gpu", "hybrid"):
    out = f"{sys.argv[1]}-{device}"
    found = sorted(glob.glob(f"{out}/Ray.*0000.png"))
    frames[device] = Image.open(found[0]).convert("RGB") if found else None
    log = open(f"{out}/RayHost.log", errors="replace").read()
    ran = re.search(r"Ray rendered frame 0 \(\d+x\d+\) on (\w+): ([\d.]+) s", log)
    runs[device] = (ran.group(1), float(ran.group(2))) if ran else (None, None)
    gpu_here = "with an NVIDIA GPU to trace on" in log
kind = {"path": "path traced", "whitted": "with Ray's own integrator"}.get(sys.argv[2], "with Ray's own integrator and bounce light")
check(all(frames.values()), f"the level rendered {kind} on the CPU, the GPU and both")
check(runs["cpu"][0] == "cpu", f"the CPU traced the CPU's frame ({runs['cpu']})")
if all(frames.values()):
    cpu = sum(ImageStat.Stat(frames["cpu"]).mean)
    for device, name in (("gpu", "cuda"), ("hybrid", "hybrid")):
        if gpu_here:
            check(runs[device][0] == name, f"asked for {device}, {runs[device][0]} traced it")
            other = sum(ImageStat.Stat(frames[device]).mean)
            check(abs(other - cpu) < 0.05 * cpu, f"its frame is as bright as the CPU's ({other:.1f} and {cpu:.1f})")
        else:
            check(runs[device][0] == "cpu", f"without a GPU, the CPU traced the frame asked of {device}")
print(f"| Device, {kind} | Frame time |")
print("|---|---:|")
for device in ("cpu", "gpu", "hybrid"):
    print(f"| {device} ({runs[device][0]}) | {runs[device][1]} s |")
print(f"MRQ GPU test, {kind}, " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK
done

# The render farm (1.7.2): three frames of the level on the CPU, on a standing
# engine found on the network by its farm's name, and with that engine gone.
FARM=mrq-test-$$
ENGINE_LOG=$HOST/Saved/rayengine.log
"$ROOT/build-raycore/rayengine" --serve 0 --farm "$FARM" --scratch "$HOST/Saved/RayEngine" > "$ENGINE_LOG" 2>&1 &
ENGINE_PID=$!
trap 'kill "$ENGINE_PID" 2>/dev/null || true' EXIT
for RUN in cpu farm gone; do
    FARMOUT=$HOST/Saved/RayFarmTest-$RUN
    rm -rf "$FARMOUT"
    fresh_assets
    if [ "$RUN" = gone ]; then
        kill "$ENGINE_PID"
        wait "$ENGINE_PID" || true
    fi
    RAY_TEST_OUTPUT=$FARMOUT RAY_TEST_WIDTH=320 RAY_TEST_HEIGHT=240 RAY_TEST_FRAMES=3 RAY_TEST_SAMPLES=4 RAY_TEST_UNREAL=0 \
    RAY_TEST_DEVICE=$([ "$RUN" = cpu ] && echo cpu || echo farm) RAY_TEST_FARM=$FARM \
        "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" -run=pythonscript \
        -script="$HERE/tests/make_mrq_level_test.py" -unattended -nosplash -nullrhi -stdout > "$HOST/Saved/make_mrq_farm_test.log" 2>&1
    "$ENGINE/Engine/Binaries/Linux/UnrealEditor-Cmd" "$HOST/RayHost.uproject" /Game/RayTest/LevelMap -game \
        -LevelSequence=/Game/RayTest/LevelSeq -MoviePipelineConfig=/Game/RayTest/LevelConfig -RenderOffscreen -Unattended \
        -nosplash -windowed -resx=320 -resy=240 -stdout > "$HOST/Saved/render_mrq_farm_test.log" 2>&1
    cp "$HOST/Saved/Logs/RayHost.log" "$FARMOUT/RayHost.log"
done
python3 - "$HOST/Saved/RayFarmTest" "$HOST/Saved/RayEngine" <<'CHECK'
import glob, os, re, sys
from PIL import Image, ImageChops
failures = 0
def check(ok, what):
    global failures
    print(("ok: " if ok else "FAILED: ") + what)
    failures += 0 if ok else 1
frames, logs = {}, {}
for run in ("cpu", "farm", "gone"):
    out = f"{sys.argv[1]}-{run}"
    frames[run] = [Image.open(name).convert("RGB") for name in sorted(glob.glob(f"{out}/Ray.*.png"))]
    logs[run] = open(f"{out}/RayHost.log", errors="replace").read()
    ran = re.findall(r"Ray rendered frame \d+ \(\d+x\d+\) on (\w+)", logs[run])
    want = "farm" if run == "farm" else "cpu"
    check(len(frames[run]) == 3 and ran == [want] * 3, f"{run}: three frames, traced on {ran}")
for run in ("farm", "gone"):
    check(len(frames[run]) == 3 and all(ImageChops.difference(a, b).getbbox() is None for a, b in zip(frames["cpu"], frames[run])),
          f"{run}: its frames are the CPU's, byte for byte")
check(len(re.findall(r"had \d+ threads on 1 machine", logs["farm"])) == 3, "the log says what the farm gave each frame")
check("No engine joined" in logs["gone"], "and, with no engine, why the CPU traced them")
check(not [name for _, folders, files in os.walk(sys.argv[2]) for name in folders + files], "the engine left no files")
print("MRQ farm test " + ("FAILED" if failures else "passed"))
sys.exit(1 if failures else 0)
CHECK
