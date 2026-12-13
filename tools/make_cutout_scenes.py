#!/usr/bin/env python3
"""Make the alpha cut-out test scenes and their two masks.

    python3 tools/make_cutout_scenes.py

Writes:

    scenes/textures/leaf.png       a 128x128 leaf, 8-bit RGBA: green, with darker
                                   veins, and an alpha channel that is the leaf's
                                   outline (smoothed at its edge)
    scenes/textures/lattice.png    a 128x128 8-bit gray mask: a white card with a
                                   grid of round holes (black), read by its luminance
    scenes/cutout_test.ray         the two masks on flat cards over a checkered floor,
                                   lit by a sun, with Ray's usual integrator
    scenes/cutout_path.ray         the same with the path integrator

A card whose mask is below the cutoff isn't there: the leaf renders as a leaf, not
a square, and so does its shadow; the lattice's holes show the floor through them
and let the sun through onto it.

Only the Python standard library is needed, and the output is the same every time.
"""
import json
import math
import os
import struct
import zlib

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SCENES = os.path.join(ROOT, "scenes")
SIZE = 128
SUPER = 4       # samples a side for each pixel's alpha


def chunk(kind, data):
    return struct.pack(">I", len(data)) + kind + data + struct.pack(">I", zlib.crc32(kind + data) & 0xFFFFFFFF)


def png(width, height, color_type, rows):
    raw = b"".join(b"\x00" + bytes(row) for row in rows)
    header = struct.pack(">IIBBBBB", width, height, 8, color_type, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header) + chunk(b"IDAT", zlib.compress(raw, 9))
            + chunk(b"IEND", b""))


def leaf_inside(u, v):
    """Whether (u, v), 0 to 1 across the image (v up), is on the leaf: a blade
    pointed at both ends, from v = 0.12 to 0.96, and a stem below it."""
    if 0.03 <= v < 0.14 and abs(u - 0.5) < 0.018:
        return True
    t = (v - 0.12) / 0.84
    if not 0.0 <= t <= 1.0:
        return False
    half = 0.36 * math.sin(math.pi * t) ** 0.75 * (1.0 - 0.25 * t)
    # A gentle curve, and serrated edges.
    middle = 0.5 + 0.04 * math.sin(math.pi * t)
    half *= 1.0 + 0.05 * math.sin(t * 60.0)
    return abs(u - middle) < half


def leaf_pixel(x, y):
    covered = 0
    for sy in range(SUPER):
        for sx in range(SUPER):
            u = (x + (sx + 0.5) / SUPER) / SIZE
            v = 1.0 - (y + (sy + 0.5) / SUPER) / SIZE
            covered += leaf_inside(u, v)
    alpha = round(255 * covered / (SUPER * SUPER))
    u = (x + 0.5) / SIZE
    v = 1.0 - (y + 0.5) / SIZE
    t = (v - 0.12) / 0.84
    middle = 0.5 + 0.04 * math.sin(math.pi * max(0.0, min(1.0, t)))
    # Veins: the midrib, and side veins running up and out from it.
    side = abs(u - middle)
    vein = side < 0.012 or (side < 0.3 and abs(((v - side * 0.9) * 9.0) % 1.0 - 0.5) < 0.06)
    shade = 0.75 + 0.25 * v
    red, green, blue = (0.16, 0.42, 0.10) if not vein else (0.30, 0.55, 0.16)
    return [round(255 * red * shade), round(255 * green * shade), round(255 * blue * shade), alpha]


def lattice_pixel(x, y):
    """White, with a 4x4 grid of round holes."""
    covered = 0
    for sy in range(SUPER):
        for sx in range(SUPER):
            u = ((x + (sx + 0.5) / SUPER) / SIZE * 4.0) % 1.0
            v = ((y + (sy + 0.5) / SUPER) / SIZE * 4.0) % 1.0
            covered += (u - 0.5) ** 2 + (v - 0.5) ** 2 >= 0.32 ** 2
    return [round(255 * covered / (SUPER * SUPER))]


def card(corners, image, channel, color, roughness=0.8):
    """A flat card: the two triangles of corners (bottom left, bottom right, top
    right, top left), its image laid over it, cut out by the image's channel."""
    texture = {"type": "image", "file": image, "scale": [1.0, 1.0], "offset": [0.0, 0.0], "repeat": False, "srgb": True}
    materials = [{"type": "ambient", "influence": 1.0, "color": [0.12, 0.12, 0.12]},
                 {"type": "diffuse", "influence": 0.9, "color": color, "diffuseCast": False}]
    if channel == "alpha":
        materials[1]["color"] = [1.0, 1.0, 1.0]
        materials[1]["texture"] = texture
    return {
        "type": "mesh",
        "vertices": corners,
        "faces": [[0, 1, 2], [0, 2, 3]],
        "uvs": [[0.0, 0.0], [1.0, 0.0], [1.0, 1.0], [0.0, 1.0]],
        "doubleSided": True,
        "cutout": {"image": {"file": image, "scale": [1.0, 1.0], "offset": [0.0, 0.0], "repeat": False},
                   "channel": channel, "cutoff": 0.5},
        "color": [0.5, 0.5, 0.5],
        "materials": materials,
    }


def scene(path_integrator):
    settings = {"imageWidth": 320, "imageHeight": 240, "imageFile": "cutout_test.out", "colorDepth": 8,
                "maximumDepth": 16, "depthThreshold": 0.01}
    if path_integrator:
        settings["imageFile"] = "cutout_path.out"
        settings["integrator"] = {"method": "path", "bounces": 4, "roulette": 3}
    floor = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "ambient", "influence": 1.0, "color": [0.1, 0.1, 0.1]},
                           {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0], "diffuseCast": False,
                            "texture": {"type": "checker", "colors": [[0.25, 0.25, 0.28], [0.85, 0.83, 0.78]],
                                        "size": 0.5, "solid": False}}]}
    # The leaf leans back a little; the lattice stands to its right, turned
    # toward the camera.
    leaf = card([[-2.1, 0.3, 0.6], [-0.3, 0.3, 0.6], [-0.3, 2.3, 1.2], [-2.1, 2.3, 1.2]],
                "textures/leaf.png", "alpha", [1.0, 1.0, 1.0])
    lattice = card([[0.3, 0.2, 0.2], [2.0, 0.2, 0.9], [2.0, 1.9, 0.9], [0.3, 1.9, 0.2]],
                   "textures/lattice.png", "luminance", [0.8, 0.25, 0.18])
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": settings,
        "background": [0.55, 0.7, 0.9],
        "camera": {"position": [0.0, 2.8, -5.0], "lookAt": [0.0, 0.6, 0.6], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 38.0, "horizontalAngle": 49.0, "aspectRatio": 1.333333,
                   "sampler": {"type": "stratified", "grid": 2, "seed": 0}, "colorModel": "clip"},
        "objects": [leaf, lattice, floor],
        # The sun is low behind the cards, so their shadows fall forward onto
        # the floor toward the camera; a dim lamp by the camera lights their
        # faces.
        "lights": [{"type": "directional", "direction": [0.3, -0.75, -0.6], "color": [0.95, 0.92, 0.85]},
                   {"type": "point", "position": [-1.0, 3.0, -4.5], "color": [0.35, 0.35, 0.36]}],
    }


def main():
    textures = os.path.join(SCENES, "textures")
    os.makedirs(textures, exist_ok=True)
    with open(os.path.join(textures, "leaf.png"), "wb") as out:
        out.write(png(SIZE, SIZE, 6, [sum((leaf_pixel(x, y) for x in range(SIZE)), []) for y in range(SIZE)]))
    with open(os.path.join(textures, "lattice.png"), "wb") as out:
        out.write(png(SIZE, SIZE, 0, [sum((lattice_pixel(x, y) for x in range(SIZE)), []) for y in range(SIZE)]))
    for name, path_integrator in (("cutout_test.ray", False), ("cutout_path.ray", True)):
        with open(os.path.join(SCENES, name), "w") as out:
            json.dump(scene(path_integrator), out, indent=4)
            out.write("\n")
        print(name)


if __name__ == "__main__":
    main()
