#include "PluginEditor.h"

PitchShifterAudioProcessorEditor::PitchShifterAudioProcessorEditor (PitchShifterAudioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), menu (p)
{
    addAndMakeVisible (menu);

    // Compact 16:9 handheld-style screen; drag the corner to scale it.
    const int width = juce::jlimit (480, 1280, processor.editorWidth.load());
    setSize (width, juce::roundToInt (width * 9.0 / 16.0));

    setResizable (true, true);
    setResizeLimits (480, 270, 1280, 720);
    getConstrainer()->setFixedAspectRatio (16.0 / 9.0);
}

void PitchShifterAudioProcessorEditor::resized()
{
    menu.setBounds (getLocalBounds());
    processor.editorWidth = getWidth();
}
