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
int main(){
    if(int status=cacheTest())return status;
    if(int status=checkFocus())return status;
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
