// SPDX-License-Identifier: AGPL-3.0-only

#include "Oversampler.h"
#include "Post.h"
#include "Transfer.h"
#include "Voice.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <iomanip>
#include <iostream>
#include <numbers>
#include <numeric>
#include <string_view>
#include <vector>

namespace
{
constexpr int kSampleRate = 48000;
constexpr int kReferenceFactor = 64;
constexpr int kMaxHarmonics = (kSampleRate / 2 - 1) / 997;
constexpr double kTau = 2.0 * std::numbers::pi;
const double kPeak = std::pow(10.0, -6.0 / 20.0);
using Complex = std::complex<double>;
using Spectrum = std::array<Complex, kMaxHarmonics + 1>;

struct Mode
{
    std::string_view name;
    contort::Type type;
};

constexpr std::array kModes {
    Mode { "Saturation", contort::Type::Saturation },
    Mode { "Overdrive", contort::Type::Overdrive },
    Mode { "Distortion", contort::Type::Distortion },
    Mode { "Fuzz", contort::Type::Fuzz }
};

struct Stimulus
{
    int frequency;
    std::array<double, 3> thresholds;

    int harmonicCount() const { return (kSampleRate / 2 - 1) / frequency; }
};

constexpr std::array kStimuli {
    Stimulus { 997, { -30, -40, -50 } },
    Stimulus { 7001, { -15, -20, -25 } }
};

constexpr std::array kFactors { 2, 4, 8 };

// Accumulate the DFT at integer multiples of the stimulus frequency.
// Successive powers of the base phasor avoid a trigonometric call per bin.
void projectSample(Spectrum& sums, double sample, Complex phase, int harmonics)
{
    sums[0] += sample;
    Complex bin = phase;
    for (int harmonic = 1; harmonic <= harmonics; ++harmonic)
    {
        sums[harmonic] += sample * bin;
        bin *= phase;
    }
}

Spectrum referenceSpectrum(const contort::Transfer& shape, int bandPassFrequency = 0)
{
    constexpr int frames = kSampleRate * kReferenceFactor;
    static_assert(std::gcd(kStimuli[0].frequency, frames) == 1);
    static_assert(std::gcd(kStimuli[1].frequency, frames) == 1);

    // Evaluate the 900 Hz Q=0.8 bilinear band-pass in sinusoidal steady state
    // at the ×64 rate. Only its response at the input tone is needed.
    const auto ratio = std::tan(std::numbers::pi * bandPassFrequency / frames)
                     / std::tan(std::numbers::pi * 900.0 / frames);
    const auto damping = ratio / 0.8;
    const auto bandPass = std::conj(Complex(0.0, damping) / Complex(1.0 - ratio * ratio, damping));

    // Each coherent tone traverses the same uniform ×64 phase grid in a
    // different order. Retaining only legal host harmonics is ideal low-pass
    // filtering followed by decimation, with no production FIR.
    Spectrum spectrum {};
    for (int frame = 0; frame < frames; ++frame)
    {
        const auto phase = std::polar(1.0, -kTau * frame / frames);
        const auto input = -kPeak * phase.imag();
        const auto output = bandPassFrequency == 0
                          ? shape(input)
                          : shape(input, -kPeak * shape.drive * (bandPass * phase).imag());
        projectSample(spectrum, output, phase, kMaxHarmonics);
    }
    for (auto& coefficient : spectrum)
        coefficient /= frames;
    return spectrum;
}

Spectrum postReference(Spectrum spectrum, const Stimulus& stimulus)
{
    // Tone at zero is unity and Auto Gain is disabled. Apply the 3 Hz
    // host-rate DC filter analytically to the ideal decimated spectrum.
    const auto k = std::tan(std::numbers::pi * 3.0 / kSampleRate);
    const auto pole = (1.0 - k) / (1.0 + k);
    spectrum[0] = {};
    for (int harmonic = 1; harmonic <= stimulus.harmonicCount(); ++harmonic)
    {
        const auto delay = std::polar(1.0, -kTau * harmonic * stimulus.frequency / kSampleRate);
        spectrum[harmonic] *= (1.0 + pole) * 0.5 * (1.0 - delay) / (1.0 - pole * delay);
    }
    return spectrum;
}

double reconstruct(const Spectrum& spectrum, Complex phase, int harmonics)
{
    double value = spectrum[0].real();
    Complex bin = std::conj(phase);
    for (int harmonic = 1; harmonic <= harmonics; ++harmonic)
    {
        value += 2.0 * (spectrum[harmonic] * bin).real();
        bin *= std::conj(phase);
    }
    return value;
}

struct Result
{
    double alias;
    double referenceError;
    double legalHarmonicError;
};

double relativeDb(double power, double carrierPower)
{
    return 10.0 * std::log10(std::max(power / carrierPower, 1e-30));
}

template <typename Render>
Result compare(const Spectrum& reference, const Stimulus& stimulus, Render render)
{
    const auto harmonics = stimulus.harmonicCount();
    std::vector<double> record(kSampleRate);
    std::vector<Complex> phases(kSampleRate);
    Spectrum measured {};

    for (int sample = 0; sample < kSampleRate; ++sample)
    {
        // Align the reference by the declared production host latency.
        const auto delayed = sample + kSampleRate - static_cast<int>(contort::kLatency);
        const auto phaseIndex = delayed * stimulus.frequency % kSampleRate;
        phases[sample] = std::polar(1.0, -kTau * phaseIndex / kSampleRate);
    }
    for (int frame = 0; frame < 4 * kSampleRate; ++frame)
    {
        const auto sample = frame % kSampleRate;
        const auto phaseIndex = sample * stimulus.frequency % kSampleRate;
        const auto input = kPeak * std::sin(kTau * phaseIndex / kSampleRate);
        const auto output = render(input, -kPeak * phases[sample].imag(), frame >= 3 * kSampleRate);
        if (frame >= 3 * kSampleRate)
        {
            record[sample] = output;
            projectSample(measured, output, phases[sample], harmonics);
        }
    }
    for (auto& coefficient : measured)
        coefficient /= kSampleRate;

    double aliasPower = 0.0;
    double referenceErrorPower = 0.0;
    double legalHarmonicErrorPower = 0.0;
    for (int sample = 0; sample < kSampleRate; ++sample)
    {
        const auto legal = reconstruct(measured, phases[sample], harmonics);
        const auto ideal = reconstruct(reference, phases[sample], harmonics);
        const auto alias = record[sample] - legal;
        const auto referenceError = record[sample] - ideal;
        const auto legalHarmonicError = legal - ideal;
        aliasPower += alias * alias;
        referenceErrorPower += referenceError * referenceError;
        legalHarmonicErrorPower += legalHarmonicError * legalHarmonicError;
    }

    // Subtract waveforms before squaring to avoid cancellation at low error.
    // The full reference error also includes DC and legal-harmonic changes.
    const auto measuredCarrierPower = 2.0 * std::norm(measured[1]);
    const auto idealCarrierPower = 2.0 * std::norm(reference[1]);
    return {
        relativeDb(aliasPower / kSampleRate, measuredCarrierPower),
        relativeDb(referenceErrorPower / kSampleRate, idealCarrierPower),
        relativeDb(legalHarmonicErrorPower / kSampleRate, idealCarrierPower)
    };
}

Result compareStatic(const contort::Transfer& shape, const Spectrum& reference,
                     const Stimulus& stimulus, int factor)
{
    contort::Oversampler oversampler;
    oversampler.prepare(factor);
    return compare(reference, stimulus, [&](double input, double, bool)
    {
        return oversampler.process(input, shape);
    });
}

Result compareDynamic(contort::Type type, const Spectrum& reference, const Stimulus& stimulus,
                      int factor, bool& gateClosedDuringCapture)
{
    contort::Voice voice;
    voice.prepare(kSampleRate, factor, type);
    contort::Post post;
    post.prepare(kSampleRate);
    return compare(reference, stimulus, [&](double input, double dry, bool capturing)
    {
        const auto wet = voice.process({ input, input }, 12.0, 50.0);
        const auto gateClosed = voice.gateClosed();
        gateClosedDuringCapture |= capturing && gateClosed;
        return post.process(wet, { dry, dry }, 0.0, false, gateClosed)[0];
    });
}
} // namespace

int main(int argc, char** argv)
{
    const bool dynamic = argc == 2 && std::string_view(argv[1]) == "--dynamic";
    if (argc != 1 && !dynamic)
    {
        std::cerr << "Usage: contort-reference [--dynamic]\n";
        return 2;
    }
    std::cout << std::setprecision(8)
              << "type,hz,factor,alias_dBc,threshold_dBc,reference_error_dBc,"
                 "dc_and_harmonic_error_dBc,status\n";
    bool passes = true;
    for (const auto& mode : kModes)
    {
        // The Fuzz reference uses an open gate on both steady test tones.
        // Only the dynamic Overdrive reference needs a band-pass response.
        const contort::Transfer shape(mode.type, 12.0, 50.0);
        const bool activeBandPass = dynamic && mode.type == contort::Type::Overdrive;
        const auto staticReference = activeBandPass ? Spectrum {} : referenceSpectrum(shape);
        for (const auto& stimulus : kStimuli)
        {
            const auto voiceReference = activeBandPass
                                      ? referenceSpectrum(shape, stimulus.frequency)
                                      : staticReference;
            const auto reference = dynamic ? postReference(voiceReference, stimulus) : voiceReference;
            for (std::size_t index = 0; index < kFactors.size(); ++index)
            {
                const auto factor = kFactors[index];
                const auto threshold = stimulus.thresholds[index];
                bool gateClosed = false;
                const auto result = dynamic
                                  ? compareDynamic(mode.type, reference, stimulus, factor, gateClosed)
                                  : compareStatic(shape, reference, stimulus, factor);
                if (gateClosed)
                {
                    std::cerr << "Gate closed during capture for " << mode.name << " at "
                              << stimulus.frequency << " Hz and factor " << factor << '\n';
                    return 2;
                }
                if (!std::isfinite(result.alias) || !std::isfinite(result.referenceError)
                    || !std::isfinite(result.legalHarmonicError))
                {
                    std::cerr << "Invalid comparison for " << mode.name << " at "
                              << stimulus.frequency << " Hz and factor " << factor << '\n';
                    return 2;
                }
                const auto passesThreshold = result.alias < threshold;
                passes = passes && passesThreshold;
                std::cout << mode.name << ',' << stimulus.frequency << ',' << factor << ','
                          << result.alias << ',' << threshold << ',' << result.referenceError << ','
                          << result.legalHarmonicError << ','
                          << (passesThreshold ? "pass" : "fail") << '\n';
            }
        }
    }
    return !std::cout ? 2 : (passes ? 0 : 1);
}
