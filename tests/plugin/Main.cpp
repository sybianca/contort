// SPDX-License-Identifier: AGPL-3.0-only
// JUCE is initialised when the test run starts and released when it ends, never from a static object.
#include <catch_amalgamated.hpp>
#include <juce_events/juce_events.h>

#include <memory>

namespace
{
struct JuceLifetime final : Catch::EventListenerBase
{
    using Catch::EventListenerBase::EventListenerBase;
    void testRunStarting (const Catch::TestRunInfo&) override { juce_ = std::make_unique<juce::ScopedJuceInitialiser_GUI>(); }
    void testRunEnded (const Catch::TestRunStats&) override { juce_.reset(); }
    std::unique_ptr<juce::ScopedJuceInitialiser_GUI> juce_;
};
} // namespace

CATCH_REGISTER_LISTENER (JuceLifetime)
