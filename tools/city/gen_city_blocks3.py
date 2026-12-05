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
    box(g, 'floor', x0, y, z0, x1, y+.08, z1, M2, top=('floor', lambda x, z: (x/1.2, z/1.2)))                                       # interior wood floor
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
        box(g, 'frame', wx0-.1, y+.8, z1-t-.02, wx1+.1, y+.9, z1+.1, M2); box(g, 'frame', wx0-.1, y+2.8, z1-t-.02, wx1+.1, y+2.9, z1, M2)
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
    box(g, 'floor', x0+t, yu, z0+t, x1-t, yu+.05, z1-t, M2, top=('floor', lambda x, z: (x/1.2, z/1.2)))                                # upper room floor (empty loft: space for apartments later)
    # ---- stairs: 18 steps rising along -z... from z=21 (bottom, y) to z=14 (top, yc+.3)
    n = 18; rise = (hf+.3)/n; run = (sz1-sz0)/n
    for k in range(n): box(g, 'darkwood', sx0, y, sz1-(k+1)*run, sx1, y+(k+1)*rise, sz1-k*run, M2, top=('darkwood', Z0))
    box(g, 'darkwood', sx0, y+.08, sz1-.04, sx0+.08, y+1.0, sz1, M2)
    # ---- counter + back shelves (west side, near back wall) and back room partition
    box(g, 'counter', 12.0, y+.08, 17.0, 13.2, y+1.1, 27.0, M2, top=('darkwood', Z0)); box(g, 'counter', 12.0, y+.08, 17.0, 20.0, y+1.1, 18.2, M2, top=('darkwood', Z0))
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
    g.lights.append(dict(pos=[16.0, y+2.2, 14.0], color=[1.0, .85, .6], intensity=22.0, range=8.0, kind='lamp'))                    # warm light behind the counter
    # ---- exterior: awning over the door, sign board, bench by the window, pavement planters
    box(g, 'awning', 10.0, y+3.0, z1, x1, y+3.5, z1+1.6, M2, top=('awning', Z0)); box(g, 'signk', 14.0, y+3.55, z1+1.6, 32.0, y+4.0, z1+1.65, Z2)
    g.lights.append(dict(pos=[23.0, y+3.2, z1+1.2], color=[.55, 1.0, .7], intensity=34.0, range=11.0, kind='neon'))
    box(g, 'darkwood', 12.5, H, z1+.7, 18.0, H+.45, z1+1.2, M2, top=('darkwood', Z0)); box(g, 'darkwood', 12.5, H+.45, z1+.9, 18.0, H+.95, z1+1.0, M2)
    cyl(g, 'concrete', 8.5, 37.0, .5, H, H+.5, 10, top='concrete'); cyl(g, 'plant', 8.5, 37.0, .45, H+.5, H+1.3, 8, top='plant')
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

def build_n(seed):                                                  # Cuartel de Investigadores: podium with a walk-in lobby + glass office tower
    import gen_city_facades as FA
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g)
    g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)
    colmat(g, 'hq', [.5, .53, .58], .7); colmat(g, 'hqdark', [.14, .16, .2], .5, .4); colmat(g, 'lfloor', [.22, .23, .26], .35, .3); colmat(g, 'desk', [.3, .32, .36], .4, .5)
    colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'bench', [.12, .14, .18], .6); colmat(g, 'ceil', [.8, .82, .85], .9); colmat(g, 'lift', [.55, .58, .6], .3, .9)
    glowmat(g, 'emb', [.55, .9, 1.0], 6.0); glowmat(g, 'panel', [.8, .9, 1.0], 4.0)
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
    emblem(g, 22.5, y+3.9, z0+t+.05, 1.1, +1)                                                                                        # big emblem on the lobby back wall (faces the entrance)
    g.lights.append(dict(pos=[22.5, y+4.4, 22.0], color=[.8, .92, 1.0], intensity=34.0, range=14.0, kind='lamp')); g.lights.append(dict(pos=[22.5, y+3.2, 16.0], color=[.7, .9, 1.0], intensity=22.0, range=9.0, kind='neon'))
    # tower above the podium + rooftop
    top = FA.building(g, r, 13.0, 13.0, 32.0, 31.0, y+hp+.4, 9, 'curtain', tint=(.42, .5, .6))
    for (px0, pz0, px1, pz1) in ((13.0, 13.0, 32.0, 13.25), (13.0, 30.75, 32.0, 31.0), (13.0, 13.0, 13.25, 31.0), (31.75, 13.0, 32.0, 31.0)): box(g, 'concrete', px0, top, pz0, px1, top+1.0, pz1, T4)
    from gen_city_blocks2 import rooftop; rooftop(g, r, 13.0, 13.0, 32.0, 31.0, top+1.0, 1, True)
    # outside: plinth with the emblem in front of the entrance, flag poles
    box(g, 'hq', 17.0, H, 37.2, 28.0, H+3.2, 37.6, M2, top=('hqdark', Z0)); emblem(g, 22.5, H+1.8, 37.62, .85, +1)
    for fx in (14.0, 31.0): cyl(g, 'metal', fx, 37.6, .07, H, H+6.0, 6); box(g, 'hqdark', fx, H+4.6, 37.55, fx+1.4, H+5.9, 37.6, M2)
    g.signs = []
    return g

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for v, fn, seed in (('k', build_k, 1111), ('l', build_l, 1212), ('m', build_m, 1313), ('n', build_n, 1414)):
        g = fn(seed); g.signs = getattr(g, 'signs', []); write_glb(g, OUT+f'block_{v}.glb'); json.dump(g.lights, open(OUT+f'block_{v}.lights.json', 'w'), indent=1); json.dump(g.signs, open(OUT+f'block_{v}.signs.json', 'w'))
        print(v, sum(len(P['i'])//3 for P in g.prims.values()), 'tris', len(g.lights), 'lights', os.path.getsize(OUT+f'block_{v}.glb')//1024, 'KB')
