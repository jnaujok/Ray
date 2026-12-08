#!/usr/bin/env python3
"""Works out Ray's built-in historic lens prescriptions (core/src/Lens.cpp),
2026-alpha-0.29.1: the spherical lenses of the historic optics plan
(issue #20).

    historic_lenses.py [--table] [--write core/src/Lens.cpp] [--lm NAME ...]

Each lens is a list of surfaces (radius, thickness, glass) at f = 100,
from a patent's worked example where one could be read, or else a
reconstruction: a layout matching the lens's published construction
(element count, groups, cemented surfaces, stop position, glass types),
optimized here with Levenberg-Marquardt for a small spot over its field in
C, d and F light, under the same constraints a designer of the day had
(edge thicknesses, back focus, total length). A reconstruction renders as
a lens of its kind and speed; it is not the maker's own prescription, and
its description in Ray says so.

The script scales each lens to its focal length, works out every
surface's semi-aperture, and reports the focal length, back focus,
f-number and distortion it measures by real ray tracing. --table prints the
C++ table, --write splices it into Lens.cpp between its markers, and
--lm NAME reruns the optimizer for that reconstruction from its starting
point (the results are already written below, so the tables come out the
same every time).

It shares its ray tracer and optimizer with apollo_lenses.py. Glasses are
(nd, Vd) pairs, traced with Ray's Cauchy curve (the period crowns and
flints, whose partial dispersions follow the normal line), or a Sellmeier
glass by name from Ray's table: the crystals and a set of Schott glasses,
which keep their real partial dispersions (the apochromats need them).

Only the Python standard library and NumPy are needed.
"""
import math
import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

import apollo_lenses as al                                      # noqa: E402
from apollo_lenses import S, stop, paraxial, vertices          # noqa: E402

# Ray's Sellmeier table (core/src/Lens.cpp), in its order, so each glass's
# number in the C++ table is its place here. apollo_lenses squares C, so
# the Schott glasses' squared wavelengths go in as their square roots.
GLASSES = [
    ("fused-silica", None),
    ("calcium-fluoride", None),
    ("n-bk7", ((1.03961212, 0.231792344, 1.01046945), (0.00600069867, 0.0200179144, 103.560653))),
    ("k5", ((1.08511833, 0.199562005, 0.930511663), (0.00661099503, 0.024110866, 111.982777))),
    ("n-bak4", ((1.28834642, 0.132817724, 0.945395373), (0.00779980626, 0.0315631177, 105.965875))),
    ("n-sk4", ((1.32993741, 0.228542996, 0.988465211), (0.00716874107, 0.0246455892, 100.886364))),
    ("n-sk16", ((1.34317774, 0.241144399, 0.994317969), (0.00704687339, 0.0229005, 92.7508526))),
    ("n-ssk8", ((1.44857867, 0.117965926, 1.06937528), (0.00869310149, 0.0421566593, 111.300666))),
    ("n-fk51a", ((0.971247817, 0.216901417, 0.904651666), (0.00472301995, 0.0153575612, 168.68133))),
    ("n-lak9", ((1.46231905, 0.344399589, 1.15508372), (0.00724270156, 0.0243353131, 85.4686868))),
    ("n-laf2", ((1.80984227, 0.15729555, 1.0930037), (0.0101711622, 0.0442431765, 100.687748))),
    ("llf1", ((1.21640125, 0.13366454, 0.883399468), (0.00857807248, 0.0420143003, 107.59306))),
    ("n-kzfs4", ((1.35055424, 0.197575506, 1.09962992), (0.0087628207, 0.0371767201, 90.3866994))),
    ("f2", ((1.34533359, 0.209073176, 0.937357162), (0.00997743871, 0.0470450767, 111.886764))),
    ("sf2", ((1.40301821, 0.231767504, 0.939056586), (0.0105795466, 0.0493226978, 112.405955))),
    ("sf5", ((1.52481889, 0.187085527, 1.42729015), (0.011254756, 0.0588995392, 129.141675))),
    ("n-sf6", ((1.77931763, 0.338149866, 2.08734474), (0.0133714182, 0.0617533621, 174.01759))),
    ("n-sf10", ((1.62153902, 0.256287842, 1.64447552), (0.0122241457, 0.0595736775, 147.468793))),
]
for _name, _coeffs in GLASSES:
    if _coeffs is not None:
        al.SELLMEIER[_name] = (_coeffs[0], tuple(math.sqrt(c) for c in _coeffs[1]))
al.SELLMEIER["fused-silica"] = al.SELLMEIER["silica"]
al.SELLMEIER["calcium-fluoride"] = al.SELLMEIER["caf2"]
GLASS_NUMBER = {name: i + 1 for i, (name, _) in enumerate(GLASSES)}
GLASS_NUMBER["silica"] = 1
GLASS_NUMBER["caf2"] = 2

# --- Patent examples -----------------------------------------------------

# US 1,975,678 (L. Bertele, Zeiss Ikon, filed in Germany 1932): the Sonnar
# 50 mm f/1.5, 7 elements in 3 groups. The only example: 1:1.5, f = 100,
# picture angle about 42 degrees. The iris lies in the 13.9 air space
# between L4 and L5; the drawing puts it near L5, so it goes 10.4 behind L4.
SONNAR15 = [
    S(65.0, 10.5, (1.6375, 56.1)), S(416.77, 0.5),
    S(37.26, 11.7, (1.6727, 47.3)), S(104.34, 7.6, (1.4675, 65.7)), S(-247.0, 1.9, (1.6890, 31.0)), S(22.14, 10.4),
    stop(3.5),
    S(1904.0, 3.4, (1.5481, 45.9)), S(59.85, 22.4, (1.6578, 51.2)), S(-22.06, 8.4, (1.5488, 63.0)), S(-89.06, 0.0),
]

# US 1,786,916 (W. Merte, Carl Zeiss, filed in Germany 1927): the Biotar,
# 6 elements in 4 groups, Example 2 (Fig. 2), f = 100, for use at 1:1.4.
# The stop lies in the central air space l2 = 18.9 (split evenly).
BIOTAR14 = [
    S(83.6, 10.75, (1.64238, 48.0)), S(321.0, 1.65),
    S(44.8, 15.55, (1.62306, 56.9)), S(-1150.0, 5.05, (1.57566, 41.2)), S(28.3, 9.45),
    stop(9.45),
    S(-38.5, 5.05, (1.67270, 32.2)), S(50.5, 21.22, (1.64238, 48.0)), S(-53.2, 0.97),
    S(106.0, 13.9, (1.64238, 48.0)), S(-120.0, 0.0),
]

# US 1,955,591 (H. W. Lee, Kapella / Taylor, Taylor & Hobson, filed in
# Britain 1931): the Speed Panchro, 6 elements in 4 groups, an asymmetric
# double Gauss after Lee's Opic. The example: equivalent focal length 1 in,
# f/2, flat field 35 degrees, for a 16 mm cine camera; glasses are Chance
# types (8894, 3265, 4743, 337, a new one, 6665). In inches, scaled to f =
# 100 by the script; the stop sits in the central space S2 = 0.22 (split).
SPEED_PANCHRO = [
    S(0.766, 0.08, (1.6100, 53.3)), S(3.948, 0.005),
    S(0.401, 0.15, (1.6150, 56.1)), S(1.035, 0.044, (1.6134, 36.9)), S(0.257, 0.11),
    stop(0.11),
    S(-0.31, 0.045, (1.6469, 33.7)), S(0.50, 0.157, (1.6437, 48.3)), S(-0.415, 0.005),
    S(1.4, 0.081, (1.6234, 56.3)), S(-1.01, 0.0),
]


# --- Aspheric surfaces (2026-alpha-0.29.2) ----------------------------------
# A surface may carry a fifth item, (conic, [A4, A6, A8, A10, A12]): its sag
# is c r^2 / (1 + sqrt(1 - (1 + k) c^2 r^2)) + A4 r^4 + ..., as Ray traces it.
# apollo_lenses' tracer and scaling know only spheres, so they are wrapped.

import numpy as _np


def asph(surf):
    return surf[4] if len(surf) > 4 and surf[4] is not None else None


def sag(surf, r2):
    """(sag, d sag / d r^2) of a surface at r^2, or None past its conic."""
    c = 0.0 if surf[0] == 0.0 else 1.0 / surf[0]
    k, terms = asph(surf) or (0.0, [])
    under = 1.0 - (1.0 + k) * c * c * r2
    if under < 0.0:
        return None
    root = math.sqrt(under)
    z = c * r2 / (1.0 + root)
    slope = c / (2.0 * root) if root > 0 else 1e300
    power = r2
    for m, a in enumerate(terms):
        slope += (m + 2) * a * power
        power *= r2
        z += a * power
    return z, slope


_sphere_trace = al.trace


def trace(surfs, origin, direction, um, until=None):
    if not any(asph(x) for x in surfs[:until]):
        return _sphere_trace(surfs, origin, direction, um, until)
    o = _np.array(origin, float)
    d = _np.array(direction, float)
    d /= _np.linalg.norm(d)
    zs = vertices(surfs)
    n0 = 1.0
    pts = []
    count = len(surfs) if until is None else until
    for i in range(count):
        surf = surfs[i]
        r, glass = surf[0], surf[2]
        z0 = zs[i]
        if asph(surf):
            if d[2] == 0:
                return None
            t = (z0 - o[2]) / d[2]
            for _ in range(40):
                p = o + t * d
                sv = sag(surf, p[0] ** 2 + p[1] ** 2)
                if sv is None:
                    return None
                miss = (p[2] - z0) - sv[0]
                rate = d[2] - sv[1] * 2.0 * (p[0] * d[0] + p[1] * d[1])
                if rate == 0:
                    return None
                dt = miss / rate
                t -= dt
                if abs(dt) < 1e-12 * (1.0 + abs(t)):
                    break
            else:
                return None
            if t <= 1e-12:
                return None
            p = o + t * d
            sv = sag(surf, p[0] ** 2 + p[1] ** 2)
            nrm = _np.array([2.0 * p[0] * sv[1], 2.0 * p[1] * sv[1], -1.0])
            nrm /= _np.linalg.norm(nrm)
        elif r == 0.0:
            if d[2] == 0:
                return None
            t = (z0 - o[2]) / d[2]
            p = o + t * d
            nrm = _np.array([0.0, 0.0, -1.0])
        else:
            c = _np.array([0.0, 0.0, z0 + r])
            oc = o - c
            b = _np.dot(oc, d)
            cc = _np.dot(oc, oc) - r * r
            disc = b * b - cc
            if disc < 0:
                return None
            sq = math.sqrt(disc)
            t = (-b - sq) if r > 0 else (-b + sq)
            if t <= 1e-12:
                return None
            p = o + t * d
            nrm = (p - c) / r
            if nrm[2] > 0:
                nrm = -nrm
        n1 = al.index(glass, um)
        eta = n0 / n1
        cosi = -_np.dot(nrm, d)
        if cosi < 0:
            nrm = -nrm
            cosi = -cosi
        kk = 1 - eta * eta * (1 - cosi * cosi)
        if kk < 0:
            return None
        d = eta * d + (eta * cosi - math.sqrt(kk)) * nrm
        o = p
        pts.append(p.copy())
        n0 = n1
    return pts, o, d


def scaled(surfs, focal):
    efl, _ = paraxial(surfs)
    k = focal / efl
    out = []
    for x in surfs:
        y = [x[0] * k, x[1] * k, x[2], x[3]]
        a = asph(x)
        if a:
            # A_(2m+4) r^(2m+4) keeps its sag in proportion: A scales as k^-(2m+3).
            y.append((a[0], [t * k ** (-(2 * m + 3)) for m, t in enumerate(a[1])]))
        out.append(y)
    return out


al.trace = trace
al.scaled = scaled


def leitz_asphere(coeffs, radius, aperture, samples=200):
    """Ray's (conic, [A4..A12]) for a surface given as Leitz wrote them in US
    3,459,468: the sag z as a power series in b = (y^2 + z^2) / 2, z =
    c1 b + c2 b^2 + ... (c1 the vertex curvature). The sag is solved for
    over the semi-aperture and fitted with k = 0 and A4 to A12."""
    c = 1.0 / radius
    ys = _np.linspace(0.0, aperture, samples)
    zs = []
    for y in ys:
        z = 0.0
        for _ in range(100):
            b = 0.5 * (y * y + z * z)
            f = z - sum(ci * b ** (i + 1) for i, ci in enumerate(coeffs))
            df = 1.0 - sum((i + 1) * ci * b ** i * z for i, ci in enumerate(coeffs))
            z -= f / df
        zs.append(z)
    r2 = ys * ys
    conic = c * r2 / (1.0 + _np.sqrt(1.0 - c * c * r2))
    rest = _np.array(zs) - conic
    basis = _np.stack([r2 ** (m + 2) for m in range(5)], axis=1)
    terms, *_ = _np.linalg.lstsq(basis, rest, rcond=None)
    return (0.0, [float(t) for t in terms])


# US 3,459,468 (H. Marx and P. Sindel, Ernst Leitz, filed in Germany 1964):
# the Noctilux 50 mm f/1.2, the first Leitz lens with aspheric surfaces: a
# Gauss of 6 elements in 4 groups, its first and last surfaces aspheric. The
# example: f = 1, 1:1.2, 45 degrees. Its indices are at the e line (546 nm);
# the d line's are taken as ne - 0.46 (ne - 1) / ve, with ve for vd. The two
# aspheres are Leitz's power series in b = (y^2 + z^2) / 2, fitted to Ray's
# form over the semi-aperture. The stop lies in the 0.270 central space.


def _nd(ne, ve):
    return (round(ne - 0.46 * (ne - 1.0) / ve, 5), ve)


NOCTILUX12 = [
    S(1.151, 0.130, _nd(1.821, 45.2)) + [leitz_asphere([0.869, -0.188, 0.2, 0.0, -16.0, 100.0], 1.151, 0.48)],
    S(4.571, 0.004),
    S(0.575, 0.226, _nd(1.900, 40.5)), S(2.434, 0.042, _nd(1.792, 25.9)), S(0.349, 0.135),
    stop(0.135),
    S(-0.450, 0.031, _nd(1.844, 30.0)), S(1.385, 0.181, _nd(1.900, 40.5)), S(-0.665, 0.001),
    S(1.180, 0.117, _nd(1.694, 54.6)),
    S(-1.073, 0.0) + [leitz_asphere([-0.932, 1.889, -12.0, 0.0, 233.0, 1670.0], -1.073, 0.45)],
]

# Period glasses as (nd, Vd): Chance and Schott types of their day.
HARD_CROWN = (1.5175, 60.5)         # Chance HC 517/605, the 19th-century crown
LIGHT_FLINT = (1.5760, 41.0)        # an early dense-ish flint 576/410
DENSE_FLINT = (1.6170, 36.6)        # Chance DF 617/366
BARIUM_CROWN = (1.5726, 57.5)       # Jena barium crown (Schott O.211 family)
DENSE_BARIUM = (1.6110, 58.8)       # Chance DBC 611/588
OLD_CROWN = (1.5160, 60.0)          # Rudolph's "old" crown (low index, high dispersion against...)
NEW_CROWN = (1.5726, 57.5)          # ...Abbe and Schott's "new" barium crown


# --- Starting points for the reconstructions (f = 100) -------------------
# The double Gauss of US 2,673,491 (Tronnier), Ray's own double-gauss-50mm,
# as a starting point for the double Gauss family: 6 elements in 4 groups.
DG_START = [
    S(58.950, 7.520, (1.670, 47.1)), S(169.660, 0.240),
    S(38.550, 8.050, (1.670, 47.1)), S(81.540, 6.550, (1.699, 30.1)), S(25.500, 11.410),
    stop(9.000),
    S(-28.990, 2.360, (1.603, 38.0)), S(81.540, 12.130, (1.658, 57.3)), S(-40.770, 0.380),
    S(874.130, 6.440, (1.717, 48.0)), S(-79.460, 0.0),
]

# Petzval portrait lens (1840): a cemented achromat in front, the stop
# midway, and an air-spaced pair behind (a diverging flint meniscus, then a
# biconvex crown), f/3.6 over about 30 degrees.
PETZVAL_START = [
    S(55.0, 7.0, HARD_CROWN), S(-48.0, 2.2, LIGHT_FLINT), S(-280.0, 16.0),
    stop(16.0),
    S(160.0, 2.2, LIGHT_FLINT), S(42.0, 2.5),
    S(48.0, 5.5, HARD_CROWN), S(-170.0, 0.0),
]

# Chevalier landscape lens (1839): the stop in front, then a cemented
# achromatic meniscus concave toward it, flint first; about f/15.
CHEVALIER_START = [
    stop(15.0),
    S(-28.0, 1.5, LIGHT_FLINT), S(-70.0, 3.0, HARD_CROWN), S(-22.0, 0.0),
]

# Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932): 7 elements in 3
# groups (1-3-3): a plano-convex front lens of nd 1.6375, a cemented
# triplet (meniscus, biconvex, biconcave of nd 1.6890 and v 31), the iris,
# and a cemented rear triplet (plano-concave, biconvex, meniscus) whose
# strongly curved cemented face, of radius under f/2, faces the film. The
# patent text gives only those two glasses; its table is in the scan.
SONNAR15_START = [
    S(68.0, 8.0, (1.6375, 55.4)), S(0.0, 0.3),
    S(34.0, 13.0, (1.6375, 55.4)), S(75.0, 11.0, (1.5168, 64.2)), S(-65.0, 2.0, (1.6890, 31.0)), S(22.0, 5.0),
    stop(5.0),
    S(0.0, 2.0, (1.6200, 36.4)), S(26.0, 12.0, (1.6204, 60.3)), S(-30.0, 3.0, (1.5168, 64.2)), S(-55.0, 0.0),
]

# Nikkor-P 105 mm f/2.5 (Wakimoto, 1954): a Sonnar of 5 elements in 3
# groups: a front positive singlet, a cemented positive-negative-? triplet
# (Sonnar's cemented middle group), the stop, and a rear positive singlet.
SONNAR105_START = [
    S(52.0, 7.0, (1.6204, 60.3)), S(250.0, 0.3),
    S(30.0, 8.0, (1.6910, 54.7)), S(90.0, 5.0, (1.6204, 60.3)), S(-300.0, 2.5, (1.6477, 33.8)), S(20.0, 12.0),
    stop(10.0),
    S(120.0, 6.0, (1.6910, 54.7)), S(-70.0, 0.0),
]

# Nikkor 105 mm f/2.5 (Shimizu, 1971): a Xenotar type, 5 elements in 4
# groups: positive front singlet, positive meniscus, the stop between two
# negative-leaning menisci... modelled as Xenotar: 1, 1, stop, 2 (cemented),
# 1.
XENOTAR105_START = [
    S(48.0, 7.0, (1.6910, 54.7)), S(160.0, 0.3),
    S(30.0, 9.0, (1.6910, 54.7)), S(55.0, 2.5, (1.6477, 33.8)), S(20.0, 10.0),
    stop(10.0),
    S(-24.0, 2.5, (1.6477, 33.8)), S(-60.0, 7.0, (1.6910, 54.7)), S(-32.0, 0.3),
    S(250.0, 5.0, (1.6910, 54.7)), S(-120.0, 0.0),
]

# Leica Summicron 35 mm f/2 (1958, "eight elements", Mandler): 8 elements
# in 6 groups, a double Gauss with each outer lens split in two and a
# cemented pair either side of the stop.
SUMMICRON35_START = [
    S(70.0, 5.0, (1.6910, 54.7)), S(400.0, 0.3),
    S(42.0, 6.0, (1.6910, 54.7)), S(110.0, 0.3),
    S(30.0, 9.0, (1.6910, 54.7)), S(90.0, 2.5, (1.6477, 33.8)), S(19.0, 9.0),
    stop(8.0),
    S(-22.0, 2.5, (1.6200, 36.4)), S(80.0, 9.0, (1.6910, 54.7)), S(-30.0, 0.3),
    S(-400.0, 5.0, (1.6910, 54.7)), S(-80.0, 0.3),
    S(200.0, 4.0, (1.6910, 54.7)), S(-250.0, 0.0),
]

# Zeiss Planar 50 mm f/0.7 (1966): a Planar (the Biotar layout of 6
# elements in 4 groups) followed by a rear condenser pair of high-index
# glass, the last surface about 4 mm from the film (on the modified
# Mitchell BNC), 8 elements in 6 groups; starting from Merte's Biotar.
PLANAR07_START = [list(_s) for _s in BIOTAR14[:-1]] + [S(BIOTAR14[-1][0], 30.0)] + [
    S(42.0, 14.0, (1.7440, 44.9)), S(180.0, 1.5),
    S(26.0, 12.0, (1.7440, 44.9)), S(60.0, 0.0),
]

# Cooke Series XV triple convertible (c. 1930s): two cells either side of
# the stop, each usable alone at a longer focal length. Each cell here is a
# cemented triplet of the Protar-like (old/new glass) kind, the rear cell
# longer than the front, so the set gives three focal lengths.
COOKE_XV_FRONT = [
    S(71.0, 3.0, (1.6110, 58.8)), S(-142.1, 1.5, (1.5760, 41.0)), S(52.1, 4.0, (1.6110, 58.8)), S(142.1, 0.0),
]
COOKE_XV_REAR = [
    S(-142.1, 4.0, (1.6110, 58.8)), S(-52.1, 1.5, (1.5760, 41.0)), S(142.1, 3.0, (1.6110, 58.8)), S(-71.0, 0.0),
]

# Goerz Artar (von Hoegh's dialyte, c. 1900; the Apo-Artar from the
# 1930s): four air-spaced singlets, symmetric about the stop, positive and
# negative in each half, f/9; apochromatic, so its glasses are an
# anomalous-dispersion pair (modern equivalents: N-FK51A and N-KZFS4).
ARTAR_START = [
    S(24.0, 3.0, "n-fk51a"), S(-200.0, 1.5), S(-70.0, 1.2, "n-kzfs4"), S(90.0, 3.0),
    stop(3.0),
    S(-90.0, 1.2, "n-kzfs4"), S(70.0, 1.5), S(200.0, 3.0, "n-fk51a"), S(-24.0, 0.0),
]

# Zeiss Protar (Rudolph, 1890): the first anastigmat, two cemented doublets
# either side of the stop: in front an "old achromat" (crown of higher
# index than its flint is avoided: a light flint and a low crown), behind a
# "new achromat" (a high-index barium crown with a light flint), f/7.2.
PROTAR_START = [
    S(22.0, 2.0, (1.5160, 60.0)), S(-80.0, 1.2, (1.5480, 45.8)), S(30.0, 4.0),
    stop(4.0),
    S(-80.0, 1.2, (1.5480, 45.8)), S(30.0, 3.0, (1.6110, 58.8)), S(-24.0, 0.0),
]


# A Plasmat (Rudolph's Plasmat of 1918, the layout of the Schneider Symmar-S,
# Rodenstock Sironar-N and Nikkor-W of the 1970s on), the usual normal lens
# for a 4 x 5 field camera: 6 elements in 4 groups, symmetric about the
# stop, an air-spaced positive meniscus outside a cemented doublet (a dense
# barium crown and a flint, its negative face toward the stop) in each
# half; f/5.6, covering a 4 x 5 sheet at 150 mm (2026-alpha-0.29.9).
PLASMAT_START = [
    S(28.0, 4.0, (1.6204, 60.3)), S(70.0, 0.8),
    S(22.0, 5.0, (1.6204, 60.3)), S(-120.0, 1.5, (1.6034, 38.0)), S(16.0, 4.0),
    stop(4.0),
    S(-16.0, 1.5, (1.6034, 38.0)), S(120.0, 5.0, (1.6204, 60.3)), S(-22.0, 0.8),
    S(-70.0, 4.0, (1.6204, 60.3)), S(-28.0, 0.0),
]

# 2026-alpha-0.29.10: the lenses of Polaroid's cameras of the 1960s and 70s. No
# prescription of any of them is published, so each is a reconstruction of the
# type the cameras' literature describes. Acrylic (PMMA) and polystyrene are
# the optical plastics of the day.
ACRYLIC = (1.4917, 57.4)            # PMMA
POLYSTYRENE = (1.5905, 30.9)

# Swinger Model 20 (1965) and Big Shot (1971): "a single element lens" of
# plastic, a meniscus behind its stop, concave toward it, as a box camera's.
MENISCUS_START = [
    stop(8.0),
    S(-40.0, 4.0, ACRYLIC), S(-20.0, 0.0),
]

# Colorpack (1969): a simple triplet, as the Automatic 100's 114 mm f/8.8
# three-element glass lens, which the first metal-bodied Colorpacks shared.
TRIPLET_START = [
    S(22.0, 4.0, (1.6204, 60.3)), S(-400.0, 4.0),
    S(-60.0, 1.2, (1.6200, 36.4)), S(20.0, 1.5),
    stop(3.0),
    S(70.0, 3.5, (1.6204, 60.3)), S(-30.0, 0.0),
]

# SX-70 (1972): "4-element 116 mm f/8 fixed glass", focused by moving its front
# element alone: a Tessar (a triplet whose rear lens is a cemented pair).
TESSAR_START = [
    S(24.0, 4.0, (1.6204, 60.3)), S(150.0, 2.5),
    S(-70.0, 1.2, (1.5814, 40.8)), S(22.0, 1.5),
    stop(2.5),
    S(-150.0, 1.2, (1.5481, 45.8)), S(24.0, 4.0, (1.6204, 60.3)), S(-35.0, 0.0),
]


def cells_of(s):
    """A convertible's front and rear cells alone (at the lens's scale), each
    with the stop beside it."""
    si = al.stop_index(s)
    front = [list(x) for x in s[:si]] + [S(0.0, 0.0, None, True)]
    rear = [S(0.0, s[si][1], None, True)] + [list(x) for x in s[si + 1:]]
    return front, rear


def convertible_extra(s):
    """For the Series XV: each cell must also be a lens alone, at f/12.5 over
    14 degrees, the front cell about 2.29 and the rear about 1.71 times the
    combined focal length (as a 12 1/4 in set's 28 in and 21 in cells)."""
    import numpy as np
    out = []
    front, rear = cells_of(s)
    for cell, ratio in ((front, 2.29), (rear, 1.71)):
        efl, _ = paraxial(cell)
        if efl is None or efl <= 0:
            out += [1.0] * 40
            continue
        out.append((efl / 100.0 - ratio) * 0.05)
        r = al.residuals(al.scaled(cell, 100.0), 12.5, math.radians(14.0), fields=(0.0, 0.7, 1.0), n=3)
        out += list(np.zeros(39) + 0.05) if r is None else list(r * 0.5)[:39] + [0.0] * max(0, 39 - len(r))
    return np.array(out)


def levenberg_asph(surfs, fnum, half_field, extra=None, iters=40, gaps=True):
    """apollo_lenses.levenberg, with each aspheric surface's A4 and A6 free
    too (the conic stays as given)."""
    import numpy as np
    free_c = [i for i, x in enumerate(surfs) if x[0] != 0.0]
    free_d = [i for i, x in enumerate(surfs) if gaps and x[2] is None and i < len(surfs) - 1]
    free_a = [i for i, x in enumerate(surfs) if asph(x)]

    def build(v):
        trial = [list(x) for x in surfs]
        for k, i in enumerate(free_c):
            trial[i][0] = 1.0 / v[k] if abs(v[k]) > 1e-9 else 1e9
        for k, i in enumerate(free_d):
            trial[i][1] = max(0.05, v[len(free_c) + k])
        base = len(free_c) + len(free_d)
        for k, i in enumerate(free_a):
            conic, terms = asph(trial[i])
            terms = list(terms) + [0.0] * (5 - len(terms))
            terms[0] = v[base + 2 * k] * 1e-6
            terms[1] = v[base + 2 * k + 1] * 1e-9
            trial[i] = trial[i][:4] + [(conic, terms)]
        return scaled(trial, 100.0)

    def resid(v):
        try:
            t = build(v)
            r = al.residuals(t, fnum, half_field)
            if r is None:
                return None
            if extra:
                r = np.concatenate([r, extra(t)])
            return r
        except Exception:
            return None
    v = [1.0 / surfs[i][0] for i in free_c] + [surfs[i][1] for i in free_d]
    for i in free_a:
        terms = list(asph(surfs[i])[1]) + [0.0, 0.0]
        v += [terms[0] * 1e6, terms[1] * 1e9]
    v = np.array(v)
    r = resid(v)
    lam = 1e-3
    for it in range(iters):
        J = np.zeros((len(r), len(v)))
        for k in range(len(v)):
            h = 1e-7 if k < len(free_c) else 1e-6 * max(1.0, abs(v[k]))
            vp = v.copy()
            vp[k] += h
            rp = resid(vp)
            if rp is None or len(rp) != len(r):
                continue
            J[:, k] = (rp - r) / h
        g = J.T @ r
        A = J.T @ J
        for _ in range(10):
            step = np.linalg.solve(A + lam * np.diag(np.diag(A) + 1e-12), -g)
            rn = resid(v + step)
            if rn is not None and len(rn) == len(r) and rn @ rn < r @ r:
                v, r = v + step, rn
                lam = max(lam / 3.0, 1e-9)
                break
            lam *= 4.0
        print(f"  LM {it}: rms {math.sqrt(r @ r / len(r)) * 100:.5f} mm at f=100", file=sys.stderr)
    return build(v)


# The Noctilux at f = 100, the start for the other fast aspheric Gausses.
NOCTILUX12_100 = scaled(NOCTILUX12, 100.0)

# Leica Noctilux 50 mm f/0.95 (2008): 8 elements in 5 groups, two aspheric
# surfaces, high-index lanthanum glasses and anomalous dispersion: built here
# from the f/1.2's layout with a second front lens and the rear lens split
# into a cemented pair whose last surface is aspheric.
NOCTI095_START = [
    list(NOCTILUX12_100[0]), list(NOCTILUX12_100[1]),
    S(200.0, 6.0, (1.8830, 40.8)), S(500.0, 0.4),
    list(NOCTILUX12_100[2]), list(NOCTILUX12_100[3]), list(NOCTILUX12_100[4]),
    list(NOCTILUX12_100[5]),
    list(NOCTILUX12_100[6]), list(NOCTILUX12_100[7]), list(NOCTILUX12_100[8]),
    S(140.0, 13.0, (1.8830, 40.8)), S(-250.0, 3.0, "n-kzfs4"),
    S(-107.2, 0.0, None, False) + [NOCTILUX12_100[10][4]],
]

# Canon K35 55 mm T1.3 (1970s): from Canon's aspheric FD 55 mm f/1.2 line, a
# Gauss with one aspheric surface (the front of the first lens): built from
# the Noctilux layout with its rear aspheric made spherical and a second rear
# lens, 7 elements in 5 groups.
K35_55_START = [list(_x) for _x in NOCTILUX12_100[:10]] + [
    S(NOCTILUX12_100[10][0] * 1.6, 0.4),
    S(300.0, 5.0, (1.6935, 53.3)), S(-900.0, 0.0),
]

# Canon K35 85 mm T1.3: a long Gauss, 6 elements in 5 groups, one aspheric
# surface (the front of the first lens).
K35_85_START = [
    list(NOCTILUX12_100[0]), list(NOCTILUX12_100[1]),
    list(NOCTILUX12_100[2]), list(NOCTILUX12_100[3]), list(NOCTILUX12_100[4]),
    list(NOCTILUX12_100[5]),
    S(-44.96, 3.1, (1.7174, 29.5)), S(-200.0, 0.4),
    S(-500.0, 14.0, (1.8830, 40.8)), S(-66.44, 0.1),
    S(117.9, 11.7, (1.7880, 47.4)), S(-260.0, 0.0),
]


def reconstruction(start, fnum, half_fields, track=None, bfd_min=None, bfd_max=None, iters=40, gaps=True, more=None):
    """Optimizes at each half field (radians) in turn, so a wide lens is
    opened out from a start that only covers a narrower field."""
    import numpy as np
    surfs = start
    for half_field in half_fields:
        base = al.edge_and_track(fnum, half_field, track, bfd_min)

        def extra(s, base=base):
            out = base(s)
            if bfd_max is not None:
                _, bfd = paraxial(s)
                out = np.concatenate([out, [max(0.0, bfd - bfd_max) * 0.002]])
            if more is not None:
                out = np.concatenate([out, more(s)])
            return out
        if any(asph(x) for x in surfs):
            surfs = levenberg_asph(surfs, fnum, half_field, extra, iters, gaps)
        else:
            surfs = al.levenberg(surfs, fnum, half_field, extra, iters, gaps)
    return surfs


# The lenses: name, description, surfaces at f = 100 (or a start and its
# optimizer settings), focal length, f-number, half field (degrees), status.
COOKE_XV_START = COOKE_XV_FRONT[:-1] + [S(COOKE_XV_FRONT[-1][0], 5.0)] + [stop(5.0)] + COOKE_XV_REAR

RECON = {
    # name: (start, f-number, half fields (degrees, optimized in turn),
    #        largest track, smallest and largest back focus), all at f = 100
    "petzval-portrait": (PETZVAL_START, 3.6, (15.0,), None, 30.0, None),
    "chevalier-landscape": (CHEVALIER_START, 15.0, (22.0,), None, 60.0, None),
    "biotar-58mm": (BIOTAR14, 2.0, (16.0,), None, 65.0, None),
    "super-baltar-50mm": (DG_START, 2.3, (12.0,), None, 50.0, None),
    "nikkor-p-105mm": (SONNAR105_START, 2.5, (8.0, 12.0), 115.0, 35.0, None),
    "nikkor-105mm": (XENOTAR105_START, 2.5, (12.0,), None, 35.0, None),
    "summicron-35mm": (SUMMICRON35_START, 2.0, (20.0, 24.0), None, 60.0, None),
    "planar-50mm-f0.7": (PLANAR07_START, 0.7, (6.0,), None, 6.0, 12.0),
    "cooke-xv": (COOKE_XV_START, 6.8, (20.0,), None, 70.0, None),
    "goerz-artar": (ARTAR_START, 9.0, (16.0, 23.0), None, 70.0, None),
    "zeiss-protar": (PROTAR_START, 7.2, (28.0,), None, 70.0, None),
    "plasmat-150mm": (PLASMAT_START, 5.6, (20.0, 29.0), None, 70.0, None),
    "big-shot-220mm": (MENISCUS_START, 29.0, (15.0,), None, 70.0, None),
    "colorpack-114mm": (TRIPLET_START, 8.8, (20.0, 28.0), None, 70.0, None),
    "sx-70-116mm": (TESSAR_START, 8.0, (20.0, 26.0), None, 60.0, None),
}

# 2026-alpha-0.29.2: the aspheric reconstructions (their A4 and A6 free too).
RECON_ASPHERIC = {
    "noctilux-50mm-f0.95": (NOCTI095_START, 0.95, (12.0, 18.0), None, 36.0, None),
    "k35-55mm": (K35_55_START, 1.2, (12.0, 16.0), None, 60.0, None),
    "k35-85mm": (K35_85_START, 1.3, (10.0, 14.0), None, 55.0, None),
}


def main():
    if "--lm" in sys.argv:
        names = sys.argv[sys.argv.index("--lm") + 1:]
        for name in names:
            start, fnum, hfs, track, bfd_min, bfd_max = RECON[name] if name in RECON else RECON_ASPHERIC[name]
            print(f"{name}:", file=sys.stderr)
            # A convertible's cells keep their spacing, so each works alone.
            out = reconstruction(start, fnum, [math.radians(h) for h in hfs], track, bfd_min, bfd_max,
                                 gaps=(name != "cooke-xv"), more=convertible_extra if name == "cooke-xv" else None)
            print(f"# {name}")
            print("[")
            for x in out:
                r, d, g, st = x[:4]
                tail = f" + [{asph(x)!r}]" if asph(x) else ""
                print(f"    S({r:.4f}, {d:.4f}, {g!r}, {st}){tail},")
            print("]")
        return


if __name__ == "__main__" and "--lm" in sys.argv:
    main()


# --- The optimized reconstructions ------------------------------------------
# What --lm NAME prints, pasted here so the tables come out the same every
# time (each at f = 100; the script scales it).
RESULTS = {
    "noctilux-50mm-f0.95": [
        S(405.3802, 16.8537, (1.81264, 45.2), False) + [(0.0, [-7.784696932163153e-08, -4.287898917468184e-12, 1.3723515584733043e-15, -3.8854324468215004e-19, 4.092267654198733e-23])],
        S(291.8176, 0.0522, None, False),
        S(277.2633, 7.7857, (1.883, 40.8), False),
        S(-1479.3850, 0.0522, None, False),
        S(66.7068, 29.2994, (1.88978, 40.5), False),
        S(492.4826, 5.4450, (1.77793, 25.9), False),
        S(45.0578, 15.3499, None, False),
        S(0.0000, 8.3150, None, True),
        S(-72.5534, 4.0189, (1.83106, 30.0), False),
        S(56.1918, 23.4655, (1.88978, 40.5), False),
        S(-94.2091, 0.0522, None, False),
        S(87.0991, 16.8689, (1.883, 40.8), False),
        S(-226.6897, 3.8928, 'n-kzfs4', False),
        S(498.5002, 0.0000, None, False) + [(0.0, [3.683107891643553e-07, 1.7946002802273654e-11, -2.581912764319888e-15, 5.242322926177597e-19, 3.138395892487087e-22])],
    ],
    "k35-55mm": [
        S(172.5523, 14.5345, (1.81264, 45.2), False) + [(0.0, [-6.617811663893901e-08, -4.255727000155036e-12, 3.868259506173874e-15, -1.4725680106669922e-18, 2.0853828988554444e-22])],
        S(660.7879, 0.0571, None, False),
        S(59.7433, 25.2677, (1.88978, 40.5), False),
        S(105.0260, 4.6958, (1.77793, 25.9), False),
        S(37.9172, 15.5601, None, False),
        S(0.0000, 8.3914, None, True),
        S(-49.0790, 3.4659, (1.83106, 30.0), False),
        S(59.9643, 20.2365, (1.88978, 40.5), False),
        S(-68.8497, 0.0571, None, False),
        S(148.5023, 13.0811, (1.68815, 54.6), False),
        S(-215.8192, 0.0571, None, False),
        S(95.3699, 5.5953, (1.6935, 53.3), False),
        S(181.6092, 0.0000, None, False),
    ],
    "k35-85mm": [
        S(85.5958, 13.2590, (1.81264, 45.2), False) + [(0.0, [-1.0421143754753082e-07, -3.243602630825865e-11, 7.357670073272565e-15, -3.3657244532135407e-18, 5.727531574877303e-22])],
        S(183.3709, 0.0585, None, False),
        S(59.5328, 23.0503, (1.88978, 40.5), False),
        S(807.5330, 4.2837, (1.77793, 25.9), False),
        S(33.6181, 12.0435, None, False),
        S(0.0000, 6.3997, None, True),
        S(-49.1841, 3.1646, (1.7174, 29.5), False),
        S(125.3146, 0.0585, None, False),
        S(116.8832, 14.2919, (1.883, 40.8), False),
        S(-69.5946, 0.0585, None, False),
        S(132.3088, 11.9439, (1.788, 47.4), False),
        S(-232.6080, 0.0000, None, False),
    ],
    "cooke-xv": [
        S(50.0628, 4.3727, (1.611, 58.8), False),
        S(119.1707, 2.1863, (1.576, 41.0), False),
        S(26.2651, 5.8302, (1.611, 58.8), False),
        S(64.2371, 7.2878, None, False),
        S(0.0000, 7.2878, None, True),
        S(-51.6772, 5.8302, (1.611, 58.8), False),
        S(-27.7430, 2.1863, (1.576, 41.0), False),
        S(565.9227, 4.3727, (1.611, 58.8), False),
        S(-37.6522, 0.0000, None, False),
    ],
    "planar-50mm-f0.7": [
        S(170.0031, 22.3111, (1.64238, 48.0), False),
        S(1127.9841, 0.1038, None, False),
        S(98.9356, 32.2733, (1.62306, 56.9), False),
        S(-215.8685, 10.4810, (1.57566, 41.2), False),
        S(58.1024, 23.1707, None, False),
        S(0.0000, 31.0347, None, True),
        S(-74.4523, 10.4810, (1.6727, 32.2), False),
        S(64.6490, 44.0411, (1.64238, 48.0), False),
        S(-123.2304, 0.1038, None, False),
        S(121.5959, 28.8488, (1.64238, 48.0), False),
        S(-621.1197, 51.7426, None, False),
        S(64.0998, 29.0563, (1.744, 44.9), False),
        S(433.7785, 0.1038, None, False),
        S(60.5402, 24.9054, (1.744, 44.9), False),
        S(38.5073, 0.0000, None, False),
    ],
    "biotar-58mm": [
        S(70.5017, 9.3730, (1.64238, 48.0), False),
        S(182.6797, 0.0436, None, False),
        S(39.0472, 13.5582, (1.62306, 56.9), False),
        S(-353.7994, 4.4031, (1.57566, 41.2), False),
        S(25.2044, 17.7433, None, False),
        S(0.0000, 9.0026, None, True),
        S(-33.1431, 4.4031, (1.6727, 32.2), False),
        S(49.2049, 18.5019, (1.64238, 48.0), False),
        S(-45.9552, 0.0436, None, False),
        S(109.5889, 12.1195, (1.64238, 48.0), False),
        S(-107.7524, 0.0000, None, False),
    ],
    "super-baltar-50mm": [
        S(53.1296, 6.9111, (1.67, 47.1), False),
        S(117.1462, 9.1612, None, False),
        S(34.1385, 7.3982, (1.67, 47.1), False),
        S(168.7316, 6.0196, (1.699, 30.1), False),
        S(23.7651, 5.6138, None, False),
        S(0.0000, 22.1326, None, True),
        S(-25.2183, 2.1689, (1.603, 38.0), False),
        S(111.1418, 11.1478, (1.658, 57.3), False),
        S(-38.3235, 0.0460, None, False),
        S(249.7781, 5.9185, (1.717, 48.0), False),
        S(-73.7475, 0.0000, None, False),
    ],
    "summicron-35mm": [
        S(192.7951, 12.9453, (1.691, 54.7), False),
        S(796.5392, 5.7665, None, False),
        S(114.1909, 15.5344, (1.691, 54.7), False),
        S(246.7289, 2.6270, None, False),
        S(82.3618, 23.3016, (1.691, 54.7), False),
        S(122.5485, 6.4726, (1.6477, 33.8), False),
        S(38.0154, 22.5687, None, False),
        S(0.0000, 2.9416, None, True),
        S(-37.9330, 6.4726, (1.62, 36.4), False),
        S(-1860.9949, 23.3016, (1.691, 54.7), False),
        S(-60.5607, 0.2731, None, False),
        S(2406.4692, 12.9453, (1.691, 54.7), False),
        S(-118.0523, 0.5623, None, False),
        S(145.7910, 10.3563, (1.691, 54.7), False),
        S(-263.0612, 0.0000, None, False),
    ],
    "petzval-portrait": [
        S(81.2474, 7.3486, (1.5175, 60.5), False),
        S(-36.4674, 2.3096, (1.576, 41.0), False),
        S(-1081.5063, 11.8673, None, False),
        S(0.0000, 27.1934, None, True),
        S(92.8246, 2.3096, (1.576, 41.0), False),
        S(41.1610, 7.3636, None, False),
        S(53.4009, 5.7739, (1.5175, 60.5), False),
        S(-117.5538, 0.0000, None, False),
    ],
    "chevalier-landscape": [
        S(0.0000, 21.0351, None, True),
        S(-200.1338, 1.8061, (1.576, 41.0), False),
        S(51.9606, 3.6122, (1.5175, 60.5), False),
        S(-37.4184, 0.0000, None, False),
    ],
    "goerz-artar": [
        S(31.0724, 2.6057, 'n-fk51a', False),
        S(-535.4460, 9.9234, None, False),
        S(-39.7761, 1.0423, 'n-kzfs4', False),
        S(36.1639, 1.6267, None, False),
        S(0.0000, 0.0272, None, True),
        S(14.5300, 1.0423, 'n-kzfs4', False),
        S(14.1104, 6.3163, None, False),
        S(66.6043, 2.6057, 'n-fk51a', False),
        S(-31.3382, 0.0000, None, False),
    ],
    "nikkor-105mm": [
        S(58.0239, 9.6933, (1.691, 54.7), False),
        S(112.5163, 2.9734, None, False),
        S(36.0434, 12.4628, (1.691, 54.7), False),
        S(127.7783, 3.4619, (1.6477, 33.8), False),
        S(24.2678, 7.5056, None, False),
        S(0.0000, 23.5981, None, True),
        S(-24.7396, 3.4619, (1.6477, 33.8), False),
        S(-367.7512, 9.6933, (1.691, 54.7), False),
        S(-35.2338, 2.6165, None, False),
        S(143.0423, 6.9238, (1.691, 54.7), False),
        S(-92.5306, 0.0000, None, False),
    ],
    "nikkor-p-105mm": [
        S(83.2500, 14.1184, (1.6204, 60.3), False),
        S(359.8694, 0.0539, None, False),
        S(43.5592, 16.1354, (1.691, 54.7), False),
        S(75.8086, 10.0846, (1.6204, 60.3), False),
        S(-33.7405, 5.0423, (1.6477, 33.8), False),
        S(26.5844, 2.7713, None, False),
        S(0.0000, 19.9940, None, True),
        S(76.9833, 12.1015, (1.691, 54.7), False),
        S(-929.4868, 0.0000, None, False),
    ],
    "zeiss-protar": [
        S(45.3257, 4.4989, (1.516, 60.0), False),
        S(-53.5864, 2.6993, (1.548, 45.8), False),
        S(67.9005, 12.9155, None, False),
        S(0.0000, 10.4480, None, True),
        S(-101.1571, 2.6993, (1.548, 45.8), False),
        S(119.7808, 6.7483, (1.611, 58.8), False),
        S(-48.4462, 0.0000, None, False),
    ],    "plasmat-150mm": [
        S(39.3567, 6.4848, (1.6204, 60.3), False),
        S(88.2310, 0.7294, None, False),
        S(30.9139, 8.1060, (1.6204, 60.3), False),
        S(52.0808, 2.4318, (1.6034, 38.0), False),
        S(18.7694, 14.6534, None, False),
        S(0.0000, 16.3468, None, True),
        S(-25.6027, 2.4318, (1.6034, 38.0), False),
        S(-281.0524, 8.1060, (1.6204, 60.3), False),
        S(-30.0680, 0.0597, None, False),
        S(-1708.0418, 6.4848, (1.6204, 60.3), False),
        S(-61.4513, 0.0000, None, False),
    ],
    "big-shot-220mm": [
        S(0.0000, 6.8387, None, True),
        S(-24.1717, 2.8282, (1.4917, 57.4), False),
        S(-16.8303, 0.0000, None, False),
    ],
    "colorpack-114mm": [
        S(28.7358, 3.3307, (1.6204, 60.3), False),
        S(359.7230, 6.4235, None, False),
        S(-61.2772, 0.9992, (1.62, 36.4), False),
        S(29.6058, 1.7965, None, False),
        S(0.0000, 6.5187, None, True),
        S(153.8445, 2.9144, (1.6204, 60.3), False),
        S(-44.5953, 0.0000, None, False),
    ],
    "sx-70-116mm": [
        S(28.9337, 2.8669, (1.6204, 60.3), False),
        S(619.5070, 5.9913, None, False),
        S(-66.8875, 0.8601, (1.5814, 40.8), False),
        S(27.8219, 1.6352, None, False),
        S(0.0000, 9.5391, None, True),
        S(317.2401, 0.8601, (1.5481, 45.8), False),
        S(46.8887, 2.8669, (1.6204, 60.3), False),
        S(-48.3505, 0.0000, None, False),
    ],
}


# name, description, surfaces at f = 100, focal length, f-number, half field
# the semi-apertures are worked out for (degrees), status.
def lenses():
    return [
        ("petzval-portrait", "Petzval portrait lens, 150 mm f/3.6 (1840): cemented achromat, stop, air-spaced pair",
         RESULTS["petzval-portrait"], 150.0, 3.6, 20.0, "reconstruction"),
        ("chevalier-landscape", "Chevalier landscape lens, 380 mm f/15 (1839): the Giroux daguerreotype camera's achromat",
         RESULTS["chevalier-landscape"], 380.0, 15.0, 20.0, "reconstruction"),
        ("speed-panchro-50mm", "Cooke Speed Panchro 50 mm f/2 (US 1,955,591 example, Lee): 6 elements, 4 groups",
         SPEED_PANCHRO, 50.0, 2.0, 17.5, "patent example"),
        ("sonnar-50mm-f1.5", "Zeiss Sonnar 50 mm f/1.5 (US 1,975,678, Bertele, 1932): 7 elements, 3 groups",
         SONNAR15, 50.0, 1.5, 21.0, "patent example"),
        ("helios-40-85mm", "Helios 40 85 mm f/1.5: the Biotar f/1.4 of US 1,786,916 Ex. 2 (Merte) at 85 mm and f/1.5",
         BIOTAR14, 85.0, 1.5, 14.3, "patent example"),
        ("helios-44-2-58mm", "Helios 44-2 58 mm f/2 (the Biotar 58/2): Merte's Biotar reoptimized for f/2 on 35 mm",
         RESULTS["biotar-58mm"], 58.0, 2.0, 20.5, "reconstruction"),
        ("super-baltar-50mm", "Bausch & Lomb Super Baltar 50 mm f/2.3: a double Gauss, 6 elements, 4 groups",
         RESULTS["super-baltar-50mm"], 50.0, 2.3, 15.0, "reconstruction"),
        ("nikkor-p-105mm", "Nikkor-P 105 mm f/2.5 (Wakimoto, 1954): a Sonnar, 5 elements, 3 groups",
         RESULTS["nikkor-p-105mm"], 105.0, 2.5, 11.6, "reconstruction"),
        ("nikkor-105mm", "Nikkor 105 mm f/2.5 (Shimizu, 1971): a Xenotar type, 5 elements, 4 groups",
         RESULTS["nikkor-105mm"], 105.0, 2.5, 11.6, "reconstruction"),
        ("summicron-35mm", "Leica Summicron 35 mm f/2 (1958, eight elements): 8 elements, 6 groups",
         RESULTS["summicron-35mm"], 35.0, 2.0, 31.7, "reconstruction"),
        ("planar-50mm-f0.7", "Zeiss Planar 50 mm f/0.7 (1966): the Barry Lyndon lens, its rear element 4 mm from the film",
         RESULTS["planar-50mm-f0.7"], 50.0, 0.7, 15.0, "reconstruction"),
        ("cooke-xv-312mm", "Cooke Series XV triple convertible, both cells: 312 mm f/6.8 on 8 x 10",
         RESULTS["cooke-xv"], 312.0, 6.8, 27.0, "reconstruction"),
        ("cooke-xv-front", "Cooke Series XV, front cell alone (the stop behind it), f/12.5",
         ("cell", "front"), None, 12.5, 20.0, "reconstruction"),
        ("cooke-xv-rear", "Cooke Series XV, rear cell alone (the stop in front of it), f/12.5",
         ("cell", "rear"), None, 12.5, 20.0, "reconstruction"),
        ("goerz-artar-300mm", "Goerz Artar 300 mm f/9: an apochromatic dialyte, 4 air-spaced elements (modern glass)",
         RESULTS["goerz-artar"], 300.0, 9.0, 23.0, "reconstruction"),
        ("zeiss-protar-200mm", "Zeiss Protar 200 mm f/7.2 (Rudolph, 1890): the first anastigmat, 4 elements, 2 groups",
         RESULTS["zeiss-protar"], 200.0, 7.2, 28.0, "reconstruction"),
        # 2026-alpha-0.29.9: the normal lens of a 4 x 5 landscape kit (the Apo-Sironar and Symmar
        # are Plasmats), for the Maroon Bells in John Fielder's manner.
        ("plasmat-150mm", "Plasmat 150 mm f/5.6 (the type of the Symmar-S, Sironar-N and Nikkor-W): 6 elements, 4 groups, on 4 x 5",
         RESULTS["plasmat-150mm"], 150.0, 5.6, 29.0, "reconstruction"),
        # 2026-alpha-0.29.7: the Taylor Hobson Cooke Ortals on the BBC's Pye Mk III turrets. No Ortal
        # prescription is published; Taylor Hobson's Speed Panchro design stands in, scaled to each
        # focal length and stopped to each Ortal's maximum aperture, its field the 3-inch image
        # orthicon's 32 x 24 mm raster.
        ("cooke-ortal-50mm", "Taylor Hobson Cooke Ortal 50 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in",
         SPEED_PANCHRO, 50.0, 2.0, 21.8, "stand-in"),
        ("cooke-ortal-75mm", "Taylor Hobson Cooke Ortal 75 mm f/2 (television, about 1955): the Speed Panchro design as a stand-in",
         SPEED_PANCHRO, 75.0, 2.0, 14.9, "stand-in"),
        ("cooke-ortal-127mm", "Taylor Hobson Cooke Ortal 127 mm f/2.8 (television, about 1955): the Speed Panchro design as a stand-in",
         SPEED_PANCHRO, 127.0, 2.8, 9.0, "stand-in"),
        ("cooke-ortal-203mm", "Taylor Hobson Cooke Ortal 203 mm f/4 (television, about 1955): the Speed Panchro design as a stand-in",
         SPEED_PANCHRO, 203.0, 4.0, 5.7, "stand-in"),
        # 2026-alpha-0.29.10: Polaroid's lenses. None is published; each is the type the
        # cameras' literature names, optimized here. The Swinger's single element was
        # optimized at f/29 over the Big Shot's narrower field and is used as it is at
        # f/12 over the Swinger's wider one, as soft as a box camera's.
        ("swinger-100mm", "Polaroid Swinger 100 mm f/12 (1965): a single acrylic meniscus behind its stop",
         RESULTS["big-shot-220mm"], 100.0, 12.0, 28.0, "reconstruction"),
        ("colorpack-114mm", "Polaroid Colorpack 114 mm f/8.8 (1969): a three-element glass triplet",
         RESULTS["colorpack-114mm"], 114.0, 8.8, 28.0, "reconstruction"),
        ("big-shot-220mm", "Polaroid Big Shot 220 mm f/29 (1971): a single acrylic meniscus, fixed at about 1 m",
         RESULTS["big-shot-220mm"], 220.0, 29.0, 15.0, "reconstruction"),
        ("sx-70-116mm", "Polaroid SX-70 116 mm f/8 (1972): four glass elements, a Tessar type, focused by its front element",
         RESULTS["sx-70-116mm"], 116.0, 8.0, 26.0, "reconstruction"),
        # 2026-alpha-0.29.2: aspheric lenses.
        ("noctilux-50mm-f1.2", "Leica Noctilux 50 mm f/1.2 (US 3,459,468, Marx and Sindel, 1966): 6 elements, 4 groups, 2 aspheric",
         NOCTILUX12, 50.0, 1.2, 22.5, "patent example"),
    ] + [entry for entry in ASPHERIC_LENSES if entry[2] is not None]


ASPHERIC_LENSES = [
    ("noctilux-50mm-f0.95", "Leica Noctilux 50 mm f/0.95 (2008): 8 elements, 5 groups, 2 aspheric",
     RESULTS.get("noctilux-50mm-f0.95"), 50.0, 0.95, 22.5, "reconstruction"),
    ("k35-55mm", "Canon K35 55 mm T1.3: a Gauss with one aspheric surface, from Canon's FD 55 mm f/1.2 AL line",
     RESULTS.get("k35-55mm"), 55.0, 1.2, 21.0, "reconstruction"),
    ("k35-85mm", "Canon K35 85 mm T1.3: a long Gauss with one aspheric surface",
     RESULTS.get("k35-85mm"), 85.0, 1.3, 14.0, "reconstruction"),
]


def cooke_cell(which):
    """A Series XV cell alone, at the scale the combined lens has at 312 mm:
    the front cell with the stop behind it, the rear with it in front."""
    front, rear = cells_of(al.scaled(RESULTS["cooke-xv"], 312.0))
    return front if which == "front" else rear


def apertures(surfs, fnum, half_field):
    """Each surface's semi-aperture, as apollo_lenses.apertures works it out
    (the furthest the axial pencil, and pencils across the field vignetted
    down to 60% at its edge, reach, plus 3%), but found by scanning entry
    heights rather than
    aiming at the stop, so a lens whose rays the aiming loses (a wide-angle
    double Gauss) still gets its apertures, and every field the lens
    reaches is let through."""
    sr = al.stop_radius(surfs, fnum)
    si = al.stop_index(surfs)
    zs = vertices(surfs)
    efl, _ = paraxial(surfs)
    reach = [0.0] * len(surfs)
    span = max(abs(efl), 1.0) * 1.5
    for frac_field, rim in ((0.0, 1.0), (0.25, 0.95), (0.5, 0.85), (0.75, 0.72), (1.0, 0.6)):
        ang = half_field * frac_field
        d = [0.0, math.sin(ang), math.cos(ang)]
        for k in range(1201):
            y = -span + 2.0 * span * k / 1200.0
            res = al.trace(surfs, [0.0, y, zs[0] - 10.0], d, al.WL_D)
            if res is None or abs(res[0][si][1]) > sr * rim:
                continue
            for i, p in enumerate(res[0]):
                reach[i] = max(reach[i], abs(p[1]))
    out = []
    for i, srf in enumerate(surfs):
        a = reach[i] * 1.03 + 0.1
        if srf[3]:
            a = sr * 1.0
        if srf[0] != 0.0:
            a = min(a, abs(srf[0]) * 0.98)
        out.append(a)
    return out, sr


def report(name, surfs, focal, fnum, half_field):
    if focal is None:
        s = cooke_cell(surfs[1])
        focal, _ = paraxial(s)
    else:
        s = al.scaled(surfs, focal)
    efl, bfd = paraxial(s)
    hf = math.radians(half_field)
    ap, sr = apertures(s, fnum, hf)
    zimg = vertices(s)[-1] + bfd
    dist = []
    for fr in (0.5, 1.0):
        h = al.image_height(s, hf * fr, zimg)
        ideal = efl * math.tan(hf * fr)
        dist.append(100.0 * (abs(h) - ideal) / ideal if h is not None else float("nan"))
    sp = al.spot(s, fnum, hf, strict=False)
    print(f"{name:20s} EFL {efl:8.3f}  BFD {bfd:7.2f}  length {vertices(s)[-1]:7.2f}  stop r {sr:6.3f}"
          f"  distortion {dist[0]:+.2f}% / {dist[1]:+.2f}%  RMS spot {sp * 1000:7.1f} um", file=sys.stderr)
    return s, ap


def table(ident, s, ap):
    print(f"    const CLens::SSurface s_ao{ident}[] =")
    print("    {")
    for surf, a in zip(s, ap):
        r, d, glass, isstop = surf[:4]
        if glass is None:
            n, v, g = 1.0, 0.0, "CLens::GLASS_NONE"
        elif isinstance(glass, str):
            n, v, g = al.sellmeier(glass, al.WL_D), 0.0, f"{GLASS_NUMBER[glass]:2d} /* {glass} */"
        else:
            n, v, g = glass[0], glass[1], "CLens::GLASS_NONE"
        tail = ""
        if asph(surf):
            k, terms = asph(surf)
            terms = list(terms) + [0.0] * (5 - len(terms))
            tail = f", {k:.6g}, {{ " + ", ".join(f"{t:.10g}" for t in terms) + " }"
        print(f"        {{ {r:10.4f}, {d:8.4f}, {n:.5f}, {a:7.3f}, {'TRUE ' if isstop else 'FALSE'}, {v:5.2f}, {g}{tail} }},")
    print("    };")


def tables():
    entries = []
    out = []
    for name, desc, surfs, focal, fnum, half_field, status in lenses():
        s, ap = report(name, surfs, focal, fnum, half_field)
        ident = "".join(w.capitalize() for w in name.replace("-", " ").replace(".", "").split())
        import io
        import contextlib
        buf = io.StringIO()
        with contextlib.redirect_stdout(buf):
            print(f"        // {desc} ({status}).")
            table(ident, s, ap)
            print()
        out.append(buf.getvalue())
        entries.append(f'        {{ "{name}", "{desc} ({status})",\n'
                       f'          s_ao{ident}, (int)( sizeof( s_ao{ident} ) / sizeof( s_ao{ident}[ 0 ] ) ) }},')
    return "".join(out), "\n".join(entries) + "\n"


def write(path):
    body, entries = tables()
    src = open(path).read()

    def splice(src, begin, end, text):
        i = src.index(begin) + len(begin)
        j = src.index(end)
        return src[:i] + "\n" + text + src[j:]
    src = splice(src, "    // BEGIN HISTORIC LENSES (tools/historic_lenses.py --write)", "    // END HISTORIC LENSES", body)
    src = splice(src, "        // BEGIN HISTORIC ENTRIES", "        // END HISTORIC ENTRIES", entries)
    open(path, "w").write(src)


if __name__ == "__main__" and "--lm" not in sys.argv:
    if "--write" in sys.argv:
        write(sys.argv[sys.argv.index("--write") + 1])
    else:
        body, entries = tables()
        if "--table" in sys.argv:
            print(body)
            print(entries)
