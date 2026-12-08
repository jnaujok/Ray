#!/usr/bin/env python3
"""Terrain meshes of real places on Earth from USGS 3DEP elevation models, for Ray.

    earth_terrain.py --dem FILE [--dem FILE ...] --center LAT LON --radius METERS --spacing METERS
                     --out MESH.glb [--inner METERS] [--sector AZIMUTH HALFWIDTH] [--curvature]
                     [--datum METERS] [--uv-extent METERS] [--sample LAT LON ...]

Each --dem is a GeoTIFF elevation model in meters: geographic (the 1/3 and 1 arc-second
products, NAD83) or UTM (the 1 m products), tiled and LZW- or Deflate-compressed as USGS
publishes them, read a window at a time by tools/cog.py. A point takes its height from the first
--dem that has it, so list the finest first: 1 m tiles near the camera, a 1/3 arc-second tile
(about 10 m) for the mountains behind.

The mesh is in Ray's scene axes with its origin at --center: x east, y up, z north, in meters,
heights relative to --datum (by default the elevation at the center, so a camera at the center
stands at y = 0 plus its height). Points on a square grid --spacing apart within --radius (and
outside --inner, so a fine inner patch and a coarse outer ring can be two meshes that overlap a
little), and inside --sector (degrees east of north, plus or minus a half width) when given,
become vertices, and each cell whose four corners are in becomes two triangles. With
--curvature, points drop by d^2 / 2R for distance d, R the Earth's radius over 1 - 0.13 for the
air's usual refraction, as surveyors reckon it (a peak 5 km off sits 1.7 m lower). --uv-extent
METERS adds texture coordinates mapping the square +-METERS about the center onto an image,
north up, as tools/earth_ortho.py writes.

--sample prints the elevation and the local x, y, z at points (where a camera or a lake is).
Only the Python standard library and numpy are used.
"""
import argparse
import math
import os
import sys

import numpy as np

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from cog import EARTH_RADIUS, GeoTiff, local_to_latlon  # noqa: E402
from geotiff_terrain import tessellate, write_glb  # noqa: E402

REFRACTION = 0.13


def heights_at(dems, lat, lon, chunk=512):
    """Elevations at latitude and longitude arrays [rows, cols], from the first model that has
    each point, read a band of rows at a time so a window stays small."""
    out = np.full(lat.shape, np.nan)
    for start in range(0, lat.shape[0], chunk):
        rows = slice(start, start + chunk)
        for dem in dems:
            need = np.isnan(out[rows])
            if not need.any():
                break
            values = np.full(need.shape, np.nan)
            values[need] = dem.sample(lat[rows][need], lon[rows][need])
            block = out[rows]
            block[need] = values[need]
            out[rows] = block
    return out


def azimuth_of(east, north):
    return np.degrees(np.arctan2(east, north)) % 360.0


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--dem', action='append', required=True)
    ap.add_argument('--center', nargs=2, type=float, required=True, metavar=('LAT', 'LON'))
    ap.add_argument('--radius', type=float, required=True)
    ap.add_argument('--inner', type=float, default=0.0)
    ap.add_argument('--spacing', type=float, default=10.0)
    ap.add_argument('--sector', nargs=2, type=float, metavar=('AZIMUTH', 'HALFWIDTH'))
    ap.add_argument('--curvature', action='store_true')
    ap.add_argument('--datum', type=float)
    ap.add_argument('--uv-extent', type=float, default=0.0)
    ap.add_argument('--sample', nargs=2, type=float, action='append', default=[], metavar=('LAT', 'LON'))
    ap.add_argument('--name', default='terrain')
    ap.add_argument('--out')
    args = ap.parse_args(argv)

    dems = [GeoTiff(path) for path in args.dem]
    lat0, lon0 = args.center
    center = heights_at(dems, np.array([[lat0]]), np.array([[lon0]]))[0, 0]
    datum = center if args.datum is None else args.datum
    print('elevation at the center: %.2f m; heights are relative to %.2f m' % (center, datum))
    for slat, slon in args.sample:
        h = heights_at(dems, np.array([[slat]]), np.array([[slon]]))[0, 0]
        s = math.sin(math.radians(lat0))
        w = math.sqrt(1.0 - 0.00669438 * s * s)
        north = math.radians(slat - lat0) * 6378137.0 * (1.0 - 0.00669438) / w ** 3
        east = math.radians(slon - lon0) * 6378137.0 / w * math.cos(math.radians(lat0))
        d = math.hypot(east, north)
        drop = d * d * (1.0 - REFRACTION) / (2.0 * EARTH_RADIUS) if args.curvature else 0.0
        print('%.6f, %.6f: elevation %.2f m; x %.1f, y %.2f, z %.1f (%.0f m off, azimuth %.1f)' %
              (slat, slon, h, east, h - datum - drop, north, d, azimuth_of(east, north)))
    if not args.out:
        return

    n = int(math.ceil(args.radius / args.spacing))
    axis = np.arange(-n, n + 1) * args.spacing
    east = axis
    north = axis[::-1]                      # rows run north to south, as tessellate expects
    E, N = np.meshgrid(east, north)
    keep = E * E + N * N <= (args.radius + args.spacing) ** 2
    if args.sector:
        az, half = args.sector
        off = np.abs(((azimuth_of(E, N) - az + 180.0) % 360.0) - 180.0)
        # Keep a few cells around the center whatever the sector, so the ground underfoot is there.
        keep &= (off <= half) | (E * E + N * N <= (3.0 * args.spacing) ** 2)
    if args.inner > 0:
        keep &= E * E + N * N >= (args.inner - 2.0 * args.spacing) ** 2
    lat, lon = local_to_latlon(lat0, lon0, E, N)
    heights = np.full(E.shape, np.nan)
    rows = np.where(keep.any(axis=1))[0]
    if len(rows):
        sub = slice(rows[0], rows[-1] + 1)
        h = heights_at(dems, lat[sub], lon[sub])
        h[~keep[sub]] = np.nan
        heights[sub] = h
    heights = heights - datum
    if args.curvature:
        heights -= (E * E + N * N) * (1.0 - REFRACTION) / (2.0 * EARTH_RADIUS)
    missing = int((keep & np.isnan(heights)).sum())
    if missing:
        print('%d points inside have no elevation (off every model); the mesh leaves them out' % missing)
    positions, normals, tris = tessellate(east, north, heights, args.radius + args.spacing,
                                          args.inner if args.inner > 0 else 0.0, False)
    bad = ~np.isfinite(normals).all(axis=1)      # points in no triangle
    normals[bad] = (0.0, 1.0, 0.0)
    write_glb(args.out, positions, normals, tris, args.name, args.uv_extent, gltf_axes=True)
    print('wrote %s: %d vertices, %d triangles, %.3g m apart' % (args.out, len(positions), len(tris), args.spacing))


if __name__ == '__main__':
    main()
