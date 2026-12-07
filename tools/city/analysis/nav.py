import numpy as np,time
from collections import deque
from scipy import ndimage as ndi
G=.25; VY=.1; NY=60
occ=np.unpackbits(np.load('occ.npy'),axis=2)[:,:,:NY].astype(bool); H,W,_=occ.shape; t0=time.time()
# band occupancy for body: voxels k+4 .. k+17 above floor voxel k
cs=np.cumsum(np.concatenate([np.zeros((H,W,1),np.int32),occ.astype(np.int32)],2),2)   # prefix counts
def rng(a,b): # count occ in [a,b) per k
    out=np.zeros((H,W,NY),np.int32)
    for k in range(NY):
        lo=min(NY,k+a); hi=min(NY,k+b); out[:,:,k]=cs[:,:,hi]-cs[:,:,lo]
    return out
band=rng(4,20)>0
bandd=ndi.binary_dilation(band,structure=np.ones((3,3,1),bool))     # capsule radius ~ .25-.3 m
floor=occ&~bandd
# a floor voxel must have solid support: it is a surface voxel itself (occ). drop floors with ceiling < 1.8 m handled by band.
print('floor voxels',floor.sum(),round(time.time()-t0)); 
fl=bytearray(floor.ravel().astype(np.uint8).tobytes()); vis=bytearray(len(fl)); S1=NY; Sx=NY; Sz=W*NY
def nid(z,x,k): return (z*W+x)*NY+k
def bfs(starts):
    q=deque(); 
    for s in starts:
        if not vis[s]: vis[s]=1; q.append(s)
    while q:
        n=q.popleft(); k=n%NY; c=n//NY; x=c%W; z=c//W
        for dz,dx in ((1,0),(-1,0),(0,1),(0,-1)):
            nz=z+dz; nx=x+dx
            if nz<0 or nz>=H or nx<0 or nx>=W: continue
            base=(nz*W+nx)*NY
            for dk in (0,1,-1,2,-2,3,-3):
                kk=k+dk
                if 0<=kk<NY and fl[base+kk] and not vis[base+kk]: vis[base+kk]=1; q.append(base+kk)
def cell_floor(xm,zm,kmax=6):
    x=int(xm/G); z=int(zm/G); 
    for k in range(kmax):
        if floor[z,x,k]: return nid(z,x,k)
    return None
sp=cell_floor(202.5,90.0); print('spawn node',sp); bfs([sp]); print('bfs',round(time.time()-t0))
visa=np.frombuffer(bytes(vis),np.uint8).reshape(H,W,NY).astype(bool)
np.save('vis.npy',np.packbits(visa,axis=2)); np.save('floor.npy',np.packbits(floor,axis=2))
reach_g=visa[:,:,:6].any(2); floor_g=floor[:,:,:6].any(2)
print('ground floor cells %d reached %d (%.1f%%)'%(floor_g.sum(),(reach_g&floor_g).sum(),100*(reach_g&floor_g).sum()/floor_g.sum()))
marks={'CCG HQ':(112.5,22.5),'Lab':(112.5,157.5),'Tienda Quinque':(67.5,157.5),'Quinx':(67.5,202.5),'Spawn CCG':(67.5,112.5),'Anteiku':(202.5,67.5),'Heart Ex':(202.5,112.5),'Mercado':(247.5,112.5),'Arena':(292.5,112.5),'Obra':(247.5,22.5),'Garaje':(247.5,202.5),'Gasolinera':(202.5,157.5),'Radio':(292.5,202.5),'Warehouse':(202.5,22.5),'Cirujano':(337.5,202.5),'Mask':(202.5,202.5),'Spawn Ghoul':(202.5,90),'Civiles':(247.5,90),'Tren':(157.5,112.5)}
for k,(x,z) in marks.items():
    cx,cz=int(x/G),int(z/G); r=(slice(max(0,cz-24),cz+25),slice(max(0,cx-24),cx+25)); print(f'{k:16s} floor cells within 6 m: {floor_g[r].sum():5d}  reached: {(reach_g&floor_g)[r].sum():5d}')
