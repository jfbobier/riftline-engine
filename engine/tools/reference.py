# SPDX-License-Identifier: MIT
"""Render matched static references. Explicit Falcor requests must never fall back."""
import os,sys,json,math,argparse,subprocess,hashlib
from pathlib import Path
import numpy as np
from PIL import Image

def geometry(meta):
    raw=np.fromfile('scene.rtri',dtype='<f4').reshape(-1,15)
    if len(raw)!=meta['triangles'] or not np.isfinite(raw).all():raise ValueError("Bad triangle stream")
    # A small diffuse palette keeps the same batches on the two backends.
    e=raw[:,12:]; c=raw[:,9:12]
    emit=e.max(axis=1)>.005
    color=np.where(emit[:,None],e,c)
    scaled=color/np.where(emit[:,None],8,1)
    quant=np.minimum(4,np.rint(np.sqrt(scaled)*4)).astype(np.uint16)
    keys=quant@np.array([25,5,1])+125*emit
    groups=[]
    for k in np.unique(keys):
        mask=keys==k
        pts=raw[mask,:9].reshape(-1,3)
        groups.append((pts,c[mask].mean(0).clip(.015,.95),e[mask].mean(0)))
    return groups

def nums(v):return ' '.join(format(float(x),'.7g') for x in v)
def pbrt(meta,groups,w,h,samples):
    with open('reference.pbrt','w') as f:
        def line(t):print(t,file=f)
        line('Film "rgb" "integer xresolution" [%d] "integer yresolution" [%d]'%(w,h))
        line('Sampler "independent" "integer pixelsamples" [%d]'%samples)
        line('Integrator "path" "integer maxdepth" [4]')
        # PBRT looks down +Z. A camera-space X reflection aligns +X with
        # the engine's right vector for a camera facing world -Z.
        line('Scale -1 1 1')
        line('LookAt '+nums(meta['origin']+meta['target']+meta['up']))
        line('Camera "perspective" "float fov" [%.6g]'%math.degrees(2*math.atan(meta['tanHalfY'])))
        line('WorldBegin')
        line('LightSource "infinite" "rgb L" ['+nums(meta['sky'])+']')
        line('LightSource "distant" "point3 from" ['+nums(meta['sun'])+'] "point3 to" [0 0 0] "rgb L" ['+nums(meta['power'])+']')
        for pts,base,emit in groups:
            line('AttributeBegin')
            line('Material "diffuse" "rgb reflectance" ['+nums(base)+']')
            if emit.max()>.005:line('AreaLightSource "diffuse" "rgb L" ['+nums(emit)+'] "bool twosided" [true]')
            line('Shape "trianglemesh" "point3 P" [')
            np.savetxt(f,pts,fmt='%.6g')
            line('] "integer indices" [')
            np.savetxt(f,np.arange(len(pts)).reshape(-1,3),fmt='%d')
            line(']\nAttributeEnd')
    return hashlib.sha256(Path('reference.pbrt').read_bytes()).hexdigest()

def falcor_render(w,h,spp):
    try:import falcor
    except ModuleNotFoundError:import falcorcomp as falcor
    test= falcor.Testbed(create_window=False)
    test.load_scene(str(Path('reference.pbrt').resolve()))
    test.resize_frame_buffer(w,h)
    test.scene.camera.aspectRatio=w/h
    g=test.create_render_graph('RiftlineReference')
    g.create_pass('Visibility','VBufferRT',{'samplePattern':'Stratified','sampleCount':16})
    g.create_pass('Tracer','PathTracer',{'samplesPerPixel':1,'maxSurfaceBounces':4})
    g.add_edge('Visibility.vbuffer','Tracer.vbuffer')
    g.add_edge('Visibility.viewW','Tracer.viewW')
    g.add_edge('Visibility.mvec','Tracer.mvec')
    g.mark_output('Tracer.color')
    test.render_graph=g
    acc=np.zeros((h,w,3),np.float64)
    for _ in range(spp):
        test.frame()
        texture=g.get_output('Tracer.color')
        if hasattr(texture,'to_numpy'):pixels=texture.to_numpy()
        elif hasattr(test,'texture_to_numpy'):pixels=test.texture_to_numpy(texture)
        else:pixels=falcor.texture_to_numpy(texture)
        acc+=np.asarray(pixels).reshape(h,w,-1)[...,:3]
    if not np.isfinite(acc).all() or acc.max()<=0:raise RuntimeError("Falcor returned an empty or invalid frame")
    np.save('falcor-linear.npy',acc/spp)

def cpu(meta,groups,w,h,samples):
    import mitsuba as mi
    mi.set_variant('scalar_rgb')
    def rgb(v):return {'type':'rgb','value':list(map(float,v))}
    pose=mi.ScalarTransform4f.look_at(origin=meta['origin'],target=meta['target'],up=meta['up'])
    scene={'type':'scene','path':{'type':'path','max_depth':5},
           'sky':{'type':'constant','radiance':rgb(meta['sky'])},
           'sun':{'type':'directional','direction':[-v for v in meta['sun']],'irradiance':rgb(meta['power'])},
           'eye':{'type':'perspective','fov_axis':'y','fov':math.degrees(2*math.atan(meta['tanHalfY'])),'to_world':pose,
                  'film':{'type':'hdrfilm','width':w,'height':h,'rfilter':{'type':'box'}}}}
    for k,(pts,base,energy) in enumerate(groups):
        path=Path("group-%03d.ply"%k).resolve()
        with path.open('wb') as f:
            head='ply\nformat binary_little_endian 1.0\nelement vertex %d\nproperty float x\nproperty float y\nproperty float z\nelement face %d\nproperty list uchar int vertex_indices\nend_header\n'%(len(pts),len(pts)//3)
            f.write(head.encode())
            pts.astype('<f4').tofile(f)
            indices=np.empty(len(pts)//3,dtype=[('size','u1'),('indices','<i4',3)])
            indices['size']=3;indices['indices']=np.arange(len(pts)).reshape(-1,3);indices.tofile(f)
        model={'type':'ply','filename':str(path),'face_normals':True,
               'bsdf':{'type':'twosided','material':{'type':'diffuse','reflectance':rgb(base)}}}
        if energy.max()>.005:model['emitter']={'type':'area','radiance':rgb(energy)}
        scene['mesh'+str(k)]=model
    scene=mi.load_dict(scene)
    return np.array(mi.render(scene,spp=samples,seed=7))[:,:,:3]

def run(opt):
    os.chdir(opt.folder)
    meta=json.loads(Path('scene.json').read_text())
    groups=geometry(meta)
    raster=Image.open('raster.bmp').convert('RGB')
    w=opt.width;h=round(w*raster.height/raster.width)
    if opt.worker:
        falcor_render(w,h,opt.samples)
        return
    digest=pbrt(meta,groups,w,h,opt.samples)
    info=dict(schema=1,section=meta['section'],samples=opt.samples,width=w,height=h,triangles=meta['triangles'],
              pbrtSha256=digest,backend=opt.backend,matched=False)
    def record():
        Path('comparison.json').write_text(json.dumps(info,indent=2)+'\n')
        if not Path('Riftline.log').exists():print(json.dumps(info))
    if opt.backend=='export':
        record();return
    if opt.backend in ('auto','falcor'):
        # Isolate driver exceptions and crashes. Never consume stale captures.
        job=subprocess.run([sys.executable,str(Path(__file__).resolve()),'.','--worker','--width',str(w),'--samples',str(opt.samples)],capture_output=True,text=True)
        Path('falcor.log').write_text(job.stdout+job.stderr)
        if job.returncode:
            info['falcorError']=(job.stderr.strip().splitlines() or ['Falcor process exited '+str(job.returncode)])[-1][:300]
            if opt.backend=='falcor':record();return 2
        else:
            ref=np.load('falcor-linear.npy',allow_pickle=False)
            info['backend']='falcor'
    if info['backend']!='falcor':
        info['backend']='mitsuba-cpu'
        ref=cpu(meta,groups,w,h,opt.samples)
    if ref.shape!=(h,w,3) or not np.isfinite(ref).all() or ref.max()<=0:raise ValueError('Invalid reference image')
    np.save('reference-linear.npy',ref)
    a=np.array(raster.resize((w,h),Image.Resampling.LANCZOS),float)/255
    # Exposure-normalized diagnostic for low frequency bounce, never a
    # photometric ground truth. Both renders have different material models.
    weights=np.array([.2126,.7152,.0722])
    # Leave reference-linear.npy untouched. Compare diffuse contributions
    # after a small spatial filter on both images to reduce Monte Carlo noise.
    def lowpass(x):
        for k in range(2):
            for axis in [0,1]:
                padding=[(0,0)]*3
                padding[axis]=(2,2)
                t=np.pad(x,padding,mode='edge')
                x=sum(v*np.take(t,np.arange(x.shape[axis])+i,axis=axis)
                      for i,v in enumerate([1,4,6,4,1]))/16
        return x
    ref=lowpass(np.clip(ref,0,max(1,float(np.percentile(ref,99.65)))))
    target=float(np.clip(np.percentile(a@weights,60),.1,.85))**2.2
    exposure=target/(1-target)/max(.0001,float(np.percentile(ref@weights,60)))
    b=np.maximum(0,ref*exposure)
    b=(b/(1+b))**(1/2.2)
    def image(x):return Image.fromarray((255*x.clip(0,1)+.5).astype(np.uint8))
    image(b).save('reference.png')
    err=np.abs(lowpass(a)-b)
    image(err*1.7).save('difference.png')
    image(np.hstack([a,b,err*1.7])).save('comparison.png')
    delta=(lowpass(a)-b)@weights
    zones=[]
    for j,yy in enumerate(np.array_split(delta,4)):
        for i,tile in enumerate(np.array_split(yy,6,axis=1)):
            zones.append(dict(row=j,col=i,bias=float(tile.mean()),mae=float(abs(tile).mean())))
    info.update(matched=True,metric='exposure-normalized diffuse, filtered 2 x binomial5',
                sceneSha256=hashlib.sha256(Path('scene.rtri').read_bytes()).hexdigest(),
                displayExposure=exposure,rgbMAE=float(err.mean()),luminanceBias=float(delta.mean()),
                reviewTiles=sorted(zones,key=lambda z:-z['mae'])[:5])
    record()
if __name__=='__main__':
    p=argparse.ArgumentParser()
    p.add_argument('folder')
    p.add_argument('--backend',choices=['auto','export','cpu','falcor'],default='auto')
    p.add_argument('--width',type=int,default=384)
    p.add_argument('--samples',type=int,default=8)
    p.add_argument('--worker',action='store_true',help=argparse.SUPPRESS)
    args=p.parse_args()
    if not 64<=args.width<=8192 or not 1<=args.samples<=4096:p.error('Invalid size or samples')
    sys.exit(run(args))
