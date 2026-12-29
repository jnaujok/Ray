#!/usr/bin/env python3
"""Write scenes/detail_test.ray (3.2.0): surfaces cut as finely as the camera
sees them (a subdivision's "size", in pixels).

    make_detail_scene.py

A cobbled street runs off between two walls of rough stone. The street is twelve
square faces and each wall is eighteen: near the camera they are cut into small
triangles, and far off into large ones, that are the same size in the picture,
so they take no more memory than what is seen of them needs. A smooth pebble, a copy of
it far down the street, and a post stand on it.

The numbers are fixed, so the file is the same every time.
"""
import json
import os

from make_subdivision_scene import CUBE, CUBE_FACES
from make_displacement_scene import placed, rough

SCENES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")


def strip(corner, across, along, count):
    """A strip of square faces, count of them, from a corner."""
    points = [[round(corner[c] + along[c] * i + across[c] * j, 5) for c in range(3)] for i in range(count + 1) for j in range(2)]
    return points, [[2 * i, 2 * i + 2, 2 * i + 3, 2 * i + 1] for i in range(count)]


def scene():
    cobbles = {"type": "cells", "mode": "edges", "scale": 0.30, "seed": 11}
    stones = {"type": "cells", "mode": "edges", "scale": 0.62, "seed": 5}
    grain = {"type": "noise", "scale": 0.30, "octaves": 5, "seed": 9}
    cube = [list(face) for face in CUBE_FACES]
    size = {"size": 2, "scheme": "linear"}

    def wall(name, x, left):
        vertices, faces = strip([x, -0.1, -4], [0, 2.7, 0], [0, 0, 2.7], 18)
        return {
            "type": "mesh", "name": name, "vertices": vertices, "faces": [face[::-1] for face in faces] if left else faces,
            "doubleSided": True, "subdivision": size,
            "displacement": {"texture": {**stones, "colors": [[0, 0, 0], [0.75, 0.75, 0.75], [0.93, 0.93, 0.93], [1, 1, 1]]}, "depth": 0.16},
            "materials": rough(0.8, texture={**stones, "colors": [[0.09, 0.08, 0.07], [0.42, 0.36, 0.29], [0.52, 0.46, 0.38]]})}

    street, stretch = strip([-1.9, 0, -4], [3.8, 0, 0], [0, 0, 3.8], 12)
    objects = [
        {"type": "mesh", "name": "a cobbled street", "vertices": street, "faces": stretch, "doubleSided": True, "subdivision": size,
         "displacement": {"texture": {**cobbles, "colors": [[0, 0, 0], [0.7, 0.7, 0.7], [0.92, 0.92, 0.92], [1, 1, 1]]}, "depth": 0.07},
         "materials": rough(0.45, texture={**cobbles, "colors": [[0.05, 0.05, 0.05], [0.20, 0.21, 0.24], [0.30, 0.31, 0.34]]})},
        wall("the left wall", -1.9, True),
        wall("the right wall", 1.9, False),
        {"type": "mesh", "name": "a pebble", "vertices": placed(CUBE, (0.42, 0.30, 0.36), -0.62, 0.28, -0.4, 25), "faces": cube,
         "subdivision": {"size": 2},
         "displacement": {"texture": {**grain, "colors": [[0, 0, 0], [1, 1, 1]]}, "depth": 0.10, "middle": 0.5},
         "materials": rough(0.5, texture={**grain, "colors": [[0.30, 0.10, 0.06], [0.72, 0.40, 0.26]]})},
        {"type": "instance", "of": "a pebble", "position": [1.2, 0, 9]},
        {"type": "mesh", "name": "a post", "vertices": placed(CUBE, (0.13, 0.55, 0.13), 0.95, 0.5, 1.2, 20), "faces": cube,
         "subdivision": {"size": 2, "creases": [[0, 1], [1, 5], [5, 4], [4, 0], [2, 3], [3, 7], [7, 6], [6, 2]]},
         "materials": [{"type": "pbr", "influence": 1.0, "metallic": 1.0, "roughness": 0.35, "color": [0.75, 0.62, 0.35]}]},
    ]
    return {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 320, "imageHeight": 180, "colorDepth": 8, "maximumDepth": 6, "depthThreshold": 0.01,
                     "imageFile": "detail_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [-0.25, 1.15, -3.3], "lookAt": [0.1, 0.72, 2.0], "up": [0, 1, 0], "verticalAngle": 24,
                   "aspectRatio": 1.7777778, "sampler": {"type": "stratified", "grid": 3, "seed": 0},
                   "colorModel": {"type": "reinhard", "exposure": 1.7}},
        "background": [0.0, 0.0, 0.0],
        "objects": objects,
        "lights": [{"type": "sphereLight", "position": [-7.0, 9.0, -3.0], "color": [2.6, 2.4, 2.1], "radius": 0.6, "samples": 4}],
        "environment": {"type": "sky", "zenith": [0.24, 0.32, 0.48], "horizon": [0.42, 0.42, 0.42], "ground": [0.05, 0.05, 0.05],
                        "exponent": 1.0, "samples": 4},
    }


def main():
    with open(os.path.join(SCENES, "detail_test.ray"), "w") as out:
        json.dump(scene(), out, indent=1)
        out.write("\n")


if __name__ == "__main__":
    main()
