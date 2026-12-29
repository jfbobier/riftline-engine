// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <array>
#include <span>
#include <vector>
#include <cstdint>

namespace rift::sdk::acoustics {
// Mono PCM inputs at 44.1 kHz, world coordinates in metres, listener looks down -Z.
inline constexpr int rate=44100, directions=48, taps=192, quantum=128;
inline constexpr float speed=343.f;
struct Impulse { float l[taps],r[taps]; };
struct Stereo { float left=0,right=0; };
struct Surface {
    V direction{};
    float metres=0,reflectance=0;
};
struct Room {
    std::array<Surface,6> walls{};
    float decay=.43f,brightness=.48f,wet=.17f;
};
enum class Medium { Air, Metal, Vacuum };

// Probe callback returns the first hit in metres or the supplied limit for a miss.
// An overhead walkway alone must not sound like a sealed room.
template<class Ray>
Room probe(V ear,Ray ray,Medium medium=Medium::Air){
    Room room;
    if(medium==Medium::Vacuum){room.wet=0;return room;}
    const V axes[]={X,-X,Z,-Z,Y,-Y};
    constexpr float reach=32.f;
    int nearWalls=0;float width=0;
    for(int i=0;i<6;i++){
        float d=std::clamp(ray(ear,axes[i],reach),0.f,reach);
        if(d<reach&&d>.03f)room.walls[i]={axes[i],d,i==5?.33f:.76f};
        if(i<4){nearWalls+=d<10.f;width+=std::min(d,14.f);}
    }
    float lid=room.walls[4].metres;
    bool metal=medium==Medium::Metal;
    float inside=metal?1.f:lid>0?sat((nearWalls-.5f)/2.5f)*sat((15.f-lid)/7.f):0;
    room.decay=std::lerp(.32f,.74f+width*.018f,inside)+(metal?.54f:0.f);
    room.brightness=std::lerp(.32f,metal?.82f:.62f,inside);
    room.wet=std::lerp(.145f,metal?.64f:.55f,inside);
    return room;
}

struct Emitter {
    V position{},velocity{};
    float gain=1,obstruction=0;
};
struct Path { float gain,cutoff,pitch; V local; };
inline Path path(Frame ear,V listenerVelocity,const Emitter& source){
    V v=source.position-ear.p;
    float d=length(v),mask=sat(source.obstruction);
    V dir=d>.001f?v/d:-ear.z;
    float closing=std::clamp(dot(listenerVelocity-source.velocity,dir),-50.f,50.f);
    return {source.gain*(1-.68f*mask)/(1+.084f*d+.0022f*d*d),
            std::lerp(18300.f/(1+.035f*d),1050.f,mask),
            speed/(speed-closing),{dot(dir,ear.x),dot(dir,ear.y),dot(dir,ear.z)}};
}
// A nonzero key follows the corresponding anchor. Dropping it fades the sound.
// A loop can be submitted every snapshot without restarting playback.
struct Source {
    std::span<const int16_t> pcm{};
    Emitter at{};
    float send=.3f,pitch=1;
    unsigned key=0,priority=1;
    bool loop=false;
};
struct Scene {
    Frame head{};
    V velocity{};
    Room room{};
    float timeScale=1;
    bool paused=false;
    unsigned epoch=0;
    struct Anchor { unsigned key; Emitter at; };
    std::array<Anchor,16> anchors{};
    std::array<Source,32> events{};
    unsigned count=0,size=0;
    void follow(unsigned id,Emitter e){if(id&&count<anchors.size())anchors[count++]={id,e};}
    bool play(Source s){
        if(s.pcm.size()<2||size==events.size())return false;
        events[size++]=s;return true;
    }
};

// Bilinear interpolation between 16 bearings and three elevation rings. Align
// the main impulses per ear before blending to preserve interaural delays.
inline void response(std::span<const Impulse> bank,V local,Impulse& out){
    if(bank.size()!=directions){
        out={};float pan=sat(.5f+.5f*local.x);
        out.l[0]=sqrtf(1-pan);out.r[0]=sqrtf(pan);return;
    }
    float yaw=atan2f(local.x,-local.z)*8/pi+16;
    int a=int(yaw)&15,b=(a+1)&15;
    float h=std::clamp(asinf(std::clamp(local.y,-1.f,1.f))/.64f,-1.f,1.f);
    int i[]={16+a,16+b,(h<0?0:32)+a,(h<0?0:32)+b};
    float t=yaw-floorf(yaw),v=fabsf(h);
    float weight[]={(1-t)*(1-v),t*(1-v),(1-t)*v,t*v};
    for(int ear=0;ear<2;ear++){
        float* dst=ear?out.r:out.l;
        std::fill_n(dst,taps,0.f);
        const float* src[4];int peak[4]{};float delay=0;
        for(int n=0;n<4;n++){
            src[n]=ear?bank[i[n]].r:bank[i[n]].l;
            if(weight[n]<.0001f)continue;
            for(int j=1;j<taps;j++)if(fabsf(src[n][j])>fabsf(src[n][peak[n]]))peak[n]=j;
            delay+=peak[n]*weight[n];
        }
        for(int n=0;n<4;n++)if(weight[n]>.0001f){
            float delta=peak[n]-delay;
            int k=int(floorf(delta));float f=delta-k;
            for(int j=std::max(0,-k-1);j<std::min(taps,taps-k);j++){
                int q=j+k;
                float x=q>=0?src[n][q]:0,y=q+1<taps?src[n][q+1]:0;
                dst[j]+=weight[n]*(x+(y-x)*f);
            }
        }
    }
}

// First-order reflections are scheduled into a stereo ring. Four decorrelated
// delays with an orthogonal feedback matrix diffuse the late field. The -60 dB
// decay setting is independent of the individual delay lengths.
class Reflections {
    static constexpr int capacity=9216;
    struct Line {float values[2600]{};float filter=0,feedback=0;int cursor=0;};
    std::array<Line,4> lines{};
    static constexpr int lengthOf[]={1301,1699,2063,2539};
    std::array<Stereo,capacity> ring{};
    struct Bounce {int offset=0;float l=0,r=0;};
    Bounce echo[6]{};
    int write=0;
    float wet=0,brightness=.5f;
public:
    void tune(const Room& room,Frame head){
        wet=std::clamp(room.wet,0.f,1.f);brightness=std::clamp(room.brightness,.05f,1.f);
        for(int j=0;j<4;j++)
            lines[j].feedback=powf(.001f,lengthOf[j]/(rate*std::clamp(room.decay,.1f,5.f)));
        for(int j=0;j<6;j++){
            auto w=room.walls[j];
            float side=sat(.5f+.49f*dot(head.x,w.direction));
            float d=std::clamp(w.metres,0.f,32.f);
            float k=sat(w.reflectance)*(.22f+.82f*wet)/(1+.12f*d);
            int delay=std::clamp(int(2*d*rate/speed),1,capacity-1);
            echo[j]={delay,k*sqrtf(1-side),k*sqrtf(side)};
        }
    }
    Stereo process(float x){
        auto out=ring[write];ring[write]={};
        if(x!=0&&wet>0)for(auto b:echo){
            auto& y=ring[(write+b.offset)%capacity];y.left+=x*b.l;y.right+=x*b.r;
        }
        write=(write+1)%capacity;
        float sum=0;
        for(auto& line:lines){
            line.filter+=brightness*(line.values[line.cursor]-line.filter);
            if(fabsf(line.filter)<1.e-12f)line.filter=0;
            sum+=line.filter*.5f;
        }
        float injection=x*wet*.51f+(out.left+out.right)*wet*.13f;
        for(int j=0;j<4;j++){
            auto& line=lines[j];
            line.values[line.cursor]=(sum-line.filter)*line.feedback+(j==1?-injection:injection);
            if(++line.cursor==lengthOf[j])line.cursor=0;
        }
        out.left+=.42f*(lines[0].filter-lines[1].filter+lines[2].filter);
        out.right+=.42f*(lines[3].filter+lines[1].filter+lines[0].filter);
        return out;
    }
};

// One owner thread. All buffers and filter tables supplied by the caller must
// remain valid until reset. Heap-allocate mixers, especially on small stacks.
class Mixer {
    struct Voice {
        Source source{};
        float cursor=0,low=0,gain=0,target=0,pitch=1,alpha=1;
        V direction{};
        bool retiring=false,change=false;
        Impulse kernel{},next{};
    };
    std::array<Voice,16> active{};
    Reflections room;
    float left[quantum+taps]{},right[quantum+taps]{};
    std::span<const Impulse> bank;
    unsigned epoch=0;
    bool paused=false;
    void start(const Source& s){
        if(s.pcm.size()<2)return;
        Voice* slot=nullptr;
        for(auto& voice:active){
            auto& current=voice.source;
            if(current.key&&current.key==s.key&&!voice.retiring){
                if(s.loop&&s.pcm.data()==current.pcm.data())return;
                voice.retiring=true;
            }
            if(!slot||current.pcm.empty()||
               (!slot->source.pcm.empty()&&(current.priority<slot->source.priority||
                (current.priority==slot->source.priority&&voice.gain<slot->gain))))slot=&voice;
        }
        if(slot&&!slot->source.pcm.empty()&&slot->source.priority>s.priority)return;
        if(slot){*slot={};slot->source=s;}
    }
    static void convolve(float* dst,const float* a,const float* b,float x,float blend){
        if(!b){
            for(int k=0;k<taps;k++)dst[k]+=x*a[k];
        }else{
            float u=x*(1-blend),v=x*blend;
            for(int k=0;k<taps;k++)dst[k]+=u*a[k]+v*b[k];
        }
    }
    void block(std::span<int16_t> out){
        int n=int(out.size()/2);
        float send[quantum]{};
        for(auto& v:active){
            auto& s=v.source;
            if(s.pcm.empty())continue;
            int end=int(s.pcm.size());
            for(int j=0;j<n;j++){
                int k=int(v.cursor);
                if(k>=end){
                    if(!s.loop){s={};break;}
                    v.cursor=fmodf(v.cursor,float(end));k=int(v.cursor);
                }
                float a=s.pcm[k],b=s.pcm[k+1<end?k+1:s.loop?0:k];
                float sample=(a+(b-a)*(v.cursor-k))/32768.f;
                v.cursor+=v.pitch;
                v.low+=(sample-v.low)*v.alpha;
                v.gain+=(v.target-v.gain)*(v.retiring?.015f:.006f);
                if(v.retiring&&v.gain<.0001f){s={};break;}
                float x=v.low*v.gain;
                if(x==0)continue;
                send[j]+=x*s.send;
                float t=float(j+1)/n;
                convolve(left+j,v.kernel.l,v.change?v.next.l:nullptr,x,t);
                convolve(right+j,v.kernel.r,v.change?v.next.r:nullptr,x,t);
            }
            if(v.change){v.kernel=v.next;v.change=false;}
        }
        auto encode=[](float x){
            // Linear at ordinary levels, soft knee on overlapping transients.
            float m=fabsf(x);
            if(m>.8f)x=copysignf(1-.04f/(m-.6f),x);
            return int16_t(x*32766.f);
        };
        for(int j=0;j<n;j++){
            Stereo tail=room.process(send[j]);
            out[2*j]=encode(left[j]+tail.left);
            out[2*j+1]=encode(right[j]+tail.right);
        }
        for(int j=0;j<taps;j++){left[j]=left[j+n];right[j]=right[j+n];}
        std::fill_n(left+taps,n,0.f);std::fill_n(right+taps,n,0.f);
    }
public:
    explicit Mixer(std::span<const Impulse> ir={}):bank(ir){}
    void reset(){
        for(auto& v:active)v={};
        room=Reflections{};
        std::fill_n(left,quantum+taps,0.f);std::fill_n(right,quantum+taps,0.f);
    }
    void update(const Scene& scene){
        if(scene.epoch!=epoch){epoch=scene.epoch;reset();}
        paused=scene.paused;
        if(paused)return;
        room.tune(scene.room,scene.head);
        for(unsigned j=0;j<scene.size;j++)start(scene.events[j]);
        for(auto& v:active){
            auto& s=v.source;
            if(s.pcm.empty())continue;
            if(s.key){
                bool found=false;
                for(unsigned j=0;j<scene.count;j++)if(scene.anchors[j].key==s.key){
                    s.at=scene.anchors[j].at;found=true;break;
                }
                if(!found)v.retiring=true;
            }
            if(v.retiring){v.target=0;continue;}
            Path p=path(scene.head,scene.velocity,s.at);
            v.target=std::clamp(p.gain,0.f,4.f);
            v.alpha=1-expf(-2*pi*p.cutoff/rate);
            v.pitch=std::clamp(s.pitch*p.pitch*scene.timeScale,.1f,3.f);
            if(v.cursor==0){
                response(bank,p.local,v.kernel);v.direction=p.local;
                v.gain=v.target;v.change=false;
            }else if(length(p.local-v.direction)>.006f){
                response(bank,p.local,v.next);v.direction=p.local;v.change=true;
            }
        }
    }
    void render(std::span<int16_t> stereo){
        if(paused||stereo.size()%2){std::fill(stereo.begin(),stereo.end(),0);return;}
        while(!stereo.empty()){
            size_t n=std::min(stereo.size(),size_t(quantum*2));
            block(stereo.first(n));stereo=stereo.subspan(n);
        }
    }
};
}
