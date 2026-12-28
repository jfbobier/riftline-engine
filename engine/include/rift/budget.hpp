// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
namespace rift {
// Never resize an acquired swapchain. Only change internal render resolution.
// React to measured GPU time, with a longer recovery window and cooldown.
struct FrameBudget {
    bool enabled=false,changed=false;
    float fraction=1,target=9.0f;
    unsigned slow=0,fast=0,settle=42;
    double smooth=0;
    void sample(double ms){
        if(!enabled||!(ms>0&&ms<500))return;
        if(settle){--settle;return;}
        smooth=smooth?smooth*.85+ms*.15:ms;
        slow=smooth>target*1.08?slow+1:0;
        fast=smooth<target*.76?fast+1:0;
        if(slow<10&&fast<90)return;
        float next=clamp(fraction+(slow>=10?-.0625f:.0625f),.625f,1.f);
        slow=fast=0;
        if(next==fraction)return;
        fraction=next;settle=36;changed=true;smooth=0;
    }
    UINT scaled(UINT n)const{return enabled&&fraction<1?min(n,max(64u,UINT(n*fraction)&~3u)):n;}
};
struct StaticShadow {
    int section=-1;
    V sun{},centre{};
    float half=0;
    bool update(int id,V light,V& next,float radius){
        // The snapped origin remains valid inside a conservative guard band.
        if(id==section&&length(sun-light)<.000001f&&radius==half&&
           max(fabsf(centre.x-next.x),fabsf(centre.y-next.y))<radius*.12f){
            next=centre;return false;
        }
        section=id;sun=light;centre=next;half=radius;return true;
    }
};
inline uint8_t peripheralRate(float x,float y){
    float r=x*x+y*y;
    // Tier 2 image codes. 1x1 through the central region, then 2x1 or 1x2.
    return r<.47f?0:r<.91f?(fabsf(x)>fabsf(y)?4:1):5;
}
}
