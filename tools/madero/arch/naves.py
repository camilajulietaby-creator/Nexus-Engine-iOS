"""Moored museum ships: three-masted frigate (~80 m with bowsprit) and a steel corvette (~60 m).
Origin: centre of the hull at the waterline (y = 0 is the water surface, hull goes down to the keel). Bow = +X, port/starboard = -Z/+Z."""
import math, os
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS


class Hull:
    def __init__(self, L, B, draft, free, bulwark, bow_pow, stern_tuck, rake, sheer, tex_wl, name):
        self.L, self.B, self.draft, self.free, self.bw, self.bp, self.st, self.rake, self.sheer, self.wl = L, B, draft, free, bulwark, bow_pow, stern_tuck, rake, sheer, tex_wl

    def beam(self, s):
        f = 1.0
        if s > 0.45: f = max(1 - ((s - 0.45) / 0.55) ** self.bp, 0.0) ** 0.62
        if s < 0.2: f = f * math.sqrt(max(1 - self.st * ((0.2 - s) / 0.2) ** 2, 0.05))
        return self.B / 2 * f

    def keel(self, s):
        return self.draft * (0.28 + 0.72 * math.sin(math.pi * min(max(0.04 + 0.92 * s, 0), 1)) ** 0.6) if s < 0.97 else self.draft * 0.25

    def ytop(self, s):
        return self.free + self.sheer * ((s - 0.5) * 2) ** 2

    def xs(self, s): return -self.L / 2 + s * self.L

    def s_of(self, x): return (x + self.L / 2) / self.L

    def section(self, s, K=8):
        """list of (z, y, v) from keel (z=0) to the top of the bulwark, starboard side (z>=0)"""
        b = self.beam(s); d = self.keel(s); yt = self.ytop(s); ytb = yt + self.bw
        pts = []
        for k in range(K + 1):
            a = k / K * math.pi / 2
            z = b * math.sin(a) ** 0.85 * (1 - 0.07 * (k / K) ** 4)
            y = -d + (yt + d) * (1 - math.cos(a)) ** 1.0
            pts.append((z, y))
        if self.bw > 0: pts.append((pts[-1][0] * 0.985, ytb))
        out = []
        for z, y in pts:
            out.append((z, y, self.v_of(y, d, ytb)))
        return out

    def v_of(self, y, d, ytb):
        if y >= 0: return self.wl * (ytb - y) / ytb
        return self.wl + (1 - self.wl) * (-y) / d

    def hull_xz(self, s, hn):
        """bow rake: pushes upper points forward near the bow"""
        return self.rake * (s ** 7) * hn ** 1.5

    def surface(self, x, v):
        """(z, y) on the starboard hull skin at hull texture row v"""
        s = self.s_of(x); sec = self.section(s, 16)
        for i in range(len(sec) - 1):
            if sec[i][2] >= v >= sec[i + 1][2]:
                t = (sec[i][2] - v) / max(sec[i][2] - sec[i + 1][2], 1e-9)
                return sec[i][0] + (sec[i + 1][0] - sec[i][0]) * t, sec[i][1] + (sec[i + 1][1] - sec[i][1]) * t
        return sec[-1][0], sec[-1][1]


def loft_hull(m, h, hull_mat, deck_mat, inner_mat, N=30, K=8):
    ss = np.linspace(0, 1, N)
    secs = [h.section(s, K) for s in ss]
    C = len(secs[0])
    for side in (1, -1):
        P = np.zeros((N, C, 3)); UV = np.zeros((N, C, 2))
        for i, s in enumerate(ss):
            ymin, ymax = secs[i][0][1], secs[i][-1][1]
            for k, (z, y, v) in enumerate(secs[i]):
                hn = (y - ymin) / max(ymax - ymin, 1e-6)
                x = h.xs(s) + h.hull_xz(s, hn)
                P[i, k] = (x, y, side * z); UV[i, k] = (s, v)
        m.grid(hull_mat, P, UV, flip=(side > 0))
    # transom (stern closure)
    sec = secs[0]
    pts = [(h.xs(0), y, z) for (z, y, v) in sec] + [(h.xs(0), y, -z) for (z, y, v) in sec[::-1]]
    pts = pts[::-1]
    m.fan(hull_mat, pts, [(0.01 + 0.0 * i, 0.5) for i in range(len(pts))]) if False else None
    # the transom faces -X: wind CCW seen from -X
    ordered = [(h.xs(0), y, side * z) for side in (-1,) for (z, y, v) in sec] + [(h.xs(0), y, z) for (z, y, v) in sec[::-1]]
    # points: port side keel->top, then starboard top->keel (z increasing) ; check orientation below
    nrm = np.zeros(3)
    for i in range(1, len(ordered) - 1): nrm += np.cross(np.subtract(ordered[i], ordered[0]), np.subtract(ordered[i + 1], ordered[0]))
    if nrm[0] > 0: ordered = ordered[::-1]
    uv = [(0.015 + 0.01 * (p[2] / max(h.B, 1)), 0.0 + (1 - (p[1] + h.draft) / (h.draft + h.free + h.bw)) * 0.9) for p in ordered]
    m.fan(hull_mat, ordered, uv)
    # deck + inner bulwark
    P = np.zeros((N, 2, 3)); UV = np.zeros((N, 2, 2))
    for i, s in enumerate(ss):
        z = secs[i][K][0] * 0.985 if h.bw else secs[i][K][0]; y = secs[i][K][1]
        x = h.xs(s) + h.hull_xz(s, 1.0)
        P[i, 0] = (x, y, -z); P[i, 1] = (x, y, z); UV[i, 0] = (x / 2, -z / 2); UV[i, 1] = (x / 2, z / 2)
    m.grid(deck_mat, P, UV)
    if h.bw:
        for side in (1, -1):
            P = np.zeros((N, 2, 3)); UV = np.zeros((N, 2, 2))
            Pc = np.zeros((N, 2, 3)); UVc = np.zeros((N, 2, 2))
            for i, s in enumerate(ss):
                z = secs[i][K][0] * 0.985; y = secs[i][K][1]; yb = y + h.bw
                x = h.xs(s) + h.hull_xz(s, 1.0)
                zi = z - 0.18
                P[i, 0] = (x, y, side * zi); P[i, 1] = (x, yb, side * zi); UV[i, 0] = (s, 0.08); UV[i, 1] = (s, 0.02)
                Pc[i, 0] = (x, yb, side * zi); Pc[i, 1] = (x, yb, side * z); UVc[i, 0] = (s, 0.02); UVc[i, 1] = (s, 0.02)
            m.grid(inner_mat, P, UV, flip=(side < 0))
            m.grid(inner_mat, Pc, UVc, flip=(side > 0) ^ True)
    return ss, secs


def mats(m):
    std_materials(m, ['hull_frigate', 'hull_corvette', 'glass',
                      ('wood', 'deck_wood', dict(color=tint((200, 190, 180)))),
                      ('wood', 'wood', {}),
                      ('white', 'sail', dict(color=tint((218, 202, 166)), rough=0.95)),
                      ('steel', 'iron', dict(color=tint((38, 40, 42)), metal=0.6, rough=0.5)),
                      ('steel', 'rope', dict(color=tint((92, 76, 56)), metal=0.0, rough=0.9)),
                      ('steel', 'deck_steel', dict(color=tint((124, 130, 134)), metal=0.6, rough=0.65)),
                      ('white', 'grey', dict(color=tint((178, 184, 188)), rough=0.55)),
                      ('white', 'white', dict(color=tint((236, 236, 232)), rough=0.5)),
                      ('steel', 'funnel', dict(color=tint((60, 62, 66)), metal=0.6, rough=0.55))])


def cell_uv(c):
    u0 = c / 8.0 + 0.003; u1 = (c + 1) / 8.0 - 0.003
    return [(u0, 0.997), (u1, 0.997), (u1, 0.753), (u0, 0.753)]


# ------------------------------------------------------------------------------------------------ frigate
def build_fragata():
    m = Mesh('arch_nave_fragata'); mats(m)
    h = Hull(L=66.0, B=13.0, draft=4.2, free=4.2, bulwark=1.1, bow_pow=2.3, stern_tuck=0.35, rake=3.5, sheer=1.1, tex_wl=0.558, name='frigate')
    loft_hull(m, h, 'hull_frigate', 'deck_wood', 'hull_frigate')
    yd = lambda x: h.ytop(h.s_of(x))
    # quarterdeck + stern cabin, forecastle
    xq0, xq1 = -33.0, -15.0; hq = 2.3
    bq = lambda x: h.beam(h.s_of(x)) * 0.93 - 0.3
    m.box('wood', xq0 + 0.3, yd(xq0) , -bq(xq0), xq1, yd(xq0) + hq, bq(xq0), tile=2.0, faces='+x-x+z-z+y' if False else '+x+z-z+y')
    m.box('deck_wood', xq0 + 0.3, yd(xq0) + hq, -bq(xq0) - 0.1, xq1, yd(xq0) + hq + 0.12, bq(xq0) + 0.1, tile=2.0, faces='+y+x+z-z')
    # stern windows (aft face of the quarterdeck, facing -X)
    for i in range(4):
        zc = -4.5 + i * 3.0
        y0 = yd(xq0) + 0.4
        m.quad('glass', [(xq0 + 0.28, y0, zc + 0.6), (xq0 + 0.28, y0, zc - 0.6), (xq0 + 0.28, y0 + 1.6, zc - 0.6), (xq0 + 0.28, y0 + 1.6, zc + 0.6)], cell_uv(4 + i % 4))
    # forecastle
    m.box('wood', 18.0, yd(18) , -bq(18), 28.0, yd(18) + 1.4, bq(18), tile=2.0, faces='+x-x+z-z+y')
    # hatches, capstan, wheel, binnacle
    for x in (-8.0, 2.0, 12.0):
        m.box('wood', x - 1.2, yd(x), -1.2, x + 1.2, yd(x) + 0.5, 1.2, tile=1.0, faces='+x-x+z-z+y')
        m.box('iron', x - 1.0, yd(x) + 0.5, -1.0, x + 1.0, yd(x) + 0.55, 1.0, tile=1.0, faces='+y')
    m.cyl('iron', (-11.0, yd(-11), 0), (-11.0, yd(-11) + 1.1, 0), 0.5, 0.4, seg=10)
    m.cyl('wood', (-19.0, yd(-19) + hq - 2.2 + 2.2 - 2.2 + 2.2, 0), (-19.0, yd(-19) + hq + 1.0, 0), 0.08, 0.08, seg=6) if False else None
    m.cyl('iron', (-17.0, yd(-17) + hq, 0.0), (-17.0, yd(-17) + hq + 1.2, 0.0), 0.2, 0.2, seg=8)
    # cannons poking out of the gun ports (hull texture: ports every 38 px of 1024 starting at 24 px, rows v 0.14..0.31)
    for side in (1, -1):
        for gx in range(24, 1024 - 24, 38):
            s = (gx + 9) / 1024.0
            if s < 0.08 or s > 0.9: continue
            x = h.xs(s)
            z, y = h.surface(x, 0.225)
            m.cyl('iron', (x, y, side * (z - 0.6)), (x, y, side * (z + 0.55)), 0.22, 0.28, seg=6, caps=(False, True)) if False else \
                m.cyl('iron', (x, y, side * (z - 0.2)), (x, y, side * (z + 0.5)), 0.24, 0.2, seg=6, caps=(False, True))
    # masts: (x, height above deck)
    masts = [(18.5, 36.0, 5), (2.5, 41.0, 5), (-16.0, 30.0, 3)]
    for mx, H, ny in masts:
        y0 = yd(mx) - 0.5
        rake = math.radians(3.5)
        pos = lambda t: (mx - math.sin(rake) * t * H, y0 + math.cos(rake) * t * H, 0.0)
        m.cyl('wood', pos(0), pos(0.52), 0.62, 0.42, seg=10, caps=(False, False), tile=2.0)
        m.cyl('wood', pos(0.46), pos(0.78), 0.34, 0.22, seg=8, caps=(False, False), tile=2.0)
        m.cyl('wood', pos(0.72), pos(1.0), 0.2, 0.07, seg=6, caps=(False, True), tile=2.0)
        tx, ty, _ = pos(0.5)
        m.box('wood', tx - 1.6, ty, -1.8, tx + 1.2, ty + 0.18, 1.8, tile=1.5)           # top platform
        yards = [(0.26, 19.0), (0.47, 16.0), (0.64, 12.5), (0.82, 8.5)] if ny == 5 else [(0.34, 15.0), (0.58, 11.0)]
        for t, w in yards:
            px, py, _ = pos(t)
            m.cyl('wood', (px, py, -w / 2), (px, py, w / 2), 0.2, 0.2, seg=6, caps=(True, True), tile=2.0)
            m.cyl('sail', (px + 0.5, py - 0.55, -w / 2 * 0.86), (px + 0.5, py - 0.55, w / 2 * 0.86), 0.5, 0.5, seg=8, caps=(True, True), tile=2.0)
            # lifts
            m.line('rope', (px, py + 0.15, -w / 2 + 0.3), pos(min(t + 0.14, 1.0)), 0.03)
            m.line('rope', (px, py + 0.15, w / 2 - 0.3), pos(min(t + 0.14, 1.0)), 0.03)
        # shrouds to the bulwark (both sides)
        for side in (1, -1):
            for j in range(6):
                dx = -2.0 + j * 0.8
                z = side * (h.beam(h.s_of(mx + dx)) * 0.98 + 0.35)
                top = pos(0.5 - 0.0)
                m.line('rope', (top[0] - 0.3 + j * 0.1, top[1] - 0.2, side * 0.6), (mx + dx, yd(mx + dx) + h.bw, z), 0.035)
    # stays: fore top - bowsprit, main top - fore top, mizzen top - main top
    def top(i):
        mx, H, _ = masts[i]; rake = math.radians(3.5)
        return (mx - math.sin(rake) * 0.78 * H, yd(mx) - 0.5 + math.cos(rake) * 0.78 * H, 0.0)
    bs0 = (24.0, yd(24.0) + 1.5, 0.0); bs1 = (46.5, yd(24.0) + 6.2, 0.0)
    m.cyl('wood', bs0, bs1, 0.55, 0.28, seg=8, caps=(False, True), tile=2.0)
    m.line('rope', top(0), bs1, 0.05); m.line('rope', top(1), top(0), 0.05); m.line('rope', top(2), top(1), 0.05)
    m.line('rope', top(0), (bs0[0] + 12.0, bs0[1] + 0.8, 0.0), 0.04)
    m.line('rope', top(0), (29.5, yd(29.5) + 1.2, 1.5), 0.035); m.line('rope', top(0), (29.5, yd(29.5) + 1.2, -1.5), 0.035)
    # back stays
    for i in range(3):
        for side in (1, -1):
            t = top(i)
            m.line('rope', t, (t[0] - 9.0, yd(t[0] - 9.0) + h.bw, side * (h.beam(h.s_of(t[0] - 9.0)) * 0.98 + 0.3)), 0.035)
    # stern lanterns
    for side in (1, -1):
        m.box('iron', xq0 - 0.2, yd(xq0) + hq + 0.1, side * 4.3 - 0.2, xq0 + 0.4, yd(xq0) + hq + 1.5, side * 4.3 + 0.2, tile=1.0)
    # rudder + anchor bits
    m.box('wood', xq0 - 0.6, -3.5, -0.2, xq0, yd(xq0) - 0.5, 0.2, tile=1.0)
    return m


# ------------------------------------------------------------------------------------------------ corvette
def build_corbeta():
    m = Mesh('arch_nave_corbeta'); mats(m)
    h = Hull(L=58.0, B=8.4, draft=2.3, free=3.4, bulwark=0.0, bow_pow=1.7, stern_tuck=0.2, rake=3.2, sheer=0.9, tex_wl=0.6, name='corvette')
    loft_hull(m, h, 'hull_corvette', 'deck_steel', 'hull_corvette')
    yd = lambda x: h.ytop(h.s_of(x))
    # deckhouse
    x0, x1 = -9.0, 8.0
    m.box('grey', x0, yd(x0), -3.1, x1, yd(x0) + 3.0, 3.1, tile=2.0, faces='+x-x+z-z+y')
    m.box('grey', x0 + 3.0, yd(x0) + 3.0, -2.6, x1 - 2.0, yd(x0) + 5.6, 2.6, tile=2.0, faces='+x-x+z-z+y')
    m.box('grey', x0 + 2.4, yd(x0) + 5.6, -2.9, x1 - 1.4, yd(x0) + 5.8, 2.9, tile=2.0, faces='+x-x+z-z+y-y')
    # bridge windows: facing +X (front) and sides, lit cells for night
    yb = yd(x0) + 3.6
    for i in range(5):
        zc = -2.0 + i
        m.quad('glass', [(x1 - 2.0 + 0.02, yb, zc + 0.42), (x1 - 2.0 + 0.02, yb, zc - 0.42), (x1 - 2.0 + 0.02, yb + 1.4, zc - 0.42), (x1 - 2.0 + 0.02, yb + 1.4, zc + 0.42)], cell_uv(4 + i % 4))
    for side in (1, -1):
        for i in range(4):
            xc = x0 + 4.0 + i * 1.6
            zz = side * 2.62
            pts = [(xc - 0.55, yb, zz), (xc + 0.55, yb, zz), (xc + 0.55, yb + 1.4, zz), (xc - 0.55, yb + 1.4, zz)]
            if side < 0: pts = pts[::-1]
            m.quad('glass', pts if side > 0 else [pts[0], pts[1], pts[2], pts[3]], cell_uv(i) if side > 0 else cell_uv(4 + i)[::-1])
        for i in range(5):                       # portholes of the lower deckhouse
            xc = x0 + 1.5 + i * 3.0; zz = side * 3.12
            pts = [(xc - 0.4, yd(x0) + 1.0, zz), (xc + 0.4, yd(x0) + 1.0, zz), (xc + 0.4, yd(x0) + 2.2, zz), (xc - 0.4, yd(x0) + 2.2, zz)]
            if side < 0: pts = [pts[1], pts[0], pts[3], pts[2]]
            m.quad('glass', pts, cell_uv(i % 4))
    # funnel
    fx = x0 + 3.5
    m.cyl('funnel', (fx, yd(x0) + 5.8, 0), (fx, yd(x0) + 9.8, 0), 1.35, 1.0, seg=14, caps=(False, True), tile=3.0)
    m.cyl('white', (fx, yd(x0) + 9.4, 0), (fx, yd(x0) + 9.8, 0), 1.05, 1.05, seg=14, caps=(False, False), tile=3.0)
    # mast + radar
    mx = x1 - 4.0
    m.cyl('grey', (mx, yd(x0) + 5.6, 0), (mx, yd(x0) + 17.5, 0), 0.3, 0.14, seg=8, caps=(False, True), tile=2.0)
    m.cyl('grey', (mx - 0.1, yd(x0) + 12.0, -3.0), (mx - 0.1, yd(x0) + 12.0, 3.0), 0.09, 0.09, seg=6, tile=2.0)
    m.cyl('grey', (mx - 0.9, yd(x0) + 15.2, -1.6), (mx - 0.9, yd(x0) + 15.2, 1.6), 0.07, 0.07, seg=6, tile=2.0)
    m.box('iron', mx - 0.9, yd(x0) + 9.0, -1.5, mx + 0.1, yd(x0) + 9.3, 1.5, tile=1.0)
    m.cyl('iron', (mx + 0.4, yd(x0) + 5.9, 0), (mx + 0.4, yd(x0) + 6.2, 0), 0.9, 0.9, seg=12, caps=(True, True))
    # forward gun
    gx = 18.0
    m.cyl('grey', (gx, yd(gx), 0), (gx, yd(gx) + 0.9, 0), 1.2, 1.1, seg=12, caps=(False, True), tile=2.0)
    m.box('grey', gx - 0.9, yd(gx) + 0.9, -0.9, gx + 0.9, yd(gx) + 1.9, 0.9, tile=2.0)
    m.cyl('iron', (gx + 0.8, yd(gx) + 1.4, 0), (gx + 4.2, yd(gx) + 1.55, 0), 0.17, 0.14, seg=8, caps=(False, True))
    # stern gun / depth charge racks / boats
    ax = -17.0
    m.cyl('grey', (ax, yd(ax), 0), (ax, yd(ax) + 0.8, 0), 1.0, 0.9, seg=10, caps=(False, True))
    m.cyl('iron', (ax - 0.5, yd(ax) + 1.1, 0), (ax - 3.2, yd(ax) + 1.25, 0), 0.14, 0.12, seg=8, caps=(False, True))
    for side in (1, -1):
        for k in range(3):
            m.cyl('iron', (-23.5 + k * 0.9, yd(-23) + 0.5, side * 1.6), (-23.5 + k * 0.9, yd(-23) + 1.3, side * 1.6), 0.3, 0.3, seg=8)
        m.box('white', x0 + 6.0, yd(x0) + 3.0, side * 2.65 - 0.55 if side > 0 else side * 2.65 - 0.55, x0 + 9.5, yd(x0) + 3.8, side * 2.65 + 0.55, tile=2.0, faces='+x-x+z-z+y')
    # lifeboats on davits (both sides)
    for side in (1, -1):
        zc = side * 3.4
        m.box('white', 1.0, yd(1) + 1.6, zc - 0.5, 5.2, yd(1) + 2.4, zc + 0.5, tile=2.0, faces='+x-x+z-z+y')
        for dx in (1.4, 4.8):
            m.line('iron', (dx, yd(dx), side * 3.3), (dx, yd(dx) + 1.9, side * 3.3), 0.08, 4)
    # rails (posts + two wires)
    for side in (1, -1):
        pts = []
        for x in np.arange(-24.5, 22.0, 2.4):
            s = h.s_of(x); z = h.beam(s) * 0.985 * side
            pts.append((x, yd(x), z))
        for p in pts:
            m.line('iron', p, (p[0], p[1] + 1.05, p[2]), 0.035, 3)
        for a, b in zip(pts[:-1], pts[1:]):
            m.line('iron', (a[0], a[1] + 1.0, a[2]), (b[0], b[1] + 1.0, b[2]), 0.02, 3)
            m.line('iron', (a[0], a[1] + 0.55, a[2]), (b[0], b[1] + 0.55, b[2]), 0.02, 3)
    # anchor winch + bollards
    m.cyl('iron', (14.0, yd(14), 0), (14.0, yd(14) + 0.8, 0), 0.6, 0.6, seg=10)
    return m


def build_all(outdir=MODELS):
    out = {}
    for name, fn in (('arch_nave_fragata', build_fragata), ('arch_nave_corbeta', build_corbeta)):
        m = fn(); p = os.path.join(outdir, name + '.glb'); out[p] = write_glb(m, p)
    return out


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
