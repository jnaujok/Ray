#!/usr/bin/env python3
"""Writes scenes/monster_test.ray, the furry monster of 1.8.6, and the pictures
its groom is painted in, scenes/textures/mosswick_*.png.

Mosswick is Ray's own: a bog creature, round and low, with arms that reach the
ground, its eyes on furry stalks and a long tail with a tuft. Its long, mossy
coat, its cream face and front, and its rust stripes all come from two small
pictures wrapped round its body: one the hairs' length, how thickly they grow
and how they clump (its red, green and blue), one their color. The coat hangs, and a light wind blows it. Its feet
and stalks have short fur.

    python3 tools/make_monster.py              the test scene
    python3 tools/make_monster.py hero.ray     the gallery's picture: four times
                                               the hairs, 1200x960 (render it from
                                               a folder with the textures in it)

placed() makes a smaller one, as tools/add_monster_to_torture.py puts on the
torture test's arch.
"""

import json
import math
import os
import re
import struct
import sys
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SCENES = os.path.join(HERE, "..", "scenes")

MOSS, CREAM, RUST = (0.13, 0.17, 0.03), (0.86, 0.52, 0.19), (0.42, 0.1, 0.015)
FRONT = 0.75            # the body's u that faces the camera


def smooth(low, high, x):
    t = min(1.0, max(0.0, (x - low) / (high - low)))
    return t * t * (3.0 - (2.0 * t))


def mix(a, b, t):
    return tuple(p + ((q - p) * t) for p, q in zip(a, b))


def unit(v):
    long = math.sqrt(sum(c * c for c in v)) or 1.0
    return [c / long for c in v]


def settled(v):
    """A unit vector in the six digits Ray saves, that stays the same six when
    Ray reads it and makes it a unit vector again: none of its numbers may be
    near the edge between two roundings, so it is nudged until none is."""
    for nudge in range(200):
        now = [float("%.6g" % c) for c in unit([v[0] + (nudge * 3.1e-6), v[1] - (nudge * 1.7e-6), v[2] + (nudge * 2.3e-6)])]
        exact = unit(now)
        if all(float("%.6g" % (c * near)) == n for c, n in zip(exact, now) for near in (1.0 - 1e-7, 1.0, 1.0 + 1e-7)):
            return now
    raise SystemExit("a normal that won't settle: %s" % v)


def cross(a, b):
    return [(a[1] * b[2]) - (a[2] * b[1]), (a[2] * b[0]) - (a[0] * b[2]), (a[0] * b[1]) - (a[1] * b[0])]


def spline(points, t):
    """A Catmull-Rom curve through points of any size, t from 0 to 1."""
    at = min(len(points) - 1.000001, max(0.0, t * (len(points) - 1)))
    n, f = int(at), at - int(at)
    p = [points[min(len(points) - 1, max(0, n + k))] for k in (-1, 0, 1, 2)]
    return [0.5 * ((2 * b) + ((c - a) * f) + (((2 * a) - (5 * b) + (4 * c) - d) * f * f) + (((3 * b) - a - (3 * c) + d) * f * f * f))
            for a, b, c, d in zip(*p)]


def make_tube(path, around, along, across=(1.0, 0.0, 0.0)):
    """A closed, round-ended mesh along a path of [x, y, z, radius], from its
    top to its bottom, with u round it and v from 1 at the top to 0."""
    vertices, uvs, faces, normals = [], [], [], []
    rings = []
    for j in range(along + 1):
        # Rings crowd together at the ends, which are round.
        t = 0.5 - (0.5 * math.cos(math.pi * j / along))
        rings.append(spline(path, t))
    for j, ring in enumerate(rings):
        before, after = rings[max(0, j - 1)], rings[min(along, j + 1)]
        up = unit([a - b for a, b in zip(before[:3], after[:3])])
        side = unit([c - (up[n] * sum(p * q for p, q in zip(up, across))) for n, c in enumerate(across)])
        deep = cross(side, up)
        radius = max(0.0, ring[3]) if 0 < j < along else 0.0
        for i in range(around + 1):
            turn = 2.0 * math.pi * i / around
            vertices.append([ring[c] + (radius * ((side[c] * math.cos(turn)) + (deep[c] * math.sin(turn)))) for c in range(3)])
            uvs.append([round(i / around, 4), round(1.0 - (j / along), 4)])
    for j in range(along):
        for i in range(around):
            a = (j * (around + 1)) + i
            b = a + around + 1
            if j > 0:
                faces.append([a, a + 1, b + 1])
            if j < along - 1:
                faces.append([a, b + 1, b])
    for j in range(along + 1):
        for i in range(around + 1):
            def at(jj, ii):
                return vertices[(min(along, max(0, jj)) * (around + 1)) + (ii % around)]
            if j in (0, along):
                normal = unit([p - q for p, q in zip(rings[j][:3], rings[1 if j == 0 else along - 1][:3])])
            else:
                normal = unit(cross([p - q for p, q in zip(at(j, i + 1), at(j, i - 1))], [p - q for p, q in zip(at(j + 1, i), at(j - 1, i))]))
                if sum(n * (p - q) for n, p, q in zip(normal, at(j, i), rings[j][:3])) < 0.0:
                    normal = [-c for c in normal]
            normals.append(settled(normal))
    return {"type": "mesh", "vertices": [[round(c, 4) for c in v] for v in vertices], "faces": faces, "uvs": uvs, "normals": normals}


def png(name, size, pixel):
    rows = b"".join(b"\0" + bytes(int(round(255.0 * min(1.0, max(0.0, c)))) for x in range(size) for c in pixel((x + 0.5) / size, 1.0 - ((y + 0.5) / size)))
                    for y in range(size))

    def chunk(kind, data):
        return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data))

    path = os.path.join(SCENES, "textures", name)
    with open(path, "wb") as out:
        out.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", size, size, 8, 2, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(rows, 9)) +
                  chunk(b"IEND", b""))
    print("wrote", os.path.normpath(path))


# The body: round and heavy at the bottom, narrower at the crown.
BODY = [[0, 2.72, 0.0, 0.0], [0, 2.68, -0.02, 0.42], [0, 2.42, -0.06, 0.72], [0, 1.95, -0.05, 0.95], [0, 1.35, 0.0, 1.16], [0, 0.8, 0.04, 1.2],
        [0, 0.38, 0.05, 0.95], [0, 0.22, 0.05, 0.5], [0, 0.18, 0.05, 0.0]]


def face(u, v):
    """0 on the coat, 1 in the middle of the face."""
    across, up = (u - FRONT) / 0.15, (v - 0.655) / 0.115
    return 1.0 - smooth(0.7, 1.15, math.sqrt((across * across) + (up * up)))


def front(u, v):
    across = abs(u - FRONT) / (0.13 + (0.05 * math.sin(v * 9.0)))
    return (1.0 - smooth(0.75, 1.1, across)) * (1.0 - smooth(0.5, 0.6, v))


def groom(u, v):
    """Red: the length, as a share of the longest. Green: how thickly. Blue:
    how far drawn into clumps."""
    long = 0.62 + (0.38 * smooth(0.85, 0.45, v))
    long = long + ((0.16 - long) * face(u, v))
    mouth = math.hypot((u - FRONT) / 0.075, (v - 0.572) / 0.012)
    nose = math.hypot((u - FRONT) / 0.03, (v - 0.632) / 0.02)
    bare = min(smooth(0.75, 1.0, mouth), smooth(0.75, 1.0, nose))
    return long, bare, 0.8 - (0.7 * face(u, v))


def coat(u, v):
    color = MOSS
    # Rust stripes over the back and sides, that waver and taper to the front.
    behind = smooth(0.1, 0.19, min(abs(u - FRONT), 1.0 - abs(u - FRONT)))
    wave = math.sin((v * 44.0) + (1.3 * math.sin(u * 4.0 * math.pi)))
    color = mix(color, RUST, behind * smooth(0.25, 0.6, wave) * smooth(0.12, 0.25, v))
    color = mix(color, CREAM, max(face(u, v), front(u, v)))
    return color


def paler(color):
    """The color for the torture test, whose lights are dim and whose colors
    are shown as they are (its "clip" color model)."""
    return tuple(round(c ** 0.5, 3) for c in color)


def picture(name, channel=None, scale=None):
    texture = {"texture": {"type": "image", "file": "textures/" + name}}
    if channel:
        texture["channel"] = channel
    if scale is not None:
        texture["scale"] = scale
    return texture


GRAY = [0.5, 0.5, 0.5]


def furry(mesh, skin, fur, hair, motion=None):
    """A mesh and the fur on it."""
    grown = dict({"type": "fur", "mesh": mesh}, **fur)
    if motion:
        grown["motion"] = motion
    return [dict(mesh, color=GRAY, materials=[{"type": "diffuse", "color": skin}]),
            dict(grown, color=GRAY, materials=[dict({"type": "hair", "roughness": 0.35, "roughnessAround": 0.4}, **hair)])]


def mosswick(more=1.0, fine=1.0):
    """The monster, standing at the origin and facing -z, 3.3 high. more: how
    many times the hairs, each as much thinner by the square root. fine: how
    many times the faces round and along each part."""
    thin = 1.0 / math.sqrt(more)

    def tube(path, around, along, across=(1.0, 0.0, 0.0)):
        return make_tube(path, max(8, round(around * fine)), max(6, round(along * fine)), across)

    def width(root, tip):
        return [round(root * thin, 5), round(tip * thin, 5)]

    wind = {"wind": [-4.5, 0, 1.5], "gust": 0.6, "gustScale": 0.8, "drag": 5, "stiffness": 9, "movers": 400}
    dark = [0.1, 0.08, 0.04]
    objects = furry(tube(BODY, 40, 30), picture("mosswick_coat.png", scale=0.45),
                    {"count": int(60000 * more), "density": picture("mosswick_groom.png", "green"), "length": picture("mosswick_groom.png", "red", 0.62),
                     "lengthVariation": 0.35, "width": width(0.009, 0.002), "points": 9, "comb": [0, -1, -0.12], "lay": 0.72, "stray": 0.1,
                     "clump": picture("mosswick_groom.png", "blue"), "clumps": 1300, "clumpShape": 1.3, "frizz": 0.012, "coords": "skin", "seed": 1},
                    {"color": picture("mosswick_coat.png")}, wind)
    for side in (-1, 1):
        # Arms that hang to the ground, and hands turned forward.
        arm = [[side * 0.62, 2.1, -0.02, 0.0], [side * 0.8, 2.02, -0.04, 0.22], [side * 1.18, 1.62, -0.12, 0.25], [side * 1.45, 1.0, -0.3, 0.22],
               [side * 1.45, 0.45, -0.55, 0.23], [side * 1.4, 0.2, -0.8, 0.2], [side * 1.38, 0.14, -0.98, 0.0]]
        objects += furry(tube(arm, 18, 26, (0, 0, 1)), dark,
                         {"count": int(15000 * more), "length": 0.42, "lengthVariation": 0.4, "width": width(0.009, 0.002), "points": 8,
                          "comb": [0, -1, 0], "lay": 0.75, "clump": 0.75, "clumps": 420, "frizz": 0.012, "seed": 3 + side},
                         {"color": list(MOSS)}, wind)
        # Feet, with claws.
        foot = [[side * 0.55, 0.26, 0.1, 0.0], [side * 0.56, 0.27, 0.0, 0.2], [side * 0.6, 0.25, -0.55, 0.3], [side * 0.64, 0.2, -1.05, 0.24],
                [side * 0.65, 0.17, -1.22, 0.0]]
        objects += furry(tube(foot, 20, 16, (1, 0, 0)), dark,
                         {"count": int(9000 * more), "length": 0.12, "width": width(0.008, 0.002), "comb": [0, -0.25, -1], "lay": 0.75, "stray": 0.2,
                          "clump": 0.3, "seed": 6 + side},
                         {"color": list(RUST)})
        for toe in (-1, 0, 1):
            x = side * 0.64 + (0.15 * toe)
            objects.append({"type": "cone", "base": [round(x, 3), 0.13, -1.2 + (0.04 * abs(toe))], "top": [round(x + (0.03 * toe), 3), 0.03, -1.45 + (0.05 * abs(toe))],
                            "baseRadius": 0.055, "color": GRAY, "materials": [{"type": "layered", "coat": {"roughness": 0.15}, "base": [{"type": "diffuse", "color": [0.7, 0.62, 0.45]}]}]})
        # Eyes on stalks.
        stalk = [[side * 0.5, 3.12, -0.32, 0.0], [side * 0.49, 3.08, -0.31, 0.15], [side * 0.42, 2.85, -0.24, 0.12], [side * 0.3, 2.55, -0.16, 0.15], [side * 0.26, 2.42, -0.1, 0.0]]
        objects += furry(tube(stalk, 14, 14), dark,
                         {"count": int(5000 * more), "length": 0.11, "width": width(0.007, 0.002), "comb": [0, -1, 0.3], "lay": 0.6, "stray": 0.25, "seed": 9 + side},
                         {"color": list(MOSS)})
        eye = [side * 0.52, 3.13, -0.42]
        look = unit([-side * 0.12, -0.12, -1.0])

        def out(distance):
            return [round(e + (distance * d), 4) for e, d in zip(eye, look)]

        glossy = {"roughness": 0.02}
        for center, radius, color in ((eye, 0.2, [0.85, 0.82, 0.72]), (out(0.078), 0.14, [0.85, 0.36, 0.03]), (out(0.14), 0.0845, [0.01, 0.008, 0.008])):
            objects.append({"type": "sphere", "center": [round(c, 4) for c in center], "radius": radius, "color": GRAY,
                            "materials": [{"type": "layered", "coat": glossy, "base": [{"type": "diffuse", "color": color}]}]})
    # A tail that comes round its side, with a tuft.
    tail = [[0.5, 0.5, 0.7, 0.0], [0.7, 0.45, 0.95, 0.2], [1.5, 0.35, 1.2, 0.17], [2.15, 0.62, 0.75, 0.13], [2.3, 1.2, 0.45, 0.1], [2.1, 1.62, 0.35, 0.08], [2.0, 1.72, 0.32, 0.0]]
    objects += furry(tube(tail, 14, 30, (0, 1, 0.1)), dark,
                     {"count": int(12000 * more), "length": 0.2, "width": width(0.008, 0.002), "comb": [0.3, -1, 0], "lay": 0.6, "stray": 0.2, "clump": 0.5, "seed": 12},
                     {"color": list(MOSS)}, wind)
    tuft = [[1.92, 1.86, 0.3, 0.0], [1.95, 1.82, 0.31, 0.08], [2.04, 1.68, 0.34, 0.1], [2.07, 1.6, 0.35, 0.0]]
    objects += furry(tube(tuft, 12, 8, (0, 0, 1)), dark,
                     {"count": int(5000 * more), "length": 0.5, "lengthVariation": 0.4, "width": width(0.008, 0.002), "points": 8, "comb": [-0.6, 0.6, 0], "lay": 0.4,
                      "stray": 0.25, "clump": 0.6, "clumps": 60, "seed": 13},
                     {"color": list(RUST)}, dict(wind, stiffness=6))
    # A nose, and a wide smile with two teeth that stick up out of it.
    objects.append({"type": "sphere", "center": [0.0, 2.13, -0.98], "radius": 0.13, "color": GRAY,
                    "materials": [{"type": "layered", "coat": {"roughness": 0.12}, "base": [{"type": "diffuse", "color": [0.09, 0.03, 0.05]}]}]})
    smile = []
    for n in range(9):
        turn = (n - 4) / 4.0
        smile.append([round(0.5 * turn, 4), round(1.79 + (0.13 * turn * turn), 4), round(-1.075 + (0.15 * turn * turn), 4), round(0.075 - (0.05 * turn * turn), 4)])
    objects.append({"type": "curves", "strands": [smile], "color": GRAY, "materials": [{"type": "layered", "coat": {"roughness": 0.2}, "base": [{"type": "diffuse", "color": [0.12, 0.02, 0.02]}]}]})
    for side in (-1, 1):
        objects.append({"type": "cone", "base": [side * 0.24, 1.79, -1.085], "top": [side * 0.25, 1.98, -1.12], "baseRadius": 0.055, "color": GRAY,
                        "materials": [{"type": "layered", "coat": {"roughness": 0.1}, "base": [{"type": "diffuse", "color": [0.85, 0.8, 0.65]}]}]})
    return objects


def placed(objects, by, at):
    """The monster made by times as large, standing at at."""
    def point(p):
        return [round((c * by) + a, 4) for c, a in zip(p, at)]

    for o in objects:
        for mesh in (o, o.get("mesh", {})):
            if "vertices" in mesh:
                mesh["vertices"] = [point(v) for v in mesh["vertices"]]
        for key in ("center", "base", "top"):
            if key in o:
                o[key] = point(o[key])
        for key in ("radius", "baseRadius", "frizz"):
            if key in o:
                o[key] = round(o[key] * by, 5)
        if "strands" in o:
            o["strands"] = [[point(p[:3]) + [round(p[3] * by, 5)] for p in strand] for strand in o["strands"]]
        if o["type"] == "fur":
            o["width"] = [round(w * by, 6) for w in o["width"]]
            if isinstance(o["length"], dict):
                o["length"] = dict(o["length"], scale=round(o["length"]["scale"] * by, 5))
            else:
                o["length"] = round(o["length"] * by, 5)
            if "motion" in o:
                o["motion"] = dict(o["motion"], gustScale=round(o["motion"]["gustScale"] * by, 4))
    return objects


def scene(objects, name, width, height, grid):
    result = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8, "maximumDepth": 40, "depthThreshold": 0.001,
                     "integrator": {"method": "path", "bounces": 12, "roulette": 4}},
        "background": [0.0, 0.0, 0.0],
        "environment": {"type": "sky", "zenith": [0.3, 0.42, 0.62], "horizon": [0.75, 0.7, 0.6], "ground": [0.16, 0.15, 0.1], "samples": 1},
        "camera": {"position": [-2.6, 2.1, -9.4], "lookAt": [0.2, 1.55, 0.0], "up": [0.0, 1.0, 0.0], "verticalAngle": 27.0, "horizontalAngle": 33.0,
                   "aspectRatio": round(width / height, 4), "sampler": {"type": "stratified", "grid": grid}, "colorModel": "srgb"},
        "objects": [{"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": GRAY,
                     "materials": [{"type": "diffuse", "color": {"texture": {"type": "noise", "scale": 0.7, "colors": [[0.2, 0.17, 0.1], [0.32, 0.3, 0.17]]}}}]}] + objects,
        "lights": [{"type": "sphereLight", "position": [-6.0, 8.0, -7.0], "radius": 1.0, "color": [1.0, 0.92, 0.78]},
                   {"type": "sphereLight", "position": [5.0, 5.5, 6.0], "radius": 0.7, "color": [0.9, 0.85, 0.75]}],
    }
    text = json.dumps(result, indent=2)
    # Points and faces on a line each, so the file stays short.
    text = re.sub(r"\[\s+(-?[\d.e-]+(?:,\s+-?[\d.e-]+)+)\s+\]", lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", text)
    text = re.sub(r"\[\s+((?:\[[^\[\]]*\],?\s+)+)\]", lambda m: "[" + re.sub(r"\s*\n\s*", " ", m[1]).strip() + "]", text)
    path = name if name.endswith(".ray") else os.path.join(SCENES, name + ".ray")
    with open(path, "w", newline="\n") as out:
        out.write(text + "\n")
    print("wrote", os.path.normpath(path))


def main():
    if len(sys.argv) > 1:
        scene(mosswick(4.0), sys.argv[1], 1200, 960, 8)
        return
    png("mosswick_groom.png", 128, groom)
    png("mosswick_coat.png", 128, coat)
    png("mosswick_coat_pale.png", 128, lambda u, v: paler(coat(u, v)))
    scene(mosswick(), "monster_test", 240, 192, 4)


if __name__ == "__main__":
    main()
