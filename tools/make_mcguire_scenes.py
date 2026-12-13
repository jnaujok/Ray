#!/usr/bin/env python3
"""Writes the showcase scenes from Morgan McGuire's Computer Graphics Archive.

    Morgan McGuire, Computer Graphics Archive, July 2017
    (https://casual-effects.com/data)

The archive's scenes are not in the repository. Fetch them first, then write
the scenes:

    sh tools/fetch_mcguire_models.sh
    python3 tools/make_mcguire_scenes.py [--size 1920x1080] [names...]

Each scene's OBJ is split by material into models/mcguire/<scene>/ray/ (Ray
reads OBJ geometry, texture coordinates and normals, but not MTL materials), and
scenes/mcguire_<scene>.ray brings the pieces in as meshes, each wearing Ray
materials translated from its MTL entry, or chosen by hand where the MTL says
too little (glass, metals, lamps). Parts drawn through an alpha mask (an MTL
map_d, or a map_Kd with an alpha channel) get Ray's alpha cut-out (a mesh's
"cutout"), so leaves render as leaves and cast leaf-shaped shadows. Glass
throws shadows as if it were opaque, so window panes that sunlight comes in
through are left out.

Licenses and credits, as the archive gives them, are in SCENES below and shown
beside each render in the gallery.
"""

import argparse
import json
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mcguire_obj  # noqa: E402

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
SCENES_DIR = os.path.join(ROOT, "scenes")
MODELS = os.path.join(ROOT, "models", "mcguire")
REL = "../models/mcguire"  # the models, as the scenes in scenes/ name them


# ---------------------------------------------------------------- materials

def image(path, srgb=True, scale=(1.0, 1.0)):
    rel = os.path.relpath(path, SCENES_DIR).replace(os.sep, "/")
    return {"type": "image", "file": rel, "scale": list(scale), "offset": [0.0, 0.0], "repeat": True, "srgb": srgb}


def pbr(color, roughness=0.5, metallic=0.0, texture=None, ior=1.5):
    m = {"type": "pbr", "color": [round(c, 4) for c in color], "metallic": metallic,
         "roughness": round(roughness, 4), "ior": ior}
    if texture:
        m["texture"] = texture
    return m


def matte(color, texture=None):
    m = {"type": "diffuse", "influence": 1.0, "color": [round(c, 4) for c in color]}
    if texture:
        m["texture"] = texture
    return [m]


def glass(tint=(1.0, 1.0, 1.0), ior=1.5, roughness=0.0):
    t = {"type": "transparent", "influence": 0.92, "color": list(tint), "indexOfRefraction": ior}
    if roughness:
        t["roughness"] = roughness
    return [t, {"type": "reflective", "influence": 0.06, "color": [1.0, 1.0, 1.0]},
            {"type": "specular", "influence": 0.4, "color": [1.0, 1.0, 1.0], "power": 0.08,
             "indexOfRefraction": ior, "materialHighlight": False}]


def metal(name, roughness=0.0):
    return [{"type": "metal", "metal": name, "roughness": roughness}]


def glow(color, intensity, samples=0):
    g = {"type": "glow", "color": list(color), "intensity": intensity}
    if samples:
        g["samples"] = samples
    return [g]


def _alpha_cuts(path):
    """Whether a PNG has transparency (an alpha channel or tRNS) that cuts
    anything away (some alpha below one half), so an image whose alpha is all
    opaque doesn't make its faces pay for the test."""
    try:
        from PIL import Image
    except ImportError:
        return False
    with Image.open(path) as im:
        if im.mode in ("RGBA", "LA") or (im.mode == "P" and "transparency" in im.info):
            alpha = im.convert("RGBA").getchannel("A")
            return alpha.getextrema()[0] < 128
    return False


def cutout_for(entry, mtl_dir, cutoff=0.5):
    """The mesh "cutout" for an MTL entry, or None: its map_d (read by its
    alpha if it has one, else by its luminance, as a black and white mask), or
    else its map_Kd's alpha where that cuts anything away."""
    mask = mcguire_obj.texture_path(mtl_dir, entry.get("map_d"))
    channel = None
    if mask and mask.lower().endswith(".png"):
        channel = "alpha" if _alpha_cuts(mask) else "luminance"
    else:
        mask = mcguire_obj.texture_path(mtl_dir, entry.get("map_Kd"))
        if mask and mask.lower().endswith(".png") and _alpha_cuts(mask):
            channel = "alpha"
    if not channel:
        return None
    rel = os.path.relpath(mask, SCENES_DIR).replace(os.sep, "/")
    return {"image": {"file": rel, "scale": [1.0, 1.0], "offset": [0.0, 0.0], "repeat": True},
            "channel": channel, "cutoff": cutoff}


def translate(entry, mtl_dir, lamp_samples=8, bump_depth=0.01, bump_step=0.002):
    """Ray materials for an MTL entry, and a bump map if it has one."""
    kd = mcguire_obj.numbers(entry.get("Kd"), [0.8, 0.8, 0.8])
    ks = mcguire_obj.numbers(entry.get("Ks"), [0.0, 0.0, 0.0])
    ke = mcguire_obj.numbers(entry.get("Ke"), [0.0, 0.0, 0.0])
    ns = mcguire_obj.numbers(entry.get("Ns"), [10.0])[0]
    d = mcguire_obj.numbers(entry.get("d"), [1.0])[0]
    if "Tr" in entry and "d" not in entry:
        d = 1.0 - mcguire_obj.numbers(entry.get("Tr"), [0.0])[0]
    tex_path = mcguire_obj.texture_path(mtl_dir, entry.get("map_Kd"))
    bump_path = mcguire_obj.texture_path(mtl_dir, entry.get("map_bump") or entry.get("bump") or entry.get("map_Bump"))

    bump = None
    if bump_path:
        bump = {"texture": image(bump_path, srgb=False), "mode": "height", "depth": bump_depth, "step": bump_step}

    if max(ke) > 0.0:
        # The archive's emitters are lamps and window panels: make them lights.
        peak = max(ke)
        return glow([c / peak for c in ke], peak, samples=lamp_samples), bump
    if d < 0.3:
        return glass(), bump

    # Ns is a Phong exponent; with almost no Ks the surface is matte whatever Ns says.
    roughness = max(0.04, min(1.0, math.sqrt(2.0 / (ns + 2.0))))
    if max(ks) < 0.03:
        roughness = max(roughness, 0.8)
    elif max(ks) < 0.12:
        roughness = max(roughness, 0.35)
    texture = image(tex_path) if tex_path else None
    if texture:
        color = [1.0, 1.0, 1.0]
    else:
        color = kd
    if not texture and max(kd) < 0.02 and max(ks) > 0.3:
        return [pbr([min(1.0, c * 1.1) for c in ks], roughness=roughness * 0.5, metallic=1.0)], bump
    return [pbr(color, roughness=roughness, texture=texture)], bump


# ---------------------------------------------------------------- scenes

ARCHIVE = "Morgan McGuire, Computer Graphics Archive, July 2017 (https://casual-effects.com/data)"

SCENES = {
    "breakfast_room": {
        "title": "The breakfast room",
        "obj": "breakfast_room/breakfast_room.obj",
        "credit": "Wig42 (Blend Swap); marble texture public domain (hugolj); materials and geometry "
                  "corrected by Morgan McGuire; first used in research by Benedikt Bitterli",
        "license": "CC BY 3.0",
    },
    "salle_de_bain": {
        "title": "La Salle de Bain",
        "obj": "salle_de_bain/salle_de_bain.obj",
        "credit": "Nacimus Ait Cherif; first used in research by Benedikt Bitterli; converted to OBJ by "
                  "Nicholas Hull (NVIDIA) and Morgan McGuire",
        "license": "CC BY 3.0",
    },
    "living_room": {
        "title": "The living room",
        "obj": "living_room/living_room.obj",
        "credit": "Jay (2012, \"The White Room\", Blend Swap); first used in research by Benedikt Bitterli; "
                  "converted to OBJ by Nicholas Hull (NVIDIA), materials by Morgan McGuire",
        "license": "CC BY 3.0",
    },
    "fireplace_room": {
        "title": "The fireplace room",
        "obj": "fireplace_room/fireplace_room.obj",
        "credit": "Wig42; first used in research by Benedikt Bitterli; converted to OBJ by Nicholas Hull "
                  "(NVIDIA), materials by Morgan McGuire",
        "license": "CC BY 3.0",
    },
    "sponza": {
        "title": "Crytek Sponza",
        "obj": "sponza/sponza.obj",
        "credit": "Frank Meinl, Crytek (2010), after Marko Dabrovic's Sponza; prepared by Morgan McGuire",
        "license": "CC BY 3.0",
    },
    "bmw": {
        "title": "The BMW",
        "obj": "bmw/bmw.obj",
        "credit": "Mike Pan (a Blender demo) and Morgan McGuire",
        "license": "CC0 (public domain)",
    },
    "sports_car": {
        "title": "The sports car",
        "obj": "sports_car/sportsCar.obj",
        "credit": "Yasutoshi Mori (2015); converted to OBJ by Jamie Lesser",
        "license": "CC BY 4.0",
    },
    "san_miguel": {
        "title": "San Miguel",
        "obj": "san_miguel/san-miguel.obj",
        "credit": "Guillermo M. Leal Llaguno (Evolución Visual), after a hacienda in San Miguel de Allende; "
                  "2017 version by Morgan McGuire, Guedis Cardenas, Michael Mara (Williams College) and "
                  "Nicholas Hull (NVIDIA)",
        "license": "CC BY 3.0",
    },
    "bistro": {
        "title": "Amazon Lumberyard Bistro (exterior)",
        "obj": "bistro/Exterior/exterior.obj",
        "split": "bistro/ray_exterior",
        "credit": "Amazon Lumberyard (2017), released in NVIDIA's Open Research Content Archive; materials "
                  "remastered by Morgan McGuire",
        "license": "CC BY 4.0",
    },
    "bistro_interior": {
        "title": "Amazon Lumberyard Bistro (interior)",
        "obj": "bistro/Interior/interior.obj",
        "split": "bistro/ray_interior",
        "credit": "Amazon Lumberyard (2017), released in NVIDIA's Open Research Content Archive; materials "
                  "remastered by Morgan McGuire",
        "license": "CC BY 4.0",
    },
    "lpshead": {
        "title": "The LPS head",
        "obj": "lpshead/head.OBJ",
        "credit": "I-R Entertainment Ltd. (Lee Perry-Smith's scan of his head); prepared by Morgan McGuire "
                  "and Guedis Cardenas",
        "license": "CC BY 3.0",
    },
}


def meshes(name, transform, overrides=None, drop=(), smooth=True, double_sided=True, bumps=True,
           lamp_samples=8, bump_depth=0.01, bump_step=0.002, extra=None, cutouts=False):
    """One mesh a material of the scene's OBJ, with its translated materials.

    transform: the meshes' scale, rotation and translation fields.
    overrides: {material name: Ray materials list, or (materials, bump)}; names
    are matched exactly, then as a lowercase substring.
    drop: material names (or lowercase substrings) left out.
    cutouts: give parts drawn through an alpha mask their cut-out (off for the
    scenes 0.33.2 rendered before Ray had them, so they stay as they were).
    """
    spec = SCENES[name]
    obj = os.path.join(MODELS, spec["obj"])
    out_dir = os.path.join(MODELS, spec["split"]) if "split" in spec else os.path.join(MODELS, name, "ray")
    info, mtllib, _ = mcguire_obj.split_obj(obj, out_dir)
    mtl_dir = os.path.dirname(obj)
    mtl = mcguire_obj.read_mtl(os.path.join(mtl_dir, mtllib)) if mtllib else {}
    overrides = overrides or {}

    def find(table, material):
        if material in table:
            return table[material]
        low = material.lower()
        for key, value in table.items():
            if key.lower() in low:
                return value
        return None

    objects = []
    for material in sorted(info):
        file, triangles, has_uvs, has_normals = info[material]
        low = material.lower()
        if material in drop or any(d.lower() in low for d in drop):
            continue
        chosen = find(overrides, material)
        bump = None
        if chosen is None:
            chosen, bump = translate(mtl.get(material, {}), mtl_dir, lamp_samples, bump_depth, bump_step)
        elif isinstance(chosen, tuple):
            chosen, bump = chosen
        rel_dir = spec["split"] if "split" in spec else "%s/ray" % name
        mesh = {"type": "mesh", "name": material,
                "file": "%s/%s/%s" % (REL, rel_dir, file)}
        mesh.update(transform)
        mesh.update({"smooth": bool(smooth and has_normals), "doubleSided": double_sided,
                     "color": [0.5, 0.5, 0.5], "materials": chosen})
        if extra:
            mesh.update(extra)
        if bump and bumps and has_uvs:
            mesh["bump"] = bump
        if cutouts and has_uvs:
            cut = cutout_for(mtl.get(material, {}), mtl_dir)
            if cut:
                mesh["cutout"] = cut
        objects.append(mesh)
    return objects


def settings(name, size, indirect=None, light_sampling=None):
    s = {"imageWidth": size[0], "imageHeight": size[1], "imageFile": "mcguire_%s.out" % name,
         "colorDepth": 8, "maximumDepth": 8, "depthThreshold": 0.01, "textureFiltering": True}
    if indirect:
        s["indirect"] = indirect
    if light_sampling:
        s["lightSampling"] = light_sampling
    return s


def camera(size, position, look, angle, grid=4, color_model="srgb", extra=None):
    c = {"position": position, "lookAt": look, "up": [0.0, 1.0, 0.0], "verticalAngle": angle,
         "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": color_model}
    if extra:
        c.update(extra)
    return c


def scene(name, size, cam, objects, lights, environment=None, indirect=None, light_sampling=None,
          background=(0.0, 0.0, 0.0), extra=None):
    data = {"format": "Ray scene", "version": 3,
            "settings": settings(name, size, indirect, light_sampling),
            "background": list(background), "camera": cam, "objects": objects, "lights": lights}
    if environment:
        data["environment"] = environment
    if extra:
        data.update(extra)
    return data


def sky(intensity=1.0, samples=4):
    return {"type": "sky", "zenith": [0.22, 0.42, 0.85], "horizon": [0.85, 0.9, 1.0], "ground": [0.35, 0.32, 0.28],
            "exponent": 0.5, "intensity": intensity, "samples": samples}


def sun(direction, color=(3.0, 2.85, 2.6), samples=4):
    return {"type": "directional", "direction": list(direction), "color": list(color), "angle": 0.53,
            "samples": samples}


# ---------------------------------------------------------------- each scene

DENOISE = {"denoise": {"strength": 1.0, "levels": 4, "color": 0.25}, "clamp": 6.0}

def breakfast_room(size):
    t = {"scale": [1.0, 1.0, -1.0]}
    white = [pbr([0.85, 0.85, 0.83], roughness=0.6)]
    objects = meshes("breakfast_room", t, overrides={
        "breakfast_room:Chrome": metal("chromium", 0.05),
        "breakfast_room:Frosted_Glass": glass(roughness=0.25),
        "breakfast_room:Gold_Paint": metal("gold", 0.2),
        "breakfast_room:Paint___White_Matt": white,
        "breakfast_room:Black_Rubber": [pbr([0.03, 0.03, 0.03], roughness=0.7)],
        "breakfast_room:Ceramic": [pbr([0.92, 0.92, 0.9], roughness=0.08)],
        "breakfast_room:White_Plastic": [pbr([0.85, 0.85, 0.83], roughness=0.35)],
        "breakfast_room:White_Marble": [{"preset": "carrara-marble"}],
    })
    # The OBJ is right-handed; mirrored in z, the windows face +x and the
    # sun comes in low through the blinds, striping the table and the wall.
    cam = camera(size, [-6.0, 3.3, -3.6], [0.5, 0.4, 2.0], 58.0, color_model="reinhard", extra=DENOISE)
    return scene("breakfast_room", size, cam, objects, [sun([-0.7, -0.45, 0.25], (4.0, 3.8, 3.4))],
                 environment=sky(1.0, 4),
                 indirect={"method": "hemisphere", "bounces": 2, "samples": 2, "distance": 30.0, "strength": 1.0})


def salle_de_bain(size):
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("salle_de_bain", t, overrides={})
    # Decimetres. Daylight comes from the window panel at the far end (the
    # archive's emitter), over the sunken bath and the bowl sinks.
    cam = camera(size, [7.0, 13.0, -19.0], [-3.0, 7.0, 8.0], 58.0, color_model="reinhard", extra=DENOISE)
    return scene("salle_de_bain", size, cam, objects, [],
                 indirect={"method": "hemisphere", "bounces": 2, "samples": 2, "distance": 80.0, "strength": 1.0})


def living_room(size):
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("living_room", t, overrides={})
    cam = camera(size, [2.5, 1.6, -6.5], [-1.0, 0.8, -2.5], 55.0, color_model="reinhard", extra=DENOISE)
    return scene("living_room", size, cam, objects, [],
                 indirect={"method": "hemisphere", "bounces": 2, "samples": 2, "distance": 20.0, "strength": 1.0})


def fireplace_room(size):
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("fireplace_room", t, overrides={})
    cam = camera(size, [4.6, 1.6, 3.3], [1.0, 0.8, 0.5], 55.0, color_model="reinhard", extra=DENOISE)
    return scene("fireplace_room", size, cam, objects, [],
                 indirect={"method": "hemisphere", "bounces": 2, "samples": 2, "distance": 20.0, "strength": 1.0})


def car_paint(color, flakes=0.35, roughness=0.3):
    return [{"type": "layered", "base": [pbr(color, roughness=roughness, metallic=flakes)],
             "coat": {"ior": 1.5, "roughness": 0.0, "weight": 1.0}}]


def softbox(center, size, intensity, samples=8):
    return {"type": "box", "name": "softbox", "center": list(center), "size": list(size), "color": [1.0, 1.0, 1.0],
            "materials": glow([1.0, 0.98, 0.95], intensity, samples)}


def studio_floor(y, color=(0.08, 0.08, 0.085), roughness=0.25):
    return {"type": "plane", "name": "floor", "position": [0.0, y, 0.0], "normal": [0.0, 1.0, 0.0],
            "color": [0.5, 0.5, 0.5], "materials": [pbr(list(color), roughness=roughness)]}


def studio_sky(intensity=0.6, samples=4):
    return {"type": "sky", "zenith": [0.05, 0.05, 0.06], "horizon": [0.6, 0.62, 0.66], "ground": [0.02, 0.02, 0.02],
            "exponent": 0.35, "intensity": intensity, "samples": samples}


def bmw(size):
    # Centimetres, nose toward -x: made metres, standing on y = 0, centred.
    k = 0.01
    t = {"scale": [k, k, -k], "translation": [-0.22, 0.0725, -0.02]}
    tyre = [pbr([0.025, 0.025, 0.025], roughness=0.65)]
    objects = meshes("bmw", t, lamp_samples=0, overrides={
        "CarShellNew": car_paint([0.02, 0.06, 0.45]),
        "Glass": glass(),
        "HeadlightGlass": glass(),
        "HeadLightGlass": glass(),
        "Chrome": metal("chromium", 0.02),
        "ChromeMatte": metal("aluminum", 0.25),
        "HeadlightChrome": metal("chromium", 0.02),
        "Mirror": metal("silver", 0.0),
        "TireRubber": tyre,
        "BMWSilver": metal("aluminum", 0.15),
        "Brake": metal("iron", 0.35),
        "HeadlightMatte": glow([1.0, 0.97, 0.92], 1.5),
        "HeadLightAngelEye": glow([1.0, 0.97, 0.92], 2.0),
    })
    objects += [studio_floor(0.0),
                softbox([0.0, 5.0, 0.0], [6.0, 0.05, 2.5], 4.0),
                softbox([0.0, 1.8, -5.0], [5.0, 2.4, 0.05], 2.0),
                softbox([-6.0, 2.0, 1.5], [0.05, 2.0, 3.0], 1.5)]
    cam = camera(size, [-6.0, 1.35, -5.0], [0.15, 0.6, 0.0], 32.0, color_model="reinhard", extra=DENOISE)
    return scene("bmw", size, cam, objects, [], environment=studio_sky(),
                 indirect={"method": "hemisphere", "bounces": 1, "samples": 2, "distance": 20.0, "strength": 1.0})


def sports_car(size):
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("sports_car", t, lamp_samples=0, overrides={
        "BodyMat_BK": car_paint([0.02, 0.02, 0.02], flakes=0.1),
        "BodyMat": car_paint([0.55, 0.02, 0.015]),
        "BodyGlossBlackMat": car_paint([0.015, 0.015, 0.015], flakes=0.0),
        "GlassMat": glass(),
        "WindowGlassMat": glass(tint=(0.85, 0.88, 0.9)),
        "SpotLightCover_Mat": glass(),
        "MirrorMat": metal("silver", 0.0),
        "TireMat": [pbr([0.025, 0.025, 0.025], roughness=0.65)],
        "Silver": metal("aluminum", 0.2),
        "CarbonBlack": [pbr([0.03, 0.03, 0.035], roughness=0.2)],
    })
    objects += [studio_floor(0.0),
                softbox([0.0, 4.5, 0.0], [2.5, 0.05, 6.0], 4.0),
                softbox([-6.0, 5.2, 0.0], [0.05, 2.4, 5.0], 2.5),
                softbox([2.0, 2.0, 7.0], [3.0, 2.0, 0.05], 1.5)]
    cam = camera(size, [4.6, 1.1, -4.4], [0.0, 0.45, 0.0], 30.0, color_model="reinhard", extra=DENOISE)
    return scene("sports_car", size, cam, objects, [], environment=studio_sky(),
                 indirect={"method": "hemisphere", "bounces": 1, "samples": 2, "distance": 20.0, "strength": 1.0})


def sponza(size):
    # Centimetres: made metres. Sunlight falls into the atrium through its
    # open roof. The plants, the thorns and the chains are drawn through alpha
    # masks, which Ray doesn't have, so they are left out.
    k = 0.01
    t = {"scale": [k, k, -k]}
    objects = meshes("sponza", t, drop=("leaf", "Material__57", "chain"), bump_depth=0.012, bump_step=0.004,
                     overrides={})
    cam = camera(size, [-11.0, 1.6, 0.4], [3.0, 4.0, -0.2], 62.0, color_model="reinhard", extra=DENOISE)
    return scene("sponza", size, cam, objects, [sun([0.18, -0.96, 0.2], (5.0, 4.7, 4.2))],
                 environment=sky(1.2, 4),
                 indirect={"method": "hemisphere", "bounces": 2, "samples": 2, "distance": 40.0, "strength": 1.0})


def lpshead(size):
    # Lee Perry-Smith's scanned head in its photographed color, as skin:
    # subsurface scattering, the red spreading furthest (a few millimetres).
    head = os.path.join(MODELS, "lpshead")
    skin = [{"type": "subsurface", "influence": 0.9, "color": [1.0, 1.0, 1.0], "radius": [0.0036, 0.0014, 0.0007],
             "samples": 8, "texture": image(os.path.join(head, "lambertian.jpg"))},
            {"type": "specular", "influence": 0.3, "color": [1.0, 1.0, 1.0], "power": 0.35,
             "indexOfRefraction": 1.4, "materialHighlight": False}]
    bump = {"texture": image(os.path.join(head, "bump.png"), srgb=False), "mode": "height", "depth": 0.0015,
            "step": 0.0002}
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("lpshead", t, overrides={"defaultMat": (skin, bump)}, double_sided=False,
                     extra={"smooth": True, "creaseAngle": 85.0})
    backdrop = {"type": "plane", "name": "backdrop", "position": [0.0, 0.0, 1.0], "normal": [0.0, 0.0, -1.0],
                "color": [0.5, 0.5, 0.5], "materials": matte([0.05, 0.05, 0.055])}
    lights = [{"type": "rectangleLight", "position": [-0.9, 0.5, -0.8], "color": [3.2, 3.0, 2.8],
               "edge1": [0.5, 0.0, -0.5], "edge2": [0.0, 0.6, 0.0], "samples": 9},
              {"type": "rectangleLight", "position": [0.9, 0.0, -0.4], "color": [0.5, 0.55, 0.65],
               "edge1": [0.3, 0.0, 0.4], "edge2": [0.0, 0.5, 0.0], "samples": 4},
              {"type": "rectangleLight", "position": [0.4, 0.6, 0.6], "color": [1.6, 1.6, 1.7],
               "edge1": [0.4, 0.0, 0.0], "edge2": [0.0, 0.0, 0.3], "samples": 4}]
    objects.append(backdrop)
    cam = camera(size, [-0.35, 0.0, -0.95], [0.0, -0.08, 0.0], 24.0, color_model="reinhard", extra=DENOISE)
    return scene("lpshead", size, cam, objects, lights)


def bistro(size):
    # Centimetres: made metres, mirrored in z. A Paris street corner at
    # midday: the plane trees, the cypresses in their tubs, the hedges and
    # the flowers in the window boxes are leaf cards cut out by their map_d
    # masks, so they render, and shade the street, as leaves.
    k = 0.01
    t = {"scale": [k, k, -k]}
    clear = glass()
    objects = meshes("bistro", t, lamp_samples=0, cutouts=True, bump_depth=0.004, bump_step=0.002, overrides={
        "MASTER_Glass_Dirty": [pbr([0.05, 0.055, 0.06], roughness=0.15)],
        "MASTER_Glass_Clean": [pbr([0.04, 0.045, 0.05], roughness=0.05)],
        "MASTER_Glass_Exterior": [pbr([0.04, 0.045, 0.05], roughness=0.05)],
        "MASTER_Frosted_Glass": [pbr([0.6, 0.6, 0.6], roughness=0.5)],
        "Streetlight_Glass": clear,
        "Streetlight_Metal": [pbr([0.03, 0.035, 0.03], roughness=0.45, metallic=1.0)],
        "MASTER_Black_Metal": [pbr([0.03, 0.03, 0.03], roughness=0.45, metallic=1.0)],
        "MASTER_Room_Interior": [pbr([0.05, 0.045, 0.04], roughness=0.9)],
    })
    cam = camera(size, BISTRO_CAMERA[0], BISTRO_CAMERA[1], BISTRO_CAMERA[2], color_model="reinhard", extra=DENOISE)
    return scene("bistro", size, cam, objects, [sun(BISTRO_SUN, (4.2, 4.0, 3.6))],
                 environment=sky(1.1, 4),
                 indirect={"method": "hemisphere", "bounces": 1, "samples": 2, "distance": 40.0, "strength": 1.0})


BISTRO_CAMERA = ([9.0, 1.7, -11.0], [-2.0, 3.2, 1.0], 55.0)
BISTRO_SUN = [0.2, -0.9, 0.4]


def san_miguel(size):
    # Metres, mirrored in z. The courtyard of a Mexican hacienda in the
    # afternoon: the trees' leaves and the potted plants are cards cut out by
    # their masks, so the sun throws leaf-shaped shadows across the tables.
    t = {"scale": [1.0, 1.0, -1.0]}
    objects = meshes("san_miguel", t, lamp_samples=0, cutouts=True, bump_depth=0.004, bump_step=0.002, overrides={})
    cam = camera(size, SAN_MIGUEL_CAMERA[0], SAN_MIGUEL_CAMERA[1], SAN_MIGUEL_CAMERA[2], color_model="reinhard",
                 extra=DENOISE)
    return scene("san_miguel", size, cam, objects, [sun(SAN_MIGUEL_SUN, (4.4, 4.1, 3.6))],
                 environment=sky(1.1, 4),
                 indirect={"method": "hemisphere", "bounces": 1, "samples": 2, "distance": 40.0, "strength": 1.0})


SAN_MIGUEL_CAMERA = ([24.0, 1.6, -1.5], [10.0, 1.8, -5.0], 65.0)
SAN_MIGUEL_SUN = [0.1, -0.95, 0.2]


PORTRAIT = {"lpshead"}

BUILDERS = {
    "breakfast_room": breakfast_room,
    "salle_de_bain": salle_de_bain,
    "living_room": living_room,
    "fireplace_room": fireplace_room,
    "bmw": bmw,
    "sports_car": sports_car,
    "sponza": sponza,
    "lpshead": lpshead,
    "bistro": bistro,
    "san_miguel": san_miguel,
}


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--size", default="1920x1080", help="image size, WIDTHxHEIGHT (default 1920x1080)")
    parser.add_argument("--out", default=SCENES_DIR, help="where to write the scenes (default scenes/)")
    parser.add_argument("names", nargs="*", help="scenes to write (default: all)")
    args = parser.parse_args()
    size = tuple(int(v) for v in args.size.lower().split("x"))
    for name in args.names or list(BUILDERS):
        spec = SCENES[name]
        if not os.path.exists(os.path.join(MODELS, spec["obj"])):
            sys.exit("models/mcguire/%s is missing: run sh tools/fetch_mcguire_models.sh first" % spec["obj"])
        # The head is a portrait, three by four, as tall as the others are wide.
        shape = (size[0] * 3 // 4, size[0]) if name in PORTRAIT else size
        data = BUILDERS[name](shape)
        path = os.path.join(args.out, "mcguire_%s.ray" % name)
        with open(path, "w") as f:
            json.dump(data, f, indent=2)
            f.write("\n")
        print("wrote", os.path.relpath(path, ROOT))


if __name__ == "__main__":
    main()
