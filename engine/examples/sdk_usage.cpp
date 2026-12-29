// SPDX-License-Identifier: MIT
// Compiled and executed by sdk-checks. No platform, vendor or game headers.
#include <sdk/sdk.hpp>
unsigned edgeCount(){
    using namespace rift::sdk;
    static constexpr Action actions[]={{"use",Hand::right,Control::primary,Edge::pressed}};
    ActionMap map{actions};
    map.validate();
    Buttons buttons;
    buttons.sample(0,true,true);
    unsigned count=0;
    simulate(Steps::divide(.010f),[]{return .2f;},[&](Phase phase,const Tick& tick){
        if(phase==Phase::controls && buttons.get(map,0,tick.index))++count;
    });
    return count;
}
