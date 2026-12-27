// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Band.h"
#include "Mixer.h"
#include "Ducker.h"
#include "Splitter.h"

namespace contort {
struct Settings {
    std::array<BandParams,3> bands{};
    double inputDb=0, globalDriveDb=0, lowHz=200, highHz=4000;
    bool autoGain=false;
    int factor=4;
    Mixer::Parameters mix{};
    DuckParams duck{};
};

// One instance per stereo bus. Only prepare() may allocate.
class Engine {
    Splitter split_;
    std::array<Band,3> bands_;
    Ramp input_;
    Mixer mixer_;
    Ducker detector_;
    HostDelay<Mixer::Parameters> outputControls_;
    Mixer::Parameters mix_{};
    int rampLength_{};
public:
    void prepare(double fs,const Settings& p={}) {
        fs=bounded(fs,44100,192000,48000);
        rampLength_=int(std::lround(.010*fs));
        split_.prepare(fs,bounded(p.lowHz,40,2000,200),bounded(p.highHz,400,16000,4000));
        mixer_.prepare(fs);
        detector_.prepare(fs,p.duck);
        input_.set(bounded(p.inputDb,-24,24),0);
        for(int i=0;i<3;++i)
            bands_[i].prepare(fs,p.bands[i],p.factor,p.globalDriveDb,p.autoGain);
        outputControls_.reset(p.mix);
        mix_=p.mix;
    }
    void set(const Settings& p) noexcept {
        detector_.set(p.duck);
        split_.setCutoffs(bounded(p.lowHz,40,2000,200),bounded(p.highHz,400,16000,4000));
        input_.set(bounded(p.inputDb,-24,24),rampLength_);
        for(int i=0;i<3;++i) bands_[i].set(p.bands[i],p.factor,p.globalDriveDb,p.autoGain);
        mix_=p.mix;
    }
    Stereo process(Stereo raw,const Stereo* sidechain=nullptr) noexcept {
        raw=clean(raw);
        const double gain=linearGain(input_.tick());
        const Stereo input{raw[0]*gain,raw[1]*gain};
        const double reduction=detector_.process(input,sidechain);
        const auto dry=split_.process(input);
        Bands wet{};
        for(int i=0;i<3;++i) wet[i]=bands_[i].process(dry[i]);
        mixer_.setParameters(outputControls_.push(mix_));
        return mixer_.process(raw,dry,wet,reduction);
    }
    DuckStatus status() const noexcept { return detector_.status(); }
    double reductionDb() const noexcept { return mixer_.reductionDb(); }
    double correctionDb(std::size_t band) const noexcept { return bands_[band].correctionDb(); }
};
}
