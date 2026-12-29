# SPDX-License-Identifier: MIT
"""Bake a glTF manifest to Riftline materials and LOD meshes. Paths are relative to the source working directory."""
import sys, struct, hashlib, json
from pathlib import Path
import numpy as np
from PIL import Image
import meshoptimizer as mo
import trimesh

def simplify(mesh,target):
    idx=np.ascontiguousarray(mesh.faces.flatten(),dtype=np.uint32)
    pos=np.ascontiguousarray(mesh.vertices,dtype=np.float32)
    if target>=len(idx):return idx.reshape(-1,3)
    buf=np.empty_like(idx)
    n=mo.simplify(buf,idx,pos,target_index_count=target,target_error=.12,options=16)
    if n>target*2:
        sparse=mo.simplify_sloppy(buf,idx,pos,target_index_count=target,target_error=.17)
        if sparse:n=sparse
    return (buf[:n] if n else idx).reshape(-1,3)

def bake(manifest,out,res=512):
    if res not in (256,512,1024):raise ValueError("Invalid material resolution")
    out.mkdir(parents=True,exist_ok=True)
    maps={};catalog={};texels=[]
    for spec in manifest:
        name=spec['name'];model=Path(spec['source'])
        if not name.replace('_','').isalnum():raise ValueError(name)
        scene=trimesh.load_scene(model);parts=[]
        origin=scene.bounds.mean(axis=0)
        for node in sorted(scene.graph.nodes_geometry):
            if spec.get('include','') not in node or spec.get('exclude') and spec['exclude'] in node:continue
            matrix,key=scene.graph[node]
            mesh=scene.geometry[key].copy()
            mesh.apply_transform(matrix)
            mat=mesh.visual.material
            uv=mesh.visual.uv
            text=mat.baseColorTexture
            factor=mat.baseColorFactor
            rgb=(factor[:3].tolist() if factor is not None else [255]*3)
            glow='glow' in ((mat.name or '')+' '+node).lower()
            if glow:rgb=[255,82,36] if 'pink' in (node+(mat.name or '')).lower() else [95,210,255]
            layer=255
            if text is not None and uv is not None and not glow:
                arr=[]
                for channel,default in [(text,(255,255,255)),(mat.normalTexture,(128,128,255)),(mat.metallicRoughnessTexture,(255,180,0))]:
                    tex=channel.convert('RGB') if channel else Image.new('RGB',(1,1),default)
                    arr.append(np.array(tex.resize((res,res),Image.Resampling.LANCZOS)))
                if not getattr(mat,'occlusionTexture',None):arr[2][:,:,0]=255
                else:arr[2][:,:,0]=np.asarray(mat.occlusionTexture.convert('RGB').resize((res,res)))[:,:,0]
                pack=b''.join(Image.fromarray(a).convert('RGBA').tobytes('raw','BGRA') for a in arr)
                digest=hashlib.sha256(pack).hexdigest()
                if digest not in maps:
                    maps[digest]=len(maps);texels.append(pack)
                layer=maps[digest]
            if uv is None:uv=np.zeros((len(mesh.vertices),2))
            corners=np.column_stack([mesh.vertices-origin,mesh.vertex_normals,uv[:,0],1-uv[:,1]]).astype('<f4')
            parts.append((mesh,corners,[*rgb,254 if glow else layer]))
        if not parts:raise ValueError(name)
        count=sum(len(m.faces) for m,_,_ in parts)
        lod=[];blobs=[]
        for quality in [1,.48,.18]:
            batch=[]
            for m,vertices,attrib in parts:
                n=max(24,3*int(len(m.faces)*spec['budget']*quality/count))
                f=simplify(m,n)
                data=np.empty((len(f),100),dtype=np.uint8)
                data[:,:96]=vertices[f].reshape(-1,24).view(np.uint8)
                data[:,96:]=attrib
                batch.append(data)
            triangles=np.concatenate(batch);lod.append(len(triangles));blobs.append(triangles.tobytes())
        (out/(name+'.rmesh')).write_bytes(struct.pack('<4sIII',b'RLM2',*lod)+b''.join(blobs))
        catalog[name]=dict(source=model.name,sha256=hashlib.sha256(model.read_bytes()).hexdigest(),lod=lod)
        print(name,lod,flush=True)
    if len(texels)>84:raise ValueError('Material array too large')
    (out/'maps.rmat').write_bytes(struct.pack('<4sII',b'RMT2',res,len(texels))+b''.join(texels))
    (out/'surfaces.json').write_text(json.dumps(dict(size=res,textures=maps,models=catalog),indent=2)+'\n')
if __name__=='__main__':
    bake(json.loads(Path(sys.argv[1]).read_text()),Path(sys.argv[2]),int(sys.argv[3]) if len(sys.argv)>3 else 512)
