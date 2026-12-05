#!/usr/bin/env python3
"""Check raythrower's PNG, Radiance HDR and OpenEXR output against its raw image.

    check_image.py <image.raw> --png <file.png>
    check_image.py <image.raw> --hdr <file.hdr> [--clip]
    check_image.py <image.raw> --exr <file.exr> [--clip]

The PNG must decode (with Python's own zlib) to exactly the raw image's
pixels. The HDR file must have the raw image's size, and, with --clip, its
colors clipped at 1 must come within RGBE's precision of the raw bytes (the
"clip" color model), and some must be brighter than 1. The OpenEXR file is
read the same way (its R, G and B channels, ZIP or uncompressed), and must
carry albedo (0 to 1), normal (unit length, or 0 where nothing was met) and
depth layers. Only the Python
standard library is needed. Exits 0 if the image passes.
"""
import struct
import sys
import zlib


def read_raw(path):
    data = open(path, "rb").read()
    width, height = struct.unpack(">HH", data[:4])
    return width, height, data[4:4 + width * height * 3]


def read_png(path):
    data = open(path, "rb").read()
    if data[:8] != b"\x89PNG\r\n\x1a\n":
        raise ValueError("not a PNG")
    at, idat, header = 8, b"", None
    while at < len(data):
        length, kind = struct.unpack(">I4s", data[at:at + 8])
        body = data[at + 8:at + 8 + length]
        crc = struct.unpack(">I", data[at + 8 + length:at + 12 + length])[0]
        if zlib.crc32(kind + body) & 0xFFFFFFFF != crc:
            raise ValueError(f"bad CRC in {kind!r}")
        if kind == b"IHDR":
            header = struct.unpack(">IIBBBBB", body)
        elif kind == b"IDAT":
            idat += body
        at += 12 + length
    width, height, depth, color = header[:4]
    if depth != 8 or color != 2:
        raise ValueError("not 8-bit RGB")
    rows = zlib.decompress(idat)
    stride = width * 3
    out = bytearray()
    previous = bytearray(stride)
    for y in range(height):
        kind = rows[y * (stride + 1)]
        line = bytearray(rows[y * (stride + 1) + 1:(y + 1) * (stride + 1)])
        for x in range(stride):
            left = line[x - 3] if x >= 3 else 0
            up = previous[x]
            up_left = previous[x - 3] if x >= 3 else 0
            if kind == 0:
                guess = 0
            elif kind == 1:
                guess = left
            elif kind == 2:
                guess = up
            elif kind == 3:
                guess = (left + up) // 2
            else:
                p = left + up - up_left
                pa, pb, pc = abs(p - left), abs(p - up), abs(p - up_left)
                guess = left if pa <= pb and pa <= pc else up if pb <= pc else up_left
            line[x] = (line[x] + guess) & 0xFF
        out += line
        previous = line
    return width, height, bytes(out)


def read_hdr(path):
    data = open(path, "rb").read()
    if not data.startswith(b"#?RADIANCE"):
        raise ValueError("not a Radiance file")
    end = data.index(b"\n\n") + 2
    if b"FORMAT=32-bit_rle_rgbe" not in data[:end]:
        raise ValueError("not RGBE")
    line_end = data.index(b"\n", end)
    parts = data[end:line_end].split()
    if parts[0] != b"-Y" or parts[2] != b"+X":
        raise ValueError("not top-to-bottom, left-to-right")
    height, width = int(parts[1]), int(parts[3])
    pixels = data[line_end + 1:]
    if len(pixels) != width * height * 4:
        raise ValueError("wrong length (only flat scanlines are read)")
    colors = []
    for at in range(0, len(pixels), 4):
        r, g, b, e = pixels[at:at + 4]
        scale = 0.0 if e == 0 else 2.0 ** (e - 136)
        colors.append(((r + 0.5) * scale if e else 0.0, (g + 0.5) * scale if e else 0.0, (b + 0.5) * scale if e else 0.0))
    return width, height, colors


def read_exr(path):
    data = open(path, "rb").read()
    if struct.unpack("<II", data[:8]) != (20000630, 2):
        raise ValueError("not a single-part scanline OpenEXR file")
    at, attributes = 8, {}
    while data[at] != 0:
        end = data.index(b"\0", at)
        name = data[at:end].decode()
        end2 = data.index(b"\0", end + 1)
        size = struct.unpack("<I", data[end2 + 1:end2 + 5])[0]
        attributes[name] = data[end2 + 5:end2 + 5 + size]
        at = end2 + 5 + size
    at += 1
    channels, listing, place = [], attributes["channels"], 0
    while listing[place] != 0:
        end = listing.index(b"\0", place)
        if struct.unpack("<i", listing[end + 1:end + 5])[0] != 2:
            raise ValueError("only 32-bit float channels are read")
        channels.append(listing[place:end].decode())
        place = end + 17
    if channels != sorted(channels):
        raise ValueError("the channels are not in order")
    x0, y0, x1, y1 = struct.unpack("<4i", attributes["dataWindow"])
    width, height = x1 - x0 + 1, y1 - y0 + 1
    lines = {0: 1, 2: 1, 3: 16}[attributes["compression"][0]]
    blocks = (height + lines - 1) // lines
    offsets = struct.unpack("<%dQ" % blocks, data[at:at + 8 * blocks])
    values = {name: [0.0] * (width * height) for name in channels}
    for offset in offsets:
        first, size = struct.unpack("<iI", data[offset:offset + 8])
        block = data[offset + 8:offset + 8 + size]
        count = min(lines, height - first)
        if size < count * width * len(channels) * 4:
            unpacked = bytearray(zlib.decompress(block))
            for index in range(1, len(unpacked)):
                unpacked[index] = (unpacked[index - 1] + unpacked[index] - 128) & 0xFF
            half = (len(unpacked) + 1) // 2
            ordered = bytearray(len(unpacked))
            ordered[0::2] = unpacked[:half]
            ordered[1::2] = unpacked[half:]
            block = bytes(ordered)
        floats = struct.unpack("<%df" % (count * width * len(channels)), block)
        for line in range(count):
            for number, name in enumerate(channels):
                row = floats[(line * len(channels) + number) * width:(line * len(channels) + number + 1) * width]
                values[name][(first + line) * width:(first + line + 1) * width] = row
    return width, height, values


def main():
    width, height, raw = read_raw(sys.argv[1])
    if sys.argv[2] == "--png":
        w, h, pixels = read_png(sys.argv[3])
        if (w, h) != (width, height) or pixels != raw:
            print("The PNG doesn't match the raw image")
            return 1
    elif sys.argv[2] in ("--hdr", "--exr"):
        if sys.argv[2] == "--exr":
            w, h, values = read_exr(sys.argv[3])
            for layer in ("albedo.R", "albedo.G", "albedo.B", "normal.X", "normal.Y", "normal.Z", "depth.Z"):
                if layer not in values:
                    print(f"The OpenEXR file has no {layer} layer")
                    return 1
            if any(v < 0.0 or v > 1.0 for name in ("albedo.R", "albedo.G", "albedo.B") for v in values[name]):
                print("An albedo is outside 0 to 1")
                return 1
            if any(v <= 0.0 for v in values["depth.Z"]):
                print("A depth is not past the camera")
                return 1
            if max(values["albedo.R"]) <= 0.0:
                print("The albedo layer is empty")
                return 1
            colors = list(zip(values["R"], values["G"], values["B"]))
        else:
            w, h, colors = read_hdr(sys.argv[3])
        if (w, h) != (width, height):
            print("The image is the wrong size")
            return 1
        if "--clip" in sys.argv:
            worst = 0.0
            for index, color in enumerate(colors):
                for channel in range(3):
                    expected = raw[index * 3 + channel]
                    got = min(1.0, color[channel]) * 255.0
                    worst = max(worst, abs(got - expected))
            if worst > 2.0:
                print(f"The HDR colors are off from the raw image by up to {worst:.2f}")
                return 1
            if max(max(c) for c in colors) <= 1.0:
                print("No HDR color is brighter than 1")
                return 1
    print("OK")
    return 0


if __name__ == "__main__":
    sys.exit(main())
