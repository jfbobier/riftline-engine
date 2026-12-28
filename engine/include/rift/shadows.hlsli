// SPDX-License-Identifier: MIT
// Nested orthographic maps centred on the shared head. The 10% overlap
// blends visibility, never depth values from different texel grids.
float cascadePCF(float3 q,uint index,float3 n){
    float2 uv=q.xy*float2(.5,-.5)+.5;
    float dep=q.z-.000095;
    float sum=0;
    [branch]if(detailed<.5||passID==1){
        [unroll]for(int i=0;i<4;i++)
            sum+=sunlight.SampleCmpLevelZero(shadowPCF,float3(uv+(float2(i%2,i/2)-.5)*texel,index),dep);
        sum*=.25;
    }else{
        const float2 disc[9]={float2(0,0),float2(-.331,.192),float2(.14,-.492),
            float2(.349,.458),float2(-.667,-.116),float2(.707,-.393),
            float2(-.31,.773),float2(-.396,-.832),float2(.92,.247)};
        float gap=0,count=0;
        [unroll]for(int k=0;k<5;k++){
            float z=sunlight.SampleLevel(nearestPoint,float3(uv+disc[k]*texel*5,index),0);
            float d=(dep-z)*210;gap+=max(0,d);count+=d>.012?1:0;
        }
        float footprint=2*cascadeData[index].w*texel;
        float radius=clamp(.82+gap/max(count,1)*.017/footprint,.91,5.75);
        float bias=(1-saturate(dot(n,sun)))*radius*footprint*.002;
        [unroll]for(int j=0;j<9;j++)
            sum+=sunlight.SampleCmpLevelZero(shadowPCF,float3(uv+disc[j]*radius*texel,index),dep-bias);
        sum/=9;
    }
    return sum;
}
float shadow(float3 p,float3 n){
    if(passID==3)return .78;
    float3 v=p+n*.014;
    uint k=0;
    float3 q=riftShadowCoord(v,0);
    if(max(abs(q.x),abs(q.y))>=.98&&splitCount>1){k=1;q=riftShadowCoord(v,1);}
    if(max(abs(q.x),abs(q.y))>=.98&&splitCount>2){k=2;q=riftShadowCoord(v,2);}
    float extent=max(abs(q.x),abs(q.y));
    if(extent>=.98)return 1;
    float vis=cascadePCF(q,k,n);
    [branch]if(extent>.88){
        float farVis=1;
        if(k+1<splitCount)farVis=cascadePCF(riftShadowCoord(v,k+1),k+1,n);
        vis=lerp(vis,farVis,smoothstep(.88,.98,extent));
    }
    return vis;
}
