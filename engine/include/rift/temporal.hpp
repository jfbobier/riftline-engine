// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#include <DirectXMath.h>
namespace rift {
// Riftline's view space is right-handed. HLSL and Streamline use row vectors.
struct TemporalFrame {
    using Matrix=DirectX::XMFLOAT4X4;
    struct Eye {
        Camera view{};
        Matrix projection{},inverseProjection{},toPrevious{},toCurrent{},worldToPrevious{},worldToClip{};
    } eyes[2];
    UINT w=0,h=0,sequence=0;
    int section=-1;
    bool reset=true;
    float jx=0,jy=0;
    static float radical(UINT n,UINT base){
        float out=0,k=1;
        for(;n;n/=base){k/=base;out+=k*(n%base);}
        return out;
    }
    void advance(const Camera* views,UINT count,int scene,UINT width,UINT height,bool cut){
        using namespace DirectX;
        reset=cut||section!=scene||w!=width||h!=height;
        for(UINT i=0;i<count;i++){
            const auto& old=eyes[i].view;
            if(length(old.pose.p-views[i].pose.p)>1.f||dot(old.pose.z,views[i].pose.z)<.94f||
                dot(old.pose.x,views[i].pose.x)<.94f)reset=true;
        }
        if(reset)sequence=0;
        section=scene;w=width;h=height;
        UINT sample=sequence++%32+1;
        jx=radical(sample,2)-.5f;jy=radical(sample,3)-.5f;
        for(UINT i=0;i<count;i++){
            Eye& e=eyes[i];
            const Camera& a=views[i];
            auto& f=a.pose;
            constexpr float nearZ=.045f,farZ=210.f;
            XMMATRIX world(f.x.x,f.x.y,f.x.z,0, f.y.x,f.y.y,f.y.z,0, f.z.x,f.z.y,f.z.z,0, f.p.x,f.p.y,f.p.z,1);
            auto proj=XMMatrixPerspectiveOffCenterRH(a.l*nearZ,a.r*nearZ,a.b*nearZ,a.t*nearZ,nearZ,farZ);
            auto vp=XMMatrixInverse(nullptr,world)*proj;
            auto prev=reset?vp:XMLoadFloat4x4(&e.worldToClip);
            auto relative=reset?XMMatrixIdentity():XMMatrixInverse(nullptr,vp)*prev;
            XMStoreFloat4x4(&e.projection,proj);
            XMStoreFloat4x4(&e.inverseProjection,XMMatrixInverse(nullptr,proj));
            XMStoreFloat4x4(&e.toPrevious,relative);
            XMStoreFloat4x4(&e.toCurrent,XMMatrixInverse(nullptr,relative));
            XMStoreFloat4x4(&e.worldToPrevious,prev);
            XMStoreFloat4x4(&e.worldToClip,vp);
            e.view=a;
        }
    }
    Camera jitter(Camera a)const{
        float du=(a.r-a.l)*jx/w,dv=(a.t-a.b)*jy/h;
        a.l-=du;a.r-=du;a.b+=dv;a.t+=dv;return a;
    }
};
}
