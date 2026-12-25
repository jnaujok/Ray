#!/usr/bin/env python3
"""Writes scenes/curves_test.ray: the curve primitive's test scene (1.8.1).

Left to right: the same five control points drawn as straight pieces, a
Catmull-Rom spline (through the points) and a B-spline (near them), with a
small ball on each point; a tapering spring; a tuft of round blades of grass;
and a tuft of flat ribbons, striped along their length.

It also writes scenes/curves_round_test.ray, the same scene with the last
tuft round too: what the GPU renders (it leaves ribbons to the CPU), for
tools/gpu_check.py.

    python3 tools/make_curves_scene.py            # writes both scenes
"""

import json
import math
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))


def finish(color, shine=0.5):
    return [
        {"type": "ambient", "influence": 1.0, "color": [c * 0.12 for c in color]},
        {"type": "diffuse", "influence": 0.8, "color": color, "diffuseCast": False},
        {"type": "specular", "influence": shine, "color": [1.0, 1.0, 1.0], "power": 0.1,
         "indexOfRefraction": 1.5, "materialHighlight": True},
    ]


def rounded(points):
    return [[round(v, 5) for v in p] for p in points]


def write(name, flat):
    random.seed(18)
    objects = [{
        "type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
        "materials": [
            {"type": "ambient", "influence": 1.0, "color": [0.1, 0.1, 0.1]},
            {"type": "diffuse", "influence": 0.9, "color": [1.0, 1.0, 1.0], "diffuseCast": False,
             "texture": {"type": "checker", "colors": [[0.25, 0.25, 0.28], [0.8, 0.8, 0.78]], "size": 1.0, "solid": False}},
        ],
    }]

    # The same control points three ways.
    control = [[0.0, 0.15, 0.0], [0.5, 1.3, 0.2], [-0.4, 2.0, -0.2], [0.5, 2.7, 0.0], [0.0, 3.4, 0.3]]
    for n, (basis, color) in enumerate((("linear", [0.85, 0.25, 0.2]), ("catmull-rom", [0.2, 0.7, 0.3]),
                                        ("bspline", [0.2, 0.4, 0.9]))):
        x = -4.0 + (1.3 * n)
        points = [[p[0] + x, p[1], p[2] + 1.0] for p in control]
        objects.append({"type": "curves", "basis": basis, "width": 0.16, "strands": [rounded(points)],
                        "color": [0.5, 0.5, 0.5], "materials": finish(color)})
        for p in points:
            objects.append({"type": "sphere", "center": [round(v, 5) for v in p], "radius": 0.06,
                            "color": [0.5, 0.5, 0.5], "materials": finish([0.9, 0.9, 0.9], 0.2)})

    # A spring that tapers to a point, its width given at each control point.
    spring = []
    turns, steps = 5, 60
    for n in range(steps + 1):
        f = n / steps
        angle = 2.0 * math.pi * turns * f
        radius = 0.55 * (1.0 - (0.6 * f))
        spring.append([0.0 + (radius * math.cos(angle)), 0.25 + (3.0 * f), 1.2 + (radius * math.sin(angle)),
                       0.22 * (1.0 - f)])
    objects.append({"type": "curves", "basis": "bspline", "strands": [rounded(spring)],
                    "color": [0.5, 0.5, 0.5], "materials": finish([0.85, 0.65, 0.15], 0.7)})

    # A tuft of grass: round blades leaning out from a patch, each bending
    # over, wide at the root and a point at the tip.
    def tuft(cx, cz, count, spread, height, lean):
        strands = []
        for _ in range(count):
            angle = random.uniform(0.0, 2.0 * math.pi)
            away = spread * math.sqrt(random.random())
            x, z = cx + (away * math.cos(angle)), cz + (away * math.sin(angle))
            tall = height * random.uniform(0.6, 1.0)
            out = lean * random.uniform(0.3, 1.0) * (0.4 + (away / spread))
            turn = angle + random.uniform(-0.5, 0.5)
            points = []
            for k in range(5):
                f = k / 4.0
                bend = out * f * f
                points.append([x + (bend * math.cos(turn)), tall * (f - (0.25 * f * f)), z + (bend * math.sin(turn))])
            strands.append(rounded(points))
        return strands

    objects.append({"type": "curves", "width": [0.035, 0.0], "strands": tuft(1.9, 1.0, 260, 0.75, 2.6, 1.3),
                    "color": [0.5, 0.5, 0.5], "materials": finish([0.3, 0.62, 0.18], 0.35)})

    # Flat ribbons, striped from root to tip by their v coordinate.
    objects.append({"type": "curves", "flat": flat, "width": [0.07, 0.01], "strands": tuft(3.9, 1.2, 120, 0.6, 2.4, 1.1),
                    "color": [0.5, 0.5, 0.5],
                    "materials": [
                        {"type": "ambient", "influence": 1.0, "color": [0.1, 0.1, 0.1],
                         "texture": {"type": "checker", "colors": [[0.9, 0.5, 0.1], [0.5, 0.15, 0.6]], "size": 0.125,
                                     "solid": False}},
                        {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0], "diffuseCast": False,
                         "texture": {"type": "checker", "colors": [[0.9, 0.5, 0.1], [0.5, 0.15, 0.6]], "size": 0.125,
                                     "solid": False}},
                    ]})

    scene = {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": 320, "imageHeight": 240, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 8, "depthThreshold": 0.01},
        "background": [0.6, 0.75, 0.95],
        "camera": {"position": [0.0, 3.6, -12.5], "lookAt": [0.0, 1.6, 1.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 30.0, "horizontalAngle": 40.0, "aspectRatio": 1.333333,
                   "sampler": {"type": "stratified", "grid": 4}, "colorModel": "clip"},
        "objects": objects,
        "lights": [
            {"type": "point", "position": [-6.0, 9.0, -7.0], "color": [0.9, 0.9, 0.9]},
            {"type": "point", "position": [7.0, 6.0, -5.0], "color": [0.45, 0.45, 0.45]},
        ],
    }
    path = os.path.join(HERE, "..", "scenes", name + ".ray")
    with open(path, "w") as out:
        json.dump(scene, out, indent=4)
        out.write("\n")
    print("wrote", os.path.normpath(path))


def main():
    write("curves_test", True)
    write("curves_round_test", False)


if __name__ == "__main__":
    main()
