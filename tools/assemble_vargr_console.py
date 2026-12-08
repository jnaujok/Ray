#!/usr/bin/env python3
"""Assembles Vargr's "Sixties Tardis Console" (https://www.thingiverse.com/thing:3025272,
CC BY-NC) into world-space OBJ files for the control room showcase of
tools/make_historic_showcases.py (--console DIR).

The model is not part of Ray and is not in the repository: download its files
from Thingiverse yourself, then

    tools/assemble_vargr_console.py SOURCE_DIR OUT_DIR

SOURCE_DIR holds the STL files (Console_Bottom.stl, Console_Top.stl, the six
1963 panels, Time_Rotor_a.stl and 4_Drum_time_rotor_internals.stl). The parts
are scaled from the model's 1:12.74 (5.5-inch figures) to full size, set on
each other and turned into Ray's frame (y up), the console standing at
(0, 0, 1). Renders made with it carry the model's non-commercial terms.
"""
import sys, math, os
import struct
def load(p):
    b=open(p,'rb').read()
    if b[:5]==b'solid' and b'facet' in b[:300]:
        v=[tuple(map(float,l.split()[1:4])) for l in b.decode(errors='ignore').splitlines() if l.strip().startswith('vertex')]
        return v
    n=struct.unpack('<I',b[80:84])[0]; v=[]
    for i in range(n):
        o=84+i*50
        for k in range(3): v.append(struct.unpack('<3f',b[o+12+k*12:o+24+k*12]))
    return v
SRC, OUT = sys.argv[1], sys.argv[2]
os.makedirs(OUT, exist_ok=True)
K = 12.74 / 1000.0            # 1:12.74 (5.5-inch figures), mm to m
CX, CZ = 0.0, 1.0             # the console's place on the floor
def world(p):                  # model mm (z up, right-handed) -> Ray m (y up, left-handed)
    return (CX + p[0] * K, p[2] * K, CZ + p[1] * K)
def write(name, tris):
    with open(os.path.join(OUT, name), 'w') as f:
        for t in tris:
            for p in t:
                w = world(p); f.write('v %.6f %.6f %.6f\n' % w)
        for i in range(len(tris)):
            f.write('f %d %d %d\n' % (3*i+1, 3*i+2, 3*i+3))
def tris_of(fname, xf):
    v = load(os.path.join(SRC, fname))
    return [tuple(xf(v[i+k]) for k in range(3)) for i in range(0, len(v), 3)]
def shift(dx, dy, dz):
    return lambda p: (p[0]+dx, p[1]+dy, p[2]+dz)
# Body: the bottom (top face at z 64.3), the top on it.
body = tris_of('Console_Bottom.stl', shift(-21.234, 38.479, 0.0))
body += tris_of('Console_Top.stl', shift(-44.25, 76.7, 64.3))
write('body.obj', body)
# Panels on the six slopes: underside on the plane through apothem 70.06,
# z 7.4 (on the top), rising 20 degrees inward; wide edge outward.
slope = math.atan2(15.4, 70.06 - 27.89)
a0, z0 = 76.0, 64.3 + 7.4 - (76.0 - 70.06) * math.tan(slope)
names = ['Panel_1_repaired.stl', 'Panel_2_A.stl', 'Panel_3a.stl', 'Panel_4_repaired.stl', 'Panel_5_repaired.stl', 'Panel_6_repaired.stl']
panels = []
for k, n in enumerate(names):
    v = load(os.path.join(SRC, n))
    xmid = (min(p[0] for p in v) + max(p[0] for p in v)) / 2.0
    th = math.radians(30.0 + 60.0 * k)      # apothem directions sit between corners at 0, 60, ...
    ux, uy = math.cos(th), math.sin(th)     # outward
    ex, ey = -uy, ux                        # along the edge
    cs, sn = math.cos(slope), math.sin(slope)
    def xf(p, xmid=xmid, ux=ux, uy=uy, ex=ex, ey=ey):
        x, y, z = p[0] - xmid, p[1], p[2]
        r = a0 - y * cs + z * sn            # inward along the slope, z along its normal
        h = z0 + y * sn + z * cs
        return (ux * r + ex * x, uy * r + ey * x, h)
    panels += [tuple(xf(v[i+j]) for j in range(3)) for i in range(0, len(v), 3)]
write('panels.obj', panels)
# The time rotor: a clear tube standing in the top's collar, the drum inside.
write('rotor.obj', tris_of('Time_Rotor_a.stl', shift(-22.6, -3.6, 64.3 + 22.8)))
write('drum.obj', tris_of('4_Drum_time_rotor_internals.stl', shift(11.55, 0.0, 64.3 + 22.8)))
print('ok', len(body), len(panels))
