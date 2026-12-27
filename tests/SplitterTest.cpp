// SPDX-License-Identifier: AGPL-3.0-only
#include "../engine/Splitter.h"

#include <catch_amalgamated.hpp>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace {
using namespace contort;
constexpr double pi = 3.14159265358979323846;

// Independent frequency-domain oracle: bilinear-transform Butterworth
// sections and polynomial evaluation, rather than the implementation's DF2.
std::complex<double> section(double hz, double fs, double cutoff, bool hp) {
    const double k = std::tan(pi * cutoff / fs);
    const double q = std::sqrt(0.5);
    const double n = 1.0 / (1.0 + k / q + k * k);
    const double b0 = hp ? n : k * k * n;
    const double b1 = hp ? -2.0 * n : 2.0 * k * k * n;
    const double b2 = b0;
    const double a1 = 2.0 * (k * k - 1.0) * n;
    const double a2 = (1.0 - k / q + k * k) * n;
    const auto z = std::polar(1.0, -2.0 * pi * hz / fs);
    return (b0 + b1 * z + b2 * z * z) / (1.0 + a1 * z + a2 * z * z);
}
std::array<std::complex<double>, 3> oracle(double hz, double fs, double low, double high) {
    const auto lp1 = section(hz, fs, low, false);
    const auto hp1 = section(hz, fs, low, true);
    const auto lp2 = section(hz, fs, high, false);
    const auto hp2 = section(hz, fs, high, true);
    const auto lp1lr = lp1 * lp1, hp1lr = hp1 * hp1;
    const auto lp2lr = lp2 * lp2, hp2lr = hp2 * hp2;
    return {lp1lr * (lp2lr + hp2lr), hp1lr * lp2lr, hp1lr * hp2lr};
}
double measuredGain(Splitter& splitter, double hz, std::size_t band, double fs) {
    splitter.reset();
    constexpr int n = 96000;
    double si = 0.0, co = 0.0, siIn = 0.0, coIn = 0.0;
    for (int i = 0; i < n; ++i) {
        const double x = std::sin(2.0 * pi * hz * i / fs);
        const auto y = splitter.process({x, x})[band][0];
        if (i >= n - 24000) {
            si += y * std::sin(2.0 * pi * hz * i / fs);
            co += y * std::cos(2.0 * pi * hz * i / fs);
            siIn += x * std::sin(2.0 * pi * hz * i / fs);
            coIn += x * std::cos(2.0 * pi * hz * i / fs);
        }
    }
    return std::hypot(si, co) / std::hypot(siIn, coIn);
}
}

TEST_CASE("LR4 splitter matches independent response oracle", "[splitter][R1]") {
    constexpr double fs = 48000.0;
    for (const auto pair : {std::array{40.0, 400.0}, std::array{200.0, 4000.0},
                            std::array{2000.0, 4000.0}, std::array{2000.0, 16000.0},
                            std::array{40.0, 16000.0}}) {
        Splitter s;
        s.prepare(fs, pair[0], pair[1]);
        for (const auto hz : {20.0, pair[0], std::sqrt(pair[0] * pair[1]), pair[1], 20000.0}) {
            const auto expected = oracle(hz, fs, pair[0], pair[1]);
            for (std::size_t b = 0; b < 3; ++b) {
                const double got = measuredGain(s, hz, b, fs);
                REQUIRE(got == Catch::Approx(std::abs(expected[b])).margin(1.5e-3));
            }
        }
        REQUIRE(std::abs(oracle(pair[0], fs, pair[0], pair[1])[0]) == Catch::Approx(0.5).margin(1e-10));
        const double upperExpected = std::abs(section(pair[1], fs, pair[0], true) *
                                                section(pair[1], fs, pair[0], true) * 0.5);
        REQUIRE(std::abs(oracle(pair[1], fs, pair[0], pair[1])[2]) == Catch::Approx(upperExpected).margin(1e-10));
    }
}

TEST_CASE("automation clamps crossover ratio and ramps a paired request", "[splitter][R7]") {
    Splitter s;
    s.prepare(48000.0);
    s.setCutoffs(2000.0, 400.0);
    REQUIRE(s.requestedLowCutoff() == Catch::Approx(2000.0));
    REQUIRE(s.requestedHighCutoff() == Catch::Approx(400.0));
    REQUIRE(s.lowCutoff() <= s.highCutoff() * 0.5);
    for (int i = 0; i < 1440; ++i) s.process({0.0, 0.0});
    REQUIRE(s.lowCutoff() == Catch::Approx(200.0).margin(1e-9));
    REQUIRE(s.highCutoff() == Catch::Approx(400.0).margin(1e-9));

    // Repeated block snapshots must not retrigger a running ramp.
    Splitter a, b;
    a.prepare(48000.0, 200.0, 4000.0);
    b.prepare(48000.0, 200.0, 4000.0);
    a.setCutoffs(40.0, 16000.0);
    b.setCutoffs(40.0, 16000.0);
    for (int i = 0; i < 2000; ++i) {
        if (i % 64 == 0) b.setCutoffs(40.0, 16000.0);
        const Stereo x{0.1 * std::sin(i * 0.13), -0.07 * std::cos(i * 0.09)};
        const auto ya = a.process(x), yb = b.process(x);
        for (int band = 0; band < 3; ++band)
            for (int ch = 0; ch < 2; ++ch) REQUIRE(ya[band][ch] == Catch::Approx(yb[band][ch]).margin(1e-12));
        REQUIRE(a.lowCutoff() <= a.highCutoff() * 0.5 + 1e-10);
    }
}

TEST_CASE("Rapid paired sweeps retain the octave gap across sample rates", "[splitter][R7]") {
    for (int fs : {44100,48000,96000,192000}) {
        Splitter split;
        split.prepare(fs);
        double peak=0, minRatio=1000;
        bool finite=true;
        for(int i=0;i<fs;++i) {
            if(i%(fs/20)==0) {
                if((i/(fs/20))%2==0) split.setCutoffs(2000,16000);
                else split.setCutoffs(40,400);
            }
            const auto bands=split.process({.1*std::sin(2*pi*80*i/fs),.1*std::cos(2*pi*900*i/fs)});
            minRatio=std::min(minRatio,split.highCutoff()/split.lowCutoff());
            for(auto& band:bands) for(double v:band) {
                finite=finite && std::isfinite(v);
                peak=std::max(peak,std::abs(v));
            }
        }
        CAPTURE(fs,peak,minRatio);
        REQUIRE(finite);
        REQUIRE(minRatio>=2.-1e-10);
        REQUIRE(peak<1.);
    }
}

TEST_CASE("Simultaneous automation pairs agree across block divisions", "[splitter][R7]") {
    // At one timestamp either cutoff can arrive first. Both events are
    // consumed before processing the next sample. Blocks may resend targets.
    auto render=[](int block,bool reverse) {
        Splitter split;
        split.prepare(48000);
        double lo=200,hi=4000;
        std::vector<Bands> frames(48000);
        for(int i=0;i<48000;++i) {
            if(i%block==0) split.setCutoffs(lo,hi);
            if(i%2400==17) {
                const double nextLo=(i/2400)%2 ? 40 : 2000;
                const double nextHi=(i/2400)%3 ? 16000 : 400;
                if(reverse) hi=nextHi;
                else lo=nextLo;
                split.setCutoffs(lo,hi);
                lo=nextLo;
                hi=nextHi;
                split.setCutoffs(lo,hi);
            }
            frames[i]=split.process({.1*std::sin(.03*i),.3*std::cos(.16*i)});
        }
        return frames;
    };
    const auto expected=render(1,false);
    for(int block:{1,64,511}) {
        const auto actual=render(block,true);
        double peak=0;
        for(std::size_t n=0;n<actual.size();++n)
            for(int b=0;b<3;++b)
                for(int c=0;c<2;++c)
                    peak=std::max(peak,std::abs(actual[n][b][c]-expected[n][b][c]));
        CAPTURE(block,peak);
        REQUIRE(peak<1.e-6);
    }
}
