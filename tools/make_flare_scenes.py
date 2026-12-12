#!/usr/bin/env python3
"""Write the lens flare scenes (2026-alpha-0.33.4):

    make_flare_scenes.py [scenes] [--size W H] [--gallery DIR]

  - flare_nikkor_test.ray: Spot the cow in a meadow at sunset, backlit by
    the low sun up in the frame's right, shot on a Nikon F2 with the
    1971 Nikkor-P Auto 105 mm f/2.5, single-coated as it was made, at
    f/5.6 with its seven-bladed iris: its flare traced from the sun
    through the lens's five elements (the lens's "flare"). 240 x 160 with
    a 3 x 3 stratified sampler and a lighter flare (eight wavelengths, the
    sun as one point, 50,000 stray photons), for the test suite.

With --gallery DIR, also writes the gallery's scenes into DIR at --size
(default 1200 x 800):

  - flare_uncoated.ray, flare_single.ray, flare_multi.ray: the same
    picture through the lens bare (as such a lens would have been before
    coatings), single-coated (the 1971 lens) and multicoated (the
    Nikkor-P.C of 1973).
  - flare_outside.ray: the single-coated lens turned a little left, the
    sun just out of the frame: no ghost of the sun's own shape lands in
    the picture, but the light it sends into the lens veils it.
  - flare_noflare.ray: the first, with no flare traced (the image as
    Ray made it before).

The sun is a glowing ball as far away and as wide as the real one
(0.53 degrees), as bright as a sun that lights a white card facing it to
about 2.4; it lights the scene too (its glow has samples). Only the
Python standard library is needed, and the scenes come out the same
every time.
"""
import copy
import json
import math
import os
import sys

SUN_DISTANCE = 2000.0
SUN_ANGLE = 0.533        # degrees across
SUN_LIGHT = 2.4          # what it lights a white card facing it to


def sun_ball(elevation, azimuth):
    """The sun: a glowing ball SUN_DISTANCE away, elevation degrees up,
    azimuth degrees right of +z."""
    el = math.radians(elevation)
    az = math.radians(azimuth)
    radius = SUN_DISTANCE * math.tan(math.radians(SUN_ANGLE / 2.0))
    solid = 2.0 * math.pi * (1.0 - math.cos(math.radians(SUN_ANGLE / 2.0)))
    # A glow of radiance g lights a card facing it to g * solid / pi.
    glow = SUN_LIGHT * math.pi / solid
    color = [round(glow * 1.0, 1), round(glow * 0.72, 1), round(glow * 0.45, 1)]
    center = [SUN_DISTANCE * math.cos(el) * math.sin(az), SUN_DISTANCE * math.sin(el),
              SUN_DISTANCE * math.cos(el) * math.cos(az)]
    return {"type": "sphere", "center": [round(c, 3) for c in center], "radius": round(radius, 4),
            "materials": [{"type": "glow", "color": color, "samples": 2}]}


def post(x, z, height):
    return {"type": "cylinder", "base": [x, 0.0, z], "top": [x, height, z], "radius": 0.06, "capped": True,
            "materials": [{"type": "diffuse", "color": [0.36, 0.27, 0.19],
                           "texture": {"type": "wood", "colors": [[0.42, 0.31, 0.21], [0.25, 0.18, 0.12]],
                                       "scale": 0.03, "axis": [0.0, 1.0, 0.0]}}]}


def rail(x0, x1, z0, z1, y):
    return {"type": "cylinder", "base": [x0, y, z0], "top": [x1, y, z1], "radius": 0.035, "capped": True,
            "materials": [{"type": "diffuse", "color": [0.34, 0.26, 0.18]}]}


def scene(size, grid, coating="single", turn=0.0, flare=True, light=None):
    width, height = size
    camera_at = [0.0, 0.75, 0.0]
    look = [0.35 - turn, 1.0, 12.0]
    objects = [
        # The meadow, and hills far off.
        {"type": "box", "center": [0.0, -0.5, 100.0], "size": [600.0, 1.0, 600.0],
         "materials": [{"type": "diffuse", "color": [0.30, 0.36, 0.12],
                        "texture": {"type": "noise", "colors": [[0.22, 0.30, 0.08], [0.42, 0.44, 0.16]],
                                    "scale": 0.6, "octaves": 4}}]},
        {"type": "sphere", "center": [-60.0, -130.0, 420.0], "radius": 160.0,
         "materials": [{"type": "diffuse", "color": [0.16, 0.20, 0.12]}]},
        {"type": "sphere", "center": [140.0, -190.0, 520.0], "radius": 225.0,
         "materials": [{"type": "diffuse", "color": [0.14, 0.17, 0.12]}]},
        # Spot, side on, backlit.
        {"type": "mesh", "file": "models/spot.ply", "rotation": [0.0, -100.0, 0.0], "align": "bottom",
         "translation": [-0.6, 0.0, 12.0], "smooth": True, "doubleSided": False, "color": [0.5, 0.5, 0.5],
         "scale": [1.1, 1.1, -1.1],
         "materials": [{"type": "diffuse", "influence": 0.9, "color": [1.0, 1.0, 1.0],
                        "texture": {"type": "image", "file": "textures/spot_texture.png", "scale": [1.0, 1.0],
                                    "offset": [0.0, 0.0], "repeat": True, "srgb": True}},
                       {"type": "specular", "influence": 0.25, "color": [1.0, 1.0, 1.0], "power": 0.25,
                        "indexOfRefraction": 1.5, "materialHighlight": False}]},
        sun_ball(4.2, 6.0),
    ]
    # A fence behind, running off to the left.
    for i in range(7):
        x = 4.2 - 1.9 * i
        z = 15.0 + 0.9 * i
        objects.append(post(x, z, 1.15))
        if i:
            px, pz = 4.2 - 1.9 * (i - 1), 15.0 + 0.9 * (i - 1)
            objects.append(rail(px, x, pz, z, 0.55))
            objects.append(rail(px, x, pz, z, 0.95))
    lens = {"fNumber": 5.6, "focusDistance": 12.0, "coating": coating, "blades": 7, "bladeRotation": 10.0,
            "millimetersPerUnit": 1000.0}
    if flare:
        lens["flare"] = dict(light or {})
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": "flare_nikkor_test.out",
                     "colorDepth": 8, "maximumDepth": 4, "depthThreshold": 0.01},
        "camera": {
            "position": camera_at, "lookAt": look, "up": [0.0, 1.0, 0.0],
            "aspectRatio": round(width / height, 6),
            "body": "nikon-f2",
            "sampler": {"type": "stratified", "grid": grid, "seed": 0},
            "colorModel": "reinhard",
            "bloom": {"strength": 0.04, "radius": 0.004, "threshold": 4.0},
            "lens": lens,
        },
        "environment": {"type": "sky", "zenith": [0.22, 0.32, 0.55], "horizon": [1.0, 0.62, 0.34],
                        "ground": [0.2, 0.18, 0.12], "exponent": 0.35, "intensity": 1.0},
        # The evening sky behind the camera, filling the shadows a little.
        "lights": [{"type": "directional", "direction": [0.15, -0.45, 1.0], "color": [0.07, 0.085, 0.12]}],
        "objects": objects,
    }


def write(path, data):
    with open(path, "w") as out:
        json.dump(data, out, indent=4)
        out.write("\n")
    print("wrote", path)


def main(argv):
    folder = "scenes"
    size = None
    gallery = None
    args = list(argv[1:])
    while args:
        arg = args.pop(0)
        if arg == "--size":
            size = (int(args.pop(0)), int(args.pop(0)))
        elif arg == "--gallery":
            gallery = args.pop(0)
        else:
            folder = arg
    # Lighter for the test suite: eight wavelengths, the sun as one point
    # and fewer stray photons.
    write(os.path.join(folder, "flare_nikkor_test.ray"),
          scene((240, 160), 3, light={"wavelengths": 8, "samples": 1, "veil": 50000}))
    if gallery:
        big = size or (1200, 800)
        grid = 6
        write(os.path.join(gallery, "flare_uncoated.ray"), scene(big, grid, "uncoated"))
        write(os.path.join(gallery, "flare_single.ray"), scene(big, grid, "single"))
        write(os.path.join(gallery, "flare_multi.ray"), scene(big, grid, "multi"))
        write(os.path.join(gallery, "flare_outside.ray"), scene(big, grid, "single", turn=2.2))
        write(os.path.join(gallery, "flare_noflare.ray"), scene(big, grid, "single", flare=False))


if __name__ == "__main__":
    main(sys.argv)
