// SPDX-License-Identifier: AGPL-3.0-only
#include "Band.h"
#include <catch_amalgamated.hpp>
#include <limits>
#include <numbers>

using namespace contort;

TEST_CASE("Type and factor change match two warm voices before one post filter", "[R7]") {
    Band band;
    BandParams p{Type::Saturation,12,50,30,0};
    band.prepare(48000,p,2,0,false);
    Voice oldVoice,newVoice;
    oldVoice.prepare(48000,2,p.type);
    newVoice.prepare(48000,8,Type::Overdrive);
    Post post;
    post.prepare(48000);
    HostDelay<Stereo> delayed;
    double error=0, energy=0;
    for(int n=-4800;n<2400;++n) {
        if(n==0) {
            p.type=Type::Overdrive;
            band.set(p,8,0,false);
        }
        const double v=.125*std::sin(2*std::numbers::pi*80*n/48000);
        const Stereo input{v,-v};
        const auto output=band.process(input);
        auto ref=oldVoice.process(input,12,50);
        if(n>=0) {
            const auto next=newVoice.process(input,12,50);
            const double alpha=std::clamp((n+1-480)/960.,0.,1.);
            for(int c=0;c<2;++c) ref[c]=(1-alpha)*ref[c]+alpha*next[c];
        }
        const auto expected=post.process(ref,delayed.push(input),30,false,false);
        for(int c=0;c<2;++c) {
            error+=std::pow(output[c]-expected[c],2);
            energy+=expected[c]*expected[c];
        }
    }
    REQUIRE(error/energy < std::pow(10.,-7.5));
    REQUIRE(band.factor()==8);
    REQUIRE(band.type()==Type::Overdrive);
}

TEST_CASE("Fast requests coalesce into the latest path and silence stays silent", "[R7]") {
    Band band;
    band.prepare(48000,{},4,0,false);
    for(int n=0;n<4000;++n) {
        if(n<1000) band.set({Type(n%4)},n%2?8:2,-10,true);
        const Stereo zero{};
        REQUIRE(band.process(zero)==zero);
    }
    REQUIRE(band.factor()==8);
    REQUIRE(band.type()==Type::Fuzz);
}

TEST_CASE("Extreme controls and corrupted frames recover without DC or persistent noise", "[R5]") {
    constexpr int fs=48000;
    for(auto type:{Type::Saturation,Type::Overdrive,Type::Distortion,Type::Fuzz})
        for(double c:{0.,50.,100.})
            for(double drive:{-36.,60.}) {
                Band band;
                BandParams p{type,drive<0?-12.:36.,c,0,0};
                band.prepare(fs,p,4,drive<0?-24.:24.,false);
                const auto nan=std::numeric_limits<double>::quiet_NaN();
                band.process({nan,std::numeric_limits<double>::infinity()});
                band.process({16.,-16.});
                double mean=0, tail=0;
                bool valid=true;
                for(int n=0;n<63*fs;++n) {
                    const double v=n<3*fs?.5*std::sin(2*std::numbers::pi*997*(n%fs)/fs):0.;
                    const auto y=band.process({v,-v});
                    if(n>=2*fs && n<3*fs) mean+=y[0]/fs;
                    for(double sample:y) {
                        valid &= std::isfinite(sample) && std::fpclassify(sample)!=FP_SUBNORMAL;
                        if(n>=62*fs) tail=std::max(tail,std::abs(sample));
                    }
                }
                CAPTURE(type,c,drive,mean,tail);
                CHECK(valid);
                CHECK(std::abs(mean)<1e-4);
                CHECK(tail<1e-6);
            }
}
