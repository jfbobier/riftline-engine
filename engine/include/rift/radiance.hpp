// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "shader_cache.hpp"
#include <d3d11_3.h>
namespace rift::radiance {
struct Vec4 {V xyz;float w;};
struct Lighting {
    Vec4 origin{},right{},up{},back{};
    float frustum[4]{};
    Vec4 cascades[3]{}; // snapped UV centre in metres, reciprocal diameter, half extent
    uint32_t split=0,count=0,slice=0,quality=0;
    uint32_t effects=127,weather=0,sparkCount=0,dropCount=0;
    V observer{};float gravity=9.8f;
    V wind{};float precipitation=1;
    void secondEye(Camera c,bool reflect){
        float sign=reflect?-1.f:1.f;
        auto transform=[=](V p){return Vec4{{p.x,p.y*sign,p.z},0};};
        origin=transform(c.pose.p);right=transform(c.pose.x);up=transform(c.pose.y);back=transform(c.pose.z);
        frustum[0]=c.l;frustum[1]=c.r;frustum[2]=c.b;frustum[3]=c.t;
    }
    void fit(V centre,V x,V y,UINT resolution,bool compact){
        observer=centre;count=compact?2:3;quality=compact?0:1;split=slice=0;
        for(UINT i=0;i<count;i++){
            float half=compact?(i?38.f:9.f):(i==0?6.f:i==1?16.f:42.f);
            float step=2*half/resolution;
            auto snap=[=](float v){return roundf(v/step)*step;};
            cascades[i]={{snap(dot(centre,x)),snap(dot(centre,y)),.5f/half},half};
        }
    }
};
static_assert(sizeof(Lighting)==192);
enum Feature:UINT { Area=1,GGX=2,Shadows=4,Sky=8,Particles=16,Occlusion=32,Stereo=64 };
inline bool layered(gpu::Device* d){
    D3D11_FEATURE_DATA_D3D11_OPTIONS3 opts{};
    return SUCCEEDED(d->CheckFeatureSupport(D3D11_FEATURE_D3D11_OPTIONS3,&opts,sizeof opts))&&
        opts.VPAndRTArrayIndexFromAnyShaderFeedingRasterizer;
}
// Array views use the same shader layout for one eye, instanced stereo and shadows.
struct Layers {
    ComPtr<gpu::Texture2D> tex;
    ComPtr<gpu::ShaderResourceView> srv;
    ComPtr<gpu::RenderTargetView> rtv;
    ComPtr<gpu::DepthStencilView> dsv,layer[3];
    void init(gpu::Device* d,UINT width,UINT height,UINT count,bool depth){
        *this=Layers{};
        if(!count||count>3)throw std::invalid_argument("Invalid render layer count");
        D3D11_TEXTURE2D_DESC t{};t.Width=width;t.Height=height;
        t.MipLevels=t.SampleDesc.Count=1;t.ArraySize=count;
        t.Format=depth?DXGI_FORMAT_R32_TYPELESS:DXGI_FORMAT_R16G16B16A16_FLOAT;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE|(depth?D3D11_BIND_DEPTH_STENCIL:D3D11_BIND_RENDER_TARGET);
        HR(d->CreateTexture2D(&t,nullptr,&tex));
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};
        s.Format=depth?DXGI_FORMAT_R32_FLOAT:t.Format;
        s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        s.Texture2DArray.ArraySize=count;s.Texture2DArray.MipLevels=1;
        HR(d->CreateShaderResourceView(tex.Get(),&s,&srv));
        if(!depth){HR(d->CreateRenderTargetView(tex.Get(),nullptr,&rtv));return;}
        D3D11_DEPTH_STENCIL_VIEW_DESC z{};
        z.Format=DXGI_FORMAT_D32_FLOAT;z.ViewDimension=D3D11_DSV_DIMENSION_TEXTURE2DARRAY;
        z.Texture2DArray.ArraySize=count;
        HR(d->CreateDepthStencilView(tex.Get(),&z,&dsv));
        z.Texture2DArray.ArraySize=1;
        for(UINT i=0;i<count;i++){
            z.Texture2DArray.FirstArraySlice=i;
            HR(d->CreateDepthStencilView(tex.Get(),&z,&layer[i]));
        }
    }
};

// Single-scattering sky view table in kilometres. The two axes represent
// cosine to the sun and sine of elevation. Independent of either eye's FOV.
inline V skyRadiance(float mu,float elevation,float sunHeight){
    constexpr float planet=6360.f,top=6460.f;
    constexpr V rayleigh={.005802f,.013558f,.0331f};
    constexpr float mie=.003996f,g=.78f;
    float r=planet+.32f,h=max(.002f,elevation);
    float span=sqrtf(r*r*h*h+top*top-r*r)-r*h;
    float phaseR=.0596831f*(1+mu*mu);
    float phaseM=.0795775f*(1-g*g)/powf(max(.0001f,1+g*g-2*g*mu),1.5f);
    V radiance{},view{};
    for(int i=0;i<24;i++){
        float a=i/24.f,b=(i+1)/24.f,ds=(b*b-a*a)*span;
        float t=a*a*span+ds*.5f;
        float height=sqrtf(r*r+t*(2*r*h+t))-planet;
        float R=expf(-height/8.f),M=expf(-height/1.2f);
        float sm=(r*sunHeight+t*mu)/(planet+height);
        float air=8*R/max(.025f,sm),haze=1.2f*M/max(.018f,sm);
        auto step=[&](float beta,float& depth){
            float tau=(beta*R+mie*1.12f*M)*ds;
            float tr=expf(-depth-.5f*tau-beta*air-mie*1.12f*haze);
            depth+=tau;
            return (beta*R*phaseR+mie*M*phaseM)*tr*ds;
        };
        radiance+=V{step(rayleigh.x,view.x),step(rayleigh.y,view.y),step(rayleigh.z,view.z)};
    }
    return radiance*8.6f;
}
struct Environment {
    ComPtr<gpu::Buffer> settings;
    ComPtr<gpu::ShaderResourceView> ltc[2],sky;
    float elevation=-1;
    Lighting data;
    static void upload(gpu::Device* d,UINT w,UINT h,const void* bytes,gpu::ShaderResourceView** result){
        D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.MipLevels=t.SampleDesc.Count=t.ArraySize=1;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE;t.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;
        t.Usage=D3D11_USAGE_IMMUTABLE;
        D3D11_SUBRESOURCE_DATA src{bytes,w*16,0};
        ComPtr<gpu::Texture2D> image;HR(d->CreateTexture2D(&t,&src,&image));
        HR(d->CreateShaderResourceView(image.Get(),nullptr,result));
    }
    void setup(gpu::Device*d,const fs::path& tables){
        std::ifstream f(tables,std::ios::binary);
        vector<Vec4> texels(64*64);
        for(auto& map:ltc){
            if(!f.read(reinterpret_cast<char*>(texels.data()),65536))throw std::runtime_error("Missing LTC coefficients");
            upload(d,64,64,texels.data(),&map);
        }
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=sizeof(Lighting);desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        HR(d->CreateBuffer(&desc,nullptr,&settings));
    }
    void begin(gpu::Device*d,gpu::DeviceContext*c,float sunHeight){
        if(fabsf(sunHeight-elevation)>.001f){
            elevation=sunHeight;
            vector<Vec4> table(128*48);
            for(int y=0;y<48;y++)for(int x=0;x<128;x++){
                float u=x/127.f,v=y/47.f;
                table[x+128*y]={skyRadiance(1-2*u*u,v*v,elevation),1};
            }
            upload(d,128,48,table.data(),sky.ReleaseAndGetAddressOf());
        }
        gpu::ShaderResourceView* maps[]={ltc[0].Get(),ltc[1].Get(),sky.Get()};
        c->PSSetShaderResources(20,3,maps);
        c->PSSetConstantBuffers(3,1,settings.GetAddressOf());
        c->VSSetConstantBuffers(3,1,settings.GetAddressOf());
        c->CSSetConstantBuffers(3,1,settings.GetAddressOf());
    }
    void apply(gpu::DeviceContext*c){
        c->UpdateSubresource(settings.Get(),0,nullptr,&data,0,0);
    }
};

struct SpecularFilter {
    ComPtr<gpu::ComputeShader> shader;
    ComPtr<gpu::Buffer> cb;
    ComPtr<gpu::Texture2D> temp;
    ComPtr<gpu::ShaderResourceView> source;
    ComPtr<gpu::SamplerState> sampler;
    UINT levels=0,size=0;
    void init(gpu::Device*d,UINT width,const fs::path& path,ShaderCache& cache){
        size=width;levels=1;for(UINT n=width;n>1;n/=2)levels++;
        auto blob=cache.compile(path,"Prefilter","cs_5_0");
        HR(d->CreateComputeShader(blob->GetBufferPointer(),blob->GetBufferSize(),nullptr,&shader));
        D3D11_BUFFER_DESC desc{};desc.ByteWidth=16;desc.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        HR(d->CreateBuffer(&desc,nullptr,&cb));
        D3D11_TEXTURE2D_DESC t{};t.Width=t.Height=size;t.ArraySize=6;t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        t.MiscFlags=D3D11_RESOURCE_MISC_TEXTURECUBE|D3D11_RESOURCE_MISC_GENERATE_MIPS;
        HR(d->CreateTexture2D(&t,nullptr,&temp));
        D3D11_SHADER_RESOURCE_VIEW_DESC cube{};
        cube.Format=t.Format;cube.ViewDimension=D3D11_SRV_DIMENSION_TEXTURECUBE;
        cube.TextureCube.MipLevels=levels;
        HR(d->CreateShaderResourceView(temp.Get(),&cube,&source));
        D3D11_SAMPLER_DESC sm{};sm.AddressU=sm.AddressV=sm.AddressW=D3D11_TEXTURE_ADDRESS_CLAMP;
        sm.ComparisonFunc=D3D11_COMPARISON_NEVER;sm.MaxLOD=D3D11_FLOAT32_MAX;
        sm.Filter=D3D11_FILTER_MIN_MAG_MIP_LINEAR;HR(d->CreateSamplerState(&sm,&sampler));
    }
    void run(gpu::DeviceContext*c,gpu::Texture2D* atlas,UINT cube){
        ComPtr<gpu::Device> d;c->GetDevice(&d);
        for(UINT i=0;i<6;i++)c->CopySubresourceRegion(temp.Get(),i*levels,0,0,0,
                                    atlas,(cube*6+i)*levels,nullptr);
        c->GenerateMips(source.Get());
        c->CSSetShader(shader.Get(),nullptr,0);c->CSSetSamplers(0,1,sampler.GetAddressOf());
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());c->CSSetShaderResources(0,1,source.GetAddressOf());
        for(UINT mip=1;mip<levels;mip++){
            UINT width=size>>mip;
            struct {UINT side,samples;float r,size;} params{width,size<100?16u:48u,float(mip)/(levels-1),float(size)};
            c->UpdateSubresource(cb.Get(),0,nullptr,&params,0,0);
            D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
            u.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2DARRAY;u.Texture2DArray={mip,cube*6,6};
            ComPtr<gpu::UnorderedAccessView> target;
            HR(d->CreateUnorderedAccessView(atlas,&u,&target));
            c->CSSetUnorderedAccessViews(0,1,target.GetAddressOf(),nullptr);
            c->Dispatch((width+7)/8,(width+7)/8,6);
            gpu::UnorderedAccessView* none=nullptr;c->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        }
        gpu::ShaderResourceView* empty=nullptr;c->CSSetShaderResources(0,1,&empty);
        c->CSSetShader(nullptr,nullptr,0);
    }
};
}
