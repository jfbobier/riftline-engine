// SPDX-License-Identifier: MIT
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace rift::scenery {
// SCN2 little-endian binary. Three immutable triangle lists index one vertex
// stream. Nothing in this module depends on a graphics API or a game catalog.
struct Vertex {
    float p[3], normal[3], tangent[4], uv[2];
};
static_assert(sizeof(Vertex)==48);
struct Geometry {
    std::array<float,3> size{};
    std::array<uint32_t,3> count{};
    std::vector<Vertex> vertices;
    std::vector<uint16_t> indices;

    static Geometry load(const std::filesystem::path &path){
        Geometry g;
        std::ifstream file(path,std::ios::binary);
        auto bad=[&](){throw std::runtime_error("Missing or invalid SCN2 mesh "+path.filename().string());};
        auto read=[&](void*dst,size_t bytes){if(!file.read(static_cast<char*>(dst),bytes))bad();};
        uint32_t tag,n;
        read(&tag,4);read(&n,4);read(g.count.data(),12);read(g.size.data(),12);
        if(tag!=0x324e4353||n<3||n>65535)bad();
        uint32_t total=0,prev=900000;
        for(auto v:g.count){
            if(!v||v>prev||v%3)bad();
            total+=v;prev=v;
        }
        for(float s:g.size)if(!(s>0&&s<100000))bad();
        g.vertices.resize(n);g.indices.resize(total);
        read(g.vertices.data(),n*sizeof(Vertex));
        read(g.indices.data(),total*sizeof(uint16_t));
        for(auto i:g.indices)if(i>=n)bad();
        if(file.peek()!=std::char_traits<char>::eof())bad();
        return g;
    }
};

// All passes use the same head-centre measurement once per frame.
// Hysteresis avoids a mesh change on every minor movement near a threshold.
inline int level(float distance,float span,int previous,bool low){
    float reference=std::clamp(span,1.f,4.f)*(low?.67f:1.f);
    auto cutoff=[&](int i,float ratio){return reference*ratio*(previous>i?.91f:previous==i?1.09f:1.f);};
    return distance<cutoff(0,4.8f)?0:distance<cutoff(1,10.5f)?1:2;
}
inline int azimuth(float x,float z){
    return (int(std::floor(std::atan2(x,z)*(4.f/3.14159265f)+.5f))+8)%8;
}
inline bool silhouette(float meters,float width,bool active,bool low){
    return meters>std::max(low?33.f:49.f,width*(low?2.4f:3.6f))*(active?.93f:1.07f);
}
// Match the camera axes and five-pixel gutters in tools/impostor.py.
inline std::array<Vertex,32> cards(float width,float height,float depth){
    std::array<Vertex,32> v{};
    for(int i=0;i<8;i++){
        float a=i*.7853981634f,c=std::cos(a),s=std::sin(a);
        float extent=(std::abs(c)*width+std::abs(s)*depth)*.5f;
        for(int j=0;j<4;j++){
            float x=j%2?extent:-extent;
            float u=(i%4+(j%2?315.f:5.f)/320.f)*.25f;
            float y=(i/4+(j<2?763.f:5.f)/768.f)*.5f;
            v[i*4+j]={{x*c,j<2?0.f:height,-x*s},{s,0,c},{c,0,-s,-1},{u,y}};
        }
    }
    return v;
}
}
