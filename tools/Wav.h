// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Types.h"
#include <bit>
#include <cstdint>
#include <fstream>
#include <stdexcept>
#include <vector>

namespace wav {
using Audio=std::vector<contort::Stereo>;
constexpr int rate=48000;
inline Audio read(const char* path) {
    std::ifstream in(path,std::ios::binary);
    in.exceptions(std::ios::failbit|std::ios::badbit);
    auto readInt=[&](int count=4) {
        std::uint32_t x=0;
        for(int i=0;i<count;++i) x|=std::uint32_t(in.get())<<(8*i);
        return x;
    };
    auto tag=[&](){ std::string id(4,' '); in.read(id.data(),4); return id; };
    if(tag()!="RIFF") throw std::runtime_error("Expected RIFF");
    readInt();
    if(tag()!="WAVE") throw std::runtime_error("Expected WAVE");
    bool valid=false;
    for(;;) {
        auto id=tag();
        const auto size=readInt();
        const auto next=in.tellg()+std::streamoff(size)+std::streamoff(size&1u);
        if(id=="fmt " && size>=16) {
            valid=readInt(2)==1 && readInt(2)==2 && readInt()==rate;
            readInt();
            valid=valid && readInt(2)==4 && readInt(2)==16;
        }
        if(id=="data") {
            if(!valid || size%4 || !size || size>4u*rate*600)
                throw std::runtime_error("Expected 48 kHz stereo PCM16, max 10 min");
            Audio audio(size/4);
            for(auto& frame:audio) for(double& v:frame)
                v=std::bit_cast<std::int16_t>(std::uint16_t(readInt(2)))/32768.;
            return audio;
        }
        in.seekg(next);
    }
}
inline void write(const char* path,const Audio& audio) {
    std::ofstream out(path,std::ios::binary);
    out.exceptions(std::ios::failbit|std::ios::badbit);
    auto put=[&](std::uint32_t x,int count=4) {
        for(int i=0;i<count;++i) out.put(static_cast<char>((x>>(8*i))&255));
    };
    const auto frames=std::uint32_t(audio.size());
    out.write("RIFF",4); put(48+8*frames); out.write("WAVEfmt ",8);
    put(16); put(3,2); put(2,2); put(rate); put(rate*8); put(8,2); put(32,2);
    out.write("fact",4); put(4); put(frames);
    out.write("data",4); put(8*frames);
    for(auto frame:audio) for(double v:frame) put(std::bit_cast<std::uint32_t>(float(v)));
    out.close();
}
}
