#!/usr/bin/env python3
"""Writes scenes/relief_test.ray: the presets with a relief (brick, bark, rock),
each naming the same preset for its materials and its displacement, so its
color, roughness and heights line up.

    tools/make_relief_scene.py [size] [grid]

size is the longest triangle edge in pixels (default 3), grid the samples a
pixel along each side (default 2). In meters."""
import json
import math
import os
import sys



def relief(name, vertices, faces, linear=True, pixels=3.0, **placed):
    """A mesh of one preset, cut to that many pixels. placed goes to its color and its heights alike."""
    cut = {"size": pixels}
    if linear:
        cut["scheme"] = "linear"
    shape = {k: placed.pop(k) for k in ("uvMap",) if k in placed}
    named = dict({"preset": name}, **placed)
    mesh = {"type": "mesh", "vertices": [[round(c, 4) for c in v] for v in vertices], "faces": faces,
            "subdivision": cut, "displacement": dict(named), "materials": [dict(named)]}
    mesh.update(shape)
    return mesh


def grid(across, up, at):
    """across by up squares of the points at(u, v), u and v from 0 to 1, seen
    with u to the right and v up."""
    points = [at(i / across, j / up) for j in range(up + 1) for i in range(across + 1)]
    row = across + 1
    return points, [[j * row + i, (j + 1) * row + i, (j + 1) * row + i + 1, j * row + i + 1] for j in range(up) for i in range(across)]


def box(low, high, step):
    """A box of squarish faces about step across, its corners shared."""
    count = [max(1, round((high[a] - low[a]) / step)) for a in range(3)]
    index, points, faces = {}, [], []

    def corner(*c):
        if c not in index:
            index[c] = len(points)
            points.append([low[a] + (high[a] - low[a]) * c[a] / count[a] for a in range(3)])
        return index[c]

    for axis in range(3):
        b, c = (axis + 1) % 3, (axis + 2) % 3
        for side in (0, count[axis]):
            for i in range(count[b]):
                for j in range(count[c]):
                    four = []
                    for di, dj in ((0, 0), (1, 0), (1, 1), (0, 1)):
                        place = [0, 0, 0]
                        place[axis], place[b], place[c] = side, i + di, j + dj
                        four.append(corner(*place))
                    faces.append(four if side else four[::-1])
    return points, faces


def tube(rings, around):
    """An open tube through rings of (center, radius at an angle)."""
    points = []
    for center, radius in rings:
        for k in range(around):
            a = 2 * math.pi * k / around
            r = radius(a) if callable(radius) else radius
            points.append([center[0] + r * math.cos(a), center[1], center[2] + r * math.sin(a)])
    faces = [[j * around + k, (j + 1) * around + k, (j + 1) * around + (k + 1) % around, j * around + (k + 1) % around]
             for j in range(len(rings) - 1) for k in range(around)]
    return points, faces


def main():
    size = float(sys.argv[1]) if len(sys.argv) > 1 else 3.0
    count = int(sys.argv[2]) if len(sys.argv) > 2 else 2

    def shape(name, vertices, faces, **more):
        return relief(name, vertices, faces, pixels=size, **more)

    objects = []

    # The ground: cobbles, with dry earth beside them.
    objects.append(shape("cobblestone", *grid(6, 10, lambda u, v: [-1.5 + 2.7 * u, 0.0, 5.5 * v - 0.6])))
    objects.append(shape("cracked-earth", *grid(6, 8, lambda u, v: [1.2 + 3.6 * u, -0.01, 5.5 * v - 0.6])))

    # An old brick wall that turns a corner, with a stone coping.
    objects.append(shape("old-brick", *box([-2.1, -0.1, 1.2], [-1.5, 1.25, 4.6], 0.6)))
    objects.append(shape("old-brick", *box([-1.5, -0.1, 4.0], [0.55, 1.25, 4.6], 0.6)))
    for low, high in (([-2.17, 1.25, 1.13], [-1.43, 1.36, 4.67]), ([-1.43, 1.25, 3.93], [0.62, 1.36, 4.67])):
        objects.append({"type": "box", "center": [(a + b) / 2 for a, b in zip(low, high)], "size": [b - a for a, b in zip(low, high)],
                        "materials": [{"type": "pbr", "roughness": 0.9, "texture": {"preset": "concrete"}}]})

    # A round well of new brick: its courses follow its surface coordinates.
    ROUND, TALL = 2 * math.pi * 0.42, 0.62
    objects.append(shape("red-brick", *tube([([-0.55, TALL * j / 3 , 2.75], 0.42) for j in range(4)], 12), linear=False, solid=False,
                          uvMap={"type": "cylindrical", "scale": [0.225 * round(ROUND / 0.225), TALL]}))
    objects.append({"type": "cylinder", "base": [-0.55, 0.62, 2.75], "top": [-0.55, 0.70, 2.75], "radius": 0.47,
                    "materials": [{"type": "pbr", "roughness": 0.9, "texture": {"preset": "concrete"}}]})

    # An oak with roots, and a pine behind it.

    def root(j):
        flare = math.exp(-3.2 * max(j, 0.0))
        return lambda a: 0.31 + flare * (0.16 + 0.13 * math.cos(5 * a + 0.6)) + 0.03 * math.cos(2 * a + j)

    HEIGHTS = (-0.15, 0.0, 0.15, 0.35, 0.65, 1.0, 1.4, 1.8, 2.2, 2.6, 3.0)
    objects.append(shape("oak-bark", *tube([([1.75 + 0.05 * h * h * 0.5, h, 2.1], root(h)) for h in HEIGHTS], 20), linear=False))
    objects.append(shape("pine-bark", *tube([([3.15, 0.3 * j - 0.1, 3.3], 0.24 - 0.006 * j) for j in range(12)], 10), linear=False))

    # A cliff of layered rock behind, and a boulder in front.
    objects.append(shape("layered-rock", *grid(14, 7, lambda u, v: [0.2 + 5.2 * u, 2.9 * v - 0.2,
                                                                     5.4 - 0.7 * math.sin(3.0 * u) + 0.45 * v]), size=1.6))
    objects.append(shape("rough-rock", *box([0.35, -0.12, 0.72], [0.95, 0.36, 1.15], 0.3), linear=False, size=0.7))

    # A field wall along the left edge, in front.
    objects.append(shape("fieldstone", *box([-1.75, -0.1, 0.1], [-1.2, 0.5, 1.15], 0.5), size=0.75))

    scene = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 320, "imageHeight": 200, "colorDepth": 8, "maximumDepth": 4, "depthThreshold": 0.01,
                     "imageFile": "relief_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [0.3, 1.3, -2.4], "lookAt": [0.45, 0.82, 2.4], "up": [0, 1, 0], "verticalAngle": 38, "aspectRatio": 1.6,
                   "sampler": {"type": "stratified", "grid": count, "seed": 0},
                   "colorModel": "srgb"},
        "background": [0.0, 0.0, 0.0],
        "environment": {"type": "sky", "zenith": [0.1, 0.17, 0.34], "horizon": [0.3, 0.36, 0.42], "ground": [0.05, 0.05, 0.05], "exponent": 1.0, "samples": 4},
        "lights": [{"type": "sphereLight", "position": [-9.0, 11.0, -7.0], "color": [1.5, 1.36, 1.12], "radius": 0.5, "samples": 1}],
        "objects": objects,
    }
    path = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "scenes", "relief_test.ray")
    with open(path, "w") as out:
        json.dump(scene, out, indent=1)
        out.write("\n")
    print("wrote", path)


if __name__ == "__main__":
    main()
