// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
struct Pilot {
    Frame head,gun,left;
    bool offHand=false,recall=false,reflex=false,pull=false,smash=false,jet=false,dash=false,gesture=false;
    int mod=0;
    bool fire=false,guard=false,grab=false,swap=false,vr=false,tracked=true;
    float strafe=0,advance=0;
};
