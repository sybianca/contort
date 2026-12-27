// SPDX-License-Identifier: AGPL-3.0-only
// Parameter controls. All writes go through ParameterSet (host gestures, Link, history); refresh() reads
// the parameters back and is called by the editor at 30 Hz.
#pragma once

#include "Fonts.h"
#include "ParameterSet.h"
#include "Theme.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <functional>

namespace contort::ui
{

class ParamControl : public juce::Component
{
public:
    ParamControl (ParameterSet& p, std::size_t i) : parameters (p), index (i) {}
    virtual void refresh() = 0;
    std::size_t parameterIndex() const noexcept { return index; }

protected:
    ParameterSet& parameters;
    const std::size_t index;
};

// Name, dial and editable value. Drag up or sideways; Shift: fine; double-click: default.
class Knob final : public ParamControl
{
public:
    Knob (ParameterSet&, std::size_t index, const juce::String& title);
    ~Knob() override;

    void refresh() override;
    void resized() override;
    // Replaces the painted name by another component (the Mix lock button).
    void hideName() { name_.setVisible (false); }

private:
    struct Dial final : juce::Slider
    {
        void mouseDown (const juce::MouseEvent&) override;
    };
    void end();

    juce::Label name_;
    Dial dial_;
    bool dragging_ = false;
};

class Toggle final : public ParamControl
{
public:
    Toggle (ParameterSet&, std::size_t index, const juce::String& text, const juce::String& title);
    void refresh() override;
    void resized() override;

private:
    juce::TextButton button_;
};

class Choice final : public ParamControl
{
public:
    Choice (ParameterSet&, std::size_t index, const juce::String& title);
    void refresh() override;
    void resized() override;

private:
    juce::ComboBox box_;
};

} // namespace contort::ui
