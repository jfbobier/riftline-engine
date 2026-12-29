// SPDX-License-Identifier: MIT
// Shared b3 layout in radiance.hpp
cbuffer RadianceSettings : register(b3){
    float4 otherEye,otherRight,otherUp,otherBack,otherFov;
    float4 cascadeData[3];
    uint splitID,splitCount,outputEye,highQuality;
    uint effects,weatherID,sparkCount,dropCount;
    float3 headCentre;float gravity;
    float3 airflow;float precipitation;
};
#if RIFT_PAIR
#define RIFT_LAYER nointerpolation uint lens:SV_RenderTargetArrayIndex
#else
#define RIFT_LAYER nointerpolation uint lens:TEXCOORD7
#endif
float4 riftProject(float3 p,uint lens){
    float3 v=p-(lens?otherEye.xyz:eye);
    float z=-dot(v,lens?otherBack.xyz:back);
    float4 f=lens?otherFov:frustum;
    float2 xy=float2(dot(v,lens?otherRight.xyz:right),dot(v,lens?otherUp.xyz:up));
    return float4((2*xy-(f.yw+f.xz)*z)/(f.yw-f.xz),(z-.045)*(210/(210-.045)),z);
}
float3 riftShadowCoord(float3 p,uint split){
    float4 c=cascadeData[split];
    return float3((float2(dot(p,lightX),dot(p,lightY))-c.xy)*(2*c.z),.5-dot(p,sun)/210);
}
float4 rainProject(float3 p){return float4(p.x/12,(p.z+33)/45,(20-p.y)/22,1);}
Texture2D<float4> riftSkyView:register(t22);
float3 skyScatter(float3 dir){
    float2 uv=sqrt(saturate(float2(.5-.5*dot(dir,sun),dir.y)));
    return riftSkyView.SampleLevel(edgeLinear,(uv*float2(127,47)+.5)/float2(128,48),0).rgb;
}
float3 aerial(float3 c,float3 dir,float metres,float density){
    float3 tau=metres*density*float3(.0022,.0034,.0051);
    return lerp(skyScatter(dir),c,exp(-tau));
}
Texture2D<float4> ltcShape:register(t20);
Texture2D<float4> ltcEnergy:register(t21);
// Heitz, Dupuy, Hill and Neubelt, 2016. Tables and citation in vendor/radiance.
float3 ltcArc(float3 a,float3 b){
    float3 axis=cross(a,b);
    float cosine=clamp(dot(a,b),-.99999,.99999);
    return axis*(acos(cosine)*.15915494*rsqrt(max(1.e-7,1-cosine*cosine)));
}
float ltcIntegral(float3 c,float3 x,float3 y){
    float3 a=normalize(c-x-y),b=normalize(c+x-y);
    float3 d=normalize(c-x+y),e=normalize(c+x+y);
    float3 s=ltcArc(a,b)+ltcArc(b,e)+ltcArc(e,d)+ltcArc(d,a);
    float len=length(s);
    float z=s.z*(dot(c,cross(x,y))<0?-1:1)/max(.00001,len);
    return len*ltcEnergy.SampleLevel(edgeLinear,(saturate(float2(.5+.5*z,len))*63+.5)/64,0).w;
}
float3 ltcRect(float3 delta,float3 u,float3 w,float3 n,float3 v,float rough,float3 f0,float3 diffuse){
    float nv=saturate(dot(v,n));
    float2 uv=(float2(max(.08,rough),sqrt(1-nv))*63+.5)/64;
    float4 t=ltcShape.SampleLevel(edgeLinear,uv,0);
    float2 amp=ltcEnergy.SampleLevel(edgeLinear,uv,0).xy;
    float3 tangent=v-n*dot(v,n);
    if(dot(tangent,tangent)<.000001)tangent=cross(n,abs(n.y)<.92?float3(0,1,0):float3(1,0,0));
    tangent=normalize(tangent);
    float3x3 basis=float3x3(tangent,cross(n,tangent),n);
    float3x3 shape=mul(float3x3(t.x,0,t.z,0,1,0,t.y,0,t.w),basis);
    float spec=ltcIntegral(mul(shape,delta),mul(shape,u),mul(shape,w));
    float soft=ltcIntegral(mul(basis,delta),mul(basis,u),mul(basis,w));
    return diffuse*soft+spec*(f0*amp.x+(1-f0)*amp.y);
}
