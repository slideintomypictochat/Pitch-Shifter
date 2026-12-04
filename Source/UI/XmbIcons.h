#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

enum class Icon
{
    // categories
    Note, Fork, Glide, Mic, Gear, Speaker, Palette, Download, Keys,
    // items
    Sharp, Cents, Interval, Snap, Target, Ratio, Clock, Wave, Arrows, Info, Mix, Level, Swatch, Refresh, Branch, Search
};

namespace XmbIcons
{
    /** Icon outline in a unit square (0..1). */
    juce::Path getPath (Icon icon);

    /** Draws a white icon with a soft drop shadow, plus a glow when focused. */
    void draw (juce::Graphics&, Icon, juce::Rectangle<float> area, float alpha, bool glow,
               juce::Colour swatch = juce::Colours::transparentBlack);
}
