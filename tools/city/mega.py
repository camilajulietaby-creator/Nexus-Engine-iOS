"""Megatowers (Blade Runner 2049 x Tokyo Ghoul): colossal stepped towers that flare out over the street so the ground level stays a dark canyon.
   Ground footprint (and so the nav grid, which only reads 0..6 m) is untouched: everything new is above y = ~35 m.
   Cheap by design: upper tiers are plain textured boxes (windows come from the facade textures), not per-window geometry."""
import numpy as np
import gen_city_blocks as G

NEON = {'cyan': ([.0, .0, .0], [.15, .85, 1.0]), 'mag': ([.0, .0, .0], [1.0, .12, .55]), 'amber': ([.0, .0, .0], [1.0, .62, .18]), 'red': ([.0, .0, .0], [1.0, .05, .05]), 'white': ([.0, .0, .0], [.85, .93, 1.0])}

def mats(g):
    for k, (c, e) in NEON.items(): g.mat('mn_'+k, color=c, rough=.5, metal=0.0, emissive=e, estrength=7.0)
    g.mat('mega_dark', color=[.05, .055, .065], rough=.35, metal=.9)

def tier(g, key, x0, z0, x1, z1, ya, yb, ou, ov):
    uvf = lambda f, a, b: ((a+ou)/18.0, (b+ov)/28.0)
    G.box(g, key, x0, ya, z0, x1, yb, z1, uvf, top=('mega_dark', lambda x, z: (x/6, z/6)))

def strips(g, x0, z0, x1, z1, ya, yb, col, rng, n=4):
    """glowing vertical light strips on the corners (and a couple mid-face) of a tier"""
    k = 'mn_'+col; w = .55
    for (px, pz, sx, sz) in ((x0, z0, -1, -1), (x1, z0, 1, -1), (x0, z1, -1, 1), (x1, z1, 1, 1)):
        G.box(g, k, px-(w if sx < 0 else 0), ya, pz-(w if sz < 0 else 0), px+(w if sx > 0 else 0), yb, pz+(w if sz > 0 else 0), lambda f, a, b: (0, 0), top=(k, lambda x, z: (0, 0)))
    for _ in range(n):                                                                                   # slim strips along the faces, random column
        face = int(rng.integers(4)); t = float(rng.uniform(.2, .8)); h0 = ya+float(rng.uniform(0, .25))*(yb-ya); h1 = h0+float(rng.uniform(.3, .7))*(yb-ya)
        if face == 0: x = x0+t*(x1-x0); G.box(g, k, x, h0, z1, x+.3, h1, z1+.12, lambda f, a, b: (0, 0))
        elif face == 2: x = x0+t*(x1-x0); G.box(g, k, x, h0, z0-.12, x+.3, h1, z0, lambda f, a, b: (0, 0))
        elif face == 1: z = z0+t*(z1-z0); G.box(g, k, x1, h0, z, x1+.12, h1, z+.3, lambda f, a, b: (0, 0))
        else: z = z0+t*(z1-z0); G.box(g, k, x0-.12, h0, z, x0, h1, z+.3, lambda f, a, b: (0, 0))

def holo(g, rng, x0, z0, x1, z1, ya, yb, atlas):
    """huge holographic ad panel on a street face of the shaft (signs atlas, emissive)"""
    names = list(atlas['rects'].keys()); nm = names[int(rng.integers(len(names)))]; u0, v0, u1, v1 = atlas['rects'][nm]
    sw, sh = 7.0, 22.0; sy = ya+float(rng.uniform(.1, .5))*(yb-ya-sh); face = int(rng.integers(4)); o = .5
    if face == 0: sx = float(rng.uniform(x0+1, x1-1-sw)); p = [(sx, sy, z1+o), (sx+sw, sy, z1+o), (sx+sw, sy+sh, z1+o), (sx, sy+sh, z1+o)]
    elif face == 1: sz = float(rng.uniform(z0+1, z1-1-sw)); p = [(x1+o, sy, sz+sw), (x1+o, sy, sz), (x1+o, sy+sh, sz), (x1+o, sy+sh, sz+sw)]
    elif face == 2: sx = float(rng.uniform(x0+1, x1-1-sw)); p = [(sx+sw, sy, z0-o), (sx, sy, z0-o), (sx, sy+sh, z0-o), (sx+sw, sy+sh, z0-o)]
    else: sz = float(rng.uniform(z0+1, z1-1-sw)); p = [(x0-o, sy, sz), (x0-o, sy, sz+sw), (x0-o, sy+sh, sz+sw), (x0-o, sy+sh, sz)]
    g.quad('signs', p, [(u0, 1-v1), (u1, 1-v1), (u1, 1-v0), (u0, 1-v0)])

def megatower(g, r, lot, y_base, H, style_key, atlas, col, flare=6.0):
    """y_base = roof of the detailed lower floors; H = total height above the ground (m)"""
    x0, z0, x1, z1 = lot; mats(g); ou, ov = float(r.random()*18), float(r.random()*28)
    fx, fz = flare, flare                                                                                      # flare: how far the upper block overhangs the street
    X0, Z0, X1, Z1 = max(2.5, x0-fx), max(2.5, z0-fz), min(42.5, x1+fx), min(42.5, z1+fz)
    hh = H-y_base; yc = y_base
    # 1. cantilevered podium slab (dark underside + glowing edge band) and the flared lower tier
    tier(g, 'mega_dark', X0, Z0, X1, Z1, yc, yc+2.2, 0, 0); yc += 2.2
    t1 = yc+hh*.28; tier(g, style_key, X0, Z0, X1, Z1, yc, t1, ou, ov); strips(g, X0, Z0, X1, Z1, yc, t1, col, r, 3); yc = t1
    # 2. main shaft, inset
    ins = 3.0; sx0, sz0, sx1, sz1 = X0+ins, Z0+ins, X1-ins, Z1-ins
    tier(g, 'mega_dark', X0+.8, Z0+.8, X1-.8, Z1-.8, yc, yc+1.2, 0, 0); yc += 1.2
    t2 = yc+hh*.40; tier(g, style_key, sx0, sz0, sx1, sz1, yc, t2, ou+3, ov); strips(g, sx0, sz0, sx1, sz1, yc, t2, col, r, 4)
    holo(g, r, sx0, sz0, sx1, sz1, yc, t2, atlas); holo(g, r, sx0, sz0, sx1, sz1, yc, t2, atlas); yc = t2
    # 3. upper tier, inset again
    ux0, uz0, ux1, uz1 = sx0+4, sz0+4, sx1-4, sz1-4
    if ux1-ux0 < 5 or uz1-uz0 < 5: ux0, uz0, ux1, uz1 = sx0+1.5, sz0+1.5, sx1-1.5, sz1-1.5
    tier(g, 'mega_dark', sx0+1, sz0+1, sx1-1, sz1-1, yc, yc+1.0, 0, 0); yc += 1.0
    t3 = yc+hh*.22; tier(g, style_key, ux0, uz0, ux1, uz1, yc, t3, ou+7, ov); strips(g, ux0, uz0, ux1, uz1, yc, t3, 'amber' if col != 'amber' else 'mag', r, 2); yc = t3
    # 4. crown: dark cap, spire, aviation beacon
    cx, cz = (ux0+ux1)/2, (uz0+uz1)/2; tier(g, 'mega_dark', ux0+1, uz0+1, ux1-1, uz1-1, yc, yc+3.0, 0, 0); yc += 3.0
    G.box(g, 'metal', cx-.35, yc, cz-.35, cx+.35, yc+(H-yc)+14, cz+.35, lambda f, a, b: (a, b))
    G.box(g, 'mn_red', cx-.6, yc+(H-yc)+14, cz-.6, cx+.6, yc+(H-yc)+15.2, cz+.6, lambda f, a, b: (0, 0), top=('mn_red', lambda x, z: (0, 0)))
    g.lights.insert(0, dict(pos=[float((X0+X1)/2), float(y_base-1.5), float(Z1-1.0)], color=[.25, .85, 1.0] if col == 'cyan' else [1.0, .2, .6], intensity=40.0, range=22.0, kind='neon'))   # glow under the overhang, spills onto the wet street
    return H


def megahq(g, r, lot, y_base, H):
    """CCG headquarters: a black monolith (Tyrell/Wallace feel), cold white light strips, giant red alert screens, flared crown with a helipad."""
    x0, z0, x1, z1 = lot; mats(g); ou, ov = float(r.random()*18), float(r.random()*28)
    yc = y_base; hh = H-y_base
    tier(g, 'mega_dark', x0-.8, z0-.8, x1+.8, z1+.8, yc, yc+2.0, 0, 0); yc += 2.0                          # cantilever collar
    t1 = yc+hh*.72; tier(g, 'fac_dark', x0, z0, x1, z1, yc, t1, ou, ov)                                      # the monolith
    strips(g, x0, z0, x1, z1, yc, t1, 'white', r, 6)
    for face in range(4):                                                                                   # giant alert screens (red) high on every face
        sh = 26.0; sy = t1-sh-8.0; sw = 9.0; o = .45
        if face == 0: cx = (x0+x1)/2-sw/2; p = [(cx, sy, z1+o), (cx+sw, sy, z1+o), (cx+sw, sy+sh, z1+o), (cx, sy+sh, z1+o)]
        elif face == 2: cx = (x0+x1)/2-sw/2; p = [(cx+sw, sy, z0-o), (cx, sy, z0-o), (cx, sy+sh, z0-o), (cx+sw, sy+sh, z0-o)]
        elif face == 1: cz = (z0+z1)/2-sw/2; p = [(x1+o, sy, cz+sw), (x1+o, sy, cz), (x1+o, sy+sh, cz), (x1+o, sy+sh, cz+sw)]
        else: cz = (z0+z1)/2-sw/2; p = [(x0-o, sy, cz), (x0-o, sy, cz+sw), (x0-o, sy+sh, cz+sw), (x0-o, sy+sh, cz)]
        g.quad('mn_red', p, [(0, 0), (1, 0), (1, 1), (0, 1)])
    yc = t1
    X0, Z0, X1, Z1 = x0-5, z0-5, x1+5, z1+5                                                                  # flared crown / helipad deck
    tier(g, 'mega_dark', X0, Z0, X1, Z1, yc, yc+3.0, 0, 0); strips(g, X0, Z0, X1, Z1, yc, yc+3.0, 'red', r, 2); yc += 3.0
    cx, cz = (X0+X1)/2, (Z0+Z1)/2
    G.box(g, 'mn_white', cx-5, yc, cz-5, cx+5, yc+.12, cz+5, lambda f, a, b: (0, 0), top=('mn_white', lambda x, z: (0, 0)))   # helipad plate
    G.box(g, 'mn_red', cx-3.5, yc+.12, cz-.5, cx+3.5, yc+.2, cz+.5, lambda f, a, b: (0, 0), top=('mn_red', lambda x, z: (0, 0)))     # "H" bars
    G.box(g, 'mn_red', cx-3.5, yc+.12, cz-3.5, cx-2.5, yc+.2, cz+3.5, lambda f, a, b: (0, 0), top=('mn_red', lambda x, z: (0, 0)))
    G.box(g, 'mn_red', cx+2.5, yc+.12, cz-3.5, cx+3.5, yc+.2, cz+3.5, lambda f, a, b: (0, 0), top=('mn_red', lambda x, z: (0, 0)))
    G.box(g, 'metal', cx+X1-cx-3, yc, cz-.3, cx+X1-cx-2.4, yc+40, cz+.3, lambda f, a, b: (a, b))              # comms mast
    G.box(g, 'mn_red', cx+X1-cx-3.3, yc+40, cz-.6, cx+X1-cx-2.1, yc+41.2, cz+.6, lambda f, a, b: (0, 0), top=('mn_red', lambda x, z: (0, 0)))
    g.lights.insert(0, dict(pos=[float((x0+x1)/2), float(y_base-1.0), float(z1+2.5)], color=[.85, .93, 1.0], intensity=46.0, range=24.0, kind='neon'))   # cold white wash on the street
    return H
