#!/usr/bin/env python3
"""Weapon effect meshes for Ghoul Ward (own design): glowing swoosh / slash / spike / shield shapes, forward = -Z, origin at the hero's chest, nominal length = the weapon's base reach.
   Output assets/models/fx/fx_*.glb (emissive, flat colour, no textures). The editor shows one for ~0.25 s per attack, scaled by reach."""
import os, sys, math
import numpy as np
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, '..', 'city'))
import gen_city_blocks as B
from gen_city_blocks import Glb, write_glb
OUT = os.path.join(HERE, '..', '..', 'assets', 'models', 'fx') + os.sep
RED, CYAN = [1.0, .08, .06], [.45, .9, 1.0]
def new(col, strength=6.0):
    g = Glb(); g.mat('fx', color=[0, 0, 0], emissive=col, estrength=strength, rough=.5); return g
def two_sided(g, pts, uv=((0, 0), (1, 0), (1, 1), (0, 1))):
    g.quad('fx', pts, list(uv)); g.quad('fx', pts[::-1], list(uv)[::-1])
def ribbon(g, path, wvec):
    """strip along `path` (list of 3D points), width vector wvec (half-width direction)"""
    w = np.array(wvec, float)
    for a, b, wa, wb in zip(path[:-1], path[1:], *([[w*(1-i/(len(path)-1)*.85) for i in range(len(path))]]*2)[:1], [w*(1-(i+1)/(len(path)-1)*.85) for i in range(len(path)-1)]):
        a = np.array(a, float); b = np.array(b, float); two_sided(g, [a-wa, b-wb, b+wb, a+wa])
def whip():
    g = new(RED); path = [(.35*math.sin(i*.9)*(i/12.0), 0.0+.15*math.sin(i*.5), -4.5*i/12.0) for i in range(13)]; ribbon(g, path, (0, .09, 0)); ribbon(g, path, (.09, 0, 0)); return g
def claws():
    g = new(RED)
    for k, dx in enumerate((-.55, 0.0, .55)):
        path = [(dx+.5*math.sin(t)*0+ (t-.5)*.5, .9*(.5-t)*(1 if True else 1), -2.2*math.sin(t*math.pi/2)) for t in np.linspace(0, 1, 7)]
        ribbon(g, path, (0, .07, 0))
    return g
def spikes():
    g = new(RED)
    for a in np.linspace(-.35, .35, 5):
        tip = np.array([math.sin(a)*6.0, 0.05*(abs(a)*0), -math.cos(a)*6.0]); base = np.array([math.sin(a)*.4, 0, -math.cos(a)*.4]); side = np.array([math.cos(a), 0, math.sin(a)])*.09; up = np.array([0, .09, 0])
        for s, u in ((side, up), (up, -side), (-side, -up), (-up, side)): g.tri('fx', [base+s, tip, base+u], [(0, 0), (.5, 1), (1, 0)]); g.tri('fx', [base+u, tip, base+s], [(0, 0), (.5, 1), (1, 0)])
    return g
def shield():
    g = new(RED, 4.0); R = 1.1
    for k in range(12):
        a0, a1 = 2*math.pi*k/12, 2*math.pi*(k+1)/12; p = lambda a, r: (r*math.cos(a), 0.2+r*math.sin(a), -1.0)
        two_sided(g, [p(a0, R), p(a1, R), p(a1, R-.12), p(a0, R-.12)])
    for k in range(6): two_sided(g, [(-.05, .2-R+.12, -1.0), (.05, .2-R+.12, -1.0), (.05, .2+R-.12, -1.0), (-.05, .2+R-.12, -1.0)])
    return g
def blade():
    g = new(CYAN); path = [(2.6*math.sin(a), 0.7*(0.5-a/2.2), -2.6*math.cos(a)) for a in np.linspace(-1.1, 1.1, 10)]; ribbon(g, path, (0, .05, 0)); ribbon(g, path, (.04, 0, 0)); return g
def lance():
    g = new(CYAN); tip = np.array([0, 0, -3.8]); base = np.array([0, 0, -.2]); s = np.array([.07, 0, 0]); u = np.array([0, .07, 0])
    for a, b in ((s, u), (u, -s), (-s, -u), (-u, s)): g.tri('fx', [base+a, tip, base+b], [(0, 0), (.5, 1), (1, 0)]); g.tri('fx', [base+b, tip, base+a], [(0, 0), (.5, 1), (1, 0)])
    return g
def tracer():
    g = new(CYAN, 8.0); path = [(0, 0, -.8-17.2*i/6) for i in range(7)]; ribbon(g, path, (0, .015, 0)); ribbon(g, path, (.015, 0, 0)); return g
def hammer():
    g = new(CYAN, 5.0); R = 2.4
    for k in range(20):
        a0, a1 = 2*math.pi*k/20, 2*math.pi*(k+1)/20; p = lambda a, r: (r*math.cos(a), -.9, r*math.sin(a))
        two_sided(g, [p(a0, R), p(a1, R), p(a1, R-.18), p(a0, R-.18)])
    return g

def kagune(n):
    """Persistent kagune (own design): n black tentacles with pointed tips and thin white crack bands, fanning out from the back (+Z). Origin = hero chest."""
    g = Glb(); g.mat('k', color=[.015, .015, .02], emissive=[.03, .03, .05], estrength=1.0, rough=.5); g.mat('c', color=[0, 0, 0], emissive=[1, 1, 1], estrength=2.0, rough=.5)
    S = 7
    for t in range(n):
        a = -1.25 + 2.5*t/max(1, n-1) if n > 1 else 0.0                  # fan angle around the back
        L = 3.4+.5*math.sin(t*1.7); path = []
        for i in range(13):
            u = i/12.0; r = .35+u*L; ang = a*(.55+u*.9)
            path.append(np.array([math.sin(ang)*r*1.2, .25+math.sin(u*math.pi*.9)*(.9+.4*math.cos(t)) + (u-.6)*.4*(1 if t % 2 else -1), .3+math.cos(ang)*r*.55]))
        rings = []
        for i, c in enumerate(path):
            u = i/12.0; rad = .13*(1-u)**.8+.01; d = (path[min(i+1, 12)]-path[max(i-1, 0)]); d = d/np.linalg.norm(d); ref = np.array([0, 1.0, 0]) if abs(d[1]) < .9 else np.array([1.0, 0, 0]); sx = np.cross(d, ref); sx /= np.linalg.norm(sx); sy = np.cross(d, sx)
            rings.append([c+(sx*math.cos(2*math.pi*k/S)+sy*math.sin(2*math.pi*k/S))*rad for k in range(S)])
        for i in range(12):
            for k in range(S):
                k2 = (k+1) % S; q = [rings[i][k], rings[i][k2], rings[i+1][k2], rings[i+1][k]]; g.quad('k', q, [(0, 0), (1, 0), (1, 1), (0, 1)])
            if i in (2, 5, 8):                                                       # white crack bands
                for k in range(S):
                    k2 = (k+1) % S; m = lambda p: p+(p-path[i])*.12
                    q = [m(rings[i][k]), m(rings[i][k2]), m(rings[i][k2])+(path[i+1]-path[i])*.18, m(rings[i][k])+(path[i+1]-path[i])*.18]; g.quad('c', q, [(0, 0), (1, 0), (1, 1), (0, 1)])
    return g
def aura():
    """grey wisps spiralling up (unit height ~1.1, radius ~.3), origin at its base; the editor scales / rotates it over ~0.9 s"""
    g = new([.62, .64, .72], 2.2)
    for k in range(5):
        a0 = 2*math.pi*k/5; path = [(math.cos(a0+t*3.2)*(.1+.28*math.sin(t*math.pi)), 1.1*t, math.sin(a0+t*3.2)*(.1+.28*math.sin(t*math.pi))) for t in np.linspace(0, 1, 14)]
        ribbon(g, path, (.05, 0, 0)); ribbon(g, path, (0, 0, .05))
    return g
if __name__ == '__main__':
    os.makedirs(OUT, exist_ok=True)
    for name, fn in (('whip', whip), ('claws', claws), ('spikes', spikes), ('shield', shield), ('blade', blade), ('lance', lance), ('tracer', tracer), ('hammer', hammer), ('ken1', lambda: kagune(3)), ('ken2', lambda: kagune(4)), ('aura', aura)):
        g = fn(); write_glb(g, OUT+f'fx_{name}.glb'); print(name, sum(len(P['i'])//3 for P in g.prims.values()), 'tris', os.path.getsize(OUT+f'fx_{name}.glb'), 'bytes')
