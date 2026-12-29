// SPDX-License-Identifier: MIT
#pragma once
#include "mesh.hpp"
#include "gpu.hpp"
#include "focus.hpp"
#include "shader_cache.hpp"
#include "sdk/settings.hpp"
#ifdef RIFT_NATIVE12
#include "d12/inline.hpp"
#endif
namespace rift {
struct Transport {
    struct Lens {V p;float w;V x;float unused;V y;float h;V z;float pad;float bounds[4];};
    struct Light {V p;float radius;V rgb;float energy;};
    struct Params {
        Lens now,prev;
        UINT w,h,slice,mode;
        V sun;float pad;
        float density,unused[2],time;
        Light lights[8];
    };
    static_assert(sizeof(Params)==464&&sizeof(Vertex)==56);
    struct Eye {
        struct Surface {ComPtr<gpu::ShaderResourceView> view;ComPtr<gpu::UnorderedAccessView> out;};
        Surface ping[2];
        Lens camera{};
        int index=-1,scene=-1;
        UINT w=0,h=0;
        void resize(gpu::Device* d,UINT width,UINT height){
            if(w==width&&h==height)return;
            w=width;h=height;index=-1;
            for(auto& target:ping){
                D3D11_TEXTURE2D_DESC t{};t.Width=w;t.Height=h;t.MipLevels=t.SampleDesc.Count=t.ArraySize=1;
                t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
                t.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
                ComPtr<gpu::Texture2D> tex;
                HR(d->CreateTexture2D(&t,nullptr,&tex));
                D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=t.Format;
                s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
                s.Texture2DArray.MipLevels=s.Texture2DArray.ArraySize=1;
                HR(d->CreateShaderResourceView(tex.Get(),&s,target.view.ReleaseAndGetAddressOf()));
                D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=t.Format;
                u.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2DARRAY;u.Texture2DArray.ArraySize=1;
                HR(d->CreateUnorderedAccessView(tex.Get(),&u,target.out.ReleaseAndGetAddressOf()));
            }
        }
    } eyes[2];
    ComPtr<gpu::ComputeShader> kernel;
    ComPtr<gpu::Buffer> cb;
    bool ultra=false;
    UINT dispatches=0,accelerated=0;
#ifdef RIFT_NATIVE12
    InlineRays rt;
#endif
    bool init(gpu::Device*d,ShaderCache& cache,const fs::path& directory,bool request){
        auto code=cache.compile(directory/"transport.hlsl","TransportCS","cs_5_0");
        HR(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&kernel));
        D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(Params);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        HR(d->CreateBuffer(&b,nullptr,&cb));
#ifdef RIFT_NATIVE12
        if(request)ultra=rt.initialize(d,directory/"d12"/"transport.dxil");
#else
        (void)request;
#endif
        if(request)trace<<(ultra?"RTX Ultra ready":"RTX Ultra unavailable, raster transport")<<std::endl;
        return ultra;
    }
    gpu::ShaderResourceView* render(gpu::Device* d,gpu::DeviceContext* c,const sdk::Options& o,
        gpu::ShaderResourceView* image,gpu::ShaderResourceView* depth,gpu::ShaderResourceView* field,
        gpu::SamplerState* sampler,gpu::Buffer* vertices,UINT count,const LightGrid& grid,
        const Camera& cam,V sun,float time,float density,int section,UINT slice,UINT id,UINT w,UINT h,bool reset){
        if((!o.reflected&&(!o.volumes||density==0)&&!o.ultra)||!kernel)return nullptr;
        Eye& eye=eyes[id%2];
        UINT scale=o.low?4:o.ultra?2:3;
        eye.resize(d,(w+scale-1)/scale,(h+scale-1)/scale);
        Params p{};
        p.now={cam.pose.p,float(w),cam.pose.x,0,cam.pose.y,float(h),cam.pose.z,0,{cam.l,cam.r,cam.b,cam.t}};
        p.prev=eye.camera;
        p.w=eye.w;p.h=eye.h;p.slice=slice;p.sun=sun;p.time=time;p.density=density;
        bool valid=!reset&&eye.index>=0&&section==eye.scene&&length(p.now.p-eye.camera.p)<.8f&&dot(p.now.z,eye.camera.z)>.91f;
        p.mode=(o.reflected?1:0)|(o.volumes&&density>0?2:0)|(valid?4:0)|(o.gi?8:0)|(o.low?16:0);
        int n=0;
        for(auto& q:grid.lights){
            if(n==8)break;
            if(length(q.p-p.now.p)>24.f)continue;
            p.lights[n++]={q.p,q.radius,q.rgb,max({q.rgb.x,q.rgb.y,q.rgb.z})};
        }
        c->UpdateSubresource(cb.Get(),0,nullptr,&p,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
        c->CSSetSamplers(1,1,&sampler);
        int index=eye.index==0?1:0;
        auto& out=eye.ping[index];
        gpu::ShaderResourceView* src[]={image,depth,field,eye.ping[1-index].view.Get()};
        c->CSSetShaderResources(0,4,src);
        c->CSSetUnorderedAccessViews(0,1,out.out.GetAddressOf(),nullptr);
#ifdef RIFT_NATIVE12
        if(o.ultra&&ultra){
            try{ultra=rt.install(d,vertices,count);}
            catch(const std::exception& ex){trace<<"Ray acceleration fallback "<<ex.what()<<std::endl;ultra=false;}
        }
        if(o.ultra&&ultra){rt.traceView(d,eye.w,eye.h);++accelerated;}
        else
#else
        (void)vertices;(void)count;
#endif
        {
            c->CSSetShader(kernel.Get(),nullptr,0);
            c->Dispatch((eye.w+7)/8,(eye.h+7)/8,1);
        }
        gpu::ShaderResourceView* empty[4]{};gpu::UnorderedAccessView* none=nullptr;
        c->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        c->CSSetShaderResources(0,4,empty);c->CSSetShader(nullptr,nullptr,0);
        eye.index=index;eye.scene=section;eye.camera=p.now;++dispatches;
        return out.view.Get();
    }
};
}
