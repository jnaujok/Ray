#!/usr/bin/env python3
"""Writes scenes/cloth_test.ray, the sample scene for the cloth object.

A checked tablecloth dropped over a round table, a sheet of silk settled over
a ball on the floor, and a flag pinned along its hoist to a pole, flying in a
gusting wind. Every cloth is worked out when the scene loads, by the XPBD
solver (--solver pbd for 0.29.8's springs, as the scene was until 0.34.1).
Bake the written scene (raythrower --bake) before committing it: cloth is
chaotic, and different compilers work it out differently.

    tools/make_cloth_scene.py [--size W H] [--grid N] [--solver xpbd|pbd] [--out FILE]
    tools/make_cloth_scene.py --satin [--size W H] --out FILE

--satin writes the gallery's satin instead: a dark blue satin sheet (a pbr base
with a blue sheen) dropped tilted through turbulent air over a ball.

--tablecloth writes the gallery's tablecloth of 0.34.1: a gingham tablecloth,
100 masses across, dropped by the XPBD solver over a round cafe table, lit low
from one side so its folds show.

    tools/make_cloth_scene.py --tablecloth [--size W H] [--solver xpbd|pbd] --out FILE
"""

import argparse
import json
import os
import sys


def diffuse(color, influence=0.85, texture=None):
    material = {"type": "diffuse", "influence": influence, "color": color, "diffuseCast": False}
    if texture:
        material["texture"] = texture
    return [{"type": "ambient", "influence": 1.0, "color": [0.03, 0.03, 0.03]}, material]


def scene(width, height, grid, solver="xpbd"):
    objects = [
        {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
         "materials": diffuse([0.75, 0.72, 0.66], 0.85,
                              {"type": "checker", "colors": [[0.55, 0.52, 0.48], [0.7, 0.67, 0.62]], "size": 0.5, "solid": True})},
        {"type": "plane", "position": [0.0, 0.0, 3.5], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
         "materials": diffuse([0.62, 0.66, 0.72], 0.85)},
            # The round table: a top on a pedestal.
        {"type": "cylinder", "base": [0.0, 0.72, 0.6], "top": [0.0, 0.76, 0.6], "radius": 0.6, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": diffuse([0.45, 0.28, 0.15], 0.8)},
        {"type": "cylinder", "base": [0.0, 0.0, 0.6], "top": [0.0, 0.72, 0.6], "radius": 0.06, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": diffuse([0.3, 0.18, 0.1], 0.8)},
        {"type": "cylinder", "base": [0.0, 0.0, 0.6], "top": [0.0, 0.04, 0.6], "radius": 0.3, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": diffuse([0.3, 0.18, 0.1], 0.8)},
            # The tablecloth, dropped from just above the table.
        {"type": "cloth", "name": "tablecloth", "size": [1.7, 1.7], "grid": [grid, grid],
         "position": [0.0, 0.85, 0.6], "rotation": [0.0, 20.0, 0.0], "time": 2.5, "thickness": 0.006,
         "color": [0.5, 0.5, 0.5],
         "materials": diffuse([1.0, 1.0, 1.0], 0.85,
                              {"type": "checker", "colors": [[0.75, 0.1, 0.1], [0.95, 0.93, 0.88]], "size": 0.0625})},
            # A ball, and silk settled over it.
        {"type": "sphere", "center": [-1.55, 0.35, -0.2], "radius": 0.35, "color": [0.5, 0.5, 0.5],
         "materials": diffuse([0.2, 0.4, 0.75], 0.8)},
        {"type": "cloth", "name": "silk", "size": [1.4, 1.4], "grid": [grid, grid],
         "position": [-1.55, 0.75, -0.2], "rotation": [0.0, 45.0, 0.0], "density": 0.06, "bend": 0.0002, "friction": 0.6,
         "time": 2.5, "thickness": 0.004, "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "ambient", "influence": 1.0, "color": [0.03, 0.03, 0.03]},
                       {"type": "diffuse", "influence": 0.6, "color": [0.9, 0.75, 0.3], "diffuseCast": False},
                       {"type": "specular", "influence": 0.4, "color": [1.0, 0.9, 0.6], "power": 30}]},
            # A flag on a pole in a gusting wind from the left.
        {"type": "cylinder", "base": [1.6, 0.0, 1.2], "top": [1.6, 2.6, 1.2], "radius": 0.025, "capped": True,
         "color": [0.5, 0.5, 0.5], "materials": diffuse([0.8, 0.8, 0.82], 0.7)},
        {"type": "cloth", "name": "flag", "size": [0.9, 0.6], "grid": [grid, (grid * 2) // 3],
         "position": [2.075, 2.2, 1.2], "rotation": [-90.0, 0.0, 0.0], "pinEdge": "left", "density": 0.12,
         "wind": [6.0, 0.0, -1.0], "gust": 0.5, "gustScale": 0.4, "time": 3.0, "selfCollision": False,
         "color": [0.5, 0.5, 0.5],
         "materials": diffuse([1.0, 1.0, 1.0], 0.85,
                              {"type": "checker", "colors": [[0.1, 0.25, 0.6], [0.95, 0.85, 0.2]], "size": 0.15})},
    ]
    if solver != "pbd":
        for item in objects:
            if item["type"] == "cloth":
                item["solver"] = solver
                    # The silk's bend, made for the springs, isn't the
                    # solver's; it is lighter than the tablecloth.
                item.pop("bend", None)
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": "cloth_test.out", "colorDepth": 8,
                     "maximumDepth": 8, "depthThreshold": 0.01},
        "background": [0.0, 0.0, 0.0],
        "camera": {"position": [0.1, 1.75, -4.9], "lookAt": [0.1, 1.05, 0.6], "up": [0.0, 1.0, 0.0],
                   "verticalAngle": 40.0, "horizontalAngle": 51.0, "aspectRatio": width / height,
                   "sampler": {"type": "stratified", "grid": 3, "seed": 0}, "colorModel": "clip"},
        "objects": objects,
        "lights": [
            {"type": "rectangleLight", "position": [-2.0, 3.6, -2.0], "color": [0.85, 0.82, 0.78],
             "edge1": [1.5, 0.0, 0.0], "edge2": [0.0, 0.0, 1.5], "samples": 4},
            {"type": "point", "position": [3.0, 3.0, -3.0], "color": [0.35, 0.37, 0.4]},
        ],
    }


def satin_scene(width, height):
    sheet = {"type": "cloth", "name": "satin", "size": [2.8, 2.8], "grid": [100, 100], "position": [0.0, 1.7, 0.0],
             "rotation": [25, 20, 0], "density": 0.12, "bend": 0.0002, "shear": 0.03, "compress": 0.4, "friction": 0.8, "time": 4.0,
             "thickness": 0.004, "drag": 0.6, "wind": [0.2, -1.0, 0.1], "gust": 1.5, "gustScale": 0.3,
             "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "layered",
                            "base": [{"type": "pbr", "influence": 1.0, "color": [0.06, 0.13, 0.42], "metallic": 0.75,
                                      "roughness": 0.28}],
                            "sheen": {"color": [0.25, 0.45, 1.0], "roughness": 0.35}}]}
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": "satin.out", "colorDepth": 8,
                     "maximumDepth": 6, "depthThreshold": 0.01},
        "background": [0.0, 0.0, 0.0],
        "camera": {"position": [1.3, 2.1, -2.3], "lookAt": [0.0, 0.3, 0.05], "up": [0, 1, 0], "verticalAngle": 40.0,
                   "horizontalAngle": 40.0 * width / height, "aspectRatio": width / height,
                   "sampler": {"type": "stratified", "grid": 6, "seed": 0}, "colorModel": "srgb"},
        "objects": [
            {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0], "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "diffuse", "influence": 0.6, "color": [0.05, 0.05, 0.06], "diffuseCast": False}]},
            {"type": "sphere", "center": [0, 0.45, 0], "radius": 0.45, "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "diffuse", "influence": 0.8, "color": [0.3, 0.3, 0.3], "diffuseCast": False}]},
            sheet,
        ],
        "lights": [
            {"type": "rectangleLight", "position": [-2.2, 2.6, -0.6], "color": [1.6, 1.65, 1.8], "edge1": [0.6, 0.9, 0.0],
             "edge2": [0.0, 0.0, 1.6], "samples": 16},
            {"type": "rectangleLight", "position": [1.6, 1.4, 1.8], "color": [0.45, 0.55, 0.9], "edge1": [0.0, 0.8, 0.0],
             "edge2": [1.0, 0.0, 0.0], "samples": 8},
        ],
    }


def tablecloth_scene(width, height, solver="xpbd"):
    cloth = {"type": "cloth", "name": "tablecloth", "size": [1.8, 1.8], "grid": [100, 100], "position": [0.0, 0.86, 0.0],
             "rotation": [0.0, 20.0, 0.0], "time": 3.0, "thickness": 0.005, "color": [0.5, 0.5, 0.5],
             "materials": diffuse([1.0, 1.0, 1.0], 0.85,
                                  {"type": "checker", "colors": [[0.72, 0.12, 0.1], [0.96, 0.94, 0.9]], "size": 0.045})}
    if solver != "pbd":
        cloth["solver"] = solver
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": width, "imageHeight": height, "imageFile": "tablecloth.out", "colorDepth": 8,
                     "maximumDepth": 6, "depthThreshold": 0.01},
        "background": [0.0, 0.0, 0.0],
        "camera": {"position": [0.35, 1.45, -2.75], "lookAt": [0.0, 0.55, 0.0], "up": [0, 1, 0], "verticalAngle": 36.0,
                   "horizontalAngle": 36.0 * width / height, "aspectRatio": width / height,
                   "sampler": {"type": "stratified", "grid": 5, "seed": 0}, "colorModel": "srgb"},
        "objects": [
                # A wooden floor and a pale wall behind.
            {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0], "color": [0.5, 0.5, 0.5],
             "materials": diffuse([0.62, 0.42, 0.26], 0.8,
                                  {"type": "checker", "colors": [[0.5, 0.33, 0.2], [0.58, 0.39, 0.24]], "size": 0.15, "solid": True})},
            {"type": "plane", "position": [0, 0, 2.2], "normal": [0, 0, -1], "color": [0.5, 0.5, 0.5],
             "materials": diffuse([0.8, 0.76, 0.68], 0.85)},
                # The cafe table: a round top on a pedestal.
            {"type": "cylinder", "base": [0, 0.73, 0], "top": [0, 0.76, 0], "radius": 0.55, "capped": True, "color": [0.5, 0.5, 0.5],
             "materials": diffuse([0.4, 0.25, 0.13], 0.8)},
            {"type": "cylinder", "base": [0, 0, 0], "top": [0, 0.73, 0], "radius": 0.05, "capped": True, "color": [0.5, 0.5, 0.5],
             "materials": diffuse([0.15, 0.15, 0.15], 0.8)},
            {"type": "cylinder", "base": [0, 0, 0], "top": [0, 0.03, 0], "radius": 0.28, "capped": True, "color": [0.5, 0.5, 0.5],
             "materials": diffuse([0.15, 0.15, 0.15], 0.8)},
            cloth,
        ],
        "lights": [
                # Low window light from the left, so the folds throw shade, and a soft fill.
            {"type": "rectangleLight", "position": [-3.6, 0.9, -2.4], "color": [1.1, 1.02, 0.9], "edge1": [0.0, 1.2, 0.0],
             "edge2": [0.3, 0.0, 1.4], "samples": 16},
            {"type": "rectangleLight", "position": [1.2, 2.6, -2.2], "color": [0.22, 0.24, 0.3], "edge1": [1.2, 0.0, 0.0],
             "edge2": [0.0, 0.0, 1.2], "samples": 8},
        ],
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--size", nargs=2, type=int, default=[160, 120], metavar=("W", "H"))
    parser.add_argument("--grid", type=int, default=36, help="masses across each cloth (default 36)")
    parser.add_argument("--solver", choices=["xpbd", "pbd"], default="xpbd", help="the cloths' solver (default xpbd)")
    parser.add_argument("--tablecloth", action="store_true", help="write the gallery's gingham tablecloth (0.34.1) instead")
    parser.add_argument("--satin", action="store_true", help="write the gallery's satin sheet over a ball instead")
    parser.add_argument("--out", default=os.path.join(os.path.dirname(__file__), "..", "scenes", "cloth_test.ray"))
    args = parser.parse_args()
    with open(args.out, "w") as handle:
        if args.satin:
            built = satin_scene(*args.size)
        elif args.tablecloth:
            built = tablecloth_scene(args.size[0], args.size[1], args.solver)
        else:
            built = scene(args.size[0], args.size[1], args.grid, args.solver)
        json.dump(built, handle, indent=4)
        handle.write("\n")
    return 0


if __name__ == "__main__":
    sys.exit(main())
