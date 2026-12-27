// SPDX-License-Identifier: AGPL-3.0-only
#include "../engine/Ducker.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <limits>

namespace {
using namespace contort;

double runFor(Ducker& d, int samples, Stereo input, const Stereo* external = nullptr) {
    double reduction = 0.0;
    for (int i = 0; i < samples; ++i) reduction = d.process(input, external);
    return reduction;
}
} // namespace

TEST_CASE("internal detector reaches configured duck depth with sensitivity", "[ducker][R6]") {
    constexpr double fs = 48000.0;
    Ducker d;
    DuckParams p;
    p.depthDb = 12.0;
    p.sensitivityDb = 6.0;
    p.attackMs = 5.0;
    p.releaseMs = 180.0;
    d.prepare(fs, p);

    REQUIRE(d.status() == DuckStatus::Internal);
    const double settled = runFor(d, 48000, {0.5, 0.25});
    REQUIRE(settled == Catch::Approx(12.0).margin(0.15));
    REQUIRE(std::isfinite(settled));
}

TEST_CASE("reduction output has the fixed 84 sample latency", "[ducker][R6]") {
    Ducker d;
    DuckParams p;
    p.depthDb = 24.0;
    p.attackMs = 5.0;
    p.releaseMs = 100.0;
    d.prepare(48000.0, p);

    double atLatency = 0.0;
    for (int n = 0; n <= static_cast<int>(kLatency); ++n) {
        const double reduction = d.process({1.0, 1.0}, nullptr);
        if (n < static_cast<int>(kLatency)) REQUIRE(reduction == Catch::Approx(0.0));
        if (n == static_cast<int>(kLatency)) atLatency = reduction;
    }
    REQUIRE(atLatency > 0.0);
    REQUIRE(atLatency < 0.2); // First detector sample after the 5 ms attack law.
}

TEST_CASE("release decays the envelope and depth changes are bounded", "[ducker][R6]") {
    Ducker d;
    DuckParams p;
    p.depthDb = 18.0;
    p.attackMs = 0.1;
    p.releaseMs = 180.0;
    d.prepare(48000.0, p);
    const double before = runFor(d, 48000, {1.0, 1.0});
    REQUIRE(before == Catch::Approx(18.0).margin(0.05));

    const double first = runFor(d, 1, {0.0, 0.0});
    double last = first;
    for (int i = 0; i < 4800; ++i) {
        const double current = d.process({0.0, 0.0}, nullptr);
        REQUIRE(current <= last + 1.0e-12);
        last = current;
    }
    REQUIRE(last < first);

    p.depthDb = 36.0;
    d.set(p);
    REQUIRE(d.process({1.0, 1.0}, nullptr) <= 36.0);
}

TEST_CASE("external status distinguishes missing, silent, and active input", "[ducker][R6]") {
    Ducker d;
    DuckParams p;
    p.external = true;
    p.depthDb = 20.0;
    p.attackMs = 0.1;
    p.releaseMs = 20.0;
    d.prepare(48000.0, p);

    (void)runFor(d, 128, {0.0, 0.0}, nullptr);
    REQUIRE(d.status() == DuckStatus::Missing);

    Stereo quiet{1.0e-6, -1.0e-6}; // Below -90 dBFS.
    (void)runFor(d, 48000 / 2 - 1, {0.0, 0.0}, &quiet);
    REQUIRE(d.status() == DuckStatus::Active);
    d.process({}, &quiet);
    REQUIRE(d.status() == DuckStatus::Silent);

    Stereo signal{0.25, -0.5};
    (void)runFor(d, 256, {0.0, 0.0}, &signal);
    REQUIRE(d.status() == DuckStatus::Active);
}

TEST_CASE("source switching fades and non-finite detector input stays finite", "[ducker][R6]") {
    Ducker d;
    DuckParams p;
    p.depthDb = 18.0;
    p.attackMs = 0.1;
    p.releaseMs = 10.0;
    d.prepare(48000.0, p);
    const double internal = runFor(d, 48000, {1.0, 1.0});
    REQUIRE(internal == Catch::Approx(18.0).margin(0.05));

    p.external = true;
    d.set(p);
    Stereo silentExternal{0.0, 0.0};
    double afterFade = 0.0;
    for (int i = 0; i < 480 + static_cast<int>(kLatency); ++i)
        afterFade = d.process({1.0, 1.0}, &silentExternal);
    REQUIRE(afterFade < internal);
    REQUIRE(afterFade >= 0.0);

    Stereo invalid{std::numeric_limits<double>::quiet_NaN(),
                   std::numeric_limits<double>::infinity()};
    for (int i = 0; i < 1000; ++i)
        REQUIRE(std::isfinite(d.process(invalid, &invalid)));
}


TEST_CASE("Envelope time constants and silent status scale with sample rate", "[R6]") {
    Ducker d;
    for(int fs:{44100,48000,96000,192000}) {
        DuckParams p{12,0,1,100,true};
        d.prepare(fs,p);
        const Stereo pulse{0.,1.};
        const Stereo silent{};
        const int attack=int(std::round(.001*fs));
        const int release=fs/10;
        const double rise=runFor(d,attack+int(kLatency),{},&pulse);
        REQUIRE(rise==Catch::Approx(12*(1-std::exp(-double(attack)/(.001*fs)))).margin(1.e-9));
        runFor(d,fs/10,{},&pulse);
        const double fall=runFor(d,release+int(kLatency),{},&silent);
        REQUIRE(fall==Catch::Approx(12/std::exp(1.)).margin(1.e-9));
        runFor(d,fs/2-release-int(kLatency)-1,{},&silent);
        REQUIRE(d.status()==DuckStatus::Active);
        d.process({},&silent);
        REQUIRE(d.status()==DuckStatus::Silent);
    }
}

TEST_CASE("Internal detector retains headroom after input boost", "[R6]") {
    Ducker d;
    d.prepare(48000,{12,-36,1,100,false});
    REQUIRE(runFor(d,4800,{100,0})==Catch::Approx(12));
}
