// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
namespace rift {
// Two scales in metres. RGB + blocker density at 40 cm, incident
// direction and sky access at 80 cm. Both eyes see the same radiance.
struct Irradiance {
    static constexpr int W=52,H=32,D=224,N=W*H*D;
    static constexpr float cell=.4f;
    static constexpr V corner={-10.4f,-.8f,-78.4f};
    ComPtr<ID3D11Texture3D> data;
    ComPtr<ID3D11ShaderResourceView> view;
    struct Sample {V rgb;float density;};
    struct Volume {vector<Sample> voxels,probes;};
    ComPtr<ID3D11Texture3D> sky;
    ComPtr<ID3D11ShaderResourceView> visibility;
    void setup(ID3D11Device*d){
        D3D11_TEXTURE3D_DESC info{};
        info.Width=W;info.Height=H;info.Depth=D;info.MipLevels=1;
        info.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;info.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        HR(d->CreateTexture3D(&info,nullptr,&data));
        HR(d->CreateShaderResourceView(data.Get(),nullptr,&view));
        info.Width/=2;info.Height/=2;info.Depth/=2;
        HR(d->CreateTexture3D(&info,nullptr,&sky));
        HR(d->CreateShaderResourceView(sky.Get(),nullptr,&visibility));
    }
    static Volume integrate(vector<Sample> src){
        vector<V> a(N),b(N);
        for(int step=0;step<16;step++){
            for(int z=1;z<D-1;z++)for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
                int i=x+W*(y+H*z);
                V sum=a[i-1]+a[i+1]+a[i-W]+a[i+W]+a[i-W*H]+a[i+W*H];
                b[i]=src[i].rgb+sum*((.956f-.734f*src[i].density)/6.f);
            }
            a.swap(b);
        }
        for(int i=0;i<N;i++)src[i].rgb=a[i];
        // March a fixed set of cosine-weighted sky rays against the
        // actual lamp and surface voxels. Store a signed first moment so
        // opposing faces on a model receive different bounced lighting.
        constexpr int U=W/2,T=H/2;
        vector<Sample> p(N/8);
        static constexpr int rays=14,steps=13;
        struct Ray {V dir;int x[steps],y[steps],z[steps];};
        Ray table[rays];
        for(int k=0;k<rays;k++){
            auto& ray=table[k];
            float u=(k+.5f)/rays,v=sqrtf(1-u*u),phi=k*2.39996323f;
            ray.dir={v*cosf(phi),u,v*sinf(phi)};
            for(int i=0;i<steps;i++){
                V offset=ray.dir*(1.f+1.27f*i);
                ray.x[i]=int(lroundf(offset.x));ray.y[i]=int(lroundf(offset.y));ray.z[i]=int(lroundf(offset.z));
            }
        }
        for(int z=0;z<D/2;z++)for(int y=0;y<T;y++)for(int x=0;x<U;x++){
            V moment{};float skyWeight=0,weights=0;
            for(auto& ray:table){
                float energy=1,flux=0;
                for(int j=0;j<steps;j++){
                    int ix=x*2+1+ray.x[j],iy=y*2+1+ray.y[j],iz=z*2+1+ray.z[j];
                    if(ix<0||ix>=W||iy>=H||iz<0||iz>=D)break;
                    const auto &cellSample=src[ix+W*(iy+H*iz)];
                    float luma=dot(cellSample.rgb,{.24f,.64f,.12f});
                    flux+=energy*min(2.f,luma)*(.4f/(j+1));
                    energy*=1.f-.87f*cellSample.density;
                    if(energy<.05f)break;
                }
                float w=.22f+ray.dir.y;
                skyWeight+=energy*w;weights+=w;
                moment+=ray.dir*(flux+.23f*energy);
            }
            p[x+U*(y+T*z)]={moment/(1.5f+length(moment)),skyWeight/weights};
        }
        return {std::move(src),std::move(p)};
    }
    void upload(ID3D11DeviceContext*ctx,const Volume& volume){
        ctx->UpdateSubresource(data.Get(),0,nullptr,volume.voxels.data(),W*sizeof(Sample),W*H*sizeof(Sample));
        ctx->UpdateSubresource(sky.Get(),0,nullptr,volume.probes.data(),W/2*sizeof(Sample),W*H/4*sizeof(Sample));
    }
};
}
