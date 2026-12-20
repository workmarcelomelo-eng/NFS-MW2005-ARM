#pragma once
#include <array>
#include <vector>
#include <memory>
#include <mutex>
#include <cstdint>
#include <cmath>
#include <algorithm>
#include "audio_resampler.h"
struct PcmVoice {
    std::vector<uint8_t> samples;
    unsigned channels=2,bits=16,rate=48000,frequency=48000;
    double position=0;
    float left=1,right=1;
    bool playing=false,loop=false;
    unsigned block()const{return channels*(bits/8);}
    // Frames between the play position and the end of the game's last write into a looping buffer. Negative: playback
    // passed that end and repeats old samples. The game cannot see that: it takes the buffer for a full one and writes
    // behind the play position, so what it writes is only heard one lap later and `repeats` old frames come first.
    double lead=0,repeats=0;size_t writtenEnd=0;bool written=false;
    void wrote(size_t offset,size_t frames){
        const size_t count=samples.size()/block();if(!count||!frames)return;
        const bool follows=written&&offset==writtenEnd;
        writtenEnd=(offset+frames)%count;written=true;
        if(follows&&lead+double(frames)<=double(count)){
            if(lead<0)lead=std::fmod(lead,double(count));
            if(lead+double(frames)<=0){repeats=double(count)+lead;lead+=double(count);}
            lead+=double(frames);return;
        }
        repeats=0;
        lead=std::fmod(double(writtenEnd)-position+2.0*count,double(count));
        if(lead<=0)lead=double(count);
    }
};
class PcmMixer {
public:
    PcmMixer(){(void)nfs_audio::upsampleKernel();} // No filter construction in the real-time callback.
    std::mutex mutex;
    std::array<std::shared_ptr<PcmVoice>,128> voices{};
    unsigned rate=48000;
    // Protected by mutex, including callback updates. Inspect before clamping.
    uint64_t clippedSamples=0;float peakAmplitude=0;
    // Looping buffers only: frames played after the game's last write ended, and the smallest lead seen.
    uint64_t staleFrames=0;double lowestLead=1e9;
    bool add(const std::shared_ptr<PcmVoice>& voice){
        std::lock_guard<std::mutex> lock(mutex);
        for(auto& slot:voices)if(!slot){slot=voice;return true;}return false;
    }
    void remove(const std::shared_ptr<PcmVoice>& voice){std::lock_guard<std::mutex> lock(mutex);for(auto& slot:voices)if(slot==voice)slot.reset();}
    static float sample(const PcmVoice& voice,size_t frame,unsigned channel){
        size_t offset=frame*voice.block()+std::min(channel,voice.channels-1)*(voice.bits/8);
        if(voice.bits==8)return (int(voice.samples[offset])-128)/128.f;
        uint16_t word=uint16_t(voice.samples[offset])|(uint16_t(voice.samples[offset+1])<<8);
        return static_cast<int16_t>(word)/32768.f;
    }
    void render(float* output,unsigned frames){
        std::fill(output,output+frames*2,0.f);
        const auto& kernel=nfs_audio::upsampleKernel();
        // The guest holds this lock only for short copies of the regions it
        // unlocked and for cursor queries, so waiting is bounded. Skipping a
        // burst instead output silence and left every play cursor where it
        // was, so the game's view of what had played drifted from what had.
        std::lock_guard<std::mutex> lock(mutex);
        for(auto& voice:voices){
            if(!voice||!voice->playing||voice->samples.empty())continue;
            size_t count=voice->samples.size()/voice->block();if(!count)continue;
            double step=double(voice->frequency)/rate;
            for(unsigned frame=0;frame<frames;++frame){
                if(voice->position>=count){if(voice->loop)voice->position=std::fmod(voice->position,double(count));else{voice->playing=false;voice->position=0;break;}}
                size_t a=size_t(voice->position),b=a+1;float fraction=float(voice->position-a);
                if(b==count)b=voice->loop?0:a;
                if(step<1){
                    float phase=fraction*nfs_audio::UpsampleKernel::phases;
                    unsigned index=std::min(unsigned(phase),nfs_audio::UpsampleKernel::phases-1);
                    float blend=phase-index,left=0,right=0;
                    for(unsigned tap=0;tap<nfs_audio::UpsampleKernel::taps;++tap){
                        int64_t source=int64_t(a)+int(tap)-7;
                        if(source<0||uint64_t(source)>=count){
                            if(voice->loop){source%=int64_t(count);if(source<0)source+=count;}
                            else source=std::clamp(source,int64_t(0),int64_t(count)-1);
                        }
                        float weight=kernel.weights[index][tap]+(kernel.weights[index+1][tap]-kernel.weights[index][tap])*blend;
                        left+=sample(*voice,size_t(source),0)*weight;right+=sample(*voice,size_t(source),1)*weight;
                    }
                    output[frame*2]+=left*voice->left;output[frame*2+1]+=right*voice->right;
                }else for(unsigned channel=0;channel<2;++channel){float first=sample(*voice,a,channel),second=sample(*voice,b,channel);
                    output[frame*2+channel]+=(first+(second-first)*fraction)*(channel?voice->right:voice->left);}
                voice->position+=step;
                if(voice->loop&&voice->written){if(voice->lead<=0||voice->repeats>0)++staleFrames;voice->lead-=step;voice->repeats-=step;}
            }
            if(voice->loop&&voice->written)lowestLead=std::min(lowestLead,voice->lead);
        }
        for(unsigned i=0;i<frames*2;++i){
            float amplitude=std::abs(output[i]);peakAmplitude=std::max(peakAmplitude,amplitude);
            if(amplitude>1.f)++clippedSamples;
            output[i]=std::clamp(output[i],-1.f,1.f);
        }
    }
};
