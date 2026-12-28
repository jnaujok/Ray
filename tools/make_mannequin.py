#!/usr/bin/env python3
"""Write scenes/models/mannequin.glb, a small jointed figure for a mesh's
"pose" (2.0.0), scenes/pose_test.ray, which shows it in four poses,
scenes/play_test.ray (2.1.0), in which it moves, scenes/stride_test.ray
(2.1.1), in which it blurs, scenes/arrive_test.ray (2.1.2), in which it walks
up and waves, and scenes/furred_test.ray (2.2.0), in which it wears fur.

    make_mannequin.py

The figure is one skin over 17 joints, about 1.8 m tall, with its arms held a
little out from its sides at rest. It is laid out as many exporters leave a
character: the skin is in centimetres and hangs from a skeleton scaled by
0.01, so only its joints put it at its right size. Every vertex is held by up
to four joints. Two animations:

  - Walk: 1 s, one stride in place that starts again where it ends, with
    linear keys
  - Wave: 2 s, the right arm raised and waved, with cubic spline keys

Its two materials are "wood" (the skin) and "eyes".

The skin is the surface of a smooth union of rounded cones along the bones,
found on a grid (surface nets) and drawn onto the exact surface. Needs numpy;
the file comes out the same every time, so it can be checked in and made again.
"""
import json
import math
import os
import struct

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
SCENES = os.path.join(HERE, "..", "scenes")
STEP = 0.027        # the grid the skin is found on, in metres

# Each joint: its parent, and where it is at rest (metres, y up, facing +z).
JOINTS = [
    ("hips", None, (0.0, 0.98, 0.0)),
    ("spine", "hips", (0.0, 1.12, 0.0)),
    ("chest", "spine", (0.0, 1.28, 0.0)),
    ("neck", "chest", (0.0, 1.50, 0.0)),
    ("head", "neck", (0.0, 1.58, 0.01)),
]
for side, sign in (("left", 1.0), ("right", -1.0)):
    JOINTS += [
        (side + "Arm", "chest", (sign * 0.175, 1.43, 0.0)),
        (side + "Forearm", side + "Arm", (sign * 0.365, 1.24, 0.0)),
        (side + "Hand", side + "Forearm", (sign * 0.535, 1.07, 0.0)),
        (side + "Thigh", "hips", (sign * 0.095, 0.93, 0.0)),
        (side + "Shin", side + "Thigh", (sign * 0.105, 0.50, 0.005)),
        (side + "Foot", side + "Shin", (sign * 0.11, 0.085, -0.015)),
    ]
NAMES = [joint[0] for joint in JOINTS]
PLACE = {joint[0]: np.array(joint[2]) for joint in JOINTS}


def bones():
    """The rounded cones: (joint that carries it, from, to, radius there, radius there)."""
    out = [
        ("hips", (-0.052, 0.975, 0.0), (0.052, 0.975, 0.0), 0.098, 0.098),
        ("spine", (-0.035, 1.14, 0.0), (0.035, 1.14, 0.0), 0.100, 0.100),
        ("chest", (-0.075, 1.325, 0.0), (0.075, 1.325, 0.0), 0.115, 0.115),
        ("neck", (0.0, 1.45, 0.0), (0.0, 1.57, 0.01), 0.050, 0.046),
        ("head", (0.0, 1.655, 0.022), (0.0, 1.735, 0.012), 0.078, 0.098),
    ]
    for side, sign in (("left", 1.0), ("right", -1.0)):
        at = {name: PLACE[side + name] for name in ("Arm", "Forearm", "Hand", "Thigh", "Shin", "Foot")}
        fingers = at["Hand"] + np.array([sign * 0.062, -0.066, 0.004])
        toe = at["Foot"] + np.array([sign * 0.018, -0.045, 0.135])
        out += [
            (side + "Arm", at["Arm"], at["Forearm"], 0.050, 0.040),
            (side + "Forearm", at["Forearm"], at["Hand"], 0.042, 0.030),
            (side + "Hand", at["Hand"], fingers, 0.034, 0.028),
            (side + "Thigh", at["Thigh"], at["Shin"], 0.084, 0.055),
            (side + "Shin", at["Shin"], at["Foot"], 0.056, 0.038),
            (side + "Foot", at["Foot"] + np.array([0.0, -0.036, -0.02]), toe, 0.047, 0.040),
        ]
    return [(name, np.array(a, float), np.array(b, float), ra, rb) for name, a, b, ra, rb in out]


BONES = bones()


def distances(points):
    """How far each point is from each cone's surface (negative inside)."""
    out = []
    for _, a, b, ra, rb in BONES:
        along = b - a
        t = np.clip(((points - a) @ along) / (along @ along), 0.0, 1.0)
        out.append(np.linalg.norm(points - (a + t[:, None] * along), axis=1) - (ra + (rb - ra) * t))
    return np.stack(out, axis=1)


# Which cones run into which smoothly: a bone and the ones it hangs from. Others
# (an arm by the ribs, one thigh by the other) only meet.
def field(points):
    d = distances(points)
    parents = {name: parent for name, parent, _ in JOINTS}
    names = [bone[0] for bone in BONES]
    best = d.min(axis=1)
    for i, name in enumerate(names):
        parent = parents[name]
        if parent is None:
            continue
        j = names.index(parent)
        k = 0.075 if name in ("spine", "chest", "neck") or name.endswith("Thigh") or name.endswith("Arm") else 0.03
        h = np.maximum(k - np.abs(d[:, i] - d[:, j]), 0.0) / k
        best = np.minimum(best, np.minimum(d[:, i], d[:, j]) - h * h * k / 4.0)
    return best


def gradient(points, e=1e-4, field=field):
    out = np.empty_like(points)
    for axis in range(3):
        step = np.zeros(3)
        step[axis] = e
        out[:, axis] = field(points + step) - field(points - step)
    return out / (2.0 * e)


def skin(field=field, low=(-0.70, -0.045, -0.20), high=(0.70, 1.88, 0.26), step=STEP):
    """The surface of a field: points, unit normals and triangles (counterclockwise seen from outside)."""
    low = np.array(low)
    count = np.ceil((np.array(high) - low) / step).astype(int) + 1
    grid = np.stack(np.meshgrid(*[low[k] + step * np.arange(count[k]) for k in range(3)], indexing="ij"), axis=-1)
    value = field(grid.reshape(-1, 3)).reshape(count)
    inside = value < 0.0

    # A cell with corners both sides has one vertex, at the middle of where its edges cross.
    total = np.zeros(tuple(count - 1) + (3,))
    number = np.zeros(tuple(count - 1))
    corner = [slice(None, -1), slice(1, None)]
    for axis in range(3):
        others = [k for k in range(3) if k != axis]
        for a in range(2):
            for b in range(2):
                near, far = [None] * 3, [None] * 3
                near[axis], far[axis] = corner[0], corner[1]
                near[others[0]] = far[others[0]] = corner[a]
                near[others[1]] = far[others[1]] = corner[b]
                near, far = tuple(near), tuple(far)
                cross = inside[near] != inside[far]
                t = np.where(cross, value[near] / np.where(cross, value[near] - value[far], 1.0), 0.0)
                spot = grid[near] + t[..., None] * (grid[far] - grid[near])
                total += spot * cross[..., None]
                number += cross
    cells = number > 0
    index = np.full(cells.shape, -1)
    index[cells] = np.arange(cells.sum())
    points = total[cells] / number[cells][:, None]
    for _ in range(4):
        slope = gradient(points, field=field)
        points -= slope * (field(points) / np.maximum((slope * slope).sum(axis=1), 1e-6))[:, None]
    normals = gradient(points, field=field)
    normals /= np.linalg.norm(normals, axis=1)[:, None]

    # An edge that crosses the surface is a four-sided face between its four cells.
    faces = []
    for axis in range(3):
        u, v = (axis + 1) % 3, (axis + 2) % 3
        near, far = [slice(1, -1)] * 3, [slice(1, -1)] * 3
        near[axis], far[axis] = slice(0, -1), slice(1, None)
        cross = np.argwhere(inside[tuple(near)] != inside[tuple(far)])
        for at in cross:
            at = at + 1
            at[axis] -= 1
            four = []
            for du, dv in ((-1, -1), (0, -1), (0, 0), (-1, 0)):
                cell = at.copy()
                cell[u] += du
                cell[v] += dv
                four.append(index[tuple(cell)])
            if not inside[tuple(at)]:
                four.reverse()
            # Split across the shorter diagonal.
            if np.linalg.norm(points[four[0]] - points[four[2]]) <= np.linalg.norm(points[four[1]] - points[four[3]]):
                faces += [(four[0], four[1], four[2]), (four[0], four[2], four[3])]
            else:
                faces += [(four[1], four[2], four[3]), (four[1], four[3], four[0])]
    return points, normals, np.array(faces)


def weights(points):
    """The four joints that hold each point most, and how much, in 255ths that add up to 255."""
    parents = {name: parent for name, parent, _ in JOINTS}
    d = np.maximum(distances(points), -0.02) + 0.03
    names = [bone[0] for bone in BONES]
    nearest = d.argmin(axis=1)
    hold = np.zeros((len(points), len(NAMES)))
    for i, name in enumerate(names):
        # Only a joint next to the nearest along the skeleton takes a share.
        near = np.array([names[k] == name or parents[names[k]] == name or parents[name] == names[k] for k in range(len(names))])
        hold[:, NAMES.index(name)] = np.where(near[nearest], d[:, i] ** -4.0, 0.0)
    order = np.argsort(-hold, axis=1, kind="stable")[:, :4]
    share = np.take_along_axis(hold, order, axis=1)
    share /= share.sum(axis=1)[:, None]
    whole = np.floor(share * 255.0 + 0.5).astype(int)
    whole[:, 0] += 255 - whole.sum(axis=1)
    return order, whole


def eyes():
    points, normals, faces = [], [], []
    for sign in (1.0, -1.0):
        middle, radius, first = np.array([sign * 0.036, 1.70, 0.092]), 0.0135, len(points)
        for i in range(7):
            for j in range(12):
                a, b = math.pi * i / 6, 2.0 * math.pi * j / 12
                n = np.array([math.sin(a) * math.cos(b), math.cos(a), -math.sin(a) * math.sin(b)])
                normals.append(n)
                points.append(middle + radius * n)
        for i in range(6):
            for j in range(12):
                a, b = first + i * 12 + j, first + i * 12 + (j + 1) % 12
                if i > 0:
                    faces.append((a, a + 12, b))
                if i < 5:
                    faces.append((b, a + 12, b + 12))
    return np.array(points), np.array(normals), np.array(faces)


def turn(axis, degrees):
    axis = np.array(axis, float)
    axis /= np.linalg.norm(axis)
    half = math.radians(degrees) / 2.0
    return np.append(axis * math.sin(half), math.cos(half))


def then(q, p):
    """The turn p, then q."""
    qv, pv = q[:3], p[:3]
    return np.append(q[3] * pv + p[3] * qv + np.cross(qv, pv), q[3] * p[3] - qv @ pv)


def bump(p, middle, width):
    away = (p - middle + 0.5) % 1.0 - 0.5
    return math.exp(-(away / width) ** 2)


X, Y, Z = (1.0, 0.0, 0.0), (0.0, 1.0, 0.0), (0.0, 0.0, 1.0)
ELBOW = {"left": (-1.0, -1.0, 0.0), "right": (-1.0, 1.0, 0.0)}      # bends the forearm forward


def walk(time):
    pose = {}
    for side, sign, phase in (("left", 1.0, 0.0), ("right", -1.0, 0.5)):
        p = (time + phase) % 1.0
        thigh = 6.0 + 24.0 * math.cos(2.0 * math.pi * p)
        knee = 6.0 + 54.0 * bump(p, 0.72, 0.13) + 9.0 * bump(p, 0.12, 0.08)
        foot = 0.75 * (thigh - knee) * (1.0 - bump(p, 0.72, 0.16)) + 22.0 * bump(p, 0.60, 0.09)
        pose[side + "Thigh"] = turn(X, -thigh)
        pose[side + "Shin"] = turn(X, knee)
        pose[side + "Foot"] = turn(X, foot)
        pose[side + "Arm"] = then(turn(X, 22.0 * math.cos(2.0 * math.pi * p) - 2.0), turn(Z, -sign * 36.0))
        pose[side + "Forearm"] = turn(ELBOW[side], 24.0 - 12.0 * math.cos(2.0 * math.pi * p))
    swing = math.cos(2.0 * math.pi * time)
    pose["spine"] = then(turn(X, 3.0), turn(Y, 6.0 * swing))
    pose["chest"] = turn(Y, 5.0 * swing)
    pose["head"] = turn(Y, -8.0 * swing)
    move = np.array([0.012 * math.sin(2.0 * math.pi * time), -0.042 - 0.016 * math.cos(4.0 * math.pi * time), 0.0])
    return pose, move


def wave(time):
    up = min(1.0, max(0.0, min(time, 2.0 - time) / 0.5))
    up = up * up * (3.0 - 2.0 * up)
    side = math.sin(2.0 * math.pi * (time - 0.5) / 0.5) if 0.5 <= time <= 1.5 else 0.0
    pose = {
        "rightArm": then(turn(Y, 14.0 * up), turn(Z, 36.0 * (1.0 - up) - 62.0 * up)),
        "rightForearm": turn(Z, -72.0 * up + 24.0 * side),
        "rightHand": turn(Z, 14.0 * side),
        "leftArm": turn(Z, -36.0),
        "leftForearm": turn(ELBOW["left"], 14.0),
        "chest": turn(Z, 4.0 * up),
        "head": then(turn(Y, -10.0 * up), turn(Z, 9.0 * up)),
    }
    return pose, np.zeros(3)


class Binary:
    def __init__(self):
        self.data, self.views, self.accessors = b"", [], []

    def add(self, values, kind, shape, target=None, normalized=False, limits=False):
        values = np.asarray(values, dtype={5121: "u1", 5123: "<u2", 5126: "<f4"}[kind])
        while len(self.data) % 4:
            self.data += b"\0"
        view = {"buffer": 0, "byteOffset": len(self.data), "byteLength": values.nbytes}
        if target:
            view["target"] = target
        self.data += values.tobytes()
        self.views.append(view)
        accessor = {"bufferView": len(self.views) - 1, "componentType": kind, "count": len(values), "type": shape}
        if normalized:
            accessor["normalized"] = True
        if limits:
            rows = values.reshape(len(values), -1)
            accessor["min"], accessor["max"] = [[float(v) for v in rows.min(axis=0)], [float(v) for v in rows.max(axis=0)]]
        self.accessors.append(accessor)
        return len(self.accessors) - 1


def animation(binary, name, length, keys, pose_at, cubic):
    times = [length * k / keys for k in range(keys + 1)]
    poses = [pose_at(t) for t in times]
    clip = {"name": name, "samplers": [], "channels": []}
    clock = binary.add(times, 5126, "SCALAR", limits=True)

    def channel(node, path, values):
        values = np.array(values)
        if path == "rotation":
            # Each turn on the same side of the sphere as the last.
            for k in range(1, len(values)):
                if values[k] @ values[k - 1] < 0.0:
                    values[k] = -values[k]
        if cubic:
            slope = np.gradient(values, length / keys, axis=0)
            values = np.stack([slope, values, slope], axis=1).reshape(-1, values.shape[1])
        clip["samplers"].append({"input": clock, "output": binary.add(values, 5126, "VEC4" if path == "rotation" else "VEC3"),
                                 "interpolation": "CUBICSPLINE" if cubic else "LINEAR"})
        clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": node, "path": path}})

    for joint in poses[0][0]:
        channel(1 + NAMES.index(joint), "rotation", [pose[joint] for pose, _ in poses])
    channel(1, "translation", [100.0 * (PLACE["hips"] + move) for _, move in poses])
    return clip


def model():
    binary = Binary()
    primitives = []
    for material, (points, normals, faces) in enumerate((skin(), eyes())):
        if material == 0:
            joints, share = weights(points)
        else:
            joints = np.zeros((len(points), 4), int)
            joints[:, 0] = NAMES.index("head")
            share = np.zeros((len(points), 4), int)
            share[:, 0] = 255
        joints = np.where(share > 0, joints, 0)
        print("%s: %d points, %d triangles" % (("wood", "eyes")[material], len(points), len(faces)))
        primitives.append({
            "attributes": {
                "POSITION": binary.add(np.round(points * 100.0, 4), 5126, "VEC3", 34962, limits=True),
                "NORMAL": binary.add(np.round(normals, 5), 5126, "VEC3", 34962),
                "JOINTS_0": binary.add(joints, 5121, "VEC4", 34962),
                "WEIGHTS_0": binary.add(share, 5121, "VEC4", 34962, normalized=True),
            },
            "indices": binary.add(faces.reshape(-1), 5123, "SCALAR", 34963),
            "material": material,
        })

    # Node 0 is the skeleton's holder, scaled from centimetres; then the joints; then the skin.
    nodes = [{"name": "skeleton", "scale": [0.01, 0.01, 0.01], "children": [1]}]
    for name, parent, _ in JOINTS:
        at = PLACE[name] - (PLACE[parent] if parent else np.zeros(3))
        node = {"name": name, "translation": [round(float(v) * 100.0, 4) for v in at]}
        children = [1 + k for k, joint in enumerate(JOINTS) if joint[1] == name]
        if children:
            node["children"] = children
        nodes.append(node)
    nodes.append({"name": "mannequin", "mesh": 0, "skin": 0})
    bind = []
    for name in NAMES:
        x, y, z = -100.0 * PLACE[name]
        bind.append([1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, x, y, z, 1])
    clips = [animation(binary, "Walk", 1.0, 16, walk, False), animation(binary, "Wave", 2.0, 16, wave, True)]
    document = {
        "asset": {"version": "2.0", "generator": "Ray tools/make_mannequin.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, len(nodes) - 1]}],
        "nodes": nodes,
        "meshes": [{"name": "mannequin", "primitives": primitives}],
        "skins": [{"joints": list(range(1, 1 + len(NAMES))), "skeleton": 1, "inverseBindMatrices": binary.add(bind, 5126, "MAT4")}],
        "materials": [
            {"name": "wood", "pbrMetallicRoughness": {"baseColorFactor": [0.55, 0.33, 0.16, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.4}},
            {"name": "eyes", "pbrMetallicRoughness": {"baseColorFactor": [0.01, 0.01, 0.012, 1.0], "metallicFactor": 0.0, "roughnessFactor": 0.1}},
        ],
        "animations": clips,
        "accessors": binary.accessors,
        "bufferViews": binary.views,
        "buffers": [{"byteLength": len(binary.data)}],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    data = binary.data + b"\0" * (-len(binary.data) % 4)
    return (struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(data)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
            struct.pack("<II", len(data), 0x004E4942) + data)


def scene():
    wood = [{"type": "pbr", "influence": 1.0, "metallic": 0.0, "roughness": 0.45,
             "texture": {"type": "wood", "scale": 0.09, "axis": [0.12, 1.0, 0.08], "turbulence": 0.2, "octaves": 2,
                         "colors": [[0.62, 0.38, 0.19], [0.50, 0.27, 0.12], [0.30, 0.14, 0.06]]}}]

    def figure(name, x, z, turned, pose):
        return {"type": "mesh", "name": name, "file": "models/mannequin.glb", "pose": pose, "rotation": [0, turned, 0], "align": "bottom",
                "translation": [x, 0, z], "smooth": True, "modelMaterials": True, "materialMap": {"wood": {"materials": wood}}}

    return {
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 320, "imageHeight": 200, "colorDepth": 8, "maximumDepth": 6, "depthThreshold": 0.01,
                     "imageFile": "pose_test.out", "integrator": {"method": "path", "bounces": 2}},
        "camera": {"position": [-0.15, 1.35, -5.9], "lookAt": [-0.15, 0.92, 0.0], "up": [0, 1, 0], "verticalAngle": 28, "aspectRatio": 1.6,
                   "sampler": {"type": "stratified", "grid": 3, "seed": 0}, "colorModel": {"type": "reinhard", "exposure": 1.7}},
        "background": [0.0, 0.0, 0.0],
        "objects": [
            {"type": "plane", "position": [0, 0, 0], "normal": [0, 1, 0],
             "materials": [{"type": "diffuse", "influence": 1.0, "color": [0.42, 0.45, 0.47]}]},
            figure("at rest", -1.72, 0.1, 0, {}),
            figure("walking, one foot down", -0.55, 0.0, -65, {"animation": "Walk", "time": 0.0}),
            figure("walking, half a step on", 0.5, 0.0, -65, {"animation": 0, "time": 0.28}),
            figure("waving", 1.45, 0.0, 15, {"animation": "Wave", "time": 0.85}),
        ],
        "lights": [{"type": "sphereLight", "position": [-3.0, 4.6, -3.6], "color": [1.0, 0.96, 0.9], "radius": 0.6, "samples": 4}],
        "environment": {"type": "sky", "zenith": [0.30, 0.34, 0.42], "horizon": [0.20, 0.20, 0.21], "ground": [0.05, 0.05, 0.05],
                        "exponent": 1.0, "samples": 4},
    }


def playing():
    """A second of the animations playing: a walk that loops, an instance of it, the same walk
    backwards and slower from frame 6, a wave that plays once, and the puppet's head talking."""
    scene_ = scene()
    floor, rest, walker, _, waver = scene_["objects"]

    def play(figure, name, x, turned, pose):
        return dict(figure, name=name, pose=pose, rotation=[0, turned, 0], translation=[x, 0, 0.0])

    puppet = dict(play(rest, "talking", 1.75, 20, {"animation": "Talk", "play": "loop", "start": -8}), file="models/puppet.glb", fitSize=1.0)
    scene_["settings"].update(imageWidth=192, imageHeight=120, imageFile="play_test.out",
                              animation={"start": 0, "end": 23, "fps": 24})
    scene_["camera"]["sampler"]["grid"] = 2
    scene_["objects"] = [
        floor,
        play(walker, "walking", -1.7, -65, {"animation": "Walk", "play": "loop"}),
        {"type": "instance", "of": "walking", "scale": 0.6, "position": [0.35, 0, -1.0]},
        play(walker, "walking backwards", -0.35, -65, {"animation": "Walk", "time": 0.5, "play": "loop", "speed": -0.5, "start": 6}),
        play(waver, "waving", 0.75, 15, {"animation": "Wave", "play": "once", "speed": 2, "start": 2}),
        puppet,
    ]
    return scene_


def striding():
    """The shutter open six tenths of each frame: a fast walk, an instance of it carried along by an
    animated object (of 8 steps, half the walk's), a fast wave and one held still, which stays sharp."""
    scene_ = playing()
    floor, walker, copy, _, waver, _ = scene_["objects"]

    def play(figure, x, name=None, **pose):
        return dict(figure, name=name or figure["name"], pose=dict(figure["pose"], **pose), translation=[x, 0, 0.0])

    scene_["settings"].update(imageFile="stride_test.out", animation={"start": 0, "end": 11, "fps": 12, "shutter": 0.6})
    scene_["camera"]["sampler"]["grid"] = 4
    scene_["objects"] = [
        floor,
        play(walker, -1.7, speed=1.5),
        {"type": "animated", "steps": 8, "objects": [dict(copy, scale=0.8, position=[-0.65, 0, -0.9])], "interpolation": "linear",
         "keys": [{"frame": 0, "move": [0, 0, 0]}, {"frame": 12, "move": [2.0, 0, -0.4]}]},
        play(waver, 0.75, start=0, speed=1.5),
        play(waver, 1.75, name="still", start=100),
    ]
    return scene_


STRIDE = 1.35       # how far a walk of the figure as it is (1.8 m) goes in its one second


def arriving():
    """Two and a half seconds: the figure walks in, carried by an animated object, and goes on to a wave
    as it stops and turns to the camera. A smaller one crosses behind it, and one in a moving object
    (which moves it only within each frame) goes from a fast walk on the spot to a slow wave."""
    scene_ = playing()
    floor, walker, _, _, _, _ = scene_["objects"]

    def play(name, x, z, turned, pose):
        return dict(walker, name=name, pose=pose, rotation=[0, turned, 0], translation=[x, 0, z])

    walk_ = {"animation": "Walk", "play": "loop"}
    scene_["settings"].update(imageFile="arrive_test.out", animation={"start": 0, "end": 59, "fps": 24, "shutter": 0.5})
    scene_["camera"].update(position=[0.0, 1.35, -6.4], lookAt=[0.0, 0.92, 0.0])
    scene_["camera"]["sampler"]["grid"] = 3
    scene_["objects"] = [
        floor,
        {"type": "animated", "name": "arriving",
         "objects": [play("walks, then waves", -2.5, 0.0, -90, dict(walk_, next=[{"animation": "Wave", "frame": 31, "blend": 10, "play": "once"}]))],
         "keys": [{"frame": 0, "move": [0, 0, 0], "turn": [0, 0, 0]}, {"frame": 28, "move": [round(28 / 24 * STRIDE, 3), 0, 0], "turn": [0, 0, 0]},
                  {"frame": 38, "move": [round(33 / 24 * STRIDE, 3), 0, 0], "turn": [0, 80, 0], "ease": True}]},
        {"type": "animated", "name": "crossing", "interpolation": "linear",
         "objects": [dict(play("crosses", 2.9, 1.5, 90, walk_), fitSize=1.2)],
         "keys": [{"frame": 0, "move": [0, 0, 0]}, {"frame": 60, "move": [round(-2.5 * STRIDE * 1.2 / 1.8, 3), 0, 0]}]},
        {"type": "moving", "name": "swaying", "move": [0.02, 0, 0], "steps": 8,
         "objects": [play("sways", 1.55, -0.2, 20, {"animation": "Walk", "play": "loop", "speed": 1.5, "start": 6,
                                                   "next": [{"animation": "Wave", "frame": 24, "time": 0.5, "speed": 0.5}]})]},
    ]
    return scene_


def furred():
    """A second of fur on figures that move, the shutter open for half of each frame: one walks on the
    spot in short fur that only goes with its skin; one walks in from the left, carried by an animated
    object, in long limp fur that swings with its stride; and one waves, its fur hanging from its arm."""
    scene_ = playing()
    floor, walker, _, _, _, _ = scene_["objects"]

    def play(name, x, z, turned, pose, melanin, redness, **fur):
        body = dict(walker, name=name, pose=dict(pose, play="loop", steps=4), rotation=[0, turned, 0], translation=[x, 0, z])
        skin = {field: body[field] for field in ("type", "file", "pose", "rotation", "align", "translation", "smooth")}
        groom = {"type": "fur", "name": name + "'s fur", "mesh": skin, "count": 24000, "length": 0.09, "width": [0.003, 0.0006], "points": 7,
                 "comb": [0, -1, 0], "lay": 0.6, "clump": 0.4, "clumps": 900,
                 "materials": [{"type": "hair", "influence": 1.0, "melanin": melanin, "pheomelanin": redness}]}
        return [body, dict(groom, **fur)]

    limp = {"stiffness": 14, "movers": 500, "settle": 0.5}
    scene_["settings"].update(imageFile="furred_test.out", animation={"start": 0, "end": 23, "fps": 24, "shutter": 0.5})
    scene_["settings"]["integrator"].update(bounces=6)
    scene_["camera"].update(position=[0.0, 1.35, -5.6], lookAt=[0.0, 0.92, 0.0])
    scene_["camera"]["sampler"]["grid"] = 3
    scene_["objects"] = [
        floor,
        *play("short", 0.45, 0.35, -65, {"animation": "Walk"}, 0.35, 0.6),
        {"type": "animated", "name": "walking in", "interpolation": "linear", "steps": 4,
         "objects": play("long", -1.9, 0.0, -90, {"animation": "Walk"}, 0.55, 0.3, length=0.17, motion=limp),
         "keys": [{"frame": 0, "move": [0, 0, 0]}, {"frame": 24, "move": [STRIDE, 0, 0]}]},
        *play("waving", 1.45, 0.0, 15, {"animation": "Wave", "time": 0.4}, 0.15, 0.4, length=0.14, motion=limp),
    ]
    return scene_


if __name__ == "__main__":
    data = model()
    with open(os.path.join(SCENES, "models", "mannequin.glb"), "wb") as out:
        out.write(data)
    print("mannequin.glb: %d bytes" % len(data))
    with open(os.path.join(SCENES, "pose_test.ray"), "w") as out:
        json.dump(scene(), out, indent=2)
        out.write("\n")
    with open(os.path.join(SCENES, "play_test.ray"), "w") as out:
        json.dump(playing(), out, indent=2)
        out.write("\n")
    with open(os.path.join(SCENES, "stride_test.ray"), "w") as out:
        json.dump(striding(), out, indent=2)
        out.write("\n")
    with open(os.path.join(SCENES, "arrive_test.ray"), "w") as out:
        json.dump(arriving(), out, indent=2)
        out.write("\n")
    with open(os.path.join(SCENES, "furred_test.ray"), "w") as out:
        json.dump(furred(), out, indent=2)
        out.write("\n")
