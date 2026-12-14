#!/usr/bin/env python3
"""Write the 1963 control room showcases (2026-alpha-0.35):

    make_control_room.py [--size W] [--quick] OUT_DIR

The time machine's control room as Peter Brachacki designed it for the BBC in
1963, built from Tony Farrell's research on the TARDIS Builders forum (his
"50th anniversary blueprints", drawn from the BBC's set plan for "An
Unearthly Child", with the principal control dimensions courtesy of Chris
Petts):

  - the console at his dimensions: 84 in across its corners and 42 in high,
    a hexagonal plinth 34 in across its flats under a flared skirt, a 3 in
    rim, six panels sloping 9 in up to a bevelled collar, the dividing fins
    between them, and the Perspex column, 22 in across, on top;
  - its six control panels, every control where his panel drawings put it
    and at their sizes, in the BBC's TX23 pale moss green: black styrene
    strips and domed black screws, 1.5 in ping-pong lamps under their
    chrome hoods, red Wipac lamps in ring surrounds, the main levers in
    their housings with scalloped bakelite knobs, the secondary levers in
    rows on their plates, chrome levers, slide switches on finger plates,
    the fast return switch, the red stasis box, the meters with their
    scales, the radiation meter, the ventilation grilles, toggles and
    pointer knobs on brushed plates;
  - the room from his floor plan: the fault locator's bays with their round
    downlighters and the scanner, the two columns, the hexagonal floor
    plates, the canopy, the photo blow-up wall, the 3D roundel walls, the
    partitions and the doors.

It writes, into OUT_DIR:

  - control_room.ray: the room as viewers saw it, on 405 lines through the
    BBC's Pye Mk III and its image orthicon (960 x 720 by default);
  - control_room_color.ray: the same set in color, on Ektachrome, as the
    TX23 paint and the panels' plastics and chrome would have looked;
  - console_panels.ray: the console close up in color, over panels 4, 5
    and 6.

and the two grille pictures they use (tardis_mesh.png, tardis_perf.png).
--quick drops the samplers to one ray a pixel, for checking a layout.

Only the Python standard library is needed, and the scenes come out the
same every time.
"""
import json
import math
import os
import struct
import sys
import zlib

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from make_historic_showcases import (matte, shiny, lacquer, water, glow, scene)  # noqa: E402

INCH = 0.0254
FONT = None         # Lato Bold, relative to the output folder


def r4(v):
    return round(v, 5)


# --- Materials -------------------------------------------------------------

TX23 = [0.45, 0.58, 0.37]                      # the BBC's pale moss green


def green():
    return lacquer(TX23, roughness=0.5)


def metal(name, roughness=0.0, tint=None):
    m = {"type": "metal", "metal": name}
    if roughness:
        m["roughness"] = roughness
    if tint:
        m["tint"] = tint
    return [m]


CHROME = metal("chromium", 0.04)
BRUSHED = shiny([0.5, 0.51, 0.53], influence=0.45, power=25.0)          # brushed aluminium, satin
STEEL = metal("iron", 0.05)
COPPER = metal("copper")
BLACK = shiny([0.02, 0.02, 0.02], influence=0.25, power=40.0)          # bakelite, styrene
GLOSS_BLACK = lacquer([0.01, 0.01, 0.01])
GREY = shiny([0.25, 0.25, 0.26], influence=0.2, power=30.0)
DARK = matte([0.05, 0.05, 0.05])
WHITE = shiny([0.85, 0.85, 0.82], influence=0.15, power=40.0)
RED_LACQUER = lacquer([0.6, 0.03, 0.02])
RED = shiny([0.7, 0.04, 0.03], influence=0.3, power=60.0)
YELLOW = shiny([0.8, 0.6, 0.05], influence=0.3, power=60.0)


def lamp_glass(color, power):
    """A lamp's glass: lit from inside, with a little gloss over it."""
    return glow([c * power for c in color], "tungsten")


# --- Frames ----------------------------------------------------------------

def euler(m):
    """Ray's rotation (degrees about x, then y, then z) for the matrix whose
    columns are where the local x, y and z axes go."""
    # m = Rz(c) Ry(b) Rx(a)
    b = math.asin(max(-1.0, min(1.0, -m[2][0])))
    if abs(m[2][0]) < 0.999999:
        a = math.atan2(m[2][1], m[2][2])
        c = math.atan2(m[1][0], m[0][0])
    else:
        a = math.atan2(-m[1][2], m[1][1])
        c = 0.0
    return [r4(math.degrees(a)), r4(math.degrees(b)), r4(math.degrees(c))]


def matmul(a, b):
    return [[sum(a[i][k] * b[k][j] for k in range(3)) for j in range(3)] for i in range(3)]


def rot_y(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [[c, 0.0, s], [0.0, 1.0, 0.0], [-s, 0.0, c]]


def rot_x(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [[1.0, 0.0, 0.0], [0.0, c, -s], [0.0, s, c]]


def rot_z(deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    return [[c, -s, 0.0], [s, c, 0.0], [0.0, 0.0, 1.0]]


class Frame:
    """A place to build in: local x, y and z (in inches) go along the frame's
    three axes from its origin (in meters). A panel's frame has x across it
    (to the right as one faces it), y out of its face and z up its slope."""

    def __init__(self, origin, ux, uy, uz):
        self.o = origin
        self.m = [[ux[i], uy[i], uz[i]] for i in range(3)]

    def p(self, x, y, z):
        return [r4(self.o[i] + (self.m[i][0] * x + self.m[i][1] * y + self.m[i][2] * z) * INCH) for i in range(3)]

    def d(self, x, y, z):
        return [self.m[i][0] * x + self.m[i][1] * y + self.m[i][2] * z for i in range(3)]

    def rot(self, local=None):
        return euler(matmul(self.m, local) if local else self.m)

    # Shapes, in the frame's inches.
    def box(self, c, size, mats, local=None):
        return {"type": "box", "center": self.p(*c), "size": [r4(s * INCH) for s in size], "rotation": self.rot(local),
                "color": [0.5, 0.5, 0.5], "materials": mats}

    def rbox(self, c, size, radius, mats, local=None):
        radius = min(radius, min(size) / 2.0 * 0.999)
        return {"type": "roundedBox", "center": self.p(*c), "size": [r4(s * INCH) for s in size],
                "radius": r4(radius * INCH), "rotation": self.rot(local), "color": [0.5, 0.5, 0.5], "materials": mats}

    def cyl(self, a, b, radius, mats, capped=True):
        return {"type": "cylinder", "base": self.p(*a), "top": self.p(*b), "radius": r4(radius * INCH),
                "capped": capped, "color": [0.5, 0.5, 0.5], "materials": mats}

    def cone(self, a, b, r0, r1, mats):
        return {"type": "cone", "base": self.p(*a), "top": self.p(*b), "baseRadius": r4(r0 * INCH),
                "topRadius": r4(r1 * INCH), "capped": True, "color": [0.5, 0.5, 0.5], "materials": mats}

    def sphere(self, c, radius, mats):
        return {"type": "sphere", "center": self.p(*c), "radius": r4(radius * INCH), "materials": mats}

    def disc(self, c, radius, mats, inner=0.0, local=None):
        o = {"type": "disc", "center": self.p(*c), "radius": r4(radius * INCH), "rotation": self.rot(local),
             "color": [0.5, 0.5, 0.5], "materials": mats}
        if inner:
            o["innerRadius"] = r4(inner * INCH)
        return o

    def torus(self, c, major, minor, mats, local=None):
        return {"type": "torus", "center": self.p(*c), "majorRadius": r4(major * INCH), "minorRadius": r4(minor * INCH),
                "rotation": self.rot(local), "color": [0.5, 0.5, 0.5], "materials": mats}

    def superq(self, c, radius, e1, e2, mats, local=None):
        return {"type": "superquadric", "center": self.p(*c), "radius": [r4(r * INCH) for r in radius], "e1": e1,
                "e2": e2, "rotation": self.rot(local), "materials": mats}

    def poly(self, pts, y, mats, uvs=None):
        """A flat polygon (convex or star-shaped about its first point's
        neighbours' middle) at height y, from (x, z) points."""
        cx = sum(p[0] for p in pts) / len(pts)
        cz = sum(p[1] for p in pts) / len(pts)
        verts = [self.p(cx, y, cz)] + [self.p(x, y, z) for x, z in pts]
        n = len(pts)
        o = {"type": "mesh", "vertices": verts, "faces": [[0, 1 + k, 1 + (k + 1) % n] for k in range(n)],
             "doubleSided": True, "color": [0.5, 0.5, 0.5], "materials": mats}
        if uvs:
            u0 = sum(u[0] for u in uvs) / n
            v0 = sum(u[1] for u in uvs) / n
            o["uvs"] = [[r4(u0), r4(v0)]] + [[r4(u), r4(v)] for u, v in uvs]
        return o

    def quad(self, c, w, h, y, mats, texture_scale=None):
        """A flat w x h rectangle, its texture repeating every texture_scale
        inches."""
        x0, x1, z0, z1 = c[0] - w / 2, c[0] + w / 2, c[1] - h / 2, c[1] + h / 2
        pts = [(x0, z0), (x1, z0), (x1, z1), (x0, z1)]
        uvs = None
        if texture_scale:
            uvs = [(0.0, 0.0), (w / texture_scale, 0.0), (w / texture_scale, h / texture_scale), (0.0, h / texture_scale)]
        return self.poly(pts, y, mats, uvs)

    def text(self, string, c, size, mats, y=0.0, align="center", angle=0.0):
        """Flat lettering on the frame's face, reading along x (turned by
        angle degrees), its middle at c = (x, z)."""
        local = matmul([[1.0, 0.0, 0.0], [0.0, 0.0, -1.0], [0.0, 1.0, 0.0]], rot_z(angle))
        local = [[local[i][0], local[i][1], local[i][2]] for i in range(3)]
        return {"type": "text", "string": string, "font": FONT, "size": r4(size * INCH), "depth": r4(0.02 * INCH),
                "align": align, "position": self.p(c[0], y, c[1]), "rotation": self.rot(local),
                "color": [0.5, 0.5, 0.5], "materials": mats}


def sub(frame, x, y, z, turn=0.0):
    """A frame at (x, y, z) in frame, turned turn degrees about its y."""
    o = frame.p(x, y, z)
    r = matmul(frame.m, rot_y(turn))
    return Frame(o, [r[i][0] for i in range(3)], [r[i][1] for i in range(3)], [r[i][2] for i in range(3)])


# --- The controls (in a panel's frame, inches) ------------------------------

def screw(f, x, z):
    return [f.superq((x, 0.02, z), (0.2, 0.12, 0.2), 1.0, 1.0, BLACK)]


def lamp(f, x, z, lit=1.0):
    """A 1.5 in ping-pong lamp in its 2.5 in chrome surround, its upper half
    under the surround's hood."""
    out = [f.disc((x, 0.08, z), 1.25, CHROME, inner=0.8),
           f.torus((x, 0.1, z), 1.05, 0.2, CHROME),
           f.sphere((x, 0.45, z), 0.72, lamp_glass([1.0, 0.82, 0.5], 0.35 + 0.9 * lit))]
    # The hood: half a dome over the lamp's top (up the slope).
    hood = {"type": "csg", "operation": "difference", "objects": [
        f.sphere((x, 0.25, z), 0.95, CHROME), f.sphere((x, 0.25, z), 0.85, CHROME),
        f.box((x, 0.25, z - 0.6), (2.2, 2.2, 1.2), CHROME), f.box((x, -0.6, z), (2.2, 1.2, 2.2), CHROME)]}
    out.append(hood)
    return out


def small_switch(f, x, z, red=False):
    """A slide switch on its 1 x 4 in black finger plate."""
    out = [f.box((x, 0.06, z), (1.0, 0.12, 4.0), BLACK),
           f.box((x, 0.13, z + 0.8), (0.42, 0.04, 1.3), RED if red else GREY),
           f.box((x, 0.2, z + 0.6), (0.3, 0.12, 0.5), WHITE)]
    out += screw(f, x, z - 1.4)
    return out


def secondary_lever(f, x, z, knob, h=0.0, plate=True):
    """One of the secondary levers (Farrell's drawing): a 4 in long hump 1 in
    high on a 1.125 in wide plate, a 0.166 in stem 0.75 in long and a 0.64 in
    ball, thrown part way."""
    out = []
    if plate:
        out.append(f.box((x, h + 0.05, z), (1.125, 0.1, 4.0), GREY))
    # The hump: a slice of a 5 in circle, 1 in proud.
    hump = {"type": "csg", "operation": "intersection", "objects": [
        f.cyl((x - 0.42, h - 1.5, z), (x + 0.42, h - 1.5, z), 2.5, STEEL),
        f.box((x, h + 0.5, z), (0.84, 1.0, 4.0), STEEL)]}
    out.append(hump)
    out.append(f.box((x, h + 1.0, z), (0.3, 0.05, 2.2), DARK))
    tip = (x, h + 1.0 + 0.75 * 0.94 + 0.2, z + 0.3)
    out.append(f.cyl((x, h + 0.95, z + 0.05), (x, tip[1] - 0.2, tip[2] - 0.05), 0.083, DARK))
    out.append(f.sphere(tip, 0.32, RED if knob == "r" else YELLOW))
    return out


def lever_bank(f, x, z, colors, width=None, height=4.5):
    """Secondary levers in a row on a grey plate."""
    n = len(colors)
    width = width or (n * 1.5 + 0.5)
    out = [f.box((x, 0.06, z), (width, 0.12, height), GREY)]
    for k, c in enumerate(colors):
        lx = x + (k - (n - 1) / 2.0) * (width - 0.5) / n
        out += secondary_lever(f, lx, z, c, h=0.12, plate=False)
        out.append(f.box((lx, 0.14, z), (1.0, 0.05, 4.0), STEEL))
    return out


def scalloped_knob(f, x, y, z, radius, height, mats, center=None, lobes=8):
    """A bakelite knob with scalloped edges, optionally a colored button on
    top."""
    out = [f.cyl((x, y, z), (x, y + height, z), radius * 0.82, mats)]
    for k in range(lobes):
        a = 2.0 * math.pi * k / lobes
        out.append(f.cyl((x + math.cos(a) * radius * 0.78, y, z + math.sin(a) * radius * 0.78),
                         (x + math.cos(a) * radius * 0.78, y + height * 0.9, z + math.sin(a) * radius * 0.78),
                         radius * 0.24, mats))
    if center:
        out.append(f.cyl((x, y + height, z), (x, y + height + 0.15, z), radius * 0.42, center))
    else:
        out.append(f.torus((x, y + height, z), radius * 0.45, 0.06, mats))
    return out


def main_lever(f, x, z, knob_at=0.0, red=False):
    """A main lever (Farrell, after Chris Petts): a 9 x 3 in plate 0.25 in
    thick, a housing 7.5 in long and 2.75 in wide, the slice of a 10 in
    circle 1.7 in high, slotted, and a 2.375 in scalloped black knob."""
    out = [f.box((x, 0.125, z), (3.0, 0.25, 9.0), GREY)]
    for sx, sz in ((-1.25, -4.2), (1.25, -4.2), (-1.25, 4.2), (1.25, 4.2)):
        out += screw(f, x + sx, z + sz)
    housing = {"type": "csg", "operation": "difference", "objects": [
        {"type": "csg", "operation": "intersection", "objects": [
            f.cyl((x - 1.375, 0.25 + 1.7 - 5.0, z), (x + 1.375, 0.25 + 1.7 - 5.0, z), 5.0, STEEL),
            f.box((x, 0.25 + 0.85, z), (2.75, 1.7, 7.5), STEEL)]},
        f.box((x, 1.5, z), (0.4, 1.4, 6.0), STEEL)]}
    out.append(housing)
    ky = 0.25 + math.sqrt(max(0.0, 25.0 - knob_at * knob_at)) - 5.0 + 1.7
    out.append(f.cyl((x, 0.6, z + knob_at), (x, ky + 0.4, z + knob_at), 0.18, DARK))
    out += scalloped_knob(f, x, ky + 0.4, z + knob_at, 1.19, 0.8, BLACK, RED if red else None)
    return out


def chrome_lever(f, x, z, pointing=0.0):
    """A chrome lever, 4.25 in long: a round boss and a flat handle with a
    rounded end, pointing pointing degrees from up the slope (90 is to the
    right)."""
    g = sub(f, x, 0.0, z, pointing)
    return [g.cyl((0.0, 0.0, 0.0), (0.0, 0.5, 0.0), 1.0, CHROME),
            g.rbox((0.0, 0.85, 1.4), (0.95, 0.5, 3.4), 0.2, CHROME),
            g.cyl((0.0, 0.6, 3.0), (0.0, 1.1, 3.0), 0.475, CHROME)]


def grille_mesh(f, x, z, w, h, inner_w, inner_h):
    """A ventilation grille: expanded metal in a black frame."""
    frame = {"type": "csg", "operation": "difference", "objects": [
        f.box((x, 0.19, z), (w, 0.375, h), BLACK), f.box((x, 0.3, z), (inner_w, 0.6, inner_h), BLACK)]}
    mesh = [{"type": "ambient", "influence": 0.05, "color": [0.5, 0.5, 0.5], "texture": MESH_TEXTURE},
            {"type": "diffuse", "influence": 0.7, "color": [0.5, 0.5, 0.5], "texture": MESH_TEXTURE},
            {"type": "specular", "influence": 0.4, "color": [1.0, 1.0, 1.0], "power": 20.0}]
    return [frame, f.quad((x, z), inner_w, inner_h, 0.1, mesh, texture_scale=1.0),
            f.quad((x, z), inner_w, inner_h, 0.02, DARK)] + \
        sum((screw(f, x + sx * (w / 2 - 0.25), z + sz * (h / 2 - 0.25)) for sx in (-1, 1) for sz in (-1, 1)), [])


def grille_perf(f, x, z, w, h):
    """Panel 1's perforated plastic grilles, cream, in a raised frame."""
    perf = [{"type": "ambient", "influence": 0.05, "color": [0.5, 0.5, 0.5], "texture": PERF_TEXTURE},
            {"type": "diffuse", "influence": 0.85, "color": [0.5, 0.5, 0.5], "texture": PERF_TEXTURE}]
    return [f.box((x, 0.1, z), (w, 0.2, h), shiny([0.55, 0.5, 0.38], influence=0.1, power=20.0)),
            f.quad((x, z), w - 0.4, h - 0.4, 0.21, perf, texture_scale=1.0)]


def strip(f, x, z, w, h):
    """A black styrene strip."""
    return [f.box((x, 0.04, z), (w, 0.08, h), BLACK)]


def ring_surround(f, x, z, inner, insert):
    """A 4.75 in chrome ring surround (3.25 in clear), four screws, and what
    shows inside: a red Wipac 267 lamp, an arrowhead, a triangle or a fan."""
    out = [f.disc((x, 0.1, z), 2.375, CHROME, inner=1.625), f.torus((x, 0.14, z), 2.0, 0.3, CHROME)]
    for k in range(4):
        a = math.radians(45.0 + 90.0 * k)
        out += [f.superq((x + math.cos(a) * 2.0, 0.42, z + math.sin(a) * 2.0), (0.14, 0.08, 0.14), 1.0, 1.0, STEEL)]
    if insert == "red":
        out.append(f.disc((x, 0.02, z), 1.65, BLACK))
        out.append({"type": "csg", "operation": "intersection", "objects": [
            f.sphere((x, -0.7, z), 1.75, lamp_glass([1.0, 0.08, 0.04], 1.1)),
            f.box((x, 0.6, z), (3.4, 1.2, 3.4), lamp_glass([1.0, 0.08, 0.04], 1.1))]})
    elif insert == "cone":
        # Wipac 267: a red ribbed cone in a black ring.
        out = [f.cyl((x, 0.0, z), (x, 0.6, z), 2.4, BLACK), f.disc((x, 0.61, z), 1.9, BRUSHED)]
        for k in range(5):
            out.append(f.cone((x, 0.62 + k * 0.28, z), (x, 0.9 + k * 0.28, z), 0.95 - k * 0.17, 0.85 - k * 0.17,
                              lamp_glass([1.0, 0.06, 0.03], 1.0)))
    else:
        out.append(f.disc((x, 0.03, z), 1.65, WHITE if insert != "fan" else BRUSHED))
        if insert == "arrow":
            out.append(f.poly([(x, z + 1.35), (x + 0.75, z - 0.9), (x, z - 0.35), (x - 0.75, z - 0.9)], 0.06, RED))
        elif insert == "triangle":
            out.append(f.poly([(x - 1.25, z - 0.35), (x + 1.25, z - 0.35), (x, z + 1.0)], 0.06,
                              shiny([0.8, 0.25, 0.06], influence=0.4, power=60.0)))
            out.append(f.disc((x, 0.08, z + 0.12), 0.38, WHITE))
            out.append(f.box((x, 0.07, z - 0.55), (2.6, 0.04, 0.22), shiny([0.8, 0.25, 0.06], influence=0.4)))
        elif insert == "fan":
            for k in range(2):
                a0 = math.radians(90.0 * k * 2 + 45.0)
                pts = [(x, z)] + [(x + 1.5 * math.cos(a0 + math.radians(i * 9.0)), z + 1.5 * math.sin(a0 + math.radians(i * 9.0)))
                                  for i in range(11)]
                out.append(f.poly(pts, 0.06, shiny([0.85, 0.3, 0.06], influence=0.4)))
            out.append(f.sphere((x, 0.1, z), 0.5, BRUSHED))
    return out


def copper_square(f, x, z):
    """A 4.5 in square brushed plate, a copper ring and a domed brushed
    center (panel 4)."""
    return [f.box((x, 0.06, z), (4.5, 0.12, 4.5), BRUSHED),
            f.torus((x, 0.3, z), 1.55, 0.3, COPPER),
            f.superq((x, 0.15, z), (1.25, 0.4, 1.25), 0.6, 1.0, BRUSHED)] + \
        sum((screw(f, x + sx * 1.95, z + sz * 1.95) for sx in (-1, 1) for sz in (-1, 1)), [])


def meter(f, x, z, kind):
    """A 7.25 in meter: a black bezel, a white face whose lower part is black
    under an arc, a grey scale band, ticks, a needle and, on panel 5, Barry
    Ward's scales."""
    out = [f.cyl((x, 0.0, z), (x, 1.1, z), 3.625, BLACK),
           f.torus((x, 1.1, z), 3.25, 0.32, BLACK),
           f.disc((x, 1.11, z), 3.05, WHITE)]
    # The black hill under the arc, about a pivot below the middle.
    px, pz, rho = x, z - 2.4, 3.13
    pts = [(px + rho * math.cos(math.radians(a)), pz + rho * math.sin(math.radians(a)))
           for a in [25.9 + i * (154.1 - 25.9) / 16 for i in range(17)]]
    pts += [(x + 3.0 * math.cos(math.radians(a)), z + 3.0 * math.sin(math.radians(a))) for a in range(200, 341, 10)]
    out.append(f.poly(pts, 1.13, BLACK))
    # The scale: a grey band and its ticks.
    band = [(px + 4.75 * math.cos(math.radians(a)), pz + 4.75 * math.sin(math.radians(a))) for a in range(58, 123, 4)]
    band += [(px + 4.4 * math.cos(math.radians(a)), pz + 4.4 * math.sin(math.radians(a))) for a in range(122, 57, -4)]
    out.append(f.poly(band, 1.12, shiny([0.45, 0.45, 0.45], influence=0.1)))
    labels = None
    if kind == "temperature":
        labels = [str(10 * k) for k in range(11)]
    elif kind == "pressure":
        labels = ["50", "", "100", "", "150", "", "200"]
    ticks = len(labels) if labels else 9
    for k in range(ticks):
        a = math.radians(122.0 - 64.0 * k / (ticks - 1))
        g = sub(f, px + 4.3 * math.cos(a), 1.14, pz + 4.3 * math.sin(a), 90.0 - math.degrees(a))
        out.append(g.box((0.0, 0.0, 0.0), (0.05, 0.02, 0.35 if k % 2 == 0 else 0.22), BLACK, local=None))
        if labels and labels[k]:
            out.append(f.text(labels[k], (px + 3.95 * math.cos(a), pz + 3.95 * math.sin(a) - 0.1), 0.26, BLACK,
                              y=1.14, angle=math.degrees(a) - 90.0))
    if kind == "temperature":
        out.append(f.text("EXTERNAL TEMPERATURE", (x, z + 2.25), 0.24, BLACK, y=1.14))
    elif kind == "pressure":
        out.append(f.text("PRESSURE", (x, z + 2.25), 0.3, BLACK, y=1.14))
    # The needle.
    a = math.radians(100.0 if kind != "pressure" else 70.0)
    out.append(f.poly([(px - 0.04 * math.sin(a), pz + 0.04 * math.cos(a)),
                       (px + 4.6 * math.cos(a), pz + 4.6 * math.sin(a)),
                       (px + 0.04 * math.sin(a), pz - 0.04 * math.cos(a))], 1.15, BLACK))
    out.append(f.cyl((x, 1.1, z - 2.4), (x, 1.3, z - 2.4), 0.25, BRUSHED))
    return out


def radiation_meter(f, x, z):
    """Panel 5's radiation meter: a chrome case 8.17 in wide and 11 in tall,
    rounded at the bottom, a brushed screen, its label plate and a knob."""
    out = [f.box((x, 0.5, z + 1.5), (8.17, 1.0, 8.0), CHROME),
           f.cyl((x - 4.085, 0.5, z - 2.5), (x + 4.085, 0.5, z - 2.5), 0.01, CHROME)]
    out.append({"type": "csg", "operation": "intersection", "objects": [
        f.cyl((x, 0.0, z - 1.0), (x, 1.0, z - 1.0), 4.4, CHROME),
        f.box((x, 0.5, z - 3.25), (8.17, 1.0, 4.5), CHROME)]})
    out.append(f.box((x, 1.0, z + 1.9), (6.75, 0.1, 6.6), BRUSHED))
    out.append(f.box((x, 1.06, z - 1.25), (6.6, 0.08, 0.25), shiny([0.6, 0.6, 0.6])))
    out.append(f.box((x, 1.08, z - 1.25), (1.4, 0.06, 0.12), shiny([0.85, 0.35, 0.05])))
    out.append(f.box((x, 1.05, z - 2.0), (3.1, 0.1, 0.55), BLACK))
    out.append(f.text("RADIATION", (x, z - 2.12), 0.36, WHITE, y=1.1))
    out += scalloped_knob(f, x, 1.0, z - 3.3, 0.95, 0.6, BLACK)
    for sx, sz in ((-3.8, 5.2), (3.8, 5.2), (-3.8, 1.0), (3.8, 1.0), (-3.6, -1.6), (3.6, -1.6)):
        out += screw(f, x + sx, z + sz)
    return out


def toggle(f, x, z):
    """A chrome bat toggle on its nut."""
    return [f.cyl((x, 0.0, z), (x, 0.35, z), 0.3, CHROME),
            f.cyl((x, 0.35, z), (x, 0.95, z + 0.3), 0.09, CHROME),
            f.sphere((x, 0.95, z + 0.3), 0.13, CHROME)]


def pointer_knob(f, x, z, turn=30.0):
    """A black pointer knob with a white line."""
    g = sub(f, x, 0.0, z, turn)
    return [g.cone((0.0, 0.0, 0.0), (0.0, 0.7, 0.0), 0.55, 0.42, BLACK),
            g.rbox((0.0, 0.85, 0.0), (0.35, 0.45, 1.3), 0.12, BLACK),
            g.box((0.0, 1.08, 0.3), (0.06, 0.02, 0.5), WHITE)]


def brushed_plate(f, x, z, w, h, screws=4):
    out = [f.box((x, 0.06, z), (w, 0.12, h), BRUSHED)]
    xs = [x - w / 2 + 0.35, x + w / 2 - 0.35] if screws == 4 else [x - w / 2 + 0.35, x, x + w / 2 - 0.35]
    for sx in xs:
        for sz in (z - h / 2 + 0.3, z + h / 2 - 0.3):
            out.append(f.superq((sx, 0.14, sz), (0.12, 0.06, 0.12), 1.0, 1.0, STEEL))
    return out


def fast_return(f, x, z):
    """Panel 1's fast return switch: a small grey unit, its label, a lever
    and red, black and white buttons."""
    out = [f.rbox((x, 0.5, z), (1.6, 1.0, 4.0), 0.15, GREY),
           f.box((x, 1.01, z + 1.65), (1.5, 0.02, 0.5), WHITE),
           f.text("FAST", (x, z + 1.75), 0.22, BLACK, y=1.03),
           f.text("RETURN", (x, z + 1.52), 0.2, BLACK, y=1.03)]
    out.append(f.cyl((x + 0.35, 1.0, z + 1.0), (x + 0.35, 1.2, z + 1.0), 0.3, RED))
    out.append(f.cyl((x - 0.35, 1.0, z + 1.0), (x - 0.35, 1.2, z + 1.0), 0.3, BLACK))
    out.append(f.cyl((x - 0.3, 1.0, z - 0.35), (x - 0.3, 1.15, z - 0.35), 0.22, RED))
    out.append(f.cyl((x + 0.3, 1.0, z - 0.35), (x + 0.3, 1.15, z - 0.35), 0.22, BLACK))
    out.append(f.cyl((x - 0.3, 1.0, z - 0.95), (x - 0.3, 1.15, z - 0.95), 0.22, WHITE))
    out.append(f.box((x, 1.1, z + 0.3), (0.5, 0.25, 0.9), BRUSHED))
    out.append(f.box((x, 0.2, z - 2.25), (1.2, 0.4, 0.5), BLACK))
    return out


def stasis_box(f, x, z):
    """Panel 1's red box: red lacquer, rounded, with a black lever handle,
    and the black strip above it."""
    out = [f.rbox((x, 0.6, z), (4.2, 1.2, 4.65), 0.45, RED_LACQUER),
           f.box((x, 0.04, z + 2.95), (3.5, 0.08, 0.5), BLACK)]
    g = sub(f, x, 1.2, z, -35.0)
    out += [g.cyl((0.0, 0.0, 0.0), (0.0, 0.45, 0.0), 0.45, BLACK),
            g.rbox((0.0, 0.6, -0.6), (0.55, 0.5, 1.9), 0.2, BLACK)]
    out += [f.superq((x - 1.5, 1.2, z - 1.75), (0.15, 0.08, 0.15), 1.0, 1.0, STEEL),
            f.superq((x + 1.5, 1.2, z + 1.75), (0.15, 0.08, 0.15), 1.0, 1.0, STEEL)]
    return out


def square_plate(f, x, z, what):
    """A 2.5 in square brushed plate with a toggle or a pointer knob."""
    out = brushed_plate(f, x, z, 2.5, 2.5)
    out += toggle(f, x, z) if what == "toggle" else pointer_knob(f, x, z, -40.0)
    return out


def white_switch(f, x, z):
    """Panel 5's white bakelite rotary switch with its red jewel."""
    return [f.cyl((x, 0.0, z), (x, 0.5, z), 0.95, WHITE),
            f.rbox((x, 0.9, z - 0.3), (0.8, 0.7, 2.0), 0.3, WHITE),
            f.sphere((x, 0.95, z + 0.4), 0.3, lamp_glass([1.0, 0.1, 0.05], 0.6)),
            f.box((x, 0.05, z + 1.3), (2.0, 0.1, 0.3), BRUSHED)]


def bracket_knob(f, x, z):
    """Panel 4's black L bracket and its knob."""
    return [f.box((x + 0.95, 0.06, z + 1.25), (0.35, 0.12, 2.5), BLACK),
            f.box((x, 0.06, z), (2.67, 0.12, 0.35), BLACK)] + \
        scalloped_knob(f, x + 2.3, 0.0, z, 0.75, 0.55, BLACK, lobes=7)


# --- The six panels ----------------------------------------------------------
# Each from Farrell's drawing of it, at 24 pixels an inch: the place of each
# control in the drawing's pixels (dx from the panel's middle, dz from its
# outer edge), turned into inches up the slope.

def panel_1(f, P):
    out = []
    out += grille_perf(f, *P(806, 412), 6.5, 3.5) + grille_perf(f, *P(806, 580), 6.5, 3.5)
    for x, y in ((711, 446), (903, 446), (711, 544), (903, 544), (629, 588), (985, 588)):
        out += screw(f, *P(x, y))
    for x, y in ((730, 496), (806, 496), (882, 496), (673, 569), (939, 569)):
        out += lamp(f, *P(x, y), lit=0.6)
    out += fast_return(f, *P(985, 470))
    out += main_lever(f, *P(533, 731), knob_at=-0.6)
    out += stasis_box(f, *P(648, 712))
    out += main_lever(f, *P(766, 731), knob_at=0.8)
    out += lever_bank(f, *P(990, 686), "rryyrr", width=9.5)
    for k, x in enumerate((840, 877, 915, 953, 990, 1028, 1066)):
        out += small_switch(f, *P(x, 800), red=(k == 0))
    return out


def panel_2(f, P):
    out = grille_mesh(f, *P(812, 445), 8.5, 3.5, 7.5, 2.5)
    out += small_switch(f, *P(589, 617)) + small_switch(f, *P(1001, 536))
    for x in (1051, 1095, 1141):
        out += small_switch(f, *P(x, 725))
    for x, y in ((718, 620), (903, 620), (642, 712), (810, 712), (979, 712)):
        out += lamp(f, *P(x, y), lit=0.8)
        out += screw(f, *P(x - 50, y - 40)) + screw(f, *P(x + 42, y + 37))
    out += chrome_lever(f, *P(811, 577), 0.0) + chrome_lever(f, *P(542, 772), 0.0) + chrome_lever(f, *P(477, 830), 0.0)
    x, z = P(725, 808)
    out += brushed_plate(f, x, z, 9.0, 3.5, screws=4)
    out += scalloped_knob(f, x - 2.8, 0.12, z, 1.0, 0.7, BLACK, lobes=8)
    for dx in (0.6, 2.4, 4.2):
        for dz in (0.75, -0.75):
            out += toggle(f, x + dx - 0.5, z + dz)
    out += ring_surround(f, *P(979, 811), 1.625, "fan")
    return out


def panel_3(f, P):
    out = grille_mesh(f, *P(797, 457), 7.5, 4.5, 6.5, 3.5)
    out += square_plate(f, *P(559, 614), "knob")
    out += chrome_lever(f, *P(485, 710), -90.0) + chrome_lever(f, *P(485, 785), 90.0)
    x, z = P(620, 670)
    out += strip(f, x, z, 0.5, 13.25)
    x, z = P(707, 670)
    out += strip(f, x, z, 0.5, 13.25)
    for y in (560, 670, 785):
        out += lamp(f, *P(662, y), lit=0.7)
    out += lamp(f, *P(948, 738), lit=0.9)
    for (x, y), c in (((730, 560), "r"), ((730, 672), "y"), ((730, 785), "r"), ((773, 785), "y")):
        out += secondary_lever(f, *P(x, y), c)
    out += chrome_lever(f, *P(807, 590), 0.0) + chrome_lever(f, *P(880, 590), 0.0)
    out += ring_surround(f, *P(994, 565), 1.625, "triangle")
    out += strip(f, *P(994, 631), 3.0, 0.5) + strip(f, *P(948, 696), 3.0, 0.5) + strip(f, *P(948, 780), 3.0, 0.5)
    out += grille_mesh(f, *P(855, 738), 4.5, 7.5, 3.5, 6.5) + grille_mesh(f, *P(1042, 738), 4.5, 7.5, 3.5, 6.5)
    out += square_plate(f, *P(955, 825), "toggle")
    out += small_switch(f, *P(1125, 785)) + small_switch(f, *P(1174, 785))
    return out


def panel_4(f, P):
    out = grille_mesh(f, *P(812, 454), 6.5, 4.0, 5.5, 3.0)
    out += strip(f, *P(896, 529), 6.0, 0.5)
    out += meter(f, *P(601, 612), "plain") + meter(f, *P(1019, 612), "plain")
    for x in (743, 874):
        out += copper_square(f, *P(x, 612)) + strip(f, *P(x, 556), 4.5, 0.5)
    for x in (642, 709, 776, 843, 910, 977):
        out += lamp(f, *P(x, 733), lit=1.0)
    out += bracket_knob(f, *P(1047, 772))
    out += screw(f, *P(877, 773))
    x, z = P(759, 822)
    out += brushed_plate(f, x, z, 20.25, 3.5, screws=6)
    for px in (555, 878, 947):
        out += pointer_knob(f, *P(px, 822), turn=-35.0 if px != 878 else 25.0)
    for px in (637, 676, 742, 809):
        out += toggle(f, *P(px, 822))
    return out


def panel_5(f, P):
    out = white_switch(f, *P(672, 440))
    x, z = P(812, 442)
    out.append(f.box((x, 0.08, z), (6.5, 0.16, 4.0), GLOSS_BLACK))
    out += screw(f, x - 3.0, z - 1.8) + screw(f, x + 3.0, z - 1.8) + screw(f, x - 3.0, z + 1.8) + screw(f, x + 3.0, z + 1.8)
    out += lamp(f, *P(950, 442), lit=0.8) + screw(f, *P(950, 400)) + screw(f, *P(950, 486))
    out += strip(f, *P(1000, 503), 2.0, 0.5) + strip(f, *P(779, 536), 2.0, 0.5) + strip(f, *P(953, 536), 3.0, 0.5)
    out += radiation_meter(f, *P(654, 640))
    out += meter(f, *P(852, 615), "temperature") + meter(f, *P(1027, 615), "pressure")
    x, z = P(964, 762)
    out += brushed_plate(f, x, z, 17.5, 3.5, screws=6)
    out += lamp(f, *P(803, 762), lit=0.9) + lamp(f, *P(1127, 762), lit=0.9)
    for px, pz in ((866, 745), (866, 778), (912, 762), (1015, 762), (1068, 745), (1068, 778)):
        out += pointer_knob(f, *P(px, pz), turn=-30.0 + (px % 7) * 9.0)
    for px in (948, 982):
        bx, bz = P(px, 762)
        out.append(f.cyl((bx, 0.1, bz), (bx, 0.35, bz), 0.22, BLACK))
    out += ring_surround(f, *P(487, 776), 1.625, "cone")
    out += small_switch(f, *P(582, 820)) + small_switch(f, *P(620, 820))
    out += strip(f, *P(681, 790), 2.0, 0.5)
    for x in (784, 856, 928, 1001, 1073, 1146):
        out += strip(f, *P(x, 837), 2.0, 0.5)
    return out


def panel_6(f, P):
    out = grille_mesh(f, *P(791, 445), 6.5, 4.0, 5.5, 3.0)
    out += lever_bank(f, *P(790, 553), "rryyr", width=8.5)
    out += strip(f, *P(796, 621), 11.0, 0.5)
    for x, y in ((616, 524), (959, 524), (543, 640), (1032, 640), (463, 768), (1112, 768)):
        out += lamp(f, *P(x, y), lit=0.8)
        out += screw(f, *P(x - 37, y - 27)) + screw(f, *P(x + 37, y + 27))
    out += chrome_lever(f, *P(600, 707), -90.0) + chrome_lever(f, *P(983, 707), 90.0)
    out += ring_surround(f, *P(570, 800), 1.625, "red") + ring_surround(f, *P(1005, 800), 1.625, "arrow")
    out += main_lever(f, *P(788, 738), knob_at=0.8, red=True)
    out += strip(f, *P(691, 800), 4.5, 0.5) + strip(f, *P(885, 800), 4.5, 0.5)
    return out


# The drawings' middles and outer edges, in their pixels.
PANELS = {1: (panel_1, 807.5, 883.0), 2: (panel_2, 810.0, 913.0), 3: (panel_3, 797.5, 905.0),
          4: (panel_4, 810.0, 913.0), 5: (panel_5, 810.0, 901.0), 6: (panel_6, 790.0, 903.0)}


# --- The console ---------------------------------------------------------------

def hex_pts(apothem, turn=0.0):
    """A hexagon's corners about the y axis: its flats face 90 + 60k degrees
    (panel 1's toward +z) once turned turn degrees."""
    r = apothem * 2.0 / math.sqrt(3.0)
    return [(r * math.cos(math.radians(turn + 60.0 * k)), r * math.sin(math.radians(turn + 60.0 * k))) for k in range(6)]


def ring_mesh(world, inner, outer, mats):
    """Faces joining two closed loops of points (each the same length)."""
    n = len(inner)
    verts = [list(map(r4, p)) for p in inner + outer]
    faces = []
    for k in range(n):
        a, b = k, (k + 1) % n
        faces += [[a, b, n + b], [a, n + b, n + a]]
    return {"type": "mesh", "vertices": verts, "faces": faces, "doubleSided": True, "color": [0.5, 0.5, 0.5],
            "materials": mats}


def tube(cx, cz, r0, r1, y0, y1, mats, n=96):
    """A closed tube (a Perspex column's wall): a mesh whose faces wind
    and whose normals point out of the material, so glass bends light in
    and out of it as a solid's would."""
    verts, normals, faces = [], [], []

    def ring(r, y, sign, flat=None):
        base = len(verts)
        for k in range(n):
            a = 2.0 * math.pi * k / n
            verts.append([r4(cx + r * math.cos(a)), r4(y), r4(cz + r * math.sin(a))])
            normals.append(flat if flat else [r4(sign * math.cos(a)), 0.0, r4(sign * math.sin(a))])
        return base

    def band(a, b, flip):
        for k in range(n):
            k1 = (k + 1) % n
            f1, f2 = [a + k, a + k1, b + k1], [a + k, b + k1, b + k]
            faces.extend([f1[::-1], f2[::-1]] if flip else [f1, f2])

    band(ring(r1, y0, 1.0), ring(r1, y1, 1.0), False)
    band(ring(r0, y0, -1.0), ring(r0, y1, -1.0), True)
    band(ring(r0, y1, 1.0, [0.0, 1.0, 0.0]), ring(r1, y1, 1.0, [0.0, 1.0, 0.0]), True)
    band(ring(r0, y0, 1.0, [0.0, -1.0, 0.0]), ring(r1, y0, 1.0, [0.0, -1.0, 0.0]), False)
    return {"type": "mesh", "vertices": verts, "faces": faces, "normals": normals, "smooth": True,
            "color": [0.5, 0.5, 0.5], "materials": mats}


def console(cx, cz, turn=0.0):
    """The console at (cx, cz), panel 1 facing turn degrees from +z (toward
    -x for positive turns)."""
    out = []
    I = INCH

    def loop(apothem, y, rotate=0.0):
        return [[cx + x * I, y * I, cz + z * I] for x, z in hex_pts(apothem, rotate - turn)]

    # The plinth: a hexagon 34 in across its flats, with a step at its foot,
    # its supporting fins at the corners, the skirt flaring out to the rim.
    out.append(ring_mesh(None, loop(17.5, 0.0), loop(17.5, 0.5), green()))
    out.append(ring_mesh(None, loop(17.0, 0.5), loop(17.0, 24.25), green()))
    out.append(ring_mesh(None, loop(17.0, 24.25), loop(36.37, 30.0), green()))
    out.append(ring_mesh(None, loop(36.37, 30.0), loop(36.37, 33.0), green()))
    out.append(ring_mesh(None, loop(36.37, 30.0), loop(0.01, 30.0), green()))
    # The six panels' slope, the collar and the column's well.
    out.append(ring_mesh(None, loop(36.37, 33.0), loop(15.0, 40.0), green()))
    out.append(ring_mesh(None, loop(15.0, 40.0), loop(13.0, 42.0), green()))
    out.append(ring_mesh(None, loop(13.0, 42.0), loop(11.3, 42.0), green()))
    # A ring of the top's color closing the collar round the column.
    out.append({"type": "disc", "center": [r4(cx), r4(41.99 * I), r4(cz)], "radius": r4(11.4 * I),
                "innerRadius": r4(10.98 * I), "color": [0.5, 0.5, 0.5], "materials": green()})
    out.append({"type": "disc", "center": [r4(cx), r4(36.0 * I), r4(cz)], "radius": r4(11.1 * I),
                "color": [0.5, 0.5, 0.5], "materials": matte([0.1, 0.1, 0.1])})

    world = Frame([cx, 0.0, cz], [1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0])
    # The plinth's recess (the hole in panel 4's face) and the fins.
    for k in range(6):
        th = math.radians(90.0 - 60.0 * k + turn)
        d = (math.cos(th), math.sin(th))
        if k == 3:
            g = Frame([cx + d[0] * 17.02 * I, 0.0, cz + d[1] * 17.02 * I], [-d[1], 0.0, d[0]], [d[0], 0.0, d[1]],
                      [0.0, 1.0, 0.0])
            out.append(g.quad((0.0, 13.0), 12.0, 18.0, 0.0, matte([0.03, 0.04, 0.05])))
        # The fins on the plinth's corners.
        ca = th + math.radians(30.0)
        e = (math.cos(ca), math.sin(ca))
        r0 = 17.0 * 2.0 / math.sqrt(3.0)
        pts = [(r0, 0.5), (r0 + 1.0, 0.5), (r0 + 1.0, 24.25), (36.37 * 2.0 / math.sqrt(3.0) - 1.0, 29.9),
               (r0, 29.9)]
        verts = [[r4(cx + e[0] * r * I - e[1] * s * 0.75 * I), r4(y * I), r4(cz + e[1] * r * I + e[0] * s * 0.75 * I)]
                 for s in (-1.0, 1.0) for r, y in pts]
        faces = [[0, 1, 2], [0, 2, 3], [0, 3, 4], [5, 7, 6], [5, 8, 7], [5, 9, 8], [1, 6, 7], [1, 7, 2], [2, 7, 8],
                 [2, 8, 3]]
        out.append({"type": "mesh", "vertices": verts, "faces": faces, "doubleSided": True, "color": [0.5, 0.5, 0.5],
                    "materials": green()})
        # The panels' dividing fins, along the slope's corners: a ridge 3.5
        # in wide at its foot and 1 in proud.
        corner_o = (36.37 * 2.0 / math.sqrt(3.0), 33.0)
        corner_i = (15.0 * 2.0 / math.sqrt(3.0), 40.0)
        n = (-e[1], e[0])
        ridge = []
        for r, y in (corner_o, corner_i):
            ridge += [[cx + (e[0] * r - n[0] * 1.75) * I, y * I, cz + (e[1] * r - n[1] * 1.75) * I],
                      [cx + e[0] * r * I, (y + 1.0) * I, cz + e[1] * r * I],
                      [cx + (e[0] * r + n[0] * 1.75) * I, y * I, cz + (e[1] * r + n[1] * 1.75) * I]]
        out.append({"type": "mesh", "vertices": [list(map(r4, v)) for v in ridge],
                    "faces": [[0, 1, 4], [0, 4, 3], [1, 2, 5], [1, 5, 4], [0, 1, 2], [3, 5, 4]],
                    "doubleSided": True, "color": [0.5, 0.5, 0.5], "materials": green()})

    # The panels' controls.
    s = math.hypot(21.37, 7.0)
    for k in range(1, 7):
        th = math.radians(90.0 - 60.0 * (k - 1) + turn)
        d = (math.cos(th), 0.0, math.sin(th))
        ux = [-d[2], 0.0, d[0]]
        uz = [-d[0] * 21.37 / s, 7.0 / s, -d[2] * 21.37 / s]
        uy = [d[0] * 7.0 / s, 21.37 / s, d[2] * 7.0 / s]
        # The panel's outer edge (Farrell's 1 in strip is the rim's top).
        o = [cx + d[0] * 36.37 * I, 33.0 * I, cz + d[2] * 36.37 * I]
        f = Frame(o, ux, uy, uz)
        make, mx, by = PANELS[k]

        def P(px, py, mx=mx, by=by):
            return ((px - mx) / 24.0, (by - py) / 24.0 - 1.0)

        out += make(f, P)
    # The column: a Perspex cylinder 22 in across and 16 in tall with its
    # bevelled top, the time rotor's drum and lamps inside.
    perspex = water([0.94, 0.96, 0.97], ior=1.49, distance=3.0)
    out.append(tube(cx, cz, 10.75 * I, 11.0 * I, 42.0 * I, 57.75 * I, perspex))
    out.append({"type": "torus", "center": [r4(cx), r4(57.75 * I), r4(cz)], "majorRadius": r4(10.875 * I),
                "minorRadius": r4(0.25 * I), "color": [0.5, 0.5, 0.5], "materials": perspex})
    out.append({"type": "cylinder", "base": [r4(cx), r4(57.76 * I), r4(cz)], "top": [r4(cx), r4(58.0 * I), r4(cz)],
                "radius": r4(10.9 * I), "capped": True, "color": [0.5, 0.5, 0.5], "materials": perspex})
    # Inside: Farrell's central column, a chrome pole with its frames, the
    # mirrored triangles, the pair of ribbed balls, the cage bowl.
    world = Frame([cx, 0.0, cz], [1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0])
    out.append(world.cyl((0.0, 36.0, 0.0), (0.0, 57.0, 0.0), 0.6, CHROME))
    for y in (44.5, 54.0):
        out.append(world.cyl((-7.0, y, 0.0), (7.0, y, 0.0), 0.3, CHROME))
    out.append(world.cyl((-7.0, 44.5, 0.0), (-7.0, 56.5, 0.0), 0.3, CHROME))
    out.append(world.cyl((7.0, 44.5, 0.0), (7.0, 56.5, 0.0), 0.3, CHROME))
    out.append(world.cyl((-7.0, 56.5, 0.0), (7.0, 56.5, 0.0), 0.3, CHROME))
    out.append(world.box((-3.9, 55.0, 0.0), (4.2, 2.4, 0.1), shiny([0.15, 0.15, 0.17])))
    out.append(world.box((3.9, 55.0, 0.0), (4.2, 2.4, 0.1), shiny([0.15, 0.15, 0.17])))
    out.append(world.box((0.0, 43.4, 0.0), (2.6, 1.6, 2.6), water([0.8, 0.8, 1.0], ior=1.49, distance=0.5)))
    for sx in (-5.0, 5.0):
        out.append(world.cyl((0.0, 42.0, 0.0), (sx, 42.0, 0.0), 0.3, CHROME))
        out.append(world.sphere((sx, 42.0, 0.0), 1.6, metal("aluminum", 0.3, tint=[0.85, 0.8, 0.7])))
    out.append(world.disc((0.0, 41.5, 0.0), 9.5, lamp_glass([0.9, 0.95, 1.0], 0.9)))
    return out


# --- The room ------------------------------------------------------------------
# From Farrell's floor plan of the set (TARDIS Builders, 2013), at 2.84 of its
# pixels an inch, the console's middle at (582, 640).

def plan(px, py):
    return ((px - 582.0) / 2.84 * INCH, (640.0 - py) / 2.84 * INCH)


def roundel_wall(x0, z0, x1, z1, height=125.0 * INCH, face=1.0, lit=True):
    """A 3D wall: Brachacki's flats 125 in tall, set with 25 in roundels 27
    in apart up each column and the columns 24 in apart, alternate columns
    half a roundel higher, so they break the top and bottom edges. Each
    roundel is a hole cut through the flat, a shallow translucent dish
    behind it lit from behind."""
    length = math.hypot(x1 - x0, z1 - z0)
    ux, uz = (x1 - x0) / length, (z1 - z0) / length
    nx, nz = -uz * face, ux * face                      # toward the room
    cxw, czw = (x0 + x1) / 2.0, (z0 + z1) / 2.0
    turn = math.degrees(math.atan2(uz, ux))
    depth = 1.5 * INCH
    paint = lacquer(TX23, roughness=0.6)
    holes = []
    columns = int((length - 3.0 * INCH) / (24.0 * INCH))
    for col in range(columns):
        u = (col - (columns - 1) / 2.0) * 24.0 * INCH
        y = (1.125 + 12.5) * INCH if col % 2 == 0 else (1.125 + 12.5 - 13.5) * INCH
        while y - 12.5 * INCH < height:
            x, z = cxw + ux * u, czw + uz * u
            holes.append({"type": "cylinder", "base": [r4(x - nx * depth), r4(y), r4(z - nz * depth)],
                          "top": [r4(x + nx * depth), r4(y), r4(z + nz * depth)],
                          "radius": r4(12.5 * INCH), "capped": True, "color": [0.5, 0.5, 0.5], "materials": paint})
            y += 27.0 * INCH
    slab = {"type": "box", "center": [r4(cxw), r4(height / 2.0), r4(czw)], "size": [r4(length), r4(height), r4(depth)],
            "rotation": [0.0, r4(-turn), 0.0], "color": [0.5, 0.5, 0.5], "materials": paint}
    out = [{"type": "csg", "operation": "difference", "objects": [slab] + holes}]
    back = 0.16
    out.append({"type": "box", "center": [r4(cxw - nx * back), r4(height / 2.0), r4(czw - nz * back)],
                "size": [r4(length), r4(height), 0.02], "rotation": [0.0, r4(-turn), 0.0], "color": [0.5, 0.5, 0.5],
                "materials": glow([0.62, 0.63, 0.6]) if lit else matte([0.7, 0.72, 0.68])})
    return out


def photo_wall(x0, z0, x1, z1, height=125.0 * INCH):
    """The photo blow-up walls: photographs of roundels, printed on canvas
    stretched on frames, flat, the roundels' shading printed in."""
    length = math.hypot(x1 - x0, z1 - z0)
    ux, uz = (x1 - x0) / length, (z1 - z0) / length
    nx, nz = -uz, ux
    turn = math.degrees(math.atan2(uz, ux))
    cxw, czw = (x0 + x1) / 2.0, (z0 + z1) / 2.0
    out = [{"type": "box", "center": [r4(cxw), r4(height / 2.0), r4(czw)], "size": [r4(length), r4(height), 0.03],
            "rotation": [0.0, r4(-turn), 0.0], "color": [0.5, 0.5, 0.5], "materials": matte(TX23)}]
    columns = int((length - 3.0 * INCH) / (24.0 * INCH))
    for col in range(columns):
        u = (col - (columns - 1) / 2.0) * 24.0 * INCH
        y = 13.625 * INCH if col % 2 == 0 else 0.125 * INCH
        while y - 12.5 * INCH < height:
            if 0.0 < y < height - 6.0 * INCH:
                x, z = cxw + ux * u + nx * 0.017, czw + uz * u + nz * 0.017
                rot = [90.0, r4(-turn), 0.0]
                out.append({"type": "disc", "center": [r4(x), r4(y), r4(z)], "radius": r4(12.5 * INCH),
                            "rotation": rot, "color": [0.5, 0.5, 0.5],
                            "materials": matte([c * 1.15 for c in TX23])})
                out.append({"type": "disc", "center": [r4(x + nx * 0.001), r4(y + 1.0 * INCH), r4(z + nz * 0.001)],
                            "radius": r4(11.0 * INCH), "rotation": rot, "color": [0.5, 0.5, 0.5],
                            "materials": matte([c * 1.35 for c in TX23])})
            y += 27.0 * INCH
    return out


def wall_box(x0, z0, x1, z1, height, thick, mats, y0=0.0):
    length = math.hypot(x1 - x0, z1 - z0)
    turn = math.degrees(math.atan2(z1 - z0, x1 - x0))
    return {"type": "box", "center": [r4((x0 + x1) / 2.0), r4(y0 + height / 2.0), r4((z0 + z1) / 2.0)],
            "size": [r4(length), r4(height), r4(thick)], "rotation": [0.0, r4(-turn), 0.0], "color": [0.5, 0.5, 0.5],
            "materials": mats}


def fault_locator():
    """The fault locator: bays 48 in wide and 10 ft tall across the back,
    their back panels set with rows of lamps, Perspex screens in metal
    frames before them, round louvred downlighters on drums at their tops,
    the scanner raised in the middle bay."""
    out = []
    z_front, z_back = plan(0, 462)[1], plan(0, 325)[1]
    H = 120.0 * INCH
    world = Frame([0.0, 0.0, 0.0], [1.0, 0.0, 0.0], [0.0, 1.0, 0.0], [0.0, 0.0, 1.0])
    panel = shiny([0.62, 0.66, 0.6], influence=0.1, power=20.0)
    frame = shiny([0.45, 0.46, 0.48], influence=0.4, power=30.0)
    perspex = water([0.92, 0.95, 0.97], ior=1.49, distance=1.0)
    xs = [plan(px, 0)[0] for px in (310, 446, 582, 718, 855)]
    bay = 48.0 * INCH
    # The end blocks and their triangles.
    for sx in (-1.0, 1.0):
        x = sx * (bay * 2.5 + 0.32)
        out.append({"type": "box", "center": [r4(x), r4(H / 2), r4((z_front + z_back) / 2)], "size": [0.62, r4(H), r4(z_back - z_front)],
                    "color": [0.5, 0.5, 0.5], "materials": panel})
    # The back panels and their lamps.
    out.append({"type": "box", "center": [0.0, r4(H / 2), r4(z_back)], "size": [r4(bay * 5), r4(H), 0.05],
                "color": [0.5, 0.5, 0.5], "materials": panel})
    for k, x in enumerate(xs):
        for r in range(3):
            for c in range(4):
                if (r * 4 + c + k * 3) % 5 in (0, 2):
                    lx, ly = x - 0.45 + c * 0.3, 1.2 + r * 0.22 + (k % 2) * 0.3
                    hue = [(1.0, 0.9, 0.6), (1.0, 0.25, 0.1), (0.5, 0.9, 0.5), (1.0, 0.9, 0.6)][(r + c + k) % 4]
                    out.append({"type": "sphere", "center": [r4(lx), r4(ly), r4(z_back - 0.035)], "radius": 0.022,
                                "materials": glow([h * 1.4 for h in hue], "tungsten")})
                elif (r + c + k) % 3 == 0:
                    out.append({"type": "box", "center": [r4(lx if False else x - 0.45 + c * 0.3), r4(1.2 + r * 0.22 + (k % 2) * 0.3), r4(z_back - 0.03)],
                                "size": [0.07, 0.07, 0.02], "color": [0.5, 0.5, 0.5], "materials": DARK})
        # A diamond and a couple of square inspection plates.
        out.append({"type": "box", "center": [r4(x + 0.3), 0.7, r4(z_back - 0.03)], "size": [0.08, 0.08, 0.02],
                    "rotation": [0.0, 0.0, 45.0], "color": [0.5, 0.5, 0.5], "materials": DARK})
        # The frames and the Perspex screen.
        for sx in (-0.5, 0.5):
            out.append({"type": "box", "center": [r4(x + sx * bay), r4(H / 2), r4(z_front)], "size": [0.04, r4(H), 0.04],
                        "color": [0.5, 0.5, 0.5], "materials": frame})
        for y in (0.06, H * 0.42, H - 0.5):
            out.append({"type": "box", "center": [r4(x), r4(y), r4(z_front)], "size": [r4(bay), 0.04, 0.04],
                        "color": [0.5, 0.5, 0.5], "materials": frame})
        if k != 2:
            out.append({"type": "box", "center": [r4(x), r4((H - 0.5) / 2 + 0.03), r4(z_front + 0.01)],
                        "size": [r4(bay - 0.05), r4(H - 0.56), 0.008], "color": [0.5, 0.5, 0.5], "materials": perspex})
        # The downlighter: a drum and a round louvred light under it.
        out.append(world.cyl(((x) / INCH, (H - 0.25) / INCH, ((z_front + z_back) / 2) / INCH),
                             ((x) / INCH, H / INCH, ((z_front + z_back) / 2) / INCH), 19.0,
                             shiny([0.6, 0.62, 0.6], influence=0.2)))
        out.append({"type": "disc", "center": [r4(x), r4(H - 0.26), r4((z_front + z_back) / 2)], "radius": r4(17.0 * INCH),
                    "rotation": [180.0, 0.0, 0.0], "color": [0.5, 0.5, 0.5],
                    "materials": glow([1.3, 1.3, 1.25], "tungsten")})
        for ring in (6.0, 10.0, 14.0):
            out.append({"type": "torus", "center": [r4(x), r4(H - 0.28), r4((z_front + z_back) / 2)],
                        "majorRadius": r4(ring * INCH), "minorRadius": r4(0.4 * INCH), "color": [0.5, 0.5, 0.5],
                        "materials": shiny([0.5, 0.5, 0.5])})
    # The scanner: a television screen raised on two poles in the middle bay.
    zc = z_front + 0.35
    for sx in (-0.25, 0.25):
        out.append({"type": "cylinder", "base": [sx, 0.0, r4(zc)], "top": [sx, 1.95, r4(zc)], "radius": 0.02,
                    "capped": True, "color": [0.5, 0.5, 0.5], "materials": frame})
    out.append({"type": "box", "center": [0.0, 2.15, r4(zc)], "size": [0.75, 0.6, 0.5], "color": [0.5, 0.5, 0.5],
                "materials": shiny([0.55, 0.57, 0.55], influence=0.2)})
    out.append({"type": "box", "center": [0.0, 2.15, r4(zc - 0.251)], "size": [0.6, 0.45, 0.004], "color": [0.5, 0.5, 0.5],
                "materials": glow([0.35, 0.38, 0.4], "tungsten")})
    out.append({"type": "box", "center": [0.0, 2.15, r4(zc - 0.249)], "size": [0.66, 0.51, 0.003], "color": [0.5, 0.5, 0.5],
                "materials": DARK})
    # Two panels of lamps beside it, as on the set.
    for sx in (-0.75, 0.75):
        out.append({"type": "box", "center": [sx, 1.35, r4(z_front + 0.25)], "size": [0.22, 0.32, 0.04],
                    "color": [0.5, 0.5, 0.5], "materials": WHITE})
        for r in range(4):
            for c in range(2):
                out.append({"type": "sphere", "center": [r4(sx - 0.05 + c * 0.1), r4(1.23 + r * 0.08), r4(z_front + 0.225)],
                            "radius": 0.016, "materials": glow([1.4, 0.3, 0.15] if (r + c) % 2 else [1.4, 1.3, 0.9], "tungsten")})
    return out


def column(x0, z0, x1, z1):
    """One of the two columns: a tall Perspex-sided frame on castors."""
    out = []
    H = 118.0 * INCH
    frame = shiny([0.45, 0.46, 0.48], influence=0.4, power=30.0)
    perspex = water([0.92, 0.95, 0.97], ior=1.49, distance=1.0)
    for x in (x0, x1):
        for z in (z0, z1):
            out.append({"type": "box", "center": [r4(x), r4(H / 2), r4(z)], "size": [0.04, r4(H), 0.04],
                        "color": [0.5, 0.5, 0.5], "materials": frame})
    for y in (0.08, H / 2, H):
        out.append({"type": "box", "center": [r4((x0 + x1) / 2), r4(y), r4(z0)], "size": [r4(abs(x1 - x0)), 0.04, 0.04],
                    "color": [0.5, 0.5, 0.5], "materials": frame})
        out.append({"type": "box", "center": [r4((x0 + x1) / 2), r4(y), r4(z1)], "size": [r4(abs(x1 - x0)), 0.04, 0.04],
                    "color": [0.5, 0.5, 0.5], "materials": frame})
        for x in (x0, x1):
            out.append({"type": "box", "center": [r4(x), r4(y), r4((z0 + z1) / 2)], "size": [0.04, 0.04, r4(abs(z1 - z0))],
                        "color": [0.5, 0.5, 0.5], "materials": frame})
    out.append({"type": "box", "center": [r4((x0 + x1) / 2), r4(H / 2), r4(min(z0, z1))], "size": [r4(abs(x1 - x0)), r4(H), 0.008],
                "color": [0.5, 0.5, 0.5], "materials": perspex})
    for x in (x0, x1):
        out.append({"type": "box", "center": [r4(x), r4(H / 2), r4((z0 + z1) / 2)], "size": [0.008, r4(H), r4(abs(z1 - z0))],
                    "color": [0.5, 0.5, 0.5], "materials": perspex})
    # A lamp unit inside, as on the set.
    out.append({"type": "box", "center": [r4((x0 + x1) / 2), 1.5, r4((z0 + z1) / 2)], "size": [0.3, 0.6, 0.3],
                "color": [0.5, 0.5, 0.5], "materials": shiny([0.3, 0.3, 0.32])})
    return out


def canopy(cx, cz):
    """The canopy over the hexagonal floor plate before the console: a
    hexagonal frame hung from the grid, a big round louvred light in it."""
    out = []
    y = 3.35
    for apothem, w in ((61.0, 7.0), (44.0, 7.0)):
        pts = hex_pts(apothem, 0.0)
        for k in range(6):
            (ax, az), (bx, bz) = pts[k], pts[(k + 1) % 6]
            out.append(wall_box(cx + ax * INCH, cz + az * INCH, cx + bx * INCH, cz + bz * INCH, 0.3, w * INCH,
                                lacquer(TX23, roughness=0.5), y0=y))
    out.append({"type": "disc", "center": [r4(cx), r4(y + 0.05), r4(cz)], "radius": r4(28.0 * INCH),
                "rotation": [180.0, 0.0, 0.0], "color": [0.5, 0.5, 0.5], "materials": glow([1.4, 1.4, 1.35], "tungsten")})
    for ring in range(4, 28, 4):
        out.append({"type": "torus", "center": [r4(cx), r4(y + 0.03), r4(cz)], "majorRadius": r4(ring * INCH),
                    "minorRadius": r4(0.5 * INCH), "color": [0.5, 0.5, 0.5], "materials": shiny([0.6, 0.6, 0.6])})
    return out


def room(lit_roundels=True):
    out = [{"type": "plane", "position": [0.0, 0.0, 0.0], "normal": [0.0, 1.0, 0.0], "color": [0.5, 0.5, 0.5],
            "materials": shiny([0.42, 0.46, 0.5], influence=0.15, power=8.0)}]
    # The hexagonal floor plates: metal under the console, pale under the
    # canopy.
    def plate(cx, cz, r, y, mats):
        ring = [[r4(cx + r * math.cos(math.radians(60.0 * k))), y, r4(cz + r * math.sin(math.radians(60.0 * k)))]
                for k in range(6)]
        return {"type": "mesh", "vertices": [[r4(cx), y, r4(cz)]] + ring, "faces": [[0, 1 + k, 1 + (k + 1) % 6] for k in range(6)],
                "doubleSided": True, "color": [0.5, 0.5, 0.5], "materials": mats}
    out.append(plate(0.0, 0.0, 70.0 * INCH, 0.004, shiny([0.38, 0.39, 0.4], influence=0.35, power=25.0)))
    cx, cz = plan(582, 975)
    out.append(plate(cx, cz, 70.0 * INCH, 0.003, matte([0.7, 0.62, 0.52])))
    out += canopy(*plan(582, 918))
    out += fault_locator()
    out += column(*plan(170, 470), *plan(272, 605))
    out += column(*plan(893, 470), *plan(995, 605))
    # The walls: the photo blow-up wall down the left, the 3D walls at the
    # left front and the right back, the partitions and the doors to the
    # living quarters at the right, the main doors at the front.
    out += photo_wall(*plan(22, 40), *plan(22, 1065))
    out += roundel_wall(*plan(160, 1070), *plan(340, 1450), face=1.0, lit=lit_roundels)
    out += roundel_wall(*plan(1172, 42), *plan(1172, 450), face=-1.0, lit=lit_roundels)
    out.append(wall_box(*plan(160, 25), *plan(1140, 25), 3.6, 0.05, matte([0.3, 0.32, 0.3])))
    perspex = water([0.9, 0.93, 0.96], ior=1.49, distance=0.8)
    out.append(wall_box(*plan(1145, 455), *plan(1180, 580), 110.0 * INCH, 0.01, perspex))
    out.append(wall_box(*plan(1180, 860), *plan(1245, 1120), 110.0 * INCH, 0.01, perspex))
    out.append(wall_box(*plan(1165, 585), *plan(1165, 855), 125.0 * INCH, 0.1, lacquer(TX23, roughness=0.6)))
    out.append(wall_box(*plan(1150, 610), *plan(1150, 830), 84.0 * INCH, 0.02, shiny([0.85, 0.85, 0.82], influence=0.1)))
    out.append(wall_box(*plan(1149, 720), *plan(1149, 721), 84.0 * INCH, 0.03, DARK))
    # The main doors' wall.
    out += roundel_wall(*plan(350, 1458), *plan(808, 1458), face=1.0, lit=lit_roundels)
    return out


# --- Textures ------------------------------------------------------------------

def write_png(path, width, height, rows):
    def chunk(kind, data):
        return struct.pack('>I', len(data)) + kind + data + struct.pack('>I', zlib.crc32(kind + data) & 0xffffffff)
    raw = b''.join(b'\x00' + bytes(row) for row in rows)
    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', width, height, 8, 2, 0, 0, 0)) +
                chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def mesh_texture(path, n=64):
    """Expanded metal, one diamond an inch: dark gaps, grey strands."""
    rows = []
    for j in range(n):
        row = []
        for i in range(n):
            u, v = (i + 0.5) / n, (j + 0.5) / n
            # Distance to the diamond lattice's strands.
            a = abs(((u + v * 2.0) % 1.0) - 0.5)
            b = abs(((u - v * 2.0) % 1.0) - 0.5)
            s = min(a, b)
            c = 150 if s < 0.09 else (90 if s < 0.12 else 6)
            row += [c, c, c]
        rows.append(row)
    write_png(path, n, n, rows)


def perf_texture(path, n=64):
    """A perforated cream plastic, eight holes an inch on a square grid."""
    rows = []
    for j in range(n):
        row = []
        for i in range(n):
            u, v = ((i + 0.5) / n * 8.0) % 1.0, ((j + 0.5) / n * 8.0) % 1.0
            d = math.hypot(u - 0.5, v - 0.5)
            row += [20, 18, 12] if d < 0.28 else [205, 190, 150]
        rows.append(row)
    write_png(path, n, n, rows)


SHUTTER = 0.0005    # 1/2000 s at f/5.6 on ISO 160: the scene's linear 1 near mid-grey

MESH_TEXTURE = {"type": "image", "file": "tardis_mesh.png"}
PERF_TEXTURE = {"type": "image", "file": "tardis_perf.png"}


# --- The shots -----------------------------------------------------------------

def studio_lights(k=1.0, spectrum="tungsten"):
    """The studio's lamps on the grid: tungsten for the 405-line camera,
    white (balanced for) on color film."""
    def fix(l):
        l = dict(l, color=[c * k for c in l["color"]])
        if not spectrum:
            del l["spectrum"]
        return l
    return [fix(l) for l in [{"type": "spot", "position": [-3.0, 6.5, -4.0], "direction": [3.0, -6.0, 4.0], "angle": 42.0, "falloff": 6.0,
             "color": [1.3, 1.3, 1.3], "spectrum": "tungsten"},
            {"type": "spot", "position": [3.5, 6.5, -3.5], "direction": [-3.5, -6.2, 3.5], "angle": 42.0, "falloff": 6.0,
             "color": [0.9, 0.9, 0.9], "spectrum": "tungsten"},
            {"type": "spot", "position": [0.0, 7.0, -1.5], "direction": [0.0, -7.0, 1.6], "angle": 30.0, "falloff": 4.0,
             "color": [1.1, 1.1, 1.1], "spectrum": "tungsten"},
            {"type": "spot", "position": [0.5, 6.5, 4.5], "direction": [-0.5, -6.0, -4.6], "angle": 30.0, "falloff": 4.0,
             "color": [0.6, 0.6, 0.6], "spectrum": "tungsten"},
            {"type": "spot", "position": [-4.0, 6.0, 0.5], "direction": [4.0, -5.0, 1.5], "angle": 40.0, "falloff": 4.0,
             "color": [0.6, 0.6, 0.6], "spectrum": "tungsten"},
            # A fill from beside the camera, low, into the plinth.
            {"type": "spot", "position": [3.2, 1.4, -4.2], "direction": [-3.2, -0.6, 4.2], "angle": 25.0, "falloff": 6.0,
             "color": [0.35, 0.35, 0.35], "spectrum": "tungsten"}]]


def control_room(name, size, grid, color):
    objects = room() + console(0.0, 0.0)
    camera = {"position": [3.5, 1.75, -3.9], "lookAt": [-0.6, 1.15, 0.5], "verticalAngle": 44.0}
    if color:
        camera["colorModel"] = {"type": "film", "stock": "ektachrome-ef", "shutter": SHUTTER, "fStop": 5.6,
                                "width": 35.0, "grain": 0.25, "seed": 3}
    else:
        # The Pye's Ortal sees less: back off through the set's open corner.
        camera["position"] = [6.2, 2.1, -6.8]
        camera["body"] = "pye-mk3"
        camera["lens"] = {"fNumber": 5.6, "focusDistance": 9.9}
        camera["colorModel"] = {"type": "tube", "tube": "image-orthicon", "lines": 405, "fStop": 32.0, "seed": 2}
    lights = studio_lights(0.7, None) if color else studio_lights()
    return scene(name, size, grid, camera, objects, lights, [0.0, 0.0, 0.0], depth=6)


def console_panels(name, size, grid):
    objects = room() + console(0.0, 0.0)
    camera = {"position": [-1.5, 1.6, -1.15], "lookAt": [0.0, 0.9, 0.05], "verticalAngle": 34.0,
              "colorModel": {"type": "film", "stock": "ektachrome-ef", "shutter": SHUTTER, "fStop": 5.6, "width": 35.0,
                             "grain": 0.2, "seed": 4}}
    return scene(name, size, grid, camera, objects, studio_lights(0.7, None), [0.0, 0.0, 0.0], depth=6)


def main():
    global FONT
    args = sys.argv[1:]
    width = 960
    quick = "--quick" in args
    if quick:
        args.remove("--quick")
    if "--size" in args:
        i = args.index("--size")
        width = int(args[i + 1])
        del args[i:i + 2]
    out = args[0] if args else "."
    os.makedirs(out, exist_ok=True)
    fonts = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "scenes", "fonts", "Lato-Bold.ttf")
    FONT = os.path.relpath(os.path.abspath(fonts), os.path.abspath(out)).replace(os.sep, "/")
    mesh_texture(os.path.join(out, "tardis_mesh.png"))
    perf_texture(os.path.join(out, "tardis_perf.png"))
    g = 1 if quick else None
    shots = [("control_room", control_room("control_room", (width, width * 3 // 4), g or 5, False)),
             ("control_room_color", control_room("control_room_color", (width, width * 3 // 4), g or 5, True)),
             ("console_panels", console_panels("console_panels", (width, width * 2 // 3), g or 6))]
    for name, data in shots:
        path = os.path.join(out, name + ".ray")
        with open(path, "w", newline="\n") as f:
            json.dump(data, f, indent=1)
            f.write("\n")
        print(path, len(data["objects"]), "objects")


if __name__ == "__main__":
    main()
