#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

namespace Palette
{
    inline const juce::Colour background { 0xff10131a };
    inline const juce::Colour panel      { 0xff1a2030 };
    inline const juce::Colour panelEdge  { 0xff2a3347 };
    inline const juce::Colour well       { 0xff0c0f15 };
    inline const juce::Colour text       { 0xffe6ebf5 };
    inline const juce::Colour textDim    { 0xff8a95ab };
    inline const juce::Colour accent     { 0xff3fd0c9 };   // teal: pitch up / main
    inline const juce::Colour accent2    { 0xffffa94d };   // orange: pitch down / highlights
}

class PitchLookAndFeel : public juce::LookAndFeel_V4
{
public:
    PitchLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                           juce::Slider::SliderStyle, juce::Slider&) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool isDown, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;

    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool highlighted, bool down) override;

    juce::Label* createSliderTextBox (juce::Slider&) override;
    juce::Font getLabelFont (juce::Label&) override;
};
