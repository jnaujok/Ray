#!/usr/bin/env python3
"""Write the lens cutaway scenes: each built-in lens prescription built as glass
(a `lensElements` object), cut away to show its elements, with its ray fans.

    make_lens_cutaways.py [repository root]

Writes scenes/cutaways/<prescription>.ray for every prescription in
core/src/Lens.cpp, and scenes/lens_cutaway_test.ray (the double Gauss, small,
for the test suite). Each scene is framed from the lens's length and its
paraxial back focal distance, worked out here from the same table Ray reads.
Only the Python standard library is needed.
"""
import json
import math
import os
import re
import sys

ROW = re.compile(r"\{\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(-?[\d.]+),\s*(TRUE|FALSE)\s*,")


def tables_in(text):
    """Every surface table, by its C name, as lists of (radius, thickness,
    index, aperture, cylinder): cylinder is "x", "y" or None."""
    tables = {}
    for match in re.finditer(r"const CLens::SSurface (s_ao\w+)\[\] =\s*\{(.*?)\n\s*\};", text, re.S):
        rows = []
        for line in match.group(2).splitlines():
            r = ROW.search(line)
            if r:
                cylinder = "x" if "CYLINDER_X" in line else "y" if "CYLINDER_Y" in line else None
                rows.append((float(r.group(1)), float(r.group(2)), float(r.group(3)), float(r.group(4)), cylinder))
        tables[match.group(1)] = rows
    return tables


def entries(text, array):
    """The names and tables of the entries of a C array of lenses."""
    start = text.find(array + "[] =")
    end = text.find("};", start)
    return re.findall(r'\{\s*"([a-z0-9.-]+)",\s*"[^"]*",\s*(s_ao\w+)', text[start:end])


def prescriptions(lens_cpp):
    """The prescriptions, by name, as lists of (radius, thickness, index, aperture, cylinder)."""
    text = open(lens_cpp, encoding="latin-1").read()
    tables = tables_in(text)
    return {name: tables[table] for name, table in entries(text, "s_aoPrescriptions")}


def attachments(lens_cpp):
    """The afocal attachments, by name, as prescriptions() gives them."""
    text = open(lens_cpp, encoding="latin-1").read()
    tables = tables_in(text)
    return {name: tables[table] for name, table in entries(text, "s_aoAttachments")}


def paraxial(surfaces, section="y"):
    """Effective focal length and back focal distance (mm), from a ray from
    infinity, in the y-z section (or x-z: cylinders bend only across their own)."""
    y, u, n = 1.0, 0.0, 1.0
    for index, (radius, thickness, after, _, cylinder) in enumerate(surfaces):
        flat = radius == 0.0 or (cylinder is not None and cylinder != section)
        power = 0.0 if flat else (after - n) / radius
        u = (n * u - y * power) / after
        n = after
        if index + 1 < len(surfaces):
            y += u * thickness
    return -1.0 / u, -y / u


# The historic lenses (2026-alpha-0.29.1) show their film too, as wide as the
# format each was made for (mm); every other cutaway is as it was.
FILM = {
    "petzval-portrait": 108.0,          # a quarter plate, 4 1/4 in
    "chevalier-landscape": 216.0,       # a whole plate, 8 1/2 in
    "cooke-xv-312mm": 254.0,            # 8 x 10 in
    "cooke-xv-front": 254.0,
    "cooke-xv-rear": 254.0,
    "goerz-artar-300mm": 254.0,
    "zeiss-protar-200mm": 178.0,        # 5 x 7 in
    # 2026-alpha-0.29.10: Polaroid's prints, the width each camera's film covers.
    "swinger-100mm": 83.0,
    "colorpack-114mm": 108.0,
    "big-shot-220mm": 108.0,
    "sx-70-116mm": 88.0,
}


def historic(lens_cpp):
    """The names of the prescriptions between the historic entries' markers."""
    text = open(lens_cpp, encoding="latin-1").read()
    start = text.find("// BEGIN HISTORIC ENTRIES")
    end = text.find("// END HISTORIC ENTRIES")
    return set(re.findall(r'\{\s*"([a-z0-9.-]+)"', text[start:end])) if start >= 0 else set()


def scene(name, surfaces, size, sampler, fields, film=None, attachment=None, section="y", extra=None):
    length = sum(s[1] for s in surfaces[:-1])
    widest = max(s[3] for s in surfaces)
    _, back = paraxial(surfaces, section)
    if film:
        widest = max(widest, film / (2.2 if extra else 3.0))
    lead = (extra or {}).get("lead", max(0.5 * length, 0.4 * widest))
    span = lead + length + back                  # mm, from the rays' start to the film
    scale = 12.0 / span                          # scene units per mm: every lens 12 units long
    middle = (-lead + length + back) / 2.0 * scale
    height = 2.6 * widest * scale
    width = max(12.0, height * size[0] / size[1]) * (1.25 if extra else 1.12)
    distance = width / 2.0 / math.tan(math.radians(20.0))
    return {
        "format": "Ray scene",
        "version": 3,
        "settings": {"imageWidth": size[0], "imageHeight": size[1], "imageFile": name + ".out",
                     "colorDepth": 8, "maximumDepth": 12, "depthThreshold": 0.01},
        "background": [0.035, 0.04, 0.055],
        "camera": {
            "position": [middle, 0.4, -distance], "lookAt": [middle, 0.0, 0.0], "up": [0.0, 1.0, 0.0],
            "verticalAngle": 40.0 * size[1] / size[0], "horizontalAngle": 40.0,
            "aspectRatio": round(size[0] / size[1], 6), "sampler": sampler, "colorModel": "srgb",
        },
        "objects": [
            {"type": "lensElements", "prescription": name, "scale": scale, "position": [0.0, 0.0, 0.0],
             "rotation": [180.0, -90.0, 0.0], "cutaway": True, "barrel": False, "fans": True, "rays": 7,
             "fields": fields, "tubeRadius": round(0.028 / scale, 6), "fanOpacity": 0.5,
             **({"film": True, "sensorWidth": film} if film else {}),
             **({"attachment": attachment, "attachmentGap": 10.0} if attachment else {}),
             **({"section": section} if section != "y" else {}),
             **(extra or {})},
            {"type": "plane", "position": [0.0, 0.0, widest * scale + 8.0], "normal": [0.0, 0.0, -1.0],
             "color": [0.5, 0.5, 0.5],
             # Lit by nothing (ambient only), so the lens casts no shadow on it.
             "materials": [{"type": "ambient", "influence": 1.0, "color": [1.0, 1.0, 1.0],
                            "texture": {"type": "checker", "colors": [[0.05, 0.055, 0.07], [0.1, 0.11, 0.14]],
                                        "size": 1.0, "solid": False}}]},
        ],
        "lights": [
            {"type": "point", "position": [middle - 6.0, 9.0, -14.0], "color": [0.85, 0.85, 0.9]},
            {"type": "point", "position": [middle + 9.0, -4.0, -10.0], "color": [0.4, 0.4, 0.48]},
        ],
    }


def main():
    root = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    tables = prescriptions(os.path.join(root, "core", "src", "Lens.cpp"))
    newer = historic(os.path.join(root, "core", "src", "Lens.cpp"))
    out = os.path.join(root, "scenes", "cutaways")
    os.makedirs(out, exist_ok=True)
    stratified = {"type": "stratified", "grid": 3, "seed": 0}
    for name, surfaces in tables.items():
        path = os.path.join(out, name + ".ray")
        with open(path, "w") as f:
            film = FILM.get(name, 36.0) if name in newer else None
            json.dump(scene(name, surfaces, (960, 540), stratified, [0.0, 0.7], film), f, indent=4)
            f.write("\n")
        print(path)
    # Lenses behind afocal attachments (2026-alpha-0.29.3), on 35 mm film's
    # 4-perf width: the anamorphic cut across x, where its cylinders curve.
    extras = attachments(os.path.join(root, "core", "src", "Lens.cpp"))
    for attachment, name, section in (("kowa-anamorphic-2x", "speed-panchro-50mm", "x"),
                                      ("kollmorgen-0.73x", "planar-50mm-f0.7", "y")):
        front = list(extras[attachment])
        front[-1] = front[-1][:1] + (10.0,) + front[-1][2:]
        path = os.path.join(out, name + "-" + attachment + ".ray")
        with open(path, "w") as f:
            json.dump(scene(name, front + tables[name], (960, 540), stratified, [0.0, 0.7], 22.0, attachment, section),
                      f, indent=4)
            f.write("\n")
        print(path)
    # A 4 x 5 view camera's Protar 200 mm (2026-alpha-0.29.4), focused at
    # 1.94 m, 0.6 m over a table it looks down on at 18 degrees, with fans from
    # the table 1.1, 1.85 and 4 m off: square to the film they focus before
    # and behind it; tilted 18.5 degrees forward (Scheimpflug) all three meet
    # it.
    # The cutaways are drawn with the lens's y down the picture, so the
    # setup goes in mirrored top to bottom (y and the tilt turned over) to
    # come out with the table below the lens.
    pitch = math.atan2(600.0, 1846.6)
    points = [[round(600.0 * math.cos(pitch) - d * math.sin(pitch), 3),
               round(-(600.0 * math.sin(pitch) + d * math.cos(pitch)), 3)] for d in (1100.0, 1846.6, 4000.0)]
    for suffix, tilt in (("view", 0.0), ("tilt", -18.5)):
        extra = {"focusDistance": 1941.6, "objectPoints": points, "lead": 120.0}
        if tilt:
            extra["tilt"] = tilt
        path = os.path.join(out, "zeiss-protar-200mm-" + suffix + ".ray")
        with open(path, "w") as f:
            json.dump(scene("zeiss-protar-200mm", tables["zeiss-protar-200mm"], (960, 540), stratified, [0.0],
                            120.0, extra=extra), f, indent=4)
            f.write("\n")
        print(path)
    # A filter behind the lens (2026-alpha-0.29.5): the Speed Panchro on 35 mm
    # film's 4-perf width with a 3 mm plate of N-BK7 2 mm behind its rear
    # element, which moves the focus back about a millimeter.
    path = os.path.join(out, "speed-panchro-50mm-rear-filter.ray")
    with open(path, "w") as f:
        json.dump(scene("speed-panchro-50mm", tables["speed-panchro-50mm"], (960, 540), stratified, [0.0, 0.7], 22.0,
                        extra={"rearFilter": {"thickness": 3.0, "gap": 2.0, "glass": "n-bk7"}}), f, indent=4)
        f.write("\n")
    print(path)
    path = os.path.join(root, "scenes", "lens_cutaway_test.ray")
    with open(path, "w") as f:
        json.dump(scene("double-gauss-50mm", tables["double-gauss-50mm"], (320, 180),
                        {"type": "stratified", "grid": 2, "seed": 0}, [0.0, 0.7]), f, indent=4)
        f.write("\n")
    print(path)


if __name__ == "__main__":
    main()
