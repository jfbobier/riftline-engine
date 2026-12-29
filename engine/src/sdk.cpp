// SPDX-License-Identifier: MIT
#include "sdk/sdk.hpp"
#include <charconv>
#include <iomanip>
#include <set>
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
namespace rift::sdk {
using std::string;
using std::string_view;
std::span<const Setting> variables(){
    static constexpr Setting defs[]={
        {"jobs.parallel",&Options::parallel,false,"Dispatch scheduled work to worker threads",0,1,"","","--serial"},
        {"physics.maxStepHz",&Options::maxStepHz,false,"Subdivide to at most one over this rate",60,240,"Hz"},
        {"ai.decisionHz",&Options::decisionHz,true,"NPC decision rate, zero preserves authored timing",0,30,"Hz"},
        {"ai.distantHz",&Options::distantHz,true,"Decision rate beyond 18 metres, zero inherits",0,15,"Hz"},
        {"ai.steerHz",&Options::steerHz,true,"Crowd steering rate",1,60,"Hz"},
        {"r.ultra",&Options::ultra,false,"Hardware ray queries for static shadows, reflection misses and bounce",0,1,"","--rtx-ultra","","D3D12 DXR 1.1 and Shader Model 6.5"},
        {"r.dynamicGI",&Options::gi,false,"Progressive diffuse light probes",0,1,"","","--no-dynamic-gi"},
        {"r.ssr",&Options::reflected,false,"View-space reflection refinement on high presets",0,1,"","","--no-ssr"},
        {"r.volumes",&Options::volumes,false,"Local scattering in fog volumes",0,1,"","","--no-volumes"},
        {"world.activity",&Options::activity,false,"Background actors, traffic and environmental motion",0,1,"","","--no-activity"},
        {"physics.fabric",&Options::cloth,false,"Simulate nearby flexible surfaces",0,1,"","","--no-fabric"},
        {"r.low",&Options::low,false,"Use laptop render resources",0,1,"","--low"},
        {"r.scale",&Options::scale,false,"Output size relative to recommended OpenXR dimensions",.25,1.4,"ratio","--scale=","","OpenXR"},
        {"r.targetHz",&Options::targetHz,true,"Adaptive renderer target, leaves 10 percent headroom",45,180,"Hz","--target-hz="},
        {"r.adaptive",&Options::adaptive,true,"Adjust internal resolution based on GPU timestamps",0,1,"","--adaptive","--fixed"},
        {"r.shadows.cache",&Options::shadowCache,true,"Reuse stationary shadow layers",0,1,"","","--no-shadow-cache"},
        {"r.shadows.cascades",&Options::cascades,false,"Sun shadow splits, zero selects the preset",0,3,"layers","--one-shadow"},
        {"r.reflections.quality",&Options::reflectionQuality,false,"Probe resolution, 0 preset, 1 low, 2 high",0,2,"level"},
        {"r.culling",&Options::culling,false,"GPU meshlet and skin visibility",0,1,"","","--no-culling"},
        {"r.hlod",&Options::hlod,true,"Simplify projected meshlets at distance",0,1,"","","--no-hlod","r.culling"},
        {"r.upscaler",&Options::upscaler,false,"off or dlss-quality",0,0,"","--dlss-quality","","NVIDIA DLSS SR and native D3D12"},
        {"r.vrs",&Options::vrs,true,"Fixed peripheral shading",0,1,"","--vrs","--no-vrs","D3D12 Tier 2 VRS"},
        {"r.asyncCompute",&Options::asyncCompute,false,"Compute queue for weather",0,1,"","","--no-async","native D3D12"},
        {"r.weather",&Options::weather,false,"Simulate rain and sparks",0,1,"","","--no-weather"},
        {"r.ao",&Options::ao,true,"Horizon ambient occlusion",0,1,"","","--no-ao"},
        {"r.area",&Options::area,false,"Rectangular area lights",0,1,"","","--no-area"},
        {"r.ggx",&Options::ggx,false,"GGX reflection filtering",0,1,"","","--no-ggx"},
        {"r.sky",&Options::sky,false,"Atmospheric scattering",0,1,"","","--no-atmosphere"},
        {"xr.stereoInstancing",&Options::stereo,false,"Render both eye layers in a draw",0,1,"","","--dual-pass","array indexing"},
        {"xr.latePose",&Options::latePose,true,"Refresh head and aim transforms before rendering",0,1,"","","--no-late","OpenXR"},
        {"audio.echo",&Options::echo,true,"Scene reflections and room decay",0,1,"","","--no-echo"},
        {"audio.marketVoices",&Options::marketVoices,true,"Local ambient conversations and warnings",0,1,"","","--no-market-voices"},
        {"audio.music",&Options::music,false,"Play adaptive score",0,1,"","","--no-music"},
        {"audio.voices",&Options::voices,true,"Play spoken reactions",0,1,"","","--no-barks"}
    };
    return defs;
}
string utf8(std::wstring_view v){
    int n=WideCharToMultiByte(CP_UTF8,0,v.data(),int(v.size()),nullptr,0,nullptr,nullptr);
    string out(n,0);if(n)WideCharToMultiByte(CP_UTF8,0,v.data(),int(v.size()),out.data(),n,nullptr,nullptr);
    return out;
}
string quote(string_view value){
    std::ostringstream s;s<<'"';
    for(unsigned char c:value){
        if(c=='"'||c=='\\')s<<'\\'<<c;
        else if(c<32)s<<"\\u00"<<std::hex<<std::setw(2)<<std::setfill('0')<<unsigned(c);
        else s<<c;
    }
    s<<'"';return s.str();
}
static string trim(string_view v){
    auto first=v.find_first_not_of(" \t\r\n");
    return first==v.npos?string():string(v.substr(first,v.find_last_not_of(" \t\r\n")-first+1));
}
static auto pairOf(string_view s){
    auto pos=s.find('=');
    if(pos==s.npos)throw std::invalid_argument("Expected name=value");
    return std::pair{trim(s.substr(0,pos)),trim(s.substr(pos+1))};
}
Pairs readIni(const std::filesystem::path& file){
    std::ifstream in(file);
    if(!in)throw std::runtime_error("Cannot open "+file.string());
    Pairs result;std::set<string> names;int line=0;
    for(string s;std::getline(in,s);){
        ++line;
        if(line==1&&s.starts_with("\xef\xbb\xbf"))s.erase(0,3);
        s=trim(s);
        if(s.empty()||s.front()=='#'||s.front()==';')continue;
        try{
            auto p=pairOf(s);
            if(p.first.empty()||p.second.empty()||!names.insert(p.first).second)
                throw std::invalid_argument("Empty or duplicate setting "+p.first);
            result.push_back(std::move(p));
        }catch(const std::exception& e){throw std::invalid_argument(file.string()+" line "+std::to_string(line)+" "+e.what());}
    }
    if(in.bad())throw std::runtime_error("Read failed "+file.string());
    return result;
}
float number(string_view text,double lo,double hi){
    double x=0;auto end=text.data()+text.size();
    auto result=std::from_chars(text.data(),end,x);
    if(result.ec!=std::errc{}||result.ptr!=end||!std::isfinite(x)||x<lo||x>hi)
        throw std::invalid_argument("Invalid number or outside allowed range "+string(text));
    return float(x);
}
string Setting::value(const Options& o)const{
    return std::visit([&](auto fieldPtr)->string{
        const auto& v=o.*fieldPtr;
        using T=std::remove_cvref_t<decltype(v)>;
        if constexpr(std::is_same_v<T,bool>)return v?"true":"false";
        else if constexpr(std::is_same_v<T,string>)return quote(v);
        else {std::ostringstream out;out<<std::setprecision(9)<<v;return out.str();}
    },field);
}
void Setting::assign(Options& o,string_view text)const{
    std::visit([&](auto ptr){
        auto& v=o.*ptr;
        using T=std::remove_cvref_t<decltype(v)>;
        if constexpr(std::is_same_v<T,bool>){
            if(text=="true"||text=="1")v=true;
            else if(text=="false"||text=="0")v=false;
            else throw std::invalid_argument("Expected boolean");
        }else if constexpr(std::is_same_v<T,string>){
            if(text!="off"&&text!="dlss-quality")throw std::invalid_argument("Expected off or dlss-quality");
            v=text;
        }else if constexpr(std::is_same_v<T,int>){
            int i=0;auto end=text.data()+text.size();auto r=std::from_chars(text.data(),end,i);
            if(r.ec!=std::errc{}||r.ptr!=end||i<lo||i>hi)throw std::invalid_argument("Invalid integer or outside range");
            v=i;
        }else v=number(text,lo,hi);
    },field);
}
void Settings::set(string_view key,string_view value,string source){
    for(auto& d:variables())if(d.name==key){
        try{d.assign(requested,value);}
        catch(const std::exception& e){throw std::invalid_argument(string(key)+" "+e.what());}
        sources[d.name]=std::move(source);effective=requested;return;
    }
    throw std::invalid_argument("Unknown setting "+string(key));
}
void Settings::layer(const Pairs& pairs,string source){
    auto next=*this;
    for(auto& [k,v]:pairs)next.set(k,v,source);
    *this=std::move(next);
}
void Settings::commandLine(std::span<const std::wstring> args){
    for(auto& w:args){
        string arg=utf8(w);
        if(arg=="--native"){set("r.scale","1","command-line");continue;}
        if(arg.starts_with("--set=")){
            auto [name,v]=pairOf(string_view(arg).substr(6));set(name,v,"command-line");continue;
        }
        for(auto& d:variables()){
            string_view a=d.enable,b=d.disable;
            if(!a.empty()&&a.back()=='='&&arg.starts_with(a))set(d.name,arg.substr(a.size()),"command-line");
            else if(!a.empty()&&arg==a)set(d.name,a=="--dlss-quality"?"dlss-quality":a=="--one-shadow"?"1":"true","command-line");
            else if(!b.empty()&&arg==b)set(d.name,"false","command-line");
        }
    }
}
Settings Config::read()const{
    Settings result;
    if(!preset.empty())result.layer(readIni(preset),"preset");
    if(!user.empty())result.layer(readIni(user),"user");
    result.commandLine(args);
    if(!live.empty()){
        auto changes=readIni(live);
        for(auto& [k,v]:changes)for(auto& d:variables())if(d.name==k&&!d.live)
            throw std::invalid_argument("Startup-only setting in live file "+k);
        result.layer(changes,"live");
    }
    return result;
}
std::vector<std::filesystem::path> Config::paths()const{
    std::vector<std::filesystem::path> out;for(auto& p:{preset,user,live})if(!p.empty())out.push_back(p);return out;
}
void Settings::commit(Settings next){
    for(auto& d:variables())if(!d.live&&d.value(requested)!=d.value(next.requested))
        throw std::invalid_argument(string(d.name)+" requires restart");
    next.resolve(hardware);*this=std::move(next);
}
void Settings::resolve(Capabilities caps){
    hardware=caps;effective=requested;reasons.clear();
    auto& o=effective;
    auto disable=[&](const char* name,bool& v,const char* cause){if(v){reasons[name]=cause;v=false;}};
    if(!o.weather)disable("r.asyncCompute",o.asyncCompute,"weather-disabled");
    if(!o.culling)disable("r.hlod",o.hlod,"culling-disabled");
    if(!o.cascades)o.cascades=o.low?2:3;
    if(!o.reflectionQuality)o.reflectionQuality=o.low?1:2;
    if(o.low){
        disable("r.ultra",o.ultra,"laptop");
        disable("r.ssr",o.reflected,"laptop");
    }
    if(!caps.known)return;
    if(!caps.native12||!caps.inlineRays)disable("r.ultra",o.ultra,"requires-dxr-1.1-sm6.5");
    if(!supplied("r.scale")&&caps.xr)o.scale=caps.defaultScale;
    if(caps.temporalInputs){
        disable("r.vrs",o.vrs,"temporal-test");
        disable("r.adaptive",o.adaptive,"temporal-test");
    }
    if(!caps.xr)disable("xr.latePose",o.latePose,"no-xr-session");
    if(!caps.layered)disable("xr.stereoInstancing",o.stereo,"separate-views");
    if(!caps.native12)disable("r.asyncCompute",o.asyncCompute,"requires-native-d3d12");
    if(!caps.native12||!caps.tier2)disable("r.vrs",o.vrs,"tier-2-unavailable");
    if(!caps.xr&&!caps.desktopVrs&&!supplied("r.vrs"))disable("r.vrs",o.vrs,"desktop-default");
    if(!caps.implicitAdaptive&&!supplied("r.adaptive"))disable("r.adaptive",o.adaptive,"fixed-preset");
    if(o.upscaler!="off"){
        if(!caps.dlss||!caps.native12){reasons["r.upscaler"]=caps.native12?"provider-unavailable":"requires-native-d3d12";o.upscaler="off";}
        else{
            disable("r.vrs",o.vrs,"dlss-quality");
            disable("r.adaptive",o.adaptive,"dlss-quality");
        }
    }
}

static string spec(const Setting& d){
    constexpr const char* types[]={"boolean","integer","number","string"};
    std::ostringstream s;
    s<<"\"type\":"<<quote(types[d.field.index()])<<",\"description\":"<<quote(d.help)<<",\"default\":"<<d.value({});
    if(d.field.index()==3)s<<",\"enum\":[\"off\",\"dlss-quality\"]";
    else if(d.field.index())s<<",\"minimum\":"<<d.lo<<",\"maximum\":"<<d.hi;
    return s.str();
}
string Settings::json(string_view filter)const{
    std::ostringstream s;
    s<<'[';bool first=true;
    for(auto& d:variables()){
        string_view key=d.name;
        if(!filter.empty()&&filter!=key)continue;
        if(!first)s<<",\n";
        first=false;
        auto src=sources.find(d.name),reason=reasons.find(d.name);
        s<<"{\"name\":"<<quote(key)<<","<<spec(d)<<",\"owner\":"<<quote(key.substr(0,key.find('.')))
         <<",\"unit\":"<<quote(d.unit)<<",\"changePolicy\":"<<quote(d.live?"live":"restart")
         <<",\"requires\":"<<quote(d.requiresFeature)<<",\"aliases\":[";
        bool comma=false;
        for(auto alias:{d.enable,d.disable})if(*alias){if(comma)s<<',';s<<quote(alias);comma=true;}
        if(key=="r.scale")s<<",\"--native\"";
        s<<"],\"requested\":"<<d.value(requested)<<",\"effective\":"<<d.value(effective)
         <<",\"source\":"<<quote(src==sources.end()?"default":src->second)
         <<",\"reason\":"<<quote(reason!=reasons.end()?reason->second:
                d.value(requested)!=d.value(effective)?"preset":
                !hardware.known&&*d.requiresFeature?"unprobed":"accepted")<<'}';
    }
    if(first&&!filter.empty())throw std::invalid_argument("Unknown setting "+string(filter));
    s<<']';return s.str();
}
string Settings::capabilities()const{
    auto& h=hardware;
    std::ostringstream s;
    s<<std::boolalpha<<"{\"schemaVersion\":"<<schemaVersion<<",\"sdk\":"<<quote(version)
     <<",\"runtime\":{\"probed\":"<<h.known<<",\"backend\":"<<quote(h.backend);
    if(h.known)s<<",\"openxr\":"<<h.xr<<",\"native12\":"<<h.native12<<",\"tier2\":"<<h.tier2<<",\"inlineRays\":"<<h.inlineRays
                <<",\"layered\":"<<h.layered<<",\"dlssActive\":"<<h.dlss;
    s<<"},\"settings\":"<<json()<<'}';return s.str();
}
string configurationSchema(){
    std::ostringstream s;
    s<<R"({"$schema":"https://json-schema.org/draft/2020-12/schema","type":"object","additionalProperties":false,"properties":{)";
    bool comma=false;
    for(auto& d:variables()){
        if(comma)s<<",\n";
        comma=true;s<<quote(d.name)<<":{"<<spec(d)<<'}';
    }
    s<<"}}";return s.str();
}
string exampleConfig(){
    std::ostringstream s;
    for(auto& d:variables()){
        auto value=d.value({});
        if(value.starts_with('"'))value=value.substr(1,value.size()-2);
        s<<"# "<<d.help<<"\n# "<<d.name<<'='<<value<<"\n";
    }
    return s.str();
}
std::span<const Module> modules(){
    static constexpr Module all[]={
        {"input","sdk/input.hpp","frame","main","ActionMap, Buttons, ControllerFrame. Metres in local space, button edges on step zero.","examples/sdk_usage.cpp"},
        {"physics","sdk/physics.hpp","world","single writer","kinetics::World. Seconds and metres. Join step before reads and impulses.","tests/smoke.cpp"},
        {"ambient","sdk/ambient.hpp","scene","simulation","Lane, Witness, phase, window and conditions. Sample analytic motion on world time and advance witnesses before rendering.","tests/sdk_checks.cpp"},
        {"dynamics","sdk/dynamics.hpp","scene","simulation","Fabric, RecoilPose and kinetics::World rigid props. Join the world job before mutations.","tests/sdk_checks.cpp"},
        {"navigation","sdk/physics.hpp","world","read after build","kinetics::Routes and Walker. Publish avoidance results in source order.","tests/smoke.cpp"},
        {"animation","sdk/physics.hpp","asset","worker","kinetics::Motion. Evaluate a compressed clip into caller-owned transforms.","tests/smoke.cpp"},
        {"tactics","sdk/tactics.hpp","squad","simulation","Contact, Member, Order, Cover. Update perception on world time. Assign support and flanking roles before dispatch.","tests/sdk_checks.cpp"},
        {"flight","sdk/flight.hpp","actor","simulation","Body and HandInput. Metres and seconds. Test hand contact and validate cumulative displacement before moving the origin.","tests/sdk_checks.cpp"},
        {"gameplay","sdk/runtime.hpp","game","main","Entity, Cadence, Steps, Tick and Phase. Simulation and scaled world seconds.","examples/sdk_usage.cpp"},
        {"world","sdk/runtime.hpp","world","main","WorldServices and Asset<T>. Join jobs before clearing world services. Keep snapshots until frame completion.","tests/sdk_checks.cpp"},
        {"jobs","sdk/jobs.hpp","process","main","rift::Jobs, Group, fork and run. Join before consumption or scope exit.","tests/sdk_checks.cpp"},
        {"rendering","sdk/settings.hpp","device","render owner","Options and Capabilities. Render settings describe a shared stereo pair.","tests/sdk_checks.cpp"},
        {"xr","sdk/input.hpp","session","main","Profile, Hand, Control and ControllerFrame. Late poses affect presentation only.","harness/probe.cpp"},
        {"audio","sdk/acoustics.hpp","device","audio worker","acoustics::Scene, Mixer, path and probe. Publish mono clips with listener and source snapshots. Hold PCM and filter banks until shutdown.","tests/sdk_checks.cpp"},
        {"diagnostics","sdk/sdk.hpp","frame","main","Trace, Observe, Span and Settings::capabilities. CPU durations are inclusive milliseconds.","tests/sdk_checks.cpp"}
    };return all;
}
string scheduleJson(){
    std::ostringstream s;
    auto emit=[&](const Schedule& graph){
        bool first=true;s<<'[';
        graph.run([&](size_t,const Node& n){
            if(!first)s<<',';
            first=false;s<<"{\"name\":"<<quote(n.name)<<",\"owner\":"<<quote(n.owner)<<",\"clock\":"<<quote(n.clock)<<",\"after\":[";
            bool comma=false;
            for(auto& dep:n.after){if(comma)s<<',';s<<quote(dep);comma=true;}
            s<<"]}";
        });s<<']';
    };
    s<<"{\"schemaVersion\":"<<schemaVersion<<",\"frame\":";emit(presentation());
    s<<",\"substeps\":";emit(simulation());s<<'}';return s.str();
}
string manifest(const Settings& settings,ActionMap actions,string_view filter){
    actions.validate();
    std::ostringstream s;
    s<<"{\"schemaVersion\":"<<schemaVersion<<",\"sdk\":"<<quote(version)
     <<",\"revision\":"<<quote(RIFT_SDK_REVISION)
     <<R"(,"target":"Riftline::SDK","platform":"Windows x64 MSVC C++20","supportedBackends":["D3D11","D3D12","OpenXR"],"modules":[)";
    bool first=true;
    for(auto& m:modules()){
        if(!filter.empty()&&filter!=m.name)continue;
        if(!first)s<<",\n";
        first=false;
        s<<"{\"name\":"<<quote(m.name)<<",\"header\":"<<quote(m.header)<<",\"owner\":"<<quote(m.owner)
         <<",\"thread\":"<<quote(m.thread)<<",\"summary\":"<<quote(m.summary)<<",\"example\":"<<quote(m.example)<<'}';
    }
    if(first)throw std::invalid_argument("Unknown SDK module "+string(filter));
    s<<"],\"actions\":[";first=true;
    constexpr const char* controls[]={"trigger","squeeze","stickClick","primary","secondary"};
    for(auto& a:actions.buttons){
        if(!first)s<<',';
        first=false;
        s<<"{\"name\":"<<quote(a.name)<<",\"hand\":"<<quote(a.hand==Hand::left?"left":"right")
         <<",\"control\":"<<quote(controls[int(a.control)])<<",\"edge\":"<<quote(a.edge==Edge::held?"held":"pressed")<<'}';
    }
    s<<"],\"tests\":[\"engine-check\",\"sdk-checks\",\"xr-probe\"],\"schedule\":"<<scheduleJson()<<",\"settings\":"<<settings.json()<<'}';
    return s.str();
}
void exportSdk(const std::filesystem::path& dir){
    std::filesystem::create_directories(dir/"Schemas");
    auto write=[&](const char* file,const string& body){
        std::ofstream out(dir/file,std::ios::binary);
        out<<body<<'\n';out.close();
        if(!out)throw std::runtime_error(string("Failed to export ")+file);
    };
    Settings settings;settings.resolve({});
    write("API.json",manifest(settings));
    write("Schemas/settings.schema.json",configurationSchema());
    write("settings.example.ini",exampleConfig());
    std::ostringstream md;
    md<<"# Riftline "<<version<<" settings\n\nGenerated by the SDK from src/sdk.cpp.\n\n"
      <<"| Key | Default | Valid values | Change | Purpose |\n|---|---|---|---|---|\n";
    for(auto& d:variables()){
        md<<"| \x60"<<d.name<<"\x60 | "<<d.value({})<<" | ";
        if(d.field.index()==3)md<<"off, dlss-quality";
        else if(!d.field.index())md<<"true, false";
        else md<<d.lo<<" to "<<d.hi<<' '<<d.unit;
        md<<" | "<<(d.live?"live":"restart")<<" | "<<d.help<<" |\n";
    }
    write("CVars.md",md.str());
}
string diagnostic(string_view source,string_view message){
    return "{\"schemaVersion\":1,\"ok\":false,\"source\":"+quote(source)+",\"message\":"+quote(message)+"}";
}
string describe(std::span<const std::wstring> args,const Settings& settings,ActionMap actions){
    if(!args.empty()&&args[0]==L"sdk")args=args.subspan(1);
    auto command=args.empty()?"describe":utf8(args[0]);
    string key=args.size()>1&&!args[1].starts_with(L"--")?utf8(args[1]):"";
    if(command=="describe")return manifest(settings,actions,key);
    if(command=="list-cvars")return settings.json(key);
    if(command=="schedule")return scheduleJson();
    if(command=="capabilities")return settings.capabilities();
    if(command=="schema")return configurationSchema();
    throw std::invalid_argument("Unknown SDK command "+command);
}
}
