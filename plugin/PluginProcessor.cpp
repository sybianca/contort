// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include "Parameters.h"

#include <algorithm>
#include <cmath>

#if CONTORT_HAS_EDITOR
 #include "Editor.h"
#endif

namespace
{
constexpr int kMainChannels = 2;
constexpr int kSidechainBus = 1;
} // namespace

ContortProcessor::ContortProcessor (const juce::File& userPresetDirectory)
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                          .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "Contort", contort::createParameterLayout()),
      presetStore (userPresetDirectory)
{
    for (std::size_t i = 0; i < values.size(); ++i)
        values[i] = apvts.getRawParameterValue (contort::toJuce (contort::params::kAll[i].id));

    const auto stateChanged = [this] { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); };
    presets.setCurrent (0); // a new instance holds the values of "Init"
    presets.onChanged = stateChanged;
    compare.onSwitched = [this] (int slot) { presets.showSlot (slot); };
    compare.onChanged = stateChanged;
    setLatencySamples (static_cast<int> (contort::kLatency));
}

contort::Settings ContortProcessor::currentSettings() const noexcept
{
    contort::ParameterValues now {};
    for (std::size_t i = 0; i < values.size(); ++i)
        now[i] = static_cast<double> (values[i]->load (std::memory_order_relaxed));
    return contort::params::toSettings (now);
}

void ContortProcessor::prepareToPlay (double sampleRate, int)
{
    engine.prepare (sampleRate, currentSettings());
    takeUpAutoGain();
    meters.sampleRate.store (sampleRate);
    meters.reductionDb.store (0.0f);
    prepared = true;
    setLatencySamples (static_cast<int> (contort::kLatency));
}

void ContortProcessor::takeUpAutoGain() noexcept
{
    if (autoGain.pending.exchange (false))
        for (std::size_t band = 0; band < contort::params::kBands; ++band)
            engine.restoreCorrection (band, static_cast<double> (autoGain.restored[band].load()));
}

void ContortProcessor::reset()
{
    if (prepared)
        engine.reset();
}

bool ContortProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto stereo = juce::AudioChannelSet::stereo();
    if (layouts.getMainInputChannelSet() != stereo || layouts.getMainOutputChannelSet() != stereo)
        return false;
    const auto side = layouts.getChannelSet (true, kSidechainBus);
    return side.isDisabled() || side == juce::AudioChannelSet::mono() || side == stereo;
}

void ContortProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, false); }

// Same path with the engine's own bypass, so that the latency stays the declared one.
void ContortProcessor::processBlockBypassed (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&) { process (buffer, true); }

void ContortProcessor::process (juce::AudioBuffer<float>& buffer, bool hostBypassed) noexcept
{
    const juce::ScopedNoDenormals noDenormals;
    if (! prepared || buffer.getNumChannels() < kMainChannels)
        return;

    // The side-chain channels follow the main bus. A mono side-chain feeds both detector sides.
    const float* side[kMainChannels] = {};
    if (getBusCount (true) > kSidechainBus)
    {
        const int channels = std::min (getChannelCountOfBus (true, kSidechainBus), kMainChannels);
        for (int c = 0; c < channels; ++c)
            if (const int index = getChannelIndexInProcessBlockBuffer (true, kSidechainBus, c); index < buffer.getNumChannels())
                side[c] = buffer.getReadPointer (index);
        if (side[1] == nullptr)
            side[1] = side[0];
    }

    auto settings = currentSettings();
    settings.mix.globalBypass = settings.mix.globalBypass || hostBypassed;
    engine.set (settings);
    takeUpAutoGain();

    float* left = buffer.getWritePointer (0);
    float* right = buffer.getWritePointer (1);
    const bool analyse = meters.analyse.load (std::memory_order_relaxed);
    double deepest = 0.0;
    const int length = buffer.getNumSamples();
    for (int n = 0; n < length; ++n)
    {
        // Both inputs are read before the outputs are written: the host may share channels.
        const contort::Stereo in { static_cast<double> (left[n]), static_cast<double> (right[n]) };
        contort::Stereo key {};
        if (side[0] != nullptr)
            key = { static_cast<double> (side[0][n]), static_cast<double> (side[1][n]) };
        const auto out = engine.process (in, side[0] != nullptr ? &key : nullptr);
        left[n] = static_cast<float> (out[0]);
        right[n] = static_cast<float> (out[1]);
        deepest = std::max (deepest, engine.reductionDb());
        if (analyse)
        {
            const auto tap = engine.afterInput();
            meters.fifo.push (static_cast<float> (0.5 * (tap[0] + tap[1])), static_cast<float> (0.5 * (out[0] + out[1])));
        }
    }

    if (length == 0)
        return;
    // The editor takes it back to 0. A reading lost between the two is replaced by the next block.
    if (const auto reduction = static_cast<float> (deepest); reduction > meters.reductionDb.load (std::memory_order_relaxed))
        meters.reductionDb.store (reduction, std::memory_order_relaxed);
    if (! autoGain.pending.load()) // a load in progress must not be overwritten
        for (std::size_t b = 0; b < contort::params::kBands; ++b)
            autoGain.current[b].store (static_cast<float> (engine.correctionDb (b)), std::memory_order_relaxed);
    meters.duckStatus.store (static_cast<int> (engine.status()), std::memory_order_relaxed);
    for (std::size_t b = 0; b < contort::params::kBands; ++b)
    {
        meters.pointIn[b].store (static_cast<float> (engine.band (b).tapInput()), std::memory_order_relaxed);
        meters.pointOut[b].store (static_cast<float> (engine.band (b).tapOutput()), std::memory_order_relaxed);
    }
}

juce::AudioProcessorParameter* ContortProcessor::getBypassParameter() const
{
    return apvts.getParameter ("bypass");
}

void ContortProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    const auto text = contort::session::save (sessionParts());
    destData.replaceAll (text.toRawUTF8(), text.getNumBytesAsUTF8());
}

void ContortProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    if (data == nullptr || sizeInBytes <= 0 || sizeInBytes > contort::session::kMaxBytes)
        return;
    const auto* bytes = static_cast<const char*> (data);
    // A final terminator is harmless, but an embedded NUL would hide the rest of the payload.
    if (std::find (bytes, bytes + sizeInBytes - 1, char {}) != bytes + sizeInBytes - 1)
        return;
    if (! juce::CharPointer_UTF8::isValidString (bytes, sizeInBytes))
        return;
    contort::session::load (sessionParts(), juce::String::fromUTF8 (bytes, sizeInBytes));
}

juce::AudioProcessorEditor* ContortProcessor::createEditor()
{
#if CONTORT_HAS_EDITOR
    return new contort::ui::Editor (*this);
#else
    return new juce::GenericAudioProcessorEditor (*this);
#endif
}
