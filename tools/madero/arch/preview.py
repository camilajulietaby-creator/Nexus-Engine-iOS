"""Software orthographic previews (numpy + Pillow): textured, lambert-shaded, depth buffered."""
import os, sys
import numpy as np
from PIL import Image
import glbload
from common import TEXD, MODELS, HERE

_tex = {}
def texture(name):
    if name not in _tex:
        _tex[name] = np.asarray(Image.open(os.path.join(TEXD, name)).convert('RGB')).astype(np.float32) / 255.0
    return _tex[name]


def srgb2lin(c): return np.where(c <= 0.04045, c / 12.92, ((c + 0.055) / 1.055) ** 2.4)


def render(path, view, size=640, out=None, light=(0.4, 0.8, 0.5), emissive=False, focus=None):
    j, prims = glbload.primitives(path)
    allP = np.concatenate([p['P'] for p in prims])
    lo, hi = allP.min(0), allP.max(0)
    # camera: rotate world so that we look along -z in camera space
    yaw, pitch = view
    ya, pa = np.radians(yaw), np.radians(pitch)
    Ry = np.array([[np.cos(ya), 0, -np.sin(ya)], [0, 1, 0], [np.sin(ya), 0, np.cos(ya)]])
    Rx = np.array([[1, 0, 0], [0, np.cos(pa), -np.sin(pa)], [0, np.sin(pa), np.cos(pa)]])
    R = Rx @ Ry
    cen = (lo + hi) / 2
    if focus is not None:          # (y0, y1): fit the camera to the part of the model between these heights
        sel = allP[(allP[:, 1] >= focus[0]) & (allP[:, 1] <= focus[1])]
        cen = (sel.min(0) + sel.max(0)) / 2; allP = sel
    cam = (allP - cen) @ R.T
    ext = max(cam[:, 0].max() - cam[:, 0].min(), cam[:, 1].max() - cam[:, 1].min()) * 1.06
    cx = (cam[:, 0].max() + cam[:, 0].min()) / 2; cy = (cam[:, 1].max() + cam[:, 1].min()) / 2
    sc = size / ext
    img = np.zeros((size, size, 3), np.float32); img[:] = (0.62, 0.72, 0.85)
    depth = np.full((size, size), -1e9, np.float32)
    L = np.asarray(light, float); L /= np.linalg.norm(L)
    for p in prims:
        mat = p['mat']; pb = mat['pbrMetallicRoughness']
        col = np.asarray(pb.get('baseColorFactor', [1, 1, 1, 1])[:3], np.float32)
        tex = None
        if 'baseColorTexture' in pb:
            tex = texture(j['images'][j['textures'][pb['baseColorTexture']['index']]['source']]['name'])
        etex = None
        if emissive and 'emissiveTexture' in mat:
            etex = texture(j['images'][j['textures'][mat['emissiveTexture']['index']]['source']]['name'])
        Pc = (p['P'] - cen) @ R.T
        sx = (Pc[:, 0] - cx) * sc + size / 2; sy = size / 2 - (Pc[:, 1] - cy) * sc; sz = Pc[:, 2]
        Nc = p['N'] @ R.T
        for tri in p['I']:
            a, b, c = tri
            x0, x1, x2 = sx[a], sx[b], sx[c]; y0, y1, y2 = sy[a], sy[b], sy[c]
            area = (x1 - x0) * (y2 - y0) - (x2 - x0) * (y1 - y0)
            if area >= 0: continue          # back face (y flipped -> CCW becomes negative area)
            mnx = max(int(np.floor(min(x0, x1, x2))), 0); mxx = min(int(np.ceil(max(x0, x1, x2))), size - 1)
            mny = max(int(np.floor(min(y0, y1, y2))), 0); mxy = min(int(np.ceil(max(y0, y1, y2))), size - 1)
            if mxx < mnx or mxy < mny: continue
            gx, gy = np.meshgrid(np.arange(mnx, mxx + 1) + 0.5, np.arange(mny, mxy + 1) + 0.5)
            w0 = ((x1 - gx) * (y2 - gy) - (x2 - gx) * (y1 - gy)) / area
            w1 = ((x2 - gx) * (y0 - gy) - (x0 - gx) * (y2 - gy)) / area
            w2 = 1 - w0 - w1
            m = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
            if not m.any(): continue
            z = w0 * sz[a] + w1 * sz[b] + w2 * sz[c]
            sub = depth[mny:mxy + 1, mnx:mxx + 1]
            m &= z > sub
            if not m.any(): continue
            n = (w0[..., None] * Nc[a] + w1[..., None] * Nc[b] + w2[..., None] * Nc[c])
            n /= np.maximum(np.linalg.norm(n, axis=-1, keepdims=True), 1e-9)
            nw = (w0[..., None] * p['N'][a] + w1[..., None] * p['N'][b] + w2[..., None] * p['N'][c])
            nw /= np.maximum(np.linalg.norm(nw, axis=-1, keepdims=True), 1e-9)
            lam = np.clip((nw * L).sum(-1), 0, 1)[..., None] * 0.7 + 0.3 + 0.1 * np.clip(nw[..., 1:2], 0, 1)
            if tex is not None:
                uv = w0[..., None] * p['UV'][a] + w1[..., None] * p['UV'][b] + w2[..., None] * p['UV'][c]
                h, w = tex.shape[:2]
                tx = (uv[..., 0] % 1.0 * w).astype(int) % w; ty = (uv[..., 1] % 1.0 * h).astype(int) % h
                base = srgb2lin(tex[ty, tx]) * col
                base = base ** (1 / 2.2)
                if etex is not None:
                    e = etex[ty, tx]; base = np.clip(base * lam + e * 0.9, 0, 1)
                    shade = np.ones_like(lam)
                    lam = 1.0
                    colr = base
                else:
                    colr = base * lam
            else:
                colr = (col ** (1 / 2.2)) * lam
                if emissive and mat.get('emissiveFactor') and 'emissiveTexture' not in mat: colr = np.clip(colr + np.asarray(mat['emissiveFactor'], np.float32) * 0.9, 0, 1)
                if emissive and mat.get('emissiveFactor') and 'emissiveTexture' not in mat: colr = np.clip(colr + np.asarray(mat['emissiveFactor'], np.float32) * 0.9, 0, 1)
            sub2 = img[mny:mxy + 1, mnx:mxx + 1]
            sub2[m] = colr[m]; sub[m] = z[m]
    im = Image.fromarray((np.clip(img, 0, 1) * 255).astype(np.uint8))
    if out: im.save(out)
    return im


def sheet(name, views, size=520, emissive=False, focus=None):
    path = os.path.join(MODELS, name + '.glb')
    ims = [render(path, v, size, emissive=emissive, focus=focus) for v in views]
    W = Image.new('RGB', (size * len(ims), size))
    for i, im in enumerate(ims): W.paste(im, (i * size, 0))
    return W


def make_previews(names=None, outdir=None, size=520):
    outdir = outdir or os.path.join(HERE, 'previews'); os.makedirs(outdir, exist_ok=True)
    cfg = {  # name: views (yaw, pitch)
        'default': [(0, 0), (90, 0), (35, 25)],
    }
    names = names or sorted(f[:-4] for f in os.listdir(MODELS) if f.startswith('arch_') and f.endswith('.glb'))
    for n in names:
        views = cfg.get(n, cfg['default'])
        if 'torre' in n: views = [(0, 0), (45, 0), (30, 15)]
        s = sheet(n, views, size, emissive='torre' in n)
        s.save(os.path.join(outdir, n + '.png'))
        if 'torre' in n:      # close-ups of the podium and of the crown (+ daytime view without emissive)
            hi = glbload.primitives(os.path.join(MODELS, n + '.glb'))[1]
            top = max(p['P'][:, 1].max() for p in hi)
            sheet(n, [(0, 10), (40, 22), (-35, -8)], size, emissive=True, focus=(0, 12)).save(os.path.join(outdir, n + '_podio.png'))
            sheet(n, [(0, 8), (40, 20), (90, 5)], size, emissive=True, focus=(top - 46, top - 8)).save(os.path.join(outdir, n + '_corona.png'))
            sheet(n, [(0, 0), (45, 12), (30, 15)], size, emissive=False).save(os.path.join(outdir, n + '_dia.png'))
        print('preview', n)


if __name__ == '__main__':
    make_previews(sys.argv[1:] or None)
