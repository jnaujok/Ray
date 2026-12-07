#!/usr/bin/env python3
"""Write the emulsion, camera-tube and sensor test scenes (2026-alpha-0.29.6):

    make_emulsion_scenes.py [--size W H] [--gallery] [scenes]

  - emulsions_test.ray: a still life in sunlight (red, orange and yellow
    fruit, a green bottle, a blue vase, a purple plum, a gray scale) on
    Kodak Verichrome, an orthochromatic film blind to red, developed a
    little long and printed on sepia-toned paper: the red apple comes out
    nearly black and the blue vase pale.
  - tube_test.ray: a 1950s television studio (a desk, a globe, a vase, a
    lit lamp before a dark curtain) through an image orthicon on the
    405-line standard: the lamp's highlight squeezed by the tube's knee,
    a dark halo round it, noise in the blacks, the picture softened by
    the 3 MHz bandwidth and sharpened by aperture correction.
  - sensor_test.ray: a street at night through a digital camera's CCD
    behind a Bayer filter at ISO 800: the lamps bloom into vertical
    streaks, the bars of a fine grille pick up false color, and the
    shadows are noisy.

The test scenes are small (240 x 160, 320 x 240 for the tube) with a 4 x 4
stratified sampler; --size W H writes them larger. --gallery also writes
the gallery's comparisons: the still life in color and on the
daguerreotype, a tintype, Verichrome, Super-XX and Kodachrome 25
(emulsion_*), Super-XX printed neutral and toned in sepia, selenium and
cyanotype (tone_*), the studio through each tube (tube_*), and the street
through a CCD and a CMOS sensor (sensor_*). Only the Python standard
library is needed, and the scenes come out the same every time.
"""
import json
import os
import sys


def matte(color, ambient=0.04, diffuse=0.85):
    return [{"type": "ambient", "influence": 1.0, "color": [round(c * ambient / 0.85, 4) for c in color]},
            {"type": "diffuse", "influence": diffuse, "color": color}]


def shiny(color, ambient=0.04):
    return matte(color, ambient) + [{"type": "specular", "influence": 0.3, "color": [1.0, 1.0, 1.0], "power": 60.0}]


def scene(name, size, grid, camera, objects, lights, background, depth=4):
    width, height = size
    camera = dict({"up": [0.0, 1.0, 0.0], "verticalAngle": 30.0, "horizontalAngle": 30.0 * width / height,
                   "aspectRatio": round(width / height, 6),
                   "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": "srgb"}, **camera)
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": depth, "depthThreshold": 0.01},
        "background": background,
        "camera": camera,
        "objects": objects,
        "lights": lights,
    }


# The film stocks of the emulsion comparison, with their speeds: each is
# exposed for 1 / ISO seconds at f/16 ("sunny 16").
STOCKS = {"daguerreotype": 0.002, "tintype": 1.0, "verichrome": 50.0, "super-xx": 100.0, "kodachrome-25": 25.0,
          "collodion": 1.0, "dry-plate": 10.0, "tri-x": 400.0}


def film(stock, **extra):
    model = {"type": "film", "stock": stock, "shutter": round(1.0 / STOCKS[stock], 6), "fStop": 16.0, "width": 36.0,
             "seed": 1}
    model.update(extra)
    return model


def still_life(name, size, grid, color_model):
    """Fruit, a bottle, a vase and a gray scale on a table in sunlight
    under a blue sky."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.75, 0.72, 0.66])},
        # A wall behind, half the height of the frame, so the sky shows.
        {"type": "box", "center": [0.0, 0.45, 2.6], "size": [6.0, 0.9, 0.1], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.55, 0.45, 0.35])},
        # The bottle and the vase.
        {"type": "cylinder", "base": [-0.55, 0.0, 1.5], "top": [-0.55, 0.55, 1.5], "radius": 0.09, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.08, 0.42, 0.12])},
        {"type": "cylinder", "base": [-0.55, 0.55, 1.5], "top": [-0.55, 0.72, 1.5], "radius": 0.03, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.08, 0.42, 0.12])},
        {"type": "cylinder", "base": [0.55, 0.0, 1.55], "top": [0.55, 0.42, 1.55], "radius": 0.13, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.08, 0.22, 0.75])},
    ]
    fruit = [([-0.25, 0.1, 1.15], 0.1, [0.75, 0.05, 0.04]),     # apple
             ([-0.02, 0.09, 1.05], 0.09, [0.92, 0.42, 0.04]),   # orange
             ([0.2, 0.075, 1.12], 0.075, [0.93, 0.82, 0.1]),    # lemon
             ([0.36, 0.06, 1.0], 0.06, [0.38, 0.08, 0.45])]     # plum
    for center, radius, color in fruit:
        objects.append({"type": "sphere", "center": center, "radius": radius, "materials": shiny(color)})
    # A gray scale along the front, from black to white.
    for i, gray in enumerate([0.03, 0.07, 0.13, 0.2, 0.32, 0.5, 0.9]):
        objects.append({"type": "box", "center": [-0.45 + i * 0.15, 0.015, 0.75], "size": [0.14, 0.03, 0.1],
                        "color": [0.5, 0.5, 0.5], "materials": matte([gray, gray, gray], 0.0, 1.0)})
    sun = {"type": "directional", "direction": [0.45, -0.6, 0.66], "color": [1.25, 1.25, 1.25], "angle": 0.53, "samples": 2,
           "spectrum": "d65"}
    sky = {"type": "point", "position": [-1.0, 8.0, -4.0], "color": [0.3, 0.38, 0.55]}
    camera = {"position": [0.0, 0.75, -1.1], "lookAt": [0.0, 0.3, 1.4], "colorModel": color_model}
    return scene(name, size, grid, camera, objects, [sun, sky], [0.25, 0.45, 0.95])


# The tubes, each set to the same exposure (f-stop by its speed).
TUBES = {"image-orthicon": 28.0, "vidicon": 12.5, "plumbicon": 20.0}


def studio(name, size, grid, tube, lines=405, **extra):
    """A 1950s television studio: a desk with a lamp, a globe and a vase
    before a dark curtain, lit by studio tungsten lamps."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.3, 0.28, 0.26])},
        {"type": "box", "center": [0.0, 1.5, 3.2], "size": [8.0, 3.0, 0.1], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.12, 0.1, 0.12])},
        # The desk.
        {"type": "box", "center": [0.0, 0.38, 1.9], "size": [1.6, 0.76, 0.7], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.42, 0.24, 0.12])},
        # The globe: blue seas and pale land, on a stand.
        {"type": "sphere", "center": [-0.45, 0.98, 1.85], "radius": 0.16,
         "materials": [{"type": "ambient", "influence": 1.0, "color": [0.01, 0.02, 0.04]},
                       {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
                        "texture": {"type": "checker", "colors": [[0.1, 0.25, 0.7], [0.85, 0.75, 0.5]], "size": 0.08,
                                    "solid": True}},
                       {"type": "specular", "influence": 0.25, "color": [1.0, 1.0, 1.0], "power": 50.0}]},
        {"type": "cylinder", "base": [-0.45, 0.76, 1.85], "top": [-0.45, 0.82, 1.85], "radius": 0.05, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2])},
        # A red vase with white flowers.
        {"type": "cylinder", "base": [0.55, 0.76, 1.8], "top": [0.55, 1.0, 1.8], "radius": 0.06, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.75, 0.08, 0.06])},
        # The lamp: a stand, a shade and a bright bulb under it.
        {"type": "cylinder", "base": [0.1, 0.76, 2.0], "top": [0.1, 1.15, 2.0], "radius": 0.012, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2])},
        {"type": "sphere", "center": [0.1, 1.08, 2.0], "radius": 0.035,
         "materials": [{"type": "glow", "influence": 1.0, "color": [30.0, 30.0, 30.0], "spectrum": "tungsten"}]},
        {"type": "text", "string": "RAY TV", "font": "fonts/Lato-Bold.ttf", "size": 0.3, "depth": 0.03, "align": "center",
         "position": [0.0, 1.7, 3.12], "color": [0.5, 0.5, 0.5], "materials": matte([0.85, 0.82, 0.75])},
    ]
    for i in range(4):
        objects.append({"type": "sphere", "center": [0.47 + 0.04 * (i % 2), 1.04 + 0.04 * (i // 2), 1.8], "radius": 0.03,
                        "materials": matte([0.95, 0.95, 0.92])})
    lights = [{"type": "sphereLight", "position": [-1.6, 2.6, 0.2], "radius": 0.2, "samples": 4, "color": [1.3, 1.3, 1.3],
               "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [1.8, 1.8, 0.4], "radius": 0.3, "samples": 4, "color": [0.45, 0.45, 0.45],
               "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [0.1, 1.08, 2.0], "radius": 0.03, "samples": 2, "color": [0.25, 0.25, 0.25],
               "attenuation": "inverseSquare", "distance": 0.5, "spectrum": "tungsten"}]
    model = {"type": "tube", "tube": tube, "lines": lines, "fStop": TUBES[tube], "seed": 1}
    model.update(extra)
    camera = {"position": [0.0, 1.25, -0.6], "lookAt": [0.0, 1.05, 2.0], "colorModel": model}
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0])


def street(name, size, grid, sensor, **extra):
    """A street at night: bright lamps on posts before a pale wall, and a
    shop window's fine grille."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.25, 0.25, 0.25], 0.0)},
        {"type": "box", "center": [0.0, 2.0, 8.5], "size": [16.0, 4.0, 0.4], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.6, 0.56, 0.5], 0.0)},
        # The grille: a dark window behind fine pale bars, just over a pixel apart.
        {"type": "box", "center": [0.0, 1.0, 8.29], "size": [2.4, 1.2, 0.02], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.04, 0.04, 0.04], 0.0)},
    ]
    for i in range(92):
        objects.append({"type": "box", "center": [-1.183 + i * 0.026, 1.0, 8.27], "size": [0.013, 1.2, 0.01],
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.9, 0.9, 0.88], 0.0)})
    lights = []
    for i, x in enumerate([-3.0, -1.0, 1.0, 3.0]):
        lights.append({"type": "sphereLight", "position": [x, 2.6, 7.4], "radius": 0.08, "samples": 4,
                       "color": [0.02, 0.02, 0.02], "attenuation": "inverseSquare", "distance": 2.0,
                       "spectrum": "sodium-high" if i % 2 == 0 else "led"})
        objects.append({"type": "sphere", "center": [x, 2.6, 7.4], "radius": 0.07,
                        "materials": [{"type": "glow", "influence": 1.0, "color": [2.5, 2.5, 2.5],
                                       "spectrum": "sodium-high" if i % 2 == 0 else "led"}]})
        objects.append({"type": "cylinder", "base": [x, 0.0, 7.6], "top": [x, 2.7, 7.6], "radius": 0.04, "capped": True,
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2], 0.0)})
        objects.append({"type": "cylinder", "base": [x, 2.7, 7.6], "top": [x, 2.7, 7.4], "radius": 0.03, "capped": True,
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2], 0.0)})
    for i, color in enumerate([[0.75, 0.1, 0.08], [0.1, 0.5, 0.15], [0.1, 0.25, 0.75], [0.9, 0.75, 0.1]]):
        objects.append({"type": "box", "center": [-2.0 + i * 1.333, 0.3, 7.0], "size": [0.6, 0.6, 0.6],
                        "color": [0.5, 0.5, 0.5], "materials": matte(color, 0.0)})
    model = {"type": "sensor", "sensor": sensor, "iso": 800.0, "shutter": round(1.0 / 60.0, 6), "fStop": 16.0, "seed": 1}
    model.update(extra)
    camera = {"position": [0.0, 1.5, 0.0], "lookAt": [0.0, 1.6, 8.0], "verticalAngle": 32.0, "colorModel": model}
    camera["horizontalAngle"] = round(32.0 * size[0] / size[1], 4)
    return scene(name, size, grid, camera, objects, lights, [0.002, 0.003, 0.008], depth=3)


def main():
    args = [a for a in sys.argv[1:] if a != "--gallery"]
    size = None
    grid = 4
    if "--size" in args:
        i = args.index("--size")
        size = (int(args[i + 1]), int(args[i + 2]))
        grid = 8
        del args[i:i + 3]
    scenes = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    small = size or (240, 160)
    out = [("emulsions_test", still_life("emulsions_test", small, grid,
                                         film("verichrome", tone="sepia", development=1.2))),
           ("tube_test", studio("tube_test", size or (320, 240), grid, "image-orthicon")),
           ("sensor_test", street("sensor_test", small, grid, "ccd"))]
    if "--gallery" in sys.argv:
        out.append(("emulsion_color", still_life("emulsion_color", small, grid, "srgb")))
        for stock in ["daguerreotype", "tintype", "verichrome", "super-xx", "kodachrome-25"]:
            out.append(("emulsion_" + stock, still_life("emulsion_" + stock, small, grid, film(stock, grain=0.6))))
        for tone in ["neutral", "sepia", "selenium", "cyanotype"]:
            out.append(("tone_" + tone, still_life("tone_" + tone, small, grid, film("super-xx", tone=tone, grain=0.6))))
        for tube in TUBES:
            out.append(("tube_" + tube, studio("tube_" + tube, small, grid, tube, 525)))
        out.append(("tube_405", studio("tube_405", small, grid, "image-orthicon", 405)))
        for sensor in ["ccd", "cmos"]:
            out.append(("sensor_" + sensor, street("sensor_" + sensor, small, grid, sensor)))
    for name, data in out:
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
