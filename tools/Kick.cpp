// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"
#include "Wav.h"
#include <filesystem>
#include <iostream>
#include <numbers>

namespace {
using namespace contort;
constexpr int fs=wav::rate, count=6*fs;
constexpr double tau=2*std::numbers::pi;
Stereo bass(int n) {
    const double t=double(n)/fs;
    const double fade=std::min({1.,n/960.,(count-1-n)/960.});
    const double low=.35*std::sin(tau*60*t);
    return {fade*(low+.075*std::sin(tau*900*t)+.024*std::sin(tau*9000*t)),
            fade*(low+.071*std::sin(tau*900*t+.3)+.023*std::sin(tau*9000*t+.7))};
}

Stereo kick(int n) {
    const double t=double(n%(fs/2))/fs;
    return {std::exp(-18*t)*std::sin(tau*(49*t+3.1*(1-std::exp(-36*t)))),0};
}
}

int main(int argc,char** argv) try {
    if(argc!=2) { std::cerr<<"Usage: contort-kick output_directory\n"; return 2; }
    const std::filesystem::path dir(argv[1]);
    std::filesystem::create_directories(dir);
    wav::Audio source(count), side(count), result(count);
    for(int n=0;n<count;++n) {
        source[n]=bass(n);
        if(n<2*fs || n>=4*fs) side[n]=kick(n);
    }
    wav::write((dir/"input.wav").string().c_str(),source);
    wav::write((dir/"key.wav").string().c_str(),side);
    std::ofstream trace(dir/"reduction.csv");
    trace.exceptions(std::ios::badbit|std::ios::failbit);
    trace<<"ms,routed,reduction_db\n";
    for(bool full:{false,true}) for(bool wet:{false,true}) {
        Settings p;
        p.bands={{{Type::Saturation,6,35},{Type::Overdrive,16,65},{Type::Fuzz,10,28}}};
        p.mix.bandMix={.9,.8,.4};
        p.mix.globalMix=wet?1:0;
        p.mix.outputGainDb=-14;
        p.duck={12,6,5,180,true};
        p.mix.duckTargetFull=full?1:0;
        Engine engine;
        engine.prepare(fs,p);
        for(int n=0;n<count+int(kLatency);++n) {
            const bool routed=n<count && (n<2*fs || n>=4*fs);
            auto out=engine.process(n<count?source[n]:Stereo{},routed?&side[n]:nullptr);
            const int pos=n-int(kLatency);
            if(pos<0) continue;
            for(double v:out) if(!std::isfinite(v) || std::abs(v)>=1.) return 1;
            result[pos]=out;
            if(!full && !wet && pos%48==0)
                trace<<pos/48<<','<<(pos<2*fs || pos>=4*fs)<<','<<engine.reductionDb()<<'\n';
        }
        const auto name=std::string(full?"Full":"Low")+(wet?"-100.wav":"-0.wav");
        wav::write((dir/name).string().c_str(),result);
    }
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
