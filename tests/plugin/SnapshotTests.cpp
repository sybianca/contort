// SPDX-License-Identifier: AGPL-3.0-only
// Hidden: draws the editor to PNG files for visual review.
//   CONTORT_SNAPSHOT_DIR=<folder> contort-plugin-tests "[snapshot]"
#include "PluginProcessor.h"

#include <catch_amalgamated.hpp>

#include <cmath>
#include <cstdlib>
#include <random>

TEST_CASE ("editor snapshots", "[.][snapshot]")
{
    const char* folder = std::getenv ("CONTORT_SNAPSHOT_DIR");
    if (folder == nullptr)
        SKIP ("CONTORT_SNAPSHOT_DIR is not set");
    const juce::File out { juce::String (folder) };
    REQUIRE (out.createDirectory().wasOk());

    ContortProcessor processor (out.getChildFile ("presets"));
    processor.prepareToPlay (48000.0, 512);
    std::unique_ptr<juce::AudioProcessorEditor> editor (processor.createEditor());
    REQUIRE (editor != nullptr);
    editor->setTopLeftPosition (-4000, -4000);
    editor->addToDesktop (0);
    editor->setVisible (true);

    std::mt19937 rng (5);
    std::uniform_real_distribution<float> noise (-0.2f, 0.2f);
    juce::AudioBuffer<float> buffer (processor.getTotalNumInputChannels(), 512);
    juce::MidiBuffer midi;
    int sample = 0;
    const auto play = [&]
    {
        for (int b = 0; b < 60; ++b)
        {
            for (int n = 0; n < 512; ++n, ++sample)
            {
                const float v = 0.5f * static_cast<float> (std::sin (sample * 2.0 * 3.141592653589793 * 60.0 / 48000.0)) + noise (rng);
                buffer.setSample (0, n, v);
                buffer.setSample (1, n, v);
            }
            processor.processBlock (buffer, midi);
            if (b % 4 == 3)
                juce::MessageManager::getInstance()->runDispatchLoopUntil (20);
        }
    };
    const auto save = [&] (const char* name, int width, int height)
    {
        editor->setSize (width, height);
        play();
        const auto image = editor->createComponentSnapshot (editor->getLocalBounds(), true, 2.0f);
        const auto file = out.getChildFile (name);
        file.deleteFile();
        juce::FileOutputStream stream (file);
        REQUIRE (stream.openedOk());
        REQUIRE (juce::PNGImageFormat().writeImageToStream (image, stream));
    };
    const int width = editor->getWidth(), height = editor->getHeight();
    save ("editor.png", width, height);
    processor.getAPVTS().getParameter ("duck.depth")->setValueNotifyingHost (0.5f);
    processor.getAPVTS().getParameter ("duck.source")->setValueNotifyingHost (1.0f);
    save ("editor-ducking.png", width, height);
    save ("editor-small.png", width * 3 / 4, height * 3 / 4);
}
