// SPDX-License-Identifier: AGPL-3.0-only
// Targeted accessibility regression checks from the editor keyboard and screen-reader review.
#include "Graphs.h"
#include "PluginProcessor.h"
#include "UiStrings.h"

#include <catch_amalgamated.hpp>

#include <memory>

namespace
{
juce::Label* findLabel (juce::Component& component, const juce::String& title)
{
    if (auto* label = dynamic_cast<juce::Label*> (&component); label != nullptr && label->getTitle() == title)
        return label;
    for (auto* child : component.getChildren())
        if (auto* found = findLabel (*child, title))
            return found;
    return nullptr;
}
} // namespace

TEST_CASE ("duck status is exposed as readable UI text", "[plugin][ui][accessibility]")
{
    const auto folder = juce::File::createTempFile ("ui-status");
    REQUIRE (folder.createDirectory().wasOk());
    {
        ContortProcessor processor (folder);
        processor.getParameterSet().write (contort::params::duckSource, 1.0);
        processor.getMeters().duckStatus.store (static_cast<int> (contort::DuckStatus::Missing));
        std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
        REQUIRE (editor != nullptr);
        const auto* status = findLabel (*editor, "Duck status");
        REQUIRE (status != nullptr);
        CHECK (status->getText() == contort::ui::strings::kNoSidechain);
        CHECK (status->isVisible());
    }
    folder.deleteRecursively();
}

TEST_CASE ("transfer graph description follows Character edits", "[plugin][ui][accessibility]")
{
    const auto folder = juce::File::createTempFile ("ui-transfer-description");
    REQUIRE (folder.createDirectory().wasOk());
    {
        ContortProcessor processor (folder);
        const auto character = contort::params::bandIndex (0, contort::params::BandField::character);
        processor.getParameterSet().write (character, 50.0);
        contort::ui::TransferView graph (processor);
        graph.refresh();
        CHECK (graph.getDescription().contains ("Character 50%"));

        processor.getParameterSet().write (character, 73.0);
        graph.refresh();
        CHECK (graph.getDescription().contains ("Character 73%"));
    }
    folder.deleteRecursively();
}
