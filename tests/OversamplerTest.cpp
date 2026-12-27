// SPDX-License-Identifier: AGPL-3.0-only

#include "Oversampler.h"

#include <catch_amalgamated.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <cstddef>
#include <numbers>

namespace
{
template <std::size_t Length>
std::complex<double> response(const std::array<double, Length>& impulse, double frequency)
{
    const auto angle = -2.0 * std::numbers::pi * frequency;
    std::complex<double> result {};
    for (std::size_t sample = 0; sample < impulse.size(); ++sample)
        result += impulse[sample] * std::polar(1.0, angle * static_cast<double>(sample));
    return result;
}
} // namespace

TEST_CASE("Oversampling identity has a constant host delay and a flat audio passband")
{
    for (const int factor : { 2, 4, 8 })
    {
        CAPTURE(factor);
        contort::Oversampler oversampler;
        oversampler.prepare(factor);

        constexpr auto latency = contort::kLatency;
        std::array<double, 2 * latency + 1> impulse {};
        int calls = 0;
        const auto identity = [&](double value)
        {
            ++calls;
            return value;
        };
        for (std::size_t sample = 0; sample < impulse.size(); ++sample)
            impulse[sample] = oversampler.process(sample == 0 ? 1.0 : 0.0, identity);

        CHECK(calls == factor * static_cast<int>(impulse.size()));
        CHECK(std::max_element(impulse.begin(), impulse.end()) == impulse.begin() + latency);
        for (std::size_t sample = 0; sample < latency; ++sample)
            CHECK(std::abs(impulse[sample] - impulse[2 * latency - sample]) < 1e-14);

        double worstPassbandDeviation = 0.0;
        for (int bin = 0; bin <= 180; ++bin)
        {
            const double frequency = static_cast<double>(bin * 100) / 48000.0;
            const auto centered = response(impulse, frequency)
                                * std::polar(1.0, 2.0 * std::numbers::pi * frequency * latency);
            // Positive real response after removing the 84-sample delay
            // also rules out phase jumps in the passband.
            CHECK(centered.real() > 0.0);
            CHECK(std::abs(centered.imag()) < 1e-12);
            worstPassbandDeviation = std::max(worstPassbandDeviation,
                                              std::abs(20.0 * std::log10(std::abs(centered))));
        }
        CHECK(worstPassbandDeviation < 0.1);

        oversampler.reset();
        for (std::size_t sample = 0; sample < impulse.size(); ++sample)
            CHECK(oversampler.process(sample == 0 ? 1.0 : 0.0, identity) == impulse[sample]);
    }
}

TEST_CASE("The half-band stage rejects frequencies above 0.55 times its input rate")
{
    contort::detail::HalfBandStage stage;
    std::array<double, 98> impulse {};
    for (std::size_t sample = 0; sample < impulse.size() / 2; ++sample)
    {
        const auto phases = stage.interpolate(sample == 0 ? 1.0 : 0.0);
        // Remove the interpolation gain of two to recover the FIR response.
        impulse[2 * sample] = 0.5 * phases[0];
        impulse[2 * sample + 1] = 0.5 * phases[1];
    }
    double stopbandPeak = 0.0;
    for (int bin = 0; bin <= 4096; ++bin)
    {
        const double frequency = 0.275 + 0.225 * static_cast<double>(bin) / 4096.0;
        stopbandPeak = std::max(stopbandPeak, std::abs(response(impulse, frequency)));
    }
    CAPTURE(20.0 * std::log10(stopbandPeak));
    CHECK(stopbandPeak <= 1e-4);
}
