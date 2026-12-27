// SPDX-License-Identifier: AGPL-3.0-only
#include "Engine.h"
#include <catch_amalgamated.hpp>
#include <numbers>
#include <limits>

using namespace contort;
namespace {
constexpr int rate=48000;
Stereo tones(int n) {
    const double t=2*std::numbers::pi*n/rate;
    return {.13*std::sin(60*t)+.06*std::sin(900*t)+.035*std::sin(9000*t),
            .1*std::cos(60*t)-.05*std::sin(900*t)+.02*std::cos(9000*t)};
}
}

TEST_CASE("External kick controls whole Low or Full including dry, without feeding back", "[R3][R6]") {
    for(double mix:{0.,1.}) {
        Settings p;
        p.bands={{{Type::Fuzz,18,40},{Type::Overdrive,8,50},{Type::Distortion,12,100}}};
        p.mix.globalMix=mix;
        p.duck={12,0,5,180,true};
        Engine low,full,isolated,rest;
        low.prepare(rate,p);
        p.mix.duckTargetFull=1;
        full.prepare(rate,p);
        p.duck.depthDb=0;
        p.mix.solo={true,false,false};
        isolated.prepare(rate,p);
        p.mix.solo={false,true,true};
        rest.prepare(rate,p);
        HostDelay<double> reference;
        double envelope=0,worst=0,meterError=0;
        for(int n=0;n<68000;++n) {
            const auto x=tones(n);
            const double t=double(n)/rate;
            const Stereo kick{n<6000?std::sin(2*std::numbers::pi*65*t)*std::exp(-20*t):1.,0.};
            const Stereo* external=n<16000 || n>=64000?&kick:nullptr;
            const double r=external?std::abs(kick[0]):0;
            envelope=r+(envelope-r)*std::exp(-1./(r>envelope?240.:8640.));
            const double db=reference.push(12*envelope);
            const double g=std::pow(10.,-db/20);
            const auto a=low.process(x,external), b=full.process(x,external);
            const auto l=isolated.process(x), mh=rest.process(x);
            for(int ch=0;ch<2;++ch) {
                worst=std::max({worst,std::abs(a[ch]-g*l[ch]-mh[ch]),std::abs(b[ch]-g*(l[ch]+mh[ch]))});
            }
            meterError=std::max({meterError,std::abs(low.reductionDb()-db),std::abs(full.reductionDb()-db)});
            if(n==15999) REQUIRE(low.reductionDb()==Catch::Approx(12).margin(.1));
            if(n==63000) {
                REQUIRE(low.status()==DuckStatus::Missing);
                REQUIRE(low.reductionDb()<.1);
            }
        }
        CAPTURE(mix,worst,meterError);
        REQUIRE(worst<1e-10);
        REQUIRE(meterError<1e-8);
        REQUIRE(low.status()==DuckStatus::Active);
        REQUIRE(full.reductionDb()>11.9);
    }
}

TEST_CASE("Internal follows Input and bypass returns raw audio with no meter reduction", "[R3][R6]") {
    Engine engine;
    Settings p;
    p.inputDb=20*std::log10(2.);
    p.duck.depthDb=12;
    p.mix.outputGainDb=12;
    engine.prepare(rate,p);
    Stereo aux{1,1};
    for(int i=0;i<4800;++i) engine.process({.25,-.1},&aux);
    REQUIRE(engine.reductionDb()==Catch::Approx(6).margin(.001));
    p.mix.globalBypass=true;
    engine.set(p);
    for(int n=0;n<1600;++n) {
        const auto y=engine.process(tones(n),&aux);
        if(n>=int(kLatency)+480) {
            REQUIRE(y==tones(n-int(kLatency)));
            REQUIRE(engine.reductionDb()==0);
        }
    }
}

TEST_CASE("Nonfinite input and settings cannot poison later stereo output", "[R5]") {
    const double bad=std::numeric_limits<double>::quiet_NaN();
    Settings p;
    p.inputDb=p.globalDriveDb=p.lowHz=p.highHz=p.mix.outputGainDb=p.mix.globalMix=bad;
    p.duck={bad,bad,bad,bad,true};
    Engine e;
    e.prepare(rate,p);
    Stereo invalid{bad,std::numeric_limits<double>::infinity()};
    e.process(invalid,&invalid);
    double peak=0;
    for(int i=0;i<1000;++i) for(double v:e.process(tones(i))) {
        REQUIRE(std::isfinite(v));
        peak=std::max(peak,std::abs(v));
    }
    REQUIRE(peak>.05);
}

TEST_CASE("A single target change keeps the Low gain and fades Mid and High over 10 ms", "[R6]") {
    Engine engine, low, full;
    Settings p;
    p.duck={12,0,1,90,true};
    p.mix.globalMix=0;
    engine.prepare(rate,p);
    low.prepare(rate,p);
    p.mix.duckTargetFull=1;
    full.prepare(rate,p);
    const Stereo key{1.,0.};
    double worst=0;
    for(int n=-4000;n<1000;++n) {
        if(n==0) engine.set(p);
        const auto x=tones(n);
        const auto a=low.process(x,&key), b=full.process(x,&key), out=engine.process(x,&key);
        const double alpha=std::clamp((n-int(kLatency)+1)/480.,0.,1.);
        for(int ch=0;ch<2;++ch)
            worst=std::max(worst,std::abs(out[ch]-std::lerp(a[ch],b[ch],alpha)));
    }
    REQUIRE(worst<1e-11);
}

TEST_CASE("Manual Level, Output and external duck leave Auto Gain untouched", "[R11]") {
    Engine engine;
    Settings p;
    p.autoGain=true;
    p.bands[0].driveDb=6;
    p.mix.solo[0]=true;
    p.duck={0,0,5,100,true};
    engine.prepare(rate,p);
    double energy[4]{}, corrections[4]{};
    Stereo key{1.,0.};
    for(int step=0;step<4;++step) {
        if(step==1) p.bands[0].levelDb=3;
        if(step==2) p.mix.outputGainDb=3;
        if(step==3) p.duck.depthDb=12;
        engine.set(p);
        for(int n=step==0?-9*rate:0;n<rate;++n) {
            const double x=.05*std::sin(2*std::numbers::pi*60*n/rate);
            const auto y=engine.process({x,x},&key);
            if(n>=rate/2) energy[step]+=y[0]*y[0];
        }
        corrections[step]=engine.correctionDb(0);
    }
    for(int i=1;i<4;++i) {
        REQUIRE(corrections[i]==Catch::Approx(corrections[0]).margin(.001));
        REQUIRE(10*std::log10(energy[i]/energy[i-1])==Catch::Approx(i==3?-12:3).margin(.1));
    }
}
