// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "Control.h"

#include <algorithm>
#include <cmath>

namespace contort {

struct DuckParams {
    double depthDb = 0.0;
    double sensitivityDb = 0.0;
    double attackMs = 5.0;
    double releaseMs = 180.0;
    bool external = false;
};

enum class DuckStatus { Internal, Active, Missing, Silent };

class Ducker {
public:
    void prepare(double fs, const DuckParams& params) {
        sampleRate_ = std::max(1.0, bounded(fs, 1.0, 768000.0, 48000.0));
        rampSamples_ = std::max(1, static_cast<int>(std::lround(sampleRate_ * 0.010)));
        silentLimit_ = static_cast<std::size_t>(std::max(1.0, std::round(sampleRate_ * 0.5)));
        envelope_ = 0.0;
        delay_.reset(0.0);
        silenceSamples_ = 0;
        status_ = params.external ? DuckStatus::Missing : DuckStatus::Internal;
        setDirect(params);
        cachedSensitivityDb_ = sensitivity_.value;
        sensitivityGain_ = linearGain(cachedSensitivityDb_);
        cachedAttackLogMs_ = attackLogMs_.value;
        cachedReleaseLogMs_ = releaseLogMs_.value;
        attackCoefficient_ = makeCoefficient(cachedAttackLogMs_);
        releaseCoefficient_ = makeCoefficient(cachedReleaseLogMs_);
    }

    void set(const DuckParams& params) noexcept {
        target_ = sanitize(params);
        depth_.set(target_.depthDb, rampSamples_);
        sensitivity_.set(target_.sensitivityDb, rampSamples_);
        attackLogMs_.set(std::log(target_.attackMs), rampSamples_);
        releaseLogMs_.set(std::log(target_.releaseMs), rampSamples_);
        source_.set(target_.external ? 1.0 : 0.0, rampSamples_);
    }

    double process(Stereo input, const Stereo* external) noexcept {
        const Stereo internalSignal = sanitizeSignal(input);
        Stereo sideSignal{};
        if (external != nullptr) sideSignal = sanitizeSignal(*external);

        if (!target_.external) {
            status_ = DuckStatus::Internal;
            silenceSamples_ = 0;
        } else if (external == nullptr) {
            status_ = DuckStatus::Missing;
            silenceSamples_ = 0;
        } else {
            const double level = std::max(std::abs(sideSignal[0]), std::abs(sideSignal[1]));
            if (level >= kSilenceThreshold) {
                status_ = DuckStatus::Active;
                silenceSamples_ = 0;
            } else {
                if (silenceSamples_ < silentLimit_) ++silenceSamples_;
                if (silenceSamples_ >= silentLimit_) status_ = DuckStatus::Silent;
                else if (status_ != DuckStatus::Active) status_ = DuckStatus::Active;
            }
        }

        const double sensitivityDb = sensitivity_.tick();
        if (sensitivityDb != cachedSensitivityDb_) {
            cachedSensitivityDb_ = sensitivityDb;
            sensitivityGain_ = linearGain(sensitivityDb);
        }
        const double internalLevel = std::clamp(
            std::max(std::abs(internalSignal[0]), std::abs(internalSignal[1])) * sensitivityGain_,
            0.0, 1.0);
        const double externalLevel = external == nullptr ? 0.0 : std::clamp(
            std::max(std::abs(sideSignal[0]), std::abs(sideSignal[1])) * sensitivityGain_,
            0.0, 1.0);
        const double sourceMix = std::clamp(source_.tick(), 0.0, 1.0);
        const double detector = std::clamp(internalLevel + sourceMix * (externalLevel - internalLevel), 0.0, 1.0);

        const double attackLog = attackLogMs_.tick();
        if (attackLog != cachedAttackLogMs_) {
            cachedAttackLogMs_ = attackLog;
            attackCoefficient_ = makeCoefficient(attackLog);
        }
        const double releaseLog = releaseLogMs_.tick();
        if (releaseLog != cachedReleaseLogMs_) {
            cachedReleaseLogMs_ = releaseLog;
            releaseCoefficient_ = makeCoefficient(releaseLog);
        }
        const double coefficient = detector > envelope_ ? attackCoefficient_ : releaseCoefficient_;
        envelope_ = bounded(detector + (envelope_ - detector) * coefficient, 0.0, 1.0);
        if (envelope_ < 1e-30) envelope_ = 0.0;
        const double depthDb = depth_.tick();
        const double reductionDb = bounded(depthDb * envelope_, 0.0, 36.0);
        return delay_.push(reductionDb);
    }

    DuckStatus status() const noexcept { return status_; }

private:
    static constexpr double kSilenceThreshold = 3.162277660168379e-5; // -90 dBFS

    static DuckParams sanitize(const DuckParams& params) noexcept {
        return DuckParams{
            bounded(params.depthDb, 0.0, 36.0, 0.0),
            bounded(params.sensitivityDb, -36.0, 36.0, 0.0),
            bounded(params.attackMs, 0.1, 100.0, 5.0),
            bounded(params.releaseMs, 10.0, 2000.0, 180.0),
            params.external
        };
    }

    static Stereo sanitizeSignal(Stereo signal) noexcept {
        for (double& value : signal) {
            if (!std::isfinite(value) || std::abs(value) < 1e-30) value = 0.0;
        }
        return signal;
    }

    double makeCoefficient(double logMilliseconds) const noexcept {
        const double tauSeconds = std::exp(logMilliseconds) * 0.001;
        return std::exp(-1.0 / (sampleRate_ * tauSeconds));
    }

    void setDirect(const DuckParams& params) noexcept {
        target_ = sanitize(params);
        depth_.set(target_.depthDb, 0);
        sensitivity_.set(target_.sensitivityDb, 0);
        attackLogMs_.set(std::log(target_.attackMs), 0);
        releaseLogMs_.set(std::log(target_.releaseMs), 0);
        source_.set(target_.external ? 1.0 : 0.0, 0);
    }

    double sampleRate_ = 48000.0;
    int rampSamples_ = 480;
    std::size_t silenceSamples_ = 0;
    std::size_t silentLimit_ = 24000;
    double envelope_ = 0.0;
    double cachedSensitivityDb_ = 0.0;
    double sensitivityGain_ = 1.0;
    double cachedAttackLogMs_ = 0.0;
    double cachedReleaseLogMs_ = 0.0;
    double attackCoefficient_ = 0.0;
    double releaseCoefficient_ = 0.0;
    DuckStatus status_ = DuckStatus::Internal;
    DuckParams target_{};
    Ramp depth_{};
    Ramp sensitivity_{};
    Ramp attackLogMs_{};
    Ramp releaseLogMs_{};
    Ramp source_{};
    HostDelay<double> delay_{};
};

} // namespace contort
