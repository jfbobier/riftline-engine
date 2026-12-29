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
    struct Volume {vector<Sample> voxels,probes;vector<LocalLight> lamps;vector<V> reflectance;};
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
        return {std::move(src),std::move(p),std::move(lamps),albedo};
    }
    // Staggered one-bounce solver. Each 1.6 m probe remembers the first
    // diffuse surfaces along six axes and a validity weight. Only the local
    // lamp terms and their visibility must be evaluated as lights move.
    static constexpr int A=W/4,B=H/4,C=D/4;
    struct Tap {V p,n,color;};
    struct Site {V p;Tap taps[6]{};int count=0;};
    vector<Site> sites;
    vector<Sample> accumulation;
    vector<unsigned char> blockers;
    ComPtr<gpu::Texture3D> bounce;
    ComPtr<gpu::ShaderResourceView> moving;
    unsigned phase=0;
    static int voxel(V p){
        V q=(p-corner)/cell;
        if(q.x<0||q.y<0||q.z<0||q.x>=W||q.y>=H||q.z>=D)return -1;
        return int(q.x)+W*(int(q.y)+H*int(q.z));
    }
    float transmittance(V a,V b)const{
        if(blockers.empty())return 1;
        int n=min(30,int(length(b-a)/.36f));
        V step=(b-a)/float(max(n,1));
        float t=1;
        for(int i=1;i<n&&t>.05f;++i){
            int id=voxel(a+step*float(i));if(id>=0)t*=1-.96f*(blockers[id]/255.f);
        }
        return t;
    }
    void place(const Volume& volume){
        phase=0;sites.assign(A*B*C,{});accumulation.assign(sites.size(),{});
        blockers.resize(N);
        for(int i=0;i<N;++i)blockers[i]=uint8_t(sat(volume.voxels[i].density)*255);
        for(int i=0;i<A*B*C;++i){
            Site& q=sites[i];
            q.p=corner+V{float(i%A)+.5f,float(i/A%B)+.5f,float(i/(A*B))+.5f}*(cell*4);
            if(blockers[voxel(q.p)]>133)continue;
            for(auto dir:{X,-X,Y,-Y,Z,-Z})for(int j=1;j<=7;++j){
                V point=q.p+dir*(cell*j);int k=voxel(point);
                if(k<0)break;
                if(blockers[k]<40)continue;
                V color=volume.reflectance.empty()?V{.4f,.4f,.4f}:volume.reflectance[k];
                q.taps[q.count++]={point-dir*.36f,-dir,(color+V{.17f,.17f,.17f})/(1+.24f*j)};
                break;
            }
        }
    }
    void relight(const LightGrid& grid,V eye,int period){
        if(sites.empty())return;
        unsigned stride=phase?unsigned(max(1,period)):1;
        for(unsigned i=phase%stride;i<sites.size();i+=stride){
            auto& q=sites[i];
            if(!q.count)continue;
            V total{};
            if(length(q.p-eye)<(period>=7?14.f:24.f)){
                for(int k=0;k<q.count;++k){
                    auto& tap=q.taps[k];V light{};
                    V bin=(tap.p-LightGrid::origin)/LightGrid::step;
                    if(bin.x<0||bin.x>=LightGrid::W||bin.y<0||bin.y>=LightGrid::H||bin.z<0||bin.z>=LightGrid::D)continue;
                    auto& cl=grid.cells[int(bin.x)+LightGrid::W*(int(bin.y)+LightGrid::H*int(bin.z))];
                    for(auto idx:cl.lights){
                        if(!idx)break;
                        auto& src=grid.lights[idx-1];if(src.priority<1.9f)continue;
                        V v=src.p-tap.p;float r=length(v);
                        if(r>=src.radius||r<.01f)continue;
                        float f=sat(dot(tap.n,v)/r)*sat(1-r/src.radius);
                        if(f>.02f)light+=src.rgb*(f*transmittance(tap.p,src.p)/(.76f+r*r));
                    }
                    total+=V{light.x*tap.color.x,light.y*tap.color.y,light.z*tap.color.z};
                }
            }
            auto& old=accumulation[i];
            old.rgb=lerp(old.rgb,total*.34f,phase?.54f:1.f);
            old.density=1;
        }
        ++phase;
    }
    void uploadBounce(gpu::Device*d,gpu::DeviceContext*c){
        if(accumulation.empty())return;
        if(!bounce){
            D3D11_TEXTURE3D_DESC t{};t.Width=A;t.Height=B;t.Depth=C;t.MipLevels=1;
            t.Format=DXGI_FORMAT_R32G32B32A32_FLOAT;t.BindFlags=D3D11_BIND_SHADER_RESOURCE;
            HR(d->CreateTexture3D(&t,nullptr,&bounce));
            HR(d->CreateShaderResourceView(bounce.Get(),nullptr,&moving));
        }
        c->UpdateSubresource(bounce.Get(),0,nullptr,accumulation.data(),A*sizeof(Sample),A*B*sizeof(Sample));
    }
    void upload(gpu::DeviceContext*ctx,const Volume& volume){
        place(volume);
        ctx->UpdateSubresource(data.Get(),0,nullptr,volume.voxels.data(),W*sizeof(Sample),W*H*sizeof(Sample));
        ctx->UpdateSubresource(sky.Get(),0,nullptr,volume.probes.data(),W/2*sizeof(Sample),W*H/4*sizeof(Sample));
    }
};
}
