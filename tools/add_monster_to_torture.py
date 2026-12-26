#!/usr/bin/env python3
"""Puts a small Mosswick (tools/make_monster.py) on the arch of
scenes/torture_test.ray, in place of the one there, if any: hair, fur grown by
painted pictures, wind through it, less detail for its size, and a strand of
curves for its smile (1.8.6).

    python3 tools/add_monster_to_torture.py
"""

import json
import os
import re

import make_monster

PATH = os.path.join(make_monster.SCENES, "torture_test.ray")
SIZE, AT = 0.46, (-3.45, 5.5, 9.8)
MARK = '        {"name": "mosswick", '


def main():
    parts = make_monster.placed(make_monster.mosswick(fine=0.6), SIZE, AT)
    lines = []
    for part in parts:
        if part["type"] == "fur":
            # It is some 100 pixels tall in the full-size picture.
            part["detail"] = 0.3
            hair = part["materials"][0]
            if isinstance(hair["color"], dict):
                hair["color"]["texture"]["file"] = "textures/mosswick_coat_pale.png"
            else:
                hair["color"] = list(make_monster.paler(hair["color"]))
            # The coat in the cheap model, which shows its color in dim light;
            # the rust feet and tuft in the physical one, so both are tested.
            if hair["color"] != list(make_monster.paler(make_monster.RUST)):
                part["materials"] = [{"type": "hair", "model": "kajiya-kay", "color": hair["color"], "highlight": [0.12, 0.12, 0.1], "shininess": 30}]
        lines.append(MARK + json.dumps(part)[1:])
    with open(PATH, newline="") as source:
        text = source.read()
    # Whatever this script added before goes, then the parts go in after the
    # last object, one a line.
    text = re.sub(r",\n" + re.escape(MARK) + "[^\n]*?(?=,?\n)", "", text)
    text, times = re.subn(r"(\n    \],\n    \"lights\")", lambda m: ",\n" + ",\n".join(lines) + m[1], text)
    if times != 1:
        raise SystemExit("can't find the end of the scene's objects")
    json.loads(text)
    with open(PATH, "w", newline="\n") as out:
        out.write(text)
    print("put", len(parts), "parts in", os.path.normpath(PATH))


if __name__ == "__main__":
    main()
