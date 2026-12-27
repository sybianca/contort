// SPDX-License-Identifier: AGPL-3.0-only
// The two graphs at the top of the Studio window (docs/ui/studio.html). Both are refreshed by the
// editor at 30 Hz through refresh(); they start no timer of their own.
#pragma once

#include "PluginProcessor.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace contort::ui
{

// Title row (Crossovers, Low / High entry in Hz, In / Out toggle), spectrum of the input and output,
// the two draggable cutoffs, band selection and the gain reduction of the ducking.
class CrossoverView final : public juce::Component
{
public:
    static constexpr int kWidth = 667, kHeight = 232;

    explicit CrossoverView (ContortProcessor&);
    ~CrossoverView() override;

    void refresh();
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// Transfer curve of the selected band with the unity diagonal and the live operating point.
class TransferView final : public juce::Component
{
public:
    static constexpr int kWidth = 333, kHeight = 232;

    explicit TransferView (ContortProcessor&);
    ~TransferView() override;

    void refresh();
    void paint (juce::Graphics&) override;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace contort::ui
