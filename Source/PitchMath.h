#pragma once

#include <array>
#include <cmath>

namespace pitchmath
{
    inline double semitonesToRatio (double semitones) noexcept { return std::pow (2.0, semitones / 12.0); }
    inline double ratioToSemitones (double ratio) noexcept     { return 12.0 * std::log2 (ratio); }

    struct Interval
    {
        const char* name;
        int semitones;
    };

    // Musical intervals offered in the "Interval" menu (like SoundShifter's interval picker).
    inline const std::array<Interval, 29>& intervals()
    {
        static const std::array<Interval, 29> list {{
            { "+ 2 Octaves",     24 },
            { "+ Octave + 5th",  19 },
            { "+ Octave",        12 },
            { "+ Major 7th",     11 },
            { "+ Minor 7th",     10 },
            { "+ Major 6th",      9 },
            { "+ Minor 6th",      8 },
            { "+ Perfect 5th",    7 },
            { "+ Tritone",        6 },
            { "+ Perfect 4th",    5 },
            { "+ Major 3rd",      4 },
            { "+ Minor 3rd",      3 },
            { "+ Major 2nd",      2 },
            { "+ Minor 2nd",      1 },
            { "Unison",           0 },
            { "- Minor 2nd",     -1 },
            { "- Major 2nd",     -2 },
            { "- Minor 3rd",     -3 },
            { "- Major 3rd",     -4 },
            { "- Perfect 4th",   -5 },
            { "- Tritone",       -6 },
            { "- Perfect 5th",   -7 },
            { "- Minor 6th",     -8 },
            { "- Major 6th",     -9 },
            { "- Minor 7th",    -10 },
            { "- Major 7th",    -11 },
            { "- Octave",       -12 },
            { "- Octave - 5th", -19 },
            { "- 2 Octaves",    -24 },
        }};
        return list;
    }

    // Returns the index into intervals() matching a total pitch, or -1 if none matches.
    inline int findInterval (double totalSemitones) noexcept
    {
        const auto rounded = std::round (totalSemitones);
        if (std::abs (totalSemitones - rounded) > 0.0005)
            return -1;

        const auto& list = intervals();
        for (size_t i = 0; i < list.size(); ++i)
            if (list[i].semitones == (int) rounded)
                return (int) i;

        return -1;
    }
}
