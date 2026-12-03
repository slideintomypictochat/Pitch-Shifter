#pragma once

#include <juce_gui_basics/juce_gui_basics.h>

/** Background colour themes. Theme 0 ("Monthly") picks a different colour each month. */
namespace XmbTheme
{
    struct Theme { const char* name; juce::uint32 colour; };

    inline const std::array<Theme, 12>& colours()
    {
        static const std::array<Theme, 12> list {{
            { "Pearl",    0xff9ea4ae },
            { "Gold",     0xffc39a22 },
            { "Moss",     0xff6a9630 },
            { "Rose",     0xffc0567f },
            { "Lagoon",   0xff1f8c96 },
            { "Sky",      0xff2f6cbc },
            { "Twilight", 0xff55548a },
            { "Violet",   0xff8550ab },
            { "Copper",   0xffb0613a },
            { "Ember",    0xffe5850f },
            { "Crimson",  0xffb3343c },
            { "Graphite", 0xff575c66 },
        }};
        return list;
    }

    /** index 0 = monthly, 1..12 = fixed colours. */
    inline juce::Colour resolve (int index)
    {
        const auto& list = colours();
        if (index >= 1 && index <= (int) list.size())
            return juce::Colour (list[(size_t) index - 1].colour);
        return juce::Colour (list[(size_t) juce::Time::getCurrentTime().getMonth() % list.size()].colour);
    }
}
