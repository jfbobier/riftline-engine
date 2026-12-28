// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "focus_gpu.hpp"
namespace rift::radiance {
struct Weather {
    struct Particle {V p;float age;V velocity;float ground;};
    static constexpr UINT maxSparks=1024,maxRain=4096;
    GpuList<Particle,maxSparks> sparks;
    ComPtr<gpu::ComputeShader> compute;
    ComPtr<gpu::VertexShader> vs;
    ComPtr<gpu::PixelShader> ps;
    ComPtr<gpu::ShaderResourceView> positions;
    ComPtr<gpu::UnorderedAccessView> dest;
    ComPtr<gpu::BlendState> blend;
    ComPtr<gpu::DepthStencilState> depth;
    UINT count=0;
    void init(gpu::Device*d,const fs::path& file,bool paired,ShaderCache& cache){
        sparks.init(d);
        auto cs=cache.compile(file,"WeatherCS","cs_5_0",paired);
        auto vert=cache.compile(file,"WeatherVS","vs_5_0",paired);
        auto pixel=cache.compile(file,"WeatherPS","ps_5_0",paired);
        HR(d->CreateComputeShader(cs->GetBufferPointer(),cs->GetBufferSize(),nullptr,&compute));
        HR(d->CreateVertexShader(vert->GetBufferPointer(),vert->GetBufferSize(),nullptr,&vs));
        HR(d->CreatePixelShader(pixel->GetBufferPointer(),pixel->GetBufferSize(),nullptr,&ps));
        D3D11_BUFFER_DESC b{};b.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=sizeof(Particle);
        b.ByteWidth=(maxRain+maxSparks)*sizeof(Particle);
        ComPtr<gpu::Buffer> points;HR(d->CreateBuffer(&b,nullptr,&points));
        HR(d->CreateShaderResourceView(points.Get(),nullptr,&positions));
        HR(d->CreateUnorderedAccessView(points.Get(),nullptr,&dest));
        D3D11_BLEND_DESC desc{};auto& a=desc.RenderTarget[0];
        a.BlendEnable=TRUE;a.SrcBlend=a.DestBlend=a.SrcBlendAlpha=a.DestBlendAlpha=D3D11_BLEND_ONE;
        a.BlendOp=a.BlendOpAlpha=D3D11_BLEND_OP_ADD;a.RenderTargetWriteMask=D3D11_COLOR_WRITE_ENABLE_ALL;
        HR(d->CreateBlendState(&desc,&blend));
        D3D11_DEPTH_STENCIL_DESC z{};z.DepthEnable=TRUE;z.DepthFunc=D3D11_COMPARISON_LESS_EQUAL;
        HR(d->CreateDepthStencilState(&z,&depth));
    }
    void simulate(gpu::DeviceContext*c,Environment& env,gpu::Buffer* globals,
                  gpu::ShaderResourceView* roofs,gpu::SamplerState* nearest,
                  const vector<Particle>& births,UINT rain){
        env.data.dropCount=min(maxRain,rain);env.data.sparkCount=UINT(births.size());
        count=env.data.dropCount+env.data.sparkCount;
        if(!count)return;
        env.apply(c);
        sparks.bind(c,births,23);
        gpu::ShaderResourceView* inputs[]={sparks.view.Get(),roofs};
        c->CSSetConstantBuffers(0,1,&globals);c->CSSetSamplers(3,1,&nearest);
        c->CSSetShaderResources(23,2,inputs);c->CSSetUnorderedAccessViews(0,1,dest.GetAddressOf(),nullptr);
        c->CSSetShader(compute.Get(),nullptr,0);c->Dispatch((count+63)/64,1,1);
        gpu::UnorderedAccessView* none=nullptr;c->CSSetUnorderedAccessViews(0,1,&none,nullptr);
        inputs[0]=inputs[1]=nullptr;c->CSSetShaderResources(23,2,inputs);c->PSSetShaderResources(23,1,inputs);
        c->CSSetShader(nullptr,nullptr,0);
    }
    void draw(gpu::DeviceContext*c,UINT eyes){
        if(!count)return;
        c->OMSetBlendState(blend.Get(),nullptr,~0u);c->OMSetDepthStencilState(depth.Get(),0);
        c->VSSetShaderResources(25,1,positions.GetAddressOf());
        c->IASetInputLayout(nullptr);c->VSSetShader(vs.Get(),nullptr,0);c->PSSetShader(ps.Get(),nullptr,0);
        c->DrawInstanced(6,count*eyes,0,0);
        gpu::ShaderResourceView* none=nullptr;c->VSSetShaderResources(25,1,&none);
        c->OMSetBlendState(nullptr,nullptr,~0u);
    }
};
}
