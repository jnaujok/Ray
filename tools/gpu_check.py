#!/usr/bin/env python3
"""Render scenes on the CPU and on the GPU and check they match (2026-alpha-0.38.2).

    gpu_check.py [--cpu build/raythrower] [--gpu build-cuda/raythrower] [--only name,...]
                 [--tolerances tests/reference/gpu_tolerances.json] [--keep DIR]

The GPU backend (raythrower --device cuda, a build with -DRAY_CUDA=ON) draws the
CPU's own sample numbers but computes in float, so its images match the CPU's
closely, not byte for byte. Each case renders one scene both ways and compares
the two images: the mean absolute difference (0 to 255 a channel), the PSNR, the
share of pixels where a channel differs by more than 16, and the ratio of their
mean brightness. Each must be within the case's tolerances, kept beside the
reference renders in tests/reference/gpu_tolerances.json. It also reports both
times.

Run it from the repository root on a machine with an NVIDIA GPU (pico-dev) before
each GPU release. It needs only Python's standard library.
"""
import argparse
import json
import math
import os
import subprocess
import sys
import tempfile
import time


def read_ppm(path):
    """A binary PPM (P6, 8 bits) as (width, height, bytes)."""
    with open(path, "rb") as f:
        data = f.read()
    fields = []
    at = 0
    while len(fields) < 4:
        while data[at:at + 1].isspace():
            at += 1
        if data[at:at + 1] == b"#":
            while data[at:at + 1] not in (b"\n", b""):
                at += 1
            continue
        start = at
        while not data[at:at + 1].isspace():
            at += 1
        fields.append(data[start:at])
    if fields[0] != b"P6" or int(fields[3]) != 255:
        sys.exit("%s: not an 8-bit binary PPM" % path)
    width, height = int(fields[1]), int(fields[2])
    pixels = data[at + 1:at + 1 + width * height * 3]
    return width, height, pixels


def render(raythrower, scene, args, device, out_dir, name):
    ppm = os.path.join(out_dir, "%s_%s.ppm" % (name, device))
    # From the scene's folder, as its model files are named from there.
    cmd = [os.path.abspath(raythrower), os.path.basename(scene)] + args + ["--device", device, "-q", "-o",
                                                                         os.path.abspath(os.path.join(out_dir, name + ".raw")),
                                                                         "--ppm", os.path.abspath(ppm)]
    start = time.monotonic()
    proc = subprocess.run(cmd, capture_output=True, text=True, cwd=os.path.dirname(os.path.abspath(scene)))
    seconds = time.monotonic() - start
    if proc.returncode != 0:
        sys.exit("failed: %s\n%s%s" % (" ".join(cmd), proc.stdout[-2000:], proc.stderr[-2000:]))
    return read_ppm(ppm), seconds


def compare(cpu, gpu):
    (width, height, a), (width2, height2, b) = cpu, gpu
    if (width, height) != (width2, height2):
        sys.exit("the images differ in size")
    total = 0
    squares = 0
    outliers = 0
    sum_a = 0
    sum_b = 0
    for at in range(0, len(a), 3):
        worst = 0
        for c in range(3):
            d = abs(a[at + c] - b[at + c])
            total += d
            squares += d * d
            worst = max(worst, d)
            sum_a += a[at + c]
            sum_b += b[at + c]
        if worst > 16:
            outliers += 1
    values = len(a)
    mse = squares / values
    return {
        "mean_abs": total / values,
        "psnr": 99.0 if mse == 0 else 10 * math.log10(255 * 255 / mse),
        "outliers": outliers / (width * height),
        "brightness": (sum_b / sum_a) if sum_a else 1.0,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--cpu", default="build/raythrower", help="the CPU build's raythrower")
    parser.add_argument("--gpu", default="build-cuda/raythrower", help="the GPU build's raythrower")
    parser.add_argument("--tolerances", default="tests/reference/gpu_tolerances.json")
    parser.add_argument("--only", default="", help="comma-separated case names")
    parser.add_argument("--keep", default="", help="keep the images in this directory")
    parser.add_argument("--skip-without-gpu", action="store_true",
                        help="exit 77 (ctest's skip) if raythrower can't trace on a GPU here")
    options = parser.parse_args()

    if options.skip_without_gpu:
        check = subprocess.run([options.gpu, "scenes/cornell_path.ray", "--device", "cuda", "--size", "8x8", "-q", "-o", os.devnull],
                               capture_output=True, text=True)
        if check.returncode != 0 and "Can't trace on the GPU" in check.stderr:
            print("no GPU here: " + check.stderr.strip())
            return 77
    with open(options.tolerances) as f:
        cases = json.load(f)["cases"]
    only = set(filter(None, options.only.split(",")))
    failed = 0
    out_dir = options.keep or tempfile.mkdtemp(prefix="gpu_check_")
    os.makedirs(out_dir, exist_ok=True)
    print("%-16s %9s %9s %8s %8s %9s %10s  %s" % ("case", "cpu s", "gpu s", "mean", "psnr", "outliers", "brightness", "result"))
    for case in cases:
        name = case["name"]
        if only and name not in only:
            continue
        cpu, cpu_s = render(options.cpu, case["scene"], case.get("args", []), "cpu", out_dir, name)
        gpu, gpu_s = render(options.gpu, case["scene"], case.get("args", []), case.get("device", "cuda"), out_dir, name)
        m = compare(cpu, gpu)
        limits = case["tolerance"]
        problems = []
        if m["mean_abs"] > limits["mean_abs"]:
            problems.append("mean")
        if m["psnr"] < limits["psnr"]:
            problems.append("psnr")
        if m["outliers"] > limits["outliers"]:
            problems.append("outliers")
        if abs(m["brightness"] - 1.0) > limits["brightness"]:
            problems.append("brightness")
        print("%-16s %9.2f %9.2f %8.3f %8.2f %8.3f%% %10.4f  %s" % (
            name, cpu_s, gpu_s, m["mean_abs"], m["psnr"], 100 * m["outliers"], m["brightness"],
            "ok" if not problems else "FAILED (" + ", ".join(problems) + ")"))
        failed += 1 if problems else 0
    if not options.keep:
        for f in os.listdir(out_dir):
            os.remove(os.path.join(out_dir, f))
        os.rmdir(out_dir)
    return 1 if failed else 0


if __name__ == "__main__":
    sys.exit(main())
