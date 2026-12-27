// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Types.h"

#include <array>
#include <cassert>
#include <cstddef>

namespace contort
{
namespace detail
{
// SciPy 1.13.1 signal.remez(97, [0, .225, .275, .5], [1, 0],
//                         fs=1, maxiter=100, grid_density=64).
// Frequencies are relative to the doubled rate. Average mirrored taps, set
// tap 48 to .5, and zero all other even taps. Store odd taps 1 through 47.
inline constexpr std::array<double, 24> kHalfBandTaps {
    -8.9444018274814461e-05, 0.00013472256042955277, -0.00023220710506177117, 0.00037226273964614738,
    -0.00056644293818952749, 0.000828064743262542, -0.0011723503176721058, 0.001616625025158247,
    -0.0021806443995602423, 0.0028871381985681246, -0.0037626879414841392, 0.0048391552758135096,
    -0.0061560478284739548, 0.0077644042541379008, -0.0097333494187110802, 0.012161505244914354,
    -0.015197741478747147, 0.019081278230285686, -0.024225690602589348, 0.03141502129250421,
    -0.042335968099248542, 0.061387164011031281, -0.10472452713663438, 0.31784796230307366,
};

class HalfBandStage
{
public:
    // The even polyphase branch is a pure delay. The odd branch evaluates
    // both symmetric taps together at the input rate.
    std::array<double, 2> interpolate(double input) noexcept
    {
        input_.push(input);
        return { input_[kPhaseLength / 2], 2.0 * oddPhase(input_) };
    }

    // At the even output phase, the newest odd sample is still one tick in
    // the future. Filter with the previous odd history before appending it.
    double decimate(double even, double odd) noexcept
    {
        even_.push(even);
        const auto output = 0.5 * even_[kPhaseLength / 2] + oddPhase(odd_);
        odd_.push(odd);
        return output;
    }

private:
    static constexpr std::size_t kPhaseLength = 2 * kHalfBandTaps.size();
    static constexpr std::size_t kHistoryLength = 64;
    static_assert(kHistoryLength >= kPhaseLength);

    template <std::size_t MirrorLength>
    class History
    {
    public:
        void push(double value) noexcept
        {
            head_ = (head_ - 1) & (kHistoryLength - 1);
            samples_[head_] = value;
            if constexpr (MirrorLength != 0)
                samples_[head_ + kHistoryLength] = value;
        }

        double operator[](std::size_t delay) const noexcept
        {
            if constexpr (MirrorLength != 0)
                return samples_[head_ + delay];
            else
                return samples_[(head_ + delay) & (kHistoryLength - 1)];
        }

    private:
        std::array<double, kHistoryLength + MirrorLength> samples_ {};
        std::size_t head_ {};
    };

    using MirroredHistory = History<kHistoryLength>;

    static double oddPhase(const MirroredHistory& samples) noexcept
    {
        // Independent accumulators allow overlapping the additions.
        std::array<double, 4> sums {};
        for (std::size_t tap = 0; tap < kHalfBandTaps.size(); tap += sums.size())
        {
            for (std::size_t lane = 0; lane < sums.size(); ++lane)
            {
                const auto index = tap + lane;
                sums[lane] += kHalfBandTaps[index]
                              * (samples[index] + samples[kPhaseLength - 1 - index]);
            }
        }
        return (sums[0] + sums[1]) + (sums[2] + sums[3]);
    }

    MirroredHistory input_;
    History<0> even_;
    MirroredHistory odd_;
};
} // namespace detail

class Oversampler
{
public:
    void prepare(int factor) noexcept
    {
        assert(factor == 2 || factor == 4 || factor == 8);
        factor_ = factor;
        reset();
    }

    void reset() noexcept
    {
        stages_ = {};
        padding_ = {};
        paddingIndex_ = 0;
    }

    // Calls shape in chronological order at the selected internal rate.
    // The callback sees an input delay of 24, 36, or 42 host samples.
    template <typename Shape>
    double process(double input, Shape&& shape) noexcept
    {
        switch (factor_)
        {
            case 2: return pad<48>(processStage<0, 1>(input, shape));
            case 8: return pad<84>(processStage<0, 3>(input, shape));
            default: return pad<72>(processStage<0, 2>(input, shape));
        }
    }

private:
    template <std::size_t Stage, std::size_t StageCount, typename Shape>
    double processStage(double input, Shape& shape) noexcept
    {
        if constexpr (Stage == StageCount)
        {
            return shape(input);
        }
        else
        {
            auto& stage = stages_[Stage];
            const auto samples = stage.interpolate(input);
            const auto even = processStage<Stage + 1, StageCount>(samples[0], shape);
            const auto odd = processStage<Stage + 1, StageCount>(samples[1], shape);
            return stage.decimate(even, odd);
        }
    }

    template <std::size_t FilterLatency>
    double pad(double sample) noexcept
    {
        static_assert(FilterLatency <= kLatency);
        constexpr auto length = kLatency - FilterLatency;
        if constexpr (length > 0)
        {
            const auto delayed = padding_[paddingIndex_];
            padding_[paddingIndex_] = sample;
            if (++paddingIndex_ == length)
                paddingIndex_ = 0;
            return delayed;
        }
        return sample;
    }

    std::array<detail::HalfBandStage, 3> stages_ {};
    std::array<double, kLatency - 48> padding_ {};
    std::size_t paddingIndex_ {};
    int factor_ = 4;
};
} // namespace contort
