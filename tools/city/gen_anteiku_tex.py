#!/usr/bin/env python3
"""Anteiku textures (own design): the front sign board (wood + glowing ANTEIKU / あんていく), the corner blade sign, and the chalkboard menu behind the counter.
   Writes tex/anteiku_sign_albedo.jpg + anteiku_sign_emissive.jpg (board 8 x 1.6 m, 2048 x 410), tex/anteiku_menu_albedo.jpg (1 x 1.4 m, 512 x 716)."""
import os, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), 'tex') + os.sep
FONT = '/usr/share/fonts/opentype/noto/NotoSansCJK-Black.ttc'; FONT_R = '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'
def fnt(path, px): return ImageFont.truetype(path, px, index=0) if os.path.exists(path) else ImageFont.load_default()
def wood(w, h, seed):
    r = np.random.default_rng(seed); y = np.arange(h)[:, None]/h; x = np.arange(w)[None, :]/w
    g = np.sin((y*22+np.sin(x*5+r.random()*6)*.6+r.random(w)[None, :]*0)*np.pi*2)*.5+.5; fine = r.random((h, w))*.25
    base = np.array([86, 52, 30], np.float32); a = base[None, None, :]*(.75+.35*g[..., None]+fine[..., None]*.4); return np.clip(a, 0, 255).astype(np.uint8)
def board():
    W, H = 2048, 410; alb = Image.fromarray(wood(W, H, 5)); em = Image.new('RGB', (W, H), (0, 0, 0)); da = ImageDraw.Draw(alb); de = ImageDraw.Draw(em)
    da.rectangle([10, 10, W-10, H-10], outline=(40, 24, 14), width=14); da.rectangle([34, 34, W-34, H-34], outline=(150, 118, 60), width=4)
    f1 = fnt(FONT, 270); f2 = fnt(FONT, 120); t1 = 'ANTEIKU'; t2 = 'あんていく'
    b1 = da.textbbox((0, 0), t1, font=f1); x1 = 90-b1[0]; y1 = (H-(b1[3]-b1[1]))//2-b1[1]-6
    for d, col in ((da, (210, 235, 205)), (de, (120, 255, 170))): d.text((x1, y1), t1, font=f1, fill=col)
    b2 = da.textbbox((0, 0), t2, font=f2); x2 = W-60-(b2[2]-b2[0])-b2[0]; y2 = (H-(b2[3]-b2[1]))//2-b2[1]+6
    for d, col in ((da, (210, 230, 205)), (de, (200, 255, 215))): d.text((x2, y2), t2, font=f2, fill=col)
    em = em.filter(ImageFilter.GaussianBlur(1.4)); alb.save(OUT+'anteiku_sign_albedo.jpg', quality=92); em.save(OUT+'anteiku_sign_emissive.jpg', quality=92)
def menu():
    W, H = 512, 716; r = np.random.default_rng(8); a = np.ones((H, W, 3), np.float32)*np.array([26, 34, 30], np.float32)*(.8+.4*r.random((H, W, 1))); a += np.asarray(Image.fromarray((r.random((H, W))*40).astype(np.uint8)).filter(ImageFilter.GaussianBlur(3)))[..., None]*.4
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im); d.rectangle([6, 6, W-6, H-6], outline=(110, 74, 40), width=12)
    d.text((W//2, 70), 'MENU', font=fnt(FONT, 70), fill=(235, 235, 225), anchor='mm'); d.line([60, 120, W-60, 120], fill=(210, 210, 200), width=3)
    rows = [('Coffee', '¥400'), ('Blend No.4', '¥550'), ('Latte', '¥480'), ('Tea', '¥350'), ('Toast set', '¥600'), ('Cake', '¥520')]
    for k, (n, p) in enumerate(rows):
        y = 190+k*80; d.text((50, y), n, font=fnt(FONT_R, 40), fill=(232, 232, 222), anchor='lm'); d.text((W-50, y), p, font=fnt(FONT_R, 40), fill=(232, 232, 222), anchor='rm')
    d.text((W//2, H-60), 'あんていく', font=fnt(FONT_R, 36), fill=(200, 220, 200), anchor='mm'); im.save(OUT+'anteiku_menu_albedo.jpg', quality=92)
board(); menu(); print('ok')
