#!/usr/bin/env python3
"""Gives Mosswick (tools/make_monster.py) a skeleton and a walk (2.3.0): writes
scenes/models/mosswick.glb, and scenes/monster_walk_test.ray, in which he
walks past in his fur.

    python3 tools/make_monster_walk.py

The model's parts are the ones his fur grows on, each a glTF material of its
own ("coat", "left arm", ...), and the hard ones (claws, eyes, nose, smile and
teeth). At rest they are where monster_test.ray has them, so the same groom
fits. 17 joints carry them, each point held by one or two: a body in three
parts that sways, arms that reach down to the ground, feet that step, eyes that
nod on their stalks, and a tail that swings.

"Walk" is 1.2 s, two steps of a waddle that starts again where it ends, and
goes STRIDE forward: his knuckles come down with the foot on the other side.
Needs numpy.
"""

import json
import math
import os
import struct

import numpy as np

import make_monster
from make_mannequin import Binary, then, turn, X, Y, Z

SCENES = make_monster.SCENES
CYCLE, STRIDE = 1.2, 1.5        # a walk's seconds, and how far it goes at his full size (3.3 high)
KEYS = 24

# name, what it hangs from, where it is (in the scene's directions: he faces -z)
JOINTS = [
    ("ground", None, (0.0, 0.0, 0.0)),
    ("hips", "ground", (0.0, 0.7, 0.03)),
    ("chest", "hips", (0.0, 1.55, 0.0)),
    ("crown", "chest", (0.0, 2.25, -0.05)),
    ("left upper arm", "chest", (-0.8, 2.02, -0.04)),
    ("left forearm", "left upper arm", (-1.45, 1.0, -0.3)),
    ("left hand", "left forearm", (-1.45, 0.45, -0.55)),
    ("right upper arm", "chest", (0.8, 2.02, -0.04)),
    ("right forearm", "right upper arm", (1.45, 1.0, -0.3)),
    ("right hand", "right forearm", (1.45, 0.45, -0.55)),
    ("left foot", "ground", (-0.58, 0.26, -0.1)),
    ("right foot", "ground", (0.58, 0.26, -0.1)),
    ("left stalk", "crown", (-0.3, 2.55, -0.16)),
    ("right stalk", "crown", (0.3, 2.55, -0.16)),
    ("tail", "hips", (0.7, 0.45, 0.95)),
    ("tail middle", "tail", (1.5, 0.35, 1.2)),
    ("tail end", "tail middle", (2.3, 1.2, 0.45)),
]
NAMES = [joint[0] for joint in JOINTS]
PLACE = {joint[0]: np.array(joint[2]) for joint in JOINTS}


def along(*stations):
    """Weights for a part by how far down its path each point is (1 at its
    start, as its v): stations of (v, joint), blended between."""
    def hold(point, v):
        if v >= stations[0][0]:
            return {stations[0][1]: 1.0}
        for (high, a), (low, b) in zip(stations, stations[1:]):
            if v >= low:
                t = make_monster.smooth(0.0, 1.0, (high - v) / (high - low))
                return {a: 1.0 - t, b: t}
        return {stations[-1][1]: 1.0}
    return hold


def height(*stations):
    """The same by height."""
    by = along(*stations)
    return lambda point, v: by(point, point[1])


def sphere(center, radius, around=28, rings=16):
    points, normals, faces = [], [], []
    for i in range(rings + 1):
        for j in range(around + 1):
            a, b = math.pi * i / rings, 2.0 * math.pi * j / around
            n = [math.sin(a) * math.cos(b), math.cos(a), math.sin(a) * math.sin(b)]
            normals.append(n)
            points.append([c + (radius * d) for c, d in zip(center, n)])
    for i in range(rings):
        for j in range(around):
            a = (i * (around + 1)) + j
            b = a + around + 1
            faces += ([[a, a + 1, b + 1]] if i else []) + ([[a, b + 1, b]] if i < rings - 1 else [])
    return points, normals, faces


def cone(base, top, radius, around=16):
    """Its side only: a claw's or a tooth's foot is in the skin."""
    axis = np.array(top, float) - base
    long = np.linalg.norm(axis)
    axis /= long
    side = np.cross(axis, (1.0, 0.0, 0.0))
    side /= np.linalg.norm(side)
    deep = np.cross(axis, side)
    points, normals, faces = [], [], []
    for j in range(around + 1):
        b = 2.0 * math.pi * j / around
        way = (side * math.cos(b)) + (deep * math.sin(b))
        n = (way * long) + (axis * radius)
        n /= np.linalg.norm(n)
        points += [list(np.array(base) + (way * radius)), list(top)]
        normals += [list(n), list(n)]
    for j in range(around):
        faces.append([2 * j, (2 * j) + 1, (2 * j) + 2])
    return points, normals, faces


def outward(points, normals, faces):
    """The faces turned so that they go round as Ray's do, seen from outside."""
    points, normals, out = np.array(points, float), np.array(normals, float), []
    for a, b, c in faces:
        n = np.cross(points[b] - points[a], points[c] - points[a])
        out.append([a, b, c] if n @ (normals[a] + normals[b] + normals[c]) > 0.0 else [a, c, b])
    return points, normals, np.array(out)


def parts():
    """The monster's parts: a name, its points, normals, coordinates and faces,
    and what holds it; and the objects that dress them."""
    objects = make_monster.mosswick()
    out, dress, furs = [], {}, []

    def add(name, shape, hold, uvs=None):
        points, normals, faces = outward(*shape)
        out.append((name, points, normals, np.array(uvs) if uvs else np.zeros((len(points), 2)), faces, hold))

    def tube(name, hold):
        mesh, fur = objects.pop(0), objects.pop(0)
        add(name, (mesh["vertices"], mesh["normals"], mesh["faces"]), hold, mesh["uvs"])
        dress[name] = {"materials": mesh["materials"]}
        furs.append((name, fur))

    def hard(name, count, hold):
        shapes = []
        for _ in range(count):
            o = objects.pop(0)
            if o["type"] == "sphere":
                shapes.append(sphere(o["center"], o["radius"]))
            elif o["type"] == "cone":
                shapes.append(cone(o["base"], o["top"], o["baseRadius"]))
            else:
                line = o["strands"][0]
                ends = [line[0][:3] + [0.0]] + line + [line[-1][:3] + [0.0]]
                bent = make_monster.make_tube(ends, 14, 40, (0, 0, 1))
                shapes.append((bent["vertices"], bent["normals"], bent["faces"]))
            dress[name] = {"materials": o["materials"]}
        points, normals, faces = [], [], []
        for p, n, f in shapes:
            faces += [[len(points) + i for i in face] for face in f]
            points += list(p)
            normals += list(n)
        add(name, (points, normals, faces), hold)

    only = lambda joint: lambda point, v: {joint: 1.0}
    tube("coat", height((2.35, "crown"), (1.55, "chest"), (0.75, "hips")))
    for side in ("left", "right"):
        # Its path starts inside the shoulder, which goes with the body.
        tube(side + " arm", along((0.97, "chest"), (0.8, side + " upper arm"), (0.62, side + " upper arm"), (0.4, side + " forearm"), (0.2, side + " hand")))
        tube(side + " foot", only(side + " foot"))
        hard(side + " claws", 3, only(side + " foot"))
        tube(side + " stalk", along((0.7, side + " stalk"), (0.2, "crown")))
        for name in ("eye", "iris", "pupil"):
            hard("%s %s" % (side, name), 1, only(side + " stalk"))
    tube("tail", along((0.85, "hips"), (0.7, "tail"), (0.45, "tail middle"), (0.15, "tail end")))
    tube("tuft", only("tail end"))
    hard("nose", 1, only("crown"))
    hard("smile", 1, height((2.35, "crown"), (1.55, "chest"), (0.75, "hips")))
    hard("teeth", 2, height((2.35, "crown"), (1.55, "chest"), (0.75, "hips")))
    if objects:
        raise SystemExit("make_monster.py has parts this script doesn't know")
    return out, dress, furs


def step(p):
    """A foot's (or a hand's) place over a walk from 0 to 1: down, going back
    evenly with the ground from 1 to -1 over the first 0.6 of it, then up
    and forward. Its place, and how far up it is, 0 to 1."""
    p %= 1.0
    if p < 0.6:
        return 1.0 - (2.0 * p / 0.6), 0.0
    t = (p - 0.6) / 0.4
    # Leaves and comes down at the ground's speed, so it doesn't jerk.
    slope = -2.0 * 0.4 / 0.6
    a, b = -1.0, 1.0
    place = (a * (1 + 2 * t) * (1 - t) ** 2) + (slope * t * (1 - t) ** 2) + (b * t * t * (3 - 2 * t)) + (slope * t * t * (t - 1))
    return place, math.sin(math.pi * t) ** 2


def walk(time):
    """Turns and moves of the joints at time (0 to 1 of the walk), in the
    scene's directions."""
    pose, move = {}, {}
    reach = STRIDE * 0.6 / 2.0          # what the ground goes by in while a foot is down, halved
    turning = 2.0 * math.pi * time
    for side, sign, phase in (("left", -1.0, 0.0), ("right", 1.0, 0.5)):
        place, up = step(time + phase)
        move[side + " foot"] = np.array([sign * 0.03, 0.34 * up, -reach * place + 0.1])
        pose[side + " foot"] = turn(X, (-16.0 * up) + (10.0 * max(0.0, -place) ** 3 * (1.0 if up == 0.0 else 1.0 - up)))
        # The hand on the other side's step.
        place, up = step(time + phase + 0.5)
        swing = math.degrees(math.asin(0.8 * reach * place / 1.75))
        pose[side + " upper arm"] = then(turn(X, swing + (7.0 * up)), turn(Z, sign * 5.0 * up))
        pose[side + " forearm"] = turn(X, (20.0 * up) - (0.25 * swing))
        pose[side + " hand"] = turn(X, (-26.0 * up) - (0.6 * swing))
        pose[side + " stalk"] = then(turn(X, 7.0 * math.sin((2.0 * turning) - 0.9)), turn(Z, 6.0 * math.sin(turning - 0.8) + (sign * 1.5 * math.sin(2.0 * turning))))
    # The body leans over the foot that is down (the left one, about 0.3).
    lean = math.cos(turning - (0.6 * math.pi))
    move["hips"] = np.array([-0.11 * lean, 0.1 - (0.07 * math.cos((2.0 * turning) - (1.2 * math.pi) + math.pi)), 0.0])
    pose["hips"] = then(turn(Y, 7.0 * math.cos(turning)), turn(Z, 5.0 * lean))
    pose["chest"] = then(turn(Y, -9.0 * math.cos(turning)), then(turn(Z, -4.0 * lean), turn(X, -3.0 + (1.5 * math.sin(2.0 * turning)))))
    pose["crown"] = then(turn(Y, 3.0 * math.cos(turning)), then(turn(Z, -3.0 * lean), turn(X, 2.5 * math.sin((2.0 * turning) - 0.5))))
    for n, joint in enumerate(("tail", "tail middle", "tail end")):
        late = turning - (0.7 * (n + 1))
        pose[joint] = then(turn(Y, 9.0 * math.sin(late)), turn(X, 5.0 * math.sin((2.0 * late) + 0.6)))
    return pose, move


# glTF's z goes the other way from the scene's: he faces +z there.
def flipped(v):
    v = np.array(v, float)
    v[..., 2] *= -1.0
    return v


def model():
    binary, primitives, materials = Binary(), [], []
    built, dress, furs = parts()
    for name, points, normals, uvs, faces, hold in built:
        joints, share = np.zeros((len(points), 4), int), np.zeros((len(points), 4), int)
        for n, (point, uv) in enumerate(zip(points, uvs)):
            held = sorted(hold(point, uv[1]).items(), key=lambda item: -item[1])
            for k, (joint, much) in enumerate(held):
                joints[n, k], share[n, k] = NAMES.index(joint), int(round(255.0 * much))
            share[n, 0] += 255 - share[n].sum()
        joints = np.where(share > 0, joints, 0)
        primitives.append({
            "attributes": {
                "POSITION": binary.add(np.round(flipped(points), 5), 5126, "VEC3", 34962, limits=True),
                "NORMAL": binary.add(np.round(flipped(normals), 5), 5126, "VEC3", 34962),
                "TEXCOORD_0": binary.add(np.round(np.stack([uvs[:, 0], 1.0 - uvs[:, 1]], axis=1), 5), 5126, "VEC2", 34962),
                "JOINTS_0": binary.add(joints, 5121, "VEC4", 34962),
                "WEIGHTS_0": binary.add(share, 5121, "VEC4", 34962, normalized=True),
            },
            "indices": binary.add(faces[:, ::-1].reshape(-1), 5123, "SCALAR", 34963),
            "material": len(materials),
        })
        materials.append({"name": name})

    nodes = []
    for name, parent, _ in JOINTS:
        at = flipped(PLACE[name] - (PLACE[parent] if parent else np.zeros(3)))
        node = {"name": name, "translation": [round(float(v), 5) for v in at]}
        children = [k for k, joint in enumerate(JOINTS) if joint[1] == name]
        if children:
            node["children"] = children
        nodes.append(node)
    nodes.append({"name": "mosswick", "mesh": 0, "skin": 0})
    bind = [[1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0] + list(-flipped(PLACE[name])) + [1] for name in NAMES]

    clip = {"name": "Walk", "samplers": [], "channels": []}
    clock = binary.add([CYCLE * k / KEYS for k in range(KEYS + 1)], 5126, "SCALAR", limits=True)
    poses = [walk(k / KEYS) for k in range(KEYS + 1)]

    def channel(joint, path, values):
        for k in range(1, len(values)):
            if path == "rotation" and values[k] @ values[k - 1] < 0.0:
                values[k] = -values[k]
        clip["samplers"].append({"input": clock, "output": binary.add(np.array(values), 5126, "VEC4" if path == "rotation" else "VEC3"), "interpolation": "LINEAR"})
        clip["channels"].append({"sampler": len(clip["samplers"]) - 1, "target": {"node": NAMES.index(joint), "path": path}})

    for joint in poses[0][0]:
        # A turn mirrored in z turns the other way about x and y.
        channel(joint, "rotation", [pose[joint] * (-1.0, -1.0, 1.0, 1.0) for pose, _ in poses])
    for joint in poses[0][1]:
        base = PLACE[joint] - PLACE[dict((name, parent) for name, parent, _ in JOINTS)[joint]]
        channel(joint, "translation", [flipped(base + move[joint]) for _, move in poses])
    document = {
        "asset": {"version": "2.0", "generator": "Ray tools/make_monster_walk.py"},
        "scene": 0,
        "scenes": [{"nodes": [0, len(nodes) - 1]}],
        "nodes": nodes,
        "meshes": [{"name": "mosswick", "primitives": primitives}],
        "skins": [{"joints": list(range(len(NAMES))), "skeleton": 0, "inverseBindMatrices": binary.add(bind, 5126, "MAT4")}],
        "materials": materials,
        "animations": [clip],
        "accessors": binary.accessors,
        "bufferViews": binary.views,
        "buffers": [{"byteLength": len(binary.data)}],
    }
    text = json.dumps(document, separators=(",", ":")).encode()
    text += b" " * (-len(text) % 4)
    data = binary.data + b"\0" * (-len(binary.data) % 4)
    print("mosswick.glb: %d points, %d triangles" % (sum(len(p[1]) for p in built), sum(len(p[4]) for p in built)))
    return (struct.pack("<4sII", b"glTF", 2, 12 + 8 + len(text) + 8 + len(data)) + struct.pack("<II", len(text), 0x4E4F534A) + text +
            struct.pack("<II", len(data), 0x004E4942) + data), dress, furs


def walker(dress, furs, pose, more=1.0, scale=1.0, wind=(0.0, 0.0, 0.0)):
    """The objects of a Mosswick in a pose, at the origin and facing -z, with
    more times the hairs of monster_test.ray's."""
    skin = {"type": "mesh", "file": "models/mosswick.glb", "scale": scale, "pose": pose, "smooth": True}
    out = [dict(skin, name="mosswick", materialMap=dress)]
    for name, fur in furs:
        fur = make_monster.placed([json.loads(json.dumps(dict(fur, mesh={})))], scale, (0.0, 0.0, 0.0))[0]
        fur["width"] = [round(w / math.sqrt(more), 6) for w in fur["width"]]
        fur.update(name=name + "'s fur", mesh=dict(skin, gltfMaterial=name), count=int(fur["count"] * more))
        if "motion" in fur:
            fur["motion"].update(wind=list(wind), stiffness=18, damping=3, movers=300)
        out.append(fur)
    return out


def walking(objects, start, heading, frames, fps, extra=0.0):
    """The objects carried along the ground at the walk's own pace, from start
    (x, z), heading so many degrees round from -z, over the frames."""
    turned = math.radians(heading)
    way = (-math.sin(turned), -math.cos(turned))
    far = STRIDE * frames / fps / CYCLE
    return {"type": "animated", "name": "his walk", "interpolation": "linear", "steps": 4, "objects": [dict(o, rotation=[0, heading, 0]) for o in objects],
            "keys": [{"frame": 0, "move": [start[0], extra, start[1]]},
                     {"frame": frames, "move": [round(start[0] + (far * way[0]), 5), extra, round(start[1] + (far * way[1]), 5)]}]}


def save(scene, name):
    path = os.path.join(SCENES, name)
    with open(path, "w", newline="\n") as out:
        json.dump(scene, out, indent=1)
        out.write("\n")
    print("wrote", os.path.normpath(path))


def test(dress, furs):
    """A small picture of him part way through a step, for the tests."""
    with open(os.path.join(SCENES, "monster_test.ray")) as source:
        scene = json.load(source)
    pose = {"animation": "Walk", "play": "loop", "steps": 4}
    scene["settings"].update(imageFile="monster_walk_test.out", imageWidth=160, imageHeight=100, animation={"start": 0, "end": 28, "fps": 24, "shutter": 0.5})
    scene["camera"].update(position=[-1.2, 2.0, -10.0], lookAt=[0.0, 1.6, 0.0], verticalAngle=26.0, horizontalAngle=40.5, aspectRatio=1.6)
    scene["camera"]["sampler"]["grid"] = 2
    scene["objects"] = [scene["objects"][0], walking(walker(dress, furs, pose, more=0.4), (0.9, 0.35), 58, 29, 24)]
    save(scene, "monster_walk_test.ray")


START, HEADING, SECONDS, FPS = (5.6, 2.3), 66.0, 6, 24      # the film's walk
WATER = -0.12


def bog_height(x, z):
    """The bog's ground: a causeway of firm mud where he walks, pools before
    and behind it, and hummocks."""
    turned = math.radians(HEADING)
    way, side = np.array([-math.sin(turned), -math.cos(turned)]), np.array([math.cos(turned), -math.sin(turned)])
    dx, dz = x - START[0], z - START[1]
    off = (dx * side[0]) + (dz * side[1])       # which side of his way, and how far
    lumps = (0.5 * np.sin((x * 0.9) + (1.7 * np.sin(z * 0.55))) * np.cos((z * 0.8) + (1.3 * np.sin(x * 0.4)))) + (0.25 * np.sin((x * 2.3) + z) * np.cos((z * 2.6) - (x * 0.7)))
    edge = (np.abs(off) - 1.95 + (0.3 * lumps)) / 1.0
    bank = 1.0 - np.clip(edge, 0.0, 1.0) ** 2 * (3.0 - (2.0 * np.clip(edge, 0.0, 1.0)))
    wild = -0.22 + (0.42 * lumps) + (0.02 * np.clip(z - 6.0, 0.0, 30.0))
    fine = 0.012 * np.sin((x * 7.1) + (2.0 * np.sin(z * 5.3))) * np.sin((z * 6.7) + (2.0 * np.sin(x * 4.1)))
    return (bank * fine) + ((1.0 - bank) * wild)


def bog_ground(path):
    from geotiff_terrain import write_glb
    xs, zs = np.linspace(-26.0, 26.0, 521), np.linspace(-9.0, 43.0, 521)
    x, z = np.meshgrid(xs, zs)
    y = bog_height(x, z)
    e = 1e-3
    normals = np.stack([-(bog_height(x + e, z) - y) / e, np.ones_like(y), -(bog_height(x, z + e) - y) / e], axis=-1)
    normals /= np.linalg.norm(normals, axis=-1)[..., None]
    a = (np.arange(520)[:, None] * 521) + np.arange(520)
    faces = np.concatenate([np.stack([a, a + 521, a + 1], -1).reshape(-1, 3), np.stack([a + 1, a + 521, a + 522], -1).reshape(-1, 3)])
    write_glb(path, np.stack([x, y, z], -1).reshape(-1, 3).astype("<f4"), normals.reshape(-1, 3).astype("<f4"), faces.astype("<u4"), "bog", gltf_axes=True)


def reeds(rng, places):
    """Reeds and bulrushes as curves: the blades, and the brown heads."""
    blades, heads = [], []
    for x, z, many, tall in places:
        for _ in range(many):
            bx, bz = x + rng.normal(0.0, 0.28), z + rng.normal(0.0, 0.28)
            y = float(bog_height(np.array(bx), np.array(bz))) - 0.05
            long, turn_, lean = tall * rng.uniform(0.6, 1.1), rng.uniform(0.0, 2.0 * math.pi), rng.uniform(0.03, 0.4)
            strand = []
            for k in range(6):
                t = k / 5.0
                out = lean * long * t * t
                strand.append([round(bx + (out * math.cos(turn_)), 3), round(y + (long * (t - (0.35 * lean * t * t))), 3), round(bz + (out * math.sin(turn_)), 3),
                               round((0.03 * (1.0 - t) ** 0.6) + 0.003, 4)])
            blades.append(strand)
        for _ in range(max(1, many // 9)):
            bx, bz = x + rng.normal(0.0, 0.25), z + rng.normal(0.0, 0.25)
            y, long, tip = float(bog_height(np.array(bx), np.array(bz))) - 0.05, tall * rng.uniform(0.95, 1.2), rng.normal(0.0, 0.06, 2)
            at = lambda t: [round(bx + (tip[0] * long * t * t), 3), round(y + (long * t), 3), round(bz + (tip[1] * long * t * t), 3)]
            blades.append([at(t) + [0.014] for t in (0.0, 0.33, 0.66, 1.0)])
            heads.append([at(t) + [w] for t, w in ((0.8, 0.012), (0.81, 0.06), (0.86, 0.066), (0.92, 0.06), (0.93, 0.012))])
    return blades, heads


def bog(dress, furs, more):
    """The film: his walk along a causeway through the bog at dusk, 1280x720,
    six seconds at 24 frames a second."""
    import make_tree
    folder = os.path.join(SCENES, "models", "bog")
    os.makedirs(folder, exist_ok=True)
    bog_ground(os.path.join(folder, "ground.glb"))
    trees = []
    for name, seed in (("oak", 3), ("willow", 8), ("oak", 12)):
        out = os.path.join(folder, "%s%d.glb" % (name, seed))
        os.system("%s %s --species %s --seed %d --out %s" % (os.sys.executable, os.path.join(make_monster.HERE, "make_tree.py"), name, seed, out))
        trees.append("models/bog/%s%d_trunk.glb" % (name, seed))
    frames = SECONDS * FPS
    rng = np.random.default_rng(23)

    def paint(*materials, **more_):
        return dict({"color": GRAY, "materials": list(materials)}, **more_)

    GRAY = make_monster.GRAY
    mud = {"type": "layered", "coat": {"roughness": 0.35},
           "base": [{"type": "diffuse", "color": {"texture": {"type": "noise", "scale": 0.8, "octaves": 4, "colors": [[0.035, 0.028, 0.016], [0.1, 0.09, 0.045]]}}}]}
    ground = {"type": "mesh", "file": "models/bog/ground.glb", "smooth": True}
    moss = {"type": "fur", "name": "moss", "mesh": ground, "count": 420000, "length": 0.1, "lengthVariation": 0.7, "width": [0.012, 0.003], "points": 4,
            "comb": [0.1, 1, 0], "lay": 0.25, "stray": 0.4, "clump": 0.5, "clumps": 60000, "seed": 4,
            "density": {"texture": {"type": "noise", "scale": 0.9, "octaves": 3, "seed": 5, "colors": [[0, 0, 0], [1, 1, 1]]}}}
    objects = [dict(ground, name="ground", **paint(mud)),
               dict(moss, **paint({"type": "hair", "color": [0.1, 0.13, 0.03], "roughness": 0.5, "roughnessAround": 0.5})),
               dict({"type": "plane", "name": "water", "position": [0, WATER, 0], "normal": [0, 1, 0]},
                    **paint({"type": "layered", "coat": {"roughness": 0.02}, "base": [{"type": "diffuse", "color": [0.008, 0.009, 0.005]}]}))]
    # Dead trees, further and further into the mist.
    for x, z, tall, which in ((-6.5, 7.5, 7.0, 0), (6.8, 9.0, 8.5, 1), (0.8, 13.5, 9.0, 2), (-11.0, 15.0, 10.0, 1), (12.0, 17.0, 10.0, 0), (-3.8, 21.0, 11.0, 2),
                              (5.0, 25.0, 11.0, 0), (-14.0, 27.0, 12.0, 2), (15.0, 30.0, 12.0, 1), (-7.0, 34.0, 12.0, 0)):
        objects.append(dict({"type": "mesh", "file": trees[which], "smooth": True, "scale": tall, "rotation": [0, round(float(rng.uniform(0, 360)), 1), 0],
                             "translation": [x, round(float(bog_height(np.array(x), np.array(z))) - 0.1, 3), z]},
                            **paint({"type": "diffuse", "color": [0.05, 0.042, 0.032]})))
    places = [(-3.9, -4.6, 34, 1.5), (-4.7, -4.2, 30, 1.7), (3.7, -5.1, 26, 1.25), (4.4, -4.6, 34, 1.5)]
    while len(places) < 40:
        x, z = float(rng.uniform(-15, 15)), float(rng.uniform(3.5, 24.0))
        if -0.42 < bog_height(np.array(x), np.array(z)) < 0.05 and abs(((x - START[0]) * math.cos(math.radians(HEADING))) - ((z - START[1]) * math.sin(math.radians(HEADING)))) > 3.0:
            places.append((x, z, 30, float(rng.uniform(1.2, 2.1))))
    blades, heads = reeds(rng, places)
    objects.append(dict({"type": "curves", "name": "reeds", "strands": blades}, **paint({"type": "diffuse", "color": [0.11, 0.12, 0.035]})))
    objects.append(dict({"type": "curves", "name": "bulrushes", "strands": heads}, **paint({"type": "diffuse", "color": [0.09, 0.04, 0.015]})))
    # Fireflies, each on a slow path of its own.
    for n in range(26):
        x, y, z = float(rng.uniform(-7, 7)), float(rng.uniform(0.3, 2.6)), float(rng.uniform(-3.5, 11))
        keys = [{"frame": 0, "move": [0, 0, 0]}]
        for frame in (48, 96, 144):
            keys.append({"frame": frame, "move": [round(a + float(rng.normal(0, 0.45)), 3) for a in keys[-1]["move"]]})
        objects.append({"type": "animated", "steps": 2, "keys": keys,
                        "objects": [dict({"type": "sphere", "center": [round(x, 3), round(y, 3), round(z, 3)], "radius": 0.022}, **paint({"type": "glow", "color": [1.0, 0.72, 0.12], "intensity": 3.0}))]})
    pose = {"animation": "Walk", "play": "loop", "steps": 4}
    objects.append(walking(walker(dress, furs, pose, more=more), START, HEADING, frames, FPS, extra=0.01))
    save({
        "format": "Ray scene", "version": 3,
        "settings": {"imageWidth": 1280, "imageHeight": 720, "imageFile": "mosswick_bog.out", "colorDepth": 8, "maximumDepth": 12, "depthThreshold": 0.001,
                     "integrator": {"method": "path", "bounces": 6, "roulette": 3}, "animation": {"start": 0, "end": frames - 1, "fps": FPS, "shutter": 0.5}},
        "background": [0.0, 0.0, 0.0],
        "environment": {"type": "sky", "zenith": [0.05, 0.085, 0.16], "horizon": [0.42, 0.33, 0.27], "ground": [0.03, 0.03, 0.025], "samples": 1},
        "haze": {"color": [0.17, 0.19, 0.25], "density": 0.026},
        "camera": {"position": [-1.6, 1.5, -12.2], "lookAt": [1.3, 1.45, 0.6], "up": [0, 1, 0], "verticalAngle": 27.0, "horizontalAngle": 46.2, "aspectRatio": 1.7778,
                   "sampler": {"type": "stratified", "grid": 4}, "colorModel": "srgb", "clamp": 3.0,
                   "keys": [{"frame": 0, "position": [-1.6, 1.5, -12.2], "lookAt": [1.3, 1.45, 0.6]}, {"frame": frames, "position": [-2.4, 1.4, -11.4], "lookAt": [-1.1, 1.4, 0.3]}]},
        "objects": objects,
        "lights": [{"type": "sphereLight", "position": [7.5, 7.0, 13.0], "radius": 1.0, "color": [2.9, 1.8, 0.95]},
                   {"type": "sphereLight", "position": [-7.0, 6.0, -9.0], "radius": 1.6, "color": [0.7, 0.72, 0.78]}],
    }, "mosswick_bog.ray")


def main():
    data, dress, furs = model()
    with open(os.path.join(SCENES, "models", "mosswick.glb"), "wb") as out:
        out.write(data)
    if "bog" in os.sys.argv[1:]:
        bog(dress, furs, 1.0)
    else:
        test(dress, furs)


if __name__ == "__main__":
    main()
