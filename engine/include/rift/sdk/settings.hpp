// SPDX-License-Identifier: MIT
#pragma once
#include "runtime.hpp"
#include <variant>
#include <map>

namespace rift::sdk {
struct Options {
    bool parallel=true,latePose=true,shadowCache=true,culling=true,hlod=true,asyncCompute=true;
    bool vrs=true,stereo=true,adaptive=true,weather=true,ao=true,area=true,ggx=true,sky=true;
    bool ultra=false,gi=true,reflected=true,volumes=true,cloth=true,activity=true;
    bool low=false,music=true,voices=true,echo=true,marketVoices=true;
    int maxStepHz=120,cascades=0,reflectionQuality=0;
    float targetHz=100,scale=1,decisionHz=0,distantHz=0,steerHz=12.5f;
    std::string upscaler="off";
};
struct Setting {
    using Field=std::variant<bool Options::*,int Options::*,float Options::*,std::string Options::*>;
    const char *name;
    Field field;
    bool live;
    const char *help;
    double lo=0,hi=1;
    const char *unit="";
    const char *enable="";
    const char *disable="";
    const char *requiresFeature="";
    std::string value(const Options&)const;
    void assign(Options&,std::string_view)const;
};
std::span<const Setting> variables();
std::string quote(std::string_view);
using Pairs=std::vector<std::pair<std::string,std::string>>;
Pairs readIni(const std::filesystem::path&);
float number(std::string_view,double lo,double hi);
struct Capabilities {
    bool known=false,xr=false,native12=false,tier2=false,layered=false,dlss=false;
    bool desktopVrs=false,implicitAdaptive=false;
    std::string backend="unknown";
    float defaultScale=1;
    bool temporalInputs=false,inlineRays=false;
};
class Settings {
    std::map<std::string,std::string> sources;
    Capabilities hardware;
public:
    Options requested{},effective{};
    std::map<std::string,std::string> reasons;
    void set(std::string_view name,std::string_view value,std::string source);
    bool supplied(std::string_view key)const{return sources.contains(std::string(key));}
    void layer(const Pairs&,std::string source);
    void commandLine(std::span<const std::wstring> args);
    void resolve(Capabilities caps);
    // Reject a whole transaction if any startup-only value changed.
    void commit(Settings candidate);
    std::string json(std::string_view filter={})const;
    std::string capabilities()const;
};
struct Config {
    std::filesystem::path preset,user,live;
    std::vector<std::wstring> args;
    Settings read()const;
    std::vector<std::filesystem::path> paths()const;
};
}
