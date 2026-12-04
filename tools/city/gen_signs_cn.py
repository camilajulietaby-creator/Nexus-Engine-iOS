#!/usr/bin/env python3
"""Chinese hanging shop signs (vertical wooden boards on chains, hanging from a wall bracket) for the city blocks.
   Output: tex/cnsigns_{albedo,emissive}.jpg (atlas, Traditional Chinese, Noto Serif CJK TC - SIL OFL), assets/models/city/sign_{0..7}.glb (origin = hinge, hangs down, board faces +-X)
   and sign_bracket.glb (origin = wall attachment, arm points +Z). The editor puts the sign under the bracket and gives it the WindSway component."""
import os, json, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
import gen_city_blocks as GB
from gen_city_blocks import Glb, write_glb, box
HERE = os.path.dirname(os.path.abspath(__file__)); TEX = HERE+'/tex/'; OUT = HERE+'/../../assets/models/city/'
FONT = '/usr/share/fonts/opentype/noto/NotoSerifCJK-Bold.ttc'
SIGNS = [('火鍋', (150, 20, 20), (255, 215, 120)), ('茶樓', (25, 60, 40), (255, 235, 170)), ('酒家', (20, 20, 24), (255, 190, 60)), ('麵館', (160, 70, 20), (255, 245, 210)),
         ('藥房', (20, 80, 60), (240, 255, 240)), ('旅館', (30, 40, 90), (255, 230, 170)), ('金鋪', (110, 15, 25), (255, 210, 80)), ('夜市', (35, 15, 60), (255, 120, 200))]
CW, CH, COLS = 256, 640, 4
def atlas():
    W, H = CW*COLS, CH*2; alb = Image.new('RGB', (W, H), (20, 20, 20)); em = Image.new('RGB', (W, H), (0, 0, 0)); f = ImageFont.truetype(FONT, 170, index=3)   # index 3 = TC face
    for k, (txt, bg, fg) in enumerate(SIGNS):
        cx, cy = (k % COLS)*CW, (k//COLS)*CH
        for img, b, c in ((alb, bg, fg), (em, tuple(int(v*.30) for v in bg), tuple(min(255, int(v*1.0)) for v in fg))):
            d = ImageDraw.Draw(img); d.rectangle([cx, cy, cx+CW-1, cy+CH-1], fill=b); d.rectangle([cx+10, cy+10, cx+CW-11, cy+CH-11], outline=c, width=7); d.rectangle([cx+22, cy+22, cx+CW-23, cy+CH-23], outline=c, width=2)
            for i, chx in enumerate(txt):
                bb = d.textbbox((0, 0), chx, font=f); d.text((cx+(CW-(bb[2]-bb[0]))//2-bb[0], cy+80+i*250-bb[1]), chx, font=f, fill=c)
    em = em.filter(ImageFilter.GaussianBlur(1.0)); alb.save(TEX+'cnsigns_albedo.jpg', quality=92); em.save(TEX+'cnsigns_emissive.jpg', quality=92)
def mats(g):
    g.mat('cnsign', base='cnsigns_albedo.jpg', em='cnsigns_emissive.jpg', rough=.55, metal=0.0, emissive=[1, 1, 1], estrength=2.2)
    g.mat('wood', color=[.16, .08, .05], rough=.7, metal=0.0); g.mat('gold', color=[.8, .55, .12], rough=.4, metal=.7); g.mat('iron', color=[.06, .06, .07], rough=.5, metal=.8); g.mat('tassel', color=[.7, .05, .05], rough=.8, metal=0.0)
def solid(g, mk, x0, y0, z0, x1, y1, z1): box(g, mk, x0, y0, z0, x1, y1, z1, lambda f, a, b: (a, b), top=(mk, lambda x, z: (x, z)))
def sign(k):
    g = Glb(); mats(g); W, T, Ht, top = .62, .07, 1.5, -.16                                               # board 0.62 m wide (along z), 7 cm thick (along x), 1.5 m tall
    solid(g, 'wood', -.05, -.06, -W/2-.03, .05, 0, W/2+.03)                                                    # top bar (hinge line at y = 0)
    for z in (-W/2+.08, W/2-.08): solid(g, 'iron', -.008, top, z-.008, .008, 0, z+.008)                        # two chains (thin bars)
    x0, x1, y0, y1, z0, z1 = -T/2, T/2, top-Ht, top, -W/2, W/2; col, row = k % COLS, k//COLS
    u0, u1, v0, v1 = col*CW/(CW*COLS), (col+1)*CW/(CW*COLS), row*CH/(CH*2), (row+1)*CH/(CH*2)
    g.quad('cnsign', [(x1, y0, z1), (x1, y0, z0), (x1, y1, z0), (x1, y1, z1)], [(u0, 1-v1), (u1, 1-v1), (u1, 1-v0), (u0, 1-v0)])                          # +X face
    g.quad('cnsign', [(x0, y0, z0), (x0, y0, z1), (x0, y1, z1), (x0, y1, z0)], [(u0, 1-v1), (u1, 1-v1), (u1, 1-v0), (u0, 1-v0)])                          # -X face
    for (a, b, c, d_) in (((x0, y0, z1), (x1, y0, z1), (x1, y1, z1), (x0, y1, z1)), ((x1, y0, z0), (x0, y0, z0), (x0, y1, z0), (x1, y1, z0)), ((x0, y1, z0), (x1, y1, z0), (x1, y1, z1), (x0, y1, z1)), ((x0, y0, z1), (x1, y0, z1), (x1, y0, z0), (x0, y0, z0))):
        g.quad('wood', [a, b, c, d_], [(0, 0), (1, 0), (1, 1), (0, 1)])                                       # board edges
    solid(g, 'tassel', -.012, y0-.22, -.012, .012, y0, .012); solid(g, 'gold', -.03, y0-.04, -.03, .03, y0, .03)  # hanging tassel
    return g
def bracket():
    g = Glb(); mats(g)
    solid(g, 'iron', -.03, -.25, -.04, .03, .25, 0)                                                              # wall plate
    solid(g, 'iron', -.025, -.03, 0, .025, .03, .95)                                                             # arm along +Z
    solid(g, 'iron', -.02, -.28, .0, .02, -.24, .02)
    # diagonal brace: a few stepped blocks from the plate down to 2/3 of the arm
    for i in range(6):
        t = i/6; solid(g, 'iron', -.015, -.25+.22*t-.02, .06+.55*t, .015, -.25+.22*t+.02, .06+.55*t+.1)
    solid(g, 'gold', -.04, -.045, .88, .04, .045, .95)                                                           # hook at the tip (the sign hangs at z = 0.91)
    return g
if __name__ == '__main__':
    atlas(); os.makedirs(OUT, exist_ok=True)
    for k in range(len(SIGNS)): write_glb(sign(k), OUT+f'sign_{k}.glb')
    write_glb(bracket(), OUT+'sign_bracket.glb')
    for n in sorted(os.listdir(OUT)):
        if n.startswith('sign_'): print(n, os.path.getsize(OUT+n)//1024, 'KB')
