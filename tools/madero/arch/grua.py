"""Old red harbour portal crane on rails (original design). Origin: centre of the rail track at ground level.
Rails run along X (16 m), the jib points to +Z (the water side)."""
import math, os
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS

RED = tint((168, 34, 26))


def mats(m):
    std_materials(m, [('steel', 'red', dict(color=RED, metal=0.5, rough=0.6)),
                      ('steel', 'rail', dict(color=tint((84, 80, 76)), metal=0.8, rough=0.5)),
                      ('steel', 'dark', dict(color=tint((40, 42, 44)), metal=0.7, rough=0.5)),
                      ('white', 'cab', dict(color=tint((222, 218, 200)), rough=0.6)),
                      ('white', 'yellow', dict(color=tint((226, 180, 30)), rough=0.6)),
                      ('wood', 'sleeper', dict(color=tint((120, 100, 86)))),
                      'glass'])


def truss(m, a, b, w0, w1, panels, r_chord=0.09, r_diag=0.05):
    """square lattice boom from a (root) to b (tip); width tapers w0 -> w1"""
    a = np.asarray(a, float); b = np.asarray(b, float)
    ax = b - a; L = np.linalg.norm(ax); T = ax / L
    up = np.array([0, 1.0, 0]); side = np.cross(T, up); side /= np.linalg.norm(side); up2 = np.cross(side, T)
    corners = [(1, 1), (1, -1), (-1, -1), (-1, 1)]
    def pt(t, c):
        w = (w0 + (w1 - w0) * t) / 2
        return a + ax * t + side * (c[0] * w) + up2 * (c[1] * w)
    for c in corners:
        m.line('red', pt(0, c), pt(1, c), r_chord, 4)
    for i in range(panels):
        t0, t1 = i / panels, (i + 1) / panels
        for c, d in zip(corners, corners[1:] + corners[:1]):
            m.line('red', pt(t0, c), pt(t0, d), r_diag, 3)
            m.line('red', pt(t0, c), pt(t1, d), r_diag, 3)
    for c, d in zip(corners, corners[1:] + corners[:1]):
        m.line('red', pt(1, c), pt(1, d), r_diag, 3)


def build():
    m = Mesh('arch_grua_portuaria'); mats(m)
    # rails + sleepers
    for z in (-3.5, 3.5):
        m.box('rail', -8.5, 0.12, z - 0.09, 8.5, 0.3, z + 0.09, tile=1.0)
        m.box('rail', -8.5, 0.05, z - 0.25, 8.5, 0.12, z + 0.25, faces='+x-x+z-z+y', tile=1.0)
    for i in range(18):
        x = -8.0 + i * 0.94
        m.box('sleeper', x - 0.15, 0.0, -4.0, x + 0.15, 0.12, 4.0, faces='+x-x+z-z+y', tile=1.0)
    # bogies + wheels
    for x in (-3.4, 3.4):
        for z in (-3.5, 3.5):
            m.box('dark', x - 1.0, 0.3, z - 0.3, x + 1.0, 0.95, z + 0.3, tile=1.0, faces='+x-x+z-z+y')
            for dx in (-0.65, 0.65):
                m.cyl('dark', (x + dx, 0.55, z - 0.34), (x + dx, 0.55, z + 0.34), 0.28, 0.28, seg=10, caps=(True, True))
    # portal legs and girders
    Hp = 7.5
    for x in (-3.4, 3.4):
        for z in (-3.5, 3.5):
            m.box('red', x - 0.3, 0.95, z - 0.3, x + 0.3, Hp, z + 0.3, tile=2.0)
        m.box('red', x - 0.4, Hp, -3.8, x + 0.4, Hp + 0.9, 3.8, tile=2.0)
        # diagonal braces between legs
        m.line('red', (x, 1.0, -3.5), (x, Hp - 0.2, 3.5 * 0.0 - 0.0), 0.1, 4)
        m.line('red', (x, 1.0, 3.5), (x, Hp - 0.2, 0.0), 0.1, 4)
    for z in (-3.5, 3.5):
        m.box('red', -3.8, Hp, z - 0.4, 3.8, Hp + 0.9, z + 0.4, tile=2.0)
    for x in (-3.4, 3.4):
        m.line('red', (x, 1.0, -3.5), (-x * 0.0 + x, Hp, 3.5), 0.0, 3) if False else None
    # slewing ring + platform
    yb = Hp + 0.9
    m.cyl('dark', (0, yb, 0), (0, yb + 0.6, 0), 3.6, 3.6, seg=18, caps=(True, True), tile=2.0)
    yp = yb + 0.6
    m.cyl('red', (0, yp, 0), (0, yp + 0.25, 0), 4.4, 4.4, seg=18, caps=(True, True), tile=2.0)
    yp += 0.25
    # machinery house (counter-jib side) + counterweight
    m.box('red', -2.6, yp, -6.0, 2.6, yp + 3.2, 0.6, tile=2.0)
    m.box('dark', -2.4, yp + 3.2, -5.8, 2.4, yp + 3.4, 0.4, faces='+y+x-x+z-z', tile=2.0)
    m.box('dark', -2.2, yp, -9.2, 2.2, yp + 2.2, -6.0, tile=2.0)                   # counterweight
    for i in range(3):
        m.cyl('dark', (-1.5 + i * 1.5, yp + 3.4, -4.5), (-1.5 + i * 1.5, yp + 4.0, -4.5), 0.25, 0.2, seg=8)
    # operator cab (left of the jib root) with windows
    cx0, cx1 = 2.6, 5.6
    m.box('cab', cx0, yp, 0.4, cx1, yp + 2.6, 3.4, tile=2.0, faces='+x-x-z+y-y' if False else '+x-x-z+y')
    m.box('cab', cx0, yp, 3.38, cx1, yp + 2.6, 3.4, faces='-z', tile=2.0) if False else None
    # +z face with glazing
    m.quad('glass', [(cx0, yp + 0.8, 3.4), (cx1, yp + 0.8, 3.4), (cx1, yp + 2.3, 3.4), (cx0, yp + 2.3, 3.4)], [(4 / 8 + 0.003, .997), (5 / 8 - 0.003, .997), (5 / 8 - 0.003, 0.753), (4 / 8 + 0.003, 0.753)])
    m.quad('cab', [(cx0, yp, 3.4), (cx1, yp, 3.4), (cx1, yp + 0.8, 3.4), (cx0, yp + 0.8, 3.4)], [(0, 0), (1, 0), (1, .4), (0, .4)])
    m.quad('cab', [(cx0, yp + 2.3, 3.4), (cx1, yp + 2.3, 3.4), (cx1, yp + 2.6, 3.4), (cx0, yp + 2.6, 3.4)], [(0, 0), (1, 0), (1, .1), (0, .1)])
    m.quad('glass', [(cx1, yp + 0.8, 0.4), (cx1, yp + 0.8, 3.4), (cx1, yp + 2.3, 3.4), (cx1, yp + 2.3, 0.4)], [(5 / 8 + 0.003, .997), (6 / 8 - 0.003, .997), (6 / 8 - 0.003, 0.753), (5 / 8 - 0.003 + 0.125, 0.753)]) if False else None
    m.box('yellow', cx0, yp + 2.6, 0.3, cx1 + 0.2, yp + 2.8, 3.5, tile=2.0, faces='+x-x+z-z+y')
    # A-frame
    apex = (0.0, yp + 17.0, -1.6)
    for x in (-1.6, 1.6):
        m.line('red', (x, yp, -2.2), (apex[0] + x * 0.18, apex[1], apex[2]), 0.18, 6)
        m.line('red', (x, yp, 1.4), (apex[0] + x * 0.18, apex[1], apex[2]), 0.18, 6)
    m.box('dark', -0.7, apex[1] - 0.3, apex[2] - 0.5, 0.7, apex[1] + 0.3, apex[2] + 0.5, tile=1.0)
    # luffing jib (lattice)
    root = (0.0, yp + 2.0, 1.2)
    tip = (0.0, yp + 2.0 + 15.0, 1.2 + 27.0)
    truss(m, root, tip, 1.8, 0.7, 12)
    # pendants (apex -> tip) and back stay to counterweight
    for dx in (-0.25, 0.25):
        m.line('dark', (apex[0] + dx, apex[1] + 0.2, apex[2]), (tip[0] + dx, tip[1] + 0.3, tip[2]), 0.05, 4)
        m.line('dark', (apex[0] + dx, apex[1] + 0.2, apex[2]), (dx * 2, yp + 2.2, -8.5), 0.07, 4)
    # sheave at the tip + hook
    m.cyl('dark', (tip[0] - 0.3, tip[1] + 0.2, tip[2]), (tip[0] + 0.3, tip[1] + 0.2, tip[2]), 0.4, 0.4, seg=10)
    m.line('dark', (tip[0], tip[1] - 0.2, tip[2]), (tip[0], yp - 7.0, tip[2] - 0.5), 0.04, 4)
    m.box('yellow', tip[0] - 0.35, yp - 8.0, tip[2] - 0.85, tip[0] + 0.35, yp - 7.0, tip[2] - 0.15, tile=1.0)
    m.cyl('dark', (tip[0], yp - 8.0, tip[2] - 0.5), (tip[0], yp - 8.7, tip[2] - 0.5), 0.09, 0.05, seg=6)
    # ladder + handrails on the portal
    for i in range(14):
        y = 1.2 + i * 0.46
        m.box('dark', 3.75, y, -3.2, 3.85, y + 0.05, -2.6, faces='+x+y', tile=1.0)
    for z in (-3.2, -2.6):
        m.line('dark', (3.8, 1.0, z), (3.8, Hp, z), 0.03, 3)
    return m


def build_all(outdir=MODELS):
    m = build(); p = os.path.join(outdir, 'arch_grua_portuaria.glb')
    return {p: write_glb(m, p)}


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
