// SPDX-License-Identifier: MIT
#include "kinetics.hpp"
#include "jobs.hpp"
#include "vr.hpp"
#include "irradiance.hpp"
#include "spatial.hpp"
#include <iostream>
#include "scenery.hpp"
#include "focus_test.hpp"
#include "weather.hpp"
#include "mesh.hpp"
#include "packet_gpu.hpp"
#include "timing.hpp"
#include "temporal.hpp"
#include "transport.hpp"
#include "coated.hpp"
// Simulate a driver update with a different identity while keeping the
// executable and shader constant. No GPU or installed driver is changed.
int cacheTest(){
    auto dir=fs::temp_directory_path()/(L"rift-check-"+std::to_wstring(GetCurrentProcessId()));
    if(!fs::create_directory(dir))return 80;
    auto src=dir/"tiny.hlsl",inc=dir/"shade.hlsli";
    std::ofstream(src)<<"#include \"shade.hlsli\"\nfloat4 SmallPS():SV_Target{return color+RIFT_PAIR;}\n";
    std::ofstream(inc)<<"static const float4 color=1;\n";
    auto run=[&](const char* driver,bool pair,bool expectHit){
        rift::ShaderCache cache;cache.configure(dir,driver,false);
        auto code=cache.compile(src,"SmallPS","ps_5_0",pair);
        return code&&cache.hits==UINT(expectHit)&&cache.saved==UINT(!expectHit);
    };
    if(!run("a",false,false)||!run("a",false,true)||!run("a",true,false))return 81;
    if(!run("b",false,false)||!run("b",false,true))return 82;
    std::ofstream(inc)<<"static const float4 color=0;\n";
    if(!run("b",false,false)||!run("b",false,true))return 83;
    auto binary=dir/"tiny.hlsl.SmallPS-ps_5_0-11-single.dxbc";
    std::ofstream(binary,std::ios::binary)<<"truncated";
    if(!run("b",false,false)||!run("b",false,true))return 84;
    fs::remove(binary);fs::remove(dir/"tiny.hlsl.SmallPS-ps_5_0-11-pair.dxbc");
    fs::remove(src);fs::remove(inc);fs::remove(dir);
    std::cout<<"PASS shader reuse, variant, driver, include change and invalid entry recovery\n";
    return 0;
}
static int checkTemporal(){
    using namespace DirectX;
    using namespace rift;
    TemporalFrame f;
    Camera stereo[2]={{{{-.032f,1.6f,0}},-1.2f,.83f,-.91f,1.06f},
                      {{{ .032f,1.6f,0}},-.83f,1.2f,-.91f,1.06f}};
    f.advance(stereo,2,5,800,880,false);
    if(!f.reset||fabsf(f.jy)>.5f)return 100;
    auto previous=f.eyes[0].worldToClip;
    stereo[0].pose.p.x+=.03f;stereo[1].pose.p.x+=.03f;
    f.advance(stereo,2,5,800,880,false);
    if(f.reset||f.jx==0)return 101;
    auto close=[](float a,float b){return fabsf(a-b)<.0002f;};
    XMVECTOR point=XMVectorSet(.3f,1.56f,-4,1);
    auto clip=XMVector4Transform(point,XMLoadFloat4x4(&f.eyes[0].worldToClip));
    auto last=XMVector4Transform(clip,XMLoadFloat4x4(&f.eyes[0].toPrevious));
    auto actual=XMVector4Transform(point,XMLoadFloat4x4(&previous));
    auto back=XMVector4Transform(last,XMLoadFloat4x4(&f.eyes[0].toCurrent));
    if(!XMVector4NearEqual(last,actual,XMVectorReplicate(.0004f))||
       !XMVector4NearEqual(back,clip,XMVectorReplicate(.0004f)))return 102;
    for(int i=0;i<2;i++){
        auto a=stereo[i];auto j=f.jitter(a);
        if(!close((a.l-j.l)*800/(a.r-a.l),f.jx)||!close((j.b-a.b)*880/(a.t-a.b),f.jy))return 103;
        auto proj=XMLoadFloat4x4(&f.eyes[i].projection);
        auto corner=XMVector3TransformCoord(XMVectorSet(a.l,a.t,-1,1),proj);
        if(!close(XMVectorGetX(corner),-1)||!close(XMVectorGetY(corner),1))return 104;
    }
    stereo[1].pose.p.z+=1.2f;f.advance(stereo,2,5,800,880,false);
    if(!f.reset||f.sequence!=1)return 105;
    f.advance(stereo,2,6,800,880,false);if(!f.reset)return 106;
    f.advance(stereo,2,6,640,704,false);if(!f.reset)return 107;
    std::cout<<"PASS asymmetric stereo jitter, camera reprojection and history cuts\n";
    return 0;
}
int main(){
    if(int status=checkTemporal())return status;
    if(int status=cacheTest())return status;
    if(int status=checkFocus())return status;
    {
        rift::LightGrid grid;
        vector<rift::LocalLight> pool(320,{{0,1,-37},2,{.1f,.1f,.1f},1});
        pool.push_back({{0,.7f,0},6,{15,2,1},2});
        grid.choose({},pool,[](V,V){return 1;});
        if(grid.lights.size()!=256||grid.lights.front().rgb.x<14)return 98;
        rift::Irradiance field;rift::Irradiance::Volume input;
        input.voxels.resize(field.N);
        for(int i=0;i<field.N;++i)if(i/field.W%field.H==1)input.voxels[i].density=1;
        field.place(input);field.relight(grid,{},3);
        float power=0;for(auto& s:field.accumulation)power+=length(s.rgb);
        if(!(power>.001f))return 99;
        grid.clear();for(int i=0;i<50;i++)field.relight(grid,{},3);
        float after=0;for(auto& s:field.accumulation)after+=length(s.rgb);
        if(after>power*.02f)return 100;
        std::cout<<"PASS priority overflow, one-bounce probe response and decay\\n";
    }
    rift::FrameBudget budget;budget.enabled=true;
    for(int i=0;i<400;i++)budget.sample(19);
    if(budget.scaled(1600)!=1000)return 91;
    for(int i=0;i<1200;i++)budget.sample(4);
    if(budget.scaled(1600)!=1600)return 92;
    if(rift::peripheralRate(0,0)!=0||rift::peripheralRate(.95f,.95f)!=5)return 93;
    rift::StaticShadow shadow;V centre{0,0,.1f};
    if(!shadow.update(1,Y,centre,5))return 94;
    centre.x=.1f;if(shadow.update(1,Y,centre,5)||centre.x!=0||!shadow.update(2,Y,centre,5))return 95;
    Mesh test;test.recordLod=true;test.box({},{1,1,1},M(0xffffff));test.tube(X,Y,.5f,M(0),12);
    auto count=test.v.size();rift::Packets packets;packets.build(test);
    if(packets.leaves.size()!=2||packets.leaves[1].farCount>=packets.leaves[1].count||
       packets.leaves[1].mid<count||packets.parents.size()!=1)return 96;
    rift::Jobs::Group group;int value=0;
    rift::jobs().fork(group,[&]{value=3;});group.join();if(value!=3)return 97;
    rift::jobs().fork(group,[]{throw std::runtime_error("job failed");});
    rift::jobs().fork(group,[&]{rift::jobs().run(8,[&](size_t){++value;});});
    try{group.join();return 98;}catch(const std::runtime_error&){}
    if(value!=11||!group.pending.empty())return 99;
    std::cout<<"PASS dynamic resolution, shading rates, static shadow cache, meshlet LOD and fork/join\n";
    using namespace rift::radiance;
    Lighting rig;rig.fit({},X,Y,2048,false);
    auto first=rig.cascades[0].xyz;
    rig.fit({.0001f,.0001f,0},X,Y,2048,false);
    if(rig.count!=3||length(rig.cascades[0].xyz-first)>.00001f)return 71;
    rig.fit({3,1,-12},X,Y,1024,true);
    if(rig.count!=2||rig.cascades[1].w<=rig.cascades[0].w)return 72;
    rig.secondEye({{{.032f,1.6f,0}},-.8f,1.12f,-1,1},true);
    if(rig.origin.xyz.y>=0||rig.frustum[1]<1)return 73;
    for(int i=-8;i<=8;i++){
        V c=skyRadiance(i*.125f,.3f,.46f);
        if(!std::isfinite(length(c))||min({c.x,c.y,c.z})<0)return 74;
    }
    Mesh fixture;fixture.box({0,2,0},{3,.09f,.22f},M(0xff2233,Lamp,4));
    auto panels=rift::panels(fixture,Lamp);
    if(panels.size()!=1||panels[0].rgb.x<3)return 75;
    std::cout<<"PASS snapped cascades, asymmetric stereo, atmosphere, rectangular emitters\n";
    namespace sc=rift::scenery;
    if(sc::level(1,1,-1,false)!=0||sc::level(6,1,0,false)!=1||sc::level(27,1,1,false)!=2)return 41;
    if(sc::level(5,1,0,false)!=0||sc::level(4.7f,1,1,false)!=1)return 42;
    if(sc::azimuth(0,1)!=0||sc::azimuth(-1,0)!=6||sc::azimuth(0,-1)!=4)return 43;
    if(!sc::silhouette(90,13,false,false)||sc::silhouette(20,10,true,true))return 44;
    auto cards=sc::cards(5,15,3);
    if(cards[0].p[0]!=-2.5f||cards[3].p[1]!=15||cards[31].uv[0]>1)return 45;
    vector<kinetics::Solid> level{{{0,-.1f,-4},{16,.2f,24},true},{{0,1,-4},{2,2,2},false}};
    auto nav=kinetics::buildRoutes(level,12);
    auto path=nav->path({0,0,1},{0,0,-9});
    if(path.size()<3)return 1;
    auto world=kinetics::makeWorld(level,false);
    world->burst({1,2,0},{},4,1);
    for(int i=0;i<60;i++)world->step(1.f/90);
    vector<kinetics::Debris> pieces;world->pieces(pieces);
    if(pieces.size()!=4)return 2;
    vector<Frame> keys{Frame{},Frame{Y}};
    auto anim=kinetics::compress(keys,2,1,false);
    Frame result[16];
    rift::jobs().run(16,[&](size_t i){kinetics::evaluate(*anim,.5f,nullptr,0,0,&result[i]);});
    for(auto &key:result)if(fabsf(key.p.y-.5f)>.01f)return 3;
    std::cout<<"PASS standalone engine with no game, assets, audio device, window or headset\n";
}
