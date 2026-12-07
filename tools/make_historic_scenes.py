#!/usr/bin/env python3
"""Write the historic lens test scenes (2026-alpha-0.29.1):

    make_historic_scenes.py [scenes]

  - bokeh_test.ray: a red-and-white ball in focus at 0.6 m before a wall
    of small lamps 10 m behind it, through the Helios 44-2 58 mm at f/2.8 with a
    six-bladed iris, so each lamp blurs into a hexagon.
  - swirl_test.ray: a ball at 1.2 m and lamps at 3 m through the Petzval
    portrait lens wide open at f/3.6, where the barrel's vignetting and the
    curved field turn the blurred lamps into ellipses round the middle:
    the Petzval's swirl.

  - flare_test.ray (2026-alpha-0.29.2): a bright lamp over a gray bar
    through the Speed Panchro uncoated, as it was made, its ghosts traced:
    the flare lies across the frame opposite the lamp (--coated also
    writes flare_coated.ray, the same with a single MgF2 coating).

  - anamorphic_test.ray (2026-alpha-0.29.3): the Speed Panchro behind the
    Kowa 2x anamorphic on 35 mm film's 4-perf width, 2.39:1 once
    unsqueezed, the ball at 1 m: the lamps behind blur into tall ovals.
  - kollmorgen_test.ray: the Planar 50 mm f/0.7 behind the Kollmorgen
    0.73x adapter, wide open, as for Barry Lyndon.

The first two are 240 x 160 with a 5 x 5 stratified sampler for the test
suite, the flare test with 10 x 10;
--size W H writes them larger (the gallery's renders). Only the Python
standard library is needed, and the scenes come out the same every time.
"""
import json
import math
import os
import sys


def scene(name, lens, focal, size, grid, near, ball_r, far, lamp_r, counts, sensor, squeeze=1.0):
    width, height = size
    hfov = 2.0 * math.degrees(math.atan(squeeze * sensor / 2.0 / focal))
    vfov = 2.0 * math.degrees(math.atan(squeeze * sensor * height / width / 2.0 / focal))
    lamps = []
    span_x = far * squeeze * sensor / focal * 0.5 * 1.08
    span_y = span_x * height / width
    count_x, count_y = counts
    for j in range(count_y):
        for i in range(count_x):
            x = -span_x + 2.0 * span_x * i / (count_x - 1)
            y = 0.0 - span_y + 2.0 * span_y * j / (count_y - 1)
            # A little offset row by row, so the grid isn't too regular.
            x += 0.18 * span_x / count_x * ((j % 2) - 0.5)
            warm = 0.75 + 0.25 * (((i * 7 + j * 3) % 5) / 4.0)
            lamps.append({"type": "sphere", "center": [round(x, 4), round(y, 4), far], "radius": lamp_r,
                          "materials": [{"type": "glow", "color": [round(1.5 * warm, 3), round(1.2 * warm, 3), 0.8]}]})
    ball = {"type": "sphere", "center": [0.0, 0.0, near], "radius": ball_r,
            "materials": [{"type": "ambient", "influence": 1.0, "color": [0.04, 0.03, 0.03]},
                          {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
                           "texture": {"type": "checker", "colors": [[0.8, 0.12, 0.1], [0.92, 0.9, 0.85]],
                                       "size": round(ball_r / 2.0, 4), "solid": True}},
                          {"type": "specular", "influence": 0.2, "color": [1.0, 1.0, 1.0], "power": 40.0}]}
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 4, "depthThreshold": 0.01},
        "background": [0.01, 0.012, 0.02],
        "camera": {"position": [0.0, 0.0, 0.0], "lookAt": [0.0, 0.0, 1.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": round(vfov, 4), "horizontalAngle": round(hfov, 4),
                   "aspectRatio": round(width / height, 6),
                   "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": "srgb",
                   "lens": dict(lens, sensorWidth=sensor, millimetersPerUnit=1000.0, focusDistance=round(near - ball_r, 4))},
        "objects": [ball] + lamps,
        "lights": [{"type": "point", "position": [-0.6, 0.8, 0.2], "color": [0.9, 0.85, 0.8]},
                   {"type": "point", "position": [0.8, -0.2, 0.0], "color": [0.15, 0.18, 0.25]}],
    }


def flare_scene(name, lens, size, grid, sensor=36.0, squeeze=1.0):
    """A bright lamp off to the upper right over a gray bar, through a lens
    whose ghosts are traced (2026-alpha-0.29.2)."""
    width, height = size
    focal = 50.0
    hfov = 2.0 * math.degrees(math.atan(squeeze * sensor / 2.0 / focal))
    vfov = 2.0 * math.degrees(math.atan(squeeze * sensor * height / width / 2.0 / focal))
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 4, "depthThreshold": 0.01},
        "background": [0.01, 0.012, 0.02],
        "camera": {"position": [0.0, 0.0, 0.0], "lookAt": [0.0, 0.0, 1.0], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": round(vfov, 4), "horizontalAngle": round(hfov, 4),
                   "aspectRatio": round(width / height, 6),
                   "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": "srgb",
                   "lens": dict(lens, sensorWidth=sensor, millimetersPerUnit=1000.0, focusDistance=6.0)},
        "objects": [
            {"type": "sphere", "center": [1.0, 0.5, 6.0], "radius": 0.35,
             "materials": [{"type": "glow", "color": [25.0, 23.0, 20.0]}]},
            {"type": "box", "center": [0.0, -0.6, 6.0], "size": [3.0, 0.2, 1.0],
             "materials": [{"type": "diffuse", "color": [0.5, 0.5, 0.5]}]},
        ],
        "lights": [{"type": "point", "position": [1.0, 2.0, 3.0], "color": [0.6, 0.6, 0.6]}],
    }


def main():
    args = [a for a in sys.argv[1:]]
    size = (240, 160)
    grid = 5
    if "--size" in args:
        i = args.index("--size")
        size = (int(args[i + 1]), int(args[i + 2]))
        grid = 8
        del args[i:i + 3]
    scenes = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    out = [
            # name, lens, focal length, ball distance and radius, lamps' distance
        # and radius, lamps across and down (all in meters), film width (mm):
        # 35 mm film for the Helios, a quarter plate (4 1/4 in) for the Petzval
        ("bokeh_test", {"prescription": "helios-44-2-58mm", "fNumber": 2.8, "blades": 6, "bladeRotation": 0.0}, 58.0,
         0.6, 0.03, 10.0, 0.03, (9, 6), 36.0),
        ("swirl_test", {"prescription": "petzval-portrait"}, 150.0, 1.2, 0.06, 3.0, 0.012, (9, 6), 108.0),
    ]
    for name, lens, focal, near, ball_r, far, lamp_r, counts, sensor in out:
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(scene(name, lens, focal, size, grid, near, ball_r, far, lamp_r, counts, sensor), f, indent=4)
            f.write("\n")
        print(path)
    # The anamorphic (2026-alpha-0.29.3): the Speed Panchro behind the 2x
    # Kowa on 35 mm film's full 4-perf width (22 mm), the picture 2.39:1 once
    # unsqueezed; the lamps blur into tall ovals.
    wide = (size[0], int(round(size[0] / 2.39)))
    kowa = {"prescription": "speed-panchro-50mm", "attachment": "kowa-anamorphic-2x", "fNumber": 2.0}
    # The Planar 50 mm f/0.7 behind the Kollmorgen 0.73x adapter, wide open
    # on 35 mm film, as for Barry Lyndon's candlelit scenes: about 36.5 mm at
    # f/0.72 (the adapter's edge rays cost the Planar a little of its f/0.7).
    path = os.path.join(scenes, "kollmorgen_test.ray")
    with open(path, "w", newline="\n") as f:
        json.dump(scene("kollmorgen_test", {"prescription": "planar-50mm-f0.7", "attachment": "kollmorgen-0.73x"},
                        36.5, size, grid, 1.5, 0.12, 6.0, 0.03, (9, 6), 22.0), f, indent=4)
        f.write("\n")
    print(path)
    path = os.path.join(scenes, "anamorphic_test.ray")
    with open(path, "w", newline="\n") as f:
        json.dump(scene("anamorphic_test", kowa, 50.0, wide, grid, 1.0, 0.07, 12.0, 0.04, (11, 5), 22.0, 1.85), f, indent=4)
        f.write("\n")
    print(path)
    # The Speed Panchro uncoated, as the 1930s lens was, its ghosts traced.
    flares = [("flare_test", {"prescription": "speed-panchro-50mm", "fNumber": 2.8, "coating": "uncoated", "ghosts": 0.3})]
    if "--coated" in sys.argv:
        flares.append(("flare_coated", {"prescription": "speed-panchro-50mm", "fNumber": 2.8, "coating": "single", "ghosts": 0.3}))
    for name, lens in flares:
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(flare_scene(name, lens, size, grid * 2), f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
