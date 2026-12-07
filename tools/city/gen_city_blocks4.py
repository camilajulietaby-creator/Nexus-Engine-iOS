#!/usr/bin/env python3
"""Blocks for the Ro-Ghoul-style ward layout (own designs): s train tracks + platform, t construction site with tower crane, u gas station, v CCG lab (walk-in lobby), w Quinque shop (walk-in).
   Output assets/models/city/block_{s..w}.glb + .lights.json + .signs.json. Needs numpy + gen_city_textures output."""
import json, os, sys
import numpy as np
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from gen_city_blocks import Glb, box, base_tile, write_glb, OUT
from gen_city_blocks2 import colmat, glowmat, cyl, T4, M2, Z2, rooftop
from gen_city_blocks3 import wall, emblem, beam, Z0

def concrete(g): g.mat('concrete', base='concrete_albedo.jpg', rough=.85, metal=0.0); g.mat('paving', base='paving_albedo.jpg', rough=.8, metal=0.0)

def build_s(seed):                                                  # Vias de Tren: two tracks north-south, ballast, catenary poles, a parked train on one, a platform with a shelter
    r = np.random.default_rng(seed); g = Glb(); concrete(g)
    colmat(g, 'gravel', [.36, .34, .31], .95); colmat(g, 'rail', [.55, .56, .6], .35, .9); colmat(g, 'sleeper', [.25, .17, .12], .8); colmat(g, 'pole', [.3, .32, .35], .5, .7); colmat(g, 'wire', [.1, .1, .12], .6)
    colmat(g, 'car', [.82, .84, .88], .4, .5); colmat(g, 'carstripe', [.12, .3, .6], .5, .3); colmat(g, 'wheel', [.1, .1, .12], .6, .6); colmat(g, 'edge', [.95, .8, .1], .7); colmat(g, 'fence', [.25, .27, .3], .5, .7); glowmat(g, 'cabin', [1.0, .95, .75], 3.0)
    y = .05
    box(g, 'gravel', 0.0, 0.0, 0.0, 45.0, y+.07, 45.0, M2, top=('gravel', Z0))
    for tx in (15.0, 30.0):
        box(g, 'gravel', tx-1.9, y, 0.0, tx+1.9, y+.28, 45.0, M2, top=('gravel', Z0))                                              # ballast bed
        for sz in np.arange(.4, 45.0, .7): box(g, 'sleeper', tx-1.25, y+.28, sz, tx+1.25, y+.4, sz+.22, M2, top=('sleeper', Z0))
        for rx in (tx-.72, tx+.72): box(g, 'rail', rx-.04, y+.4, 0.0, rx+.04, y+.55, 45.0, M2, top=('rail', Z0))
    for z0 in (2.0, 24.0):                                                                                                         # train: 2 cars on the east track (x=30)
        cx = 30.0; box(g, 'car', cx-1.5, y+.75, z0, cx+1.5, y+3.9, z0+19.0, M2, top=('car', Z0)); box(g, 'carstripe', cx-1.52, y+1.3, z0+.02, cx+1.52, y+1.7, z0+18.98, M2)
        for k in range(6): zz = z0+1.0+k*3.0; box(g, 'cabin', cx-1.53, y+2.2, zz, cx+1.53, y+3.2, zz+1.7, Z2)                         # lit windows
        for wz in (z0+2.5, z0+5.0, z0+14.0, z0+16.5):
            for wx in (cx-1.3, cx+1.3): box(g, 'wheel', wx-.1, y+.4, wz-.35, wx+.1, y+1.1, wz+.35, M2)
    box(g, 'concrete', 33.6, y, 8.0, 39.0, y+.95, 40.0, T4, top=('paving', lambda a, b: (a/3, b/3))); box(g, 'edge', 33.6, y+.95, 8.0, 34.0, y+.97, 40.0, M2)  # platform + yellow edge
    for k in range(4): box(g, 'concrete', 34.6, y, 43.0-k, 37.0, y+.2375*(k+1), 44.0-k, T4, top=('paving', lambda a, b: (a/3, b/3)))                                        # steps up to the platform (it is .95 m high: the controller steps .35 m)
    for k in range(4): box(g, 'concrete', 34.6, y, 4.0+k, 37.0, y+.2375*(k+1), 5.0+k, T4, top=('paving', lambda a, b: (a/3, b/3)))                                            # and at the north end
    for sz in (11.0, 21.0, 31.0): box(g, 'pole', 37.5, y+.95, sz, 37.7, y+3.6, sz+.2, M2)
    box(g, 'concrete', 35.0, y+3.6, 10.0, 39.0, y+3.8, 34.0, T4, top=('paving', lambda a, b: (a/3, b/3)))                             # shelter roof
    for pz in np.arange(5.0, 45.0, 15.0):                                                                                          # catenary poles between the tracks + wires
        box(g, 'pole', 22.3, y, pz, 22.7, y+7.0, pz+.4, M2); box(g, 'pole', 14.0, y+6.6, pz+.05, 31.0, y+6.8, pz+.3, M2)
    for tx in (15.0, 30.0): box(g, 'wire', tx-.02, y+5.6, 0.0, tx+.02, y+5.64, 45.0, M2)
    for fz in np.arange(0.0, 45.0, 2.0): box(g, 'fence', 3.0, y, fz, 3.08, y+2.6, fz+.08, M2)
    box(g, 'fence', 3.0, y+2.45, 0.0, 3.08, y+2.55, 45.0, M2)                                                                      # top rail ABOVE head height (2.0 m rail blocked the 1.8 m capsule: the whole west side of the ward was walled off)
    g.lights.append(dict(pos=[37.0, y+3.3, 15.0], color=[.9, .95, 1.0], intensity=40.0, range=12.0, kind='lamp')); g.lights.append(dict(pos=[37.0, y+3.3, 30.0], color=[.9, .95, 1.0], intensity=40.0, range=12.0, kind='lamp'))
    g.lights.append(dict(pos=[22.5, y+6.0, 22.5], color=[1.0, .9, .6], intensity=30.0, range=14.0, kind='lamp'))
    g.lights.append(dict(pos=[22.5, y+6.0, 6.0], color=[1.0, .9, .6], intensity=30.0, range=14.0, kind='lamp'))
    g.signs = []; return g

def build_t(seed):                                                  # Obra en Construccion: concrete frame (4 levels), stairs, tower crane, cabins, fence
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g); concrete(g)
    colmat(g, 'dirt', [.35, .27, .2], .95); colmat(g, 'crane', [.95, .75, .1], .5, .4); colmat(g, 'cabin', [.85, .85, .8], .6); colmat(g, 'cabinb', [.2, .45, .75], .6); colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'fence', [.9, .6, .1], .6); colmat(g, 'pile', [.5, .45, .38], .95); glowmat(g, 'flood', [1.0, .97, .85], 8.0)
    y = H; box(g, 'dirt', 7.0, y, 7.0, 38.0, y+.06, 38.0, M2, top=('dirt', Z0))
    fx0, fz0, fx1, fz1 = 12.0, 12.0, 30.0, 28.0; fh = 3.4
    for lvl in range(4):
        yl = y+.06+lvl*fh
        for cx in np.arange(fx0, fx1+.1, 6.0):
            for cz in np.arange(fz0, fz1+.1, 8.0): box(g, 'concrete', cx-.2, yl, cz-.2, cx+.2, yl+fh, cz+.2, T4)
        if lvl in (0, 1, 2): box(g, 'concrete', fx0-.3, yl+fh, fz0-.3, fx1+.3, yl+fh+.3, fz1+.3, T4, top=('paving', lambda a, b: (a/3, b/3)))     # slab on top of each storey
    n = 17; rise = (fh+.3)/n; run = 5.0/n; sx0 = fx1+.6                                                                              # stair along the east side up to the first slab
    for k in range(n): box(g, 'concrete', sx0, y+.06, fz0+2.0+k*run, sx0+1.4, y+.06+(k+1)*rise, fz0+2.0+(k+1)*run+(n-k-1)*0, T4)
    box(g, 'concrete', sx0, y+.06, fz0+2.0+5.0, sx0+1.4, y+.06+fh+.3, fz0+2.0+5.0+1.4, T4)
    cx, cz = 33.0, 31.0; mh = 26.0                                                                                                   # tower crane
    for dx in (-.4, .4):
        for dz in (-.4, .4): box(g, 'crane', cx+dx-.06, y, cz+dz-.06, cx+dx+.06, y+mh, cz+dz+.06, M2)
    for k in range(1, 13): box(g, 'crane', cx-.4, y+k*2.0, cz-.4, cx+.4, y+k*2.0+.06, cz+.4, M2)
    box(g, 'crane', cx-.15, y+mh, cz-14.0, cx+.15, y+mh+.9, cz+8.0, M2, top=('crane', Z0)); box(g, 'crane', cx-.7, y+mh-.2, cz-.7, cx+.7, y+mh+1.8, cz+.7, M2)           # jib + cabin
    box(g, 'concrete', cx-.6, y+mh, cz+6.0, cx+.6, y+mh+1.2, cz+8.0, T4)                                                              # counterweight
    box(g, 'metal', cx-.01, y+mh-8.0, cz-9.0, cx+.01, y+mh, cz-8.98, M2); box(g, 'metal', cx-.3, y+mh-8.4, cz-9.2, cx+.3, y+mh-8.0, cz-8.8, M2)   # cable + hook
    for (bx, bz, c) in ((10.0, 31.0, 'cabin'), (15.0, 31.0, 'cabinb'), (10.0, 35.0, 'cabin')): box(g, c, bx, y+.06, bz, bx+4.0, y+2.7, bz+2.2, M2, top=('metal', Z0))   # site cabins
    for (px, pz, s) in ((34.0, 12.0, 2.4), (34.0, 17.0, 1.8), (9.0, 17.0, 1.5)): box(g, 'pile', px, y+.06, pz, px+s*1.4, y+.06+s, pz+s*1.2, M2, top=('pile', Z0))      # sand / gravel piles
    for fz in np.arange(8.0, 38.0, 1.6): box(g, 'fence', 7.0, y, fz, 7.06, y+1.8, fz+.5, M2)
    for fx in np.arange(7.0, 38.0, 1.6): box(g, 'fence', fx, y, 37.9, fx+.5, y+1.8, 37.96, M2)
    cyl(g, 'metal', 9.0, 9.0, .1, y, y+8.0, 6); box(g, 'flood', 8.2, y+8.0, 8.7, 9.8, y+8.9, 9.3, Z2); g.lights.append(dict(pos=[9.5, y+7.6, 9.5], color=[1.0, .97, .85], intensity=60.0, range=18.0, kind='lamp'))
    g.lights.append(dict(pos=[21.0, y+2.6, 20.0], color=[1.0, .9, .6], intensity=30.0, range=12.0, kind='lamp'))
    g.signs = []; return g

def build_u(seed):                                                  # Estacion de Servicio: canopy over pumps + shop + price pylon
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g); concrete(g)
    colmat(g, 'canopy', [.9, .92, .95], .4, .4); colmat(g, 'stripe', [.85, .15, .1], .5); colmat(g, 'pump', [.85, .85, .88], .4, .5); colmat(g, 'shopw', [.78, .74, .66], .8); colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'glass', [.18, .3, .4], .1, .2)
    glowmat(g, 'panel', [.4, 1.0, .6], 4.0); glowmat(g, 'sign', [1.0, .3, .2], 5.0); glowmat(g, 'under', [1.0, .97, .88], 6.0)
    y = H; cx0, cz0, cx1, cz1 = 10.0, 22.0, 32.0, 31.0; ch = 5.2
    box(g, 'canopy', cx0, y+ch, cz0, cx1, y+ch+.5, cz1, M2, top=('canopy', Z0)); box(g, 'stripe', cx0-.05, y+ch+.1, cz0-.05, cx1+.05, y+ch+.4, cz0, M2); box(g, 'stripe', cx0-.05, y+ch+.1, cz1, cx1+.05, y+ch+.4, cz1+.05, M2)
    for px in (cx0+1.0, cx1-1.0):
        for pz in (cz0+1.0, cz1-1.0): box(g, 'canopy', px-.25, y, pz-.25, px+.25, y+ch, pz+.25, M2)
    box(g, 'under', cx0+1.5, y+ch-.02, cz0+1.5, cx1-1.5, y+ch, cz1-1.5, Z2)
    for px in (13.0, 19.0, 25.0, 30.0):
        box(g, 'pump', px, y, 26.0, px+.7, y+1.5, 27.0, M2, top=('pump', Z0)); box(g, 'panel', px+.1, y+1.0, 25.96, px+.6, y+1.4, 26.0, Z2)
    shx0, shz0, shx1, shz1 = 10.0, 9.0, 26.0, 17.0
    wall(g, 'shopw', 'x', shz1-.3, .3, shx0, shx1, y, y+3.8, [(11.5, 14.0, y+.5, y+3.0), (14.0, 16.4, y, y+2.6), (16.4, 24.5, y+.5, y+3.0)]);   # window | DOOR at floor level | window (the shop had no door: a 0.5 m sill, closed room) wall(g, 'shopw', 'x', shz0, .3, shx0, shx1, y, y+3.8, []); wall(g, 'shopw', 'z', shx0, .3, shz0, shz1, y, y+3.8, []); wall(g, 'shopw', 'z', shx1-.3, .3, shz0, shz1, y, y+3.8, [])
    box(g, 'stripe', shx0, y+3.8, shz0, shx1, y+4.1, shz1, M2, top=('shopw', Z0)); box(g, 'shopw', shx0+.3, y, shz0+.3, shx1-.3, y+.08, shz1-.3, M2, top=('paving', lambda a, b: (a/2, b/2)))
    box(g, 'metal', 13.0, y+.08, 10.0, 24.0, y+1.1, 11.0, M2, top=('metal', Z0)); box(g, 'panel', 14.0, y+1.1, 10.1, 23.0, y+1.6, 10.2, Z2)    # counter + shelf glow
    cyl(g, 'metal', 36.0, 36.0, .25, y, y+9.0, 8); box(g, 'sign', 34.6, y+9.0, 35.6, 37.4, y+11.5, 36.4, Z2)                                         # price pylon
    g.lights.append(dict(pos=[21.0, y+4.6, 26.5], color=[1.0, .97, .88], intensity=70.0, range=16.0, kind='lamp')); g.lights.append(dict(pos=[36.0, y+10.0, 34.5], color=[1.0, .35, .25], intensity=24.0, range=10.0, kind='neon'))
    g.signs = []; return g

def build_v(seed):                                                  # Laboratorio CCG: white lab with a walk-in lobby, glass upper floors, dishes, emblem, fenced yard
    import gen_city_facades as FA
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g); concrete(g)
    colmat(g, 'lab', [.88, .9, .93], .6); colmat(g, 'labd', [.2, .35, .6], .5, .3); colmat(g, 'lfloor', [.8, .82, .85], .3, .2); colmat(g, 'desk', [.35, .55, .8], .4, .4); colmat(g, 'metal', [.2, .2, .22], .4, .8); colmat(g, 'dish', [.92, .94, .96], .3, .5); colmat(g, 'ceil', [.9, .92, .95], .9)
    colmat(g, 'fence', [.25, .27, .3], .5, .7); glowmat(g, 'emb', [.45, .8, 1.0], 6.0); glowmat(g, 'panel', [.6, .85, 1.0], 4.0)
    y = H; x0, z0, x1, z1 = 9.0, 14.0, 34.0, 36.0; hp = 4.6; t = .3
    box(g, 'lfloor', x0+.02, y, z0+.02, x1-.02, y+.08, z1-.02, M2, top=('lfloor', lambda a, b: (a/2, b/2)))
    wall(g, 'lab', 'x', z1-t, t, x0, x1, y, y+hp, [(18.0, 26.0, y, y+3.4), (11.0, 16.0, y+.7, y+3.4), (28.0, 33.0, y+.7, y+3.4)]); wall(g, 'lab', 'x', z0, t, x0, x1, y, y+hp, [])
    wall(g, 'lab', 'z', x0, t, z0, z1, y, y+hp, [(20.0, 24.0, y+1.0, y+3.0)]); wall(g, 'lab', 'z', x1-t, t, z0, z1, y, y+hp, [(20.0, 24.0, y+1.0, y+3.0)])
    box(g, 'labd', x0, y+hp-.4, z1-.01, x1, y+hp, z1+.2, M2, top=('labd', Z0)); box(g, 'ceil', x0, y+hp, z0, x1, y+hp+.3, z1, M2, top=('lab', lambda a, b: (a/3, b/3)))
    for px in (15.0, 22.0, 29.0): box(g, 'labd', px-.3, y+.08, 24.0-.3, px+.3, y+hp, 24.0+.3, M2)
    box(g, 'desk', 15.0, y+.08, 17.0, 22.0, y+1.1, 18.2, M2, top=('labd', Z0)); box(g, 'panel', 15.2, y+1.1, 17.1, 21.8, y+1.16, 17.4, M2)                           # reception
    for tx in (26.0, 28.0): box(g, 'metal', tx, y+.08, 16.5, tx+.9, y+1.0, 18.0, M2); box(g, 'panel', tx+.1, y+1.0, 16.6, tx+.8, y+1.5, 16.7, M2)                    # lab stations
    emblem(g, 21.5, y+3.0, z0+t+.05, .9, +1)
    top = FA.building(g, r, 11.0, 16.0, 32.0, 32.0, y+hp+.3, 5, 'curtain', tint=(.6, .75, .9))
    from gen_city_blocks3 import emblem as _e; _e(g, 21.5, y+hp-.1, z1+.22, .7, +1)
    rooftop(g, r, 11.0, 16.0, 32.0, 32.0, top+.2, 2, True)
    for (dx, dz) in ((13.0, 9.5), (17.0, 9.5)): cyl(g, 'dish', dx, dz, 1.4, y+1.4, y+1.7, 14, top='dish'); cyl(g, 'metal', dx, dz, .12, y, y+1.4, 6)                    # dishes in the yard
    for fx in np.arange(8.0, 36.0, 2.0): box(g, 'fence', fx, y, 7.0, fx+.08, y+1.8, 7.08, M2)
    g.lights.append(dict(pos=[21.5, y+3.8, 22.0], color=[.7, .9, 1.0], intensity=40.0, range=14.0, kind='lamp')); g.lights.append(dict(pos=[21.5, y+3.0, 38.0], color=[.5, .85, 1.0], intensity=26.0, range=10.0, kind='neon'))
    g.signs = []; return g

def build_w(seed):                                                  # Tienda de Quinques: walk-in weapon shop with display racks and a blue sign
    r = np.random.default_rng(seed); g = Glb(); H = base_tile(g); concrete(g)
    colmat(g, 'shop', [.18, .2, .26], .6, .3); colmat(g, 'shopi', [.78, .8, .84], .8); colmat(g, 'wfloor', [.14, .15, .18], .3, .3); colmat(g, 'rack', [.25, .27, .32], .4, .7); colmat(g, 'counter', [.3, .5, .8], .4, .4)
    colmat(g, 'blade', [.8, .85, .9], .2, .9); colmat(g, 'grip', [.1, .1, .12], .6); colmat(g, 'metal', [.2, .2, .22], .4, .8); glowmat(g, 'sign', [.4, .8, 1.0], 6.0); glowmat(g, 'case', [.6, .85, 1.0], 3.0); colmat(g, 'ceil', [.85, .87, .9], .9)
    y = H; x0, z0, x1, z1 = 11.0, 14.0, 32.0, 30.0; hp = 4.0; t = .3
    box(g, 'wfloor', x0, y, z0, x1, y+.08, z1, M2, top=('wfloor', lambda a, b: (a/2, b/2)))
    wall(g, 'shop', 'x', z1-t, t, x0, x1, y, y+hp, [(19.0, 24.0, y, y+2.8), (12.5, 17.0, y+.8, y+3.0), (26.0, 30.5, y+.8, y+3.0)]); wall(g, 'shop', 'x', z0, t, x0, x1, y, y+hp, []); wall(g, 'shop', 'z', x0, t, z0, z1, y, y+hp, []); wall(g, 'shop', 'z', x1-t, t, z0, z1, y, y+hp, [])
    box(g, 'ceil', x0, y+hp, z0, x1, y+hp+.3, z1, M2, top=('shop', lambda a, b: (a/3, b/3))); box(g, 'sign', 14.0, y+3.35, z1+.02, 29.0, y+3.85, z1+.1, Z2)
    for k in range(7):                                                                                                               # swords on the back wall racks
        bx = x0+1.5+k*2.7; box(g, 'rack', bx-.05, y+1.0, z0+t, bx+.05, y+3.0, z0+t+.08, M2); box(g, 'blade', bx-.04, y+1.3, z0+t+.08, bx+.04, y+2.8, z0+t+.12, M2); box(g, 'grip', bx-.06, y+1.0, z0+t+.08, bx+.06, y+1.3, z0+t+.13, M2)
    for sx in (13.5, 19.0, 24.5): box(g, 'counter', sx, y+.08, 20.0, sx+3.0, y+1.0, 21.2, M2, top=('case', Z0)); box(g, 'case', sx+.1, y+1.0, 20.05, sx+2.9, y+1.05, 21.15, M2)  # display cases
    box(g, 'counter', 16.0, y+.08, 25.5, 27.0, y+1.1, 26.7, M2, top=('rack', Z0))                                                     # till counter
    box(g, 'metal', 10.0, y+3.0, z1, x1+1.0, y+3.2, z1+1.8, M2, top=('metal', Z0))                                                    # canopy
    g.lights.append(dict(pos=[21.0, y+3.3, 22.0], color=[.7, .88, 1.0], intensity=34.0, range=11.0, kind='lamp')); g.lights.append(dict(pos=[21.5, y+3.4, 33.0], color=[.4, .8, 1.0], intensity=24.0, range=9.0, kind='neon'))
    g.signs = []; return g

def build_flat(seed):                                               # x / y: only the road + sidewalk platform; the Meshy landmark (Landmark_Obra / Landmark_Garaje, see opt_landmark.py) is placed on it by the editor
    g = Glb(); base_tile(g); g.signs = []; return g

if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for v, fn, seed in (('s', build_s, 2020), ('t', build_t, 2121), ('u', build_u, 2222), ('v', build_v, 2323), ('w', build_w, 2424), ('x', build_flat, 2525), ('y', build_flat, 2626)):
        g = fn(seed); g.signs = getattr(g, 'signs', []); write_glb(g, OUT+f'block_{v}.glb'); json.dump(g.lights, open(OUT+f'block_{v}.lights.json', 'w'), indent=1); json.dump(g.signs, open(OUT+f'block_{v}.signs.json', 'w'))
        print(v, sum(len(P['i'])//3 for P in g.prims.values()), 'tris', len(g.lights), 'lights', os.path.getsize(OUT+f'block_{v}.glb')//1024, 'KB')
