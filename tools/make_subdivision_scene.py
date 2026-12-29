#!/usr/bin/env python3
"""Write scenes/subdivision_test.ray (3.0.0), which shows meshes as the coarse
cages they are and, before them, as the smooth surfaces a "subdivision" cuts
from them, and scenes/models/mug.obj, the cage one of them is read from.

    make_subdivision_scene.py

From left to right:

  - a cube, smoothed with no edge kept
  - the same cube with the edges of its top kept sharp, and those of its foot
    kept partly sharp
  - a jack: seven cubes joined into one cage
  - a mug, from an OBJ file with four-sided faces, surface coordinates that
    part along a seam, and the "t crease" lines of OpenSubdiv
  - a sheet with open borders, pinned at its corners
  - the mannequin of pose_test.ray, bent first and smoothed after

The numbers are fixed, so the files are the same every time.
"""
import json
import math
import os

HERE = os.path.dirname(os.path.abspath(__file__))
SCENES = os.path.join(HERE, "..", "scenes")


def outward(vertices, faces):
    """The faces, all turned round if they face inward."""
    volume = 0.0
    for face in faces:
        a = vertices[face[0]]
        for i in range(1, len(face) - 1):
            b, c = vertices[face[i]], vertices[face[i + 1]]
            volume += (a[0] * (b[1] * c[2] - b[2] * c[1]) + a[1] * (b[2] * c[0] - b[0] * c[2]) +
                       a[2] * (b[0] * c[1] - b[1] * c[0]))
    return faces if volume > 0 else [tuple(reversed(face)) for face in faces]


CUBE = [(-1, -1, -1), (1, -1, -1), (1, 1, -1), (-1, 1, -1), (-1, -1, 1), (1, -1, 1), (1, 1, 1), (-1, 1, 1)]
CUBE_FACES = outward(CUBE, [(0, 3, 2, 1), (4, 5, 6, 7), (0, 1, 5, 4), (1, 2, 6, 5), (2, 3, 7, 6), (3, 0, 4, 7)])


def jack():
    """A cube with another on each of its sides, without the faces between."""
    vertices, index, faces = [], {}, []

    def vertex(p):
        p = tuple(round(v, 6) for v in p)
        if p not in index:
            index[p] = len(vertices)
            vertices.append(p)
        return index[p]

    for axis in range(3):
        for sign in (-1.0, 1.0):
            b, c = (axis + 1) % 3, (axis + 2) % 3
            rings = []
            for reach, wide in ((0.34, 0.34), (0.95, 0.24), (1.3, 0.42)):
                ring = []
                for u, v in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    p = [0.0, 0.0, 0.0]
                    p[axis], p[b], p[c] = sign * reach, u * wide, v * wide
                    ring.append(vertex(p))
                rings.append(ring)
            for lower, upper in zip(rings, rings[1:]):
                for i in range(4):
                    face = (lower[i], lower[(i + 1) % 4], upper[(i + 1) % 4], upper[i])
                    faces.append(face if sign > 0 else tuple(reversed(face)))
            faces.append(tuple(rings[-1]) if sign > 0 else tuple(reversed(rings[-1])))
    return vertices, outward(vertices, faces)


def mug():
    """The mug's OBJ file: eight sides, and a handle between two of its faces."""
    sides = 8
    # Its outside from the foot up, over the lip, and down inside.
    profile = [(0.55, 0.0), (0.78, 0.06), (0.80, 0.42), (0.80, 0.74), (0.80, 1.30), (0.80, 1.62), (0.82, 1.92),
               (0.70, 1.92), (0.68, 1.55), (0.68, 0.40), (0.52, 0.18)]
    vertices, uvs, faces, creases = [], [], [], []
    along = [0.0]
    for (r0, y0), (r1, y1) in zip(profile, profile[1:]):
        along.append(along[-1] + math.hypot(r1 - r0, y1 - y0))
    for radius, height in profile:
        for i in range(sides):
            angle = 2.0 * math.pi * (i + 0.5) / sides
            vertices.append((radius * math.cos(angle), height, radius * math.sin(angle)))
    for row in range(len(profile)):
        for i in range(sides + 1):
            uvs.append((i / sides, along[row] / along[-1]))
    holes = {(2, 7): None, (4, 7): None}
    for row in range(len(profile) - 1):
        for i in range(sides):
            j = (i + 1) % sides
            corners = [row * sides + i, (row + 1) * sides + i, (row + 1) * sides + j, row * sides + j]
            marks = [row * (sides + 1) + i, (row + 1) * (sides + 1) + i, (row + 1) * (sides + 1) + i + 1, row * (sides + 1) + i + 1]
            if (row, i) in holes:
                holes[(row, i)] = (corners, marks)
            else:
                faces.append(list(zip(corners, marks)))
    middle = len(uvs)
    uvs.append((0.5, 0.5))
    last = (len(profile) - 1) * sides
    faces.append([(i, middle) for i in range(sides)])
    faces.append([(last + i, middle) for i in reversed(range(sides))])

    # The handle: from the lower hole's edges out, up and back to the upper's.
    low, high = holes[(2, 7)][0], holes[(4, 7)][0]
    rings = [[low[0], low[1], low[2], low[3]]]
    for reach, height, turn in ((1.12, 0.42, 18), (1.42, 0.74, 62), (1.42, 1.28, 118), (1.14, 1.62, 160)):
        ring = []
        c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
        for out, side in ((0.10, -0.13), (-0.10, -0.13), (-0.10, 0.13), (0.10, 0.13)):
            vertices.append((reach + out * s, height - out * c, side))
            ring.append(len(vertices) - 1)
        rings.append(ring)
    rings.append([high[1], high[0], high[3], high[2]])
    for a, b in zip(rings, rings[1:]):
        for i in range(4):
            j = (i + 1) % 4
            faces.append([(a[i], middle), (a[j], middle), (b[j], middle), (b[i], middle)])

    turned = outward(vertices, [tuple(c[0] for c in face) for face in faces])
    if turned[0] != tuple(c[0] for c in faces[0]):
        faces = [list(reversed(face)) for face in faces]
    for i in range(sides):
        creases.append((i, (i + 1) % sides, 2.5))                       # its foot
        for row in (6, 7):                                              # its lip
            creases.append((row * sides + i, row * sides + (i + 1) % sides, 1.5))

    lines = ["# A mug's cage: four-sided faces for a mesh's \"subdivision\" (Ray 3.0.0).",
             "# Written by tools/make_subdivision_scene.py."]
    lines += ["v %.5f %.5f %.5f" % v for v in vertices]
    lines += ["vt %.5f %.5f" % t for t in uvs]
    lines += ["f " + " ".join("%d/%d" % (v + 1, t + 1) for v, t in face) for face in faces]
    lines += ["t crease 2/1/0 %d %d %.1f" % c for c in creases]
    return "\n".join(lines) + "\n"


def fans(faces):
    return [(face[0], face[i], face[i + 1]) for face in faces for i in range(1, len(face) - 1)]


def place(vertices, scale, at, turn=0.0):
    c, s = math.cos(math.radians(turn)), math.sin(math.radians(turn))
    return [[round(at[0] + scale * (c * x + s * z), 5), round(at[1] + scale * y, 5), round(at[2] + scale * (c * z - s * x), 5)]
            for x, y, z in vertices]


def plain(color, roughness=0.35):
    return [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": roughness, "color": color}]


def scene():
    levels = 4
    back, front = 1.55, -0.75
    red, blue, gold, green = [0.75, 0.16, 0.10], [0.10, 0.28, 0.62], [0.85, 0.55, 0.12], [0.16, 0.45, 0.24]
    objects = [{"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
                "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.55, 0.55, 0.53]}]}]

    def pair(name, vertices, faces, scale, x, y, turn, color, cut):
        objects.append({"type": "mesh", "name": name + "'s cage", "vertices": place(vertices, scale, (x, y, back), turn),
                        "faces": [list(face) for face in fans(faces)], "materials": plain(color)})
        objects.append({"type": "mesh", "name": name, "vertices": place(vertices, scale, (x, y, front), turn),
                        "faces": [list(face) for face in faces], "subdivision": cut, "materials": plain(color)})

    pair("a cube", CUBE, CUBE_FACES, 0.42, -3.1, 0.42, 32, red, levels)
    top, foot = [(3, 2), (2, 6), (6, 7), (7, 3)], [(0, 1), (1, 5), (5, 4), (4, 0)]
    pair("a creased cube", CUBE, CUBE_FACES, 0.42, -1.9, 0.42, 32, blue,
         {"levels": levels, "creases": [list(edge) for edge in top] + [list(edge) + [1.6] for edge in foot]})
    vertices, faces = jack()
    pair("a jack", vertices, faces, 0.42, -0.65, 0.53, 24, gold, levels)

    glaze = [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": 0.18,
              "texture": {"type": "checker", "size": 0.0625,
                          "colors": [[0.86, 0.84, 0.78], [0.12, 0.34, 0.40]]}}]
    for name, z, cut in (("a mug's cage", back, None), ("a mug", front, {"levels": levels - 1})):
        mesh = {"type": "mesh", "name": name, "file": "models/mug.obj", "scale": 0.5, "rotation": [0, 22, 0],
                "translation": [0.62, 0, z], "materials": glaze}
        if cut:
            mesh["subdivision"] = cut
        objects.append(mesh)

    sheet, tiles = [], []
    for row in range(4):
        for column in range(4):
            sheet.append((column / 1.5 - 1.0, 0.75 * ((row + column) % 2), row / 1.5 - 1.0))
    for row in range(3):
        for column in range(3):
            a = row * 4 + column
            tiles.append((a, a + 4, a + 5, a + 1))
    pair("a sheet", sheet, tiles, 0.5, 1.95, 0.25, 20, green, {"levels": levels, "borderCorners": "keep"})
    for entry in objects[-2:]:
        entry["doubleSided"] = True

    for name, z, cut in (("a figure's cage", back, None), ("a figure", front, {"levels": 2})):
        mesh = {"type": "mesh", "name": name, "file": "models/mannequin.glb", "pose": {"animation": "Wave", "time": 0.7},
                "scale": 0.72, "rotation": [0, 172, 0], "align": "bottom", "translation": [3.05, 0, z],
                "materials": plain([0.72, 0.50, 0.34], 0.5)}
        if cut:
            mesh["subdivision"] = cut
        else:
            mesh["creaseAngle"] = 0.1
        objects.append(mesh)

    return {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 400, "imageHeight": 200, "colorDepth": 8, "maximumDepth": 6, "depthThreshold": 0.01,
                     "imageFile": "subdivision_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [0.0, 3.0, -7.6], "lookAt": [0.05, 0.50, 0.25], "up": [0, 1, 0], "verticalAngle": 29.5,
                   "aspectRatio": 2.0, "sampler": {"type": "stratified", "grid": 3, "seed": 0},
                   "colorModel": {"type": "reinhard", "exposure": 1.7}},
        "background": [0.0, 0.0, 0.0],
        "objects": objects,
        "lights": [{"type": "sphereLight", "position": [-3.6, 5.4, -4.6], "color": [1.0, 0.96, 0.9], "radius": 0.6, "samples": 4}],
        "environment": {"type": "sky", "zenith": [0.30, 0.34, 0.42], "horizon": [0.20, 0.20, 0.21], "ground": [0.05, 0.05, 0.05],
                        "exponent": 1.0, "samples": 4},
    }


def main():
    with open(os.path.join(SCENES, "models", "mug.obj"), "w") as out:
        out.write(mug())
    with open(os.path.join(SCENES, "subdivision_test.ray"), "w") as out:
        json.dump(scene(), out, indent=1)
        out.write("\n")


if __name__ == "__main__":
    main()
