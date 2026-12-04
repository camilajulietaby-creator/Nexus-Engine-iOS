import sys, json, struct, numpy as np
sys.path.insert(0,'.')  # needs glb_info.py (GLB loader) next to this script
import glb_info as g
src,dst=sys.argv[1:3]
j,b,*_=g.load(src)
def raw(ai):
    a=j['accessors'][ai]; bv=j['bufferViews'][a['bufferView']]; off=bv.get('byteOffset',0)+a.get('byteOffset',0)
    n={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}[a['type']]; dt={5126:'<f4',5123:'<u2',5125:'<u4',5121:'u1'}[a['componentType']]
    cnt=a['count']*n; arr=np.frombuffer(b,dtype=dt,count=cnt,offset=off) if not bv.get('byteStride') else None
    assert arr is not None; return a,arr
out=bytearray(); bvs=[]; accs=[]
def add(arr,typ,ct,mn=None,mx=None,target=None):
    while len(out)%4: out.append(0)
    bvs.append({'buffer':0,'byteOffset':len(out),'byteLength':arr.nbytes}); out.extend(arr.tobytes())
    a={'bufferView':len(bvs)-1,'componentType':ct,'count':int(arr.size//{'SCALAR':1,'VEC3':3,'VEC4':4,'MAT4':16,'VEC2':2}[typ]),'type':typ}
    if mn is not None: a['min']=mn; a['max']=mx
    accs.append(a); return len(accs)-1
amap={}
def mapacc(ai):
    if ai in amap: return amap[ai]
    a,arr=raw(ai); mn=a.get('min'); mx=a.get('max'); amap[ai]=add(arr.copy(),a['type'],a['componentType'],mn,mx); return amap[ai]
# new skin
skin=dict(j['skins'][0]); skin['inverseBindMatrices']=mapacc(skin['inverseBindMatrices'])
anims=[]
for an in j.get('animations',[]):
    s2=[{'input':mapacc(s['input']),'output':mapacc(s['output']),'interpolation':s.get('interpolation','LINEAR')} for s in an['samplers']]
    anims.append({'name':an['name'],'samplers':s2,'channels':an['channels']})
# dummy 1-triangle mesh bound to joint 0
P=np.array([0,0,0,1e-3,0,0,0,1e-3,0],'<f4'); N=np.array([0,0,1]*3,'<f4'); J=np.zeros(12,'<u2'); W=np.array([1,0,0,0]*3,'<f4'); I=np.array([0,1,2],'<u2')
pa=add(P,'VEC3',5126,[0,0,0],[1e-3,1e-3,0]); na=add(N,'VEC3',5126); ja=add(J,'VEC4',5123); wa=add(W,'VEC4',5126); ia=add(I,'SCALAR',5123)
nodes=[dict(n) for n in j['nodes']]
for n in nodes:
    if 'mesh' in n: n['mesh']=0
out2={'asset':{'version':'2.0','generator':'NEXUS ENGINE animation library (mesh stripped)'},'scene':j.get('scene',0),'scenes':j['scenes'],'nodes':nodes,
 'meshes':[{'name':'stub','primitives':[{'attributes':{'POSITION':pa,'NORMAL':na,'JOINTS_0':ja,'WEIGHTS_0':wa},'indices':ia}]}],'skins':[skin],'animations':anims,'accessors':accs,'bufferViews':bvs,'buffers':[{'byteLength':len(out)}]}
js=json.dumps(out2,separators=(',',':')).encode(); js+=b' '*((4-len(js)%4)%4)
bn=bytes(out)+b'\0'*((4-len(out)%4)%4)
open(dst,'wb').write(struct.pack('<4sII',b'glTF',2,12+8+len(js)+8+len(bn))+struct.pack('<I4s',len(js),b'JSON')+js+struct.pack('<I4s',len(bn),b'BIN\0')+bn)
print(dst,len(js)+len(bn),'bytes',len(anims),'clips')
