#!/usr/bin/env python3
"""Write scenes/models/rock.obj and scenes/instances_test.ray, the test of
instancing (2026-alpha-0.29).

    make_instances_scene.py [scenes]

rock.obj is a lumpy boulder: an icosphere (two subdivisions, 162 vertices,
320 faces) about 1 unit across, pushed in and out by a few sines and
flattened a little, standing on y = 0. The scene puts it in its
"prototypes" (named "rock", never drawn itself) and draws it 30 times
with "instance" objects, each with its own position, turn and scale, a
few in materials of their own (moss and sandstone); the rest wear the
rock's granite, whose noise texture moves with each copy. Beside them
three copies of models/ring.obj (named "ring", also a prototype) in
gold. Only the Python standard library is needed, and the files come out
the same every time, so they can be checked in and regenerated.
"""
import json
import math
import os
import random
import sys


def icosphere(subdivisions):
    t = (1.0 + math.sqrt(5.0)) / 2.0
    vertices = [(-1, t, 0), (1, t, 0), (-1, -t, 0), (1, -t, 0), (0, -1, t), (0, 1, t), (0, -1, -t), (0, 1, -t),
                (t, 0, -1), (t, 0, 1), (-t, 0, -1), (-t, 0, 1)]
    vertices = [tuple(c / math.sqrt(sum(x * x for x in v)) for c in v) for v in vertices]
    faces = [(0, 11, 5), (0, 5, 1), (0, 1, 7), (0, 7, 10), (0, 10, 11), (1, 5, 9), (5, 11, 4), (11, 10, 2), (10, 7, 6),
             (7, 1, 8), (3, 9, 4), (3, 4, 2), (3, 2, 6), (3, 6, 8), (3, 8, 9), (4, 9, 5), (2, 4, 11), (6, 2, 10),
             (8, 6, 7), (9, 8, 1)]
    for _ in range(subdivisions):
        middle = {}

        def mid(a, b):
            key = (min(a, b), max(a, b))
            if key not in middle:
                p = [(vertices[a][i] + vertices[b][i]) / 2.0 for i in range(3)]
                length = math.sqrt(sum(x * x for x in p))
                vertices.append(tuple(x / length for x in p))
                middle[key] = len(vertices) - 1
            return middle[key]

        refined = []
        for a, b, c in faces:
            ab, bc, ca = mid(a, b), mid(b, c), mid(c, a)
            refined += [(a, ab, ca), (b, bc, ab), (c, ca, bc), (ab, bc, ca)]
        faces = refined
    return vertices, faces


def rock_obj():
    vertices, faces = icosphere(2)
    shaped = []
    for x, y, z in vertices:
        bump = (0.13 * math.sin(3.1 * x + 1.3) * math.sin(2.7 * z + 0.4) + 0.09 * math.sin(5.3 * y + 2.0 * x) +
                0.05 * math.sin(9.1 * z - 4.0 * y + 0.7))
        radius = 0.5 * (1.0 + bump)
        shaped.append((radius * x * 1.1, radius * y * 0.72, radius * z * 0.95))
    low = min(v[1] for v in shaped)
    lines = ["# A lumpy boulder for the instancing test, written by tools/make_instances_scene.py."]
    for x, y, z in shaped:
        lines.append("v %.6f %.6f %.6f" % (x, y - low, z))
    for a, b, c in faces:
        lines.append("f %d %d %d" % (a + 1, b + 1, c + 1))
    return "\n".join(lines) + "\n"


def noise(scale, seed, colors, turbulence=0.0, octaves=3):
    return {"type": "noise", "colors": colors, "scale": scale, "origin": [0.0, 0.0, 0.0], "turbulence": turbulence,
            "octaves": octaves, "seed": seed}


def scene():
    granite = [
        {"type": "ambient", "influence": 1.0, "color": [0.05, 0.05, 0.05]},
        {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
         "texture": noise(0.18, 5, [[0.32, 0.31, 0.3], [0.62, 0.6, 0.57]], 0.5, 4)},
        {"type": "specular", "influence": 0.12, "color": [1.0, 1.0, 1.0], "power": 30.0},
    ]
    moss = [
        {"type": "ambient", "influence": 1.0, "color": [0.02, 0.04, 0.02]},
        {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
         "texture": noise(0.12, 9, [[0.16, 0.3, 0.1], [0.42, 0.5, 0.22]], 0.8, 3)},
    ]
    sandstone = [
        {"type": "ambient", "influence": 1.0, "color": [0.06, 0.04, 0.02]},
        {"type": "diffuse", "influence": 0.9, "color": [1.0, 1.0, 1.0],
         "texture": {"type": "layers", "colors": [[0.72, 0.5, 0.3], [0.86, 0.66, 0.42]], "scale": 0.07,
                     "origin": [0.0, 0.0, 0.0], "turbulence": 0.3, "octaves": 3, "seed": 2, "axis": [0.0, 1.0, 0.0],
                     "space": "model"}},
    ]
    gold = [{"type": "metal", "metal": "gold"}]

    rng = random.Random(29)
    objects = [{
        "type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0],
        "materials": [
            {"type": "ambient", "influence": 1.0, "color": [0.04, 0.04, 0.03]},
            {"type": "diffuse", "influence": 0.8, "color": [1.0, 1.0, 1.0],
             "texture": noise(0.5, 3, [[0.45, 0.4, 0.3], [0.6, 0.55, 0.42]], 0.4, 3)},
        ],
    }]
    placed = []
    while len(placed) < 30:
        x = rng.uniform(-6.0, 6.0)
        z = rng.uniform(-1.5, 9.0)
        scale = rng.uniform(0.45, 1.5) * (1.0 + z * 0.06)
        if any((x - px) ** 2 + (z - pz) ** 2 < ((scale + ps) * 0.55) ** 2 for px, pz, ps in placed):
            continue
        if abs(x) < 1.6 and z < 1.2:
            continue        # leave room for the rings
        placed.append((x, z, scale))
    for index, (x, z, scale) in enumerate(placed):
        instance = {"type": "instance", "of": "rock", "scale": round(scale, 3),
                    "rotation": [round(rng.uniform(-12.0, 12.0), 1), round(rng.uniform(0.0, 360.0), 1),
                                 round(rng.uniform(-12.0, 12.0), 1)],
                    "position": [round(x, 3), -0.06 * scale, round(z, 3)]}
        if index % 7 == 3:
            instance["materials"] = moss
        elif index % 7 == 5:
            instance["materials"] = sandstone
        objects.append(instance)
    for x, turn in ((-1.0, 20.0), (0.0, -35.0), (1.0, 70.0)):
        objects.append({"type": "instance", "of": "ring", "scale": 0.36, "rotation": [90.0, turn, 0.0],
                        "position": [x, 0.195, -0.2]})

    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": 240, "imageHeight": 120, "imageFile": "instances_test.out", "colorDepth": 8,
                     "maximumDepth": 6, "depthThreshold": 0.01},
        "background": [0.62, 0.74, 0.92],
        "camera": {"position": [0.0, 2.6, -6.5], "lookAt": [0.0, 0.6, 2.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 22.0, "horizontalAngle": 42.5, "aspectRatio": 2.0,
                   "sampler": {"type": "stratified", "grid": 2, "seed": 0}, "colorModel": "srgb"},
        "prototypes": [
            {"type": "mesh", "name": "rock", "file": "models/rock.obj", "smooth": True, "materials": granite},
            {"type": "mesh", "name": "ring", "file": "models/ring.obj", "smooth": True, "materials": gold},
        ],
        "objects": objects,
        "lights": [
            {"type": "directional", "direction": [0.5, -0.7, 0.5], "color": [0.85, 0.8, 0.72]},
            {"type": "point", "position": [-6.0, 5.0, -6.0], "color": [0.25, 0.28, 0.35]},
        ],
    }


def main():
    scenes = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "scenes")
    with open(os.path.join(scenes, "models", "rock.obj"), "w", newline="\n") as out:
        out.write(rock_obj())
    with open(os.path.join(scenes, "instances_test.ray"), "w", newline="\n") as out:
        json.dump(scene(), out, indent=4)
        out.write("\n")


if __name__ == "__main__":
    main()
