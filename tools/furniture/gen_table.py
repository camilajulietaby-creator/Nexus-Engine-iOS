#!/usr/bin/env python3
"""Wooden table (4 legs + apron) with procedural wood PBR textures (albedo, metallic-roughness, normal) -> assets/models/Mesa_Madera.glb.
   Origin at the floor under the table centre, +Y up, the long side along X (1.6 m x 0.8 m, top at 0.75 m). Needs numpy + Pillow."""
import os, sys
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); TEX = os.path.join(HERE, 'tex') + os.sep; sys.path.insert(0, os.path.join(HERE, '..', 'city'))
OUT = os.path.join(HERE, '..', '..', 'assets', 'models', 'Mesa_Madera.glb')
def field(r, h, w, cells, octave_w=(1.0,)):                         # smooth value noise: random grid upsampled with bicubic
    out = np.zeros((h, w), np.float32)
    for k, a in enumerate(octave_w):
        ch, cw = max(2, int(cells[0]*2**k)), max(2, int(cells[1]*2**k)); g = r.random((ch, cw)).astype(np.float32)
        out += a*np.asarray(Image.fromarray(g).resize((w, h), Image.BICUBIC), np.float32)
    return out/sum(octave_w)
def make_textures(size=1024, planks=4):
    r = np.random.default_rng(11); H = W = size; yy = np.arange(H)[:, None].astype(np.float32)/H; xx = np.arange(W)[None, :].astype(np.float32)/W
    height = np.zeros((H, W), np.float32); tone = np.zeros((H, W), np.float32); seam = np.zeros((H, W), np.float32)
    for p in range(planks):                                              # each plank: its own ring pattern, offset and tone; grain runs along u (x)
        y0, y1 = p/planks, (p+1)/planks; m = ((yy >= y0) & (yy < y1)).astype(np.float32)
        warp = field(r, H, W, (6, 3), (1.0, .5, .25))*2.2 + field(r, H, W, (40, 2), (1.0,))*.25
        rings = np.sin(((yy-y0)*38 + warp*3.1 + r.random()*6.28)*np.pi)*.5+.5; fine = field(r, H, W, (140, 6), (1.0, .6))
        height += m*(rings*.55 + fine*.45); tone += m*(r.random()*.22 + .85 + (rings-.5)*.18 + (fine-.5)*.12)
        seam += np.exp(-((yy-y0)*H/2.2)**2)+np.exp(-((y1-yy)*H/2.2)**2)
        for _ in range(int(r.integers(0, 2))):                            # an occasional knot
            kx, ky = r.random(), y0+(y1-y0)*(.3+.4*r.random()); d = np.sqrt(((xx-kx)*1.0)**2+((yy-ky)*2.2)**2); k = np.exp(-(d/.035)**2)*m; height += k*.8; tone -= k*.35
    seam = np.clip(seam, 0, 1); light = np.array([188, 132, 78], np.float32); dark = np.array([112, 70, 38], np.float32)
    t = np.clip(tone, 0, 1.3)[..., None]; col = dark+(light-dark)*np.clip((t-.55)/.7, 0, 1.2); col = col*(1-seam[..., None]*.55)
    Image.fromarray(np.clip(col, 0, 255).astype(np.uint8)).save(TEX+'wood_albedo.jpg', quality=92)
    rough = np.clip(.62-(height-.5)*.22+seam*.25, .35, .95); mr = np.zeros((H, W, 3), np.uint8); mr[..., 1] = (rough*255).astype(np.uint8)   # G roughness, B metallic = 0
    Image.fromarray(mr).save(TEX+'wood_mr.jpg', quality=92)
    hh = height-seam*.6; gx = (np.roll(hh, -1, 1)-np.roll(hh, 1, 1))*6.0; gy = (np.roll(hh, -1, 0)-np.roll(hh, 1, 0))*6.0
    n = np.dstack([-gx, -gy, np.ones_like(gx)]); n /= np.linalg.norm(n, axis=2, keepdims=True); Image.fromarray(((n*.5+.5)*255).astype(np.uint8)).save(TEX+'wood_normal.png')
make_textures()
import gen_city_blocks as G
G.TEX = TEX
g = G.Glb(); g.mat('wood', base='wood_albedo.jpg', mr='wood_mr.jpg', nrm='wood_normal.png', rough=1.0, metal=1.0)
S = 1.2                                                             # metres per texture repeat
along = lambda f, a, b: (a/S, b/S)                                  # grain along the wall (beams, aprons)
vertical = lambda f, a, b: (b/S, a/S)                               # grain along the height (legs)
LX, LZ, TOP_Y, TH = .8, .4, .75, .05                                # half length, half width, top surface, top thickness
G.box(g, 'wood', -LX, TOP_Y-TH, -LZ, LX, TOP_Y, LZ, lambda f, a, b: (a/S, b/S) if f[0] == 'z' else (a/S*.6, b/S), top=('wood', lambda x, z: (x/S, z/S)), bottom=True)
for sx in (-1, 1):
    for sz in (-1, 1):                                                # four legs, slightly inset, thicker at the top
        cx, cz = sx*(LX-.09), sz*(LZ-.09); G.box(g, 'wood', cx-.04, 0, cz-.04, cx+.04, TOP_Y-TH, cz+.04, vertical, bottom=False)
AP = .09                                                            # apron rails under the top, joining the legs
for sz in (-1, 1): G.box(g, 'wood', -LX+.09, TOP_Y-TH-AP, sz*(LZ-.09)-.012, LX-.09, TOP_Y-TH, sz*(LZ-.09)+.012, along, bottom=False)
for sx in (-1, 1): G.box(g, 'wood', sx*(LX-.09)-.012, TOP_Y-TH-AP, -LZ+.09, sx*(LX-.09)+.012, TOP_Y-TH, LZ-.09, along, bottom=False)
G.write_glb(g, OUT); print('wrote', OUT, os.path.getsize(OUT)//1024, 'KB')
