#!/usr/bin/env python3
"""Time the GPU backend over a fixed set of scenes, one build against another (1.1.0).

    gpu_bench.py build-cuda/raythrower [other/raythrower ...] [--runs 3] [--only name,...]
                 [--args "--film ..."]

Each case is rendered with every program in turn, --runs times over (so whatever else the
machine is doing falls on all of them alike), with RAY_GPU_TIMES set: the backend then says how
long its launches ran on the GPU, by the GPU's own clock, how long its tiles took, and how long
the host spent on a lens's rays. The table gives each program's best of each, and the MD5 of its
image, with a * where it differs from the first program's.

GPU seconds are the figure to compare: they hardly move with the CPU's load, where the tiles'
time does. They do move with the GPU's: nothing else should be using it, and the laptop's power
profile matters (cat /sys/firmware/acpi/platform_profile). The first render of a
scene with new GPU code compiles it, for seconds or minutes; that is not in either figure, and
is reported on a line of its own.

Run it from the repository root. It needs only Python's standard library.
"""
import argparse
import hashlib
import os
import re
import subprocess
import sys
import tempfile

ADAPTIVE = ["--aa", "adaptive:min=16,max=100,threshold=0.004,confidence=0.95,channels=rgb"]
PATH = ["--integrator", "path"]
CASES = [
    ("cornell_adaptive", "scenes/cornell_path.ray", ["--size", "512x512"] + ADAPTIVE),
    ("chess", "scenes/chess_dof_test.ray", PATH + ["--size", "640x480"]),
    ("gltf", "scenes/gpu_gltf_test.ray", ["--size", "640x480"]),
    ("benchy", "scenes/benchy_test.ray", PATH + ["--size", "640x480"]),
    ("tranquility", "scenes/tranquility_test.ray", PATH + ["--size", "640x480"]),
    ("torus", "scenes/gpu_torus_test.ray", ["--size", "640x480"]),
    ("csg", "scenes/gpu_csg_test.ray", ["--size", "640x480"]),
    ("shapes", "scenes/gpu_shapes_test.ray", ["--size", "640x480"]),
    ("beams", "scenes/gpu_beams_test.ray", ["--size", "320x240"]),
    ("glow", "scenes/glow_test.ray", ["--size", "320x240"]),
    ("lens", "scenes/lens_test.ray", ["--size", "640x480"]),
    ("spectral_lens", "scenes/spectral_lens_test.ray", PATH),
    ("cutouts", "scenes/cutout_path.ray", PATH + ["--size", "640x480"]),
    ("torture", "scenes/torture_test.ray", ["--size", "160x120"]),
]
TIMES = re.compile(r"GPU times: (\d+) tiles, ([\d.]+) s \((\d+) launches, ([\d.]+) s on the GPU; the host's lens rays, ([\d.]+) s\)")


def run(program, scene, args, folder):
    ppm = os.path.join(folder, "image.ppm")
    command = [os.path.abspath(program), os.path.basename(scene)] + args + [
        "--device", "cuda", "-q", "-o", os.path.join(folder, "image.raw"), "--ppm", ppm]
    done = subprocess.run(command, capture_output=True, text=True, cwd=os.path.dirname(os.path.abspath(scene)),
                          env=dict(os.environ, RAY_GPU_TIMES="1"))
    found = TIMES.findall(done.stderr)
    if done.returncode != 0 or not found or "failed a tile" in done.stderr:
        sys.exit("failed: %s\n%s%s" % (" ".join(command), done.stdout[-2000:], done.stderr[-2000:]))
    made = sum(float(x) for x in re.findall(r"GPU program made in ([\d.]+) s", done.stderr))
    if made > 5.0:
        print("  (%s, %s: GPU program made in %.0f s)" % (os.path.basename(program), os.path.basename(scene), made), flush=True)
    with open(ppm, "rb") as f:
        digest = hashlib.md5(f.read()).hexdigest()
    return (sum(float(x[3]) for x in found), sum(float(x[1]) for x in found), sum(float(x[4]) for x in found),
            sum(int(x[2]) for x in found), digest)


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("programs", nargs="+")
    parser.add_argument("--runs", type=int, default=3)
    parser.add_argument("--only", default="")
    parser.add_argument("--args", default="", help="more arguments for every render")
    options = parser.parse_args()
    only = [name for name in options.only.split(",") if name]
    print("%-18s %-8s %9s %9s %9s %9s  %s" % ("case", "program", "GPU s", "tiles s", "lens s", "launches", "image"), flush=True)
    with tempfile.TemporaryDirectory() as folder:
        for name, scene, args in CASES:
            if only and name not in only:
                continue
            results = [[] for _ in options.programs]
            for _ in range(options.runs):
                for at, program in enumerate(options.programs):
                    results[at].append(run(program, scene, args + options.args.split(), folder))
            for at in range(len(options.programs)):
                best = [min(result[value] for result in results[at]) for value in range(4)]
                first = min(result[0] for result in results[0])
                print("%-18s %-8s %9.3f %9.3f %9.3f %9d  %s%s%s" % (
                    name if at == 0 else "", chr(ord("A") + at), best[0], best[1], best[2], best[3], results[at][0][4][:8],
                    "" if results[at][0][4] == results[0][0][4] else " *",
                    "" if at == 0 else "  %.2fx" % (first / best[0] if best[0] else 0.0)), flush=True)


if __name__ == "__main__":
    main()
