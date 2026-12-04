#pragma once

#include <array>
#include <string>

/**
    Musical keys as integers: 0..11 = C major .. B major, 12..23 = C minor .. B minor
    (pitch class = key % 12). -1 means "unknown".
*/
namespace keymath
{
    inline int tonic (int key) noexcept     { return ((key % 12) + 12) % 12; }
    inline bool isMinor (int key) noexcept  { return key >= 12; }
    inline int makeKey (int pitchClass, bool minor) noexcept { return (((pitchClass % 12) + 12) % 12) + (minor ? 12 : 0); }

    /** The same kind of key (major/minor), moved by a number of semitones. */
    inline int transpose (int key, int semitones) noexcept
    {
        return key < 0 ? -1 : makeKey (tonic (key) + semitones, isMinor (key));
    }

    inline bool isBlackKey (int pitchClass) noexcept
    {
        const int pc = ((pitchClass % 12) + 12) % 12;
        return pc == 1 || pc == 3 || pc == 6 || pc == 8 || pc == 10;
    }

    /** Whether a pitch class belongs to the key's scale (major or natural minor). */
    inline bool inScale (int key, int pitchClass) noexcept
    {
        static constexpr bool major[12] = { 1, 0, 1, 0, 1, 1, 0, 1, 0, 1, 0, 1 };
        static constexpr bool minor[12] = { 1, 0, 1, 1, 0, 1, 0, 1, 1, 0, 1, 0 };
        if (key < 0) return false;
        const int degree = (((pitchClass - tonic (key)) % 12) + 12) % 12;
        return isMinor (key) ? minor[degree] : major[degree];
    }

    /** Whether the key is written with sharps (otherwise flats). */
    inline bool usesSharps (int key) noexcept
    {
        static constexpr bool majorSharps[12] = { 0, 0, 1, 0, 1, 0, 1, 1, 0, 1, 0, 1 }; // G D A E B F#
        static constexpr bool minorSharps[12] = { 0, 1, 0, 0, 1, 0, 1, 0, 1, 0, 0, 1 }; // E B F# C# G#
        return key >= 0 && (isMinor (key) ? minorSharps[tonic (key)] : majorSharps[tonic (key)]);
    }

    /** Note name, spelled to suit the key (e.g. Bb in D minor, A# in B major). */
    inline std::string noteName (int pitchClass, int key = -1)
    {
        static const char* sharps[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
        static const char* flats[12]  = { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
        const int pc = ((pitchClass % 12) + 12) % 12;
        return usesSharps (key) ? sharps[pc] : flats[pc];
    }

    inline std::string keyName (int key)
    {
        if (key < 0) return "Unknown";
        static const char* majorNames[12] = { "C", "Db", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
        static const char* minorNames[12] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "G#", "A", "Bb", "B" };
        return std::string (isMinor (key) ? minorNames[tonic (key)] : majorNames[tonic (key)])
             + (isMinor (key) ? " minor" : " major");
    }

    /** Nearest way to move between two keys' tonics: -6..+5 semitones. */
    inline int nearestShift (int fromKey, int toKey) noexcept
    {
        int d = (((tonic (toKey) - tonic (fromKey)) % 12) + 12) % 12;
        return d > 5 ? d - 12 : d;
    }
}
