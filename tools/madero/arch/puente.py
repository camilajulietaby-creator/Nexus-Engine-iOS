"""Puente de la Mujer inspired swing bridge (original geometry): inclined white mast with cable stays + swinging deck.
Both models share the pivot at the origin (x = 0, z = 0). Deck walking surface is y = 0; the mast stands on the pivot and
leans towards -X; the long arm of the deck runs towards +X (x = -30 .. +70). Rotate mast+deck together about Y to 'swing' the bridge."""
import math, os
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS

H_MAST = 40.0
LEAN = -17.0                 # x of the mast top
CABLE_X = [7 + 5.2 * i for i in range(12)]          # deck anchor stations (m along +X)
DECK_W = 10.0


def mats(m):
    std_materials(m, [('white', 'white', dict(color=tint((240, 240, 238)), rough=0.4)),
                      ('steel', 'cable', dict(color=tint((218, 220, 224)), metal=0.7, rough=0.35)),
                      ('steel', 'steel', dict(color=tint((150, 156, 162)), metal=0.8, rough=0.45)),
                      ('white', 'concrete', dict(color=tint((176, 174, 168)), rough=0.9)),
                      'wood'])


def mast_centre(t):
    return np.array([LEAN * (t ** 1.7), H_MAST * t, 0.0])


def mast_frame(t):
    e = 1e-3
    T = mast_centre(min(t + e, 1.0)) - mast_centre(max(t - e, 0.0)); T /= np.linalg.norm(T)
    Z = np.array([0, 0, 1.0]); N = np.cross(Z, T)      # N points towards +X (front, where cables are)
    return T, N, Z


def mast_section(t):
    w = 3.4 * (1 - t) ** 0.9 + 0.7 * t       # extent along N (in the lean plane)
    d = 2.6 * (1 - t) ** 0.8 + 0.55           # extent along Z
    return w, d


def build_mast():
    m = Mesh('arch_puente_mujer_mastil'); mats(m)
    ts = np.linspace(0, 1, 21); K = 10
    ang = np.linspace(0, 2 * np.pi, K + 1)
    P = np.zeros((len(ts), K + 1, 3)); UV = np.zeros((len(ts), K + 1, 2))
    # leaf-like section: pointed towards +N (cable side), rounded towards -N
    run = 0.0; prev = None
    for i, t in enumerate(ts):
        c = mast_centre(t); T, N, Z = mast_frame(t); w, d = mast_section(t)
        for k, a in enumerate(ang):
            cn, sn = math.cos(a), math.sin(a)
            nn = cn * (w / 2) * (1.0 if cn > 0 else 0.8)
            zz = sn * (d / 2) * (1 - 0.35 * max(cn, 0))
            P[i, k] = c + N * nn + Z * zz
        if prev is not None: run += np.linalg.norm(c - prev)
        prev = c
        UV[i, :, 0] = ang / (2 * np.pi) * 2.0 + 0.0; UV[i, :, 1] = -run / 2.0
    m.grid('white', P, UV)
    # top cap
    ring = P[-1][:-1]
    m.fan('white', [tuple(q) for q in ring[::-1]], [(q[0] / 2, q[2] / 2) for q in ring[::-1]]) if False else None
    c = mast_centre(1.0); T, N, Z = mast_frame(1.0)
    top = c + T * 0.5
    for k in range(K):
        m.tri('white', [P[-1][k + 1], P[-1][k], top], [(0, 0), (1, 0), (.5, 1)])
    # base: plinth on the deck + collar
    m.box('white', -2.2, 0.0, -2.0, 2.2, 0.9, 2.0, tile=2.0)
    m.box('white', -1.8, 0.9, -1.6, 1.8, 1.2, 1.6, tile=2.0)
    # cables: two V-shaped planes from the mast front towards the deck edges
    n = len(CABLE_X)
    for i, x in enumerate(CABLE_X):
        t = 0.50 + 0.46 * (1 - i / (n - 1))      # farthest anchor <-> highest attachment
        c = mast_centre(t); T, N, Z = mast_frame(t); w, d = mast_section(t)
        a = c + N * (w / 2 * 0.85)
        for s in (-1, 1):
            m.line('cable', a + Z * (s * 0.15), (x, 0.5, s * (DECK_W / 2 - 0.1)), 0.07, 4)
    # back stays to ground anchors
    top = mast_centre(0.97); T, N, Z = mast_frame(0.97)
    for s in (-1, 1):
        for j, (ax, t) in enumerate(((-44.0, 0.97), (-38.0, 0.9))):
            c = mast_centre(t); T, N, Z = mast_frame(t); w, d = mast_section(t)
            m.line('cable', c - N * (w / 2 * 0.7) + Z * (s * 0.15), (ax, 0.6, s * 2.5), 0.12, 6)
    for s in (-1, 1):
        m.box('concrete', -48.0, -1.5, s * 2.5 - 1.8, -36.0, 0.6, s * 2.5 + 1.8, tile=3.0)
    return m


def build_tablero():
    m = Mesh('arch_puente_mujer_tablero'); mats(m)
    x0, x1 = -30.0, 70.0
    xs = np.linspace(x0, x1, 21)
    depth = lambda x: 0.9 + 1.5 * math.exp(-((x - 0.0) / 22.0) ** 2) + 0.3 * math.exp(-((x - 70.0) / 8.0) ** 2)
    prof = lambda d: [(5.0, 0.0), (5.0, -0.4), (2.4, -d), (-2.4, -d), (-5.0, -0.4), (-5.0, 0.0)]
    P = np.zeros((len(xs), 6, 3)); UV = np.zeros((len(xs), 6, 2))
    for i, x in enumerate(xs):
        for k, (z, y) in enumerate(prof(depth(x))):
            P[i, k] = (x, y, z); UV[i, k] = (x / 3.0, (z - y) / 3.0)
    m.grid('white', P, UV)
    # end caps
    for x, flip in ((x0, True), (x1, False)):
        pts = [(x, y, z) for (z, y) in prof(depth(x))]
        if flip: pts = pts[::-1]
        m.fan('white', pts[::-1] if not flip else pts, [(p[2] / 3, -p[1] / 3) for p in (pts[::-1] if not flip else pts)])
    # walking surface (wood)
    m.quad('wood', [(x0, 0.0, 5.0), (x1, 0.0, 5.0), (x1, 0.0, -5.0), (x0, 0.0, -5.0)], [(x0 / 2, 2.5), (x1 / 2, 2.5), (x1 / 2, -2.5), (x0 / 2, -2.5)])
    # pivot pier + turntable
    m.cyl('concrete', (0, -0.4, 0), (0, -7.0, 0), 2.6, 2.9, seg=16, caps=(False, True), tile=3.0)
    m.cyl('concrete', (0, -2.2, 0), (0, -1.9, 0), 3.4, 3.4, seg=16, caps=(True, True), tile=3.0)
    # railings: posts every 2.6 m, top rail + mid rail
    for s in (-1, 1):
        z = s * 4.8
        n = int((x1 - x0) / 2.5)
        for i in range(n + 1):
            x = x0 + 0.1 + i * (x1 - x0 - 0.2) / n
            m.box('steel', x - 0.04, 0.0, z - 0.04, x + 0.04, 1.1, z + 0.04, faces='+x-x+z-z+y', tile=1.0)
        m.box('white', x0, 1.05, z - 0.05, x1, 1.15, z + 0.05, tile=2.0)
        m.box('steel', x0, 0.55, z - 0.025, x1, 0.6, z + 0.025, tile=2.0)
        m.box('steel', x0, 0.0, z - 0.06, x1, 0.12, z + 0.06, faces='+x-x+z-z+y', tile=2.0)
        for x in CABLE_X:
            m.box('white', x - 0.3, 0.0, z - 0.3, x + 0.3, 0.9, z + 0.3, faces='+x-x+z-z+y', tile=1.0)
    # end buffers / drive ring marks (colour contrast)
    for x in (x0, x1):
        m.box('steel', x - 0.2, 0.0, -5.0, x + 0.2, 0.15, 5.0, faces='+x-x+z-z+y', tile=2.0)
    return m


def build_all(outdir=MODELS):
    out = {}
    for name, fn in (('arch_puente_mujer_mastil', build_mast), ('arch_puente_mujer_tablero', build_tablero)):
        m = fn(); p = os.path.join(outdir, name + '.glb'); out[p] = write_glb(m, p)
    return out


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
