// SPDX-License-Identifier: MIT
#pragma once
#include "../shader_cache.hpp"
#include "../budget.hpp"
#include <d3d11_3.h>
#include <d3d12.h>
#include <d3d12shader.h>
#include <dxgi1_6.h>
#include <map>
#include <tuple>
#include <atomic>
#include <bit>

namespace gpu {
// The shared renderer supplies a small set of familiar input descriptions.
// All storage, command recording, binding and submission here use D3D12.
struct Ref {
    unsigned refs=1;
    ULONG AddRef(){return ++refs;}
    ULONG Release(){auto n=--refs;if(!n)delete this;return n;}
    virtual ~Ref()=default;
};
struct Shader:Ref {
    vector<BYTE> data;
    UINT used=0,writes=0,cb=0;
    D3D12_SHADER_BYTECODE bytes()const{return {data.data(),data.size()};}
    void init(const void* p,SIZE_T n){
        auto src=static_cast<const BYTE*>(p);data.assign(src,src+n);
        ComPtr<ID3D12ShaderReflection> reflection;
        HR(D3DReflect(p,n,IID_PPV_ARGS(&reflection)));
        D3D12_SHADER_DESC desc{};HR(reflection->GetDesc(&desc));
        for(UINT i=0;i<desc.BoundResources;i++){
            D3D12_SHADER_INPUT_BIND_DESC b{};HR(reflection->GetResourceBindingDesc(i,&b));
            if(b.Type==D3D_SIT_SAMPLER)continue;
            if(b.BindPoint>=32||b.BindCount!=1)throw std::runtime_error("Shader outside Riftline root signature");
            auto bit=1u<<b.BindPoint;
            if(b.Type==D3D_SIT_CBUFFER)cb|=bit;
            else if(b.Type==D3D_SIT_TEXTURE||b.Type==D3D_SIT_STRUCTURED||b.Type==D3D_SIT_BYTEADDRESS)used|=bit;
            else writes|=bit;
        }
        if(cb>=16||writes>=8)throw std::runtime_error("Unexpected shader outputs");
    }
};
using VertexShader=Shader;using PixelShader=Shader;using ComputeShader=Shader;
struct InputLayout:Ref {vector<D3D12_INPUT_ELEMENT_DESC> elements;};
struct DepthStencilState:Ref {D3D11_DEPTH_STENCIL_DESC desc{};};
struct BlendState:Ref {};
struct RasterizerState:Ref {};
struct SamplerState:Ref {};
using State=D3D12_RESOURCE_STATES;
constexpr auto readState=D3D12_RESOURCE_STATE_ALL_SHADER_RESOURCE;
struct Resource:Ref {
    ComPtr<ID3D12Resource> mem;
    D3D11_TEXTURE2D_DESC info{};
    D3D11_BUFFER_DESC buffer{};
    bool volume=false,upload=false;
    UINT offset=0,pitch=0;
    State state=D3D12_RESOURCE_STATE_COMMON;
    void GetDesc(D3D11_TEXTURE2D_DESC* dst){*dst=info;}
    D3D12_GPU_VIRTUAL_ADDRESS address()const{return mem->GetGPUVirtualAddress()+offset;}
};
using Texture2D=Resource;using Texture3D=Resource;using Buffer=Resource;
struct View:Ref {
    ComPtr<Resource> r;
    D3D12_SHADER_RESOURCE_VIEW_DESC srv{};
    D3D12_UNORDERED_ACCESS_VIEW_DESC uav{};
    D3D12_RENDER_TARGET_VIEW_DESC rt{};
    D3D12_DEPTH_STENCIL_VIEW_DESC z{};
    void GetDesc(D3D11_SHADER_RESOURCE_VIEW_DESC* d){
        *d={};d->Format=srv.Format;
        d->ViewDimension=D3D11_SRV_DIMENSION_TEXTURE2DARRAY;
        d->Texture2DArray.ArraySize=srv.Texture2DArray.ArraySize;
        d->Texture2DArray.MipLevels=srv.Texture2DArray.MipLevels;
    }
};
using ShaderResourceView=View;using RenderTargetView=View;using DepthStencilView=View;using UnorderedAccessView=View;
struct Heap {
    ComPtr<ID3D12DescriptorHeap> mem;UINT step=0;
    void init(ID3D12Device* d,D3D12_DESCRIPTOR_HEAP_TYPE type,UINT n,bool visible=false){
        D3D12_DESCRIPTOR_HEAP_DESC h{type,n,visible?D3D12_DESCRIPTOR_HEAP_FLAG_SHADER_VISIBLE:D3D12_DESCRIPTOR_HEAP_FLAG_NONE,0};
        HR(d->CreateDescriptorHeap(&h,IID_PPV_ARGS(&mem)));step=d->GetDescriptorHandleIncrementSize(type);
    }
    auto cpu(UINT i=0)const{auto h=mem->GetCPUDescriptorHandleForHeapStart();h.ptr+=i*step;return h;}
    auto gpu(UINT i=0)const{auto h=mem->GetGPUDescriptorHandleForHeapStart();h.ptr+=i*step;return h;}
};
struct Page {
    ComPtr<ID3D12Resource> mem;UINT length=0,offset=0;BYTE* bytes=nullptr;
};
struct Slot {
    ComPtr<ID3D12CommandAllocator> allocator,asyncAllocator;
    vector<Page> pages;
    vector<Heap> tables;
    vector<ComPtr<ID3D12Resource>> live;
    UINT heap=0,used=0;
    UINT64 fence=0;
    bool timed=false,asyncUsed=false;
};
struct Bindings {
    ComPtr<View> srv[32],uav[3];
    ComPtr<Buffer> cb[4];
};
inline auto transition(ID3D12Resource* resource,State old,State next,UINT sub=D3D12_RESOURCE_BARRIER_ALL_SUBRESOURCES){
    D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_TRANSITION;
    b.Transition={resource,sub,old,next};return b;
}
}
