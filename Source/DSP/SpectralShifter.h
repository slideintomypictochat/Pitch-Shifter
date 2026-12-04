#pragma once

#include "signalsmith-stretch/signalsmith-stretch.h"
#include <vector>
#include <cmath>
#include <algorithm>

/**
    High quality phase-vocoder pitch shifter built on Signalsmith Stretch.

    Pitch changes are applied per sub-block, and the pitch automation is delayed by
    the analysis latency so that, after the host's latency compensation, pitch
    changes land exactly where they were drawn on the timeline.
*/
class SpectralShifter
{
public:
    enum class Quality { High, Fast };

    /** latencyLevel: 0 = Normal (120 ms, best for bass), 1 = Low (60 ms), 2 = Lowest (30 ms).
        Shorter analysis blocks lower the latency but blur low notes: Low is fine above
        ~100 Hz, Lowest above ~200 Hz (vocals, leads). */
    void prepare (double sampleRate, int numChannels, Quality quality, int latencyLevel = 0)
    {
        channels = numChannels;
        sr = sampleRate;

        static constexpr double hqBlock[3]   = { 0.12, 0.06, 0.03 };
        static constexpr double fastBlock[3] = { 0.10, 0.05, 0.025 };
        const int level = std::clamp (latencyLevel, 0, 2);

        if (quality == Quality::High)
        {
            const int block = (int) (sampleRate * hqBlock[level]);
            stretch.configure (numChannels, block, block / 4, false);
        }
        else
        {
            // Normal splits the computation over the interval (smoother CPU, one interval more
            // latency); the low-latency settings don't.
            const int block = (int) (sampleRate * fastBlock[level]);
            stretch.configure (numChannels, block, (int) (block * 0.4), level == 0);
        }

        inPtrs.assign ((size_t) numChannels, nullptr);
        outPtrs.assign ((size_t) numChannels, nullptr);
        scratch.assign ((size_t) numChannels, std::vector<float> ((size_t) subBlock, 0.0f));

        pitchDelay.assign ((size_t) std::max (1, stretch.inputLatency()), 0.0f);
        reset();
    }

    void reset()
    {
        stretch.reset();
        std::fill (pitchDelay.begin(), pitchDelay.end(), 0.0f);
        pitchDelayPos = 0;
        lastSemitones = lastFormant = 1.0e9f;
        lastPreserve = false;
    }

    int getLatencySamples() const { return stretch.inputLatency() + stretch.outputLatency(); }

    void setFormants (bool preserve, float shiftSemitones)
    {
        preserveFormants = preserve;
        formantShift = shiftSemitones;
    }

    /** Processes in place. semitones[] holds one pitch value (in semitones) per sample. */
    void process (float* const* io, int numChannels, int numSamples, const float* semitones)
    {
        numChannels = std::min (numChannels, channels);

        for (int start = 0; start < numSamples; start += subBlock)
        {
            const int n = std::min (subBlock, numSamples - start);

            // Push the incoming pitch curve through the alignment delay, keeping
            // the value due at the processing point of this sub-block.
            float due = 0.0f;
            for (int i = 0; i < n; ++i)
            {
                due = pitchDelay[(size_t) pitchDelayPos];
                pitchDelay[(size_t) pitchDelayPos] = semitones[start + i];
                pitchDelayPos = (pitchDelayPos + 1) % (int) pitchDelay.size();
            }
            applyPitch (due);

            for (int ch = 0; ch < channels; ++ch)
            {
                auto& s = scratch[(size_t) ch];
                if (ch < numChannels)
                    std::copy (io[ch] + start, io[ch] + start + n, s.begin());
                else
                    std::fill (s.begin(), s.begin() + n, 0.0f);
                inPtrs[(size_t) ch] = s.data();
                outPtrs[(size_t) ch] = (ch < numChannels) ? io[ch] + start : s.data();
            }

            stretch.process (inPtrs.data(), n, outPtrs.data(), n);
        }
    }

private:
    void applyPitch (float st)
    {
        if (same (st, lastSemitones) && lastPreserve == preserveFormants && same (lastFormant, formantShift))
            return;

        lastSemitones = st;
        lastPreserve = preserveFormants;
        lastFormant = formantShift;

        stretch.setTransposeSemitones (st);

        if (preserveFormants)
        {
            stretch.setFormantSemitones (formantShift, true);
            stretch.setFormantBase (0); // auto-detect fundamental
        }
        else
        {
            stretch.setFormantFactor (1.0f, false);
        }
    }

    static bool same (float a, float b) noexcept { return ! (a < b) && ! (a > b); }

    static constexpr int subBlock = 32;

    signalsmith::stretch::SignalsmithStretch<float> stretch;
    std::vector<float*> inPtrs, outPtrs;
    std::vector<std::vector<float>> scratch;
    std::vector<float> pitchDelay;
    int pitchDelayPos = 0;
    int channels = 2;
    double sr = 44100.0;

    bool preserveFormants = false, lastPreserve = false;
    float formantShift = 0.0f, lastFormant = 0.0f, lastSemitones = 0.0f;
};
