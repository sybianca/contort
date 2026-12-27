// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Types.h"

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace contort {

// Three-way, phase-compensated Linkwitz-Riley fourth-order crossover.
// Cutoff requests follow the host automation ranges; the effective lower
// cutoff is constrained to at most half the upper cutoff.
class Splitter {
public:
    void prepare(double sampleRate, double low = 200.0, double high = 4000.0) noexcept {
        sampleRate_ = std::max(sampleRate, 1.0);
        const double nyquistLimit = std::nextafter(sampleRate_ * 0.5, 0.0);
        maxLow_ = std::min(2000.0, nyquistLimit);
        maxHigh_ = std::min(16000.0, nyquistLimit);
        minLow_ = std::min(40.0, maxLow_);
        minHigh_ = std::min(400.0, maxHigh_);
        lowRequest_ = std::clamp(low, minLow_, maxLow_);
        highRequest_ = std::clamp(high, minHigh_, maxHigh_);
        currentLow_ = targetLow_ = std::min(lowRequest_, highRequest_ * 0.5);
        currentHigh_ = targetHigh_ = highRequest_;
        startLow_ = currentLow_;
        startHigh_ = currentHigh_;
        rampPosition_ = rampLength_ = 0;
        reset();
        updateCoefficients(currentLow_, currentHigh_);
    }

    // Both requests are committed together. New targets start a 30 ms
    // log-frequency ramp from the instantaneous pair, without rewriting either
    // stored request. This makes simultaneous automation order independent.
    void setCutoffs(double low, double high) noexcept {
        const double boundedLow = std::clamp(low, minLow_, maxLow_);
        const double boundedHigh = std::clamp(high, minHigh_, maxHigh_);
        const double effectiveLow = std::min(boundedLow, boundedHigh * 0.5);
        if (boundedLow == lowRequest_ && boundedHigh == highRequest_ &&
            effectiveLow == targetLow_ && boundedHigh == targetHigh_) return;
        lowRequest_ = boundedLow;
        highRequest_ = boundedHigh;
        startLow_ = currentLow_;
        startHigh_ = currentHigh_;
        targetLow_ = effectiveLow;
        targetHigh_ = boundedHigh;
        rampPosition_ = 0;
        rampLength_ = static_cast<std::size_t>(std::max(1.0, std::round(sampleRate_ * 0.030)));
    }

    Bands process(Stereo input) noexcept {
        if (rampPosition_ < rampLength_) {
            ++rampPosition_;
            const double t = static_cast<double>(rampPosition_) / static_cast<double>(rampLength_);
            currentLow_ = logInterpolate(startLow_, targetLow_, t);
            currentHigh_ = logInterpolate(startHigh_, targetHigh_, t);
            updateCoefficients(currentLow_, currentHigh_);
        }

        Stereo l1{}, h1{}, l2{}, h2{}, apLow{}, apHigh{};
        for (std::size_t ch = 0; ch != 2; ++ch) {
            l1[ch] = low1_[ch].process(input[ch]);
            l1[ch] = low1b_[ch].process(l1[ch]);
            h1[ch] = high1_[ch].process(input[ch]);
            h1[ch] = high1b_[ch].process(h1[ch]);
            l2[ch] = low2b_[ch].process(low2_[ch].process(h1[ch]));
            h2[ch] = high2b_[ch].process(high2_[ch].process(h1[ch]));
            apLow[ch] = apLow2b_[ch].process(apLow2_[ch].process(l1[ch]));
            apHigh[ch] = apHigh2b_[ch].process(apHigh2_[ch].process(l1[ch]));
        }
        for (std::size_t ch = 0; ch != 2; ++ch) l1[ch] = apLow[ch] + apHigh[ch];
        return Bands{l1, l2, h2};
    }

    void reset() noexcept {
        for (auto* bank : {&low1_, &low1b_, &high1_, &high1b_, &low2_, &low2b_,
                           &high2_, &high2b_, &apLow2_, &apLow2b_, &apHigh2_, &apHigh2b_})
            for (auto& filter : *bank) filter.reset();
    }

    double lowCutoff() const noexcept { return currentLow_; }
    double highCutoff() const noexcept { return currentHigh_; }
    double requestedLowCutoff() const noexcept { return lowRequest_; }
    double requestedHighCutoff() const noexcept { return highRequest_; }

private:
    struct Biquad {
        double b0{}, b1{}, b2{}, a1{}, a2{}, z1{}, z2{};
        double process(double x) noexcept {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            if (std::abs(z1) < 1e-30) z1=0.;
            if (std::abs(z2) < 1e-30) z2=0.;
            return y;
        }
        void reset() noexcept { z1 = z2 = 0.0; }
        void set(double k, bool highpass) noexcept {
            constexpr double q = 0.70710678118654752440;
            const double norm = 1.0 / (1.0 + k / q + k * k);
            if (highpass) {
                b0 = norm; b1 = -2.0 * norm; b2 = norm;
            } else {
                b0 = k * k * norm; b1 = 2.0 * b0; b2 = b0;
            }
            a1 = 2.0 * (k * k - 1.0) * norm;
            a2 = (1.0 - k / q + k * k) * norm;
        }
    };

    using StereoBank = std::array<Biquad, 2>;
    static double logInterpolate(double a, double b, double t) noexcept {
        return std::exp(std::log(a) + t * (std::log(b) - std::log(a)));
    }
    void updateCoefficients(double low, double high) noexcept {
        const double k1=std::tan(3.14159265358979323846 * low / sampleRate_);
        const double k2=std::tan(3.14159265358979323846 * high / sampleRate_);
        for (auto* bank : {&low1_, &low1b_}) for (auto& f : *bank) f.set(k1, false);
        for (auto* bank : {&high1_, &high1b_}) for (auto& f : *bank) f.set(k1, true);
        for (auto* bank : {&low2_, &low2b_, &apLow2_, &apLow2b_}) for (auto& f : *bank) f.set(k2, false);
        for (auto* bank : {&high2_, &high2b_, &apHigh2_, &apHigh2b_}) for (auto& f : *bank) f.set(k2, true);
    }

    double sampleRate_{48000.0};
    double minLow_{40.0}, maxLow_{2000.0}, minHigh_{400.0}, maxHigh_{16000.0};
    double lowRequest_{200.0}, highRequest_{4000.0};
    double startLow_{200.0}, startHigh_{4000.0};
    double targetLow_{200.0}, targetHigh_{4000.0};
    double currentLow_{200.0}, currentHigh_{4000.0};
    std::size_t rampPosition_{}, rampLength_{};
    StereoBank low1_{}, low1b_{}, high1_{}, high1b_{}, low2_{}, low2b_{}, high2_{}, high2b_{};
    StereoBank apLow2_{}, apLow2b_{}, apHigh2_{}, apHigh2b_{};
};

} // namespace contort
