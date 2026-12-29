// SPDX-License-Identifier: MIT
#pragma once
#include "graphics.hpp"
#include "sdk/runtime.hpp"
#define XR_USE_GRAPHICS_API_D3D12
#define XR_USE_PLATFORM_WIN32
#define XR_USE_GRAPHICS_API_D3D11
#include <openxr/openxr.h>
#include <openxr/openxr_platform.h>
#include "visibility.hpp"
inline void xrcheck(XrResult r,const char *op){
    if(XR_FAILED(r))throw std::runtime_error(string(op)+" failed with OpenXR result "+std::to_string(int(r)));
}
#define XR(op) xrcheck((op),#op)
constexpr XrPosef identityXR{{0,0,0,1},{0,0,0}};
inline Frame fromPose(const XrPosef &pose){
    V q{pose.orientation.x,pose.orientation.y,pose.orientation.z};
    auto rotate=[&](V v){return v+cross(q,cross(q,v)+v*pose.orientation.w)*2;};
    return {{pose.position.x,pose.position.y,pose.position.z},rotate(X),rotate(Y),rotate(Z)};
}
struct XRDraw { V origin;float pulse; };
struct VR {
    bool dx12=false;
    PFN_xrGetVisibilityMaskKHR getMask=nullptr;
    rift::HiddenArea masks[2];
    void refreshMask(uint32_t i){
        if(i>=2||!getMask)return;
        masks[i].fetch(getMask,session,i);
        trace<<"Hidden area eye "<<i<<" triangles "<<masks[i].indices.size()/3<<std::endl;
    }
    XrInstance instance{};
    XrSystemId sys{};
    XrSession session{};
    XrSpace local{},aimSpace{},leftSpace{};
    XrSessionState state=XR_SESSION_STATE_UNKNOWN;
    bool running=false,exit=false,center=true;
    Frame anchor;
    XrGraphicsRequirementsD3D11KHR req{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D11_KHR};
    XrActionSet actions{};
    XrAction aim{},leftAim{},walk{},turn{},pulse{},recenter{},pauseAction{};
    XrAction buttons[rift::sdk::actionLimit]{};
    rift::sdk::ActionMap actionMap{};
    int pauseSide=1;
    bool pausePressed=false,turnHeld=false;
    XrPath hand[2]{};
    struct Eye {
        XrSwapchain chain{};
        vector<XrSwapchainImageD3D11KHR> images;
        vector<XrSwapchainImageD3D12KHR> native;
        vector<ComPtr<gpu::Texture2D>> color;
        vector<ComPtr<gpu::RenderTargetView>> views;
    } eyes[2];
    UINT width{},height{};
    DXGI_FORMAT format{};
    bool gamma=false;
    int frames=0;
    XrTime prev{};
    float lastIPD=0;
    bool sawController=false,sawTrigger=false;
    void probe(bool prefer12=false){
        uint32_t n=0;XR(xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr));
        vector<XrExtensionProperties> ext(n,{XR_TYPE_EXTENSION_PROPERTIES});
        XR(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,ext.data()));
        dx12=prefer12&&std::any_of(ext.begin(),ext.end(),[](auto& x){return !strcmp(x.extensionName,XR_KHR_D3D12_ENABLE_EXTENSION_NAME);});
        if(prefer12&&!dx12)trace<<"Runtime has no XR_KHR_D3D12_enable, using D3D11"<<std::endl;
        const char *extension=dx12?XR_KHR_D3D12_ENABLE_EXTENSION_NAME:XR_KHR_D3D11_ENABLE_EXTENSION_NAME;
        XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
        bool visibility=std::any_of(ext.begin(),ext.end(),[](auto& x){
            return !strcmp(x.extensionName,XR_KHR_VISIBILITY_MASK_EXTENSION_NAME);
        });
        const char* extensions[]={extension,XR_KHR_VISIBILITY_MASK_EXTENSION_NAME};
        ci.enabledExtensionCount=visibility?2:1;ci.enabledExtensionNames=extensions;
        ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
        strcpy_s(ci.applicationInfo.applicationName,"Riftline");
        strcpy_s(ci.applicationInfo.engineName,"Riftline");
        ci.applicationInfo.applicationVersion=ci.applicationInfo.engineVersion=1;
        XR(xrCreateInstance(&ci,&instance));
        if(visibility){
            PFN_xrVoidFunction fn=nullptr;
            if(XR_SUCCEEDED(xrGetInstanceProcAddr(instance,"xrGetVisibilityMaskKHR",&fn)))
                getMask=reinterpret_cast<PFN_xrGetVisibilityMaskKHR>(fn);
        }
        trace<<"OpenXR visibility mask "<<(getMask?"enabled":"unavailable")<<std::endl;
        XrInstanceProperties props{XR_TYPE_INSTANCE_PROPERTIES};XR(xrGetInstanceProperties(instance,&props));
        trace<<"Runtime: "<<props.runtimeName<<std::endl;
        XrSystemGetInfo si{XR_TYPE_SYSTEM_GET_INFO};si.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
        XR(xrGetSystem(instance,&si,&sys));
        if(dx12){
            PFN_xrGetD3D12GraphicsRequirementsKHR get=nullptr;
            XR(xrGetInstanceProcAddr(instance,"xrGetD3D12GraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&get)));
            XrGraphicsRequirementsD3D12KHR needs{XR_TYPE_GRAPHICS_REQUIREMENTS_D3D12_KHR};
            XR(get(instance,sys,&needs));req.adapterLuid=needs.adapterLuid;req.minFeatureLevel=needs.minFeatureLevel;
            return;
        }
        PFN_xrGetD3D11GraphicsRequirementsKHR requirements=nullptr;
        XR(xrGetInstanceProcAddr(instance,"xrGetD3D11GraphicsRequirementsKHR",reinterpret_cast<PFN_xrVoidFunction*>(&requirements)));
        XR(requirements(instance,sys,&req));
    }
    XrPath path(const string &name){
        XrPath p; XR(xrStringToPath(instance,name.c_str(),&p));return p;
    }
    void bindings(){
        XrActionSetCreateInfo ai{XR_TYPE_ACTION_SET_CREATE_INFO};
        strcpy_s(ai.actionSetName,"gameplay");strcpy_s(ai.localizedActionSetName,"Gameplay");
        XR(xrCreateActionSet(instance,&ai,&actions));
        hand[0]=path("/user/hand/left");hand[1]=path("/user/hand/right");
        auto action=[&](XrAction &a,XrActionType kind,const char*name,int side){
            XrActionCreateInfo c{XR_TYPE_ACTION_CREATE_INFO};c.actionType=kind;
            strcpy_s(c.actionName,name);strcpy_s(c.localizedActionName,name);
            c.countSubactionPaths=1;c.subactionPaths=&hand[side];
            XR(xrCreateAction(actions,&c,&a));
        };
        action(aim,XR_ACTION_TYPE_POSE_INPUT,"aim",1);
        action(leftAim,XR_ACTION_TYPE_POSE_INPUT,"offhand",0);
        action(walk,XR_ACTION_TYPE_VECTOR2F_INPUT,"strafe",0);
        action(turn,XR_ACTION_TYPE_VECTOR2F_INPUT,"turn",1);
        action(pulse,XR_ACTION_TYPE_VIBRATION_OUTPUT,"recoil",1);
        action(recenter,XR_ACTION_TYPE_BOOLEAN_INPUT,"recenter",0);
        actionMap.validate();
        // The action, suggested path and poll must agree on the subaction hand.
        bool usesB=std::any_of(actionMap.buttons.begin(),actionMap.buttons.end(),[](auto& a){
            return a.hand==rift::sdk::Hand::right&&a.control==rift::sdk::Control::secondary;
        });
        pauseSide=usesB?0:1;
        action(pauseAction,XR_ACTION_TYPE_BOOLEAN_INPUT,"pause",pauseSide);
        for(size_t i=0;i<actionMap.buttons.size();++i){
            auto a=actionMap.buttons[i];
            action(buttons[i],XR_ACTION_TYPE_BOOLEAN_INPUT,string(a.name).c_str(),int(a.hand));
        }
        int accepted=0;
        for(auto& profile:rift::sdk::profiles){
            string profileName=profile.name,stick=profile.axis;
            string l="/user/hand/left",r="/user/hand/right";
            vector<XrActionSuggestedBinding> pairs{
                {leftAim,path(l+"/input/aim/pose")},{aim,path(r+"/input/aim/pose")},{pulse,path(r+"/output/haptic")}};
            if(!stick.empty()){
                pairs.push_back({walk,path(l+"/input/"+stick)});
                pairs.push_back({turn,path(r+"/input/"+stick)});
            }
            for(size_t i=0;i<actionMap.buttons.size();++i){
                auto a=actionMap.buttons[i];
                const char* suffix=profile.path(a);
                if(*suffix)pairs.push_back({buttons[i],path((int(a.hand)?r:l)+"/input/"+suffix)});
            }
            if(profile.touch){
                pairs.push_back({recenter,path(l+"/input/x/click")});
                pairs.push_back({pauseAction,path(pauseSide==0?l+"/input/menu/click":r+"/input/b/click")});
            }
            XrInteractionProfileSuggestedBinding b{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
            b.interactionProfile=path("/interaction_profiles/"+profileName);
            b.countSuggestedBindings=uint32_t(pairs.size());b.suggestedBindings=pairs.data();
            XrResult result=xrSuggestInteractionProfileBindings(instance,&b);
            if(XR_SUCCEEDED(result))accepted++;
            trace<<"Profile "<<profileName<<" result "<<int(result)<<std::endl;
        }
        if(!accepted)throw std::runtime_error("No OpenXR controller profiles accepted.");
        XrSessionActionSetsAttachInfo at{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
        at.countActionSets=1;at.actionSets=&actions;
        XR(xrAttachSessionActionSets(session,&at));
        XrActionSpaceCreateInfo a{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        a.action=aim;a.subactionPath=hand[1];a.poseInActionSpace=identityXR;
        XR(xrCreateActionSpace(session,&a,&aimSpace));
        a.action=leftAim;a.subactionPath=hand[0];XR(xrCreateActionSpace(session,&a,&leftSpace));
    }
    template<class Renderer> void setup(Renderer &r,float scale){
        if(r.device->GetFeatureLevel()<req.minFeatureLevel)throw std::runtime_error("Insufficient D3D feature level.");
        XrGraphicsBindingD3D11KHR graphics{XR_TYPE_GRAPHICS_BINDING_D3D11_KHR};
#ifndef RIFT_NATIVE12
        graphics.device=r.device.Get();
#else
        if(!dx12)throw std::runtime_error("Runtime requires the D3D11 backend");
#endif
        XrGraphicsBindingD3D12KHR binding{XR_TYPE_GRAPHICS_BINDING_D3D12_KHR};
        binding.device=r.native.Get();binding.queue=r.queue.Get();
        XrSessionCreateInfo ci{XR_TYPE_SESSION_CREATE_INFO};ci.next=dx12?(const void*)&binding:(const void*)&graphics;ci.systemId=sys;
        XR(xrCreateSession(instance,&ci,&session));
        XrReferenceSpaceCreateInfo ref{XR_TYPE_REFERENCE_SPACE_CREATE_INFO};
        ref.referenceSpaceType=XR_REFERENCE_SPACE_TYPE_LOCAL;ref.poseInReferenceSpace=identityXR;
        XR(xrCreateReferenceSpace(session,&ref,&local));
        bindings();
        uint32_t count=0;
        XrViewConfigurationView view[2]={{XR_TYPE_VIEW_CONFIGURATION_VIEW},{XR_TYPE_VIEW_CONFIGURATION_VIEW}};
        XR(xrEnumerateViewConfigurationViews(instance,sys,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,2,&count,view));
        if(count!=2)throw std::runtime_error("A two-view OpenXR headset is required.");
        auto dim=[&](UINT n,UINT lim){return clamp(UINT(n*scale)&~3u,64u,lim);};
        width=dim(view[0].recommendedImageRectWidth,min(view[0].maxImageRectWidth,view[1].maxImageRectWidth));
        height=dim(view[0].recommendedImageRectHeight,min(view[0].maxImageRectHeight,view[1].maxImageRectHeight));
        XR(xrEnumerateSwapchainFormats(session,0,&count,nullptr));
        vector<int64_t> list(count);XR(xrEnumerateSwapchainFormats(session,count,&count,list.data()));
        for(auto f:{DXGI_FORMAT_R8G8B8A8_UNORM_SRGB,DXGI_FORMAT_B8G8R8A8_UNORM_SRGB,
                    DXGI_FORMAT_R8G8B8A8_UNORM,DXGI_FORMAT_B8G8R8A8_UNORM}){
            if(std::find(list.begin(),list.end(),f)!=list.end()){format=f;break;}
        }
        if(!format)throw std::runtime_error("No supported OpenXR 8-bit colour format.");
        gamma=format==DXGI_FORMAT_R8G8B8A8_UNORM || format==DXGI_FORMAT_B8G8R8A8_UNORM;
        for(auto &e:eyes){
            XrSwapchainCreateInfo info{XR_TYPE_SWAPCHAIN_CREATE_INFO};
            info.usageFlags=XR_SWAPCHAIN_USAGE_COLOR_ATTACHMENT_BIT;
            info.format=format;info.width=width;info.height=height;
            info.sampleCount=info.faceCount=info.arraySize=info.mipCount=1;
            XR(xrCreateSwapchain(session,&info,&e.chain));
            XR(xrEnumerateSwapchainImages(e.chain,0,&count,nullptr));
            e.color.resize(count);e.views.resize(count);
            if(dx12){
                e.native.resize(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D12_KHR});
                XR(xrEnumerateSwapchainImages(e.chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.native.data())));
                for(uint32_t j=0;j<count;j++)r.wrap(e.native[j].texture,D3D12_RESOURCE_STATE_RENDER_TARGET,&e.color[j]);
            }else{
#ifndef RIFT_NATIVE12
                e.images.resize(count,{XR_TYPE_SWAPCHAIN_IMAGE_D3D11_KHR});
                XR(xrEnumerateSwapchainImages(e.chain,count,&count,reinterpret_cast<XrSwapchainImageBaseHeader*>(e.images.data())));
                for(uint32_t j=0;j<count;j++)e.color[j]=e.images[j].texture;
#endif
            }
            for(uint32_t j=0;j<count;j++){
                D3D11_RENDER_TARGET_VIEW_DESC desc{};desc.Format=format;desc.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2D;
                HR(r.device->CreateRenderTargetView(e.color[j].Get(),&desc,&e.views[j]));
            }
        }
        r.resources(width,height);
        trace<<"Stereo format "<<int(format)<<std::endl;
    }
    void events(){
        XrEventDataBuffer ev{XR_TYPE_EVENT_DATA_BUFFER};
        for(;;){
            XrResult poll=xrPollEvent(instance,&ev);
            if(poll==XR_EVENT_UNAVAILABLE)break;
            XR(poll);
            if(ev.type==XR_TYPE_EVENT_DATA_SESSION_STATE_CHANGED){
                state=reinterpret_cast<XrEventDataSessionStateChanged*>(&ev)->state;
                trace<<"Session state "<<int(state)<<std::endl;
                if(state==XR_SESSION_STATE_READY){
                    XrSessionBeginInfo b{XR_TYPE_SESSION_BEGIN_INFO};b.primaryViewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
                    XR(xrBeginSession(session,&b));running=true;prev=0;
                    refreshMask(0);refreshMask(1);
                }else if(state==XR_SESSION_STATE_STOPPING){
                    XR(xrEndSession(session));running=false;
                }else if(state==XR_SESSION_STATE_EXITING||state==XR_SESSION_STATE_LOSS_PENDING)exit=true;
            }else if(ev.type==XR_TYPE_EVENT_DATA_VISIBILITY_MASK_CHANGED_KHR){
                auto& event=*reinterpret_cast<XrEventDataVisibilityMaskChangedKHR*>(&ev);
                if(event.session==session&&event.viewConfigurationType==XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO)
                    refreshMask(event.viewIndex);
            }else if(ev.type==XR_TYPE_EVENT_DATA_INSTANCE_LOSS_PENDING)exit=true;
            else if(ev.type==XR_TYPE_EVENT_DATA_REFERENCE_SPACE_CHANGE_PENDING)center=true;
            ev={XR_TYPE_EVENT_DATA_BUFFER};
        }
    }
    Frame world(Frame a)const{
        return {anchor.pt(a.p),anchor.dir(a.x),anchor.dir(a.y),anchor.dir(a.z)};
    }
    void controls(rift::sdk::ControllerFrame &p,XrTime t,bool paused){
        p.tracked=false;
        if(state!=XR_SESSION_STATE_FOCUSED)return;
        XrActiveActionSet active{actions,XR_NULL_PATH};
        XrActionsSyncInfo sync{XR_TYPE_ACTIONS_SYNC_INFO};sync.countActiveActionSets=1;sync.activeActionSets=&active;
        XrResult status=xrSyncActions(session,&sync);
        if(status==XR_SESSION_NOT_FOCUSED)return;
        XR(status);
        auto pressed=[&](XrAction a,int side,bool edge=false){
            XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};get.action=a;get.subactionPath=hand[side];
            XrActionStateBoolean b{XR_TYPE_ACTION_STATE_BOOLEAN};
            XR(xrGetActionStateBoolean(session,&get,&b));return b.isActive&&b.currentState&&(!edge||b.changedSinceLastSync);
        };
        if(pressed(recenter,0,true))center=true;
        if(pressed(pauseAction,pauseSide,true))pausePressed=true;
        for(size_t i=0;i<actionMap.buttons.size();++i){
            auto binding=actionMap.buttons[i];
            XrActionStateGetInfo query{XR_TYPE_ACTION_STATE_GET_INFO};
            query.action=buttons[i];query.subactionPath=hand[int(binding.hand)];
            XrActionStateBoolean stateNow{XR_TYPE_ACTION_STATE_BOOLEAN};
            XR(xrGetActionStateBoolean(session,&query,&stateNow));
            p.buttons.sample(i,stateNow.isActive&&stateNow.currentState,stateNow.changedSinceLastSync!=0);
        }
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};get.action=walk;get.subactionPath=hand[0];
        XrActionStateVector2f stick{XR_TYPE_ACTION_STATE_VECTOR2F};
        XR(xrGetActionStateVector2f(session,&get,&stick));
        auto axis=[](float v){return std::copysign(sat((fabsf(v)-.19f)/.81f),v);};
        if(stick.isActive){p.strafe=axis(stick.currentState.x);p.advance=axis(stick.currentState.y);}
        get.action=turn;get.subactionPath=hand[1];
        XrActionStateVector2f rotation{XR_TYPE_ACTION_STATE_VECTOR2F};
        XR(xrGetActionStateVector2f(session,&get,&rotation));
        float x=rotation.isActive?rotation.currentState.x:0.f;
        if(fabsf(x)<.37f)turnHeld=false;
        p.turnX=x;p.turnY=rotation.isActive?rotation.currentState.y:0;
        get.action=leftAim;get.subactionPath=hand[0];
        XrActionStatePose off{XR_TYPE_ACTION_STATE_POSE};XR(xrGetActionStatePose(session,&get,&off));
        if(off.isActive){
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};XR(xrLocateSpace(leftSpace,local,t,&loc));
            const auto valid=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
            if((loc.locationFlags&valid)==valid){p.left=world(fromPose(loc.pose));p.offHand=true;}
        }
        get.action=aim;get.subactionPath=hand[1];
        XrActionStatePose pose{XR_TYPE_ACTION_STATE_POSE};XR(xrGetActionStatePose(session,&get,&pose));
        if(pose.isActive){
            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};XR(xrLocateSpace(aimSpace,local,t,&loc));
            const auto valid=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
            if((loc.locationFlags&valid)==valid){p.right=world(fromPose(loc.pose));p.tracked=true;}
        }
        // Rotate the local reference frame around the tracked head, including
        // both eyes and the aim pose. Require a return to neutral between taps.
        if(!paused&&p.tracked&&!turnHeld&&fabsf(x)>.73f){
            turnHeld=true;
            Frame rotationFrame=Frame{}.rotateY(x>0?-pi/6:pi/6);
            V pivot=p.head.p;
            auto turnPose=[&](Frame f){
                return Frame{pivot+rotationFrame.dir(f.p-pivot),rotationFrame.dir(f.x),rotationFrame.dir(f.y),rotationFrame.dir(f.z)};
            };
            anchor=turnPose(anchor);p.head=turnPose(p.head);p.right=turnPose(p.right);if(p.offHand)p.left=turnPose(p.left);
        }
        sawController|=p.tracked;
        for(size_t i=0;i<actionMap.buttons.size();++i){
            auto a=actionMap.buttons[i];
            if(a.hand==rift::sdk::Hand::right&&a.control==rift::sdk::Control::trigger)
                sawTrigger|=p.tracked&&p.buttons.held[i];
        }
    }
    void vibrate(float amplitude){
        if(amplitude<=0 || state!=XR_SESSION_STATE_FOCUSED)return;
        XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};info.action=pulse;info.subactionPath=hand[1];
        XrHapticVibration v{XR_TYPE_HAPTIC_VIBRATION};v.amplitude=amplitude;
        v.duration=amplitude>.5f?85000000:32000000;v.frequency=XR_FREQUENCY_UNSPECIFIED;
        xrApplyHapticFeedback(session,&info,reinterpret_cast<XrHapticBaseHeader*>(&v));
    }
    template<class Renderer,class Update> void frame(Renderer &r,Update&& update,bool &paused,const fs::path &testDir){
        XrFrameWaitInfo wi{XR_TYPE_FRAME_WAIT_INFO};XrFrameState fs{XR_TYPE_FRAME_STATE};
        XR(xrWaitFrame(session,&wi,&fs));
        XrFrameBeginInfo bi{XR_TYPE_FRAME_BEGIN_INFO};XR(xrBeginFrame(session,&bi));
        XrTime t=fs.predictedDisplayTime;
        float dt=prev?float(double(t-prev)*1.e-9):1.f/90;prev=t;
        XrCompositionLayerProjection layer{XR_TYPE_COMPOSITION_LAYER_PROJECTION};layer.space=local;
        XrCompositionLayerProjectionView pv[2]={{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW},{XR_TYPE_COMPOSITION_LAYER_PROJECTION_VIEW}};
        const XrCompositionLayerBaseHeader*layers[]={reinterpret_cast<XrCompositionLayerBaseHeader*>(&layer)};
        XrFrameEndInfo end{XR_TYPE_FRAME_END_INFO};end.environmentBlendMode=XR_ENVIRONMENT_BLEND_MODE_OPAQUE;
        end.displayTime=t;
        if(fs.shouldRender){
            XrViewLocateInfo locate{XR_TYPE_VIEW_LOCATE_INFO};locate.viewConfigurationType=XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO;
            locate.displayTime=t;locate.space=local;
            XrViewState validity{XR_TYPE_VIEW_STATE};uint32_t n=0;
            XrView views[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
            XR(xrLocateViews(session,&locate,&validity,2,&n,views));
            const auto valid=XR_VIEW_STATE_ORIENTATION_VALID_BIT|XR_VIEW_STATE_POSITION_VALID_BIT;
            if(n==2 && (validity.viewStateFlags&valid)==valid){
                Frame left=fromPose(views[0].pose),right=fromPose(views[1].pose);
                Frame head{(left.p+right.p)*.5f,norm(left.x+right.x),norm(left.y+right.y),norm(left.z+right.z)};
                lastIPD=length(left.p-right.p);
                if(center){
                    anchor=Frame{}.rotateY(-atan2f(head.z.x,head.z.z));
                    anchor.p=Y*1.67f-anchor.dir(head.p);
                    center=false;
                }
                rift::sdk::ControllerFrame p;p.head=world(head);{rift::sdk::Span measure(rift::sdk::Stage::input);controls(p,t,paused);}
                if(pausePressed){paused=!paused;pausePressed=false;}
                bool hold=paused||state!=XR_SESSION_STATE_FOCUSED||!p.tracked;
                XRDraw draw=update(dt,p,hold);
                if(!hold)vibrate(draw.pulse);
                // Sample transforms again after the simulation and shared passes.
                // Same predicted display time, one action sync and one gameplay update.
                if constexpr(requires{r.latePose(rift::sdk::Poses(p));}){
                    if(r.lateEnabled){
                        rift::sdk::Span measure(rift::sdk::Stage::latePose);
                        rift::sdk::Poses display(p);
                        XrView latest[2]={{XR_TYPE_VIEW},{XR_TYPE_VIEW}};
                        XrViewState status{XR_TYPE_VIEW_STATE};uint32_t count=0;
                        if(XR_SUCCEEDED(xrLocateViews(session,&locate,&status,2,&count,latest))&&count==2&&
                           (status.viewStateFlags&valid)==valid){
                            views[0]=latest[0];views[1]=latest[1];
                            Frame a=fromPose(views[0].pose),b=fromPose(views[1].pose);
                            display.head=world(Frame{(a.p+b.p)*.5f,norm(a.x+b.x),norm(a.y+b.y),norm(a.z+b.z)});
                        }
                        auto refresh=[&](XrSpace space,Frame& pose){
                            XrSpaceLocation loc{XR_TYPE_SPACE_LOCATION};
                            auto bits=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT|XR_SPACE_LOCATION_POSITION_VALID_BIT;
                            if(XR_SUCCEEDED(xrLocateSpace(space,local,t,&loc))&&(loc.locationFlags&bits)==bits)
                                pose=world(fromPose(loc.pose));
                        };
                        if(p.tracked)refresh(aimSpace,display.right);
                        if(p.offHand)refresh(leftSpace,display.left);
                        r.latePose(display);
                    }
                }
                Camera cameras[2];
                for(int i=0;i<2;i++){
                    auto& v=views[i];auto f=v.fov;
                    cameras[i]={world(fromPose(v.pose)),tanf(f.angleLeft),tanf(f.angleRight),tanf(f.angleDown),tanf(f.angleUp)};
                    cameras[i].pose.p+=draw.origin;
                }
                // A layered renderer fills intermediate targets before either
                // swapchain is acquired. Submission and readbacks stay per eye.
                if constexpr(requires{r.stereoViews(cameras,masks,width,height);})
                    r.stereoViews(cameras,masks,width,height);
                for(int i=0;i<2;i++){
                    Eye &e=eyes[i];uint32_t idx=0;
                    XrSwapchainImageAcquireInfo ai{XR_TYPE_SWAPCHAIN_IMAGE_ACQUIRE_INFO};
                    XR(xrAcquireSwapchainImage(e.chain,&ai,&idx));
                    XrSwapchainImageWaitInfo wait{XR_TYPE_SWAPCHAIN_IMAGE_WAIT_INFO};wait.timeout=XR_INFINITE_DURATION;
                    XR(xrWaitSwapchainImage(e.chain,&wait));
                    auto& v=views[i];auto& camera=cameras[i];
                    if(dx12)r.acquire(e.color[idx].Get());
                    if constexpr(requires{r.hidden.select(r.device.Get(),i,masks[i]);})
                        r.hidden.select(r.device.Get(),i,masks[i]);
                    r.render(camera,e.views[idx].Get(),width,height,gamma);
                    if(!testDir.empty() && (frames==3||frames==23)){
                        string name=i?"right":"left";
                        r.capture(e.color[idx].Get(),testDir/(name+two(frames)+".bmp"));
                    }
                    if(dx12)r.release(e.color[idx].Get());
                    XrSwapchainImageReleaseInfo rel{XR_TYPE_SWAPCHAIN_IMAGE_RELEASE_INFO};
                    XR(xrReleaseSwapchainImage(e.chain,&rel));
                    if(i==0)r.preview();
                    pv[i].pose=v.pose;pv[i].fov=v.fov;pv[i].subImage.swapchain=e.chain;
                    pv[i].subImage.imageRect.extent={int32_t(width),int32_t(height)};
                }
                if constexpr(requires{r.completePreview();})r.completePreview();
                r.timing.end(r.ctx.Get());
                layer.viewCount=2;layer.views=pv;end.layerCount=1;end.layers=layers;frames++;
            }
        }
        rift::sdk::Span measure(rift::sdk::Stage::present);
        XR(xrEndFrame(session,&end));
    }
    ~VR(){
        for(auto &e:eyes){e.views.clear();e.color.clear();if(e.chain)xrDestroySwapchain(e.chain);}
        if(leftSpace)xrDestroySpace(leftSpace);
        if(aimSpace)xrDestroySpace(aimSpace);
        if(local)xrDestroySpace(local);
        if(session)xrDestroySession(session);
        if(actions)xrDestroyActionSet(actions);
        if(instance)xrDestroyInstance(instance);
    }
};
