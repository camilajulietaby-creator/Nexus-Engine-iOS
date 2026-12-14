"""Red-brick former warehouses ("docks") of Puerto Madero. Four variants: 40/48/32/40 m x 20 m, 4-5 storeys.
Local frame: origin at the centre of the footprint on the ground, long axis = X, front (restaurants) = +Z."""
import math
import numpy as np
from common import Mesh, std_materials, tint, write_glb, MODELS
import os

D = 20.0
FLOOR_H = 4.2
GROUND_H = 5.2


def mats(m):
    std_materials(m, ['brick',
                      ('white', 'trim', dict(color=tint((226, 212, 184)), rough=0.8)),
                      'glass',
                      ('steel', 'roof', dict(color=tint((96, 62, 52)), metal=0.5, rough=0.7)),
                      ('steel', 'steel', dict(color=tint((60, 66, 70)), metal=0.8, rough=0.5)),
                      ('white', 'awning_a', dict(color=tint((22, 92, 62)), rough=0.9)),
                      ('white', 'awning_b', dict(color=tint((122, 28, 36)), rough=0.9)),
                      ('white', 'awning_c', dict(color=tint((196, 150, 40)), rough=0.9))])


def pane_uv(cell, x, y, x0, x1, y0, y1):
    u0 = cell / 8.0 + 0.003; u1 = (cell + 1) / 8.0 - 0.003
    fu = (x - x0) / max(x1 - x0, 1e-9); fv = (y - y0) / max(y1 - y0, 1e-9)
    return (u0 + (u1 - u0) * fu, 0.753 + (0.997 - 0.753) * (1 - fv))


def bu(x, off=0.0):
    return (x + off) / 2.0


def window(m, bx0, bx1, y0, y1, ww, wh, sill, arch, na, d, cell, boff, lintel=False):
    """one bay x floor: brick around a recessed opening. Local plane z=0, facing +z"""
    cx = (bx0 + bx1) / 2
    ox0, ox1 = cx - ww / 2, cx + ww / 2
    oy0 = y0 + sill
    ytop = oy0 + wh
    spring = ytop - ww / 2 if arch else ytop
    if arch:
        pts = [ox0 + ww * i / na for i in range(na + 1)]
        tops = [spring + math.sqrt(max((ww / 2) ** 2 - (x - cx) ** 2, 0.0)) for x in pts]
    else:
        pts = [ox0, ox1]; tops = [ytop, ytop]
    xs = [bx0] + pts + [bx1]
    def Q(p, uv): m.quad('brick', p, uv)
    def bv(x, y, z=0.0): return (bu(x, boff), -y / 2.0)
    # left / right brick of the bay
    for (xa, xb) in ((bx0, ox0), (ox1, bx1)):
        if xb - xa > 1e-4:
            Q([(xa, y0, 0), (xb, y0, 0), (xb, y1, 0), (xa, y1, 0)], [bv(xa, y0), bv(xb, y0), bv(xb, y1), bv(xa, y1)])
    for i in range(len(pts) - 1):
        xa, xb = pts[i], pts[i + 1]; ta, tb = tops[i], tops[i + 1]
        Q([(xa, y0, 0), (xb, y0, 0), (xb, oy0, 0), (xa, oy0, 0)], [bv(xa, y0), bv(xb, y0), bv(xb, oy0), bv(xa, oy0)]) if sill > 1e-4 else None
        Q([(xa, ta, 0), (xb, tb, 0), (xb, y1, 0), (xa, y1, 0)], [bv(xa, ta), bv(xb, tb), bv(xb, y1), bv(xa, y1)])
        # soffit
        m.quad('brick', [(xa, ta, 0), (xa, ta, -d), (xb, tb, -d), (xb, tb, 0)], [(bu(xa), 0), (bu(xa), d / 2), (bu(xb), d / 2), (bu(xb), 0)])
        # pane (recessed)
        m.quad('glass', [(xa, oy0, -d), (xb, oy0, -d), (xb, tb, -d), (xa, ta, -d)],
               [pane_uv(cell, xa, oy0, ox0, ox1, oy0, ytop), pane_uv(cell, xb, oy0, ox0, ox1, oy0, ytop),
                pane_uv(cell, xb, tb, ox0, ox1, oy0, ytop), pane_uv(cell, xa, ta, ox0, ox1, oy0, ytop)])
    # jambs
    m.quad('brick', [(ox0, oy0, 0), (ox0, oy0, -d), (ox0, tops[0], -d), (ox0, tops[0], 0)], [(0, -oy0 / 2), (d / 2, -oy0 / 2), (d / 2, -tops[0] / 2), (0, -tops[0] / 2)])
    m.quad('brick', [(ox1, oy0, -d), (ox1, oy0, 0), (ox1, tops[-1], 0), (ox1, tops[-1], -d)], [(0, -oy0 / 2), (d / 2, -oy0 / 2), (d / 2, -tops[-1] / 2), (0, -tops[-1] / 2)])
    if sill > 1e-4:
        m.quad('brick', [(ox0, oy0, 0), (ox1, oy0, 0), (ox1, oy0, -d), (ox0, oy0, -d)], [(bu(ox0), 0), (bu(ox1), 0), (bu(ox1), d / 2), (bu(ox0), d / 2)])
        m.box('trim', ox0 - 0.12, oy0 - 0.14, 0, ox1 + 0.12, oy0, 0.14, faces='+z+y-y+x-x')
    if lintel:
        m.box('trim', ox0 - 0.15, ytop, 0, ox1 + 0.15, ytop + 0.28, 0.14, faces='+z+y-y+x-x')


def awning(m, x0, x1, y_top, depth, drop, mat):
    z = depth; yb = y_top - drop
    m.quad(mat, [(x0, y_top, 0), (x1, y_top, 0), (x1, yb + 0.35, z), (x0, yb + 0.35, z)], [(0, 0), (1, 0), (1, 1), (0, 1)])    # top, faces up/out
    m.quad(mat, [(x0, yb + 0.35, z), (x1, yb + 0.35, z), (x1, yb, z), (x0, yb, z)], [(0, 0), (1, 0), (1, .2), (0, .2)])        # valance
    m.quad(mat, [(x0, y_top - 0.01, 0), (x0, yb, z - .01), (x1, yb, z - .01), (x1, y_top - 0.01, 0)], [(0, 0), (1, 0), (1, 1), (0, 1)]) if False else None
    m.quad(mat, [(x0, yb, z), (x1, yb, z), (x1, y_top - 0.02, 0), (x0, y_top - 0.02, 0)], [(0, 0), (1, 0), (1, 1), (0, 1)])  # underside faces down/in
    m.tri(mat, [(x0, y_top, 0), (x0, yb + 0.35, z), (x0, y_top - 0.02, 0)], [(0, 0), (1, 0), (0, 1)])
    m.tri(mat, [(x1, y_top, 0), (x1, y_top - 0.02, 0), (x1, yb + 0.35, z)], [(0, 0), (1, 0), (0, 1)])
    m.quad(mat, [(x0, yb + 0.35, z), (x0, yb, z), (x1, yb, z), (x1, yb + 0.35, z)], [(0, 0), (0, 1), (1, 1), (1, 0)]) if False else None


def wall(m, W, floors, style, ground, rng, boff, lit_up=0.3, lit_ground=0.65, bay=4.0, gable_rise=0.0, awnings=True, door_bay=None):
    """one facade in the local frame (x in [-W/2, W/2], y up, facing +z)."""
    nb = max(1, int(round(W / bay))); bw = W / nb
    H = GROUND_H + FLOOR_H * (floors - 1)
    arch = style in ('arch', 'arch2')
    for b in range(nb):
        bx0 = -W / 2 + b * bw; bx1 = bx0 + bw
        # ground floor
        gcell = 4 + int(rng.integers(0, 4)) if rng.random() < lit_ground else int(rng.integers(0, 4))
        if ground == 'restaurant':
            if door_bay is not None and b == door_bay:
                window(m, bx0, bx1, 0, GROUND_H, 2.6, 4.3, 0.0, True, 6, 0.5, 5, boff)
            else:
                window(m, bx0, bx1, 0, GROUND_H, bw - 1.0, GROUND_H - 0.7, 0.0, True, 6, 0.5, gcell, boff)
                if awnings:
                    awning(m, bx0 + 0.35, bx1 - 0.35, 4.3, 1.5, 0.9, ('awning_a', 'awning_b', 'awning_c')[int(rng.integers(0, 3))])
        else:
            window(m, bx0, bx1, 0, GROUND_H, 2.0, 3.4, 0.9, arch, 4, 0.4, int(rng.integers(0, 4)), boff, lintel=not arch)
        for f in range(1, floors):
            y0 = GROUND_H + FLOOR_H * (f - 1); y1 = y0 + FLOOR_H
            cell = 4 + int(rng.integers(0, 4)) if rng.random() < lit_up else int(rng.integers(0, 4))
            if style == 'arch2':    # taller, narrower arched windows
                window(m, bx0, bx1, y0, y1, 1.5, 3.0, 0.75, True, 4, 0.35, cell, boff)
            elif arch:
                window(m, bx0, bx1, y0, y1, 1.8, 2.75, 0.9, True, 4, 0.35, cell, boff)
            else:
                window(m, bx0, bx1, y0, y1, 1.7, 2.4, 1.0, False, 1, 0.35, cell, boff, lintel=True)
    # string courses
    for f in range(1, floors):
        y = GROUND_H + FLOOR_H * (f - 1) - 0.12
        m.box('brick', -W / 2, y, 0, W / 2, y + 0.24, 0.08, faces='+z+y-y', tile=2.0)
    # plinth, cornice
    m.box('trim', -W / 2 - 0.05, 0, 0, W / 2 + 0.05, 0.7, 0.12, faces='+z+y+x-x')
    m.box('trim', -W / 2 - 0.2, H - 0.55, 0, W / 2 + 0.2, H, 0.45, faces='+z+y-y+x-x')
    if gable_rise > 0:
        m.fan('brick', [(-W / 2, H, 0), (W / 2, H, 0), (0, H + gable_rise, 0)], [(bu(-W / 2, boff), -H / 2), (bu(W / 2, boff), -H / 2), (bu(0, boff), -(H + gable_rise) / 2)])
    return H


def roof_flat(m, L, H, rng, details=True, chimney=None):
    t = 0.4; ph = 0.9
    m.quad('roof', [(-L / 2, H, D / 2), (L / 2, H, D / 2), (L / 2, H, -D / 2), (-L / 2, H, -D / 2)], [(0, 0), (L / 2, 0), (L / 2, D / 2), (0, D / 2)])
    for (x0, z0, x1, z1) in ((-L / 2, D / 2 - t, L / 2, D / 2), (-L / 2, -D / 2, L / 2, -D / 2 + t), (-L / 2, -D / 2 + t, -L / 2 + t, D / 2 - t), (L / 2 - t, -D / 2 + t, L / 2, D / 2 - t)):
        m.box('brick', x0, H, z0, x1, H + ph, z1, faces='+x-x+z-z' if False else '+x-x+z-z+y')
    if details:
        # stair/lift head, water tank on legs, vents
        m.box('brick', -L / 2 + 3, H, -D / 2 + 3, -L / 2 + 8, H + 3.0, -D / 2 + 7, faces='+x-x+z-z+y')
        m.box('trim', -L / 2 + 2.8, H + 3.0, -D / 2 + 2.8, -L / 2 + 8.2, H + 3.25, -D / 2 + 7.2, faces='+x-x+z-z+y')
        tx, tz = L / 4, -2.0
        for dx, dz in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
            m.line('steel', (tx + dx * 1.1, H, tz + dz * 1.1), (tx + dx * 1.1, H + 2.4, tz + dz * 1.1), 0.08, 4)
        m.cyl('steel', (tx, H + 2.4, tz), (tx, H + 5.0, tz), 1.5, 1.5, seg=12, caps=(True, True))
        m.cyl('roof', (tx, H + 5.0, tz), (tx, H + 5.7, tz), 1.55, 0.2, seg=12, caps=(False, True))
        for i in range(3):
            vx = -2 + i * 5.0
            m.cyl('steel', (vx, H, 3.0), (vx, H + 1.0, 3.0), 0.35, 0.35, seg=8)
            m.cyl('steel', (vx, H + 1.0, 3.0), (vx, H + 1.25, 3.0), 0.6, 0.1, seg=8, caps=(False, True))
    if chimney is not None:
        cx, cz = chimney
        m.box('brick', cx - 0.9, H, cz - 0.9, cx + 0.9, H + 9.5, cz + 0.9, faces='+x-x+z-z')
        m.box('trim', cx - 1.05, H + 9.5, cz - 1.05, cx + 1.05, H + 9.9, cz + 1.05, faces='+x-x+z-z+y-y')


def roof_gable(m, L, H, rise, lantern=False):
    X = L / 2 + 0.4; Zo = D / 2 + 0.5
    ye = H - 0.1 + 0.0
    yr = H + rise + (rise / (D / 2)) * 0.5     # same slope extended to the overhang
    for s in (1, -1):
        zo = s * Zo
        top = [(-X, ye, zo), (X, ye, zo), (X, yr, 0), (-X, yr, 0)] if s > 0 else [(X, ye, zo), (-X, ye, zo), (-X, yr, 0), (X, yr, 0)]
        m.quad('roof', top, [(0, 0), (L / 2, 0), (L / 2, 5), (0, 5)])
        und = [(X, ye - 0.2, zo), (-X, ye - 0.2, zo), (-X, yr - 0.2, 0), (X, yr - 0.2, 0)] if s > 0 else [(-X, ye - 0.2, zo), (X, ye - 0.2, zo), (X, yr - 0.2, 0), (-X, yr - 0.2, 0)]
        m.quad('roof', und, [(0, 0), (L / 2, 0), (L / 2, 5), (0, 5)])
        # fascia
        f = [(-X, ye - 0.2, zo), (X, ye - 0.2, zo), (X, ye, zo), (-X, ye, zo)] if s > 0 else [(X, ye - 0.2, zo), (-X, ye - 0.2, zo), (-X, ye, zo), (X, ye, zo)]
        m.quad('trim', f, [(0, 0), (L / 4, 0), (L / 4, .05), (0, .05)])
    # gable end caps of the roof slab edges
    for sx in (1, -1):
        x = sx * X
        pts = [(x, ye, Zo), (x, ye, -Zo), (x, yr, 0)]
        if sx < 0: pts = [pts[1], pts[0], pts[2]]
        # (thin: skipped to save triangles; walls' gable triangles are inside)
    if lantern:
        ll = L * 0.45; w = 3.0; h = 1.9; y0 = yr - 0.3
        for sz in (1, -1):
            # glass sides (pane cells, lit alternate)
            n = int(ll // 3)
            for k in range(n):
                xa = -ll / 2 + k * ll / n; xb = xa + ll / n
                z = sz * w / 2
                pts = [(xa, y0, z), (xb, y0, z), (xb, y0 + h, z), (xa, y0 + h, z)] if sz > 0 else [(xb, y0, z), (xa, y0, z), (xa, y0 + h, z), (xb, y0 + h, z)]
                c = 4 + (k % 4)
                u0 = c / 8.0 + 0.003; u1 = (c + 1) / 8.0 - 0.003
                uv = [(u0, 0.997), (u1, 0.997), (u1, 0.753), (u0, 0.753)]
                m.quad('glass', pts, uv)
        for sx in (1, -1):
            x = sx * ll / 2
            pts = [(x, y0, -w / 2), (x, y0, w / 2), (x, y0 + h, w / 2), (x, y0 + h, -w / 2)] if sx > 0 else [(x, y0, w / 2), (x, y0, -w / 2), (x, y0 + h, -w / 2), (x, y0 + h, w / 2)]
            m.quad('trim', pts, [(0, 0), (1, 0), (1, 1), (0, 1)])
            tr = [(x, y0 + h, -w / 2), (x, y0 + h, w / 2), (x, y0 + h + 0.9, 0)] if sx > 0 else [(x, y0 + h, w / 2), (x, y0 + h, -w / 2), (x, y0 + h + 0.9, 0)]
            m.tri('trim', tr, [(0, 0), (1, 0), (.5, .5)])
        for sz in (1, -1):
            z = sz * (w / 2 + 0.3)
            a = [(-ll / 2 - .3, y0 + h, z), (ll / 2 + .3, y0 + h, z), (ll / 2 + .3, y0 + h + 0.9, 0), (-ll / 2 - .3, y0 + h + 0.9, 0)]
            if sz < 0: a = [(ll / 2 + .3, y0 + h, z), (-ll / 2 - .3, y0 + h, z), (-ll / 2 - .3, y0 + h + 0.9, 0), (ll / 2 + .3, y0 + h + 0.9, 0)]
            m.quad('roof', a, [(0, 0), (4, 0), (4, 1), (0, 1)])


def roof_sawtooth(m, L, H, rng):
    n = int(L // 4.0); w = L / n; h = 2.3
    for k in range(n):
        xa = -L / 2 + k * w; xb = xa + w
        m.quad('roof', [(xa, H, D / 2), (xb, H + h, D / 2), (xb, H + h, -D / 2), (xa, H, -D / 2)], [(0, 0), (1, 0), (1, 5), (0, 5)]) if False else \
            m.quad('roof', [(xa, H, D / 2), (xa, H, -D / 2), (xb, H + h, -D / 2), (xb, H + h, D / 2)], [(0, 0), (5, 0), (5, 1), (0, 1)]) if False else None
        # slope rises towards +x: normal must point up and -x ... sloped face faces up/-x? (rises to +x -> normal +y,-x)
        m.quad('roof', [(xa, H, D / 2), (xb, H + h, D / 2), (xb, H + h, -D / 2), (xa, H, -D / 2)], [(0, 0), (1, 0), (1, 5), (0, 5)])
        c = 4 + (k % 4)
        u0 = c / 8.0 + 0.003; u1 = (c + 1) / 8.0 - 0.003
        # vertical glazing at x = xb facing +x
        m.quad('glass', [(xb, H, D / 2), (xb, H, -D / 2), (xb, H + h, -D / 2), (xb, H + h, D / 2)], [(u0, 0.997), (u1, 0.997), (u1, 0.753), (u0, 0.753)])
        m.tri('roof', [(xa, H, D / 2), (xb, H, D / 2), (xb, H + h, D / 2)], [(0, 0), (1, 0), (1, 1)])
        m.tri('roof', [(xb, H, -D / 2), (xa, H, -D / 2), (xb, H + h, -D / 2)], [(0, 0), (1, 0), (1, 1)])
    # roof is closed against the wall tops by the parapet-free edge
    m.box('brick', -L / 2, H, D / 2 - 0.35, L / 2, H + 0.6, D / 2, faces='+z+y+x-x')
    m.box('brick', -L / 2, H, -D / 2, L / 2, H + 0.6, -D / 2 + 0.35, faces='-z+y+x-x')


def industrial_details(m, L, H, rng, floors):
    """wall hoist jib, pipes, loading canopy"""
    # hoist beam under the top storey gable/parapet on the front wall
    bx = -L / 4
    y = H - 2.2
    m.box('steel', bx - 0.15, y, D / 2, bx + 0.15, y + 0.3, D / 2 + 3.2)
    m.line('steel', (bx, y - 0.1, D / 2 + 0.2), (bx, y + 2.0, D / 2 + 3.1), 0.07, 4)
    m.cyl('steel', (bx, y - 0.05, D / 2 + 3.0), (bx, y - 2.6, D / 2 + 3.0), 0.02, 0.02, seg=3, caps=(False, False))
    m.box('steel', bx - 0.12, y - 3.0, D / 2 + 2.88, bx + 0.12, y - 2.6, D / 2 + 3.12)
    # pipes on the +x end wall (outside of the end wall: x = L/2)
    for i, zz in enumerate((-3.0, -2.5)):
        m.cyl('steel', (L / 2 + 0.2, 0.7, zz), (L / 2 + 0.2, H - 1.0, zz), 0.1, 0.1, seg=8)
        for yb in range(2, int(H - 1), 4):
            m.box('steel', L / 2, yb, zz - 0.1, L / 2 + 0.2, yb + 0.1, zz + 0.1, faces='+x+y-y+z-z')
    # loading canopy on the back wall
    cx = L / 4
    m.box('steel', cx - 3, 4.2, -D / 2 - 1.8, cx + 3, 4.35, -D / 2, faces='+x-x+z-z+y-y')
    for sx in (-1, 1):
        m.line('steel', (cx + sx * 2.8, 4.2, -D / 2 - 1.7), (cx + sx * 2.8, 0.0, -D / 2 - 1.7), 0.07, 4)


VARIANTS = {
    'a': dict(L=40.0, floors=4, style='arch', roof='flat', seed=101, chimney=(-14.0, 4.0)),
    'b': dict(L=48.0, floors=5, style='arch2', roof='gable', seed=202, rise=5.0),
    'c': dict(L=32.0, floors=4, style='flat', roof='saw', seed=303),
    'd': dict(L=40.0, floors=5, style='arch', roof='gable_lantern', seed=404, rise=4.6),
}


def build(variant):
    v = VARIANTS[variant]; L = v['L']; floors = v['floors']
    rng = np.random.default_rng(v['seed'])
    m = Mesh('arch_galpon_' + variant); mats(m)
    gr = v.get('rise', 0.0)
    Hh = GROUND_H + FLOOR_H * (floors - 1)
    # front (+z), back (-z), ends
    with m.at((0, 0, D / 2), 0):
        wall(m, L, floors, v['style'], 'restaurant', rng, 0.0, awnings=True)
    with m.at((0, 0, -D / 2), 180):
        wall(m, L, floors, v['style'], 'plain', rng, 3.7, lit_up=0.15)
    ends = ((90, L / 2, 0), (-90, -L / 2, 0))
    for yaw, ex, ez in ends:
        with m.at((ex, 0, ez), yaw):
            wall(m, D, floors, v['style'], 'restaurant' if ex > 0 else 'plain', rng, 1.3, lit_up=0.2, gable_rise=gr if v['roof'].startswith('gable') else 0.0,
                 awnings=False, door_bay=2 if ex > 0 else None, lit_ground=0.5)
    # floor (closes the volume from below)
    m.quad('roof', [(-L / 2, 0, -D / 2), (L / 2, 0, -D / 2), (L / 2, 0, D / 2), (-L / 2, 0, D / 2)], [(0, 0), (1, 0), (1, 1), (0, 1)])
    if v['roof'] == 'flat':
        roof_flat(m, L, Hh, rng, True, v.get('chimney'))
    elif v['roof'] == 'saw':
        roof_sawtooth(m, L, Hh, rng)
    else:
        roof_gable(m, L, Hh, gr, lantern=v['roof'] == 'gable_lantern')
        # gable ridge detail: hoist beam out of the front gable end
        if v['roof'] == 'gable':
            hx = L / 2 + 0.1
            m.box('steel', hx, Hh + gr - 0.6, -0.15, hx + 2.4, Hh + gr - 0.3, 0.15)
            m.line('steel', (hx + 1.6, Hh + gr - 0.6, 0), (hx + 1.6, Hh + gr - 5.0, 0), 0.02, 3)
    industrial_details(m, L, Hh, rng, floors)
    return m


def build_all(outdir=MODELS):
    out = {}
    for k in VARIANTS:
        m = build(k)
        p = os.path.join(outdir, 'arch_galpon_%s.glb' % k)
        out[p] = write_glb(m, p)
    return out


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
