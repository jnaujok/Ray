#!/usr/bin/env python3
"""The Maroon Bells from Maroon Lake, in John Fielder's manner, from real terrain and aerial imagery.

    make_maroon_bells.py [--data models/maroon] [--size W H] [--steps terrain,ortho,trees,sky,scene]

The Maroon Bells (Maroon Peak, 4,317 m, and North Maroon Peak, 4,273 m, in Colorado's Elk
Mountains) seen across Maroon Lake (2,919 m) on an autumn morning: the classic view, which
John Fielder himself passed over for harder-to-reach places, made as he works (a 4x5 view camera,
early light, still water): a low, golden sunrise sun just clear of the ridge to the east, lighting the
snow-dusted peaks and the valley floor, bright yellow aspen groves on the slopes, and the whole
scene reflected in the still lake.

Everything comes from public data in --data (default models/maroon/, which stays out of the
repository; see tools/README.md for the downloads):
  * USGS 3DEP elevation: the 1 m tiles x33y433 (CO_SanLuisJuanMiguel_2020) and x32y433 and x32y434
    (CO_WestCentral_2019) near the lake,
    and the 1/3 arc-second tiles n40w107 and n40w108 (about 10 m) for the mountains;
  * NAIP aerial imagery of 25 September 2013 (1 m, four bands), quarter quads m_3910657 nw, sw
    and ne and m_3910764 ne and se, flown just after the season's first snow, with the aspens
    turning.

Steps (all by default, in order; each writes into --data):
  terrain  two meshes from tools/earth_terrain.py: the lake's surroundings out to 1.5 km at 2 m,
           from the 1 m lidar, and the mountains out to 10 km at 10 m, both in the camera's view
           and curving away with the Earth;
  ortho    their textures from tools/earth_ortho.py, the NAIP mosaic with the mountains' shadows
           lifted out (1 m and 4 m a pixel);
  trees    spruce and aspens planted where the 1 m texture shows them, within 1.45 km, as instances
           of five Engelmann spruce and five aspens grown by tools/make_tree.py, and grass tufts
           and shrubs on the meadow round the camera, each turned at random;
  sky      maroon_sky.hdr from tools/make_sky_hdr.py: Preetham's daylight sky for the scene's sun
           in clear mountain air, with fair-weather cumulus;
  scene    maroon_bells.ray: the camera on the north shore's meadow 1.7 m up (Fielder's 2.25 m, Adams's 3.5 m), a pinhole
           (vertical view 38 degrees), looking toward azimuth 235, the Bells
           centered; a low sunrise sun (13 degrees up at azimuth 92, where the east ridge dips)
           in gold and rose, lighting the peaks and the meadow; the HDR sky, with fair-weather cumulus,
           which lights the shade; a
           thin haze for the miles of air; the lake a still dielectric (index 1.333) that mirrors
           it all. With --camera, the same view through a real camera too:
             maroon_bells_fielder.ray: a 4x5 landscape kit like John Fielder's (he worked with a
               Linhof Technika; his lenses are not recorded): a 150 mm Plasmat (the type of the
               Apo-Sironar and Symmar) at f/32, on Fujichrome Velvia 50;
             maroon_bells_adams.ray: Ansel Adams's 8x10 view camera (a Deardorff) with his Cooke Series XV
               312 mm convertible at f/64 and the Wratten 15 (G) filter of Moonrise, Hernandez, on
               Kodak Super-XX at ASA 64, printed selenium-toned.

Scene axes: x east, y up, z north, in meters, the origin on the shore at lake level (2,919.32 m).
"""
import argparse
import json
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from cog import GeoTiff, local_to_latlon  # noqa: E402
from earth_terrain import heights_at  # noqa: E402
from make_tree import write_tree  # noqa: E402

CENTER = (39.09792, -106.94218)     # the lake's northeast shore
LAKE = 2919.32                      # Maroon Lake's surface in the lidar (hydro-flattened)
VIEW_AZIMUTH = 235.0                # the middle of the terrain and forest built
SUN = (92.0, 13.0)                  # azimuth and elevation: low and golden, just clear of the east ridge where it dips
SKY_TINT = (1.0, 0.86, 0.72)        # the sky's light warmed past the model, to match (Jeffrey)
SKY_ELEVATION = 4.5                 # the sky drawn as it is with the sun this low: darker and deeper behind the Bells (Jeffrey)
HAZE_COLOR = (0.42, 0.44, 0.56)     # the air's own light, dimmer and mauve, not midday's (0.55, 0.65, 0.82), for contrast
SUN_COLOR = (1.0, 0.56, 0.30)       # alpenglow, gold and rose: warmer than the sun's own color at 13 (G 0.82, B 0.53)
                                     # degrees: a photographer's golden hour more than the physics (Jeffrey)
FALL_ASPENS = [(255, 214, 0), (252, 226, 40), (255, 196, 12), (250, 232, 70), (255, 204, 24), (246, 168, 20)]
CAMERA_AZIMUTH = 235.0              # where the lens points: centered on the Bells (Maroon Peak 233, North Maroon 238)
CAMERA = (-30.0, 34.0)              # the tripod: meters east and north of CENTER, on the north shore's meadow
NEAR_RADIUS, NEAR_SPACING = 1500.0, 2.0
FAR_RADIUS, FAR_SPACING = 10000.0, 10.0
TREE_RADIUS = 1450.0
FAR_TREE_RADIUS = 4500.0   # beyond TREE_RADIUS, sparser trees planted from the 4 m far texture
FAR_TREE_SECTOR = 40.0     # degrees either side of the view the far trees are planted in

DEM_1M = ['USGS_1M_13_x33y433_CO_SanLuisJuanMiguel_2020_D20.tif', 'USGS_1M_13_x32y433_CO_WestCentral_2019_A19.tif',
          'USGS_1M_13_x32y434_CO_WestCentral_2019_A19.tif']
DEM_10M = ['USGS_13_n40w107_20260323.tif', 'USGS_13_n40w108_20261109.tif']
NAIP = ['m_3910657_nw_13_1_20130925.tif', 'm_3910657_sw_13_1_20130925.tif', 'm_3910657_ne_13_1_20130925.tif',
        'm_3910764_ne_13_1_20130925.tif', 'm_3910764_se_13_1_20130925.tif']


def run(args):
    print('+ ' + ' '.join(args), flush=True)
    subprocess.run([sys.executable, '-I'] + args, check=True)


def dem_args(data, files):
    out = []
    for f in files:
        out += ['--dem', os.path.join(data, f)]
    return out


def step_terrain(data, which=('near', 'far')):
    c = [str(CENTER[0]), str(CENTER[1])]
    if 'near' in which:
        run([os.path.join(HERE, 'earth_terrain.py')] + dem_args(data, DEM_1M + DEM_10M) +
            ['--center'] + c + ['--radius', str(NEAR_RADIUS), '--spacing', str(NEAR_SPACING),
             '--sector', str(VIEW_AZIMUTH), '75', '--curvature', '--datum', str(LAKE),
             '--uv-extent', str(NEAR_RADIUS), '--name', 'near', '--out', os.path.join(data, 'maroon_near.glb')])
    if 'far' in which:
        # The mountains sit a meter lower where the two meshes overlap, under the near mesh.
        run([os.path.join(HERE, 'earth_terrain.py')] + dem_args(data, DEM_10M) +
            ['--center'] + c + ['--radius', str(FAR_RADIUS), '--inner', str(NEAR_RADIUS - 100.0),
             '--spacing', str(FAR_SPACING), '--sector', str(VIEW_AZIMUTH), '50', '--curvature',
             '--datum', str(LAKE + 1.0), '--uv-extent', str(FAR_RADIUS), '--name', 'far',
             '--out', os.path.join(data, 'maroon_far.glb')])


def step_ortho(data, which=('near', 'far')):
    c = [str(CENTER[0]), str(CENTER[1])]
    images = []
    for f in NAIP:
        images += ['--image', os.path.join(data, f)]
    if 'near' in which:
        run([os.path.join(HERE, 'earth_ortho.py')] + images + dem_args(data, DEM_1M + DEM_10M) +
            ['--deshadow', '--center'] + c + ['--extent', str(NEAR_RADIUS), '--size', '3000',
                                              '--out', os.path.join(data, 'maroon_near.png'),
                                              '--nir', os.path.join(data, 'maroon_near_nir.png')])
    if 'far' in which:
        run([os.path.join(HERE, 'earth_ortho.py')] + images + dem_args(data, DEM_10M) +
            ['--deshadow', '--center'] + c + ['--extent', str(FAR_RADIUS), '--size', '5000',
                                              '--out', os.path.join(data, 'maroon_far.png')])


def read_png(path):
    """8-bit grey or RGB PNG (as earth_ortho writes them) to a numpy array."""
    import struct
    import zlib
    with open(path, 'rb') as f:
        data = f.read()
    pos, idat, width, height, kind = 8, b'', 0, 0, 0
    while pos < len(data):
        n = struct.unpack('>I', data[pos:pos + 4])[0]
        tag = data[pos + 4:pos + 8]
        body = data[pos + 8:pos + 8 + n]
        if tag == b'IHDR':
            width, height, _, kind = struct.unpack('>IIBB', body[:10])
        elif tag == b'IDAT':
            idat += body
        pos += 12 + n
    channels = 3 if kind == 2 else 1
    raw = np.frombuffer(zlib.decompress(idat), dtype=np.uint8).reshape(height, 1 + width * channels)
    if (raw[:, 0] != 0).any():
        raise SystemExit('%s: only unfiltered PNGs (as earth_ortho.py writes) are read here' % path)
    return raw[:, 1:].reshape(height, width, channels) if channels == 3 else raw[:, 1:].reshape(height, width)


# ---------------------------------------------------------------------------
# Trees.

VARIANTS = 5          # trees of each species grown from different seeds; instances pick one at random


def step_trees(data, seed=1963):
    """Spruce where the 1 m texture is dark green, aspens where it is gold or bright green (and
    the near-infrared says it's leaves), at most one a cell of 5 x 5 m, kept off the lake, the
    meadow by the camera and the rock."""
    rgb = read_png(os.path.join(data, 'maroon_near.png')).astype(np.float64)
    nir = read_png(os.path.join(data, 'maroon_near_nir.png')).astype(np.float64)
    size = rgb.shape[0]
    step = 2.0 * NEAR_RADIUS / size
    cell = 5.0
    k = int(round(cell / step))
    rng = np.random.default_rng(seed)
    dems = [GeoTiff(os.path.join(data, f)) for f in DEM_1M + DEM_10M]
    trees = []
    for row in range(0, size - k, k):
        for col in range(0, size - k, k):
            east = -NEAR_RADIUS + (col + 0.5 * k) * step
            north = NEAR_RADIUS - (row + 0.5 * k) * step
            d = math.hypot(east, north)
            # Clear ground around the tripod, so no trunk stands in front of the lens.
            if d > TREE_RADIUS or math.hypot(east - CAMERA[0], north - CAMERA[1]) < 70.0:
                continue
            az = math.degrees(math.atan2(east, north)) % 360.0
            if abs(((az - VIEW_AZIMUTH + 180.0) % 360.0) - 180.0) > 65.0:
                continue
            block = rgb[row:row + k, col:col + k].reshape(-1, 3).mean(axis=0)
            ir = nir[row:row + k, col:col + k].mean()
            r, g, b = block
            lum = block.mean()
            ndvi = (ir - r) / max(ir + r, 1.0)
            # In the photo's shadows the near-infrared is nearly black, so there the (de-shadowed)
            # color has to say it's leaves: greener than it is blue, not gray rock or snow.
            shadowed = ir < 45
            if lum > 170 or (ndvi < 0.2 and not shadowed) or (shadowed and g < b * 1.15):
                continue
            if lum < 80 and g > b:
                kind = 'spruce'             # dark conifer forest, sunlit or lifted from shadow
            elif r > g * 0.92 and g > b * 1.35 and lum > 70:
                kind = 'aspen_gold'
            elif g > r * 0.95 and lum >= 80:
                kind = 'aspen_green'
            else:
                continue
            if rng.random() > (0.8 if kind == 'spruce' else 0.9):
                continue
            east += (rng.random() - 0.5) * cell
            north += (rng.random() - 0.5) * cell
            trees.append([kind, east, north])
    trees += far_trees(data, rng)
    lat, lon = local_to_latlon(CENTER[0], CENTER[1], np.array([[t[1] for t in trees]]), np.array([[t[2] for t in trees]]))
    ground = heights_at(dems, lat, lon)[0]
    out = []
    for (kind, east, north), h in zip(trees, ground):
        if not np.isfinite(h) or h <= LAKE + 0.3:
            continue
        d2 = east * east + north * north
        # Far trees stand on the 10 m mesh, which cuts across the bumps the DEM has between its
        # posts: sink them a little more so none floats.
        sink = 0.3 if d2 < TREE_RADIUS * TREE_RADIUS else 1.5
        y = h - LAKE - d2 * (1.0 - 0.13) / (2.0 * 6371008.8) - sink
        # Heights: each species' range, times a further 25% either way, and one tree in seven a
        # young one, so a stand is not a row of clones of one size; each is also 20% wider or
        # slimmer either way (the instance's scale across).
        height = (rng.uniform(14.0, 26.0) if kind == 'spruce' else rng.uniform(9.0, 16.0))
        height *= rng.uniform(0.75, 1.25)
        if rng.random() < 1.0 / 7.0:
            height *= rng.uniform(0.35, 0.65)
        out.append({'kind': kind, 'x': round(east, 2), 'y': round(float(y), 2), 'z': round(north, 2),
                    'height': round(height, 2), 'turn': round(rng.uniform(0.0, 360.0), 1),
                    'shade': round(rng.uniform(0.8, 1.15), 3), 'variant': int(rng.integers(VARIANTS)),
                    'width': round(rng.uniform(0.8, 1.2), 3),
                    'tilt': [round(rng.uniform(-3.0, 3.0), 2), round(rng.uniform(-3.0, 3.0), 2)]})
    out += ground_cover(dems, rng)
    with open(os.path.join(data, 'maroon_trees.json'), 'w') as f:
        json.dump(out, f)
    counts = {}
    for t in out:
        counts[t['kind']] = counts.get(t['kind'], 0) + 1
    print('planted %d trees: %s' % (len(out), counts))
    for kind in PLANT_KINDS:
        for v in range(VARIANTS):
            write_tree(os.path.join(data, 'maroon_%s%d.glb' % (kind, v)), kind, seed=seed + 101 * v)


PLANT_KINDS = ('spruce', 'aspen', 'shrub', 'grass')
GLOW = {'aspen': 0.15, 'grass': 0.3}  # how much of a crown's color shows in its own shade


def far_trees(data, rng):
    """Trees beyond TREE_RADIUS, out to FAR_TREE_RADIUS within FAR_TREE_SECTOR of the view,
    one a cell of 8 x 8 m at most, from the far texture (4 m pixels, no near-infrared band, so
    the color alone says what grows there): dark green is spruce, gold or bright green aspen."""
    rgb = read_png(os.path.join(data, 'maroon_far.png'))
    size = rgb.shape[0]
    step = 2.0 * FAR_RADIUS / size
    k = max(1, int(round(8.0 / step)))
    lo = int((FAR_RADIUS - FAR_TREE_RADIUS) / step) // k * k
    hi = int((FAR_RADIUS + FAR_TREE_RADIUS) / step)
    out = []
    for row in range(lo, hi - k, k):
        north = FAR_RADIUS - (row + 0.5 * k) * step
        band = rgb[row:row + k].astype(np.float64)
        for col in range(lo, hi - k, k):
            east = -FAR_RADIUS + (col + 0.5 * k) * step
            d = math.hypot(east, north)
            if d <= TREE_RADIUS or d > FAR_TREE_RADIUS:
                continue
            az = math.degrees(math.atan2(east, north)) % 360.0
            if abs(((az - VIEW_AZIMUTH + 180.0) % 360.0) - 180.0) > FAR_TREE_SECTOR:
                continue
            r, g, b = band[:, col:col + k].reshape(-1, 3).mean(axis=0)
            lum = (r + g + b) / 3.0
            if lum > 165 or g < b * 1.12:
                continue                    # rock, snow, scree, water
            if lum < 80 and g > r:
                kind = 'spruce'
            elif r > g * 0.92 and g > b * 1.35 and lum > 70:
                kind = 'aspen_gold'
            elif g > r * 0.95 and lum >= 80:
                kind = 'aspen_green'
            else:
                continue
            if rng.random() > 0.7:
                continue
            out.append([kind, east + (rng.random() - 0.5) * 8.0, north + (rng.random() - 0.5) * 8.0])
    return out


def ground_cover(dems, rng):
    """Grass tufts every 0.3 to 0.6 m on the meadow round the tripod (out to 70 m), and shrubs on the
    lakeshore flats out to 160 m: the 1 m texture is a smear that close."""
    pts = []
    # Close in, a tuft every 0.3 m; farther out, where each is a few pixels, every 0.6 m.
    for near, far, step in ((1.5, 25.0, 0.3), (25.0, 70.0, 0.6)):
        for gx in np.arange(-far, far, step):
            for gz in np.arange(-far, far, step):
                if near < math.hypot(gx, gz) < far:
                    pts.append(('grass', CAMERA[0] + gx + rng.uniform(-step, step) / 2,
                                CAMERA[1] + gz + rng.uniform(-step, step) / 2))
    for gx in np.arange(-160.0, 160.0, 4.0):
        for gz in np.arange(-160.0, 160.0, 4.0):
            if 8.0 < math.hypot(gx, gz) < 160.0 and rng.random() < 0.3:
                pts.append(('shrub', CAMERA[0] + gx + rng.uniform(-2, 2), CAMERA[1] + gz + rng.uniform(-2, 2)))
    lat, lon = local_to_latlon(CENTER[0], CENTER[1], np.array([[p[1] for p in pts]]), np.array([[p[2] for p in pts]]))
    ground = heights_at(dems, lat, lon)[0]
    out = []
    for (kind, east, north), h in zip(pts, ground):
        # On dry land only, and the shrubs only on the flats by the water.
        if not np.isfinite(h) or h <= LAKE + 0.08 or (kind == 'shrub' and h > LAKE + 12.0):
            continue
        height = rng.uniform(0.3, 0.7) if kind == 'grass' else rng.uniform(0.7, 1.8)
        tone = ('grass_tan' if rng.random() < 0.35 else 'grass') if kind == 'grass' else \
            ('shrub_rust' if rng.random() < 0.25 else 'shrub')
        out.append({'kind': tone, 'x': round(east, 2), 'y': round(float(h - LAKE) - 0.02, 2), 'z': round(north, 2),
                    'height': round(height, 2), 'turn': round(rng.uniform(0.0, 360.0), 1),
                    'shade': round(rng.uniform(0.8, 1.15), 3), 'variant': int(rng.integers(VARIANTS)),
                    'width': round(rng.uniform(0.8, 1.2), 3),
                    'tilt': [round(rng.uniform(-3.0, 3.0), 2), round(rng.uniform(-3.0, 3.0), 2)]})
    return out


# ---------------------------------------------------------------------------
# The scene.

def srgb_to_linear(c):
    return [round(((v / 255.0 + 0.055) / 1.055) ** 2.4 if v / 255.0 > 0.04045 else v / 255.0 / 12.92, 4) for v in c]


def ground_material(texture):
    return [{"type": "diffuse", "influence": 1.0, "color": [1, 1, 1],
             "texture": {"type": "image", "file": texture, "srgb": True}}]


def leaves(color):
    return [{"type": "diffuse", "influence": 1.0, "color": color}]


# The cameras: a pinhole (the scene's own view), and the photographers'. Each view camera's
# lens and sheet set the view (a 5:4 sheet, so the image is 5:4 too); the film develops the
# image. Both are focused near the hyperfocal distance at their stop, so everything from the
# nearest grass in the frame (about 7 m away) to the peaks is sharp, as the f/64 group wanted.
CAMERAS = {
    'pinhole': {'file': 'maroon_bells.ray', 'aspect': None, 'eye': 1.7, 'camera': {"colorModel": "srgb"}},
    # Fielder raises his tripod to clear the grass and open up the lake: 2.25 m (Jeffrey).
    'fielder': {'file': 'maroon_bells_fielder.ray', 'aspect': 1.25, 'eye': 2.25, 'camera': {
        "body": "view-4x5",
        "lens": {"prescription": "plasmat-150mm", "fNumber": 32, "focusDistance": 9.0},
        "colorModel": {"type": "film", "stock": "velvia-50", "shutter": 0.0667, "fStop": "lens", "width": 120.0}}},
    # Adams worked from a platform on his car's roof, the lens 3 to 4 m up, which shows more of
    # the peaks' reflection in the lake (Jeffrey).
    'adams': {'file': 'maroon_bells_adams.ray', 'aspect': 1.25, 'eye': 3.5, 'camera': {
        "body": "view-8x10",
        "lens": {"fNumber": 64, "focusDistance": 9.0},
        "filters": [{"filter": "wratten-15"}],
        "colorModel": {"type": "film", "stock": "super-xx", "iso": 64, "shutter": 0.15, "fStop": "lens", "width": 245.0,
                       "tone": "selenium"}}},
}


def step_scene(data, width, height, samples, camera='pinhole'):
    setup = CAMERAS[camera]
    if setup['aspect']:
        width = int(round(height * setup['aspect']))
    dems = [GeoTiff(os.path.join(data, f)) for f in DEM_1M + DEM_10M]
    clat, clon = local_to_latlon(CENTER[0], CENTER[1], np.array([[CAMERA[0]]]), np.array([[CAMERA[1]]]))
    ground = heights_at(dems, clat, clon)[0, 0]
    eye = [CAMERA[0], round(float(ground - LAKE) + setup['eye'], 3), CAMERA[1]]
    pitch = math.radians(5.0)
    az = math.radians(CAMERA_AZIMUTH)
    look = [round(eye[0] + 1000.0 * math.sin(az) * math.cos(pitch), 3), round(eye[1] + 1000.0 * math.sin(pitch), 3),
            round(eye[2] + 1000.0 * math.cos(az) * math.cos(pitch), 3)]
    # The sun: as low as it can be and still light the valley, 13 degrees up at azimuth 92, just
    # over the east ridge where it dips (about 12.5 degrees high there), so the meadow and the lake
    # shore are lit as well as the Bells. The sun stands there in early September, a liberty with
    # the aspens' date. Its light is SUN_COLOR, gold and rose, and the sky is warmed by SKY_TINT,
    # drawn as for a sun SKY_ELEVATION up and seen through dimmer air (HAZE_COLOR), for contrast:
    # a photographer's golden hour more than the physics. Any lower and the valley is in shade;
    # at sunset the sun drops behind the Bells.
    sun_az, sun_el = math.radians(SUN[0]), math.radians(SUN[1])
    toward_sun = [math.sin(sun_az) * math.cos(sun_el), math.sin(sun_el), math.cos(sun_az) * math.cos(sun_el)]
    objects = [
        {"type": "mesh", "name": "near", "file": "maroon_near.glb", "smooth": True, "doubleSided": True,
         "color": [0.5, 0.5, 0.5], "materials": ground_material("maroon_near.png")},
        {"type": "mesh", "name": "far", "file": "maroon_far.glb", "smooth": True, "doubleSided": True,
         "color": [0.5, 0.5, 0.5], "materials": ground_material("maroon_far.png")},
        # Maroon Lake: still water, a dark body under a Fresnel surface (index 1.333).
        {"type": "plane", "name": "lake", "position": [0, 0.03, 0], "normal": [0, 1, 0], "color": [0.5, 0.5, 0.5],
         "materials": [{"type": "pbr", "color": [0.015, 0.03, 0.03], "metallic": 0.0, "roughness": 0.0, "ior": 1.333}]},
    ]
    prototypes = []
    for kind in PLANT_KINDS:
        for v in range(VARIANTS):
            for part in ('_trunk', '_crown'):
                prototypes.append({"type": "mesh", "name": '%s%d%s' % (kind, v, part),
                                   "file": "maroon_%s%d%s.glb" % (kind, v, part), "smooth": part == '_trunk',
                                   "color": [0.5, 0.5, 0.5]})
    with open(os.path.join(data, 'maroon_trees.json')) as f:
        trees = json.load(f)
    crown_colors = {'spruce': srgb_to_linear((38, 56, 36)), 'aspen_gold': srgb_to_linear((255, 206, 10)),
                    'aspen_green': srgb_to_linear((122, 172, 44)), 'grass': srgb_to_linear((186, 176, 84)),
                    'grass_tan': srgb_to_linear((222, 192, 112)), 'shrub': srgb_to_linear((72, 112, 38)),
                    'shrub_rust': srgb_to_linear((158, 96, 44))}
    trunk_colors = {'spruce': srgb_to_linear((70, 52, 40)), 'aspen_gold': srgb_to_linear((214, 210, 196)),
                    'aspen_green': srgb_to_linear((214, 210, 196)), 'grass': srgb_to_linear((90, 110, 40)),
                    'grass_tan': srgb_to_linear((150, 125, 60)), 'shrub': srgb_to_linear((80, 60, 45)),
                    'shrub_rust': srgb_to_linear((80, 60, 45))}
    proto_of = {'spruce': 'spruce', 'aspen_gold': 'aspen', 'aspen_green': 'aspen', 'grass': 'grass',
                'grass_tan': 'grass', 'shrub': 'shrub', 'shrub_rust': 'shrub'}
    for t in trees:
        proto = proto_of[t['kind']] + str(t.get('variant', 0))
        if t['kind'].startswith('aspen'):
            # Early October: every grove turned, bright lemon and gold yellow, a few orange.
            pick = FALL_ASPENS[int(t['turn'] * 7 + t['x'] * 13) % len(FALL_ASPENS)]
            # Turned aspen leaves are thin and let light through, so they stay bright in shade:
            # only half the photo's shading, and a little of their own glow.
            crown = [round(c * (0.5 + 0.5 * t['shade']), 4) for c in srgb_to_linear(pick)]
        else:
            crown = [round(c * t['shade'], 4) for c in crown_colors[t['kind']]]
        for part, color in (('_trunk', trunk_colors[t['kind']]), ('_crown', crown)):
            mats = leaves(color)
            glow = GLOW.get(proto_of[t['kind']], 0.0) if part == '_crown' else 0.0
            if glow:
                # Thin leaves and grass blades let light through, so the side in shade still shows
                # its color: part of the color as its own glow.
                mats = [{"type": "diffuse", "influence": 1.0 - glow, "color": color},
                        {"type": "ambient", "influence": glow, "color": color}]
            objects.append({"type": "instance", "of": proto + part, "position": [t['x'], t['y'], t['z']],
                            # Tilted up to 3 degrees either way, as no tree grows quite plumb, then turned.
                            "rotation": [t.get('tilt', [0, 0])[0], t['turn'], t.get('tilt', [0, 0])[1]],
                            # Each its own height and, across, its own width (a scale per axis).
                            "scale": [round(t['height'] * t.get('width', 1.0), 3), t['height'],
                                      round(t['height'] * t.get('width', 1.0), 3)],
                            "materials": mats})
    scene = {
        "format": "Ray scene", "version": 3,
        # One bounce of light: the sunlit slopes, snow and meadow light the shade (about a tenth
        # brighter there, warmed by the gold aspens), gathered over the hemisphere out to 6 km.
        "settings": {"imageWidth": width, "imageHeight": height, "maximumDepth": 4,
                     "indirect": {"method": "hemisphere", "bounces": 1, "samples": 8, "distance": 6000}},
        "camera": dict({"position": eye, "lookAt": look, "up": [0, 1, 0],
                        "verticalAngle": 38.0, "aspectRatio": round(width / height, 6),
                        "sampler": {"type": "stratified", "grid": samples}}, **setup['camera']),
        # The sky: Preetham's daylight model for this sun, thin air at 2.9 km and fair-weather
        # cumulus (tools/make_sky_hdr.py), seen and lighting the shade.
        "environment": {"type": "image", "file": "maroon_sky.hdr", "intensity": 1.0, "samples": 2,
                        "sun": [round(v, 5) for v in toward_sun]},
        "haze": {"color": list(HAZE_COLOR), "density": 0.000035, "heightFalloff": 0.00012, "baseHeight": 0.0},
        "lights": [{"type": "directional", "direction": [round(-v, 5) for v in toward_sun],
                    "color": list(SUN_COLOR), "intensity": 3.6,
                    "angle": 0.53}],
        "prototypes": prototypes,
        "objects": objects,
    }
    path = os.path.join(data, setup['file'])
    with open(path, 'w') as f:
        json.dump(scene, f, indent=1)
    print('wrote %s: %d trees, camera at y %.2f looking toward azimuth %.0f' % (path, len(trees), eye[1], CAMERA_AZIMUTH))


def step_sky(data):
    """An HDR sky for this sun: clear mountain air (turbidity 2.6), sunset's glow and cumulus lit
    gold and orange."""
    run([os.path.join(HERE, 'make_sky_hdr.py'), '--sun', str(SUN[0]), str(SUN[1]), '--turbidity', '2.6',
         '--altitude', str(LAKE), '--clouds', '0.5', '--size', '2048',
         '--sky-elevation', str(SKY_ELEVATION),
         '--tint'] + [str(c) for c in SKY_TINT] + [
         '--out', os.path.join(data, 'maroon_sky.hdr')])


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('--data', default=os.path.join(HERE, '..', 'models', 'maroon'))
    ap.add_argument('--size', nargs=2, type=int, default=[1800, 1200], metavar=('W', 'H'))
    ap.add_argument('--samples', type=int, default=4, help='a stratified sampler of N x N rays a pixel')
    ap.add_argument('--steps', default='terrain,ortho,trees,sky,scene')
    ap.add_argument('--parts', default='near,far', help='which terrain meshes and textures to make')
    ap.add_argument('--camera', default='pinhole,fielder,adams', help='which scenes to write: ' + ', '.join(CAMERAS))
    args = ap.parse_args(argv)
    data = os.path.abspath(args.data)
    steps = args.steps.split(',')
    which = args.parts.split(',')
    if 'terrain' in steps:
        step_terrain(data, which)
    if 'ortho' in steps:
        step_ortho(data, which)
    if 'trees' in steps:
        step_trees(data)
    if 'sky' in steps:
        step_sky(data)
    if 'scene' in steps:
        for camera in args.camera.split(','):
            step_scene(data, args.size[0], args.size[1], args.samples, camera)


if __name__ == '__main__':
    main()
