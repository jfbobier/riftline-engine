// SPDX-License-Identifier: MIT
// An engine-only OpenXR client. The two diagnostic targets have distinct
// color bands, a fixed world marker and a reticle that follows the headset.
#include "vr.hpp"
#include "timing.hpp"
#include <d3d11_1.h>
struct Target:rift::Graphics {
    Timing timing;
    ComPtr<ID3D11DeviceContext1> draw;
    int eye=0;
    void resources(UINT,UINT){HR(ctx.As(&draw));}
    void preview(){}
    void render(const Camera& v,ID3D11RenderTargetView* view,UINT w,UINT h,bool){
        const float background[]={.012f,.024f,.035f,1},white[]={.94f,.97f,1,1};
        const float orange[]={1,.36f,.04f,1},cyan[]={.04f,.79f,.87f,1};
        auto color=(eye++%2)?orange:cyan;
        ctx->ClearRenderTargetView(view,background);
        auto line=[&](int x,int y,int dx,int dy,const float* c){
            D3D11_RECT rect{x,y,x+dx,y+dy};draw->ClearView(view,c,&rect,1);
        };
        int width=int(w),height=int(h);
        line(0,0,width,12,color);
        int cx=int(-v.l*width/(v.r-v.l)),cy=int(v.t*height/(v.t-v.b));
        V q=V{0,1.67f,-1.5f}-v.pose.p;
        float depth=-dot(q,v.pose.z);
        if(depth>.1f){
            int x=int((dot(q,v.pose.x)/depth-v.l)*width/(v.r-v.l));
            int y=int((v.t-dot(q,v.pose.y)/depth)*height/(v.t-v.b));
            if(x>34&&x<width-34&&y>34&&y<height-34){
                for(int sign:{-1,1}){
                    line(x-31,y+sign*30-2,62,4,color);
                    line(x+sign*30-2,y-31,4,62,color);
                }
            }
        }
        line(cx-15,cy-1,31,3,white);line(cx-1,cy-15,3,31,white);
    }
};
static int run(bool dx12){
    if(!GetEnvironmentVariableW(L"SIMXR_AUTOMATION_ONLY",nullptr,0)||!GetEnvironmentVariableW(L"XR_RUNTIME_JSON",nullptr,0))
        throw std::runtime_error("Run through engine/harness/Test-OpenXR.ps1");
    Target target;
    static constexpr rift::sdk::Action inputs[]={{"fire",rift::sdk::Hand::right,rift::sdk::Control::trigger}};
    VR vr;vr.actionMap={inputs};vr.probe(dx12);
    if(dx12&&!vr.dx12)throw std::runtime_error("D3D12 unavailable");
    target.initDevice(&vr.req.adapterLuid,false,vr.dx12);
    vr.setup(target,1.f);
    bool paused=false;
    auto update=[&](float,const rift::sdk::ControllerFrame& p,bool){
        trace<<"Frame "<<vr.frames<<" IPD "<<vr.lastIPD<<" head dir "<<-p.head.z.x<<","<<-p.head.z.y
             <<" aim "<<p.tracked<<" trigger "<<p.buttons.held[0]<<std::endl;
        return XRDraw{};
    };
    ULONGLONG limit=GetTickCount64()+30000;
    bool requested=false;
    while(!vr.exit&&GetTickCount64()<limit){
        vr.events();if(vr.exit)break;
        if(vr.running){
            if(vr.frames>=32&&!requested){XR(xrRequestExitSession(vr.session));requested=true;continue;}
            vr.frame(target,update,paused,fs::current_path());
        }else if(requested)break;
        else Sleep(2);
    }
    trace<<"Submitted "<<vr.frames<<" stereo frames, tracked "<<vr.sawController
         <<", fired "<<vr.sawTrigger<<", IPD "<<vr.lastIPD<<" m"<<std::endl;
    return !(requested&&vr.frames==32&&vr.sawController&&vr.sawTrigger&&fabsf(vr.lastIPD-.064f)<.002f);
}
int wmain(int argc,wchar_t** argv){
    trace.open("Riftline.log");
    try{
        bool dx12=false;
        for(int i=1;i<argc;i++)if(!wcscmp(argv[i],L"--dx12"))dx12=true;
        int status=run(dx12);trace<<"Exit "<<status<<std::endl;return status;
    }catch(const std::exception& e){trace<<"Probe error "<<e.what()<<std::endl;return 1;}
}
