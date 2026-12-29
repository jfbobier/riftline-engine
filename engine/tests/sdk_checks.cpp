// SPDX-License-Identifier: MIT
#include <sdk/sdk.hpp>
#include <iostream>
#include <set>
using namespace rift::sdk;
unsigned edgeCount();
int main(){
    int checks=0;
    auto check=[&](bool condition){if(!condition){std::cerr<<"Failed SDK check "<<checks+1<<std::endl;throw std::runtime_error("SDK check "+std::to_string(checks+1));}++checks;};
    auto reject=[&](auto fn,std::string_view reason){
        try{fn();}catch(const std::exception& e){check(std::string_view(e.what()).find(reason)!=reason.npos);return;}
        throw std::runtime_error("Expected "+std::string(reason));
    };
    check(edgeCount()==1);
    {
        namespace ac=acoustics;
        Frame head{};
        ac::Emitter source{X*5,-X*16};
        auto near=ac::path(head,{},source);
        check(near.local.x>.99f&&near.pitch>1.04f);
        source.velocity=X*16;source.obstruction=1;
        auto far=ac::path(head.rotateY(pi),{},source);
        check(far.pitch<.96f&&far.local.x<-.99f&&far.cutoff<1200&&far.gain<near.gain*.4f);
        auto sky=ac::probe({},[](V,V,float d){return d;});
        auto box=ac::probe({},[](V,V,float){return 3.f;});
        auto roof=ac::probe({},[](V,V axis,float d){return axis.y>0?3.f:d;});
        check(box.decay>sky.decay*2&&box.wet>sky.wet*2&&roof.wet==sky.wet);
        auto airless=ac::probe({},[](V,V,float){return 1.f;},ac::Medium::Vacuum);
        check(airless.wet==0);
        std::vector<ac::Impulse> bank(48);
        bank[16].l[9]=1;bank[17].l[11]=1;
        ac::Impulse filter;
        ac::response(bank,{sinf(pi/16),0,-cosf(pi/16)},filter);
        check(filter.l[10]>.98f);
        auto mixer=std::make_unique<ac::Mixer>();
        ac::Scene scene;scene.room=box;
        std::array<int16_t,16> click{24000};
        scene.play({click,{X},1});
        mixer->update(scene);
        std::vector<int16_t> out((ac::rate+12)*2);
        mixer->render(out);
        auto energy=[&](int from,int to){
            double power=0;
            for(int i=from*2;i<to*2;i++)power+=double(out[i])*out[i];
            return power;
        };
        int delay=int(6.f*ac::rate/ac::speed);
        check(out[0]==0&&out[1]>10000&&energy(32,delay)==0);
        check(energy(delay,delay+16)>100000&&energy(4000,9000)>1000);
        check(energy(4000,9000)>energy(21000,26000)*20);
        scene.epoch++;scene.room=airless;mixer->update(scene);mixer->render(out);
        check(energy(32,ac::rate)==0);
        scene={};scene.room=airless;
        scene.follow(7,{X});scene.play({click,{},0,1,7,1,true});
        mixer->update(scene);mixer->render(out);check(out[1]>10000);
        scene.size=0;scene.paused=true;mixer->update(scene);mixer->render(out);
        check(energy(0,ac::rate)==0);
        scene.paused=false;scene.anchors[0].at.position=-X;
        mixer->update(scene);mixer->render(out);
        check(out[1024]>10000&&out[1025]==0);
        scene.count=0;mixer->update(scene);mixer->render(out);
        check(energy(3000,ac::rate)==0);
        Settings audio;audio.set("audio.echo","false","cli");check(!audio.requested.echo);
    }

    {
        using namespace ambient;
        Lane path{{0,0,0},{8,0,0},{0,2,0},4,10,0};
        auto mid=path.sample(2);
        check(length(mid.position-V{4,2,0})<1e-5f&&length(mid.velocity-X*2)<1e-5f);
        check(path.sample(6).weight==0&&length(path.sample(12).position-mid.position)<1e-5f);
        check(phase(-1,4)==.75f&&window(.5f,0,.2f,.7f,1)==1);
        int rays=0;
        auto clear=[&](V,V){++rays;return true;};
        check(!perceives({},X,-X*3,4,0,clear)&&!perceives({},X,X*8,4,0,clear)&&!rays);
        check(perceives({},X,X*3,4,0,clear)&&rays==1);
        check(!perceives({},X,X*3,4,0,[](V,V){return false;}));
        Witness w;
        check(w.notice(X,.25f,1)&&!w.notice(Y,.85f,1));
        w.step(0,1);check(w.delay==.25f&&w.fear==0);
        w.step(.375f,1,4);check(w.state==Activity::Escape&&w.travel==.5f);
        w.step(.25f,1,4);check(w.state==Activity::Shelter&&w.travel==1);
        check(!w.notice(X,.1f,2));w.step(.5f,1);check(w.state==Activity::Shelter);
        w.step(1.51f,1);w.step(.25f,1,4,1);
        check(w.state==Activity::Return&&w.travel==.75f&&w.notice(X,.1f,1));
        w.step(.3f,1);check(w.state==Activity::Shelter);
        for(int i=0;i<90;i++)w.step(.05f,1);
        check(w.state==Activity::Work&&w.travel==0&&w.fear==0);
        for(int i=0;i<120;i++) {
            auto c=conditions(i*.3f,2);
            if(c.rain<.43f||c.rain>1.001f)throw std::runtime_error("Weather out of range");
        }
        Settings setup;setup.set("world.activity","false","cli");check(!setup.requested.activity);
    }
    {
        Settings features;features.set("r.ultra","true","cli");
        Capabilities host;host.known=host.native12=true;
        features.resolve(host);check(!features.effective.ultra);
        host.inlineRays=true;features.resolve(host);check(features.effective.ultra);
        features.set("r.low","true","cli");features.resolve(host);
        check(!features.effective.ultra&&!features.effective.reflected);
        Fabric sheet;sheet.reset({},X,-Y,6,7);
        sheet.impulse(-Y,Z*2,.45f);
        for(int n=0;n<18;n++)sheet.advance(.012f,-Y*9,Z,4,[](V p){return p;});
        check(length(sheet.nodes[0].p)==0&&sheet.nodes[36].p.z>.02f);
        check(std::abs(length(sheet.nodes[36].p-sheet.nodes[30].p)-1/6.f)<.03f);
        RecoilPose response;response.hit({.35f,-.5f,0},Z*3);response.advance(.04f);
        check(length(response.angle)>.02f&&response.leg>0);
        for(int n=0;n<90;n++)response.advance(.02f);
        check(length(response.angle)<.01f&&response.leg<.01f);
        auto scene=kinetics::makeWorld({},false);scene->gravity({});
        auto id=scene->prop({0,2,0},{.25f,.25f,.25f},2);
        scene->kick(id,{0,2.06f,0},X*2);
        kinetics::PropPose pose;
        for(int n=0;n<45;++n)scene->step(1/90.f);
        check(scene->pose(id,pose)&&pose.pose.p.x>.9f&&std::abs(pose.pose.p.y-2)<.001f);
        scene->gravity(-Y*9.81f);scene->step(.08f);check(scene->pose(id,pose)&&pose.velocity.y<-.5f);
        auto press=scene->prop({4,1,0},{.4f,.2f,.3f},2,true);
        scene->drive(press,{4,.7f,0},1.f/90);scene->step(1.f/90);
        check(scene->pose(press,pose)&&std::abs(pose.pose.p.y-.7f)<.01f);
        scene->retire(id);check(!scene->pose(id,pose));
    }
    {
        using namespace tactics;
        Behaviour guard;
        check(guard.update(.1f,false,false,false,true)&&guard.current==Activity::patrol);
        check(guard.update(.1f,false,true,true,true)&&guard.current==Activity::engage);
        float ready=.05f;
        check(guard.windup(ready,.7f)&&ready==.7f&&!guard.windup(ready,.7f));
        check(guard.update(.1f,true,true,true,true)&&!guard.aiming&&!guard.windup(ready,.7f));
        check(guard.update(.1f,false,false,true,true)&&guard.current==Activity::investigate);
        Contact contact;
        Member team[3]{};Order orders[3]{};
        team[0].point={0,0,8};team[1].point={-2,0,8};team[2].point={2,0,8};
        team[0].sees=true;
        coordinate(contact,team,orders);check(orders[0].task==Task::hold);
        contact.see({});contact.elapse(.1f);contact.see({.1f,0,0});
        coordinate(contact,team,orders);
        check(orders[0].task==Task::support&&orders[1].task==Task::flankLeft&&orders[2].task==Task::flankRight);
        team[1].health=.1f;coordinate(contact,team,orders);check(orders[1].task==Task::withdraw);
        team[0].sees=false;contact.elapse(.1f);contact.hear(X*9);
        coordinate(contact,team,orders);
        check(orders[0].task==Task::search&&orders[0].goal.x<.2f);
        contact.elapse(6);check(!contact.known());contact.hear(Z);check(contact.known()&&!contact.visual);
        check(obstructs({},Z*9,Z*4,.3f)&&!obstructs({},Z*9,Z*10,.3f));
        Cover cover;cover.consider(X,{},Z,false,true);check(!cover);
        cover.consider(Z*2,{},Z,true,true);check(cover&&cover.position.z==2);
    }
    {
        flight::Body b;flight::Input in;
        bool touching=false;
        auto step=[&]{return b.step(.01f,in,{},[&](size_t,V){return touching;},[](V p){return p.x<=0;});};
        in.hands[0]={{},-Z,true,false,true};
        check(step().z<0);
        in.hands[0].thrust=false;float speed=b.velocity.z;
        check(step().z<0&&b.velocity.z==speed);
        in.boost=true;step();check(b.boosted);step();check(!b.boosted);
        in.hands[0].grip=true;step();check(!b.held());
        touching=true;step();check(b.held()&&length(b.velocity)==0);
        in.hands[0].local.x=.03f;check(step().x<-.02f);
        in.hands[0].tracked=false;step();check(!b.held());
        b.velocity={2,0,-1};auto moved=step();check(moved.x==0&&moved.z<0&&b.velocity.x==0);
        in.hands[1]={{},Y,true,false,true};check(step().y>0);
        b.stop();check(!b.held()&&length(b.velocity)==0);
    }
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
