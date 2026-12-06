#!/usr/bin/env python3
"""Write the 2026-alpha-0.28.1 model showcase scenes.

    make_model_showcases.py [scenes-dir]

Four scenes built round public-domain (CC0) glTF models from the Khronos
Group's glTF Sample Assets (scenes/models/khronos/, credited in
scenes/models/README.md), each dressed in its own glTF materials
(modelMaterials) and set in a scene that shows off what Ray does:

  showcase_lantern.ray   Microsoft's Lantern: an old street lamp at night
                         by a brick wall, its glass glowing and lighting
                         the wet cobbles, a neon sign, and a black haze
                         that scatters the light into halos.
  showcase_toycar.ray    The Toy Car (Guido Odendahl, Eric Chadwick): its
                         clear-coated paint, a velvet cloth and green glass
                         that refracts, in a studio under softboxes,
                         through the double Gauss lens wide open.
  showcase_chair.ray     Wayfair's Sheen Chair (Eric Chadwick) in velvet,
                         by a window whose sunbeam crosses a dusty room,
                         with Microsoft's BoomBox glowing on the floor.
  showcase_helmet.ray    The SciFi Helmet (Michael Pavlovich, Norbert
                         Nopper): normal-mapped metal on a marble plinth
                         inside two neon rings, on a dark mirror floor.

The scenes are written at their full showcase size (1280x720) with the
sampler they are rendered with; tests render them small (--size, --aa).
"""
import json
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
WIDTH, HEIGHT = 1280, 720


def scene(settings, camera, objects, lights, background=(0, 0, 0), **extra):
    s = {"format": "Ray scene", "version": 3,
         "settings": dict({"imageWidth": WIDTH, "imageHeight": HEIGHT, "colorDepth": 8,
                           "maximumDepth": 8, "depthThreshold": 0.01}, **settings),
         "background": list(background)}
    s.update(extra)
    s["camera"] = camera
    s["objects"] = objects
    s["lights"] = lights
    return s


def diffuse(color, influence=1.0, texture=None):
    m = {"type": "diffuse", "influence": influence, "color": list(color)}
    if texture:
        m["texture"] = texture
    return m


def ambient(color, texture=None):
    m = {"type": "ambient", "color": list(color)}
    if texture:
        m["texture"] = texture
    return m


def image(file, scale=1.0, srgb=False):
    return {"type": "image", "file": file, "scale": [scale, scale], "repeat": True, "srgb": srgb}


def glow(color, intensity, samples=0, edge=0.0):
    m = {"type": "glow", "color": list(color), "intensity": intensity}
    if samples:
        m["samples"] = samples
    if edge:
        m["edge"] = edge
    return m


def circle(center, radius, n=24, axis="z"):
    cx, cy, cz = center
    pts = []
    for i in range(n):
        a = 2 * math.pi * i / n
        if axis == "z":
            pts.append([round(cx + radius * math.cos(a), 6), round(cy + radius * math.sin(a), 6), cz])
        else:   # a ring lying flat, about y
            pts.append([round(cx + radius * math.cos(a), 6), cy, round(cz + radius * math.sin(a), 6)])
    return pts


def camera(position, look_at, vfov, sampler, color_model, **extra):
    c = {"position": list(position), "lookAt": list(look_at), "up": [0, 1, 0],
         "verticalAngle": vfov, "aspectRatio": WIDTH / HEIGHT, "sampler": sampler,
         "colorModel": color_model}
    c.update(extra)
    return c


# ---------------------------------------------------------------------------
# The lantern at night.

PUDDLES = {"type": "noise", "scale": 2.5}

def lantern():
    s = 0.13                                     # the model's post is 25.7 units tall: 3.3 m
    # After the model's own half turn the arm reaches to +x; align "bottom"
    # centers the whole lamp, so the head hangs at about x = 0.75.
    head = [0.75, 2.34, 0.0]
    bricks = image("textures/bricks.png", 3.0)
    bricks_n = image("textures/bricks_normal.png", 3.0)
    cobbles = image("textures/bricks.png", 2.0)
    cobbles_n = image("textures/bricks_normal.png", 2.0)
    objects = [
        # Wet cobbles: the bricks texture laid small, with puddles where a
        # noise says so: a mirror there, and the stones' bumps fading out.
        {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
         "materials": [diffuse([0.55, 0.5, 0.48], 0.7, cobbles),
                       {"type": "reflective", "color": [1, 1, 1],
                        "influence": {"texture": PUDDLES, "scale": 1.4, "offset": -0.45,
                                      "channel": "red"}}],
         "bump": {"mode": "normal", "texture": cobbles_n,
                  "strength": {"texture": PUDDLES, "scale": -1.6, "offset": 0.9, "channel": "red"}}},
        # The brick wall behind the lamp.
        {"type": "plane", "position": [0.0, 0.0, 2.2], "normal": [0, 0, -1],
         "materials": [diffuse([0.9, 0.85, 0.8], 0.9, bricks)],
         "bump": {"mode": "normal", "texture": bricks_n, "strength": 1.0}},
        # The lamp, in its own materials; its glass is the model's emissive
        # image, glowing.
        {"type": "mesh", "name": "lantern", "file": "models/khronos/Lantern/Lantern.glb",
         "scale": s, "align": "bottom", "translation": [0, 0, 0], "smooth": True,
         "modelMaterials": True},
        # A neon sign on the wall: RAY in pink over a cyan frame.
        {"type": "text", "string": "RAY", "font": "fonts/Lato-Bold.ttf", "size": 0.55, "depth": 0.04,
         "align": "center", "position": [-2.2, 2.35, 2.17],
         "materials": [glow([1.0, 0.22, 0.6], 6.0, samples=6)]},
        {"type": "neon", "path": [[-3.1, 2.15, 2.16], [-1.3, 2.15, 2.16], [-1.3, 3.05, 2.16], [-3.1, 3.05, 2.16]],
         "smooth": False, "closed": True, "radius": 0.02, "color": [0.1, 0.8, 1.0],
         "intensity": 8.0, "samples": 4, "edge": 0.5},
        # A barrel by the wall, catching the light.
        {"type": "cylinder", "base": [2.3, 0.0, 1.6], "top": [2.3, 0.9, 1.6], "radius": 0.32,
         "capped": True, "materials": [diffuse([0.3, 0.16, 0.07], 0.9, {"preset": "walnut", "axis": [0, 1, 0]}),
                       {"type": "specular", "influence": 0.3, "color": [1, 1, 1], "power": 0.3}]},
        {"type": "torus", "center": [2.3, 0.18, 1.6], "majorRadius": 0.325, "minorRadius": 0.015,
         "materials": [{"type": "metal", "metal": "iron", "roughness": 0.35}]},
        {"type": "torus", "center": [2.3, 0.72, 1.6], "majorRadius": 0.325, "minorRadius": 0.015,
         "materials": [{"type": "metal", "metal": "iron", "roughness": 0.35}]},
    ]
    lights = [
        # The flame in the lantern's head. The model's glass is solid, so the
        # flame's light is given by four small warm balls just outside its
        # four panes, fading as real light does.
    ] + [
        {"type": "sphereLight", "position": [round(head[0] + 0.19 * dx, 4), head[1], round(head[2] + 0.19 * dz, 4)],
         "radius": 0.05, "color": [0.9, 0.55, 0.22], "samples": 2,
         "attenuation": "inverseSquare", "distance": 1.0}
        for dx, dz in ((1, 0), (-1, 0), (0, 1), (0, -1))
    ] + [
        # A dim blue moon.
        {"type": "directional", "direction": [0.4, -1.0, 0.6], "color": [0.035, 0.045, 0.08]},
    ]
    return scene({"imageFile": "showcase_lantern.out"},
                 camera([-1.2, 0.3, -4.8], [-0.2, 0.55, 1.0], 56,
                        {"type": "adaptive", "min": 16, "max": 100, "threshold": 0.006,
                         "confidence": 0.95, "channels": "rgb"}, "srgb",
                        clamp=4.0, bloom={"strength": 0.1, "radius": 0.015, "threshold": 1.0},
                        denoise={"strength": 0.7, "levels": 4, "color": 0.25}),
                 objects, lights, background=[0.004, 0.006, 0.012],
                 haze={"color": [0.0, 0.0, 0.0], "density": 0.035, "scatter": 1.0,
                       "anisotropy": 0.4, "steps": 3, "depth": 1})


# ---------------------------------------------------------------------------
# The toy car in the studio.

SOFTBOX = [-1.0, 2.6, -0.9]


def toycar():
    # The model is a 4 cm toy on a 7 cm cloth; fitSize makes the cloth 2.4
    # units across, so a unit is about 30 mm (the lens's millimetersPerUnit).
    glass = [{"type": "transparent", "color": [0.82, 0.95, 0.82], "indexOfRefraction": 1.0},
             {"type": "layered", "base": [], "coat": {"ior": 1.5}},
             {"type": "specular", "influence": 0.6, "color": [1, 1, 1], "power": 0.08}]
    objects = [
        # A seamless gray studio backdrop: a floor curving up into a wall.
        {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
         "materials": [diffuse([0.42, 0.42, 0.44], 0.9),
                       {"type": "specular", "influence": 0.2, "color": [1, 1, 1], "power": 0.4}]},
        {"type": "plane", "position": [0, 0, 6.0], "normal": [0, 0, -1],
         "materials": [diffuse([0.42, 0.42, 0.44], 0.9)]},
        {"type": "mesh", "name": "toy car", "file": "models/khronos/ToyCar/ToyCar.glb",
         "fitSize": 2.4, "align": "bottom", "rotation": [0, 0, 0], "smooth": True,
         "modelMaterials": True, "materialMap": {"Glass": {"materials": glass}}},
        # The softbox's face, just above the light, for the paint to mirror.
        {"type": "box", "center": [SOFTBOX[0], SOFTBOX[1] + 0.03, SOFTBOX[2]], "size": [1.8, 0.02, 1.4],
         "materials": [glow([1, 1, 1], 1.6)]},
    ]
    lights = [
        # A big softbox above and to the left, and a strip light behind on the
        # right for a rim.
        {"type": "rectangleLight", "position": SOFTBOX, "color": [1.1, 1.08, 1.04],
         "edge1": [1.8, 0, 0], "edge2": [0, 0, 1.4], "samples": 8},
        {"type": "rectangleLight", "position": [2.4, 1.6, 2.4], "color": [0.55, 0.6, 0.7],
         "edge1": [0, 1.4, 0], "edge2": [0.3, 0, -0.3], "samples": 4},
    ]
    return scene({"imageFile": "showcase_toycar.out"},
                 camera([-2.35, 1.35, -3.25], [0.05, 0.68, 0.0], 30,
                        {"type": "adaptive", "min": 16, "max": 100, "threshold": 0.006,
                         "confidence": 0.95, "channels": "rgb"}, "srgb", clamp=3.0,
                        lens={"prescription": "double-gauss-50mm", "fNumber": 2.8,
                              "focusDistance": 3.75, "millimetersPerUnit": 30.0},
                        denoise={"strength": 0.5, "levels": 4, "color": 0.25}),
                 objects, lights, background=[0.1, 0.1, 0.11],
                 environment={"type": "sky", "zenith": [0.9, 0.9, 0.92], "horizon": [0.25, 0.25, 0.27],
                              "ground": [0.12, 0.12, 0.12], "exponent": 0.8, "intensity": 1.0})


# ---------------------------------------------------------------------------
# The velvet chair by a window.

def chair():
    # Meters. The room's left wall (x = -1.6) has a window the low sun comes
    # in through, its beam crossing the room in a faint haze of dust.
    wall = [diffuse([0.9, 0.8, 0.66], 0.9)]
    wx, w_lo, w_hi, w_z0, w_z1 = -1.6, 0.8, 2.2, -0.7, 0.7
    objects = [
        {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
         "materials": [diffuse([0.6, 0.4, 0.25], 0.85, {"preset": "oak", "axis": [1, 0, 0]}),
                       {"type": "layered", "base": [], "coat": {"ior": 1.5, "roughness": 0.15}}]},
        # The back wall and the ceiling (boxes, not planes, which would go on
        # outside the window and shut out the sun).
        {"type": "box", "center": [2.2, 1.4, 1.3], "size": [8, 2.8, 0.2], "materials": wall},
        {"type": "box", "center": [2.2, 2.9, -2.4], "size": [8, 0.2, 7.6], "materials": wall},
        # The window wall, built round its opening.
        {"type": "box", "center": [wx - 0.1, w_lo / 2, 0], "size": [0.2, w_lo, 8], "materials": wall},
        {"type": "box", "center": [wx - 0.1, (w_hi + 2.8) / 2, 0], "size": [0.2, 2.8 - w_hi, 8], "materials": wall},
        {"type": "box", "center": [wx - 0.1, 1.5, (w_z0 - 4) / 2], "size": [0.2, w_hi - w_lo, 4 + w_z0], "materials": wall},
        {"type": "box", "center": [wx - 0.1, 1.5, (w_z1 + 4) / 2], "size": [0.2, w_hi - w_lo, 4 - w_z1], "materials": wall},
        # Its mullion and transom.
        {"type": "box", "center": [wx - 0.1, 1.5, 0], "size": [0.12, w_hi - w_lo, 0.05],
         "materials": [diffuse([0.9, 0.9, 0.88], 0.9)]},
        {"type": "box", "center": [wx - 0.1, 1.75, 0], "size": [0.12, 0.05, w_z1 - w_z0],
         "materials": [diffuse([0.9, 0.9, 0.88], 0.9)]},
        {"type": "mesh", "name": "chair", "file": "models/khronos/SheenChair/SheenChair.glb",
         "scale": 1.0, "rotation": [0, 25, 0], "translation": [0.0, 0, 0.35], "smooth": True,
         "modelMaterials": True},
        {"type": "mesh", "name": "boombox", "file": "models/khronos/BoomBox/BoomBox.glb",
         "scale": 15.0, "align": "bottom", "rotation": [0, -25, 0], "translation": [0.72, 0, 0.45],
         "smooth": True, "modelMaterials": True},
    ]
    lights = [
        {"type": "directional", "direction": [0.7, -0.6, 0.25], "color": [2.4, 2.1, 1.7],
         "angle": 0.53, "samples": 2},
        # Daylight from the window, filling the room.
        {"type": "rectangleLight", "position": [wx + 0.02, 1.5, 0], "color": [0.35, 0.4, 0.5],
         "edge1": [0, w_hi - w_lo, 0], "edge2": [0, 0, w_z1 - w_z0], "samples": 4},
    ]
    return scene({"imageFile": "showcase_chair.out",
                  "indirect": {"bounces": 1, "samples": 4, "objects": 4, "distance": 4}},
                 camera([0.85, 0.95, -1.75], [-0.2, 0.5, 0.4], 46,
                        {"type": "adaptive", "min": 16, "max": 100, "threshold": 0.006,
                         "confidence": 0.95, "channels": "rgb"},
                        {"type": "reinhard", "exposure": 1.2}, clamp=4.0,
                        denoise={"strength": 0.6, "levels": 4, "color": 0.25}),
                 objects, lights, background=[0.6, 0.7, 0.85],
                 environment={"type": "sky", "zenith": [0.35, 0.5, 0.85], "horizon": [0.8, 0.85, 0.9],
                              "ground": [0.35, 0.33, 0.3], "intensity": 1.0},
                 haze={"color": [0.02, 0.02, 0.02], "density": 0.15, "scatter": 0.9,
                       "anisotropy": 0.5, "steps": 3, "depth": 1})


# ---------------------------------------------------------------------------
# The sci-fi helmet under neon.

def helmet():
    top = 1.0                                     # the plinth's top
    c = [0.0, top + 0.3, 0.0]                    # about the helmet's middle
    objects = [
        # A black floor polished to a dark mirror.
        {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
         "materials": [diffuse([0.03, 0.03, 0.035], 1.0),
                       {"type": "layered", "base": [], "coat": {"ior": 1.5, "roughness": 0.05}}]},
        # A plinth of black marble with a brushed steel cap.
        {"type": "cylinder", "base": [0, 0, 0], "top": [0, top - 0.03, 0], "radius": 0.28, "capped": True,
         "materials": [{"type": "layered", "coat": {"ior": 1.5, "roughness": 0.03},
                        "base": [diffuse([1, 1, 1], 0.9,
                                         {"type": "marble", "axis": [0.3, 1, 0.2], "scale": 0.25,
                                          "colors": [[0.75, 0.75, 0.72], [0.03, 0.03, 0.035],
                                                     [0.02, 0.02, 0.025]]})]}]},
        {"type": "cylinder", "base": [0, top - 0.03, 0], "top": [0, top, 0], "radius": 0.3, "capped": True,
         "materials": [{"type": "metal", "metal": "chromium", "roughness": 0.15}]},
        {"type": "mesh", "name": "helmet", "file": "models/khronos/SciFiHelmet/SciFiHelmet.gltf",
         "scale": 0.2, "align": "bottom", "rotation": [0, 195, 0], "translation": [0, top, 0],
         "smooth": True, "modelMaterials": True},
        # Two neon rings behind it, cyan and magenta, a little apart.
        {"type": "neon", "path": circle([c[0] - 0.05, c[1], 0.55], 0.62, 36), "closed": True,
         "radius": 0.018, "color": [0.05, 0.75, 1.0], "intensity": 9.0, "samples": 6, "edge": 0.5},
        {"type": "neon", "path": circle([c[0] + 0.05, c[1] + 0.02, 0.75], 0.78, 36), "closed": True,
         "radius": 0.018, "color": [1.0, 0.1, 0.6], "intensity": 9.0, "samples": 6, "edge": 0.5},
        # The key light's face, for the metal to mirror.
        {"type": "box", "center": [-1.75, 2.75, -1.95], "size": [1.0, 0.02, 0.8], "rotation": [-40, 35, 0],
         "materials": [glow([1, 1, 1], 1.2)]},
    ]
    lights = [
        # A soft key light above and to the left of the camera.
        {"type": "sphereLight", "position": [-1.3, 2.3, -1.5], "color": [0.8, 0.78, 0.75],
         "radius": 0.4, "samples": 6},
    ]
    return scene({"imageFile": "showcase_helmet.out"},
                 camera([-0.6, 1.45, -2.1], [0.2, top + 0.15, 0.1], 33,
                        {"type": "adaptive", "min": 16, "max": 100, "threshold": 0.006,
                         "confidence": 0.95, "channels": "rgb"},
                        {"type": "reinhard", "exposure": 1.3}, clamp=4.0,
                        bloom={"strength": 0.12, "radius": 0.015, "threshold": 1.0},
                        denoise={"strength": 0.5, "levels": 4, "color": 0.25}),
                 objects, lights, background=[0.0, 0.0, 0.0],
                 environment={"type": "sky", "zenith": [0.1, 0.1, 0.11], "horizon": [0.01, 0.01, 0.012],
                              "ground": [0.0, 0.0, 0.0], "exponent": 1.0})


SCENES = {
    "showcase_lantern.ray": lantern,
    "showcase_toycar.ray": toycar,
    "showcase_chair.ray": chair,
    "showcase_helmet.ray": helmet,
}


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "..", "scenes")
    for name, make in SCENES.items():
        with open(os.path.join(out, name), "w") as f:
            json.dump(make(), f, indent=4)
            f.write("\n")
        print("wrote", name)


if __name__ == "__main__":
    main()
