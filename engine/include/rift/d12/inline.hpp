// SPDX-License-Identifier: MIT
#pragma once
#include "device.hpp"
namespace rift {
// The native DXR branch builds a BLAS over the immutable high detail
// triangle stream. One identity instance is sufficient for a static section.
struct InlineRays {
    ComPtr<ID3D12Device5> rayDevice;
    ComPtr<ID3D12GraphicsCommandList4> cmds;
    ComPtr<ID3D12Resource> blas,tlas;
    ComPtr<ID3D12PipelineState> pipeline;
    ComPtr<gpu::Buffer> geometry;
    UINT count=0;
    bool initialize(gpu::Device* d,const fs::path& path){
        D3D12_FEATURE_DATA_D3D12_OPTIONS5 options{};
        D3D12_FEATURE_DATA_SHADER_MODEL sm{D3D_SHADER_MODEL_6_5};
        if(FAILED(d->d.As(&rayDevice))||FAILED(d->list.As(&cmds))||
           FAILED(d->d->CheckFeatureSupport(D3D12_FEATURE_D3D12_OPTIONS5,&options,sizeof(options)))||
           options.RaytracingTier<D3D12_RAYTRACING_TIER_1_1||
           FAILED(d->d->CheckFeatureSupport(D3D12_FEATURE_SHADER_MODEL,&sm,sizeof(sm)))||
           sm.HighestShaderModel<D3D_SHADER_MODEL_6_5)return false;
        std::ifstream f(path,std::ios::binary);
        vector<char> code((std::istreambuf_iterator<char>(f)),std::istreambuf_iterator<char>());
        if(code.empty())return false;
        D3D12_COMPUTE_PIPELINE_STATE_DESC p{};p.pRootSignature=d->signature.Get();
        p.CS={code.data(),code.size()};
        return SUCCEEDED(d->d->CreateComputePipelineState(&p,IID_PPV_ARGS(&pipeline)));
    }
    bool install(gpu::Device* d,gpu::Buffer* vertices,UINT n){
        if(!n||n%3||!pipeline||!vertices||vertices->buffer.ByteWidth<n*sizeof(Vertex))return false;
        if(geometry.Get()==vertices&&count==n)return true;
        D3D12_RAYTRACING_GEOMETRY_DESC geo{};
        geo.Type=D3D12_RAYTRACING_GEOMETRY_TYPE_TRIANGLES;
        geo.Flags=D3D12_RAYTRACING_GEOMETRY_FLAG_OPAQUE;
        geo.Triangles.VertexFormat=DXGI_FORMAT_R32G32B32_FLOAT;
        geo.Triangles.VertexCount=n;
        geo.Triangles.VertexBuffer={vertices->address(),sizeof(Vertex)};
        D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_INPUTS inputs[2]{};
        for(int i=0;i<2;++i){
            inputs[i].Type=i?D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_TOP_LEVEL:D3D12_RAYTRACING_ACCELERATION_STRUCTURE_TYPE_BOTTOM_LEVEL;
            inputs[i].DescsLayout=D3D12_ELEMENTS_LAYOUT_ARRAY;
            inputs[i].NumDescs=1;
            inputs[i].Flags=D3D12_RAYTRACING_ACCELERATION_STRUCTURE_BUILD_FLAG_PREFER_FAST_TRACE;
        }
        inputs[0].pGeometryDescs=&geo;
        D3D12_RAYTRACING_ACCELERATION_STRUCTURE_PREBUILD_INFO sizes[2]{};
        ComPtr<ID3D12Resource> dest[2],scratch[2];
        constexpr auto ua=D3D12_RESOURCE_FLAG_ALLOW_UNORDERED_ACCESS;
        for(int i=0;i<2;++i){
            rayDevice->GetRaytracingAccelerationStructurePrebuildInfo(&inputs[i],&sizes[i]);
            if(!sizes[i].ResultDataMaxSizeInBytes)return false;
            dest[i]=d->buffer(sizes[i].ResultDataMaxSizeInBytes,D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_RAYTRACING_ACCELERATION_STRUCTURE,ua);
            scratch[i]=d->buffer(max(UINT64(256),sizes[i].ScratchDataSizeInBytes),D3D12_HEAP_TYPE_DEFAULT,D3D12_RESOURCE_STATE_UNORDERED_ACCESS,ua);
        }
        D3D12_RAYTRACING_INSTANCE_DESC instance{};
        for(int k=0;k<3;k++)instance.Transform[k][k]=1;
        instance.InstanceMask=255;instance.AccelerationStructure=dest[0]->GetGPUVirtualAddress();
        ComPtr<ID3D12Resource> upload;UINT offset=0;
        memcpy(d->stream(sizeof(instance),256,upload,offset),&instance,sizeof(instance));
        inputs[1].InstanceDescs=upload->GetGPUVirtualAddress()+offset;
        d->use(vertices,gpu::readState);
        for(int i=0;i<2;++i){
            D3D12_BUILD_RAYTRACING_ACCELERATION_STRUCTURE_DESC b{};
            b.Inputs=inputs[i];b.DestAccelerationStructureData=dest[i]->GetGPUVirtualAddress();
            b.ScratchAccelerationStructureData=scratch[i]->GetGPUVirtualAddress();
            cmds->BuildRaytracingAccelerationStructure(&b,0,nullptr);
            D3D12_RESOURCE_BARRIER fence{};fence.Type=D3D12_RESOURCE_BARRIER_TYPE_UAV;
            fence.UAV.pResource=dest[i].Get();cmds->ResourceBarrier(1,&fence);
            d->slot().live.push_back(scratch[i]);d->slot().live.push_back(dest[i]);
        }
        blas=dest[0];tlas=dest[1];geometry=vertices;count=n;
        trace<<"DXR static triangles "<<n/3<<std::endl;
        return true;
    }
    void traceView(gpu::Device* d,UINT w,UINT h){
        d->slot().live.push_back(blas);d->slot().live.push_back(tlas);
        d->use(geometry.Get(),gpu::readState);
        cmds->SetComputeRootSignature(d->signature.Get());cmds->SetPipelineState(pipeline.Get());
        auto [heap,base]=d->table(cmds.Get());
        for(int i=0;i<4;++i){
            auto& src=d->compute.srv[i];if(!src)continue;
            d->use(src->r.Get(),gpu::readState);
            d->d->CreateShaderResourceView(src->r->mem.Get(),&src->srv,heap->cpu(base+i));
        }
        auto& dst=d->compute.uav[0];d->use(dst->r.Get(),D3D12_RESOURCE_STATE_UNORDERED_ACCESS);
        d->d->CreateUnorderedAccessView(dst->r->mem.Get(),nullptr,&dst->uav,heap->cpu(base+32));
        D3D12_SHADER_RESOURCE_VIEW_DESC srv{};srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.ViewDimension=D3D12_SRV_DIMENSION_RAYTRACING_ACCELERATION_STRUCTURE;
        srv.RaytracingAccelerationStructure.Location=tlas->GetGPUVirtualAddress();
        d->d->CreateShaderResourceView(nullptr,&srv,heap->cpu(base+4));
        srv={};srv.Shader4ComponentMapping=D3D12_DEFAULT_SHADER_4_COMPONENT_MAPPING;
        srv.ViewDimension=D3D12_SRV_DIMENSION_BUFFER;srv.Buffer.NumElements=count;
        srv.Buffer.StructureByteStride=sizeof(Vertex);
        d->d->CreateShaderResourceView(geometry->mem.Get(),&srv,heap->cpu(base+5));
        cmds->SetComputeRootConstantBufferView(0,d->compute.cb[0]->address());
        cmds->SetComputeRootDescriptorTable(4,heap->gpu(base));cmds->Dispatch((w+7)/8,(h+7)/8,1);
    }
};
}
