"""Puerto Madero glass towers: 3 planar-curtain-wall variants (25 x 25 m footprint) and the slim twisting icon tower.

Real geometry, not a texture on a box:
  * curtain wall = one continuous recessed glass quad per storey and facade (UVs walk along an 8-pane strip of the shared glass atlas so
    pane borders land on the mullions), protruding aluminium mullions, projecting spandrel transoms, corner posts;
  * ground floor = double-height glazed arcade behind a free-standing colonnade, canopy, steps, plinth;
  * balcony pods with glass railings (A), vertical concrete fins + sun-shelves + sky-terrace colonnade (B), diagrid bracing (C);
  * set-backs with terraces / planters / pergola, parapets, mechanical penthouses with louvres, antennas, window-washing rigs;
  * icon: rotating (smooth) squircle floor plates with sloping spandrel chevrons, helical ribs, lit crown and spire.
Textures (external, shared): arch_tglass_* (strip atlas) and arch_tpanel_* (spandrel / concrete / aluminium / bronze + normal + MR) from torre_tex.py."""
import math, os
import numpy as np
from common import Mesh, tint, write_glb, MODELS, _norm
import torre_tex as tt

GA, GE, GM = 'arch_tglass_albedo.jpg', 'arch_tglass_emissive.png', 'arch_tglass_mr.png'
PA, PN, PM = 'arch_tpanel_albedo.jpg', 'arch_tpanel_normal.png', 'arch_tpanel_mr.png'
Q_SPAN, Q_CONC, Q_ALU, Q_BRZ = (tt.panel_uv(i) for i in range(4))
GW = -0.10          # glass plane (recessed)
TF = 0.07           # transom front
MF = 0.16           # mullion front


def mats(m, glass=(255, 255, 255), frame=(205, 210, 216), conc=(232, 231, 226), emi=1.25, glass2=None):
    m.material('glass', base=GA, mr=GM, emissive_tex=GE, emissive_strength=emi, metal=1.0, rough=1.0, color=tint(glass))
    if glass2: m.material('glass2', base=GA, mr=GM, emissive_tex=GE, emissive_strength=emi, metal=1.0, rough=1.0, color=tint(glass2))
    m.material('panel', base=PA, normal=PN, mr=PM, metal=1.0, rough=1.0, color=tint(conc))
    m.material('frame', base=PA, normal=PN, mr=PM, metal=1.0, rough=1.0, color=tint(frame))
    m.material('rail', base=GA, mr=GM, metal=1.0, rough=1.0, color=tint((175, 225, 235)))
    m.material('green', base=PA, normal=PN, mr=PM, metal=1.0, rough=1.0, color=tint((74, 118, 56)))
    m.material('lamp', color=tint((176, 184, 194)), metal=0.0, rough=0.4, emissive=[0.95, 0.74, 0.46], emissive_strength=1.0)


def ruv(r):
    u0, v0, u1, v1 = r
    return [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]


def strip_uv(row, c0, n):
    u0 = c0 / 8.0; u1 = (c0 + n) / 8.0
    v0 = row / 8.0 + 0.004; v1 = (row + 1) / 8.0 - 0.004
    return [(u0, v1), (u1, v1), (u1, v0), (u0, v0)]


def bx(m, mat, rect, x0, y0, z0, x1, y1, z1, faces='+x-x+z-z+y-y'):
    m.box(mat, x0, y0, z0, x1, y1, z1, faces=faces, uvr=rect)


def cy(m, mat, rect, p0, p1, r0, r1=None, seg=8, caps=(False, False)):
    m.cyl(mat, p0, p1, r0, r1, seg=seg, caps=caps, uvr=rect)


# ---- plans -----------------------------------------------------------------------------------------------------------
def orient(pts, arc):
    """traverse so that the outward normal of every edge is (-tz, tx): i.e. clockwise in (x, z)"""
    pts = np.asarray(pts, float)
    a = sum(pts[i, 0] * pts[(i + 1) % len(pts), 1] - pts[(i + 1) % len(pts), 0] * pts[i, 1] for i in range(len(pts)))
    if a > 0:
        pts = pts[::-1].copy(); arc = [arc[(len(arc) - 2 - i) % len(arc)] for i in range(len(arc))]
    return pts, list(arc)


def rect_plan(hx, hz, cx=0.0, cz=0.0):
    return np.array([[cx - hx, cz + hz], [cx + hx, cz + hz], [cx + hx, cz - hz], [cx - hx, cz - hz]], float), [False] * 4


def chamfer_plan(hx, hz, c, cx=0.0, cz=0.0):
    p = [[-hx + c, hz], [hx - c, hz], [hx, hz - c], [hx, -hz + c], [hx - c, -hz], [-hx + c, -hz], [-hx, -hz + c], [-hx, hz - c]]
    return np.array(p, float) + [cx, cz], [False] * 8


def rounded_plan(hx, hz, r, k, cx=0.0, cz=0.0):
    pts, arc = [], []
    corners = [(1, 1, 0), (-1, 1, 90), (-1, -1, 180), (1, -1, 270)]     # math angle in (x, z)
    for sx, sz, a0 in corners:
        ccx = cx + sx * (hx - r); ccz = cz + sz * (hz - r)
        for j in range(k + 1):
            a = math.radians(a0 + 90.0 * j / k)
            pts.append([ccx + r * math.cos(a), ccz + r * math.sin(a)])
            arc.append(j < k)                       # edge j -> j+1 is an arc, last one (to next corner) is straight
    return orient(pts, arc)


def scaled_plan(plan, s):
    p, a = plan
    c = p.mean(0)
    return c + (p - c) * s, a


def flat(m, mat, pts, y, rect, up=True):
    P = [(p[0], y, p[1]) for p in pts]
    if not up: P = P[::-1]
    # make sure the normal points the right way
    n = sum(np.cross(np.subtract(P[i], P[0]), np.subtract(P[i + 1], P[0])) for i in range(1, len(P) - 1))
    if (n[1] > 0) != up: P = P[::-1]
    u0, v0, u1, v1 = rect
    xs = [p[0] for p in P]; zs = [p[2] for p in P]
    x0, x1, z0, z1 = min(xs), max(xs), min(zs), max(zs)
    uv = [(u0 + (u1 - u0) * (p[0] - x0) / max(x1 - x0, 1e-6), v0 + (v1 - v0) * (p[2] - z0) / max(z1 - z0, 1e-6)) for p in P]
    m.fan(mat, P, uv)


def edges_of(plan):
    pts, arc = plan
    for i in range(len(pts)):
        A, B = pts[i], pts[(i + 1) % len(pts)]
        d = B - A; L = float(np.linalg.norm(d)); t = d / L
        yield i, A, B, L, t, float(math.degrees(math.atan2(-t[1], t[0]))), np.array([-t[1], t[0]]), arc[i]


class Ctx: pass


# ---- the curtain wall ------------------------------------------------------------------------------------------------
def balcony(m, s0, s1, yf, depth, slab=0.26, rail=1.1):
    bx(m, 'panel', Q_CONC, s0, yf - 0.02, 0.0, s1, yf + slab, depth, '+z+y-y')
    ya, yb = yf + slab, yf + slab + rail
    wf = depth - 0.07
    m.quad('rail', [(s0, ya, wf), (s1, ya, wf), (s1, yb, wf), (s0, yb, wf)], [(0.01, 0.97), (0.24, 0.97), (0.24, 0.9), (0.01, 0.9)])
    bx(m, 'frame', Q_ALU, s0 - 0.02, yb - 0.02, wf - 0.04, s1 + 0.02, yb + 0.04, wf + 0.05, '+z+y')


def section(m, rng, plan, y0, nf, fh, sh=0.95, bw=2.8, rows=(0, 2, 2, 4, 6), mw=0.14, glass='glass', deco=None, parapet=True,
            roof=True, post_r=0.26, soft_post_r=0.12, tface=TF, mface=MF, lamp_head=False):
    pts, arc = plan
    ytop = y0 + nf * fh
    N = len(pts)
    for wi, A, B, L, t, yaw, nrm, is_arc in edges_of(plan):
        n = 1 if is_arc else max(1, int(round(L / bw)))
        bwa = L / n
        with m.at(pos=(A[0], 0, A[1]), yaw=yaw):
            for f in range(nf):
                yf = y0 + f * fh
                row = int(rng.choice(rows)); c0 = int(rng.integers(0, 8))
                m.quad(glass, [(0, yf + sh, GW), (L, yf + sh, GW), (L, yf + fh, GW), (0, yf + fh, GW)], strip_uv(row, c0, n))
                bx(m, 'panel', Q_SPAN, -0.04, yf, GW, L + 0.04, yf + sh, tface, '+z+y')
            for i in range(1, n):
                s = i * bwa
                bx(m, 'frame', Q_ALU, s - mw / 2, y0, GW, s + mw / 2, ytop, mface, '+z+x-x')
            if parapet:
                bx(m, 'panel', Q_CONC, -0.12, ytop - 0.15, GW - 0.05, L + 0.12, ytop + 0.95, 0.2, '+z+y-z')
            if deco is not None:
                c = Ctx(); c.m = m; c.wi = wi; c.L = L; c.n = n; c.bwa = bwa; c.y0 = y0; c.nf = nf; c.fh = fh; c.sh = sh
                c.ytop = ytop; c.nrm = nrm; c.rng = rng; c.arc = is_arc
                deco(c)
    for i in range(N):
        hard = not arc[i] and not arc[i - 1]
        r = post_r if hard else soft_post_r
        cy(m, 'frame', Q_ALU, (pts[i][0], y0, pts[i][1]), (pts[i][0], ytop + 0.95, pts[i][1]), r, r, seg=6 if hard else 5, caps=(False, True))
    if roof:
        flat(m, 'panel', pts, ytop + 0.03, Q_BRZ)
    return ytop


# ---- podium ----------------------------------------------------------------------------------------------------------
def podium(m, rng, hx, hz, kind, c=0.0, ins=2.7, h=8.9, rows=(4, 5, 6, 6)):
    """plinth + glazed double-height lobby recessed behind a colonnade + cornice slab. returns y of the slab top"""
    bx(m, 'panel', Q_CONC, -hx, 0.0, -hz, hx, 0.3, hz, '+x-x+z-z+y')
    outer = chamfer_plan(hx, hz, c) if c > 0 else rect_plan(hx, hz)
    inner = chamfer_plan(hx - ins, hz - ins, c * 0.55) if c > 0 else rect_plan(hx - ins, hz - ins)
    section(m, rng, inner, 0.3, 2, (h - 0.3) / 2, sh=0.5, bw=3.0, rows=rows, parapet=False, roof=False, post_r=0.3, glass='glass')
    # cornice slab
    slab0, slab1 = h, h + 0.75
    for wi, A, B, L, t, yaw, nrm, ia in edges_of(outer):
        with m.at(pos=(A[0], 0, A[1]), yaw=yaw):
            bx(m, 'panel', Q_CONC, -0.0, slab0, -0.02, L, slab1, 0.0, '+z')
            bx(m, 'frame', Q_ALU, -0.0, slab1 - 0.14, 0.0, L, slab1 + 0.05, 0.1, '+z+y')
    flat(m, 'panel', outer[0], slab1, Q_BRZ)
    flat(m, 'panel', outer[0], slab0, Q_CONC, up=False)
    # lit soffit strip + columns on the outer line (inset 0.8)
    coln = scaled_plan(outer, 1.0)
    ring = outer[0].copy(); cen = ring.mean(0)
    for wi, A, B, L, t, yaw, nrm, ia in edges_of(outer):
        with m.at(pos=(A[0], 0, A[1]), yaw=yaw):
            ly = (hz if False else 0)
            m.box('lamp', 0.4, slab0 - 0.03, -ins + 0.25, L - 0.4, slab0 - 0.03, -ins + 0.5, faces='-y')
    cring = chamfer_plan(hx - 0.85, hz - 0.85, max(c - 0.5, 0.01)) if c > 0 else rect_plan(hx - 0.85, hz - 0.85)
    for wi, A, B, L, t, yaw, nrm, ia in edges_of(cring):
        k = max(1, int(round(L / 5.0)))
        for q in range(k):
            p = A + t * (L * q / k)
            if kind == 'round':
                cy(m, 'panel', Q_CONC, (p[0], 0.3, p[1]), (p[0], slab0 - 0.5, p[1]), 0.40, 0.36, seg=10)
                cy(m, 'panel', Q_CONC, (p[0], slab0 - 0.5, p[1]), (p[0], slab0, p[1]), 0.36, 0.72, seg=10)
            elif kind == 'square':
                bx(m, 'frame', Q_ALU, p[0] - 0.36, 0.3, p[1] - 0.36, p[0] + 0.36, slab0, p[1] + 0.36, '+x-x+z-z')
                bx(m, 'frame', Q_BRZ, p[0] - 0.4, 0.3, p[1] - 0.4, p[0] + 0.4, 0.8, p[1] + 0.4, '+x-x+z-z+y')
            else:                                            # leaning column
                q1 = p - nrm * 1.5 - (p - cring[0].mean(0)) * 0.0
                cy(m, 'frame', Q_ALU, (p[0], 0.3, p[1]), (q1[0], slab0, q1[1]), 0.34, 0.26, seg=8)
    # entrance on the +z side: canopy, door portal, steps
    zf = hz - ins
    bx(m, 'frame', Q_ALU, -4.0, 4.1, zf - 0.1, 4.0, 4.45, zf + 2.0, '+x-x+z+y-y')
    m.box('lamp', -3.5, 4.07, zf + 0.2, 3.5, 4.07, zf + 1.6, faces='-y')
    bx(m, 'frame', Q_BRZ, -1.9, 0.3, zf - 0.02, 1.9, 3.3, zf + 0.04, '+z')
    for pc in (-1, 1):
        cy(m, 'frame', Q_ALU, (pc * 3.7, 0.3, zf + 1.9), (pc * 3.7, 4.1, zf + 1.9), 0.11, 0.11, seg=6)
    return slab1


# ---- roof gear --------------------------------------------------------------------------------------------------------
def louvres(m, x0, x1, y0, y1, step=0.32, d=0.18, depth0=0.03):
    y = y0
    while y + 0.22 < y1:
        m.quad('frame', [(x0, y, depth0 + d), (x1, y, depth0 + d), (x1, y + 0.24, depth0), (x0, y + 0.24, depth0)], ruv(Q_ALU))
        y += step


def penthouse(m, cx, cz, y, w, d, h, yaw=0.0):
    with m.at(pos=(cx, y, cz), yaw=yaw):
        bx(m, 'panel', Q_BRZ, -w / 2, 0, -d / 2, w / 2, h, d / 2, '+x-x+z-z')
        bx(m, 'panel', Q_CONC, -w / 2 - 0.2, h, -d / 2 - 0.2, w / 2 + 0.2, h + 0.25, d / 2 + 0.2, '+x-x+z-z+y')
        for face, (ox, oz, yw, ww) in {'z': (0, d / 2, 0, w), 'mz': (0, -d / 2, 180, w), 'x': (w / 2, 0, 90, d), 'mx': (-w / 2, 0, -90, d)}.items():
            with m.at(pos=(ox, 0, oz), yaw=yw):
                louvres(m, -ww / 2 + 0.5, ww / 2 - 0.5, 0.5, h - 0.4)
        # door
        bx(m, 'frame', Q_ALU, -0.5, 0, d / 2, 0.5, 2.1, d / 2 + 0.05, '+z')


def hvac(m, cx, cz, y, w=2.2, d=1.4, h=1.2):
    with m.at(pos=(cx, y, cz)):
        bx(m, 'frame', Q_ALU, -w / 2, 0, -d / 2, w / 2, h, d / 2, '+x-x+z-z+y')
        m.box('lamp', 0, 0, 0, 0, 0, 0) if False else None
        for k in range(3):
            cy(m, 'panel', Q_BRZ, (-w / 2 + (k + 0.5) * w / 3, h, 0), (-w / 2 + (k + 0.5) * w / 3, h + 0.08, 0), 0.38, 0.38, seg=8, caps=(False, True))


def antenna(m, cx, cz, y, h):
    cy(m, 'frame', Q_ALU, (cx, y, cz), (cx, y + h * 0.65, cz), 0.30, 0.16, seg=6)
    cy(m, 'frame', Q_ALU, (cx, y + h * 0.65, cz), (cx, y + h, cz), 0.16, 0.04, seg=5)
    for k, yy in enumerate((0.3, 0.46, 0.62)):
        L = 1.6 - 0.4 * k
        cy(m, 'frame', Q_ALU, (cx - L, y + h * yy, cz), (cx + L, y + h * yy, cz), 0.04, 0.04, seg=4)
        cy(m, 'frame', Q_ALU, (cx, y + h * yy, cz - L * 0.7), (cx, y + h * yy, cz + L * 0.7), 0.04, 0.04, seg=4)
    cy(m, 'lamp', None, (cx, y + h, cz), (cx, y + h + 0.5, cz), 0.16, 0.12, seg=6, caps=(False, True))


def dish(m, cx, cz, y, r=0.9, yaw=0.0):
    cy(m, 'frame', Q_ALU, (cx, y, cz), (cx, y + 1.2, cz), 0.09, 0.09, seg=5)
    with m.at(pos=(cx, y + 1.2, cz), yaw=yaw):
        cy(m, 'frame', Q_ALU, (0, 0, 0), (0.5, 0.35, 0), 0.15, r, seg=12, caps=(False, False))


def bmu(m, cx, cz, y, length, zedge, yaw=0.0):
    """window washing rig: twin rails on the roof, carriage, mast, boom over the edge, cables and cradle"""
    with m.at(pos=(cx, y, cz), yaw=yaw):
        for dz in (-0.6, 0.6):
            bx(m, 'frame', Q_BRZ, -length / 2, 0, dz - 0.06, length / 2, 0.12, dz + 0.06, '+z+y-z')
        bx(m, 'frame', Q_ALU, -1.0, 0.12, -0.9, 1.0, 1.1, 0.9, '+x-x+z-z+y')
        cy(m, 'frame', Q_ALU, (0, 1.1, 0), (0, 3.0, 0), 0.14, 0.12, seg=6)
        tip = (0, 2.2, zedge + 0.8)
        cy(m, 'frame', Q_ALU, (0, 3.0, 0), tip, 0.1, 0.08, seg=5)
        cy(m, 'frame', Q_ALU, (0, 1.1, 0.4), (0, 2.9, 0.1), 0.07, 0.07, seg=4)
        for dx in (-0.9, 0.9):
            cy(m, 'frame', Q_BRZ, (dx, 2.2, zedge + 0.8), (dx, 2.0 - 7.0, zedge + 0.8), 0.015, 0.015, seg=3)
        bx(m, 'frame', Q_ALU, -1.3, 2.0 - 8.0, zedge + 0.45, 1.3, 2.0 - 7.0, zedge + 1.15, '+x-x+z-z+y-y')


def planters(m, rng, plan, y, inset=0.6, skip=()):
    for wi, A, B, L, t, yaw, nrm, ia in edges_of(plan):
        if ia or wi in skip or L < 5: continue
        with m.at(pos=(A[0], y, A[1]), yaw=yaw):
            k = max(1, int(L / 4.0))
            for q in range(k):
                s0 = L * (q + 0.12) / k; s1 = L * (q + 0.88) / k
                bx(m, 'panel', Q_CONC, s0, 0, -inset - 0.55, s1, 0.55, -inset, '+x-x+z-z')
                bx(m, 'green', Q_CONC, s0 + 0.04, 0.55, -inset - 0.5, s1 - 0.04, 0.8, -inset - 0.05, '+x-x+z-z+y')
                for sh in range(2):
                    s = s0 + (s1 - s0) * (sh + 0.5) / 2
                    cy(m, 'green', Q_CONC, (s, 0.8, -inset - 0.28), (s, 1.5 + 0.3 * rng.random(), -inset - 0.28), 0.5, 0.15, seg=5, caps=(False, True))


def pergola(m, cx, cz, y, w=5.0, d=3.0, h=2.7, yaw=0.0):
    with m.at(pos=(cx, y, cz), yaw=yaw):
        for sx in (-1, 1):
            for sz in (-1, 1):
                cy(m, 'frame', Q_ALU, (sx * w / 2, 0, sz * d / 2), (sx * w / 2, h, sz * d / 2), 0.07, 0.07, seg=5)
        for sz in (-1, 1):
            bx(m, 'frame', Q_ALU, -w / 2 - 0.3, h, sz * d / 2 - 0.07, w / 2 + 0.3, h + 0.16, sz * d / 2 + 0.07, '+x-x+z-z+y')
        k = 9
        for i in range(k + 1):
            x = -w / 2 + w * i / k
            bx(m, 'frame', Q_ALU, x - 0.04, h + 0.16, -d / 2 - 0.2, x + 0.04, h + 0.26, d / 2 + 0.2, '+x-x+z+y')


def roof_cap_stack(m, rng, y, plan):
    pass


# ---- tower A: residential, rounded corners, balcony pods, wedding-cake set-backs ---------------------------------------------
def build_a():
    rng = np.random.default_rng(1001)
    m = Mesh('arch_torre_vidrio_a')
    mats(m, glass=(160, 232, 226), frame=(232, 234, 236))
    y = podium(m, rng, 12.5, 12.5, 'round')

    def balc(depth):
        def f(c):
            if c.arc or c.n < 2: return
            for f_ in range(c.nf):
                for j in range(c.n // 2):
                    if (j + f_ + c.wi) % 2 == 0:
                        balcony(c.m, 2 * j * c.bwa + 0.2, (2 * j + 2) * c.bwa - 0.2, c.y0 + f_ * c.fh, depth)
        return f
    p1 = rounded_plan(11.2, 11.2, 2.8, 2)
    y1 = section(m, rng, p1, y, 18, 3.4, bw=2.9, rows=(0, 1, 2, 2, 3, 4, 5), deco=balc(1.05))
    planters(m, rng, p1, y1 + 0.05, 0.6)
    p2 = rounded_plan(8.4, 8.4, 2.6, 2, cx=0.8, cz=-1.4)
    pergola(m, 0.8, 7.0, y1 + 0.05, 6.0, 3.0, yaw=0.0)
    y2 = section(m, rng, p2, y1, 6, 3.4, bw=2.8, rows=(1, 2, 3, 4, 5), deco=balc(0.9))
    planters(m, rng, p2, y2 + 0.05, 0.5)
    p3 = rounded_plan(5.4, 5.4, 2.2, 2, cx=0.8, cz=-1.4)
    y3 = section(m, rng, p3, y2, 3, 3.4, bw=2.7, rows=(2, 4, 5, 6))
    penthouse(m, 0.8, -1.4, y3 + 0.03, 6.8, 6.8, 4.0)
    hvac(m, -2.5, 1.2, y3 + 0.03); hvac(m, 4.0, 0.6, y3 + 0.03, 1.8, 1.2, 1.0)
    dish(m, 4.2, -3.6, y3 + 0.03, yaw=40)
    bmu(m, 0.8, 2.6, y3 + 0.03, 6.0, 1.5)
    antenna(m, 0.8, -1.4, y3 + 4.3, 15.0)
    for dx, dz in ((-2.2, -3.0), (3.0, -4.0)):
        cy(m, 'frame', Q_ALU, (dx, y3 + 0.03, dz), (dx, y3 + 6.3, dz), 0.035, 0.02, seg=4)
    return m


# ---- tower B: office slab, concrete fins, sun-shelves, sky terrace colonnade, stepped sloping crown ----------------------------
def build_b():
    rng = np.random.default_rng(1002)
    m = Mesh('arch_torre_vidrio_b')
    mats(m, glass=(236, 214, 190), frame=(110, 96, 86), conc=(236, 234, 228))
    y = podium(m, rng, 12.5, 12.5, 'square')

    def shelf(depth, walls_x=True):
        def f(c):
            if abs(c.nrm[0]) > 0.7 and walls_x:
                for f_ in range(c.nf):
                    yf = c.y0 + f_ * c.fh
                    bx(c.m, 'frame', Q_ALU, -0.05, yf + c.sh - 0.02, GW, c.L + 0.05, yf + c.sh + 0.1, depth, '+z+y-y')
        return f

    def fins(depth, w=0.34):
        def f(c):
            if abs(c.nrm[1]) > 0.7:
                for i in range(1, c.n):
                    s = i * c.bwa
                    bx(c.m, 'panel', Q_CONC, s - w / 2, c.y0, GW, s + w / 2, c.ytop + 0.4, depth, '+z+x-x+y')
            shelf(0.7)(c)
        return f
    p1 = rect_plan(11.8, 11.8)
    y1 = section(m, rng, p1, y, 8, 3.6, bw=3.0, rows=(2, 3, 4, 4, 5, 6, 7), deco=shelf(0.6))
    # sky terrace: recessed double-height glass wall behind slim columns
    h_sky = 7.2
    p_in = rect_plan(9.6, 9.6)
    section(m, rng, p_in, y1, 1, h_sky, sh=0.5, bw=3.0, rows=(4, 5, 6), parapet=False, roof=False, post_r=0.3)
    pc, _ = rect_plan(11.4, 11.4)
    for i in range(4):
        A = pc[i]; B = pc[(i + 1) % 4]
        for q in range(0, 4):
            p = A + (B - A) * q / 4
            cy(m, 'frame', Q_ALU, (p[0], y1 + 0.05, p[1]), (p[0], y1 + h_sky, p[1]), 0.30, 0.30, seg=10)
    bx(m, 'panel', Q_CONC, -12.0, y1 + h_sky, -12.0, 12.0, y1 + h_sky + 0.7, 12.0, '+x-x+z-z+y-y')
    bx(m, 'frame', Q_ALU, -12.0, y1 + h_sky + 0.55, -12.0, 12.0, y1 + h_sky + 0.75, 12.0, '+x-x+z-z') if False else None
    y2 = y1 + h_sky + 0.7
    p2 = rect_plan(9.0, 11.2, cx=-2.8)
    y3 = section(m, rng, p2, y2, 16, 3.6, bw=2.7, rows=(2, 3, 4, 5, 6, 7), deco=fins(0.95))
    planters(m, rng, rect_plan(11.8, 11.8), y1 + h_sky + 0.78, 0.9, skip=())
    # stepped sloping crown
    p3 = rect_plan(6.6, 11.2, cx=-4.9)
    y4 = section(m, rng, p3, y3, 3, 3.6, bw=2.7, rows=(3, 4, 5, 6), deco=fins(0.95))
    p4 = rect_plan(4.2, 11.2, cx=-7.2)
    y5 = section(m, rng, p4, y4, 3, 3.6, bw=2.7, rows=(4, 5, 6), deco=fins(0.95))
    penthouse(m, -7.6, 0.5, y5 + 0.03, 4.4, 7.0, 4.0)
    hvac(m, -5.8, -7.4, y5 + 0.03); hvac(m, -9.4, -7.4, y5 + 0.03)
    hvac(m, -5.5, 7.6, y4 + 0.03, 2.4, 1.6, 1.4); hvac(m, -2.0, 7.2, y3 + 0.03, 2.0, 1.4, 1.1)
    bmu(m, -4.4, 0.5, y5 + 0.03, 5.0, 1.4, yaw=90)
    antenna(m, -7.6, 0.5, y5 + 4.3, 13.0)
    antenna(m, -4.2, -8.5, y5 + 0.03, 6.0)
    dish(m, -9.8, 6.5, y5 + 0.03, yaw=-30)
    return m


# ---- tower C: hotel / office, chamfered corners, diagrid bracing, leaning colonnade, tapering lit crown ------------------------
def build_c():
    rng = np.random.default_rng(1003)
    m = Mesh('arch_torre_vidrio_c')
    mats(m, glass=(205, 228, 255), frame=(150, 156, 164), conc=(226, 228, 230))
    y = podium(m, rng, 12.5, 12.5, 'lean', c=4.6)

    def diagrid(c):
        if c.n < 2: return
        mod_n = 2 if c.n % 2 == 0 else c.n
        mods = c.n // mod_n if mod_n else 1
        lev = 4 * c.fh
        k = 0
        while c.y0 + (k + 1) * lev <= c.ytop + 0.01:
            ya = c.y0 + k * lev; yb = ya + lev
            for j in range(mods):
                sa = j * mod_n * c.bwa; sb = (j + 1) * mod_n * c.bwa
                cy(c.m, 'frame', Q_ALU, (sa, ya, 0.24), (sb, yb, 0.24), 0.27, 0.27, seg=4)
                cy(c.m, 'frame', Q_ALU, (sb, ya, 0.24), (sa, yb, 0.24), 0.27, 0.27, seg=4)
            # node band at every level
            bx(c.m, 'frame', Q_BRZ, 0, yb - 0.3, GW, c.L, yb + 0.3, 0.3, '+z+y-y')
            k += 1
    p1 = chamfer_plan(11.9, 11.9, 4.2)
    y1 = section(m, rng, p1, y, 28, 3.5, bw=2.7, rows=(0, 2, 3, 4, 5, 6, 7), deco=diagrid, glass='glass')
    # set-back: terrace + second shaft
    p2 = chamfer_plan(9.2, 9.2, 4.2)
    planters(m, rng, p1, y1 + 0.05, 0.55)
    y2 = section(m, rng, p2, y1, 5, 3.5, bw=2.6, rows=(2, 3, 4, 5, 6))
    # tapering glass pyramid with frame lines and a lit ring
    pts, arc = p2
    yh = 8.5
    top = 0.45
    ctr = pts.mean(0)
    nrows = 4
    N = len(pts)
    def ring(k):
        s = 1.0 - (1.0 - top) * k / nrows
        return ctr + (pts - ctr) * s, y2 + yh * k / nrows
    for e in range(N):
        for k in range(nrows):
            ra, ya = ring(k); rb, yb = ring(k + 1)
            a0, a1 = ra[e], ra[(e + 1) % N]; b0, b1 = rb[e], rb[(e + 1) % N]
            V = lambda p, yy: (p[0], yy, p[1])
            row = int(rng.choice((2, 4, 5, 6))); c0 = int(rng.integers(0, 8))
            m.quad('glass', [V(a0, ya), V(a1, ya), V(b1, yb), V(b0, yb)], strip_uv(row, c0, 2))
        for k in range(nrows):
            ra, ya = ring(k); rb, yb = ring(k + 1)
            cy(m, 'frame', Q_ALU, (ra[e][0], ya, ra[e][1]), (rb[e][0], yb, rb[e][1]), 0.15, 0.13, seg=4)
    rt, yt = ring(nrows)
    flat(m, 'panel', rt, yt + 0.02, Q_BRZ)
    for k in range(1, nrows):
        ra, ya = ring(k)
        for e in range(N):
            cy(m, 'frame', Q_ALU, (ra[e][0], ya, ra[e][1]), (ra[(e + 1) % N][0], ya, ra[(e + 1) % N][1]), 0.1, 0.1, seg=4)
    # lit band at the base of the pyramid and at the top
    for wi, A, B, L, t, yaw, nrm, ia in edges_of(p2):
        with m.at(pos=(A[0], 0, A[1]), yaw=yaw):
            bx(m, 'lamp', Q_ALU, 0.25, y2 + 0.05, 0.02, L - 0.25, y2 + 0.45, 0.06, '+z')
    ctop = rt.mean(0)
    # crown: dark drum with louvres, spire
    penthouse(m, ctop[0], ctop[1], yt + 0.02, 4.8, 4.8, 2.6)
    bmu(m, ctop[0], ctop[1] + 1.0, yt + 2.9, 0.0001, 0.0001) if False else None
    cy(m, 'frame', Q_ALU, (ctop[0], yt + 2.9, ctop[1]), (ctop[0], yt + 9.0, ctop[1]), 0.34, 0.10, seg=8)
    cy(m, 'frame', Q_ALU, (ctop[0], yt + 9.0, ctop[1]), (ctop[0], yt + 13.0, ctop[1]), 0.10, 0.03, seg=5)
    for k, yy in enumerate((3.6, 5.2, 6.8)):
        L = 1.9 - 0.4 * k
        cy(m, 'frame', Q_ALU, (ctop[0] - L, yt + yy, ctop[1]), (ctop[0] + L, yt + yy, ctop[1]), 0.04, 0.04, seg=4)
    cy(m, 'lamp', None, (ctop[0], yt + 13.0, ctop[1]), (ctop[0], yt + 13.5, ctop[1]), 0.14, 0.1, seg=6, caps=(False, True))
    hvac(m, 2.5, 0.0, y1 + 0.05, 2.0, 1.2, 1.1)
    bmu(m, 0.0, -5.0, y2 + 0.04, 0.001, 0.001) if False else None
    return m


# ---- icon: twisting slim tower -----------------------------------------------------------------------------------------------
def build_icon():
    rng = np.random.default_rng(1004)
    m = Mesh('arch_torre_icono')
    mats(m, glass=(190, 225, 245), frame=(215, 218, 222), emi=1.25)
    y_base = podium(m, rng, 11.8, 11.8, 'round', ins=2.5)
    planters(m, rng, rect_plan(11.6, 11.6), y_base + 0.04, 0.5)
    y_top = 186.0
    nf = 46
    fh = (y_top - y_base) / nf
    C = 24
    E = 3.1           # squircle exponent
    TWIST = 135.0     # degrees over the whole height
    ph = np.arange(C + 1) * 2 * np.pi / C

    def size(t):
        s = 9.6 * (1.0 - 0.46 * t ** 1.25) * (1.0 + 0.05 * math.sin(math.pi * t))
        s *= 1.0 - 0.24 * min(1.0, max(0.0, (t - 0.90) / 0.10)) ** 1.5
        return s * 1.2, s * 0.84

    def plan_xz(y, phi, off):
        """points on the floor plate at height y (angle param phi, array), pushed out by off metres"""
        t = np.clip((y - y_base) / (y_top - y_base), 0, 1.2)
        a, b = size(t)
        th = math.radians(TWIST * (t ** 0.92))
        c, s = np.cos(phi), np.sin(phi)
        ex = 2.0 / E
        x = a * np.sign(c) * np.abs(c) ** ex; z = b * np.sign(s) * np.abs(s) ** ex
        # outward normal from the gradient of |x/a|^E + |z/b|^E
        nx = np.sign(x) * np.abs(x / a) ** (E - 1) / a; nz = np.sign(z) * np.abs(z / b) ** (E - 1) / b
        nl = np.sqrt(nx * nx + nz * nz) + 1e-9
        x = x + off * nx / nl; z = z + off * nz / nl
        ct, st = math.cos(th), math.sin(th)
        return x * ct - z * st, x * st + z * ct

    def ringpts(y, off, phi=ph):
        x, z = plan_xz(y, phi, off)
        return np.stack([x, np.full_like(x, y), z], 1)

    def strip(mat, Ra, Rb, UV):
        """smooth strip between two rings with shared vertices (C+1 columns), outward normals"""
        Cc = len(Ra)
        P = np.concatenate([Ra, Rb])
        dc = np.roll(P[:Cc], -1, 0) - np.roll(P[:Cc], 1, 0)
        dc[0] = P[1] - P[Cc - 2]; dc[-1] = dc[0]
        dr = Rb - Ra
        n1 = np.cross(dc, dr)
        rad = Ra.copy(); rad[:, 1] = 0
        sgn = np.sign((n1 * rad).sum(1)); sgn[sgn == 0] = 1
        n1 = n1 * sgn[:, None]
        # pure-horizontal strips (sill): keep upward
        N1 = _norm(n1)
        N = np.concatenate([N1, N1])
        idx = np.arange(Cc)
        T = []
        for i in range(Cc - 1):
            a, b, c2, d = i, i + 1, Cc + i + 1, Cc + i
            T += [[a, b, c2], [a, c2, d]]
        T = np.array(T)
        # fix winding against the normals
        g = np.cross(P[T[:, 1]] - P[T[:, 0]], P[T[:, 2]] - P[T[:, 0]])
        wrong = (g * N[T].sum(1)).sum(1) < 0
        T[wrong] = T[wrong][:, [0, 2, 1]]
        ok = np.linalg.norm(g, axis=1) > 1e-10
        m._emit(mat, P, N, np.asarray(UV).reshape(-1, 2), T[ok])

    ys = [y_base + f * fh for f in range(nf + 1)]
    n_lamp = 3
    for f in range(nf):
        ya = ys[f]; yb = ys[f + 1]
        sp = 0.95
        R0 = ringpts(ya, 0.0); R1 = ringpts(ya + sp, 0.26); R2 = ringpts(ya + sp, 0.0); R3 = ringpts(yb, 0.0)
        U = np.arange(C + 1) / 8.0
        row = int(rng.choice((0, 1, 2, 3, 4, 5, 6, 7, 2, 4))); c0 = int(rng.integers(0, 8))
        v0 = row / 8.0 + 0.004; v1 = (row + 1) / 8.0 - 0.004
        mat = 'lamp' if f >= nf - n_lamp else 'glass'
        UV = [[(c0 / 8.0 + U[i], v1) for i in range(C + 1)], [(c0 / 8.0 + U[i], v0) for i in range(C + 1)]]
        UV = np.concatenate([np.array(UV[0]), np.array(UV[1])])
        strip(mat, R2, R3, UV)
        u0, vv0, u1, vv1 = Q_SPAN
        us = np.linspace(u0, u1, C + 1)
        UVs = np.concatenate([np.stack([us, np.full(C + 1, vv1)], 1), np.stack([us, np.full(C + 1, (vv0 + vv1) / 2)], 1)])
        strip('panel', R0, R1, UVs)
        UVt = np.concatenate([np.stack([us, np.full(C + 1, (vv0 + vv1) / 2)], 1), np.stack([us, np.full(C + 1, (vv0 + vv1) / 2 - 0.02)], 1)])
        strip('panel', R1, R2, UVt)
    # helical ribs (every second column) as small prisms riding on the skin
    dphi = 0.02
    for j in range(0, C, 2):
        phi0 = ph[j]
        rows_l, rows_r = [], []
        for f in range(nf + 1):
            y = ys[f]
            ctr = ringpts(y, 0.36, np.array([phi0]))[0]
            lft = ringpts(y, 0.0, np.array([phi0 - dphi]))[0]
            rgt = ringpts(y, 0.0, np.array([phi0 + dphi]))[0]
            rows_l.append([lft, ctr]); rows_r.append([ctr, rgt])
        u0, vv0, u1, vv1 = Q_ALU
        UVr = np.array([[(u0, vv1 - (vv1 - vv0) * 0.01 * f), (u1, vv1 - (vv1 - vv0) * 0.01 * f)] for f in range(nf + 1)])
        for rows in (rows_l, rows_r):
            P = np.array(rows)                     # [r, 2, 3]
            Ra = P[:, 0]; Rb = P[:, 1]
            Np = len(P)
            # reuse a column-wise "strip" by treating rows as columns
            dcv = np.gradient(Ra, axis=0); dr = Rb - Ra
            nn = np.cross(dr, dcv)
            rad = Ra.copy(); rad[:, 1] = 0
            sg = np.sign((nn * rad).sum(1)); sg[sg == 0] = 1
            nn = _norm(nn * sg[:, None])
            Pf = np.concatenate([Ra, Rb]); Nf = np.concatenate([nn, nn])
            T = []
            for i in range(Np - 1):
                T += [[i, Np + i, Np + i + 1], [i, Np + i + 1, i + 1]]
            T = np.array(T)
            g = np.cross(Pf[T[:, 1]] - Pf[T[:, 0]], Pf[T[:, 2]] - Pf[T[:, 0]])
            wrong = (g * Nf[T].sum(1)).sum(1) < 0
            T[wrong] = T[wrong][:, [0, 2, 1]]
            uvf = np.concatenate([UVr[:, 0], UVr[:, 1]])
            m._emit('frame', Pf, Nf, uvf, T)
    # crown: flange plate, drum, spire
    rt = ringpts(y_top, 0.5)
    fl_o = ringpts(y_top + 0.6, 1.0)
    fl_i = ringpts(y_top, 0.5)
    uq = Q_ALU; strip('frame', fl_i, fl_o, np.tile([(uq[0] + uq[2]) / 2, (uq[1] + uq[3]) / 2], (2 * (C + 1), 1)))
    top = ringpts(y_top + 0.6, 1.0)
    pts2 = [(p[0], p[2]) for p in top[:-1]][::-1]
    flat(m, 'panel', pts2, y_top + 0.6, Q_BRZ)
    t = ringpts(y_top, 0.0, np.array([0.0]))
    cx, cz = 0.0, 0.0
    penthouse(m, cx, cz, y_top + 0.6, 3.6, 3.6, 2.4)
    cy(m, 'frame', Q_ALU, (cx, y_top + 3.0, cz), (cx, y_top + 20.0, cz), 0.5, 0.08, seg=8)
    cy(m, 'frame', Q_ALU, (cx, y_top + 20.0, cz), (cx, y_top + 30.0, cz), 0.08, 0.03, seg=5)
    for k, yy in enumerate((6.0, 9.0, 12.5)):
        L = 2.6 - 0.7 * k
        cy(m, 'frame', Q_ALU, (cx - L, y_top + yy, cz), (cx + L, y_top + yy, cz), 0.05, 0.05, seg=4)
        cy(m, 'frame', Q_ALU, (cx, y_top + yy, cz - L), (cx, y_top + yy, cz + L), 0.05, 0.05, seg=4)
    cy(m, 'lamp', None, (cx, y_top + 30.0, cz), (cx, y_top + 30.6, cz), 0.2, 0.12, seg=6, caps=(False, True))
    return m


BUILDERS = {'arch_torre_vidrio_a': build_a, 'arch_torre_vidrio_b': build_b, 'arch_torre_vidrio_c': build_c, 'arch_torre_icono': build_icon}


def build_all(outdir=MODELS):
    tt.build_tower_textures()
    out = {}
    for name, fn in BUILDERS.items():
        m = fn(); p = os.path.join(outdir, name + '.glb'); out[p] = write_glb(m, p)
        print('  %s: %d tris' % (name, m.tri_count()))
    return out


if __name__ == '__main__':
    for p, s in build_all().items(): print(p, s)
