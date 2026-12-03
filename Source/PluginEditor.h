#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "UI/XmbMenu.h"

class PitchShifterAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    explicit PitchShifterAudioProcessorEditor (PitchShifterAudioProcessor&);

    void paint (juce::Graphics&) override {}
    void resized() override;

private:
    PitchShifterAudioProcessor& processor;
    XmbMenu menu;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchShifterAudioProcessorEditor)
};
