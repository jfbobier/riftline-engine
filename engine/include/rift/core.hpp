// SPDX-License-Identifier: MIT
#pragma once
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <d3d11.h>
#include <d3dcompiler.h>
#include <wrl/client.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <stdexcept>
#include <memory>
#include <utility>

using Microsoft::WRL::ComPtr;
using std::vector;
using std::string;
using std::min;
using std::max;
using std::clamp;
namespace fs = std::filesystem;
inline std::ofstream trace;
inline fs::path root;
inline void check(HRESULT result, const char *operation) {
    if (FAILED(result)) {
        char code[40]; sprintf_s(code," (0x%08X)",unsigned(result));
        throw std::runtime_error(string(operation)+code);
    }
}
#define HR(op) check((op),#op)

constexpr float pi=3.14159265359f;
struct V {
    float x=0,y=0,z=0;
    V operator-()const {return {-x,-y,-z};}
    V operator+(V b)const {return {x+b.x,y+b.y,z+b.z};}
    V operator-(V b)const {return {x-b.x,y-b.y,z-b.z};}
    V operator*(float k)const {return {x*k,y*k,z*k};}
    V operator/(float k)const {return *this*(1.f/k);}
    V& operator+=(V b){return *this=*this+b;}
    V& operator-=(V b){return *this=*this-b;}
};
constexpr V X{1,0,0}, Y{0,1,0}, Z{0,0,1};
inline float dot(V a,V b){return a.x*b.x+a.y*b.y+a.z*b.z;}
inline V cross(V a,V b){return {a.y*b.z-b.y*a.z,a.z*b.x-b.z*a.x,a.x*b.y-b.x*a.y};}
inline float length(V a){return sqrtf(dot(a,a));}
inline V norm(V a){return a/max(.000001f,length(a));}
inline float sat(float a){return clamp(a,0.f,1.f);}
inline V lerp(V a,V b,float t){return a+(b-a)*t;}
inline V rgb(unsigned hex) {
    return {float((hex>>16)&255)/255.f,float((hex>>8)&255)/255.f,float(hex&255)/255.f};
}
// The local -Z axis is forward, as in OpenXR. All dimensions are in metres.
struct Frame {
    V p{},x=X,y=Y,z=Z;
    V dir(V v)const{return x*v.x+y*v.y+z*v.z;}
    V pt(V a)const{return p+dir(a);}
    Frame at(V v)const{return {pt(v),x,y,z};}
    Frame rotateZ(float r)const{return {p,x*cosf(r)+y*sinf(r),y*cosf(r)-x*sinf(r),z};}
    Frame rotateY(float r)const{return {p,x*cosf(r)-z*sinf(r),y,z*cosf(r)+x*sinf(r)};}
    Frame rotateX(float r)const{return {p,x,y*cosf(r)+z*sinf(r),z*cosf(r)-y*sinf(r)};}
};
inline Frame facing(V p,V back){
    V z=norm(back),x=norm(cross(fabsf(z.y)>.99f?Z:Y,z));
    return {p,x,cross(z,x),z};
}
struct Camera {Frame pose; float l=-1,r=1,b=-1,t=1;};
inline Camera perspective(Frame pose,float aspect,float tanHalfFov=.575f){
    return {pose,-aspect*tanHalfFov,aspect*tanHalfFov,-tanHalfFov,tanHalfFov};
}
struct Rng {
    uint32_t seed=50781;
    float unit(){
        seed^=seed<<13; seed^=seed>>17; seed^=seed<<5;
        return float(seed>>8)/16777216.f;
    }
    float range(float a,float b){return a+(b-a)*unit();}
    V jitter(){return {range(-1,1),range(-1,1),range(-1,1)};}
};
inline string two(int n){return (n<10?"0":string())+std::to_string(n);}
