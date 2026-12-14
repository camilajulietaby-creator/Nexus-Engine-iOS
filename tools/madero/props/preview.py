#!/usr/bin/env python3
"""Software orthographic previews (numpy + Pillow): a 4-view contact sheet per GLB into previews/<name>.png.  `preview.py [name ...]`"""
import glob, os, sys
import numpy as np
from PIL import Image, ImageDraw
import glbread
HERE = os.path.dirname(os.path.abspath(__file__)); MODELS = os.path.abspath(os.path.join(HERE, '..', '..', '..', 'assets', 'models', 'madero')); OUT = os.path.join(HERE, 'previews')
TEX = {}
def tex(path, j=None, ti=None):
    img = j['images'][j['textures'][ti]['source']]; key = (path, 'uri' in img and img['uri'] or ti)
    if key not in TEX:
        if 'uri' in img: im = Image.open(os.path.normpath(os.path.join(os.path.dirname(path), img['uri'])))
        else:
            import io; bv = j['bufferViews'][img['bufferView']]; bn = glbread.read(path)[1]; im = Image.open(io.BytesIO(bn[bv.get('byteOffset', 0):][:bv['byteLength']]))
        TEX[key] = np.asarray(im.convert('RGBA'), np.float32) / 255
    return TEX[key]
def rotm(yaw, pitch):
    cy, sy, cp, sp = np.cos(np.radians(yaw)), np.sin(np.radians(yaw)), np.cos(np.radians(pitch)), np.sin(np.radians(pitch))
    Ry = np.array([[cy, 0, sy], [0, 1, 0], [-sy, 0, cy]]); Rx = np.array([[1, 0, 0], [0, cp, -sp], [0, sp, cp]]); return Rx @ Ry
def render(path, geo, j, yaw, pitch, size, scale, center, bg=(214, 222, 232)):
    R = rotm(yaw, pitch); img = np.zeros((size, size, 3), np.float32); img[:] = bg; zb = np.full((size, size), -1e9, np.float32); L = np.array([-.4, .7, .6]); L = L / np.linalg.norm(L)
    for g in geo:
        mat = g['mat']; pb = mat['pbrMetallicRoughness']; base = tex(path, j, pb['baseColorTexture']['index']) if 'baseColorTexture' in pb else np.ones((1, 1, 4), np.float32)
        emis = tex(path, j, mat['emissiveTexture']['index']) if 'emissiveTexture' in mat else None
        H, W = base.shape[:2]; masked = mat.get('alphaMode') == 'MASK'
        V = (g['P'] - center) @ R.T; V = np.stack([V[:, 0] * scale + size / 2, size / 2 - V[:, 1] * scale, V[:, 2]], 1); NW = g['N'] @ R.T; NW /= np.maximum(np.linalg.norm(NW, axis=1, keepdims=True), 1e-9)
        for t in g['I'].reshape(-1, 3):
            a, b, c = V[t[0]], V[t[1]], V[t[2]]; x0 = int(max(0, np.floor(min(a[0], b[0], c[0])))); x1 = int(min(size - 1, np.ceil(max(a[0], b[0], c[0])))); y0 = int(max(0, np.floor(min(a[1], b[1], c[1])))); y1 = int(min(size - 1, np.ceil(max(a[1], b[1], c[1]))))
            if x1 < x0 or y1 < y0: continue
            d = (b[1] - c[1]) * (a[0] - c[0]) + (c[0] - b[0]) * (a[1] - c[1])
            if abs(d) < 1e-9: continue
            xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + .5, np.arange(y0, y1 + 1) + .5); l0 = ((b[1] - c[1]) * (xs - c[0]) + (c[0] - b[0]) * (ys - c[1])) / d; l1 = ((c[1] - a[1]) * (xs - c[0]) + (a[0] - c[0]) * (ys - c[1])) / d; l2 = 1 - l0 - l1
            m = (l0 >= -1e-3) & (l1 >= -1e-3) & (l2 >= -1e-3)
            if not m.any(): continue
            z = l0 * a[2] + l1 * b[2] + l2 * c[2]; sub = zb[y0:y1 + 1, x0:x1 + 1]; m &= z > sub
            if not m.any(): continue
            uv = l0[..., None] * g['UV'][t[0]] + l1[..., None] * g['UV'][t[1]] + l2[..., None] * g['UV'][t[2]]; px = np.clip((uv[..., 0] * W).astype(int), 0, W - 1); py = np.clip((uv[..., 1] * H).astype(int), 0, H - 1); s = base[py, px]
            if masked: m &= s[..., 3] > .5
            if not m.any(): continue
            n = l0[..., None] * NW[t[0]] + l1[..., None] * NW[t[1]] + l2[..., None] * NW[t[2]]; n = np.where((n[..., 2:3] < 0), -n, n) if masked else n
            front = ((b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])) < 0   # screen y is flipped: CCW on screen has negative area
            if not front and not masked: n = -n * 0 + n   # back faces are shown with their stored normal (shows flipped-normal errors as dark)
            lam = np.clip((n * (R @ L)).sum(-1), 0, 1)[..., None]; col = s[..., :3] * (.38 + .72 * lam)
            if emis is not None: col = col + emis[py, px][..., :3]
            if not front and not masked: col = col * np.array([1.0, .55, .55])    # tint back faces red so winding errors are visible
            sub[m] = z[m]; img[y0:y1 + 1, x0:x1 + 1][m] = (np.clip(col, 0, 1) * 255)[m]
    return Image.fromarray(img.astype(np.uint8))
def sheet(path):
    j, geo = glbread.geometry(path); allp = np.vstack([g['P'] for g in geo]); lo, hi = allp.min(0), allp.max(0); center = (lo + hi) / 2; ext = float(np.linalg.norm(hi - lo)); size = 360; scale = size * .92 / ext
    views = [('front', 0, 0), ('side', -90, 0), ('top', 0, 89), ('3/4', 35, 24)]    # yaw 0: camera at +Z (sees the model front)
    im = Image.new('RGB', (size * 4, size + 18), (255, 255, 255)); d = ImageDraw.Draw(im)
    for k, (nm, yaw, pitch) in enumerate(views):
        im.paste(render(path, geo, j, yaw, pitch, size, scale, center), (k * size, 18)); d.text((k * size + 4, 3), '%s %s  %.2fx%.2fx%.2f m' % (os.path.basename(path)[:-4], nm, *(hi - lo)), fill=(0, 0, 0))
    return im
def main():
    os.makedirs(OUT, exist_ok=True); names = sys.argv[1:] or [os.path.basename(f)[:-4] for f in sorted(glob.glob(os.path.join(MODELS, '*.glb')))]
    for n in names:
        sheet(os.path.join(MODELS, n + '.glb')).save(os.path.join(OUT, n + '.png')); print('preview', n)
if __name__ == '__main__': main()
