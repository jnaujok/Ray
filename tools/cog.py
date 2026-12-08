#!/usr/bin/env python3
"""Windowed reading of tiled, compressed GeoTIFFs (cloud-optimized GeoTIFFs), for Ray's tools.

USGS 3DEP elevation models and NAIP aerial imagery are hundreds of megabytes each, tiled and
compressed (LZW or Deflate, with horizontal or floating-point prediction). A `GeoTiff` reads only
the tiles a window needs, so a few square kilometers come out of a whole 1x1 degree model in
seconds, and knows where its pixels are on the Earth: geographic (latitude and longitude, NAD83 or
WGS84) or UTM (any zone, north or south). Only the Python standard library and numpy are used.

    from cog import GeoTiff
    t = GeoTiff('USGS_13_n40w107.tif')
    rows, cols = t.to_pixel(lat, lon)            # numpy arrays or floats
    block, r0, c0 = t.window(rmin, rmax, cmin, cmax)   # [rows, cols, bands], first pixel's place
"""
import math
import struct
import zlib

import numpy as np

TIFF_TYPES = {1: ('B', 1), 2: ('s', 1), 3: ('H', 2), 4: ('I', 4), 6: ('b', 1), 8: ('h', 2), 9: ('i', 4),
              11: ('f', 4), 12: ('d', 8), 16: ('Q', 8), 17: ('q', 8)}

# GRS80 (NAD83) and WGS84 differ by 0.1 mm in the semi-minor axis: one ellipsoid serves both.
EARTH_A = 6378137.0
EARTH_F = 1.0 / 298.257222101
EARTH_E2 = EARTH_F * (2.0 - EARTH_F)
EARTH_RADIUS = 6371008.8


def lzw_decode(data):
    """TIFF's LZW (MSB-first codes, 9 to 12 bits, 256 clear, 257 end, early change)."""
    out = bytearray()
    table = [bytes([i]) for i in range(256)] + [b'', b'']
    bits, buffer, nbits, width = 0, 0, 0, 9
    previous = None
    pos, n = 0, len(data)
    while True:
        while nbits < width:
            if pos >= n:
                return bytes(out)
            buffer = ((buffer << 8) | data[pos]) & 0xffffff
            pos += 1
            nbits += 8
        nbits -= width
        code = (buffer >> nbits) & ((1 << width) - 1)
        if code == 256:
            table = table[:258]
            width = 9
            previous = None
            continue
        if code == 257:
            break
        if previous is None:
            entry = table[code]
            out += entry
            previous = entry
            continue
        if code < len(table):
            entry = table[code]
            table.append(previous + entry[:1])
        else:
            entry = previous + previous[:1]
            table.append(entry)
        out += entry
        previous = entry
        # Early change: the width grows one code before the table fills it.
        if len(table) + 1 >= (1 << width) and width < 12:
            width += 1
    return bytes(out)


def utm_forward(lat, lon, zone, south=False):
    """Latitude and longitude (degrees, GRS80) to UTM easting and northing (meters); arrays welcome.
    Krueger's series to the 6th order (Karney 2011), good to well under a millimeter in a zone."""
    lat = np.radians(np.asarray(lat, dtype=np.float64))
    lon = np.asarray(lon, dtype=np.float64)
    lon0 = math.radians(-183.0 + 6.0 * zone)
    n = EARTH_F / (2.0 - EARTH_F)
    A = EARTH_A / (1.0 + n) * (1.0 + n * n / 4.0 + n ** 4 / 64.0 + n ** 6 / 256.0)
    alpha = [n / 2 - 2 * n ** 2 / 3 + 5 * n ** 3 / 16 + 41 * n ** 4 / 180 - 127 * n ** 5 / 288 + 7891 * n ** 6 / 37800,
             13 * n ** 2 / 48 - 3 * n ** 3 / 5 + 557 * n ** 4 / 1440 + 281 * n ** 5 / 630 - 1983433 * n ** 6 / 1935360,
             61 * n ** 3 / 240 - 103 * n ** 4 / 140 + 15061 * n ** 5 / 26880 + 167603 * n ** 6 / 181440,
             49561 * n ** 4 / 161280 - 179 * n ** 5 / 168 + 6601661 * n ** 6 / 7257600,
             34729 * n ** 5 / 80640 - 3418889 * n ** 6 / 1995840,
             212378941 * n ** 6 / 319334400]
    e = math.sqrt(EARTH_E2)
    t = np.sinh(np.arctanh(np.sin(lat)) - e * np.arctanh(e * np.sin(lat)))
    dl = np.radians(lon) - lon0
    xi = np.arctan2(t, np.cos(dl))
    eta = np.arctanh(np.sin(dl) / np.sqrt(1.0 + t * t))
    x, y = eta.copy(), xi.copy()
    for j, a in enumerate(alpha, start=1):
        x = x + a * np.cos(2 * j * xi) * np.sinh(2 * j * eta)
        y = y + a * np.sin(2 * j * xi) * np.cosh(2 * j * eta)
    k0 = 0.9996
    return 500000.0 + k0 * A * x, (10000000.0 if south else 0.0) + k0 * A * y


def local_to_latlon(lat0, lon0, east, north):
    """Meters east and north of (lat0, lon0) on the ellipsoid to latitude and longitude: the
    ellipsoid's radii of curvature there, enough for the tens of kilometers of a landscape."""
    s = math.sin(math.radians(lat0))
    w = math.sqrt(1.0 - EARTH_E2 * s * s)
    meridian = EARTH_A * (1.0 - EARTH_E2) / w ** 3
    normal = EARTH_A / w
    lat = lat0 + np.degrees(np.asarray(north, dtype=np.float64) / meridian)
    lon = lon0 + np.degrees(np.asarray(east, dtype=np.float64) / (normal * math.cos(math.radians(lat0))))
    return lat, lon


class GeoTiff:
    def __init__(self, path):
        self.path = path
        self.file = open(path, 'rb')
        head = self.file.read(16)
        self.order = {b'II': '<', b'MM': '>'}.get(head[:2])
        if self.order is None:
            raise SystemExit('%s: not a TIFF file' % path)
        version = struct.unpack(self.order + 'H', head[2:4])[0]
        if version == 43:
            raise SystemExit('%s: BigTIFF is not supported' % path)
        if version != 42:
            raise SystemExit('%s: not a TIFF file' % path)
        offset = struct.unpack(self.order + 'I', head[4:8])[0]
        self.tags = self._ifd(offset)
        t = self.tags
        self.width, self.height = t[256][0], t[257][0]
        self.bands = t.get(277, [1])[0]
        self.bits = t.get(258, [8])[0]
        self.sample_format = t.get(339, [1])[0]
        self.compression = t.get(259, [1])[0]
        self.predictor = t.get(317, [1])[0]
        self.planar = t.get(284, [1])[0]
        if self.compression not in (1, 5, 8, 32946):
            raise SystemExit('%s: compression %d is not supported (only none, LZW and Deflate)' % (path, self.compression))
        if self.planar != 1 and self.bands > 1:
            raise SystemExit('%s: separate band planes are not supported' % path)
        kind = {(3, 32): 'f4', (3, 64): 'f8', (2, 16): 'i2', (1, 16): 'u2', (2, 32): 'i4', (1, 8): 'u1', (1, 32): 'u4'}.get(
            (self.sample_format, self.bits))
        if kind is None:
            raise SystemExit('%s: %d-bit samples of format %d are not supported' % (path, self.bits, self.sample_format))
        self.dtype = np.dtype(kind).newbyteorder(self.order)
        if 322 in t:
            self.tile_w, self.tile_h = t[322][0], t[323][0]
            self.offsets, self.counts = t[324], t[325]
        else:   # strips: tiles as wide as the image
            self.tile_w, self.tile_h = self.width, t.get(278, [self.height])[0]
            self.offsets, self.counts = t[273], t[279]
        self.across = (self.width + self.tile_w - 1) // self.tile_w
        self.nodata = None
        if 42113 in t:
            try:
                self.nodata = float(bytes(t[42113]).decode().strip('\x00 '))
            except ValueError:
                pass
        self._georeference()

    def _ifd(self, offset):
        f, o = self.file, self.order
        f.seek(offset)
        count = struct.unpack(o + 'H', f.read(2))[0]
        entries = [struct.unpack(o + 'HHI4s', f.read(12)) for _ in range(count)]
        tags = {}
        for tag, kind, n, value in entries:
            fmt, size = TIFF_TYPES.get(kind, ('B', 1))
            if n * size <= 4:
                raw = value
            else:
                f.seek(struct.unpack(o + 'I', value)[0])
                raw = f.read(n * size)
            tags[tag] = raw[:n] if fmt == 's' else list(struct.unpack(o + fmt * n, raw[:n * size]))
        return tags

    def _georeference(self):
        t = self.tags
        if 33550 not in t or 33922 not in t:
            raise SystemExit('%s: no GeoTIFF pixel scale and tie point' % self.path)
        self.scale_x, self.scale_y = t[33550][0], t[33550][1]
        tie = t[33922]
        self.origin_x = tie[3] - tie[0] * self.scale_x      # model coordinates of pixel (0, 0)'s corner
        self.origin_y = tie[4] + tie[1] * self.scale_y
        keys = {}
        if 34735 in t:
            g = t[34735]
            doubles = t.get(34736, [])
            for k in range(g[3]):
                key, loc, n, val = g[4 + 4 * k:8 + 4 * k]
                keys[key] = doubles[val] if loc == 34736 else val
        self.keys = keys
        # PixelIsPoint (1025 = 2) moves the tie point to the pixel's center.
        if keys.get(1025) == 2:
            self.origin_x -= 0.5 * self.scale_x
            self.origin_y += 0.5 * self.scale_y
        if keys.get(1024) == 2:
            self.kind = 'geographic'
        elif keys.get(1024) == 1:
            code = keys.get(3072, 0)
            if 26901 <= code <= 26923:          # NAD83 / UTM zone N
                self.kind, self.zone, self.south = 'utm', code - 26900, False
            elif 32601 <= code <= 32660:        # WGS84 / UTM north
                self.kind, self.zone, self.south = 'utm', code - 32600, False
            elif 32701 <= code <= 32760:        # WGS84 / UTM south
                self.kind, self.zone, self.south = 'utm', code - 32700, True
            else:
                raise SystemExit('%s: projection %d is not supported (geographic or UTM only)' % (self.path, code))
        else:
            raise SystemExit('%s: no GeoTIFF model type' % self.path)

    def to_pixel(self, lat, lon):
        """Latitude and longitude (degrees) to fractional (row, column), pixel centers on integers."""
        if self.kind == 'geographic':
            x, y = np.asarray(lon, dtype=np.float64), np.asarray(lat, dtype=np.float64)
        else:
            x, y = utm_forward(lat, lon, self.zone, self.south)
        return (self.origin_y - y) / self.scale_y - 0.5, (x - self.origin_x) / self.scale_x - 0.5

    def ground_spacing(self, lat):
        """About how many meters apart neighboring pixels are on the ground at a latitude."""
        if self.kind == 'geographic':
            return EARTH_RADIUS * math.radians(self.scale_y)
        return self.scale_x / 0.9996

    def tile(self, index):
        self.file.seek(self.offsets[index])
        raw = self.file.read(self.counts[index])
        if self.compression == 5:
            raw = lzw_decode(raw)
        elif self.compression in (8, 32946):
            raw = zlib.decompress(raw)
        rows = self.tile_h
        if 322 not in self.tags:
            rows = min(self.tile_h, self.height - (index // self.across) * self.tile_h)
        itemsize = self.dtype.itemsize
        per_row = self.tile_w * self.bands * itemsize
        buf = np.frombuffer(raw, dtype=np.uint8, count=rows * per_row).reshape(rows, per_row)
        if self.predictor == 3:
            # Floating-point prediction: bytes differenced along the row, then stored one byte
            # plane after another, most significant first.
            buf = np.cumsum(buf, axis=1, dtype=np.uint8)
            planes = buf.reshape(rows, itemsize, self.tile_w * self.bands)
            planes = planes.transpose(0, 2, 1)        # [row, sample, byte], big-endian order
            value = np.ascontiguousarray(planes).view(np.dtype(self.dtype.str.lstrip('<>=|')).newbyteorder('>'))
            return value.reshape(rows, self.tile_w, self.bands).astype(self.dtype.newbyteorder('='))
        value = buf.view(self.dtype).reshape(rows, self.tile_w, self.bands)
        if self.predictor == 2:
            # Horizontal differencing works on the samples' bits as unsigned integers (as
            # libtiff does), floats included: summing the floats themselves gives garbage.
            bits = value.view(value.dtype.str[0] + 'u%d' % itemsize)
            value = np.cumsum(bits, axis=1, dtype=bits.dtype).view(value.dtype)
        return value.astype(self.dtype.newbyteorder('='))

    def window(self, r0, r1, c0, c1):
        """Pixels [r0, r1) x [c0, c1) (clipped to the image) as float64 [rows, cols, bands], with
        no-data as NaN, and the clipped (r0, c0)."""
        r0, c0 = max(0, int(r0)), max(0, int(c0))
        r1, c1 = min(self.height, int(r1)), min(self.width, int(c1))
        out = np.full((max(0, r1 - r0), max(0, c1 - c0), self.bands), np.nan)
        if r1 <= r0 or c1 <= c0:
            return out, r0, c0
        for tr in range(r0 // self.tile_h, (r1 - 1) // self.tile_h + 1):
            for tc in range(c0 // self.tile_w, (c1 - 1) // self.tile_w + 1):
                block = self.tile(tr * self.across + tc).astype(np.float64)
                br, bc = tr * self.tile_h, tc * self.tile_w
                ra, rb = max(r0, br), min(r1, br + block.shape[0])
                ca, cb = max(c0, bc), min(c1, bc + self.tile_w, self.width)
                out[ra - r0:rb - r0, ca - c0:cb - c0] = block[ra - br:rb - br, ca - bc:cb - bc]
        if self.nodata is not None:
            out[out == self.nodata] = np.nan
        if self.sample_format == 3:
            out[out < -1e30] = np.nan
        return out, r0, c0

    def sample(self, lat, lon, band=0, margin=2):
        """Bilinear samples at latitude and longitude arrays (NaN off the image or on no-data); every
        band, as a last axis, when band is None."""
        rows, cols = self.to_pixel(lat, lon)
        rows, cols = np.atleast_1d(rows), np.atleast_1d(cols)
        ok = np.isfinite(rows) & np.isfinite(cols)
        if not ok.any():
            return np.full(rows.shape + (() if band is not None else (self.bands,)), np.nan)
        rmin, rmax = int(np.floor(rows[ok].min())) - margin, int(np.ceil(rows[ok].max())) + margin + 1
        cmin, cmax = int(np.floor(cols[ok].min())) - margin, int(np.ceil(cols[ok].max())) + margin + 1
        block, br, bc = self.window(rmin, rmax, cmin, cmax)
        if band is None:
            return np.stack([bilinear(block[:, :, k], rows - br, cols - bc) for k in range(self.bands)], axis=-1)
        return bilinear(block[:, :, band], rows - br, cols - bc)


def bilinear(image, rows, cols):
    """Bilinear interpolation in a 2-D array at fractional rows and columns; NaN outside it."""
    h, w = image.shape
    if h < 2 or w < 2:
        return np.full(np.shape(rows), np.nan)
    r0 = np.clip(np.floor(rows).astype(np.int64), 0, h - 2)
    c0 = np.clip(np.floor(cols).astype(np.int64), 0, w - 2)
    fr, fc = rows - r0, cols - c0
    v = (image[r0, c0] * (1 - fr) * (1 - fc) + image[r0, c0 + 1] * (1 - fr) * fc +
         image[r0 + 1, c0] * fr * (1 - fc) + image[r0 + 1, c0 + 1] * fr * fc)
    off = (rows < 0) | (rows > h - 1) | (cols < 0) | (cols > w - 1)
    return np.where(off, np.nan, v)
