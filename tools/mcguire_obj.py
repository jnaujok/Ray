"""Reading the McGuire archive's OBJ and MTL files for tools/make_mcguire_scenes.py.

Ray reads OBJ files itself (positions, texture coordinates and normals) but not
their materials: it gives one mesh one set of materials. So each scene's OBJ is
split by its `usemtl` lines into one OBJ a material, in models/mcguire/<scene>/ray/
(still OBJ, read by Ray as it reads any), and each piece becomes a mesh in the
scene wearing the Ray materials its MTL entry is translated into.
"""

import math
import os
import re


def safe_name(name):
    return re.sub(r"[^A-Za-z0-9_.-]+", "_", name).strip("_") or "default"


def read_mtl(path):
    """The MTL file's materials: {name: {key: [words]}}."""
    out = {}
    current = None
    if not path or not os.path.exists(path):
        return out
    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            parts = line.split()
            if not parts or parts[0].startswith("#"):
                continue
            if parts[0] == "newmtl":
                current = " ".join(parts[1:])
                out[current] = {}
            elif current is not None:
                out[current][parts[0]] = parts[1:]
    return out


def split_obj(path, out_dir):
    """Split the OBJ at `path` into one OBJ a material in `out_dir`.

    Returns ({material: (file, triangles, has_uvs, has_normals)}, mtllib name,
    (min, max) bounds). Skips the work when out_dir already holds a finished split.
    """
    stamp = os.path.join(out_dir, "split.txt")
    if os.path.exists(stamp) and os.path.getmtime(stamp) >= os.path.getmtime(path):
        info = {}
        mtllib = None
        bounds = None
        with open(stamp) as f:
            for line in f:
                parts = line.rstrip("\n").split("\t")
                if parts[0] == "mtllib":
                    mtllib = parts[1] or None
                elif parts[0] == "bounds":
                    v = [float(x) for x in parts[1:]]
                    bounds = (v[:3], v[3:])
                else:
                    info[parts[0]] = (parts[1], int(parts[2]), parts[3] == "1", parts[4] == "1")
        return info, mtllib, bounds

    os.makedirs(out_dir, exist_ok=True)
    positions = []
    coords = []
    normals = []
    faces = {}  # material -> list of corner lists, each corner (v, t, n)
    material = "default"
    mtllib = None

    def index(text, count):
        if not text:
            return -1
        i = int(text)
        return i - 1 if i > 0 else count + i

    with open(path, encoding="utf-8", errors="replace") as f:
        for line in f:
            if not line or line[0] == "#":
                continue
            parts = line.split()
            if not parts:
                continue
            key = parts[0]
            if key == "v":
                positions.append(parts[1:4])
            elif key == "vt":
                coords.append(parts[1:3] if len(parts) > 2 else [parts[1], "0"])
            elif key == "vn":
                normals.append(parts[1:4])
            elif key == "f":
                corners = []
                for corner in parts[1:]:
                    bits = corner.split("/")
                    v = index(bits[0], len(positions))
                    t = index(bits[1], len(coords)) if len(bits) > 1 else -1
                    n = index(bits[2], len(normals)) if len(bits) > 2 else -1
                    corners.append((v, t, n))
                faces.setdefault(material, []).append(corners)
            elif key == "usemtl":
                material = " ".join(parts[1:]) or "default"
            elif key == "mtllib" and mtllib is None:
                mtllib = " ".join(parts[1:])

    lo = [math.inf] * 3
    hi = [-math.inf] * 3
    info = {}
    used_names = set()
    for material, polys in faces.items():
        name = safe_name(material)
        while name.lower() in used_names:
            name += "_"
        used_names.add(name.lower())
        file = name + ".obj"
        # Keep only the material's polygons with every corner's coordinates and
        # normals, or none: Ray's reader wants all or nothing.
        has_uvs = all(c[1] >= 0 for p in polys for c in p)
        has_normals = all(c[2] >= 0 for p in polys for c in p)
        if has_normals:
            # Ray refuses a zero-length normal; such a part is shaded by its faces.
            has_normals = all(any(float(x) != 0.0 for x in normals[c[2]]) for p in polys for c in p)
        vmap, tmap, nmap = {}, {}, {}
        vs, ts, ns = [], [], []
        lines = []
        triangles = 0
        for p in polys:
            out = []
            for v, t, n in p:
                if v not in vmap:
                    vmap[v] = len(vs) + 1
                    vs.append(positions[v])
                    for a in range(3):
                        x = float(positions[v][a])
                        lo[a] = min(lo[a], x)
                        hi[a] = max(hi[a], x)
                text = str(vmap[v])
                if has_uvs or has_normals:
                    text += "/"
                    if has_uvs:
                        if t not in tmap:
                            tmap[t] = len(ts) + 1
                            ts.append(coords[t])
                        text += str(tmap[t])
                    if has_normals:
                        if n not in nmap:
                            nmap[n] = len(ns) + 1
                            ns.append(normals[n])
                        text += "/" + str(nmap[n])
                out.append(text)
            triangles += len(out) - 2
            lines.append("f " + " ".join(out))
        with open(os.path.join(out_dir, file), "w") as f:
            f.write("# %s, from %s\n" % (material, os.path.basename(path)))
            f.writelines("v %s\n" % " ".join(v) for v in vs)
            f.writelines("vt %s\n" % " ".join(t) for t in ts)
            f.writelines("vn %s\n" % " ".join(n) for n in ns)
            f.write("\n".join(lines))
            f.write("\n")
        info[material] = (file, triangles, has_uvs, has_normals)

    with open(stamp, "w") as f:
        f.write("mtllib\t%s\n" % (mtllib or ""))
        f.write("bounds\t%s\n" % "\t".join(repr(x) for x in lo + hi))
        for material, (file, triangles, has_uvs, has_normals) in info.items():
            f.write("%s\t%s\t%d\t%d\t%d\n" % (material, file, triangles, has_uvs, has_normals))
    return info, mtllib, (lo, hi)


def numbers(words, default):
    try:
        values = [float(w) for w in words]
    except (TypeError, ValueError):
        return default
    if not values:
        return default
    if len(values) == 1:
        values = values * 3
    return values[:3]


def texture_path(mtl_dir, words):
    """The texture file an MTL map statement names (options before it skipped)."""
    if not words:
        return None
    # Options such as -bm 1 come first; the file is the rest.
    i = 0
    while i < len(words) and words[i].startswith("-"):
        i += 2 if words[i] not in ("-clamp", "-blendu", "-blendv") else 2
    name = " ".join(words[i:]).replace("\\", "/")
    path = os.path.join(mtl_dir, name)
    if os.path.exists(path):
        return path
    # Some archives name a file in another case than it has on disk.
    folder, base = os.path.split(path)
    if os.path.isdir(folder):
        for entry in os.listdir(folder):
            if entry.lower() == base.lower():
                return os.path.join(folder, entry)
    return None
