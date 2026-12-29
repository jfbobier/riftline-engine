// SPDX-License-Identifier: MIT
// Current-frame occlusion in the union of both eye frusta. A depth tile stores
// the farthest sample, so even one uncovered pixel can keep a packet alive.
struct Lens { float4 eye,right,up,back,fov; };
cbuffer Limits : register(b0){
    Lens lens[2];uint packets,eyes,width,height;
    uint useDepth,tileW,tileH,enableLod;
};
struct Bounds {float4 lo,hi;};
struct Packet {Bounds box;uint start,count,mid,midCount,farBase,farCount;float radius;uint pad;};
StructuredBuffer<Bounds> parents:register(t0);
StructuredBuffer<Packet> leaves:register(t1);
Texture2DArray<float> tiles:register(t2);
Texture2DArray<float> coarse:register(t5);
Texture2DArray<float> depthIn:register(t3);
RWTexture2DArray<float> farthest:register(u2);
RWByteAddressBuffer indices:register(u0);
RWByteAddressBuffer args:register(u1);
groupshared uint maximum;
[numthreads(8,8,1)]
void Reduce(uint3 g:SV_GroupID,uint3 at:SV_DispatchThreadID,uint lane:SV_GroupIndex){
    if(!lane)maximum=0;
    GroupMemoryBarrierWithGroupSync();
    float z=(at.x>=width||at.y>=height)?1:depthIn.Load(int4(at,0));
    InterlockedMax(maximum,asuint(z));
    GroupMemoryBarrierWithGroupSync();
    if(!lane)farthest[g]=asfloat(maximum);
}
// Build the next level without atomics. Padding is always visible.
[numthreads(8,8,1)]
void Reduce32(uint3 p:SV_DispatchThreadID){
    if(p.x*4>=tileW||p.y*4>=tileH)return;
    float z=0;
    [unroll]for(uint y=0;y<4;y++)[unroll]for(uint x=0;x<4;x++){
        uint2 q=p.xy*4+uint2(x,y);
        z=max(z,q.x>=tileW||q.y>=tileH?1:tiles.Load(int4(q,p.z,0)));
    }
    farthest[p]=z;
}
bool visible(Bounds b,uint view,bool test,inout float distanceZ){
    Lens cam=lens[view];
    float3 c=(b.lo.xyz+b.hi.xyz)*.5-cam.eye.xyz;
    float3 h=(b.hi.xyz-b.lo.xyz)*.5;
    float z=-dot(c,cam.back.xyz);
    float dz=dot(h,abs(cam.back.xyz));
    float nearZ=z-dz,farZ=z+dz;
    if(farZ<.044||nearZ>210.01)return false;
    float2 centre=float2(dot(c,cam.right.xyz),dot(c,cam.up.xyz));
    float2 extent=float2(dot(h,abs(cam.right.xyz)),dot(h,abs(cam.up.xyz)));
    float2 a=centre-extent,big=centre+extent;
    float2 lo=cam.fov.xz,hi=cam.fov.yw;
    if(any(big<min(nearZ*lo,farZ*lo)-.002)||any(a>max(nearZ*hi,farZ*hi)+.002))return false;
    distanceZ=min(distanceZ,nearZ);
    if(!test||nearZ<=.05)return true;
    float2 low=(min(a/nearZ,a/farZ)-lo)/(hi-lo);
    float2 high=(max(big/nearZ,big/farZ)-lo)/(hi-lo);
    int2 start=int2(max(0,floor((float2(low.x,1-high.y)*float2(width,height)-1)/8)));
    int2 last=min(int2(tileW,tileH)-1,int2(floor((float2(high.x,1-low.y)*float2(width,height)+1)/8)));
    if(any(last<start))return true;
    bool large=any(last-start>6);
    if(large){last>>=2;start>>=2;if(any(last-start>8))return true;}
    float limit=(nearZ-.045)*(210/(210-.045))/nearZ-.000015;
    [loop]for(int y=start.y;y<=last.y;y++)
    [loop]for(int x=start.x;x<=last.x;x++)if((large?coarse.Load(int4(x,y,view,0)):tiles.Load(int4(x,y,view,0)))>=limit)return true;
    return false;
}
groupshared uint parentVisible[2];
[numthreads(32,1,1)]
void Classify(uint id:SV_DispatchThreadID,uint lane:SV_GroupIndex){
    if((lane&15)==0){
        float d=1e9;bool keep=false;
        if(id<packets){
            Bounds box=parents[id/16];
            keep=visible(box,0,useDepth!=0,d);
            if(eyes==2)keep=visible(box,1,useDepth!=0,d)||keep;
        }
        parentVisible[lane/16]=keep?1:0;
    }
    GroupMemoryBarrierWithGroupSync();
    if(id>=packets)return;
    uint start=0,n=0;
    if(parentVisible[lane/16]){
        Packet p=leaves[id];
        float nearest=1e9;
        bool keep=visible(p.box,0,useDepth!=0,nearest);
        if(eyes==2)keep=visible(p.box,1,useDepth!=0,nearest)||keep;
        if(keep){
            start=p.start;n=p.count;
            if(enableLod&&p.radius>0){
                // Use both views for the LOD even when only one sees this packet.
                float3 c=(p.box.lo.xyz+p.box.hi.xyz)*.5;
                float extent=length(p.box.hi.xyz-p.box.lo.xyz)*.5;
                float z=length(c-lens[0].eye.xyz);
                if(eyes>1)z=min(z,length(c-lens[1].eye.xyz));
                float pixels=p.radius*height/(max(.001,z-extent)*(lens[0].fov.w-lens[0].fov.z));
                if(pixels<2.4){start=p.farBase;n=p.farCount;}
                else if(pixels<6){start=p.mid;n=p.midCount;}
            }
        }
    }
    indices.Store2(8*id,uint2(start,n));
}
// One deterministic prefix sum. Lanes cover consecutive spans of packets.
groupshared uint sums[256];
[numthreads(256,1,1)]
void Prefix(uint lane:SV_GroupIndex){
    uint span=(packets+255)/256,begin=span*lane,end=min(begin+span,packets);
    uint n=0;
    for(uint i=begin;i<end;i++)n+=indices.Load(i*8+4);
    sums[lane]=n;GroupMemoryBarrierWithGroupSync();
    [unroll]for(uint shift=1;shift<256;shift*=2){
        uint add=lane>=shift?sums[lane-shift]:0;
        GroupMemoryBarrierWithGroupSync();
        sums[lane]+=add;
        GroupMemoryBarrierWithGroupSync();
    }
    uint pos=sums[lane]-n;
    for(uint j=begin;j<end;j++){
        uint count=indices.Load(j*8+4);
        indices.Store(8*packets+4*j,pos);
        pos+=count;
    }
    if(!lane){args.Store4(0,uint4(sums[255],eyes,packets*3,0));args.Store(16,0);}
}
[numthreads(64,1,1)]
void Expand(uint group:SV_GroupID,uint lane:SV_GroupIndex){
    uint2 src=indices.Load2(group*8);
    uint offset=3*packets+indices.Load(8*packets+group*4);
    for(uint j=lane;j<src.y;j+=64)indices.Store(4*(offset+j),src.x+j);
}
// The geometry of a skinned draw is already indexed. Preserve its material
// span and set the instance count to zero when neither view needs it.
struct Span {Bounds box;uint first,count,pad0,pad1;};
StructuredBuffer<Span> actors:register(t4);
[numthreads(64,1,1)]
void ActorCull(uint id:SV_DispatchThreadID){
    if(id>=packets)return;
    Span s=actors[id];
    float z=1e9;bool keep=visible(s.box,0,true,z);
    if(eyes==2)keep=visible(s.box,1,true,z)||keep;
    args.Store4(id*20,uint4(s.count,keep?eyes:0,s.first,0));args.Store(id*20+16,0);
}
