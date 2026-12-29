// SPDX-License-Identifier: MIT
// Screen-space reflection scheduling inspired by The Forge SSSR. The existing
// prefiltered environment stays visible when the ray leaves the viewport.
struct Lens {float4 p,x,y,z,tanFov;};
struct Light {float4 p,flux;};
cbuffer Transport : register(b0){
    Lens now,prev;
    uint width,height,slice,mode;
    float4 sun;
    float4 medium;
    Light lamps[8];
};
Texture2DArray<float4> imageIn:register(t0);
Texture2DArray<float> depthIn:register(t1);
Texture3D<float4> fieldIn:register(t2);
Texture2DArray<float4> prior:register(t3);
RWTexture2DArray<float4> result:register(u0);
SamplerState linearEdge:register(s1);
float distanceAt(float2 uv){
    int2 p=clamp(int2(uv*float2(now.p.w,now.y.w)),0,int2(now.p.w,now.y.w)-1);
    float z=depthIn.Load(int4(p,slice,0));
    return .045/(1-z*(1-.045/210));
}
float3 ray(Lens a,float2 uv){
    float2 s=lerp(a.tanFov.xw,a.tanFov.yz,uv);
    return a.x.xyz*s.x+a.y.xyz*s.y-a.z.xyz;
}
float3 projectPoint(Lens a,float3 p){
    float3 v=p-a.p.xyz;float z=-dot(v,a.z.xyz);
    float2 d=float2(dot(v,a.x.xyz),dot(v,a.y.xyz))/max(.001,z);
    return float3((d-a.tanFov.xw)/(a.tanFov.yz-a.tanFov.xw),z);
}
float4 fieldAt(float3 p){
    float3 uv=(p-float3(-10.4,-.8,-78.4))/float3(20.8,12.8,89.6);
    return fieldIn.SampleLevel(linearEdge,uv,0);
}
float3 gradient(float2 uv,float2 stepUV,float3 p){
    float2 a=uv+stepUV,b=uv-stepUV;
    float3 x=now.p.xyz+ray(now,a)*distanceAt(a)-p;
    float3 y=p-now.p.xyz-ray(now,b)*distanceAt(b);
    return dot(x,x)<dot(y,y)?x:y;
}
#ifdef INLINE_DXR
RaytracingAccelerationStructure geometry : register(t4);
struct Corner {float3 p,n,c;float mat,power;float2 uv;uint tangent;};
StructuredBuffer<Corner> triangles : register(t5);
float traceStatic(float3 p,float3 dir,float reach,out float3 energy){
    RayDesc r;r.Origin=p;r.Direction=dir;r.TMin=.022;r.TMax=reach;
    RayQuery<RAY_FLAG_FORCE_OPAQUE> q;
    q.TraceRayInline(geometry,RAY_FLAG_NONE,255,r);
    while(q.Proceed()){}
    energy=0;
    if(q.CommittedStatus()!=COMMITTED_TRIANGLE_HIT)return 0;
    uint face=q.CommittedPrimitiveIndex()*3;
    Corner surf=triangles[face];
    float3 hit=p+dir*q.CommittedRayT();
    float3 color=surf.c*surf.c;
    energy=surf.mat==4?color*min(15,surf.power):color*(.13+.68*abs(dot(sun.xyz,surf.n))+fieldAt(hit+.26*surf.n).rgb);
    return q.CommittedRayT();
}
#endif
float4 screenHit(float3 p,float3 dir,float gloss){
    float t=.12;
    [loop]for(int i=0;i<19;i++){
        float3 v=projectPoint(now,p+dir*t);
        if(v.z<.08||any(v.xy<0)||any(v.xy>=1))break;
        float delta=v.z-distanceAt(v.xy);
        if(i>0&&delta>0&&delta<.072+.13*t){
            float2 a=min(v.xy,1-v.xy);
            float conf=saturate(min(a.x,a.y)*10)*saturate(1-t/13);
            float2 spread=(1-gloss)*float2(.003,.002);
            float3 c=imageIn.SampleLevel(linearEdge,float3(v.xy+spread,slice),0).rgb;
            c+=imageIn.SampleLevel(linearEdge,float3(v.xy-spread,slice),0).rgb;
            return float4(min(5,c*.5),conf);
        }
        t=t*1.169+.073;
    }
    return 0;
}
[numthreads(8,8,1)]
void TransportCS(uint3 id:SV_DispatchThreadID){
    if(id.x>=width||id.y>=height)return;
    float2 uv=(id.xy+.5)/float2(width,height);
    float3 view=ray(now,uv),dir=normalize(view);
    float z=distanceAt(uv),reach=min(20,z*length(view));
    float3 p=now.p.xyz+view*z,extra=0;
    float4 color=imageIn.SampleLevel(linearEdge,float3(uv,slice),0);
    float smoothness=saturate(1-color.a);
    if(z<38&&z>.16){
        float3 dx=gradient(uv,float2(1./now.p.w,0),p);
        float3 dy=gradient(uv,float2(0,1./now.y.w),p);
        float3 n=cross(dy,dx);
        n=dot(n,n)<1e-14?-dir:normalize(n);
        if(dot(n,dir)>0)n=-n;
        float3 o=p+n*.047,ignored=0;
        [branch]if((mode&1)!=0&&smoothness>.43){
            float3 refl=reflect(dir,n);
            float4 hit=screenHit(o,refl,smoothness);
            float3 reflected=hit.rgb*hit.w;
#ifdef INLINE_DXR
            if(hit.w<.75){
                float3 e;
                if(traceStatic(o,refl,16,e)>0)reflected+=min(e,5)*(1-hit.w);
            }
#endif
            float grazing=pow(saturate(1+dot(n,dir)),4);
            extra+=reflected*smoothstep(.43,.84,smoothness)*(.078+.24*grazing);
        }
#ifdef INLINE_DXR
        // Camera-relative surface, static scene. Preserve baked visibility
        // and add short-range occlusion for the strongest nearby source.
        float best=.02;float3 delta=0;
        [unroll]for(int j=0;j<8;j++){
            float3 v=lamps[j].p.xyz-o;
            float score=max(0,dot(n,normalize(v+1e-6)))*lamps[j].flux.w/(1+dot(v,v));
            if(score>best&&length(v)<lamps[j].p.w){delta=v;best=score;}
        }
        if(length(delta)>.29&&traceStatic(o,normalize(delta),max(.05,length(delta)-.19),ignored)>0)
            extra-=min(color.rgb,1.7)*(.31*saturate(best*2));
        if((mode&8)!=0){
            float3 indirect;
            float3 bounceDir=normalize(n+.63*float3(.47,.71,.51));
            if(traceStatic(o,bounceDir,4.6,indirect)>0)
                extra+=min(3,indirect)*min(1,color.rgb+.1)*.155;
        }
#endif
    }
    [branch]if((mode&2)!=0){
        float optical=0;float3 fog=0;
        int steps=(mode&16)?5:10;
        float span=reach/steps;
        [loop]for(int j=0;j<steps;++j){
            float3 x=now.p.xyz+dir*((j+.5)*span);
            float4 f=fieldAt(x);
            float gas=saturate(.57+.24*sin(dot(x,float3(.82,.74,.47))+medium.w*.72)+.19*cos(x.z*.88-medium.w));
            float density=medium.x*gas*(1-saturate(f.a))*span;
            float3 l=.08+min(2,f.rgb);
            [loop]for(int i=0;i<((mode&16)?3:8);++i){
                float3 d=lamps[i].p.xyz-x;
                float fall=saturate(1-length(d)/max(.01,lamps[i].p.w));
                if(fall>0){
                    float occ=1-saturate(fieldAt(x+.5*d).a);
                    float forward=.45+1.45*pow(saturate(dot(dir,normalize(d+1e-6))),6);
                    l+=lamps[i].flux.rgb*fall*fall*forward*occ*.34;
                }
            }
            fog+=density*l*exp(-optical);optical+=density;
        }
        extra+=fog-color.rgb*(1-exp(-optical))*.38;
    }
    if((mode&4)!=0&&z<60){
        float3 history=projectPoint(prev,p);
        if(history.z>.04&&all(history.xy>0)&&all(history.xy<1)){
            float4 old=prior.SampleLevel(linearEdge,float3(history.xy,0),0);
            if(abs(old.a-history.z)<max(.04,.016*z)){
                float3 limit=.035+abs(extra)*.45;
                extra=lerp(extra,clamp(old.rgb,extra-limit,extra+limit),.61);
            }
        }
    }
    result[id]=float4(clamp(extra,-2,4),z);
}
