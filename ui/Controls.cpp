// SPDX-License-Identifier: AGPL-3.0-only
#include "Controls.h"

#include "Parameters.h"

namespace contort::ui
{
namespace
{
constexpr int kNameHeight = 16;
constexpr int kValueHeight = 16;
// The drag ranges of Confine, so that both products turn alike.
constexpr int kDragPixels = 180;
constexpr int kFineDragPixels = 1200;
} // namespace

void Knob::Dial::mouseDown (const juce::MouseEvent& e)
{
    setMouseDragSensitivity (e.mods.isShiftDown() ? kFineDragPixels : kDragPixels);
    juce::Slider::mouseDown (e);
}

Knob::Knob (ParameterSet& p, std::size_t i, const juce::String& title) : ParamControl (p, i)
{
    const auto* info = &params::kAll[i];
    name_.setText (toJuce (info->label), juce::dontSendNotification);
    name_.setJustificationType (juce::Justification::centred);
    name_.setFont (juce::Font (juce::FontOptions (theme::kFontSmallPx)));
    name_.setMinimumHorizontalScale (0.8f);
    name_.setBorderSize ({ 0, 0, 0, 0 });
    name_.setInterceptsMouseClicks (false, false);
    name_.setAccessible (false);
    addAndMakeVisible (name_);

    dial_.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    dial_.setRotaryParameters (juce::degreesToRadians (220.0f), juce::degreesToRadians (500.0f), true);
    dial_.setNormalisableRange ({ info->min, info->max,
                                  [info] (double, double, double n) { return params::fromNormalised (*info, n); },
                                  [info] (double, double, double v) { return params::toNormalised (*info, v); } });
    dial_.textFromValueFunction = [info] (double v) { return parameterText (*info, v); };
    dial_.valueFromTextFunction = [info] (const juce::String& t) { return parameterValue (*info, t); };
    dial_.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 66, kValueHeight);
    dial_.setDoubleClickReturnValue (true, info->def);
    dial_.setMouseDragSensitivity (kDragPixels);
    dial_.setTitle (title);
    dial_.setWantsKeyboardFocus (true);
    dial_.onDragStart = [this]
    {
        if (! dragging_)
        {
            dragging_ = true;
            parameters.beginGesture (index);
        }
    };
    dial_.onDragEnd = [this] { end(); };
    dial_.onValueChange = [this]
    {
        if (dragging_)
            parameters.set (index, dial_.getValue());
        else
            parameters.write (index, dial_.getValue());
        // A Link bound or the crossover spacing may hold the value back.
        dial_.setValue (parameters.get (index), juce::dontSendNotification);
    };
    addAndMakeVisible (dial_);
    refresh();
    dial_.updateText();
}

Knob::~Knob() { end(); } // the window may close during a drag

void Knob::end()
{
    if (dragging_)
    {
        dragging_ = false;
        parameters.endGesture (index);
    }
}

void Knob::refresh()
{
    if (! dragging_)
        dial_.setValue (parameters.get (index), juce::dontSendNotification);
}

void Knob::resized()
{
    auto area = getLocalBounds();
    name_.setBounds (area.removeFromTop (kNameHeight));
    dial_.setBounds (area);
}

Toggle::Toggle (ParameterSet& p, std::size_t i, const juce::String& text, const juce::String& title)
    : ParamControl (p, i), button_ (text)
{
    button_.setTitle (title);
    button_.onClick = [this]
    {
        parameters.write (index, parameters.get (index) >= 0.5 ? 0.0 : 1.0);
        refresh();
    };
    addAndMakeVisible (button_);
    refresh();
}

void Toggle::refresh() { button_.setToggleState (parameters.get (index) >= 0.5, juce::dontSendNotification); }
void Toggle::resized() { button_.setBounds (getLocalBounds()); }

Choice::Choice (ParameterSet& p, std::size_t i, const juce::String& title) : ParamControl (p, i)
{
    const auto& info = params::kAll[i];
    for (std::size_t c = 0; c < params::choiceCount (info.choices); ++c)
        box_.addItem (toJuce (params::choiceName (info.choices, c)), static_cast<int> (c) + 1);
    box_.setTitle (title);
    box_.setWantsKeyboardFocus (true);
    box_.onChange = [this]
    {
        if (const int id = box_.getSelectedId(); id > 0)
            parameters.write (index, id - 1);
    };
    addAndMakeVisible (box_);
    refresh();
}

void Choice::refresh()
{
    box_.setSelectedId (static_cast<int> (parameters.get (index)) + 1, juce::dontSendNotification);
}

void Choice::resized() { box_.setBounds (getLocalBounds()); }

} // namespace contort::ui
