// SPDX-License-Identifier: MIT
#pragma once
#include "objects.hpp"
namespace gpu {
struct Device:Ref {
    ComPtr<ID3D12Device> d;
    ComPtr<ID3D12CommandQueue> queue,asyncQueue;
    ComPtr<ID3D12GraphicsCommandList> list,asyncList;
    ComPtr<ID3D12GraphicsCommandList5> rateList;
    ComPtr<ID3D12Fence> done,asyncDone;
    ComPtr<ID3D12RootSignature> signature;
    ComPtr<ID3D12CommandSignature> indirect;
    ComPtr<ID3D12QueryHeap> queries;
    ComPtr<ID3D12Resource> readings;
    UINT64 frequency=0,ticket=0,asyncTicket=0,prior=0;
    HANDLE event=nullptr;
    UINT frame=0,tile=0,asyncCount=0;
    bool loading=true;
    Slot slots[3];
    Slot& slot(){return slots[frame];}
    Heap rtv,dsv,blank;
    ComPtr<Shader> vs,ps,cs,mipVS,mipPS;
    ComPtr<View> color,depth;
    ComPtr<InputLayout> layout;
    ComPtr<DepthStencilState> depthMode;
    ComPtr<BlendState> additive;
    ComPtr<Buffer> vb,ib;
    UINT stride=0,vbOffset=0,ibOffset=0;
    DXGI_FORMAT ibFormat=DXGI_FORMAT_R32_UINT;
    Bindings graphics,compute;
    D3D12_VIEWPORT viewport{};
    bool asyncPending=false,allowAsync=true,allowVRS=true;
    ComPtr<Resource> rates;
    UINT mapW=0,mapH=0;
    using Key=std::tuple<Shader*,Shader*,InputLayout*,DepthStencilState*,bool,DXGI_FORMAT,DXGI_FORMAT>;
    std::map<Key,ComPtr<ID3D12PipelineState>> pipes;
    std::map<Shader*,ComPtr<ID3D12PipelineState>> kernels;
    void GetDevice(Device** out){*out=this;AddRef();}
    D3D_FEATURE_LEVEL level=D3D_FEATURE_LEVEL_11_0;
    D3D_FEATURE_LEVEL GetFeatureLevel()const{return level;}
    void queryLevel(ID3D12Device* device){
        const D3D_FEATURE_LEVEL levels[]={D3D_FEATURE_LEVEL_12_2,D3D_FEATURE_LEVEL_12_1,
            D3D_FEATURE_LEVEL_12_0,D3D_FEATURE_LEVEL_11_1,D3D_FEATURE_LEVEL_11_0};
        D3D12_FEATURE_DATA_FEATURE_LEVELS request{UINT(std::size(levels)),levels,level};
        if(SUCCEEDED(device->CheckFeatureSupport(D3D12_FEATURE_FEATURE_LEVELS,&request,sizeof request)))
            level=request.MaxSupportedFeatureLevel;
    }
    HRESULT CheckFeatureSupport(D3D11_FEATURE,void* out,UINT){
        D3D12_FEATURE_DATA_D3D12_OPTIONS o{};
        auto hr=d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS,&o,sizeof o);
        static_cast<D3D11_FEATURE_DATA_D3D11_OPTIONS3*>(out)->VPAndRTArrayIndexFromAnyShaderFeedingRasterizer=o.VPAndRTArrayIndexFromAnyShaderFeedingRasterizerSupportedWithoutGSEmulation;
        return hr;
    }
    void init(ID3D12Device* device,ID3D12CommandQueue* direct,rift::ShaderCache& cache){
        d=device;queue=direct;
        event=CreateEventW(nullptr,FALSE,FALSE,nullptr);
        if(!event)throw std::runtime_error("D3D12 event");
        HR(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&done)));
        HR(d->CreateFence(0,D3D12_FENCE_FLAG_NONE,IID_PPV_ARGS(&asyncDone)));
        D3D12_COMMAND_QUEUE_DESC q{};q.Type=D3D12_COMMAND_LIST_TYPE_COMPUTE;
        HR(d->CreateCommandQueue(&q,IID_PPV_ARGS(&asyncQueue)));
        for(auto& s:slots){
            HR(d->CreateCommandAllocator(D3D12_COMMAND_LIST_TYPE_DIRECT,IID_PPV_ARGS(&s.allocator)));
            HR(d->CreateCommandAllocator(q.Type,IID_PPV_ARGS(&s.asyncAllocator)));
        }
        HR(d->CreateCommandList(0,D3D12_COMMAND_LIST_TYPE_DIRECT,slot().allocator.Get(),nullptr,IID_PPV_ARGS(&list)));

        HR(d->CreateCommandList(0,q.Type,slot().asyncAllocator.Get(),nullptr,IID_PPV_ARGS(&asyncList)));
        HR(asyncList->Close());
        D3D12_FEATURE_DATA_D3D12_OPTIONS6 ratesInfo{};
        if(SUCCEEDED(d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS6,&ratesInfo,sizeof ratesInfo))&&
           ratesInfo.VariableShadingRateTier>=D3D12_VARIABLE_SHADING_RATE_TIER_2&&SUCCEEDED(list.As(&rateList)))
            tile=ratesInfo.ShadingRateImageTileSize;
        rtv.init(d.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_RTV,1);
        dsv.init(d.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_DSV,1);
        blank.init(d.Get(),D3D12_DESCRIPTOR_HEAP_TYPE_CBV_SRV_UAV,35);
        D3D12_SHADER_RESOURCE_VIEW_DESC nullSrv{};nullSrv.Format=DXGI_FORMAT_R8G8B8A8_UNORM;
        nullSrv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        nullSrv.ViewDimension=D3D12_SRV_DIMENSION_TEXTURE2D;nullSrv.Texture2D.MipLevels=1;
        for(UINT i=0;i<32;i++)d->CreateShaderResourceView(nullptr,&nullSrv,blank.cpu(i));
        D3D12_UNORDERED_ACCESS_VIEW_DESC nullU{};nullU.Format=DXGI_FORMAT_R32_UINT;nullU.ViewDimension=D3D12_UAV_DIMENSION_TEXTURE2D;
        for(UINT i=32;i<35;i++)d->CreateUnorderedAccessView(nullptr,nullptr,&nullU,blank.cpu(i));
        D3D12_DESCRIPTOR_RANGE ranges[]={{D3D12_DESCRIPTOR_RANGE_TYPE_SRV,32,0,0,0},{D3D12_DESCRIPTOR_RANGE_TYPE_UAV,3,0,0,32}};
        D3D12_ROOT_PARAMETER params[5]{};
        for(UINT i=0;i<4;i++){params[i].ParameterType=D3D12_ROOT_PARAMETER_TYPE_CBV;params[i].Descriptor.ShaderRegister=i;}
        params[4].ParameterType=D3D12_ROOT_PARAMETER_TYPE_DESCRIPTOR_TABLE;
        params[4].DescriptorTable={2,ranges};
        D3D12_STATIC_SAMPLER_DESC sam[4]{};
        for(UINT i=0;i<4;i++){
            auto& a=sam[i];a.ShaderRegister=i;a.MaxLOD=D3D12_FLOAT32_MAX;a.MaxAnisotropy=1;
            a.AddressU=a.AddressV=a.AddressW=i?D3D12_TEXTURE_ADDRESS_MODE_CLAMP:D3D12_TEXTURE_ADDRESS_MODE_WRAP;
            a.Filter=i==3?D3D12_FILTER_MIN_MAG_MIP_POINT:i==2?D3D12_FILTER_COMPARISON_MIN_MAG_LINEAR_MIP_POINT:D3D12_FILTER_MIN_MAG_MIP_LINEAR;
            a.ComparisonFunc=D3D12_COMPARISON_FUNC_LESS_EQUAL;
        }
        D3D12_ROOT_SIGNATURE_DESC rootDesc{5,params,4,sam,D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT};
        ComPtr<ID3DBlob> blob,error;
        HR(D3D12SerializeRootSignature(&rootDesc,D3D_ROOT_SIGNATURE_VERSION_1,&blob,&error));
        HR(d->CreateRootSignature(0,blob->GetBufferPointer(),blob->GetBufferSize(),IID_PPV_ARGS(&signature)));
        D3D12_INDIRECT_ARGUMENT_DESC arg{};arg.Type=D3D12_INDIRECT_ARGUMENT_TYPE_DRAW_INDEXED;
        D3D12_COMMAND_SIGNATURE_DESC cmd{20,1,&arg,0};HR(d->CreateCommandSignature(&cmd,nullptr,IID_PPV_ARGS(&indirect)));
        D3D12_QUERY_HEAP_DESC h{D3D12_QUERY_HEAP_TYPE_TIMESTAMP,6,0};
        HR(d->CreateQueryHeap(&h,IID_PPV_ARGS(&queries)));HR(queue->GetTimestampFrequency(&frequency));
        readings=buffer(48,D3D12_HEAP_TYPE_READBACK,D3D12_RESOURCE_STATE_COPY_DEST);
        auto file=root/".."/".."/"engine"/"include"/"rift"/"d12"/"mips.hlsl";
        auto v=cache.compile(file,"MipsVS","vs_5_0"),p=cache.compile(file,"MipsPS","ps_5_0");
        HR(CreateVertexShader(v->GetBufferPointer(),v->GetBufferSize(),nullptr,&mipVS));
        HR(CreatePixelShader(p->GetBufferPointer(),p->GetBufferSize(),nullptr,&mipPS));
        trace<<"D3D12 direct queue, native graphics + compute, VRS tile "<<tile<<std::endl;
    }
    void wait(UINT64 value){
        if(!value||done->GetCompletedValue()>=value)return;
        HR(done->SetEventOnCompletion(value,event));
        if(WaitForSingleObject(event,30000)!=WAIT_OBJECT_0)throw std::runtime_error("D3D12 queue timeout");
        HR(d->GetDeviceRemovedReason());
    }
    void submit(){
        HR(list->Close());
        ID3D12CommandList* a[]={list.Get()};queue->ExecuteCommandLists(1,a);
        HR(queue->Signal(done.Get(),++ticket));slot().fence=ticket;
        HR(list->Reset(slot().allocator.Get(),nullptr));
    }
    void syncCompute(){
        if(!asyncPending)return;
        // Dispatch is independent of this frame's shadow and colour work.
        submit();HR(queue->Wait(asyncDone.Get(),asyncTicket));asyncPending=false;
    }
    void drain(){syncCompute();submit();wait(ticket);}
    ~Device(){
        if(queue&&done&&event){
            if(asyncPending)queue->Wait(asyncDone.Get(),asyncTicket);
            if(SUCCEEDED(queue->Signal(done.Get(),++ticket)))try{wait(ticket);}catch(...){}
        }
        if(event)CloseHandle(event);
    }
    double startFrame(){
        syncCompute();submit();prior=ticket;frame=(frame+1)%3;
        auto& s=slot();wait(s.fence);
        HR(s.allocator->Reset());HR(s.asyncAllocator->Reset());
        HR(list->Close());HR(list->Reset(s.allocator.Get(),nullptr));
        s.live.clear();s.heap=s.used=0;s.asyncUsed=false;
        if(frame==0&&loading){
            // The initial asset upload can be hundreds of MB. Reclaim its
            // pages and descriptor heaps as soon as the startup fence retires.
            s.pages.clear();s.tables.clear();loading=false;
        }
        for(auto& p:s.pages)p.offset=0;
        double elapsed=0;
        if(s.timed){
            UINT64* times=nullptr;D3D12_RANGE rd{frame*16u,frame*16u+16};
            HR(readings->Map(0,&rd,reinterpret_cast<void**>(&times)));
            auto a=times[frame*2],b=times[frame*2+1];D3D12_RANGE empty{};readings->Unmap(0,&empty);
            if(b>a)elapsed=double(b-a)*1000/frequency;
        }
        s.timed=false;
        list->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,frame*2);
        return elapsed;
    }
    void endFrame(){
        list->EndQuery(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,frame*2+1);
        list->ResolveQueryData(queries.Get(),D3D12_QUERY_TYPE_TIMESTAMP,frame*2,2,readings.Get(),frame*16);
        slot().timed=true;submit();
    }
    void retain(Resource* r){if(r&&r->mem)slot().live.push_back(r->mem);}
    void use(Resource* r,State state,ID3D12GraphicsCommandList* cmd=nullptr){
        if(!r||!r->mem)return;
        retain(r);if(r->upload)return;
        if(!cmd)cmd=list.Get();
        if(state==r->state){
            if(state==D3D12_RESOURCE_STATE_UNORDERED_ACCESS){
                D3D12_RESOURCE_BARRIER b{};b.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;b.UAV.pResource=r->mem.Get();
                cmd->ResourceBarrier(1,&b);
            }
            return;
        }
        auto b=transition(r->mem.Get(),r->state,state);cmd->ResourceBarrier(1,&b);r->state=state;
    }
    #include "storage.inl"
    #include "commands.inl"
};
using DeviceContext=Device;
}
