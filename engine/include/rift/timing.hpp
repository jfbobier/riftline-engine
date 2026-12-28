// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "budget.hpp"

// Non-blocking timestamp ring. Includes both eyes, the shared shadow pass and
// the optional spectator window. It excludes xrWaitFrame and the compositor.
struct Timing {
    Timing()=default;
    Timing(Timing&&)=default;
    Timing& operator=(Timing&&)=default;
    rift::FrameBudget budget;
    bool profile=false;
    unsigned serial=0;
    std::ofstream log;
    std::vector<double> times;
    void sample(double ms,unsigned number){
        if(ms<=0)return;
        if(profile){
            if(!log.is_open()){log.open("GpuTimes.csv");log<<"frame,gpu_ms\n";}
            log<<number<<","<<ms<<'\n';
        }
        budget.sample(ms);times.push_back(ms);
        if(times.size()>=300)report();
    }
#ifndef RIFT_NATIVE12
    struct Sample {
        ComPtr<ID3D11Query> range,start,stop;
        bool pending=false;unsigned number=0;
    } slot[12];
    int cursor=0;
    bool enabled=false,active=false;
    void init(ID3D11Device*device){
        auto make=[&](D3D11_QUERY type,ComPtr<ID3D11Query> &q){
            D3D11_QUERY_DESC d{type,0};return SUCCEEDED(device->CreateQuery(&d,&q));
        };
        for(auto &s:slot)if(!make(D3D11_QUERY_TIMESTAMP_DISJOINT,s.range)
            || !make(D3D11_QUERY_TIMESTAMP,s.start)||!make(D3D11_QUERY_TIMESTAMP,s.stop))return;
        enabled=true;
    }
#else
    void init(gpu::Device*){}
#endif
    void report(){
        if(times.empty())return;
        std::sort(times.begin(),times.end());
        auto p=[&](double fraction){return times[size_t(fraction*(times.size()-1))];};
        trace<<"GPU render time for "<<times.size()<<" frames: median "<<p(.5)<<" ms, p95 "<<p(.95)
             <<" ms. 100 Hz budget = 10 ms before streaming and compositor overhead."<<std::endl;
        times.clear();
    }
#ifdef RIFT_NATIVE12
    void begin(gpu::DeviceContext*c){sample(c->startFrame(),serial>=3?serial-3:0);++serial;}
    void end(gpu::DeviceContext*c){c->endFrame();}
#else
    void begin(ID3D11DeviceContext*c){
        if(!enabled)return;
        unsigned number=serial++;
        Sample &s=slot[cursor];
        if(s.pending){
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT range{};
            UINT64 a{},b{};
            auto ready=[&](ID3D11Query*q,auto &v){return c->GetData(q,&v,sizeof v,D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK;};
            if(!ready(s.range.Get(),range)||!ready(s.start.Get(),a)||!ready(s.stop.Get(),b))return;
            s.pending=false;
            if(!range.Disjoint && range.Frequency && b>a){
                sample(1000.*double(b-a)/double(range.Frequency),s.number);
            }
        }
        s.number=number;c->Begin(s.range.Get());c->End(s.start.Get());active=true;
    }
    void end(ID3D11DeviceContext*c){
        if(!active)return;
        Sample &s=slot[cursor];c->End(s.stop.Get());c->End(s.range.Get());
        s.pending=true;active=false;cursor=(cursor+1)%12;
    }
#endif
    ~Timing(){report();}
};
