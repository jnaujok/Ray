#!/usr/bin/env python3
"""Puts the features of 3.x and 2.3.1 in scenes/torture_test.ray, in place of
what this put there before: a pillar of old brick (3.3) with a smooth knob cut
from a coarse cage (3.0) on it; an oak stump (3.1 to 3.3) with a mop of limp
hair that pushes itself apart (2.3.1), as fine as the camera sees it, and a
ball that swings into it; and a boulder of layered rock. All are cut as finely as they are
seen (3.2).

    python3 tools/add_surfaces_to_torture.py [output.ray]
"""

import json
import math
import os
import re
import sys

import make_relief_scene as shapes

PATH = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "scenes", "torture_test.ray")
MARK = '        {"name": "surface", '
PIXELS = 2.0


def ball(center, radius, around=16, up=8):
    """A closed ball of triangles, its poles one point each."""
    points = [[center[0], center[1] + radius, center[2]]]
    for j in range(1, up):
        a = math.pi * j / up
        for k in range(around):
            b = 2 * math.pi * k / around
            points.append([center[0] + radius * math.sin(a) * math.cos(b), center[1] + radius * math.cos(a), center[2] + radius * math.sin(a) * math.sin(b)])
    points.append([center[0], center[1] - radius, center[2]])
    last, faces = len(points) - 1, []
    for k in range(around):
        n = (k + 1) % around
        faces.append([0, 1 + n, 1 + k])
        for j in range(up - 2):
            a, b = 1 + j * around, 1 + (j + 1) * around
            faces.append([a + k, a + n, b + n])
            faces.append([a + k, b + n, b + k])
        faces.append([1 + (up - 2) * around + k, 1 + (up - 2) * around + n, last])
    return {"type": "mesh", "vertices": [[round(c, 4) for c in p] for p in points], "faces": faces}


def knob(center, size):
    """A cube with a smaller cube standing on each face: six rounded arms."""
    points, faces = shapes.box([-1.5] * 3, [1.5] * 3, 1.0)
    keep, index, out = [], {}, []
    # The middle square of each side goes out into an arm.
    for face in faces:
        four = [points[n] for n in face]
        middle = [sum(p[a] for p in four) / 4 for a in range(3)]
        axis = max(range(3), key=lambda a: abs(middle[a]))
        if all(abs(middle[a]) < 0.1 for a in range(3) if a != axis):
            far = [[c + (math.copysign(1.6, middle[axis]) if a == axis else 0) for a, c in enumerate(p)] for p in four]
            keep.append(far)
            keep += [[four[n], four[(n + 1) % 4], far[(n + 1) % 4], far[n]] for n in range(4)]
        else:
            keep.append(four)

    def corner(p):
        key = tuple(round(c, 3) for c in p)
        if key not in index:
            index[key] = len(out)
            out.append([round(center[a] + key[a] * size, 4) for a in range(3)])
        return index[key]

    return out, [[corner(p) for p in face] for face in keep]


def main():
    parts = []

    # The pillar, behind at the right.
    parts.append(shapes.relief("old-brick", *shapes.box([8.6, -0.1, 7.8], [10.0, 3.6, 9.2], 0.7), pixels=PIXELS, size=2.2))
    parts.append({"type": "box", "center": [9.3, 3.7, 8.5], "size": [1.7, 0.2, 1.7], "color": [0.6, 0.6, 0.58],
                  "materials": [{"type": "pbr", "roughness": 0.9, "texture": {"preset": "concrete"}}]})
    points, faces = knob([9.3, 4.35, 8.5], 0.18)
    parts.append({"type": "mesh", "vertices": points, "faces": faces, "subdivision": {"size": PIXELS}, "color": [0.8, 0.6, 0.2],
                  "materials": [{"type": "metal", "metal": "copper", "roughness": 0.05}]})

    # The stump, at the left, its top closed by a cut disc.
    middle, top = (-6.75, -0.6), 1.2

    def root(j):
        flare = math.exp(-3.0 * max(j, 0.0))
        return lambda a: 0.52 + flare * (0.13 + 0.1 * math.cos(5 * a + 0.6)) + 0.03 * math.cos(2 * a + j)

    parts.append(shapes.relief("oak-bark", *shapes.tube([([middle[0], h, middle[1]], root(h)) for h in (-0.15, 0.0, 0.2, 0.45, 0.8, top)], 16),
                               linear=False, pixels=PIXELS, size=1.5))
    parts.append({"type": "cylinder", "base": [middle[0], top - 0.12, middle[1]], "top": [middle[0], top - 0.02, middle[1]], "radius": 0.5,
                  "color": [0.7, 0.5, 0.3], "materials": [{"type": "pbr", "roughness": 0.8, "texture": {"preset": "oak"}}]})

    # The mop on it, and the ball that swings into it.
    head = ball([middle[0] - 0.05, top + 0.36, middle[1]], 0.26)
    parts.append(dict(head, color=[0.3, 0.2, 0.15], materials=[{"type": "diffuse", "color": [0.2, 0.12, 0.08]}]))
    parts.append({"type": "fur", "mesh": head, "count": 40000, "detail": "auto", "seed": 7, "length": 0.55, "lengthVariation": 0.12,
                  "width": [0.004, 0.0015], "points": 12, "clump": 0.4, "clumps": 300,
                  "motion": {"stiffness": 0.8, "movers": 300, "push": 1, "thickness": 0.01}, "color": [0.8, 0.5, 0.2],
                  "materials": [{"type": "hair", "melanin": 0.05, "pheomelanin": 0.35}]})
    parts.append({"type": "animated", "interpolation": "linear", "pivot": [0, 0, 0],
                  "objects": [{"type": "sphere", "center": [middle[0] + 0.33, top + 0.2, middle[1] - 0.3], "radius": 0.17, "color": [0.1, 0.3, 0.7],
                               "materials": [{"type": "pbr", "color": [0.08, 0.25, 0.7], "roughness": 0.2}]}],
                  "keys": [{"frame": 0, "move": [0.5, 0, -0.45]}, {"frame": 12, "move": [0, 0, 0]}, {"frame": 24, "move": [0, 0, 0]}]})

    # The boulder, in front at the left.
    parts.append(shapes.relief("layered-rock", *shapes.box([-4.35, -0.2, -10.4], [-3.75, 0.55, -9.9], 0.4), linear=False, pixels=PIXELS, size=0.45))

    lines = [MARK + json.dumps(part)[1:] for part in parts]
    with open(PATH, newline="") as source:
        text = source.read()
    text = re.sub(r",\n" + re.escape(MARK) + "[^\n]*?(?=,?\n)", "", text)
    text, times = re.subn(r"(\n    \],\n    \"lights\")", lambda m: ",\n" + ",\n".join(lines) + m[1], text)
    if times != 1:
        raise SystemExit("can't find the end of the scene's objects")
    json.loads(text)
    out_path = sys.argv[1] if len(sys.argv) > 1 else PATH
    with open(out_path, "w", newline="\n") as out:
        out.write(text)
    print("put", len(parts), "parts in", os.path.normpath(out_path))


if __name__ == "__main__":
    main()
