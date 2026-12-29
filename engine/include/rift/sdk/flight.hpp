// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <array>
#include <stdexcept>
namespace rift::sdk::flight {
// Positions in tracking space. No assumptions about tracking profiles or
// bindings. The caller supplies surface tests and resolves body motion.
struct HandInput {V local{},direction{};bool thrust=false,grip=false,tracked=false;};
struct Input {
    std::array<HandInput,2> hands{};
    V assist{},forward=-Z;
    bool boost=false,brake=false;
};
struct Limits {
    float acceleration=2.6f,topSpeed=3.8f,boostSpeed=6.5f;
    float boostImpulse=2.9f,boostCooldown=1.25f,pullSpeed=3.5f;
};
struct Body {
    struct Grip {V local{};bool locked=false;};
    std::array<Grip,2> grips{};
    V velocity{};
    float cooldown=0;
    bool previousBoost=false,boosted=false;
    bool held()const{return grips[0].locked||grips[1].locked;}
    void release(){grips={};}
    void stop(){velocity={};release();}
    // Return the actual displacement. Resolve one axis at a time so an
    // impact cancels only the velocity into a wall and keeps tangent motion.
    template<class Touch,class Move>
    V step(float dt,const Input& input,const Limits& limits,Touch&& contact,Move&& move){
        if(!std::isfinite(dt)||dt<0||dt>.101f)throw std::invalid_argument("Invalid flight interval");
        boosted=false;cooldown=std::max(0.f,cooldown-dt);
        bool fire=input.boost&&!previousBoost&&cooldown==0;
        previousBoost=input.boost;
        V drive=input.assist,pull{};int anchors=0;
        for(size_t i=0;i<2;++i){
            const auto& h=input.hands[i];auto& grip=grips[i];
            if(!h.tracked||!h.grip)grip.locked=false;
            else if(!grip.locked&&contact(i,h.local)){grip={h.local,true};}
            if(grip.locked){
                V delta=grip.local-h.local;
                // Never turn a tracking discontinuity into a launch.
                if(length(delta)<.32f)pull+=delta;
                else grip.local=h.local;
                ++anchors;
            }else if(h.tracked&&h.thrust)drive+=norm(h.direction);
        }
        V displacement{};
        if(anchors||input.brake){
            velocity={};
            if(anchors)displacement=pull/float(anchors);
            float l=length(displacement);
            if(l>limits.pullSpeed*dt)displacement=norm(displacement)*(limits.pullSpeed*dt);
        }else{
            float before=length(velocity);
            velocity+=drive*(limits.acceleration*dt);
            if(fire){
                V dir=length(drive)>.1f?drive:(before>.15f?velocity:input.forward);
                velocity+=norm(dir)*limits.boostImpulse;
                cooldown=limits.boostCooldown;boosted=true;
            }
            float cap=fire?limits.boostSpeed:std::max(limits.topSpeed,before);
            if(length(velocity)>cap)velocity=norm(velocity)*cap;
            displacement=velocity*dt;
        }
        V actual{};
        int slices=std::max(1,int(std::ceil(length(displacement)/.035f)));
        for(int n=0;n<slices;n++)for(auto axis:{X,Y,Z}){
            float part=dot(displacement,axis)/float(slices);
            if(part==0)continue;
            if(move(actual+axis*part))actual+=axis*part;
            else velocity-=axis*dot(velocity,axis);
        }
        for(auto& grip:grips)if(grip.locked)grip.local-=actual;
        return actual;
    }
};
}
