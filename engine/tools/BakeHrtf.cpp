// SPDX-License-Identifier: MIT
// Build against the Steam Audio 4.8.1 C SDK. Only the measured stereo
// responses are used in the runtime. The SDK is an offline authoring tool.
#include <phonon.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <stdexcept>
static void check(IPLerror result){if(result!=IPL_STATUS_SUCCESS)throw std::runtime_error("Steam Audio SDK error");}
int wmain(int argc,wchar_t**argv){
    if(argc!=2)return 1;
    constexpr int N=512;
    IPLContextSettings cs{};cs.version=STEAMAUDIO_VERSION;
    IPLContext ctx=nullptr;check(iplContextCreate(&cs,&ctx));
    IPLAudioSettings fmt{44100,N};
    IPLHRTFSettings hs{};hs.type=IPL_HRTFTYPE_DEFAULT;hs.volume=1;
    IPLHRTF hrtf=nullptr;check(iplHRTFCreate(ctx,&fmt,&hs,&hrtf));
    IPLBinauralEffectSettings bs{};bs.hrtf=hrtf;
    IPLBinauralEffect fx=nullptr;check(iplBinauralEffectCreate(ctx,&fmt,&bs,&fx));
    std::ofstream file(argv[1],std::ios::binary);
    file.write("BTIR4410",8);
    for(int h=-1;h<=1;h++)for(int side=0;side<16;side++){
        float azi=side*6.28318530718f/16,el=h*.64f;
        IPLBinauralEffectParams ps{};ps.direction={sinf(azi)*cosf(el),sinf(el),-cosf(azi)*cosf(el)};
        ps.interpolation=IPL_HRTFINTERPOLATION_BILINEAR;ps.spatialBlend=1;ps.hrtf=hrtf;
        float impulse[N]{},left[N]{},right[N]{};
        impulse[0]=1;
        float* mono[]={impulse};float* pair[]={left,right};
        IPLAudioBuffer in{1,N,mono},out{2,N,pair};
        iplBinauralEffectReset(fx);
        iplBinauralEffectApply(fx,&ps,&in,&out);
        float power=0;
        for(int i=0;i<192;i++)power+=left[i]*left[i]+right[i]*right[i];
        if(!(power>.015f&&power<50))throw std::runtime_error("Bad filter energy");
        for(auto* channel:pair){
            for(int i=0;i<192;i++)channel[i]*=1.14f/sqrtf(power)*std::min(1.f,(192-i)/24.f);
            file.write(reinterpret_cast<char*>(channel),192*sizeof(float));
        }
    }
    iplBinauralEffectRelease(&fx);iplHRTFRelease(&hrtf);iplContextRelease(&ctx);
    return file.good()?0:1;
}
