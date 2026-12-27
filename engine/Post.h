// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Types.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace contort {

class Post {
public:
    void prepare(double fs) {
        sampleRate_ = std::isfinite(fs) && fs > 1.0 ? fs : 48000.0;
        const double dcK = std::tan(pi * 3.0 / sampleRate_);
        dcPole_ = (1.0 - dcK) / (1.0 + dcK);
        dcB_ = 0.5 * (1.0 + dcPole_);
        rampSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.010)));
        windowSize_ = std::max<std::size_t>(1, static_cast<std::size_t>(std::llround(3.0 * sampleRate_)));
        dryPower_.assign(windowSize_, 0.0);
        wetPower_.assign(windowSize_, 0.0);
        reset();
        setKWeighting();
    }

    // Constant time and allocation free: the three seconds of power history are
    // not cleared, entries beyond powerCount_ are ignored until overwritten.
    // The Auto Gain correction is kept, also across prepare(): a host that switches
    // the device off and on must not come back up to 12 dB louder. It is held until
    // the window is full again, then tracks as usual.
    void reset() noexcept {
        for (auto& f : tone_) f.clearState();
        for (auto& ch : dryK_) for (auto& f : ch) f.clearState();
        for (auto& ch : wetK_) for (auto& f : ch) f.clearState();
        dcX_ = {}; dcY_ = {};
        powerIndex_ = powerCount_ = 0;
        sumDry_ = sumWet_ = 0.0;
        toneCurrent_ = 0.0;
        autoGainMix_ = autoGainTarget_ = 0.0;
        autoGainRampLeft_ = 0;
        started_ = false;
        prepared_ = true;
    }

    Stereo process(Stereo wet, Stereo alignedDry, double tonePercent,
                   bool autoGain, bool gateClosed) noexcept {
        if (!prepared_) return {};
        if (!started_) {
            started_ = true;
            toneCurrent_ = finiteClamp(tonePercent, -100.0, 100.0, 0.0);
            setTone(toneCurrent_);
            autoGainMix_ = autoGainTarget_ = autoGain ? 1.0 : 0.0;
            autoGainRampLeft_ = 0;
        } else {
            updateControl(autoGain);
            const double nextTone = finiteClamp(tonePercent, -100.0, 100.0, toneCurrent_);
            if (nextTone != toneCurrent_) {
                toneCurrent_ = nextTone;
                setTone(toneCurrent_);
            }
        }

        Stereo toned{};
        for (std::size_t ch = 0; ch < 2; ++ch) {
            const double x = finiteOrZero(wet[ch]);
            const double xDc = dcB_ * (x - dcX_[ch]) + dcPole_ * dcY_[ch];
            dcX_[ch] = purge(x);
            dcY_[ch] = purge(finiteOrZero(xDc));

            toned[ch] = purge(tone_[ch].tick(dcY_[ch]));
        }

        updateAutoGain(alignedDry, toned, gateClosed);
        const double correctionGain = std::pow(10.0, correctionDb_ / 20.0);
        const double gain = 1.0 + autoGainMix_ * (correctionGain - 1.0);
        Stereo output{};
        for (std::size_t ch = 0; ch < 2; ++ch) {
            output[ch] = purge(finiteOrZero(toned[ch] * gain));
            if (!std::isfinite(output[ch])) {
                tone_[ch].clearState();
                output[ch] = 0.0;
            }
        }
        return output;
    }

    double correctionDb() const noexcept { return correctionDb_; }
    // Resumes from a correction measured earlier, held until the window is full.
    void restoreCorrection(double db) noexcept { correctionDb_ = finiteClamp(db, -12.0, 12.0, 0.0); }

private:
    static constexpr double pi = 3.1415926535897932384626433832795;
    static constexpr double denormalLimit = 1.0e-30;

    struct Coefficients { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; };

    struct Biquad {
        Coefficients c{};
        double z1 = 0.0, z2 = 0.0;
        void set(Coefficients next) noexcept { c = next; }
        void clearState() noexcept { z1 = z2 = 0.0; }
        double tick(double x) noexcept {
            const double y = c.b0 * x + z1;
            const double nextZ1 = c.b1 * x - c.a1 * y + z2;
            const double nextZ2 = c.b2 * x - c.a2 * y;
            if (!std::isfinite(y) || !std::isfinite(nextZ1) || !std::isfinite(nextZ2)) {
                clearState();
                return 0.0;
            }
            z1 = purge(nextZ1);
            z2 = purge(nextZ2);
            return purge(y);
        }
    };

    struct DcState { double x = 0.0, y = 0.0; };

    static double purge(double v) noexcept {
        return !std::isfinite(v) || std::abs(v) < denormalLimit ? 0.0 : v;
    }
    static double finiteOrZero(double v) noexcept { return std::isfinite(v) ? v : 0.0; }
    static double finiteClamp(double v, double lo, double hi, double fallback) noexcept {
        return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback;
    }

    static Coefficients highShelf(double fs, double frequency, double gainDb) noexcept {
        const double A = std::pow(10.0, gainDb / 40.0);
        const double w = 2.0 * pi * frequency / fs;
        const double c = std::cos(w);
        const double alpha = std::sin(w) / std::sqrt(2.0); // RBJ S = 1
        const double rootA = std::sqrt(A);
        const double b0 = A * ((A + 1.0) + (A - 1.0) * c + 2.0 * rootA * alpha);
        const double b1 = -2.0 * A * ((A - 1.0) + (A + 1.0) * c);
        const double b2 = A * ((A + 1.0) + (A - 1.0) * c - 2.0 * rootA * alpha);
        const double a0 = (A + 1.0) - (A - 1.0) * c + 2.0 * rootA * alpha;
        const double a1 = 2.0 * ((A - 1.0) - (A + 1.0) * c);
        const double a2 = (A + 1.0) - (A - 1.0) * c - 2.0 * rootA * alpha;
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }

    static Coefficients highPass(double fs, double frequency, double q) noexcept {
        const double k = std::tan(pi * frequency / fs);
        const double norm = 1.0 / (1.0 + k / q + k * k);
        return {1.0, -2.0, 1.0, 2.0 * (k * k - 1.0) * norm,
                (1.0 - k / q + k * k) * norm};
    }

    static Coefficients kShelf(double fs) noexcept {
        const double k = std::tan(pi * 1681.974450955533 / fs);
        const double vh = std::pow(10.0, 3.999843853973347 / 20.0);
        const double vb = std::pow(vh, 0.4996667741545416);
        constexpr double q = 0.7071752369554196;
        const double a0 = 1.0 + k / q + k * k;
        return {(vh + vb * k / q + k * k) / a0,
                2.0 * (k * k - vh) / a0,
                (vh - vb * k / q + k * k) / a0,
                2.0 * (k * k - 1.0) / a0,
                (1.0 - k / q + k * k) / a0};
    }

    void setKWeighting() noexcept {
        const auto hp = highPass(sampleRate_, 38.13547087602444, 0.5003270373238773);
        const auto shelf = kShelf(sampleRate_);
        for (std::size_t ch = 0; ch < 2; ++ch) {
            dryK_[ch][0].set(hp); dryK_[ch][1].set(shelf);
            wetK_[ch][0].set(hp); wetK_[ch][1].set(shelf);
        }
    }

    void setTone(double tonePercent) noexcept {
        const auto coefficients = highShelf(sampleRate_, 1500.0, tonePercent * 0.12);
        for (auto& f : tone_) f.set(coefficients);
    }

    void updateControl(bool autoGain) noexcept {
        const double nextAuto = autoGain ? 1.0 : 0.0;
        if (nextAuto != autoGainTarget_) {
            autoGainTarget_ = nextAuto;
            autoGainRampLeft_ = rampSamples_;
        }
        if (autoGainRampLeft_ > 0) {
            autoGainMix_ += (autoGainTarget_ - autoGainMix_) / static_cast<double>(autoGainRampLeft_);
            --autoGainRampLeft_;
        }
    }

    void updateAutoGain(const Stereo& dry, const Stereo& wet, bool gateClosed) noexcept {
        double dryEnergy = 0.0, wetEnergy = 0.0;
        for (std::size_t ch = 0; ch < 2; ++ch) {
            double d = finiteOrZero(dry[ch]);
            double w = finiteOrZero(wet[ch]);
            for (auto& f : dryK_[ch]) d = f.tick(d);
            for (auto& f : wetK_[ch]) w = f.tick(w);
            dryEnergy += d * d * 0.5;
            wetEnergy += w * w * 0.5;
        }
        dryEnergy = purge(dryEnergy);
        wetEnergy = purge(wetEnergy);
        const bool full = powerCount_ >= windowSize_;
        sumDry_ += dryEnergy - (full ? dryPower_[powerIndex_] : 0.0);
        sumWet_ += wetEnergy - (full ? wetPower_[powerIndex_] : 0.0);
        dryPower_[powerIndex_] = dryEnergy;
        wetPower_[powerIndex_] = wetEnergy;
        powerIndex_ = (powerIndex_ + 1) % windowSize_;
        if (powerCount_ < windowSize_) ++powerCount_;

        if (gateClosed || powerCount_ < windowSize_) return;
        const double meanDry = std::max(0.0, sumDry_ / static_cast<double>(windowSize_));
        const double meanWet = std::max(0.0, sumWet_ / static_cast<double>(windowSize_));
        constexpr double minusSixtyDbPower = 1.0e-6;
        if (meanDry < minusSixtyDbPower || meanWet < minusSixtyDbPower) return;
        const double target = std::clamp(10.0 * std::log10(meanDry / meanWet), -12.0, 12.0);
        const double step = 2.0 / sampleRate_;
        correctionDb_ += std::clamp(target - correctionDb_, -step, step);
        correctionDb_ = purge(correctionDb_);
    }

    double sampleRate_ = 48000.0;
    double dcPole_ = 0.0, dcB_ = 1.0;
    int rampSamples_ = 480;
    bool prepared_ = false, started_ = false;
    double toneCurrent_ = 0.0, autoGainMix_ = 0.0, autoGainTarget_ = 0.0;
    int autoGainRampLeft_ = 0;
    std::array<double, 2> dcX_{}, dcY_{};
    std::array<Biquad, 2> tone_{};
    std::array<std::array<Biquad, 2>, 2> dryK_{}, wetK_{};
    std::size_t windowSize_ = 1, powerIndex_ = 0, powerCount_ = 0;
    std::vector<double> dryPower_, wetPower_;
    double sumDry_ = 0.0, sumWet_ = 0.0, correctionDb_ = 0.0;
};

} // namespace contort
