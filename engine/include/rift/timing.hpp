// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"

// Non-blocking timestamp ring. Includes both eyes, the shared shadow pass and
// the optional spectator window. It excludes xrWaitFrame and the compositor.
struct Timing {
    struct Sample {
        ComPtr<ID3D11Query> range,start,stop;
        bool pending=false;
    } slot[12];
    int cursor=0;
    bool enabled=false,active=false;
    std::vector<double> times;
    void init(ID3D11Device*device){
        auto make=[&](D3D11_QUERY type,ComPtr<ID3D11Query> &q){
            D3D11_QUERY_DESC d{type,0};return SUCCEEDED(device->CreateQuery(&d,&q));
        };
        for(auto &s:slot)if(!make(D3D11_QUERY_TIMESTAMP_DISJOINT,s.range)
            || !make(D3D11_QUERY_TIMESTAMP,s.start)||!make(D3D11_QUERY_TIMESTAMP,s.stop))return;
        enabled=true;
    }
    void report(){
        if(times.empty())return;
        std::sort(times.begin(),times.end());
        auto p=[&](double fraction){return times[size_t(fraction*(times.size()-1))];};
        trace<<"GPU render time for "<<times.size()<<" frames: median "<<p(.5)<<" ms, p95 "<<p(.95)
             <<" ms. 100 Hz budget = 10 ms before streaming and compositor overhead."<<std::endl;
        times.clear();
    }
    void begin(ID3D11DeviceContext*c){
        if(!enabled)return;
        Sample &s=slot[cursor];
        if(s.pending){
            D3D11_QUERY_DATA_TIMESTAMP_DISJOINT range{};
            UINT64 a{},b{};
            auto ready=[&](ID3D11Query*q,auto &v){return c->GetData(q,&v,sizeof v,D3D11_ASYNC_GETDATA_DONOTFLUSH)==S_OK;};
            if(!ready(s.range.Get(),range)||!ready(s.start.Get(),a)||!ready(s.stop.Get(),b))return;
            s.pending=false;
            if(!range.Disjoint && range.Frequency && b>a){
                times.push_back(1000.*double(b-a)/double(range.Frequency));
                if(times.size()>=300)report();
            }
        }
        c->Begin(s.range.Get());c->End(s.start.Get());active=true;
    }
    void end(ID3D11DeviceContext*c){
        if(!active)return;
        Sample &s=slot[cursor];c->End(s.stop.Get());c->End(s.range.Get());
        s.pending=true;active=false;cursor=(cursor+1)%12;
    }
    ~Timing(){report();}
};
