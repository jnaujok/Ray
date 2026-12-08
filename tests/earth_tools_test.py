#!/usr/bin/env python3
"""Checks tools/cog.py (the GeoTIFF reader), tools/make_tree.py (the tree grower) and
tools/make_sky_hdr.py (the daylight sky) on synthetic data: no downloads. Exits 77 (skipped) when numpy isn't installed."""
import math
import os
import struct
import sys
import tempfile
import zlib

try:
    import numpy as np
except ImportError:
    print('numpy is not installed: skipped')
    sys.exit(77)

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools'))
import cog  # noqa: E402
import make_tree  # noqa: E402
import subprocess  # noqa: E402

failures = []


def check(ok, what):
    print(('ok    ' if ok else 'FAIL  ') + what)
    if not ok:
        failures.append(what)


def lzw_encode(data):
    """A plain TIFF LZW encoder (MSB-first, early change), to round-trip the decoder."""
    table = {bytes([i]): i for i in range(256)}
    nxt, width = 258, 9
    out, buf, nbits = bytearray(), 0, 0

    def put(code):
        nonlocal buf, nbits
        buf = (buf << width) | code
        nbits += width
        while nbits >= 8:
            nbits -= 8
            out.append((buf >> nbits) & 0xff)

    put(256)
    w = b''
    for byte in data:
        wc = w + bytes([byte])
        if wc in table:
            w = wc
            continue
        put(table[w])
        table[wc] = nxt
        nxt += 1
        if nxt >= (1 << width) and width < 12:   # early change, as the decoder counts it
            width += 1
        if nxt >= 4094:
            put(256)
            table = {bytes([i]): i for i in range(256)}
            nxt, width = 258, 9
        w = bytes([byte])
    if w:
        put(table[w])
    put(257)
    if nbits:
        out.append((buf << (8 - nbits)) & 0xff)
    return bytes(out)


def write_tiff(path, image, predictor, epsg, tie, scale, tile=16):
    """A little-endian tiled GeoTIFF of one band, Deflate-compressed with the given predictor."""
    rows, cols = image.shape
    is_float = image.dtype.kind == 'f'
    across, down = -(-cols // tile), -(-rows // tile)
    tiles = []
    for ty in range(down):
        for tx in range(across):
            block = np.zeros((tile, tile), dtype=image.dtype)
            part = image[ty * tile:(ty + 1) * tile, tx * tile:(tx + 1) * tile]
            block[:part.shape[0], :part.shape[1]] = part
            if predictor == 2:
                bits = block.view('<u%d' % image.dtype.itemsize)
                bits = np.concatenate([bits[:, :1], np.diff(bits, axis=1)], axis=1).astype(bits.dtype)
                raw = bits.tobytes()
            elif predictor == 3:
                planes = block.astype('>f4').view(np.uint8).reshape(tile, tile, 4).transpose(0, 2, 1)
                planes = np.ascontiguousarray(planes).reshape(tile, tile * 4)
                raw = np.concatenate([planes[:, :1], np.diff(planes, axis=1)], axis=1).astype(np.uint8).tobytes()
            else:
                raw = block.astype('<' + image.dtype.str[1:]).tobytes()
            tiles.append(zlib.compress(raw))
    entries = []

    def tag(code, kind, values):
        entries.append((code, kind, values))

    tag(256, 3, [cols])
    tag(257, 3, [rows])
    tag(258, 3, [image.dtype.itemsize * 8])
    tag(259, 3, [8])
    tag(262, 3, [1])
    tag(277, 3, [1])
    tag(317, 3, [predictor])
    tag(322, 3, [tile])
    tag(323, 3, [tile])
    tag(339, 3, [3 if is_float else 1])
    tag(33550, 12, [scale, scale, 0.0])
    tag(33922, 12, [0.0, 0.0, 0.0, tie[0], tie[1], 0.0])
    if epsg == 4269:
        tag(34735, 3, [1, 1, 0, 2, 1024, 0, 1, 2, 2048, 0, 1, 4269])
    else:
        tag(34735, 3, [1, 1, 0, 2, 1024, 0, 1, 1, 3072, 0, 1, epsg])
    # Layout: header, tiles, then the IFD and its out-of-line values.
    data = bytearray(b'II*\0\0\0\0\0')
    offsets = []
    for t in tiles:
        offsets.append(len(data))
        data += t
    tag(324, 4, offsets)
    tag(325, 4, [len(t) for t in tiles])
    entries.sort()
    ifd = len(data) + (len(data) % 2)
    data += b'\0' * (ifd - len(data))
    extra = ifd + 2 + 12 * len(entries) + 4
    body, blobs = bytearray(struct.pack('<H', len(entries))), bytearray()
    fmt = {3: 'H', 4: 'I', 12: 'd'}
    for code, kind, values in entries:
        raw = struct.pack('<' + fmt[kind] * len(values), *values)
        if len(raw) <= 4:
            body += struct.pack('<HHI', code, kind, len(values)) + raw.ljust(4, b'\0')
        else:
            body += struct.pack('<HHII', code, kind, len(values), extra + len(blobs))
            blobs += raw
            blobs += b'\0' * (len(blobs) % 2)
    body += b'\0\0\0\0'
    data += body + blobs
    data[4:8] = struct.pack('<I', ifd)
    with open(path, 'wb') as f:
        f.write(data)


def test_lzw():
    rng = np.random.default_rng(5)
    for n, what in ((300, 'short'), (40000, 'long enough to reset the table')):
        data = bytes(rng.integers(0, 6, n).astype(np.uint8))
        check(cog.lzw_decode(lzw_encode(data)) == data, 'LZW round trip, %s (%d bytes)' % (what, n))


def test_utm():
    # On a zone's central meridian the easting is 500 km, and the northing at 40 N is the
    # meridian arc times 0.9996: 4,427,757.2 m.
    e, n = cog.utm_forward(40.0, -105.0, 13)
    check(abs(e - 500000.0) < 0.01 and abs(n - 4427757.2) < 0.5, 'UTM on the central meridian (%.2f, %.2f)' % (e, n))
    # Points either side are symmetric about the central meridian.
    e1, n1 = cog.utm_forward(39.1, -106.9, 13)
    e2, n2 = cog.utm_forward(39.1, -103.1, 13)
    check(abs((e1 - 500000.0) + (e2 - 500000.0)) < 1e-6 and abs(n1 - n2) < 1e-6, 'UTM symmetric about the meridian')
    lat, lon = cog.local_to_latlon(39.0, -106.0, 1000.0, 1000.0)
    check(abs((lat - 39.0) * 111030.0 - 1000.0) < 5.0 and abs((lon + 106.0) * 86500.0 - 1000.0) < 10.0,
          'meters east and north to latitude and longitude')


def test_tiffs(folder):
    rows, cols = 40, 52
    y, x = np.mgrid[0:rows, 0:cols]
    heights = (2900.0 + 3.25 * x - 1.5 * y + 0.01 * x * y).astype(np.float32)
    for predictor in (1, 2, 3):
        path = os.path.join(folder, 'utm_p%d.tif' % predictor)
        write_tiff(path, heights, predictor, 26913, (330000.0, 4330000.0), 1.0)
        t = cog.GeoTiff(path)
        block, r0, c0 = t.window(0, rows, 0, cols)
        check(t.kind == 'utm' and t.zone == 13, 'UTM zone 13 read from EPSG 26913')
        check(np.array_equal(block[:, :, 0], heights.astype(np.float64)),
              'float32 tiles, predictor %d, read back exactly' % predictor)
    counts = (np.arange(rows * cols).reshape(rows, cols) * 37 % 251).astype(np.uint8)
    path = os.path.join(folder, 'bytes_p2.tif')
    write_tiff(path, counts, 2, 26913, (330000.0, 4330000.0), 1.0)
    block, _, _ = cog.GeoTiff(path).window(0, rows, 0, cols)
    check(np.array_equal(block[:, :, 0], counts.astype(np.float64)), 'byte tiles, predictor 2, read back exactly')
    # Geographic: a pixel's place on the Earth.
    path = os.path.join(folder, 'geo.tif')
    write_tiff(path, heights, 3, 4269, (-107.0, 40.0), 1.0 / 3600.0)
    t = cog.GeoTiff(path)
    r, c = t.to_pixel(40.0 - 10.5 / 3600.0, -107.0 + 20.5 / 3600.0)
    check(abs(float(r) - 10.0) < 1e-6 and abs(float(c) - 20.0) < 1e-6, 'geographic pixel centers (%.4f, %.4f)' % (r, c))
    value = t.sample(np.array([40.0 - 10.5 / 3600.0]), np.array([-107.0 + 20.5 / 3600.0]))[0]
    check(abs(value - float(heights[10, 20])) < 1e-3, 'sampling a pixel center gives its height')


def test_trees():
    for species in sorted(make_tree.SPECIES):
        parts = make_tree.Tree(species, 3).grow()
        wood, crown = parts[0], parts[1]
        top = max(p[0][:, 1].max() for p in parts if p is not None)
        # A grass tuft is all blades, with only a stub of wood.
        ok = wood is not None and crown is not None and len(crown[2]) > 100
        ok = ok and (len(wood[2]) > 100 or species == 'grass')
        ok = ok and abs(top - 1.0) < 1e-6 and min(p[0][:, 1].min() for p in parts if p is not None) > -0.2
        ok = ok and all(np.isfinite(p[1]).all() for p in parts if p is not None)
        check(ok, '%s grows a trunk and a crown, 1 tall (%d + %d triangles)' % (species, len(wood[2]), len(crown[2])))
    a, b = make_tree.Tree('aspen', 9).grow(), make_tree.Tree('aspen', 9).grow()
    check(all(np.array_equal(x[0], y[0]) for x, y in zip(a, b) if x is not None), 'the same seed grows the same tree')
    # The aspen keeps its lower trunk bare: no leaves below 40% of its height.
    crown = make_tree.Tree('aspen', 4).grow()[1]
    check(crown[0][:, 1].min() > 0.4, 'the aspen has no leaves on its lower trunk (lowest %.2f)' % crown[0][:, 1].min())
    # The blue spruce keeps branches nearly to the ground, and its new growth is its own mesh.
    parts = make_tree.Tree('blue_spruce', 4).grow()
    check(parts[2] is not None and parts[1][0][:, 1].min() < 0.15 if parts[1] is not None else False,
          'the blue spruce is branched to the ground and has blue tips')


def read_hdr(path):
    """Run-length encoded Radiance RGBE to linear float rows."""
    d = open(path, 'rb').read()
    i = d.index(b'\n\n') + 2
    j = d.index(b'\n', i)
    parts = d[i:j].split()
    h, w = int(parts[1]), int(parts[3])
    p = j + 1
    img = np.zeros((h, w, 4), np.uint8)
    for r in range(h):
        p += 4
        for c in range(4):
            x = 0
            while x < w:
                n = d[p]
                p += 1
                if n > 128:
                    n -= 128
                    img[r, x:x + n, c] = d[p]
                    p += 1
                else:
                    img[r, x:x + n, c] = np.frombuffer(d[p:p + n], np.uint8)
                    p += n
                x += n
    return img[..., :3] * np.exp2(img[..., 3:4].astype(float) - 136)


def test_sky(folder):
    path = os.path.join(folder, 'sky.hdr')
    tools = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'tools')
    subprocess.run([sys.executable, '-I', os.path.join(tools, 'make_sky_hdr.py'), '--sun', '90', '30',
                    '--size', '720', '--out', path], check=True, stdout=subprocess.DEVNULL)
    sky = read_hdr(path)
    h, w, _ = sky.shape
    r, c = np.unravel_index(np.argmax(sky.sum(axis=2)), (h, w))
    el = 90.0 - (r + 0.5) * 180.0 / h
    az = ((c + 0.5) / w - 0.5) * 360.0
    check(w == 2 * h and abs(el - 30.0) < 0.5 and abs(az - 90.0) < 0.5,
          'the sky\'s sun is where it was put (azimuth %.2f, %.2f up)' % (az, el))
    zenith, horizon = sky[1].mean(axis=0), sky[h // 2 - 2].mean(axis=0)
    check(zenith[2] > zenith[0] * 1.5 and horizon.sum() > zenith.sum(),
          'the sky is bluest overhead and brightest toward the horizon')


def main():
    test_lzw()
    test_utm()
    with tempfile.TemporaryDirectory() as folder:
        test_tiffs(folder)
        test_sky(folder)
    test_trees()
    if failures:
        print('%d failed' % len(failures))
        sys.exit(1)
    print('all passed')


if __name__ == '__main__':
    main()
