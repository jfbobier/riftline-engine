// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "packets.hpp"
#include "shader_cache.hpp"
namespace rift {
struct PacketData {
    UINT count=0;
    ComPtr<gpu::ShaderResourceView> cells,items;
    ComPtr<gpu::Buffer> index,args;
    ComPtr<gpu::UnorderedAccessView> output,commands;
    void init(gpu::Device* d,const Packets& p,UINT vertices){
        *this=PacketData{};
        if(p.leaves.empty()||p.leaves.size()>65535)return;
        count=UINT(p.leaves.size());
        auto immutable=[&](auto& v,gpu::ShaderResourceView** view){
            D3D11_BUFFER_DESC b{};b.Usage=D3D11_USAGE_IMMUTABLE;b.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;b.StructureByteStride=sizeof(v[0]);
            b.ByteWidth=UINT(v.size())*b.StructureByteStride;
            D3D11_SUBRESOURCE_DATA src{v.data()};
            ComPtr<gpu::Buffer> buf;HR(d->CreateBuffer(&b,&src,&buf));
            HR(d->CreateShaderResourceView(buf.Get(),nullptr,view));
        };
        immutable(p.parents,&cells);immutable(p.leaves,&items);
        auto raw=[&](UINT n,bool indirect,gpu::Buffer** buf,gpu::UnorderedAccessView** view){
            D3D11_BUFFER_DESC b{};b.ByteWidth=4*n;
            b.BindFlags=D3D11_BIND_UNORDERED_ACCESS|(indirect?0:D3D11_BIND_INDEX_BUFFER);
            b.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS|(indirect?D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS:0);
            HR(d->CreateBuffer(&b,nullptr,buf));
            D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;
            u.Format=DXGI_FORMAT_R32_TYPELESS;u.Buffer.NumElements=n;u.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_RAW;
            HR(d->CreateUnorderedAccessView(*buf,&u,view));
        };
        raw(vertices+count*3,false,&index,&output);raw(5,true,&args,&commands);
    }
};
struct SkinDraw {
    Bounds box;
    UINT start,count,pad0=0,pad1=0;
};
static_assert(sizeof(SkinDraw)==48);
struct Visibility {
    struct Lens { Bounds a{},b{};float f[4]{}; };
    struct Params {Lens camera[2];UINT count,eyes,w,h,test,tw,th,lod;};
    static_assert(sizeof(Params)==192);
    ComPtr<gpu::ComputeShader> coarsen,reduce,classify,prefix,expand;
    ComPtr<gpu::Buffer> cb;
    ComPtr<gpu::ShaderResourceView> tiles,coarse;
    ComPtr<gpu::UnorderedAccessView> dest,level2;
    static constexpr UINT maxSpans=1024;
    ComPtr<gpu::ComputeShader> skin;
    ComPtr<gpu::Buffer> spans,skinCommands;
    ComPtr<gpu::ShaderResourceView> spanView;
    ComPtr<gpu::UnorderedAccessView> spanDest;
    Params current{};
    bool enabled=true,lod=true;
    void init(gpu::Device* d,ShaderCache& cache,const fs::path& src){
        auto make=[&](const char* name,gpu::ComputeShader** result){
            auto code=cache.compile(src,name,"cs_5_0");
            HR(d->CreateComputeShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,result));
        };
        make("ActorCull",&skin);
        D3D11_BUFFER_DESC data{};data.ByteWidth=maxSpans*sizeof(SkinDraw);
        data.Usage=D3D11_USAGE_DYNAMIC;data.CPUAccessFlags=D3D11_CPU_ACCESS_WRITE;
        data.StructureByteStride=sizeof(SkinDraw);data.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        data.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_STRUCTURED;
        HR(d->CreateBuffer(&data,nullptr,&spans));
        HR(d->CreateShaderResourceView(spans.Get(),nullptr,&spanView));
        data={};data.ByteWidth=maxSpans*20;data.BindFlags=D3D11_BIND_UNORDERED_ACCESS;
        data.MiscFlags=D3D11_RESOURCE_MISC_BUFFER_ALLOW_RAW_VIEWS|D3D11_RESOURCE_MISC_DRAWINDIRECT_ARGS;
        HR(d->CreateBuffer(&data,nullptr,&skinCommands));
        D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=DXGI_FORMAT_R32_TYPELESS;
        u.ViewDimension=D3D11_UAV_DIMENSION_BUFFER;u.Buffer.Flags=D3D11_BUFFER_UAV_FLAG_RAW;u.Buffer.NumElements=maxSpans*5;
        HR(d->CreateUnorderedAccessView(skinCommands.Get(),&u,&spanDest));
        make("Reduce32",&coarsen);make("Reduce",&reduce);make("Classify",&classify);make("Prefix",&prefix);make("Expand",&expand);
        D3D11_BUFFER_DESC b{};b.ByteWidth=sizeof(Params);b.BindFlags=D3D11_BIND_CONSTANT_BUFFER;
        HR(d->CreateBuffer(&b,nullptr,&cb));
    }
    void resize(gpu::Device* d,UINT w,UINT h,UINT eyes){
        D3D11_TEXTURE2D_DESC t{};t.Width=(w+7)/8;t.Height=(h+7)/8;t.ArraySize=eyes;
        t.SampleDesc.Count=t.MipLevels=1;t.Format=DXGI_FORMAT_R32_FLOAT;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_UNORDERED_ACCESS;
        ComPtr<gpu::Texture2D> tex;HR(d->CreateTexture2D(&t,nullptr,&tex));
        D3D11_SHADER_RESOURCE_VIEW_DESC s{};s.Format=t.Format;s.ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        s.Texture2DArray.ArraySize=eyes;s.Texture2DArray.MipLevels=1;
        HR(d->CreateShaderResourceView(tex.Get(),&s,tiles.ReleaseAndGetAddressOf()));
        D3D11_UNORDERED_ACCESS_VIEW_DESC u{};u.Format=t.Format;u.ViewDimension=D3D11_UAV_DIMENSION_TEXTURE2DARRAY;
        u.Texture2DArray.ArraySize=eyes;
        HR(d->CreateUnorderedAccessView(tex.Get(),&u,dest.ReleaseAndGetAddressOf()));
        t.Width=(t.Width+3)/4;t.Height=(t.Height+3)/4;
        HR(d->CreateTexture2D(&t,nullptr,tex.ReleaseAndGetAddressOf()));
        HR(d->CreateShaderResourceView(tex.Get(),&s,coarse.ReleaseAndGetAddressOf()));
        HR(d->CreateUnorderedAccessView(tex.Get(),&u,level2.ReleaseAndGetAddressOf()));
    }
    gpu::Buffer* actors(gpu::DeviceContext* c,const vector<SkinDraw>& list){
        if(list.empty()||list.size()>maxSpans)return nullptr;
        D3D11_MAPPED_SUBRESOURCE map{};
        HR(c->Map(spans.Get(),0,D3D11_MAP_WRITE_DISCARD,0,&map));
        memcpy(map.pData,list.data(),list.size()*sizeof(SkinDraw));c->Unmap(spans.Get(),0);
        current.count=UINT(list.size());c->UpdateSubresource(cb.Get(),0,nullptr,&current,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
        c->CSSetShaderResources(2,1,tiles.GetAddressOf());c->CSSetShaderResources(4,1,spanView.GetAddressOf());
        c->CSSetUnorderedAccessViews(1,1,spanDest.GetAddressOf(),nullptr);
        c->CSSetShaderResources(5,1,coarse.GetAddressOf());
        c->CSSetShader(skin.Get(),nullptr,0);c->Dispatch((current.count+63)/64,1,1);
        gpu::UnorderedAccessView* ua=nullptr;gpu::ShaderResourceView* none[3]{};
        c->CSSetUnorderedAccessViews(1,1,&ua,nullptr);c->CSSetShaderResources(2,3,none);c->CSSetShaderResources(5,1,none);c->CSSetShader(nullptr,nullptr,0);
        return skinCommands.Get();
    }
    void dispatch(gpu::DeviceContext*c,PacketData& data,const Camera& eye,const Camera* other,
                  UINT w,UINT h,gpu::ShaderResourceView* z){
        Params p{};p.count=data.count;p.w=w;p.h=h;p.test=z!=nullptr;
        p.tw=(w+7)/8;p.th=(h+7)/8;p.eyes=other?2:1;p.lod=lod;
        for(UINT i=0;i<2;i++){
            const auto& a=i&&other?*other:eye;
            p.camera[i]={{a.pose.p,0,a.pose.x,0},{a.pose.y,0,a.pose.z,0},{a.l,a.r,a.b,a.t}};
        }
        current=p;
        c->IASetIndexBuffer(nullptr,DXGI_FORMAT_R32_UINT,0);
        c->UpdateSubresource(cb.Get(),0,nullptr,&p,0,0);
        c->CSSetConstantBuffers(0,1,cb.GetAddressOf());
        gpu::UnorderedAccessView* none[3]{};
        if(z){
            c->CSSetShaderResources(3,1,&z);
            c->CSSetUnorderedAccessViews(2,1,dest.GetAddressOf(),nullptr);
            c->CSSetShader(reduce.Get(),nullptr,0);c->Dispatch(p.tw,p.th,p.eyes);
            c->CSSetUnorderedAccessViews(2,1,none,nullptr);
            c->CSSetShaderResources(2,1,tiles.GetAddressOf());
            c->CSSetUnorderedAccessViews(2,1,level2.GetAddressOf(),nullptr);
            c->CSSetShader(coarsen.Get(),nullptr,0);c->Dispatch((p.tw+31)/32,(p.th+31)/32,p.eyes);
            c->CSSetUnorderedAccessViews(2,1,none,nullptr);
            c->CSSetShaderResources(5,1,coarse.GetAddressOf());
        }
        gpu::ShaderResourceView* in[]={data.cells.Get(),data.items.Get(),z?tiles.Get():nullptr,nullptr};
        c->CSSetShaderResources(0,4,in);
        gpu::UnorderedAccessView* out[]={data.output.Get(),data.commands.Get()};
        c->CSSetUnorderedAccessViews(0,2,out,nullptr);
        c->CSSetShader(classify.Get(),nullptr,0);c->Dispatch((p.count+31)/32,1,1);
        c->CSSetShader(prefix.Get(),nullptr,0);c->Dispatch(1,1,1);
        c->CSSetShader(expand.Get(),nullptr,0);c->Dispatch(p.count,1,1);
        c->CSSetUnorderedAccessViews(0,3,none,nullptr);
        gpu::ShaderResourceView* empty[4]{};c->CSSetShaderResources(0,4,empty);c->CSSetShaderResources(5,1,empty);
        c->CSSetShader(nullptr,nullptr,0);
    }
};
}
