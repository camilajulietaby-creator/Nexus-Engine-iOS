"""Sky-through-roof check: for each tile, find walkable interior cells (floor under them, solid walls within 12 m on all four sides) and cast a ray straight up against the triangles.
   A ray that leaves the model = a hole in the ceiling (the player sees sky).  usage: python3 roofgap.py [letters]"""
import numpy as np,sys
from scan import *
def rays_up(T,P):
    """T (n,3,3) triangles, P (m,3) origins; returns bool m: hit above"""
    hit=np.zeros(len(P),bool); A=T[:,0]; e1=T[:,1]-A; e2=T[:,2]-A
    # ray dir (0,1,0): Moller-Trumbore with d=(0,1,0)
    for s in range(0,len(P),256):
        p=P[s:s+256]; h=np.zeros(len(p),bool)
        for t0 in range(0,len(T),20000):
            a=A[t0:t0+20000]; b=e1[t0:t0+20000]; c=e2[t0:t0+20000]
            # pvec = d x e2 = (e2z, 0, -e2x)
            pv=np.stack([c[:,2],np.zeros(len(c)),-c[:,0]],1); det=(b*pv).sum(1); ok=np.abs(det)>1e-9; inv=np.where(ok,1/np.where(ok,det,1),0)
            tv=p[:,None,:]-a[None]; u=(tv*pv[None]).sum(2)*inv[None]
            qv=np.cross(tv,b[None]); v=qv[:,:,1]*inv[None]; t=(c[None]*qv).sum(2)*inv[None]
            h|=(ok[None]&(u>=0)&(v>=0)&(u+v<=1)&(t>0.05)).any(1)
        hit[s:s+256]=h
    return hit
def run(letter):
    tris=load(R+f'block_{letter}.glb') if letter not in 'XY' else load(R+('Landmark_Obra.glb' if letter=='X' else 'Landmark_Garaje.glb'))
    T=np.concatenate([t[0] for t in tris]); 
    if letter in 'XY': T=T+np.array([22.5,.12,22.5])
    # floor/walls via coarse height-map and wall voxels at 1.2 m
    G=.5; n=int(45/G); wall=np.zeros((n,n),bool); floor=np.zeros((n,n),bool)
    ymin=T[:,:,1].min(1); ymax=T[:,:,1].max(1); c=T.mean(1)
    # sample triangle centroids + vertices as occupancy (coarse)
    for q in (T[:,0],T[:,1],T[:,2],c,(T[:,0]+T[:,1])/2,(T[:,1]+T[:,2])/2,(T[:,0]+T[:,2])/2):
        xi=(q[:,0]/G).astype(int); zi=(q[:,2]/G).astype(int); ok=(xi>=0)&(xi<n)&(zi>=0)&(zi<n)
        w=ok&(q[:,1]>.9)&(q[:,1]<1.6); wall[zi[w],xi[w]]=True
        f=ok&(q[:,1]<.5); floor[zi[f],xi[f]]=True
    P=[]
    for z in range(n):
        for x in range(n):
            if wall[z,x] or not floor[z,x]: continue
            ok=True
            for dz,dx in ((1,0),(-1,0),(0,1),(0,-1)):
                zz,xx=z,x; found=False
                for k in range(24):
                    zz+=dz; xx+=dx
                    if not(0<=zz<n and 0<=xx<n): break
                    if wall[zz,xx]: found=True; break
                if not found: ok=False; break
            if ok: P.append((x*G+G/2,1.0,z*G+G/2))
    P=np.array(P); 
    if not len(P): return letter,0,0,None
    if len(P)>400: P=P[np.random.default_rng(0).choice(len(P),400,replace=False)]
    hit=rays_up(T,P); open_=~hit
    return letter,len(P),int(open_.sum()),(P[open_][:5].round(1) if open_.any() else None)
if __name__=='__main__':
    for L in (sys.argv[1] if len(sys.argv)>1 else 'abcdefghijklmnopqrstuvwxXY'):
        l=L if L in 'XY' else L
        try: print(*run(l),flush=True)
        except Exception as e: print(L,'ERR',e)
