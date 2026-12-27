// SPDX-License-Identifier: AGPL-3.0-only
#include "Oversampler.h"
#include "Splitter.h"
#include "Transfer.h"
#include "Mixer.h"
#include <catch_amalgamated.hpp>
#include <array>
#include <algorithm>
#include <cmath>
#include <complex>
#include <numbers>

using namespace contort;

TEST_CASE("A distorted Low produces a third harmonic above its input crossover", "[R4]") {
    for (int factor : {2,4,8}) {
        contort::Splitter split;
        split.prepare(48000);
        contort::Oversampler os;
        os.prepare(factor);
        contort::Transfer shape(contort::Type::Distortion,24,50);
        std::complex<double> fundamental{}, third{};
        for(int i=0;i<96000;++i) {
            const double phase=2*std::numbers::pi*90*i/48000;
            const auto low=split.process({.5*std::sin(phase),0})[0][0];
            const double sample=os.process(low,shape);
            if(i>=48000) {
                fundamental+=sample*std::polar(1.,-phase);
                third+=sample*std::polar(1.,-3*phase);
            }
        }
        const double ratio=20*std::log10(std::abs(third/fundamental));
        CAPTURE(factor,ratio);
        REQUIRE(ratio > -35);
    }
}

namespace {
using namespace contort;

struct TestPath {
    Splitter splitter;
    std::array<std::array<Oversampler, 2>, 3> oversamplers;
    Mixer mixer;
    std::array<double, 3> wetScale{1.0, 1.0, 1.0};

    explicit TestPath(int factor, double sampleRate = 48000.0) : mixer(sampleRate) {
        splitter.prepare(sampleRate);
        for (auto& pair : oversamplers) for (auto& os : pair) os.prepare(factor);
    }

    Stereo process(const Stereo& input, const Mixer::Parameters& parameters,
                   Bands* dryTap = nullptr, Bands* wetTap = nullptr) {
        mixer.setParameters(parameters);
        const Bands dry = splitter.process(input);
        Bands wet{};
        for (std::size_t b = 0; b < 3; ++b) {
            for (std::size_t ch = 0; ch < 2; ++ch) {
                const double scale = wetScale[b];
                wet[b][ch] = oversamplers[b][ch].process(dry[b][ch], [scale](double x) { return scale * x; });
            }
        }
        if (dryTap) *dryTap = dry;
        if (wetTap) *wetTap = wet;
        return mixer.process(input, dry, wet);
    }
};

Stereo deterministicInput(std::size_t n) {
    // Two distinct deterministic channels; no RNG state or platform library involved.
    const auto left = static_cast<int>((n * 73 + 19) % 257) - 128;
    const auto right = static_cast<int>((n * 131 + 47) % 263) - 131;
    return {static_cast<double>(left) / 512.0, static_cast<double>(right) / 524.0};
}
}

TEST_CASE("Splitter, oversampler and mixer preserve aligned dry wet mixes", "[R2][path]") {
    constexpr std::array<double, 3> amounts{0.0, 0.5, 1.0};
    constexpr std::size_t count = kLatency + 1024;
    for (const int factor : {2, 4, 8}) {
        for (const double global : amounts) {
            for (const double bandMix : amounts) {
                CAPTURE(factor, global, bandMix);
                TestPath path(factor);
                Mixer::Parameters p;
                p.globalMix = global;
                p.bandMix = {bandMix, bandMix, bandMix};
                path.mixer.setParameters(p);
                std::array<Bands, count> dryHistory{};
                std::array<Bands, count> wetHistory{};
                for (std::size_t n = 0; n < count; ++n) {
                    Bands dry{}, wet{};
                    const auto input = deterministicInput(n);
                    const auto output = path.process(input, p, &dry, &wet);
                    dryHistory[n] = dry;
                    wetHistory[n] = wet;
                    if (n < kLatency) continue;

                    // This oracle uses the separately captured aligned branches and
                    // the SPEC's linear blend equation, not Mixer internals.
                    Stereo expected{};
                    for (std::size_t ch = 0; ch < 2; ++ch) {
                        for (std::size_t b = 0; b < 3; ++b) {
                            const double d = dryHistory[n - kLatency][b][ch];
                            const double w = wetHistory[n][b][ch];
                            expected[ch] += d + global * bandMix * (w - d);
                        }
                        REQUIRE(output[ch] == Catch::Approx(expected[ch]).margin(2e-12));
                    }
                }
            }
        }
    }
}

TEST_CASE("bypass and solo routing use the delayed splitter branches", "[R2][R3][path]") {
    constexpr std::size_t count = kLatency + 700;
    for (const int factor : {2, 4, 8}) {
        DYNAMIC_SECTION(factor << " band bypass keeps its dry branch") {
            TestPath path(factor);
            path.wetScale = {2.0, 1.5, 0.5};
            Mixer::Parameters p;
            p.globalMix = 1.0;
            p.bandBypass = {true, false, false};
            path.mixer.setParameters(p);
            std::array<Bands, count> dryHistory{};
            std::array<Bands, count> wetHistory{};
            for (std::size_t n = 0; n < count; ++n) {
                Bands dry{}, wet{};
                const auto output = path.process(deterministicInput(n), p, &dry, &wet);
                dryHistory[n] = dry;
                wetHistory[n] = wet;
                if (n < kLatency) continue;
                for (std::size_t ch = 0; ch < 2; ++ch) {
                    double expected = dryHistory[n-kLatency][0][ch];
                    expected += wetHistory[n][1][ch] + wetHistory[n][2][ch];
                    REQUIRE(output[ch] == Catch::Approx(expected).margin(2e-12));
                }
            }
        }

        DYNAMIC_SECTION(factor << " multiple solos retain their union") {
            TestPath path(factor);
            Mixer::Parameters p;
            p.globalMix = 0.0;
            p.solo = {true, false, true};
            path.mixer.setParameters(p);
            std::array<Bands, count> history{};
            for (std::size_t n = 0; n < count; ++n) {
                Bands dry{};
                const auto output = path.process(deterministicInput(n), p, &dry, nullptr);
                history[n] = dry;
                if (n < kLatency) continue;
                for (std::size_t ch = 0; ch < 2; ++ch)
                    REQUIRE(output[ch] == Catch::Approx(history[n-kLatency][0][ch] + history[n-kLatency][2][ch]).margin(2e-12));
            }
        }

        DYNAMIC_SECTION(factor << " global bypass selects the raw input delayed by 84 samples") {
            TestPath path(factor);
            Mixer::Parameters p;
            p.globalBypass = true;
            path.mixer.setParameters(p);
            std::array<Stereo, count> raw{};
            for (std::size_t n = 0; n < count; ++n) {
                raw[n] = deterministicInput(n);
                const auto output = path.process(raw[n], p);
                if (n >= kLatency)
                    for (std::size_t ch = 0; ch < 2; ++ch)
                        REQUIRE(output[ch] == Catch::Approx(raw[n-kLatency][ch]).margin(2e-12));
            }
        }
    }
}

TEST_CASE("band bypass has a measured 10 ms linear fade on a sustained bass", "[R3][path]") {
    constexpr double fs = 48000.0;
    constexpr std::size_t count = kLatency + 960;
    TestPath path(4, fs);
    path.wetScale = {2.0, 1.0, 1.0};
    Mixer::Parameters p;
    p.globalMix = 1.0;
    p.bandMix = {1.0, 0.0, 0.0};
    p.solo[0] = true;
    path.mixer.setParameters(p);
    std::array<Bands, count> dryHistory{};
    std::array<Bands, count> wetHistory{};
    auto sample = [=](std::size_t n) {
        const double x = 0.35 * std::sin(2.0 * std::numbers::pi * 80.0 * static_cast<double>(n) / fs);
        return Stereo{x, x};
    };
    // Warm splitter and all latency lines at a stable 80 Hz level.
    for (std::size_t n = 0; n < kLatency + 480; ++n) {
        Bands dry{}, wet{};
        path.process(sample(n), p, &dry, &wet);
        dryHistory[n] = dry;
        wetHistory[n] = wet;
    }
    p.bandBypass[0] = true;
    path.mixer.setParameters(p);
    double midpoint = 0.0;
    std::size_t measuredSamples = 0;
    for (std::size_t i = 0; i < 480; ++i) {
        const auto n = kLatency + 480 + i;
        Bands dry{}, wet{};
        const auto output = path.process(sample(n), p, &dry, &wet);
        dryHistory[n] = dry;
        wetHistory[n] = wet;
        const double d = dryHistory[n-kLatency][0][0];
        const double w = wetHistory[n][0][0];
        if (std::abs(w - d) <= 1e-4) continue;
        const double measuredBypass = 1.0 - (output[0] - d) / (w - d);
        ++measuredSamples;
        REQUIRE(measuredBypass == Catch::Approx(static_cast<double>(i + 1) / 480.0).margin(2e-9));
        if (i == 239) midpoint = measuredBypass;
    }
    REQUIRE(measuredSamples > 400);
    REQUIRE(midpoint == Catch::Approx(0.5).margin(2e-9));
}

TEST_CASE("Global bypass follows the delayed raw path across a sustained bass fade", "[R3][path]") {
    for (double hz : {80.,191.}) {
        TestPath path(4);
        Mixer::Parameters p;
        p.globalMix=0;
        std::array<double,kLatency> aligned{};
        double energy=0, rawEnergy=0, worst=0;
        for(int n=0;n<48480;++n) {
            const double x=.35*std::sin(2*std::numbers::pi*hz*n/48000);
            p.globalBypass=n>=48000;
            Bands dry{};
            const double y=path.process({x,x},p,&dry)[0];
            const auto idx=n%kLatency;
            if(p.globalBypass) {
                const double raw=.35*std::sin(2*std::numbers::pi*hz*(n-kLatency)/48000);
                const double expected=std::lerp(aligned[idx],raw,(n-47999)/480.);
                worst=std::max(worst,std::abs(y-expected));
                energy+=y*y;
                rawEnergy+=raw*raw;
            }
            aligned[idx]=dry[0][0]+dry[1][0]+dry[2][0];
        }
        const double changeDb=10*std::log10(energy/rawEnergy);
        CAPTURE(hz, changeDb);
        REQUIRE(worst < 1e-10);
    }
}
