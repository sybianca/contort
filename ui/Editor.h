// SPDX-License-Identifier: AGPL-3.0-only
// The Studio window (docs/ui/studio.html), laid out at 1000 x 592 and scaled from 75 % to 200 %.
#pragma once

#include "LookAndFeel.h"
#include "PluginProcessor.h"

#include <juce_gui_extra/juce_gui_extra.h>

#include <memory>

namespace contort::ui
{

class Editor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int kWidth = 1000, kHeight = 592;
    static constexpr int kMinPercent = 75, kMaxPercent = 200;

    explicit Editor (ContortProcessor&);
    ~Editor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    class Content;

    void timerCallback() override;

    ContortProcessor& owner_;
    LookAndFeel lookAndFeel_;
    std::unique_ptr<Content> content_;
    bool opened_ = false;
};

} // namespace contort::ui
