#!/usr/bin/env python3
"""Writes the Cornell box scenes and the Naujok box into scenes/.

The box is the one measured at Cornell's Program of Computer Graphics
(https://www.graphics.cornell.edu/online/box/data.html): 556 mm wide, 548.8 mm
tall and 559.2 mm deep, its light a 130 x 105 mm panel in the ceiling, its
camera 800 mm in front of the open side with a 35 mm lens on a 25 mm square
film. Here a unit is 100 mm. Cornell's coordinates are right-handed, looking
down +z with x to the left; Ray's are left-handed, so x is mirrored (x' = 556 - x)
and the red wall stays on the left.

Colors: the walls' measured reflectances (400 to 700 nm) averaged over the
eye's red, green and blue: white 0.73 0.71 0.68, red 0.63 0.065 0.05 and green
0.14 0.45 0.091, the values the usual renderers' copies of the box use.

    cornell_box.ray       the standard box with its two blocks
    cornell_spheres.ray   a mirror sphere and a glass sphere instead of the blocks
    cornell_caustic.ray   the glass sphere alone, its caustic from a photon map
    naujok_box.ray        the box closed into a cube by a blue wall at the camera,
                          seen only in the light it throws and in the spheres
    cornell_path.ray      the spheres traced by the path integrator, a reference
                          for the others (its caustic and bounced light found along
                          random paths, not by a photon map and gathering)

Run from the repository root: python3 tools/make_cornell_scenes.py
"""

import json
import math
import os

SCALE = 0.01            # millimetres to units (a unit is 100 mm)
WIDTH, HEIGHT, DEPTH = 5.56, 5.488, 5.592
THICK = 0.1             # the walls' thickness, outside the room

WHITE = [0.73, 0.71, 0.68]
RED = [0.63, 0.065, 0.05]
GREEN = [0.14, 0.45, 0.091]
BLUE = [0.06, 0.12, 0.6]

# The light: x 213 to 343 mm, z 227 to 332 mm, just under the ceiling.
LIGHT_X = (213 + 343) / 2.0 * SCALE
LIGHT_Z = (227 + 332) / 2.0 * SCALE
LIGHT_W = 130 * SCALE
LIGHT_D = 105 * SCALE
LIGHT_COLOR = [1.0, 0.9, 0.75]     # the bulb's warm white, as its 17 12 4 radiance seen through the eye's curves
LIGHT_POWER = 65.0

# The camera: 800 mm in front, 35 mm on a 25 mm film (39.3 degrees).
FOV = math.degrees(2.0 * math.atan(12.5 / 35.0))
CAMERA = {
    "position": [2.78, 2.73, -8.0], "lookAt": [2.78, 2.73, 0.0], "up": [0.0, 1.0, 0.0],
    "verticalAngle": round(FOV, 4), "horizontalAngle": round(FOV, 4), "aspectRatio": 1.0,
}


def r6(values):
    return [round(v, 6) for v in values]


def diffuse(color):
    return [{"type": "diffuse", "influence": 1.0, "color": color}]


def slab(low, high, color):
    """A wall: a box from low to high."""
    center = [(a + b) / 2.0 for a, b in zip(low, high)]
    size = [b - a for a, b in zip(low, high)]
    return {"type": "box", "center": r6(center), "size": r6(size), "color": [0.5, 0.5, 0.5],
            "materials": diffuse(color)}


def room(front=0.0):
    """Floor, ceiling, back wall and the side walls, from z = front to the back."""
    t = THICK
    return [
        slab([-t, -t, front], [WIDTH + t, 0.0, DEPTH + t], WHITE),                      # floor
        slab([-t, HEIGHT, front], [WIDTH + t, HEIGHT + t, DEPTH + t], WHITE),           # ceiling
        slab([-t, -t, DEPTH], [WIDTH + t, HEIGHT + t, DEPTH + t], WHITE),               # back wall
        slab([-t, -t, front], [0.0, HEIGHT + t, DEPTH + t], RED),                       # left wall
        slab([WIDTH, -t, front], [WIDTH + t, HEIGHT + t, DEPTH + t], GREEN),            # right wall
    ]


def lamp(z=LIGHT_Z):
    """The ceiling light: a glowing panel just under the ceiling that lights the box as its own
    shape (a `glow` material with samples), so it is both seen and the only light."""
    y = HEIGHT - 0.01
    x0, x1 = LIGHT_X - LIGHT_W / 2.0, LIGHT_X + LIGHT_W / 2.0
    z0, z1 = z - LIGHT_D / 2.0, z + LIGHT_D / 2.0
    return {"type": "mesh", "vertices": [r6([x0, y, z0]), r6([x1, y, z0]), r6([x1, y, z1]), r6([x0, y, z1])],
            "faces": [[0, 1, 2], [0, 2, 3]], "color": [0.5, 0.5, 0.5],
            "materials": [{"type": "glow", "influence": 1.0, "color": LIGHT_COLOR,
                           "intensity": LIGHT_POWER, "samples": 16}]}


def block(corners, height):
    """One of the blocks, from its four corners on the floor (Cornell's x and z, mm)."""
    pts = [((556.0 - x) * SCALE, z * SCALE) for x, z in corners]
    cx = sum(p[0] for p in pts) / 4.0
    cz = sum(p[1] for p in pts) / 4.0
    ex, ez = pts[1][0] - pts[0][0], pts[1][1] - pts[0][1]
    fx, fz = pts[3][0] - pts[0][0], pts[3][1] - pts[0][1]
    # A box's local x is (cos t, 0, -sin t) once turned t degrees about y.
    turn = math.degrees(math.atan2(-ez, ex))
    return {"type": "box", "center": r6([cx, height * SCALE / 2.0, cz]),
            "size": r6([math.hypot(ex, ez), height * SCALE, math.hypot(fx, fz)]),
            "rotation": [0.0, round(turn, 4), 0.0], "color": [0.5, 0.5, 0.5], "materials": diffuse(WHITE)}


SHORT = block([(130, 65), (82, 225), (240, 272), (290, 114)], 165)
TALL = block([(265, 296), (314, 456), (472, 406), (423, 247)], 330)

MIRROR = {"type": "sphere", "center": [1.85, 1.0, 3.75], "radius": 1.0, "color": [0.5, 0.5, 0.5],
          "materials": [{"type": "reflective", "influence": 1.0, "color": [0.95, 0.95, 0.95]}]}
GLASS = {"type": "sphere", "center": [3.7, 1.0, 1.9], "radius": 1.0, "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "reflective", "influence": 0.04, "color": [1.0, 1.0, 1.0]},
                       {"type": "transparent", "influence": 0.96, "color": [1.0, 1.0, 1.0], "indexOfRefraction": 1.5}]}


def scene(name, objects, size, grid, caustics=None, camera_at=None, path=False):
    settings = {"imageWidth": size, "imageHeight": size, "imageFile": name + ".out", "colorDepth": 8,
                "maximumDepth": 16, "depthThreshold": 0.01,
                "indirect": {"method": "objects", "bounces": 2, "samples": 16, "objects": 8, "distance": 20.0,
                             "strength": 1.0}}
    if path:
        del settings["indirect"]
        settings["integrator"] = {"method": "path", "bounces": 8, "roulette": 3}
    if caustics:
        settings["caustics"] = caustics
    camera = dict(CAMERA)
    if camera_at:
        camera.update(camera_at)
    camera["sampler"] = {"type": "stratified", "grid": grid, "seed": 0}
    camera["colorModel"] = "clip"
    return {"format": "Ray scene", "version": 3, "settings": settings, "background": [0.0, 0.0, 0.0],
            "camera": camera, "objects": objects + [lamp()], "lights": []}


def write(path, data):
    with open(path, "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def main():
    out = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    photons = {"photons": 400000, "bounces": 8, "radius": 0.12, "strength": 1.0}
    write(os.path.join(out, "cornell_box.ray"), scene("cornell_box", room() + [SHORT, TALL], 128, 2))
    write(os.path.join(out, "cornell_spheres.ray"),
          scene("cornell_spheres", room() + [MIRROR, GLASS], 128, 2, photons))
    write(os.path.join(out, "cornell_caustic.ray"),
          scene("cornell_caustic", room() + [dict(GLASS, center=[3.3, 1.0, 1.7])], 128, 2, photons))
    # The Naujok box: the box closed into a cube by a blue wall across its
    # open side, the camera standing in that wall's plane, just inside it, with
    # a lens wide enough (80 degrees) to frame the room as the standard view
    # frames it from 8 m out.
    naujok = room() + [slab([-THICK, -THICK, -THICK], [WIDTH + THICK, HEIGHT + THICK, 0.0], BLUE), MIRROR, GLASS]
    inside = {"position": [2.78, 2.73, 0.01], "lookAt": [2.78, 2.73, DEPTH],
              "verticalAngle": 80.0, "horizontalAngle": 80.0}
    write(os.path.join(out, "naujok_box.ray"), scene("naujok_box", naujok, 128, 2, photons, camera_at=inside))
    write(os.path.join(out, "cornell_path.ray"),
          scene("cornell_path", room() + [MIRROR, GLASS], 128, 2, path=True))
    print("wrote cornell_box.ray, cornell_spheres.ray, cornell_caustic.ray, naujok_box.ray and cornell_path.ray")


if __name__ == "__main__":
    main()
