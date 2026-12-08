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
With --deshadow and the elevation models (--dem), the mountains' shadows are lifted out: shadowed
ground, found by its sky-blue color, takes the colors of the sunlit ground at its elevation, so the
renderer can light the ground from another sun. Pixels no image covers are left black. Only the Python standard library and numpy are used.
"""
import argparse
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


def box_blur(image, radius):
    """A box blur of the given radius in pixels (summed-area table), edges clamped."""
    if radius < 1:
        return image.copy()
    pad = np.pad(image, radius + 1, mode='edge')
    c = pad.cumsum(axis=0).cumsum(axis=1)
    k = 2 * radius + 1
    out = c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]
    return out[:image.shape[0], :image.shape[1]] / float(k * k)


def match_histogram(values, reference):
    """Maps values so their distribution matches the reference's (by rank)."""
    if len(values) == 0 or len(reference) == 0:
        return values
    quantiles = np.linspace(0.0, 100.0, 257)
    src = np.percentile(values, quantiles)
    ref = np.percentile(reference, quantiles)
    src = np.maximum.accumulate(src + np.arange(len(src)) * 1e-9)
    return np.interp(values, src, ref)


def deshadow(rgb, heights, step, bands=(3300.0, 3700.0)):
    """Lifts the mountains' shadows out of an aerial photograph, so the renderer can light the
    ground again. Shadowed ground is lit only by the blue sky: it is found by its color (bluer
    than red, or very dark) and smoothed, and in each band of elevation (forest, the band of
    willows and scree, and the snowy heights above, split at bands) its colors are mapped, channel
    by channel, onto the distribution of the sunlit ground in the same band, which holds the same
    mix of snow, rock and trees. The edges are feathered over a few pixels."""
    r, g, b = rgb[:, :, 0], rgb[:, :, 1], rgb[:, :, 2]
    lum = rgb.mean(axis=2)
    valid = rgb.sum(axis=2) > 0
    raw = valid & (((b > r * 1.08) & (lum < 200)) | (lum < 50))
    radius = max(1, int(round(12.0 / step)))
    shadow = box_blur(raw.astype(np.float64), radius) > 0.5
    soft = np.clip(box_blur(shadow.astype(np.float64), radius), 0.0, 1.0)
    h = np.where(np.isfinite(heights), heights, -1e9)
    edges = [-1e30] + list(bands) + [1e30]
    out = rgb.copy()
    for low, high in zip(edges[:-1], edges[1:]):
        band = valid & (h >= low) & (h < high)
        dark, lit = band & shadow, band & ~shadow
        if dark.sum() < 100 or lit.sum() < 100:
            continue
        for c in range(3):
            channel = out[:, :, c]
            channel[dark] = match_histogram(rgb[:, :, c][dark], rgb[:, :, c][lit])
        print('elevations %.0f to %.0f m: %.0f%% in shadow' % (max(low, -1), min(high, 9999), 100.0 * dark.sum() / band.sum()),
              file=sys.stderr)
    w = soft[:, :, None]
    return out * w + rgb * (1.0 - w)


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
                    help='lift the mountains\' shadows out of the photograph')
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
        rgb = deshadow(rgb, heights, step)
    write_png(args.out, np.clip(rgb * args.gain, 0, 255))
    print('wrote %s: %d x %d, %.3g m a pixel, %.1f%% covered' % (args.out, n, n, step, 100.0 * done.mean()))
    if args.nir:
        write_png(args.nir, np.clip(nir, 0, 255))
        print('wrote %s' % args.nir)


if __name__ == '__main__':
    main()
