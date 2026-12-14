"""Steel bow-string footbridge, 30 m span (original design). Origin: centre of the span at deck level (y = 0 is the walking surface).
Spans along X (-15..15), 3.4 m wide. Abutment blocks hang below the deck at both ends."""
import math, os
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS

SPAN = 30.0; WID = 3.4; RISE = 5.6


def mats(m):
    std_materials(m, ['wood',
                      ('steel', 'steel', dict(color=tint((44, 112, 120)), metal=0.7, rough=0.5)),
                      ('steel', 'rail', dict(color=tint((210, 212, 214)), metal=0.8, rough=0.4)),
                      ('white', 'concrete', dict(color=tint((168, 166, 160)), rough=0.9))])


def arch_y(x): return RISE * (1 - (x / (SPAN / 2)) ** 2)


def build():
    m = Mesh('arch_pasarela'); mats(m)
    hx = SPAN / 2; hz = WID / 2
    m.box('wood', -hx, -0.12, -hz + 0.2, hx, 0.0, hz - 0.2, faces='+y', tile=2.0)
    m.box('steel', -hx, -0.62, -hz + 0.2, hx, -0.12, hz - 0.2, faces='-y+x-x', tile=2.0)
    for s in (-1, 1):
        z = s * hz
        m.box('steel', -hx, -0.65, z - 0.14, hx, 0.14, z + 0.14, tile=2.0)           # edge girder
        # arch rib: sequence of box-ish segments through a sweep grid (4-sided)
        xs = np.linspace(-hx, hx, 17)
        ring = [(-0.15, -0.15), (0.15, -0.15), (0.15, 0.15), (-0.15, 0.15), (-0.15, -0.15)]
        P = np.zeros((len(xs), 5, 3)); UV = np.zeros((len(xs), 5, 2))
        for i, x in enumerate(xs):
            dy = -2 * RISE * x / (hx ** 2); T = np.array([1.0, dy, 0]); T /= np.linalg.norm(T)
            Nn = np.array([-T[1], T[0], 0.0])
            for k, (a, b) in enumerate(ring):
                P[i, k] = np.array([x, arch_y(x) + 0.14, z]) + Nn * a + np.array([0, 0, 1.0]) * b
                UV[i, k] = (x / 2, k / 4)
        m.grid('steel', P, UV)
        # hangers
        for x in np.arange(-hx + 2.5, hx - 2.0, 2.5):
            m.line('rail', (x, 0.14, z), (x, arch_y(x), z), 0.03, 4)
        # handrail + posts (low)
        zr = s * (hz - 0.12)
        m.box('rail', -hx, 1.05, zr - 0.04, hx, 1.12, zr + 0.04, tile=2.0)
        for x in np.arange(-hx + 0.5, hx, 1.5):
            m.box('rail', x - 0.025, 0.0, zr - 0.025, x + 0.025, 1.05, zr + 0.025, faces='+x-x+z-z', tile=1.0)
    # top bracing between the ribs
    for x in (-8.0, -3.0, 3.0, 8.0):
        y = arch_y(x)
        m.line('steel', (x, y + 0.14, -hz), (x, y + 0.14, hz), 0.08, 4)
    # abutments
    for sx in (-1, 1):
        m.box('concrete', sx * hx - 0.9 if sx < 0 else hx - 0.9, -2.6, -hz - 0.3, (sx * hx + 0.9) if sx > 0 else -hx + 0.9, -0.62, hz + 0.3, tile=2.0) if False else None
    m.box('concrete', -hx - 1.0, -2.6, -hz - 0.4, -hx + 0.8, 0.0, hz + 0.4, tile=2.0, faces='+x-x+z-z+y-y')
    m.box('concrete', hx - 0.8, -2.6, -hz - 0.4, hx + 1.0, 0.0, hz + 0.4, tile=2.0, faces='+x-x+z-z+y-y')
    return m


def build_all(outdir=MODELS):
    m = build(); p = os.path.join(outdir, 'arch_pasarela.glb')
    return {p: write_glb(m, p)}


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
