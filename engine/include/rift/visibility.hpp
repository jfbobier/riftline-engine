// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "core.hpp"
#include <openxr/openxr.h>
namespace rift {
struct HiddenArea {
    vector<XrVector2f> points;
    vector<uint32_t> indices;
    uint64_t version=0;
    bool fetch(PFN_xrGetVisibilityMaskKHR get,XrSession session,uint32_t eye){
        ++version;points.clear();indices.clear();
        if(!get)return false;
        auto query=[&](XrVisibilityMaskKHR& data){
            return get(session,XR_VIEW_CONFIGURATION_TYPE_PRIMARY_STEREO,eye,
                       XR_VISIBILITY_MASK_TYPE_HIDDEN_TRIANGLE_MESH_KHR,&data);
        };
        XrVisibilityMaskKHR data{XR_TYPE_VISIBILITY_MASK_KHR};
        if(XR_FAILED(query(data))||!data.vertexCountOutput||!data.indexCountOutput||
           data.vertexCountOutput>65536||data.indexCountOutput>393216)return false;
        vector<XrVector2f> vertices(data.vertexCountOutput);
        vector<uint32_t> faces(data.indexCountOutput);
        data.vertexCapacityInput=data.vertexCountOutput;data.vertices=vertices.data();
        data.indexCapacityInput=data.indexCountOutput;data.indices=faces.data();
        if(XR_FAILED(query(data))||data.vertexCountOutput>vertices.size()||
           data.indexCountOutput>faces.size()||!data.indexCountOutput||data.indexCountOutput%3)return false;
        vertices.resize(data.vertexCountOutput);faces.resize(data.indexCountOutput);
        for(auto v:vertices)if(!std::isfinite(v.x)||!std::isfinite(v.y))return false;
        for(auto i:faces)if(i>=vertices.size())return false;
        points.swap(vertices);indices.swap(faces);
        return true;
    }
};
// Draw at near depth before geometry. The caller sets a depth-writing LESS_EQUAL
// state and no culling. The vertex shader projects view tangents using this eye's FOV.
struct HiddenPass {
    ComPtr<gpu::InputLayout> layout;
    ComPtr<gpu::VertexShader> shader;
    struct Mesh {
        uint64_t version=0;UINT count=0;
        ComPtr<gpu::Buffer> vertices,indices;
    } meshes[2];
    int active=-1;
    void init(gpu::Device* d,ID3DBlob* code){
        HR(d->CreateVertexShader(code->GetBufferPointer(),code->GetBufferSize(),nullptr,&shader));
        D3D11_INPUT_ELEMENT_DESC desc={"POSITION",0,DXGI_FORMAT_R32G32_FLOAT,0,0,D3D11_INPUT_PER_VERTEX_DATA,0};
        HR(d->CreateInputLayout(&desc,1,code->GetBufferPointer(),code->GetBufferSize(),&layout));
    }
    void select(gpu::Device*d,int eye,const HiddenArea& input){
        active=-1;
        if(eye<0||eye>1||input.indices.empty())return;
        Mesh& m=meshes[eye];
        if(input.version!=m.version){
            auto fill=[&](auto& data,UINT bind,ComPtr<gpu::Buffer>& out){
                D3D11_BUFFER_DESC b{};b.ByteWidth=UINT(data.size()*sizeof(data[0]));
                b.BindFlags=bind;b.Usage=D3D11_USAGE_IMMUTABLE;
                D3D11_SUBRESOURCE_DATA values{data.data()};
                return SUCCEEDED(d->CreateBuffer(&b,&values,out.ReleaseAndGetAddressOf()));
            };
            if(!fill(input.points,D3D11_BIND_VERTEX_BUFFER,m.vertices)||
               !fill(input.indices,D3D11_BIND_INDEX_BUFFER,m.indices))return;
            m.count=UINT(input.indices.size());m.version=input.version;
        }
        active=eye;
    }
    void draw(gpu::DeviceContext*c){
        if(active<0)return;
        Mesh& m=meshes[active];
        UINT stride=sizeof(XrVector2f),offset=0;
        c->IASetInputLayout(layout.Get());c->IASetVertexBuffers(0,1,m.vertices.GetAddressOf(),&stride,&offset);
        c->IASetIndexBuffer(m.indices.Get(),DXGI_FORMAT_R32_UINT,0);
        c->VSSetShader(shader.Get(),nullptr,0);c->PSSetShader(nullptr,nullptr,0);
        c->DrawIndexed(m.count,0,0);
    }
};
}
