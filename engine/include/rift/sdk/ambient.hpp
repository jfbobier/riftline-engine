// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"

namespace rift::sdk::ambient {
// Sample on world time, once for a complete stereo pair. Offsets are in cycles.
// No shared RNG or frame counters. Analytic motion can be culled and resumed.
inline float phase(float seconds,float period,float offset=0){
    float t=seconds/std::max(.001f,period)+offset;
    return t-std::floor(t);
}
inline float smooth(float t){t=sat(t);return t*t*(3-2*t);}
inline float window(float u,float start,float peak,float release,float end){
    return smooth((u-start)/std::max(.0001f,peak-start))*
           smooth((end-u)/std::max(.0001f,end-release));
}
struct Transit {
    V position{},velocity{};
    float progress=0,weight=0;
};
struct Lane {
    V from,to,bow; // bow is the offset from the midpoint at half travel
    float seconds,period,offset;
    Transit sample(float time)const{
        float duration=std::max(seconds,.001f);
        float cycle=std::max(duration,period);
        float t=phase(time,cycle,offset)*cycle/duration;
        float u=sat(t);
        return {lerp(from,to,u)+bow*(4*u*(1-u)),
                t>=1?V{}:(to-from+bow*(4-8*u))/duration,
                u,window(u,0,.07f,.93f,1)};
    }
};
// A work station can have several witnesses. The caller owns visibility,
// acoustic propagation and routes, and never needs to publish combat handles.
enum class Activity { Work,Startle,Escape,Shelter,Return };
struct Witness {
    Activity state=Activity::Work;
    V danger{};
    float quiet=0,delay=0,travel=0,fear=0;
    bool notice(V source,float reactionSeconds,float memorySeconds){
        bool first=state==Activity::Work||state==Activity::Return;
        danger=source;
        quiet=std::max(quiet,std::max(.05f,memorySeconds));
        if(first){
            state=Activity::Startle;
            delay=std::clamp(reactionSeconds,.02f,1.f);
        }
        return first;
    }
    void step(float dt,float pathLength,float escapeSpeed=3.2f,float returnSpeed=1.1f){
        if(!(dt>0))return;
        quiet=std::max(0.f,quiet-dt);
        bool threatened=state!=Activity::Work&&state!=Activity::Return;
        fear=sat(fear+(threatened?5.f:-1.5f)*dt);
        if(state==Activity::Startle){
            float pause=std::min(dt,delay);delay-=pause;dt-=pause;
            if(delay>0)return;
            state=Activity::Escape;
        }
        float distance=std::max(.1f,pathLength);
        if(state==Activity::Escape){
            travel=sat(travel+dt*escapeSpeed/distance);
            if(travel>=1)state=Activity::Shelter;
        }else if(state==Activity::Shelter){
            if(quiet<=0)state=Activity::Return;
        }else if(state==Activity::Return){
            travel=sat(travel-dt*returnSpeed/distance);
            if(travel<=0)state=Activity::Work;
        }
    }
};
template<class Visible>
inline bool perceives(V eye,V forward,V target,float range,float minCos,Visible visible){
    V v=target-eye;
    float d=length(v);
    return d<=range&&(d<1.f||dot(forward,v)>=minCos*d)&&visible(eye,target);
}
// Smooth world-space gust field. The same clock drives rain, swaying
// surfaces and sky layers without advancing during a pause.
struct Conditions {V wind;float rain;};
inline Conditions conditions(float time,float offset){
    float gust=sinf(time*.73f+offset)*.49f+sinf(time*.26f+offset*2)*.51f;
    return {{.92f+gust*.85f,0,.32f*cosf(.31f*time+offset)},.72f+.28f*gust};
}
} // namespace rift::sdk::ambient
