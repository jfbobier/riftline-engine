// SPDX-License-Identifier: MIT
#include "kinetics.hpp"
#include <ozz/animation/runtime/animation.h>
#include <ozz/animation/runtime/sampling_job.h>
#include <ozz/animation/runtime/blending_job.h>
#include <ozz/animation/offline/animation_builder.h>
#include <ozz/animation/offline/raw_animation.h>
#include <ozz/base/maths/soa_transform.h>
#include <ozz/base/maths/soa_float4x4.h>
#include <ozz/base/maths/transform.h>

namespace kinetics {
namespace a=ozz::animation;
namespace m=ozz::math;
using Soa=m::SoaTransform;
struct Stream final:Motion{
    ozz::unique_ptr<a::Animation> clip;

    bool loop=false;
    void run(float t,Soa* values,a::SamplingJob::Context& cache)const{
        a::SamplingJob job;
        job.animation=clip.get();job.context=&cache;
        job.ratio=loop?t-floorf(t):sat(t);
        job.output=ozz::span<Soa>(values,clip->num_soa_tracks());
        if(!job.Run())throw std::runtime_error("ozz motion sample failed");
    }
};
std::shared_ptr<Motion> compress(const vector<Frame>& keys,int frames,int bones,bool loop){
    if(bones<1||bones>24||frames<2||keys.size()!=size_t(frames*bones))throw std::runtime_error("Invalid motion keys");
    a::offline::RawAnimation raw;raw.duration=1;raw.tracks.resize(bones);
    int n=frames+(loop?1:0);
    for(int i=0;i<bones;i++){
        auto& tr=raw.tracks[i];
        for(int j=0;j<n;j++){
            float time=float(j)/(n-1);auto &k=keys[j%frames*bones+i];
            auto col=[](V v,float w){return m::simd_float4::Load(v.x,v.y,v.z,w);};
            m::Float4x4 mat={{col(k.x,0),col(k.y,0),col(k.z,0),col(k.p,1)}};
            m::Transform t;
            if(!m::ToAffine(mat,&t))throw std::runtime_error("Bad retarget transform");
            tr.translations.push_back({time,t.translation});
            tr.rotations.push_back({time,t.rotation});
            tr.scales.push_back({time,t.scale});
        }
    }
    auto stream=std::make_shared<Stream>();stream->loop=loop;
    stream->clip=a::offline::AnimationBuilder{}(raw);
    if(!stream->clip)throw std::runtime_error("ozz compression failed");
    return stream;
}
void evaluate(Motion& clip,float at,Motion* second,float bt,float mix,Frame* result){
    thread_local a::SamplingJob::Context first(24),next(24);
    Soa base[6],overlay[6];
    auto& one=static_cast<Stream&>(clip);one.run(at,base,first);
    int n=one.clip->num_soa_tracks();
    Soa blended[6],*out=base;
    if(second&&mix>0){
        auto& two=static_cast<Stream&>(*second);two.run(bt,overlay,next);
        if(one.clip->num_tracks()!=two.clip->num_tracks())throw std::runtime_error("Incompatible motion layers");
        a::BlendingJob::Layer layers[2];
        layers[0].transform=ozz::span<Soa>(base,n);layers[0].weight=1-sat(mix);
        layers[1].transform=ozz::span<Soa>(overlay,n);layers[1].weight=sat(mix);
        a::BlendingJob job;job.layers=ozz::make_span(layers);
        job.rest_pose=layers[0].transform;job.output=ozz::span<Soa>(blended,n);
        if(!job.Run())throw std::runtime_error("ozz motion blend failed");
        out=blended;
    }
    auto vec=[](m::SimdFloat4 v){float xyz[4];m::StorePtrU(v,xyz);return V{xyz[0],xyz[1],xyz[2]};};
    for(int j=0;j<n;j++){
        Soa& v=out[j];
        auto mat=m::SoaFloat4x4::FromAffine(v.translation,v.rotation,v.scale);
        m::Float4x4 batch[4];m::Transpose16x16(&mat.cols[0].x,&batch[0].cols[0]);
        for(int i=0;i<4&&j*4+i<one.clip->num_tracks();i++){
            auto q=batch[i].cols;
            result[j*4+i]={vec(q[3]),vec(q[0]),vec(q[1]),vec(q[2])};
        }
    }
}
}
