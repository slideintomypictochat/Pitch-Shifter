// Offline DSP tests: run without a DAW to check the pitch engines land on the right notes.
#include "DSP/GranularShifter.h"
#include "DSP/SpectralShifter.h"
#include "PitchMath.h"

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

static void testEngine (const char* name, Engine engine, int latency)
{
    const int total = (int) (sr * 2.0);
    char label[128];

    for (double st : { -12.0, -7.0, 0.0, 5.0, 12.0, -24.0 })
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
