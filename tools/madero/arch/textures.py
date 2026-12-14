"""Procedural shared texture set for the Puerto Madero architecture (numpy + Pillow). Deterministic (fixed seeds)."""
import os, math
import numpy as np
from PIL import Image, ImageDraw
from common import TEXD


def tnoise(n, cells, rng, octaves=1, ax=None):
    """tileable value noise n x n in 0..1 (ax=(cx,cy) lets the cell counts differ per axis)"""
    out = np.zeros((n, n)); amp = 1.0; tot = 0
    for o in range(octaves):
        cx, cy = (cells * 2 ** o, cells * 2 ** o) if ax is None else (ax[0] * 2 ** o, ax[1] * 2 ** o)
        g = rng.random((cy, cx))
        xs = np.arange(n) * cx / n; ys = np.arange(n) * cy / n
        x0 = np.floor(xs).astype(int); y0 = np.floor(ys).astype(int); fx = xs - x0; fy = ys - y0
        fx = fx * fx * (3 - 2 * fx); fy = fy * fy * (3 - 2 * fy)
        x1 = (x0 + 1) % cx; y1 = (y0 + 1) % cy; x0 %= cx; y0 %= cy
        a = g[np.ix_(y0, x0)]; b = g[np.ix_(y0, x1)]; c = g[np.ix_(y1, x0)]; d = g[np.ix_(y1, x1)]
        v = (a * (1 - fx) + b * fx) * (1 - fy[:, None]) + (c * (1 - fx) + d * fx) * fy[:, None]
        out += v * amp; tot += amp; amp *= 0.5
    return out / tot


def save_jpg(arr, name, q=88):
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), 'RGB').save(os.path.join(TEXD, name), 'JPEG', quality=q, optimize=True)


def save_png(arr, name, mode='RGB'):
    Image.fromarray(np.clip(arr, 0, 255).astype(np.uint8), mode).save(os.path.join(TEXD, name), 'PNG', optimize=True)


def normal_from_height(h, strength=2.0):
    """OpenGL convention (+Y up in the image), tileable"""
    dx = (np.roll(h, -1, 1) - np.roll(h, 1, 1)) * 0.5
    dy_down = (np.roll(h, -1, 0) - np.roll(h, 1, 0)) * 0.5      # derivative towards image bottom
    n = np.stack([-dx * strength, dy_down * strength, np.ones_like(h)], -1)
    n /= np.linalg.norm(n, axis=-1, keepdims=True)
    return (n * 0.5 + 0.5) * 255


def brick(n=512):
    rng = np.random.default_rng(11)
    y, x = np.mgrid[0:n, 0:n].astype(float)
    ym = y / n * 2.0; xm = x / n * 2.0                    # metres in a 2 m tile
    courses = 26; per = 8
    row = np.floor(ym / 2.0 * courses).astype(int)
    off = (row % 2) * 0.5
    bx = xm / 2.0 * per + off
    col = np.floor(bx).astype(int) % per
    fx = bx - np.floor(bx); fy = ym / 2.0 * courses - np.floor(ym / 2.0 * courses)
    mortar_x = 0.055; mortar_y = 0.16
    edge = np.minimum(np.minimum(fx, 1 - fx) / mortar_x, np.minimum(fy, 1 - fy) / mortar_y)
    inbrick = edge > 1.0
    bevel = np.clip(edge - 1.0, 0, 1.0) ** 0.5
    # per brick colour (hash)
    hsh = (rng.random((courses, per)))
    bid = hsh[row % courses, col]
    base = np.array([158, 66, 46.0])
    dark = np.array([112, 48, 40.0])
    burnt = np.array([92, 52, 52.0])
    t = bid[..., None]
    colr = base * (1 - t) + dark * t
    colr = np.where((bid > 0.93)[..., None], burnt, colr)
    fine = tnoise(n, 64, rng, 2)[..., None]
    mid = tnoise(n, 8, rng, 3)[..., None]
    colr = colr * (0.80 + 0.35 * fine) * (0.86 + 0.25 * mid)
    mort = np.array([160, 152, 138.0]) * (0.75 + 0.4 * fine)
    img = np.where(inbrick[..., None], colr, mort)
    # weathering: vertical rain streaks (periodic in x) + salt patches + darker bottom handled in geometry
    sx = tnoise(n, 1, rng, 1, ax=(24, 2))
    streak = np.clip((sx - 0.55) * 2.2, 0, 1)[..., None]
    img = img * (1 - 0.35 * streak)
    salt = np.clip((tnoise(n, 6, rng, 3) - 0.68) * 5, 0, 1)[..., None]
    img = img * (1 - 0.35 * salt) + 0.35 * salt * np.array([205, 200, 188.0])
    save_jpg(img, 'arch_brick_albedo.jpg', 90)
    h = np.where(inbrick, 0.55 + 0.45 * bevel, 0.0) + 0.25 * tnoise(n, 64, rng, 2) - 0.1 * salt[..., 0]
    save_png(normal_from_height(h, 5.0), 'arch_brick_normal.png')


def glass_atlas(n=1024):
    rng = np.random.default_rng(23)
    alb = Image.new('RGB', (n, n), (40, 60, 74)); emi = Image.new('RGB', (n, n), (0, 0, 0)); mr = Image.new('RGB', (n, n), (255, 40, 90))
    da, de, dm = ImageDraw.Draw(alb), ImageDraw.Draw(emi), ImageDraw.Draw(mr)
    warm = [(255, 208, 140), (255, 226, 170), (255, 190, 120), (200, 225, 255)]
    # curtain wall strips: 4 columns x 6 rows of 256x128 (4 bays each)
    for r in range(6):
        for c in range(4):
            x0, y0 = c * 256, r * 128
            glass_h = 108
            tone = 0.85 + 0.3 * rng.random()
            for b in range(4):
                bx0 = x0 + b * 64
                # glass with sky reflection gradient
                for yy in range(glass_h):
                    k = yy / glass_h
                    col = (int((46 + 40 * (1 - k)) * tone), int((82 + 50 * (1 - k)) * tone), int((104 + 60 * (1 - k)) * tone))
                    da.line([(bx0 + 2, y0 + yy), (bx0 + 62, y0 + yy)], fill=col)
                # diagonal reflection streak
                sh = int(rng.integers(8, 40))
                da.polygon([(bx0 + sh, y0), (bx0 + sh + 10, y0), (bx0 + sh - 14, y0 + glass_h), (bx0 + sh - 24, y0 + glass_h)], fill=(110, 150, 170))
                lit = rng.random() < 0.30
                if lit:
                    ec = warm[int(rng.choice(4, p=[.45, .3, .15, .1]))]
                    k = 0.55 + 0.45 * rng.random()
                    blind = int(rng.integers(0, 60)) if rng.random() < 0.5 else 0
                    de.rectangle([bx0 + 3, y0 + 2 + blind, bx0 + 60, y0 + glass_h - 2], fill=tuple(int(v * k) for v in ec))
                    if rng.random() < 0.4:   # furniture silhouette
                        de.rectangle([bx0 + int(rng.integers(6, 30)), y0 + glass_h - 30, bx0 + int(rng.integers(34, 58)), y0 + glass_h - 3], fill=tuple(int(v * k * 0.35) for v in ec))
                elif rng.random() < 0.25:   # unlit blinds drawn in albedo
                    bl = int(rng.integers(20, 90))
                    da.rectangle([bx0 + 2, y0, bx0 + 62, y0 + bl], fill=(168, 170, 168))
                # mullion
                da.rectangle([bx0, y0, bx0 + 2, y0 + 127], fill=(150, 156, 160)); dm.rectangle([bx0, y0, bx0 + 2, y0 + 127], fill=(255, 110, 230))
                dm.rectangle([bx0 + 3, y0, bx0 + 61, y0 + glass_h - 1], fill=(255, 24, 70))   # glass: smooth, slight metal fake reflection
            # spandrel (slab edge / opaque panel)
            da.rectangle([x0, y0 + glass_h, x0 + 255, y0 + 127], fill=(176, 178, 176))
            da.line([(x0, y0 + glass_h), (x0 + 255, y0 + glass_h)], fill=(110, 112, 114), width=2)
            dm.rectangle([x0, y0 + glass_h, x0 + 255, y0 + 127], fill=(255, 140, 40))
    # window cells for the brick buildings: 8 cells of 128x256 at y=768
    for k in range(8):
        x0, y0 = k * 128, 768
        lit = k >= 4
        fr = (232, 232, 224); w = 7
        da.rectangle([x0, y0, x0 + 127, y0 + 255], fill=fr)
        gx0, gy0, gx1, gy1 = x0 + w, y0 + w, x0 + 127 - w, y0 + 255 - w
        for yy in range(gy0, gy1):
            kk = (yy - gy0) / (gy1 - gy0)
            col = (int(40 + 60 * (1 - kk)), int(66 + 70 * (1 - kk)), int(86 + 70 * (1 - kk)))
            da.line([(gx0, yy), (gx1, yy)], fill=col)
        mid = x0 + 64; tr = y0 + 160
        da.rectangle([mid - 3, gy0, mid + 3, gy1], fill=fr); da.rectangle([gx0, tr - 3, gx1, tr + 3], fill=fr)
        dm.rectangle([x0, y0, x0 + 127, y0 + 255], fill=(255, 130, 20)); dm.rectangle([gx0, gy0, gx1, gy1], fill=(255, 30, 60))
        if lit:
            ec = warm[k - 4]
            de.rectangle([gx0 + 1, gy0 + 1, gx1 - 1, gy1 - 1], fill=tuple(int(v * 0.9) for v in ec))
            de.rectangle([mid - 3, gy0, mid + 3, gy1], fill=(0, 0, 0)); de.rectangle([gx0, tr - 3, gx1, tr + 3], fill=(0, 0, 0))
            # warm curtains / lamp falloff
            de.rectangle([gx0 + 1, gy0 + 1, gx0 + 14, gy1 - 1], fill=tuple(int(v * 0.5) for v in ec))
            de.rectangle([gx1 - 14, gy0 + 1, gx1 - 1, gy1 - 1], fill=tuple(int(v * 0.5) for v in ec))
        elif k == 2:
            da.rectangle([gx0, gy0, gx1, gy0 + 70], fill=(188, 180, 160))
    A = np.array(alb).astype(float)
    A += (tnoise(n, 32, rng, 2)[..., None] - 0.5) * 10
    save_jpg(A, 'arch_glass_albedo.jpg', 90)
    save_png(np.array(emi), 'arch_glass_emissive.png')
    save_png(np.array(mr), 'arch_glass_mr.png')


def white(n=256):
    rng = np.random.default_rng(31)
    f = tnoise(n, 64, rng, 2); m = tnoise(n, 4, rng, 2)
    st = tnoise(n, 1, rng, 1, ax=(16, 2))
    g = 232 + 8 * (f - 0.5) + 10 * (m - 0.5) - 22 * np.clip(st - 0.6, 0, 1)
    img = np.stack([g, g - 1, g - 4], -1)
    save_jpg(img, 'arch_white_albedo.jpg', 90)


def steel(n=512):
    rng = np.random.default_rng(41)
    y, x = np.mgrid[0:n, 0:n].astype(float)
    base = 150 + 22 * (tnoise(n, 3, rng, 3) - 0.5) + 10 * (tnoise(n, 128, rng, 1, ax=(256, 4)) - 0.5)
    h = np.zeros((n, n))
    # 1 m plates (2 x 2 per tile) with seams and rivets
    ar = np.arange(n)
    for k in range(2):
        p = k * n // 2
        rr = np.abs(ar - p) < 2
        h[rr, :] -= 1.0; h[:, rr] -= 1.0
        base[rr, :] *= 0.62; base[:, rr] *= 0.62
        for r in range(0, n, 32):
            for ofs in (8, n // 2 - 8):
                for (cx, cy) in ((p + ofs, r + 16), (r + 16, p + ofs)):
                    h += np.exp(-((x - cx) ** 2 + (y - cy) ** 2) / 5.0) * 0.9
    rust = np.clip((tnoise(n, 5, rng, 4) - 0.6) * 3.5, 0, 1)
    col = np.stack([base, base, base * 1.02], -1)
    rc = np.array([120, 70, 40.0])
    col = col * (1 - 0.55 * rust[..., None]) + rc * 0.55 * rust[..., None] * (0.7 + 0.5 * tnoise(n, 32, rng, 2)[..., None])
    st = tnoise(n, 1, rng, 1, ax=(20, 2)); col *= (1 - 0.25 * np.clip(st - 0.55, 0, 1)[..., None])
    save_jpg(col, 'arch_steel_albedo.jpg', 90)
    save_png(normal_from_height(h + 0.1 * tnoise(n, 64, rng, 2), 2.5), 'arch_steel_normal.png')


def wood(n=512):
    rng = np.random.default_rng(51)
    y, x = np.mgrid[0:n, 0:n].astype(float)
    planks = 12
    pr = np.floor(y / n * planks).astype(int); fy = y / n * planks - pr
    joint_pos = rng.random(planks) * n
    seg = ((x + joint_pos[pr]) % n)
    pid = rng.random(planks) * 0.5 + 0.5 * rng.random(planks)
    # grain: stretched noise along x
    gr = tnoise(n, 1, rng, 3, ax=(3, 64)) * 0.6 + tnoise(n, 1, rng, 2, ax=(10, 128)) * 0.4
    tone = 0.78 + 0.35 * pid[pr] + 0.2 * (gr - 0.5)
    base = np.array([150, 108, 70.0])
    col = base * tone[..., None]
    groove = np.minimum(fy, 1 - fy) < 0.045
    joint = (np.abs(((x + joint_pos[pr]) % (n / 2)) ) < 1.5)
    col = np.where(groove[..., None], col * 0.35, col)
    col = np.where(joint[..., None], col * 0.45, col)
    h = 0.5 + 0.25 * gr - np.where(groove, 0.6, 0) - np.where(joint, 0.5, 0)
    wear = np.clip((tnoise(n, 6, rng, 3) - 0.55) * 3, 0, 1)
    col = col * (1 - 0.25 * wear[..., None]) + 0.25 * wear[..., None] * np.array([150, 148, 140.0])
    save_jpg(col, 'arch_wood_albedo.jpg', 90)
    save_png(normal_from_height(h, 4.0), 'arch_wood_normal.png')


def hull_frigate(w=1024, h=256):
    rng = np.random.default_rng(61)
    img = Image.new('RGB', (w, h), (20, 20, 22)); d = ImageDraw.Draw(img)
    # v: 0 = gunwale ... 1 = keel. waterline ~ 0.55
    def vy(f): return int(f * h)
    d.rectangle([0, 0, w, vy(0.09)], fill=(28, 24, 20))                    # bulwark
    d.rectangle([0, vy(0.09), w, vy(0.36)], fill=(176, 142, 62))           # ochre band
    d.rectangle([0, vy(0.36), w, vy(0.53)], fill=(24, 22, 22))             # black topsides
    d.rectangle([0, vy(0.53), w, vy(0.555)], fill=(222, 218, 205))         # boot-top
    d.rectangle([0, vy(0.555), w, h], fill=(78, 112, 92))                  # copper sheathing, green patina
    for gx in range(24, w - 24, 38):                                         # gun ports
        d.rectangle([gx, vy(0.14), gx + 17, vy(0.31)], fill=(22, 20, 20))
        d.rectangle([gx - 2, vy(0.13), gx + 19, vy(0.14)], fill=(210, 205, 190))
    A = np.array(img).astype(float)
    pl = (np.floor(np.arange(h) / 6) % 2)[:, None, None] * 6
    A = A - pl * 0.8
    A *= (0.88 + 0.24 * tnoise(max(w, h), 16, rng, 4)[:h, :w, None])
    # copper plates
    yy = np.arange(h)[:, None]; xx = np.arange(w)[None, :]
    cu = (yy > vy(0.555)) & (((yy % 12) < 1) | ((xx % 24) < 1))
    A[cu] *= 0.8
    save_jpg(A, 'arch_hull_frigate.jpg', 90)


def hull_corvette(w=1024, h=256):
    rng = np.random.default_rng(71)
    A = np.zeros((h, w, 3)); A[:] = (132, 140, 146)
    def vy(f): return int(f * h)
    A[:vy(0.08)] = (176, 180, 182)
    A[vy(0.60):vy(0.625)] = (230, 230, 228)
    A[vy(0.625):] = (122, 36, 32)
    yy = np.arange(h)[:, None]; xx = np.arange(w)[None, :]
    seam = (((xx % 20) < 1) | ((yy % 64) < 1)) & (yy < vy(0.6))
    A[seam] *= 0.78
    img = Image.fromarray(A.astype(np.uint8)); d = ImageDraw.Draw(img)
    for gx in range(30, w - 30, 52):
        d.ellipse([gx, vy(0.26), gx + 12, vy(0.26) + 12], fill=(40, 52, 62), outline=(200, 202, 200))
    A = np.array(img).astype(float)
    st = tnoise(max(w, h), 1, rng, 1, ax=(48, 4))[:h, :w]
    A *= (1 - 0.22 * np.clip(st - 0.55, 0, 1)[..., None]) * (0.9 + 0.2 * tnoise(max(w, h), 16, rng, 4)[:h, :w, None])
    save_jpg(A, 'arch_hull_corvette.jpg', 90)


def build_textures():
    os.makedirs(TEXD, exist_ok=True)
    brick(); glass_atlas(); white(); steel(); wood(); hull_frigate(); hull_corvette()


if __name__ == '__main__':
    build_textures()
