// SPDX-License-Identifier: MIT
// Importance-sample the GGX half-vector distribution with a Hammersley sequence.
// Only runs when a local cubemap is complete. Original face is preserved at mip 0.
TextureCube<float4> rawProbe : register(t0);
SamplerState linearClamp : register(s0);
RWTexture2DArray<float4> filtered : register(u0);
cbuffer ProbeFilter : register(b0){uint side,samples; float roughness,baseSize;};
[numthreads(8,8,1)]
void Prefilter(uint3 id:SV_DispatchThreadID){
    if(any(id.xy>=side))return;
    float2 q=(id.xy+.5)*2/side-1;
    float3 d=float3(1,-q.y,-q.x);
    if(id.z==1)d=float3(-1,-q.y,q.x);
    if(id.z==2)d=float3(q.x,1,q.y);
    if(id.z==3)d=float3(q.x,-1,-q.y);
    if(id.z==4)d=float3(q.x,-q.y,1);
    if(id.z==5)d=float3(-q.x,-q.y,-1);
    float3 n=normalize(d);
    float3 t=normalize(cross(abs(n.y)<.99?float3(0,1,0):float3(0,0,1),n));
    float3 b=cross(n,t);
    float a2=pow(roughness,4);
    float4 total=0;
    [loop]for(uint i=0;i<samples;i++){
        float x=reversebits(i)*2.32830643654e-10;
        float phi=6.28318531*i/samples;
        float cos2=(1-x)/(1+(a2-1)*x);
        float3 h=n*sqrt(cos2)+(t*cos(phi)+b*sin(phi))*sqrt(saturate(1-cos2));
        float3 l=reflect(-n,h);
        float weight=saturate(dot(n,l));
        float denom=1+cos2*(a2-1);
        float pdf=a2/(12.56637*denom*denom);
        float lod=max(0,.5*log2(6*baseSize*baseSize/(12.56637*samples*max(.00001,pdf))));
        total+=float4(rawProbe.SampleLevel(linearClamp,l,lod).rgb,1)*weight;
    }
    filtered[id]=float4(total.rgb/max(.001,total.a),1);
}
