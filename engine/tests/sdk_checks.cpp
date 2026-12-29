// SPDX-License-Identifier: MIT
#include <sdk/sdk.hpp>
#include <iostream>
#include <set>
using namespace rift::sdk;
unsigned edgeCount();
int main(){
    int checks=0;
    auto check=[&](bool condition){if(!condition)throw std::runtime_error("SDK check "+std::to_string(checks+1));++checks;};
    auto reject=[&](auto fn,std::string_view reason){
        try{fn();}catch(const std::exception& e){check(std::string_view(e.what()).find(reason)!=reason.npos);return;}
        throw std::runtime_error("Expected "+std::string(reason));
    };
    check(edgeCount()==1);
    ControllerFrame frame;frame.buttons.sample(0,true,true);
    Poses shown(frame);shown.right.p.x=1;
    check(frame.right.p.x==0&&frame.buttons.pressed[0]);
    Action reserved[]={{"turn"}};
    reject([&]{ActionMap{reserved}.validate();},"Reserved");
    std::array<size_t,16> ids{};
    rift::jobs().run(ids.size(),[&](size_t i){ids[i]=i;});
    check(ids.back()==15);
    reject([]{rift::Jobs::Group group;rift::jobs().fork(group,[]{throw std::runtime_error("worker");});group.join();},"worker");
    rift::jobs().shutdown();
    Action bad[]={{"same"},{"same"}};
    reject([&]{ActionMap{bad}.validate();},"Duplicate");
    reject([]{Schedule({{"a","","",{"b"}},{"b","","",{"a"}}});},"a -> b -> a");
    reject([]{Schedule({{"a","","",{"missing"}}});},"missing");
    reject([]{Schedule({{"a"},{"a"}});},"Duplicate");
    std::string order;
    Schedule({{"c","","",{"b"}},{"b","","",{"a"}},{"a"}}).run([&](auto,const Node& n){order+=n.name;});
    check(order=="abc");
    auto steps=Steps::divide(.01f);
    check(steps.count==2&&steps.dt==.005f&&Steps::divide(.03f,120,true).count==0&&Steps::divide(1).count==12);
    Trace t;int phases=0;
    {Observe log(&t);simulate(steps,[]{return .25f;},[&](Phase p,const Tick& tick){
        check(int(p)==phases++%7&&tick.worldSeconds==tick.seconds*.25f);
    });}
    check(phases==14&&t.substeps==2&&!observer);
    Settings s;
    s.layer({{"r.targetHz","110"}},"preset");
    s.layer({{"r.targetHz","90"}},"user");
    s.commandLine(std::vector<std::wstring>{L"--serial",L"--target-hz=100",L"--set=r.upscaler=dlss-quality"});
    check(!s.requested.parallel&&s.requested.targetHz==100);
    reject([&]{s.layer({{"r.targetHz","80"},{"r.vrs","maybe"}},"live");},"boolean");
    reject([&]{s.set("r.targetHz","nan","user");},"Invalid");
    reject([&]{s.set("r.targetHz","20","user");},"range");
    reject([&]{s.set("r.typo","true","user");},"Unknown");
    check(s.requested.targetHz==100);
    Capabilities caps{true,true,true,true,true,false,false,true,"D3D12"};
    s.resolve(caps);
    check(s.effective.upscaler=="off"&&s.requested.upscaler!="off"&&s.effective.vrs);
    check(s.capabilities().find("provider-unavailable")!=std::string::npos);
    caps.dlss=true;s.resolve(caps);
    check(!s.effective.vrs&&!s.effective.adaptive&&s.effective.upscaler=="dlss-quality");
    auto next=s;next.layer({{"r.targetHz","90"}},"live");s.commit(next);
    check(s.effective.targetHz==90&&!s.effective.vrs);
    next.layer({{"jobs.parallel","true"},{"r.targetHz","80"}},"user");
    reject([&]{s.commit(next);},"restart");
    check(s.effective.targetHz==90);
    Asset<int> a;a.replace([]{return 2;});auto held=a.snapshot();a.replace([]{return 3;});
    reject([&]{a.replace([]()->int{throw std::runtime_error("decode");});},"decode");
    check(*held==2&&*a.snapshot()==3&&a.generation()==2);
    std::set<std::string> keys;
    for(auto& d:variables()){
        check(keys.insert(d.name).second&&configurationSchema().find(d.name)!=std::string::npos);
    }
    auto file=std::filesystem::path("settings-test.ini");
    std::ofstream(file)<<"r.ao=false\n";
    Config config;config.live=file;
    Watch watch;watch.bind({file});
    check(!config.read().requested.ao&&!watch.changed());
    std::ofstream(file)<<"jobs.parallel=false\n";
    check(!watch.changed()&&watch.changed()&&!watch.changed());
    reject([&]{config.read();},"Startup-only");
    std::ofstream(file)<<"r.vrs=false\nr.vrs=true\n";
    reject([&]{config.read();},"duplicate");
    std::filesystem::remove(file);
    std::cout<<"PASS "<<checks<<" SDK checks\n";
}
