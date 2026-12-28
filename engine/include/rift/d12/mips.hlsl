// SPDX-License-Identifier: MIT
Texture2DArray<float4> highMip:register(t0);
SamplerState linearClamp:register(s1);
struct Full {float4 pos:SV_POSITION;float2 uv:TEXCOORD;};
Full MipsVS(uint id:SV_VertexID){
    Full o;o.uv=float2((id<<1)&2,id&2);o.pos=float4(o.uv*float2(2,-2)+float2(-1,1),0,1);return o;
}
float4 MipsPS(Full i):SV_Target{return highMip.SampleLevel(linearClamp,float3(i.uv,0),0);}
