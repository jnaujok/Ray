#!/usr/bin/env python3
"""Sets up pbrt's furry bunny for Ray, to compare the two renderers' fur.

Reads a checkout of https://github.com/mmp/pbrt-v4-scenes (its bunny-fur/
folder; the bunny is the Stanford bunny, from the Stanford 3D Scanning Repository; the
surroundings are "Abandoned Tank Farm 03" from Poly Haven, CC0) and writes,
into a folder outside the repository, a scene with the same camera, light,
stage and bunny, wearing either pbrt's own hairs or a groom of Ray's:

    git clone --depth 1 --filter=blob:none --sparse https://github.com/mmp/pbrt-v4-scenes.git
    git -C pbrt-v4-scenes sparse-checkout set bunny-fur images/bunny-fur
    tools/make_pbrt_fur.py pbrt-v4-scenes OUTPUT [--fur pbrt|ray] [--size 600] [--grid 8]
    raythrower OUTPUT/bunny-fur-ray.ray --png OUTPUT/ray.png

None of pbrt's files, nor what this writes, belongs in Ray's repository.
Needs NumPy and OpenEXR (pip install numpy OpenEXR).
"""

import argparse
import gzip
import json
import math
import re
from pathlib import Path

import numpy

from make_pbrt_hair import read_exr, rotation, surroundings, write_hdr

SCALE = 7.0
EXPOSURE = 1.1      # the film's ISO 110
MOVE = numpy.array([0.15, -0.03, 0.0])


def numbers(name, text):
    return numpy.array(re.search(r'"%s"\s*\[([^\]]*)\]' % name, text)[1].split(), float)


def bunny(folder):
    """The bunny where the scene has it: its points and its faces."""
    text = (folder / "geometry" / "bunnymesh.pbrt").read_text()
    moved = numpy.array(re.search(r"Translate ([-\d.]+) ([-\d.]+) ([-\d.]+)", text).groups(), float)
    # Its faces are wound for pbrt, whose front is Ray's back.
    points = (numbers("point3 P", text).reshape(-1, 3) + moved) * SCALE + MOVE
    return points, numbers("integer indices", text).astype(int).reshape(-1, 3)[:, ::-1]


def write_strands(folder, path):
    """pbrt's hairs, scaled and moved to where the scene has them."""
    with gzip.open(folder / "geometry" / "bunny-fur-curves.pbrt.gz", "rt") as f:
        shapes = f.read().split('Shape "curve"')[1:]
    points = numpy.array([numbers("point3 P", s) for s in shapes]).reshape(-1, 4, 3) * SCALE + MOVE
    with open(path, "w", newline="\n") as f:
        for hair in points:
            f.write('Shape "curve" "float width0" [ %.6g ] "float width1" [ %.6g ] "point3 P" [ %s ]\n'
                    % (0.00008 * SCALE, 0.000007 * SCALE, " ".join("%.6f" % c for c in hair.ravel())))
    return points


def stage():
    """The floor, the quarter round behind it and the wall, in one sheet."""
    edge = [(0.0, 5.0)]
    edge += [(1.0 - math.cos(a), -6.0 - math.sin(a)) for a in (math.pi / 2 * n / 32 for n in range(33))]
    edge += [(11.0, -7.0)]
    vertices = [[x, round(y, 6), round(z, 6)] for y, z in edge for x in (-10.0, 10.0)]
    faces = []
    for n in range(0, len(vertices) - 2, 2):
        faces += [[n, n + 1, n + 3], [n, n + 3, n + 2]]
    return {"type": "mesh", "vertices": vertices, "faces": faces, "doubleSided": True, "color": [0.1, 0.1, 0.1],
            "materials": [{"type": "diffuse", "color": [0.1, 0.1, 0.1]}]}


def take_sun(image, above=50.0):
    """Takes the sun out of the surroundings, as a light of its own: the same light,
    from a disc as wide, which surfaces can aim at. Changes image; returns the light."""
    high, wide = image.shape[:2]
    down = (numpy.arange(high) + 0.5) / high * math.pi
    around = ((numpy.arange(wide) + 0.5) / wide - 0.5) * 2.0 * math.pi
    y, x = numpy.nonzero(image.mean(axis=2) > above)
    solid = numpy.sin(down[y]) * (math.pi / high) * (2.0 * math.pi / wide)
    sky = numpy.median(image[y.min() - 8:y.max() + 9, x.min() - 8:x.max() + 9].reshape(-1, 3), axis=0)
    light = (image[y, x] - sky) * solid[:, None]
    toward = numpy.stack([numpy.sin(down[y]) * numpy.sin(around[x]), numpy.cos(down[y]), numpy.sin(down[y]) * numpy.cos(around[x])], axis=1)
    weight = light.sum(axis=1)
    middle = (toward * weight[:, None]).sum(axis=0)
    middle /= numpy.linalg.norm(middle)
    # An even disc's mean square angle from its middle is half its radius squared.
    spread = (weight * numpy.arccos(numpy.clip(toward @ middle, -1.0, 1.0)) ** 2).sum() / weight.sum()
    image[y, x] = sky
    return {"type": "directional", "direction": [float(c) for c in -middle], "angle": math.degrees(2.0 * math.sqrt(2.0 * spread)),
            "color": [float(c) for c in light.sum(axis=0) / math.pi * EXPOSURE], "samples": 1}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("pbrt", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--fur", choices=("pbrt", "ray"), default="pbrt")
    parser.add_argument("--size", type=int, default=600, help="the picture's width")
    parser.add_argument("--grid", type=int, default=8, help="the stratified sampler's: its square is the rays a pixel")
    args = parser.parse_args()

    folder = args.pbrt / "bunny-fur"
    args.output.mkdir(parents=True, exist_ok=True)
    points, faces = bunny(folder)
    with open(args.output / "bunny.obj", "w", newline="\n") as f:
        f.writelines("v %.6f %.6f %.6f\n" % tuple(p) for p in points)
        f.writelines("f %d %d %d\n" % tuple(t + 1) for t in faces)
    if not (args.output / "tank_farm.hdr").exists():
        # Its sun is a few pixels wide, so average rather than pick.
        image = surroundings(read_exr(folder / "textures" / "abandoned_tank_farm_03_4k.exr").astype(numpy.float32), rotation(0, -90.0), 4096)
        image = image.reshape(1024, 4, 2048, 4, 3).mean(axis=(1, 3))
        (args.output / "sun.json").write_text(json.dumps(take_sun(image)))
        write_hdr(args.output / "tank_farm.hdr", image)

    skin = {"type": "mesh", "file": "bunny.obj", "smooth": True}
    if args.fur == "pbrt":
        write_strands(folder, args.output / "bunny-fur.curves")
        fur = {"type": "curves", "file": "bunny-fur.curves"}
    else:
        # The bunny faces -x: combed from its nose to its tail and down.
        fur = {"type": "fur", "mesh": skin, "count": 1600000, "length": 0.095, "lengthVariation": 0.35,
               "width": [0.00056, 0.00005], "points": 7, "comb": [1.0, -0.55, 0.0], "lay": 0.72, "droop": 0.25, "stray": 0.1,
               "clump": 0.45, "clumps": 22000, "clumpShape": 1.6, "frizz": 0.012, "seed": 3}
    across = math.degrees(2.0 * math.atan(math.tan(math.radians(9.0)) * 4.0 / 3.0))
    name = "bunny-fur-" + args.fur
    scene = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": args.size, "imageHeight": args.size * 3 // 4, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 200, "depthThreshold": 0.0001,
                     "integrator": {"method": "path", "bounces": 20, "roulette": 4}},
        "background": [0, 0, 0],
        "environment": {"type": "image", "file": "tank_farm.hdr", "intensity": EXPOSURE, "samples": 0},
        "camera": {"position": [0.0, 2.0, 5.0], "lookAt": [0.02, 0.47, 0.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 18.0, "horizontalAngle": across, "aspectRatio": 4.0 / 3.0,
                   "sampler": {"type": "stratified", "grid": args.grid, "seed": 0}, "colorModel": "srgb"},
        "objects": [
            stage(),
            dict(skin, color=[0.3, 0.3, 0.3], materials=[{"type": "diffuse", "color": [0.35, 0.31, 0.3]}]),
            dict(fur, color=[0.5, 0.5, 0.5],
                 materials=[{"type": "hair", "color": [0.5, 0.5, 0.5], "roughness": 0.5, "roughnessAround": 0.5}]),
        ],
        "lights": [json.loads((args.output / "sun.json").read_text())],
    }
    with open(args.output / (name + ".ray"), "w", newline="\n") as f:
        json.dump(scene, f, indent=2)
        f.write("\n")


if __name__ == "__main__":
    main()
