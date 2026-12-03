#pragma once

#include <vector>
#include <cmath>
#include <algorithm>

/**
    Low-latency "tape splice" pitch shifter.

    Two read heads sweep through a short delay line at the playback ratio and are
    cross-faded with complementary Hann windows. The ratio can change on every
    sample, which makes this engine ideal for fast, smooth pitch glides.

    When the ratio is exactly 1 the output crossfades to the input delayed by exactly
    getLatencySamples() - i.e. unity pitch is transparent and phase aligned with the
    (delayed) dry signal.
*/
class GranularShifter
{
public:
    void prepare (double sampleRate, int numChannels, double windowMs = 50.0)
    {
        window = std::max (64.0, 2.0 * std::round (sampleRate * windowMs * 0.0005)); // even, so latency is whole
        bypassStep = (float) (1.0 / std::max (1.0, 0.03 * sampleRate));
        const int needed = (int) window + 8;
        bufferSize = 1;
        while (bufferSize < needed * 2)
            bufferSize <<= 1;
        mask = bufferSize - 1;

        buffers.assign ((size_t) numChannels, std::vector<float> ((size_t) bufferSize, 0.0f));
        ratioDelay.assign ((size_t) getLatencySamples(), 1.0f);
        reset();
    }

    void reset()
    {
        for (auto& b : buffers)
            std::fill (b.begin(), b.end(), 0.0f);
        std::fill (ratioDelay.begin(), ratioDelay.end(), 1.0f);
        writePos = ratioDelayPos = 0;
        phase = 0.5;
        bypass = 1.0f;
    }

    /** Average delay of the engine; this is what the plug-in reports to the host. */
    int getLatencySamples() const noexcept { return (int) (window * 0.5) + minDelay; }

    /** Processes in place. ratios[] holds one playback ratio per sample. */
    void process (float* const* channels, int numChannels, int numSamples, const float* ratios)
    {
        numChannels = std::min (numChannels, (int) buffers.size());
        constexpr double twoPi = 6.283185307179586;

        for (int i = 0; i < numSamples; ++i)
        {
            // The heads play audio from ~latency samples ago, so delay the pitch curve by the
            // same amount: after host latency compensation, glides land where they were drawn.
            const double ratio = ratioDelay[(size_t) ratioDelayPos];
            ratioDelay[(size_t) ratioDelayPos] = ratios[i];
            if (++ratioDelayPos == (int) ratioDelay.size())
                ratioDelayPos = 0;

            double step = (1.0 - ratio) / window;

            // At unity pitch, crossfade (30 ms) to a plain delay of exactly the reported latency,
            // then re-park the heads at phase 0.5 so leaving unity again is seamless.
            if (std::abs (1.0 - ratio) < 1.0e-5)
            {
                bypass = std::min (1.0f, bypass + bypassStep);
                if (bypass >= 1.0f)
                {
                    phase = 0.5;
                    step = 0.0;
                }
            }
            else
            {
                bypass = std::max (0.0f, bypass - bypassStep);
            }

            phase += step;
            phase -= std::floor (phase);

            const double latency = minDelay + 0.5 * window;
            const double p2 = phase + 0.5 - (phase >= 0.5 ? 1.0 : 0.0);
            const double d1 = minDelay + phase * window;
            const double d2 = minDelay + p2 * window;
            const float g1 = (float) (0.5 - 0.5 * std::cos (twoPi * phase));
            const float g2 = 1.0f - g1;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                auto& buf = buffers[(size_t) ch];
                buf[(size_t) writePos] = channels[ch][i];
                const float shifted = g1 * read (buf, d1) + g2 * read (buf, d2);
                channels[ch][i] = bypass > 0.0f ? shifted + bypass * (read (buf, latency) - shifted) : shifted;
            }

            writePos = (writePos + 1) & mask;
        }
    }

private:
    float read (const std::vector<float>& buf, double delay) const noexcept
    {
        const double pos = (double) writePos - delay;
        const double fl = std::floor (pos);
        const float t = (float) (pos - fl);
        const int i1 = (int) fl;

        const float xm1 = buf[(size_t) ((i1 - 1) & mask)];
        const float x0  = buf[(size_t) (i1 & mask)];
        const float x1  = buf[(size_t) ((i1 + 1) & mask)];
        const float x2  = buf[(size_t) ((i1 + 2) & mask)];

        // 4-point, 3rd-order Hermite interpolation
        const float c1 = 0.5f * (x1 - xm1);
        const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
        const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
        return ((c3 * t + c2) * t + c1) * t + x0;
    }

    static constexpr int minDelay = 3; // keeps the interpolator away from the write head

    std::vector<std::vector<float>> buffers;
    std::vector<float> ratioDelay;
    int ratioDelayPos = 0;
    double window = 2048.0;
    double phase = 0.5;
    float bypass = 1.0f, bypassStep = 0.001f;
    int bufferSize = 0, mask = 0, writePos = 0;
};
