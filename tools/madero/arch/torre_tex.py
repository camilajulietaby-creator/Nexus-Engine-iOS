"""Textures for the Puerto Madero towers (numpy + Pillow, deterministic). Two shared atlases:

arch_tglass_{albedo.jpg,emissive.png,mr.png}  1024x1024, 8 strips (rows) x 8 panes (cols) of 128 px. One strip = the glass of ONE storey
    along a facade (8 panes, repeats horizontally): a quad spanning n bays uses u = c0/8 .. (c0+n)/8 so the pane borders coincide with
    the mullions. Rows differ in how many rooms are lit (night, emissive map): 0-1 few, 2-3 some, 4-5 half, 6 most, 7 none.
    Albedo = neutral reflective glass (sky gradient + diagonal reflection streak + blinds); the tint is a baseColorFactor per tower.
arch_tpanel_{albedo.jpg,normal.png,mr.png}   512x512, 2x2 quadrants of 256: Q0 dark ceramic spandrel, Q1 board-formed concrete,
    Q2 brushed aluminium, Q3 dark bronze metal / roof membrane. Normal (OpenGL) + metallic-roughness maps per quadrant."""
import numpy as np
from PIL import Image
from textures import tnoise, save_jpg, save_png, normal_from_height

GLASS_ROWS = 8; GLASS_COLS = 8; CELL = 128
LIT_P = [0.10, 0.12, 0.30, 0.34, 0.50, 0.55, 0.72, 0.0]


def glass_strip_atlas():
    rng = np.random.default_rng(2024)
    n = 1024
    A = np.zeros((n, n, 3)); E = np.zeros((n, n, 3)); MR = np.zeros((n, n, 3))
    yy, xx = np.mgrid[0:CELL, 0:CELL].astype(float) / CELL
    for r in range(GLASS_ROWS):
        for c in range(GLASS_COLS):
            k = rng.random()
            # sky reflection: bright at the top, darker towards the street, with a diagonal streak
            top = np.array([196, 218, 232.0]); bot = np.array([84, 108, 126.0])
            g = (yy ** 0.8)[..., None]
            col = top * (1 - g) + bot * g
            ang = rng.uniform(0.6, 1.4)
            d = xx * ang + yy - rng.uniform(0.2, 1.0)
            streak = np.exp(-(d / 0.09) ** 2)[..., None] * rng.uniform(0.1, 0.35)
            col = col * (1 + streak) + streak * 40
            col *= rng.uniform(0.82, 1.12)
            col = col * (0.96 + 0.08 * tnoise(CELL, 4, rng, 2)[..., None])
            lit = rng.random() < LIT_P[r]
            em = np.zeros((CELL, CELL, 3))
            blind = rng.random() < 0.38
            bh = rng.uniform(0.15, 0.85) if blind else 0.0
            if blind:
                rows = yy < bh
                slats = (np.sin(yy * np.pi * 2 * 14) * 0.5 + 0.5)[..., None]
                bcol = (np.array([205, 196, 178.0]) * (0.75 + 0.25 * slats)) * (0.5 if not lit else 0.8)
                col = np.where(rows[..., None], bcol, col)
            if lit:
                warm = [np.array([255, 214, 150.0]), np.array([255, 232, 190.0]), np.array([190, 215, 255.0]), np.array([255, 190, 120.0])][int(rng.integers(0, 4)) if rng.random() < 0.85 else 2]
                lvl = rng.uniform(0.45, 0.95)
                room = 0.75 + 0.25 * (1 - yy)[..., None]
                em = warm * lvl * room
                if blind: em = np.where((yy < bh)[..., None], em * 0.55, em)
                # soft furniture silhouette near the bottom
                if rng.random() < 0.5:
                    x0 = rng.uniform(0.1, 0.6); w = rng.uniform(0.15, 0.35); h = rng.uniform(0.12, 0.3)
                    f = ((xx > x0) & (xx < x0 + w) & (yy > 1 - h))[..., None]
                    em = np.where(f, em * 0.25, em)
            # thin dark pane border (frame shadow)
            b = np.minimum(np.minimum(xx, 1 - xx), np.minimum(yy, 1 - yy)) * CELL
            border = np.clip(b / 2.5, 0, 1)[..., None]
            col = col * (0.55 + 0.45 * border)
            em = em * border
            y0, x0 = r * CELL, c * CELL
            A[y0:y0 + CELL, x0:x0 + CELL] = col
            E[y0:y0 + CELL, x0:x0 + CELL] = em
            rough = 28 + 60 * yy + 12 * k                 # glossier at the top
            metal = 190 - 40 * yy
            MR[y0:y0 + CELL, x0:x0 + CELL, 0] = 255
            MR[y0:y0 + CELL, x0:x0 + CELL, 1] = rough
            MR[y0:y0 + CELL, x0:x0 + CELL, 2] = metal
    save_jpg(A, 'arch_tglass_albedo.jpg', 88)
    save_png(E, 'arch_tglass_emissive.png')
    save_png(MR, 'arch_tglass_mr.png')


def panel_atlas():
    rng = np.random.default_rng(77)
    n = 512; h = 256
    A = np.zeros((n, n, 3)); MR = np.zeros((n, n, 3)); H = np.zeros((n, n))
    yy, xx = np.mgrid[0:h, 0:h].astype(float) / h
    # Q0 ceramic spandrel: dark slate, faint horizontal gradient, frit dots
    q = np.array([44, 56, 64.0]) * (0.85 + 0.3 * (1 - yy))[..., None]
    q = q * (0.95 + 0.1 * tnoise(h, 8, rng, 2)[..., None])
    dots = ((np.sin(xx * 2 * np.pi * 32) * np.sin(yy * 2 * np.pi * 32)) > 0.6)
    q = np.where(dots[..., None], q * 1.25, q)
    A[0:h, 0:h] = q; H[0:h, 0:h] = dots * 0.15
    MR[0:h, 0:h] = np.array([255, 90, 150])
    # Q1 board formed concrete: horizontal boards, tie holes, stains
    q = np.array([196, 194, 188.0])[None, None, :] * np.ones((h, h, 1))
    boards = np.floor(yy * 8)
    bshade = rng.uniform(0.92, 1.06, 9)[boards.astype(int)]
    grain = tnoise(h, 3, rng, 3, ax=(2, 24))
    q = q * (bshade * (0.88 + 0.22 * grain))[..., None] * (0.92 + 0.1 * tnoise(h, 6, rng, 3)[..., None])
    seam = (np.abs((yy * 8) % 1.0) < 0.025) | (np.abs((yy * 8) % 1.0) > 0.975)
    q = np.where(seam[..., None], q * 0.78, q)
    ties = np.zeros((h, h), bool)
    for gx in (0.25, 0.75):
        for gy in (0.125, 0.375, 0.625, 0.875):
            ties |= ((xx - gx) ** 2 + (yy - gy) ** 2) < 0.0004
    q = np.where(ties[..., None], q * 0.55, q)
    stain = np.clip((tnoise(h, 1, rng, 1, ax=(10, 2)) - 0.5) * 2.0, 0, 1)[..., None]
    q = q * (1 - 0.18 * stain)
    A[0:h, h:n] = q; H[0:h, h:n] = -0.5 * ties + 0.12 * grain - 0.25 * seam
    MR[0:h, h:n] = np.array([255, 235, 0])
    # Q2 brushed aluminium: fine vertical grain
    gr = tnoise(h, 1, rng, 1, ax=(128, 2)) * 0.6 + tnoise(h, 1, rng, 1, ax=(64, 1)) * 0.4
    q = np.array([196, 201, 206.0]) * (0.88 + 0.2 * gr)[..., None]
    A[h:n, 0:h] = q; H[h:n, 0:h] = gr * 0.35
    MR[h:n, 0:h] = np.stack([np.full((h, h), 255.), 95 + 40 * gr, np.full((h, h), 215.)], -1)
    # Q3 dark bronze / roof membrane with ribs
    ribs = (np.sin(xx * 2 * np.pi * 16) * 0.5 + 0.5)
    q = np.array([66, 58, 52.0]) * (0.85 + 0.25 * ribs)[..., None] * (0.92 + 0.15 * tnoise(h, 8, rng, 3)[..., None])
    A[h:n, h:n] = q; H[h:n, h:n] = ribs * 0.6
    MR[h:n, h:n] = np.stack([np.full((h, h), 255.), 130 - 30 * ribs, np.full((h, h), 170.)], -1)
    save_jpg(A, 'arch_tpanel_albedo.jpg', 90)
    save_png(MR, 'arch_tpanel_mr.png')
    # normal map: only quadrant-local derivatives (no wrap across quadrant borders)
    N = np.zeros((n, n, 3))
    for qy in range(2):
        for qx in range(2):
            sub = H[qy * h:(qy + 1) * h, qx * h:(qx + 1) * h]
            N[qy * h:(qy + 1) * h, qx * h:(qx + 1) * h] = normal_from_height(sub, 4.0)
    save_png(N, 'arch_tpanel_normal.png')


def build_tower_textures():
    glass_strip_atlas()
    panel_atlas()


# uv rectangles (u0, v0, u1, v1), slightly inset
def panel_uv(q):
    qx, qy = q % 2, q // 2
    return (qx * 0.5 + 0.01, qy * 0.5 + 0.01, qx * 0.5 + 0.49, qy * 0.5 + 0.49)


if __name__ == '__main__':
    build_tower_textures()
