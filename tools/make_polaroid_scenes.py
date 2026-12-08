#!/usr/bin/env python3
"""Write the Polaroid scenes (2026-alpha-0.29.10):

    make_polaroid_scenes.py [--size W] [--gallery] [scenes]

  - polaroid_test.ray: a birthday table on a summer lawn (a cake and its
    candles on a checked cloth, balloons, a present, a picket fence) through
    the folding SX-70 on its own integral film, the print forty years old:
    the white frame with its wide lower edge, the picture soft and warm, its
    cyan faded toward amber, development a little uneven and the reagent's
    blotches along the top edge, opposite the pod.

The test scene is small (132 x 160) with a 4 x 4 stratified sampler; --size W
writes it W pixels wide (the height follows the print's shape). --gallery
also writes the same table through each camera on its own film, fresh
(polaroid_swinger, polaroid_colorpack, polaroid_big_shot, which stands a
metre from the cake as its fixed focus needs, and polaroid_sx70), Polacolor
fifty years on (polaroid_polacolor_aged), a perfect print with no marks
(polaroid_perfect), and the black and white pack films Type 107 and Type 87
(polaroid_type107, polaroid_type87). Only the Python standard library is
needed, and the scenes come out the same every time.
"""
import json
import os
import sys


def matte(color, ambient=0.04, diffuse=0.85):
    return [{"type": "ambient", "influence": 1.0, "color": [round(c * ambient / 0.85, 4) for c in color]},
            {"type": "diffuse", "influence": diffuse, "color": color}]


def shiny(color, ambient=0.04, power=60.0, share=0.3):
    return matte(color, ambient) + [{"type": "specular", "influence": share, "color": [1.0, 1.0, 1.0], "power": power}]


# Each body's print, mm across and down (the image covers it, frame and all),
# its stock, and how it is exposed (sunny 16: 256 * shutter * ISO / f^2 = 1).
BODIES = {
    "polaroid-swinger": ((83.0, 64.0), "type-20", 1.0 / 200.0, 62.0),
    "polaroid-colorpack": ((108.0, 83.0), "polacolor", 1.0 / 250.0, 8.8),
    "polaroid-big-shot": ((108.0, 83.0), "polacolor", 1.0 / 50.0, 17.0),
    "polaroid-sx-70": ((88.0, 107.0), "sx-70", 1.0 / 150.0, 16.0),
}


def birthday_table():
    """The table, the cake and the party things, in metres."""
    white = matte([0.82, 0.8, 0.76])
    objects = [
        # A summer lawn, and a picket fence across the back of the yard.
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": matte([0.16, 0.34, 0.08])},
        {"type": "box", "center": [0.0, 0.62, 5.0], "size": [14.0, 0.08, 0.04], "color": [0.5, 0.5, 0.5],
         "materials": white},
        {"type": "box", "center": [0.0, 0.22, 5.0], "size": [14.0, 0.08, 0.04], "color": [0.5, 0.5, 0.5],
         "materials": white},
        # The table: a top in a red and white checked cloth on four legs.
        {"type": "box", "center": [0.0, 0.74, 2.0], "size": [1.6, 0.04, 0.9], "color": [0.5, 0.5, 0.5],
         "materials": matte([1.0, 1.0, 1.0], 0.04, 0.85)[:1] + [
             {"type": "diffuse", "influence": 0.85, "color": [1.0, 1.0, 1.0],
              "texture": {"type": "checker", "colors": [[0.72, 0.06, 0.05], [0.85, 0.83, 0.8]],
                          "size": 0.1, "solid": True}}]},
        # The cake: white frosting, a pink band, and six candles.
        {"type": "cylinder", "base": [0.0, 0.76, 2.0], "top": [0.0, 0.9, 2.0], "radius": 0.15, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.9, 0.88, 0.84], power=20.0, share=0.15)},
        {"type": "cylinder", "base": [0.0, 0.79, 2.0], "top": [0.0, 0.82, 2.0], "radius": 0.152, "capped": False,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.88, 0.3, 0.5], power=20.0, share=0.15)},
        # A plate under it.
        {"type": "cylinder", "base": [0.0, 0.76, 2.0], "top": [0.0, 0.765, 2.0], "radius": 0.2, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.85, 0.85, 0.85])},
        # A present, blue with a yellow ribbon.
        {"type": "box", "center": [0.48, 0.84, 1.85], "size": [0.2, 0.16, 0.2], "color": [0.5, 0.5, 0.5],
         "materials": shiny([0.08, 0.2, 0.7])},
        {"type": "box", "center": [0.48, 0.84, 1.85], "size": [0.04, 0.165, 0.205], "color": [0.5, 0.5, 0.5],
         "materials": shiny([0.92, 0.75, 0.08])},
        # A glass of orange juice.
        {"type": "cylinder", "base": [-0.42, 0.76, 1.8], "top": [-0.42, 0.88, 1.8], "radius": 0.035, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": shiny([0.95, 0.45, 0.04])},
    ]
    for i in range(6):
        import math
        angle = math.radians(30.0 + 60.0 * i)
        x, z = 0.08 * math.cos(angle), 2.0 + 0.08 * math.sin(angle)
        color = [[0.9, 0.2, 0.3], [0.2, 0.4, 0.9], [0.95, 0.8, 0.1]][i % 3]
        objects.append({"type": "cylinder", "base": [round(x, 4), 0.9, round(z, 4)], "top": [round(x, 4), 0.98, round(z, 4)],
                        "radius": 0.006, "capped": True, "color": [0.5, 0.5, 0.5], "materials": matte(color)})
        # Each candle's flame: a small sphere that lights itself.
        objects.append({"type": "sphere", "center": [round(x, 4), 0.993, round(z, 4)], "radius": 0.009,
                        "materials": [{"type": "ambient", "influence": 1.0, "color": [6.0, 3.6, 1.2]}]})
    # Balloons over the table on strings tied to its far corners.
    for center, color, anchor in (([-0.55, 1.75, 2.35], [0.85, 0.05, 0.06], [-0.75, 0.76, 2.4]),
                                  ([-0.25, 1.95, 2.55], [0.95, 0.78, 0.05], [-0.75, 0.76, 2.4]),
                                  ([0.6, 1.85, 2.45], [0.1, 0.3, 0.85], [0.75, 0.76, 2.4])):
        objects.append({"type": "sphere", "center": center, "radius": 0.16, "materials": shiny(color, power=80.0, share=0.5)})
        objects.append({"type": "cylinder", "base": anchor, "top": [center[0], center[1] - 0.16, center[2]],
                        "radius": 0.002, "capped": False, "color": [0.5, 0.5, 0.5], "materials": matte([0.9, 0.9, 0.9])})
    for x in (-0.72, 0.72):
        for z in (1.6, 2.4):
            objects.append({"type": "box", "center": [x, 0.36, z], "size": [0.05, 0.72, 0.05], "color": [0.5, 0.5, 0.5],
                            "materials": matte([0.45, 0.3, 0.18])})
    # The pickets.
    for i in range(-30, 31):
        objects.append({"type": "box", "center": [i * 0.22, 0.45, 5.03], "size": [0.09, 0.9, 0.02], "color": [0.5, 0.5, 0.5],
                        "materials": white})
    return objects


def scene(name, body, width, grid, film=None, lens=None, close=False):
    (print_w, print_h), stock, shutter, fstop = BODIES[body]
    height = int(round(width * print_h / print_w))
    position = [0.15, 1.42, 1.25] if close else [0.45, 1.3, 0.05]
    look_at = [0.0, 0.92, 2.0] if close else [0.0, 1.15, 2.0]
    camera = {"position": position, "lookAt": look_at, "up": [0.0, 1.0, 0.0],
              "verticalAngle": 30.0, "horizontalAngle": round(30.0 * width / height, 4),
              "aspectRatio": round(width / height, 6),
              "sampler": {"type": "stratified", "grid": grid, "seed": 0}, "body": body, "lens": lens or {}}
    model = {"type": "film", "stock": stock, "shutter": round(shutter, 6), "fStop": fstop, "width": print_w, "seed": 7}
    model.update(film or {})
    camera["colorModel"] = model
    sun = {"type": "directional", "direction": [0.5, -0.62, 0.6], "color": [1.25, 1.22, 1.15], "angle": 0.53,
           "samples": 2, "spectrum": "d65"}
    sky = {"type": "point", "position": [-2.0, 9.0, -3.0], "color": [0.3, 0.38, 0.55]}
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": name + ".out", "colorDepth": 8,
                     "maximumDepth": 4, "depthThreshold": 0.01},
        "background": [0.3, 0.52, 0.95],
        "camera": camera,
        "objects": birthday_table(),
        "lights": [sun, sky],
    }


def main():
    args = [a for a in sys.argv[1:] if a != "--gallery"]
    width = None
    grid = 4
    if "--size" in args:
        i = args.index("--size")
        width = int(args[i + 1])
        grid = 6
        del args[i:i + 2]
    scenes = args[0] if args else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")
    out = [("polaroid_test", scene("polaroid_test", "polaroid-sx-70", width or 132, grid, {"age": 40.0}))]
    if "--gallery" in sys.argv:
        w = width or 480
        out += [
            ("polaroid_swinger", scene("polaroid_swinger", "polaroid-swinger", w, grid)),
            ("polaroid_colorpack", scene("polaroid_colorpack", "polaroid-colorpack", w, grid)),
            ("polaroid_big_shot", scene("polaroid_big_shot", "polaroid-big-shot", w, grid,
                                        lens={"focusDistance": 0.97}, close=True)),
            ("polaroid_sx70", scene("polaroid_sx70", "polaroid-sx-70", w, grid)),
            ("polaroid_sx70_aged", scene("polaroid_sx70_aged", "polaroid-sx-70", w, grid, {"age": 40.0})),
            ("polaroid_polacolor_aged", scene("polaroid_polacolor_aged", "polaroid-colorpack", w, grid, {"age": 50.0})),
            ("polaroid_perfect", scene("polaroid_perfect", "polaroid-colorpack", w, grid, {"processing": 0.0})),
            ("polaroid_type107", scene("polaroid_type107", "polaroid-colorpack", w, grid,
                                       {"stock": "type-107", "shutter": round(1.0 / 500.0, 6), "fStop": 39.0})),
            ("polaroid_type87", scene("polaroid_type87", "polaroid-colorpack", w, grid,
                                      {"stock": "type-87", "width": 83.0, "shutter": round(1.0 / 500.0, 6), "fStop": 39.0})),
        ]
    for name, data in out:
        if name == "polaroid_type87":
            # The square 80-series print, 83 x 86 mm.
            data["settings"]["imageHeight"] = int(round(data["settings"]["imageWidth"] * 86.0 / 83.0))
            data["camera"]["aspectRatio"] = round(83.0 / 86.0, 6)
            data["camera"]["horizontalAngle"] = round(30.0 * 83.0 / 86.0, 4)
        path = os.path.join(scenes, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=4)
            f.write("\n")
        print(path)


if __name__ == "__main__":
    main()
