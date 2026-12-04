import sys; sys.path.insert(0,'.'); sys.path.insert(0,'.')  # needs skin_an.py (CPU skinning helpers) in the working directory
import numpy as np, autorig as ar, skin_an as sa
ref_path,tgt_path,gt_path=sys.argv[1:4]; knn=int(sys.argv[4]) if len(sys.argv)>4 else 6; sm=int(sys.argv[5]) if len(sys.argv)>5 else 6
rj,rb=ar.read_glb(ref_path); tj,tb=ar.read_glb(tgt_path); gj,gb=ar.read_glb(gt_path)
ref=ar.load_mesh(rj,rb); tgt=ar.load_mesh(tj,tb); gt=ar.load_mesh(gj,gb)
rn=[rj['nodes'][x]['name'] for x in rj['skins'][0]['joints']]; gn=[gj['nodes'][x]['name'] for x in gj['skins'][0]['joints']]
print('GT-only bones:',[n for n in gn if n not in rn],'| ref-only:',[n for n in rn if n not in gn])
# vertex correspondence target<->GT: same order?
s=(gt['P'][:,1].max()-gt['P'][:,1].min())/(tgt['P'][:,1].max()-tgt['P'][:,1].min()); print('GT/target height ratio %.4f'%s, 'same vertex count',len(tgt['P'])==len(gt['P']))
tp=(tgt['P']-[ (tgt['P'][:,0].max()+tgt['P'][:,0].min())/2, tgt['P'][:,1].min(), (tgt['P'][:,2].max()+tgt['P'][:,2].min())/2 ])*s
gp=gt['P']-[(gt['P'][:,0].max()+gt['P'][:,0].min())/2, gt['P'][:,1].min(), (gt['P'][:,2].max()+gt['P'][:,2].min())/2]
print('vertex-order check, max |diff| after normalising: %.5f m'%np.abs(tp-gp).max())
f=ar.fit(ref_path,tgt_path,knn,sm,pose=(len(sys.argv)<=6)); D=f['D']; print('icp scale %.4f'%f['k'])
# map to GT joint order
M=np.zeros((len(gn),len(rn))); 
for i,n in enumerate(rn):
    if n in gn: M[gn.index(n),i]=1
Dg=D@M.T; J,W=ar.top4(Dg); Dp=ar.dense_weights(J.astype(int),W.astype(float),len(gn)); Dt=ar.dense_weights(gt['J'],gt['W'],len(gn))
print('mean L1 weight diff per vertex: %.3f (0 = identical, 2 = disjoint)'%np.abs(Dp-Dt).sum(1).mean())
print('dominant bone agrees: %.1f%%'%(100*np.mean(Dp.argmax(1)==Dt.argmax(1))))
# pose error with GT skeleton
Wn,par=ar.node_world(gj); joints=gj['skins'][0]['joints']; ibm=np.stack([m.T for m in ar.accessor(gj,gb,gj['skins'][0]['inverseBindMatrices']).reshape(-1,4,4)])
import numpy as np
def local_at(i,t,chan):
    n=gj['nodes'][i]; M=None; tr=np.array(n.get('translation',[0,0,0]),float); ro=np.array(n.get('rotation',[0,0,0,1]),float); sc=np.array(n.get('scale',[1,1,1]),float)
    for p in ('translation','rotation','scale'):
        if (i,p) in chan:
            ts,o=chan[(i,p)]; tt=min(max(t,ts[0]),ts[-1]); kk=min(np.searchsorted(ts,tt,side='right')-1,len(ts)-2); u=0 if ts[kk+1]==ts[kk] else (tt-ts[kk])/(ts[kk+1]-ts[kk])
            v=o[kk]*(1-u)+o[kk+1]*u if p!='rotation' else sa.slerp(o[kk],o[kk+1],u)
            if p=='translation': tr=v
            elif p=='rotation': ro=v/np.linalg.norm(v)
            else: sc=v
    return sa.trs(tr,ro,sc)
Pg=gt['P']; Ph=np.c_[Pg,np.ones(len(Pg))]
def skin(Dm,JM):
    out=np.zeros((len(Pg),3))
    Jt=np.argsort(-Dm,1)[:,:4]; Wt=np.take_along_axis(Dm,Jt,1); Wt/=Wt.sum(1,keepdims=True)
    for kx in range(4): out+=Wt[:,kx:kx+1]*np.einsum('vij,vj->vi',JM[Jt[:,kx]],Ph)[:,:3]
    return out
H=Pg[:,1].max()-Pg[:,1].min(); res={}
for an in gj['animations']:
    chan={}
    for c in an['channels']:
        sm_=an['samplers'][c['sampler']]; chan[(c['target']['node'],c['target']['path'])]=(sa.acc(gj,gb,sm_['input']).ravel(),sa.acc(gj,gb,sm_['output']))
    errs=[]
    for t in np.linspace(0,an['samplers'][0] and sa.acc(gj,gb,an['samplers'][0]['input']).max(),8,endpoint=False):
        G={}
        def g(i):
            if i not in G: G[i]=(g(par[i]) if i in par else np.eye(4))@local_at(i,t,chan)
            return G[i]
        for i in range(len(gj['nodes'])): g(i)
        JM=np.stack([G[joints[q]]@ibm[q] for q in range(len(joints))])
        a=skin(Dt,JM); b=skin(Dp,JM); e=np.linalg.norm(a-b,axis=1)/H; errs.append((e.mean(),np.percentile(e,99),e.max()))
    errs=np.array(errs); print("%-9s pose error vs Meshy rig (fraction of body height): mean %.4f  p99 %.4f  max %.4f"%(an['name'],errs[:,0].mean(),errs[:,1].max(),errs[:,2].max()))
# per-region diagnostics
dom=Dt.argmax(1); diff=np.abs(Dp-Dt).sum(1); agree=Dp.argmax(1)==dom
rows=[]
for b in range(len(gn)):
    m=dom==b
    if m.sum()>500: rows.append((gn[b].replace('mixamorig:',''),int(m.sum()),diff[m].mean(),agree[m].mean()))
for r in sorted(rows,key=lambda r:-r[1]*r[2])[:10]: print('  %-16s verts %6d  L1 %.2f  agree %.0f%%'%(r[0],r[1],r[2],100*r[3]))
# worst vertices (last frame evaluated): who is confused with whom
bad=e>0.1; print('vertices with error > 10%% of height: %d (%.2f%%)'%(bad.sum(),100*bad.mean()))
from collections import Counter
c=Counter(zip([gn[i].replace('mixamorig:','') for i in Dt.argmax(1)[bad]],[gn[i].replace('mixamorig:','') for i in Dp.argmax(1)[bad]]))
for (a_,b_),n in c.most_common(8): print('   GT %-14s predicted %-14s %d'%(a_,b_,n))
print('mean y of bad vertices %.2f, mean |x| %.2f'%(Pg[bad][:,1].mean(),np.abs(Pg[bad][:,0]).mean()))
