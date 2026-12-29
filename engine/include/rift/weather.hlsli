// SPDX-License-Identifier: MIT
// One analytic particle simulation in world coordinates, independent of frame rate.
// Rain blocker and splash approach inspired by Wicked Engine.
struct Particle {float3 p;float kind;float3 velocity;float life;};
StructuredBuffer<Particle> births:register(t23);
Texture2D<float> roofs:register(t24);
RWStructuredBuffer<Particle> simulation:register(u0);
StructuredBuffer<Particle> particles:register(t25);
float particleNoise(uint seed){
    seed^=seed>>16;seed*=0x7feb352du;seed^=seed>>15;seed*=0x846ca68bu;seed^=seed>>16;
    return (seed&0xffffff)/16777216.;
}
[numthreads(64,1,1)]
void WeatherCS(uint id:SV_DispatchThreadID){
    if(id>=dropCount+sparkCount)return;
    Particle p=(Particle)0;
    if(id<dropCount){
        // Drop columns are anchored to 6 m street sections, not the eyes.
        float3 base=float3(19*particleNoise(4*id)-9.5,0,
            30*particleNoise(4*id+1)-18+floor(headCentre.z/6)*6);
        float speed=7+4*particleNoise(4*id+2);
        float t=frac(particleNoise(4*id+3)+time*speed/14)*14/speed;
        // Advect the drop, then query its roof at the displaced position.
        // Splashes stay anchored after landing. The field is shared by both eyes.
        base.xz+=airflow.xz*t;
        float2 uv=rainProject(base).xy*float2(.5,-.5)+.5;
        float floorHeight=20-22*roofs.SampleLevel(nearestPoint,uv,0);
        float height=12-speed*t;
        float age=(floorHeight-height)/speed;
        if(age<0){
            p.p=base+float3(0,height,0);p.kind=0;p.life=1;
            p.velocity=float3(-airflow.x,speed,-airflow.z)*.013;
        }else if(age<.115&&floorHeight>=-.05&&floorHeight<11.9){
            p.p=base+float3(0,floorHeight+.012,0)-airflow*age;
            p.kind=1;p.life=1-age/.115;
        }
        if(any(uv<0)||any(uv>1)||floorHeight>11.95)p.life=0;
    }else{
        p=births[id-dropCount];
        // Burst position, time since birth, initial velocity, ground height.
        float age=p.kind,floorHeight=p.life;
        float hitTime=gravity>.0001?(p.velocity.y+sqrt(max(0,p.velocity.y*p.velocity.y+2*gravity*max(0,p.p.y-floorHeight))))/max(.0001,gravity):1e6;
        p.p+=p.velocity*age;
        p.p.y-=.5*gravity*age*age;
        if(age>=hitTime){
            float t=age-hitTime;
            p.velocity.y=(gravity*hitTime-p.velocity.y)*.45;
            p.p.y=floorHeight+t*(p.velocity.y-.5*gravity*t);
            p.velocity.y-=gravity*t;
        }else p.velocity.y-=gravity*age;
        p.velocity*=.024;p.kind=2;
        p.life=p.p.y<floorHeight-.001?0:saturate(1.15-age*1.5);
    }
    simulation[id]=p;
}
struct Streak {float4 clip:SV_Position;float2 uv:TEXCOORD0;float2 params:TEXCOORD1;RIFT_LAYER;};
Streak WeatherVS(uint id:SV_VertexID,uint inst:SV_InstanceID){
    uint k=inst%weatherID;
    Particle q=particles[inst/weatherID];
    Streak result;
    result.lens=k;
    float2 uv=float2(id==1||id==2||id==3,id==2||id==3||id==4)*2-1;
    float3 p=q.p;
    if(q.kind==1){
        float r=.018+.093*(1-q.life);
        p.xz+=uv*r;
    }else{
        float3 width=cross(q.velocity,p-headCentre);
        width*=rsqrt(max(1e-7,dot(width,width)));
        p+=width*uv.x*(q.kind==0?.0027:.008)+q.velocity*uv.y*.6;
    }
    result.uv=uv;result.params=float2(q.kind,q.life);
    result.clip=q.life>0?riftProject(p,k):float4(2,2,2,1);
    return result;
}
float4 WeatherPS(Streak p):SV_Target{
    float kind=p.params.x;
    float weight=saturate(1-abs(p.uv.x))*saturate(1-.6*abs(p.uv.y));
    if(kind==1)weight=1-smoothstep(.05,.23,abs(length(p.uv)-.73));
    float3 light=kind==2?float3(6.4,1.92,.29):lerp(float3(.19,.31,.55),float3(.55,.17,.4),act==1?.45:0);
    return float4(light*weight*p.params.y*(kind==2?1:precipitation),0);
}
