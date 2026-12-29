// SPDX-License-Identifier: MIT
#pragma once
#include "mesh.hpp"
#include "gpu.hpp"
namespace rift {
struct MaterialBank{
    ComPtr<gpu::ShaderResourceView> srv;
    void load(gpu::Device*d,gpu::DeviceContext*c,const fs::path& path){
        std::ifstream file(path,std::ios::binary);
        UINT info[3]{};
        if(!file.read((char*)info,12)||info[0]!=0x32544d52||!info[2]||info[2]>84||
           (info[1]!=256&&info[1]!=512&&info[1]!=1024))throw std::runtime_error("Bad RMT2 material library");
        UINT n=info[1],layers=info[2]*3;
        D3D11_TEXTURE2D_DESC t{};t.Width=t.Height=n;t.SampleDesc.Count=1;
        t.Format=DXGI_FORMAT_B8G8R8A8_UNORM;t.ArraySize=layers;
        t.MipLevels=n==512?10:n==256?9:11;
        t.BindFlags=D3D11_BIND_SHADER_RESOURCE|D3D11_BIND_RENDER_TARGET;
        t.MiscFlags=D3D11_RESOURCE_MISC_GENERATE_MIPS;
        ComPtr<gpu::Texture2D> tex;HR(d->CreateTexture2D(&t,nullptr,&tex));
        vector<BYTE> data(n*n*4);
        for(UINT i=0;i<layers;i++){
            if(!file.read((char*)data.data(),data.size()))throw std::runtime_error("Truncated RMT2 library");
            c->UpdateSubresource(tex.Get(),i*t.MipLevels,nullptr,data.data(),n*4,0);
        }
        HR(d->CreateShaderResourceView(tex.Get(),nullptr,srv.ReleaseAndGetAddressOf()));
        c->GenerateMips(srv.Get());
    }
};
struct CoatedMesh{
    struct Point{V p,n;float u,v;};
    struct Face{Point corner[3];uint8_t r,g,b,layer;};
    static_assert(sizeof(Face)==100);
    vector<Face> levels[3];
    explicit CoatedMesh(const fs::path& path){
        std::ifstream file(path,std::ios::binary);UINT info[4]{};
        if(!file.read((char*)info,16)||info[0]!=0x324d4c52)throw std::runtime_error("Invalid RLM2 mesh");
        for(int i=0;i<3;i++){
            if(!info[i+1]||info[i+1]>200000)throw std::runtime_error("Invalid RLM2 triangle count");
            auto& faces=levels[i];faces.resize(info[i+1]);
            if(!file.read((char*)faces.data(),faces.size()*sizeof(Face)))throw std::runtime_error("Truncated RLM2");
        }
    }
    void emit(vector<Vertex>& out,int level,Frame f,float scale)const{
        for(auto& tri:levels[level]){
            auto& a=tri.corner[0];auto& b=tri.corner[1];auto& c=tri.corner[2];
            V u=b.p-a.p,v=c.p-a.p;
            float det=(b.u-a.u)*(c.v-a.v)-(b.v-a.v)*(c.u-a.u);
            V t=u*(c.v-a.v)-v*(b.v-a.v);
            if(length(t)<1e-8f)t=u;
            t=norm(f.dir(t))*(det<0?-1.f:1.f);
            auto byte=[](float x){return uint32_t(int(x*127))&255;};
            auto packed=byte(t.x)|(byte(t.y)<<8)|(byte(t.z)<<16)|(det<0?0x81000000u:0x7f000000u);
            float id=tri.layer==254?float(Lamp):tri.layer==255?float(Alloy):11.f;
            V color={tri.r/255.f,tri.g/255.f,tri.b/255.f};
            for(auto& q:tri.corner)
                out.push_back({f.pt(q.p*scale),f.dir(q.n),color,id,tri.layer==254?3.f:float(tri.layer),q.u,q.v,packed});
        }
    }
    void draw(Mesh& mesh,Frame pose,float scale=1)const{
        UINT start=UINT(mesh.v.size());
        emit(mesh.v,0,pose,scale);
        if(!mesh.recordLod)return;
        UINT mid=UINT(mesh.coarse.size());
        emit(mesh.coarse,1,pose,scale);UINT farBase=UINT(mesh.coarse.size());
        emit(mesh.coarse,2,pose,scale);
        mesh.tubes.push_back({start,UINT(mesh.v.size()-start),mid,farBase-mid,farBase,UINT(mesh.coarse.size()-farBase),.093f*scale});
    }
};
}
