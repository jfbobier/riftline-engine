// SPDX-License-Identifier: MIT
// A device-free client. The same controller sample feeds every substep in a frame.
#include <sdk/sdk.hpp>
#include <iostream>

int main(){
    using namespace rift::sdk;
    static constexpr Action bindings[]={
        {"pulse",Hand::right,Control::trigger,Edge::pressed},
        {"move",Hand::left,Control::squeeze,Edge::held}
    };
    const ActionMap actions{bindings};
    actions.validate();
    ControllerFrame input{};
    unsigned pulses=0,steps=0;
    V position{};
    auto frame=[&](bool down,bool changed,bool paused){
        input.buttons.sample(0,down,changed);
        input.buttons.sample(1,true,false);
        simulate(Steps::divide(.010f,120,paused),[]{return .5f;},[&](Phase phase,const Tick& tick){
            if(phase!=Phase::controls)return;
            ++steps;
            if(input.buttons.get(actions,0,tick.index))++pulses;
            if(input.buttons.get(actions,1,tick.index))
                position+=(-input.head.z)*(2.f*tick.worldSeconds);
        });
    };
    frame(true,true,false);    // Press and move.
    frame(true,false,false);   // Hold and move.
    frame(true,false,true);    // Pause.
    frame(false,true,false);   // Release and move.
    frame(true,true,false);    // Press again and move.

    bool ok=pulses==2&&steps==8&&length(position+Z*.04f)<.00001f;
    std::cout<<"{\"ok\":"<<(ok?"true":"false")<<",\"pulses\":"<<pulses
             <<",\"steps\":"<<steps<<",\"zMetres\":"<<position.z<<"}\n";
    return ok?0:1;
}
