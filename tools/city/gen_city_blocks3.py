#!/usr/bin/env python3
"""Block k: 'Cafe refugio' (Ghoul Ward safe zone). 45 m tile like the other blocks; walk-in cafe with a real interior: wood floor, cream walls with dark-red wainscot, green chairs,
   round tables + stools, pendant lamps + ceiling fans, counter with back shelves, back room with barrels/jars, stairs to a flat upper floor. Own design (inspired by the reference notes, not a copy).
   Output: assets/models/city/block_k.glb + .lights.json + .signs.json. Needs numpy + gen_city_textures output."""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_city_blocks import Glb, box, base_tile, write_glb, OUT
from gen_city_blocks2 import colmat, glowmat, cyl, gable, T4, M2, Z2, facmat
Z0 = lambda a, b: (0, 0)

def wall(g, mk, axis, c, t, a0, a1, y0, y1, holes):
    """wall slab of thickness t; axis 'x' = runs along x at z in [c, c+t]; holes = [(h0, h1, ys, ye)] along-axis openings (open, no glass)."""
    def B(s0, s1, ya, yb):
        if s1-s0 < 1e-3 or yb-ya < 1e-3: return
        if axis == 'x': box(g, mk, s0, ya, c, s1, yb, c+t, M2, top=(mk, lambda a, b: (0, 0)))
        else: box(g, mk, c, ya, s0, c+t, yb, s1, M2, top=(mk, lambda a, b: (0, 0)))
    cur = a0
    for (h0, h1, ys, ye) in sorted(holes):
        B(cur, h0, y0, y1); B(h0, h1, y0, ys); B(h0, h1, ye, y1); cur = h1
    B(cur, a1, y0, y1)

def chair(g, x, z, y, yaw_dir):
    """green chair; yaw_dir = direction the back is on: 0:+z 1:-z 2:+x 3:-x"""
    box(g, 'chair', x-.22, y+.42, z-.22, x+.22, y+.47, z+.22, M2, top=('chair', Z0))
    for dx in (-.2, .2):
        for dz in (-.2, .2): box(g, 'darkwood', x+dx-.025, y, z+dz-.025, x+dx+.025, y+.42, z+dz+.025, M2)
    b = [(x-.22, y+.47, z+.2, x+.22, y+.95, z+.24), (x-.22, y+.47, z-.24, x+.22, y+.95, z-.2), (x+.2, y+.47, z-.22, x+.24, y+.95, z+.22), (x-.24, y+.47, z-.22, x-.2, y+.95, z+.22)][yaw_dir]
    box(g, 'chair', *b, M2, top=('chair', Z0))

def table(g, cx, cz, y, chairs=(0, 1, 2, 3)):
    cyl(g, 'darkwood', cx, cz, .5, y+.72, y+.77, 14, top='darkwood'); cyl(g, 'darkwood', cx, cz, .06, y, y+.72, 8)
    for k in chairs:
        dx, dz = [(0, .85), (0, -.85), (.85, 0), (-.85, 0)][k]; chair(g, cx+dx, cz+dz, y, k)

def build_k(seed):
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'cream', [.86, .8, .66], .8); colmat(g, 'wainscot', [.36, .06, .06], .6); colmat(g, 'floor', [.5, .31, .17], .55); colmat(g, 'darkwood', [.2, .12, .08], .6)
    colmat(g, 'chair', [.12, .38, .2], .7); colmat(g, 'ceil', [.9, .88, .8], .9); colmat(g, 'roofk', [.28, .12, .1], .7); colmat(g, 'brass', [.7, .55, .2], .35, .8)
    colmat(g, 'counter', [.3, .17, .1], .5); colmat(g, 'jar', [.55, .7, .6], .3); colmat(g, 'barrel', [.4, .26, .14], .7); colmat(g, 'awning', [.1, .38, .22], .8)
    colmat(g, 'frame', [.15, .1, .07], .6); colmat(g, 'plant', [.12, .4, .15], .8); colmat(g, 'metal', [.2, .2, .22], .4, .8)
    glowmat(g, 'lamp', [1.0, .78, .45], 6.0); glowmat(g, 'signk', [.35, 1.0, .6], 4.0)
    x0, z0, x1, z1 = 10.0, 10.0, 36.0, 34.0; hf = 4.2; hu = 3.0; y = H; t = .3       # ground floor 4.2 m, upper floor 3 m; front (street) side = +z
    box(g, 'floor', x0+.02, y, z0+.02, x1-.02, y+.08, z1-.02, M2, top=('floor', lambda x, z: (x/1.2, z/1.2)))                                       # interior wood floor
    # ---- shell with openings
    door = (21.5, 24.0, y, y+2.6)
    wall(g, 'cream', 'x', z1-t, t, x0, x1, y, y+hf, [door, (12.5, 18.5, y+.9, y+2.8), (27.0, 33.0, y+.9, y+2.8)])                     # front: door + two big windows
    wall(g, 'cream', 'x', z0, t, x0, x1, y, y+hf, [(27.0, 31.0, y+1.1, y+2.6)])                                                     # back
    wall(g, 'cream', 'z', x0, t, z0, z1, y, y+hf, [(14.0, 18.0, y+1.0, y+2.7), (24.0, 28.0, y+1.0, y+2.7)])                           # west
    wall(g, 'cream', 'z', x1-t, t, z0, z1, y, y+hf, [(14.0, 18.0, y+1.0, y+2.7), (24.0, 28.0, y+1.0, y+2.7)])                        # east
    # inner wainscot (dark red to 1.1 m) on the four walls, interrupted at openings where it would block
    for (ax, c, a0, a1, hs) in (('x', z1-t-.05, x0+t, x1-t, [(21.5, 24.0), (12.5, 18.5), (27.0, 33.0)]), ('x', z0+t, x0+t, x1-t, []), ('z', x0+t, z0+t, z1-t, [(14.0, 18.0), (24.0, 28.0)]), ('z', x1-t-.05, z0+t, z1-t, [(14.0, 18.0), (24.0, 28.0)])):
        cur = a0
        for (h0, h1) in sorted(hs):
            if h0 > cur: (box(g, 'wainscot', cur, y+.08, c, h0, y+1.1, c+.05, M2) if ax == 'x' else box(g, 'wainscot', c, y+.08, cur, c+.05, y+1.1, h0, M2))
            cur = max(cur, h1)
        if a1 > cur: (box(g, 'wainscot', cur, y+.08, c, a1, y+1.1, c+.05, M2) if ax == 'x' else box(g, 'wainscot', c, y+.08, cur, c+.05, y+1.1, a1, M2))
    for (wx0, wx1) in ((12.5, 18.5), (27.0, 33.0)):                                                                                 # window frames + sill
        box(g, 'frame', wx0-.1, y+.8, z1-t-.02, wx1+.1, y+.9, z1+.1, M2); box(g, 'frame', wx0-.1, y+2.8, z1-t-.02, wx1+.1, y+2.9, z1+.1, M2)
        for mx in np.linspace(wx0, wx1, 4): box(g, 'frame', mx-.04, y+.9, z1-t, mx+.04, y+2.8, z1-t+.08, M2)
    # ---- ceiling slab (hole for the stairs) + upper floor as plain slab, flat roof with parapet
    sx0, sx1, sz0, sz1 = 31.0, 35.0, 14.0, 21.0                                                                                      # stairwell (east back corner)
    yc = y+hf
    box(g, 'ceil', x0, yc, z0, x1, yc+.3, sz0, M2, top=('floor', lambda x, z: (x/2, z/2))); box(g, 'ceil', x0, yc, sz1, x1, yc+.3, z1, M2, top=('floor', lambda x, z: (x/2, z/2)))
    box(g, 'ceil', x0, yc, sz0, sx0, yc+.3, sz1, M2, top=('floor', lambda x, z: (x/2, z/2))); box(g, 'ceil', sx1, yc, sz0, x1, yc+.3, sz1, M2, top=('floor', lambda x, z: (x/2, z/2)))
    yu = yc+.3
    for (ax0, az0, ax1, az1, hs) in ((x0, z1-t, x1, z1, [(15.0, 18.0, yu+.9, yu+2.2), (27.0, 30.0, yu+.9, yu+2.2)]),):                  # upper floor: cream walls, a few windows
        wall(g, 'cream', 'x', az0, t, ax0, ax1, yu, yu+hu, hs)
    wall(g, 'cream', 'x', z0, t, x0, x1, yu, yu+hu, []); wall(g, 'cream', 'z', x0, t, z0, z1, yu, yu+hu, [(16.0, 19.0, yu+.9, yu+2.2)]); wall(g, 'cream', 'z', x1-t, t, z0, z1, yu, yu+hu, [(16.0, 19.0, yu+.9, yu+2.2)])
    box(g, 'ceil', x0, yu+hu, z0, x1, yu+hu+.3, z1, M2, top=('roofk', lambda x, z: (x/3, z/3)))                                       # roof slab
    for (px0, pz0, px1, pz1) in ((x0, z0, x1, z0+.25), (x0, z1-.25, x1, z1), (x0, z0, x0+.25, z1), (x1-.25, z0, x1, z1)): box(g, 'concrete', px0, yu+hu+.3, pz0, px1, yu+hu+1.0, pz1, T4)
    UF = lambda x, z: (x/1.2, z/1.2)                                                                                                  # upper room floor (empty loft); it must NOT cover the stairwell or the stairs run into its underside
    box(g, 'floor', x0+t, yu, z0+t, x1-t, yu+.05, sz0, M2, top=('floor', UF)); box(g, 'floor', x0+t, yu, sz1, x1-t, yu+.05, z1-t, M2, top=('floor', UF))
    box(g, 'floor', x0+t, yu, sz0, sx0, yu+.05, sz1, M2, top=('floor', UF)); box(g, 'floor', sx1, yu, sz0, x1-t, yu+.05, sz1, M2, top=('floor', UF))
    # ---- stairs: 18 steps rising along -z... from z=21 (bottom, y) to z=14 (top, yc+.3)
    n = 18; rise = (hf+.3)/n; run = (sz1-sz0)/n
    for k in range(n): box(g, 'darkwood', sx0, y, sz1-(k+1)*run, sx1, y+(k+1)*rise, sz1-k*run, M2, top=('darkwood', Z0))
    box(g, 'darkwood', sx0, y+.08, sz1-.04, sx0+.08, y+1.0, sz1, M2)
    # ---- counter + back shelves (west side, near back wall) and back room partition
    box(g, 'counter', 12.0, y+.08, 17.0, 13.2, y+1.1, 27.0, M2, top=('darkwood', Z0)); box(g, 'counter', 12.0, y+.08, 17.8, 20.0, y+1.1, 19.0, M2, top=('darkwood', Z0))
    box(g, 'brass', 12.0, y+1.1, 17.0, 12.1, y+1.16, 27.0, M2)
    for sy_ in (1.4, 2.0, 2.6):                                                                                                      # shelves along the back wall behind the counter
        box(g, 'darkwood', x0+t, y+sy_, 11.5, x0+t+.35, y+sy_+.05, 15.8, M2, top=('darkwood', Z0))
        for jz in np.arange(11.8, 15.8, .45): cyl(g, 'jar', x0+t+.18, jz, .12, y+sy_+.05, y+sy_+.32, 8, top='jar')
    box(g, 'metal', 13.4, y+1.1, 20.0, 13.9, y+1.5, 20.5, M2); cyl(g, 'brass', 13.1, 22.5, .22, y+1.1, y+1.35, 10, top='brass')       # espresso machine + kettle
    box(g, 'cream', x0+t, y+.08, 16.0, 17.0, y+hf, 16.2, M2); box(g, 'cream', 18.8, y+.08, z0+t, 19.0, y+hf, 16.2, M2)                  # back room: partition with a door gap (x 17..18.8)
    for (bx, bz) in ((16.0, 11.6), (17.6, 11.6), (16.8, 13.5)): cyl(g, 'barrel', bx, bz, .42, y+.08, y+1.0, 10, top='barrel')       # back room barrels (reference: barrels + jars)
    # ---- dining: round tables with stools / chairs, pendant lamps, fans
    for (tx, tz, cs) in ((16.0, 27.0, (0, 1, 2, 3)), (22.5, 29.5, (1, 2, 3)), (29.0, 28.5, (0, 1, 2, 3)), (26.0, 23.0, (0, 1, 2, 3)), (20.0, 23.0, (0, 1, 3))): table(g, tx, tz, y+.08, cs)
    for (px, pz) in ((16.0, 27.0), (22.5, 29.5), (29.0, 28.5), (26.0, 23.0), (20.0, 23.0)):
        cyl(g, 'frame', px, pz, .015, y+3.0, yc, 4); cyl(g, 'lamp', px, pz, .22, y+2.75, y+3.0, 10, top='lamp')
        if (px, pz) in ((16.0, 27.0), (29.0, 28.5), (22.5, 29.5)): g.lights.append(dict(pos=[px, y+2.6, pz], color=[1.0, .78, .5], intensity=30.0, range=9.0, kind='lamp'))   # 3 real lights (budget), the rest only glow
    for (fx, fz) in ((22.0, 25.0), (29.0, 26.0)):                                                                                    # ceiling fans
        cyl(g, 'frame', fx, fz, .04, yc-.5, yc, 6)
        for a in (0, 1.5708, 3.1416, 4.7124): box(g, 'darkwood', fx+np.cos(a)*.1-(.55 if abs(np.cos(a)) > .5 else .08), yc-.52, fz+np.sin(a)*.1-(.55 if abs(np.sin(a)) > .5 else .08), fx+np.cos(a)*.1+(.55 if abs(np.cos(a)) > .5 else .08), yc-.5, fz+np.sin(a)*.1+(.55 if abs(np.sin(a)) > .5 else .08), M2)
    for (px, pz) in ((11.2, 34.0-.9), (35.0, 34.0-.9)): cyl(g, 'barrel', px, pz, .3, y+.08, y+.5, 8); cyl(g, 'plant', px, pz, .38, y+.5, y+1.3, 8, top='plant')   # potted plants by the door
    g.lights.append(dict(pos=[16.0, y+2.2, 14.0], color=[1.0, .85, .6], intensity=22.0, range=8.0, kind='lamp'))
    g.lights.append(dict(pos=[22.5, yu+2.3, 22.5], color=[1.0, .85, .62], intensity=26.0, range=10.0, kind='lamp'))                  # the upper floor had no light of its own                    # warm light behind the counter
    # ---- exterior: awning over the door, sign board, bench by the window, pavement planters
    box(g, 'awning', 10.0, y+3.0, z1, x1, y+3.5, z1+1.6, M2, top=('awning', Z0))
    g.lights.append(dict(pos=[23.0, y+3.2, z1+1.2], color=[.55, 1.0, .7], intensity=34.0, range=11.0, kind='neon'))
    box(g, 'darkwood', 12.5, H, z1+.7, 18.0, H+.45, z1+1.2, M2, top=('darkwood', Z0)); box(g, 'darkwood', 12.5, H+.45, z1+.9, 18.0, H+.95, z1+1.0, M2)
    cyl(g, 'concrete', 8.5, 37.0, .5, H, H+.5, 10, top='concrete'); cyl(g, 'plant', 8.5, 37.0, .45, H+.5, H+1.3, 8, top='plant')
    # ================= Anteiku details (sign, glass, curtains, window boxes, interior props, loft furniture) =================
    g.mat('asign', base='anteiku_sign_albedo.jpg', em='anteiku_sign_emissive.jpg', rough=.6, metal=0.0, emissive=[1, 1, 1], estrength=3.5); g.mat('amenu', base='anteiku_menu_albedo.jpg', rough=.9, metal=0.0)
    colmat(g, 'glass', [.72, .86, .94], .05, 0.0, alpha=.16); colmat(g, 'curtain', [.78, .72, .58], .9); colmat(g, 'rug', [.36, .09, .09], .95); colmat(g, 'art1', [.2, .42, .58], .8); colmat(g, 'art2', [.72, .42, .2], .8)
    colmat(g, 'art3', [.3, .52, .34], .8); colmat(g, 'pastry', [.8, .55, .28], .7); colmat(g, 'book1', [.5, .15, .15], .8); colmat(g, 'book2', [.15, .3, .5], .8); colmat(g, 'book3', [.75, .65, .3], .8); colmat(g, 'sofa', [.42, .2, .16], .85)
    colmat(g, 'clockface', [.92, .9, .84], .5); colmat(g, 'cup', [.94, .93, .9], .35); colmat(g, 'coffee', [.16, .09, .05], .3)
    def qz(key, x0_, x1_, ya, yb, z, face=1, u0=0.0, u1=1.0):                                  # vertical quad on a z=const plane
        P = [(x0_, ya, z), (x1_, ya, z), (x1_, yb, z), (x0_, yb, z)]; P = P if face > 0 else [(x1_, ya, z), (x0_, ya, z), (x0_, yb, z), (x1_, yb, z)]; g.quad(key, P, [(u0, 1), (u1, 1), (u1, 0), (u0, 0)] if face > 0 else [(u1, 1), (u0, 1), (u0, 0), (u1, 0)])
    def qx(key, za, zb, ya, yb, x, face=1, u0=0.0, u1=1.0):                                    # vertical quad on an x=const plane
        P = [(x, ya, zb), (x, ya, za), (x, yb, za), (x, yb, zb)]; P = P if face > 0 else [(x, ya, za), (x, ya, zb), (x, yb, zb), (x, yb, za)]; g.quad(key, P, [(u0, 1), (u1, 1), (u1, 0), (u0, 0)])
    # front sign board (above the awning) + blade sign at the east corner
    box(g, 'darkwood', 18.2, y+3.5, z1+1.45, 27.8, y+5.45, z1+1.6, M2); qz('asign', 18.35, 27.65, y+3.65, y+5.3, z1+1.605)
    for bx in (19.0, 27.0): box(g, 'metal', bx-.05, y+3.5, z1+1.0, bx+.05, y+3.7, z1+1.45, M2)                                         # brackets to the awning
    box(g, 'metal', x1+.35, y+4.2, z1, x1+.4, y+4.25, z1+1.9, M2); box(g, 'metal', x1+.3, y+4.2, z1, x1+.45, y+4.3, z1+.06, M2)         # blade arm
    qx('asign', z1+.1, z1+1.7, y+3.1, y+4.15, x1+.37, +1, 0.01, .33); qx('asign', z1+.1, z1+1.7, y+3.1, y+4.15, x1+.37, -1, 0.01, .33)
    # glass in every window opening (ground floor + loft)
    for (wx0, wx1) in ((12.5, 18.5), (27.0, 33.0)): qz('glass', wx0, wx1, y+.9, y+2.8, z1-t/2)
    qx('glass', 14.0, 18.0, y+1.0, y+2.7, x0+t/2); qx('glass', 24.0, 28.0, y+1.0, y+2.7, x0+t/2); qx('glass', 14.0, 18.0, y+1.0, y+2.7, x1-t/2); qx('glass', 24.0, 28.0, y+1.0, y+2.7, x1-t/2); qz('glass', 27.0, 31.0, y+1.1, y+2.6, z0+t/2)
    qz('glass', 15.0, 18.0, yu+.9, yu+2.2, z1-t/2); qz('glass', 27.0, 30.0, yu+.9, yu+2.2, z1-t/2); qx('glass', 16.0, 19.0, yu+.9, yu+2.2, x0+t/2); qx('glass', 16.0, 19.0, yu+.9, yu+2.2, x1-t/2)
    # window boxes with flowers under the front windows, curtains + valance inside
    for (wx0, wx1) in ((12.5, 18.5), (27.0, 33.0)):
        box(g, 'darkwood', wx0, y+.45, z1, wx1, y+.85, z1+.4, M2, top=('coffee', Z0))
        for fx in np.arange(wx0+.3, wx1, .5): cyl(g, 'plant', fx, z1+.2, .13, y+.85, y+1.1, 6, top='plant'); cyl(g, 'awning' if int(fx*2) % 2 else 'pastry', fx, z1+.2, .07, y+1.1, y+1.2, 6, top='pastry')
        box(g, 'curtain', wx0, y+2.55, z1-t-.28, wx1, y+2.8, z1-t-.05, M2); box(g, 'curtain', wx0, y+1.0, z1-t-.22, wx0+.7, y+2.55, z1-t-.05, M2); box(g, 'curtain', wx1-.7, y+1.0, z1-t-.22, wx1, y+2.55, z1-t-.05, M2)
    # menu chalkboard on the back wall, framed pictures on the east wall, wall clock over the door, coat rack
    box(g, 'frame', 21.0, y+1.2, z0+t, 22.5, y+2.7, z0+t+.05, M2); qz('amenu', 21.05, 22.45, y+1.25, y+2.65, z0+t+.056)
    for (pz, cm) in ((19.0, 'art1'), (21.2, 'art2'), (23.2, 'art3')):
        box(g, 'frame', x1-t-.06, y+1.6, pz, x1-t, y+2.5, pz+1.4, M2); qx(cm, pz+.1, pz+1.3, y+1.7, y+2.4, x1-t-.065, -1)
    box(g, 'frame', 22.45, y+3.0, z1-t-.08, 23.05, y+3.6, z1-t-.02, M2); box(g, 'clockface', 22.5, y+3.05, z1-t-.1, 23.0, y+3.55, z1-t-.08, M2); box(g, 'metal', 22.74, y+3.3, z1-t-.11, 22.76, y+3.5, z1-t-.1, M2); box(g, 'metal', 22.74, y+3.29, z1-t-.11, 22.9, y+3.31, z1-t-.1, M2)
    cyl(g, 'metal', 25.2, 32.9, .03, y+.08, y+1.9, 6); cyl(g, 'metal', 25.2, 32.9, .22, y+.08, y+.12, 8, top='metal')
    for (hx, hz) in ((.12, 0), (-.12, 0), (0, .12), (0, -.12)): box(g, 'metal', 25.2+hx-.015, y+1.8, 32.9+hz-.015, 25.2+hx+.015, y+1.9, 32.9+hz+.015, M2)
    # counter props: pastry display case (glass), cash register; a rug in the dining room; cups on the tables
    box(g, 'darkwood', 14.0, y+1.1, 18.0, 16.6, y+1.14, 18.8, M2); box(g, 'glass', 14.0, y+1.14, 18.0, 16.6, y+1.55, 18.8, M2)
    for k in range(6): cyl(g, 'pastry', 14.3+k*.4, 18.4, .1, y+1.14, y+1.24, 8, top='pastry')
    box(g, 'metal', 18.0, y+1.1, 18.2, 18.8, y+1.3, 18.8, M2); box(g, 'metal', 18.2, y+1.3, 18.45, 18.6, y+1.55, 18.5, M2)
    box(g, 'rug', 18.0, y+.08, 24.5, 27.5, y+.095, 32.0, M2, top=('rug', Z0))
    for (tx, tz) in ((16.0, 27.0), (22.5, 29.5), (29.0, 28.5), (26.0, 23.0), (20.0, 23.0)): cyl(g, 'cup', tx+.15, tz+.1, .05, y+.77, y+.83, 8, top='coffee'); cyl(g, 'cup', tx-.2, tz-.12, .05, y+.77, y+.83, 8, top='coffee')
    # bookshelf in the back-east corner with books, potted plant on the counter, hanging plants
    box(g, 'darkwood', 33.0, y+.08, z0+t, 35.5, y+2.4, z0+t+.4, M2)
    for sy_ in (.6, 1.2, 1.8):
        box(g, 'darkwood', 33.0, y+sy_, z0+t, 35.5, y+sy_+.04, z0+t+.42, M2)
        for k, bxx in enumerate(np.arange(33.1, 35.4, .13)): box(g, ('book1', 'book2', 'book3')[(k+int(sy_*5)) % 3], bxx, y+sy_+.04, z0+t+.05, bxx+.1, y+sy_+.04+.28+.04*(k % 3), z0+t+.35, M2)
    cyl(g, 'barrel', 19.4, 21.0, .2, y+1.1, y+1.25, 8); cyl(g, 'plant', 19.4, 21.0, .26, y+1.25, y+1.75, 8, top='plant')
    for (hx, hz) in ((12.0, 31.0), (34.0, 31.0), (34.0, 25.0)): cyl(g, 'frame', hx, hz, .012, y+3.3, yc, 4); cyl(g, 'barrel', hx, hz, .16, y+3.1, y+3.3, 8); cyl(g, 'plant', hx, hz, .3, y+2.6, y+3.1, 8, top='plant')
    # loft furniture (keep x 28..36 / z 10..14 clear: that is where the stairs come out)
    box(g, 'sofa', 11.0, yu+.05, 13.0, 13.6, yu+.5, 14.2, M2, top=('sofa', Z0)); box(g, 'sofa', 11.0, yu+.5, 12.7, 13.6, yu+1.05, 13.0, M2); box(g, 'darkwood', 11.6, yu+.05, 15.0, 13.0, yu+.4, 16.0, M2, top=('darkwood', Z0))
    box(g, 'rug', 10.8, yu+.05, 14.4, 14.0, yu+.065, 17.4, M2, top=('rug', Z0)); box(g, 'darkwood', 20.0, yu+.05, 10.4, 25.0, yu+.45, 12.2, M2, top=('cream', Z0)); box(g, 'cream', 20.0, yu+.45, 10.4, 25.0, yu+.7, 12.2, M2); box(g, 'darkwood', 20.0, yu+.05, 10.4, 25.0, yu+1.0, 10.55, M2)
    box(g, 'darkwood', 15.0, yu+.05, 10.4, 17.5, yu+2.2, 11.0, M2); box(g, 'darkwood', 27.0, yu+.05, 22.0, 28.0, yu+.8, 24.0, M2, top=('darkwood', Z0))
    g.signs = []                                                                                                                     # hanging signs come from the editor's sign tables, none needed here
    return g

def build_l(seed):                                                  # twin glass skyscrapers on a shared podium, joined by a sky bridge
    from gen_city_blocks2 import shopmat, rooftop
    import gen_city_facades as FA
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g); shopmat(g); g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0)
    colmat(g, 'metal', [.18, .19, .21], .45, .8); colmat(g, 'bridge', [.5, .62, .7], .2, .6)
    gh = 5.0; y = H
    box(g, 'shop', 9, y, 9, 36, y+gh, 36, lambda f, a, b: (a/18.0, (b-y)/gh)); box(g, 'concrete', 8.85, y+gh-.25, 8.85, 36.15, y+gh+.05, 36.15, T4)
    y += gh
    towers = [(11, 11, 21, 21, 22, (.45, .55, .68)), (25, 22, 34, 33, 31, (.5, .62, .62))]                       # (x0,z0,x1,z1,floors,tint)
    tops = []
    for (x0, z0, x1, z1, fl, tint) in towers:
        top = FA.building(g, r, x0, z0, x1, z1, y, fl, 'curtain', tint=tint); tops.append(top)
        for (px0, pz0, px1, pz1) in ((x0, z0, x1, z0+.25), (x0, z1-.25, x1, z1), (x0, z0, x0+.25, z1), (x1-.25, z0, x1, z1)): box(g, 'concrete', px0, top, pz0, px1, top+1.0, pz1, T4)
        rooftop(g, r, x0, z0, x1, z1, top+1.0, 2, True)
    yb = y+12*3.5                                                                                                   # sky bridge between the towers at storey 12 (x 21..25, z ~ 21..22 region)
    box(g, 'bridge', 21.0, yb, 21.0, 25.0, yb+3.0, 22.5, M2, top=('metal', Z0)); box(g, 'metal', 21.0, yb-.4, 21.0, 25.0, yb, 22.5, M2)
    g.lights.append(dict(pos=[22.5, yb+1.5, 21.8], color=[.6, .85, 1.0], intensity=20.0, range=10.0, kind='neon'))
    g.lights.append(dict(pos=[22.5, H+4.0, 38.0], color=[.8, .9, 1.0], intensity=50.0, range=13.0, kind='lamp'))    # lobby glow on the street
    return g

def tree(g, x, z, y, h, rgb):
    cyl(g, 'trunk', x, z, .18, y, y+h*.45, 7); cyl(g, 'leaf%d' % rgb, x, z, h*.34, y+h*.4, y+h*.7, 9, top='leaf%d' % rgb); cyl(g, 'leaf%d' % rgb, x, z, h*.24, y+h*.7, y+h*.95, 9, top='leaf%d' % rgb)

def build_m(seed):                                                  # Plaza de la Fuente: tiered fountain, crossing paths, benches, autumn trees, kiosk
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'grass', [.22, .36, .16], .95); colmat(g, 'trunk', [.28, .18, .1], .8); colmat(g, 'bench', [.45, .3, .18], .7); colmat(g, 'metal', [.18, .19, .21], .45, .8)
    colmat(g, 'leaf0', [.85, .4, .08], .9); colmat(g, 'leaf1', [.72, .14, .08], .9); colmat(g, 'leaf2', [.88, .66, .12], .9)
    colmat(g, 'kiosk', [.15, .35, .42], .6); colmat(g, 'water', [.1, .35, .55], .1, .1); glowmat(g, 'fglow', [.4, .8, 1.0], 3.0); glowmat(g, 'lantern', [1.0, .72, .38], 4.0)
    y = H; cx, cz = 22.5, 22.5
    box(g, 'grass', 7.0, y, 7.0, 38.0, y+.05, 38.0, M2, top=('grass', lambda a, b: (a/3, b/3)))                                      # lawn over the sidewalk platform
    box(g, 'paving', 20.0, y+.05, 7.0, 25.0, y+.08, 38.0, M2, top=('paving', lambda a, b: (a/3, b/3))); box(g, 'paving', 7.0, y+.05, 20.0, 38.0, y+.08, 25.0, M2, top=('paving', lambda a, b: (a/3, b/3)))   # crossing paths
    cyl(g, 'paving', cx, cz, 6.2, y+.05, y+.1, 24, top='paving')                                                                      # round paved court
    cyl(g, 'concrete', cx, cz, 4.0, y+.05, y+.75, 24, top='concrete'); cyl(g, 'water', cx, cz, 3.7, y+.75, y+.78, 24, top='water')       # pool (kerb + water)
    cyl(g, 'concrete', cx, cz, 1.3, y+.78, y+1.9, 16, top='concrete'); cyl(g, 'concrete', cx, cz, .35, y+1.9, y+3.2, 10)                # lower bowl + column
    cyl(g, 'concrete', cx, cz, 1.9, y+2.6, y+2.95, 20, top='concrete'); cyl(g, 'water', cx, cz, 1.7, y+2.95, y+2.98, 20, top='water'); cyl(g, 'fglow', cx, cz, .12, y+2.98, y+4.2, 6)
    g.lights.append(dict(pos=[cx, y+3.5, cz], color=[.45, .8, 1.0], intensity=24.0, range=11.0, kind='neon'))
    for k in range(4):                                                                                                                # benches facing the fountain
        a = k*np.pi/2+np.pi/4; bx, bz = cx+np.cos(a)*7.6, cz+np.sin(a)*7.6
        box(g, 'bench', bx-1.0, y+.1, bz-.25, bx+1.0, y+.5, bz+.25, M2, top=('bench', Z0)); box(g, 'bench', bx-1.0, y+.5, bz-.3, bx+1.0, y+1.0, bz-.2, M2)
    for (tx, tz, hh, c) in ((11.5, 11.5, 7.5, 0), (33.5, 11.5, 8.5, 1), (11.5, 33.5, 8.0, 2), (33.5, 33.5, 7.0, 0), (14.5, 28.0, 6.5, 1), (30.5, 16.5, 6.5, 2), (9.5, 22.5, 6.0, 0), (35.5, 22.5, 6.0, 1)): tree(g, tx, tz, y+.05, hh, c)
    for (lx, lz) in ((17.0, 17.0), (28.0, 28.0)):                                                                                     # park lanterns
        cyl(g, 'metal', lx, lz, .08, y+.05, y+3.4, 6); cyl(g, 'lantern', lx, lz, .28, y+3.4, y+3.9, 8, top='lantern'); g.lights.append(dict(pos=[lx, y+3.6, lz], color=[1.0, .75, .45], intensity=26.0, range=10.0, kind='lamp'))
    box(g, 'kiosk', 31.0, y+.05, 29.5, 34.5, y+2.8, 32.0, M2, top=('metal', Z0)); box(g, 'metal', 30.6, y+2.8, 29.1, 34.9, y+3.0, 32.4, M2, top=('metal', Z0))   # small kiosk
    g.signs = []
    return g

def emblem(g, cx, cy, z, s, face=1):
    """Investigator emblem (own design): a diamond ring with a vertical blade through it and a small bar crossing, drawn as glowing quads on a wall plane z=const; face=+1 faces +z, -1 faces -z."""
    def q(pts): P = [(cx+px*s, cy+py*s, z) for px, py in pts]; P = P if face > 0 else P[::-1]; g.quad('emb', P, [(0, 0), (1, 0), (1, 1), (0, 1)])
    w = .12; R = 1.0
    for (a, b) in (((-R, 0), (0, R)), ((0, R), (R, 0)), ((R, 0), (0, -R)), ((0, -R), (-R, 0))):                                  # 4 diamond edges as thin parallelograms
        (x0, y0), (x1, y1) = a, b; nx, ny = (y1-y0), -(x1-x0); L = (nx*nx+ny*ny)**.5; nx, ny = nx/L*w, ny/L*w
        q([(x0+nx, y0+ny), (x1+nx, y1+ny), (x1-nx, y1-ny), (x0-nx, y0-ny)])
    q([(-.1, -1.5), (.1, -1.5), (.1, 1.5), (-.1, 1.5)]); q([(-.55, -.1), (.55, -.1), (.55, .1), (-.55, .1)])

def eagle(g, cx, cy, z, size, face=1):
    """CCG eagle (tex/eagle_*.png, own design) as a MASKED emissive quad on the wall plane z=const; size = side in metres"""
    h = size/2; P = [(cx-h, cy-h, z), (cx+h, cy-h, z), (cx+h, cy+h, z), (cx-h, cy+h, z)]; uv = [(0, 1), (1, 1), (1, 0), (0, 0)]
    if face < 0: P = [(cx+h, cy-h, z), (cx-h, cy-h, z), (cx-h, cy+h, z), (cx+h, cy+h, z)]
    g.quad('eagle', P, uv)

def build_n(seed):                                                  # Cuartel de Investigadores: podium with a walk-in lobby + glass office tower
    import gen_city_facades as FA
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'hq', [.5, .53, .58], .7); colmat(g, 'hqdark', [.14, .16, .2], .5, .4); colmat(g, 'lfloor', [.22, .23, .26], .35, .3); colmat(g, 'desk', [.3, .32, .36], .4, .5)
    colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'bench', [.12, .14, .18], .6); colmat(g, 'ceil', [.8, .82, .85], .9); colmat(g, 'lift', [.55, .58, .6], .3, .9)
    glowmat(g, 'emb', [.55, .9, 1.0], 6.0); glowmat(g, 'panel', [.8, .9, 1.0], 4.0)
    g.mat('eagle', base='eagle_albedo.png', em='eagle_emissive.png', emissive=[1, 1, 1], estrength=9.0, rough=.4, metal=0.0, mask=True)
    y = H; x0, z0, x1, z1 = 9.0, 9.0, 36.0, 36.0; hp = 5.0; t = .35
    box(g, 'lfloor', x0, y, z0, x1, y+.08, z1, M2, top=('lfloor', lambda a, b: (a/2, b/2)))                                         # lobby floor
    wall(g, 'hq', 'x', z1-t, t, x0, x1, y, y+hp, [(18.0, 27.0, y, y+3.8), (11.0, 15.5, y+.6, y+3.6), (29.5, 34.0, y+.6, y+3.6)])  # front: wide entrance + 2 windows
    wall(g, 'hq', 'x', z0, t, x0, x1, y, y+hp, []); wall(g, 'hq', 'z', x0, t, z0, z1, y, y+hp, [(18.0, 22.0, y+1.0, y+3.2)]); wall(g, 'hq', 'z', x1-t, t, z0, z1, y, y+hp, [(18.0, 22.0, y+1.0, y+3.2)])
    box(g, 'hqdark', x0, y+hp-.5, z1-.01, x1, y+hp, z1+.25, M2, top=('hqdark', Z0))                                                 # dark cornice band
    box(g, 'ceil', x0, y+hp, z0, x1, y+hp+.4, z1, M2, top=('hq', lambda a, b: (a/3, b/3)))                                         # lobby ceiling = podium roof
    for px in (14.0, 22.5, 31.0):                                                                                                    # lobby columns
        for pz in (17.0, 27.0): box(g, 'hqdark', px-.35, y+.08, pz-.35, px+.35, y+hp, pz+.35, M2)
    box(g, 'desk', 17.0, y+.08, 14.0, 28.0, y+1.1, 15.2, M2, top=('hqdark', Z0)); box(g, 'panel', 17.2, y+1.1, 14.1, 27.8, y+1.16, 14.4, M2)  # reception desk
    for tx in (19.5, 22.5, 25.5):                                                                                                    # security turnstiles
        box(g, 'metal', tx-.05, y+.08, 19.0, tx+.05, y+1.1, 20.4, M2); box(g, 'panel', tx-.03, y+1.1, 19.0, tx+.03, y+1.14, 20.4, M2)
    for (bx, bz) in ((11.0, 24.0), (11.0, 28.0), (32.0, 24.0), (32.0, 28.0)): box(g, 'bench', bx, y+.08, bz, bx+1.0, y+.5, bz+2.2, M2, top=('bench', Z0))   # waiting benches
    box(g, 'lift', 20.0, y+.08, z0+t, 25.0, y+3.2, z0+t+.1, M2); box(g, 'hqdark', 22.4, y+.08, z0+t+.1, 22.6, y+3.2, z0+t+.15, M2)  # elevator doors on the back wall
    eagle(g, 22.5, y+3.5, z0+t+.05, 2.6, +1)                                                                                        # big emblem on the lobby back wall (faces the entrance)
    g.lights.append(dict(pos=[22.5, y+4.4, 22.0], color=[.8, .92, 1.0], intensity=34.0, range=14.0, kind='lamp')); g.lights.append(dict(pos=[22.5, y+3.2, 16.0], color=[.7, .9, 1.0], intensity=22.0, range=9.0, kind='neon'))
    # tower above the podium + rooftop
    top = FA.building(g, r, 13.0, 13.0, 32.0, 31.0, y+hp+.4, 9, 'curtain', tint=(.42, .5, .6))
    for (px0, pz0, px1, pz1) in ((13.0, 13.0, 32.0, 13.25), (13.0, 30.75, 32.0, 31.0), (13.0, 13.0, 13.25, 31.0), (31.75, 13.0, 32.0, 31.0)): box(g, 'concrete', px0, top, pz0, px1, top+1.0, pz1, T4)
    from gen_city_blocks2 import rooftop; rooftop(g, r, 13.0, 13.0, 32.0, 31.0, top+1.0, 1, True)
    eagle(g, 22.5, top-6.2, 31.07, 8.0, +1); g.lights.append(dict(pos=[22.5, top-6.2, 36.5], color=[.9, .95, 1.0], intensity=30.0, range=14.0, kind='neon'))   # giant neon eagle on the tower front
    # outside: plinth with the emblem in front of the entrance, flag poles
    box(g, 'hq', 17.0, H, 37.2, 28.0, H+3.2, 37.6, M2, top=('hqdark', Z0)); eagle(g, 22.5, H+1.7, 37.62, 2.8, +1)
    for fx in (14.0, 31.0): cyl(g, 'metal', fx, 37.6, .07, H, H+6.0, 6); box(g, 'hqdark', fx, H+4.6, 37.55, fx+1.4, H+5.9, 37.6, M2)
    g.signs = []
    return g

def beam(g, key, p0, p1, w=.12):
    """square-section beam between two points (4 side quads, outward normals)"""
    p0 = np.array(p0, float); p1 = np.array(p1, float); d = p1-p0; d /= np.linalg.norm(d)
    ref = np.array([0, 1, 0.]) if abs(d[1]) < .9 else np.array([1, 0, 0.]); u = np.cross(d, ref); u /= np.linalg.norm(u); v = np.cross(d, u)
    C = [(u*w+v*w), (-u*w+v*w), (-u*w-v*w), (u*w-v*w)]
    for k in range(4):
        a, b = C[k], C[(k+1) % 4]; pts = [p0+a, p0+b, p1+b, p1+a]; n = np.cross(pts[1]-pts[0], pts[3]-pts[0]); mid = (a+b)/2
        if np.dot(n, mid) < 0: pts = pts[::-1]
        g.quad(key, pts, [(0, 0), (1, 0), (1, 1), (0, 1)])

def build_o(seed):                                                  # Almacen y Contenedores: walk-in warehouse + container yard
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'sheet', [.45, .48, .5], .5, .6); colmat(g, 'wfloor', [.3, .3, .32], .8); colmat(g, 'rack', [.1, .3, .55], .5, .4); colmat(g, 'rackb', [.85, .45, .08], .5, .4)
    colmat(g, 'pallet', [.5, .36, .2], .8); colmat(g, 'crate', [.55, .4, .22], .8); colmat(g, 'crate2', [.2, .3, .25], .7); colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'fork', [.9, .7, .1], .5, .3)
    colmat(g, 'roofw', [.3, .32, .34], .6, .4); colmat(g, 'fence', [.25, .27, .3], .5, .7); glowmat(g, 'lampw', [1.0, .95, .8], 5.0)
    [colmat(g, 'cont%d' % i, c, .55, .3) for i, c in enumerate(([.55, .2, .12], [.1, .28, .45], [.72, .62, .12], [.25, .45, .25], [.6, .6, .62]))]
    y = H; x0, z0, x1, z1, hh, t = 9.0, 9.0, 29.0, 31.0, 7.0, .3
    box(g, 'wfloor', x0, y, z0, x1, y+.08, z1, M2, top=('wfloor', lambda a, b: (a/3, b/3)))
    wall(g, 'sheet', 'x', z1-t, t, x0, x1, y, y+hh, [(13.0, 20.0, y, y+4.6), (23.0, 25.0, y, y+2.6), (11.0, 12.5, y+5.0, y+6.2), (26.0, 27.5, y+5.0, y+6.2)])      # front: roller door + side door + clerestory
    wall(g, 'sheet', 'x', z0, t, x0, x1, y, y+hh, [(12.0, 14.0, y+5.0, y+6.2), (22.0, 24.0, y+5.0, y+6.2)]); wall(g, 'sheet', 'z', x0, t, z0, z1, y, y+hh, [(12.0, 14.0, y+5.0, y+6.2), (22.0, 24.0, y+5.0, y+6.2)]); wall(g, 'sheet', 'z', x1-t, t, z0, z1, y, y+hh, [(14.0, 17.0, y, y+3.0)])
    box(g, 'roofw', x0-.3, y+hh, z0-.3, x1+.3, y+hh+.35, z1+.3, M2, top=('roofw', lambda a, b: (a/3, b/3)))
    for rx in (11.5, 16.0, 21.5):                                                                                                    # shelving racks (3 aisles)
        for rz in (12.0, 19.0):
            for px in (rx, rx+3.0): box(g, 'rack', px, y+.08, rz, px+.12, y+5.0, rz+.12, M2); box(g, 'rack', px, y+.08, rz+5.0, px+.12, y+5.0, rz+5.12, M2)
            for lv in (.9, 2.4, 3.9):
                box(g, 'rackb', rx, y+lv, rz, rx+3.12, y+lv+.1, rz+5.12, M2, top=('rackb', Z0))
                for k in range(3): bx = rx+.2+k*.95; (box(g, 'crate' if (k+int(lv*10)) % 2 else 'crate2', bx, y+lv+.1, rz+.4, bx+.8, y+lv+.8, rz+1.4, M2, top=('crate', Z0)), box(g, 'crate2' if k % 2 else 'crate', bx, y+lv+.1, rz+3.4, bx+.8, y+lv+.7, rz+4.5, M2, top=('crate', Z0)))
    for (px, pz) in ((25.0, 12.0), (25.0, 14.2), (26.6, 12.0)):                                                                      # pallet stacks near the east door
        box(g, 'pallet', px, y+.08, pz, px+1.4, y+.22, pz+1.2, M2); box(g, 'crate', px+.1, y+.22, pz+.1, px+1.3, y+1.3, pz+1.1, M2, top=('crate', Z0))
    fx, fz = 18.0, 27.0; box(g, 'fork', fx, y+.2, fz, fx+1.2, y+.9, fz+2.2, M2, top=('fork', Z0)); box(g, 'fork', fx+.1, y+.9, fz+1.3, fx+1.1, y+2.0, fz+2.2, M2); box(g, 'metal', fx+.2, y+.08, fz-1.2, fx+.35, y+1.4, fz, M2); box(g, 'metal', fx+.85, y+.08, fz-1.2, fx+1.0, y+1.4, fz, M2)   # forklift
    for (lx, lz) in ((15.0, 15.0), (23.0, 22.0)):
        cyl(g, 'metal', lx, lz, .02, y+hh-1.6, y+hh, 4); cyl(g, 'lampw', lx, lz, .45, y+hh-2.0, y+hh-1.6, 10, top='lampw'); g.lights.append(dict(pos=[lx, y+hh-2.3, lz], color=[1.0, .95, .8], intensity=44.0, range=13.0, kind='lamp'))
    ci = 0                                                                                                                           # container yard east of the hall: stacks 2 high
    for zi, zc in enumerate((12.0, 20.0, 28.0, 36.0)):
        for lvl in range(2 if zi != 3 else 1):
            if zi == 0 and lvl == 1 and r.random() < .5: continue
            k = 'cont%d' % ((zi*2+lvl) % 5); box(g, k, 31.5, y+lvl*2.6, zc-3.0, 34.2, y+lvl*2.6+2.5, zc+3.0, M2, top=(k, Z0))
            for ribz in np.arange(zc-2.7, zc+3.0, .6): box(g, 'metal', 31.45, y+lvl*2.6+.1, ribz, 31.5, y+lvl*2.6+2.4, ribz+.08, M2)
    box(g, 'cont4', 36.2, y, 14.0, 38.8, y+2.5, 20.0, M2, top=('cont4', Z0)); box(g, 'cont2', 36.2, y, 24.0, 38.8, y+2.5, 30.0, M2, top=('cont2', Z0))
    for fz_ in np.arange(8.0, 38.0, 2.0): box(g, 'fence', 39.4, y, fz_, 39.5, y+2.2, fz_+.08, M2)
    box(g, 'fence', 39.4, y+2.0, 8.0, 39.5, y+2.1, 38.0, M2)
    g.lights.append(dict(pos=[35.0, y+7.0, 22.0], color=[.9, .95, 1.0], intensity=60.0, range=18.0, kind='lamp')); cyl(g, 'metal', 35.0, 22.0, .1, y, y+7.0, 6)   # flood light mast
    g.signs = []
    return g

def build_p(seed):                                                  # Torre de Radio: 62 m steel lattice mast, equipment shed, dish, fence
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'steel', [.7, .72, .75], .4, .8); colmat(g, 'steelr', [.8, .15, .1], .4, .7); colmat(g, 'shed', [.55, .56, .58], .7); colmat(g, 'fence', [.25, .27, .3], .5, .7); colmat(g, 'dish', [.88, .9, .92], .3, .4); colmat(g, 'grass', [.22, .34, .16], .95)
    y = H; cx, cz = 22.5, 22.5
    box(g, 'grass', 8.0, y, 8.0, 37.0, y+.05, 37.0, M2, top=('grass', lambda a, b: (a/3, b/3))); box(g, 'concrete', cx-6.0, y+.05, cz-6.0, cx+6.0, y+.6, cz+6.0, T4, top=('concrete', lambda a, b: (a/4, b/4)))
    y += .6; Hh = 48.0; b0, b1 = 4.2, 1.0; nb = 8
    def leg(i, h): s = [(-1, -1), (1, -1), (1, 1), (-1, 1)][i]; t = h/Hh; w = b0+(b1-b0)*t; return np.array([cx+s[0]*w, y+h, cz+s[1]*w])
    for i in range(4): beam(g, 'steelr' if i % 2 else 'steel', leg(i, 0), leg(i, Hh), .22)
    for k in range(nb+1):
        h = Hh*k/nb
        for i in range(4):
            if k % 2 == 0 or k == nb: beam(g, 'steel', leg(i, h), leg((i+1) % 4, h), .07)
            if k < nb: beam(g, 'steel', leg(i, h), leg((i+1) % 4, Hh*(k+1)/nb), .05); beam(g, 'steel', leg((i+1) % 4, h), leg(i, Hh*(k+1)/nb), .05)
    beam(g, 'steelr', (cx, y+Hh, cz), (cx, y+Hh+14.0, cz), .15)                                                                      # mast above the lattice
    for k, h in enumerate((14.0, 28.0)): box(g, 'steel', cx-2.4+k*0, y+h, cz-2.4, cx+2.4, y+h+.12, cz+2.4, M2, top=('steel', Z0))   # service platforms
    for (dx, dz, hh_) in ((1.6, 0, 33.0), (-1.6, 0, 33.0), (0, 1.6, 38.0)): cyl(g, 'dish', cx+dx*1.8, cz+dz*1.8, .8, y+hh_, y+hh_+.25, 12, top='dish')   # dishes on the upper section
    g.lights.append(dict(pos=[cx, y+Hh+14.4, cz], color=[1.0, .1, .1], intensity=18.0, range=9.0, kind='beacon')); g.lights.append(dict(pos=[cx, y+Hh*.55, cz], color=[1.0, .15, .1], intensity=10.0, range=7.0, kind='beacon'))
    box(g, 'shed', 28.5, y, 12.0, 34.5, y+2.8, 17.0, M2, top=('shed', Z0)); box(g, 'steel', 33.0, y, 13.0, 33.1, y+2.0, 14.2, M2)                                    # equipment shed
    for fx in np.arange(10.0, 36.0, 2.0):
        for (px, pz, ax) in ((fx, 10.0, 0), (fx, 35.0, 0), (10.0, fx, 1), (35.0, fx, 1)): box(g, 'fence', px, y-.6, pz, px+.08, y+1.8, pz+.08, M2)
    for (a_, b_, c_, d_) in ((10.0, 10.0, 35.0, 10.08), (10.0, 35.0, 35.0, 35.08), (10.0, 10.0, 10.08, 35.0), (34.92, 10.0, 35.0, 35.0)): box(g, 'fence', a_, y+1.5, b_, c_, y+1.58, d_, M2)
    g.signs = []
    return g

def build_q(seed):                                                  # Estadio del Distrito: walkable stepped stands around a pitch, outer wall with gates, floodlight towers
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'turf', [.16, .42, .17], .95); colmat(g, 'turf2', [.2, .48, .2], .95); colmat(g, 'line', [.9, .92, .9], .8); colmat(g, 'seat', [.12, .25, .55], .7); colmat(g, 'seat2', [.6, .1, .1], .7)
    colmat(g, 'stand', [.62, .62, .64], .85); colmat(g, 'metal', [.22, .23, .26], .4, .8); colmat(g, 'board', [.05, .06, .08], .5); glowmat(g, 'flood', [1.0, .97, .85], 8.0); glowmat(g, 'score', [1.0, .6, .15], 4.0)
    y = H; fx0, fx1, fz0, fz1 = 14.5, 30.5, 10.5, 34.5
    for k in range(6):                                                                                                               # mown stripes
        box(g, 'turf' if k % 2 else 'turf2', fx0, y, fz0+k*4.0, fx1, y+.05, fz0+(k+1)*4.0, M2, top=('turf' if k % 2 else 'turf2', Z0))
    ly = y+.06; lw = .08
    for (a, b, c, d) in ((fx0+.5, fz0+.5, fx1-.5, fz0+.5+lw), (fx0+.5, fz1-.5-lw, fx1-.5, fz1-.5), (fx0+.5, fz0+.5, fx0+.5+lw, fz1-.5), (fx1-.5-lw, fz0+.5, fx1-.5, fz1-.5), (fx0+.5, 22.5-lw/2, fx1-.5, 22.5+lw/2)): box(g, 'line', a, y+.05, b, c, ly, d, M2)
    cyl(g, 'line', 22.5, 22.5, 2.6, y+.05, y+.06, 20); cyl(g, 'turf', 22.5, 22.5, 2.5, y+.05, y+.07, 20, top='turf')                    # centre circle (ring)
    for gz in (fz0, fz1):                                                                                                            # goals
        sg = -1 if gz == fz0 else 1; box(g, 'line', 20.5, y, gz-.05, 20.6, y+2.2, gz+.05, M2); box(g, 'line', 24.4, y, gz-.05, 24.5, y+2.2, gz+.05, M2); box(g, 'line', 20.5, y+2.2, gz-.05, 24.5, y+2.3, gz+.05, M2)
    n = 6; step = .75; hs = .6                                                                                                       # stands: n steps rising outward on all four sides
    for k in range(n):
        d0, d1 = k*step, (k+1)*step; h = (k+1)*hs; xa, xb, za, zb = fx0-d1, fx1+d1, fz0-d1, fz1+d1; xa0, xb0, za0, zb0 = fx0-d0, fx1+d0, fz0-d0, fz1+d0
        sk = 'seat' if k % 2 else 'seat2'
        for (ax0, ax1) in ((xa, 19.5), (25.5, xb)):                                                                                  # north / south stands, split by a 6 m aisle at each gate (the 0.6 m risers are not walkable from outside)
            box(g, 'stand', ax0, y, za, ax1, y+h, za0, M2, top=(sk, Z0)); box(g, 'stand', ax0, y, zb0, ax1, y+h, zb, M2, top=(sk, Z0))
        for (bz0, bz1) in ((za0, 19.5), (25.5, zb0)):                                                                                # west / east stands, same aisle
            box(g, 'stand', xa, y, bz0, xa0, y+h, bz1, M2, top=(sk, Z0)); box(g, 'stand', xb0, y, bz0, xb, y+h, bz1, M2, top=(sk, Z0))
    ox0, ox1, oz0, oz1 = fx0-n*step-.4, fx1+n*step+.4, fz0-n*step-.4, fz1+n*step+.4; ht = 5.6; t = .4
    wall(g, 'stand', 'x', oz0, t, ox0, ox1, y, y+ht, [(20.0, 25.0, y, y+3.4)]); wall(g, 'stand', 'x', oz1-t, t, ox0, ox1, y, y+ht, [(20.0, 25.0, y, y+3.4)])      # north & south gates
    wall(g, 'stand', 'z', ox0, t, oz0, oz1, y, y+ht, [(20.0, 25.0, y, y+3.0)]); wall(g, 'stand', 'z', ox1-t, t, oz0, oz1, y, y+ht, [(20.0, 25.0, y, y+3.0)])
    box(g, 'board', 17.0, y+ht, oz1-.2, 28.0, y+ht+1.8, oz1, M2, top=('board', Z0)); box(g, 'score', 18.0, y+ht+.4, oz1, 27.0, y+ht+1.4, oz1+.06, Z2)                        # scoreboard over the south gate
    for (px, pz) in ((ox0+.6, oz0+.6), (ox1-.6, oz0+.6), (ox0+.6, oz1-.6), (ox1-.6, oz1-.6)):                                       # floodlight towers
        cyl(g, 'metal', px, pz, .18, y, y+14.0, 6); box(g, 'flood', px-1.0, y+14.0, pz-.3, px+1.0, y+15.2, pz+.3, Z2)
        g.lights.append(dict(pos=[px*0.9+22.5*.1, y+13.5, pz*0.9+22.5*.1], color=[1.0, .97, .88], intensity=70.0, range=26.0, kind='lamp'))
    g.signs = []
    return g

def build_r(seed):                                                  # Mercado Callejero: two rows of awning stalls, lantern strings, food cart, crates
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'wood', [.4, .26, .15], .75); colmat(g, 'pole', [.2, .2, .22], .4, .8); colmat(g, 'cloth', [.85, .8, .7], .9); colmat(g, 'cartc', [.7, .18, .12], .6)
    AW = [[.75, .12, .1], [.12, .4, .22], [.9, .62, .1], [.15, .28, .55], [.55, .15, .45]]
    for i, c in enumerate(AW): colmat(g, 'aw%d' % i, c, .85)
    GD = [[.85, .2, .12], [.9, .7, .15], [.3, .6, .2], [.6, .35, .15], [.8, .8, .75]]
    for i, c in enumerate(GD): colmat(g, 'gd%d' % i, c, .8)
    glowmat(g, 'lanternr', [1.0, .5, .25], 5.0); glowmat(g, 'lanterny', [1.0, .85, .4], 5.0)
    y = H
    box(g, 'paving', 8.0, y, 8.0, 37.0, y+.04, 37.0, M2, top=('paving', lambda a, b: (a/3, b/3)))
    def stall(sx, sz, face, k):
        w, d = 4.0, 2.6; gz = sz                                                                                                     # face=+1: customers on +z side, awning slopes down toward them
        box(g, 'wood', sx, y, sz, sx+w, y+.95, sz+d, M2, top=('wood', Z0))                                                           # counter block
        for px in (sx+.1, sx+w-.1):
            for pz in (sz+.1, sz+d-.1): box(g, 'pole', px-.04, y, pz-.04, px+.04, y+2.7, pz+.04, M2)
        hi, lo = y+2.9, y+2.35; ya, yb = (lo, hi) if face > 0 else (hi, lo)
        g.quad('aw%d' % (k % 5), [(sx-.2, ya, sz+d+.4), (sx+w+.2, ya, sz+d+.4), (sx+w+.2, yb, sz-.2), (sx-.2, yb, sz-.2)], [(0, 0), (2, 0), (2, 2), (0, 2)])
        g.quad('aw%d' % (k % 5), [(sx-.2, yb, sz-.2), (sx+w+.2, yb, sz-.2), (sx+w+.2, ya, sz+d+.4), (sx-.2, ya, sz+d+.4)], [(0, 0), (2, 0), (2, 2), (0, 2)])
        for j in range(4):                                                                                                           # goods: crates and piles
            gx = sx+.2+j*.9; box(g, 'gd%d' % ((k+j) % 5), gx, y+.95, sz+.3+(j % 2)*.5, gx+.7, y+1.25, sz+1.0+(j % 2)*.5, M2, top=('gd%d' % ((k+j) % 5), Z0))
        for j in range(3): box(g, 'wood', sx+.3+j*1.2, y, sz+d+.1, sx+1.0+j*1.2, y+.4, sz+d+.7, M2, top=('gd%d' % ((k+j+2) % 5), Z0))   # crates in front
    for i in range(4): stall(10.5+i*6.5, 11.0, -1, i); stall(10.5+i*6.5, 27.0, +1, i+2)                                              # north row faces +z? (customers on the aisle side)
    cx0 = 17.0; box(g, 'cartc', cx0, y+.35, 19.2, cx0+2.4, y+1.1, 20.8, M2, top=('cloth', Z0)); box(g, 'cloth', cx0, y+1.1, 19.2, cx0+2.4, y+1.9, 19.3, M2)       # food cart in the aisle
    for wx in (cx0+.3, cx0+2.1): cyl(g, 'pole', wx, 19.2, .35, y, y+.7, 8); cyl(g, 'pole', wx, 20.8, .35, y, y+.7, 8)
    for k in range(10):                                                                                                              # lantern string over the aisle (glow only)
        lx = 10.5+k*2.6; ly = y+3.5-.35*np.sin(k/9*np.pi); box(g, 'lanternr' if k % 2 else 'lanterny', lx, ly-.3, 22.2, lx+.35, ly, 22.55, Z2)
    beam_y = y+3.6; box(g, 'pole', 9.0, beam_y, 22.3, 36.0, beam_y+.05, 22.35, M2)
    for lx in (14.0, 22.0, 30.0): g.lights.append(dict(pos=[lx, y+3.2, 22.4], color=[1.0, .65, .35], intensity=42.0, range=12.0, kind='lamp'))
    g.lights.append(dict(pos=[22.5, y+3.5, 37.5], color=[1.0, .6, .3], intensity=30.0, range=11.0, kind='neon'))
    g.signs = []
    return g

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for v, fn, seed in (('k', build_k, 1111), ('l', build_l, 1212), ('m', build_m, 1313), ('n', build_n, 1414), ('o', build_o, 1515), ('p', build_p, 1616), ('q', build_q, 1717), ('r', build_r, 1818)):
        g = fn(seed); g.signs = getattr(g, 'signs', []); write_glb(g, OUT+f'block_{v}.glb'); json.dump(g.lights, open(OUT+f'block_{v}.lights.json', 'w'), indent=1); json.dump(g.signs, open(OUT+f'block_{v}.signs.json', 'w'))
        print(v, sum(len(P['i'])//3 for P in g.prims.values()), 'tris', len(g.lights), 'lights', os.path.getsize(OUT+f'block_{v}.glb')//1024, 'KB')
