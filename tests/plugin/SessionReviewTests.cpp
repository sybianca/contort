// SPDX-License-Identifier: AGPL-3.0-only
#include <catch_amalgamated.hpp>

#include "PluginProcessor.h"

namespace {
juce::String stateText (ContortProcessor& processor)
{
    juce::MemoryBlock data;
    processor.getStateInformation (data);
    return juce::String::fromUTF8 (static_cast<const char*> (data.getData()), static_cast<int> (data.getSize()));
}

juce::String stateWith (const juce::String& base, double drive, std::array<double, 3> gains)
{
    juce::var document;
    REQUIRE (juce::JSON::parse (base, document).wasOk());
    auto* slots = document["slots"].getDynamicObject();
    REQUIRE (slots != nullptr);
    auto* active = slots->getProperty ("a").getDynamicObject();
    REQUIRE (active != nullptr);
    active->setProperty ("low.drive", drive);
    juce::Array<juce::var> values;
    for (const auto gain : gains)
        values.add (gain);
    document.getDynamicObject()->setProperty ("autoGainDb", values);
    return juce::JSON::toString (document);
}

struct ReentrantLoad final : juce::AudioProcessorParameter::Listener
{
    ContortProcessor& processor;
    juce::String newerState;
    bool fired = false;

    ReentrantLoad (ContortProcessor& p, const juce::String& state) : processor (p), newerState (state) {}

    void parameterValueChanged (int, float) override
    {
        if (fired)
            return;
        fired = true;
        processor.setStateInformation (newerState.toRawUTF8(), static_cast<int> (newerState.getNumBytesAsUTF8()));
    }
    void parameterGestureChanged (int, bool) override {}
};
} // namespace

TEST_CASE ("a reentrant newer session keeps its Auto Gain corrections", "[state][regression]")
{
    const auto temp = juce::File::createTempFile ("contort-session-reentrant");
    ContortProcessor processor (temp.getChildFile ("presets"));
    const auto base = stateText (processor);
    const auto older = stateWith (base, 24.0, {1.0, 2.0, 3.0});

    ReentrantLoad reentrant { processor, stateWith (base, 12.0, {7.0, 8.0, 9.0}) };
    auto* parameter = processor.getAPVTS().getParameter ("low.drive");
    REQUIRE (parameter != nullptr);
    parameter->addListener (&reentrant);
    processor.setStateInformation (older.toRawUTF8(), static_cast<int> (older.getNumBytesAsUTF8()));
    parameter->removeListener (&reentrant);

    REQUIRE (reentrant.fired);
    juce::var restored;
    REQUIRE (juce::JSON::parse (stateText (processor), restored).wasOk());
    const auto* gains = restored["autoGainDb"].getArray();
    REQUIRE (gains != nullptr);
    REQUIRE (gains->size() == 3);
    CHECK (static_cast<double> (gains->getReference (0)) == Catch::Approx (7.0));
    CHECK (static_cast<double> (gains->getReference (1)) == Catch::Approx (8.0));
    CHECK (static_cast<double> (gains->getReference (2)) == Catch::Approx (9.0));
    temp.deleteRecursively();
}

TEST_CASE ("restoring a session during a linked write cancels remaining members", "[state][regression]")
{
    using namespace contort::params;
    const auto temp = juce::File::createTempFile ("contort-link-reentrant");
    ContortProcessor processor (temp.getChildFile ("presets"));
    auto& controls = processor.getParameterSet();
    const auto low = bandIndex (0, BandField::drive);
    const auto mid = bandIndex (1, BandField::drive);
    const double original = controls.get (mid);
    ReentrantLoad reentrant { processor, stateWith (stateText (processor), 12, { 0, 0, 0 }) };
    controls.setLinked (0, true);
    controls.setLinked (1, true);
    controls.parameter (low).addListener (&reentrant);
    controls.write (low, 24);
    controls.parameter (low).removeListener (&reentrant);
    REQUIRE (reentrant.fired);
    CHECK (controls.get (low) == Catch::Approx (12.0));
    CHECK (controls.get (mid) == Catch::Approx (original));
    temp.deleteRecursively();
}
