#!/usr/bin/env python3
"""Write scenes/models/gltf_materials.glb, a glTF 2.0 model whose materials
use what a mesh's "modelMaterials" reads (2026-alpha-0.28).

    make_gltf_materials.py [scenes/models]

Seven spheres in a row along x (radius 0.5, 1.2 apart, centred on the
origin, standing on y = 0), each a primitive with its own material:

  - plastic:     red, metallic 0, roughness 0.35
  - gold:        gold base color, metallic 1, roughness 0.2
  - textured:    a base color image (checks), a metallicRoughness image
                 (bands of polished metal and rough paint) and a normal map
                 (rows of round dimples), all 64x64 PNGs
  - emissive:    a dark base with an orange emissiveFactor through an
                 emissive image (glowing bands), KHR_materials_emissive_strength 2
  - clearcoat:   a blue base under KHR_materials_clearcoat (factor 1, roughness 0.05)
  - sheen:       a deep red cloth with KHR_materials_sheen (pink, roughness 0.4)
  - iridescent:  a near-black base with KHR_materials_iridescence (factor 1,
                 ior 1.8, thickness up to 450 nm)

Only the Python standard library is needed, and the file comes out the same
every time, so it can be checked in and regenerated.
"""
import json
import math
import os
import struct
import sys
import zlib

SIZE = 64


def png(pixels):
    """pixels: SIZE rows of SIZE (r, g, b) byte tuples, top row first."""
    raw = bytearray()
    for row in pixels:
        raw.append(0)
        for r, g, b in row:
            raw += bytes((r, g, b))

    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body) & 0xFFFFFFFF)

    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, 2, 0, 0, 0)) +
            chunk(b"IDAT", zlib.compress(bytes(raw), 9)) + chunk(b"IEND", b""))


def byte(value):
    return max(0, min(255, int(round(value * 255))))


def base_color_image():
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            light = ((x // 8) + (y // 8)) % 2 == 0
            row.append((230, 200, 140) if light else (60, 90, 150))
        rows.append(row)
    return rows


def metal_rough_image():
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            metal = (x // 16) % 2 == 0
            # glTF: green is roughness, blue metallic.
            row.append((0, byte(0.15 if metal else 0.8), byte(1.0 if metal else 0.0)))
        rows.append(row)
    return rows


def normal_image():
    """Rows of round dimples: a height field, its slope turned into a
    tangent-space normal (x along u, y up the image, as glTF says)."""
    def height(u, v):
        cu = (u * 8.0) % 1.0 - 0.5
        cv = (v * 8.0) % 1.0 - 0.5
        r2 = (cu * cu + cv * cv) / 0.16
        return -(1.0 - r2) ** 2 if r2 < 1.0 else 0.0

    rows = []
    step = 1.0 / SIZE
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            u = (x + 0.5) / SIZE
            v = 1.0 - (y + 0.5) / SIZE          # up the image
            du = (height(u + step, v) - height(u - step, v)) / (2 * step) * 0.02
            dv = (height(u, v + step) - height(u, v - step)) / (2 * step) * 0.02
            n = (-du, -dv, 1.0)
            length = math.sqrt(sum(c * c for c in n))
            row.append(tuple(byte((c / length) * 0.5 + 0.5) for c in n))
        rows.append(row)
    return rows


def emissive_image():
    rows = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            on = (y // 8) % 2 == 0
            row.append((255, 255, 255) if on else (0, 0, 0))
        rows.append(row)
    return rows


def sphere(center, radius, rings=16, segments=32):
    """Positions, normals, uvs and indices for a UV sphere (glTF frame:
    right-handed, y up; faces counterclockwise from outside)."""
    positions, normals, uvs, indices = [], [], [], []
    for ring in range(rings + 1):
        theta = math.pi * ring / rings
        for seg in range(segments + 1):
            phi = 2.0 * math.pi * seg / segments
            n = (math.sin(theta) * math.cos(phi), math.cos(theta), -math.sin(theta) * math.sin(phi))
            normals.append(n)
            positions.append(tuple(center[i] + radius * n[i] for i in range(3)))
            uvs.append((seg / segments, ring / rings))
    for ring in range(rings):
        for seg in range(segments):
            a = ring * (segments + 1) + seg
            b = a + segments + 1
            indices += [a, b, a + 1, a + 1, b, b + 1]
    return positions, normals, uvs, indices


def main():
    folder = sys.argv[1] if len(sys.argv) > 1 else os.path.join(os.path.dirname(__file__), "..", "scenes", "models")
    images = [png(base_color_image()), png(metal_rough_image()), png(normal_image()), png(emissive_image())]

    materials = [
        {"name": "plastic", "pbrMetallicRoughness": {"baseColorFactor": [0.8, 0.05, 0.04, 1.0], "metallicFactor": 0.0,
                                                     "roughnessFactor": 0.35}},
        {"name": "gold", "pbrMetallicRoughness": {"baseColorFactor": [1.0, 0.77, 0.34, 1.0], "metallicFactor": 1.0,
                                                  "roughnessFactor": 0.2}},
        {"name": "textured", "pbrMetallicRoughness": {"baseColorTexture": {"index": 0}, "metallicFactor": 1.0, "roughnessFactor": 1.0,
                                                      "metallicRoughnessTexture": {"index": 1}},
         "normalTexture": {"index": 2, "scale": 1.0}},
        {"name": "emissive", "pbrMetallicRoughness": {"baseColorFactor": [0.05, 0.05, 0.05, 1.0], "metallicFactor": 0.0,
                                                      "roughnessFactor": 0.6},
         "emissiveFactor": [1.0, 0.55, 0.15], "emissiveTexture": {"index": 3},
         "extensions": {"KHR_materials_emissive_strength": {"emissiveStrength": 2.0}}},
        {"name": "clearcoat", "pbrMetallicRoughness": {"baseColorFactor": [0.03, 0.08, 0.5, 1.0], "metallicFactor": 0.0,
                                                       "roughnessFactor": 0.5},
         "extensions": {"KHR_materials_clearcoat": {"clearcoatFactor": 1.0, "clearcoatRoughnessFactor": 0.05}}},
        {"name": "sheen", "pbrMetallicRoughness": {"baseColorFactor": [0.3, 0.02, 0.06, 1.0], "metallicFactor": 0.0,
                                                   "roughnessFactor": 0.9},
         "extensions": {"KHR_materials_sheen": {"sheenColorFactor": [1.0, 0.6, 0.75], "sheenRoughnessFactor": 0.4}}},
        {"name": "iridescent", "pbrMetallicRoughness": {"baseColorFactor": [0.02, 0.02, 0.02, 1.0], "metallicFactor": 0.0,
                                                        "roughnessFactor": 0.3},
         "extensions": {"KHR_materials_iridescence": {"iridescenceFactor": 1.0, "iridescenceIor": 1.8,
                                                      "iridescenceThicknessMaximum": 450.0}}},
    ]

    binary = bytearray()
    views, accessors, primitives = [], [], []

    def add_view(data, target=None):
        while len(binary) % 4:
            binary.append(0)
        view = {"buffer": 0, "byteOffset": len(binary), "byteLength": len(data)}
        if target:
            view["target"] = target
        binary.extend(data)
        views.append(view)
        return len(views) - 1

    def add_accessor(values, kind, component, fmt, width, minmax=False):
        data = b"".join(struct.pack("<" + fmt * width, *(v if width > 1 else (v,))) for v in values)
        view = add_view(data, 34963 if kind == "SCALAR" else 34962)
        accessor = {"bufferView": view, "componentType": component, "count": len(values), "type": kind}
        if minmax:
            accessor["min"] = [min(v[i] for v in values) for i in range(width)]
            accessor["max"] = [max(v[i] for v in values) for i in range(width)]
        accessors.append(accessor)
        return len(accessors) - 1

    for index, material in enumerate(materials):
        x = (index - (len(materials) - 1) / 2.0) * 1.2
        positions, normals, uvs, indices = sphere((x, 0.5, 0.0), 0.5)
        primitives.append({
            "attributes": {
                "POSITION": add_accessor(positions, "VEC3", 5126, "f", 3, minmax=True),
                "NORMAL": add_accessor(normals, "VEC3", 5126, "f", 3),
                "TEXCOORD_0": add_accessor(uvs, "VEC2", 5126, "f", 2),
            },
            "indices": add_accessor(indices, "SCALAR", 5125, "I", 1),
            "material": index,
        })

    image_entries = []
    for data in images:
        image_entries.append({"bufferView": add_view(data), "mimeType": "image/png"})
    while len(binary) % 4:
        binary.append(0)

    document = {
        "asset": {"version": "2.0", "generator": "Ray tools/make_gltf_materials.py"},
        "extensionsUsed": ["KHR_materials_emissive_strength", "KHR_materials_clearcoat", "KHR_materials_sheen",
                           "KHR_materials_iridescence"],
        "scene": 0,
        "scenes": [{"nodes": [0]}],
        "nodes": [{"name": "spheres", "mesh": 0}],
        "meshes": [{"name": "spheres", "primitives": primitives}],
        "materials": materials,
        "textures": [{"source": i, "sampler": 0} for i in range(len(images))],
        "samplers": [{"wrapS": 10497, "wrapT": 10497}],
        "images": image_entries,
        "accessors": accessors,
        "bufferViews": views,
        "buffers": [{"byteLength": len(binary)}],
    }
    text = json.dumps(document, separators=(",", ":"), sort_keys=True).encode()
    while len(text) % 4:
        text += b" "
    glb = (struct.pack("<III", 0x46546C67, 2, 12 + 8 + len(text) + 8 + len(binary)) +
           struct.pack("<II", len(text), 0x4E4F534A) + text +
           struct.pack("<II", len(binary), 0x004E4942) + bytes(binary))
    path = os.path.join(folder, "gltf_materials.glb")
    with open(path, "wb") as out:
        out.write(glb)
    print("wrote", path, len(glb), "bytes")


if __name__ == "__main__":
    main()
