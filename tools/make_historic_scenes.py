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


def checker_material(colors, size, ambient=0.03):
    return [{"type": "ambient", "influence": 1.0, "color": [ambient, ambient, ambient]},
            {"type": "diffuse", "influence": 0.8, "color": [1.0, 1.0, 1.0],
             "texture": {"type": "checker", "colors": colors, "size": size, "solid": True}}]


def ball_material(size):
    return [{"type": "ambient", "influence": 1.0, "color": [0.04, 0.03, 0.03]},
            {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
             "texture": {"type": "checker", "colors": [[0.8, 0.12, 0.1], [0.92, 0.9, 0.85]], "size": size, "solid": True}},
            {"type": "specular", "influence": 0.2, "color": [1.0, 1.0, 1.0], "power": 40.0}]


def body_scene(name, size, grid, camera, objects, lights, background):
    width, height = size
    camera = dict({"up": [0.0, 1.0, 0.0], "verticalAngle": 30.0, "horizontalAngle": 36.0,
                   "aspectRatio": round(width / height, 6),
                   "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "colorModel": "srgb"}, **camera)
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 4, "depthThreshold": 0.01},
        "background": background,
        "camera": camera,
        "objects": objects,
        "lights": lights,
    }


def tilt_scene(name, size, grid, tilt):
    """A 4 x 5 view camera 0.6 m over a checkered table, looking down 18
    degrees at balls from 0.75 to 6 m, the Protar 200 mm all but wide open;
    a forward tilt of the front standard lays the plane of focus along the
    table (Scheimpflug), so near and far balls are sharp at once
    (2026-alpha-0.29.4)."""
    balls = []
    for i, z in enumerate([0.75, 1.0, 1.35, 1.8, 2.4, 3.2, 4.3, 6.0]):
        x = 0.1575 if i % 2 else -0.1575
        balls.append({"type": "sphere", "center": [x, 0.06, z], "radius": 0.06, "materials": ball_material(0.025)})
    ground = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
              "materials": checker_material([[0.15, 0.15, 0.17], [0.85, 0.83, 0.78]], 0.1)}
    lens = {"fNumber": 7.5}
    if tilt:
        lens["movements"] = {"tilt": tilt}
    camera = {"position": [0.0, 0.6, 0.0], "lookAt": [0.0, 0.0, 1.8466], "body": "view-4x5", "lens": lens}
    return body_scene(name, size, grid, camera, [ground] + balls,
                      [{"type": "point", "position": [-3.0, 8.0, 2.0], "color": [0.9, 0.88, 0.82]},
                       {"type": "point", "position": [3.0, 4.0, -2.0], "color": [0.25, 0.27, 0.32]}],
                      [0.55, 0.65, 0.8])


def rise_scene(name, size, grid, rise, aim_up=False):
    """A tower 8 m tall and 13 m off, from a 4 x 5 view camera held level at
    1.5 m with its front standard raised 38 mm: the whole tower in frame and
    its sides upright. Aimed up at it instead (aim_up), with no rise, its
    sides lean in (2026-alpha-0.29.4)."""
    ground = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
              "materials": checker_material([[0.25, 0.3, 0.22], [0.4, 0.45, 0.33]], 1.0)}
    walls = [[0.82, 0.78, 0.7], [0.3, 0.32, 0.38]]
    objects = [ground,
               {"type": "box", "center": [0.0, 4.0, 13.0], "size": [2.4, 8.0, 2.4], "color": [0.5, 0.5, 0.5],
                "materials": checker_material(walls, 0.4, 0.05)},
               {"type": "box", "center": [-3.2, 1.6, 15.0], "size": [2.6, 3.2, 3.0], "color": [0.5, 0.5, 0.5],
                "materials": checker_material([[0.7, 0.55, 0.45], [0.35, 0.25, 0.22]], 0.4, 0.05)},
               {"type": "box", "center": [3.4, 2.4, 16.0], "size": [2.8, 4.8, 3.0], "color": [0.5, 0.5, 0.5],
                "materials": checker_material([[0.75, 0.75, 0.78], [0.3, 0.3, 0.34]], 0.4, 0.05)}]
    lens = {"fNumber": 22.0, "focusDistance": 13.0}
    if rise:
        lens["movements"] = {"rise": rise}
    camera = {"position": [0.0, 1.5, 0.0], "lookAt": [0.0, 4.0 if aim_up else 1.5, 13.0], "body": "view-4x5", "lens": lens}
    return body_scene(name, size, grid, camera, objects,
                      [{"type": "point", "position": [-20.0, 30.0, -10.0], "color": [0.95, 0.92, 0.85]},
                       {"type": "point", "position": [15.0, 10.0, -5.0], "color": [0.25, 0.28, 0.35]}],
                      [0.5, 0.65, 0.85])


def daguerreotype_scene(name, size, grid, plate=True):
    """The Giroux daguerreotype camera of 1839, its Chevalier landscape lens
    on a whole plate: a direct positive, so the picture is seen mirrored, the
    sign behind the still life reading backward (2026-alpha-0.29.4). Since
    2026-alpha-0.29.6 the picture is the plate's own: iodized silver, which
    sees only violet and blue (the red checks go dark, the blue ones pale,
    the gold sign dark), exposed 15 minutes at the lens's f/15 and shown as
    silver-mercury highlights on the dark mirror of the plate. plate=False
    keeps 0.29.4's full color, for the gallery's comparison."""
    ground = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
              "materials": checker_material([[0.3, 0.25, 0.2], [0.45, 0.38, 0.3]], 0.25)}
    sign = {"type": "text", "string": "Giroux 1839", "font": "fonts/Lato-Bold.ttf", "size": 0.32, "depth": 0.06,
            "align": "center", "position": [0.0, 0.75, 4.2], "color": [0.5, 0.5, 0.5],
            "materials": [{"type": "ambient", "influence": 1.0, "color": [0.08, 0.06, 0.03]},
                          {"type": "diffuse", "influence": 0.85, "color": [0.9, 0.75, 0.4]}]}
    objects = [ground, sign,
               {"type": "sphere", "center": [-0.35, 0.2, 3.0], "radius": 0.2, "materials": ball_material(0.08)},
               {"type": "box", "center": [0.4, 0.25, 3.3], "size": [0.4, 0.5, 0.4], "color": [0.5, 0.5, 0.5],
                "materials": checker_material([[0.2, 0.3, 0.6], [0.85, 0.85, 0.8]], 0.1, 0.05)}]
    camera = {"position": [0.0, 1.0, 0.0], "lookAt": [0.0, 0.55, 3.6], "body": "giroux-daguerreotype", "lens": {}}
    if plate:
        camera["colorModel"] = {"type": "film", "stock": "daguerreotype", "shutter": 900.0, "fStop": "lens", "width": 216.0}
    return body_scene(name, size, grid, camera, objects,
                      [{"type": "point", "position": [-2.0, 4.0, 0.5], "color": [0.95, 0.92, 0.85]},
                       {"type": "point", "position": [3.0, 2.0, 0.0], "color": [0.2, 0.22, 0.28]}],
                      [0.35, 0.33, 0.3])


def main():
    args = [a for a in sys.argv[1:] if a not in ("--coated", "--compare")]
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
    # Camera bodies and movements (2026-alpha-0.29.4): a 4 x 5 view camera's
    # front tilt and rise, and the Giroux daguerreotype camera. --compare also
    # writes the same shots without the movements, for the gallery.
    height = size[1]
    bodies = [("tilt_test", tilt_scene("tilt_test", (height * 5 // 4, height), grid, 18.5)),
              ("rise_test", rise_scene("rise_test", (height * 4 // 5, height), grid, 38.0)),
              ("daguerreotype_test", daguerreotype_scene("daguerreotype_test", (height * 17 // 13, height), grid))]
    if "--compare" in sys.argv:
        bodies += [("tilt_none", tilt_scene("tilt_none", (height * 5 // 4, height), grid, 0.0)),
                   ("rise_aimed", rise_scene("rise_aimed", (height * 4 // 5, height), grid, 0.0, True)),
                   ("daguerreotype_color", daguerreotype_scene("daguerreotype_color", (height * 17 // 13, height), grid,
                                                               False))]
    for name, data in bodies:
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
