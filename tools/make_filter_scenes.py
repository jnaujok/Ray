#!/usr/bin/env python3
"""Write the filter and light-spectrum test scenes (2026-alpha-0.29.5):

    make_filter_scenes.py [--size W H] [--gallery] [scenes]

  - filters_test.ray: a farm under a blue sky with white clouds (a red
    barn, green trees, yellow flowers, a blue truck), on Kodak Panatomic-X
    black-and-white film through a Wratten 25 red filter, opened up by its
    filter factor: the sky goes dark and the clouds stand out, the barn
    goes pale and the trees dark, as a red filter does.
  - lamps_test.ray: a street at night lit by lamps of different spectra
    (low- and high-pressure sodium, mercury, fluorescent, LED and
    tungsten) and two sign tubes glowing neon and argon-mercury, through a
    six-point star filter.
  - spectral_test.ray: a box camera's lens, a single crown-glass element
    uncorrected for color, at about f/8, focused by eye (in yellow light) on a
    chart, through a Wratten 47 blue filter behind the lens (a gelatin,
    traced as a plate), every camera ray traced wavelength by wavelength
    ("spectrum": "spectral"): only blue light reaches the film, and it
    comes to a focus in front of the yellow light's, so the chart is soft
    (the early photographers' "chemical focus").

The test scenes are 240 x 160 with a 4 x 4 stratified sampler; --size W H
writes them larger. --gallery also writes the gallery's comparisons: the
farm on Panatomic-X through no filter and the 8, 25, 58 and 47 (bw_*), the
farm in color under tungsten light without and with an 80A filter and
balanced for tungsten (tungsten_*), the lamps through no filter and a
diffusion filter (lamps_*), and the singlet through no filter and the 58
green (spectral_*). Only the Python standard library is needed, and the
scenes come out the same every time.
"""
import json
import os
import sys


def matte(color, ambient=0.04, diffuse=0.85):
    return [{"type": "ambient", "influence": 1.0, "color": [round(c * ambient / 0.85, 4) for c in color]},
            {"type": "diffuse", "influence": diffuse, "color": color}]


def scene(name, size, grid, camera, objects, lights, background, depth=4):
    width, height = size
    camera = dict({"up": [0.0, 1.0, 0.0], "verticalAngle": 34.0, "horizontalAngle": 48.0,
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


def farm(name, size, grid, filters, film=True, tungsten=False, balance=None):
    """A farm under a blue sky: a red barn, green trees, yellow flowers, a
    blue truck and white clouds."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.22, 0.42, 0.14])},
        # The barn and its roof.
        {"type": "box", "center": [-1.6, 1.1, 9.0], "size": [3.0, 2.2, 2.4], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.72, 0.1, 0.07])},
        {"type": "box", "center": [-1.6, 2.35, 9.0], "size": [3.2, 0.3, 2.6], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.25, 0.22, 0.2])},
        {"type": "box", "center": [-1.6, 0.7, 7.79], "size": [1.0, 1.4, 0.02], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.9, 0.88, 0.82])},
        # The truck.
        {"type": "box", "center": [1.7, 0.45, 6.2], "size": [1.6, 0.7, 0.8], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.1, 0.18, 0.7]) + [{"type": "specular", "influence": 0.3, "color": [1.0, 1.0, 1.0], "power": 60.0}]},
        {"type": "box", "center": [2.15, 0.95, 6.2], "size": [0.7, 0.4, 0.78], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.1, 0.18, 0.7])},
    ]
    # Trees: trunks and crowns.
    for x, z, r in [(2.2, 12.0, 1.1), (4.3, 14.0, 1.4), (-4.6, 13.0, 1.3), (0.6, 16.0, 1.2), (-6.8, 17.0, 1.6)]:
        objects.append({"type": "cylinder", "base": [x, 0.0, z], "top": [x, 1.4, z], "radius": 0.15, "capped": True,
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.3, 0.2, 0.12])})
        objects.append({"type": "sphere", "center": [x, 1.4 + r, z], "radius": r, "materials": matte([0.12, 0.38, 0.1])})
    # Yellow flowers in the foreground.
    for i in range(14):
        x = -2.4 + (i % 7) * 0.62 + (0.2 if i >= 7 else 0.0)
        z = 3.0 + (i // 7) * 0.6
        objects.append({"type": "sphere", "center": [x, 0.12, z], "radius": 0.1, "materials": matte([0.95, 0.8, 0.08])})
    # Clouds: white puffs high and far off.
    for cx, cy, cz in [(-9.0, 9.0, 40.0), (6.0, 11.0, 45.0), (16.0, 8.0, 38.0)]:
        for dx, dy, r in [(0.0, 0.0, 2.6), (2.4, -0.4, 2.0), (-2.5, -0.6, 1.9), (1.0, 1.4, 1.8), (4.2, -0.8, 1.4)]:
            objects.append({"type": "sphere", "center": [cx + dx, cy + dy, cz], "radius": r,
                            "materials": [{"type": "ambient", "influence": 1.0, "color": [0.5, 0.52, 0.56]},
                                          {"type": "diffuse", "influence": 0.6, "color": [1.0, 1.0, 1.0]}]})
    sun = {"type": "directional", "direction": [0.35, -0.7, 0.62], "color": [2.2, 2.2, 2.2], "angle": 0.53, "samples": 2,
           "spectrum": "tungsten" if tungsten else "d65"}
    sky = {"type": "point", "position": [0.0, 30.0, -10.0], "color": [0.25, 0.32, 0.45]}
    camera = {"position": [0.0, 1.4, 0.0], "lookAt": [0.0, 2.2, 10.0]}
    if film:
        camera["colorModel"] = {"type": "film", "stock": "panatomic-x", "shutter": 0.008, "fStop": 16.0, "width": 36.0,
                                "grain": 0.6, "seed": 1}
    if filters:
        camera["filters"] = filters
    if balance:
        camera["whiteBalance"] = balance
    return scene(name, size, grid, camera, objects, [sun, sky], [0.08, 0.2, 0.75])


def still_life(name, size, grid, filters, balance=None):
    """Colored balls and a gray card on a white table before a gray
    backdrop, lit by two studio tungsten lamps (3200 K) alone."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.8, 0.8, 0.8], 0.0)},
        {"type": "plane", "position": [0.0, 0.0, 3.0], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.45, 0.45, 0.45], 0.0)},
        {"type": "box", "center": [0.0, 0.45, 1.6], "size": [0.6, 0.9, 0.02], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.18, 0.18, 0.18], 0.0)},
    ]
    colors = [[0.8, 0.08, 0.06], [0.9, 0.45, 0.05], [0.9, 0.8, 0.1], [0.12, 0.55, 0.15], [0.08, 0.3, 0.75],
              [0.45, 0.12, 0.6], [0.92, 0.92, 0.9]]
    for i, color in enumerate(colors):
        objects.append({"type": "sphere", "center": [-1.05 + i * 0.35, 0.15, 1.1], "radius": 0.15,
                        "materials": matte(color, 0.0) + [{"type": "specular", "influence": 0.25, "color": [1.0, 1.0, 1.0],
                                                           "power": 50.0}]})
    lights = [{"type": "sphereLight", "position": [-2.0, 2.5, -0.5], "radius": 0.3, "samples": 4, "color": [1.0, 1.0, 1.0],
               "spectrum": "tungsten"},
              {"type": "sphereLight", "position": [2.5, 1.5, -1.0], "radius": 0.3, "samples": 4, "color": [0.4, 0.4, 0.4],
               "spectrum": "tungsten"}]
    camera = {"position": [0.0, 1.0, -1.6], "lookAt": [0.0, 0.3, 1.3], "verticalAngle": 30.0, "horizontalAngle": 43.0}
    if filters:
        camera["filters"] = filters
    if balance:
        camera["whiteBalance"] = balance
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0])


def lamps(name, size, grid, filters):
    """A street at night: six lamps of different spectra over white posts
    and a row of colored boxes, and two glowing sign tubes."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.35, 0.35, 0.35], 0.0)},
        {"type": "box", "center": [0.0, 2.0, 8.5], "size": [16.0, 4.0, 0.4], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.55, 0.52, 0.5], 0.0)},
    ]
    spectra = ["sodium-low", "sodium-high", "mercury", "fluorescent", "led", "tungsten"]
    colors = [[0.8, 0.1, 0.08], [0.9, 0.75, 0.1], [0.12, 0.6, 0.15], [0.1, 0.25, 0.8], [0.85, 0.85, 0.85], [0.6, 0.15, 0.6]]
    lights = []
    for i, spectrum in enumerate(spectra):
        x = -4.0 + i * 1.6
        lights.append({"type": "sphereLight", "position": [x, 2.4, 6.6], "radius": 0.08, "samples": 4,
                       "color": [1.2, 1.2, 1.2], "attenuation": "inverseSquare", "distance": 2.0, "spectrum": spectrum})
        objects.append({"type": "sphere", "center": [x, 2.4, 6.6], "radius": 0.07,
                        "materials": [{"type": "glow", "influence": 1.0, "color": [40.0, 40.0, 40.0], "spectrum": spectrum}]})
        objects.append({"type": "cylinder", "base": [x, 0.0, 7.4], "top": [x, 2.5, 7.4], "radius": 0.04, "capped": True,
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2], 0.0)})
        objects.append({"type": "cylinder", "base": [x, 2.5, 7.4], "top": [x, 2.5, 6.6], "radius": 0.03, "capped": True,
                        "color": [0.5, 0.5, 0.5], "materials": matte([0.2, 0.2, 0.2], 0.0)})
        objects.append({"type": "box", "center": [x - 0.35, 0.25, 7.6], "size": [0.4, 0.5, 0.4], "color": [0.5, 0.5, 0.5],
                        "materials": matte(colors[i], 0.0)})
        objects.append({"type": "sphere", "center": [x + 0.35, 0.2, 7.5], "radius": 0.2, "materials": matte([0.9, 0.9, 0.9], 0.0)})
    # The sign: a neon "RAY" zigzag and an argon-mercury underline.
    objects.append({"type": "neon", "path": [[-2.2, 3.3, 8.25], [-1.5, 3.9, 8.25], [-0.8, 3.3, 8.25], [-0.1, 3.9, 8.25],
                                             [0.6, 3.3, 8.25], [1.3, 3.9, 8.25], [2.0, 3.3, 8.25]],
                    "radius": 0.035, "color": [5.0, 5.0, 5.0], "spectrum": "neon", "samples": 4})
    objects.append({"type": "neon", "path": [[-2.2, 3.05, 8.25], [2.0, 3.05, 8.25]], "radius": 0.03,
                    "color": [4.0, 4.0, 4.0], "spectrum": "argon-mercury", "samples": 4})
    camera = {"position": [0.0, 1.6, -1.5], "lookAt": [0.0, 1.8, 8.0], "verticalAngle": 36.0, "horizontalAngle": 52.0}
    if filters:
        camera["filters"] = filters
    return scene(name, size, grid, camera, objects, lights, [0.004, 0.005, 0.012], depth=3)


def singlet(name, size, grid, filters):
    """A simple camera's lens: one plano-convex crown-glass element,
    uncorrected for color, at about f/8 on a frame 9 mm wide, focused at 1.2 m in the yellow light the eye
    focuses by, through a filter behind the lens; every camera ray traced
    wavelength by wavelength."""
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.4, 0.38, 0.35])},
        {"type": "box", "center": [0.0, 0.5, 1.2], "size": [0.6, 0.4, 0.02], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "ambient", "influence": 1.0, "color": [0.03, 0.03, 0.03]},
                       {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
                        "texture": {"type": "checker", "colors": [[0.05, 0.05, 0.05], [0.95, 0.95, 0.92]], "size": 0.0125,
                                    "solid": True}}]},
    ]
    for i, color in enumerate([[0.85, 0.1, 0.08], [0.9, 0.8, 0.1], [0.1, 0.6, 0.15], [0.1, 0.25, 0.85]]):
        objects.append({"type": "sphere", "center": [-0.06 + i * 0.04, 0.418, 1.15], "radius": 0.013, "materials": matte(color)})
    lens = {"surfaces": [{"radius": 25.9, "thickness": 4.0, "glass": "n-bk7", "aperture": 8.0},
                         {"radius": 0.0, "thickness": 2.0, "ior": 1.0, "aperture": 8.0},
                         {"radius": 0.0, "thickness": 0.0, "ior": 1.0, "aperture": 3.1, "stop": True}],
            "focusDistance": 1.2, "sensorWidth": 9.0}
    camera = {"position": [0.0, 0.5, 0.0], "lookAt": [0.0, 0.47, 1.2], "lens": lens, "spectrum": "spectral"}
    if filters:
        camera["filters"] = filters
    return scene(name, size, grid, camera, objects,
                 [{"type": "point", "position": [-1.0, 2.0, -0.5], "color": [0.95, 0.95, 0.95], "spectrum": "d65"},
                  {"type": "point", "position": [1.5, 1.5, -0.5], "color": [0.35, 0.35, 0.35]}],
                 [0.3, 0.3, 0.32])


def main():
    args = [a for a in sys.argv[1:] if a != "--gallery"]
    size = (240, 160)
    grid = 4
    if "--size" in args:
        i = args.index("--size")
        size = (int(args[i + 1]), int(args[i + 2]))
        grid = 8
        del args[i:i + 3]
    scenes = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    red = [{"filter": "wratten-25"}]
    star = [{"filter": "star", "points": 6, "length": 0.12, "strength": 0.1, "threshold": 1.0, "angle": 15.0}]
    blue_rear = [{"filter": "wratten-47", "position": "rear"}]
    out = [("filters_test", farm("filters_test", size, grid, red)),
           ("lamps_test", lamps("lamps_test", size, grid, star)),
           ("spectral_test", singlet("spectral_test", size, grid, blue_rear))]
    if "--gallery" in sys.argv:
        for tag, filters in [("none", None), ("8", [{"filter": "wratten-8"}]), ("58", [{"filter": "wratten-58"}]),
                             ("47", [{"filter": "wratten-47"}])]:
            out.append(("bw_" + tag, farm("bw_" + tag, size, grid, filters)))
        out.append(("tungsten_none", still_life("tungsten_none", size, grid, None)))
        out.append(("tungsten_80a", still_life("tungsten_80a", size, grid, [{"filter": "wratten-80a"}])))
        out.append(("tungsten_balanced", still_life("tungsten_balanced", size, grid, None, balance="tungsten")))
        out.append(("lamps_none", lamps("lamps_none", size, grid, None)))
        out.append(("lamps_diffusion", lamps("lamps_diffusion", size, grid,
                                             [{"filter": "diffusion", "strength": 0.25, "radius": 0.03, "threshold": 0.0}])))
        out.append(("spectral_none", singlet("spectral_none", size, grid, None)))
        out.append(("spectral_green", singlet("spectral_green", size, grid, [{"filter": "wratten-58", "position": "rear"}])))
    for name, data in out:
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
