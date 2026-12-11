#!/usr/bin/env python3
"""Writes the classic test model scenes into scenes/.

    classic_test.ray    the freely licensed ones, kept in the repository:
                        Spot the cow (Keenan Crane, public domain) in her own
                        texture, Blender's Suzanne, and the Utah teapot (Newell's
                        patches) in the white glazed porcelain of the Melitta pot
    classic_scans.ray   the Stanford scans, read from models/classic/ (fetched by
                        tools/fetch_classic_models.sh, not in git): the bunny, the
                        dragon, the Happy Buddha and the armadillo, each shaded as
                        the object that was scanned:
                          bunny      terracotta (Greg Turk: a red clay figurine,
                                     bought near the campus)
                          Buddha     a 20 cm statuette of plastic and rosewood:
                                     polished rosewood
                          armadillo  an action figure: tan painted plastic
                          dragon     the figurine's material isn't recorded;
                                     carved jade, translucent (subsurface)

The scans are right-handed (as most model files are) and Ray's scenes are
left-handed, so each is mirrored in z (scale -1) to stand as it was scanned.

Run from the repository root: python3 tools/make_classic_scenes.py
"""

import json
import os
import struct

OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes")


def widest(path):
    """The model's widest extent along x, y or z, as fitSize measures it before turning."""
    full = os.path.join(OUT, path)
    points = []
    with open(full, "rb") as f:
        data = f.read()
    if data.startswith(b"ply"):
        end = data.index(b"end_header")
        header = data[:end].decode("ascii").split("\n")
        count = next(int(l.split()[2]) for l in header if l.startswith("element vertex"))
        props = []
        for line in header[header.index(next(l for l in header if l.startswith("element vertex"))) + 1:]:
            if not line.startswith("property"):
                break
            props.append(line.split()[1])
        body = data[data.index(b"\n", end) + 1:]
        if b"format ascii" in data[:end]:
            lines = body.split(b"\n", count)[:count]
            points = [tuple(float(v) for v in l.split()[:3]) for l in lines]
        else:
            sizes = {"float": 4, "uchar": 1, "int": 4, "double": 8, "short": 2}
            codes = {"float": "f", "uchar": "B", "int": "i", "double": "d", "short": "h"}
            order = ">" if b"big_endian" in data[:end] else "<"
            fmt = order + "".join(codes[p] for p in props)
            step = sum(sizes[p] for p in props)
            points = [struct.unpack_from(fmt, body, i * step)[:3] for i in range(count)]
    else:
        points = [tuple(float(v) for v in l.split()[1:4]) for l in data.decode().splitlines() if l.startswith("v ")]
    return max(max(p[a] for p in points) - min(p[a] for p in points) for a in range(3))


def mesh(path, size, x, z, turn=0.0, mirror=True, materials=None, **extra):
    # fitSize scales evenly; mirroring the right-handed file into the scene's
    # left hand needs a scale of its own, so a mirrored model takes a measured one.
    data = {"type": "mesh", "file": path, "fitSize": size, "rotation": [0.0, turn, 0.0], "align": "bottom", "translation": [x, 0.0, z],
            "smooth": True, "doubleSided": False, "color": [0.5, 0.5, 0.5], "materials": materials}
    if mirror:
        del data["fitSize"]
        k = size / widest(path)
        data["scale"] = [round(k, 6), round(k, 6), round(-k, 6)]
    data.update(extra)
    return data


def glossy(diffuse, specular=0.35, power=0.3, reflect=0.0):
    out = [{"type": "ambient", "influence": 1.0, "color": [c * 0.08 for c in diffuse]},
           {"type": "diffuse", "influence": 0.85, "color": diffuse},
           {"type": "specular", "influence": specular, "color": [1.0, 1.0, 1.0], "power": power,
            "indexOfRefraction": 1.5, "materialHighlight": False}]
    if reflect > 0.0:
        out.append({"type": "reflective", "influence": reflect, "color": [1.0, 1.0, 1.0]})
    return out


def studio(name, size, objects, camera_x, camera_z, look, angle):
    """A gray seamless studio: a floor curving into a backdrop, a softbox above
    and to the left, a fill from the right, one bounce of indirect light."""
    floor = {"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
             "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.62, 0.62, 0.64]}]}
    backdrop = {"type": "plane", "position": [0.0, 0.0, 4.0], "normal": [0.0, 0.0, -1.0], "color": [0.5, 0.5, 0.5],
                "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.55, 0.56, 0.6]}]}
    lights = [
        {"type": "rectangleLight", "position": [-2.5, 5.0, -2.0], "color": [1.0, 0.97, 0.92],
         "edge1": [2.0, 0.0, 0.0], "edge2": [0.0, 0.6, 2.0], "samples": 9},
        {"type": "sphereLight", "position": [5.0, 2.5, -3.5], "color": [0.32, 0.34, 0.4], "radius": 0.6, "samples": 4},
    ]
    settings = {"imageWidth": size[0], "imageHeight": size[1], "imageFile": name + ".out", "colorDepth": 8,
                "maximumDepth": 8, "depthThreshold": 0.01,
                "indirect": {"method": "objects", "bounces": 1, "samples": 4, "objects": 4, "distance": 8.0,
                             "strength": 1.0}}
    camera = {"position": [camera_x, 1.6, camera_z], "lookAt": look, "up": [0.0, 1.0, 0.0],
              "verticalAngle": angle, "horizontalAngle": round(angle * size[0] / size[1], 4),
              "aspectRatio": round(size[0] / size[1], 6),
              "sampler": {"type": "stratified", "grid": 3, "seed": 0}, "colorModel": "srgb"}
    return {"format": "Ray scene", "version": 3, "settings": settings, "background": [0.0, 0.0, 0.0],
            "camera": camera, "objects": [floor, backdrop] + objects, "lights": lights}


def write(name, data):
    with open(os.path.join(OUT, name), "w") as f:
        json.dump(data, f, indent=2)
        f.write("\n")


def main():
    spot = mesh("models/spot.ply", 1.5, -1.9, 0.6, turn=-150.0,
                materials=[{"type": "diffuse", "influence": 0.9, "color": [1.0, 1.0, 1.0],
                            "texture": {"type": "image", "file": "textures/spot_texture.png", "scale": [1.0, 1.0],
                                        "offset": [0.0, 0.0], "repeat": True, "srgb": True}},
                           {"type": "specular", "influence": 0.25, "color": [1.0, 1.0, 1.0], "power": 0.25,
                            "indexOfRefraction": 1.5, "materialHighlight": False}])
    suzanne = mesh("models/suzanne.obj", 1.3, 0.0, 1.0, turn=195.0, mirror=False,
                   materials=glossy([0.6, 0.6, 0.62], specular=0.3, power=0.25))
    teapot = {"type": "bezier", "file": "models/teapot.bpt", "scale": 0.24, "rotation": [-90.0, -30.0, 0.0],
              "center": [1.95, 0.0, 0.5], "color": [0.5, 0.5, 0.5],
              "materials": glossy([0.86, 0.86, 0.84], specular=0.6, power=0.15, reflect=0.06)}
    write("classic_test.ray", studio("classic_test", (320, 180), [spot, suzanne, teapot],
                                    0.0, -8.5, [0.0, 0.7, 0.6], 22.0))

    base = "../models/classic/"
    bunny = mesh(base + "bunny.ply", 1.3, -2.7, 0.5, turn=-20.0,
                 materials=[{"type": "ambient", "influence": 1.0, "color": [0.08, 0.05, 0.03]},
                            {"type": "diffuse", "influence": 0.9, "color": [1.0, 1.0, 1.0],
                             "texture": {"preset": "terracotta"}}])
    dragon = mesh(base + "dragon.ply", 1.9, -0.9, 0.9, turn=-30.0,
                  materials=[{"type": "subsurface", "influence": 0.92, "color": [0.32, 0.62, 0.4],
                              "radius": [0.05, 0.12, 0.06], "samples": 8},
                             {"type": "specular", "influence": 0.5, "color": [1.0, 1.0, 1.0], "power": 0.08,
                              "indexOfRefraction": 1.6, "materialHighlight": False},
                             {"type": "reflective", "influence": 0.05, "color": [1.0, 1.0, 1.0]}])
    buddha = mesh(base + "happy.ply", 1.9, 0.95, 0.8, turn=10.0,
                  materials=glossy([0.33, 0.12, 0.07], specular=0.45, power=0.12, reflect=0.04))
    armadillo = mesh(base + "armadillo.ply", 1.6, 2.75, 0.5, turn=200.0,
                     materials=glossy([0.62, 0.5, 0.33], specular=0.4, power=0.2))
    write("classic_scans.ray", studio("classic_scans", (640, 360), [bunny, dragon, buddha, armadillo],
                                     0.0, -10.0, [0.0, 0.85, 0.7], 22.0))

    # The bust of Nefertiti: the Neues Museum's scan in its own colors (the scan's
    # photographed texture), the limestone and stucco a dull paint, on a plinth.
    # The OBJ stands on z in millimetres; turned to stand on y and mirrored in x
    # into the scene's left hand.
    nefertiti = {"type": "mesh", "file": base + "nefertiti.obj", "scale": [-0.004, 0.004, 0.004],
                 "rotation": [-90.0, 180.0, 0.0], "align": "bottom", "translation": [0.0, 0.9, 0.6],
                 "smooth": True, "creaseAngle": 60.0, "doubleSided": False, "color": [0.5, 0.5, 0.5],
                 "materials": [{"type": "diffuse", "influence": 0.92, "color": [1.0, 1.0, 1.0],
                                "texture": {"type": "image", "file": base + "aem_aem21300_3dsl01_mo08-03_p_img.png",
                                            "scale": [1.0, 1.0], "offset": [0.0, 0.0], "repeat": True, "srgb": True}},
                               {"type": "specular", "influence": 0.12, "color": [1.0, 1.0, 1.0], "power": 0.35,
                                "indexOfRefraction": 1.5, "materialHighlight": False}]}
    plinth = {"type": "box", "center": [0.0, 0.45, 0.6], "size": [1.3, 0.9, 1.3], "color": [0.5, 0.5, 0.5],
              "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.12, 0.12, 0.13]}]}
    scene = studio("classic_nefertiti", (480, 640), [plinth, nefertiti], -0.9, -5.5, [0.0, 1.85, 0.6], 26.0)
    scene["camera"]["position"][1] = 2.2
    scene["objects"][0]["materials"][0]["color"] = [0.2, 0.2, 0.21]
    scene["objects"][1]["materials"][0]["color"] = [0.16, 0.17, 0.2]
    write("classic_nefertiti.ray", scene)

    # The bust turning a whole circle on its plinth: ten seconds at 24 frames
    # a second (frames 0 to 239; frame 240 would be frame 0 again), through a
    # Nikkor 105 mm at f/11 on a 36 mm-wide frame, focused on the front of
    # the bust, so the backdrop starts to soften. The OBJ is in millimetres
    # at 0.004 units each, so a unit is 250 mm.
    turntable = json.loads(json.dumps(scene))
    turntable["settings"]["imageFile"] = "classic_nefertiti_turntable.out"
    turntable["settings"]["animation"] = {"start": 0, "end": 239, "fps": 24}
    bust = turntable["objects"].pop()
    turntable["objects"].append({"type": "animated", "interpolation": "linear", "pivot": [0.0, 0.9, 0.6],
                                 "keys": [{"frame": 0, "turn": [0.0, 0.0, 0.0]},
                                          {"frame": 240, "turn": [0.0, 360.0, 0.0]}],
                                 "objects": [bust]})
    camera = turntable["camera"]
    camera["sampler"] = {"type": "stratified", "grid": 4, "seed": 0}
    camera["lens"] = {"prescription": "nikkor-105mm", "fNumber": 11.0, "focusDistance": 5.6,
                      "sensorWidth": 36.0, "millimetersPerUnit": 250.0, "seed": 0}
    write("classic_nefertiti_turntable.ray", turntable)


    # Autodesk's Revit sample house, from its glTF (meshes without materials): a
    # white architectural model, its site cut out of the hill, seen from above.
    house = {"type": "mesh", "file": base + "revit_house.gltf", "fitSize": 6.0, "rotation": [0.0, 180.0, 0.0],
             "align": "bottom", "translation": [0.0, 0.0, 0.8], "smooth": False, "doubleSided": True,
             "color": [0.5, 0.5, 0.5], "materials": glossy([0.85, 0.85, 0.83], specular=0.1, power=0.4)}
    scene = studio("classic_revit_house", (640, 360), [house], 0.0, -9.0, [-0.6, 0.5, -0.8], 23.0)
    scene["camera"]["position"] = [-5.0, 5.0, -5.8]
    write("classic_revit_house.ray", scene)
    print("wrote classic_test.ray, classic_scans.ray, classic_nefertiti.ray, classic_nefertiti_turntable.ray "
          "and classic_revit_house.ray")


if __name__ == "__main__":
    main()
