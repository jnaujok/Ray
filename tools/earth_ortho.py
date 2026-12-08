#!/usr/bin/env python3
"""Ground textures from aerial imagery (NAIP), for terrain meshes made by earth_terrain.py.

    earth_ortho.py --image FILE [--image FILE ...] --center LAT LON --extent METERS --size PIXELS
                   --out TEXTURE.png [--nir NIR.png] [--gain G]

Each --image is a GeoTIFF of 8-bit bands, red, green, blue (and near-infrared, as NAIP's four-band
quads have), geographic or UTM, tiled and compressed as the USDA publishes NAIP; tools/cog.py reads
a window at a time. A pixel takes its color from the first --image that covers it, so a mosaic of
quarter quads needs only to be listed.

The texture is a square of --size pixels covering +-METERS east and north of --center, north at
the top, which is the square earth_terrain.py --uv-extent METERS maps onto a mesh. --nir writes the
near-infrared band as a grey image beside it (vegetation is bright in it, rock and water dark),
for telling trees from scree. --gain scales the colors (NAIP is exposed for the brightest ground).
With --deshadow and the elevation models (--dem), the sun's shading and the mountains' shadows
are divided out (the sun's place fitted to the photograph unless --sun gives it), so the renderer
can light the ground from another sun. Pixels no image covers are left black. Only the Python standard library and numpy are used.
"""
import argparse
import math
import os
import struct
import sys
import zlib

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cog import GeoTiff, local_to_latlon  # noqa: E402
from earth_terrain import heights_at  # noqa: E402


def write_png(path, pixels):
    """8-bit grey [h, w] or RGB [h, w, 3] as PNG."""
    pixels = np.ascontiguousarray(pixels, dtype=np.uint8)
    h, w = pixels.shape[:2]
    kind = 2 if pixels.ndim == 3 else 0
    raw = b''.join(b'\x00' + pixels[r].tobytes() for r in range(h))

    def chunk(tag, data):
        return struct.pack('>I', len(data)) + tag + data + struct.pack('>I', zlib.crc32(tag + data) & 0xffffffff)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n')
        f.write(chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, kind, 0, 0, 0)))
        f.write(chunk(b'IDAT', zlib.compress(raw, 6)))
        f.write(chunk(b'IEND', b''))


def slope_shading(heights, step, azimuth, elevation):
    """Lambert's cosine of the sun on each pixel's slope (rows north to south), and the sun's
    direction (east, north, up)."""
    dz_dn, dz_de = np.gradient(heights, step)
    dz_dn = -dz_dn
    n = np.stack([-dz_de, -dz_dn, np.ones_like(heights)], axis=-1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    az, el = math.radians(azimuth), math.radians(elevation)
    sun = np.array([math.sin(az) * math.cos(el), math.cos(az) * math.cos(el), math.sin(el)])
    return np.clip(n @ sun, 0.0, None)


def cast_shadows(heights, step, azimuth, elevation, reach=4000.0):
    """True where a pixel is in a mountain's shadow: marching toward the sun, some ground rises
    above the sun's ray from it."""
    az, el = math.radians(azimuth), math.radians(elevation)
    de, dn = math.sin(az), math.cos(az)
    rise = math.tan(el) * step
    h = np.where(np.isnan(heights), -1e9, heights)
    shadow = np.zeros(h.shape, dtype=bool)
    rows, cols = h.shape
    for k in range(1, int(reach / step) + 1):
        dr, dc = -int(round(k * dn)), int(round(k * de))      # toward the sun; rows run south
        if abs(dr) >= rows or abs(dc) >= cols:
            break
        src = h[max(0, dr):rows + min(0, dr), max(0, dc):cols + min(0, dc)]
        dst = (slice(max(0, -dr), rows + min(0, -dr)), slice(max(0, -dc), cols + min(0, -dc)))
        shadow[dst] |= src > h[dst] + k * rise
    return shadow


def deshadow(rgb, heights, step, sun):
    """Lifts the sun's shading and the mountains' shadows out of an aerial photograph, so a
    renderer can light the ground again: each channel is modeled as albedo times (direct light
    times Lambert's cosine, where not shadowed, plus sky light), the two lights fitted to the
    photograph, and the photograph divided by its light (scaled so flat sunlit ground keeps its
    color)."""
    valid = np.isfinite(heights) & (rgb.sum(axis=2) > 0)
    heights = np.where(np.isfinite(heights), heights, np.nanmean(heights))
    if sun is None:
        best = (-2.0, 0.0, 0.0)
        lum = rgb.mean(axis=2)
        for elevation in range(15, 66, 5):
            for azimuth in range(90, 271, 5):
                s = slope_shading(heights, step, azimuth, elevation)
                c = np.corrcoef(lum[valid], s[valid])[0, 1]
                if c > best[0]:
                    best = (c, azimuth, elevation)
        sun = best[1:]
        print('fitted sun: azimuth %d, elevation %d (correlation %.2f)' % (sun[0], sun[1], best[0]), file=sys.stderr)
    cosine = slope_shading(heights, step, *sun)
    lit = ~cast_shadows(heights, step, *sun)
    direct = cosine * lit
    flat = math.sin(math.radians(sun[1]))
    out = rgb.copy()
    A = np.stack([direct[valid], np.ones(int(valid.sum()))], axis=1)
    for c in range(3):
        (kd, ka), *_ = np.linalg.lstsq(A, rgb[:, :, c][valid], rcond=None)
        ka = max(ka, 0.08 * (kd * flat + ka))
        light = kd * direct + ka
        out[:, :, c] = np.where(valid, rgb[:, :, c] * (kd * flat + ka) / np.maximum(light, 1e-6), rgb[:, :, c])
        print('channel %d: sun %.1f, sky %.1f' % (c, kd, ka), file=sys.stderr)
    return out, sun


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--image', action='append', required=True)
    ap.add_argument('--center', nargs=2, type=float, required=True, metavar=('LAT', 'LON'))
    ap.add_argument('--extent', type=float, required=True)
    ap.add_argument('--size', type=int, required=True)
    ap.add_argument('--gain', type=float, default=1.0)
    ap.add_argument('--out', required=True)
    ap.add_argument('--nir')
    ap.add_argument('--dem', action='append', default=[],
                    help='elevation models (finest first) for --deshadow')
    ap.add_argument('--deshadow', action='store_true',
                    help='divide the sun\'s shading and the mountains\' shadows out of the photograph')
    ap.add_argument('--sun', nargs=2, type=float, metavar=('AZIMUTH', 'ELEVATION'),
                    help='the sun when the photograph was taken (fitted to it if not given)')
    args = ap.parse_args(argv)

    images = [GeoTiff(p) for p in args.image]
    lat0, lon0 = args.center
    n = args.size
    step = 2.0 * args.extent / n
    axis = -args.extent + (np.arange(n) + 0.5) * step
    rgb = np.zeros((n, n, 3))
    nir = np.zeros((n, n))
    done = np.zeros((n, n), dtype=bool)
    band = max(1, 4096 * 4096 // max(n, 1) // 64)
    for start in range(0, n, band):
        rows = slice(start, min(n, start + band))
        E, N = np.meshgrid(axis, -axis[rows])
        lat, lon = local_to_latlon(lat0, lon0, E, N)
        for image in images:
            need = ~done[rows]
            if not need.any():
                break
            v = np.full(need.shape + (image.bands,), np.nan)
            v[need] = image.sample(lat[need], lon[need], band=None)
            got = need & ~np.isnan(v[:, :, 0]) & (v[:, :, :3].sum(axis=2) > 0)
            for b in range(3):
                block = rgb[rows, :, b]
                block[got] = v[:, :, b][got]
                rgb[rows, :, b] = block
            if args.nir and image.bands > 3:
                block = nir[rows]
                block[got] = v[:, :, 3][got]
                nir[rows] = block
            d = done[rows]
            d |= got
            done[rows] = d
        print('rows %d to %d of %d' % (start, min(n, start + band), n), file=sys.stderr)
    if args.deshadow:
        if not args.dem:
            raise SystemExit('--deshadow needs --dem')
        dems = [GeoTiff(p) for p in args.dem]
        E, N = np.meshgrid(axis, -axis)
        lat, lon = local_to_latlon(lat0, lon0, E, N)
        heights = heights_at(dems, lat, lon)
        rgb, _ = deshadow(rgb, heights, step, tuple(args.sun) if args.sun else None)
    write_png(args.out, np.clip(rgb * args.gain, 0, 255))
    print('wrote %s: %d x %d, %.3g m a pixel, %.1f%% covered' % (args.out, n, n, step, 100.0 * done.mean()))
    if args.nir:
        write_png(args.nir, np.clip(nir, 0, 255))
        print('wrote %s' % args.nir)


if __name__ == '__main__':
    main()
