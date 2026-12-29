// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <stdexcept>
#include <array>
#include <vector>
#include <cmath>
#include <algorithm>

namespace rift::sdk {
// Three independent damped rotational modes in actor space. Feed offsets
// relative to the sternum and a signed change in velocity, both in metres.
struct RecoilPose {
    V angle{},speed{};
    float leg=0,knee=0;
    void hit(V arm,V impulse){
        speed+=cross(arm,impulse)*1.7f+V{impulse.z*.32f,0,-impulse.x*.36f};
        if(arm.y<-.32f)knee=std::min(4.f,knee+length(impulse)*.8f);
    }
    void advance(float seconds){
        for(float left=std::min(.1f,seconds);left>0;){
            float h=std::min(left,.008f);left-=h;
            speed-= (angle*147.f+speed*16.f)*h;
            angle+=speed*h;
            if(length(angle)>.49f)angle=norm(angle)*.49f;
            knee-=h*(leg*85.f+knee*13.f);leg=std::clamp(leg+h*knee,0.f,.29f);
        }
    }
};
// A pinned Verlet sheet. Stretch, shear and bend links share a fixed step.
// Accelerations are in m/s^2. No dependencies on render thread or scene types.
struct Fabric {
    struct Node {V p,last;bool fixed;};
    struct Edge {unsigned a,b;float length,weight;};
    std::vector<Node> nodes;
    std::vector<Edge> edges;
    unsigned width=0,height=0;
    float clock=0;
    void reset(V origin,V across,V down,unsigned w,unsigned h){
        if(w<2||h<2||w>64||h>64)throw std::invalid_argument("Fabric resolution");
        width=w;height=h;clock=0;nodes.clear();edges.clear();
        for(unsigned y=0;y<h;++y)for(unsigned x=0;x<w;++x){
            const V p=origin+across*(float(x)/(w-1))+down*(float(y)/(h-1));
            unsigned i=y*w+x;nodes.push_back({p,p,y==0});
            auto link=[&](unsigned j,float k){edges.push_back({i,j,length(p-nodes[j].p),k});};
            if(x)link(i-1,1);
            if(y)link(i-w,1);
            if(x&&y)link(i-w-1,.58f);
            if(x+1<w&&y)link(i-w+1,.58f);
            if(x>1)link(i-2,.15f);
            if(y>1)link(i-2*w,.15f);
        }
    }
    void impulse(V at,V dv,float radius){
        if(radius<=0)return;
        for(auto& v:nodes)if(!v.fixed)
            v.last-=dv*(std::max(0.f,1-length(v.p-at)/radius)/90.f);
    }
    template<class Project>
    void advance(float dt,V gravity,V wind,int iterations,Project&& collide){
        constexpr float h=1.f/90;
        clock+=std::clamp(dt,0.f,.08f);
        while(clock>=h){
            clock-=h;
            for(unsigned i=width;i<nodes.size();i++){
                Node& v=nodes[i];
                V tangent=nodes[i%width==width-1?i-1:i+1].p-v.p;
                V n=norm(cross(tangent,nodes[i-width].p-v.p));
                V acc=gravity+n*dot(n,wind)+wind*.14f;
                V p=v.p+(v.p-v.last)*.986f+acc*(h*h);
                v.last=v.p;v.p=p;
            }
            for(int it=0;it<std::clamp(iterations,1,8);++it){
                for(auto& e:edges){
                    auto &a=nodes[e.a],&b=nodes[e.b];
                    V d=b.p-a.p;
                    d=d*((1-e.length/std::max(.00001f,length(d)))*e.weight*(a.fixed||b.fixed?1.f:.5f));
                    if(!a.fixed)a.p+=d;
                    if(!b.fixed)b.p-=d;
                }
                for(auto& v:nodes)if(!v.fixed)v.p=collide(v.p);
            }
        }
    }
};
}
