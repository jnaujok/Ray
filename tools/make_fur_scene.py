#!/usr/bin/env python3
"""Writes scenes/fur_test.ray, scenes/fur_motion_test.ray, scenes/fur_touch_test.ray
and scenes/fur_detail_test.ray: the test scenes of fur grown on meshes (1.8.3), of
fur that moves (1.8.4), of hairs that push each other apart and meet things that
move, and of fur as fine as the camera sees it (1.8.9).

Six balls, each showing a part of the groom. Back row: fur combed down that
thins out toward the top; the same fur drawn into clumps; loose curls. Front
row: fur drawn by five guide hairs, swept round the ball; fur in patches
from a texture read where each hair grows, longer in the dark ones; and a short,
frizzy coat standing on end.

    python3 tools/make_fur_scene.py
"""

import json
import math
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
ROUND, UP = 20, 10
RADIUS = 0.62


def ball(cx, cy, cz):
    """A smooth ball of flat faces, with the surface coordinates of a globe."""
    vertices, uvs, faces = [], [], []
    for j in range(UP + 1):
        up = math.pi * j / UP
        for i in range(ROUND + 1):
            turn = 2.0 * math.pi * i / ROUND
            vertices.append([round(cx + (RADIUS * math.sin(up) * math.cos(turn)), 4), round(cy + (RADIUS * math.cos(up)), 4),
                             round(cz + (RADIUS * math.sin(up) * math.sin(turn)), 4)])
            uvs.append([round(i / ROUND, 4), round(1.0 - (j / UP), 4)])
    for j in range(UP):
        for i in range(ROUND):
            a = (j * (ROUND + 1)) + i
            b = a + ROUND + 1
            if j > 0:
                faces.append([a, a + 1, b + 1])
            if j < UP - 1:
                faces.append([a, b + 1, b])
    normals = []
    for v in vertices:
        n = [v[0] - cx, v[1] - cy, v[2] - cz]
        long = math.sqrt(sum(c * c for c in n))
        normals.append([round(c / long, 4) for c in n])
    return {"type": "mesh", "vertices": vertices, "faces": faces, "uvs": uvs, "normals": normals}


def guides(cx, cy, cz):
    """Five hairs that leave the ball and sweep round it to one side."""
    hairs = []
    for up, turn in ((0.9, 0.0), (0.1, -2.6), (0.1, -1.57), (0.1, -0.5), (-0.8, -1.57)):
        flat = math.sqrt(1.0 - (up * up))
        out = [flat * math.cos(turn), up, flat * math.sin(turn)]
        side = [-math.sin(turn), 0.0, math.cos(turn)]
        hairs.append([[round(c + (RADIUS * o) + (0.3 * f * ((o * (1.0 - (0.6 * f))) + (s * 1.1 * f))) + (0.12 * f * f if n == 1 else 0.0), 4)
                       for n, (c, o, s) in enumerate(zip((cx, cy, cz), out, side))] for f in (0.0, 0.33, 0.67, 1.0)])
    return hairs


PATCHES = {"type": "checker", "colors": [[0.8, 0.62, 0.4], [0.09, 0.05, 0.03]], "size": 0.25}

GROOMS = [
    ({"length": 0.34, "width": [0.011, 0.002], "comb": [0, -1, 0], "lay": 0.75, "stray": 0.12,
      "density": {"texture": {"type": "checker", "colors": [[1, 1, 1], [0.35, 0.35, 0.35]], "size": 0.5}}},
     {"melanin": 0.9, "pheomelanin": 0.3}),
    ({"length": 0.34, "width": [0.011, 0.002], "comb": [0, -1, 0], "lay": 0.6, "stray": 0.12, "clump": 0.95, "clumps": 110},
     {"melanin": 0.9, "pheomelanin": 0.3}),
    ({"length": 0.42, "width": [0.012, 0.004], "comb": [0, -1, 0], "lay": 0.5, "droop": 0.5, "points": 20, "curl": 0.045, "curls": 2.5,
      "clump": 0.8, "clumps": 130, "clumpShape": 0.6},
     {"melanin": 0.2, "pheomelanin": 0.12}),
    ({"width": [0.011, 0.002], "stray": 0.06, "points": 8, "clump": 0.4}, {"melanin": 0.15, "pheomelanin": 1.0}),
    ({"width": [0.012, 0.003], "comb": [0, -1, 0], "lay": 0.85, "stray": 0.06, "coords": "skin",
      "length": {"texture": {"type": "checker", "colors": [[0.12, 0.12, 0.12], [0.17, 0.17, 0.17]], "size": 0.25}}},
     {"color": {"texture": PATCHES}}),
    ({"length": 0.17, "width": [0.012, 0.003], "stray": 0.3, "points": 10, "frizz": 0.07}, {"color": [0.12, 0.45, 0.5]}),
]


def main():
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.45, 0.43, 0.4]}]},
        {"type": "plane", "position": [0.0, 0.0, 4.0], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.5, 0.48, 0.45]}]},
    ]
    for n, (groom, hair) in enumerate(GROOMS):
        at = [-2.0 + (2.0 * (n % 3)), 2.55 if n < 3 else 0.9, 1.2 if n < 3 else 0.0]
        skin = dict(ball(*at), color=[0.5, 0.5, 0.5], materials=[{"type": "diffuse", "color": [0.25, 0.17, 0.13]}])
        fur = dict({"type": "fur", "mesh": ball(*at), "count": 7000, "seed": n + 1}, **groom)
        if n == 3:
            fur["guides"] = guides(*at)
        objects += [skin, dict(fur, color=[0.5, 0.5, 0.5], materials=[dict({"type": "hair"}, **hair)])]
    write(objects, "fur_test")
    write(moving(), "fur_motion_test", {"start": 0, "end": 23, "fps": 24}, 240, 3)
    write(touching(), "fur_touch_test", {"start": 0, "end": 23, "fps": 24}, 240, 3)
    write(receding(), "fur_detail_test", None, 240, 4)


def moving():
    """Three balls of moving fur (1.8.4): blown by a gusty wind, limp and long
    enough to lie on the floor, and flung out by spinning."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.45, 0.43, 0.4]}]},
        {"type": "plane", "position": [0.0, 0.0, 4.0], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.5, 0.48, 0.45]}]},
    ]
    motions = [
        ({"length": 0.45, "width": [0.011, 0.002], "comb": [0, -1, 0], "lay": 0.4, "clump": 0.7, "clumps": 200},
         {"wind": [9, 0, 0], "gust": 0.6, "gustScale": 0.5, "drag": 10, "stiffness": 12, "movers": 300}, {"melanin": 0.9, "pheomelanin": 0.3}),
        ({"length": 1.65, "width": [0.011, 0.003], "comb": [0, -1, 0], "lay": 0.8, "points": 14, "clump": 0.6, "clumps": 200},
         {"stiffness": 0.5, "movers": 300, "settle": 2}, {"melanin": 0.15, "pheomelanin": 0.25}),
        ({"length": 0.45, "width": [0.011, 0.002], "comb": [0, -1, 0], "lay": 0.8, "clump": 0.7, "clumps": 200, "points": 8},
         {"stiffness": 10, "damping": 1, "movers": 300}, {"melanin": 0.15, "pheomelanin": 1.0}),
    ]
    for n, (groom, motion, hair) in enumerate(motions):
        at = [-2.0 + (2.0 * n), 1.75, 0.0]
        skin = dict(ball(*at), color=[0.5, 0.5, 0.5], materials=[{"type": "diffuse", "color": [0.25, 0.17, 0.13]}])
        fur = dict({"type": "fur", "mesh": ball(*at), "count": 9000, "seed": n + 1}, **groom, motion=motion, color=[0.5, 0.5, 0.5],
                   materials=[dict({"type": "hair"}, **hair)])
        if n == 2:
            objects.append({"type": "animated", "interpolation": "linear", "pivot": at, "objects": [skin, fur],
                            "keys": [{"frame": 0, "turn": [0, 0, 0]}, {"frame": 24, "turn": [0, -720, 0]}]})
        else:
            objects += [skin, fur]
    return objects


FLOOR = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "diffuse", "color": [0.45, 0.43, 0.4]}]}
WALL = {"type": "plane", "position": [0.0, 0.0, 4.0], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
        "materials": [{"type": "diffuse", "color": [0.5, 0.48, 0.45]}]}
SKIN = [{"type": "diffuse", "color": [0.25, 0.17, 0.13]}]


def strip(low, high, y):
    """A flat strip that faces down, as a mesh."""
    return {"type": "mesh", "vertices": [[low[0], y, low[1]], [high[0], y, low[1]], [high[0], y, high[1]], [low[0], y, high[1]]],
            "faces": [[0, 1, 2], [0, 2, 3]]}


def touching():
    """Fur that touches (1.8.9): a ball of limp hair whose hairs pass through
    each other; the same with hairs that push each other apart; and a fringe
    that a ball swings through."""
    limp = {"length": 0.95, "width": [0.011, 0.003], "comb": [0, -1, 0], "lay": 0.3, "points": 10, "clump": 0.3, "clumps": 300}
    motion = {"stiffness": 0.5, "movers": 400, "settle": 2}
    objects = [FLOOR, WALL]
    for n, push in enumerate((0, 1)):
        at = [-2.1 + (1.9 * n), 2.0, 0.0]
        fur = dict({"type": "fur", "mesh": ball(*at), "count": 12000, "seed": 1}, **limp,
                   motion=dict(motion, push=push) if push else motion, color=[0.5, 0.5, 0.5],
                   materials=[{"type": "hair", "melanin": 0.15, "pheomelanin": 0.25}])
        objects += [dict(ball(*at), color=[0.5, 0.5, 0.5], materials=SKIN), fur]
    rail = strip([1.15, -0.06], [2.9, 0.06], 2.95)
    objects += [dict(rail, color=[0.5, 0.5, 0.5], materials=SKIN),
                {"type": "fur", "mesh": rail, "count": 9000, "seed": 2, "length": 1.7, "lengthVariation": 0.08, "width": [0.01, 0.004],
                 "comb": [0, -1, 0], "points": 16,
                 "motion": {"stiffness": 0.3, "movers": 400, "settle": 1, "push": 0.5}, "color": [0.5, 0.5, 0.5],
                 "materials": [{"type": "hair", "melanin": 0.2, "pheomelanin": 1.0}]},
                {"type": "animated", "interpolation": "linear", "pivot": [2.05, 1.95, 0.0],
                 "objects": [{"type": "sphere", "center": [2.05, 1.95, 0.0], "radius": 0.4, "color": [0.5, 0.5, 0.5],
                              "materials": [{"type": "diffuse", "color": [0.1, 0.25, 0.5]}]}],
                 "keys": [{"frame": 0, "move": [0, 0, 1.2]}, {"frame": 24, "move": [0, 0, -1.6]}]}]
    return objects


def receding():
    """Furry balls further and further off (1.8.9), each with only as many
    hairs as the camera can tell."""
    objects = [FLOOR]
    for n in range(7):
        far = 1.55 ** n
        at = [round(-2.6 + (1.15 * far), 3), 0.95, round(-9.0 + (6.0 * far), 3)]
        fur = dict({"type": "fur", "mesh": ball(*at), "count": 60000, "detail": "auto", "seed": n + 1, "length": 0.3, "width": [0.006, 0.0015],
                    "comb": [0, -1, 0], "lay": 0.6, "stray": 0.12, "clump": 0.6, "clumps": 200}, color=[0.5, 0.5, 0.5],
                   materials=[{"type": "hair", "melanin": 0.25, "pheomelanin": [0.1, 1.0][n % 2]}])
        objects += [dict(ball(*at), color=[0.5, 0.5, 0.5], materials=SKIN), fur]
    return objects


def write(objects, name, animation=None, width=300, grid=5):
    scene = {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": width, "imageHeight": width * 2 // 3, "imageFile": "%s.out" % name, "colorDepth": 8,
                     "maximumDepth": 40, "depthThreshold": 0.001,
                     "integrator": {"method": "path", "bounces": 12, "roulette": 4}},
        "background": [0.0, 0.0, 0.0],
        "environment": {"type": "sky", "zenith": [0.35, 0.42, 0.55], "horizon": [0.5, 0.5, 0.5], "ground": [0.2, 0.18, 0.16],
                        "samples": 1},
        "camera": {"position": [0.0, 2.4, -9.0], "lookAt": [0.0, 1.72, 0.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 25.0, "horizontalAngle": 37.5, "aspectRatio": 1.5,
                   "sampler": {"type": "stratified", "grid": grid}, "colorModel": "srgb"},
        "objects": objects,
        "lights": [
            {"type": "sphereLight", "position": [-4.0, 7.0, -6.0], "radius": 0.8, "color": [0.9, 0.86, 0.8]},
            {"type": "sphereLight", "position": [5.0, 5.0, 1.8], "radius": 0.5, "color": [0.7, 0.72, 0.8]},
        ],
    }
    if animation:
        scene["settings"]["animation"] = animation
    text = json.dumps(scene, indent=2)
    # Points, faces and guides on a line each, so the file stays short.
    text = re.sub(r"\[\s+(-?[\d.e-]+(?:,\s+-?[\d.e-]+)+)\s+\]", lambda m: "[" + re.sub(r"\s+", " ", m[1]) + "]", text)
    text = re.sub(r"\[\s+((?:\[[^\[\]]*\],?\s+)+)\]", lambda m: "[" + re.sub(r"\s*\n\s*", " ", m[1]).strip() + "]", text)
    path = os.path.join(HERE, "..", "scenes", name + ".ray")
    with open(path, "w", newline="\n") as out:
        out.write(text + "\n")
    print("wrote", os.path.normpath(path))


if __name__ == "__main__":
    main()
