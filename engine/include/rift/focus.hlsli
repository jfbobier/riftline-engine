// SPDX-License-Identifier: MIT
// Include after supplying ggx(), gridPosition(), field and edgeLinear.
// See GODOT.md for the source references behind the material and probe maths.
struct RiftCell { uint4 first,second,marks; };
struct RiftLight { float3 centre;float radius;float3 color;float priority;float3 halfU;float padU;float3 halfV;float padV; };
struct RiftMark { float3 centre;float radius;float3 normal;float age;float3 color;float seed; };
struct RiftBox { float3 centre;float ready;float3 extent;float pad; };
TextureCubeArray<float4> riftAtlas : register(t15);
StructuredBuffer<RiftCell> riftCells : register(t16);
StructuredBuffer<RiftLight> riftSources : register(t17);
StructuredBuffer<RiftMark> riftMarks : register(t18);
StructuredBuffer<RiftBox> riftBoxes : register(t19);

float riftRough(float rough,float3 n){
    float3 a=ddx(n),b=ddy(n);
    return min(.98,sqrt(rough*rough+min(.125,.32*(dot(a,a)+dot(b,b)))));
}
float4 HiddenVS(float2 tangent:POSITION):SV_Position{
    return float4((2*tangent-frustum.yw-frustum.xz)/(frustum.yw-frustum.xz),0,1);
}
int riftCell(float3 p){
    int3 q=(int3)floor((p-float3(-12,-3,-78))/3);
    return any(q<0)||any(q>=int3(8,5,30))?-1:q.x+8*(q.y+5*q.z);
}
float3 riftLighting(float3 p,float3 n,float3 v,float3 diffuse,float rough,float3 f0,bool quality){
    int cell=riftCell(p);
    if(cell<0)return 0;
    RiftCell group=riftCells[cell];
    float3 sum=0;
    [loop]for(int i=0;i<(quality?8:4);++i){
        uint k=(i<4?group.first:group.second)[i&3];
        if(!k)break;
        RiftLight light=riftSources[k-1];
        float3 d=light.centre-p;
        float sq=dot(d,d);
        float falloff=saturate(1-sq/(light.radius*light.radius));
        float3 l=d*rsqrt(max(.001,sq));
        float cosine=saturate(dot(n,l));
        [branch]if(cosine*falloff>0){
            float vis=1;
            [branch]if(quality&&sq>1){
                float3 a=p+n*.25;
                float occ=field.SampleLevel(edgeLinear,gridPosition(lerp(a,light.centre,.33)),0).a;
                occ+=field.SampleLevel(edgeLinear,gridPosition(lerp(a,light.centre,.67)),0).a;
                vis=1-.87*smoothstep(.15,.92,occ);
            }
            [branch]if(dot(light.halfU,light.halfU)>0){
                float3 area=ltcRect(d,light.halfU,light.halfV,n,v,rough,f0,diffuse);
                sum+=area*light.color*(vis*falloff*falloff);
                continue;
            }
            float3 spec=ggx(n,v,l,max(.26,rough),f0);
            sum+=(diffuse+.52*spec)*light.color*(vis*cosine*falloff*falloff/(.42+sq));
        }
    }
    return sum;
}
// The two nearest sections along the authored axis overlap. Projection places
// the reflected feature on its box wall, independently for each eye.
float3 riftProbe(uint index,float3 p,float3 r,float rough,float3 fallback){
    RiftBox b=riftBoxes[index];
    float3 offset=p-b.centre;
    float weight=b.ready*saturate((1-max(max(abs(offset.x)/b.extent.x,
        abs(offset.y)/b.extent.y),abs(offset.z)/b.extent.z))*5);
    float3 result=fallback;
    [branch]if(weight>0){
        float3 extent=b.extent-sign(r)*offset;
        float3 dist=extent/max(.00001,abs(r));
        float3 projected=offset+r*min(dist.x,min(dist.y,dist.z));
        float3 spec=riftAtlas.SampleLevel(edgeLinear,float4(projected,index),(effects&2)?rough*(highQuality?7:6):rough*(2-rough)*5.3).rgb;
        result=lerp(fallback,min(spec,8),weight*.88);
    }
    return result;
}
float3 riftEnvironment(float3 p,float3 r,float rough,float3 fallback,bool quality){
    float z0=riftBoxes[0].centre.z;
    float t=clamp((p.z-z0)/(riftBoxes[1].centre.z-z0),0,5);
    uint a=(uint)(quality?t:round(t));
    float3 result=riftProbe(a,p,r,rough,fallback);
    [branch]if(quality&&frac(t)>.001){
        float3 next=riftProbe(min(5u,a+1),p,r,rough,fallback);
        result=lerp(result,next,smoothstep(0,1,frac(t)));
    }
    return result;
}
// Project into the receiver's world-space shading. Thin slabs, a facing test
// and the surface depth reject back faces and stop marks floating over gaps.
float3 riftImpacts(float3 p,float3 n,float3 lit){
    int cell=riftCell(p);
    if(cell<0)return lit;
    uint4 marks=riftCells[cell].marks;
    [loop]for(int i=0;i<4;++i){
        if(marks[i]==0)break;
        RiftMark hitMark=riftMarks[marks[i]-1];
        float3 q=p-hitMark.centre;
        float plane=dot(hitMark.normal,q);
        if(abs(plane)>.069||dot(n,hitMark.normal)<.45)continue;
        float3 local=(q-hitMark.normal*plane)/hitMark.radius;
        float radial=length(local);
        if(radial>=1)continue;
        float chipped=radial*(1+.12*sin(dot(local,float3(31,25,17))+hitMark.seed)
            +.09*cos(dot(local,float3(-19,13,28))));
        float fade=1-smoothstep(15,18,hitMark.age);
        float rim=1-smoothstep(.025,.13,abs(chipped-.38));
        float scorch=(1-smoothstep(.16,.96,chipped))*fade;
        lit=lerp(lit,.013.xxx,.92*scorch);
        lit+=rim*fade*(.086.xxx+hitMark.color*exp2(-7*hitMark.age));
    }
    return lit;
}
