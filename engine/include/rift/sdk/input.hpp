// SPDX-License-Identifier: MIT
#pragma once
#include "math.hpp"
#include <array>
#include <span>
#include <string_view>
#include <stdexcept>
namespace rift::sdk {
enum class Hand {left,right};
enum class Control {trigger,squeeze,stickClick,primary,secondary};
enum class Edge {held,pressed};
struct Action {
    std::string_view name;
    Hand hand;
    Control control;
    Edge edge=Edge::held;
};
inline constexpr size_t actionLimit=32;
struct ActionMap {
    std::span<const Action> buttons;
    void validate()const{
        if(buttons.size()>actionLimit)throw std::invalid_argument("Too many input actions");
        for(size_t i=0;i<buttons.size();++i){
            auto name=buttons[i].name;
            if(name.empty()||name.size()>=64||name.find_first_not_of("0123456789abcdefghijklmnopqrstuvwxyz_-")!=name.npos)
                throw std::invalid_argument("Invalid OpenXR action name");
            for(auto reserved:{"aim","offhand","strafe","turn","recoil","recenter","pause"})
                if(name==reserved)throw std::invalid_argument("Reserved OpenXR action name");
            if(unsigned(buttons[i].control)>unsigned(Control::secondary)||unsigned(buttons[i].hand)>1)
                throw std::invalid_argument("Invalid control");
            for(size_t j=0;j<i;++j)if(name==buttons[j].name)throw std::invalid_argument("Duplicate input action");
        }
    }
};
struct Buttons {
    std::array<bool,actionLimit> held{},pressed{};
    void sample(size_t i,bool down,bool changed){held.at(i)=down;pressed.at(i)=down&&changed;}
    bool get(ActionMap map,size_t id,unsigned step=0)const{
        if(id>=map.buttons.size())throw std::out_of_range("Unknown action");
        return map.buttons[id].edge==Edge::held?held[id]:step==0&&pressed[id];
    }
};
struct ControllerFrame {
    Frame head,right,left;
    Buttons buttons;
    float strafe=0,advance=0,turnX=0,turnY=0;
    bool offHand=false,tracked=false;
};
// The late sample cannot carry button events back into the simulation.
struct Poses {
    Frame head,right,left;
    explicit Poses(const ControllerFrame& in):head(in.head),right(in.right),left(in.left){}
};
struct Profile {
    const char *name,*trigger,*axis,*primary;
    bool sticks=false,touch=false;
    const char* path(Action a)const{
        switch(a.control){
        case Control::trigger:return trigger;
        case Control::squeeze:return sticks?"squeeze/value":"";
        case Control::stickClick:return sticks?"thumbstick/click":"";
        case Control::primary:return a.hand==Hand::right?primary:(touch?"x/click":"");
        case Control::secondary:return !touch?"":a.hand==Hand::left?"y/click":"b/click";
        }
        return "";
    }
};
inline constexpr Profile profiles[]={
    {"oculus/touch_controller","trigger/value","thumbstick","a/click",true,true},
    {"valve/index_controller","trigger/value","thumbstick","a/click",true},
    {"microsoft/motion_controller","trigger/value","thumbstick","squeeze/click"},
    {"htc/vive_controller","trigger/click","trackpad","squeeze/click"},
    {"khr/simple_controller","select/click","",""}
};
}
