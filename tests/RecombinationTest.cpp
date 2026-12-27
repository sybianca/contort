// SPDX-License-Identifier: AGPL-3.0-only
#include "Splitter.h"
#include <catch_amalgamated.hpp>
#include <numbers>

namespace {
// Analytic LR4 sum reduces to a second-order all-pass. Use a direct-form I
// reference with reversed numerator, independent of the split filter states.
struct Reference {
    double a, b;
    double x1{}, x2{}, y1{}, y2{};
    explicit Reference(double hz) {
        const double w = 2 * std::numbers::pi * hz / 48000;
        const double alpha = std::sin(w) / std::sqrt(2.);
        a = -2 * std::cos(w) / (1 + alpha);
        b = (1 - alpha) / (1 + alpha);
    }
    double tick(double x) {
        const double y = b*x + a*x1 + x2 - a*y1 - b*y2;
        x2=x1; x1=x; y2=y1; y1=y;
        return y;
    }
};
}

TEST_CASE("20 s log sweep nulls against two analytic all-passes", "[R1]") {
    for (auto pair : {std::array{40.,400.}, std::array{200.,4000.},
                      std::array{2000.,4000.}, std::array{2000.,16000.},
                      std::array{40.,16000.}}) {
        contort::Splitter split;
        split.prepare(48000, pair[0], pair[1]);
        Reference first(pair[0]), second(pair[1]);
        double err=0, energy=0, phase=0, rightPeak=0;
        constexpr int length = 20 * 48000;
        double step = 2 * std::numbers::pi * 20 / 48000;
        const double rate = std::pow(1000., 1./length);
        for (int i=0; i<length; ++i) {
            const double x = .12589254117941673 * std::sin(phase);
            phase += step;
            step *= rate;
            auto y = split.process({x,0});
            const double ref = second.tick(first.tick(x));
            const double diff = y[0][0]+y[1][0]+y[2][0]-ref;
            err += diff*diff;
            energy += ref*ref;
            for (auto band : y) rightPeak = std::max(rightPeak,std::abs(band[1]));
        }
        const double residualDb = 10*std::log10(err/energy);
        CAPTURE(pair, residualDb);
        SUCCEED("Sweep " << pair[0] << "/" << pair[1] << " Hz: " << residualDb << " dB");
        REQUIRE(residualDb < -95);
        REQUIRE(rightPeak == 0);
    }
}

namespace {
// Evaluate the time-varying difference equation from two previous
// input/output pairs and the coefficients active at those instants.
// The DUT uses current coefficients and transposed state instead.
struct HistorySection {
    struct Frame { double x{},y{},b0{},a1{},a2{}; } prev, older;
    double tick(double x, double w, bool high) {
        const double alpha=std::sin(w)/std::sqrt(2.);
        const double norm=1/(1+alpha);
        const double b0=.5*(1+(high?1:-1)*std::cos(w))*norm;
        const double y=b0*x + (high?-2:2)*prev.b0*prev.x - prev.a1*prev.y
                       + older.b0*older.x - older.a2*older.y;
        older=prev;
        prev={x,y,b0,-2*std::cos(w)*norm,(1-alpha)*norm};
        return y;
    }
};
struct MobileSum {
    HistorySection lp1,lp2,hp1,hp2;
    double tick(double x, double hz) {
        const double w=2*std::numbers::pi*hz/48000;
        return lp2.tick(lp1.tick(x,w,false),w,false)
              +hp2.tick(hp1.tick(x,w,true),w,true);
    }
};
}

TEST_CASE("Mobile LR sum matches serial time-varying reference", "[R1][R7]") {
    contort::Splitter split;
    split.prepare(48000,40,400);
    MobileSum first, second;
    double error=0, energy=0;
    for(int n=0;n<48000;++n) {
        const bool rising=(n/2400)%2==0;
        if(n%2400==0) split.setCutoffs(rising?2000:40,rising?16000:400);
        const double t=std::min(1.,(n%2400+1)/1440.);
        const double u=rising?t:1-t;
        const double x=.1*std::sin(.0104*n)+.05*std::cos(.83*n);
        auto y=split.process({x,0});
        const double ref=second.tick(first.tick(x,40*std::pow(50.,u)),400*std::pow(40.,u));
        const double diff=y[0][0]+y[1][0]+y[2][0]-ref;
        energy+=ref*ref;
        error+=diff*diff;
    }
    const double residual=10*std::log10(error/energy);
    CAPTURE(residual);
    REQUIRE(residual < -95);
}
