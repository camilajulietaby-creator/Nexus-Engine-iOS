#!/usr/bin/env python3
"""Real-geometry facades for the city generator: windows are *openings* in the wall (recessed glass with reveals, sills, lintels), floors have slab bands, apartments get balconies
   with railings and AC units, curtain-wall towers get mullions; walls use tiling relief textures with normal maps (wall_*.png), the glass is a few shared materials (dark / warm / cool lit)."""
import numpy as np
from gen_city_blocks import box

WALL = {'concrete': 'wall_concrete', 'brick': 'wall_brick', 'plaster': 'wall_plaster'}
# style: wall material, bay width, window w/h, sill height, reveal depth, probability a window is lit, balconies
STYLES = {'ribbon':  dict(wall='concrete', bay=3.4, ww=2.9, wh=1.7, sill=.95, rev=.28, lit=.36, balc=0.0, band=True,  sills=False, tint=(1, 1, 1)),
          'brick':   dict(wall='brick',    bay=3.5, ww=1.5, wh=1.75, sill=.95, rev=.30, lit=.42, balc=.35, band=False, sills=True,  tint=(1, 1, 1)),
          'plaster': dict(wall='plaster',  bay=3.2, ww=1.3, wh=1.65, sill=1.0, rev=.26, lit=.36, balc=.12, band=False, sills=True,  tint=(1, 1, 1)),
          'curtain': dict(wall='concrete', bay=1.6, ww=1.45, wh=2.55, sill=.62, rev=.0,  lit=.22, balc=0.0, band=True,  sills=False, tint=(.55, .6, .66))}

def ensure_mats(g, wall, tint, key):
    base = WALL[wall]; g.mat(key, base=base+'_albedo.jpg', nrm=base+'_normal.png', mr=base+'_mr.jpg', rough=1.0, metal=1.0, color=list(tint))
    for k, kw in (('g_off', dict(color=[.025, .04, .06], rough=.04, metal=.85)), ('g_warm', dict(color=[.03, .03, .03], rough=.1, metal=.2, emissive=[1.0, .78, .46], estrength=2.4)),
                  ('g_cool', dict(color=[.03, .035, .04], rough=.1, metal=.2, emissive=[.62, .8, 1.0], estrength=2.2)), ('g_dim', dict(color=[.03, .03, .03], rough=.1, metal=.2, emissive=[1.0, .7, .4], estrength=.7)),
                  ('trim', dict(color=[.66, .65, .62], rough=.85, metal=0.0)), ('rail', dict(color=[.1, .11, .12], rough=.5, metal=.8)), ('ac', dict(color=[.82, .84, .86], rough=.5, metal=.2)),
                  ('awn0', dict(color=[.55, .1, .1], rough=.8, metal=0.0)), ('awn1', dict(color=[.1, .22, .45], rough=.8, metal=0.0)), ('awn2', dict(color=[.12, .38, .22], rough=.8, metal=0.0)), ('awn3', dict(color=[.75, .62, .18], rough=.8, metal=0.0))):
        g.mat(k, **kw)

class Face:
    def __init__(s, k, x0, z0, x1, z1, y):
        s.up = np.array([0., 1., 0.])
        if k == 0: s.o, s.u, s.n, s.L = (x0, y, z1), (1, 0, 0), (0, 0, 1), x1-x0
        elif k == 1: s.o, s.u, s.n, s.L = (x1, y, z1), (0, 0, -1), (1, 0, 0), z1-z0
        elif k == 2: s.o, s.u, s.n, s.L = (x1, y, z0), (-1, 0, 0), (0, 0, -1), x1-x0
        else: s.o, s.u, s.n, s.L = (x0, y, z0), (0, 0, 1), (-1, 0, 0), z1-z0
        s.o, s.u, s.n = np.array(s.o, float), np.array(s.u, float), np.array(s.n, float)
    def P(s, c, t, d=0.0): return s.o+s.u*c+s.up*t+s.n*d
    def aabb(s, c0, c1, t0, t1, d0, d1):
        pts = [s.P(c, t, d) for c in (c0, c1) for t in (t0, t1) for d in (d0, d1)]; a = np.array(pts); return a.min(0), a.max(0)

def pbox(g, key, lo, hi, scale=2.0):
    x0, y0, z0 = lo; x1, y1, z1 = hi
    box(g, key, x0, y0, z0, x1, y1, z1, lambda f, a, b: (a/scale, b/scale), top=(key, lambda x, z: (x/scale, z/scale)))
    g.quad(key, [(x0, y0, z0), (x1, y0, z0), (x1, y0, z1), (x0, y0, z1)], [(x0/scale, z0/scale), (x1/scale, z0/scale), (x1/scale, z1/scale), (x0/scale, z1/scale)])
def fbox(g, key, F, c0, c1, t0, t1, d0, d1): lo, hi = F.aabb(c0, c1, t0, t1, d0, d1); pbox(g, key, lo, hi)

def building(g, r, x0, z0, x1, z1, y0, floors, style, fh=3.5, tint=None):
    """upper floors of one building: walls with window openings, glass, trim, balconies; returns the roof height"""
    S = STYLES[style]; tint = tint if tint is not None else S['tint']; key = 'wall_%s_%d' % (S['wall'], abs(hash(tuple(round(t, 2) for t in tint))) % 997)
    ensure_mats(g, S['wall'], tint, key); ou, ov = r.random()*4, r.random()*4; top = floors*fh
    wq = lambda F, ca, cb, ta, tb: g.quad(key, [F.P(ca, ta), F.P(cb, ta), F.P(cb, tb), F.P(ca, tb)], [((ca+ou)/4, (ta+ov)/4), ((cb+ou)/4, (ta+ov)/4), ((cb+ou)/4, (tb+ov)/4), ((ca+ou)/4, (tb+ov)/4)])
    hero_face = int(r.integers(4))                                                                       # one real balcony per building, on a random face
    for k in range(4):
        F = Face(k, x0, z0, x1, z1, y0); nb = max(1, int(round(F.L/S['bay']))); bw = F.L/nb
        hero = set()                                                                                       # a couple of real (Meshy) balconies on the lower floors, where the player sees them up close
        if S['balc'] > 0 and floors >= 3 and k == hero_face:
            for _ in range(1): hero.add((int(r.integers(1, min(3, floors))), int(r.integers(0, nb))))
        ww, wh, sill, rv = S['ww'], S['wh'], S['sill'], S['rev']; ww = min(ww, bw-.5)
        # spandrel bands (the strip between window rows, the floor slab line) + base strip + top strip, full width
        wins = [(j*fh+sill, j*fh+sill+wh) for j in range(floors)]
        edges = [0.0]+[v for w in wins for v in w]+[top]
        for a, b in zip(edges[0::2], edges[1::2]):                                                         # wall bands: [0,w0.t0], [w0.t1,w1.t0] ... [wN.t1, top]
            if b-a > 1e-4: wq(F, 0, F.L, a, b)
        for j, (t0, t1) in enumerate(wins):
            for i in range(nb+1):                                                                          # piers between windows (the first/last are half piers that meet at the corner)
                ca = 0.0 if i == 0 else i*bw-(bw-ww)/2.0; cb = F.L if i == nb else i*bw+(bw-ww)/2.0
                if cb-ca > 1e-4: wq(F, ca, cb, t0, t1)
            for i in range(nb):
                c0 = i*bw+(bw-ww)/2.0; c1 = c0+ww; lit = r.random() < S['lit']
                gk = 'g_off' if not lit else ('g_warm' if r.random() < .6 else ('g_cool' if r.random() < .5 else 'g_dim'))
                if style == 'curtain' and r.random() < .5: gk = 'g_off'
                if rv > 0:                                                                                 # real opening: reveals on 4 sides, glass set back
                    ru = lambda c, t: ((c+ou)/4, (t+ov)/4)
                    g.quad(key, [F.P(c0, t0, 0), F.P(c0, t0, -rv), F.P(c0, t1, -rv), F.P(c0, t1, 0)], [ru(0, t0), ru(rv, t0), ru(rv, t1), ru(0, t1)])
                    g.quad(key, [F.P(c1, t0, -rv), F.P(c1, t0, 0), F.P(c1, t1, 0), F.P(c1, t1, -rv)], [ru(rv, t0), ru(0, t0), ru(0, t1), ru(rv, t1)])
                    g.quad(key, [F.P(c0, t0, 0), F.P(c1, t0, 0), F.P(c1, t0, -rv), F.P(c0, t0, -rv)], [ru(c0, 0), ru(c1, 0), ru(c1, rv), ru(c0, rv)])
                    g.quad(key, [F.P(c0, t1, -rv), F.P(c1, t1, -rv), F.P(c1, t1, 0), F.P(c0, t1, 0)], [ru(c0, rv), ru(c1, rv), ru(c1, 0), ru(c0, 0)])
                g.quad(gk, [F.P(c0, t0, -rv), F.P(c1, t0, -rv), F.P(c1, t1, -rv), F.P(c0, t1, -rv)], [(0, 0)]*4)
                if S['sills']: fbox(g, 'trim', F, c0-.12, c1+.12, t0-.1, t0+.02, 0, .2); fbox(g, 'trim', F, c0-.1, c1+.1, t1, t1+.12, 0, .1)   # sill + lintel
                if (j, i) in hero:
                    import modules as MD; cm = (c0+c1)/2; sxz = (ww+.6)/MD.size('balcony')[0]; depth = MD.size('balcony')[2]*sxz
                    MD.add_module(g, 'balcony', F.P(cm, t0-.55, 0), (-F.n[0], -F.n[2]), (sxz, 1.05, sxz), back=depth/2)
                elif S['balc'] > 0 and j >= 1 and r.random() < S['balc'] and ww > 1.2:                                   # balcony: slab, front rail, side rails, sometimes an AC unit
                    fbox(g, 'trim', F, c0-.25, c1+.25, t0-.55, t0-.35, 0, 1.15); fbox(g, 'rail', F, c0-.25, c1+.25, t0-.35, t0+.55, 1.07, 1.15)
                    fbox(g, 'rail', F, c0-.25, c0-.17, t0-.35, t0+.55, 0, 1.15); fbox(g, 'rail', F, c1+.17, c1+.25, t0-.35, t0+.55, 0, 1.15)
                    if r.random() < .3: fbox(g, 'ac', F, c0, c0+.8, t0-.35, t0+.25, .15, .75)
        if S['band']:                                                                                      # slab line: a projecting band at every floor
            for j in range(1, floors+1): fbox(g, 'trim', F, 0, F.L, j*fh-.3, j*fh+.05, 0, .22 if style != 'curtain' else .1)
        if style == 'curtain':                                                                             # tall mullions between bays
            for i in range(nb+1): fbox(g, 'rail', F, max(0.0, i*bw-.06), min(F.L, i*bw+.06), 0, top, 0, .14)
    g.quad('concrete', [(x0, y0+top, z1), (x1, y0+top, z1), (x1, y0+top, z0), (x0, y0+top, z0)], [(x0/4, z1/4), (x1/4, z1/4), (x1/4, z0/4), (x0/4, z0/4)])      # roof deck
    return y0+top

def awnings(g, r, x0, z0, x1, z1, y0, gh):
    """flat awnings over the shopfronts on the four sides"""
    for k in range(4):
        F = Face(k, x0, z0, x1, z1, y0); n = max(1, int(round(F.L/4.5))); w = F.L/n
        for i in range(n): fbox(g, 'awn%d' % ((i+k+int(r.integers(4))) % 4), F, i*w+.2, (i+1)*w-.2, gh-1.25+k*.004, gh-1.1+k*.004, 0, 1.0)   # k*4 mm: awnings of two faces overlap at the corners, equal heights z-fought
        if F.L >= 12:                                                                                    # hanging-sign anchors (the editor adds a bracket + a swinging Chinese sign here)
            if not hasattr(g, 'signs'): g.signs = []
            sr = np.random.default_rng(int(x0*131+z0*71+k*17+F.L*7))                                      # own generator: the block geometry stays exactly as before
            for c in ((.2+.15*sr.random())*F.L, (.65+.15*sr.random())*F.L)[:1 if F.L < 20 else 2]:
                p = F.P(c, gh+2.2, 0); g.signs.append(dict(pos=[round(float(p[0]), 3), round(float(p[1]), 3), round(float(p[2]), 3)], yaw=round(float(np.degrees(np.arctan2(F.n[0], F.n[2]))), 1), variant=int(sr.integers(8))))

def hero_shopfront(g, r, x0, z0, x1, z1, y0, gh):
    """one real (Meshy) shopfront module, 4.5 m wide, in the middle of the +z face of a wide enough building"""
    import modules as MD; F = Face(0, x0, z0, x1, z1, y0)
    if F.L < 20: return
    sx = 4.5/MD.size('shop')[0]; sy = (gh-.05)/MD.size('shop')[1]; sz = sx
    MD.add_module(g, 'shop', F.P(F.L*(.35+.3*r.random()), 0, 0), (F.n[0], F.n[2]), (sx, sy, sz), back=-MD.size('shop')[2]*sz/2+.15)
