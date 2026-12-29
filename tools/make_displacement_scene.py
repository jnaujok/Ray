#!/usr/bin/env python3
"""Write scenes/displacement_test.ray (3.1.0): meshes whose surface a texture
pushes out when the scene loads (a mesh's "displacement").

    make_displacement_scene.py

From left to right:

  - a boulder: a cube smoothed by its subdivision and pushed in and out by
    noise, which also colors it, darker where it is low
  - a cobbled block: a cube cut without being smoothed ("linear"), its cells
    raised across its edges, which stay whole
  - a brick chimney: a tube of twelve sides with an image of heights wrapped
    round it, whose colors are the same bricks' image, both across the seam
    where the image meets itself
  - a hammered ball: a texture that pushes in (a "depth" less than 0)
  - the mannequin of pose_test.ray, bent, in scales that bend with it

The numbers are fixed, so the file is the same every time.
"""
import json
import math
import os

from make_subdivision_scene import CUBE, CUBE_FACES

SCENES = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")


def placed(vertices, size, x, y, z, turn):
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    sizes = size if isinstance(size, tuple) else (size, size, size)
    out = []
    for vertex in vertices:
        a, b, d = (v * k for v, k in zip(vertex, sizes))
        out.append([round(a * c + d * s + x, 5), round(b + y, 5), round(-a * s + d * c + z, 5)])
    return out


def tube(sides, rows):
    """An upright tube of four-sided faces, open at both ends, u round it."""
    vertices, uvs, faces = [], [], []
    for row in range(rows + 1):
        for i in range(sides + 1):
            angle = -2.0 * math.pi * i / sides
            vertices.append((math.cos(angle), row / rows, math.sin(angle)))
            uvs.append([round(3.0 * i / sides, 6), round(2.0 * row / rows, 6)])
    for row in range(rows):
        for i in range(sides):
            a = row * (sides + 1) + i
            faces.append([a, a + 1, a + sides + 2, a + sides + 1])
    return vertices, uvs, faces


def rough(roughness, **color):
    return [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": roughness, **color}]


def scene():
    stone = {"type": "noise", "scale": 0.55, "octaves": 6, "seed": 4}
    cobbles = {"type": "cells", "mode": "edges", "scale": 0.34, "seed": 7}
    dents = {"type": "cells", "mode": "distance", "scale": 0.30, "seed": 2, "colors": [[v, v, v] for v in (1.0, 0.94, 0.75, 0.44, 0.0)]}
    scales = {"type": "cells", "mode": "edges", "scale": 0.13, "seed": 3}
    objects = [{"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
                "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.55, 0.55, 0.53]}]}]
    cube = [list(face) for face in CUBE_FACES]

    objects.append({
        "type": "mesh", "name": "a boulder", "vertices": placed(CUBE, 0.76, -2.80, 0.55, 0.0, 20), "faces": cube,
        "subdivision": 6, "displacement": {"texture": {**stone, "colors": [[0, 0, 0], [1, 1, 1]]}, "depth": 0.55, "middle": 0.5},
        "materials": rough(0.8, texture={**stone, "colors": [[0.16, 0.13, 0.11], [0.62, 0.56, 0.48]]})})
    objects.append({
        "type": "mesh", "name": "a cobbled block", "vertices": placed(CUBE, 0.48, -1.35, 0.5, 0.0, 32), "faces": cube,
        "subdivision": {"levels": 6, "scheme": "linear"},
        "displacement": {"texture": {**cobbles, "colors": [[0, 0, 0], [0.7, 0.7, 0.7], [0.9, 0.9, 0.9], [1, 1, 1]]}, "depth": 0.10},
        "materials": rough(0.5, texture={**cobbles, "colors": [[0.10, 0.10, 0.11], [0.30, 0.36, 0.42], [0.40, 0.46, 0.52]]})})

    vertices, uvs, faces = tube(12, 3)
    bricks = {"type": "image", "file": "textures/bricks_height.png"}
    objects.append({
        "type": "mesh", "name": "a brick chimney", "vertices": placed(vertices, (0.50, 1.6, 0.50), 0.15, 0.0, 0.0, 75), "faces": faces,
        "uvs": uvs, "doubleSided": True, "subdivision": {"levels": 5, "borderCorners": "keep"},
        "displacement": {"texture": bricks, "depth": 0.06},
        "materials": rough(0.7, texture={"type": "image", "file": "textures/bricks.png", "srgb": True})})
    objects.append({
        "type": "mesh", "name": "a hammered ball", "vertices": placed(CUBE, 0.74, 1.62, 0.53, 0.0, 0), "faces": cube,
        "subdivision": 6, "displacement": {"texture": dents, "depth": -0.09},
        "materials": [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": 0.3, "color": [0.80, 0.52, 0.12]}]})
    objects.append({
        "type": "mesh", "name": "a figure in scales", "file": "models/mannequin.glb", "pose": {"animation": "Wave", "time": 0.7},
        "scale": 0.86, "rotation": [0, 172, 0], "align": "bottom", "translation": [2.85, 0, -0.5], "subdivision": 3,
        "displacement": {"texture": {**scales, "colors": [[0, 0, 0], [0.8, 0.8, 0.8], [1, 1, 1]]}, "depth": 0.022},
        "materials": rough(0.35, texture={**scales, "colors": [[0.05, 0.10, 0.06], [0.16, 0.42, 0.22], [0.30, 0.55, 0.26]]})})

    return {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 400, "imageHeight": 160, "colorDepth": 8, "maximumDepth": 6, "depthThreshold": 0.01,
                     "imageFile": "displacement_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [0.0, 2.3, -7.6], "lookAt": [0.05, 0.72, 0.0], "up": [0, 1, 0], "verticalAngle": 21.5,
                   "aspectRatio": 2.5, "sampler": {"type": "stratified", "grid": 3, "seed": 0},
                   "colorModel": {"type": "reinhard", "exposure": 1.7}},
        "background": [0.0, 0.0, 0.0],
        "objects": objects,
        "lights": [{"type": "sphereLight", "position": [-5.6, 4.4, -3.6], "color": [1.0, 0.96, 0.9], "radius": 0.5, "samples": 4}],
        "environment": {"type": "sky", "zenith": [0.30, 0.34, 0.42], "horizon": [0.20, 0.20, 0.21], "ground": [0.05, 0.05, 0.05],
                        "exponent": 1.0, "samples": 4},
    }


def main():
    with open(os.path.join(SCENES, "displacement_test.ray"), "w") as out:
        json.dump(scene(), out, indent=1)
        out.write("\n")


if __name__ == "__main__":
    main()
