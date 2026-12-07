import numpy as np,sys,time
from scan import *
G=.25; VY=.1; NY=60   # 0..6 m
LAY=[[11,4,13,18,14,23,15,2],[4,11,2,18,10,5,1,3],[11,12,0,18,8,17,16,5],[4,22,21,18,20,1,3,0],[0,3,2,18,6,24,7,14]]
NAM='abcdefghijklmnopqrstuvwxy'
def voxelize(tris,occ,x0,z0,floor_only=None):
    # occ[z,x,y] bool, local origin (x0,z0 in metres)
    for T,_ in tris:
        ymin=T[:,:,1].min(1); keep=ymin<NY*VY; T=T[keep]
        if not len(T): continue
        e=np.maximum(np.linalg.norm(T[:,1]-T[:,0],axis=1),np.maximum(np.linalg.norm(T[:,2]-T[:,1],axis=1),np.linalg.norm(T[:,0]-T[:,2],axis=1)))
        ns=np.clip(np.ceil(e/.12).astype(int),1,400)
        for n in np.unique(ns):
            sel=T[ns==n]; u=np.arange(n+1)/n; U,V=np.meshgrid(u,u); m=(U+V)<=1.0001; U=U[m]; V=V[m]
            P=sel[:,0,None,:]*(1-U-V)[None,:,None]+sel[:,1,None,:]*U[None,:,None]+sel[:,2,None,:]*V[None,:,None]
            P=P.reshape(-1,3); P=P[(P[:,1]<NY*VY)&(P[:,1]>=0)]
            xi=((P[:,0]-x0)/G).astype(int); zi=((P[:,2]-z0)/G).astype(int); yi=(P[:,1]/VY).astype(int)
            ok=(xi>=0)&(xi<occ.shape[1])&(zi>=0)&(zi<occ.shape[0]); occ[zi[ok],xi[ok],yi[ok]]=True
if __name__=='__main__':
    H=int(5*45/G); W=int(8*45/G); occ=np.zeros((H,W,NY),bool); t0=time.time()
    for r in range(5):
        for c in range(8):
            v=LAY[r][c]; tris=load(R+f'block_{NAM[v]}.glb')
            if v>=23: lt=load(R+('Landmark_Obra.glb' if v==23 else 'Landmark_Garaje.glb')); tris=tris+[(T+np.array([22.5,.12,22.5]),n) for T,n in lt]
            sub=np.zeros((180,180,NY),bool); voxelize(tris,sub,0,0); z0=int(r*45/G); x0=int(c*45/G); occ[z0:z0+180,x0:x0+180]|=sub; print(r,c,NAM[v],round(time.time()-t0),flush=True)
    np.save('occ.npy',np.packbits(occ,axis=2)); print('saved')
