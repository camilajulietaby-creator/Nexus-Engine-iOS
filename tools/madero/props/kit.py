"""Tiny helpers on top of mlib so the prop scripts stay short."""
import math
import numpy as np
from mlib import *

def _x(pos, rot): 
    m = T(*pos)
    return m @ rot if rot is not None else m
def bx(m, cell, size, pos=(0, 0, 0), rot=None, **k): m.put(box(*size), cell, _x(pos, rot), **k)
def cy(m, cell, r0, r1, h, pos=(0, 0, 0), seg=12, rot=None, caps=True, **k): m.put(cyl(r0, r1, h, seg, caps), cell, _x(pos, rot), **k)
def lt(m, cell, profile, pos=(0, 0, 0), seg=12, rot=None, smooth=True, **k): m.put(lathe(profile, seg, smooth), cell, _x(pos, rot), **k)
def tb(m, cell, pts, r, seg=6, caps=True, xf=None, **k): m.put(tube(pts, r, seg, caps), cell, xf, **k)
def sp(m, cell, r, pos=(0, 0, 0), scale=(1, 1, 1), seg=10, rings=6, rot=None, **k): m.put(sphere(r, seg, rings), cell, _x(pos, rot) @ S(*scale), **k)
def tr(m, cell, R, r, pos=(0, 0, 0), seg=14, seg2=6, rot=None, **k): m.put(torus(R, r, seg, seg2), cell, _x(pos, rot), **k)
def qd(m, cell, p0, p1, p2, p3, uv=((0, 1), (1, 1), (1, 0), (0, 0)), n=None, **k): m.put(quad(p0, p1, p2, p3, uv, n), cell, None, **k)
def rot_xyz(rx=0, ry=0, rz=0): return RY(ry) @ RX(rx) @ RZ(rz)
