#!/usr/bin/env python3
"""Sets up pbrt's hair scene for Ray, to compare the two renderers' hair.

Reads a checkout of https://github.com/mmp/pbrt-v4-scenes (its hair/ folder; the
hair is courtesy of Cem Yuksel, www.cemyuksel.com/research/hairmodels, whose terms
ask that a public page with a picture of it link there; the surroundings are Sergej Majboroda's
"Sunflowers" from Poly Haven, CC0) and writes, into a folder outside the
repository, a scene with the same camera, light and hair:

    git clone --depth 1 --filter=blob:none --sparse https://github.com/mmp/pbrt-v4-scenes.git
    git -C pbrt-v4-scenes sparse-checkout set hair images/hair
    tools/make_pbrt_hair.py pbrt-v4-scenes OUTPUT [--scene hair-actual-bsdf] [--size 512] [--grid 8]
    raythrower OUTPUT/hair-actual-bsdf.ray --png OUTPUT/ray.png

pbrt's camera transform mirrors the picture, which a Ray camera can't: flip Ray's
image left to right to lay it beside pbrt's.

None of pbrt's files, nor what this writes, belongs in Ray's repository.
Needs NumPy and OpenEXR (pip install numpy OpenEXR).
"""

import argparse
import json
import math
import re
import shutil
from pathlib import Path

import numpy
import OpenEXR


def read_exr(path):
    return OpenEXR.File(str(path)).channels()["RGB"].pixels.astype(numpy.float64)


def equal_area_square(direction):
    """pbrt's EqualAreaSphereToSquare: unit directions (..., 3) to u, v in 0 to 1."""
    x, y, z = (numpy.abs(direction[..., i]) for i in range(3))
    r = numpy.sqrt(numpy.maximum(0.0, 1.0 - z))
    phi = numpy.arctan2(numpy.minimum(x, y), numpy.maximum(x, y)) * 2.0 / math.pi
    phi = numpy.where(x < y, 1.0 - phi, phi)
    v = phi * r
    u = r - v
    south = direction[..., 2] < 0.0
    u, v = numpy.where(south, 1.0 - v, u), numpy.where(south, 1.0 - u, v)
    u = numpy.copysign(u, direction[..., 0])
    v = numpy.copysign(v, direction[..., 1])
    return (u + 1.0) * 0.5, (v + 1.0) * 0.5


def rotation(axis, degrees):
    c, s = math.cos(math.radians(degrees)), math.sin(math.radians(degrees))
    i, j = [(1, 2), (2, 0), (0, 1)][axis]
    m = numpy.eye(3)
    m[i, i], m[i, j], m[j, i], m[j, j] = c, -s, s, c
    return m


def surroundings(image, from_light, height=1024):
    """The equal-area image as the latitude-longitude one Ray's environment reads:
    straight up at the top, +z in the middle, +x a quarter of the way to the right."""
    size = image.shape[0]
    around = ((numpy.arange(height * 2) + 0.5) / (height * 2) - 0.5) * 2.0 * math.pi
    down = (numpy.arange(height) + 0.5) / height * math.pi
    around, down = numpy.meshgrid(around, down)
    world = numpy.stack([numpy.sin(down) * numpy.sin(around), numpy.cos(down),
                         numpy.sin(down) * numpy.cos(around)], axis=-1)
    u, v = equal_area_square(world @ from_light)     # a row times R is R's inverse times it
    x = numpy.clip((u * size).astype(int), 0, size - 1)
    y = numpy.clip((v * size).astype(int), 0, size - 1)
    return image[y, x]


def write_hdr(path, image):
    most = image.max(axis=-1)
    exponent = numpy.where(most > 1e-32, numpy.floor(numpy.log2(numpy.maximum(most, 1e-32))) + 1, 0)
    scale = numpy.where(most > 1e-32, 256.0 / numpy.exp2(exponent), 0.0)
    rgbe = numpy.zeros(image.shape[:2] + (4,), numpy.uint8)
    rgbe[..., :3] = numpy.clip(image * scale[..., None], 0, 255).astype(numpy.uint8)
    rgbe[..., 3] = numpy.where(most > 1e-32, exponent + 128, 0).astype(numpy.uint8)
    with open(path, "wb") as f:
        f.write(b"#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n" % image.shape[:2])
        f.write(rgbe.tobytes())


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pbrt", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scene", default="hair-actual-bsdf")
    parser.add_argument("--size", type=int, default=512)
    parser.add_argument("--grid", type=int, default=8, help="the stratified sampler's: its square is the rays a pixel")
    parser.add_argument("--bounces", type=int, default=0, help="instead of pbrt's maxdepth")
    args = parser.parse_args()

    text = re.sub(r"(?m)^\s*#.*$", "", (args.pbrt / "hair" / (args.scene + ".pbrt")).read_text())
    number = lambda name, default, where=text: float(
        (re.search(r'"\w+ %s"\s*\[?\s*([-\d.e]+)' % name, where) or [0, default])[1])
    matrix = numpy.array(re.search(r"(?m)^Transform \[([^\]]*)\]", text)[1].split(), float).reshape(4, 4).T
    turns = re.findall(r"Rotate ([-\d.]+) ([01]) ([01]) ([01])", text)
    from_light = numpy.eye(3)
    for degrees, *axis in turns:
        from_light = from_light @ rotation(axis.index("1"), float(degrees))
    exposure = number("iso", 100) / 100.0

    turn = matrix[:3, :3]
    eye = numpy.linalg.solve(turn, -matrix[:3, 3])
    to_world = numpy.linalg.inv(turn)
    forward, up = to_world[:, 2], to_world[:, 1]
    ball = eye + to_world @ numpy.array([0.0, 2.0, 25.0])

    # The hair's own settings only: the scalp's material follows with a color of its own.
    own = re.search(r'Material "hair"((?:\s+"\w+ \w+"\s*(?:\[[^\]]*\]|[-\d.e]+))*)', text)
    if not own:
        parser.error(args.scene + " has no hair material (hair-coated-diffuse is a plastic one)")
    own = own[1]
    hair = {"type": "hair", "roughness": number("beta_m", 0.3, own), "roughnessAround": number("beta_n", 0.3, own),
            "tilt": number("alpha", 2.0, own), "indexOfRefraction": number("eta", 1.55, own)}
    color = re.search(r'"rgb (?:reflectance|color)"\s*\[([^\]]*)\]', own)
    if color:
        hair["color"] = [float(c) for c in color[1].split()]
    else:
        hair["melanin"] = number("eumelanin", 1.3, own)
        hair["pheomelanin"] = number("pheomelanin", 0.0, own)

    args.output.mkdir(parents=True, exist_ok=True)
    strands = Path(re.search(r'Include "(geometry/[^"]*)"', text)[1])
    light = re.search(r'"string filename"\s*\[?\s*"(textures/[^"]*)"', text)[1]
    if not (args.output / strands.name).exists():
        shutil.copyfile(args.pbrt / "hair" / strands, args.output / strands.name)
    write_hdr(args.output / "surroundings.hdr", surroundings(read_exr(args.pbrt / "hair" / light), from_light))

    scene = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": args.size, "imageHeight": args.size, "imageFile": args.scene + ".out", "colorDepth": 8,
                     "maximumDepth": 200, "depthThreshold": 0.0001,
                     "integrator": {"method": "path", "bounces": args.bounces or int(number("maxdepth", 5)), "roulette": 4}},
        "background": [0, 0, 0],
        "environment": {"type": "image", "file": "surroundings.hdr", "intensity": exposure, "samples": 0},
        "camera": {"position": list(eye), "lookAt": list(eye + forward * 20.0), "up": list(up),
                   "verticalAngle": number("fov", 90), "horizontalAngle": number("fov", 90), "aspectRatio": 1.0,
                   "sampler": {"type": "stratified", "grid": args.grid, "seed": 0}, "colorModel": "srgb"},
        "objects": [
            {"type": "curves", "center": [0, 0, 0], "file": strands.name, "color": [0.5, 0.5, 0.5], "materials": [hair]},
            {"type": "sphere", "center": list(ball), "radius": 3.0, "color": [0.1, 0.1, 0.1],
             "materials": [{"type": "diffuse", "color": [0.1, 0.1, 0.1]}]},
        ],
        "lights": [],
    }
    with open(args.output / (args.scene + ".ray"), "w", newline="\n") as f:
        json.dump(scene, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
