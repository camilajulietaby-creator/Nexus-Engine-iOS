#!/usr/bin/env python3
"""Procedural humanoid animation pack for NEXUS (Mixamo skeleton, same bone names as assets/animations/Mixamo_Library.glb).
Poses are authored in WORLD directions (aim a limb at a direction, or rotate a bone about world axes); forward kinematics on the
library skeleton turns them into local rotations, so the clips retarget like any other library clip.
usage: python3 gen_anim_pack.py assets/animations/Mixamo_Library.glb assets/animations/NX_Pack1.glb"""
import sys, json, struct, math
import numpy as np
src, dst = sys.argv[1:3]
d = open(src, 'rb').read(); n, _ = struct.unpack('<II', d[12:20]); J = json.loads(d[20:20+n]); BIN = d[28+n:]
nodes = J['nodes']; idx = {x['name'].replace('mixamorig:', ''): i for i, x in enumerate(nodes)}
# ---------- quaternion helpers (x,y,z,w)
def qm(a, b):
    ax, ay, az, aw = a; bx, by, bz, bw = b
    return np.array([aw*bx+ax*bw+ay*bz-az*by, aw*by-ax*bz+ay*bw+az*bx, aw*bz+ax*by-ay*bx+az*bw, aw*bw-ax*bx-ay*by-az*bz])
def qc(a): return np.array([-a[0], -a[1], -a[2], a[3]])
def qv(q, v):
    u = np.array(q[:3]); w = q[3]; return v + 2*np.cross(u, np.cross(u, v) + w*v)
def qexp(rv):  # rotation vector (degrees) -> quat
    r = np.radians(np.array(rv, float)); a = np.linalg.norm(r)
    if a < 1e-9: return np.array([0, 0, 0, 1.])
    return np.append(r/a*math.sin(a/2), math.cos(a/2))
def qfromto(a, b):
    a = a/np.linalg.norm(a); b = b/np.linalg.norm(b); c = np.dot(a, b)
    if c > 0.999999: return np.array([0, 0, 0, 1.])
    if c < -0.999999:
        ax = np.cross(a, [1, 0, 0]);
        if np.linalg.norm(ax) < 1e-3: ax = np.cross(a, [0, 1, 0])
        ax /= np.linalg.norm(ax); return np.append(ax, 0.)
    ax = np.cross(a, b); q = np.append(ax, 1+c); return q/np.linalg.norm(q)
def norm(q): return q/np.linalg.norm(q)
# ---------- skeleton (DFS from the scene root)
parent = {}
for i, x in enumerate(nodes):
    for c in x.get('children', []): parent[c] = i
root = J['scenes'][0]['nodes'][0]; order = []
def dfs(i):
    order.append(i)
    for c in nodes[i].get('children', []): dfs(c)
dfs(root); bones = [i for i in order if nodes[i]['name'].startswith('mixamorig:')]
rest_r = {i: np.array(nodes[i].get('rotation', [0, 0, 0, 1.])) for i in order}
rest_t = {i: np.array(nodes[i].get('translation', [0, 0, 0.])) for i in order}
CHILD = {'Arm': 'ForeArm', 'ForeArm': 'Hand', 'UpLeg': 'Leg', 'Leg': 'Foot', 'Foot': 'ToeBase', 'Spine': 'Spine1', 'Spine1': 'Spine2', 'Spine2': 'Neck', 'Neck': 'Head'}
def fk(rot, aim, hips_off):
    W = {}; P = {}; loc = {}
    for i in order:
        nm = nodes[i]['name'].replace('mixamorig:', ''); p = parent.get(i)
        Pw = W[p] if p is not None else np.array([0, 0, 0, 1.]); Pp = P[p] if p is not None else np.zeros(3)
        t = rest_t[i] + (hips_off if nm == 'Hips' else 0)
        Rb = qm(Pw, rest_r[i]); Dw = np.array([0, 0, 0, 1.])
        if nm in aim:
            side = 'Left' if nm.startswith('Left') else 'Right' if nm.startswith('Right') else ''
            base = nm[len(side):]; ch = idx.get(side+CHILD[base]) if base in CHILD else None
            tgt = np.array(aim[nm], float)
            if ch is not None and np.linalg.norm(tgt) > 1e-6: Dw = qfromto(qv(Rb, rest_t[ch]), tgt)
        elif nm in rot: Dw = qexp(rot[nm])
        Rw = norm(qm(Dw, Rb)); W[i] = Rw; P[i] = Pp + qv(Pw, t); loc[i] = norm(qm(qc(Pw), Rw))
    return W, P, loc
# rest world pose -> sides / rest directions
Wr, Pr, _ = fk({}, {}, np.zeros(3))
SL = 1.0 if Pr[idx['LeftArm']][0] > Pr[idx['RightArm']][0] else -1.0     # world X of the character's left
FWD = 1.0 if Pr[idx['LeftToeBase']][2] > Pr[idx['LeftFoot']][2] else -1.0
assert FWD > 0, "character does not face +Z"
def restdir(nm):
    side = 'Left' if nm.startswith('Left') else 'Right' if nm.startswith('Right') else ''; base = nm[len(side):]
    v = Pr[idx[side+CHILD[base]]] - Pr[idx[nm]]; return v/np.linalg.norm(v)
REST = {nm: restdir(nm) for nm in ['LeftArm', 'RightArm', 'LeftForeArm', 'RightForeArm', 'LeftUpLeg', 'RightUpLeg', 'LeftLeg', 'RightLeg', 'LeftFoot', 'RightFoot']}
# the library rest pose is a T-pose: 'rest' for the arms means arms relaxed at the sides, so clips never leave them horizontal
REST.update({'LeftArm': np.array([SL*.1, -.97, .02]), 'RightArm': np.array([-SL*.1, -.97, .02]), 'LeftForeArm': np.array([SL*.06, -.93, .2]), 'RightForeArm': np.array([-SL*.06, -.93, .2])})
FLOOR0 = min(Pr[idx[k]][1] for k in ['LeftFoot', 'RightFoot', 'LeftToeBase', 'RightToeBase'])
MIN0 = min(Pr[i][1] for i in bones)
def S(x): return SL*x   # +x = character left
def Rr(x): return -SL*x  # +x = character right
# ---------- keyframe machinery
def lerp(a, b, t): return a+(b-a)*t
def sample(keys, t):
    ks = sorted(keys, key=lambda k: k['t'])
    if t <= ks[0]['t']: return ks[0]
    for a, b in zip(ks, ks[1:]):
        if t <= b['t']:
            u = (t-a['t'])/(b['t']-a['t']); u = u*u*(3-2*u); out = {'rot': {}, 'aim': {}, 'hips': lerp(np.array(a.get('hips', [0, 0, 0.])), np.array(b.get('hips', [0, 0, 0.])), u)}
            for nm in set(a.get('rot', {})) | set(b.get('rot', {})): out['rot'][nm] = lerp(np.array(a.get('rot', {}).get(nm, [0, 0, 0.])), np.array(b.get('rot', {}).get(nm, [0, 0, 0.])), u)
            for nm in set(a.get('aim', {})) | set(b.get('aim', {})):
                va = np.array(a['aim'][nm], float); vb = np.array(b['aim'][nm], float)
                va /= np.linalg.norm(va); vb /= np.linalg.norm(vb); v = lerp(va, vb, u); out['aim'][nm] = v/np.linalg.norm(v)
            return out
    return ks[-1]
def pose_samples(keys, dur, plant=None, support=None, fps=30):
    ts = [min(i/fps, dur) for i in range(int(round(dur*fps))+1)]; frames = []
    for t in ts:
        k = sample(keys, t); rot = {a: b for a, b in k.get('rot', {}).items()}
        aim = dict(k.get('aim', {}))
        off = np.array(k.get('hips', [0, 0, 0.]), float)
        W, P, loc = fk(rot, aim, off)
        if plant == 'feet' or plant == 'support':
            names = ['LeftFoot', 'LeftToeBase'] if plant == 'support' else ['LeftFoot', 'RightFoot', 'LeftToeBase', 'RightToeBase']
            cur = np.mean([P[idx[x]] for x in names], axis=0); ref = np.mean([Pr[idx[x]] for x in names], axis=0)
            fl = min(P[idx[x]][1] for x in names); off = off+np.array([ref[0]-cur[0], FLOOR0-fl, ref[2]-cur[2]])
        elif plant == 'ground':
            off = off+np.array([0, MIN0-min(P[i][1] for i in bones), 0])
        W, P, loc = fk(rot, aim, off); frames.append((t, loc, rest_t[idx['Hips']]+off))
    return frames
# ---------- clips
L, R = 'Left', 'Right'
def arms(upL, foL, upR, foR): return {'LeftArm': upL, 'LeftForeArm': foL, 'RightArm': upR, 'RightForeArm': foR}
GUARD = arms((S(.25), -.75, .45), (S(-.1), .55, .85), (Rr(.25), -.75, .45), (Rr(-.1), .55, .85))
CLIPS = {}
CLIPS['NX_Breathing'] = (2.4, None, None, [
    {'t': 0, 'rot': {'Spine': (0, 0, 0), 'Spine1': (0, 0, 0), 'Spine2': (0, 0, 0), 'Head': (0, 0, 0), 'LeftShoulder': (0, 0, 0), 'RightShoulder': (0, 0, 0)}, 'hips': (0, 0, 0)},
    {'t': 1.2, 'rot': {'Spine': (1.2, 0, 0), 'Spine1': (1.4, 0, 0), 'Spine2': (1.8, 0, 0), 'Head': (-2.2, 0, 0), 'LeftShoulder': (0, 0, S(2.5)), 'RightShoulder': (0, 0, Rr(2.5))}, 'hips': (0, -.006, 0)},
    {'t': 2.4, 'rot': {'Spine': (0, 0, 0), 'Spine1': (0, 0, 0), 'Spine2': (0, 0, 0), 'Head': (0, 0, 0), 'LeftShoulder': (0, 0, 0), 'RightShoulder': (0, 0, 0)}, 'hips': (0, 0, 0)}])
def crouch(a):
    return {'t': a[0], 'rot': {'Spine': (24+a[1], 0, 0), 'Spine1': (10+a[1], 0, 0), 'Spine2': (4, 0, 0), 'Neck': (-12, 0, 0), 'Head': (-24-a[1], 0, 0)},
            'aim': {'LeftUpLeg': (S(.12), -.55, .83), 'RightUpLeg': (Rr(.12), -.55, .83), 'LeftLeg': (S(.08), -.8, -.6), 'RightLeg': (Rr(.08), -.8, -.6), 'LeftFoot': (S(.05), -.25, .97), 'RightFoot': (Rr(.05), -.25, .97),
                    'LeftArm': (S(.2), -.7, .45), 'RightArm': (Rr(.2), -.7, .45), 'LeftForeArm': (S(.05), -.45, .9), 'RightForeArm': (Rr(.05), -.45, .9)}}
CLIPS['NX_Crouch'] = (2.4, 'feet', None, [crouch((0, 0)), crouch((1.2, 2.5)), crouch((2.4, 0))])
def pk(t, up, fo, twist, hipz=0, lean=8):
    a = dict(GUARD); a['RightArm'] = up; a['RightForeArm'] = fo
    return {'t': t, 'aim': a, 'rot': {'Spine': (lean, Rr(twist)*.4, 0), 'Spine1': (lean/2, Rr(twist)*.35, 0), 'Spine2': (0, Rr(twist)*.25, 0), 'Hips': (0, Rr(twist)*.3, 0), 'Head': (-4, 0, 0)}, 'hips': (0, 0, hipz)}
CLIPS['NX_Punch'] = (0.85, None, None, [
    pk(0, GUARD['RightArm'], GUARD['RightForeArm'], 0), pk(.18, (Rr(.1), -.45, -.45), (Rr(-.05), .35, .6), -22, -.04),
    pk(.32, (Rr(-.02), .08, 1), (Rr(-.02), .1, 1), 26, .12), pk(.44, (Rr(-.02), .08, 1), (Rr(-.02), .1, 1), 26, .12), pk(.85, GUARD['RightArm'], GUARD['RightForeArm'], 0)])
def kk(t, thigh, shin, foot, lean, hipz=0):
    a = arms((S(.65), -.7, .15), (S(.3), .5, .75), (Rr(.65), -.7, .15), (Rr(.3), .5, .75)); a.update({'RightUpLeg': thigh, 'RightLeg': shin, 'RightFoot': foot})
    return {'t': t, 'aim': a, 'rot': {'Spine': (lean, 0, 0), 'Spine1': (lean/2, 0, 0), 'Head': (-lean/2, 0, 0)}, 'hips': (0, 0, hipz)}
RU, RL, RF = REST['RightUpLeg'], REST['RightLeg'], REST['RightFoot']
CLIPS['NX_Kick'] = (1.1, 'support', None, [
    kk(0, 'rest', 'rest', 'rest', 0), kk(.28, (Rr(.12), .1, .99), (Rr(.05), -.95, .25), (0, -.4, .9), -10, -.03),
    kk(.45, (Rr(.1), .25, .96), (Rr(.05), .2, .98), (0, .3, .95), -16, -.05), kk(.65, (Rr(.12), .1, .99), (Rr(.05), -.95, .25), (0, -.4, .9), -10, -.03), kk(1.1, 'rest', 'rest', 'rest', 0)])
def hr(t, sp, hd, hz, up, fo):
    return {'t': t, 'aim': arms(up[0], fo[0], up[1], fo[1]), 'rot': {'Spine': (sp, 0, 0), 'Spine1': (sp*.6, 0, 0), 'Spine2': (sp*.4, 0, 0), 'Head': (hd, 0, 0)}, 'hips': (0, 0, hz)}
CLIPS['NX_Hit_Reaction'] = (0.9, None, None, [
    hr(0, 0, 0, 0, ('rest', 'rest'), ('rest', 'rest')),
    hr(.12, -20, -26, -.07, ((S(.7), -.45, -.5), (Rr(.7), -.45, -.5)), ((S(.3), -.2, .35), (Rr(.3), -.2, .35))),
    hr(.4, -10, -10, -.03, ((S(.5), -.7, -.2), (Rr(.5), -.7, -.2)), ((S(.2), -.4, .5), (Rr(.2), -.4, .5))), hr(.9, 0, 0, 0, ('rest', 'rest'), ('rest', 'rest'))])
def dk(t, hx, hy, hz, sp, legs, armv, head=0):
    return {'t': t, 'rot': {'Hips': (hx, 0, 0), 'Spine': (sp, 0, 0), 'Spine1': (sp/2, 0, 0), 'Head': (head, 0, 0)}, 'hips': (0, hy, hz),
            'aim': {'LeftUpLeg': legs[0] if legs else 'rest', 'RightUpLeg': legs[1] if legs else 'rest', 'LeftLeg': legs[2] if legs else 'rest', 'RightLeg': legs[3] if legs else 'rest', **armv}}
RESTARMS = {'LeftArm': 'rest', 'RightArm': 'rest', 'LeftForeArm': 'rest', 'RightForeArm': 'rest'}
CLIPS['NX_Death_Back'] = (2.0, 'ground', None, [
    dk(0, 0, 0, 0, 0, None, RESTARMS),
    dk(.35, -8, -.04, -.05, -10, None, arms((S(.6), -.6, -.3), (Rr(.6), -.6, -.3), (S(.3), -.2, .3), (Rr(.3), -.2, .3)) and {'LeftArm': (S(.6), -.6, -.3), 'RightArm': (Rr(.6), -.6, -.3), 'LeftForeArm': (S(.3), -.2, .3), 'RightForeArm': (Rr(.3), -.2, .3)}),
    dk(.9, -50, -.4, -.35, -5, ((S(.1), -.7, .7), (Rr(.1), -.7, .7), (S(.05), -.8, -.5), (Rr(.05), -.8, -.5)), {'LeftArm': (S(.8), .2, -.5), 'RightArm': (Rr(.8), .2, -.5), 'LeftForeArm': (S(.9), .2, -.2), 'RightForeArm': (Rr(.9), .2, -.2)}, -8),
    dk(1.5, -88, -.7, -.6, 0, ((S(.12), .25, .96), (Rr(.12), .25, .96), (S(.05), -.15, .99), (Rr(.05), -.15, .99)), {'LeftArm': (S(.85), 0, -.5), 'RightArm': (Rr(.85), 0, -.5), 'LeftForeArm': (S(.9), 0, -.2), 'RightForeArm': (Rr(.9), 0, -.2)}, -4),
    dk(2.0, -88, -.7, -.6, 0, ((S(.12), .25, .96), (Rr(.12), .25, .96), (S(.05), -.15, .99), (Rr(.05), -.15, .99)), {'LeftArm': (S(.85), 0, -.5), 'RightArm': (Rr(.85), 0, -.5), 'LeftForeArm': (S(.9), 0, -.2), 'RightForeArm': (Rr(.9), 0, -.2)}, -4)])
def wv(t, up, fo, sp=0, hd=0): return {'t': t, 'aim': {'RightArm': up, 'RightForeArm': fo}, 'rot': {'Spine': (0, Rr(sp), 0), 'Head': (0, S(hd), 0)}}
UP = (Rr(.9), .5, 0)
CLIPS['NX_Wave'] = (2.6, None, None, [wv(0, 'rest', 'rest'), wv(.45, UP, (Rr(.1), 1, .1), 4, 6), wv(.8, UP, (Rr(.7), .75, .1), 4, 6), wv(1.15, UP, (Rr(-.3), .9, .1), 4, 6), wv(1.5, UP, (Rr(.7), .75, .1), 4, 6),
    wv(1.85, UP, (Rr(-.3), .9, .1), 4, 6), wv(2.6, 'rest', 'rest')])
def la(t, y, sp=0): return {'t': t, 'rot': {'Head': (0, S(y), 0), 'Neck': (0, S(y*.4), 0), 'Spine2': (0, S(sp), 0), 'Spine1': (0, S(sp*.5), 0)}}
CLIPS['NX_Look_Around'] = (3.2, None, None, [la(0, 0), la(.7, 38, 6), la(1.4, 38, 6), la(2.0, -38, -6), la(2.6, -38, -6), la(3.2, 0)])
# ---------- build
frames = {}
for name, (dur, plant, sup, keys) in CLIPS.items():
    k2 = []
    for k in keys:
        k = dict(k); k['aim'] = {nm: (REST[nm] if isinstance(v, str) else np.array(v, float)) for nm, v in k.get('aim', {}).items()}; k2.append(k)
    # make every aimed bone present in every key (missing => rest dir)
    allb = {'LeftArm', 'RightArm', 'LeftForeArm', 'RightForeArm'}; [allb.update(k['aim']) for k in k2]
    for k in k2:
        for b in allb: k['aim'].setdefault(b, REST[b])
    frames[name] = pose_samples(k2, dur, plant)
# ---------- write glb (skeleton + stub mesh like strip_animation_library.py)
out = bytearray(); bvs = []; accs = []
def add(arr, typ, ct, mn=None, mx=None):
    while len(out) % 4: out.append(0)
    bvs.append({'buffer': 0, 'byteOffset': len(out), 'byteLength': arr.nbytes}); out.extend(arr.tobytes())
    comp = {'SCALAR': 1, 'VEC3': 3, 'VEC4': 4, 'MAT4': 16}[typ]
    a = {'bufferView': len(bvs)-1, 'componentType': ct, 'count': int(arr.size//comp), 'type': typ}
    if mn is not None: a['min'] = mn; a['max'] = mx
    accs.append(a); return len(accs)-1
sk = J['skins'][0]; ia = J['accessors'][sk['inverseBindMatrices']]; bv = J['bufferViews'][ia['bufferView']]; off = bv.get('byteOffset', 0)+ia.get('byteOffset', 0)
ibm = add(np.frombuffer(BIN, '<f4', ia['count']*16, off).copy(), 'MAT4', 5126)
anims = []
for name, fr in frames.items():
    ts = np.array([f[0] for f in fr], '<f4'); tin = add(ts, 'SCALAR', 5126, [float(ts[0])], [float(ts[-1])]); samplers = []; channels = []
    changed = {}
    for i in bones:
        q = np.array([f[1][i] for f in fr], '<f4')
        for r in range(1, len(q)):          # shortest-arc continuity
            if np.dot(q[r], q[r-1]) < 0: q[r] = -q[r]
        if np.max(np.abs(q-q[0])) < 1e-5 and np.max(np.abs(q[0]-norm(rest_r[i]))) < 1e-5: continue
        samplers.append({'input': tin, 'output': add(q.flatten(), 'VEC4', 5126), 'interpolation': 'LINEAR'}); channels.append({'sampler': len(samplers)-1, 'target': {'node': i, 'path': 'rotation'}})
    ht = np.array([f[2] for f in fr], '<f4'); samplers.append({'input': tin, 'output': add(ht.flatten(), 'VEC3', 5126), 'interpolation': 'LINEAR'}); channels.append({'sampler': len(samplers)-1, 'target': {'node': idx['Hips'], 'path': 'translation'}})
    anims.append({'name': name, 'samplers': samplers, 'channels': channels})
P = np.array([0, 0, 0, 1e-3, 0, 0, 0, 1e-3, 0], '<f4'); N = np.array([0, 0, 1]*3, '<f4'); Jn = np.zeros(12, '<u2'); Wt = np.array([1, 0, 0, 0]*3, '<f4'); I = np.array([0, 1, 2], '<u2')
pa = add(P, 'VEC3', 5126, [0, 0, 0], [1e-3, 1e-3, 0]); na = add(N, 'VEC3', 5126); ja = add(Jn, 'VEC4', 5123); wa = add(Wt, 'VEC4', 5126); iaa = add(I, 'SCALAR', 5123)
nn = [dict(x) for x in nodes]
for x in nn:
    if 'mesh' in x: x['mesh'] = 0
skin = dict(sk); skin['inverseBindMatrices'] = ibm
g = {'asset': {'version': '2.0', 'generator': 'NEXUS ENGINE procedural animation pack 1'}, 'scene': J.get('scene', 0), 'scenes': J['scenes'], 'nodes': nn,
     'meshes': [{'name': 'stub', 'primitives': [{'attributes': {'POSITION': pa, 'NORMAL': na, 'JOINTS_0': ja, 'WEIGHTS_0': wa}, 'indices': iaa}]}], 'skins': [skin], 'animations': anims, 'accessors': accs, 'bufferViews': bvs, 'buffers': [{'byteLength': len(out)}]}
js = json.dumps(g, separators=(',', ':')).encode(); js += b' '*((4-len(js) % 4) % 4); bn = bytes(out)+b'\0'*((4-len(out) % 4) % 4)
open(dst, 'wb').write(struct.pack('<4sII', b'glTF', 2, 12+8+len(js)+8+len(bn))+struct.pack('<I4s', len(js), b'JSON')+js+struct.pack('<I4s', len(bn), b'BIN\0')+bn)
print(dst, len(js)+len(bn), 'bytes;', ', '.join(f"{k} {v[0]}s" for k, v in CLIPS.items()))
# ---------- self check: key world positions
def chk(name, t, bs):
    fr = frames[name]; f = min(fr, key=lambda x: abs(x[0]-t)); loc = f[1]; W = {}; Pp = {}
    for i in order:
        p = parent.get(i); Pw = W[p] if p is not None else np.array([0, 0, 0, 1.]); pp = Pp[p] if p is not None else np.zeros(3)
        tr = f[2] if nodes[i]['name'] == 'mixamorig:Hips' else rest_t[i]; W[i] = norm(qm(Pw, loc[i] if i in loc else rest_r[i])); Pp[i] = pp+qv(Pw, tr)
    print(f"  {name}@{t}: "+'  '.join(f"{b}=({Pp[idx[b]][0]:+.2f},{Pp[idx[b]][1]:+.2f},{Pp[idx[b]][2]:+.2f})" for b in bs))
print('left is world', '+X' if SL > 0 else '-X', 'rest foot floor', round(FLOOR0, 3))
chk('NX_Punch', 0, ['RightHand', 'Head']); chk('NX_Punch', .18, ['RightHand', 'Head']); chk('NX_Punch', .38, ['RightHand', 'Head'])
chk('NX_Kick', 0, ['RightFoot', 'LeftFoot']); chk('NX_Kick', .45, ['RightFoot', 'LeftFoot', 'Head'])
chk('NX_Crouch', 1.2, ['Hips', 'LeftFoot', 'RightFoot', 'Head'])
chk('NX_Death_Back', 0, ['Hips', 'Head', 'LeftFoot']); chk('NX_Death_Back', 1.8, ['Hips', 'Head', 'LeftFoot', 'RightHand'])
chk('NX_Wave', 1.15, ['RightHand', 'Head'])
