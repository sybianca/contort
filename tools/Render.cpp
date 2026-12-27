// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"
#include "Probe.h"
#include "Wav.h"
#include <iostream>
#include <string_view>

int main(int argc,char** argv) try {
    using namespace contort;
    Settings settings;
    wav::Audio audio, aux;
    const bool gainTest=argc==4 && (std::string_view(argv[3])=="R11-On" || std::string_view(argv[3])=="R11-Off");
    if(gainTest) {
        audio=wav::read(argv[1]);
        if(audio.size()!=10*wav::rate) throw std::runtime_error("R11 expects a 10 s reference");
        settings.autoGain=std::string_view(argv[3])=="R11-On";
        for(auto& band:settings.bands) band={Type::Saturation,6,35};
    } else if(argc==2) {
        audio.resize(2*wav::rate);
        for(int i=0;i<int(audio.size());++i) {
            const double fade=std::min({1.,i/480.,(int(audio.size())-1-i)/480.});
            auto x=stimulus(i,wav::rate);
            audio[i]={fade*x[0],fade*x[1]};
        }
        settings.bands={{{Type::Saturation,6,35},{Type::Overdrive,16,65},{Type::Fuzz,10,28}}};
        settings.mix.outputGainDb=-20;
    } else if(argc==4 || argc==6) {
        constexpr std::array<std::string_view,4> names{"Saturation","Overdrive","Distortion","Fuzz"};
        const auto it=std::find(names.begin(),names.end(),argv[3]);
        if(it==names.end()) throw std::runtime_error("Unknown type");
        audio=wav::read(argv[1]);
        if(argc==6) {
            aux=wav::read(argv[4]);
            const std::string_view target=argv[5];
            if(target!="Low" && target!="Full") throw std::runtime_error("Expected Low or Full");
            settings.duck={12,0,5,180,true};
            settings.mix.duckTargetFull=target=="Full";
        }
        for(auto& band:settings.bands) band={Type(it-names.begin()),12,50};
    } else {
        std::cerr<<"Usage: contort-render output.wav | input.wav output.wav Type [sidechain.wav Low|Full] | input.wav output.wav R11-On|R11-Off\n";
        return 2;
    }
    Engine engine;
    engine.prepare(wav::rate,settings);
    if(gainTest)
        for(const auto& frame:audio) engine.process(frame);
    for(std::size_t i=0;i<audio.size()+kLatency;++i) {
        auto y=engine.process(i<audio.size()?audio[i]:Stereo{},i<aux.size()?&aux[i]:nullptr);
        if(i>=kLatency) audio[i-kLatency]=y;
    }
    wav::write(argv[argc==2?1:2],audio);
} catch(const std::exception& e) {
    std::cerr<<e.what()<<'\n';
    return 1;
}
