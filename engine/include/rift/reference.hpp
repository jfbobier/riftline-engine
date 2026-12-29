// SPDX-License-Identifier: MIT
#pragma once
#include "mesh.hpp"
namespace rift {
// Static scene interchange for the offline reference tool. Each triangle
// holds three world positions, linear diffuse reflectance and emitted radiance.
inline void exportReference(const fs::path& folder,const Mesh& mesh,const Camera& camera,
                            int section,V sun,V sunPower,V sky){
    struct Face { V p[3],base,emission; };static_assert(sizeof(Face)==60);
    std::ofstream f(folder/"scene.rtri",std::ios::binary);
    UINT count=0;
    for(size_t i=0;i+2<mesh.v.size();i+=3){
        const Vertex& a=mesh.v[i];
        if(a.mat==float(Vapor)||a.mat==float(Mist)||a.mat==float(Flat))continue;
        Face q{{a.p,mesh.v[i+1].p,mesh.v[i+2].p},{sat(a.c.x*a.c.x),sat(a.c.y*a.c.y),sat(a.c.z*a.c.z)},{}};
        if(length(cross(q.p[1]-a.p,q.p[2]-a.p))<1e-7f)continue;
        if(a.mat==float(Lamp))q.emission=q.base*clamp(a.power,0.f,35.f);
        f.write((const char*)&q,sizeof(q));++count;
    }
    f.close();
    std::ofstream json(folder/"scene.json");
    auto vec=[&](V p){json<<"["<<p.x<<","<<p.y<<","<<p.z<<"]";};
    json<<"{\"schema\":1,\"section\":"<<section<<",\"triangles\":"<<count<<",\"origin\":";
    vec(camera.pose.p);json<<",\"target\":";vec(camera.pose.p-camera.pose.z);
    json<<",\"up\":";vec(camera.pose.y);json<<",\"tanHalfY\":"<<camera.t;
    json<<",\"sun\":";vec(sun);json<<",\"power\":";vec(sunPower);json<<",\"sky\":";vec(sky);
    json<<"}\n";json.close();
    if(!json||!f||!count)throw std::runtime_error("Incomplete reference export");
}
}
