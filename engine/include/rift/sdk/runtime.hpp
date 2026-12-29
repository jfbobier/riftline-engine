// SPDX-License-Identifier: MIT
#pragma once
#include "input.hpp"
#include "physics.hpp"
#include <chrono>
#include <filesystem>
#include <fstream>
#include <functional>
#include <optional>
#include <sstream>
#include <utility>

namespace rift::sdk {
inline constexpr std::string_view version="1.2.0";
inline constexpr int schemaVersion=1;

// Value components keep existing arrays dense and copyable for job inputs.
template<class... Parts> struct Entity : Parts... {
    template<class Part> Part& get(){return static_cast<Part&>(*this);}
    template<class Part> const Part& get()const{return static_cast<const Part&>(*this);}
};

struct WorldServices {
    std::shared_ptr<kinetics::Routes> routes;
    std::shared_ptr<kinetics::World> physics;
    void clearWorld(){physics.reset();routes.reset();}
};
struct Steps {
    float elapsed,dt;
    unsigned count;
    static Steps divide(float seconds,int maxStepHz=120,bool paused=false){
        if(paused)return {0,0,0};
        if(!std::isfinite(seconds)||maxStepHz<1||maxStepHz>1000)throw std::invalid_argument("Invalid step interval");
        float dt=std::clamp(seconds,0.f,.1f);
        unsigned n=std::max(1u,unsigned(std::ceil(dt*maxStepHz)));
        return {dt,dt/n,n};
    }
};
struct Tick {
    unsigned index;
    float seconds,worldSeconds;
    bool first()const{return index==0;}
};
struct Cadence {
    float remaining=0;
    bool due(float dt,float hz){
        if(!(hz>0)||!std::isfinite(hz))throw std::invalid_argument("Invalid cadence");
        remaining-=dt;
        if(remaining>0)return false;
        remaining=1.f/hz;
        return true;
    }
};

// Register once. Dependencies are validated before a frame can run.
// The owning thread invokes each callback. A callback can dispatch work to
// the worker pool, provided a later node explicitly joins before consumption.
struct Node {
    std::string name,clock,owner;
    std::vector<std::string> after;
};
class Schedule {
    std::vector<Node> nodes;
    std::vector<size_t> order;
public:
    explicit Schedule(std::vector<Node> spec):nodes(std::move(spec)){
        std::vector<int> state(nodes.size());
        std::vector<size_t> stack;
        auto visit=[&](auto&& self,size_t i)->void{
            if(state[i]==2)return;
            if(state[i]==1){
                std::string cycle;
                for(auto j:stack)cycle+=nodes[j].name+" -> ";
                throw std::invalid_argument("Cycle "+cycle+nodes[i].name);
            }
            state[i]=1;stack.push_back(i);
            for(auto& d:nodes[i].after){
                size_t j=0;
                while(j<nodes.size()&&nodes[j].name!=d)++j;
                if(j==nodes.size())throw std::invalid_argument(nodes[i].name+" requires missing "+d);
                self(self,j);
            }
            stack.pop_back();state[i]=2;order.push_back(i);
        };
        for(size_t i=0;i<nodes.size();++i){
            if(nodes[i].name.empty())throw std::invalid_argument("Empty system name");
            for(size_t j=0;j<i;++j)if(nodes[i].name==nodes[j].name)
                throw std::invalid_argument("Duplicate system "+nodes[i].name);
            visit(visit,i);
        }
    }
    template<class Fn> void run(Fn&& fn)const{for(auto id:order)fn(id,nodes[id]);}
};
enum class Phase : size_t {prepare,physics,bookkeeping,join,controls,actors,effects};
inline const Schedule& simulation(){
    static const Schedule graph({
        {"prepare","simulation","game",{}},
        {"physics","world","worker",{"prepare"}},
        {"bookkeeping","simulation","game",{"prepare"}},
        {"join","simulation","game",{"physics","bookkeeping"}},
        {"controls","simulation","game",{"join"}},
        {"actors","world","game",{"controls"}},
        {"effects","world","game",{"actors"}}
    });
    return graph;
}
enum class Stage : size_t {input,simulation,prepare,latePose,geometry,composite,present,audio,count};
inline const Schedule& presentation(){
    static const Schedule graph({
        {"input","frame","main",{}},
        {"simulation","substeps","main",{"input"}},
        {"renderPrepare","frame","main",{"simulation"}},
        {"latePose","OpenXR","main",{"renderPrepare"}},
        {"geometry","stereo pair or view","main",{"latePose"}},
        {"composite","view","main",{"geometry"}},
        {"present","frame","main",{"composite"}},
        {"audio","frame","main",{"present"}}
    });
    return graph;
}
struct Trace {
    using Clock=std::chrono::steady_clock;
    static constexpr size_t stages=size_t(Stage::count);
    std::array<double,stages+7> ms{};
    std::ofstream csv;
    unsigned substeps=0;
    Clock::time_point start{};
    void open(const std::filesystem::path& path){
        csv.open(path);if(!csv)throw std::runtime_error("Cannot write CPU trace");
        csv<<"frame,wall_ms,substeps";
        auto header=[&](size_t,const Node& node){csv<<','<<node.name<<"_ms";};
        presentation().run(header);simulation().run(header);
        csv<<'\n';
    }
    void begin(){ms.fill(0);substeps=0;start=Clock::now();}
    void end(unsigned frame){
        auto wall=std::chrono::duration<double,std::milli>(Clock::now()-start).count();
        csv<<frame<<','<<wall<<','<<substeps;
        for(auto t:ms)csv<<','<<t;
        csv<<'\n';
    }
};
// Scoped thread-local observer. Disabled paths never read the CPU clock.
inline thread_local Trace* observer=nullptr;
struct Observe {
    Trace* previous=observer;
    explicit Observe(Trace* t){observer=t;}
    Observe(const Observe&)=delete;
    ~Observe(){observer=previous;}
};
struct Span {
    double* meter=nullptr;
    Trace::Clock::time_point start{};
    explicit Span(Stage id):Span(size_t(id)){}
    explicit Span(size_t id){if(observer){meter=&observer->ms.at(id);start=Trace::Clock::now();}}
    Span(const Span&)=delete;
    ~Span(){if(meter)*meter+=std::chrono::duration<double,std::milli>(Trace::Clock::now()-start).count();}
};
template<class Pace,class Fn> void simulate(Steps steps,Pace&& pace,Fn&& fn){
    auto& graph=simulation();
    if(observer)observer->substeps+=steps.count;
    for(unsigned i=0;i<steps.count;++i){
        Tick tick{i,steps.dt,steps.dt*pace()};
        graph.run([&](size_t id,const Node&){
            Span sample(Trace::stages+id);
            fn(Phase(id),tick);
        });
    }
}

// Poll at a main-thread frame boundary. Require a stable timestamp and size
// twice, including atomic replacements, before parsing an edited asset.
class Watch {
    using Stamp=std::pair<std::filesystem::file_time_type,uintmax_t>;
    std::vector<std::filesystem::path> paths;
    std::vector<Stamp> current,pending;
    std::vector<Stamp> read()const{
        std::vector<Stamp> stamp;
        for(auto& path:paths){
            std::error_code ec;
            auto time=std::filesystem::last_write_time(path,ec);
            auto size=std::filesystem::file_size(path,ec);
            stamp.emplace_back(time,size);
        }
        return stamp;
    }
public:
    void bind(std::vector<std::filesystem::path> files){paths=std::move(files);current=read();pending.clear();}
    bool changed(){
        if(paths.empty())return false;
        auto next=read();
        if(next==current){pending.clear();return false;}
        if(next!=pending){pending=std::move(next);return false;}
        current=std::move(next);pending.clear();return true;
    }
};
template<class T> class Asset {
    std::shared_ptr<const T> value;
    uint64_t revision=0;
public:
    std::shared_ptr<const T> snapshot()const{return value;}
    uint64_t generation()const{return revision;}
    template<class Make> void replace(Make&& make){
        auto next=std::make_shared<const T>(make());
        value=std::move(next);++revision;
    }
};
}
