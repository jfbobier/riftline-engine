// SPDX-License-Identifier: MIT
#pragma once
#include "core.hpp"
#include "sdk/acoustics.hpp"
#include <xaudio2.h>
#include <mutex>
#include <thread>
#include <atomic>

namespace rift::audio {
// XAudio2 sink for the same scene mixer used by offline tools. Publish the
// latest listener transform, retaining one-shots from shorter game frames.
class Stream {
    using Scene=sdk::acoustics::Scene;
    static constexpr int slots=3,frames=441;
    IXAudio2SourceVoice* output=nullptr;
    sdk::acoustics::Mixer mixer;
    std::thread worker;
    std::atomic<bool> stop=false,failed=false;
    std::mutex mutex;
    std::atomic<unsigned> audible{0};
    Scene pending{};
    bool changed=false;
    int16_t pcm[slots][frames*2]{};
    void pump(){
        int i=0;bool started=false;
        while(!stop.load()){
            XAUDIO2_VOICE_STATE state{};
            output->GetState(&state,XAUDIO2_VOICE_NOSAMPLESPLAYED);
            if(state.BuffersQueued>=slots){
                std::this_thread::sleep_for(std::chrono::milliseconds(2));continue;
            }
            Scene next;bool update=false;
            {
                std::lock_guard guard(mutex);
                if(changed){next=pending;pending.size=0;update=true;changed=false;}
            }
            if(update)mixer.update(next);
            mixer.render(pcm[i]);
            if(std::any_of(std::begin(pcm[i]),std::end(pcm[i]),[](int16_t x){return x>64||x< -64;}))
                audible.fetch_add(1,std::memory_order_relaxed);
            XAUDIO2_BUFFER chunk{};
            chunk.AudioBytes=UINT32(sizeof(pcm[i]));
            chunk.pAudioData=reinterpret_cast<const BYTE*>(pcm[i]);
            if(FAILED(output->SubmitSourceBuffer(&chunk))){failed=true;return;}
            i=(i+1)%slots;
            if(!started&&i==2){
                if(FAILED(output->Start())){failed=true;return;}
                started=true;
            }
        }
    }
public:
    explicit Stream(std::span<const sdk::acoustics::Impulse> bank):mixer(bank){}
    bool init(IXAudio2* device){
        WAVEFORMATEX format{WAVE_FORMAT_PCM,2,44100,44100*4,4,16,0};
        if(!device||output||FAILED(device->CreateSourceVoice(&output,&format)))return false;
        try{worker=std::thread([this]{pump();});}
        catch(...){output->DestroyVoice();output=nullptr;return false;}
        return true;
    }
    bool submit(Scene scene){
        if(!output||failed.load())return false;
        std::lock_guard guard(mutex);
        if(changed&&!scene.paused&&!pending.paused&&scene.epoch==pending.epoch){
            // Newest poses win. Keep older single events first for keyed interrupts.
            auto current=scene.events;unsigned size=scene.size;
            scene.size=0;
            for(unsigned i=0;i<pending.size;i++)if(!pending.events[i].loop)scene.play(pending.events[i]);
            for(unsigned i=0;i<size;i++)scene.play(current[i]);
        }
        pending=scene;changed=true;return true;
    }
    unsigned audibleBlocks()const{return audible.load(std::memory_order_relaxed);}
    ~Stream(){
        stop=true;
        if(worker.joinable())worker.join();
        if(output)output->DestroyVoice();
    }
};
}
