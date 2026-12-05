#!/usr/bin/env python3
"""Tune the shared Mixamo clips for the blocky characters: their torso/arms are thicker than a Mixamo body, so arms that hang straight clip into the torso.
   Adds a small outward (abduction) rotation to both upper arms in every locomotion/idle clip. Reads the pristine tools/anim/Mixamo_Library.orig.glb, writes assets/animations/Mixamo_Library.glb (idempotent).
   usage: tune_library.py [idle_deg walk_deg run_deg]"""
import json, struct, sys, os
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); SRC = os.path.join(HERE, 'Mixamo_Library.orig.glb'); DST = os.path.join(HERE, '..', '..', 'assets', 'animations', 'Mixamo_Library.glb')
DEG = {'Idle_12': 11.0, 'Walking': 7.0, 'Quick_Walk': 7.0, 'Thoughtful_Walk': 7.0, 'walking_2': 7.0, 'Walking_Woman': 7.0, 'Running': 5.0}
if len(sys.argv) >= 4: DEG = {'Idle_12': float(sys.argv[1]), 'Walking': float(sys.argv[2]), 'Quick_Walk': float(sys.argv[2]), 'Thoughtful_Walk': float(sys.argv[2]), 'walking_2': float(sys.argv[2]), 'Walking_Woman': float(sys.argv[2]), 'Running': float(sys.argv[3])}
def qmul(a, b):
    x1, y1, z1, w1 = a[..., 0], a[..., 1], a[..., 2], a[..., 3]; x2, y2, z2, w2 = b[..., 0], b[..., 1], b[..., 2], b[..., 3]
    return np.stack([w1*x2+x1*w2+y1*z2-z1*y2, w1*y2-x1*z2+y1*w2+z1*x2, w1*z2+x1*y2-y1*x2+z1*w2, w1*w2-x1*x2-y1*y2-z1*z2], -1)
def qconj(a): return a*np.array([-1, -1, -1, 1.0])
def qaxis(ax, deg): ax = ax/np.linalg.norm(ax); h = np.radians(deg)/2; return np.concatenate([ax*np.sin(h), [np.cos(h)]])
def qrot(q, v):
    qv = np.concatenate([v, [0.0]]); return qmul(qmul(q, qv), qconj(q))[..., :3]
d = open(SRC, 'rb').read(); l = struct.unpack('<I', d[12:16])[0]; j = json.loads(d[20:20+l]); binoff = 20+l+8; buf = bytearray(d[binoff:])
nodes = j['nodes']; byname = {n['name']: i for i, n in enumerate(nodes)}; parent = {c: i for i, n in enumerate(nodes) for c in n.get('children', [])}
def accessor(i):
    a = j['accessors'][i]; bv = j['bufferViews'][a['bufferView']]; n = {'VEC3': 3, 'VEC4': 4, 'SCALAR': 1}[a['type']]; off = bv.get('byteOffset', 0)+a.get('byteOffset', 0)
    return np.frombuffer(buf, np.float32, a['count']*n, off).reshape(a['count'], n)          # a view on buf: writes go straight into the binary
def chain(i): c = []; 
def chain(i):
    c = []
    while i is not None: c.append(i); i = parent.get(i)
    return c[::-1]
changed = []
for anim in j['animations']:
    deg = DEG.get(anim['name'])
    if not deg: continue
    rot = {}
    for ch in anim['channels']:
        if ch['target']['path'] == 'rotation': rot[ch['target']['node']] = accessor(anim['samplers'][ch['sampler']]['output'])
    nfr = len(next(iter(rot.values())))
    def local(node): return rot[node] if node in rot else np.tile(np.array(nodes[node].get('rotation', [0, 0, 0, 1]), np.float32), (nfr, 1))
    def world(node):
        q = np.tile(np.array([0, 0, 0, 1.0], np.float32), (nfr, 1))
        for k in chain(node): q = qmul(q, local(k))
        return q
    hips = world(byname['mixamorig:Hips'])
    for side, sgn in (('Left', 1.0), ('Right', -1.0)):
        arm = byname['mixamorig:'+side+'Arm']; sh = byname['mixamorig:'+side+'Shoulder']
        if arm not in rot: continue
        Rp = world(sh)                                                                        # parent (shoulder) world rotation per frame
        # character space: +Z forward, hanging arm along -Y; abduct about forward Z, left arm outwards (+x), right arm outwards (-x). Axis taken in the hips' frame so the whole body's yaw does not matter
        best = None
        for s in (1.0, -1.0):
            out = rot[arm].copy(); new = np.empty_like(out)
            for f in range(nfr):
                axis_w = qrot(hips[f], np.array([0, 0, s*sgn]))                              # forward axis of the character in world space
                axis_p = qrot(qconj(Rp[f]), axis_w); new[f] = qmul(qaxis(axis_p, deg), out[f])
            # check: the arm's bone direction (local +Y) should move away from the hips' centre line (hips-local x)
            def bone_x(arm_q):
                v = qrot(qmul(Rp[0], arm_q), np.array([0, 1.0, 0])); v = qrot(qconj(hips[0]), v); return v[0]*sgn
            gain = bone_x(new[0])-bone_x(out[0])
            if best is None or gain > best[0]: best = (gain, new.copy())
        rot[arm][:] = best[1]; changed.append((anim['name'], side, round(float(best[0]), 3)))
print('tuned', changed[:4], '...', len(changed), 'arm tracks')
d2 = d[:binoff]+bytes(buf); open(DST, 'wb').write(d2); print(DST, len(d2)//1024, 'KB')
