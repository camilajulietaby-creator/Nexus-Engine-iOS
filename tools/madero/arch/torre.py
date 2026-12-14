"""Glass residential / office towers (3 variants, 25 x 25 m footprint) and the slim twisting icon tower (~200 m).
Curtain-wall strips come from the shared atlas arch_glass_*.{jpg,png} (24 strip variants: 4 cols x 6 rows, 4 bays each; lit windows in the emissive map)."""
import math, os
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS

FH = 3.5          # typical floor height
BAY = 6.25        # width of one atlas strip in metres


def mats(m):
    std_materials(m, ['glass',
                      ('white', 'white', dict(color=tint((236, 236, 232)))),
                      ('steel', 'roof', dict(color=tint((70, 74, 80)), metal=0.4, rough=0.7)),
                      ('steel', 'steel', dict(color=tint((176, 182, 190)), metal=0.8, rough=0.4)),
                      ('glass', 'rail', dict(emissive_tex=None, mr=None, metal=0.0, rough=0.1, color=tint((150, 190, 205))))])
    # glass railing uses the plain albedo only
    m.mats['rail'].update(emissive_tex=None)


def poly_rect(hx, hz, cx=0.0, cz=0.0):
    return np.array([[cx - hx, cz - hz], [cx + hx, cz - hz], [cx + hx, cz + hz], [cx - hx, cz + hz]], float)


def poly_chamfer(hx, hz, c):
    return np.array([[-hx + c, -hz], [hx - c, -hz], [hx, -hz + c], [hx, hz - c], [hx - c, hz], [-hx + c, hz], [-hx, hz - c], [-hx, -hz + c]], float)


def orient_cw(poly):
    """we want clockwise when seen from above with (x,z): signed area negative"""
    a = sum(poly[i, 0] * poly[(i + 1) % len(poly), 1] - poly[(i + 1) % len(poly), 0] * poly[i, 1] for i in range(len(poly)))
    return poly[::-1].copy() if a > 0 else poly


def cell_uv(c, r, f0, f1):
    """u range fraction [f0,f1] of strip column c; row r"""
    u0 = c / 4.0 + 0.003 + (0.25 - 0.006) * f0; u1 = c / 4.0 + 0.003 + (0.25 - 0.006) * f1
    return u0, u1, r / 8.0 + 0.003, (r + 1) / 8.0 - 0.003


def curtain_floor(m, ring0, ring1, y0, y1, rng, lobby=False, rowset=range(6)):
    """one storey of curtain wall between two rings (arrays of (x,z), same count)."""
    n = len(ring0)
    for i in range(n):
        a0, a1 = ring0[i], ring0[(i + 1) % n]; b0, b1 = ring1[i], ring1[(i + 1) % n]
        L = (np.linalg.norm(a1 - a0) + np.linalg.norm(b1 - b0)) / 2
        k = max(1, int(round(L / BAY)))
        for q in range(k):
            t0, t1 = q / k, (q + 1) / k
            span = min(1.0, (L / k) / BAY)
            c = int(rng.integers(0, 4)); r = int(rng.choice(list(rowset)))
            u0, u1, v0, v1 = cell_uv(c, r, 0.0, span)
            P = lambda a, b, t, y: (a[0] + (b[0] - a[0]) * t, y, a[1] + (b[1] - a[1]) * t)
            m.quad('glass', [P(a0, a1, t0, y0), P(a0, a1, t1, y0), P(b0, b1, t1, y1), P(b0, b1, t0, y1)], [(u0, v1), (u1, v1), (u1, v0), (u0, v0)])


def cap(m, ring, y, mat='roof', tile=4.0):
    pts = [(p[0], y, p[1]) for p in ring[::-1]]
    m.fan(mat, pts, [(p[0] / tile, p[2] / tile) for p in pts])


def slab_ring(m, ring, y, out, thick=0.4, rail=True, rail_h=1.1, mat='white'):
    """balcony band: ring grown by `out` metres, slab + fascia + railing"""
    n = len(ring)
    cen = ring.mean(0)
    # per-edge outward offset (works for convex polygons)
    def off(p, q):
        e = q - p; nrm = np.array([e[1], -e[0]]); nrm /= np.linalg.norm(nrm)
        # ring is clockwise (x,z): outward is (e.z, -e.x) ?  verify against centroid
        if np.dot(nrm, (p + q) / 2 - cen) < 0: nrm = -nrm
        return nrm
    outer = []
    for i in range(n):
        p0, p1, p2 = ring[i - 1], ring[i], ring[(i + 1) % n]
        n1 = off(p0, p1); n2 = off(p1, p2); bis = n1 + n2; bis /= np.dot(bis, n1) if np.dot(bis, n1) > 1e-6 else 1
        outer.append(ring[i] + bis * out)
    outer = np.array(outer)
    for i in range(n):
        j = (i + 1) % n
        a0, a1, b0, b1 = ring[i], ring[j], outer[i], outer[j]
        V = lambda p, yy: (p[0], yy, p[1])
        # top (faces up): order so that normal is +y
        m.quad(mat, [V(a0, y), V(b0, y), V(b1, y), V(a1, y)], [(0, 0), (1, 0), (1, 1), (0, 1)])
        top = [V(a0, y), V(b0, y), V(b1, y), V(a1, y)]
        nrm = np.cross(np.subtract(top[2], top[0]), np.subtract(top[3], top[1]))
        if nrm[1] < 0:
            m.chunks[mat].pop()
            m.quad(mat, [V(a0, y), V(a1, y), V(b1, y), V(b0, y)], [(0, 0), (0, 1), (1, 1), (1, 0)])
        # fascia (faces outward)
        f = [V(b0, y - thick), V(b1, y - thick), V(b1, y), V(b0, y)]
        e = np.cross(np.subtract(f[1], f[0]), np.subtract(f[2], f[0]))
        outv = np.array([ (b0[0] + b1[0]) / 2 - cen[0], 0, (b0[1] + b1[1]) / 2 - cen[1]])
        if np.dot(e, outv) < 0: f = [f[1], f[0], f[3], f[2]]
        m.quad(mat, f, [(0, 1), (1, 1), (1, 0), (0, 0)])
        # underside
        u = [V(a0, y - thick), V(b0, y - thick), V(b1, y - thick), V(a1, y - thick)]
        e = np.cross(np.subtract(u[2], u[0]), np.subtract(u[3], u[1]))
        if e[1] > 0: u = [u[0], u[3], u[2], u[1]]
        m.quad(mat, u, [(0, 0), (1, 0), (1, 1), (0, 1)])
        if rail:
            r = [V(b0, y), V(b1, y), V(b1, y + rail_h), V(b0, y + rail_h)]
            e = np.cross(np.subtract(r[1], r[0]), np.subtract(r[2], r[0]))
            if np.dot(e, outv) < 0: r = [r[1], r[0], r[3], r[2]]
            m.quad('rail', r, [(0.01, 0.1), (0.2, 0.1), (0.2, 0.0), (0.01, 0.0)] if False else [(0.01, 0.1), (0.24, 0.1), (0.24, 0.0), (0.01, 0.0)])


def shaft(m, poly, y0, y1, rng, fh=FH, band_every=0, band_out=1.2, lobby_h=0.0, cap_mat='roof', do_cap=True, taper=None):
    """prism of curtain wall from y0 to y1; floors of height fh. returns the polygon of the top ring"""
    poly = orient_cw(poly)
    nf = max(1, int(round((y1 - y0) / fh))); h = (y1 - y0) / nf
    def ring_at(y):
        if taper is None: return poly
        cen = poly.mean(0)
        return cen + (poly - cen) * taper((y - y0) / (y1 - y0))
    for f in range(nf):
        ya, yb = y0 + f * h, y0 + (f + 1) * h
        curtain_floor(m, ring_at(ya), ring_at(yb), ya, yb, rng)
    if band_every:
        for f in range(band_every, nf, band_every):
            slab_ring(m, ring_at(y0 + f * h), y0 + f * h, band_out)
    if do_cap: cap(m, ring_at(y1), y1, cap_mat)
    return ring_at(y1)


def crown(m, cx, cz, y, w, h, antenna=0.0, rng=None):
    m.box('steel', cx - w / 2, y, cz - w / 2, cx + w / 2, y + h, cz + w / 2, tile=3.0)
    m.box('roof', cx - w / 2 - 0.2, y + h, cz - w / 2 - 0.2, cx + w / 2 + 0.2, y + h + 0.3, cz + w / 2 + 0.2, faces='+x-x+z-z+y')
    if antenna > 0:
        m.cyl('steel', (cx, y + h + 0.3, cz), (cx, y + h + 0.3 + antenna * 0.6, cz), 0.35, 0.2, seg=8)
        m.cyl('steel', (cx, y + h + 0.3 + antenna * 0.6, cz), (cx, y + h + 0.3 + antenna, cz), 0.2, 0.05, seg=6, caps=(False, False))


def podium(m, hx, hz, h, rng):
    """double-height lobby with white columns"""
    poly = poly_rect(hx, hz)
    shaft(m, poly, 0, h, rng, fh=h / 1.0, do_cap=True)
    for sx in (-1, 1):
        for sz in (-1, 1):
            pass


def build_a():
    rng = np.random.default_rng(1001)
    m = Mesh('arch_torre_vidrio_a'); mats(m)
    shaft(m, poly_rect(12.5, 12.5), 0, 5.0, rng, fh=5.0)
    # lobby canopy
    m.box('white', -9, 4.9, 12.5, 9, 5.25, 15.5, faces='+x-x+z-z+y-y')
    for sx in (-1, 1): m.cyl('white', (sx * 8.5, 0, 15.0), (sx * 8.5, 4.9, 15.0), 0.25, 0.25, seg=8)
    shaft(m, poly_rect(12.5, 12.5), 5.0, 68.0, rng, band_every=4)
    shaft(m, poly_rect(10.5, 10.5), 68.0, 82.0, rng, band_every=4, band_out=1.0)
    shaft(m, poly_rect(8.0, 8.0), 82.0, 89.0, rng)
    crown(m, 0, 0, 89.0, 8.0, 3.0, 8.0)
    return m


def build_b():
    rng = np.random.default_rng(1002)
    m = Mesh('arch_torre_vidrio_b'); mats(m)
    shaft(m, poly_rect(12.5, 12.5), 0, 5.0, rng, fh=5.0)
    shaft(m, poly_rect(12.5, 12.5), 5.0, 38.5, rng, band_every=3, band_out=1.3)
    # main slab narrower in x, with a stepped terrace
    shaft(m, poly_rect(10.0, 12.5, cx=-2.5), 38.5, 94.5, rng, band_every=5, band_out=1.0)
    shaft(m, poly_rect(6.0, 9.0, cx=-4.0), 94.5, 115.5, rng)
    # white vertical fins on the south corners of the slab
    for sx in (-12.5, 7.4):
        m.box('white', sx, 38.5, 12.5, sx + 0.6, 94.5, 13.2, tile=3.0)
    crown(m, -4.0, 0, 115.5, 5.0, 3.5, 12.0)
    # podium terrace greenery strip (flat roof detail)
    return m


def build_c():
    rng = np.random.default_rng(1003)
    m = Mesh('arch_torre_vidrio_c'); mats(m)
    shaft(m, poly_chamfer(12.5, 12.5, 4.0), 0, 5.0, rng, fh=5.0)
    shaft(m, poly_chamfer(12.5, 12.5, 4.0), 5.0, 100.0, rng, band_every=6, band_out=1.1)
    shaft(m, poly_chamfer(11.0, 11.0, 4.5), 100.0, 128.0, rng, band_every=6, band_out=0.9)
    shaft(m, poly_chamfer(9.0, 9.0, 4.0), 128.0, 142.0, rng, taper=lambda t: 1.0 - 0.18 * t)
    # crown fins
    for sx in (-1, 1):
        m.box('white', sx * 6.0 - 0.3, 142.0, -3.0, sx * 6.0 + 0.3, 146.0, 3.0, tile=3.0)
    crown(m, 0, 0, 142.0, 6.0, 2.0, 4.0)
    return m


def build_icon():
    rng = np.random.default_rng(1004)
    m = Mesh('arch_torre_icono'); mats(m)
    base_h = 8.0
    # plinth: two-storey lobby
    shaft(m, poly_rect(11.0, 11.0), 0, base_h, rng, fh=4.0)
    y_top = 196.0
    n = int(round((y_top - base_h) / 3.6)); h = (y_top - base_h) / n
    def ring(y):
        t = (y - base_h) / (y_top - base_h)
        s = 9.0 * (1.0 - 0.42 * t ** 1.3) * (1.0 + 0.06 * math.sin(math.pi * t))
        th = math.radians(95.0 * t)
        c, sn = math.cos(th), math.sin(th)
        pts = np.array([[-s, -s], [s, -s], [s, s], [-s, s]])
        return orient_cw(np.array([[p[0] * c - p[1] * sn, p[0] * sn + p[1] * c] for p in pts]))
    for f in range(n):
        ya, yb = base_h + f * h, base_h + (f + 1) * h
        curtain_floor(m, ring(ya), ring(yb), ya, yb, rng)
        if f % 4 == 3:      # thin white floor-plate band
            slab_ring(m, ring(yb), yb, 0.55, thick=0.3, rail=False)
    cap(m, ring(y_top), y_top)
    # crown: spire
    t = ring(y_top).mean(0)
    m.cyl('steel', (t[0], y_top, t[1]), (t[0], y_top + 10.0, t[1]), 0.9, 0.35, seg=8)
    m.cyl('steel', (t[0], y_top + 10.0, t[1]), (t[0], y_top + 22.0, t[1]), 0.35, 0.06, seg=6, caps=(False, False))
    # plinth roof
    return m


BUILDERS = {'arch_torre_vidrio_a': build_a, 'arch_torre_vidrio_b': build_b, 'arch_torre_vidrio_c': build_c, 'arch_torre_icono': build_icon}


def build_all(outdir=MODELS):
    out = {}
    for name, fn in BUILDERS.items():
        m = fn(); p = os.path.join(outdir, name + '.glb'); out[p] = write_glb(m, p)
    return out


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
