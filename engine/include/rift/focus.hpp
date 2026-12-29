// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#include "plant.hpp"

namespace rift {
// Each filtered texel keeps the unnormalised mean of its underlying normals.
// This preserves dispersion across successive mips without repeatedly adding it.
struct MaterialMoment {
    V mean{};
    float square=0,ao=0,metal=0;
    void add(const MaterialMoment& b){
        mean+=b.mean*.25f;square+=b.square*.25f;ao+=b.ao*.25f;metal+=b.metal*.25f;
    }
    float roughness()const{
        float r=sat(length(mean));
        float variance=(1-r*r)/max(.001f,4*r*(3-r*r));
        return sqrtf(sat(square+min(.18f,3*variance)));
    }
};
// BGRA8 ARM and DirectX tangent normals. Normals have twice the width and height.
// Emit one tightly packed BGRA8 level at a time for a texture array slice.
template<class Sink> void materialMips(UINT size,const uint8_t* arm,int stride,
                                     const uint8_t* normals,int pitch,Sink emit){
    if(!size||(size&(size-1)))throw std::invalid_argument("Power of two material size required");
    vector<MaterialMoment> moments(size*size);
    for(UINT y=0;y<size;y++)for(UINT x=0;x<size;x++){
        auto& m=moments[y*size+x];
        auto a=arm+int(y)*stride+4*x;
        m.ao=a[2]/255.f;m.square=float(a[1]*a[1])/65025.f;m.metal=a[0]/255.f;
        for(int j=0;j<2;j++)for(int i=0;i<2;i++){
            auto n=normals+(int(y)*2+j)*pitch+(x*2+i)*4;
            m.mean+=norm({n[2]-127.5f,n[1]-127.5f,n[0]-127.5f})*.25f;
        }
    }
    vector<uint8_t> bytes(4*size*size);
    for(UINT level=0;;level++){
        auto byte=[](float v){return uint8_t(sat(v)*255+.5f);};
        for(UINT k=0;k<size*size;k++){
            auto& m=moments[k];
            bytes[k*4]=byte(m.metal);bytes[k*4+1]=byte(m.roughness());
            bytes[k*4+2]=byte(m.ao);bytes[k*4+3]=255;
        }
        emit(level,size,bytes.data());
        if(size==1)break;
        for(UINT y=0;y<size/2;y++)for(UINT x=0;x<size/2;x++){
            MaterialMoment next;
            for(UINT j=0;j<2;j++)for(UINT i=0;i<2;i++)next.add(moments[(y*2+j)*size+x*2+i]);
            moments[y*(size/2)+x]=next;
        }
        size/=2;
    }
}

// World-space skin transforms. Preserve shoulder position and upper/forearm
// lengths. Pole is a direction, so moving the rig never changes the bend plane.
inline float reach(Frame* arm,V shoulder,V elbow,V wrist,V target,V pole){
    V a=arm[0].pt(shoulder),b=arm[0].pt(elbow),c=arm[1].pt(elbow),d=arm[1].pt(wrist);
    float u=length(b-a),v=length(d-c);
    if(min(u,v)<.005f||length(target-a)<.0001f)return length(d-target);
    V dir=norm(target-a);
    float distance=clamp(length(target-a),fabsf(u-v)+.0005f,u+v-.0005f);
    float along=(u*u+distance*distance-v*v)/(2*distance);
    V guide=pole-dir*dot(pole,dir);
    if(length(guide)<.001f)guide=cross(dir,fabsf(dir.y)<.9f?Y:X);
    V mid=a+dir*along+norm(guide)*sqrtf(max(0.f,u*u-along*along));
    V end=a+dir*distance;
    arm[0]=turnBetween(arm[0],b-a,mid-a,a,a);
    arm[1]=turnBetween(arm[1],d-c,end-mid,c,mid);
    arm[2].p+=end-arm[2].pt(wrist);
    return length(end-target);
}
inline Frame turnAt(Frame bone,V pivot,V axis,float radians){
    axis=norm(axis);
    auto turn=[&](V v){V s=cross(axis,v);return v+s*sinf(radians)+cross(axis,s)*(1-cosf(radians));};
    return {pivot+turn(bone.p-pivot),turn(bone.x),turn(bone.y),turn(bone.z)};
}
inline Frame lookAt(Frame bone,V localNeck,V target,float weight,float yawLimit=.73f,float pitchLimit=.47f){
    V p=bone.pt(localNeck),d=norm(target-p);
    float yaw=atan2f(dot(d,bone.x),dot(d,bone.z));
    float pitch=-asinf(clamp(dot(d,bone.y),-1.f,1.f));
    bone=turnAt(bone,p,bone.y,sat(weight)*clamp(yaw,-yawLimit,yawLimit));
    return turnAt(bone,p,bone.x,sat(weight)*clamp(pitch,-pitchLimit,pitchLimit));
}

struct Impact {
    V centre;float radius;
    V normal;float age;
    V color;float seed;
};
struct Impacts {
    static constexpr size_t capacity=64;
    vector<Impact> marks;
    uint32_t sequence=0;
    void clear(){marks.clear();sequence=0;}
    void add(V p,V n,float radius,V color){
        if(radius<=0||length(n)<.01f)return;
        if(marks.size()==capacity)marks.erase(marks.begin());
        marks.push_back({p,radius,norm(n),0,color,float((sequence++*73)%109)});
    }
    void advance(float dt){
        for(auto& m:marks)m.age+=dt;
        std::erase_if(marks,[](const Impact&m){return m.age>=18;});
    }
};
struct LocalLight { V p;float radius;V rgb;float priority=1;
    V halfU{};float padU=0;V halfV{};float padV=0;
};
// Extract luminous rectangular faces from the two triangles of a Mesh quad.
// Pick the largest face per fixture and retain a bounded number of emitters.
template<class MeshType> vector<LocalLight> panels(const MeshType& mesh,int material,UINT cap=40){
    vector<LocalLight> candidates;
    for(size_t i=0;i+5<mesh.v.size();i+=3){
        auto v=mesh.v.data()+i;
        if(v->mat!=float(material)||v[3].mat!=v->mat||v->power<1)continue;
        V u=(v[1].p-v->p)*.5f,w=(v[2].p-v[1].p)*.5f;
        float a=length(u),b=length(w);
        if(min(a,b)<.028f||a*b<.025f||max(a,b)>7||fabsf(dot(u,w))>.01f*a*b||
           length(v[3].p-v[2].p)+length(v[5].p-v->p)+length(v[4].p-v->p-w*2)>.001f)continue;
        V c=v->c;
        candidates.push_back({v->p+u+w+v->n*.04f,clamp(3.f+max(a,b),3.5f,8.5f),
            V{c.x*c.x,c.y*c.y,c.z*c.z}*(min(v->power,8.f)*1.85f),2.f,u,0,w,0});
        i+=3;
    }
    auto power=[](const LocalLight& a){return length(a.rgb)*length(cross(a.halfU,a.halfV));};
    std::stable_sort(candidates.begin(),candidates.end(),[&](auto&a,auto&b){return power(a)>power(b);});
    vector<LocalLight> out;
    for(auto& lamp:candidates){
        if(out.size()>=cap)break;
        if(std::none_of(out.begin(),out.end(),[&](auto& other){return length(lamp.p-other.p)<.6f;}))
            out.push_back(lamp);
    }
    return out;
}
struct LightGrid {
    // Match focus.hlsli. Three-dimensional bins are shared by stereo, mirror
    // and weapon passes. Index zero is reserved for the empty sentinel.
    static constexpr int W=8,H=5,D=30,N=W*H*D,K=8,M=4,limit=256;
    static constexpr float step=3;
    static constexpr V origin={-12,-3,-78};
    struct Cell {uint32_t lights[K],marks[M];};
    vector<Cell> cells=vector<Cell>(N);
    vector<LocalLight> lights;
    vector<std::array<float,K>> priority=vector<std::array<float,K>>(N);
    void clear(){
        lights.clear();
        std::fill(cells.begin(),cells.end(),Cell{});
        for(auto& scores:priority)scores.fill(0);
    }
    template<class F> static void overlap(V centre,float radius,F fn){
        V q=(centre-origin)/step;float r=radius/step;
        for(int z=max(0,int(floorf(q.z-r)));z<=min(D-1,int(floorf(q.z+r)));z++)
        for(int y=max(0,int(floorf(q.y-r)));y<=min(H-1,int(floorf(q.y+r)));y++)
        for(int x=max(0,int(floorf(q.x-r)));x<=min(W-1,int(floorf(q.x+r)));x++){
            V d=V{x+.5f,y+.5f,z+.5f}-q;
            V a={max(0.f,fabsf(d.x)-.5f),max(0.f,fabsf(d.y)-.5f),max(0.f,fabsf(d.z)-.5f)};
            if(dot(a,a)<=r*r)fn(x+W*(y+H*z),dot(d,d)*step*step);
        }
    }
    void add(LocalLight light){
        if(lights.size()>=limit||light.radius<=0)return;
        lights.push_back(light);
        overlap(light.p,light.radius,[&](int i,float sq){
            float score=light.priority*max({light.rgb.x,light.rgb.y,light.rgb.z})/(1+sq);
            auto& rank=priority[i];auto& ids=cells[i].lights;
            if(score<=rank[K-1])return;
            int j=K-1;
            while(j>0&&rank[j-1]<score){rank[j]=rank[j-1];ids[j]=ids[j-1];--j;}
            rank[j]=score;ids[j]=uint32_t(lights.size());
        });
    }
    // Rank before applying the global limit. Power, solid angle, occlusion
    // and hysteresis are shared between views. Preserve stable IDs at ties.
    struct Entry{LocalLight lamp;float weight;};
    vector<Entry> candidates;
    vector<V> retained;
    template<class Visibility>
    void choose(V eye,const vector<LocalLight>& input,Visibility&& visibility){
        candidates.clear();clear();
        for(auto& lamp:input){
            if(lamp.radius<=0)continue;
            V v=lamp.p-eye;
            float area=1+4*length(cross(lamp.halfU,lamp.halfV));
            float power=dot(lamp.rgb,{.24f,.68f,.08f})*area;
            float score=lamp.priority*power*lamp.radius/(4+dot(v,v));
            if(lamp.priority>1.9f)score*=2.5f;
            if(visibility(eye,lamp.p)<.5f)score*=.31f;
            for(auto q:retained)if(dot(q-lamp.p,q-lamp.p)<.0064f){score*=1.14f;break;}
            candidates.push_back({lamp,score});
        }
        std::stable_sort(candidates.begin(),candidates.end(),[](const Entry&a,const Entry&b){return a.weight>b.weight;});
        retained.clear();
        for(auto& v:candidates){
            if(lights.size()>=limit)break;
            add(v.lamp);retained.push_back(v.lamp.p);
        }
    }
    void project(const Impacts& decals){
        for(size_t n=0;n<decals.marks.size();n++){
            auto& mark=decals.marks[n];
            overlap(mark.centre,mark.radius+.09f,[&](int i,float){
                auto& ids=cells[i].marks;
                for(int j=M-1;j>0;--j)ids[j]=ids[j-1];
                ids[0]=uint32_t(n+1);
            });
        }
    }
};
static_assert(sizeof(Impact)==48&&sizeof(LocalLight)==64&&sizeof(LightGrid::Cell)==48);
}
