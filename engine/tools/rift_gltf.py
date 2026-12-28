# SPDX-License-Identifier: MIT
"""Read embedded binary glTF geometry and construct its tangent frames."""
import io
import json
from pathlib import Path

import numpy as np
from PIL import Image

I=np.eye(4)
def unit(x):
    return x/np.maximum(np.linalg.norm(x,axis=-1,keepdims=True),1e-10)
def norm(x):
    return np.linalg.norm(x,axis=-1)
def rotation(q):
    x,y,z,w=unit(np.array(q))
    return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
def trs(t=(0,0,0),r=(0,0,0,1),s=(1,1,1)):
    m=I.copy()
    m[:3,:3]=rotation(r)*s
    m[:3,3]=t
    return m
def xf(m,p):return p@m[:3,:3].T+m[:3,3]
class Glb:
    def __init__(self,file):
        b=Path(file).read_bytes()
        n=int.from_bytes(b[12:16],'little')
        self.g=g=json.loads(b[20:20+n])
        self.data=b[28+n:]
        self.nodes=g['nodes']
        self.names=[x.get('name',str(i)) for i,x in enumerate(self.nodes)]
        self.parents={k:i for i,x in enumerate(self.nodes) for k in x.get('children',[])}
        self.local=np.array([np.array(x['matrix']).reshape(4,4).T if 'matrix' in x else trs(x.get('translation',[0]*3),x.get('rotation',[0,0,0,1]),x.get('scale',[1]*3)) for x in self.nodes])
        self.bind=self.world(self.local)
        self.joints=g.get('skins',[{'joints':[]}])[0]['joints']
        self.anims={a['name']:a for a in g.get('animations',[])}
    def world(self,local):
        done={}
        def get(i):
            if i not in done:done[i]=get(self.parents[i])@local[i] if i in self.parents else local[i]
            return done[i]
        return np.array([get(i) for i in range(len(self.nodes))])
    def buf(self,k):
        v=self.g['bufferViews'][k];i=v.get('byteOffset',0)
        return self.data[i:i+v['byteLength']]
    def acc(self,k):
        a=self.g['accessors'][k];v=self.g['bufferViews'][a['bufferView']]
        dt=np.dtype({5120:'i1',5121:'u1',5122:'i2',5123:'u2',5125:'u4',5126:'f4'}[a['componentType']])
        d={'VEC2':2,'VEC3':3,'VEC4':4,'MAT4':16,'SCALAR':1}[a['type']]
        arr=np.ndarray((a['count'],d),dtype=dt,buffer=self.data,offset=v.get('byteOffset',0)+a.get('byteOffset',0),strides=(v.get('byteStride',d*dt.itemsize),dt.itemsize))
        if a.get('normalized'):arr=arr/np.iinfo(dt).max
        return arr.copy()
    def image(self,id):
        t=self.g['textures'][id]
        k=t.get('source',t.get('extensions',{}).get('EXT_texture_webp',{}).get('source'))
        img=self.g['images'][k]
        return Image.open(io.BytesIO(self.buf(img['bufferView'])))
    def parts(self):
        def walk(i):
            n=self.nodes[i]
            if 'mesh' in n:
                for a in self.g['meshes'][n['mesh']]['primitives']:
                    yield i,{k:self.acc(v) for k,v in a['attributes'].items()},self.acc(a['indices']).reshape(-1,3),a.get('material',0)
            for k in n.get('children',[]):yield from walk(k)
        for i in self.g['scenes'][self.g.get('scene',0)]['nodes']:yield from walk(i)


def rot(i,t):
    q=np.zeros(4);q[i]=np.sin(t/2);q[3]=np.cos(t/2);return rotation(q)

def tangent(v,n,uv,idx):
    a,b,c=idx.T
    x=v[b]-v[a];y=v[c]-v[a];u=uv[b]-uv[a];w=uv[c]-uv[a]
    d=u[:,0]*w[:,1]-u[:,1]*w[:,0]
    sign=np.sign(d)[:,None]
    t=unit((x*w[:,1:]-y*u[:,1:])*sign);r=unit((y*u[:,:1]-x*w[:,:1])*sign)
    T=np.zeros_like(v);B=np.zeros_like(v)
    for z in [a,b,c]:
        np.add.at(T,z,t);np.add.at(B,z,r)
    T=unit(T-n*(T*n).sum(1)[:,None])
    bad=norm(T)<.5
    T[bad]=unit(np.cross(n[bad],np.where(np.abs(n[bad,1:2])<.8,[0,1,0],[1,0,0])))
    return np.c_[T,np.where((np.cross(n,T)*B).sum(1)<0,-1,1)]
