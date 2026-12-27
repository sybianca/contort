// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Oversampler.h"
#include "Transfer.h"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <numbers>

namespace contort
{
class Voice
{
public:
    void prepare(double fs, int factor, Type type) noexcept
    {
        assert(factor == 2 || factor == 4 || factor == 8);
        assert(std::isfinite(fs) && fs >= 44100.0 && fs <= 192000.0);
        const auto internalRate = fs * factor;
        const auto omega = 2.0 * std::numbers::pi * 900.0 / internalRate;
        const auto alpha = std::sin(omega) / (2.0 * 0.8);
        const auto a0 = 1.0 + alpha;
        b0_ = alpha / a0;
        a1_ = -2.0 * std::cos(omega) / a0;
        a2_ = (1.0 - alpha) / a0;
        attack_ = -std::expm1(-1.0 / (0.0005 * internalRate));
        release_ = -std::expm1(-1.0 / (0.025 * internalRate));
        factor_ = factor;
        type_ = type;
        reset();
    }

    void reset() noexcept
    {
        stages_ = {};
        bandPass_ = {};
        padding_ = {};
        controls_ = {};
        gateDelay_ = {};
        envelope_ = 0.0;
        gateClosed_ = type_ == Type::Fuzz;
        hasControls_ = false;
    }

    Stereo process(Stereo x, double driveDb, double characterPercent) noexcept
    {
        for (auto& sample : x)
        {
            // The input can exceed unity after Input gain and the splitter.
            // Bound pathological values before the FIR histories see them.
            sample = std::abs(sample) <= 1e100 ? flushState(sample) : 0.0;
        }
        const Controls controls {
            std::isfinite(driveDb) ? std::clamp(driveDb, -36.0, 60.0) : 0.0,
            std::isfinite(characterPercent) ? std::clamp(characterPercent, 0.0, 100.0) : 50.0
        };
        if (!hasControls_)
        {
            controls_.values.fill(controls);
            gateDelay_.values.fill(type_ == Type::Fuzz && controls.character > 0.0);
            cached_ = controls;
            transfer_ = Transfer(type_, controls.drive, controls.character);
            hasControls_ = true;
        }

        switch (factor_)
        {
            case 2: return processFrame<1, 24>(x, controls);
            case 8: return processFrame<3, 42>(x, controls);
            default: return processFrame<2, 36>(x, controls);
        }
    }

    // Carry the physical envelope level across sample-rate and type changes.
    void inheritEnvelope(const Voice& source) noexcept { envelope_=source.envelope_; }

    bool gateClosed() const noexcept { return gateClosed_; }

private:
    struct Controls
    {
        double drive {};
        double character {};
        bool operator==(const Controls&) const = default;
    };

    template <typename Value, std::size_t Capacity>
    struct Delay
    {
        template <std::size_t Length>
        Value push(Value value) noexcept
        {
            static_assert(Length <= Capacity);
            if constexpr (Length == 0)
            {
                return value;
            }
            else
            {
                const auto output = values[index];
                values[index] = value;
                if (++index == Length)
                    index = 0;
                return output;
            }
        }

        std::array<Value, Capacity> values {};
        std::size_t index {};
    };

    struct InternalFrame
    {
        Stereo audio;
        bool gateClosed;
    };

    struct BiquadState
    {
        double first {};
        double second {};
    };

    static double flushState(double value) noexcept
    {
        return std::abs(value) >= 1e-30 ? value : 0.0;
    }

    double runBandPass(double input, BiquadState& state) const noexcept
    {
        // Transposed direct form II with the unity-peak band-pass numerator.
        const auto feedforward = b0_ * input;
        const auto output = feedforward + state.first;
        state.first = flushState(state.second - a1_ * output);
        state.second = flushState(-feedforward - a2_ * output);
        return output;
    }

    InternalFrame shape(Stereo input) noexcept
    {
        const Stereo driven {
            std::clamp(input[0] * transfer_.drive, -64.0, 64.0),
            std::clamp(input[1] * transfer_.drive, -64.0, 64.0)
        };
        const auto peak = std::max(std::abs(driven[0]), std::abs(driven[1]));
        const auto coefficient = peak > envelope_ ? attack_ : release_;
        envelope_ += coefficient * (peak - envelope_);

        Stereo bp {};
        if (type_ == Type::Overdrive)
        {
            for (std::size_t channel = 0; channel < bp.size(); ++channel)
                bp[channel] = runBandPass(driven[channel], bandPass_[channel]);
        }

        double gate = 1.0;
        if (type_ == Type::Fuzz && transfer_.character > 0.0)
        {
            const auto threshold = 0.08 * transfer_.character * transfer_.character;
            if (threshold > 0.0)
            {
                const auto u = std::clamp((envelope_ - threshold) / threshold, 0.0, 1.0);
                gate = u * u * (3.0 - 2.0 * u);
            }
        }

        return { { transfer_(input[0], bp[0], gate), transfer_(input[1], bp[1], gate) },
                 gate == 0.0 };
    }

    template <std::size_t Stage, std::size_t StageCount>
    InternalFrame processStage(Stereo input) noexcept
    {
        if constexpr (Stage == StageCount)
        {
            return shape(input);
        }
        else
        {
            auto& stage = stages_[Stage];
            const auto left = stage[0].interpolate(input[0]);
            const auto right = stage[1].interpolate(input[1]);
            auto even = processStage<Stage + 1, StageCount>({ left[0], right[0] });
            const auto odd = processStage<Stage + 1, StageCount>({ left[1], right[1] });
            for (std::size_t channel = 0; channel < even.audio.size(); ++channel)
                even.audio[channel] = stage[channel].decimate(even.audio[channel], odd.audio[channel]);
            return even;
        }
    }

    template <std::size_t StageCount, std::size_t InputLatency>
    Stereo processFrame(Stereo input, Controls controls) noexcept
    {
        const auto delayed = controls_.push<InputLatency>(controls);
        if (delayed != cached_)
        {
            transfer_ = Transfer(type_, delayed.drive, delayed.character);
            cached_ = delayed;
        }

        const auto output = processStage<0, StageCount>(input);
        envelope_ = flushState(envelope_);
        // The even internal phase lies on the host grid. Its gate state
        // crosses the remaining FIR group delay and padding with the audio.
        gateClosed_ = gateDelay_.push<kLatency - InputLatency>(output.gateClosed);
        return padding_.push<kLatency - 2 * InputLatency>(output.audio);
    }

    std::array<std::array<detail::HalfBandStage, 2>, 3> stages_ {};
    std::array<BiquadState, 2> bandPass_ {};
    Delay<Stereo, kLatency - 48> padding_ {};
    Delay<Controls, 42> controls_ {};
    Delay<bool, kLatency - 24> gateDelay_ {};
    Type type_ = Type::Saturation;
    int factor_ = 4;
    double b0_ {};
    double a1_ {};
    double a2_ {};
    double attack_ {};
    double release_ {};
    double envelope_ {};
    Controls cached_ {};
    Transfer transfer_ { Type::Saturation, 0.0, 50.0 };
    bool gateClosed_ {};
    bool hasControls_ {};
};
} // namespace contort
