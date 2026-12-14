#!/usr/bin/env python3
"""Write the polarizer test and the historic showcase scenes (2026-alpha-0.29.7):

    make_historic_showcases.py [--size W] [--gallery DIR] [scenes]

  - polarizer_test.ray: a mountain lake under a clear sky, the sun high
    behind the camera, through a polarizer turned upright (90 degrees): the
    sky 90 degrees from the sun goes deep blue, and the glare goes off the
    lake (its stones show through) and off the cabin's window, which water
    and glass polarize across the plane of incidence; 240 x 160, a 3 x 3
    stratified sampler.

--gallery DIR also writes the showcases there, each in the manner of a
well-known picture or film and made with the cameras, lenses, filters and
emulsions of 0.29 (--size sets the width, default 960):

  - deep_focus: a low-ceilinged room through a Mitchell BNC with a 35 mm
    lens at f/16 on Super-XX, a glass and bottle a meter off and figures
    far back at the door all sharp, as in Citizen Kane (1941).
  - candlelight: a candlelit card table through the Planar 50 mm f/0.7 wide
    open on Barry Lyndon's cut-down Mitchell, balanced for tungsten, so
    only the faces at the candles' distance are sharp (1975).
  - moonrise: an adobe village at dusk under a rising moon, on an 8 x 10
    view camera through a Wratten 15 (G) filter on Super-XX: the sky goes
    near black and the white crosses and church stand out (after Ansel
    Adams, 1941).
  - colorado, colorado_polarizer: a Rocky Mountain lake on a 4 x 5 view
    camera on Kodachrome, without and with a polarizer.
  - boulevard: an 1840s Paris boulevard on the Giroux daguerreotype camera,
    its plate exposed 15 minutes (after Daguerre, 1838).
  - tintype: a seated sitter before a painted backdrop on a tintype through
    the Petzval portrait lens wide open, the background swirling.
  - helios: a figure before sunlit leaves through the Helios 44-2 at f/2,
    the out-of-focus highlights swirling round the middle.
  - night_street: a wet street at night through the Speed Panchro behind
    the Kowa 2x anamorphic: oval bokeh, lamps and neon in the puddles.
  - studio: a 1950s news set on 525 lines through an image orthicon.

Only the Python standard library is needed, and the scenes come out the
same every time.
"""
import json
import math
import os
import sys


def matte(color, ambient=0.04, diffuse=0.85):
    return [{"type": "ambient", "influence": 1.0, "color": [round(c * ambient / 0.85, 4) for c in color]},
            {"type": "diffuse", "influence": diffuse, "color": color}]


def shiny(color, ambient=0.04, influence=0.3, power=60.0):
    return matte(color, ambient) + [{"type": "specular", "influence": influence, "color": [1.0, 1.0, 1.0], "power": power}]


def lacquer(color, ior=1.5, roughness=0.0, ambient=0.04):
    """A colored surface under a clear coat (glossy paint, varnish)."""
    coat = {"ior": ior}
    if roughness:
        coat["roughness"] = roughness
    return [{"type": "layered", "base": matte(color, ambient), "coat": coat}]


def water(tint, ior=1.33, distance=4.0):
    """Clear water: its surface reflects by the Fresnel equations (and so
    polarizes what it reflects), and the light it lets in is bent into it
    and tinted by how far it goes, so the bed and stones under it show."""
    base = [{"type": "transparent", "influence": 1.0, "color": [1.0, 1.0, 1.0], "indexOfRefraction": ior,
             "attenuationColor": tint, "attenuationDistance": distance}]
    return [{"type": "layered", "base": base, "coat": {"ior": ior, "highlight": False}}]


def box(center, size, materials):
    return {"type": "box", "center": [round(v, 4) for v in center], "size": [round(v, 4) for v in size],
            "color": [0.5, 0.5, 0.5], "materials": materials}


def cylinder(base, top, radius, materials):
    return {"type": "cylinder", "base": [round(v, 4) for v in base], "top": [round(v, 4) for v in top],
            "radius": radius, "capped": True, "color": [0.5, 0.5, 0.5], "materials": materials}


def cone(base, top, radius, materials, top_radius=0.0):
    return {"type": "cone", "base": [round(v, 4) for v in base], "top": [round(v, 4) for v in top],
            "baseRadius": radius, "topRadius": top_radius, "capped": True, "color": [0.5, 0.5, 0.5],
            "materials": materials}


def sphere(center, radius, materials):
    return {"type": "sphere", "center": [round(v, 4) for v in center], "radius": round(radius, 4), "materials": materials}


def plane(y, materials):
    return {"type": "plane", "position": [0.0, y, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
            "materials": materials}


def glow(color, spectrum=None, intensity=1.0):
    material = {"type": "glow", "influence": 1.0, "color": color}
    if intensity != 1.0:
        material["intensity"] = intensity
    if spectrum:
        material["spectrum"] = spectrum
    return [material]


def figure(x, z, height, coat, skin=(0.8, 0.6, 0.48), seated=False, facing=0.0, trousers=None, hat=False):
    """A plain figure, an artist's mannequin: legs, a rounded torso, arms
    at its sides, a neck and a head, standing (or seated) at (x, z) and
    turned facing radians from looking at -z (toward the camera)."""
    H = height
    coat = list(coat)
    legs = list(trousers) if trousers else coat
    sin_f, cos_f = math.sin(facing), math.cos(facing)

    def at(dx, y, dz):
        # dx across the figure, dz forward (toward where it faces).
        return [round(x + dx * cos_f - dz * sin_f, 4), round(y, 4), round(z - dx * sin_f - dz * cos_f, 4)]

    seat = 0.45 * H
    hip = seat if seated else 0.48 * H
    objects = []
    for side in (-1.0, 1.0):
        if seated:
            objects.append(cylinder(at(side * 0.06 * H, hip, 0.0), at(side * 0.06 * H, hip, 0.24 * H), 0.05 * H, matte(legs)))
            objects.append(cylinder(at(side * 0.06 * H, hip, 0.24 * H), at(side * 0.06 * H, 0.0, 0.26 * H), 0.045 * H,
                                    matte(legs)))
        else:
            objects.append(cylinder(at(side * 0.06 * H, 0.0, 0.0), at(side * 0.06 * H, hip, 0.0), 0.05 * H, matte(legs)))
        # Arms, a little out from the shoulders.
        objects.append(cylinder(at(side * 0.17 * H, hip + 0.33 * H, 0.0), at(side * 0.19 * H, hip + 0.06 * H, 0.06 * H),
                                0.032 * H, matte(coat)))
    objects.append({"type": "superquadric", "center": at(0.0, hip + 0.18 * H, 0.0),
                    "radius": [round(0.15 * H, 4), round(0.2 * H, 4), round(0.09 * H, 4)], "e1": 0.7, "e2": 0.8,
                    "rotation": [0.0, round(-math.degrees(facing), 4), 0.0], "materials": matte(coat)})
    neck = hip + 0.36 * H
    head_r = 0.072 * H
    objects.append(cylinder(at(0.0, neck, 0.0), at(0.0, neck + 0.05 * H, 0.0), 0.028 * H, matte(list(skin))))
    objects.append(sphere(at(0.0, neck + 0.05 * H + head_r * 0.85, 0.0), head_r,
                          shiny(list(skin), influence=0.1, power=30.0)))
    if hat:
        top = neck + 0.05 * H + head_r * 1.6
        objects.append(cylinder(at(0.0, top, 0.0), at(0.0, top + 0.012 * H, 0.0), head_r * 1.7, matte([0.06, 0.06, 0.06])))
        objects.append(cylinder(at(0.0, top, 0.0), at(0.0, top + 0.09 * H, 0.0), head_r * 0.95, matte([0.06, 0.06, 0.06])))
    if seated:
        objects.append(box(at(0.0, seat - 0.03 * H, 0.08 * H), [0.3 * H, 0.04 * H, 0.3 * H], matte([0.3, 0.18, 0.1])))
    return objects


def noise2(x, y, seed):
    """Smooth value noise in [-1, 1] (deterministic)."""
    def hash2(i, j):
        n = (i * 374761393 + j * 668265263 + seed * 2147483647) & 0xFFFFFFFF
        n = ((n ^ (n >> 13)) * 1274126177) & 0xFFFFFFFF
        return ((n ^ (n >> 16)) & 0xFFFF) / 32767.5 - 1.0
    i, j = math.floor(x), math.floor(y)
    fx, fy = x - i, y - j
    ux, uy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)
    a, b, c, d = hash2(i, j), hash2(i + 1, j), hash2(i, j + 1), hash2(i + 1, j + 1)
    return (a + (b - a) * ux) + ((c + (d - c) * ux) - (a + (b - a) * ux)) * uy


def fbm(x, y, seed, octaves=6):
    total, amp, freq, norm = 0.0, 1.0, 1.0, 0.0
    for o in range(octaves):
        total += amp * noise2(x * freq, y * freq, seed + o * 17)
        norm += amp
        amp *= 0.5
        freq *= 2.03
    return total / norm


def terrain(x0, x1, z0, z1, nx, nz, height_at, bands, smooth=True):
    """A height field from x0 to x1 and z0 to z1, nx by nz quads, as meshes
    by height: bands is a list of (top, materials, wobble), each face going
    to the first band whose top is above its height (plus a little noise,
    so the snow line isn't straight)."""
    verts, normals = [], []
    heights = []
    for j in range(nz + 1):
        z = z0 + (z1 - z0) * j / nz
        for i in range(nx + 1):
            xx = x0 + (x1 - x0) * i / nx
            h = height_at(xx, z)
            heights.append(h)
            verts.append([round(xx, 3), round(h, 3), round(z, 3)])
    dx, dz = (x1 - x0) / nx, (z1 - z0) / nz
    for j in range(nz + 1):
        for i in range(nx + 1):
            hl = heights[j * (nx + 1) + max(i - 1, 0)]
            hr = heights[j * (nx + 1) + min(i + 1, nx)]
            hd = heights[max(j - 1, 0) * (nx + 1) + i]
            hu = heights[min(j + 1, nz) * (nx + 1) + i]
            n = [-(hr - hl) / (2 * dx), 1.0, -(hu - hd) / (2 * dz)]
            m = math.sqrt(sum(c * c for c in n))
            normals.append([round(c / m, 4) for c in n])
    groups = [[] for _ in bands]
    for j in range(nz):
        for i in range(nx):
            a = j * (nx + 1) + i
            b, c, d = a + 1, a + nx + 1, a + nx + 2
            mid = (heights[a] + heights[b] + heights[c] + heights[d]) / 4.0
            xx = x0 + (i + 0.5) * dx
            zz = z0 + (j + 0.5) * dz
            for k, (top, _, wobble) in enumerate(bands):
                if mid < top + wobble * noise2(xx * 0.05, zz * 0.05, 91):
                    groups[k] += [[a, c, b], [b, c, d]]
                    break
            else:
                groups[-1] += [[a, c, b], [b, c, d]]
    meshes = []
    for (top, materials, _), faces in zip(bands, groups):
        if not faces:
            continue
        used = sorted({v for f in faces for v in f})
        index = {v: k for k, v in enumerate(used)}
        mesh = {"type": "mesh", "vertices": [verts[v] for v in used], "faces": [[index[v] for v in f] for f in faces],
                "doubleSided": True, "color": [0.5, 0.5, 0.5], "materials": materials}
        if smooth:
            # (Normals read back renormalized, so a scene that must save the
            # same after a reload is flat-shaded.)
            mesh["normals"] = [normals[v] for v in used]
            mesh["smooth"] = True
        meshes.append(mesh)
    return meshes


def mountains(x0, x1, z0, z1, nx, nz, peak, seed, ground=0.0, rock=(0.36, 0.34, 0.33), forest=(0.12, 0.22, 0.1),
              snow=(0.92, 0.93, 0.95), snow_line=0.62, tree_line=0.3, smooth=True):
    """A range of ridged mountains peak high, rising from the near edge."""
    def height_at(x, z):
        u = (x - x0) / (x1 - x0)
        v = (z - z0) / (z1 - z0)
        ridge = 1.0 - abs(fbm(x * 0.004, z * 0.004, seed, 6))
        rise = min(1.0, v * 2.2)
        return ground + peak * rise * ridge ** 2.2 * (0.55 + 0.45 * math.sin(u * math.pi))
    bands = [(ground + peak * tree_line, matte(list(forest)), peak * 0.05),
             (ground + peak * snow_line, matte(list(rock)), peak * 0.08),
             (1e9, matte(list(snow), 0.06), 0.0)]
    return terrain(x0, x1, z0, z1, nx, nz, height_at, bands, smooth)


def scene(name, size, grid, camera, objects, lights, background, environment=None, depth=4, extra=None):
    width, height = size
    camera = dict({"up": [0.0, 1.0, 0.0], "aspectRatio": round(width / height, 6),
                   "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": "srgb"}, **camera)
    data = {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": depth, "depthThreshold": 0.01},
        "background": background,
        "camera": camera,
        "objects": objects,
        "lights": lights,
    }
    if environment:
        data["environment"] = environment
    if extra:
        data.update(extra)
    return data


def fov(width, height, sensor, focal):
    h = 2.0 * math.degrees(math.atan(sensor / 2.0 / focal))
    v = 2.0 * math.degrees(math.atan(sensor * height / width / 2.0 / focal))
    return round(v, 4), round(h, 4)


# --- The polarizer --------------------------------------------------------

def lake(name, size, grid, polarizer, lens=None, color_model="srgb", smooth=True, detail=1.0):
    """A mountain lake: a pale shore, stones under the water, pines, a cabin
    with a window, and mountains, under a clear sky with the sun high behind
    the camera (so the sky ahead is about 90 degrees from it)."""
    objects = [
        # The lake bed under the water, and the water over it.
        plane(-0.8, matte([0.42, 0.38, 0.28], 0.5)),
        {"type": "box", "center": [0.0, -1.0, 30.0], "size": [400.0, 2.0, 52.0], "color": [0.5, 0.5, 0.5],
         "materials": water([0.45, 0.7, 0.6])},
        # The shores.
        box([0.0, -0.1, 2.0], [400.0, 0.2, 4.0], matte([0.55, 0.5, 0.4])),
        box([0.0, -0.5, 1028.0], [4000.0, 1.2, 1944.0], matte([0.28, 0.36, 0.18])),
    ]
    # Stones on the bed, seen through the water where the glare goes.
    for i in range(18):
        x = -5.0 + (i * 37 % 19) * 0.55
        z = 5.0 + (i * 11 % 7) * 1.1
        r = 0.25 + (i % 4) * 0.08
        objects.append(sphere([x, -0.8, z + 6.0], r, matte([0.6, 0.55, 0.45], 0.5)))
    # Pines along the far shore.
    for i in range(26):
        x = -36.0 + i * 2.9 + (i * 7 % 5) * 0.4
        h = 4.0 + (i * 13 % 7) * 0.6
        objects.append(cone([x, 0.1, 61.0 + (i % 3)], [x, 0.1 + h, 61.0 + (i % 3)], h * 0.22,
                            matte([0.06, 0.2, 0.08])))
    # The cabin, with its window toward the camera.
    objects += [box([7.0, 1.4, 58.5], [5.0, 2.8, 3.5], matte([0.45, 0.28, 0.16])),
                box([7.0, 3.0, 58.5], [5.6, 0.4, 4.0], matte([0.25, 0.12, 0.1])),
                {"type": "box", "center": [6.0, 1.6, 56.74], "size": [1.6, 1.0, 0.02], "color": [0.5, 0.5, 0.5],
                 "materials": lacquer([0.02, 0.02, 0.03])}]
    # The mountains, snow-capped, across the far side of the valley.
    objects += mountains(-1800.0, 1800.0, 900.0, 2400.0, int(120 * detail), int(50 * detail), 230.0, 7, smooth=smooth)
    # Forested hills between the lake and the range.
    objects += mountains(-900.0, 900.0, 70.0, 700.0, int(90 * detail), int(40 * detail), 45.0, 11, tree_line=2.0,
                         smooth=smooth)
    sun = {"type": "directional", "direction": [0.3, -0.85, 0.42], "color": [1.7, 1.7, 1.7], "angle": 0.53, "samples": 2,
           "spectrum": "d65"}
    sky_light = {"type": "point", "position": [0.0, 60.0, 40.0], "color": [0.18, 0.22, 0.3]}
    environment = {"type": "sky", "zenith": [0.12, 0.28, 0.75], "horizon": [0.6, 0.72, 0.9], "ground": [0.2, 0.2, 0.18]}
    width, height = size
    camera = {"position": [0.0, 9.0, 0.0], "lookAt": [0.0, 2.5, 60.0], "verticalAngle": 36.0,
              "horizontalAngle": round(36.0 * width / height, 4), "colorModel": color_model}
    if lens:
        camera.update(lens)
    if polarizer is not None:
        camera["filters"] = [{"filter": "polarizer", "angle": polarizer}]
    return scene(name, size, grid, camera, objects, [sun, sky_light], [0.4, 0.55, 0.85], environment)


# --- Deep focus -------------------------------------------------------------

def deep_focus(name, size, grid):
    """A low-ceilinged room seen from a low camera: a glass and a bottle on a
    table a meter off, a figure in an armchair at 4 m, and two figures at
    the door 9 m back, all sharp at f/16."""
    objects = [plane(0.0, matte([0.35, 0.32, 0.3])),
               # The ceiling, low enough to be in the picture, with its beams.
               box([0.0, 3.1, 5.0], [9.0, 0.2, 14.0], matte([0.75, 0.72, 0.66])),
               box([-4.5, 1.5, 5.0], [0.2, 3.2, 14.0], matte([0.55, 0.52, 0.48])),
               box([4.5, 1.5, 5.0], [0.2, 3.2, 14.0], matte([0.55, 0.52, 0.48])),
               # The far wall, with its doorway open onto a lit hall.
               box([-2.6, 1.5, 11.0], [3.8, 3.2, 0.2], matte([0.6, 0.57, 0.52])),
               box([2.6, 1.5, 11.0], [3.8, 3.2, 0.2], matte([0.6, 0.57, 0.52])),
               box([0.0, 2.75, 11.0], [1.4, 0.7, 0.2], matte([0.6, 0.57, 0.52])),
               box([0.0, 1.5, 14.0], [6.0, 3.2, 0.2], matte([0.85, 0.83, 0.8]))]
    for i in range(5):
        objects.append(box([0.0, 2.95, 1.0 + i * 2.2], [9.0, 0.12, 0.25], matte([0.3, 0.25, 0.2])))
    # The table in front, and the glass and bottle on it.
    objects += [box([0.15, 0.36, 1.1], [1.0, 0.04, 0.6], lacquer([0.25, 0.14, 0.08], roughness=0.05)),
                cylinder([0.15, 0.0, 1.1], [0.15, 0.34, 1.1], 0.04, matte([0.2, 0.12, 0.07])),
                {"type": "cylinder", "base": [0.25, 0.38, 1.0], "top": [0.25, 0.48, 1.0], "radius": 0.032, "capped": True,
                 "color": [0.5, 0.5, 0.5], "materials": [{"type": "transparent", "influence": 0.9, "color": [1.0, 1.0, 1.0],
                                                           "indexOfRefraction": 1.5},
                                                          {"type": "specular", "influence": 0.4, "color": [1.0, 1.0, 1.0],
                                                           "power": 0.2}]},
                cylinder([0.02, 0.38, 1.12], [0.02, 0.62, 1.12], 0.035, shiny([0.12, 0.2, 0.12], influence=0.5, power=0.2)),
                cylinder([0.02, 0.62, 1.12], [0.02, 0.7, 1.12], 0.013, shiny([0.12, 0.2, 0.12], influence=0.5, power=0.2))]
    # The armchair and its sitter, and the two at the door.
    objects += [box([-1.3, 0.25, 4.4], [0.9, 0.5, 0.8], matte([0.3, 0.12, 0.1])),
                box([-1.3, 0.75, 4.75], [0.9, 1.0, 0.15], matte([0.3, 0.12, 0.1]))]
    objects += figure(-1.3, 4.35, 1.75, (0.12, 0.12, 0.14), seated=True)
    objects += figure(-0.25, 11.6, 1.8, (0.1, 0.1, 0.1))
    objects += figure(0.3, 11.9, 1.7, (0.55, 0.5, 0.45))
    lights = [{"type": "sphereLight", "position": [0.0, 2.4, 12.5], "radius": 0.2, "samples": 4, "color": [1.4, 1.4, 1.4],
               "spectrum": "tungsten"},
              {"type": "spot", "position": [-3.5, 2.6, 2.0], "direction": [2.5, -1.8, 2.4], "angle": 30.0, "falloff": 8.0,
               "color": [1.1, 1.1, 1.1], "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [2.5, 2.5, -0.5], "radius": 0.3, "samples": 4, "color": [0.4, 0.4, 0.4],
               "spectrum": "tungsten"}]
    width, height = size
    lens = {"prescription": "summicron-35mm", "fNumber": 16.0, "focusDistance": 2.4}
    model = {"type": "film", "stock": "super-xx", "shutter": 0.012, "fStop": "lens", "width": 22.0, "grain": 0.6, "seed": 1}
    camera = {"position": [0.35, 0.55, 0.0], "lookAt": [-0.1, 1.15, 8.0], "body": "mitchell-bnc", "lens": lens,
              "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0])


# --- Candlelight ------------------------------------------------------------

def candlelight(name, size, grid):
    """Two card players face to face across a table lit only by its
    candles, through the Planar 50 mm f/0.7 wide open on Barry Lyndon's
    cut-down Mitchell, focused on the far player's face: the near
    player's shoulder and the room behind melt away."""
    objects = [plane(0.0, matte([0.25, 0.18, 0.12])),
               box([0.0, 1.6, 4.2], [10.0, 3.2, 0.2], matte([0.45, 0.36, 0.26])),
               # The table, under a green cloth, and its cards and coins.
               box([0.0, 0.74, 1.6], [1.2, 0.04, 0.9], matte([0.08, 0.3, 0.12])),
               box([0.0, 0.37, 1.6], [1.1, 0.7, 0.8], matte([0.2, 0.1, 0.05]))]
    for x, z in [(-0.25, 1.45), (-0.1, 1.55), (0.12, 1.7), (0.3, 1.5), (0.02, 1.85)]:
        objects.append(box([x, 0.765, z], [0.06, 0.004, 0.09], matte([0.92, 0.9, 0.85])))
    for i in range(6):
        objects.append(cylinder([0.32 + (i % 3) * 0.03, 0.76, 1.75 + (i // 3) * 0.04],
                                [0.32 + (i % 3) * 0.03, 0.765 + (i % 2) * 0.004, 1.75 + (i // 3) * 0.04], 0.012,
                                [{"type": "metal", "influence": 0.9, "metal": "gold", "roughness": 0.2}]))
    # Paintings in gilt frames on the back wall.
    for x, w, color in [(-1.6, 1.0, [0.3, 0.2, 0.12]), (0.5, 1.4, [0.18, 0.22, 0.3]), (2.4, 0.9, [0.35, 0.18, 0.1])]:
        objects.append(box([x, 1.9, 4.08], [w + 0.12, 0.9, 0.04], [{"type": "metal", "influence": 0.9, "metal": "gold",
                                                                     "roughness": 0.3}]))
        objects.append(box([x, 1.9, 4.06], [w, 0.78, 0.02], matte(color)))
    # The near player (back to us, at the left) and the far one, facing us.
    objects += figure(-0.75, 0.95, 1.75, (0.5, 0.12, 0.1), seated=True, facing=math.pi * 0.85, trousers=(0.85, 0.82, 0.75))
    objects += figure(0.1, 2.35, 1.75, (0.12, 0.2, 0.35), seated=True, trousers=(0.85, 0.82, 0.75))
    lights = []
    # Candles: a pair on the table, and sconces on the wall.
    for x, y, z, s in [(-0.2, 0.76, 1.75, 1.0), (0.22, 0.76, 1.62, 1.0), (-2.2, 1.5, 4.05, 0.7), (1.6, 1.5, 4.05, 0.7)]:
        objects.append(cylinder([x, y, z], [x, y + 0.2, z], 0.012, matte([0.9, 0.88, 0.8])))
        objects.append({"type": "sphere", "center": [x, y + 0.225, z], "radius": 0.008,
                        "materials": glow([40.0, 40.0, 40.0], "candle")})
        lights.append({"type": "sphereLight", "position": [x, y + 0.225, z], "radius": 0.014, "samples": 2,
                       "color": [round(0.6 * s, 4)] * 3, "attenuation": "inverseSquare", "distance": 0.5,
                       "spectrum": "candle"})
    lens = {"focusDistance": 3.3}
    camera = {"position": [0.25, 1.3, -0.9], "lookAt": [0.1, 1.42, 2.35], "body": "mitchell-bnc-lyndon", "lens": lens,
              "whiteBalance": "tungsten"}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0], depth=3)


# --- Moonrise ---------------------------------------------------------------

def moonrise(name, size, grid):
    """An adobe village at dusk: white crosses in the churchyard catch the
    last low sun, the church and houses beyond, mountains and a dark sky
    with the rising moon."""
    adobe = [0.72, 0.62, 0.5]
    objects = [plane(0.0, matte([0.35, 0.3, 0.22])),
               # The church: nave, tower, and a belfry.
               box([6.0, 3.0, 70.0], [7.0, 6.0, 16.0], matte(adobe)),
               box([6.0, 5.0, 61.0], [4.0, 10.0, 4.0], matte(adobe)),
               box([6.0, 10.6, 61.0], [2.6, 1.2, 2.6], matte(adobe))]
    # Houses along the road.
    for i in range(12):
        x = -42.0 + i * 6.5 + (i * 7 % 3)
        z = 62.0 + (i * 5 % 4) * 4.0
        if abs(x - 6.0) < 7.0:
            continue
        h = 3.0 + (i % 3) * 0.8
        objects.append(box([x, h * 0.5, z], [5.0, h, 6.0], matte(adobe)))
    # The churchyard's crosses, white, near the camera.
    for i in range(16):
        x = -14.0 + i * 1.9 + (i * 13 % 5) * 0.3
        z = 18.0 + (i * 7 % 6) * 2.5
        h = 1.0 + (i % 3) * 0.2
        objects.append(box([x, h * 0.5, z], [0.12, h, 0.12], matte([0.92, 0.9, 0.85])))
        objects.append(box([x, h * 0.75, z], [0.6, 0.1, 0.12], matte([0.92, 0.9, 0.85])))
    # Brush across the flat, and the mountains far behind.
    for i in range(40):
        x = -40.0 + (i * 37 % 80)
        z = 30.0 + (i * 17 % 25)
        objects.append(sphere([x, 0.2, z], 0.6 + (i % 3) * 0.2, matte([0.2, 0.22, 0.12])))
    objects += mountains(-6000.0, 6000.0, 2500.0, 6000.0, 120, 40, 700.0, 23, rock=(0.3, 0.3, 0.32),
                         forest=(0.16, 0.18, 0.12), snow_line=0.7, tree_line=0.35)
    # The moon, rising over the mountains.
    objects.append(sphere([-400.0, 1500.0, 8000.0], 60.0, glow([6.0, 5.9, 5.6])))
    lights = [{"type": "directional", "direction": [0.9, -0.08, 0.42], "color": [2.0, 1.9, 1.75], "spectrum": "d65"},
              {"type": "point", "position": [0.0, 300.0, 100.0], "color": [0.02, 0.025, 0.04]}]
    environment = {"type": "sky", "zenith": [0.02, 0.05, 0.2], "horizon": [0.16, 0.18, 0.26], "ground": [0.06, 0.06, 0.05],
                   "exponent": 0.6}
    lens = {"fNumber": 32.0, "focusDistance": 40.0}
    model = {"type": "film", "stock": "super-xx", "shutter": 0.015, "fStop": "lens", "width": 245.0, "grain": 0.3, "seed": 1}
    camera = {"position": [0.0, 3.0, 0.0], "lookAt": [2.0, 12.0, 100.0], "body": "view-8x10", "lens": lens,
              "colorModel": model, "filters": [{"filter": "wratten-15"}]}
    return scene(name, size, grid, camera, objects, lights, [0.05, 0.1, 0.4], environment)


# --- The daguerreotype ----------------------------------------------------

def boulevard(name, size, grid):
    """An 1840s Paris boulevard seen from a window: rows of tall houses with
    shuttered windows and mansard roofs, trees, and the empty street (the
    15-minute exposure keeps none of its traffic) but for a man having his
    boots blacked, who stood still long enough."""
    stone = [0.75, 0.7, 0.6]
    objects = [plane(0.0, matte([0.45, 0.42, 0.38])),
               box([0.0, 0.08, 40.0], [8.0, 0.16, 200.0], matte([0.6, 0.57, 0.52]))]
    for side in (-1.0, 1.0):
        for i in range(10):
            z = 12.0 + i * 11.5
            h = 14.0 + (i * 7 % 3) * 2.0
            x = side * (13.0 + (i % 2) * 0.6)
            objects.append(box([x, h * 0.5, z], [8.0, h, 11.0], matte(stone)))
            objects.append(box([x, h + 1.5, z], [7.0, 3.0, 10.0], matte([0.3, 0.3, 0.33])))
            # Windows: dark panes in rows, on the face toward the street.
            face = x - side * 4.02
            for row in range(4):
                for col in range(3):
                    objects.append(box([face, 2.5 + row * 3.0, z - 3.5 + col * 3.5], [0.04, 1.6, 1.0],
                                       matte([0.08, 0.07, 0.07])))
        # Trees along the pavement.
        for i in range(9):
            z = 14.0 + i * 12.0
            x = side * 6.0
            objects.append(cylinder([x, 0.0, z], [x, 3.5, z], 0.2, matte([0.25, 0.2, 0.15])))
            objects.append(sphere([x, 5.5, z], 2.4, matte([0.2, 0.3, 0.14])))
    # The man at the bootblack's, the only people who stayed.
    objects += figure(3.0, 22.0, 1.75, (0.1, 0.1, 0.12))
    objects += figure(3.5, 22.0, 1.75, (0.35, 0.3, 0.25), seated=True, facing=-math.pi * 0.5)
    lights = [{"type": "directional", "direction": [-0.5, -0.7, 0.5], "color": [1.6, 1.6, 1.6], "angle": 0.53,
               "samples": 2, "spectrum": "d65"},
              {"type": "point", "position": [0.0, 80.0, 20.0], "color": [0.3, 0.36, 0.48]}]
    environment = {"type": "sky", "zenith": [0.3, 0.45, 0.85], "horizon": [0.8, 0.85, 0.95], "ground": [0.3, 0.3, 0.28]}
    model = {"type": "film", "stock": "daguerreotype", "shutter": 900.0, "fStop": "lens", "width": 216.0}
    camera = {"position": [-2.0, 12.0, 0.0], "lookAt": [1.0, 5.0, 40.0], "body": "giroux-daguerreotype", "lens": {},
              "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.6, 0.7, 0.9], environment)


# --- The tintype ------------------------------------------------------------

def tintype(name, size, grid):
    """A sitter in a studio of the 1860s: a chair, a draped table and a
    painted backdrop of trees and columns, under a skylight, through the
    Petzval portrait lens wide open on a tintype."""
    objects = [plane(0.0, matte([0.4, 0.35, 0.3])),
               box([0.0, 1.5, 4.5], [8.0, 3.0, 0.1], matte([0.55, 0.55, 0.52]))]
    # The backdrop's painted foliage and columns, in relief so the swirl shows.
    for i in range(60):
        x = -3.0 + (i * 37 % 61) * 0.1
        y = 1.0 + (i * 23 % 19) * 0.1
        objects.append(sphere([x, y, 4.4], 0.06 + (i % 4) * 0.02, shiny([0.8, 0.82, 0.78], influence=0.5, power=0.15)))
    for x in (-1.8, 1.8):
        objects.append(cylinder([x, 0.0, 4.2], [x, 2.8, 4.2], 0.18, shiny([0.85, 0.83, 0.8], influence=0.2)))
    # The draped table and the sitter.
    objects += [cylinder([0.75, 0.0, 2.1], [0.75, 0.75, 2.1], 0.35, matte([0.35, 0.12, 0.1])),
                cylinder([0.75, 0.75, 2.1], [0.75, 0.95, 2.1], 0.07, shiny([0.15, 0.25, 0.55]))]
    objects += figure(0.0, 2.2, 1.75, (0.12, 0.12, 0.14), seated=True)
    lights = [{"type": "rectangleLight", "position": [-1.2, 3.2, 1.0], "edge1": [1.6, 0.0, 0.0], "edge2": [0.0, 0.0, 1.6],
               "samples": 9, "color": [1.3, 1.3, 1.3], "spectrum": "d65"},
              {"type": "point", "position": [2.0, 1.5, -1.0], "color": [0.25, 0.25, 0.25]}]
    width, height = size
    vfov, hfov = fov(width, height, 70.0, 150.0)
    lens = {"prescription": "petzval-portrait", "sensorWidth": 70.0, "millimetersPerUnit": 1000.0, "focusDistance": 3.1}
    model = {"type": "film", "stock": "tintype", "shutter": 0.1, "fStop": "lens", "width": 70.0, "grain": 0.5, "seed": 1}
    camera = {"position": [0.0, 1.25, -0.9], "lookAt": [0.15, 1.0, 2.2], "verticalAngle": vfov, "horizontalAngle": hfov,
              "lens": lens, "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.2, 0.2, 0.2])


# --- The Helios swirl -------------------------------------------------------

def helios(name, size, grid):
    """A figure at 1.8 m before a hedge 14 m back, the sun glinting through
    its leaves, through the Helios 44-2 at f/2: the glints blur into
    ovals that swirl round the middle."""
    objects = [plane(0.0, matte([0.25, 0.32, 0.15])),
               box([0.0, 3.0, 15.0], [40.0, 6.0, 1.0], matte([0.05, 0.12, 0.04]))]
    for i in range(360):
        x = -9.0 + (i * 37 % 101) * 0.18
        y = 0.4 + (i * 53 % 83) * 0.065
        objects.append(sphere([x, y, 14.4], 0.05 + (i % 4) * 0.012,
                              glow([round(2.0 + (i % 3) * 0.8, 3), round(2.2 + (i % 3) * 0.8, 3), round(1.4 + (i % 3) * 0.4, 3)])))
    objects += figure(0.0, 1.8, 1.75, (0.55, 0.15, 0.12))
    lights = [{"type": "directional", "direction": [-0.3, -0.45, -0.85], "color": [1.4, 1.4, 1.4], "spectrum": "d65"},
              {"type": "point", "position": [-2.0, 3.0, -2.0], "color": [0.45, 0.45, 0.45]}]
    lens = {"prescription": "helios-44-2-58mm", "fNumber": 2.0, "focusDistance": 1.8}
    camera = {"position": [0.0, 1.55, 0.0], "lookAt": [0.25, 1.38, 4.0], "body": "leica-m3", "lens": lens}
    return scene(name, size, grid, camera, objects, lights, [0.6, 0.75, 0.95])


# --- The anamorphic night street ---------------------------------------------

def night_street(name, size, grid):
    """A wet street at night: lamps, shop windows and neon signs, and their
    reflections in the road, through the Speed Panchro behind the Kowa 2x
    anamorphic."""
    objects = [plane(0.0, [{"type": "layered", "base": matte([0.06, 0.06, 0.07], 0.0),
                            "coat": {"ior": 1.33, "roughness": 0.04, "highlight": False}}]),
               box([0.0, 0.07, 0.0], [400.0, 0.14, 400.0], matte([0.2, 0.2, 0.2], 0.0))]
    objects[1]["center"] = [-5.5, 0.07, 30.0]
    objects[1]["size"] = [3.0, 0.14, 120.0]
    objects.append(box([5.5, 0.07, 30.0], [3.0, 0.14, 120.0], matte([0.2, 0.2, 0.2], 0.0)))
    lights = []
    for side in (-1.0, 1.0):
        for i in range(8):
            z = 6.0 + i * 9.0
            x = side * 9.0
            h = 8.0 + (i * 5 % 3) * 2.5
            objects.append(box([x, h * 0.5, z], [5.0, h, 8.6], matte([0.28, 0.25, 0.24], 0.0)))
            # A lit shop window.
            objects.append(box([x - side * 2.51, 1.4, z], [0.02, 1.8, 5.0], glow([0.6, 0.5, 0.35], "tungsten")))
        for i in range(5):
            z = 4.0 + i * 14.0
            x = side * 5.2
            objects.append(cylinder([x, 0.0, z], [x, 4.6, z], 0.06, matte([0.1, 0.1, 0.1], 0.0)))
            objects.append(sphere([x - side * 0.4, 4.6, z], 0.12, glow([12.0, 12.0, 12.0], "sodium-high")))
            lights.append({"type": "sphereLight", "position": [x - side * 0.4, 4.6, z], "radius": 0.12, "samples": 2,
                           "color": [0.06, 0.06, 0.06], "attenuation": "inverseSquare", "distance": 3.0,
                           "spectrum": "sodium-high"})
    # Neon signs.
    objects.append({"type": "neon", "path": [[-6.4, 3.0, 12.0], [-6.4, 4.2, 12.0], [-6.4, 4.2, 15.0], [-6.4, 3.0, 15.0]],
                    "closed": True, "radius": 0.05, "intensity": 6.0, "color": [1.0, 0.25, 0.1], "spectrum": "neon"})
    objects.append({"type": "neon", "path": [[6.4, 2.6, 22.0], [6.4, 3.4, 24.0], [6.4, 2.6, 26.0], [6.4, 3.4, 28.0]],
                    "radius": 0.05, "intensity": 6.0, "color": [0.2, 0.6, 1.0], "spectrum": "argon-mercury"})
    objects.append({"type": "text", "string": "HOTEL", "font": "fonts/Lato-Bold.ttf", "size": 1.2, "depth": 0.1,
                    "align": "center", "position": [0.0, 9.0, 80.0], "color": [0.5, 0.5, 0.5],
                    "materials": glow([3.0, 1.0, 1.6])})
    # A car parked at the kerb, its paint lacquered.
    objects += [box([-3.6, 0.65, 18.0], [1.8, 0.7, 4.6], lacquer([0.45, 0.04, 0.05], roughness=0.02)),
                box([-3.6, 1.25, 18.4], [1.6, 0.55, 2.4], lacquer([0.45, 0.04, 0.05], roughness=0.02))]
    for dz in (-1.5, 1.5):
        for dx in (-0.9, 0.9):
            objects.append(cylinder([-3.6 + dx - 0.1, 0.35, 18.0 + dz], [-3.6 + dx + 0.1, 0.35, 18.0 + dz], 0.35,
                                    matte([0.03, 0.03, 0.03], 0.0)))
    objects += figure(2.0, 9.0, 1.8, (0.15, 0.13, 0.12))
    width, height = size
    lens = {"prescription": "speed-panchro-50mm", "attachment": "kowa-anamorphic-2x", "fNumber": 2.0, "focusDistance": 9.0}
    camera = {"position": [0.5, 1.5, 0.0], "lookAt": [0.0, 2.2, 30.0], "body": "mitchell-bnc", "lens": lens,
              "whiteBalance": "tungsten"}
    return scene(name, size, grid, camera, objects, lights, [0.004, 0.005, 0.01], depth=3)


# --- The 1950s studio -------------------------------------------------------

def studio(name, size, grid):
    """A 1950s news set: an anchor at a desk before a map and a clock, a
    microphone, a second camera on its pedestal at the edge of frame, lit by
    studio tungsten lamps, on 525 lines through an image orthicon."""
    objects = [plane(0.0, matte([0.3, 0.28, 0.26])),
               box([0.0, 2.0, 4.0], [10.0, 4.0, 0.1], matte([0.32, 0.3, 0.28])),
               # The map, its continents pale on a dark sea.
               {"type": "box", "center": [-0.9, 1.9, 3.92], "size": [1.8, 1.1, 0.04], "color": [0.5, 0.5, 0.5],
                "materials": [{"type": "ambient", "influence": 1.0, "color": [0.02, 0.02, 0.03]},
                              {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
                               "texture": {"type": "noise", "colors": [[0.12, 0.18, 0.35], [0.8, 0.75, 0.6]],
                                           "scale": 0.25, "seed": 4}}]},
               # The clock.
               {"type": "cylinder", "base": [1.3, 2.2, 3.95], "top": [1.3, 2.2, 3.9], "radius": 0.35, "capped": True,
                "color": [0.5, 0.5, 0.5], "materials": matte([0.9, 0.9, 0.86])},
               box([1.3, 2.32, 3.88], [0.03, 0.25, 0.01], matte([0.05, 0.05, 0.05])),
               box([1.38, 2.2, 3.88], [0.17, 0.03, 0.01], matte([0.05, 0.05, 0.05])),
               # The desk, with a name plate.
               box([0.0, 0.4, 2.0], [2.0, 0.8, 0.7], lacquer([0.35, 0.2, 0.1], roughness=0.1)),
               {"type": "text", "string": "NEWS", "font": "fonts/Lato-Bold.ttf", "size": 0.18, "depth": 0.02,
                "align": "center", "position": [0.0, 0.45, 1.64], "color": [0.5, 0.5, 0.5], "materials": matte([0.9, 0.86, 0.7])},
               # Papers and the microphone.
               box([-0.25, 0.81, 1.9], [0.25, 0.01, 0.32], matte([0.95, 0.95, 0.92])),
               cylinder([0.35, 0.8, 1.85], [0.35, 1.0, 1.85], 0.012, shiny([0.6, 0.6, 0.62], influence=0.6, power=0.2)),
               sphere([0.35, 1.04, 1.85], 0.04, shiny([0.5, 0.5, 0.52], influence=0.6, power=0.2))]
    objects += figure(0.0, 2.45, 1.75, (0.15, 0.15, 0.18), seated=True)
    # The other camera, on its pedestal at the right.
    objects += [cylinder([2.2, 0.0, 1.0], [2.2, 1.2, 1.0], 0.1, matte([0.25, 0.25, 0.26])),
                box([2.2, 1.45, 1.0], [0.5, 0.45, 0.8], shiny([0.3, 0.3, 0.32], influence=0.3)),
                cylinder([2.2, 1.45, 0.58], [2.2, 1.45, 0.45], 0.08, shiny([0.05, 0.05, 0.05], influence=0.5, power=0.15)),
                box([2.2, 1.75, 1.0], [0.2, 0.15, 0.15], glow([2.0, 0.2, 0.15]))]
    lights = [{"type": "sphereLight", "position": [-1.8, 3.0, 0.2], "radius": 0.25, "samples": 4, "color": [1.4, 1.4, 1.4],
               "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [1.8, 2.6, 0.0], "radius": 0.3, "samples": 4, "color": [0.6, 0.6, 0.6],
               "spectrum": "tungsten"},
              {"type": "spot", "position": [0.0, 3.5, 3.5], "direction": [0.0, -2.1, -1.1], "angle": 25.0, "falloff": 8.0,
               "color": [0.8, 0.8, 0.8], "spectrum": "tungsten"}]
    model = {"type": "tube", "tube": "image-orthicon", "lines": 525, "fStop": 32.0, "seed": 1}
    camera = {"position": [-0.4, 1.45, -1.6], "lookAt": [0.2, 1.4, 2.4], "body": "image-orthicon",
              "lens": {"fNumber": 5.6, "focusDistance": 3.6}, "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0])


# --- Lime Grove Studio D, 1963 ----------------------------------------------

def studio_d(name, size, grid):
    """A junkyard at night built on a studio floor, as BBC drama was in 1963:
    a police box under a lamp among crates, a cartwheel, a tin bath and a
    tall gate, with mist on the floor, lit hard from the lighting grid, seen
    by a Pye Mk III through its Cooke Ortal 50 mm on 405 lines."""
    blue = [0.06, 0.1, 0.22]
    objects = [plane(0.0, matte([0.18, 0.17, 0.16])),
               # The cyclorama, black, beyond the set.
               box([0.0, 4.0, 12.0], [30.0, 8.0, 0.2], matte([0.02, 0.02, 0.02], 0.0)),
               # The tall wooden gate and fence across the back.
               box([0.0, 1.6, 7.0], [12.0, 3.2, 0.12], matte([0.26, 0.22, 0.17])),
               {"type": "text", "string": "SCRAP MERCHANT", "font": "fonts/Lato-Bold.ttf", "size": 0.3, "depth": 0.02,
                "align": "center", "position": [-1.6, 2.5, 6.92], "color": [0.5, 0.5, 0.5], "materials": matte([0.85, 0.85, 0.8])}]
    # The fence's planks.
    for i in range(25):
        x = -6.0 + i * 0.5
        objects.append(box([x, 1.6, 6.92], [0.05, 3.2, 0.04], matte([0.12, 0.1, 0.08])))
    # The police box: base, body, corner posts, panelled sides, the sign
    # boxes and the lamp.
    bx, bz = 0.6, 4.2
    objects += [box([bx, 0.06, bz], [1.5, 0.12, 1.5], matte(blue)),
                box([bx, 1.3, bz], [1.25, 2.36, 1.25], matte(blue)),
                box([bx, 2.62, bz], [1.4, 0.28, 1.4], matte(blue)),
                box([bx, 2.84, bz], [1.2, 0.16, 1.2], matte(blue)),
                cylinder([bx, 2.92, bz], [bx, 3.02, bz], 0.18, matte(blue)),
                cylinder([bx, 3.02, bz], [bx, 3.28, bz], 0.09, glow([3.0, 3.0, 2.8], "tungsten")),
                {"type": "text", "string": "POLICE BOX", "font": "fonts/Lato-Bold.ttf", "size": 0.14, "depth": 0.01,
                 "align": "center", "position": [bx, 2.58, bz - 0.71], "color": [0.5, 0.5, 0.5],
                 "materials": glow([0.9, 0.9, 0.86], "tungsten")}]
    for dx in (-0.66, 0.66):
        for dz in (-0.66, 0.66):
            objects.append(box([bx + dx, 1.3, bz + dz], [0.16, 2.5, 0.16], matte(blue)))
    for side in (-0.31, 0.31):
        for k in range(3):
            y = 0.55 + k * 0.62
            objects.append(box([bx + side, y, bz - 0.64], [0.48, 0.5, 0.03], matte([0.05, 0.085, 0.19])))
        # The windows at the top.
        objects.append(box([bx + side, 2.18, bz - 0.64], [0.48, 0.42, 0.03], glow([0.5, 0.48, 0.4], "tungsten")))
    objects.append(box([bx - 0.31, 1.45, bz - 0.66], [0.32, 0.36, 0.01], matte([0.9, 0.9, 0.86])))
    # Junk: crates, a cartwheel, a tin bath, a dressmaker's dummy's stand, drums.
    for (x, z, s, turn) in ((-2.4, 3.2, 0.7, 0.0), (-2.9, 4.1, 0.9, 0.0), (-2.6, 4.0, 0.5, 0.0), (2.6, 5.4, 0.8, 0.0)):
        objects.append(box([x, s / 2.0 + (0.9 if (x, z) == (-2.6, 4.0) else 0.0), z], [s, s, s], matte([0.3, 0.25, 0.18])))
    objects.append({"type": "torus", "center": [-1.6, 0.62, 5.6], "majorRadius": 0.55, "minorRadius": 0.05,
                    "rotation": [90.0, 20.0, 0.0], "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.16, 0.12])})
    for k in range(8):
        a = math.radians(k * 22.5 + 20.0)
        objects.append(cylinder([-1.6, 0.62, 5.6], [-1.6 + 0.52 * math.cos(a) * math.cos(math.radians(20.0)), 0.62 + 0.52 * math.sin(a),
                                                     5.6 - 0.52 * math.cos(a) * math.sin(math.radians(20.0))], 0.025, matte([0.2, 0.16, 0.12])))
    objects.append(cylinder([2.4, 0.0, 3.4], [2.4, 0.9, 3.4], 0.3, shiny([0.35, 0.35, 0.36], influence=0.4, power=0.3)))
    objects.append(cylinder([2.95, 0.0, 3.8], [2.95, 0.9, 3.8], 0.3, shiny([0.3, 0.2, 0.15], influence=0.3, power=0.3)))
    objects.append({"type": "cylinder", "base": [1.9, 0.0, 2.4], "top": [1.9, 0.35, 2.4], "radius": 0.45,
                    "color": [0.5, 0.5, 0.5], "materials": shiny([0.4, 0.4, 0.42], influence=0.5, power=0.25)})
    # A man in a long coat and hat, by the gate.
    objects += figure(-1.0, 2.6, 1.82, (0.05, 0.06, 0.1), facing=30.0, hat=True)
    lights = [{"type": "spot", "position": [-3.0, 6.0, -1.0], "direction": [3.4, -5.6, 5.2], "angle": 28.0, "falloff": 6.0,
               "color": [1.6, 1.6, 1.6], "spectrum": "tungsten"},
              {"type": "spot", "position": [2.0, 5.5, 9.0], "direction": [-1.4, -5.2, -4.8], "angle": 30.0, "falloff": 6.0,
               "color": [1.0, 1.0, 1.0], "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [bx, 3.15, bz], "radius": 0.09, "samples": 2, "color": [0.15, 0.15, 0.14],
               "attenuation": "inverseSquare", "distance": 1.5, "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [1.5, 2.5, -3.0], "radius": 0.4, "samples": 2, "color": [0.12, 0.12, 0.12],
               "spectrum": "tungsten"}]
    model = {"type": "tube", "tube": "image-orthicon", "lines": 405, "fStop": 28.0, "seed": 1}
    camera = {"position": [-0.8, 1.6, -6.0], "lookAt": [0.1, 1.55, 4.0], "body": "pye-mk3",
              "lens": {"fNumber": 5.6, "focusDistance": 9.0}, "colorModel": model}
    mist = {"haze": {"color": [0.6, 0.6, 0.62], "density": 0.06, "heightFalloff": 3.0, "baseHeight": 0.0}}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0], depth=3, extra=mist)


INCH = 0.0254


def roundel_wall(cx, cz, turn, width, doors=False, height=125.0 * INCH):
    """A wall flat of Brachacki's set, as Tony Farrell measured it (TARDIS
    Builders, 2013): 125 in tall, set with 25 in roundels 27 in apart up each
    column and the columns 24 in apart, alternate columns half a roundel
    higher, so they break the top and bottom edges. The roundels are holes
    cut through the flat, backed by translucent mouldings lit from behind.
    With doors, the two leaves of the main doors stand in its middle."""
    a = math.radians(turn)
    ux, uz = math.cos(a), math.sin(a)        # along the wall
    nx, nz = -math.sin(a), math.cos(a)       # out of it, away from the room
    depth = 1.5 * INCH
    green = matte([0.66, 0.72, 0.62])        # TX23, the BBC's pale green
    holes = []
    columns = int((width - 3.0 * INCH) / (24.0 * INCH))
    for col in range(columns):
        u = (col - (columns - 1) / 2.0) * 24.0 * INCH
        first = (1.125 + 12.5) * INCH if col % 2 == 0 else (1.125 + 12.5 - 13.5) * INCH
        y = first
        while y - 12.5 * INCH < height:
            x, z = cx + ux * u, cz + uz * u
            holes.append({"type": "cylinder", "base": [round(x - nx * depth, 4), round(y, 4), round(z - nz * depth, 4)],
                          "top": [round(x + nx * depth, 4), round(y, 4), round(z + nz * depth, 4)],
                          "radius": round(12.5 * INCH, 4), "capped": True, "color": [0.5, 0.5, 0.5], "materials": green})
            y += 27.0 * INCH
    slab = {"type": "box", "center": [cx, height / 2.0, cz], "size": [width, height, depth], "rotation": [0.0, -turn, 0.0],
            "color": [0.5, 0.5, 0.5], "materials": green}
    out = [{"type": "csg", "operation": "difference", "objects": [slab] + holes},
           # The translucent mouldings behind, lit from behind.
           {"type": "box", "center": [round(cx + nx * 0.12, 4), height / 2.0, round(cz + nz * 0.12, 4)],
            "size": [width, height, 0.02], "rotation": [0.0, -turn, 0.0], "color": [0.5, 0.5, 0.5],
            "materials": glow([0.75, 0.76, 0.72], "fluorescent")}]
    if doors:
        # The seam between the two leaves and the frame round them, 84 in tall.
        for du, w in ((0.0, 0.6 * INCH), (-36.0 * INCH, 1.0 * INCH), (36.0 * INCH, 1.0 * INCH)):
            out.append({"type": "box", "center": [round(cx + ux * du - nx * depth * 0.6, 4), 42.0 * INCH, round(cz + uz * du - nz * depth * 0.6, 4)],
                        "size": [w, 84.0 * INCH, 0.01], "rotation": [0.0, -turn, 0.0], "color": [0.5, 0.5, 0.5],
                        "materials": matte([0.08, 0.08, 0.08])})
        out.append({"type": "box", "center": [round(cx - nx * depth * 0.6, 4), 84.0 * INCH, round(cz - nz * depth * 0.6, 4)],
                    "size": [73.0 * INCH, 1.0 * INCH, 0.01], "rotation": [0.0, -turn, 0.0], "color": [0.5, 0.5, 0.5],
                    "materials": matte([0.08, 0.08, 0.08])})
    return out


def control_room(name, size, grid):
    """The time machine's control room as Peter Brachacki designed it for the
    BBC in 1963, after Tony Farrell's measurements of the set (TARDIS
    Builders, 2013): pale green roundel walls 125 in tall, the main doors'
    wall 161 in wide and the others 148 in, a photo blow-up of roundels on a
    12 by 10 ft stretcher, the fault locator's computer banks at the back
    behind 48 in perspex screens, a lighting column, and the hexagonal console
    (Vargr's model, which is not part of Ray) on its metal floor plate 140 in
    across, a beige hexagon of the same size before it, on a pale blue floor.
    Shot from beyond the missing fourth wall by the Pye Mk III on 405 lines.
    Written only with --console DIR."""
    objects = [plane(0.0, matte([0.55, 0.62, 0.7])),
               box([0.0, 4.0, 14.0], [30.0, 8.0, 0.2], matte([0.02, 0.02, 0.02], 0.0))]
    cx, cz = 0.0, 1.0                        # the console
    plate = 70.0 * INCH                      # the floor plates' corner radius
    def hexagon(x, z, r, y, materials):
        ring = [[round(x + r * math.cos(math.radians(60.0 * k)), 4), y, round(z + r * math.sin(math.radians(60.0 * k)), 4)]
                for k in range(6)]
        return {"type": "mesh", "vertices": [[x, y, z]] + ring, "faces": [[0, 1 + k, 1 + (k + 1) % 6] for k in range(6)],
                "doubleSided": True, "color": [0.5, 0.5, 0.5], "materials": materials}
    objects.append(hexagon(cx, cz, plate, 0.004, shiny([0.6, 0.6, 0.62], influence=0.4, power=0.15)))
    objects.append(hexagon(cx - 2.6, cz - 1.5, plate, 0.003, matte([0.72, 0.66, 0.52])))
    # The walls: the main doors' at the left, turned toward the camera; the
    # photo blow-up behind it; the fault locator across the back; two 3D
    # walls at the right.
    objects += roundel_wall(-4.6, 0.6, 60.0, 161.0 * INCH, doors=True)
    # The photo blow-up: a print of roundels on a 12 by 10 ft stretcher.
    a = math.radians(25.0)
    px, pz = -3.6, 4.4
    objects.append({"type": "box", "center": [px, 72.0 * INCH, pz], "size": [120.0 * INCH, 144.0 * INCH, 0.03],
                    "rotation": [0.0, -25.0, 0.0], "color": [0.5, 0.5, 0.5], "materials": matte([0.66, 0.72, 0.62])})
    for col in range(5):
        for row in range(5):
            u = (col - 2) * 24.0 * INCH
            y = (16.0 + row * 27.0 + (13.5 if col % 2 else 0.0)) * INCH
            objects.append({"type": "disc", "center": [round(px + math.cos(a) * u + math.sin(a) * 0.02, 4), round(y, 4),
                                                       round(pz + math.sin(a) * u - math.cos(a) * 0.02, 4)],
                            "radius": round(12.5 * INCH, 4), "rotation": [90.0, -25.0, 0.0], "color": [0.5, 0.5, 0.5],
                            "materials": matte([0.48, 0.5, 0.46])})
    objects += roundel_wall(3.0, 4.6, -20.0, 148.0 * INCH)
    objects += roundel_wall(5.0, 1.6, -70.0, 148.0 * INCH)
    # The fault locator: computer banks across the back, their faces set with
    # rows of lamps and dials.
    for k in range(4):
        x = -1.6 + k * 1.22
        objects.append(box([x, 1.07, 5.0], [1.2, 2.13, 0.6], matte([0.6, 0.65, 0.58])))
        for r in range(4):
            for c in range(6):
                lx, ly = x - 0.45 + c * 0.18, 0.9 + r * 0.25
                if (r + c + k) % 3 == 0:
                    objects.append(sphere([round(lx, 4), round(ly, 4), 4.69], 0.025, glow([1.8, 1.8, 1.6], "tungsten")))
                else:
                    objects.append({"type": "disc", "center": [round(lx, 4), round(ly, 4), 4.695], "radius": 0.045,
                                    "rotation": [90.0, 0.0, 0.0], "color": [0.5, 0.5, 0.5], "materials": matte([0.15, 0.15, 0.15])})
    # The scanner, raised on a stand to the left of the banks.
    objects += [cylinder([-2.6, 0.0, 4.3], [-2.6, 1.6, 4.3], 0.05, matte([0.2, 0.2, 0.2])),
                box([-2.6, 1.95, 4.3], [0.9, 0.7, 0.45], matte([0.3, 0.3, 0.3])),
                box([-2.6, 1.95, 4.07], [0.72, 0.54, 0.01], glow([0.35, 0.38, 0.4], "fluorescent"))]
    # Perspex screens before the banks, 48 in wide and 120 in tall.
    # (At the left, between the banks and the photo blow-up, angled.)
    a = math.radians(-50.0)
    for k in range(2):
        u = (k + 0.5) * 48.0 * INCH
        x, z = -1.95 - math.cos(a) * u, 4.75 + math.sin(a) * u
        objects.append({"type": "box", "center": [round(x, 4), 60.0 * INCH, round(z, 4)], "size": [47.0 * INCH, 120.0 * INCH, 0.012],
                        "rotation": [0.0, 50.0, 0.0], "color": [0.5, 0.5, 0.5],
                        "materials": water([0.85, 0.9, 0.95], ior=1.49, distance=0.5)})
    # The lighting column: fluorescent tubes behind dark blue perspex.
    objects.append({"type": "box", "center": [2.4, 1.6, 3.6], "size": [0.5, 3.2, 0.5], "color": [0.5, 0.5, 0.5],
                    "materials": water([0.35, 0.4, 0.6], ior=1.49, distance=0.6)})
    for dx in (-0.12, 0.0, 0.12):
        objects.append(cylinder([2.4 + dx, 0.1, 3.6], [2.4 + dx, 3.1, 3.6], 0.02, glow([2.5, 2.5, 2.4], "fluorescent")))
    # The console: Vargr's model of the 1963 console (CC BY-NC, not part of
    # Ray), assembled by tools/assemble_vargr_console.py into CONSOLE.
    body = [{"type": "ambient", "influence": 0.04, "color": [0.6, 0.66, 0.56]},
            {"type": "diffuse", "influence": 0.85, "color": [0.6, 0.66, 0.56]},
            {"type": "specular", "influence": 0.25, "color": [1.0, 1.0, 1.0], "power": 0.2}]
    lit = [{"type": "ambient", "influence": 1.0, "color": [1.6, 1.6, 1.5]}]
    for part, materials in (("body", body), ("panels", body), ("rotor", water([0.92, 0.94, 0.96], ior=1.5, distance=2.0)),
                            ("drum", lit)):
        objects.append({"type": "mesh", "file": os.path.join(CONSOLE, part + ".obj"), "doubleSided": True,
                        "color": [0.5, 0.5, 0.5], "materials": materials})
    objects += figure(-1.55, 0.7, 1.72, (0.08, 0.08, 0.08), facing=-60.0, trousers=(0.25, 0.24, 0.22))
    lights = [{"type": "spot", "position": [-3.0, 6.5, -2.5], "direction": [3.0, -5.5, 3.5], "angle": 40.0, "falloff": 6.0,
               "color": [1.2, 1.2, 1.2], "spectrum": "tungsten"},
              {"type": "spot", "position": [3.5, 6.5, -2.0], "direction": [-3.5, -5.8, 3.0], "angle": 40.0, "falloff": 6.0,
               "color": [0.8, 0.8, 0.8], "spectrum": "tungsten"},
              {"type": "spot", "position": [0.0, 6.5, -1.0], "direction": [0.0, -4.5, 5.6], "angle": 45.0, "falloff": 4.0,
               "color": [1.0, 1.0, 1.0], "spectrum": "tungsten"},
              {"type": "spot", "position": [-3.5, 6.0, 1.0], "direction": [0.5, -4.0, 3.0], "angle": 35.0, "falloff": 4.0,
               "color": [0.7, 0.7, 0.7], "spectrum": "tungsten"}]
    model = {"type": "tube", "tube": "image-orthicon", "lines": 405, "fStop": 32.0, "seed": 2}
    camera = {"position": [-0.3, 1.75, -8.5], "lookAt": [0.0, 1.4, 2.4], "body": "pye-mk3",
              "lens": {"fNumber": 5.6, "focusDistance": 9.5}, "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0], depth=5)

CONSOLE = None      # where tools/assemble_vargr_console.py wrote the console

SHOWCASES = {
    "deep_focus": (deep_focus, 22.0 / 16.0, 6),
    "candlelight": (candlelight, 22.0 / 16.0, 10),
    "moonrise": (moonrise, 10.0 / 8.0, 5),
    "boulevard": (boulevard, 216.0 / 162.0, 5),
    "tintype": (tintype, 4.0 / 5.0, 8),
    "helios": (helios, 3.0 / 2.0, 10),
    "night_street": (night_street, 2.39, 8),
    "studio": (studio, 4.0 / 3.0, 5),
    "studio_d": (studio_d, 4.0 / 3.0, 5),
    "control_room_vargr": (control_room, 4.0 / 3.0, 5),
}


def main():
    args = sys.argv[1:]
    width = 960
    gallery = None
    if "--size" in args:
        i = args.index("--size")
        width = int(args[i + 1])
        del args[i:i + 2]
    global CONSOLE
    if "--console" in args:
        i = args.index("--console")
        CONSOLE = os.path.abspath(args[i + 1])
        del args[i:i + 2]
    if "--gallery" in args:
        i = args.index("--gallery")
        gallery = args[i + 1]
        del args[i:i + 2]
    scenes = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    out = [(scenes, "polarizer_test", lake("polarizer_test", (240, 160), 3, 90.0, smooth=False, detail=0.3))]
    if gallery:
        for name, (make, aspect, grid) in SHOWCASES.items():
            if name == "control_room_vargr" and CONSOLE is None:
                continue
            out.append((gallery, name, make(name, (width, int(round(width / aspect))), grid)))
        size = (width, int(round(width * 4.0 / 5.0)))
        lens = {"body": "view-4x5", "lens": {"fNumber": 22.0, "focusDistance": 20.0}}
        kodachrome = {"type": "film", "stock": "kodachrome-25", "shutter": 0.05, "fStop": "lens", "width": 120.0,
                      "grain": 0.3, "seed": 1}
        out.append((gallery, "colorado", lake("colorado", size, 5, None, lens, kodachrome)))
        out.append((gallery, "colorado_polarizer", lake("colorado_polarizer", size, 5, 90.0, lens, kodachrome)))
        for angle in (None, 0.0, 90.0):
            label = "none" if angle is None else str(int(angle))
            out.append((gallery, "polarizer_" + label, lake("polarizer_" + label, (480, 320), 4, angle)))
    for folder, name, data in out:
        path = os.path.join(folder, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
