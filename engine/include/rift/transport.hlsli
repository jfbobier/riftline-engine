// SPDX-License-Identifier: MIT
// Inspired by Wicked Engine's layered BRDFs. Inputs and output are linear.
Texture3D<float4> dynamicField : register(t28);
Texture2DArray<float4> surfaceMaps : register(t30);
Texture2DArray<float4> pathLight : register(t29);
float3 movingDiffuse(float3 uv){
    float4 b=dynamicField.SampleLevel(edgeLinear,uv,0);
    return min(1.8,b.rgb/max(.6,b.a));
}
void mappedSurface(float2 uv,float slice,float3 tint,float3 t,float3 b,
                   inout float3 n,inout float3 c,inout float metal,inout float rough,inout float ao){
    float3 loc=float3(uv,slice*3);
    float3 base=surfaceMaps.SampleBias(repeatLinear,loc,mipBias).rgb;
    float2 xy=surfaceMaps.SampleBias(repeatLinear,loc+float3(0,0,1),mipBias).xy*2-1;
    float3 orm=surfaceMaps.SampleBias(repeatLinear,loc+float3(0,0,2),mipBias).rgb;
    float3 delta=xy.x*t-xy.y*b;
    n=normalize(n+delta-n*dot(n,delta));c=base*base*tint;
    ao*=lerp(.21,1,orm.x);rough=clamp(orm.y,.1,.97);metal=orm.z;
}
float3 layered(float3 n,float3 v,float3 l,float3 t,float3 base,float rough,float metal,
               float coatWeight,float textile,float skin,float brushed){
    float3 h=normalize(v+l);
    float nl=dot(n,l),nv=saturate(dot(n,v)),nh=saturate(dot(n,h));
    float3 bitangent=cross(n,t);
    float2 hv=float2(dot(t,h),dot(bitangent,h));
    float2 a=max(.075,rough*rough)*float2(2.12,.54);
    float2 q=hv/a;
    float d=dot(q,q)+nh*nh;
    float spec=.036/(a.x*a.y*d*d+.028);
    float rim=pow(1-nv,4);
    float3 fabric=sqrt(max(0,base))*(.10+.9*rim)*(.38+.62*max(0,nl));
    float3 wrap=base*float3(.85,.24,.13)*saturate(.45+nl)*saturate(.63-nl);
    float clear=coatWeight*(.025+.28*rim)*(.17+7.9*pow(nh,151));
    return (clear+brushed*metal*spec*(.27+base))*saturate(nl)+textile*fabric+skin*wrap;
}
