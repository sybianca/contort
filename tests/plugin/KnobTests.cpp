// SPDX-License-Identifier: AGPL-3.0-only
// The knobs as a mouse sees them: events go to the real slider inside the editor.
#include "ParameterSet.h"
#include "PluginProcessor.h"

#include <catch_amalgamated.hpp>

#include <juce_gui_basics/juce_gui_basics.h>

namespace
{
juce::Slider* findSlider (juce::Component& c, const juce::String& title)
{
    if (auto* slider = dynamic_cast<juce::Slider*> (&c); slider != nullptr && slider->getTitle() == title)
        return slider;
    for (auto* child : c.getChildren())
        if (auto* found = findSlider (*child, title))
            return found;
    return nullptr;
}

void drag (juce::Component& target, juce::Point<float> by, juce::ModifierKeys extra = {})
{
    const auto from = target.getLocalBounds().toFloat().getCentre().translated (0.0f, -8.0f);
    const juce::ModifierKeys mods (juce::ModifierKeys::leftButtonModifier | extra.getRawFlags());
    const auto time = juce::Time::getCurrentTime();
    const auto event = [&] (juce::Point<float> at, bool moved)
    {
        return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, mods, 0.5f, 0.0f, 0.0f, 0.0f,
                                 0.0f, &target, &target, time, from, time, 1, moved);
    };
    target.mouseDown (event (from, false));
    for (int step = 1; step <= 10; ++step)
        target.mouseDrag (event (from + by * (static_cast<float> (step) / 10.0f), true));
    target.mouseUp (event (from + by, true));
}
} // namespace

TEST_CASE ("a knob turns with a vertical or a horizontal drag", "[plugin][ui]")
{
    const auto folder = juce::File::createTempFile ("knobs");
    REQUIRE (folder.createDirectory().wasOk());
    {
        ContortProcessor processor (folder);
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        auto* slider = findSlider (*editor, "Low Character");
        REQUIRE (slider != nullptr);
        auto* parameter = processor.getAPVTS().getParameter ("low.character");
        const auto value = [&] { return static_cast<double> (parameter->convertFrom0to1 (parameter->getValue())); };
        const auto restart = [&]
        {
            parameter->setValueNotifyingHost (0.5f);
            slider->setValue (50.0, juce::dontSendNotification);
        };

        restart();
        drag (*slider, { 0.0f, -45.0f }); // up: a quarter of the 180 px range
        CHECK (value() == Catch::Approx (75.0).margin (2.0));
        restart();
        drag (*slider, { 0.0f, 45.0f });
        CHECK (value() == Catch::Approx (25.0).margin (2.0));
        restart();
        drag (*slider, { 45.0f, 0.0f }); // right
        CHECK (value() == Catch::Approx (75.0).margin (2.0));
        restart();
        drag (*slider, { 0.0f, -45.0f }, juce::ModifierKeys (juce::ModifierKeys::shiftModifier));
        CHECK (value() > 51.0);
        CHECK (value() < 56.0);
    }
    folder.deleteRecursively();
}

TEST_CASE ("a host write stops a Link group, never a lone control", "[plugin][ui]")
{
    const auto folder = juce::File::createTempFile ("gesture");
    REQUIRE (folder.createDirectory().wasOk());
    {
        ContortProcessor processor (folder);
        auto& set = processor.getParameterSet();
        const auto low = contort::params::bandIndex (0, contort::params::BandField::drive);
        const auto host = [&] (double v)
        {
            auto& p = set.parameter (low);
            p.setValueNotifyingHost (p.convertTo0to1 (static_cast<float> (v)));
        };
        for (const bool linked : { false, true })
        {
            CAPTURE (linked);
            set.setLinked (0, linked);
            set.setLinked (1, linked);
            host (0.0);
            set.beginGesture (low);
            set.set (low, 6.0);
            host (1.0);
            set.set (low, 12.0);
            set.endGesture (low);
            CHECK (set.get (low) == Catch::Approx (linked ? 1.0 : 12.0));
        }
    }
    folder.deleteRecursively();
}
