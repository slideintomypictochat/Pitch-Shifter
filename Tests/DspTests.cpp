// Offline DSP tests: run without a DAW to check the pitch engines land on the right notes.
#include "DSP/GranularShifter.h"
#include "DSP/SpectralShifter.h"
#include "PitchMath.h"
#include "KeyMath.h"
#include "DSP/KeyDetector.h"
#include <cstdint>

#include <cstdio>
#include <cmath>
#include <vector>
#include <functional>

static constexpr double sr = 48000.0;
static int failures = 0;

static void check (bool ok, const char* what, double got, double expected)
{
    std::printf ("%s %-48s got %10.3f  expected %10.3f\n", ok ? "[PASS]" : "[FAIL]", what, got, expected);
    if (! ok) ++failures;
}

// Dominant frequency: Hann-windowed DFT magnitude peak, coarse-to-fine search.
static double measureFrequency (const std::vector<float>& x, size_t start, size_t end)
{
    const size_t n = end - start;
    auto magAt = [&] (double f)
    {
        double re = 0, im = 0;
        const double w = 2.0 * M_PI * f / sr;
        for (size_t i = 0; i < n; ++i)
        {
            const double win = 0.5 - 0.5 * std::cos (2.0 * M_PI * (double) i / (double) (n - 1));
            const double v = x[start + i] * win;
            re += v * std::cos (w * (double) i);
            im -= v * std::sin (w * (double) i);
        }
        return re * re + im * im;
    };

    double best = 50, step = 2.0, lo = 50, hi = 2000;
    for (int pass = 0; pass < 4; ++pass)
    {
        double bestMag = -1;
        for (double f = lo; f <= hi; f += step)
        {
            const double m = magAt (f);
            if (m > bestMag) { bestMag = m; best = f; }
        }
        lo = best - step; hi = best + step; step /= 10.0;
    }
    return best;
}

using Engine = std::function<void (float* const*, int, const float*)>; // io, n, semitones

static std::vector<float> render (Engine engine, double inFreq, int total,
                                  std::function<float (int)> pitchAt)
{
    std::vector<float> L ((size_t) total), R ((size_t) total), pitch (512);
    for (int i = 0; i < total; ++i)
        L[(size_t) i] = R[(size_t) i] = 0.5f * (float) std::sin (2.0 * M_PI * inFreq * i / sr);

    for (int start = 0; start < total; start += 512)
    {
        const int n = std::min (512, total - start);
        for (int i = 0; i < n; ++i)
            pitch[(size_t) i] = pitchAt (start + i);
        float* io[2] = { L.data() + start, R.data() + start };
        engine (io, n, pitch.data());
    }
    return L;
}

static void testEngine (const char* name, Engine engine, int latency,
                        std::vector<double> shifts = { -12.0, -7.0, 0.0, 5.0, 12.0, -24.0 })
{
    const int total = (int) (sr * 2.0);
    char label[128];

    for (double st : shifts)
    {
        auto out = render (engine, 440.0, total, [st] (int) { return (float) st; });
        const double f = measureFrequency (out, (size_t) (sr * 0.5) + (size_t) latency, (size_t) total);
        const double expected = 440.0 * pitchmath::semitonesToRatio (st);
        std::snprintf (label, sizeof (label), "%s shift %+.0f st", name, st);
        check (std::abs (pitchmath::ratioToSemitones (f / expected)) < 0.03, label, f, expected); // within 3 cents
    }

    // Glide: 0 -> +12 st over the first second, then hold. Check the end of the glide and the
    // middle (should be about +6 st with a linear-in-semitones ramp).
    auto glideAt = [] (int i) { return (float) std::min (12.0, 12.0 * i / sr); };
    auto out = render (engine, 440.0, total, glideAt);
    const double fEnd = measureFrequency (out, (size_t) (sr * 1.4) + (size_t) latency, (size_t) total);
    std::snprintf (label, sizeof (label), "%s glide end (+12 st)", name);
    check (std::abs (pitchmath::ratioToSemitones (fEnd / 880.0)) < 0.03, label, fEnd, 880.0);

    const size_t mid = (size_t) (sr * 0.5) + (size_t) latency;
    const double fMid = measureFrequency (out, mid - 960, mid + 960);
    const double expMid = 440.0 * pitchmath::semitonesToRatio (6.0);
    std::snprintf (label, sizeof (label), "%s glide midpoint (~+6 st)", name);
    check (std::abs (fMid / expMid - 1.0) < 0.03, label, fMid, expMid);
}

// ---- key detection ------------------------------------------------------------------------
struct TestChord { int root; bool minor; };

/** A synthetic beat: pad chords, bass on the root, an arpeggio, kick and hats. */
static std::vector<float> makeSong (double rate, const std::vector<TestChord>& progression, double detuneCents)
{
    const int total = (int) (rate * 20.0);
    const double beat = 0.5, tune = std::pow (2.0, detuneCents / 1200.0);
    std::vector<float> x ((size_t) total);
    uint32_t noise = 12345;
    auto hz = [tune] (int midi) { return 440.0 * tune * std::pow (2.0, (midi - 69) / 12.0); };

    for (int i = 0; i < total; ++i)
    {
        const double t = i / rate;
        const auto& c = progression[(size_t) (t / (beat * 4)) % progression.size()];
        const int notes[3] = { c.root, c.root + (c.minor ? 3 : 4), c.root + 7 };
        double v = 0.0;
        for (int n : notes)
            for (int h = 1; h <= 6; ++h) v += 0.08 * std::sin (2 * M_PI * hz (n + 60) * h * t) / h;
        for (int h = 1; h <= 4; ++h) v += 0.25 * std::sin (2 * M_PI * hz (c.root + 36) * h * t) / (h * h);
        v += 0.06 * std::sin (2 * M_PI * hz (notes[(int) (t / 0.25) % 3] + 72) * t);
        const double tb = std::fmod (t, beat), th = std::fmod (t + beat / 2, beat);
        v += 0.6 * std::exp (-tb * 25) * std::sin (2 * M_PI * (45 + 60 * std::exp (-tb * 40)) * tb);
        noise = noise * 1664525u + 1013904223u;
        v += 0.05 * std::exp (-th * 60) * ((noise >> 8) / 8388608.0 - 1.0);
        x[(size_t) i] = (float) (0.3 * v);
    }
    return x;
}

static void testKeyDetection()
{
    struct Case { const char* name; std::vector<TestChord> chords; int key; bool clear; };
    const std::vector<Case> cases {
        { "A minor (Am Dm E Am)",   { { 9, true }, { 2, true }, { 4, false }, { 9, true } },  keymath::makeKey (9, true),  true },
        { "G minor (Gm Gm Eb D)",   { { 7, true }, { 7, true }, { 3, false }, { 2, false } }, keymath::makeKey (7, true),  true },
        { "C major (C C F G)",      { { 0, false }, { 0, false }, { 5, false }, { 7, false } }, keymath::makeKey (0, false), true },
        { "Ab major (Ab Db Eb Ab)", { { 8, false }, { 1, false }, { 3, false }, { 8, false } }, keymath::makeKey (8, false), true },
        // Same chords in a different order (these can only be told apart by ear):
        // the relative key must at least be offered.
        { "F minor (Fm Db Ab Eb)",  { { 5, true }, { 1, false }, { 8, false }, { 3, false } }, keymath::makeKey (5, true),  false },
        { "D major (D A Bm G)",     { { 2, false }, { 9, false }, { 11, true }, { 7, false } }, keymath::makeKey (2, false), false },
    };

    for (double rate : { 44100.0, 96000.0 })
        for (double detune : { 0.0, 40.0, -45.0 })
            for (const auto& c : cases)
            {
                const auto audio = makeSong (rate, c.chords, detune);
                KeyDetector d;
                d.prepare (rate);
                for (size_t i = 0; i < audio.size(); i += 512)
                {
                    const float* p = audio.data() + i;
                    d.push (&p, 1, (int) std::min<size_t> (512, audio.size() - i));
                    d.analyse();
                }
                const auto r = d.getResult();
                const bool ok = c.clear ? r.key == c.key
                                        : (r.key == c.key || r.alternative == c.key);
                char label[160];
                std::snprintf (label, sizeof (label), "Key %s at %.0f Hz, tuning %+.0f ct -> %s%s%s", c.name, rate, detune,
                               keymath::keyName (r.key).c_str(), r.alternative >= 0 ? " / " : "",
                               r.alternative >= 0 ? keymath::keyName (r.alternative).c_str() : "");
                check (ok, label, r.key, c.key);
            }

    // Silence never produces a key.
    KeyDetector d;
    d.prepare (48000.0);
    std::vector<float> silence (48000 * 6, 0.0f);
    const float* p = silence.data();
    d.push (&p, 1, (int) silence.size());
    d.analyse();
    check (d.getResult().key == -1, "Key detection ignores silence", d.getResult().key, -1);
}

int main()
{
    {
        GranularShifter g;
        g.prepare (sr, 2, 50.0);
        std::vector<float> ratios (512);
        testEngine ("Granular", [&] (float* const* io, int n, const float* st) {
            for (int i = 0; i < n; ++i) ratios[(size_t) i] = std::exp2 (st[i] / 12.0f);
            g.process (io, 2, n, ratios.data());
        }, g.getLatencySamples());

        // Unity pitch must be transparent: output == input delayed by the reported latency.
        g.reset();
        const int lat = g.getLatencySamples();
        std::vector<float> x (48000), y;
        for (size_t i = 0; i < x.size(); ++i) x[i] = (float) std::sin (0.031 * i) * 0.4f + (float) std::sin (0.0047 * i) * 0.3f;
        y = x;
        std::vector<float> ones (y.size(), 1.0f);
        float* io[2] = { y.data(), y.data() };
        GranularShifter mono; mono.prepare (sr, 1, 50.0);
        mono.process (io, 1, (int) y.size(), ones.data());
        double err = 0;
        for (size_t i = (size_t) lat + 4800; i < y.size(); ++i) err = std::max (err, (double) std::abs (y[i] - x[i - (size_t) lat]));
        check (err < 1.0e-4, "Granular unity is a pure delay (max error)", err, 0.0);
    }

    for (auto q : { SpectralShifter::Quality::High, SpectralShifter::Quality::Fast })
    {
        SpectralShifter s;
        s.prepare (sr, 2, q);
        s.setFormants (false, 0.0f);
        testEngine (q == SpectralShifter::Quality::High ? "Spectral HQ" : "Spectral Fast",
                    [&] (float* const* io, int n, const float* st) { s.process (io, 2, n, st); },
                    s.getLatencySamples());
        s.reset();
    }

    // Low-latency settings: shorter blocks, so test notes that suit them (440 Hz, within an octave).
    for (int level = 1; level <= 2; ++level)
    {
        for (auto q : { SpectralShifter::Quality::High, SpectralShifter::Quality::Fast })
        {
            SpectralShifter s;
            s.prepare (sr, 2, q, level);
            s.setFormants (false, 0.0f);
            char name[64];
            std::snprintf (name, sizeof (name), "%s (latency %s, %.0f ms)", q == SpectralShifter::Quality::High ? "Spectral HQ" : "Spectral Fast",
                           level == 1 ? "Low" : "Lowest", 1000.0 * s.getLatencySamples() / sr);
            testEngine (name, [&] (float* const* io, int n, const float* st) { s.process (io, 2, n, st); },
                        s.getLatencySamples(), { -12.0, -7.0, -2.0, 0.0, 3.0, 7.0, 12.0 });
        }

    }

    testKeyDetection();

    {
        // Formant preservation shouldn't change the fundamental.
        SpectralShifter s;
        s.prepare (sr, 2, SpectralShifter::Quality::High);
        s.setFormants (true, 0.0f);
        auto out = render ([&] (float* const* io, int n, const float* st) { s.process (io, 2, n, st); },
                           220.0, (int) sr * 2, [] (int) { return 7.0f; });
        const double f = measureFrequency (out, (size_t) sr, (size_t) sr * 2);
        const double expected = 220.0 * pitchmath::semitonesToRatio (7.0);
        check (std::abs (pitchmath::ratioToSemitones (f / expected)) < 0.05, "Spectral HQ + formants shift +7 st", f, expected);
    }

    check (pitchmath::findInterval (-12.0) >= 0 && pitchmath::intervals()[(size_t) pitchmath::findInterval (-12.0)].semitones == -12,
           "Interval lookup for -12", -12, -12);
    check (std::abs (pitchmath::ratioToSemitones (0.5) + 12.0) < 1e-9, "ratio 0.5 == -12 st", pitchmath::ratioToSemitones (0.5), -12);

    std::printf ("\n%s (%d failure%s)\n", failures == 0 ? "ALL TESTS PASSED" : "TESTS FAILED", failures, failures == 1 ? "" : "s");
    return failures == 0 ? 0 : 1;
}
