// SPDX-License-Identifier: MIT
#include "kinetics.hpp"
#include "jobs.hpp"
#include "vr.hpp"
#include "irradiance.hpp"
#include "spatial.hpp"
#include <iostream>
int main(){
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
