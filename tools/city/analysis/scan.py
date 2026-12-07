import json,struct,numpy as np,sys,os
from PIL import Image,ImageDraw
R=os.path.join(os.path.dirname(os.path.abspath(__file__)),'..','..','..','assets','models','city')+os.sep
CT={5121:np.uint8,5123:np.uint16,5125:np.uint32,5126:np.float32}; NC={'SCALAR':1,'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16}
def load(path):
    d=open(path,'rb').read(); L=struct.unpack('<I',d[12:16])[0]; j=json.loads(d[20:20+L]); b=d[20+L+8:]
    def acc(i):
        a=j['accessors'][i]; bv=j['bufferViews'][a['bufferView']]; nc=NC[a['type']]; return np.frombuffer(b,CT[a['componentType']],a['count']*nc,bv.get('byteOffset',0)+a.get('byteOffset',0)).reshape(a['count'],nc)
    # node world transforms (translation only + scale assumed identity) 
    tris=[]
    def walk(n,M):
        nd=j['nodes'][n]; T=np.eye(4)
        if 'matrix' in nd: T=np.array(nd['matrix']).reshape(4,4).T
        else:
            t=nd.get('translation',[0,0,0]); T[:3,3]=t
            if 'scale' in nd: T[:3,:3]=np.diag(nd['scale'])
            if 'rotation' in nd:
                x,y,z,w=nd['rotation']; Rm=np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]]); T[:3,:3]=Rm@T[:3,:3]
        M=M@T
        if 'mesh' in nd:
            for p in j['meshes'][nd['mesh']]['primitives']:
                pos=acc(p['attributes']['POSITION']).astype(float); idx=acc(p['indices'])[:,0].reshape(-1,3) if 'indices' in p else np.arange(len(pos)).reshape(-1,3)
                w=(M[:3,:3]@pos.T).T+M[:3,3]; tris.append((w[idx],j['materials'][p['material']].get('name','') if 'material' in p else ''))
        for c in nd.get('children',[]): walk(c,M)
    for n in j['scenes'][0]['nodes']: walk(n,np.eye(4))
    return tris
if __name__=='__main__':
    for v in 'abcdefghijklmnopqrstuvw':
        t=load(R+f'block_{v}.glb'); allp=np.concatenate([x[0].reshape(-1,3) for x in t]); ntri=sum(len(x[0]) for x in t)
        print(v,'tris',ntri,'bbox',allp.min(0).round(1),allp.max(0).round(1))
