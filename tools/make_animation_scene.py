#!/usr/bin/env python3
"""Writes scenes/animation_test.ray: a short keyframed animation.

A ball bounces across a checkered floor (eased at the top of each bounce
and squashed nowhere: Ray's placements are rigid), a box turns a whole
turn, an instanced pyramid circles the middle, and the camera dollies in
and rises a little. The shutter is open half of each frame, so whatever
moves fast blurs.

    tools/make_animation_scene.py [--size WxH] [--grid N] [--out FILE]

The test renders it small (160x120, 2x2 samples); the gallery renders it
larger with --size 640x360 --grid 4.
"""

import argparse
import json


def matte(color, ambient=0.15):
    return [
        {"type": "ambient", "influence": 1.0, "color": [ambient] * 3},
        {"type": "diffuse", "influence": 0.85, "color": color, "diffuseCast": False},
    ]


def shiny(color):
    return matte(color) + [
        {"type": "specular", "influence": 0.5, "color": [1, 1, 1], "power": 0.25, "indexOfRefraction": 1.5, "materialHighlight": False}
    ]


def scene(width, height, grid):
    frames = 24
    bounce = []
        # Four bounces across, from x -3 to 3: on the floor at frames 0, 6,
        # 12, 18 and 24, at the top (eased) between.
    for n in range(0, frames + 1, 3):
        x = -3.0 + 6.0 * n / frames
        top = (n // 3) % 2 == 1
        bounce.append({"frame": n, "move": [round(x + 3.0, 6), 1.6 if top else 0.0, 0.0],
                       "turn": [0, 0, round(-360.0 * n / frames, 6)], "ease": top})
    pyramid = {
        "type": "mesh", "name": "pyramid",
        "vertices": [[-0.5, 0, -0.5], [0.5, 0, -0.5], [0.5, 0, 0.5], [-0.5, 0, 0.5], [0, 0.9, 0]],
        "faces": [[0, 4, 1], [1, 4, 2], [2, 4, 3], [3, 4, 0], [0, 2, 3], [0, 1, 2]],
        "materials": shiny([0.95, 0.75, 0.2]),
    }
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {
            "imageWidth": width,
            "imageHeight": height,
            "imageFile": "animation_test.out",
            "colorDepth": 8,
            "maximumDepth": 6,
            "depthThreshold": 0.01,
            "animation": {"start": 0, "end": frames - 1, "fps": 12, "frame": 0, "shutter": 0.5},
        },
        "background": [0.6, 0.75, 0.95],
        "camera": {
            "position": [0.0, 1.8, -9.0],
            "lookAt": [0.0, 0.8, 1.0],
            "up": [0, 1, 0],
            "verticalAngle": 34.0,
            "horizontalAngle": 45.0,
            "aspectRatio": round(width / height, 6),
            "sampler": {"type": "stratified", "grid": grid},
            "colorModel": "clip",
            "keys": [
                {"frame": 0, "position": [-1.5, 1.6, -9.5], "ease": True},
                {"frame": frames - 1, "position": [1.0, 2.6, -7.0], "lookAt": [0.0, 0.6, 1.0], "ease": True},
            ],
        },
        "prototypes": [pyramid],
        "objects": [
            {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0], "color": [0.5, 0.5, 0.5],
             "materials": [
                 {"type": "ambient", "influence": 1.0, "color": [0.15, 0.15, 0.15]},
                 {"type": "diffuse", "influence": 0.85, "color": [1, 1, 1], "diffuseCast": False,
                  "texture": {"type": "checker", "colors": [[0.2, 0.2, 0.2], [0.85, 0.85, 0.85]],
                              "size": 0.5, "solid": False}}]},
            {"type": "animated", "pivot": [-3.0, 0.5, 2.0], "keys": bounce,
             "objects": [{"type": "sphere", "center": [-3.0, 0.5, 2.0], "radius": 0.5, "color": [0.5, 0.5, 0.5],
                          "materials": shiny([0.9, 0.25, 0.2])},
                         {"type": "sphere", "center": [-3.0, 0.5, 1.48], "radius": 0.12, "color": [0.5, 0.5, 0.5],
                          "materials": matte([0.95, 0.95, 0.95])}]},
            {"type": "animated", "interpolation": "linear",
             "keys": [{"frame": 0, "turn": [0, 0, 0]}, {"frame": frames, "turn": [0, 360, 0]}],
             "objects": [{"type": "box", "center": [2.2, 0.6, 3.2], "size": [1.2, 1.2, 1.2], "rotation": [0, 0, 0],
                          "color": [0.5, 0.5, 0.5], "materials": matte([0.25, 0.45, 0.9])}]},
            {"type": "animated", "pivot": [0, 0, 1.5], "interpolation": "linear",
             "keys": [{"frame": 0, "turn": [0, 0, 0]}, {"frame": frames, "turn": [0, -360, 0]}],
             "objects": [{"type": "instance", "of": "pyramid", "position": [0, 0, -0.2], "scale": 0.9}]},
        ],
        "lights": [
            {"type": "point", "position": [-4.0, 8.0, -6.0], "color": [0.9, 0.9, 0.9]},
            {"type": "directional", "direction": [0.4, -1.0, 0.6], "color": [0.35, 0.35, 0.35]},
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    parser.add_argument("--size", default="160x120")
    parser.add_argument("--grid", type=int, default=2)
    parser.add_argument("--out", default="scenes/animation_test.ray")
    args = parser.parse_args()
    width, height = (int(v) for v in args.size.lower().split("x"))
    with open(args.out, "w") as out:
        json.dump(scene(width, height, args.grid), out, indent=4)
        out.write("\n")


if __name__ == "__main__":
    main()
