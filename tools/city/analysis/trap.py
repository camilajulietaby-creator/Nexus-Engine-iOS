"""Directed navigation analysis: which floor regions can be ENTERED from the ghoul spawn (walk up <= .3 m, drop <= 3 m) but not LEFT again (not strongly connected with the spawn)?
   needs vox.py's output (occ.npy in the cwd). usage: python3 trap.py"""
import numpy as np, time
from scipy import ndimage as ndi
from scipy.sparse import coo_matrix
from scipy.sparse.csgraph import connected_components
G=.25; NY=60; t0=time.time()
occ=np.unpackbits(np.load('occ.npy'),axis=2)[:,:,:NY].astype(bool); H,W,_=occ.shape
cs=np.cumsum(np.concatenate([np.zeros((H,W,1),np.int32),occ.astype(np.int32)],2),2)
band=np.zeros((H,W,NY),bool)
for k in range(NY): band[:,:,k]=(cs[:,:,min(NY,k+20)]-cs[:,:,min(NY,k+4)])>0
floor=occ&~ndi.binary_dilation(band,structure=np.ones((3,3,1),bool)); del cs,band
ks=np.arange(NY,dtype=np.int8)[None,None,:]; last=np.maximum.accumulate(np.where(floor,ks,np.int8(-1)),axis=2)       # highest floor level <= k per cell
zz,xx,kk=np.nonzero(floor); N=len(zz); print('floor nodes',N,round(time.time()-t0))
flat=(zz.astype(np.int64)*W+xx)*NY+kk; order=np.argsort(flat); flat_s=flat[order]
def node(z,x,k):
    f=(z.astype(np.int64)*W+x)*NY+k; i=np.searchsorted(flat_s,f); i=np.minimum(i,N-1); ok=flat_s[i]==f; return np.where(ok,order[i],-1)
src=[];dst=[]
for dz,dx in ((1,0),(-1,0),(0,1),(0,-1)):
    nz=zz+dz; nx=xx+dx; inb=(nz>=0)&(nz<H)&(nx>=0)&(nx<W); a=np.where(inb)[0]
    tk=last[nz[a],nx[a],np.minimum(kk[a]+3,NY-1)].astype(int); ok=(tk>=0)&(tk>=kk[a]-30); a=a[ok]; tk=tk[ok]
    j=node(nz[a],nx[a],tk); m=j>=0; src.append(a[m]); dst.append(j[m])
src=np.concatenate(src); dst=np.concatenate(dst); print('edges',len(src),round(time.time()-t0))
# restrict to what the spawn can reach (forward), then find strongly connected components
sp=node(np.array([int(90/G)]),np.array([int(202.5/G)]),np.array([0]))[0]
if sp<0: sp=node(np.array([int(90/G)]),np.array([int(202.5/G)]),np.array([1]))[0]
A=coo_matrix((np.ones(len(src),bool),(src,dst)),shape=(N,N)).tocsr()
from scipy.sparse.csgraph import breadth_first_order
fw=breadth_first_order(A,sp,directed=True,return_predecessors=False); inF=np.zeros(N,bool); inF[fw]=True
ncomp,lab=connected_components(A,directed=True,connection='strong'); main=lab[sp]
trap=inF&(lab!=main); print('forward-reachable',inF.sum(),'strong comp of spawn',(lab==main).sum(),'TRAPPED nodes (enter but cannot leave)',trap.sum(),round(time.time()-t0))
tg=np.zeros((H,W),bool); tg[zz[trap],xx[trap]]=True; l2,n2=ndi.label(tg)
sz=ndi.sum(np.ones_like(l2),l2,range(1,n2+1))*G*G; cm=ndi.center_of_mass(tg,l2,range(1,n2+1))
for i in np.argsort(-sz)[:25]:
    kmin=kk[trap][(l2[zz[trap],xx[trap]]==i+1)]; print('  trap %.0f m2 at x=%.1f z=%.1f  floor y %.1f..%.1f  block(r%d,c%d)'%(sz[i],cm[i][1]*G,cm[i][0]*G,kmin.min()*.1,kmin.max()*.1,int(cm[i][0]*G//45),int(cm[i][1]*G//45)))
np.save('trap.npy',tg)
