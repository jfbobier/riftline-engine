// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
namespace rift {
// Analytic two-bone solve in world space. Reorient the sampled skin
// matrices about their real pivots, without scaling or stretching a limb.
inline Frame turnBetween(Frame f,V before,V after,V pivot,V anchor){
    V a=norm(before),b=norm(after);
    V axis=cross(a,b);
    auto rotate=[&](V v){
        if(dot(a,b)<-.99999f){
            V pole=norm(cross(a,fabsf(a.y)<.9f?Y:X));
            return pole*(2*dot(pole,v))-v;
        }
        return v+cross(axis,v)+cross(axis,cross(axis,v))/(1+dot(a,b));
    };
    return {anchor+rotate(f.p-pivot),rotate(f.x),rotate(f.y),rotate(f.z)};
}
inline float plant(Frame& thigh,Frame& shin,Frame& boot,V hip,V knee,V ankle,V pole,float floor,float sole){
    V h=thigh.pt(hip),k=shin.pt(knee),a=boot.pt(ankle);
    float height=clamp(floor+sole-a.y,-.18f,.24f);
    if(fabsf(height)<.008f)return 0;
    V foot=a+Y*height;
    float u=length(k-h),l=length(a-k);
    if(min(u,l)<.015f)return 0;
    V forward=norm(foot-h);
    float len=clamp(length(foot-h),fabsf(u-l)+.004f,u+l-.001f);
    float along=(u*u-l*l+len*len)/(2*len);
    V side=k-h+pole*.085f;
    side=norm(side-forward*dot(side,forward));
    V bend=h+forward*along+side*sqrtf(max(0.f,u*u-along*along));
    foot=h+forward*len;
    thigh=turnBetween(thigh,k-h,bend-h,h,h);
    shin=turnBetween(shin,a-k,foot-bend,k,bend);
    boot.p+=foot-a;
    return foot.y-a.y;
}
}
