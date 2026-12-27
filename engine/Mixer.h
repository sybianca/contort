// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Control.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace contort {

// Final parallel wet/dry stage. dryBands and rawInput are delayed internally
// by kLatency; wetBands must already have the same latency.
class Mixer {
public:
    struct Parameters {
        double globalMix = 1.0;
        std::array<double, 3> bandMix{1.0, 1.0, 1.0};
        std::array<bool, 3> bandBypass{false, false, false};
        std::array<bool, 3> solo{false, false, false};
        bool globalBypass = false;
        bool operator==(const Parameters&) const = default;
        // 0 = Low target, 1 = Full target.
        double duckTargetFull = 0.0;
        double outputGainDb = 0.0;
    };

    explicit Mixer(double fs=48000) noexcept { prepare(fs); }

    void prepare(double fs) noexcept {
        length_=std::max(1,int(std::lround(fs*.010)));
        reset();
    }
    void reset() noexcept {
        raw_.reset();
        dry_.reset();
        started_=false;
        reduction_=0;
        setParameters({});
    }
    void setParameters(const Parameters& p) noexcept {
        if(started_ && p==target_) return;
        target_=p;
        const int steps=started_?length_:0;
        global_.set(bounded(p.globalMix,0,1,1),steps);
        output_.set(bounded(p.outputGainDb,-24,24),steps);
        bypass_.set(p.globalBypass,steps);
        full_.set(bounded(p.duckTargetFull,0,1),steps);
        const bool all=!p.solo[0] && !p.solo[1] && !p.solo[2];
        for(std::size_t i=0;i<3;++i) {
            amount_[i].set(bounded(p.bandMix[i],0,1,1),steps);
            enabled_[i].set(!p.bandBypass[i],steps);
            heard_[i].set(all || p.solo[i],steps);
        }
    }

    Stereo process(const Stereo& rawInput,const Bands& dryBands,const Bands& wet,
                   double duckReductionDb=0) noexcept {
        started_=true;
        const Stereo raw=raw_.push(rawInput);
        const Bands dry=dry_.push(dryBands);
        const double global=global_.tick(), bypass=bypass_.tick();
        const double gain=linearGain(output_.tick());
        const double duck=linearGain(-bounded(duckReductionDb,0,36));
        const double other=std::lerp(1.,duck,full_.tick());
        reduction_=bypass==1 || duck==1 ? 0 : -20*std::log10(std::lerp(duck,1.,bypass));
        Stereo sum{};
        for(std::size_t i=0;i<3;++i) {
            const double mix=global*amount_[i].tick()*enabled_[i].tick();
            const double scale=heard_[i].tick()*(i==0?duck:other);
            for(std::size_t ch=0;ch<2;++ch)
                sum[ch]+=scale*std::lerp(dry[i][ch],wet[i][ch],mix);
        }
        for(std::size_t ch=0;ch<2;++ch) sum[ch]=std::lerp(gain*sum[ch],raw[ch],bypass);
        return sum;
    }
    double reductionDb() const noexcept { return reduction_; }

private:
    HostDelay<Stereo> raw_;
    HostDelay<Bands> dry_;
    Parameters target_{};
    bool started_{};
    int length_{};
    double reduction_{};
    Ramp global_,output_,bypass_,full_;
    std::array<Ramp,3> amount_,enabled_,heard_;
};
}
