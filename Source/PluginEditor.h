#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "PluginProcessor.h"
#include "PitchLookAndFeel.h"

/** Scrolling display of the applied pitch, so automation glides are visible. */
class PitchGraph : public juce::Component
{
public:
    void push (float semitones, float target);
    void paint (juce::Graphics&) override;

private:
    static constexpr int historySize = 360; // ~6 seconds at 60 Hz
    std::array<float, historySize> history {};
    int writeIndex = 0;
    float latestTarget = 0.0f;
};

class PitchShifterAudioProcessorEditor : public juce::AudioProcessorEditor,
                                         private juce::Timer
{
public:
    explicit PitchShifterAudioProcessorEditor (PitchShifterAudioProcessor&);
    ~PitchShifterAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    void timerCallback() override;
    void setupKnob (juce::Slider&, juce::Label&, const juce::String& name);
    void setupCaption (juce::Label&, const juce::String& text);
    void setTotalPitch (double totalSemitones, bool resetCents);
    void sourceEdited();
    void destinationEdited();
    void refreshCalculator (bool force);

    PitchShifterAudioProcessor& processor;
    PitchLookAndFeel lnf;

    // Main pitch knob (semitones) - FL Studio style
    juce::Slider pitchKnob;
    juce::Label pitchCaption;

    // Transpose section
    juce::Slider semitoneBox, centBox;
    juce::Label semitoneCaption, centCaption, intervalCaption, sourceCaption, destCaption, freqCaption, transposeTitle;
    juce::ComboBox intervalBox;
    juce::ToggleButton snapButton { "Snap to semitones" };
    juce::TextEditor sourceEditor, destEditor;

    // Ratio
    juce::Slider ratioSlider;
    juce::Label ratioCaption, ratioValue;

    // Mode
    juce::ComboBox modeBox;
    juce::Label modeCaption, latencyLabel;

    // Footer knobs
    juce::Slider glideKnob, formantShiftKnob, mixKnob, outputKnob;
    juce::Label glideCaption, formantShiftCaption, mixCaption, outputCaption;
    juce::ToggleButton formantButton { "Preserve formants" };

    PitchGraph graph;
    juce::Label graphCaption;

    std::unique_ptr<SliderAttachment> pitchAtt, semitoneAtt, centAtt, glideAtt, formantShiftAtt, mixAtt, outputAtt;
    std::unique_ptr<ButtonAttachment> snapAtt, formantAtt;
    std::unique_ptr<ComboAttachment> modeAtt;

    bool ratioDragging = false;
    double lastShownTotal = 1.0e9;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PitchShifterAudioProcessorEditor)
};
