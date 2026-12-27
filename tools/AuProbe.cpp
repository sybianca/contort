// SPDX-License-Identifier: AGPL-3.0-only
// Standalone AUv2 host. No audio device, editor, session or DAW preferences.
#include <AudioToolbox/AudioToolbox.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <iostream>
#include <map>
#include <numbers>
#include <stdexcept>
#include <string>
#include <vector>

namespace {
void check(OSStatus status, const char* operation) {
    if (status != noErr) throw std::runtime_error(std::string(operation)+" OSStatus "+std::to_string(status));
}

struct Instance {
    AudioUnit unit{};
    ~Instance() { if (unit) AudioComponentInstanceDispose(unit); }
};

struct Source {
    std::array<float, 512> left{}, right{};
    static OSStatus feed(void* ref, AudioUnitRenderActionFlags*, const AudioTimeStamp*,
                         UInt32, UInt32 n, AudioBufferList* io) {
        if (!io || io->mNumberBuffers != 2 || n>512) return kAudio_ParamError;
        auto& self=*static_cast<Source*>(ref);
        for(unsigned c=0;c<2;++c) {
            auto& out=io->mBuffers[c];
            auto* src=c==0 ? self.left.data() : self.right.data();
            if(out.mData) std::copy_n(src,n,static_cast<float*>(out.mData));
            else out.mData=src;
            out.mDataByteSize=n*sizeof(float);
        }
        return noErr;
    }
};

std::map<std::string,AudioUnitParameterID> parameters(AudioUnit unit) {
    UInt32 bytes=0;
    check(AudioUnitGetPropertyInfo(unit,kAudioUnitProperty_ParameterList,0,0,&bytes,nullptr),"parameter count");
    std::vector<AudioUnitParameterID> ids(bytes/sizeof(AudioUnitParameterID));
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterList,0,0,ids.data(),&bytes),"parameter list");
    std::map<std::string,AudioUnitParameterID> names;
    for(auto id:ids) {
        AudioUnitParameterInfo info{};
        bytes=sizeof info;
        check(AudioUnitGetProperty(unit,kAudioUnitProperty_ParameterInfo,0,id,&info,&bytes),"parameter info");
        std::string name(info.name);
        if((info.flags & kAudioUnitParameterFlag_HasCFNameString) && info.cfNameString) {
            char buffer[256]{};
            if(CFStringGetCString(info.cfNameString,buffer,sizeof buffer,kCFStringEncodingUTF8)) name=buffer;
            if(info.flags & kAudioUnitParameterFlag_CFNameRelease) CFRelease(info.cfNameString);
        }
        names.emplace(name,id);
    }
    return names;
}

void run(int rate, int block, int seconds) {
    Source source;
    Instance au;
    AudioComponentDescription desc{kAudioUnitType_Effect,'Cntr','Cnfp',0,0};
    auto component=AudioComponentFindNext(nullptr,&desc);
    if (!component) throw std::runtime_error("Contort AU not registered");
    check(AudioComponentInstanceNew(component,&au.unit),"open Contort AU");
    const auto unit=au.unit;
    const auto names=parameters(unit);
    if(names.size()!=39) throw std::runtime_error("Expected 39 distinct AU parameters");
    const auto quality=names.at("Oversampling");
    const std::array types{names.at("Low Type"), names.at("Mid Type"), names.at("High Type")};
    const auto set=[&](AudioUnitParameterID id,float value) {
        check(AudioUnitSetParameter(unit,id,0,0,value,0),"write parameter");
    };
    AudioStreamBasicDescription fmt{double(rate),kAudioFormatLinearPCM,
        UInt32(kAudioFormatFlagsNativeFloatPacked) | UInt32(kAudioFormatFlagIsNonInterleaved),4,1,4,2,32,0};
    for(auto scope:{kAudioUnitScope_Output,kAudioUnitScope_Input})
        check(AudioUnitSetProperty(unit,kAudioUnitProperty_StreamFormat,scope,0,&fmt,sizeof fmt),"stereo format");
    UInt32 frames=block;
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_MaximumFramesPerSlice,0,0,&frames,sizeof frames),"block size");
    AURenderCallbackStruct cb{Source::feed,&source};
    check(AudioUnitSetProperty(unit,kAudioUnitProperty_SetRenderCallback,kAudioUnitScope_Input,0,&cb,sizeof cb),"input");
    set(names.at("Auto Gain"),1);
    set(quality,1);
    for(auto id:types) set(id,3);
    check(AudioUnitInitialize(unit),"initialize");
    Float64 latency=0;
    UInt32 bytes=sizeof latency;
    check(AudioUnitGetProperty(unit,kAudioUnitProperty_Latency,0,0,&latency,&bytes),"latency");
    if(std::abs(latency*rate-84)>.001) throw std::runtime_error("Unexpected AU latency");
    std::array<float,512> left{},right{};
    alignas(AudioBufferList) std::array<std::byte,offsetof(AudioBufferList,mBuffers)+2*sizeof(AudioBuffer)> storage{};
    auto* out=reinterpret_cast<AudioBufferList*>(storage.data());
    out->mNumberBuffers=2;
    AudioTimeStamp stamp{};
    stamp.mFlags=kAudioTimeStampSampleTimeValid;
    std::vector<double> times;
    const int count=(seconds*rate+block-1)/block;
    times.reserve(count);
    double energy=0;
    int late=0, changes=0;
    const int period=(rate/10+block-1)/block;
    for(int i=-4*rate/block;i<count;++i) {
        for(int n=0;n<block;++n) {
            const double t=2*std::numbers::pi*(stamp.mSampleTime+n)/rate;
            source.left[n]=float(.12*std::sin(60*t)+.06*std::sin(901*t)+.02*std::cos(7103*t));
            source.right[n]=float(.13*std::sin(70*t)+.04*std::sin(997*t)+.03*std::cos(7001*t));
        }
        out->mBuffers[0]={1,frames*4,left.data()};
        out->mBuffers[1]={1,frames*4,right.data()};
        AudioUnitRenderActionFlags flags=0;
        const auto start=std::chrono::steady_clock::now();
        if(i>=0 && i%period==0) {
            const bool high=changes++%2==0;
            set(quality,high?2.f:1.f);
            for(auto id:types) set(id,high?2.f:3.f);
        }
        check(AudioUnitRender(unit,&flags,&stamp,0,frames,out),"render");
        const auto duration=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();
        if(i>=0) {
            if(i%period==0) {
                const auto verify=[&](AudioUnitParameterID id,float expected) {
                    float value=0;
                    check(AudioUnitGetParameter(unit,id,0,0,&value),"read parameter");
                    if(std::abs(value-expected)>.001f) throw std::runtime_error("AU parameter mismatch");
                };
                verify(quality,changes%2?2.f:1.f);
                for(auto id:types) verify(id,changes%2?2.f:3.f);
                check(AudioUnitGetProperty(unit,kAudioUnitProperty_Latency,0,0,&latency,&bytes),"latency");
                if(std::abs(latency*rate-84)>.001) throw std::runtime_error("AU latency changed");
            }
            const double percent=duration*100*rate/block;
            times.push_back(percent);
            late+=percent>=100;
            for(int n=0;n<block;++n) energy+=double(left[n])*left[n]+double(right[n])*right[n];
        }
        stamp.mSampleTime+=block;
    }
    if(!std::isfinite(energy)||energy<1e-8) throw std::runtime_error("Corrupt or silent output");
    std::sort(times.begin(),times.end());
    std::cout<<rate<<','<<block<<','<<latency*rate<<','<<count<<','<<changes<<','
             <<times[times.size()*99/100]<<','<<times.back()<<','<<late<<','<<energy<<std::endl;
    check(AudioUnitUninitialize(unit),"uninitialize");
}
}

int main(int argc,char** argv) try {
    const int seconds=argc==1?10:std::stoi(argv[1]);
    if(seconds<1 || seconds>120) throw std::runtime_error("Duration must be 1..120 seconds");
    std::cout<<"rate,block,latency_samples,blocks,changes,p99_percent,max_percent,overruns,energy\n";
    for(int rate:{48000,192000}) for(int block:{32,128,512}) run(rate,block,seconds);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
