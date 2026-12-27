// SPDX-License-Identifier: AGPL-3.0-only
#include "PluginProcessor.h"

#include <catch_amalgamated.hpp>

namespace
{
struct SaveDuringWrite final : juce::AudioProcessorParameter::Listener
{
    explicit SaveDuringWrite (ContortProcessor& p) : processor (p) {}

    ContortProcessor& processor;
    juce::String saved;
    bool fired = false;

    void parameterValueChanged (int, float) override
    {
        if (fired)
            return;
        fired = true;
        juce::MemoryBlock data;
        processor.getStateInformation (data);
        saved = juce::String::fromUTF8 (static_cast<const char*> (data.getData()),
                                        static_cast<int> (data.getSize()));
    }

    void parameterGestureChanged (int, bool) override {}
};
} // namespace

TEST_CASE ("a save from a grouped host callback sees the complete pre-write values", "[plugin][link][state]")
{
    const auto folder = juce::File::createTempFile ("link-save-snapshot");
    REQUIRE (folder.createDirectory().wasOk());
    {
        ContortProcessor processor (folder);
        auto& parameters = processor.getParameterSet();
        const auto low = contort::params::bandIndex (0, contort::params::BandField::drive);
        const auto mid = contort::params::bandIndex (1, contort::params::BandField::drive);
        const auto high = contort::params::bandIndex (2, contort::params::BandField::drive);
        parameters.write (low, 0.0);
        parameters.write (mid, 6.0);
        parameters.write (high, 12.0);

        for (std::size_t band = 0; band < contort::params::kBands; ++band)
            parameters.setLinked (band, true);

        SaveDuringWrite callback { processor };
        auto* hostParameter = processor.getAPVTS().getParameter ("low.drive");
        REQUIRE (hostParameter != nullptr);
        hostParameter->addListener (&callback);
        SECTION ("Link") { parameters.write (low, 6.0); }
        SECTION ("preset recall") { processor.getPresets().load (1); }
        hostParameter->removeListener (&callback);

        REQUIRE (callback.fired);
        CHECK (parameters.get (low) == Catch::Approx (6.0));
        juce::var document;
        REQUIRE (juce::JSON::parse (callback.saved, document).wasOk());
        const auto* slots = document["slots"].getDynamicObject();
        REQUIRE (slots != nullptr);
        const auto* active = slots->getProperty ("a").getDynamicObject();
        REQUIRE (active != nullptr);
        CHECK (static_cast<double> (active->getProperty ("low.drive")) == Catch::Approx (0.0));
        CHECK (static_cast<double> (active->getProperty ("mid.drive")) == Catch::Approx (6.0));
        CHECK (static_cast<double> (active->getProperty ("high.drive")) == Catch::Approx (12.0));
    }
    folder.deleteRecursively();
}
