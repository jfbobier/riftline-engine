// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <span>
#include <stdexcept>
#include <limits>

namespace rift::sdk::tactics {
// One contact per team. Advance on world time. Only pass positions actually
// sensed by an agent. The planner never receives the live target transform.
struct Contact {
    V point{},velocity{};
    float age=1000;
    bool visual=false;
    void elapse(float dt){age=std::min(1000.f,age+dt);}
    bool known()const{return age<(visual?5.f:2.2f);}
    void see(V p){
        float delta=length(p-point);
        if(visual&&age>.005f&&age<.6f&&delta<6.f*age)
            velocity=lerp(velocity,(p-point)/age,.45f);
        else velocity={};
        point=p;age=0;visual=true;
    }
    void hear(V p){
        if(visual&&age<.85f)return;
        point=p;age=0;velocity={};visual=false;
    }
    V estimate()const{return point+velocity*std::min(age,.35f);}
};

// Evaluate in priority order. Transitions invalidate pending attack cues.
enum class Activity {idle,patrol,investigate,engage,disabled};
struct Behaviour {
    Activity current=Activity::idle;
    float elapsed=0;
    bool aiming=false;
    bool update(float dt,bool disabled,bool sees,bool alerted,bool patrol){
        Activity next=disabled?Activity::disabled:sees?Activity::engage:
            alerted?Activity::investigate:patrol?Activity::patrol:Activity::idle;
        if(next==current){elapsed+=dt;return false;}
        current=next;elapsed=0;aiming=false;
        return true;
    }
    // One windup event per shot. A new sighting must wind up again even
    // when the previous cooldown expired during the interruption.
    bool windup(float& remaining,float lead){
        if(current!=Activity::engage||aiming||remaining>lead)return false;
        remaining=lead;aiming=true;return true;
    }
    void fired(){aiming=false;}
};
enum class Task {hold,search,support,flankLeft,flankRight,withdraw,advance};
struct Member {
    V point{};
    float health=1,cooldown=0;
    bool sees=false,fixed=false,armed=true;
    Task previous=Task::hold;
};
struct Order {Task task=Task::hold;V goal{};};
// Stable input order breaks ties. Use a single pre-dispatch snapshot. An
// exposed shooter covers moving teammates. Wounded agents yield that role.
inline void coordinate(const Contact& track,std::span<const Member> team,std::span<Order> orders){
    if(orders.size()!=team.size())throw std::invalid_argument("Squad order count mismatch");
    const V target=track.estimate();
    size_t anchor=team.size();
    float best=-std::numeric_limits<float>::infinity();
    for(size_t i=0;i<team.size();++i){
        const auto& m=team[i];orders[i]={Task::hold,m.point};
        if(!track.known()||!m.armed||!m.sees||m.health<.32f)continue;
        float score=(m.fixed?3.f:0.f)+(m.previous==Task::support?.85f:0.f)+m.health-.47f*m.cooldown;
        if(score>best){best=score;anchor=i;}
    }
    if(!track.known())return;
    V centre{};
    for(auto& m:team)centre+=m.point;
    centre=centre/float(std::max(size_t(1),team.size()));
    V forward=target-centre;forward.y=0;
    forward=length(forward)>.05f?norm(forward):-Z;
    V side=cross(forward,Y);
    bool left=false,right=false;
    for(size_t i=0;i<team.size();++i){
        const auto& m=team[i];
        if(i==anchor){orders[i]={Task::support,target};continue;}
        if(m.fixed)continue;
        V away=m.point-target;away.y=0;
        if(m.health<.32f&&team.size()>1){
            orders[i]={Task::withdraw,m.point+norm(away)*3.2f};continue;
        }
        if(anchor==team.size()){
            orders[i]={Task::search,target+side*(i?((i%2)?1.7f:-1.7f):0.f)};continue;
        }
        if(!m.armed||length(away)<3.f||(left&&right)){
            orders[i]={Task::advance,target};continue;
        }
        bool takeLeft=right||(!left&&(m.previous==Task::flankLeft||
            (m.previous!=Task::flankRight&&dot(away,side)<0)));
        (takeLeft?left:right)=true;
        orders[i]={takeLeft?Task::flankLeft:Task::flankRight,
                   target+side*(takeLeft?-3.7f:3.7f)+forward*.85f};
    }
}
inline bool obstructs(V from,V aim,V ally,float radius){
    V ray=aim-from;float span=dot(ray,ray);
    if(span<.0001f)return false;
    float t=dot(ally-from,ray)/span;
    return t>0&&t<1&&length(ally-(from+ray*t))<radius;
}
struct Cover {
    V position{};
    float cost=std::numeric_limits<float>::infinity();
    void consider(V p,V origin,V goal,bool concealed,bool canPeek){
        if(!concealed)return;
        float score=length(p-origin)+.6f*length(p-goal)+(canPeek?0.f:2.f);
        if(score<cost){cost=score;position=p;}
    }
    explicit operator bool()const{return std::isfinite(cost);}
};
}
