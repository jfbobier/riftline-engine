// SPDX-License-Identifier: MIT
#pragma once
#include "mesh.hpp"
namespace rift {
struct Bounds {
    V lo{1e20f,1e20f,1e20f};float pad=0;
    V hi{-1e20f,-1e20f,-1e20f};float extra=0;
    void add(V p){
        lo={min(p.x,lo.x),min(p.y,lo.y),min(p.z,lo.z)};
        hi={max(p.x,hi.x),max(p.y,hi.y),max(p.z,hi.z)};
    }
};
struct Packet {
    Bounds box;
    UINT first,count,mid,midCount,farBase,farCount;
    float radius;UINT pad=0;
};
static_assert(sizeof(Packet)==64);
struct Packets {
    vector<Packet> leaves;
    vector<Bounds> parents;
    void build(Mesh& mesh){
        // Preserve triangle order, including coincident decal and emissive faces.
        // The first range is the complete original mesh for shadows and probes.
        UINT original=UINT(mesh.v.size());
        mesh.v.insert(mesh.v.end(),mesh.coarse.begin(),mesh.coarse.end());
        size_t lod=0;
        for(UINT i=0;i<original;){
            Packet p{};p.first=i;
            if(lod<mesh.tubes.size()&&mesh.tubes[lod].first==i){
                const auto& t=mesh.tubes[lod++];
                p.count=t.count;p.mid=original+t.medium;p.midCount=t.midCount;
                p.farBase=original+t.farBase;p.farCount=t.farCount;p.radius=t.error;
            }else{
                UINT end=lod<mesh.tubes.size()?mesh.tubes[lod].first:original;
                p.count=min(192u,end-i);
            }
            auto include=[&](UINT first,UINT count){
                for(UINT j=0;j<count;j++)p.box.add(mesh.v[first+j].p);
            };
            include(i,p.count);include(p.mid,p.midCount);include(p.farBase,p.farCount);
            if(leaves.size()%16==0)parents.emplace_back();
            parents.back().add(p.box.lo);parents.back().add(p.box.hi);
            leaves.push_back(p);i+=p.count;
        }
        mesh.coarse.clear();mesh.tubes.clear();
    }
};
}
