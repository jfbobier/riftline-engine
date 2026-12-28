// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "focus.hpp"
#include "radiance.hpp"
namespace rift {
template<class T,UINT Count> struct GpuList {
    ComPtr<gpu::Buffer> buffer;
    ComPtr<gpu::ShaderResourceView> view;
    void init(gpu::Device* d){
        D3D11_BUFFER_DESC b{};
        b.ByteWidth=sizeof(T)*Count;b.StructureByteStride=sizeof(T);
        b.BindFlags=D3D11_BIND_SHADER_RESOURCE;b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        b.Usage=D3D11_USAGE_DYNAMIC;b.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        HR(d->CreateBuffer(&b,nullptr,&buffer));
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};
        s.ViewDimension=D3D11_SRV_DIMENSION_BUFFER;s.Buffer.NumElements=Count;
        HR(d->CreateShaderResourceView(buffer.Get(),&s,&view));
    }
    void bind(gpu::DeviceContext* ctx,const vector<T>& v,UINT slot){
        if(v.size()>Count)throw std::out_of_range("Lighting buffer capacity");
        if(!v.empty()){
            D3D11_MAPPED_SUBRESOURCE mapped{};
            HR(ctx->Map(buffer.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&mapped));
            memcpy(mapped.pData,v.data(),v.size()*sizeof(T));ctx->Unmap(buffer.Get(),0);
        }
        ctx->PSSetShaderResources(slot,1,view.GetAddressOf());
    }
};
struct ClusterPass {
    LightGrid grid;
    GpuList<LightGrid::Cell,LightGrid::N> cells;
    GpuList<LocalLight,LightGrid::limit> sources;
    GpuList<Impact,Impacts::capacity> decals;
    void init(gpu::Device*d){cells.init(d);sources.init(d);decals.init(d);}
    void bind(gpu::DeviceContext* c,const Impacts& hits){
        grid.project(hits);
        cells.bind(c,grid.cells,16);sources.bind(c,grid.lights,17);decals.bind(c,hits.marks,18);
    }
};

// Fixed-size pool for the current section. Capture one static face per frame.
// Each complete cube is exposed atomically after its last face and mip chain.
struct ProbeBank {
    static constexpr UINT count=6;
    struct Box {V centre;float ready;V half;float unused;};
    vector<Box> boxes=vector<Box>(count);
    GpuList<Box,count> params;
    UINT size=0,face=0;
    radiance::SpecularFilter filter;
    bool useGGX=false;
    ComPtr<gpu::Texture2D> cube;
    ComPtr<gpu::ShaderResourceView> array,one[count];
    ComPtr<gpu::RenderTargetView> target[count*6];
    ComPtr<gpu::DepthStencilView> depth;
    void init(gpu::Device*d,UINT side,const fs::path& filterShader={},ShaderCache* cache=nullptr){
        if(!filterShader.empty()){
            ShaderCache direct;
            filter.init(d,side,filterShader,cache?*cache:direct);useGGX=true;
        }
        size=side;params.init(d);
        D3D11_TEXTURE2D_DESC t{};
        t.Width=t.Height=size;t.ArraySize=6*count;t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_R16G16B16A16_FLOAT;
        t.BindFlags=D3D11_BIND_RENDER_TARGET|D3D11_BIND_SHADER_RESOURCE;
        if(useGGX)t.BindFlags|=D3D11_BIND_UNORDERED_ACCESS;
        t.MiscFlags=D3D11_RESOURCE_MISC_TEXTURECUBE|D3D11_RESOURCE_MISC_GENERATE_MIPS;
        HR(d->CreateTexture2D(&t,nullptr,&cube));
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=t.Format;
        s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURECUBEARRAY;
        s.TextureCubeArray.NumCubes=count;s.TextureCubeArray.MipLevels=UINT(-1);
        HR(d->CreateShaderResourceView(cube.Get(),&s,&array));
        for(UINT i=0;i<count;i++){
            s.TextureCubeArray.First2DArrayFace=i*6;s.TextureCubeArray.NumCubes=1;
            HR(d->CreateShaderResourceView(cube.Get(),&s,&one[i]));
        }
        for(UINT i=0;i<6*count;i++){
            D3D11_RENDER_TARGET_VIEW_DESC rt{};rt.Format=t.Format;
            rt.ViewDimension=D3D11_RTV_DIMENSION_TEXTURE2DARRAY;
            rt.Texture2DArray.FirstArraySlice=i;rt.Texture2DArray.ArraySize=1;
            HR(d->CreateRenderTargetView(cube.Get(),&rt,&target[i]));
        }
        t.ArraySize=t.MipLevels=1;t.Format=DXGI_FORMAT_D32_FLOAT;
        t.BindFlags=D3D11_BIND_DEPTH_STENCIL;t.MiscFlags=0;
        ComPtr<gpu::Texture2D> z;HR(d->CreateTexture2D(&t,nullptr,&z));
        HR(d->CreateDepthStencilView(z.Get(),nullptr,&depth));
    }
    static Frame camera(V p,UINT i){
        // D3D cube addressing, with positive view Y pointing towards the top.
        constexpr V forward[]={X,{-1,0,0},Y,{0,-1,0},Z,{0,0,-1}};
        V up=i==2?-Z:i==3?Z:Y;
        return {p,cross(up,forward[i]),up,-forward[i]};
    }
    void reset(){face=0;for(auto& b:boxes)b.ready=0;}
    template<class Draw> void bake(gpu::DeviceContext*c,UINT budget,Draw draw){
        gpu::ShaderResourceView* none=nullptr;
        c->PSSetShaderResources(15,1,&none);
        bool instant=budget>=count*6;
        for(auto& box:boxes)if(box.ready>0)box.ready=min(1.f,box.ready+.09f);
        for(;budget&&face<count*6;--budget,++face){
            UINT i=face/6;
            draw(camera(boxes[i].centre,face%6),target[face].Get(),depth.Get(),size);
            c->OMSetRenderTargets(0,nullptr,nullptr);
            if(face%6==5){
                if(useGGX)filter.run(c,cube.Get(),i);
                else c->GenerateMips(one[i].Get());
                boxes[i].ready=instant?1.f:.09f;
            }
        }
        params.bind(c,boxes,19);
        c->PSSetShaderResources(15,1,array.GetAddressOf());
    }
};
}
