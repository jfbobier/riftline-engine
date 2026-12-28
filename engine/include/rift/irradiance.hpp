// SPDX-License-Identifier: MIT
#pragma once
#include "gpu.hpp"
#include "focus.hpp"
namespace rift {
// Two scales in metres. RGB + blocker density at 40 cm, incident
// direction and sky access at 80 cm. Both eyes see the same radiance.
struct Irradiance {
    static constexpr int W=52,H=32,D=224,N=W*H*D;
    static constexpr float cell=.4f;
    static constexpr V corner={-10.4f,-.8f,-78.4f};
    ComPtr<gpu::Texture3D> data;
    ComPtr<gpu::ShaderResourceView> view;
    struct Sample {V rgb;float density;};
    struct Volume {vector<Sample> voxels,probes;vector<LocalLight> lamps;};
    ComPtr<gpu::Texture3D> sky;
    ComPtr<gpu::ShaderResourceView> visibility;
    void setup(gpu::Device*d){
        D3D11_TEXTURE3D_DESC info{};
        info.Width=W;info.Height=H;info.Depth=D;info.MipLevels=1;
        info.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;info.BindFlags=D3D11_BIND_SHADER_RESOURCE;
        HR(d->CreateTexture3D(&info,nullptr,&data));
        HR(d->CreateShaderResourceView(data.Get(),nullptr,&view));
        info.Width/=2;info.Height/=2;info.Depth/=2;
        HR(d->CreateTexture3D(&info,nullptr,&sky));
        HR(d->CreateShaderResourceView(sky.Get(),nullptr,&visibility));
    }
    static Volume integrate(vector<Sample> src,const vector<V>& albedo={}){
        if(src.size()!=N||(!albedo.empty()&&albedo.size()!=N))throw std::invalid_argument("Irradiance grid size");
        // Merge the triangles of luminous meshes into one energy-weighted
        // emitter per 3 m bin before the diffuse solve spreads their energy.
        vector<LocalLight> bins(LightGrid::N);
        for(int i=0;i<N;i++){
            auto rgb=src[i].rgb;
            float peak=max({rgb.x,rgb.y,rgb.z});if(peak<.08f)continue;
            V p=corner+V{float(i%W)+.5f,float(i/W%H)+.5f,float(i/(W*H))+.5f}*cell;
            V q=(p-LightGrid::origin)/LightGrid::step;
            if(q.x<0||q.y<0||q.z<0||q.x>=LightGrid::W||q.y>=LightGrid::H||q.z>=LightGrid::D)continue;
            auto& lamp=bins[int(q.x)+LightGrid::W*(int(q.y)+LightGrid::H*int(q.z))];
            lamp.p+=p*peak;lamp.rgb+=rgb;lamp.radius+=peak;
        }
        std::stable_sort(bins.begin(),bins.end(),[](const auto&a,const auto&b){return a.radius>b.radius;});
        vector<LocalLight> lamps;
        for(auto b:bins){
            if(b.radius<.22f||lamps.size()==192)break;
            float power=b.radius;
            lamps.push_back({b.p/power,clamp(2.f+sqrtf(power)*.59f,2.5f,6.f),
                             b.rgb*(.92f/(1+.15f*power)),1});
        }
        vector<V> a(N),b(N);
        for(int step=0;step<16;step++){
            for(int z=1;z<D-1;z++)for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
                int i=x+W*(y+H*z);
                V sum=a[i-1]+a[i+1]+a[i-W]+a[i+W]+a[i-W*H]+a[i+W*H];
                b[i]=src[i].rgb+sum*((.956f-.734f*src[i].density)/6.f);
            }
            a.swap(b);
        }
        if(!albedo.empty()){
            // Diffuse return from opaque faces. Accumulate incident neighbour
            // light, tint by the receiving material, then diffuse back into air.
            vector<V> reflected(N);
            for(int z=1;z<D-1;z++)for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
                int i=x+W*(y+H*z);float opacity=src[i].density;
                if(opacity<.04f)continue;
                V flux=(a[i-1]+a[i+1]+a[i-W]+a[i+W]+a[i-W*H]+a[i+W*H])*(opacity*.14f);
                V c=albedo[i];
                reflected[i]={flux.x*sat(c.x),flux.y*sat(c.y),flux.z*sat(c.z)};
            }
            vector<V> extra=reflected;
            for(int step=0;step<5;step++){
                for(int z=1;z<D-1;z++)for(int y=1;y<H-1;y++)for(int x=1;x<W-1;x++){
                    int i=x+W*(y+H*z);
                    V sum=extra[i-1]+extra[i+1]+extra[i-W]+extra[i+W]+extra[i-W*H]+extra[i+W*H];
                    b[i]=reflected[i]+sum*((.89f-.71f*src[i].density)/6.f);
                }
                extra.swap(b);
            }
            for(int i=0;i<N;i++)a[i]+=extra[i];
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
        return {std::move(src),std::move(p),std::move(lamps)};
    }
    void upload(gpu::DeviceContext*ctx,const Volume& volume){
        ctx->UpdateSubresource(data.Get(),0,nullptr,volume.voxels.data(),W*sizeof(Sample),W*H*sizeof(Sample));
        ctx->UpdateSubresource(sky.Get(),0,nullptr,volume.probes.data(),W/2*sizeof(Sample),W*H/4*sizeof(Sample));
    }
};
}
