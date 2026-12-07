#!/usr/bin/env python3
"""Blocky (Roblox-style, own design) characters on the Mixamo skeleton of assets/models/Ixa.glb, so every animation of the library retargets unchanged.
   Each body part is a box rigidly skinned to one bone. Eyes / mouth / mask / tie are TEXTURES (PNG drawn with PIL), never geometry.
   Output: assets/models/Block_{Ghoul,CCG,Civil,Civil2}.glb. Needs numpy + PIL. The skeleton nodes are copied from Ixa.glb (rest pose included)."""
import json, os, struct, io, math
import numpy as np
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__)); MODELS = os.path.join(HERE, '..', '..', 'assets', 'models') + os.sep

def read_glb(path):
    d = open(path, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; return json.loads(d[20:20+l])
SRC = read_glb(MODELS+'Ixa.glb'); NODES = SRC['nodes']; JOINTS = SRC['skins'][0]['joints']; NAME = {i: n['name'] for i, n in enumerate(NODES)}
JIDX = {NODES[j]['name'].replace('mixamorig:', ''): k for k, j in enumerate(JOINTS)}

def qmat(q):
    x, y, z, w = q; return np.array([[1-2*(y*y+z*z), 2*(x*y-z*w), 2*(x*z+y*w)], [2*(x*y+z*w), 1-2*(x*x+z*z), 2*(y*z-x*w)], [2*(x*z-y*w), 2*(y*z+x*w), 1-2*(x*x+y*y)]])
def local(n):
    M = np.eye(4); s = n.get('scale', [1, 1, 1]); M[:3, :3] = qmat(n.get('rotation', [0, 0, 0, 1])) @ np.diag(s); M[:3, 3] = n.get('translation', [0, 0, 0]); return M
WORLD = {}
def walk(i, P):
    WORLD[i] = P @ local(NODES[i])
    for c in NODES[i].get('children', []): walk(c, WORLD[i])
ROOT = SRC['scenes'][0]['nodes'][0]; walk(ROOT, np.eye(4))
def P(name): return WORLD[JOINTS[JIDX[name]]][:3, 3].copy()

# ---- textures -------------------------------------------------------------------------------------------------------------------------------
S = 4
from PIL import ImageFont
def font(sz, bold=True):
    for p in ('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', '/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf'):
        if os.path.exists(p): return ImageFont.truetype(p, sz)
    return ImageFont.load_default()
def vignette(im, edge=.22):
    """multiply the image by an edge-darkening mask (cheap ambient occlusion at the block borders) + a soft top-to-bottom light"""
    w, h = im.size; yy, xx = np.mgrid[0:h, 0:w]; dx = np.minimum(xx, w-1-xx)/(w/2.0); dy = np.minimum(yy, h-1-yy)/(h/2.0); d = np.minimum(dx, dy)
    m = 1.0-edge*np.clip(1.0-d*6.0, 0, 1)**2; m = m*(1.04-.08*yy/h); a = np.asarray(im.convert('RGB'), np.float32)*m[..., None]
    return Image.fromarray(np.clip(a, 0, 255).astype(np.uint8))
def shaded_png(col, w=32, h=64, edge=.22, band=None, seed=1, noise=2.5, folds=0):
    rng = np.random.default_rng(seed); a = np.ones((h, w, 3), np.float32)*np.array(col, np.float32)+rng.normal(0, noise, (h, w, 1))
    im = Image.fromarray(np.clip(a, 0, 255).astype(np.uint8)); d = ImageDraw.Draw(im)
    for k in range(folds): y = int(h*(.3+.15*k)); d.line([(2, y), (w-3, y+3)], fill=tuple(max(0, int(c*.8)) for c in col), width=1)
    if band: y0, y1, bc = band; d.rectangle([0, int(h*y0), w, int(h*y1)], fill=bc)
    im = vignette(im, edge); b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()
def canvas(w, h, col): im = Image.new('RGB', (w*S, h*S), col); return im, ImageDraw.Draw(im)
def done(im, w, h): im = im.resize((w, h), Image.LANCZOS); b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()
def face_img(path, skin, size=128):
    """user-supplied face art: white background -> transparent (only white connected to the border, so eye whites stay), cropped, fitted and composited on the skin colour"""
    from scipy import ndimage as ndi
    a = np.asarray(Image.open(path).convert('RGB')).astype(np.float32); mn = a.min(axis=2)
    lab, n = ndi.label(mn > 232); edge = set(lab[0, :]) | set(lab[-1, :]) | set(lab[:, 0]) | set(lab[:, -1]); edge.discard(0)
    bg = np.isin(lab, list(edge)); zone = ndi.binary_dilation(bg, iterations=3)
    al = np.where(zone, np.clip((248 - mn) / 70, 0, 1), 1.0); al[bg & (mn > 240)] = 0
    ys, xs = np.where(al > .15); x0, x1, y0, y1 = xs.min(), xs.max()+1, ys.min(), ys.max()+1
    rgba = np.dstack([a, al*255]).astype(np.uint8)[y0:y1, x0:x1]; im = Image.fromarray(rgba, 'RGBA'); cw, ch = im.size
    wide = cw / ch > 1.8; tw = int(size*.94) if wide else int(size*.98); th = int(ch*tw/cw)
    if th > size*.98: th = int(size*.98); tw = int(cw*th/ch)
    im = im.resize((tw, th), Image.LANCZOS); base = Image.new('RGBA', (size, size), tuple(skin)+(255,))
    base.alpha_composite(im, ((size-tw)//2, int(size*.50-th/2) if wide else (size-th)//2)); b = io.BytesIO(); base.convert('RGB').save(b, 'PNG'); return b.getvalue()
def face_png(kind, skin):
    import os
    if kind.endswith('.jpg') or kind.endswith('.png'): return face_img(os.path.join(os.path.dirname(os.path.abspath(__file__)), 'faces', kind), skin)
    w = h = 128; im, d = canvas(w, h, skin); k = S
    def ell(x0, y0, x1, y1, col): d.ellipse([x0*k, y0*k, x1*k, y1*k], fill=col)
    def rect(x0, y0, x1, y1, col, r=0): d.rounded_rectangle([x0*k, y0*k, x1*k, y1*k], radius=r*k, fill=col)
    if kind == 'player':                                                         # player look: one eye visible, the other hidden by the fringe
        ell(22, 54, 54, 84, (250, 250, 250)); ell(32, 58, 48, 82, (28, 24, 26)); ell(36, 62, 42, 69, (255, 255, 255)); d.arc([20*k, 40*k, 58*k, 60*k], 190, 350, fill=(35, 28, 30), width=3*k)
        d.line([(50*k, 112*k), (80*k, 114*k)], fill=(150, 90, 85), width=3*k)
        hair = (18, 16, 20); d.polygon([(0, 0), (128*k, 0), (128*k, 40*k), (110*k, 52*k), (96*k, 34*k), (84*k, 66*k), (70*k, 44*k), (62*k, 90*k), (74*k, 128*k), (128*k, 128*k), (128*k, 40*k), (0, 40*k)], fill=hair)
        d.polygon([(0, 0), (128*k, 0), (128*k, 30*k), (96*k, 24*k), (60*k, 36*k), (30*k, 22*k), (0, 34*k)], fill=hair)
        for x in range(8, 128, 14): d.line([(x*k, 2*k), (x*k+5*k, 30*k)], fill=(44, 40, 48), width=k)
    elif kind == 'ghoul':                                                       # white half mask with stitched grin + one red eye
        rect(14, 62, 114, 124, (238, 238, 236), 10); rect(14, 62, 114, 70, (205, 205, 200))
        d.line([(24*k, 96*k), (104*k, 96*k)], fill=(40, 40, 40), width=3*k)
        for x in range(28, 104, 10): d.line([(x*k, 84*k), (x*k, 110*k)], fill=(40, 40, 40), width=2*k)
        ell(26, 34, 52, 58, (255, 255, 255)); ell(34, 38, 46, 56, (20, 20, 22)); ell(76, 34, 102, 58, (20, 8, 8)); ell(84, 38, 96, 56, (220, 20, 30)); ell(88, 42, 93, 49, (255, 120, 120))
        rect(24, 26, 54, 31, (35, 25, 30), 2); rect(74, 24, 104, 29, (35, 25, 30), 2)
    elif kind == 'ccg':                                                         # serious investigator
        ell(26, 40, 52, 64, (255, 255, 255)); ell(76, 40, 102, 64, (255, 255, 255)); ell(34, 44, 48, 62, (40, 55, 80)); ell(84, 44, 98, 62, (40, 55, 80)); ell(38, 48, 44, 56, (10, 10, 14)); ell(88, 48, 94, 56, (10, 10, 14))
        rect(22, 30, 56, 36, (30, 25, 25), 2); rect(72, 30, 106, 36, (30, 25, 25), 2); rect(44, 94, 84, 99, (150, 80, 75), 2)
    else:                                                                       # civilian: friendly
        ell(30, 44, 50, 66, (255, 255, 255)); ell(78, 44, 98, 66, (255, 255, 255)); ell(36, 48, 48, 64, (25, 20, 20)); ell(84, 48, 96, 64, (25, 20, 20)); ell(40, 51, 45, 56, (255, 255, 255)); ell(88, 51, 93, 56, (255, 255, 255))
        d.arc([34*k, 70*k, 94*k, 108*k], 20, 160, fill=(120, 40, 40), width=4*k); ell(22, 74, 36, 86, (240, 150, 140)); ell(92, 74, 106, 86, (240, 150, 140))
    return done(im, w, h)
def torso_png(kind, shirt):
    w, h = 128, 160; im, d = canvas(w, h, shirt); k = S
    if kind == 'ccg':                                                           # dark suit, white shirt V, red tie, lapels
        d.polygon([(34*k, 0), (94*k, 0), (64*k, 74*k)], fill=(240, 240, 240)); d.polygon([(34*k, 0), (14*k, 0), (62*k, 96*k), (64*k, 74*k)], fill=(20, 22, 30)); d.polygon([(94*k, 0), (114*k, 0), (66*k, 96*k), (64*k, 74*k)], fill=(20, 22, 30))
        d.polygon([(58*k, 14*k), (70*k, 14*k), (72*k, 30*k), (64*k, 34*k), (56*k, 30*k)], fill=(170, 20, 30)); d.polygon([(56*k, 30*k), (72*k, 30*k), (76*k, 120*k), (64*k, 130*k), (52*k, 120*k)], fill=(170, 20, 30))
        for y in (110, 140): d.ellipse([60*k, y*k, 68*k, (y+8)*k], fill=(200, 180, 60))
    elif kind == 'player':                                                      # black tee, own print: red eye emblem + words (the torso block is ~0.46 x 0.55, texture is 128 x 160)
        d.text((64*k, 20*k), 'NIGHT', font=font(15*k), fill=(225, 225, 230), anchor='mm'); d.text((64*k, 122*k), 'HUNTER', font=font(15*k), fill=(225, 225, 230), anchor='mm')
        d.ellipse([34*k, 36*k, 94*k, 100*k], fill=(18, 18, 22), outline=(200, 30, 40), width=3*k); d.ellipse([46*k, 50*k, 82*k, 86*k], fill=(200, 25, 35)); d.ellipse([58*k, 52*k, 70*k, 84*k], fill=(10, 10, 12)); d.ellipse([52*k, 56*k, 59*k, 63*k], fill=(255, 150, 150))
        for x in (30, 50, 78, 98): d.line([(x*k, 100*k), ((x+3)*k, 112*k)], fill=(160, 20, 28), width=2*k)
        d.rectangle([0, 148*k, 128*k, 160*k], fill=(14, 14, 18)); d.rectangle([54*k, 150*k, 74*k, 158*k], outline=(150, 150, 156), width=k)   # belt + buckle
    elif kind == 'ghoul':                                                       # black hoodie: pocket + hood strings + small red emblem (own design)
        d.rounded_rectangle([20*k, 118*k, 108*k, 170*k], radius=6*k, outline=(60, 60, 66), width=3*k)
        for x in (50, 78): d.line([(x*k, 0), (x*k, 60*k)], fill=(200, 200, 205), width=3*k)
        d.polygon([(64*k, 74*k), (76*k, 90*k), (64*k, 106*k), (52*k, 90*k)], outline=(210, 30, 40), width=3*k); d.line([(64*k, 70*k), (64*k, 110*k)], fill=(210, 30, 40), width=3*k)
    else:
        d.rectangle([0, 80*k, w*k, 96*k], fill=tuple(max(0, c-35) for c in shirt)); d.rounded_rectangle([40*k, 0, 88*k, 16*k], radius=8*k, fill=(235, 220, 200))
    out = Image.open(io.BytesIO(done(im, w, h))); out = vignette(out, .16); b = io.BytesIO(); out.save(b, 'PNG'); return b.getvalue()

# ---- geometry -------------------------------------------------------------------------------------------------------------------------------
class Mesh:
    def __init__(s): s.mats = []; s.prims = {}; s.png = {}
    def mat(s, key, color, tex=None): 
        if key not in s.prims: s.mats.append((key, color, tex)); s.prims[key] = dict(p=[], n=[], uv=[], j=[], i=[])
        return s.prims[key]
    def quad(s, key, pts, uvs, joint):
        Pm = s.prims[key]; p = np.array(pts, np.float32); n = np.cross(p[1]-p[0], p[3]-p[0]); n /= max(np.linalg.norm(n), 1e-9); b = len(Pm['p'])
        Pm['p'] += [list(x) for x in p]; Pm['n'] += [list(n)]*4; Pm['uv'] += [list(u) for u in uvs]; Pm['j'] += [joint]*4; Pm['i'] += [b, b+1, b+2, b, b+2, b+3]
def add_scanned_hair(m, path, scale=.33, bottom_y=.55, up=.15, back=-.02):
    """Meshy hair (decimated by tools/models/glb_optimize.py) rigidly skinned to the Head joint. Source is ~1.3 m wide, so it is scaled down to a head-sized cap:
       its rim (y = bottom_y) lands `up` above the Head joint, centred on the head; the fringe points +z (the face side)."""
    d = open(path, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+l]); bn = d[20+l+8:]
    def acc(i):
        a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; nc = {'SCALAR': 1, 'VEC2': 2, 'VEC3': 3}[a['type']]; dt = {5126: np.float32, 5125: np.uint32}[a['componentType']]
        return np.frombuffer(bn, dt, a['count']*nc, bv.get('byteOffset', 0)).reshape(a['count'], nc)
    pr = j['meshes'][0]['primitives'][0]; pos = acc(pr['attributes']['POSITION']).astype(np.float64); nor = acc(pr['attributes']['NORMAL']); uv = acc(pr['attributes']['TEXCOORD_0']); idx = acc(pr['indices'])[:, 0]
    bv = j['bufferViews'][j['images'][0]['bufferView']]; tex = bn[bv.get('byteOffset', 0):][:bv['byteLength']]
    head = P('Head'); pos = (pos-np.array([0, bottom_y, 0]))*scale+np.array([0, up, back])+head
    m.mat('hairmesh', (1, 1, 1), 'hairmesh.jpg'); m.png['hairmesh.jpg'] = tex; Pm = m.prims['hairmesh']; b = len(Pm['p'])
    Pm['p'] += pos.tolist(); Pm['n'] += nor.tolist(); Pm['uv'] += [[u, 1-v] for u, v in uv]; Pm['j'] += [JIDX['Head']]*len(pos); Pm['i'] += (idx+b).tolist()   # uv.y is flipped again when written

def obox(m, center, yax, size, joint, mats, zhint=(0, 0, 1), uv=None):
    """oriented box: local y along `yax`; size (sx, sy, sz); mats = dict face->key for faces '+z','-z','+x','-x','+y','-y' (default 'skin')"""
    y = np.array(yax, float); y /= np.linalg.norm(y); z = np.array(zhint, float); x = np.cross(y, z)
    if np.linalg.norm(x) < 1e-6: x = np.cross(y, (1, 0, 0))
    x /= np.linalg.norm(x); z = np.cross(x, y); c = np.array(center, float); hx, hy, hz = [v/2 for v in size]
    def v(a, b, d): return c + x*a*hx + y*b*hy + z*d*hz
    F = {'+z': ([v(-1, -1, 1), v(1, -1, 1), v(1, 1, 1), v(-1, 1, 1)]), '-z': ([v(1, -1, -1), v(-1, -1, -1), v(-1, 1, -1), v(1, 1, -1)]),
         '+x': ([v(1, -1, 1), v(1, -1, -1), v(1, 1, -1), v(1, 1, 1)]), '-x': ([v(-1, -1, -1), v(-1, -1, 1), v(-1, 1, 1), v(-1, 1, -1)]),
         '+y': ([v(-1, 1, 1), v(1, 1, 1), v(1, 1, -1), v(-1, 1, -1)]), '-y': ([v(-1, -1, -1), v(1, -1, -1), v(1, -1, 1), v(-1, -1, 1)])}
    for f, pts in F.items():
        key = mats.get(f, mats.get('*', 'skin')); m.quad(key, pts, (uv or {}).get(f, [(0, 0), (1, 0), (1, 1), (0, 1)]), joint)
def limb(m, a, b, w, d, joint, key, overlap=.01):
    a = P(a); b = P(b); ax = b-a; L = np.linalg.norm(ax); obox(m, (a+b)/2, ax, (w, L+overlap*2, d), JIDX[joint], {'*': key})

def build(var):
    m = Mesh(); c255 = lambda c: tuple(int(x*255) for x in c)
    def tmat(key, col, w=32, h=64, **kw):                                    # every body part gets a small shaded texture (edge occlusion, grain) instead of a flat colour
        m.mat(key, (1, 1, 1), key+'.png'); m.png[key+'.png'] = shaded_png(c255(col), w, h, **kw)
    skin = var['skin']; tmat('skin', skin, edge=.18, seed=2); tmat('shirt', var['shirt'], 64, 64, seed=3, folds=2); tmat('sleeve', var['sleeve'], 32, 64, seed=4, band=(.86, 1.0, tuple(int(c*255*.8) for c in var['sleeve'])))
    tmat('pants', var['pants'], 32, 64, seed=5, folds=2); tmat('shoes', var['shoes'], 32, 32, seed=6, band=(.78, 1.0, (235, 235, 238))); tmat('hair', var['hair'], 32, 64, seed=7, edge=.1, noise=5)
    m.mat('face', (1, 1, 1), 'face.png'); m.mat('torsofront', (1, 1, 1), 'torso.png'); m.png['face.png'] = face_png(var['face'], c255(skin)); m.png['torso.png'] = torso_png(var['torso'], c255(var['shirt']))
    hip = P('Hips'); neck = P('Neck'); sp = P('Spine'); head = P('Head')
    # torso: one printed front across two blocks (pelvis block below, chest block above) so the waist can still twist; texture split at v = .6
    low = hip[1]-.05; top = neck[1]+.02; mid = sp[1]; split = (top-mid)/(top-low)
    fv = lambda t0, t1: [(0, 1-t1), (1, 1-t1), (1, 1-t0), (0, 1-t0)]    # image rows t0 (top) .. t1 (bottom) -> uvs (flipped again when written)
    obox(m, (0, (low+mid)/2, hip[2]), (0, 1, 0), (.46, mid-low, .25), JIDX['Hips'], {'*': 'shirt', '+z': 'torsofront'}, uv={'+z': fv(split, 1.0)})
    obox(m, (0, (mid+top)/2, hip[2]), (0, 1, 0), (.46, top-mid, .25), JIDX['Spine2'], {'*': 'shirt', '+z': 'torsofront'}, uv={'+z': fv(0.0, split)})
    # head: cube + face texture quad on the front + hair
    hs = .32; hc = head+np.array([0, .125, 0]); obox(m, hc, (0, 1, 0), (hs, hs, hs), JIDX['Head'], {'*': 'skin'})
    f = hs*.5+.0015; fs = hs*.5*.98; m.quad('face', [(hc[0]-fs, hc[1]-fs, hc[2]+f), (hc[0]+fs, hc[1]-fs, hc[2]+f), (hc[0]+fs, hc[1]+fs, hc[2]+f), (hc[0]-fs, hc[1]+fs, hc[2]+f)], [(0, 0), (1, 0), (1, 1), (0, 1)], JIDX['Head'])
    hh = var.get('hair_style', 'short'); H = JIDX['Head']; hz = hc[2]; X = lambda dx, dy, dz: hc+np.array([dx, dy, dz])
    if hh == 'scanned': add_scanned_hair(m, HERE+os.sep+'hair'+os.sep+'hair_meshy_20k.glb')
    else: obox(m, X(0, hs/2+.02, -.01), (0, 1, 0), (hs+.03, .075, hs+.04), H, {'*': 'hair'})                       # cap
    if hh != 'scanned': obox(m, X(0, .03, -hs/2-.012), (0, 1, 0), (hs+.03, hs*.8, .035), H, {'*': 'hair'})                         # back of the head
    if hh == 'long': obox(m, X(0, -.1, -hs/2-.02), (0, 1, 0), (hs+.04, hs*1.3, .045), H, {'*': 'hair'})
    if hh == 'tuft': obox(m, X(.03, hs/2+.09, .02), (0, 1, 0), (.1, .1, .1), H, {'*': 'hair'})
    if hh == 'long_fringe':                                                                                     # the player's look: long black hair, curtains, fringe over one eye
        obox(m, X(0, -.13, -hs/2-.03), (0, 1, 0), (hs+.07, hs*1.55, .06), H, {'*': 'hair'}); obox(m, X(0, -.19, -hs/2-.07), (0, 1, 0), (hs+.02, hs*1.1, .05), H, {'*': 'hair'})   # layered back
        for sx in (-1, 1): obox(m, X(sx*(hs/2+.026), -.05, -.02), (0, 1, 0), (.05, .30, hs*.85), H, {'*': 'hair'})                                              # side curtains
        obox(m, X(0, hs/2-.03, hs/2+.02), (0, 1, 0), (hs+.03, .07, .04), H, {'*': 'hair'})                                                                         # forehead band
        obox(m, X(-.075, .045, hs/2+.02), (.22, 1, 0), (.12, .17, .03), H, {'*': 'hair'}); obox(m, X(-.015, .06, hs/2+.026), (-.2, 1, 0), (.09, .15, .03), H, {'*': 'hair'}); obox(m, X(.075, .095, hs/2+.02), (.3, 1, 0), (.07, .1, .03), H, {'*': 'hair'})   # fringe
    # arms / legs: thicker than before, closer to Roblox's R15 proportions
    for side in ('Left', 'Right'):
        limb(m, side+'Arm', side+'ForeArm', .17, .17, side+'Arm', 'sleeve'); limb(m, side+'ForeArm', side+'Hand', .15, .15, side+'ForeArm', var.get('forearm', 'sleeve'))
        h = P(side+'Hand'); d = h-P(side+'ForeArm'); d /= np.linalg.norm(d); obox(m, h+d*.045, d, (.12, .13, .13), JIDX[side+'Hand'], {'*': 'skin'})
        limb(m, side+'UpLeg', side+'Leg', .21, .21, side+'UpLeg', 'pants'); limb(m, side+'Leg', side+'Foot', .185, .185, side+'Leg', 'pants')
        ft = P(side+'Foot'); obox(m, (ft[0], ft[1]-.045, ft[2]+.05), (0, 1, 0), (.185, .11, .32), JIDX[side+'Foot'], {'*': 'shoes'})
    return m

def write(m, path):
    bin_ = bytearray(); views = []; accs = []
    def add(data, target=None):
        while len(bin_) % 4: bin_.append(0)
        v = {'buffer': 0, 'byteOffset': len(bin_), 'byteLength': len(data)}
        if target: v['target'] = target
        bin_.extend(data); views.append(v); return len(views)-1
    def acc(arr, ct, typ, tgt=None, mm=False):
        dd = {'bufferView': add(arr.tobytes(), tgt), 'componentType': ct, 'count': len(arr), 'type': typ}
        if mm: dd['min'] = [float(x) for x in arr.min(0)]; dd['max'] = [float(x) for x in arr.max(0)]
        accs.append(dd); return len(accs)-1
    images = []; textures = []; materials = []; prims = []; texid = {}
    for key, color, tex in m.mats:
        if not m.prims[key]['i']: continue
        pbr = {'baseColorFactor': list(color)+[1.0], 'metallicFactor': 0.0, 'roughnessFactor': .85}
        if tex:
            if tex not in texid: images.append({'bufferView': add(m.png[tex]), 'mimeType': 'image/jpeg' if m.png[tex][:2] == b'\xff\xd8' else 'image/png', 'name': tex}); textures.append({'source': len(images)-1, 'sampler': 0}); texid[tex] = len(textures)-1
            pbr['baseColorTexture'] = {'index': texid[tex]}
        materials.append({'name': key, 'pbrMetallicRoughness': pbr, 'doubleSided': key == 'hairmesh'})
        Pm = m.prims[key]; pos = np.array(Pm['p'], np.float32); nor = np.array(Pm['n'], np.float32); uv = np.array(Pm['uv'], np.float32); uv[:, 1] = 1-uv[:, 1]
        jn = np.zeros((len(pos), 4), np.uint16); jn[:, 0] = np.array(Pm['j'], np.uint16); wt = np.zeros((len(pos), 4), np.float32); wt[:, 0] = 1.0
        prims.append({'attributes': {'POSITION': acc(pos, 5126, 'VEC3', 34962, True), 'NORMAL': acc(nor, 5126, 'VEC3', 34962), 'TEXCOORD_0': acc(uv, 5126, 'VEC2', 34962), 'JOINTS_0': acc(jn, 5123, 'VEC4', 34962), 'WEIGHTS_0': acc(wt, 5126, 'VEC4', 34962)},
                      'indices': acc(np.array(Pm['i'], np.uint32), 5125, 'SCALAR', 34963), 'material': len(materials)-1})
    ibm = np.array([np.linalg.inv(WORLD[j]).T.reshape(16) for j in JOINTS], np.float32)       # glTF stores column-major
    ibm_acc = acc(ibm.reshape(-1, 16), 5126, 'MAT4')
    nodes = json.loads(json.dumps(NODES)); nodes[66] = {'mesh': 0, 'name': 'BlockBody', 'skin': 0}
    j = {'asset': {'version': '2.0', 'generator': 'nexus gen_blocky.py'}, 'scene': 0, 'scenes': [{'name': 'Scene', 'nodes': [ROOT]}], 'nodes': nodes, 'materials': materials, 'meshes': [{'name': 'BlockBody', 'primitives': prims}],
         'skins': [{'inverseBindMatrices': ibm_acc, 'joints': JOINTS, 'name': 'Armature'}], 'accessors': accs, 'bufferViews': views, 'buffers': [{'byteLength': len(bin_)}],
         'images': images, 'textures': textures, 'samplers': [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 33071, 'wrapT': 33071}]}
    js = json.dumps(j, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4)
    while len(bin_) % 4: bin_.append(0)
    out = struct.pack('<III', 0x46546C67, 2, 12+8+len(js)+8+len(bin_)) + struct.pack('<II', len(js), 0x4E4F534A) + js + struct.pack('<II', len(bin_), 0x004E4942) + bytes(bin_)
    open(path, 'wb').write(out)

C = lambda r, g, b: (r/255, g/255, b/255)
VARS = {
 'Block_Ghoul': dict(skin=C(236, 222, 190), shirt=C(22, 22, 26), sleeve=C(22, 22, 26), pants=C(16, 16, 20), shoes=C(20, 20, 24), hair=C(18, 16, 20), face='face1_ghoul.jpg', torso='player', hair_style='scanned', forearm='skin'),
 'Block_CCG': dict(skin=C(235, 200, 170), shirt=C(26, 30, 44), sleeve=C(26, 30, 44), pants=C(26, 30, 44), shoes=C(14, 14, 16), hair=C(20, 18, 22), face='face2_ccg.jpg', torso='ccg', hair_style='short'),
 'Block_Civil': dict(skin=C(245, 210, 180), shirt=C(52, 110, 190), sleeve=C(52, 110, 190), pants=C(190, 170, 130), shoes=C(70, 50, 40), hair=C(90, 55, 30), face='face3_civil.jpg', torso='civil', hair_style='short', forearm='skin'),
 'Block_Civil2': dict(skin=C(210, 160, 125), shirt=C(200, 70, 80), sleeve=C(200, 70, 80), pants=C(60, 60, 80), shoes=C(240, 240, 240), hair=C(30, 20, 18), face='face4_civil2.jpg', torso='civil', hair_style='long', forearm='skin'),
}
if __name__ == '__main__':
    for name, var in VARS.items():
        m = build(var); write(m, MODELS+name+'.glb'); print(name, os.path.getsize(MODELS+name+'.glb')//1024, 'KB', sum(len(P['i'])//3 for P in m.prims.values()), 'tris')
