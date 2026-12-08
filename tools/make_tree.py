#!/usr/bin/env python3
"""Grow a tree mesh by recursive branching, for Ray scenes.

usage: make_tree.py --species NAME --out TREE.glb [--seed N] [--list]

Writes TREE_trunk.glb (the wood) and TREE_crown.glb (the leaves or needles), and TREE_tips.glb
(new growth of its own color: a blue spruce's silvery tips) where a species has it, standing on the
origin and 1 unit tall, in Ray's axes (x east, y up, z north), so a scene can give each its own
material and scale an instance by the tree's height in meters.

The engine is the classic recursive branching (L-system) tree: a branch is a run of short
segments; at its end, and for some species along its length, it splits into children, each
shorter and thinner by the species' ratios and turned out by its split angle plus a little noise,
until a branch is too short or too deep, where it puts out leaves. Three modifiers make it look
grown rather than drawn:

  tropism    each segment bends a little toward the sky (light-seeking, positive) or the ground
             (the weight of a willow's or spruce's branches, negative);
  da Vinci   a parent's cross-section is the sum of its children's, so a child's radius is the
             parent's times sqrt(its share of the length);
  leader     excurrent trees (conifers) keep a straight central stem that puts out whorls of
             near-flat branches, longest low down, so the crown comes out a cone.

The species (see SPECIES) differ only in their numbers, after the usual table: oak (wide 30-50
degree splits, 0.7-0.8 length, 2-4 children, little tropism), pine and spruce (a leader with flat
60-90 degree whorls, 0.5-0.6 length), weeping willow (narrow 15-25 degree splits, 0.85-0.9 length,
2 children, a strong pull down), birch and aspen (narrow 20-30 degree splits, 0.75 length, 2-3
children, reaching up).
"""

import argparse
import math
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from geotiff_terrain import write_glb  # noqa: E402

GOLDEN = math.radians(137.5)

# Lengths are in units of the trunk's first run; the whole tree is scaled to 1 tall at the end.
SPECIES = {
    'oak': dict(depth=7, children=(2, 4), split=(30, 50), length=(0.70, 0.80), radius=0.06,
                trunk=0.3, tropism=0.02, noise=14, segments=4, min_length=0.03,
                leaf_depth=4, leaf_size=0.07, leaves=8, leaf='broad', side_buds=1),
    'birch': dict(depth=7, children=(2, 3), split=(20, 30), length=(0.75, 0.75), radius=0.035,
                  trunk=0.3, tropism=0.06, noise=10, segments=4, min_length=0.025,
                  leaf_depth=3, leaf_size=0.05, leaves=7, leaf='broad', side_buds=2),
    # Quaking aspen (Populus tremuloides): a bone-straight central leader that keeps 0.85-0.95
    # of its length each step, a bare lower trunk (no limbs before depth 4), sparse weak side limbs
    # (1-2 a split, 15-30 degrees, 0.65-0.75 length) reaching up into a slender columnar crown,
    # and small round leaves only at the tips, on long petioles.
    'aspen': dict(central=True, depth=18, trunk_keep=0.9, bare=5, side_chance=0.8, side_ratio=0.5,
                  side_length=2.6, side_split=(20, 35), children=(1, 2), split=(15, 30),
                  length=(0.65, 0.75), radius=0.011, trunk=0.1, tropism=0.06, gnarl=0.03, noise=4,
                  segments=3, min_length=0.01, side_depth=5, leaf_size=0.013, leaves=36,
                  leaf='round'),
    # A shrub (the willows and currants along a mountain lake's shore): several stems from the
    # ground, splitting wide, leafy all over, about as wide as it is tall.
    'shrub': dict(stems=(4, 7), depth=4, children=(2, 3), split=(25, 45), length=(0.68, 0.78),
                  radius=0.02, trunk=0.35, tropism=0.05, noise=16, segments=3, min_length=0.03,
                  leaf_depth=2, leaf_size=0.07, leaves=10, leaf='broad'),
    # A tuft of grass: blades from one point, arching out and bending over (no wood).
    'grass': dict(tuft=True, blades=(24, 36), lean=(10, 55), droop=0.6, width=0.045),
    'willow': dict(depth=9, children=(2, 3), split=(15, 25), length=(0.80, 0.86), radius=0.04,
                   trunk=0.25, tropism=-0.22, noise=14, segments=6, min_length=0.02,
                   leaf_depth=4, leaf_size=0.035, leaves=10, leaf='broad', spread=35),
    # Excurrent conifers: whorls off a leader, flat (pine) or drooping (spruce) branches.
    'pine': dict(leader=True, whorls=14, whorl=(3, 5), split=(60, 90), length=(0.50, 0.60),
                 radius=0.025, crown_base=0.35, branch=0.32, tropism=0.03, noise=10, segments=4,
                 depth=3, children=(2, 3), min_length=0.02, leaf_depth=1, leaf_size=0.05, leaves=5,
                 leaf='needles'),
    # Colorado blue spruce (Picea pungens): strict excurrent growth. The leader keeps 0.9 of its
    # length and 0.85 of its thickness each year and puts out a whorl of 4-6 near-flat branches
    # from the ground up, about half the length of the crown's radius there, with no wobble; the
    # branches split flat (+-25 degrees, 0.7) into fronds; low tiers dip at their tips, the top
    # ones angle up 10-15 degrees. Needles grow all round the twigs (a bottle brush), silvery
    # blue at the tips over a deep green inside.
    'blue_spruce': dict(whorled=True, years=26, trunk_keep=0.92, thick_keep=0.95, radius=0.022,
                        trunk=0.075, whorl=(4, 6), pitch=(78, 90), reach=0.4, frond_split=25,
                        frond_keep=0.7, depth=3, tropism=-0.05, top_lift=12, min_length=0.012,
                        segments=3, needle=0.026, needles=8, leaf='brush'),
    # Engelmann spruce: a narrow spire, whorls almost to the ground, branches out flat and
    # sagging, twigs hanging.
    'spruce': dict(leader=True, whorls=22, whorl=(4, 6), split=(75, 95), length=(0.5, 0.6),
                   radius=0.02, crown_base=0.06, branch=0.2, tropism=-0.05, noise=12, segments=4,
                   depth=3, children=(2, 3), min_length=0.012, leaf_depth=1, leaf_size=0.035,
                   leaves=4, leaf='needles'),
}


def normalize(v):
    return v / np.linalg.norm(v)


def perpendicular(d):
    a = np.array([1.0, 0.0, 0.0]) if abs(d[0]) < 0.9 else np.array([0.0, 0.0, 1.0])
    return normalize(np.cross(d, a))


def rotate(v, axis, angle):
    """v turned by angle about the unit axis (Rodrigues)."""
    c, s = math.cos(angle), math.sin(angle)
    return v * c + np.cross(axis, v) * s + axis * np.dot(axis, v) * (1.0 - c)


class Mesh:
    def __init__(self):
        self.positions, self.triangles = [], []

    def tube(self, points, radii, sides):
        """A tapered tube along points, closed at its tip."""
        start = len(self.positions)
        d0 = normalize(points[1] - points[0])
        u = perpendicular(d0)
        for i, (p, r) in enumerate(zip(points, radii)):
            d = normalize(points[min(i + 1, len(points) - 1)] - points[max(i - 1, 0)])
            u = normalize(u - d * np.dot(u, d))            # carry the frame along without twisting
            w = np.cross(d, u)
            for k in range(sides):
                a = 2.0 * math.pi * k / sides
                self.positions.append(p + r * (math.cos(a) * u + math.sin(a) * w))
        for i in range(len(points) - 1):
            a, b = start + i * sides, start + (i + 1) * sides
            for k in range(sides):
                k1 = (k + 1) % sides
                self.triangles.append((a + k, a + k1, b + k))
                self.triangles.append((a + k1, b + k1, b + k))
        tip = len(self.positions)
        self.positions.append(points[-1] + normalize(points[-1] - points[-2]) * radii[-1])
        a = start + (len(points) - 1) * sides
        for k in range(sides):
            self.triangles.append((a + k, a + (k + 1) % sides, tip))

    def leaf(self, base, direction, side, size, width):
        """A diamond leaf (two triangles) from base along direction, spread along side."""
        s = len(self.positions)
        tip = base + direction * size
        mid = base + direction * size * 0.45
        self.positions += [base, mid + side * width * size, tip, mid - side * width * size]
        self.triangles += [(s, s + 1, s + 2), (s, s + 2, s + 3)]

    def arrays(self):
        p = np.array(self.positions, dtype=np.float64)
        t = np.array(self.triangles, dtype=np.int64)
        return p, t


class Tree:
    def __init__(self, species, seed):
        self.p = SPECIES[species]
        self.rng = np.random.default_rng(seed)
        self.wood, self.foliage, self.tips = Mesh(), Mesh(), Mesh()
        self.up = np.array([0.0, 1.0, 0.0])

    def uniform(self, pair):
        return self.rng.uniform(pair[0], pair[1])

    def run(self, start, direction, length, r0, r1, tropism=None, wander=0.04):
        """One branch: a bending run of segments. Returns its points and end direction."""
        p = self.p
        tropism = p['tropism'] if tropism is None else tropism
        n = p['segments']
        points, d = [start], direction.copy()
        for i in range(n):
            # Tropism pulls toward the sky (or down); a little noise wanders.
            d = normalize(d + self.up * tropism + self.rng.normal(0.0, wander, 3))
            points.append(points[-1] + d * (length / n))
        radii = np.linspace(r0, r1, n + 1)
        sides = 6 if r0 > 0.01 else (4 if r0 > 0.003 else 3)
        self.wood.tube(points, radii, sides)
        return points, d

    def leaves_on(self, points, direction, count):
        p = self.p
        for k in range(count):
            t = (k + 1) / count
            i = min(int(t * (len(points) - 1)), len(points) - 2)
            base = points[i] + (points[i + 1] - points[i]) * (t * (len(points) - 1) - i)
            if p['leaf'] == 'needles':
                # A flat spray of needles either side of the twig, sagging a little.
                side = normalize(np.cross(direction, self.up) + self.rng.normal(0, 0.2, 3))
                for sgn in (1.0, -1.0):
                    d = normalize(sgn * side + direction * 0.6 - self.up * 0.25)
                    self.foliage.leaf(base, d, normalize(np.cross(d, side) + direction * 0.3),
                                      p['leaf_size'] * self.rng.uniform(0.7, 1.2), 0.35)
            else:
                d = normalize(self.rng.normal(0.0, 1.0, 3) + direction * 0.8 - self.up * 0.3)
                side = perpendicular(d)
                side = rotate(side, d, self.rng.uniform(0, math.pi))
                self.foliage.leaf(base, d, side, p['leaf_size'] * self.rng.uniform(0.7, 1.3), 0.55)

    def branch(self, start, direction, length, radius, depth):
        p = self.p
        if depth > p['depth'] or length < p['min_length']:
            return
        n = int(self.rng.integers(p['children'][0], p['children'][1] + 1))
        shares = [self.uniform(p['length']) for _ in range(n)]
        # da Vinci: the parent's area is the sum of its children's, shared by length.
        total = sum(s * s for s in shares)
        child_r = [radius * s / math.sqrt(total) for s in shares]
        tip_r = max(child_r) if depth < p['depth'] else radius * 0.4
        # Young twigs bend most: a willow's limbs arch out, then its whips hang.
        bend = p['tropism'] * (depth / p['depth']) ** (2.0 if p['tropism'] < 0 else 0.5)
        points, d = self.run(start, direction, length, radius, tip_r, tropism=bend)
        if depth >= p['leaf_depth']:
            self.leaves_on(points, d, p['leaves'])
        # Side buds along the run, for crowns that leaf all along their branches.
        for _ in range(p.get('side_buds', 0) if depth >= 2 else 0):
            i = int(self.rng.integers(1, len(points) - 1))
            cd = rotate(d, perpendicular(d), math.radians(self.uniform(p['split'])))
            cd = rotate(cd, d, self.rng.uniform(0, 2 * math.pi))
            self.branch(points[i], cd, length * 0.45, tip_r * 0.5, depth + 2)
        roll = self.rng.uniform(0, 2 * math.pi)
        for k, (share, r) in enumerate(zip(shares, child_r)):
            # The first child carries on near the parent's line; the rest split off around it.
            angle = math.radians(self.uniform(p['split']) * (0.35 if k == 0 else 1.0)
                                 + (p.get('spread', 0) if depth <= 2 else 0)
                                 + self.rng.normal(0.0, p['noise']))
            cd = rotate(d, perpendicular(d), angle)
            cd = rotate(cd, d, roll + k * GOLDEN)
            self.branch(points[-1], normalize(cd), length * share, r, depth + 1)

    def central(self, start, direction, length, radius, depth):
        """Apical dominance: the leader carries on almost straight, keeping most of its length
        and thickness, and now and then puts out a much weaker side limb."""
        p = self.p
        if depth > p['depth'] or length < p['min_length']:
            return
        points, d = self.run(start, direction, length, radius, radius * p['trunk_keep'],
                             tropism=0.0, wander=p['gnarl'] * 0.25)
        if depth == p['depth']:
            self.tip_leaves(points[-1], d)
        limbs = 0
        if depth > p['bare'] and self.rng.random() < p['side_chance']:
            limbs = 2 if self.rng.random() < 0.35 else 1
        az0 = self.rng.uniform(0, 2 * math.pi)
        for j in range(limbs):
            az = az0 + j * math.pi + self.rng.normal(0, 0.4)
            sd = rotate(d, perpendicular(d), math.radians(self.uniform(p['side_split'])))
            sd = rotate(sd, d, az)
            self.limb_broad(points[-1], normalize(sd), length * p['side_ratio'] * p['side_length'],
                            radius * p['side_ratio'], 1)
        # A little wobble, pulled back toward plumb: aspen trunks are nearly ruler-straight.
        wobble = normalize(d + self.up * 0.3 + self.rng.normal(0.0, p['gnarl'], 3) * 0.5)
        self.central(points[-1], wobble, length * p['trunk_keep'], radius * p['trunk_keep'], depth + 1)

    def limb_broad(self, start, direction, length, radius, depth):
        """A side limb of a central-leader tree: 1-2 children a split, narrow, leaves at the
        tips only."""
        p = self.p
        if depth > p['side_depth'] or length < p['min_length']:
            return
        n = int(self.rng.integers(p['children'][0], p['children'][1] + 1))
        points, d = self.run(start, direction, length, radius, radius * 0.7, tropism=p['tropism'],
                             wander=p['gnarl'] * 2)
        if depth == p['side_depth'] or length * p['length'][1] < p['min_length']:
            self.tip_leaves(points[-1], d)
            return
        roll = self.rng.uniform(0, 2 * math.pi)
        for k in range(n):
            angle = math.radians(self.uniform(p['split']) * (0.3 if (k == 0 and n > 1) else 1.0))
            cd = rotate(d, perpendicular(d), angle)
            cd = rotate(cd, d, roll + k * GOLDEN)
            self.limb_broad(points[-1], normalize(cd), length * self.uniform(p['length']),
                            radius * 0.7, depth + 1)
        # A spur or two of leaves along the limb, so the crown isn't only tufts.
        if depth >= 2:
            self.tip_leaves(points[len(points) // 2], d, p['leaves'] // 2)

    def tip_leaves(self, at, direction, count=None):
        """Small round leaves hanging from long petioles in a loose cluster around a tip."""
        p = self.p
        count = p['leaves'] if count is None else count
        for _ in range(count):
            off = self.rng.normal(0.0, 1.0, 3)
            off = normalize(off) * p['leaf_size'] * self.rng.uniform(0.8, 2.5)
            base = at + off + direction * p['leaf_size'] * self.rng.uniform(0, 2)
            # Hanging on its petiole: mostly down and out, every leaf facing its own way.
            d = normalize(self.rng.normal(0.0, 1.0, 3) * 0.7 - self.up * 0.6)
            side = rotate(perpendicular(d), d, self.rng.uniform(0, math.pi))
            self.foliage.leaf(base, d, side, p['leaf_size'] * self.rng.uniform(0.8, 1.2), 0.9)

    def whorled(self):
        """A leader that grows year by year, a whorl of flat branches at each node."""
        p = self.p
        years = p['years']
        steps = [p['trunk'] * p['trunk_keep'] ** k for k in range(years)]
        height = sum(steps)
        at, r = np.zeros(3), p['radius']
        nodes = []
        for k, step in enumerate(steps):
            points, _ = self.run(at, self.up, step, r, r * p['thick_keep'], tropism=0.0, wander=0.0)
            at, r = points[-1], r * p['thick_keep']
            nodes.append((at.copy(), r))
        self.brush(at, self.up * p['needle'], p['needle'], tip=True)       # the leader's tip
        for k, (node, r) in enumerate(nodes[:-1]):
            frac = node[1] / height                            # 0 at the ground, 1 at the top
            reach = p['reach'] * (height - node[1]) * 0.8 + p['min_length']
            n = int(self.rng.integers(p['whorl'][0], p['whorl'][1] + 1))
            roll = k * GOLDEN
            # Low tiers out flat and dipping; the top few angling up.
            pitch = self.uniform(p['pitch']) - p['top_lift'] * max(0.0, frac - 0.7) / 0.3
            for i in range(n):
                az = roll + 2.0 * math.pi * i / n + self.rng.normal(0, 0.06)
                out = np.array([math.cos(az), 0.0, math.sin(az)])
                tilt = math.radians(90.0 - pitch)
                d = normalize(out * math.cos(tilt) + self.up * math.sin(tilt))
                droop = p['tropism'] * (1.0 - frac) * 2.0
                self.frond(node, d, reach, r * 0.22, 1, droop)

    def frond(self, start, direction, length, radius, depth, droop):
        """A spruce branch: a straight run, splitting flat to either side into a frond."""
        p = self.p
        if length < p['min_length']:
            return
        points, d = self.run(start, direction, length, radius, radius * 0.6, tropism=droop, wander=0.0)
        tip = depth >= p['depth']
        for i in range(1, len(points)):
            # The year's new growth, silvery blue, on the outer twigs and every branch's end.
            self.brush(points[i - 1], points[i] - points[i - 1], p['needle'],
                       tip=depth >= 2 or i == len(points) - 1)
        if tip:
            return
        flat = normalize(np.cross(d, self.up)) if abs(d[1]) < 0.95 else perpendicular(d)
        normal = normalize(np.cross(flat, d))
        for sgn in (1.0, -1.0):
            cd = rotate(d, normal, sgn * math.radians(p['frond_split']))
            # Along the branch too, not only at its end, as real fronds are.
            for t in (0.4, 1.0):
                at = points[0] + (points[-1] - points[0]) * t
                self.frond(at, cd, length * p['frond_keep'] * (1.2 - 0.5 * t), radius * 0.6, depth + 1,
                           droop)

    def brush(self, start, along, size, tip=False):
        """Needles all round a twig: a bottle brush of thin cards. Tip needles go in the
        separate tips mesh (the blue new growth), the rest in the crown."""
        p = self.p
        length = np.linalg.norm(along)
        axis = along / max(length, 1e-12)
        u = perpendicular(axis)
        mesh = self.tips if tip else self.foliage
        n = p['needles']
        steps = max(1, int(length / (size * 0.8)))
        for j in range(steps):
            base = start + along * ((j + 0.5) / steps)
            for k in range(n):
                a = 2.0 * math.pi * (k + 0.5 * j) / n
                out = rotate(u, axis, a)
                d = normalize(out + axis * 0.35)
                mesh.leaf(base, d, normalize(np.cross(d, out) + axis * 0.1), size, 0.3)

    def tuft(self):
        """Blades of grass from the ground, each a curving strip of quads narrowing to a point,
        leaning out and bending over toward its tip. All of it is crown (leaves); a thin stub
        stands in for the wood so the tree has its two meshes."""
        p = self.p
        n = int(self.rng.integers(p['blades'][0], p['blades'][1] + 1))
        for _ in range(n):
            az = self.rng.uniform(0, 2 * math.pi)
            out = np.array([math.cos(az), 0.0, math.sin(az)])
            lean = math.radians(self.uniform(p['lean']))
            d = normalize(out * math.sin(lean) + self.up * math.cos(lean))
            side = normalize(np.cross(d, out)) if lean > 0.01 else perpendicular(d)
            length = self.rng.uniform(0.55, 1.0)
            w = p['width'] * self.rng.uniform(0.7, 1.3)
            pts = [out * self.rng.uniform(0, 0.04)]
            for k in range(4):
                d = normalize(d + out * p['droop'] * 0.25 * (k + 1) / 4 - self.up * p['droop'] * 0.08 * k)
                pts.append(pts[-1] + d * length / 4)
            s0 = len(self.foliage.positions)
            for k, q in enumerate(pts):
                half = w * (1.0 - k / 4.0) * 0.5
                self.foliage.positions += [q - side * half, q + side * half]
            for k in range(4):
                a = s0 + 2 * k
                self.foliage.triangles += [(a, a + 1, a + 3), (a, a + 3, a + 2)]
        self.wood.tube([np.zeros(3), self.up * 0.05], [0.004, 0.002], 3)

    def conifer(self):
        """A leader up the middle with whorls of branches, longest low down: a cone."""
        p = self.p
        height = 1.0
        whorls = p['whorls']
        base_y = p['crown_base'] * height
        stem = [np.array([0.0, 0.0, 0.0])]
        y_whorl = np.linspace(base_y, height * 0.97, whorls)
        # The leader, slightly wavering.
        for y in np.linspace(0.0, height, 24)[1:]:
            stem.append(np.array([self.rng.normal(0, 0.002), y, self.rng.normal(0, 0.002)]))
        radii = np.linspace(p['radius'], p['radius'] * 0.08, len(stem))
        self.wood.tube(stem, radii, 7)
        roll = 0.0
        for j, y in enumerate(y_whorl):
            above = (height - y) / (height - base_y)          # 1 at the bottom, 0 at the top
            reach = p['branch'] * (0.15 + 0.85 * above) * self.rng.uniform(0.85, 1.15)
            n = int(self.rng.integers(p['whorl'][0], p['whorl'][1] + 1))
            roll += GOLDEN
            r_here = p['radius'] * (1.0 - y / height) + 0.0015
            for k in range(n):
                az = roll + 2.0 * math.pi * k / n + self.rng.normal(0, 0.15)
                out = np.array([math.cos(az), 0.0, math.sin(az)])
                tilt = math.radians(90.0 - self.uniform(p['split']) + self.rng.normal(0, p['noise'] * 0.3))
                d = normalize(out * math.cos(tilt) + self.up * math.sin(tilt))
                start = np.array([0.0, y, 0.0])
                self.limb(start, d, reach, r_here * 0.45, 1)
        # A tuft of needles on the leader's tip.
        self.leaves_on(stem[-5:], self.up, 6)

    def limb(self, start, direction, length, radius, depth):
        """A conifer's branch: a sagging run with twigs off both sides, needled."""
        p = self.p
        if depth > p['depth'] or length < p['min_length']:
            return
        points, d = self.run(start, direction, length, radius, radius * 0.3,
                             tropism=p['tropism'] * (1.6 if depth > 1 else 1.0))
        if depth >= p['leaf_depth']:
            self.leaves_on(points, d, p['leaves'] + 2 * (p['depth'] - depth))
        n = int(self.rng.integers(p['children'][0], p['children'][1] + 1)) * 2
        flat = normalize(np.cross(d, self.up)) if abs(d[1]) < 0.95 else perpendicular(d)
        for k in range(n):
            t = (k + 1) / (n + 1)
            i = min(int(t * (len(points) - 1)), len(points) - 2)
            at = points[i] + (points[i + 1] - points[i]) * (t * (len(points) - 1) - i)
            side = flat * (1.0 if k % 2 == 0 else -1.0)
            cd = normalize(d * 0.8 + side * 0.9 + self.rng.normal(0, 0.1, 3))
            self.limb(at, cd, length * self.uniform(p['length']) * (1.0 - 0.5 * t), radius * 0.45, depth + 1)

    def grow(self):
        p = self.p
        if p.get('whorled'):
            self.whorled()
        elif p.get('leader'):
            self.conifer()
        elif p.get('central'):
            self.central(np.zeros(3), self.up, p['trunk'], p['radius'], 1)
        elif p.get('tuft'):
            self.tuft()
        elif p.get('stems'):
            for _ in range(int(self.rng.integers(p['stems'][0], p['stems'][1] + 1))):
                az = self.rng.uniform(0, 2 * math.pi)
                tilt = math.radians(self.rng.uniform(10, 40))
                d = normalize(np.array([math.cos(az) * math.sin(tilt), math.cos(tilt), math.sin(az) * math.sin(tilt)]))
                self.branch(np.zeros(3), d, p['trunk'] * self.rng.uniform(0.7, 1.1), p['radius'], 1)
        else:
            # A trunk run, then the crown branches out from its top.
            trunk_len = p['trunk']
            points, d = self.run(np.zeros(3), self.up, trunk_len, p['radius'], p['radius'] * 0.8, tropism=0.0)
            self.branch(points[-1], d, trunk_len * 0.6, p['radius'] * 0.8, 1)
        return self.finish()

    def finish(self):
        """Both meshes scaled together so the tree is 1 tall, with smooth normals."""
        out = []
        meshes = [self.wood.arrays(), self.foliage.arrays(), self.tips.arrays()]
        top = max(p[:, 1].max() for p, t in meshes if len(p))
        for p, t in meshes:
            if not len(p):
                out.append(None)
                continue
            p = p / top
            n = np.zeros_like(p)
            face = np.cross(p[t[:, 1]] - p[t[:, 0]], p[t[:, 2]] - p[t[:, 0]])
            for k in range(3):
                np.add.at(n, t[:, k], face)
            n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-12)
            out.append((p.astype(np.float32), n.astype(np.float32), t.astype(np.uint32)))
        return out


def write_tree(path, species, seed=1):
    """Grows one tree and writes path's _trunk.glb and _crown.glb, and _tips.glb for species
    whose new growth is its own color; returns {part: (file, triangles)}."""
    out = {}
    for part, mesh in zip(('trunk', 'crown', 'tips'), Tree(species, seed).grow()):
        if mesh is None:
            continue
        name = path.replace('.glb', '_%s.glb' % part)
        write_glb(name, mesh[0], mesh[1], mesh[2], '%s_%s' % (species, part), gltf_axes=True)
        out[part] = (name, len(mesh[2]))
    return out


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--species', choices=sorted(SPECIES), default='oak')
    ap.add_argument('--seed', type=int, default=1)
    ap.add_argument('--out', help='TREE.glb: writes TREE_trunk.glb and TREE_crown.glb')
    ap.add_argument('--list', action='store_true', help='list the species and their numbers')
    args = ap.parse_args()
    if args.list:
        for name, p in sorted(SPECIES.items()):
            print(name, p)
        return
    if not args.out:
        ap.error('--out is required')
    for part, (name, n) in write_tree(args.out, args.species, args.seed).items():
        print('wrote %s (%d triangles)' % (name, n))


if __name__ == '__main__':
    main()
