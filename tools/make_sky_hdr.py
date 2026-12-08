#!/usr/bin/env python3
"""Write a physically based HDR sky for an environment: Preetham's daylight model, with clouds.

usage: make_sky_hdr.py --sun AZIMUTH ELEVATION --out sky.hdr [--turbidity T] [--size W]
                       [--clouds COVER] [--cloud-seed N] [--scale S] [--altitude METERS]
                       [--tint R G B] [--sky-elevation E]

The sky's color in every direction comes from the analytic model of A. J. Preetham, P. Shirley
and B. Smits, "A Practical Analytic Model for Daylight" (SIGGRAPH 1999): Perez's five-parameter
distribution of luminance and chromaticity, fitted to the turbidity (2 is very clear mountain air,
3 a clear day, 6 hazy), with the zenith's luminance and color from the sun's height. The sun
itself is a 0.53 degree disc, bright as its radiance, so mirrors and still water show it; give the
scene a `directional` light along it for sunlight and shadows too. --altitude thins the air (the
sky darkens and blues toward the zenith with height, after the air's density).

--clouds COVER (0 to 1) adds a layer of fair-weather cumulus 2 km up: fractal noise on a plane
seen through the sky, lit on the sun's side, gray underneath and fading into the haze toward the
horizon.

The picture is equirectangular, twice as wide as tall, laid out as Ray's `environment` reads an
image: the top row straight up, the middle column along +z (north), +x (east) a quarter of the
way to its right. Azimuth is in degrees east of north. Colors are linear sRGB, scaled by --scale
(default: the overhead sky's brightness about 0.25 to 0.5 of white, which suits a directional
sun of intensity about 3). --tint R G B multiplies every color after that, to warm (or cool) the
whole sky past what the model gives, as a photographer's golden hour often reads. --sky-elevation E
draws the sky itself (its brightness and color everywhere, the low sun's glow, the clouds' light) as
it is with the sun E degrees up at the same azimuth, keeping the sun's disc where --sun puts it and
the brightness scale of the true sky, so a sky can be as dark and deep as one for a lower sun.
Written as run-length encoded Radiance RGBE. Needs numpy.
"""

import argparse
import math
import os
import subprocess
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))


def perez(theta, gamma, coeffs):
    a, b, c, d, e = coeffs
    cos_t = np.maximum(np.cos(theta), 0.01)
    return (1.0 + a * np.exp(b / cos_t)) * (1.0 + c * np.exp(d * gamma) + e * np.cos(gamma) ** 2)


def preetham(theta, gamma, theta_s, turbidity):
    """Sky luminance Y and chromaticity x, y for view zenith angles theta, angles from the sun
    gamma, the sun's zenith angle theta_s."""
    t = turbidity
    cy = (0.1787 * t - 1.4630, -0.3554 * t + 0.4275, -0.0227 * t + 5.3251, 0.1206 * t - 2.5771,
          -0.0670 * t + 0.3703)
    cx = (-0.0193 * t - 0.2592, -0.0665 * t + 0.0008, -0.0004 * t + 0.2125, -0.0641 * t - 0.8989,
          -0.0033 * t + 0.0452)
    cyy = (-0.0167 * t - 0.2608, -0.0950 * t + 0.0092, -0.0079 * t + 0.2102, -0.0441 * t - 1.6537,
           -0.0109 * t + 0.0529)
    chi = (4.0 / 9.0 - t / 120.0) * (math.pi - 2.0 * theta_s)
    yz = (4.0453 * t - 4.9710) * math.tan(chi) - 0.2155 * t + 2.4192
    ts, ts2, ts3 = theta_s, theta_s ** 2, theta_s ** 3
    t2 = t * t
    xz = (t2 * (0.00166 * ts3 - 0.00375 * ts2 + 0.00209 * ts) + t * (-0.02903 * ts3 + 0.06377 * ts2 - 0.03202 * ts + 0.00394)
          + (0.11693 * ts3 - 0.21196 * ts2 + 0.06052 * ts + 0.25886))
    yzc = (t2 * (0.00275 * ts3 - 0.00610 * ts2 + 0.00317 * ts) + t * (-0.04214 * ts3 + 0.08970 * ts2 - 0.04153 * ts + 0.00516)
           + (0.15346 * ts3 - 0.26756 * ts2 + 0.06670 * ts + 0.26688))
    zero = np.zeros(1)
    lum = yz * perez(theta, gamma, cy) / perez(zero, np.array([theta_s]), cy)
    x = xz * perez(theta, gamma, cx) / perez(zero, np.array([theta_s]), cx)
    y = yzc * perez(theta, gamma, cyy) / perez(zero, np.array([theta_s]), cyy)
    return lum, x, y


def xyy_to_rgb(lum, x, y):
    y = np.maximum(y, 1e-6)
    big_x = x / y * lum
    big_z = (1.0 - x - y) / y * lum
    r = 3.2406 * big_x - 1.5372 * lum - 0.4986 * big_z
    g = -0.9689 * big_x + 1.8758 * lum + 0.0415 * big_z
    b = 0.0557 * big_x - 0.2040 * lum + 1.0570 * big_z
    return np.maximum(np.stack([r, g, b], axis=-1), 0.0)


def value_noise(x, y, seed):
    """Smooth value noise on the integer lattice, vectorized."""
    xi, yi = np.floor(x).astype(np.int64), np.floor(y).astype(np.int64)
    fx, fy = x - xi, y - yi
    fx, fy = fx * fx * (3 - 2 * fx), fy * fy * (3 - 2 * fy)

    def h(i, j):
        n = (i * 374761393 + j * 668265263 + seed * 1442695041) & 0xffffffff
        n = ((n ^ (n >> 13)) * 1274126177) & 0xffffffff
        return ((n ^ (n >> 16)) & 0xffff) / 65535.0

    a, b, c, d = h(xi, yi), h(xi + 1, yi), h(xi, yi + 1), h(xi + 1, yi + 1)
    return a + (b - a) * fx + (c - a) * fy + (a - b - c + d) * fx * fy


def fbm(x, y, seed, octaves=6):
    total, amp, norm = 0.0, 1.0, 0.0
    for k in range(octaves):
        total = total + amp * value_noise(x, y, seed + 17 * k)
        norm += amp
        x, y, amp = x * 2.03 + 11.7, y * 2.03 - 5.3, amp * 0.5
    return total / norm


def sunlight(elevation, turbidity, altitude):
    """The sun's color after its path through the air (red, green, blue near 650, 550 and 450 nm),
    brightest channel 1: Rayleigh scattering (optical depths 0.054, 0.098 and 0.21 at sea level,
    thinning with height) and haze (growing with turbidity) over the air mass of Kasten and Young
    (1989). Low suns come out gold, then orange and red."""
    el = max(elevation, -0.5)
    mass = 1.0 / (math.sin(math.radians(max(el, 0.0))) + 0.50572 * (el + 6.07995) ** -1.6364)
    rayleigh = np.array([0.054, 0.098, 0.21]) * math.exp(-altitude / 8400.0)
    haze = 0.06 * max(turbidity - 1.0, 0.0) * np.array([0.85, 1.0, 1.2])
    t = np.exp(-(rayleigh + haze) * mass)
    return t / t.max()


def write_hdr(path, rgb):
    """Flat RGBE, then packed run-length by tools/hdr_rle.py."""
    h, w, _ = rgb.shape
    m = rgb.max(axis=2)
    e = np.where(m > 1e-32, np.floor(np.log2(np.maximum(m, 1e-32))) + 1, 0)
    scale = np.where(m > 1e-32, 256.0 / np.exp2(e), 0)
    out = np.zeros((h, w, 4), dtype=np.uint8)
    out[..., :3] = np.clip(rgb * scale[..., None], 0, 255).astype(np.uint8)
    out[..., 3] = np.where(m > 1e-32, e + 128, 0).astype(np.uint8)
    with open(path, 'wb') as f:
        f.write(b'#?RADIANCE\nFORMAT=32-bit_rle_rgbe\n\n-Y %d +X %d\n' % (h, w))
        f.write(out.tobytes())
    subprocess.run([sys.executable, '-I', os.path.join(HERE, 'hdr_rle.py'), path], check=True)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--sun', nargs=2, type=float, metavar=('AZIMUTH', 'ELEVATION'), required=True)
    ap.add_argument('--turbidity', type=float, default=2.5)
    ap.add_argument('--size', type=int, default=2048, help='width in pixels (height half of it)')
    ap.add_argument('--clouds', type=float, default=0.0, help='cumulus cover, 0 to 1')
    ap.add_argument('--cloud-seed', type=int, default=7)
    ap.add_argument('--altitude', type=float, default=0.0, help='the viewer\'s height above sea level, meters')
    ap.add_argument('--scale', type=float, default=0.0, help='scale the colors by this (default: automatic)')
    ap.add_argument('--tint', nargs=3, type=float, default=(1.0, 1.0, 1.0), metavar=('R', 'G', 'B'),
                    help='multiply every color by this (default: 1 1 1, the model as it is)')
    ap.add_argument('--sky-elevation', type=float, default=None, metavar='E',
                    help='draw the sky as for a sun this high (default: the sun\'s own elevation)')
    ap.add_argument('--out', required=True)
    args = ap.parse_args()

    w, h = args.size, args.size // 2
    u = (np.arange(w) + 0.5) / w
    v = (np.arange(h) + 0.5) / h
    az = (u - 0.5) * 2.0 * math.pi                     # east of north
    el = (0.5 - v) * math.pi
    AZ, EL = np.meshgrid(az, el)
    dx, dy, dz = np.sin(AZ) * np.cos(EL), np.sin(EL), np.cos(AZ) * np.cos(EL)
    s_az, s_el = math.radians(args.sun[0]), math.radians(args.sun[1])
    sun = np.array([math.sin(s_az) * math.cos(s_el), math.sin(s_el), math.cos(s_az) * math.cos(s_el)])
    disc_gamma = np.arccos(np.clip(dx * sun[0] + dy * sun[1] + dz * sun[2], -1.0, 1.0))
    theta = np.arccos(np.clip(np.maximum(dy, 0.0), 0.0, 1.0))
    # Thinner air overhead at altitude: the scale height of the air is about 8.4 km.
    thin = math.exp(-args.altitude / 8400.0)

    def model(elevation):
        e = math.radians(elevation)
        toward = np.array([math.sin(s_az) * math.cos(e), math.sin(e), math.cos(s_az) * math.cos(e)])
        g = np.arccos(np.clip(dx * toward[0] + dy * toward[1] + dz * toward[2], -1.0, 1.0))
        l, xx, yy = preetham(theta, g, math.pi / 2 - e, args.turbidity)
        return l * (thin + (1.0 - thin) * (1.0 - np.maximum(dy, 0.0)) ** 2), xx, yy, g, toward

    # The brightness scale is the true sky's, so a sky drawn for a lower sun is darker.
    true_lum, true_x, true_y = model(args.sun[1])[:3]
    sky_el = args.sun[1] if args.sky_elevation is None else args.sky_elevation
    lum, x, y, gamma, sun = model(sky_el)
    sky = xyy_to_rgb(lum, x, y)
    sun_rgb = sunlight(sky_el, args.turbidity, args.altitude)
    # A low sun warms the sky round it and along the horizon (Preetham's model, fitted for higher
    # suns, leaves the glow of sunset out): a band of the sun's color, widest toward it.
    low = max(0.0, 1.0 - sky_el / 30.0)
    if low > 0:
        band = np.exp(-np.maximum(dy, 0.0) / 0.12)
        near = np.exp(-gamma / 0.6) + 0.35 * np.exp(-gamma / 1.6)
        level = float(np.median(lum[dy > 0]))
        glow = (low * band * near)[..., None] * sun_rgb ** 2 * level * 2.5
        # Opposite the sun, the pink Belt of Venus over the horizon.
        belt = low * np.exp(-np.maximum(dy, 0.0) / 0.15) * np.exp(-(math.pi - gamma) / 1.0)
        sky = sky + glow + belt[..., None] * np.array([1.0, 0.62, 0.68]) * level * 0.8
    horizon = sky[h // 2 - 1:h // 2].mean(axis=1, keepdims=True)

    if args.clouds > 0:
        # A cloud deck 2 km up, seen through the sky: noise on the plane, thinned toward the
        # horizon where the haze takes over.
        up = np.maximum(dy, 0.02)
        t = 2000.0 / up
        px, pz = dx * t / 2600.0, dz * t / 2600.0
        n = fbm(px, pz, args.cloud_seed)
        cover = np.clip((n - (0.5 + (0.5 - args.clouds) * 0.5)) / 0.1, 0.0, 1.0)
        detail = fbm(px * 4.0 + 3.1, pz * 4.0 - 1.7, args.cloud_seed + 99, octaves=4)
        cover = cover * np.clip(0.6 + 0.8 * detail, 0, 1)
        cover = cover * np.clip((dy - 0.015) / 0.12, 0.0, 1.0)
        # Lit on the sun's side (forward scattering brightens near the sun), gray beneath.
        toward = np.clip(dx * sun[0] + dy * sun[1] + dz * sun[2], -1, 1)
        bright = float(horizon.mean())
        white = bright * (1.1 + 0.8 * np.maximum(toward, 0) ** 4)
        base = 0.6 + 0.4 * detail
        # Lit by the sun's color (gold and pink at sunset), the shaded part by the sky's.
        lit = base[..., None] * sun_rgb ** (1.0 + 1.5 * low) * (1.0 + 0.3 * low)
        shade = (1 - base)[..., None] * (0.5 - 0.25 * low) * horizon / max(bright, 1e-9)
        cloud = white[..., None] * (lit * (0.4 + 0.6 * np.maximum(toward, 0)[..., None]) + shade)
        fade = np.clip(1.0 - np.exp(-t / 30000.0), 0, 1)[..., None]   # far clouds melt into the horizon's haze
        cloud = cloud * (1 - fade) + horizon * fade
        sky = sky * (1 - cover[..., None]) + cloud * cover[..., None]

    # Below the horizon: the ground's light, a dim warm gray lit by the sky.
    below = dy < 0
    ground = horizon.reshape(3) * np.array([0.25, 0.23, 0.2])
    sky[below] = ground
    # The sun's disc, 0.53 degrees across, bright as the sun is (about 1.4e4 times the sky's).
    disc = disc_gamma < math.radians(0.265)
    sky[disc] = sky[disc] * 0 + sunlight(args.sun[1], args.turbidity, args.altitude) * float(true_lum.max()) * 1500.0

    upper = dy > 0
    zenith_mean = float(xyy_to_rgb(true_lum, true_x, true_y)[upper & ~disc].mean())
    scale = args.scale if args.scale > 0 else 0.35 / max(zenith_mean, 1e-9)
    sky *= scale
    sky *= np.array(args.tint, dtype=sky.dtype)
    write_hdr(args.out, sky.astype(np.float32))
    print('wrote %s: %d x %d, sun at azimuth %.1f, %.1f up, turbidity %.1f, clouds %.2f, scale %.4g' % (
        args.out, w, h, args.sun[0], args.sun[1], args.turbidity, args.clouds, scale))


if __name__ == '__main__':
    main()
