// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <vector>
#include <memory>
namespace kinetics {
using rift::sdk::V;
using rift::sdk::Frame;
using std::vector;
struct Solid { V center,size; bool floor; };
struct Walker{V p,velocity,preferred,result;};
void avoid(vector<Walker>&);
struct Debris {Frame pose;V size;int type;};
struct BodyPose { Frame bones[16]; };
struct World {
    virtual ~World()=default;
    virtual int fall(Frame base,V force,bool synthetic)=0;
    virtual bool read(int id,BodyPose& result)const=0;
    virtual void burst(V at,V velocity,int count,int kind)=0;
    virtual void step(float seconds)=0;
    virtual void pieces(vector<Debris>& out)const=0;
    virtual int count()const=0;
};
std::shared_ptr<World> makeWorld(const vector<Solid>&,bool lowGravity);
struct Routes {
    virtual ~Routes()=default;
    virtual vector<V> path(V a,V b)const=0;
    virtual int polygons()const=0;
};
std::shared_ptr<Routes> buildRoutes(const vector<Solid>&,float lengthZ);
// Input is the retargeted 3x4 skin palette, frame-major.
struct Motion {virtual ~Motion()=default;};
std::shared_ptr<Motion> compress(const vector<Frame>& keys,int frames,int bones,bool loop);
void evaluate(Motion& a,float at,Motion* b,float bt,float blend,Frame *result);
void verify();
}
