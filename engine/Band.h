// SPDX-License-Identifier: AGPL-3.0-only
#pragma once
#include "Control.h"
#include "Post.h"
#include "Voice.h"

namespace contort {
struct BandParams {
    Type type=Type::Saturation;
    double driveDb=0, character=50, tone=0, levelDb=0;
};

class Band {
    struct Choice {
        int factor;
        Type type;
        bool operator==(const Choice&) const = default;
    };
    struct OutputControls { double tone,level; bool automatic; };
    double fs_{};
    int warm_{}, fade_{}, elapsed_{};
    std::size_t active_{};
    Choice current_{4,Type::Saturation}, destination_=current_, requested_=current_;
    std::array<Voice,2> voices_;
    Post post_;
    HostDelay<Stereo> dry_;
    HostDelay<OutputControls> controls_;
    Ramp drive_, character_, tone_, level_;
    bool automatic_{};
    double tapIn_{}, tapOut_{};

public:
    void prepare(double fs, const BandParams& p, int factor, double globalDrive, bool automatic) {
        post_.prepare(fs);
        fs_=fs;
        restart(p,factor,globalDrive,automatic);
    }

    // Same state as after prepare(), without allocating. Needs a prior prepare().
    void reset(const BandParams& p, int factor, double globalDrive, bool automatic) noexcept {
        post_.reset();
        restart(p,factor,globalDrive,automatic);
    }

private:
    void restart(const BandParams& p, int factor, double globalDrive, bool automatic) noexcept {
        const double fs=fs_;
        tapIn_={}; tapOut_={};
        warm_=std::max(int(kLatency),int(std::lround(.010*fs)));
        fade_=int(std::lround(.020*fs));
        active_=elapsed_=0;
        dry_.reset();
        set(p,factor,globalDrive,automatic,true);
        current_=destination_=requested_;
        voices_[0].prepare(fs,current_.factor,current_.type);
        controls_.reset({tone_.value,level_.value,automatic_});
    }

public:

    void set(const BandParams& p,int factor,double globalDrive,bool automatic,bool cold=false) noexcept {
        requested_={factor==2||factor==8?factor:4,p.type};
        const int length=cold?0:warm_;
        drive_.set(bounded(p.driveDb,-12,36)+bounded(globalDrive,-24,24),length);
        character_.set(bounded(p.character,0,100,50),length);
        tone_.set(bounded(p.tone,-100,100),length);
        level_.set(bounded(p.levelDb,-36,12),length);
        automatic_=automatic;
    }

    Stereo process(Stereo x) noexcept {
        if(current_==destination_ && requested_!=current_) {
            destination_=requested_;
            voices_[1-active_].prepare(fs_,destination_.factor,destination_.type);
            voices_[1-active_].inheritEnvelope(voices_[active_]);
            elapsed_=0;
        }
        const double drive=drive_.tick(), character=character_.tick();
        auto wet=voices_[active_].process(x,drive,character);
        bool closed=voices_[active_].gateClosed();
        if(destination_!=current_) {
            auto& next=voices_[1-active_];
            const auto future=next.process(x,drive,character);
            if(++elapsed_>warm_) {
                const double amount=double(elapsed_-warm_)/fade_;
                for(std::size_t ch=0;ch<2;++ch) wet[ch]=std::lerp(wet[ch],future[ch],amount);
                closed=closed && next.gateClosed();
                if(elapsed_==warm_+fade_) {
                    active_=1-active_;
                    current_=destination_;
                    closed=next.gateClosed();
                }
            }
        }
        const auto ctl=controls_.push({tone_.tick(),level_.tick(),automatic_});
        const auto aligned=dry_.push(x);
        const std::size_t loud=std::abs(aligned[1])>std::abs(aligned[0])?1:0;
        tapIn_=aligned[loud]; tapOut_=wet[loud];
        auto out=post_.process(wet,aligned,ctl.tone,ctl.automatic,closed);
        const double gain=linearGain(ctl.level);
        for(double& v:out) v=std::isfinite(v) && std::abs(v)>=1e-30 ? gain*v : 0.;
        return out;
    }

    Type type() const noexcept { return current_.type; }
    // Last aligned cell input (before Drive) and shaper output (before DC) of the louder channel.
    double tapInput() const noexcept { return tapIn_; }
    double tapOutput() const noexcept { return tapOut_; }
    int factor() const noexcept { return current_.factor; }
    double correctionDb() const noexcept { return post_.correctionDb(); }
    void restoreCorrection(double db) noexcept { post_.restoreCorrection(db); }
};
}
