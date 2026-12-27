// SPDX-License-Identifier: AGPL-3.0-only
#pragma once

#include "CompareSlots.h"
#include "Engine.h"
#include "Meters.h"
#include "ParameterSet.h"
#include "PresetStore.h"
#include "SessionState.h"

#include <array>
#include <atomic>

#include <clap-juce-extensions/clap-juce-extensions.h>
#include <juce_audio_processors/juce_audio_processors.h>

class ContortProcessor final : public juce::AudioProcessor,
                               public clap_juce_extensions::clap_properties
{
public:
    // Tests give a temporary preset folder.
    explicit ContortProcessor (const juce::File& userPresetDirectory = contort::PresetStore::defaultUserDirectory());

    void prepareToPlay (double sampleRate, int maxBlockSize) override;
    void releaseResources() override {}
    void reset() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Contort"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 1.0; } // 3 Hz DC blocker down to -120 dB

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    contort::ParameterSet& getParameterSet() noexcept { return parameters; }
    contort::CompareSlots& getCompare() noexcept { return compare; }
    contort::PresetSession& getPresets() noexcept { return presets; }
    contort::ViewState& getViewState() noexcept { return view; }
    contort::Meters& getMeters() noexcept { return meters; }

private:
    void process (juce::AudioBuffer<float>&, bool hostBypassed) noexcept;
    contort::Settings currentSettings() const noexcept;
    void takeUpAutoGain() noexcept;
    contort::SessionParts sessionParts() noexcept { return { parameters, compare, presets, view, autoGain }; }

    juce::AudioProcessorValueTreeState apvts;
    std::array<std::atomic<float>*, contort::kNumParams> values {}; // same order as params::kAll
    contort::Engine engine;
    bool prepared = false;
    contort::Meters meters;

    // Interface state. The order matters: each one refers to those above it.
    contort::ParameterSet parameters { apvts };
    contort::CompareSlots compare { parameters };
    contort::PresetStore presetStore;
    contort::PresetSession presets { presetStore, parameters };
    contort::ViewState view;
    contort::AutoGainMemory autoGain;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ContortProcessor)
};
