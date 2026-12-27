// SPDX-License-Identifier: AGPL-3.0-only

#include "Voice.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <numbers>

namespace
{
constexpr double kRate = 48000.0;
}

TEST_CASE("Stereo voice preserves channel order and delays its controls to the internal rate")
{
    for (const int factor : { 2, 4, 8 })
    {
        CAPTURE(factor);
        contort::Voice voice;
        voice.prepare(kRate, factor, contort::Type::Saturation);
        std::array<contort::Oversampler, 2> reference;
        for (auto& channel : reference)
            channel.prepare(factor);
        const int inputDelay = factor == 2 ? 24 : (factor == 4 ? 36 : 42);

        for (int frame = 0; frame < 300; ++frame)
        {
            const contort::Stereo input { 0.1 * std::sin(0.13 * frame),
                                          0.2 * std::cos(0.19 * frame) };
            const auto output = voice.process(input, frame % 17, frame % 91);
            const auto sourceFrame = std::max(0, frame - inputDelay);
            const contort::Transfer shape(contort::Type::Saturation,
                                          sourceFrame % 17, sourceFrame % 91);
            for (std::size_t channel = 0; channel < output.size(); ++channel)
            {
                const auto expected = reference[channel].process(input[channel], shape);
                CHECK(std::abs(output[channel] - expected) < 1e-14);
            }
        }
    }
}

TEST_CASE("Fuzz gate is stereo-linked and its status follows the wet path latency")
{
    for (const int factor : { 2, 4, 8 })
    {
        CAPTURE(factor);
        contort::Voice voice;
        voice.prepare(kRate, factor, contort::Type::Fuzz);
        CHECK(voice.gateClosed());
        constexpr int changeFrame = 100;
        for (int frame = 0; frame < 250; ++frame)
        {
            voice.process({}, 0.0, frame < changeFrame ? 100.0 : 0.0);
            CHECK(voice.gateClosed() == (frame < changeFrame + static_cast<int>(contort::kLatency)));
        }

        voice.reset();
        double rightPeak = 0.0;
        for (int frame = 0; frame < 300; ++frame)
        {
            const auto wet = voice.process({ 0.5, 0.02 }, 0.0, 100.0);
            rightPeak = std::max(rightPeak, std::abs(wet[1]));
        }
        CHECK(rightPeak > 0.05);
        CHECK_FALSE(voice.gateClosed());

        voice.reset();
        for (int frame = 0; frame < 300; ++frame)
        {
            const auto wet = voice.process({ 0.0, 0.02 }, 0.0, 100.0);
            CHECK(wet[1] == 0.0);
            CHECK(voice.gateClosed());
        }
    }
}

TEST_CASE("Overdrive band-pass has unity peak gain at 900 Hz before character boost")
{
    contort::Voice voice;
    voice.prepare(kRate, 4, contort::Type::Overdrive);
    contort::Oversampler reference;
    reference.prepare(4);
    const contort::Transfer shape(contort::Type::Overdrive, 0.0, 50.0);
    double wetEnergy = 0.0;
    double staticEnergy = 0.0;
    for (int frame = 0; frame < 9600; ++frame)
    {
        const double input = 1e-5 * std::sin(2.0 * std::numbers::pi * 900.0 * frame / kRate);
        const auto wet = voice.process({ input, 0.0 }, 0.0, 50.0);
        const auto direct = reference.process(input, shape);
        CHECK(wet[1] == 0.0);
        if (frame >= 4800)
        {
            wetEnergy += wet[0] * wet[0];
            staticEnergy += direct * direct;
        }
    }
    CHECK(std::abs(std::sqrt(wetEnergy / staticEnergy) - 1.75) < 1e-5);
}

TEST_CASE("Invalid voice inputs cannot contaminate the filter histories")
{
    const auto nan = std::numeric_limits<double>::quiet_NaN();
    const auto infinity = std::numeric_limits<double>::infinity();
    contort::Voice voice;
    voice.prepare(192000.0, 8, contort::Type::Overdrive);
    voice.process({ 16.0, -16.0 }, 60.0, 100.0);
    auto clean = voice;
    CHECK(voice.process({ nan, infinity }, nan, infinity) == clean.process({}, 0.0, 50.0));
    for (int frame = 0; frame < 400; ++frame)
    {
        const auto output = voice.process({}, 0.0, 50.0);
        CHECK(output == clean.process({}, 0.0, 50.0));
        CHECK(std::isfinite(output[0]));
        CHECK(std::isfinite(output[1]));
    }
    voice.reset();
    CHECK(voice.process({}, 0.0, 50.0) == contort::Stereo {});
}
