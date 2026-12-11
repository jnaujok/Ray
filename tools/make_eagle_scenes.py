#!/usr/bin/env python3
"""Write the LM-5 Eagle prefab, the AS11-40-5927 recreation and the Tranquility Base showcase.

    make_eagle_scenes.py

scenes/models/apollo/lm5_eagle.ray is the prefab: one mesh, lm5_eagle.glb (made
by tools/make_lm5_eagle.py), with a materialMap giving each named part the
materials the Apollo photographs call for. Any scene brings it in with
{"type": "include", "file": "models/apollo/lm5_eagle.ray", ...}.

scenes/as11_40_5927_test.ray recreates NASA photograph AS11-40-5927 (Apollo 11, GET
110:53:38, 1969-07-21 04:25:38 UTC): Eagle from the east, its aft
equipment bay to the right and its Scientific Equipment (SEQ) bay closed, under
a sun 14.96 degrees up at azimuth 90.2 (just south of east). Buzz Aldrin, who
stands at the bay in the photograph, is left out. The ground is the LROC NAC
terrain of Tranquility Base (scenes/terrain/), with its baked surroundings as the
environment. The LM's front (+Z, the hatch) faces azimuth 253.47, tilted onto the
3.2 degree slope it stands on and 4 cm down (its footpads in the regolith); the
camera stands 12.31 m out at azimuth 115, 1.03 m above its ground, as
tools/solve_5927_view.py solves it from the footpads and the LM's shadow: the
Hasselblad Data Camera, its 60 mm Biogon and Reseau plate, Ektachrome MS at f/11
and 1/250 s. scenes/terrain/apollo11_bake.ray, the scene the surroundings are
baked from, is written too. Scene axes: x east, y up, z north.

scenes/showcase_tranquility.ray is the large showcase of the site (1280x720): the
Eagle on the same terrain and sun, seen from 20 m to the south-southwest, with
the flag (scenes/textures/flag_1969.png, drawn here: 50 stars, 13 stripes, the
top hemmed over its crossbar), an astronaut saluting it, the seismometer with
its two solar panels and the laser reflector, and rocks. A layout
after the Apollo 11 traverse map, not a survey: things are where they read well
from the camera, at about their real distances from the LM.
"""
import json
import math
import os
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
SCENES = os.path.join(HERE, '..', 'scenes')


def lin(hexcolor):
    """An sRGB hex color as linear values."""
    out = []
    for i in (1, 3, 5):
        c = int(hexcolor[i:i + 2], 16) / 255.0
        out.append(round(c / 12.92 if c <= 0.04045 else ((c + 0.055) / 1.055) ** 2.4, 4))
    return out


def scaled(color, factor):
    return [round(c * factor, 4) for c in color]


def anodized(hexcolor):
    """Gray anodized aluminum: diffuse at the full color, reflection under 5%, a brushed grain."""
    c = lin(hexcolor)
    grain = {"type": "noise", "scale": 0.004, "octaves": 3, "seed": 5, "stretch": [60, 1, 1],
             "colors": [scaled(c, 0.88), c]}
    return [{"type": "ambient", "influence": 1.0, "color": scaled(c, 0.02)},
            {"type": "diffuse", "influence": 0.97, "color": [1, 1, 1], "diffuseCast": False, "texture": grain},
            {"type": "metal", "influence": 0.04, "metal": "aluminum", "roughness": 0.4, "tint": c},
            {"type": "specular", "influence": 0.08, "color": [1, 1, 1], "power": 0.35, "indexOfRefraction": 1.5,
             "materialHighlight": False}]


PANEL_IMAGE = {"type": "image", "file": "lm5_eagle_panels.png", "srgb": True}


def panel(hexcolor, gain=1.0):
    """An anodized micrometeoroid-shield panel: satin metal, its color (each panel a little different,
    with its seam and rivets) from the model's panel atlas through its UVs."""
    c = lin(hexcolor)
    return [{"type": "ambient", "influence": 1.0, "color": scaled(c, 0.02)},
            {"type": "diffuse", "influence": round(0.38 * gain, 4), "color": [1, 1, 1], "diffuseCast": False, "texture": PANEL_IMAGE},
            {"type": "metal", "influence": round(0.35 * gain, 4), "metal": "aluminum", "roughness": 0.3, "tint": PANEL_IMAGE},
            {"type": "specular", "influence": 0.3, "color": c, "power": 0.15, "indexOfRefraction": 1.5,
             "materialHighlight": False}]


def stainless():
    """304 stainless steel, polished: its own optical constants, nearly a mirror, with the sun's highlight."""
    return [{"type": "metal", "influence": 0.9, "n": [2.76, 2.55, 2.30], "k": [3.79, 3.55, 3.18], "roughness": 0.12},
            {"type": "specular", "influence": 0.6, "color": [1, 1, 1], "power": 0.12, "indexOfRefraction": 1.5,
             "materialHighlight": False},
            {"type": "diffuse", "influence": 0.06, "color": lin('#8A8C8E'), "diffuseCast": False}]


def kapton(hexcolor):
    """Aluminized Kapton: the copper of the film over its aluminum backing, and the film's own front
    surface (n about 1.7), which reflects about 7% face on (12% here, with the light the folds catch),
    and scatters a little untinted from its matte areas, untinted, more at grazing angles."""
    c = lin(hexcolor)
    return [{"type": "metal", "influence": 0.4, "metal": "copper", "roughness": 0.15, "tint": c},
            {"type": "specular", "influence": 0.4, "color": c, "power": 0.15, "indexOfRefraction": 1.5,
             "materialHighlight": False},
            {"type": "diffuse", "influence": 0.1, "color": c, "diffuseCast": False},
            {"type": "diffuse", "influence": 0.015, "color": [1, 1, 1], "diffuseCast": False},
            {"type": "reflective", "influence": 0.12, "color": [1, 1, 1], "diffuseReflectivity": 0.0, "roughness": 0.05},
            {"type": "specular", "influence": 0.15, "color": [1, 1, 1], "power": 0.05, "indexOfRefraction": 1.7,
             "materialHighlight": False}]


def metal(hexcolor, metalness, roughness, preset='aluminum'):
    """A metal with the sun's highlight in its own tint (Ray's metal is a pure mirror)."""
    c = lin(hexcolor)
    return [{"type": "metal", "influence": metalness, "metal": preset, "roughness": roughness, "tint": c},
            {"type": "specular", "influence": metalness, "color": c, "power": max(roughness, 0.05),
             "indexOfRefraction": 1.5, "materialHighlight": False},
            {"type": "diffuse", "influence": round(max(1.0 - metalness, 0.05), 3), "color": c, "diffuseCast": False}]


def foil(hexcolor):
    """Crinkled aluminized foil: a rough mirror (roughness 0.35) with the sun's lobe and a modest diffuse share."""
    c = lin(hexcolor)
    return [{"type": "metal", "influence": 0.6, "metal": "aluminum", "roughness": 0.35, "tint": c},
            {"type": "specular", "influence": 0.6, "color": c, "power": 0.35, "indexOfRefraction": 1.5,
             "materialHighlight": False},
            {"type": "diffuse", "influence": 0.35, "color": c, "diffuseCast": False}]


def paint(hexcolor, roughness):
    c = lin(hexcolor)
    return [{"type": "ambient", "influence": 1.0, "color": scaled(c, 0.02)},
            {"type": "diffuse", "influence": 0.92, "color": c, "diffuseCast": False},
            {"type": "specular", "influence": 0.06, "color": [1, 1, 1], "power": roughness, "indexOfRefraction": 1.5,
             "materialHighlight": False}]


CRINKLE = {"mode": "height", "texture": {"type": "cells", "mode": "edges", "scale": 0.02, "turbulence": 0.9, "seed": 7},
           "depth": 0.0025, "step": 0.001}
    # The quadrant blankets' folds are large: many as big as a head (20 to 30 cm,
    # AS11-40-5927 beside Aldrin), a few centimeters deep, with sharp facets
    # (the distance to the nearest cell point makes a facet that rises to a
    # ridge where two cells meet).
    # The aluminized foil beside the RCS quads is crumpled hard: facets of a few
    # centimeters to a decimeter, each catching the sun or not, so it sparkles
    # nearly white in AS11-40-5927.
FOIL_CRINKLE = {"mode": "height", "texture": {"type": "cells", "mode": "edges", "scale": 0.06, "turbulence": 0.8, "seed": 13},
                "depth": 0.02, "step": 0.003}
BIG_CRINKLE = {"mode": "height", "texture": {"type": "cells", "mode": "edges", "scale": 0.27, "turbulence": 0.3, "seed": 9},
               "depth": 0.05, "step": 0.006}
    # The plume deflectors: gray, gently wrinkled, streaked from top to bottom
    # (noise stretched along the panel's height).
STREAKS = {"type": "noise", "scale": 0.03, "octaves": 3, "seed": 21, "stretch": [1, 40, 1],
           "colors": [lin('#4A4B4C'), lin('#8C8D8E')]}
DEFLECTOR = [{"type": "ambient", "influence": 1.0, "color": [0.003, 0.003, 0.003]},
             {"type": "diffuse", "influence": 0.9, "color": [1, 1, 1], "diffuseCast": False, "texture": STREAKS},
             {"type": "specular", "influence": 0.05, "color": [1, 1, 1], "power": 0.5, "indexOfRefraction": 1.5,
              "materialHighlight": False}]
WRINKLE = {"mode": "height", "texture": {"type": "noise", "scale": 0.12, "octaves": 3, "seed": 4}, "depth": 0.006, "step": 0.008}
RIVETS = {"mode": "height", "texture": {"type": "image", "file": "lm5_eagle_rivets.png"}, "depth": 0.0015, "step": 0.002}
QUARTZ = [{"type": "ambient", "influence": 1.0, "color": [0.004, 0.004, 0.008]},
          {"type": "diffuse", "influence": 0.05, "color": lin('#0B131A'), "diffuseCast": False},
          {"type": "reflective", "influence": 0.32, "color": [0.62, 0.55, 0.95], "diffuseReflectivity": 0.0,
           "filterReflection": True, "roughness": 0.02},
          {"type": "specular", "influence": 0.45, "color": [0.8, 0.75, 1.0], "power": 0.05, "indexOfRefraction": 1.46,
           "materialHighlight": False}]

MATERIAL_MAP = {
    "kapton_blanket": {"materials": kapton('#D6865A'), "bump": BIG_CRINKLE},
    "kapton_gold": {"materials": metal('#DFA53A', 0.65, 0.25), "bump": CRINKLE},
    "silver_foil": {"materials": foil('#E8EBEE'), "bump": FOIL_CRINKLE},
    "al_olive": {"materials": panel('#7A7966'), "bump": RIVETS},
    "kapton_mesa": {"materials": metal('#E59B34', 0.65, 0.25), "bump": CRINKLE},
    "black_blanket": {"materials": paint('#1C1D1F', 0.6), "bump": BIG_CRINKLE},
    "dps_bell": {"materials": metal('#ECF2FF', 0.2, 0.5, 'titanium')},
    "porch_aluminum": {"materials": metal('#34373A', 0.65, 0.3)},
    "rcs_stainless": {"materials": stainless()},
    "plume_deflector": {"materials": DEFLECTOR, "bump": WRINKLE},
    "inconel_dark": {"materials": metal('#26282A', 0.65, 0.55, 'iron')},
    "white_paint": {"materials": paint('#E2E4E6', 0.45)},
    "al2024_anodized": {"materials": panel('#C2D4FF', 1.5), "bump": RIVETS},
    "al5056_anodized": {"materials": panel('#F1F4F2', 1.5), "bump": RIVETS},
    "pyromark_black": {"materials": paint('#18191B', 0.7)},
    "window_quartz": {"materials": QUARTZ},
}

SUN_ELEVATION = 14.96
SUN_AZIMUTH = 90.2
    # The view solved by tools/solve_5927_view.py from the four footpads in the
    # photograph, on the LROC NAC terrain (scenes/terrain/): the LM's front faces
    # azimuth 253.47, turned and tilted onto the 3.2 degree slope it stands on
    # (Ray's x, y, z rotation), and the camera stands 12.31 m out at azimuth 115
    # (set by the LM's shadow), 1.03 m above the ground there, which is 0.31 m
    # below the LM's.
LM_HEADING = 253.47
LM_ROTATION = [0.954, 73.474, -2.238]
CAMERA_POSITION = [11.153, 0.724, -5.2007]
CAMERA_LOOK_AT = [2.0724, 1.2435, -1.0446]
CAMERA_DISTANCE = 12.31
    # The Apollo surface exposure for Ektachrome SO-368 (ISO 64) down-sun: f/11 at
    # 1/250 s. With the regolith at a lunar albedo, the sun is calibrated to give
    # the sunlit ground the scanned photograph's brightness at that exposure: 2.8
    # times the 1.28 that the Moon's sunlight (about 128 klx against the 100 klx
    # sunny 16 assumes) would be, so NASA's scan is about 1.5 stops brighter than
    # the film's exposure alone would make it.
FILM_FSTOP = 11.0
SUN_COLOR = [3.6, 3.6, 3.52]
REGOLITH = [0.12, 0.115, 0.11]
    # The terrain's mean albedo, in Mare Tranquillitatis' warm gray (linear
    # 0.135 : 0.125 : 0.112), scaled so the sunlit ground in front of the LM keeps
    # the photograph's brightness at f/11 and 1/250 s.
REGOLITH_ALBEDO = [0.1107, 0.1024, 0.0918]
    # Mottling multiplied over the albedo texture: (scale in meters, spread, seed).
MOTTLING = [(2.0, 0.32, 21), (0.2, 0.27, 22), (0.015, 0.18, 23)]
    # The regolith's Oren-Nayar roughness (radians) and its share, or None.
OREN_NAYAR = (0.9, 0.35)
    # The baked surroundings: the terrain out to 2.4 km seen from the camera
    # station, 1.4 m up, without the LM (scenes/terrain/apollo11_bake.ray).
BAKE_SIZE = (2048, 1024)


def regolith_ground(glb, albedo, detail=True):
    """A terrain mesh in regolith, its color the LROC albedo texture (tools/geotiff_albedo.py)
    mottled by noise at three scales, and its surface roughened by pebbles and grain."""
    # The texture's mean is 0.5 (128 of 255): the combine's color doubles it back
    # to the regolith's albedo and tints it.
    color = [round(c / (128.0 / 255.0), 6) for c in REGOLITH_ALBEDO]
    layers = [{"type": "image", "file": albedo, "srgb": False}]
    for scale, spread, seed in (MOTTLING if detail else MOTTLING[:1]):
        # Darker patches a little warmer (more mature), brighter ones a little cooler.
        layers.append({"type": "noise", "scale": scale, "octaves": 2, "seed": seed,
                       "colors": [[round(1.0 - spread * k, 4) for k in (0.97, 1.0, 1.03)],
                                  [round(1.0 + spread * k, 4) for k in (0.97, 1.0, 1.03)]]})
    texture = {"type": "combine", "mode": "multiply", "textures": layers, "color": color}
    regolith = {"type": "regolith", "influence": 1.0, "texture": texture, "color": REGOLITH, "surge": 1.0, "width": 0.06}
    if OREN_NAYAR:
        regolith.update(orenNayar=OREN_NAYAR[0], orenNayarWeight=OREN_NAYAR[1])
    height = {"type": "noise", "scale": 0.9, "octaves": 6, "seed": 11}
    if detail:
        # Pebbles 2 to 10 cm across (a dome over each cell of a Voronoi pattern)
        # and fine grain, on top of the gentle undulation.
        height = {"type": "combine", "mode": "add", "weights": [1.0, 0.25, 0.08],
                  "textures": [height,
                               {"type": "cells", "mode": "distance", "scale": 0.06, "turbulence": 0.3, "seed": 12,
                                "colors": [[1, 1, 1], [0, 0, 0]]},
                               {"type": "noise", "scale": 0.012, "octaves": 2, "seed": 13}]}
    return {"type": "mesh", "name": "ground", "file": glb, "smooth": True, "doubleSided": True, "color": [0.5, 0.5, 0.5],
            "materials": [regolith],
            "bump": {"mode": "height", "texture": height, "depth": 0.05, "step": 0.004 if detail else 0.005}}


def toward(azimuth, elevation=0.0):
    a, e = math.radians(azimuth), math.radians(elevation)
    return [math.cos(e) * math.sin(a), math.sin(e), math.cos(e) * math.cos(a)]


def r6(values):
    return [round(v, 6) for v in values]


def base_scene(width, height, camera, objects, lights):
    return {"format": "Ray scene", "version": 3,
            "settings": {"imageWidth": width, "imageHeight": height, "imageFile": "eagle.out", "colorDepth": 8,
                         "maximumDepth": 6, "depthThreshold": 0.01,
                         "indirect": {"method": "hemisphere", "bounces": 2, "samples": 16, "distance": 20.0,
                                      "strength": 1.0}},
            "background": [0, 0, 0], "camera": camera, "objects": objects, "lights": lights}


def lm_frame(point, heading=LM_HEADING):
    """A point in the LM's frame (Ray reads its front as -z) into the scene, the LM turned to face heading."""
    # Turning the model about y by t degrees takes its front (-z) to azimuth heading.
    t = math.radians(heading - 180.0)
    x, y, z = point
    return [x * math.cos(t) + z * math.sin(t), y, -x * math.sin(t) + z * math.cos(t)]


    # The plane the LM stands on (the terrain mesh is this plane within 9 m of it):
    # its rise per meter east and north, fitted by solve_5927_view.py.
GROUND_SLOPE = (-0.055085, -0.004744)


def on_plane(point):
    return [point[0], point[1] + GROUND_SLOPE[0] * point[0] + GROUND_SLOPE[1] * point[2], point[2]]


_TERRAIN = {}


def ground_at(x, z, reach=0.0, glb=os.path.join('terrain', 'apollo11_inner.glb')):
    """The height of the terrain mesh (not the fitted plane, which misses its
    local rises and dips by up to 20 cm) at (x, z): the lowest of the point and
    eight round it at reach, so something that wide sits down into the ground
    instead of floating over a dip."""
    if glb not in _TERRAIN:
        with open(os.path.join(SCENES, glb), 'rb') as f:
            data = f.read()
        size = struct.unpack('<I', data[12:16])[0]
        gltf = json.loads(data[20:20 + size])
        blob = data[20 + size + 8:]

        def accessor(index):
            acc = gltf['accessors'][index]
            view = gltf['bufferViews'][acc['bufferView']]
            offset = view.get('byteOffset', 0) + acc.get('byteOffset', 0)
            if acc['type'] == 'VEC3':
                # glTF is right-handed and the scene left-handed: Ray negates z.
                values = struct.unpack_from('<%df' % (acc['count'] * 3), blob, offset)
                return [(values[i], values[i + 1], -values[i + 2]) for i in range(0, len(values), 3)]
            return struct.unpack_from('<%dI' % acc['count'], blob, offset)
        primitive = gltf['meshes'][0]['primitives'][0]
        points = accessor(primitive['attributes']['POSITION'])
        corners = accessor(primitive['indices'])
        cells = {}
        for t in range(0, len(corners), 3):
            tri = [points[corners[t]], points[corners[t + 1]], points[corners[t + 2]]]
            xs = [c[0] for c in tri]
            zs = [c[2] for c in tri]
            for cx in range(int(math.floor(min(xs) / 2)), int(math.floor(max(xs) / 2)) + 1):
                for cz in range(int(math.floor(min(zs) / 2)), int(math.floor(max(zs) / 2)) + 1):
                    cells.setdefault((cx, cz), []).append(tri)
        _TERRAIN[glb] = cells
    cells = _TERRAIN[glb]

    def height(px, pz):
        for a, b, c in cells.get((int(math.floor(px / 2)), int(math.floor(pz / 2))), []):
            den = (b[2] - c[2]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[2] - c[2])
            if den == 0:
                continue
            u = ((b[2] - c[2]) * (px - c[0]) + (c[0] - b[0]) * (pz - c[2])) / den
            v = ((c[2] - a[2]) * (px - c[0]) + (a[0] - c[0]) * (pz - c[2])) / den
            if u >= -1e-9 and v >= -1e-9 and u + v <= 1 + 1e-9:
                return u * a[1] + v * b[1] + (1 - u - v) * c[1]
        return on_plane([px, 0.0, pz])[1]
    around = [(0.0, 0.0)] + ([(reach * math.cos(k * math.pi / 4), reach * math.sin(k * math.pi / 4)) for k in range(8)] if reach > 0 else [])
    return [x, min(height(x + dx, z + dz) for dx, dz in around), z]


def on_ground(point, reach=0.0):
    """point (x, height above the ground, z) on the terrain mesh."""
    ground = ground_at(point[0], point[2], reach)
    return [point[0], ground[1] + point[1], point[2]]


def write_png(path, width, height, rows):
    """An 8-bit RGB PNG from rows of bytes, with only the standard library."""
    raw = b''.join(b'\x00' + bytes(row) for row in rows)

    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def star_contains(cx, cy, radius, x, y):
    """Whether (x, y) is inside a five-pointed star centered at (cx, cy), point up."""
    points = []
    for k in range(10):
        r = radius if k % 2 == 0 else radius * 0.382
        a = math.radians(90 + 36 * k)
        points.append((cx + r * math.cos(a), cy - r * math.sin(a)))
    inside = False
    j = len(points) - 1
    for i in range(len(points)):
        xi, yi = points[i]
        xj, yj = points[j]
        if (yi > y) != (yj > y) and x < (xj - xi) * (y - yi) / (yj - yi) + xi:
            inside = not inside
        j = i
    return inside


def write_flag(path, width=380, height=200):
    """The flag of 1969: 13 stripes, a blue canton 7 stripes deep and 0.76 of the
    height wide, 50 stars in rows of six and five, supersampled 3x3 a pixel."""
    red, white, blue = (178, 34, 52), (240, 240, 236), (60, 59, 110)
    canton_w, canton_h = 0.76 * height, 7.0 * height / 13.0
    stars = []
    for row in range(9):
        cols = 6 if row % 2 == 0 else 5
        for col in range(cols):
            sx = canton_w * (1 + 2 * col + (0 if row % 2 == 0 else 1)) / 12.0
            sy = canton_h * (1 + row) / 10.0
            stars.append((sx, sy))
    radius = 0.0616 * height / 2.0 * 1.0
    rows = []
    for y in range(height):
        row = []
        for x in range(width):
            total = [0, 0, 0]
            for sy in range(3):
                for sx in range(3):
                    px, py = x + (sx + 0.5) / 3.0, y + (sy + 0.5) / 3.0
                    if px < canton_w and py < canton_h:
                        color = blue
                        for cx, cy in stars:
                            if abs(px - cx) < radius and abs(py - cy) < radius and star_contains(cx, cy, radius, px, py):
                                color = white
                                break
                    else:
                        color = red if int(py * 13.0 / height) % 2 == 0 else white
                    for c in range(3):
                        total[c] += color[c]
            row.extend(int(round(t / 9.0)) for t in total)
        rows.append(row)
    write_png(path, width, height, rows)


def showcase(sun, eagle, ground):
    """The Tranquility Base showcase: the Eagle, the flag, an astronaut, the experiments."""
    with open(os.path.join(SCENES, 'as11_40_5903_test.ray')) as f:
        suit = [o for o in json.load(f)['objects'] if o.get('file') == 'models/apollo/astronaut.glb'][:2]
    anodized_gray = anodized('#B8BDC2')
    gold = metal('#DFA53A', 0.65, 0.25)
    objects = [ground, eagle]

        # The flag, 7.5 m west-northwest of the LM: pole, crossbar and cloth, the
        # cloth a thin box with the 1969 flag on its faces, rippled by a bump.
    pole = ground_at(-7.0, 2.6)
    top = [pole[0], pole[1] + 2.35, pole[2]]
    width, height = 1.52, 0.91
    flag_center = [pole[0] + width / 2 + 0.02, top[1] - 0.06 - height / 2, pole[2]]
    cloth = {"type": "box", "center": r6(flag_center), "size": [width, height, 0.008], "rotation": [0, -14, 0],
             "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "ambient", "influence": 1.0, "color": [0.01, 0.01, 0.01]},
                           {"type": "diffuse", "influence": 0.85, "color": [1, 1, 1],
                            "texture": {"type": "image", "file": "textures/flag_1969.png"}}],
             "bump": {"mode": "height", "texture": {"type": "noise", "scale": 0.35, "stretch": [0.4, 3, 1], "octaves": 2, "seed": 31},
                      "depth": 0.04, "step": 0.01}}
    # The box turns about its center; the crossbar and the hem stay with the
    # pole, so the flag hangs from the crossbar at its near end.
    turn = math.radians(14)
    near_end = [flag_center[0] - width / 2 * math.cos(turn), top[1] - 0.04, flag_center[2] - width / 2 * math.sin(turn)]
    far_end = [flag_center[0] + width / 2 * math.cos(turn), top[1] - 0.04, flag_center[2] + width / 2 * math.sin(turn)]
    shift = [pole[0] - near_end[0], 0.0, pole[2] - near_end[2]]
    cloth["center"] = r6([flag_center[0] + shift[0], flag_center[1], flag_center[2] + shift[2]])
    far_end = [far_end[0] + shift[0], far_end[1], far_end[2] + shift[2]]
    objects += [
        {"type": "cylinder", "base": r6([pole[0], pole[1] - 0.3, pole[2]]), "top": r6(top), "radius": 0.016, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": anodized_gray},
        {"type": "cylinder", "base": r6([pole[0], top[1] - 0.04, pole[2]]), "top": r6(far_end), "radius": 0.01, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": anodized_gray},
        cloth]

        # An astronaut a step from the flag, facing it.
    stand = ground_at(-6.2, 1.2, 0.25)
    for part in suit:
        objects.append(dict(part, translation=r6([stand[0], stand[1] + 0.93, stand[2]]), rotation=[0.0, -35.0, 0.0]))

        # The Passive Seismic Experiment, 17 m south-southwest: a gold drum with two
        # solar panels, and the Laser Ranging Retroreflector beside it, its 100
        # corner cubes a dark array tilted toward the Earth.
    pse = ground_at(-4.5, -11.0, 0.2)
    objects += [
        {"type": "cylinder", "base": r6(pse), "top": r6([pse[0], pse[1] + 0.55, pse[2]]), "radius": 0.2, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": gold, "bump": {"mode": "height", "texture": {"type": "noise", "scale": 0.05, "octaves": 3, "seed": 33}, "depth": 0.01, "step": 0.003}}]
    for side in (-1, 1):
        objects.append({"type": "box", "center": r6([pse[0] + side * 0.78, pse[1] + 0.42, pse[2]]), "size": [1.15, 0.02, 0.6],
                        "rotation": [0, 0, side * -8], "color": [0.5, 0.5, 0.5],
                        "materials": [{"type": "ambient", "influence": 1.0, "color": [0.005, 0.005, 0.01]},
                                      {"type": "diffuse", "influence": 0.3, "color": [0.1, 0.12, 0.25],
                                       "texture": {"type": "checker", "colors": [[0.06, 0.08, 0.2], [0.14, 0.16, 0.32]], "size": 0.06, "solid": True}},
                                      {"type": "reflective", "influence": 0.25, "roughness": 0.05}]})
    lrrr = ground_at(-1.5, -12.5, 0.3)
    objects += [
        {"type": "box", "center": r6([lrrr[0], lrrr[1] + 0.12, lrrr[2]]), "size": [0.5, 0.24, 0.5], "color": [0.5, 0.5, 0.5],
         "materials": anodized_gray},
        {"type": "box", "center": r6([lrrr[0], lrrr[1] + 0.33, lrrr[2] + 0.03]), "size": [0.46, 0.04, 0.46], "rotation": [-30, 0, 0],
         "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "ambient", "influence": 1.0, "color": [0.005, 0.005, 0.005]},
                       {"type": "diffuse", "influence": 0.2, "color": [0.15, 0.15, 0.16],
                        "texture": {"type": "cells", "mode": "edges", "scale": 0.04, "colors": [[0.9, 0.9, 0.9], [0.05, 0.05, 0.06]]}},
                       {"type": "reflective", "influence": 0.6}]}]

        # Rocks, half sunk.
    rock = paint('#7E7B76', 0.8)
    for (x, z, rx, ry, rz, turn_by, seed) in ((-2.6, -15.5, 0.32, 0.12, 0.24, 20, 41), (3.5, -9.0, 0.22, 0.09, 0.2, 75, 42),
                                             (-9.5, -7.0, 0.4, 0.15, 0.3, 140, 43), (1.2, -17.5, 0.18, 0.07, 0.14, 10, 44)):
        at = ground_at(x, z, 0.8 * max(rx, rz))
        objects.append({"type": "superquadric", "center": r6([at[0], at[1] + ry * 0.3, at[2]]), "radius": [rx, ry, rz], "e1": 1.6, "e2": 1.4,
                        "rotation": [0, turn_by, 0], "color": [0.5, 0.5, 0.5], "materials": rock,
                        "bump": {"mode": "height", "texture": {"type": "noise", "scale": 0.08, "octaves": 4, "seed": seed},
                                 "depth": 0.03, "step": 0.004}})

    eye = on_plane([-1.0, 0.0, -21.0])
    camera = {"position": r6([eye[0], eye[1] + 1.6, eye[2]]), "lookAt": r6(on_plane([-1.8, 1.9, 0.0])), "up": [0, 1, 0],
              "verticalAngle": 31.0, "horizontalAngle": 51.6, "aspectRatio": 1.777778,
              "sampler": {"type": "adaptive", "min": 16, "max": 100, "threshold": 0.006, "confidence": 0.95, "channels": "rgb"},
              "colorModel": {"type": "film", "stock": "ektachrome-ms", "shutter": 0.004, "fStop": FILM_FSTOP},
              "denoise": {"strength": 0.5, "levels": 4, "color": 0.25}}
    scene = base_scene(1280, 720, camera, objects, [sun])
    scene["settings"]["imageFile"] = "showcase_tranquility.out"
    scene["environment"] = {"type": "image", "file": "terrain/apollo11_surroundings.hdr"}
    return scene


def main():
    prefab_mesh = {"type": "mesh", "name": "lm5_eagle", "file": "lm5_eagle.glb", "scale": 1.0, "rotation": [0, 0, 0],
                   "align": "none", "translation": [0, 0, 0], "smooth": True, "doubleSided": True,
                   "color": [0.5, 0.5, 0.5], "materials": anodized('#B8BDC2'), "materialMap": MATERIAL_MAP}
    prefab_camera = {"position": [10.0, 2.0, -12.0], "lookAt": [0.0, 2.6, 0.0], "up": [0, 1, 0],
                     "verticalAngle": 40.0, "horizontalAngle": 40.0, "aspectRatio": 1.0}
    sun = {"type": "directional", "direction": r6([-v for v in toward(SUN_AZIMUTH, SUN_ELEVATION)]),
           "color": [2.2, 2.2, 2.15], "angle": 0.53, "samples": 2}
    prefab = base_scene(256, 256, prefab_camera, [prefab_mesh], [sun])
    with open(os.path.join(SCENES, 'models', 'apollo', 'lm5_eagle.ray'), 'w') as f:
        json.dump(prefab, f, indent=2)

    sun = dict(sun, color=SUN_COLOR)
    station = [CAMERA_POSITION[0], round(CAMERA_POSITION[1] - 1.03 + 1.4, 6), CAMERA_POSITION[2]]
    bake_camera = {"position": station, "lookAt": [station[0], station[1], station[2] + 1.0], "up": [0, 1, 0],
                   "projection": "equirectangular", "sampler": {"type": "stratified", "grid": 2, "seed": 0},
                   "colorModel": "clip"}
    bake = base_scene(BAKE_SIZE[0], BAKE_SIZE[1], bake_camera,
                      [regolith_ground("apollo11_inner.glb", "apollo11_inner_albedo.png"),
                       dict(regolith_ground("apollo11_outer.glb", "apollo11_outer_albedo.png", detail=False),
                            name="far ground")],
                      [dict(sun, samples=1)])
    del bake["settings"]["indirect"]
    bake["settings"]["imageFile"] = "apollo11_surroundings.out"
    with open(os.path.join(SCENES, 'terrain', 'apollo11_bake.ray'), 'w') as f:
        json.dump(bake, f, indent=2)

    camera = {"position": CAMERA_POSITION, "lookAt": CAMERA_LOOK_AT,
              "up": [0, 1, 0], "body": "hasselblad-hdc",
              "sampler": {"type": "stratified", "grid": 2, "seed": 0},
              "colorModel": {"type": "film", "stock": "ektachrome-ms", "shutter": 0.004, "fStop": FILM_FSTOP},
              "lens": {"focusDistance": CAMERA_DISTANCE, "millimetersPerUnit": 1000.0}}
    # 4 cm down: the footpads sank that far into the regolith.
    eagle = {"type": "include", "file": "models/apollo/lm5_eagle.ray", "rotation": LM_ROTATION,
             "position": [0.0, -0.04, 0.0]}
    rock = paint('#7E7B76', 0.8)
    near = ground_at(CAMERA_POSITION[0] * 0.55, CAMERA_POSITION[2] * 0.55, 0.3)
    props = [
            # A rock about 70 cm across and low in the middle foreground, half sunk in the ground.
        {"type": "superquadric", "center": r6(near), "radius": [0.36, 0.12, 0.28], "e1": 1.6, "e2": 1.4,
         "rotation": [0, 30, 0], "color": [0.5, 0.5, 0.5], "materials": rock,
         "bump": {"mode": "height", "texture": {"type": "noise", "scale": 0.08, "octaves": 4, "seed": 2}, "depth": 0.03, "step": 0.004}},
            # The white bag near the left footpad, and a pole at the left (pushed
            # 10 cm in), on the terrain.
        {"type": "cylinder", "base": r6(on_ground(lm_frame([2.6, 0.0, -1.7]), 0.13)), "top": r6(on_ground(lm_frame([2.6, 0.32, -1.7]), 0.13)),
         "radius": 0.13, "capped": True, "color": [0.5, 0.5, 0.5], "materials": paint('#E8E8E6', 0.5)},
        {"type": "cylinder", "base": r6(on_ground(lm_frame([3.6, -0.1, -0.4]))), "top": r6(on_ground(lm_frame([3.6, 0.9, -0.4]))),
         "radius": 0.012, "capped": True, "color": [0.5, 0.5, 0.5], "materials": anodized('#B8BDC2')},
    ]
    objects = [regolith_ground("terrain/apollo11_inner.glb", "terrain/apollo11_inner_albedo.png"), eagle] + props
    scene = base_scene(128, 128, camera, objects, [sun])
    scene["environment"] = {"type": "image", "file": "terrain/apollo11_surroundings.hdr"}
    with open(os.path.join(SCENES, 'as11_40_5927_test.ray'), 'w') as f:
        json.dump(scene, f, indent=2)
    write_flag(os.path.join(SCENES, 'textures', 'flag_1969.png'))
    with open(os.path.join(SCENES, 'showcase_tranquility.ray'), 'w') as f:
        json.dump(showcase(sun, eagle, regolith_ground("terrain/apollo11_inner.glb", "terrain/apollo11_inner_albedo.png")), f, indent=2)
    print("wrote lm5_eagle.ray, terrain/apollo11_bake.ray, as11_40_5927_test.ray, textures/flag_1969.png and showcase_tranquility.ray")


if __name__ == '__main__':
    main()
