// SPDX-License-Identifier: AGPL-3.0-only
#include <catch_amalgamated.hpp>

#include "../engine/Mixer.h"

using namespace contort;

TEST_CASE("Mixer delays the raw bypass path by the fixed latency", "[mixer][R2][R3]") {
    Mixer mixer(48000.0);
    Mixer::Parameters p;
    p.globalBypass = true;
    mixer.setParameters(p);
    Stereo result{};
    for (std::size_t n = 0; n <= kLatency + 480; ++n) {
        Stereo in{n == 0 ? 1.0 : 0.0, n == 0 ? -0.5 : 0.0};
        result = mixer.process(in, Bands{}, Bands{});
        if (n == kLatency) {
            REQUIRE(result[0] == Catch::Approx(1.0));
            REQUIRE(result[1] == Catch::Approx(-0.5));
        }
    }
}

TEST_CASE("Mixer performs the correlated linear dry wet blend", "[mixer][R2]") {
    Mixer mixer(1000.0); // 10 ms control ramp
    Mixer::Parameters p;
    p.globalMix = 0.5;
    p.bandMix = {0.5, 0.0, 0.0};
    mixer.setParameters(p);
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 20; ++n) {
        Bands dry{};
        Bands wet{};
        dry[0] = {0.2, -0.2};
        wet[0] = {0.6, -0.6};
        result = mixer.process({}, dry, wet);
    }
    REQUIRE(result[0] == Catch::Approx(0.3).margin(1e-12));
    REQUIRE(result[1] == Catch::Approx(-0.3).margin(1e-12));
}

TEST_CASE("global bypass selects delayed raw input after its fade", "[mixer][R3]") {
    Mixer mixer(1000.0);
    Mixer::Parameters p;
    mixer.setParameters(p);
    for (std::size_t n = 0; n < 20; ++n) mixer.process({}, Bands{}, Bands{});
    p.globalBypass = true;
    mixer.setParameters(p);
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 20; ++n) {
        Stereo in{0.25, -0.75};
        result = mixer.process(in, Bands{}, Bands{});
    }
    REQUIRE(result[0] == Catch::Approx(0.25).margin(1e-12));
    REQUIRE(result[1] == Catch::Approx(-0.75).margin(1e-12));
}

TEST_CASE("all nine global and band mix combinations match deterministic noise", "[mixer][R2]") {
    constexpr std::array<double, 3> amounts{0.0, 0.5, 1.0};
    constexpr std::size_t count = kLatency + 257;
    std::array<double, count> drySource{};
    std::array<double, count> wetSource{};
    for (std::size_t n = 0; n < count; ++n) {
        // Integer recurrences make the stimulus repeatable across platforms.
        drySource[n] = (static_cast<double>((n * 37 + 11) % 101) - 50.0) / 64.0;
        wetSource[n] = std::clamp(2.0 * drySource[n], -0.75, 0.75);
    }
    for (double global : amounts) {
        for (double band : amounts) {
            Mixer mixer(48000.0);
            Mixer::Parameters p;
            p.globalMix = global;
            p.bandMix = {band, 0.0, 0.0};
            mixer.setParameters(p);
            Stereo got{};
            for (std::size_t n = 0; n < count; ++n) {
                Bands dry{};
                Bands wet{};
                dry[0] = {drySource[n], drySource[n]};
                const double delayedWet = n >= kLatency ? wetSource[n - kLatency] : 0.0;
                wet[0] = {delayedWet, delayedWet};
                got = mixer.process({}, dry, wet);
                if (n >= kLatency) {
                    const double d = drySource[n - kLatency];
                    const double w = wetSource[n - kLatency];
                    const double expected = d + global * band * (w - d);
                    REQUIRE(got[0] == Catch::Approx(expected).margin(1e-12));
                    REQUIRE(got[1] == Catch::Approx(expected).margin(1e-12));
                }
            }
        }
    }
}

TEST_CASE("multiple solos retain only their union", "[mixer][R3]") {
    Mixer mixer(48000.0);
    Mixer::Parameters p;
    p.globalMix = 0.0;
    p.solo = {true, false, true};
    mixer.setParameters(p); // Cold initialization applies the solo mask directly.
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 1; ++n) {
        Bands dry{};
        dry[0] = {0.1, 0.1};
        dry[1] = {0.8, 0.8};
        dry[2] = {-0.3, -0.3};
        result = mixer.process({}, dry, Bands{});
    }
    REQUIRE(result[0] == Catch::Approx(-0.2).margin(1e-12));
    REQUIRE(result[1] == Catch::Approx(-0.2).margin(1e-12));
}

TEST_CASE("band bypass selects delayed dry for that band", "[mixer][R3]") {
    Mixer mixer(48000.0);
    Mixer::Parameters p;
    p.bandBypass = {true, false, false};
    mixer.setParameters(p);
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 1; ++n) {
        Bands dry{};
        Bands wet{};
        dry[0] = {0.2, 0.2};
        wet[0] = {0.9, 0.9};
        dry[1] = {0.1, 0.1};
        wet[1] = {0.4, 0.4};
        result = mixer.process({}, dry, wet);
    }
    REQUIRE(result[0] == Catch::Approx(0.6).margin(1e-12));
    REQUIRE(result[1] == Catch::Approx(0.6).margin(1e-12));
}

TEST_CASE("solo entry and exit fade the audible mask", "[mixer][R3]") {
    Mixer mixer(1000.0); // 10 ms fades
    Mixer::Parameters p;
    p.globalMix = 0.0;
    mixer.setParameters(p);
    Bands dry{};
    dry[0] = {1.0, 1.0};
    dry[1] = {2.0, 2.0};
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 2; ++n) result = mixer.process({}, dry, Bands{});
    REQUIRE(result[0] == Catch::Approx(3.0).margin(1e-12));

    p.solo = {true, false, false};
    mixer.setParameters(p);
    for (int n = 0; n < 5; ++n) result = mixer.process({}, dry, Bands{});
    REQUIRE(result[0] > 1.0);
    REQUIRE(result[0] < 3.0);
    for (int n = 5; n < 10; ++n) result = mixer.process({}, dry, Bands{});
    REQUIRE(result[0] == Catch::Approx(1.0).margin(1e-12));

    p.solo = {false, false, false};
    mixer.setParameters(p);
    for (int n = 0; n < 5; ++n) result = mixer.process({}, dry, Bands{});
    REQUIRE(result[0] > 1.0);
    REQUIRE(result[0] < 3.0);
    for (int n = 5; n < 10; ++n) result = mixer.process({}, dry, Bands{});
    REQUIRE(result[0] == Catch::Approx(3.0).margin(1e-12));
}

TEST_CASE("duck target and output gain apply in decibels", "[mixer][R6]") {
    Mixer mixer(48000.0);
    Mixer::Parameters p;
    p.globalMix = 0.0;
    p.duckTargetFull = 1.0;
    p.outputGainDb = 6.0;
    mixer.setParameters(p);
    Bands dry{};
    dry[0] = {0.25, 0.25};
    dry[1] = {0.50, 0.50};
    dry[2] = {-0.10, -0.10};
    Stereo result{};
    for (std::size_t n = 0; n < kLatency + 1; ++n)
        result = mixer.process({}, dry, Bands{}, 6.0);
    const double expected = (0.25 + 0.50 - 0.10) *
        std::pow(10.0, 6.0 / 20.0) * std::pow(10.0, -6.0 / 20.0);
    REQUIRE(result[0] == Catch::Approx(expected).margin(1e-12));
    REQUIRE(result[1] == Catch::Approx(expected).margin(1e-12));
}

TEST_CASE("Low duck leaves the other wet branches untouched at every global mix", "[mixer][R6]") {
    for (double mix : {0., .5, 1.}) {
        Mixer mixer;
        Mixer::Parameters p;
        p.globalMix=mix;
        p.bandBypass[0]=true;
        mixer.setParameters(p);
        Bands dry{{{.3,-.3},{.1,-.1},{.2,-.2}}};
        Bands wet{{{.9,-.9},{.5,-.5},{.6,-.6}}};
        for(std::size_t n=0;n<kLatency;++n) mixer.process({},dry,{});
        const auto output=mixer.process({},dry,wet,12.);
        const double expected=.3*std::pow(10.,-.6)+.3+.8*mix;
        REQUIRE(output[0]==Catch::Approx(expected));
        REQUIRE(output[1]==Catch::Approx(-expected));
    }
}
