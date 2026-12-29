// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "temporal.hpp"
#include "../../vendor/streamline/sl.h"
#include "../../vendor/streamline/sl_dlss.h"
#include <bcrypt.h>
#pragma comment(lib,"bcrypt.lib")
namespace rift {
// Optional, runtime-bound Streamline Super Resolution. No imports or install
// required for the normal renderer. Never load from the working directory.
class DLSS {
    HMODULE lib=nullptr;
    bool initialized=false;
    std::wstring path;
    const wchar_t* plugins=nullptr;
    const sl::Feature feature=sl::kFeatureDLSS;
    ComPtr<gpu::Device> ctx;
    ComPtr<IDXGISwapChain> presenter;
    sl::FrameToken* token=nullptr;
    UINT count=0,started=0;
    PFun_slInit* init{};
    PFun_slShutdown* stop{};
    PFun_slSetD3DDevice* setDevice{};
    PFun_slUpgradeInterface* upgrade{};
    PFun_slGetFeatureFunction* getFunction{};
    PFun_slIsFeatureSupported* supported{};
    PFun_slGetNewFrameToken* frame{};
    PFun_slSetConstants* constants{};
    PFun_slSetTagForFrame* tag{};
    PFun_slEvaluateFeature* evaluate{};
    PFun_slFreeResources* release{};
    PFun_slDLSSGetOptimalSettings* optimal{};
    PFun_slDLSSSetOptions* options{};
    bool ok(sl::Result r,const char* what){
        if(r==sl::Result::eOk)return true;
        trace<<"DLSS unavailable at "<<what<<" ("<<int(r)<<"). Using regular DX12 rendering."<<std::endl;
        active=false;return false;
    }
    template<class Fn> bool load(Fn*& target,const char* name){
        target=std::bit_cast<Fn*>(GetProcAddress(lib,name));
        if(!target)trace<<"Streamline missing "<<name<<std::endl;
        return target!=nullptr;
    }
    static bool pinned(const fs::path& file,const char* expected){
        std::ifstream stream(file,std::ios::binary);
        if(!stream)return false;
        BCRYPT_HASH_HANDLE hash=nullptr;
        if(BCryptCreateHash(BCRYPT_SHA256_ALG_HANDLE,&hash,nullptr,0,nullptr,0,0)<0)return false;
        struct Cleanup { BCRYPT_HASH_HANDLE h; ~Cleanup(){BCryptDestroyHash(h);} } cleanup{hash};
        std::array<BYTE,32768> buf{};
        while(stream){
            stream.read(reinterpret_cast<char*>(buf.data()),buf.size());
            if(BCryptHashData(hash,buf.data(),ULONG(stream.gcount()),0)<0)return false;
        }
        BYTE bytes[32];if(!stream.eof()||BCryptFinishHash(hash,bytes,sizeof bytes,0)<0)return false;
        for(BYTE b:bytes)for(int shift:{4,0})if("0123456789ABCDEF"[(b>>shift)&15]!=*expected++)return false;
        return true;
    }
    static sl::float4x4 matrix(const TemporalFrame::Matrix& m){
        sl::float4x4 result;
        for(UINT i=0;i<4;i++)result[i]={m(i,0),m(i,1),m(i,2),m(i,3)};
        return result;
    }
public:
    bool active=false;
    UINT inputW=0,inputH=0,outW=0,outH=0,evaluations=0;
    bool begin(const fs::path& dir,const char* project){
        // SHA-256 of NVIDIA's x64 production DLLs in streamline-sdk-v2.14.16.zip.
        struct File {const char* name;const char* digest;};
        const File files[]={
            {"sl.interposer.dll","B1D7395AEBD7B9722841D64DCF7433680020B6A8E421F851C16D5BA0C2182EDF"},
            {"sl.common.dll","38EEA3B4209AFC455636EA372B5933D65FCC13BECEC6C84D101DCFC4D8648F75"},
            {"sl.dlss.dll","18871EEA87C90345DA97D8109FAA81EA7D5840E8D99B51B55B0E46CFA177F84E"},
            {"nvngx_dlss.dll","D00B5B0AB29C3CA101B70C3A5ECB3A01B7EF33766A3383A28A18623083E6123E"}
        };
        for(auto& f:files)if(!pinned(dir/f.name,f.digest)){
            trace<<"DLSS unavailable: missing or mismatched "<<f.name<<". Run Install-DLSS.ps1."<<std::endl;return false;
        }
        // Streamline scans the given directory for additional sl.* plugins.
        std::error_code error;
        for(auto& entry:fs::directory_iterator(dir,error)){
            auto name=entry.path().filename();
            if(_wcsicmp(name.extension().c_str(),L".dll"))continue;
            if(std::none_of(std::begin(files),std::end(files),[&](auto f){return name==f.name;})){
                trace<<"DLSS directory contains an unexpected DLL"<<std::endl;return false;
            }
        }
        if(error)return false;
        path=dir.wstring();plugins=path.c_str();
        lib=LoadLibraryExW((dir/"sl.interposer.dll").c_str(),nullptr,LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR|LOAD_LIBRARY_SEARCH_SYSTEM32);
        if(!lib){trace<<"Streamline load failed "<<GetLastError()<<std::endl;return false;}
        if(!load(init,"slInit")||!load(stop,"slShutdown")||!load(setDevice,"slSetD3DDevice")||
           !load(upgrade,"slUpgradeInterface")||!load(getFunction,"slGetFeatureFunction")||
           !load(supported,"slIsFeatureSupported")||!load(frame,"slGetNewFrameToken")||
           !load(constants,"slSetConstants")||!load(tag,"slSetTagForFrame")||
           !load(evaluate,"slEvaluateFeature")||!load(release,"slFreeResources"))return false;
        sl::Preferences p{};
        p.featuresToLoad=&feature;p.numFeaturesToLoad=1;
        p.pathsToPlugins=&plugins;p.numPathsToPlugins=1;
        p.flags=sl::PreferenceFlags::eUseManualHooking|sl::PreferenceFlags::eDisableCLStateTracking|
                sl::PreferenceFlags::eUseFrameBasedResourceTagging|sl::PreferenceFlags::eDisableDebugText;
        p.engine=sl::EngineType::eCustom;p.projectId=project;p.engineVersion="Riftline-0.6";
        p.renderAPI=sl::RenderAPI::eD3D12;p.showConsole=false;p.logLevel=sl::LogLevel::eOff;
        initialized=ok(init(p,sl::kSDKVersion),"slInit");return initialized;
    }
    bool configure(gpu::Device* device,IDXGISwapChain* mirror,UINT width,UINT height,UINT views){
        if(!initialized||!mirror)return false;
        ctx=device;auto luid=ctx->d->GetAdapterLuid();
        sl::AdapterInfo info{};info.deviceLUID=reinterpret_cast<uint8_t*>(&luid);info.deviceLUIDSizeInBytes=sizeof(luid);
        if(!ok(setDevice(ctx->d.Get()),"slSetD3DDevice")||!ok(supported(feature,info),"adapter support"))return false;
        void* a=nullptr;void* b=nullptr;
        if(!ok(getFunction(feature,"slDLSSGetOptimalSettings",a),"DLSS settings")||
           !ok(getFunction(feature,"slDLSSSetOptions",b),"DLSS options")||!a||!b)return false;
        optimal=std::bit_cast<PFun_slDLSSGetOptimalSettings*>(a);
        options=std::bit_cast<PFun_slDLSSSetOptions*>(b);
        sl::DLSSOptions o{};o.mode=sl::DLSSMode::eMaxQuality;
        o.outputWidth=width;o.outputHeight=height;o.colorBuffersHDR=sl::Boolean::eTrue;
        o.useAutoExposure=sl::Boolean::eTrue;
        sl::DLSSOptimalSettings settings{};
        if(!ok(optimal(o,settings),"Quality dimensions"))return false;
        inputW=settings.optimalRenderWidth;inputH=settings.optimalRenderHeight;outW=width;outH=height;
        if(inputW<64||inputH<64||inputW>width||inputH>height)return false;
        for(UINT i=0;i<views;i++){
            if(!ok(options(sl::ViewportHandle(i),o),"Quality viewport"))return false;
            ++count;
        }
        // Only the mirror/desktop swapchain participates in SL present callbacks.
        // The OpenXR runtime always receives native resources and its own queue.
        void* proxy=mirror;mirror->AddRef();
        if(!ok(upgrade(&proxy),"DXGI presentation")||proxy==mirror){mirror->Release();return false;}
        presenter.Attach(static_cast<IDXGISwapChain*>(proxy));
        trace<<"DLSS Quality "<<inputW<<" x "<<inputH<<" -> "<<width<<" x "<<height<<", views "<<count<<std::endl;
        active=true;return true;
    }
    IDXGISwapChain* output(IDXGISwapChain* original){return presenter?presenter.Get():original;}
    bool start(const TemporalFrame& t){
        if(!active||!ok(frame(token,nullptr),"frame token")||!token){active=false;return false;}
        auto vec=[](V v){return sl::float3(v.x,v.y,v.z);};
        for(UINT i=0;i<count;i++){
            auto& e=t.eyes[i];const auto& a=e.view;
            sl::Constants c{};
            c.cameraViewToClip=matrix(e.projection);c.clipToCameraView=matrix(e.inverseProjection);
            c.clipToPrevClip=matrix(e.toPrevious);c.prevClipToClip=matrix(e.toCurrent);
            c.cameraPos=vec(a.pose.p);c.cameraRight=vec(a.pose.x);c.cameraUp=vec(a.pose.y);c.cameraFwd=vec(-a.pose.z);
            c.cameraNear=.045f;c.cameraFar=210.f;c.cameraFOV=atanf(a.t)-atanf(a.b);
            c.cameraAspectRatio=(a.r-a.l)/(a.t-a.b);
            c.cameraPinholeOffset={(a.r+a.l)/(a.r-a.l),(a.t+a.b)/(a.t-a.b)};
            c.jitterOffset={t.jx,t.jy};c.mvecScale={1,1};
            c.depthInverted=c.motionVectors3D=c.motionVectorsJittered=sl::Boolean::eFalse;
            c.cameraMotionIncluded=sl::Boolean::eTrue;
            c.reset=t.reset?sl::Boolean::eTrue:sl::Boolean::eFalse;
            if(!ok(constants(c,*token,sl::ViewportHandle(i)),"view constants"))return false;
        }
        ++started;return true;
    }
    bool run(UINT eye,gpu::Resource* color,gpu::Resource* depth,gpu::Resource* motion,gpu::Resource* result){
        if(!active||eye>=count)return false;
        auto bind=[&](gpu::Resource* r,gpu::State state){
            ctx->use(r,state);
            return sl::Resource(sl::ResourceType::eTex2d,r->mem.Get(),uint32_t(state));
        };
        constexpr auto read=D3D12_RESOURCE_STATE_NON_PIXEL_SHADER_RESOURCE;
        auto in=bind(color,read),z=bind(depth,read),mv=bind(motion,read),out=bind(result,D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        sl::Extent src{0,0,inputW,inputH},dst{0,0,outW,outH};
        sl::ResourceTag resources[]={{&in,sl::kBufferTypeScalingInputColor,sl::eValidUntilEvaluate,&src},
            {&z,sl::kBufferTypeDepth,sl::eValidUntilEvaluate,&src},
            {&mv,sl::kBufferTypeMotionVectors,sl::eValidUntilEvaluate,&src},
            {&out,sl::kBufferTypeScalingOutputColor,sl::eValidUntilEvaluate,&dst}};
        sl::ViewportHandle viewport(eye);
        const sl::BaseStructure* input[]={&viewport};
        if(!ok(tag(*token,viewport,resources,UINT(std::size(resources)),ctx->list.Get()),"resource tags")||
           !ok(evaluate(feature,*token,input,1,ctx->list.Get()),"Super Resolution"))return false;
        ++evaluations;
        // The next draw rebinds the root signature, PSO, heap, resources,
        // topology, viewports and targets. Transition the output before sampling.
        ctx->use(result,gpu::readState);
        return true;
    }
    ~DLSS(){
        if(ctx)try{ctx->drain();}catch(...){}
        if(initialized){
            trace<<"DLSS completed "<<evaluations<<" evaluations across "<<started<<" frames"<<std::endl;
            for(UINT i=0;i<count;i++)release(feature,sl::ViewportHandle(i));
            presenter.Reset();stop();
        }
        if(lib)FreeLibrary(lib);
    }
};
}
