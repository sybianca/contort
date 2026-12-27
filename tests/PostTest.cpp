// SPDX-License-Identifier: AGPL-3.0-only
#include "../engine/Post.h"

#include <catch_amalgamated.hpp>

#include <cmath>

namespace {
using namespace contort;
constexpr double pi = 3.14159265358979323846;

double sineGain(double hz, double tone) {
    constexpr double fs = 48000.0;
    Post post;
    post.prepare(fs);
    double inputProjection = 0.0, outputProjection = 0.0;
    constexpr int frames = 96000;
    for (int n = 0; n < frames; ++n) {
        const double x = std::sin(2.0 * pi * hz * n / fs);
        const auto y = post.process({x, x}, {x, x}, tone, false, false);
        if (n >= frames - 24000) {
            const double ref = std::sin(2.0 * pi * hz * n / fs);
            inputProjection += ref * ref;
            outputProjection += y[0] * ref;
        }
    }
    return outputProjection / inputProjection;
}
} // namespace

TEST_CASE("Tone is an identity at zero and a 1.5 kHz high shelf", "[post][R5]") {
    REQUIRE(sineGain(1000.0, 0.0) == Catch::Approx(1.0).margin(1.0e-3));
    const double low = sineGain(100.0, 100.0);
    const double high = sineGain(10000.0, 100.0);
    REQUIRE(low == Catch::Approx(1.0).margin(0.02));
    REQUIRE(20.0 * std::log10(high) == Catch::Approx(12.0).margin(0.35));
    const double cut = sineGain(10000.0, -100.0);
    REQUIRE(20.0 * std::log10(cut) == Catch::Approx(-12.0).margin(0.35));
}

TEST_CASE("post high pass removes a DC step and silence freezes correction", "[post][R5]") {
    Post post;
    post.prepare(48000.0);
    Stereo y{};
    for (int n = 0; n < 96000; ++n)
        y = post.process({1.0, 1.0}, {0.0, 0.0}, 0.0, true, false);
    REQUIRE(std::abs(y[0]) < 1.0e-12);
    REQUIRE(post.correctionDb() == Catch::Approx(0.0));
    for (int n = 0; n < 144000; ++n)
        y = post.process({0.0, 0.0}, {0.0, 0.0}, 0.0, true, false);
    REQUIRE(std::isfinite(y[0]));
    REQUIRE(post.correctionDb() == Catch::Approx(0.0));
}

TEST_CASE("Auto Gain follows the three second K weighted ratio at two dB per second", "[post][R5]") {
    constexpr double fs = 48000.0;
    Post post;
    post.prepare(fs);
    double correctionAfterFourSeconds = 0.0;
    for (int n = 0; n < 4 * 48000; ++n) {
        const double x = 0.2 * std::sin(2.0 * pi * 997.0 * n / fs);
        post.process({0.5 * x, 0.5 * x}, {x, x}, 0.0, true, false);
        if (n == 4 * 48000 - 1) correctionAfterFourSeconds = post.correctionDb();
    }
    REQUIRE(correctionAfterFourSeconds == Catch::Approx(2.0).margin(0.02));

    const double frozen = post.correctionDb();
    for (int n = 0; n < 48000; ++n) {
        const double x = 0.2 * std::sin(2.0 * pi * 997.0 * n / fs);
        post.process({0.8 * x, 0.8 * x}, {x, x}, 0.0, true, true);
    }
    REQUIRE(post.correctionDb() == Catch::Approx(frozen).margin(1.0e-12));
}

TEST_CASE("Auto Gain compensates a stable two to one wet level", "[post][R5]") {
    constexpr double fs = 48000.0;
    Post post;
    post.prepare(fs);
    double dryPower = 0.0, outPower = 0.0;
    constexpr int frames = 10 * 48000;
    for (int n = 0; n < frames; ++n) {
        const double x = 0.2 * std::sin(2.0 * pi * 997.0 * n / fs);
        const auto y = post.process({0.5 * x, 0.5 * x}, {x, x}, 0.0, true, false);
        if (n >= frames - 12000) {
            dryPower += x * x;
            outPower += y[0] * y[0];
        }
    }
    REQUIRE(post.correctionDb() == Catch::Approx(6.0206).margin(0.04));
    REQUIRE(std::sqrt(outPower / dryPower) == Catch::Approx(1.0).margin(0.01));
}
