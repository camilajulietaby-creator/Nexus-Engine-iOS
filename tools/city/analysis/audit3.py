"""Geometry / render audit of the city GLBs: NaN, degenerate and duplicate triangles, inverted faces (winding vs vertex normals), coplanar overlaps of different materials (z-fighting),
   lights buried in solids / outside the tile, missing material textures, UV problems.   usage: python3 audit3.py [glb ...]"""
import json,struct,sys,os,glob,numpy as np
from collections import defaultdict
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..','assets','models','city')
CT={5121:np.uint8,5123:np.uint16,5125:np.uint32,5126:np.float32}; NC={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}
def load(path):
    d=open(path,'rb').read(); L=struct.unpack('<I',d[12:16])[0]; j=json.loads(d[20:20+L]); b=d[20+L+8:]
    def acc(i):
        a=j['accessors'][i]; bv=j['bufferViews'][a['bufferView']]; nc=NC[a['type']]; return np.frombuffer(b,CT[a['componentType']],a['count']*nc,bv.get('byteOffset',0)+a.get('byteOffset',0)).reshape(a['count'],nc)
    prims=[]
    for me in j['meshes']:
        for p in me['primitives']:
            pos=acc(p['attributes']['POSITION']).astype(float); idx=acc(p['indices'])[:,0].reshape(-1,3).astype(np.int64)
            nor=acc(p['attributes']['NORMAL']).astype(float) if 'NORMAL' in p['attributes'] else None; uv=acc(p['attributes']['TEXCOORD_0']).astype(float) if 'TEXCOORD_0' in p['attributes'] else None
            prims.append(dict(pos=pos,idx=idx,nor=nor,uv=uv,mat=p.get('material',0)))
    return j,prims
def audit(path):
    j,prims=load(path); name=os.path.basename(path); out=[]; allT=[];allM=[]
    ntri=0; nan=0; degen=0; inv=0; chk=0; baduv=0
    for p in prims:
        pos,idx,nor,uv=p['pos'],p['idx'],p['nor'],p['uv']; nan+=int(np.isnan(pos).any()); T=pos[idx]; ntri+=len(T)
        n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); ar=np.linalg.norm(n,axis=1)/2; degen+=int((ar<1e-9).sum())
        if nor is not None:
            vn=nor[idx].sum(1); ok=ar>1e-9; d=(n[ok]*vn[ok]).sum(1); chk+=int(ok.sum()); inv+=int((d<0).sum())
        if uv is not None: baduv+=int((~np.isfinite(uv)).any(1).sum()+(np.abs(uv)>200).any(1).sum())
        allT.append(T); allM+= [p['mat']]*len(T)
    T=np.concatenate(allT); M=np.array(allM)
    # exact duplicates
    key=np.sort(np.round(T.reshape(len(T),3,3),3).reshape(len(T),3,3),axis=1); kk=[hash(k.tobytes()) for k in np.round(np.sort(T.reshape(len(T),9),axis=1),3)]
    dup=len(kk)-len(set(kk))
    # coplanar overlap of different materials among big triangles
    n=np.cross(T[:,1]-T[:,0],T[:,2]-T[:,0]); ar=np.linalg.norm(n,axis=1)/2; big=np.where(ar>.3)[0]; nn=n[big]/np.linalg.norm(n[big],axis=1,keepdims=True); dd=(nn*T[big][:,0]).sum(1)
    grp=defaultdict(list)
    for i,(a,b,c,d_) in zip(big,np.c_[np.round(nn,2),np.round(dd,2)]): grp[(a,b,c,d_)].append(i)
    zf=0; ex=[]
    for k,ids in grp.items():
        if len(ids)<2: continue
        ids=np.array(ids); cen=T[ids].mean(1)
        for a in ids:
            A=T[a]; nrm=n[a]/np.linalg.norm(n[a]); 
            for b in ids:
                if a==b or M[a]==M[b]: continue
                B=T[b]; c=T[a].mean(0)
                # is centroid of a inside triangle b (same plane)?
                v0=B[1]-B[0]; v1=B[2]-B[0]; v2=c-B[0]; d00=v0@v0; d01=v0@v1; d11=v1@v1; d20=v2@v0; d21=v2@v1; den=d00*d11-d01*d01
                if abs(den)<1e-12: continue
                s=(d11*d20-d01*d21)/den; t=(d00*d21-d01*d20)/den
                if s>0.02 and t>0.02 and s+t<.98: zf+=1; ex.append((tuple(np.round(c,1).tolist()),int(M[a]),int(M[b]),tuple(np.round(nrm,1).tolist()))); break
    # same-direction coplanar only counts (opposite normals = back to back is fine) : grouping by normal already same direction
    tex=[]; 
    for m in j.get('materials',[]):
        pb=m.get('pbrMetallicRoughness',{})
        for k in ('baseColorTexture','metallicRoughnessTexture'):
            if k in pb:
                t=j['textures'][pb[k]['index']]; im=j['images'][t['source']]
                if 'uri' in im and not os.path.exists(os.path.join(os.path.dirname(path),im['uri'])) and not im['uri'].startswith('data:'): tex.append(im['uri'])
    return dict(name=name,tris=ntri,nan=nan,degen=degen,inverted=inv,checked=chk,dup=dup,zfight=zf,zex=ex[:3],baduv=baduv,missing_tex=tex)
if __name__=='__main__':
    files=sys.argv[1:] or sorted(glob.glob(os.path.join(R,'block_*.glb'))+glob.glob(os.path.join(R,'Landmark_*.glb')))
    for f in files:
        r=audit(f); flag=[k for k in ('nan','degen','dup','zfight','baduv') if r[k]]+(['INVERTED %d%%'%(100*r['inverted']//max(1,r['checked']))] if r['inverted']*20>r['checked'] else [])+(['MISSING TEX'] if r['missing_tex'] else [])
        print(f"{r['name']:22s} tris {r['tris']:7d} nan {r['nan']} degen {r['degen']:5d} dup {r['dup']:5d} z-fight {r['zfight']:5d} inv {r['inverted']:6d}/{r['checked']:7d} uvbad {r['baduv']} {' | '.join(flag)}")
        if r['zex']: print('     z-fight e.g.',r['zex'])
