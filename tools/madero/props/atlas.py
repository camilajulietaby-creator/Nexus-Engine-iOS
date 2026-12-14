#!/usr/bin/env python3
"""Generates the shared textures of the Madero props (assets/textures/madero/prop_*):
   prop_atlas.png (albedo 512, 8x8 cells of 64 px), prop_atlas_mr.png (G=roughness, B=metallic), prop_atlas_e.png (emissive),
   prop_foliage.png (RGBA 512, 4x4 cells of 128 px, alpha-tested leaf / flower cards).  Deterministic (seeded)."""
import os
import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__)); TEXDIR = os.path.abspath(os.path.join(HERE, '..', '..', '..', 'assets', 'textures', 'madero'))
GRID, CELL_PX = 16, 32; FGRID, FCELL_PX = 4, 128
# name: (rgb, roughness, metallic, emissive rgb or None, pattern, extra)
_C = [
 ('iron_dark', (44, 46, 50), .55, .85, None, 'solid', None), ('iron_green', (34, 76, 60), .5, .7, None, 'solid', None), ('brass', (196, 154, 72), .35, .9, None, 'solid', None),
 ('chrome', (204, 208, 214), .25, 1.0, None, 'solid', None), ('rubber', (26, 26, 29), .9, 0, None, 'solid', None), ('wood', (156, 104, 62), .75, 0, None, 'wood', None),
 ('wood_dark', (98, 62, 40), .8, 0, None, 'wood', None), ('stone', (152, 147, 140), .9, 0, None, 'solid', None),
 ('concrete', (172, 170, 162), .92, 0, None, 'solid', None), ('bark', (96, 72, 52), .95, 0, None, 'bark', None), ('bark_light', (142, 118, 92), .95, 0, None, 'bark', None),
 ('bark_green', (118, 128, 92), .95, 0, None, 'bark', None),
 ('paint_white', (236, 236, 231), .5, 0, None, 'solid', None), ('paint_red', (192, 42, 42), .45, 0, None, 'solid', None), ('paint_yellow', (238, 192, 40), .45, 0, None, 'solid', None),
 ('paint_blue', (42, 92, 172), .45, 0, None, 'solid', None), ('paint_green', (52, 132, 74), .5, 0, None, 'solid', None), ('paint_orange', (228, 124, 44), .5, 0, None, 'solid', None),
 ('paint_black', (26, 26, 30), .35, .2, None, 'solid', None), ('paint_grey', (122, 128, 134), .5, .1, None, 'solid', None), ('paint_cream', (228, 212, 172), .55, 0, None, 'solid', None),
 ('paint_teal', (38, 150, 150), .45, 0, None, 'solid', None), ('paint_pink', (222, 120, 160), .5, 0, None, 'solid', None), ('paint_navy', (28, 44, 92), .4, .1, None, 'solid', None),
 ('glass', (58, 88, 108), .08, 0, None, 'glass', None), ('glass_light', (118, 156, 176), .1, 0, None, 'glass', None),
 ('lamp_e', (255, 214, 140), .3, 0, (255, 190, 100), 'lamp', None), ('mate_green', (74, 98, 42), .6, 0, (40, 90, 30), 'solid', None),
 ('awning', (214, 56, 48), .8, 0, None, 'stripes', (246, 240, 226)), ('checker', (240, 192, 36), .45, 0, None, 'checker', (24, 24, 26)),
 ('bus_stripe', (46, 112, 190), .45, 0, None, 'stripes', (240, 240, 236)), ('paper', (240, 236, 224), .9, 0, None, 'solid', None),
 ('figurita', (240, 190, 50), .4, 0, (255, 190, 60), 'figurita', None), ('figurita_back', (46, 100, 190), .5, 0, (60, 120, 255), 'figback', None),
 ('gold_e', (255, 200, 70), .3, .3, (255, 190, 60), 'solid', None), ('cyan_e', (90, 235, 210), .3, 0, (60, 230, 200), 'solid', None),
 ('leather', (112, 64, 42), .7, 0, None, 'solid', None), ('bag_yellow', (246, 206, 52), .6, 0, None, 'solid', None), ('taxi_yellow', (244, 200, 20), .35, .15, None, 'solid', None),
 ('steel', (146, 150, 156), .4, .9, None, 'solid', None), ('tail_e', (255, 40, 30), .3, 0, (255, 30, 20), 'solid', None), ('head_e', (255, 250, 230), .2, 0, (255, 245, 215), 'solid', None),
 ('amber_e', (255, 170, 40), .3, 0, (255, 150, 20), 'solid', None), ('plank', (178, 138, 88), .8, 0, None, 'wood', None), ('hull_white', (232, 234, 232), .4, 0, None, 'solid', None),
 ('hull_blue', (36, 86, 150), .4, 0, None, 'solid', None), ('hull_red', (176, 48, 40), .4, 0, None, 'solid', None), ('sign_blue', (30, 98, 170), .5, .1, None, 'sign', None),
 ('postcard_a', (240, 150, 90), .8, 0, None, 'postcard', 0), ('postcard_b', (90, 170, 220), .8, 0, None, 'postcard', 1), ('postcard_c', (120, 190, 110), .8, 0, None, 'postcard', 2),
 ('mag_a', (220, 80, 80), .8, 0, None, 'mag', 0), ('mag_b', (80, 140, 220), .8, 0, None, 'mag', 1), ('mag_c', (240, 200, 60), .8, 0, None, 'mag', 2), ('mag_d', (90, 190, 120), .8, 0, None, 'mag', 3),
 ('car_teal', (52, 134, 142), .3, .35, None, 'solid', None), ('car_red', (176, 36, 44), .3, .35, None, 'solid', None), ('car_silver', (176, 180, 186), .3, .5, None, 'solid', None),
 ('coal_e', (60, 20, 10), .9, 0, (255, 90, 20), 'coal', None), ('sausage', (150, 70, 48), .6, 0, None, 'solid', None), ('bus_white', (232, 234, 236), .4, .1, None, 'solid', None),
 ('bus_blue', (30, 76, 150), .4, .1, None, 'solid', None), ('bus_red', (186, 38, 38), .4, .1, None, 'solid', None), ('plate', (232, 232, 228), .5, 0, None, 'solid', None),
 ('grass_dark', (46, 80, 44), .95, 0, None, 'solid', None), ('tan', (200, 170, 130), .8, 0, None, 'solid', None),
]
CELLS = {c[0]: c for c in _C}; CELL_INDEX = {c[0]: i for i, c in enumerate(_C)}
assert len(_C) <= GRID * GRID
_F = ['willow', 'leaf', 'ceibo', 'pink', 'palo_leaf', 'willow_tip']
FOLIAGE = _F; FOLIAGE_INDEX = {n: i for i, n in enumerate(_F)}

def _cell(spec, i):
    name, col, rough, metal, emis, pat, extra = spec; rng = np.random.default_rng(1000 + i); N = CELL_PX
    col = np.array(col, np.float32); a = np.ones((N, N, 3), np.float32) * col; e = np.zeros((N, N, 3), np.float32)
    yy, xx = np.mgrid[0:N, 0:N].astype(np.float32) / (N - 1)
    if emis is not None: e[:] = np.array(emis, np.float32)
    if pat == 'solid': a *= (1 + rng.normal(0, .02, (N, N, 1)))
    elif pat == 'wood':
        rows = rng.normal(0, .07, (N, 1, 1)) + np.sin(yy[..., None] * 20 + rng.uniform(0, 6)) * .03; a *= 1 + rows + rng.normal(0, .015, (N, N, 1))
        for k in (0, N // 2, N - 1): a[k:k + 1] *= .8
    elif pat == 'bark':
        cols = rng.normal(0, .11, (1, N, 1)); cols = np.repeat(cols, N, 0) + rng.normal(0, .06, (N, N, 1)) * (np.sin(xx[..., None] * 31) * .5 + .5); a *= 1 + cols
    elif pat == 'glass':
        a *= (1.15 - .4 * yy[..., None]); g = np.clip(1 - np.abs((xx + yy * .6) - .7) * 7, 0, 1)[..., None]; a = a + g * 55
    elif pat == 'stripes':
        alt = np.array(extra, np.float32); m = ((np.arange(N) // (N // 8)) % 2 == 0)[None, :, None]; a = np.where(m, a, alt) * (1 + rng.normal(0, .015, (N, N, 1)))
    elif pat == 'checker':
        alt = np.array(extra, np.float32); m = (((np.arange(N) // (N // 4))[:, None] + (np.arange(N) // (N // 4))[None, :]) % 2 == 0)[..., None]; a = np.where(m, a, alt)
    elif pat == 'lamp':
        r = np.hypot(xx - .5, yy - .5); a = a * (1.0 - .35 * r[..., None]); e = e * (1.0 - .45 * r[..., None])
    elif pat == 'sign':
        b = np.minimum.reduce([xx, 1 - xx, yy, 1 - yy]); a = np.where(((b < .10) & (b > .04))[..., None], 240.0, a); a = np.where((b <= .04)[..., None], 28.0, a)
    elif pat == 'figurita':
        im = Image.new('RGB', (N * 4, N * 4), (30, 60, 150)); d = ImageDraw.Draw(im); em = Image.new('RGB', (N * 4, N * 4), (0, 0, 0)); de = ImageDraw.Draw(em); W = N * 4
        for y in range(W): d.line([(0, y), (W, y)], fill=(int(40 + 190 * y / W), int(90 + 70 * y / W), int(190 - 130 * y / W)))
        d.ellipse([W * .30, W * .30, W * .70, W * .70], fill=(255, 226, 120)); de.ellipse([W * .30, W * .30, W * .70, W * .70], fill=(255, 190, 60))
        d.polygon([(0, W * .78), (W * .35, W * .66), (W * .7, W * .8), (W, W * .70), (W, W), (0, W)], fill=(40, 120, 70))
        for r, c in ((0, (255, 200, 60)),): d.rectangle([0, 0, W - 1, W - 1], outline=c, width=int(W * .09)); de.rectangle([0, 0, W - 1, W - 1], outline=(255, 190, 50), width=int(W * .09))
        a = np.asarray(im.resize((N, N), Image.LANCZOS), np.float32); e = np.asarray(em.resize((N, N), Image.LANCZOS), np.float32)
    elif pat == 'figback':
        b = np.minimum.reduce([xx, 1 - xx, yy, 1 - yy]); chk = (((xx * 6).astype(int) + (yy * 6).astype(int)) % 2 == 0)[..., None]
        a = np.where(chk, np.array([46, 100, 190], np.float32), np.array([70, 130, 220], np.float32)); a = np.where((b < .09)[..., None], np.array([255, 205, 70], np.float32), a)
        e = np.where((b < .09)[..., None], np.array([255, 190, 50], np.float32), np.where(chk, 0, 25) * np.array([.2, .4, 1.0], np.float32))
    elif pat == 'postcard':
        im = Image.new('RGB', (N * 4, N * 4), (255, 255, 255)); d = ImageDraw.Draw(im); W = N * 4; k = int(extra); b = int(W * .07)
        sky = [((250, 160, 90), (250, 220, 150)), ((90, 170, 230), (200, 230, 250)), ((120, 190, 230), (220, 240, 250))][k]
        for y in range(b, W - b): t = y / W; d.line([(b, y), (W - b, y)], fill=tuple(int(sky[0][c] * (1 - t) + sky[1][c] * t) for c in range(3)))
        if k == 0: d.ellipse([W * .55, W * .45, W * .8, W * .7], fill=(255, 236, 160)); d.rectangle([b, W * .7, W - b, W - b], fill=(60, 90, 140))
        if k == 1: d.rectangle([b, W * .62, W - b, W - b], fill=(40, 100, 170)); d.line([(W * .2, W * .35), (W * .8, W * .62)], fill=(250, 250, 250), width=int(W * .03)); d.line([(W * .5, W * .15), (W * .5, W * .62)], fill=(250, 250, 250), width=int(W * .04))
        if k == 2: d.polygon([(b, W * .7), (W * .3, W * .5), (W * .6, W * .7), (W * .8, W * .55), (W - b, W * .7), (W - b, W - b), (b, W - b)], fill=(60, 140, 70))
        a = np.asarray(im.resize((N, N), Image.LANCZOS), np.float32)
    elif pat == 'mag':
        im = Image.new('RGB', (N * 4, N * 4), tuple(int(c) for c in col)); d = ImageDraw.Draw(im); W = N * 4; k = int(extra)
        d.rectangle([W * .08, W * .06, W * .92, W * .22], fill=(250, 250, 245)); d.rectangle([W * .12, W * .32, W * .88, W * .78], fill=tuple(int(c * .55) for c in col) if k % 2 else (250, 245, 235))
        for q in range(3): d.rectangle([W * (.14 + .25 * q), W * .84, W * (.30 + .25 * q), W * .90], fill=(250, 250, 245))
        a = np.asarray(im.resize((N, N), Image.LANCZOS), np.float32)
    elif pat == 'coal':
        n2 = rng.random((N // 4, N // 4)); n2 = np.asarray(Image.fromarray((n2 * 255).astype(np.uint8)).resize((N, N), Image.BICUBIC), np.float32)[..., None] / 255
        a = np.array([40, 22, 16], np.float32) * (.6 + n2); e = np.array(emis, np.float32) * np.clip(n2 * 1.4 - .15, 0, 1)
    return (np.clip(a, 0, 255), rough, metal, np.clip(e, 0, 255))

def build_atlas():
    W = GRID * CELL_PX; A = np.zeros((W, W, 3), np.float32) + 128; MR = np.zeros((W, W, 3), np.float32); E = np.zeros((W, W, 3), np.float32); MR[..., 0] = 255
    for i, spec in enumerate(_C):
        a, r, m, e = _cell(spec, i); x, y = (i % GRID) * CELL_PX, (i // GRID) * CELL_PX
        A[y:y + CELL_PX, x:x + CELL_PX] = a; E[y:y + CELL_PX, x:x + CELL_PX] = e; MR[y:y + CELL_PX, x:x + CELL_PX, 1] = r * 255; MR[y:y + CELL_PX, x:x + CELL_PX, 2] = m * 255
    return [Image.fromarray(np.clip(v, 0, 255).astype(np.uint8)) for v in (A, MR, E)]

# ------------------------------------------------------------------------------------------------ foliage (RGBA)
def _leafcol(rng, base, var=18):
    return tuple(int(np.clip(c + rng.integers(-var, var + 1), 0, 255)) for c in base)

def _foliage_cell(name, seed):
    S = 4; N = FCELL_PX * S; rng = np.random.default_rng(seed); bg = {'willow': (96, 140, 52), 'leaf': (62, 116, 46), 'ceibo': (58, 110, 48), 'pink': (70, 120, 56), 'palo_leaf': (84, 128, 54), 'willow_tip': (110, 150, 60)}[name]
    im = Image.new('RGBA', (N, N), bg + (0,)); d = ImageDraw.Draw(im)
    def leaf(cx, cy, L, W, ang, col):
        c, s = np.cos(ang), np.sin(ang); pts = []
        for t in np.linspace(0, 1, 7): pts.append((cx + c * L * t + (-s) * W * np.sin(np.pi * t), cy + s * L * t + c * W * np.sin(np.pi * t)))
        for t in np.linspace(1, 0, 7): pts.append((cx + c * L * t + (-s) * -W * np.sin(np.pi * t), cy + s * L * t - c * W * np.sin(np.pi * t)))
        d.polygon(pts, fill=col + (255,))
    def flower(cx, cy, R, col, ctr):
        for k in range(5):
            a = k * 2 * np.pi / 5 + rng.uniform(0, 1); d.ellipse([cx + np.cos(a) * R * .55 - R * .5, cy + np.sin(a) * R * .55 - R * .5, cx + np.cos(a) * R * .55 + R * .5, cy + np.sin(a) * R * .55 + R * .5], fill=col + (255,))
        d.ellipse([cx - R * .22, cy - R * .22, cx + R * .22, cy + R * .22], fill=ctr + (255,))
    if name in ('willow', 'willow_tip'):
        n = 9 if name == 'willow' else 5
        for k in range(n):
            x0 = N * (.08 + .84 * (k + rng.uniform(-.2, .2)) / (n - 1 if n > 1 else 1)); top = rng.uniform(0, .1) * N if name == 'willow' else N * .35; sw = rng.uniform(-.04, .04) * N
            d.line([(x0, top), (x0 + sw, N)], fill=(70, 100, 40, 255), width=int(N * .012))
            for t in np.linspace(.05, .98, 22 if name == 'willow' else 14):
                y = top + (N - top) * t; x = x0 + sw * t; side = rng.choice((-1, 1)); leaf(x, y, N * .07, N * .014, np.pi / 2 + side * rng.uniform(.5, 1.0), _leafcol(rng, bg, 20))
    elif name in ('leaf', 'palo_leaf'):
        for _ in range(110 if name == 'leaf' else 60):
            r = rng.uniform(0, 1) ** .6 * N * .42; a0 = rng.uniform(0, 2 * np.pi); cx, cy = N / 2 + r * np.cos(a0), N / 2 + r * np.sin(a0)
            leaf(cx, cy, N * (.09 if name == 'leaf' else .14), N * (.025 if name == 'leaf' else .02), rng.uniform(0, 2 * np.pi), _leafcol(rng, bg, 22))
    else:
        fc = (214, 28, 40) if name == 'ceibo' else (232, 110, 160); ctr = (250, 200, 80) if name == 'ceibo' else (250, 235, 190)
        for _ in range(70):
            r = rng.uniform(0, 1) ** .6 * N * .42; a0 = rng.uniform(0, 2 * np.pi); leaf(N / 2 + r * np.cos(a0), N / 2 + r * np.sin(a0), N * .1, N * .026, rng.uniform(0, 2 * np.pi), _leafcol(rng, bg, 20))
        for _ in range(16 if name == 'ceibo' else 20):
            r = rng.uniform(0, 1) ** .7 * N * .38; a0 = rng.uniform(0, 2 * np.pi); flower(N / 2 + r * np.cos(a0), N / 2 + r * np.sin(a0), N * (.05 if name == 'ceibo' else .065), _leafcol(rng, fc, 14), ctr)
    # soften the alpha edge a bit and keep colour opaque under transparent pixels (no dark fringes when filtering)
    al = im.split()[3]; rgb = Image.new('RGB', (N, N), bg); rgb.paste(im.convert('RGB'), mask=al); out = rgb.convert('RGBA'); out.putalpha(al)
    return out.resize((FCELL_PX, FCELL_PX), Image.LANCZOS)

def build_foliage():
    W = FGRID * FCELL_PX; atlas = Image.new('RGBA', (W, W), (80, 120, 60, 0))
    for i, n in enumerate(_F): atlas.paste(_foliage_cell(n, 77 + i), ((i % FGRID) * FCELL_PX, (i // FGRID) * FCELL_PX))
    return atlas

def build_all():
    os.makedirs(TEXDIR, exist_ok=True); a, mr, e = build_atlas()
    a.save(os.path.join(TEXDIR, 'prop_atlas.png'), optimize=True); mr.save(os.path.join(TEXDIR, 'prop_atlas_mr.png'), optimize=True); e.save(os.path.join(TEXDIR, 'prop_atlas_e.png'), optimize=True)
    build_foliage().save(os.path.join(TEXDIR, 'prop_foliage.png'), optimize=True)
    for f in ('prop_atlas.png', 'prop_atlas_mr.png', 'prop_atlas_e.png', 'prop_foliage.png'): print(f, os.path.getsize(os.path.join(TEXDIR, f)) // 1024, 'KB')

if __name__ == '__main__': build_all()
