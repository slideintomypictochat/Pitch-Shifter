#pragma once

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <complex>
#include <cstdint>
#include <mutex>
#include <vector>

/**
    Works out the musical key of the incoming audio.

    The audio thread feeds samples in with push(): they are mixed to mono, low-passed and
    decimated to about 11 kHz, and written to a lock-free ring buffer. analyse() runs on
    another thread (the processor calls it from a timer): it takes 0.75 s frames, finds the
    spectral peaks, folds them into a 12-note "chroma" profile (corrected for songs that
    aren't tuned to A440), and compares the long-term profile with the 24 key profiles.

    A minor key and its relative major (A minor / C major) use the same notes, so a loop like
    Am-F-C-G can't be told apart from C-G-Am-F by its notes alone. When the notes don't
    settle it, the bass decides (the root is usually the most played bass note), with a slight
    lean towards minor, and the other key is reported as `alternative`. For pitch shifting the
    difference doesn't matter: both need the same number of semitones.

    Evidence fades with a half-life of about a minute, so the result follows a new song;
    restart() forgets everything at once.
*/
class KeyDetector
{
public:
    struct Result
    {
        int key = -1;              // keymath key; -1 = not sure yet
        int alternative = -1;      // the relative major/minor when it's just as likely, else -1
        float confidence = 0.0f;   // 0..1, how clearly this scale beats the others
        float seconds = 0.0f;      // amount of (non-silent) audio the result is based on
    };

    static constexpr int stateSize = 25;   // chroma, bass chroma, evidence
    using State = std::array<float, stateSize>;

    // ---- audio thread -------------------------------------------------------------------
    void prepare (double sampleRate)
    {
        decimation = std::max (1, (int) std::lround (sampleRate / 11025.0));
        analysisRate.store (sampleRate / decimation);
        // 4th-order Butterworth low-pass at 0.4 x the decimated rate (anti-aliasing).
        const double fc = 0.4 * sampleRate / decimation;
        designLowPass (stages[0], sampleRate, fc, 0.5412);
        designLowPass (stages[1], sampleRate, fc, 1.3066);
        for (auto& s : stages) s.z1 = s.z2 = 0.0;
        decimationCounter = 0;
        prepared.store (true);
    }

    void push (const float* const* channels, int numChannels, int numSamples) noexcept
    {
        if (! prepared.load (std::memory_order_relaxed) || numChannels <= 0) return;
        const float scale = 1.0f / (float) numChannels;
        auto w = writeIndex.load (std::memory_order_relaxed);

        for (int i = 0; i < numSamples; ++i)
        {
            float x = 0.0f;
            for (int ch = 0; ch < numChannels; ++ch)
                x += channels[ch][i];
            double y = x * scale;
            for (auto& s : stages)
                y = s.process (y);

            if (++decimationCounter >= decimation)
            {
                decimationCounter = 0;
                ring[w & ringMask] = (float) y;
                ++w;
            }
        }
        writeIndex.store (w, std::memory_order_release);
    }

    // ---- analysis thread ----------------------------------------------------------------
    /** Processes whatever audio has arrived. Returns true if the detected key changed. */
    bool analyse()
    {
        const int before = resultKey.load();

        {
            const std::lock_guard<std::mutex> l (stateLock);
            if (hasPendingState)
            {
                hasPendingState = false;
                fromState (pendingState);
                restartRequested.store (false);
                publishResult();
                return resultKey.load() != before;
            }
        }

        if (restartRequested.exchange (false))
        {
            chroma.fill (0.0);
            bassChroma.fill (0.0);
            evidence = 0.0;
            tuning = { 0.0, 0.0 };
            readIndex = writeIndex.load (std::memory_order_acquire);
            filled = 0;
            saveState();
            publishResult();
            return resultKey.load() != before;
        }

        const auto w = writeIndex.load (std::memory_order_acquire);
        if (w - readIndex > (uint64_t) (ringSize - frameSize))   // fell too far behind: skip ahead
            readIndex = w - (uint64_t) frameSize;

        bool analysed = false;
        while (w - readIndex >= (uint64_t) hopSize)
        {
            for (int i = 0; i < hopSize; ++i)
                pushFrameSample (ring[(readIndex + (uint64_t) i) & ringMask]);
            readIndex += (uint64_t) hopSize;
            if (filled >= frameSize)
                analysed |= analyseFrame();
        }

        if (analysed)
        {
            saveState();
            publishResult();
        }
        return resultKey.load() != before;
    }

    /** Forget what has been heard so far (thread safe; takes effect on the next analyse()). */
    void restart() noexcept { restartRequested.store (true); }

    Result getResult() const noexcept
    {
        Result r;
        r.key = resultKey.load();
        r.alternative = resultAlternative.load();
        r.confidence = resultConfidence.load();
        r.seconds = resultSeconds.load();
        return r;
    }

    // ---- saving the evidence with the session (any thread) -------------------------------
    State getState() const
    {
        const std::lock_guard<std::mutex> l (stateLock);
        return savedState;
    }

    void setState (const State& s)
    {
        const std::lock_guard<std::mutex> l (stateLock);
        pendingState = s;
        savedState = s;
        hasPendingState = true;
    }

    // ---- the decision, exposed for the tests ----------------------------------------------
    /** Correlation of a 12-bin chroma profile with all 24 keys. */
    static std::array<double, 24> keyScores (const std::array<double, 12>& c)
    {
        // Temperley (Kostka-Payne) key profiles.
        static constexpr double major[12] = { 0.748, 0.060, 0.488, 0.082, 0.670, 0.460, 0.096, 0.715, 0.104, 0.366, 0.057, 0.400 };
        static constexpr double minor[12] = { 0.712, 0.084, 0.474, 0.618, 0.049, 0.460, 0.105, 0.747, 0.404, 0.067, 0.133, 0.330 };

        double mx = 0;
        for (double v : c) mx += v;
        mx /= 12.0;

        std::array<double, 24> scores {};
        for (int key = 0; key < 24; ++key)
        {
            const double* profile = key < 12 ? major : minor;
            double mp = 0;
            for (int i = 0; i < 12; ++i) mp += profile[i];
            mp /= 12.0;

            double sxy = 0, sxx = 0, syy = 0;
            for (int i = 0; i < 12; ++i)
            {
                const double x = c[(size_t) i] - mx;
                const double y = profile[(i - key % 12 + 12) % 12] - mp;
                sxy += x * y; sxx += x * x; syy += y * y;
            }
            scores[(size_t) key] = (sxx > 0 && syy > 0) ? sxy / std::sqrt (sxx * syy) : 0.0;
        }
        return scores;
    }

    static Result decide (const std::array<double, 12>& c, const std::array<double, 12>& bass)
    {
        Result r;
        const auto scores = keyScores (c);

        // Best scale: a major key together with its relative minor (same notes).
        auto pairScore = [&scores] (int majorTonic)
        {
            return std::max (scores[(size_t) majorTonic], scores[(size_t) (12 + (majorTonic + 9) % 12)]);
        };
        int bestPair = 0;
        for (int t = 1; t < 12; ++t)
            if (pairScore (t) > pairScore (bestPair)) bestPair = t;

        double nextBest = -1.0;
        for (int t = 0; t < 12; ++t)
            if (t != bestPair) nextBest = std::max (nextBest, pairScore (t));

        const int majorKey = bestPair, minorKey = 12 + (bestPair + 9) % 12;
        const double gap = scores[(size_t) minorKey] - scores[(size_t) majorKey];  // > 0 favours minor

        if (std::abs (gap) > 0.38)
        {
            // The notes themselves say which (e.g. a raised 7th in minor, or a strong major tonic).
            r.key = gap > 0 ? minorKey : majorKey;
        }
        else
        {
            // Same notes, no clear winner: let the bass decide, leaning slightly towards minor.
            const double bassMinor = bass[(size_t) (minorKey % 12)], bassMajor = bass[(size_t) majorKey];
            const double lean = bassMinor * 1.15 - bassMajor;
            r.key = lean >= 0.0 ? minorKey : majorKey;
            r.alternative = r.key == minorKey ? majorKey : minorKey;
        }

        r.confidence = (float) std::clamp ((pairScore (bestPair) - nextBest) / 0.25, 0.0, 1.0);
        return r;
    }

private:
    static constexpr int frameSize = 8192, hopSize = 2048;
    static constexpr int ringSize = 1 << 16;
    static constexpr uint64_t ringMask = ringSize - 1;
    static constexpr double minSeconds = 4.0;       // before a key is shown
    static constexpr double halfLifeSeconds = 60.0;

    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    static void designLowPass (Biquad& b, double sampleRate, double fc, double q)
    {
        const double w0 = 2.0 * M_PI * std::min (fc, 0.45 * sampleRate) / sampleRate;
        const double alpha = std::sin (w0) / (2.0 * q), c = std::cos (w0), a0 = 1.0 + alpha;
        b.b0 = (1.0 - c) * 0.5 / a0; b.b1 = (1.0 - c) / a0; b.b2 = b.b0;
        b.a1 = -2.0 * c / a0; b.a2 = (1.0 - alpha) / a0;
    }

    void pushFrameSample (float x)
    {
        frame[(size_t) framePos] = x;
        framePos = (framePos + 1) % frameSize;
        filled = std::min (frameSize, filled + 1);
    }

    static void fft (std::vector<std::complex<double>>& a)
    {
        const size_t n = a.size();
        for (size_t i = 1, j = 0; i < n; ++i)
        {
            size_t bit = n >> 1;
            for (; j & bit; bit >>= 1) j ^= bit;
            j ^= bit;
            if (i < j) std::swap (a[i], a[j]);
        }
        for (size_t len = 2; len <= n; len <<= 1)
        {
            const double ang = -2.0 * M_PI / (double) len;
            const std::complex<double> wl (std::cos (ang), std::sin (ang));
            for (size_t i = 0; i < n; i += len)
            {
                std::complex<double> w (1.0);
                for (size_t k = 0; k < len / 2; ++k)
                {
                    const auto u = a[i + k], v = a[i + k + len / 2] * w;
                    a[i + k] = u + v;
                    a[i + k + len / 2] = u - v;
                    w *= wl;
                }
            }
        }
    }

    bool analyseFrame()
    {
        if (window.empty())
        {
            window.resize ((size_t) frameSize);
            for (int i = 0; i < frameSize; ++i)
                window[(size_t) i] = 0.5 - 0.5 * std::cos (2.0 * M_PI * i / frameSize);
            spectrum.resize ((size_t) frameSize);
            mags.resize ((size_t) frameSize / 2);
        }

        double energy = 0.0;
        for (int i = 0; i < frameSize; ++i)
        {
            const double x = frame[(size_t) ((framePos + i) % frameSize)];
            energy += x * x;
            spectrum[(size_t) i] = x * window[(size_t) i];
        }
        if (energy / frameSize < 1.0e-8)    // silence: nothing to learn
            return false;

        fft (spectrum);
        const double rate = analysisRate.load();
        const double binHz = rate / frameSize;
        const int lo = std::max (2, (int) (50.0 / binHz)), hi = std::min (frameSize / 2 - 2, (int) (3500.0 / binHz));
        double maxMag = 0.0;
        for (int k = lo - 1; k <= hi + 1; ++k)
        {
            mags[(size_t) k] = std::abs (spectrum[(size_t) k]);
            maxMag = std::max (maxMag, mags[(size_t) k]);
        }
        if (maxMag <= 0.0) return false;

        // ---- spectral peaks -> pitches
        peaks.clear();
        const double threshold = maxMag * 0.03; // -30 dB
        for (int k = lo; k <= hi; ++k)
        {
            const double m = mags[(size_t) k];
            if (m < threshold || m <= mags[(size_t) k - 1] || m < mags[(size_t) k + 1])
                continue;
            // Quadratic interpolation on log magnitude for the true peak frequency.
            const double a = std::log (mags[(size_t) k - 1] + 1e-12), b = std::log (m + 1e-12), c = std::log (mags[(size_t) k + 1] + 1e-12);
            const double denom = a - 2.0 * b + c;
            const double offset = denom < 0.0 ? 0.5 * (a - c) / denom : 0.0;
            const double f = (k + offset) * binHz;
            const double weight = std::sqrt (m / maxMag);
            peaks.push_back ({ 69.0 + 12.0 * std::log2 (f / 440.0), weight, f < 180.0 });

            const double dev = 2.0 * M_PI * (peaks.back().midi - std::round (peaks.back().midi));
            tuning[0] += weight * std::cos (dev);
            tuning[1] += weight * std::sin (dev);
        }
        if (peaks.empty()) return false;

        // Overall tuning of the song in semitones, e.g. +0.3 for a track tuned to 448 Hz.
        const double tuningOffset = std::atan2 (tuning[1], tuning[0]) / (2.0 * M_PI);

        std::array<double, 12> frameChroma {}, frameBass {};
        double total = 0.0, bassTotal = 0.0;
        for (auto& p : peaks)
        {
            const double m = p.midi - tuningOffset;
            const double nearest = std::round (m);
            const double closeness = std::pow (std::cos (M_PI * (m - nearest)), 2.0);
            const int pc = (((int) nearest % 12) + 12) % 12;
            frameChroma[(size_t) pc] += p.weight * closeness;
            total += p.weight * closeness;
            if (p.bass)
            {
                frameBass[(size_t) pc] += p.weight * closeness;
                bassTotal += p.weight * closeness;
            }
        }
        if (total <= 0.0) return false;

        // ---- long-term profile (every audible frame counts the same)
        const double hopSeconds = hopSize / rate;
        const double decay = std::pow (0.5, hopSeconds / halfLifeSeconds);
        for (int i = 0; i < 12; ++i)
        {
            chroma[(size_t) i] = chroma[(size_t) i] * decay + frameChroma[(size_t) i] / total;
            bassChroma[(size_t) i] = bassChroma[(size_t) i] * decay + (bassTotal > 0.0 ? frameBass[(size_t) i] / bassTotal : 0.0);
        }
        evidence = evidence * decay + hopSeconds;
        tuning[0] *= decay; tuning[1] *= decay;
        return true;
    }

    void publishResult()
    {
        Result r;
        if (evidence >= minSeconds)
            r = decide (chroma, bassChroma);
        r.seconds = (float) evidence;

        resultKey = r.key;
        resultAlternative = r.alternative;
        resultConfidence = r.confidence;
        resultSeconds = r.seconds;
    }

    void saveState()
    {
        State s {};
        for (int i = 0; i < 12; ++i)
        {
            s[(size_t) i] = (float) chroma[(size_t) i];
            s[(size_t) (12 + i)] = (float) bassChroma[(size_t) i];
        }
        s[24] = (float) evidence;
        const std::lock_guard<std::mutex> l (stateLock);
        savedState = s;
    }

    void fromState (const State& s)
    {
        for (int i = 0; i < 12; ++i)
        {
            chroma[(size_t) i] = std::max (0.0f, s[(size_t) i]);
            bassChroma[(size_t) i] = std::max (0.0f, s[(size_t) (12 + i)]);
        }
        evidence = std::max (0.0f, s[24]);
    }

    // audio thread
    std::array<Biquad, 2> stages;
    int decimation = 4, decimationCounter = 0;
    std::array<float, ringSize> ring {};
    std::atomic<uint64_t> writeIndex { 0 };
    std::atomic<bool> prepared { false };
    std::atomic<double> analysisRate { 11025.0 };

    // analysis thread
    uint64_t readIndex = 0;
    std::array<float, frameSize> frame {};
    int framePos = 0, filled = 0;
    std::vector<double> window, mags;
    std::vector<std::complex<double>> spectrum;
    struct Peak { double midi, weight; bool bass; };
    std::vector<Peak> peaks;
    std::array<double, 12> chroma {}, bassChroma {};
    std::array<double, 2> tuning {};
    double evidence = 0.0;

    // results
    std::atomic<int> resultKey { -1 }, resultAlternative { -1 };
    std::atomic<float> resultConfidence { 0.0f }, resultSeconds { 0.0f };
    std::atomic<bool> restartRequested { false };

    // session state
    mutable std::mutex stateLock;
    State savedState {}, pendingState {};
    bool hasPendingState = false;
};
