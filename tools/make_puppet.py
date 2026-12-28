#!/usr/bin/env python3
"""Write scenes/models/puppet.glb, a wooden puppet's head whose face moves by
morph targets (2.0.1), and scenes/face_test.ray, which shows six of its faces.

    make_puppet.py

The head is one mesh of six primitives (the wood, the brows, the eyelids, the
whites, the irises and the pupils), about 2.4 units tall and facing +z. Its
targets are named in the file, as Blender and most others name them:

  - jawOpen, smile, frown, browsUp, blink

A target's moves are sparse accessors, or nothing at all where a primitive
doesn't move. The mesh starts with a slight smile (0.15). One animation, Talk
(2 s, linear keys), moves the jaw, the smile, the brows and the lids.

Needs numpy; the file comes out the same every time, so it can be checked in
and made again.
"""
import json
import math
import os
import struct

import numpy as np

from make_mannequin import Binary, SCENES, skin

STEP = 0.05
TARGETS = ["jawOpen", "smile", "frown", "browsUp", "blink"]
MOUTH = np.array([0.0, -0.47, 0.80])
HINGE = np.array([0.0, -0.12, -0.05])       # the jaw turns about x here
EYE, EYE_RADIUS = np.array([0.31, 0.17, 0.66]), 0.215


def join(a, b, k):
    h = np.maximum(k - np.abs(a - b), 0.0) / k
    return np.minimum(a, b) - h * h * k / 4.0


def cut(a, b, k):
    return -join(-a, b, k)


def ellipsoid(p, middle, radii):
    q = p - np.array(middle)
    radii = np.array(radii)
    a = np.linalg.norm(q / radii, axis=1)
    b = np.linalg.norm(q / (radii * radii), axis=1)
    return a * (a - 1.0) / np.maximum(b, 1e-9)


def cone(p, a, b, ra, rb):
    a, b = np.array(a, float), np.array(b, float)
    along = b - a
    t = np.clip(((p - a) @ along) / (along @ along), 0.0, 1.0)
    return np.linalg.norm(p - (a + t[:, None] * along), axis=1) - (ra + (rb - ra) * t)


def head(p):
    q = np.abs(p * [1.0, 0.0, 0.0]) + p * [0.0, 1.0, 1.0]       # both sides alike
    d = ellipsoid(p, (0.0, 0.22, 0.0), (0.80, 0.92, 0.84))
    d = join(d, ellipsoid(p, (0.0, -0.50, 0.30), (0.52, 0.42, 0.50)), 0.30)
    d = join(d, ellipsoid(q, (0.42, -0.18, 0.56), (0.24, 0.22, 0.20)), 0.16)
    d = join(d, cone(p, (0.0, -0.70, -0.08), (0.0, -1.25, -0.12), 0.30, 0.34), 0.14)
    d = cut(d, np.linalg.norm(q - (EYE + [0.0, 0.0, 0.12]), axis=1) - 0.27, 0.07)
    d = join(d, cone(p, (0.0, 0.10, 0.80), (0.0, -0.14, 0.99), 0.07, 0.135), 0.07)
    d = join(d, ellipsoid(q, (0.83, 0.05, -0.02), (0.09, 0.22, 0.15)), 0.05)
    # Lips, and the mouth between them.
    d = join(d, ellipsoid(p, (0.0, -0.385, 0.765), (0.30, 0.055, 0.08)), 0.06)
    d = join(d, ellipsoid(p, (0.0, -0.555, 0.745), (0.26, 0.060, 0.09)), 0.06)
    return cut(d, ellipsoid(p, (0.0, -0.47, 0.62), (0.36, 0.055, 0.42)), 0.02)


def smooth(t):
    t = np.clip(t, 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def near(p, middle, width):
    return np.exp(-(((p - np.array(middle)) / width) ** 2).sum(axis=1))


def turned(p, share, degrees):
    """The points turned about the jaw's hinge (down in front), each by its share."""
    a = np.radians(degrees) * share
    y, z = p[:, 1] - HINGE[1], p[:, 2] - HINGE[2]
    return np.stack([p[:, 0], HINGE[1] + y * np.cos(a) - z * np.sin(a), HINGE[2] + z * np.cos(a) + y * np.sin(a)], axis=1)


def jaw_share(p):
    # The lips part sharply; past the mouth's corners, and behind it, the skin stretches.
    beyond = np.maximum(smooth((np.abs(p[:, 0]) - 0.355) / 0.25), smooth((0.21 - p[:, 2]) / 0.25))
    blend = 0.004 + 0.26 * beyond
    below = smooth(0.5 - (p[:, 1] - MOUTH[1]) / (2.0 * blend))
    return below * smooth((p[:, 2] + 0.10) / 0.45) * smooth((p[:, 1] + 1.12) / 0.22)


def moved(p, target):
    out = p.copy()
    side = np.sign(p[:, 0])
    corner = near(np.abs(p * [1, 0, 0]) + p * [0, 1, 1], (0.36, MOUTH[1], 0.72), 0.19)
    middle = near(p, (0.0, MOUTH[1], 0.85), 0.20)
    if target == "jawOpen":
        return turned(p, jaw_share(p), 17.0)
    if target == "smile":
        cheek = near(np.abs(p * [1, 0, 0]) + p * [0, 1, 1], (0.46, -0.17, 0.66), 0.17)
        out[:, 0] += side * (0.10 * corner + 0.02 * cheek)
        out[:, 1] += 0.17 * corner + 0.05 * cheek - 0.035 * middle
        out[:, 2] += -0.05 * corner + 0.05 * cheek
    if target == "frown":
        out[:, 0] += side * 0.02 * corner
        out[:, 1] += -0.17 * corner + 0.055 * middle
    return out


def face_normals(points, faces):
    a, b, c = points[faces[:, 0]], points[faces[:, 1]], points[faces[:, 2]]
    each = np.cross(b - a, c - a)
    out = np.zeros_like(points)
    for corner in range(3):
        np.add.at(out, faces[:, corner], each)
    return out / np.maximum(np.linalg.norm(out, axis=1), 1e-12)[:, None]


def grid_faces(rows, columns, first=0):
    faces = []
    for i in range(rows - 1):
        for j in range(columns - 1):
            a = first + i * columns + j
            faces += [(a, a + 1, a + columns), (a + 1, a + columns + 1, a + columns)]
    return faces


def outward(points, normals, faces):
    """The faces turned, where they must be, to be counterclockwise from outside."""
    each = np.cross(points[faces[:, 1]] - points[faces[:, 0]], points[faces[:, 2]] - points[faces[:, 0]])
    away = (each * normals[faces].sum(axis=1)).sum(axis=1)
    flipped = np.where((away < 0.0)[:, None], faces[:, ::-1], faces)
    area = np.linalg.norm(each, axis=1)
    return flipped[area > 1e-10]


def lids():
    """Two quarter shells over the eyes, and where a blink takes them."""
    rows, columns, thick = 10, 19, 0.016
    points, normals, shut, shut_normals, faces = [], [], [], [], []

    def shell(radius, face, high, low):
        for i in range(rows):
            up = math.radians(high + (low - high) * i / (rows - 1))
            for j in range(columns):
                across = math.pi * (j / (columns - 1) - 0.5)
                n = np.array([math.sin(across), math.cos(across) * math.sin(up), math.cos(across) * math.cos(up)])
                yield middle + radius * n, face * n

    for sign in (1.0, -1.0):
        middle = EYE * [sign, 1.0, 1.0]
        for radius, face in ((EYE_RADIUS + 0.012 + thick, 1.0), (EYE_RADIUS + 0.012, -1.0)):
            first = len(points)
            for (p, n), (q, m) in zip(shell(radius, face, 125.0, 38.0), shell(radius, face, 125.0, -42.0)):
                points.append(p), normals.append(n), shut.append(q), shut_normals.append(m)
            faces += grid_faces(rows, columns, first)
        # The edge between the two shells.
        first = len(points)
        for radius in (EYE_RADIUS + 0.012 + thick, EYE_RADIUS + 0.012):
            for table, table_normals, low in ((points, normals, 38.0), (shut, shut_normals, -42.0)):
                up = math.radians(low)
                for j in range(columns):
                    across = math.pi * (j / (columns - 1) - 0.5)
                    n = np.array([math.sin(across), math.cos(across) * math.sin(up), math.cos(across) * math.cos(up)])
                    table.append(middle + radius * n)
                    table_normals.append(np.array([0.0, -math.cos(up), math.sin(up)]))
        faces += grid_faces(2, columns, first)
    points, normals = np.array(points), np.array(normals)
    return points, normals, outward(points, normals, np.array(faces)), np.array(shut), np.array(shut_normals)


def ball_cap(radius, degrees, rows, columns):
    """A cap of both eyeballs, facing a little inwards and forwards."""
    points, normals, faces = [], [], []
    for sign in (1.0, -1.0):
        middle, first = EYE * [sign, 1.0, 1.0], len(points)
        for i in range(rows):
            a = math.radians(degrees) * i / (rows - 1)
            for j in range(columns):
                b = 2.0 * math.pi * j / (columns - 1)
                n = np.array([math.sin(a) * math.cos(b), math.sin(a) * math.sin(b), math.cos(a)])
                normals.append(n)
                points.append(middle + radius * n)
        faces += grid_faces(rows, columns, first)
    points, normals = np.array(points), np.array(normals)
    return points, normals, outward(points, normals, np.array(faces))


def brow_field(p):
    q = np.abs(p * [1.0, 0.0, 0.0]) + p * [0.0, 1.0, 1.0]
    return join(cone(q, (0.15, 0.475, 0.825), (0.33, 0.535, 0.765), 0.042, 0.050), cone(q, (0.33, 0.535, 0.765), (0.52, 0.465, 0.64), 0.050, 0.026), 0.03)


def parts():
    """Each primitive: its material, points, normals, faces and what each target makes of them."""
    out = []
    points, normals, faces = skin(head, (-1.05, -1.58, -1.0), (1.05, 1.30, 1.25), STEP)
    base = face_normals(points, faces)
    targets = {}
    for name in ("jawOpen", "smile", "frown"):
        there = moved(points, name)
        targets[name] = (there - points, face_normals(there, faces) - base)
    out.append(("wood", points, normals, faces, targets))

    points, normals, faces = skin(brow_field, (-0.70, 0.35, 0.45), (0.70, 0.70, 1.0), 0.026)
    there = points + [0.0, 0.15, -0.035]
    out.append(("brows", points, normals, faces, {"browsUp": (there - points, np.zeros_like(points)),
                                                  "frown": (np.stack([0.0 * points[:, 0], 0.13 * (0.36 - np.abs(points[:, 0])), 0.0 * points[:, 0]], axis=1),
                                                            np.zeros_like(points))}))
    points, normals, faces, shut, shut_normals = lids()
    out.append(("lids", points, normals, faces, {"blink": (shut - points, shut_normals - normals)}))
    out.append(("whites",) + ball_cap(EYE_RADIUS, 180.0, 17, 25) + ({},))
    out.append(("irises",) + ball_cap(EYE_RADIUS + 0.004, 27.0, 5, 25) + ({},))
    out.append(("pupils",) + ball_cap(EYE_RADIUS + 0.007, 12.0, 4, 25) + ({},))
    return out


class Sparse(Binary):
    def moves(self, values):
        """An accessor of moves: only the points that move, or nothing when none does."""
        values = np.round(np.asarray(values), 5).astype("<f4") + 0.0
        accessor = {"componentType": 5126, "count": len(values), "type": "VEC3",
                    "min": [float(v) for v in values.min(axis=0)], "max": [float(v) for v in values.max(axis=0)]}
        which = np.flatnonzero(np.abs(values).max(axis=1) > 0.0)
        if len(which) > 0:
            indices, there = self.add(which, 5123, "SCALAR"), self.add(values[which], 5126, "VEC3")
            views = [self.accessors[k]["bufferView"] for k in (indices, there)]
            del self.accessors[-2:]
            accessor["sparse"] = {"count": len(which), "indices": {"bufferView": views[0], "componentType": 5123}, "values": {"bufferView": views[1]}}
        self.accessors.append(accessor)
        return len(self.accessors) - 1


MATERIALS = {
    "wood": ([0.60, 0.38, 0.20, 1.0], 0.4), "brows": ([0.10, 0.045, 0.02, 1.0], 0.6), "lids": ([0.36, 0.17, 0.08, 1.0], 0.4),
    "whites": ([0.80, 0.78, 0.72, 1.0], 0.15), "irises": ([0.05, 0.22, 0.30, 1.0], 0.12), "pupils": ([0.008, 0.008, 0.01, 1.0], 0.1),
}


def model():
    binary, primitives = Sparse(), []
    for material, points, normals, faces, targets in parts():
        moving = []
        for name in TARGETS:
            places, turns = targets.get(name, (np.zeros_like(points), np.zeros_like(points)))
            moving.append({"POSITION": binary.moves(places), "NORMAL": binary.moves(turns)})
        print("%s: %d points, %d triangles" % (material, len(points), len(faces)))
        primitives.append({
            "attributes": {"POSITION": binary.add(np.round(points, 5), 5126, "VEC3", 34962, limits=True),
                           "NORMAL": binary.add(np.round(normals, 5), 5126, "VEC3", 34962)},
            "indices": binary.add(faces.reshape(-1), 5123, "SCALAR", 34963),
            "material": list(MATERIALS).index(material),
            "targets": moving,
        })
    # Talk: jawOpen, smile, frown, browsUp, blink at each key.
    keys = [(0.0, 0.0, 0.15, 0, 0.0, 0), (0.2, 0.7, 0.15, 0, 0.3, 0), (0.4, 0.15, 0.2, 0, 0.5, 0), (0.6, 0.9, 0.2, 0, 0.8, 0),
            (0.8, 0.3, 0.3, 0, 0.8, 0), (0.9, 0.35, 0.4, 0, 0.6, 1), (1.0, 0.5, 0.5, 0, 0.5, 0), (1.3, 0.1, 0.8, 0, 0.4, 0),
            (1.6, 0.35, 1.0, 0, 0.6, 0), (2.0, 0.0, 0.15, 0, 0.0, 0)]
    clock = binary.add([key[0] for key in keys], 5126, "SCALAR", limits=True)
    talk = binary.add(np.array([key[1:] for key in keys]).reshape(-1), 5126, "SCALAR")
    document = {
        "asset": {"version": "2.0", "generator": "Ray tools/make_puppet.py"},
        "scene": 0, "scenes": [{"nodes": [0]}], "nodes": [{"name": "puppet", "mesh": 0}],
        "meshes": [{"name": "puppet", "primitives": primitives, "weights": [0, 0.15, 0, 0, 0], "extras": {"targetNames": TARGETS}}],
        "materials": [{"name": name, "pbrMetallicRoughness": {"baseColorFactor": color, "metallicFactor": 0.0, "roughnessFactor": rough}}
                      for name, (color, rough) in MATERIALS.items()],
        "animations": [{"name": "Talk", "samplers": [{"input": clock, "output": talk, "interpolation": "LINEAR"}],
                        "channels": [{"sampler": 0, "target": {"node": 0, "path": "weights"}}]}],
        "accessors": binary.accessors, "bufferViews": binary.views, "buffers": [{"byteLength": len(binary.data)}],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    data = binary.data + b"\0" * (-len(binary.data) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(data)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
            struct.pack("<II", len(data), 0x004E4942) + data)


def scene():
    def wood(light, dark):
        return {"materials": [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": 0.4,
                               "texture": {"type": "wood", "scale": 0.17, "axis": [0.25, 1.0, 0.15], "turbulence": 0.15, "octaves": 2,
                                           "colors": [light, light, dark]}}]}

    faces = [
        ("as the file has it", {}),
        ("open", {"morphs": {"jawOpen": 1.0, "browsUp": 1.0}}),
        ("smiling", {"morphs": {"smile": 1.0, "browsUp": 0.4}}),
        ("asleep", {"morphs": {"blink": 1.0, "jawOpen": 0.25}}),
        ("cross", {"morphs": [0.0, 0.0, 1.0, 0.0, 0.0]}),
        ("talking", {"animation": "Talk", "time": 1.55, "morphs": {"jawOpen": 0.8}}),
    ]
    heads = []
    for k, (name, pose) in enumerate(faces):
        x, y = (k % 3 - 1) * 2.35, 2.05 if k < 3 else -0.65
        heads.append({"type": "mesh", "name": name, "file": "models/puppet.glb", "pose": pose, "rotation": [0, -9 * (k % 3 - 1), 0],
                      "translation": [x, y, 0], "smooth": True, "modelMaterials": True,
                      "materialMap": {"wood": wood([0.66, 0.43, 0.23], [0.40, 0.21, 0.09]), "lids": wood([0.42, 0.22, 0.10], [0.28, 0.13, 0.05])}})
    return {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 288, "imageHeight": 216, "colorDepth": 8, "maximumDepth": 6, "depthThreshold": 0.01,
                     "imageFile": "face_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [0.0, 0.75, -13.0], "lookAt": [0.0, 0.55, 0.0], "up": [0, 1, 0], "verticalAngle": 27, "aspectRatio": 1.333333,
                   "sampler": {"type": "stratified", "grid": 3, "seed": 0}, "colorModel": {"type": "reinhard", "exposure": 1.8}},
        "background": [0.0, 0.0, 0.0],
        "objects": [{"type": "plane", "position": [0, 0, 2.2], "normal": [0, 0, -1],
                     "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.20, 0.30, 0.33]}]}] + heads,
        "lights": [{"type": "sphereLight", "position": [-5.0, 6.5, -8.0], "color": [1.0, 0.95, 0.88], "radius": 1.0, "samples": 4}],
        "environment": {"type": "sky", "zenith": [0.30, 0.34, 0.42], "horizon": [0.22, 0.22, 0.23], "ground": [0.10, 0.09, 0.08],
                        "exponent": 1.0, "samples": 4},
    }


if __name__ == "__main__":
    data = model()
    with open(os.path.join(SCENES, "models", "puppet.glb"), "wb") as out:
        out.write(data)
    print("puppet.glb: %d bytes" % len(data))
    with open(os.path.join(SCENES, "face_test.ray"), "w") as out:
        json.dump(scene(), out, indent=2)
        out.write("\n")
