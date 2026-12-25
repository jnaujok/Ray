#!/usr/bin/env python3
"""Writes scenes/hair_test.ray: the hair material's test scene (1.8.2).

Seven locks of the same shape hang in a row, as on a hairdresser's card. By
their pigment: blond, red, brown and black. Then brown hair, smoother than the
others; a dyed blue, given as a color; and that blue again in the
cheap Kajiya-Kay model, for a drawn look.

    python3 tools/make_hair_scene.py
"""

import json
import math
import os
import random

HERE = os.path.dirname(os.path.abspath(__file__))
BLUE = [0.1, 0.25, 0.75]
LOCKS = [
    {"melanin": 0.25, "pheomelanin": 0.1},
    {"melanin": 0.12, "pheomelanin": 0.9},
    {"melanin": 1.3},
    {"melanin": 8.0},
    {"melanin": 1.3, "roughness": 0.12, "roughnessAround": 0.2},
    {"color": BLUE},
    {"model": "kajiya-kay", "color": BLUE},
]


def lock(cx, count):
    """A hanging lock: gathered at the top, waving, drawn together at its end."""
    rng = random.Random(182)
    strands = []
    for _ in range(count):
        angle = rng.uniform(0.0, 2.0 * math.pi)
        away = math.sqrt(rng.random())
        long = rng.uniform(0.85, 1.0)
        phase = rng.gauss(0.0, 0.25)
        stray = [rng.gauss(0.0, 0.05), rng.gauss(0.0, 0.05)]
        points = []
        for k in range(9):
            f = k / 8.0
            width = (0.2 + (0.22 * math.sin(math.pi * min(1.0, f * 1.15)))) * (1.0 - (0.45 * f * f))
            wave = 0.13 * f * math.sin((2.2 * math.pi * f) + phase)
            points.append([round(cx + (away * width * math.cos(angle)) + wave + (stray[0] * f * f), 4),
                           round(3.0 - (2.7 * long * f), 4),
                           round((away * width * 0.7 * math.sin(angle)) + (stray[1] * f * f), 4)])
        strands.append(points)
    return strands


def main():
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.45, 0.43, 0.4]}]},
        {"type": "plane", "position": [0.0, 0.0, 2.5], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.5, 0.48, 0.45]}]},
        {"type": "cylinder", "base": [-3.6, 3.02, 0.0], "top": [3.6, 3.02, 0.0], "radius": 0.09, "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.35, 0.22, 0.12]}]},
    ]
    for n, finish in enumerate(LOCKS):
        objects.append({"type": "curves", "width": [0.022, 0.008], "strands": lock(-3.0 + n, 300), "color": [0.5, 0.5, 0.5],
                        "materials": [dict({"type": "hair"}, **finish)]})
    scene = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 320, "imageHeight": 160, "imageFile": "hair_test.out", "colorDepth": 8,
                     "maximumDepth": 40, "depthThreshold": 0.001,
                     "integrator": {"method": "path", "bounces": 16, "roulette": 4}},
        "background": [0.0, 0.0, 0.0],
        "environment": {"type": "sky", "zenith": [0.35, 0.42, 0.55], "horizon": [0.5, 0.5, 0.5], "ground": [0.2, 0.18, 0.16],
                        "samples": 1},
        "camera": {"position": [0.0, 2.0, -9.5], "lookAt": [0.0, 1.62, 0.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 22.0, "horizontalAngle": 44.0, "aspectRatio": 2.0,
                   "sampler": {"type": "stratified", "grid": 6}, "colorModel": "srgb"},
        "objects": objects,
        "lights": [
            {"type": "sphereLight", "position": [-4.0, 7.0, -6.0], "radius": 0.8, "color": [0.9, 0.86, 0.8]},
            {"type": "sphereLight", "position": [5.0, 5.0, 1.8], "radius": 0.5, "color": [0.7, 0.72, 0.8]},
        ],
    }
    text = json.dumps(scene, indent=2)
    # A strand a line, so the file stays short.
    import re
    text = re.sub(r"\[\s+(-?[\d.e-]+),\s+(-?[\d.e-]+),\s+(-?[\d.e-]+)\s+\]", r"[\1, \2, \3]", text)
    text = re.sub(r"\[\s+((?:\[[^\[\]]*\],?\s+)+)\]", lambda m: "[" + re.sub(r"\s*\n\s*", " ", m[1]).strip() + "]", text)
    path = os.path.join(HERE, "..", "scenes", "hair_test.ray")
    with open(path, "w", newline="\n") as out:
        out.write(text + "\n")
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    main()
