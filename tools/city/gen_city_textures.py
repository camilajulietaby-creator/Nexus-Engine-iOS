#!/usr/bin/env python3
"""Procedural night-city textures (own generator, no third-party images). Output: assets/textures/city/*.jpg|png
   facade_*  : albedo + emissive + metal/rough (G=rough, B=metal) for building walls, UV in metres (tile = 18 m x 28 m)
   shop      : ground-floor shopfront strip (18 m x 4.5 m)      signs: atlas of neon signs (real Japanese text, Noto Sans CJK, SIL OFL)
   road      : 45 m x 45 m street tile baked with lane markings and crosswalks, wet asphalt;  paving / concrete: tileable"""
import numpy as np, os, sys
from PIL import Image, ImageDraw, ImageFont, ImageFilter
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tex') + os.sep
FONT = '/usr/share/fonts/opentype/noto/NotoSansCJK-Black.ttc'
def rng(s): return np.random.default_rng(s)
def noise(n, beta, seed):
    r = rng(seed); F = np.fft.fft2(r.standard_normal((n, n))); fx = np.fft.fftfreq(n)[:, None]; fy = np.fft.fftfreq(n)[None, :]; f = np.sqrt(fx*fx+fy*fy); f[0, 0] = 1
    a = np.real(np.fft.ifft2(F/(f**(beta/2))*(f > 0))); return (a-a.min())/(a.max()-a.min())
def save(a, name, q=92):
    im = Image.fromarray((np.clip(a, 0, 1)*255+.5).astype(np.uint8)); im.save(OUT+name, quality=q) if name.endswith('jpg') else im.save(OUT+name)
def hexc(h): return np.array([int(h[i:i+2], 16) for i in (1, 3, 5)], np.float32)/255

# ---------- facades ----------
def facade(name, style, seed):
    W = H = 1024; r = rng(seed); nx, ny = 6, 8                                   # 6 windows x 8 floors per tile (3 m x 3.5 m each)
    cw, ch = W//nx, H//ny
    wall = {'office': hexc('#8d949c'), 'apartment': hexc('#c9c2b4'), 'tile': hexc('#b0a392'), 'dark': hexc('#4d5259'), 'glass': hexc('#4f6a80'), 'house': hexc('#d9cdb6'), 'industrial': hexc('#7f8b86')}[style]
    alb = np.ones((H, W, 3), np.float32)*wall; n1 = noise(W, 2.4, seed+1); n2 = noise(W, .6, seed+2)
    alb *= (.82+.3*n1[..., None])*(.94+.12*n2[..., None])
    em = np.zeros((H, W, 3), np.float32); mr = np.zeros((H, W, 3), np.float32); mr[..., 1] = .72; mr[..., 2] = 0.0
    if style == 'tile':                                                         # tile grout grid
        g = ((np.arange(W) % 16) < 1)[None, :] | ((np.arange(H) % 16) < 1)[:, None]; alb[g] *= .72
    im = Image.fromarray((alb*255).astype(np.uint8)); d = ImageDraw.Draw(im); dm = ImageDraw.Draw(Image.new('RGB', (1, 1)))
    emi = Image.new('RGB', (W, H), (0, 0, 0)); de = ImageDraw.Draw(emi); mri = Image.fromarray((mr*255).astype(np.uint8)); dmr = ImageDraw.Draw(mri)
    warm = [(255, 210, 140), (255, 190, 110), (255, 226, 170)]; cool = [(205, 228, 255), (230, 240, 255)]
    for j in range(ny):
        for i in range(nx):
            x0, y0 = i*cw, j*ch
            if style == 'industrial' and j not in (1, 2): continue                                          # corrugated wall, only a high strip of windows
            if style == 'glass':
                wx0, wy0, wx1, wy1 = x0+2, y0+int(ch*.05), x0+cw-2, y0+int(ch*.95)                        # curtain wall: nearly full-height glass
            elif style == 'house':
                wx0, wy0, wx1, wy1 = x0+int(cw*.3), y0+int(ch*.22), x0+int(cw*.7), y0+int(ch*.72)
            elif style == 'industrial':
                wx0, wy0, wx1, wy1 = x0+8, y0+int(ch*.3), x0+cw-8, y0+int(ch*.62)
            elif style == 'office':
                wx0, wy0, wx1, wy1 = x0+4, y0+int(ch*.12), x0+cw-4, y0+int(ch*.88)                  # wide glass band per floor
            elif style == 'apartment':
                wx0, wy0, wx1, wy1 = x0+int(cw*.18), y0+int(ch*.16), x0+int(cw*.82), y0+int(ch*.6)      # window + balcony below
            else:
                wx0, wy0, wx1, wy1 = x0+int(cw*.2), y0+int(ch*.2), x0+int(cw*.8), y0+int(ch*.78)
            glass = (22, 30, 40) if style != 'dark' else (14, 18, 24)
            if style == 'glass': glass = (46, 78, 104)
            d.rectangle([wx0-3, wy0-3, wx1+3, wy1+3], fill=(60, 64, 70))                              # frame
            d.rectangle([wx0, wy0, wx1, wy1], fill=glass)
            dmr.rectangle([wx0, wy0, wx1, wy1], fill=(0, 12, 0))                                       # glass: smooth
            lit = r.random() < .38
            if lit:
                c = warm[r.integers(len(warm))] if r.random() < .75 else cool[r.integers(len(cool))]; k = .55+.45*r.random()
                de.rectangle([wx0, wy0, wx1, wy1], fill=tuple(int(v*k) for v in c))
                if style == 'apartment' and r.random() < .5: de.rectangle([wx0, wy0, wx0+(wx1-wx0)//3, wy1], fill=tuple(int(v*k*.45) for v in c))   # curtain
                if r.random() < .3: de.rectangle([wx0+(wx1-wx0)//2-2, wy0, wx0+(wx1-wx0)//2+2, wy1], fill=(0, 0, 0))                                   # mullion in front of the light
                d.rectangle([wx0, wy0, wx1, wy1], fill=tuple(int(v*.25*k) for v in c))                 # lit glass is brighter in the albedo too
            if style == 'house':
                for sx_ in (wx0-int(cw*.12), wx1+3): d.rectangle([sx_, wy0, sx_+int(cw*.09), wy1], fill=(70, 98, 82))          # green shutters
                d.rectangle([wx0-6, wy1+3, wx1+6, wy1+9], fill=(150, 140, 126))                                               # sill
            if style == 'glass': d.line([(wx0+(wx1-wx0)//2, wy0), (wx0+(wx1-wx0)//2, wy1)], fill=(60, 66, 74), width=3)
            if style == 'office': d.line([(wx0+(wx1-wx0)//2, wy0), (wx0+(wx1-wx0)//2, wy1)], fill=(70, 74, 80), width=3)
            if style == 'apartment':
                d.rectangle([x0+int(cw*.1), y0+int(ch*.62), x0+int(cw*.9), y0+int(ch*.64)], fill=(84, 88, 92))   # balcony rail
                for bx in range(x0+int(cw*.1), x0+int(cw*.9), 9): d.line([(bx, y0+int(ch*.64)), (bx, y0+int(ch*.9))], fill=(84, 88, 92), width=2)
                dmr.rectangle([x0+int(cw*.1), y0+int(ch*.62), x0+int(cw*.9), y0+int(ch*.9)], fill=(0, 120, 255)) if False else None
            if style in ('tile', 'dark') and r.random() < .15: d.rectangle([wx0, wy1+4, wx1, wy1+14], fill=(120, 122, 124))               # AC unit / ledge
    alb = np.asarray(im, np.float32)/255*(.9+.2*noise(W, 1.8, seed+5)[..., None])
    if style == 'industrial': alb *= (.8+.2*np.sin(np.arange(W)*2*np.pi/10)[None, :, None])               # corrugated sheets
    # streaks of dirt under ledges
    st = noise(W, .3, seed+6); st = np.roll(np.clip((st-.5)*2, 0, 1), 0, 0); alb *= (1-.18*(np.asarray(Image.fromarray((st*255).astype(np.uint8)).resize((W, H)).filter(ImageFilter.GaussianBlur(1)), np.float32)/255*.8)[..., None])
    mr_a = np.asarray(mri, np.float32)/255; mr_a[..., 1] = np.where(mr_a[..., 1] < .1, mr_a[..., 1], .55+.4*n1); mr_a[..., 2] = np.where(mr_a[..., 1] < .1, .85 if style == 'glass' else 0.0, 0.35 if style == 'industrial' else 0.0)
    save(alb, f'{name}_albedo.jpg'); save(np.asarray(emi, np.float32)/255, f'{name}_emissive.jpg'); save(mr_a, f'{name}_mr.jpg')

# ---------- shop front (18 m x 4.5 m) + signs atlas ----------
def shop(seed=7):
    W, H = 2048, 512; r = rng(seed); alb = Image.new('RGB', (W, H), (70, 72, 76)); em = Image.new('RGB', (W, H), (0, 0, 0)); mr = Image.new('RGB', (W, H), (0, 150, 0))
    d = ImageDraw.Draw(alb); de = ImageDraw.Draw(em); dm = ImageDraw.Draw(mr); n = 4; sw = W//n
    cols = [(255, 200, 120), (190, 225, 255), (255, 170, 190), (210, 255, 190)]
    for i in range(n):
        x0 = i*sw; c = cols[i % 4]
        d.rectangle([x0+30, 150, x0+sw-30, H-24], fill=(26, 32, 40)); dm.rectangle([x0+30, 150, x0+sw-30, H-24], fill=(0, 10, 0))
        de.rectangle([x0+34, 154, x0+sw-34, H-28], fill=tuple(int(v*.7) for v in c))                                  # bright interior
        for sy in (230, 330):                                                                                           # shelves / counter silhouettes
            d.rectangle([x0+50, sy, x0+sw-50, sy+10], fill=(40, 40, 44)); de.rectangle([x0+50, sy, x0+sw-50, sy+10], fill=(30, 25, 20))
        for k in range(14):
            bx = x0+60+k*((sw-120)//14); by = 190+int(r.integers(0, 3))*100; de.rectangle([bx, by, bx+22, by+60], fill=tuple(int(v*(.3+.5*r.random())) for v in cols[int(r.integers(4))]))
        d.rectangle([x0+sw//2-3, 150, x0+sw//2+3, H-24], fill=(70, 74, 80)); de.rectangle([x0+sw//2-3, 150, x0+sw//2+3, H-24], fill=(0, 0, 0))   # door mullion
        d.rectangle([x0+20, 110, x0+sw-20, 150], fill=(150, 40, 40) if i % 2 == 0 else (40, 70, 120))                   # awning
    save(np.asarray(alb, np.float32)/255, 'shop_albedo.jpg'); save(np.asarray(em, np.float32)/255, 'shop_emissive.jpg'); save(np.asarray(mr, np.float32)/255, 'shop_mr.jpg')
SIGNS = [('居酒屋', '#ff2d55'), ('ラーメン', '#ffb020'), ('カラオケ', '#c040ff'), ('コンビニ', '#20d0ff'), ('薬局', '#30e070'), ('ホテル', '#ff5ac8'), ('焼肉', '#ff4020'), ('パチンコ', '#ffe040'),
         ('バー', '#4080ff'), ('喫茶', '#ff9060'), ('寿司', '#ff3050'), ('二十四時間', '#40ffd0')]
def signs():
    CW, CH, cols, rows = 256, 1024, 8, 2; W, H = CW*cols, CH*rows; alb = Image.new('RGB', (W, H), (20, 20, 24)); em = Image.new('RGB', (W, H), (0, 0, 0))
    f = ImageFont.truetype(FONT, 150, index=2)   # JP face
    rects = {}
    for k, (txt, col) in enumerate(SIGNS):
        cx, cy = (k % cols)*CW, (k//cols)*CH; c = tuple(int(col[i:i+2], 16) for i in (1, 3, 5))
        for img, bg, fg in ((alb, tuple(int(v*.18) for v in c), tuple(int(v*.9) for v in c)), (em, tuple(int(v*.35) for v in c), (255, 255, 255))):
            d = ImageDraw.Draw(img); d.rectangle([cx+6, cy+6, cx+CW-6, cy+CH-6], fill=bg, outline=fg, width=8)
            y = cy+40
            for chx in txt:                                                                                             # vertical text, one character per line
                bb = d.textbbox((0, 0), chx, font=f); d.text((cx+(CW-(bb[2]-bb[0]))//2-bb[0], y-bb[1]), chx, font=f, fill=fg); y += 175
                if y > cy+CH-170: break
        rects[txt] = (cx/W, cy/H, (cx+CW)/W, (cy+CH)/H)
    em = em.filter(ImageFilter.GaussianBlur(1.2)); save(np.asarray(alb, np.float32)/255, 'signs_albedo.jpg'); save(np.asarray(em, np.float32)/255, 'signs_emissive.jpg')
    import json; json.dump({'cols': cols, 'rows': rows, 'rects': rects}, open(OUT+'signs_atlas.json', 'w'), ensure_ascii=False, indent=1)

# ---------- road tile 45 m x 45 m (2048 px = 2.2 cm/px) ----------
def road():
    N = 2048; px = N/45.0; r = rng(3)
    base = np.ones((N, N, 3), np.float32)*hexc('#2b2d31'); n = noise(N, 1.6, 31); g = noise(N, .15, 32)
    alb = base*(.7+.6*n[..., None])*(.85+.3*g[..., None]); rough = .22+.25*noise(N, 1.2, 33)
    pud = noise(N, 2.8, 34); puddle = np.clip((pud-.5)*7, 0, 1); alb *= (1-.35*puddle[..., None]); rough = rough*(1-puddle)+.04*puddle        # wet puddles: dark + mirror-like
    im = Image.fromarray((np.clip(alb, 0, 1)*255).astype(np.uint8)); d = ImageDraw.Draw(im); m = lambda v: int(v*px)
    road_w = 6.0; sw = 3.0                                                                                   # road half-width (to the tile edge) 6 m, sidewalk 3 m inside it
    white, yellow = (214, 214, 208), (222, 178, 50)
    for side in range(4):                                                                                    # edge lines + centre dashes along each tile edge
        pass
    # centre line of the street runs ON the tile edge: dashed, 0.15 m inside each tile
    def dash(x0, y0, x1, y1, w, col):
        d.rectangle([m(x0), m(y0), m(x1), m(y1)], fill=col)
    for t in np.arange(10.0, 35.0, 4.0):                                                                     # (corners 0..10 and 35..45 are the intersection)
        for e in (0, 1):
            ee = 0.0 if e == 0 else 45-.15
            dash(ee, t, ee+.15, t+2.0, .15, yellow); dash(t, ee, t+2.0, ee+.15, .15, yellow)
    for side in range(4):                                                                                    # crosswalks across each arm, in the middle of the side
        for k in range(9):
            a = 14.5+k*1.8
            dash(0.6, a, 5.4, a+.9, 0, white); dash(45-5.4, a, 45-.6, a+.9, 0, white); dash(a, 0.6, a+.9, 5.4, 0, white); dash(a, 45-5.4, a+.9, 45-.6, 0, white)
    for e in (0, 1):                                                                                         # stop lines
        pass
    a = np.asarray(im, np.float32)/255; a *= (1-.12*noise(N, .5, 35)[..., None]); rr = np.where(np.asarray(im, np.float32).sum(2) > 300, np.minimum(rough, .35), rough)
    save(a, 'road_albedo.jpg'); mr = np.zeros((N, N, 3), np.float32); mr[..., 1] = np.clip(rr, 0.02, 1); save(mr, 'road_mr.jpg')
def roof(seed=51):
    N = 512; yy, xx = np.mgrid[0:N, 0:N]; n = noise(N, 1.8, seed); a = np.ones((N, N, 3), np.float32)*hexc('#4a4f58')*(.8+.4*n[..., None])
    row = (yy % 32); a *= (.82+.18*np.sin(row/32*np.pi))[..., None]; a[(row < 2)] *= .55; stag = ((yy//32) % 2)*16; a[(((xx+stag) % 32) < 2)] *= .7; save(a, 'roof_albedo.jpg')

# ---------- wall materials with real relief (albedo + normal map + rough/metal): 4 m x 4 m tiles ----------
def normal_from_height(h, strength):
    gx = (np.roll(h, -1, 1)-np.roll(h, 1, 1))*.5; gy = (np.roll(h, -1, 0)-np.roll(h, 1, 0))*.5                 # periodic: the tile stays seamless
    n = np.dstack([-gx*strength, gy*strength, np.ones_like(h)]); n /= np.linalg.norm(n, axis=2, keepdims=True); return (n*.5+.5).astype(np.float32)
def streaks(N, seed):
    r = rng(seed); col = noise(N, 2.6, seed)[0:1, :]; fall = noise(N, 1.3, seed+1); return np.clip(col*(.4+.9*fall)-.35, 0, 1)         # rain streaks running down the wall
def save_small(a, name, n=512):                                                                             # relief / material maps need less resolution than the albedo: smaller files, same look
    im = Image.fromarray((np.clip(a, 0, 1)*255+.5).astype(np.uint8)).resize((n, n), Image.LANCZOS); im.save(OUT+name) if name.endswith('png') else im.save(OUT+name, quality=92)
def walls():
    N = 1024; yy, xx = np.mgrid[0:N, 0:N]; fine = noise(N, 2.2, 61); med = noise(N, 1.0, 62)
    # concrete: 2 m panels with groove seams + tie holes
    h = .15*fine+.1*med; seam = ((xx % 512) < 4) | ((yy % 512) < 4); h = np.where(seam, -.9, h)
    for cx in (128, 384, 640, 896):
        for cy in (128, 384, 640, 896): h = np.where((xx-cx)**2+(yy-cy)**2 < 36, -.8, h)
    a = np.ones((N, N, 3), np.float32)*hexc('#a9a9a4')*(.82+.36*med[..., None])*(.94+.12*fine[..., None]); a *= (1-.3*streaks(N, 63))[..., None]; a[seam] *= .62
    mr = np.zeros((N, N, 3), np.float32); mr[..., 1] = np.clip(.78+.18*fine-.1*streaks(N, 63), 0, 1)
    save(a, 'wall_concrete_albedo.jpg'); save_small(normal_from_height(h, 2.4), 'wall_concrete_normal.png'); save_small(mr, 'wall_concrete_mr.jpg')
    # brick: 16 bricks across 4 m, 48 courses, running bond
    rows = np.floor(yy*48/N).astype(int); fy = (yy*48/N) % 1; fx = ((xx*16/N)+(rows % 2)*.5) % 1; cols = np.floor((xx*16/N)+(rows % 2)*.5).astype(int) % 16
    mortar = (fy < .14) | (fx < .05); r_ = rng(64); tone = r_.random((48, 16)).astype(np.float32); t = tone[rows, cols]
    h = np.where(mortar, -.9, .05+.15*fine+.12*(t-.5)); base = hexc('#8c4a38')*(.7+.6*t[..., None])*(.9+.2*fine[..., None])
    a = np.where(mortar[..., None], hexc('#a09a90')[None, None, :]*(.8+.3*fine[..., None]), base); a *= (1-.35*streaks(N, 65))[..., None]
    mr = np.zeros((N, N, 3), np.float32); mr[..., 1] = np.where(mortar, .95, .8-.1*t)
    save(a, 'wall_brick_albedo.jpg'); save_small(normal_from_height(h, 3.0), 'wall_brick_normal.png'); save_small(mr, 'wall_brick_mr.jpg')
    # stucco / plaster: pale, fine grain, soft stains (tinted per building through the material colour)
    h = .5*fine+.3*noise(N, .5, 66)+.2*med; a = np.ones((N, N, 3), np.float32)*hexc('#e2d9c6')*(.9+.2*med[..., None])*(.95+.1*noise(N, .4, 67)[..., None]); a *= (1-.28*streaks(N, 68))[..., None]
    mr = np.zeros((N, N, 3), np.float32); mr[..., 1] = np.clip(.85+.1*fine, 0, 1)
    save(a, 'wall_plaster_albedo.jpg'); save_small(normal_from_height(h, 1.6), 'wall_plaster_normal.png'); save_small(mr, 'wall_plaster_mr.jpg')
def paving():
    N = 1024; a = np.ones((N, N, 3), np.float32)*hexc('#8a8780'); t = 64; yy, xx = np.mgrid[0:N, 0:N]
    g = ((xx % t) < 3) | ((yy % t) < 3); n = noise(N, 1.5, 41); a *= (.8+.4*n[..., None])*(.92+.16*noise(N, .3, 42)[..., None]); a[g] *= .55; save(a, 'paving_albedo.jpg')
    c = np.ones((N, N, 3), np.float32)*hexc('#9a9a96')*(.78+.4*noise(N, 1.6, 43)[..., None])*(.9+.2*noise(N, .3, 44)[..., None]); save(c, 'concrete_albedo.jpg')
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for nm, st, sd in (('facade_office', 'office', 11), ('facade_apartment', 'apartment', 12), ('facade_tile', 'tile', 13), ('facade_dark', 'dark', 14), ('facade_glass', 'glass', 15), ('facade_house', 'house', 16), ('facade_industrial', 'industrial', 17)): facade(nm, st, sd)
    shop(); signs(); road(); paving(); roof(); walls(); print('ok', sorted(os.listdir(OUT)))
