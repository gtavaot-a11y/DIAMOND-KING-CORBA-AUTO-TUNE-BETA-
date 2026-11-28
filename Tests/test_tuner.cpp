// Sings synthetic off-key notes into the tuner and measures what comes out.
#include "../Source/Tuner.h"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdint>
#include <vector>

static const double twoPi = 6.283185307179586;
static double toHz (double midi) { return 440.0 * std::pow (2.0, (midi - 69.0) / 12.0); }

// glottal-like harmonics shaped by two vowel resonances
static std::vector<float> sing (double sr, double midi, double seconds, double vibrato = 0.0)
{
    std::vector<float> out ((size_t) (sr * seconds));
    double phase = 0.0;
    for (size_t n = 0; n < out.size(); ++n)
    {
        const double hz = toHz (midi + vibrato * std::sin (twoPi * 5.5 * n / sr));
        phase += twoPi * hz / sr;
        double v = 0.0;
        for (int h = 1; h * hz < 4500.0; ++h)
        {
            const double f = h * hz;
            const double gain = 1.0 / (1.0 + std::pow ((f - 700.0) / 130.0, 2)) + 0.5 / (1.0 + std::pow ((f - 1200.0) / 160.0, 2)) + 0.03;
            v += gain / std::sqrt ((double) h) * std::sin (h * phase);
        }
        out[n] = (float) (0.25 * v);
    }
    return out;
}

static double measureHz (const std::vector<float>& x, double sr, size_t from, size_t length, double guess)
{
    const int lo = (int) (sr / guess * 0.75), hi = (int) (sr / guess * 1.33) + 2;
    std::vector<double> d ((size_t) hi + 2, 0.0);
    int best = lo;
    for (int lag = lo - 1; lag <= hi; ++lag)
    {
        for (size_t i = from; i < from + length; ++i) { const double e = x[i] - x[i + (size_t) lag]; d[(size_t) lag] += e * e; }
        if (lag >= lo && lag < hi && d[(size_t) lag] < d[(size_t) best]) best = lag;
    }
    const double a = d[(size_t) best - 1], b = d[(size_t) best], c = d[(size_t) best + 1];
    return sr / (best + 0.5 * (a - c) / (a - 2 * b + c + 1e-20));
}

static double magnitudeAt (const std::vector<float>& x, double sr, size_t from, size_t length, double hz)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < length; ++i)
    {
        const double w = 0.5 - 0.5 * std::cos (twoPi * i / length);
        re += w * x[from + i] * std::cos (twoPi * hz * i / sr);
        im += w * x[from + i] * std::sin (twoPi * hz * i / sr);
    }
    return std::sqrt (re * re + im * im);
}

static std::vector<float> run (cobra::Tuner& t, const std::vector<float>& x, const cobra::Settings& s, int block)
{
    std::vector<float> y (x.size());
    for (size_t i = 0; i < x.size(); i += (size_t) block)
        t.process (x.data() + i, y.data() + i, (int) std::min ((size_t) block, x.size() - i), s);
    return y;
}

static double rms (const std::vector<float>& x, size_t a, size_t b)
{
    double s = 0; for (size_t i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (b - a));
}

int main()
{
    int failures = 0;
    auto check = [&failures] (bool ok, const char* what) { if (! ok) { ++failures; std::printf ("FAIL %s\n", what); } };

    // 1. off-key notes are pulled onto the scale
    double worst = 0, worstLevel = 0;
    int notes = 0;
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double lowest : { 70.0, 90.0, 130.0 })
            for (int note : { 48, 52, 57, 60, 64, 67, 71, 74, 79 })
                for (double off : { -0.38, 0.31 })
                {
                    if (toHz (note + off) < lowest * 1.1) continue;
                    cobra::Tuner t; t.prepare (sr, lowest);
                    cobra::Settings s; s.key = 0; s.scale = 0;
                    const auto x = sing (sr, note + off, 1.0);
                    const auto y = run (t, x, s, 256);
                    const double hz = measureHz (y, sr, y.size() / 2, (size_t) (sr * 0.1), toHz (note));
                    const double cents = 1200.0 * std::log2 (hz / toHz (note));
                    const double level = 20 * std::log10 (rms (y, y.size() / 2, y.size()) / rms (x, x.size() / 2, x.size()));
                    if (std::abs (cents) > 12) std::printf ("  note %d%+.2f sr %.0f low %.0f -> %.1f cents\n", note, off, sr, lowest, cents);
                    worst = std::max (worst, std::abs (cents));
                    worstLevel = std::max (worstLevel, std::abs (level));
                    ++notes;
                }
    std::printf ("tuning: %d notes, worst error %.1f cents, worst level change %.1f dB\n", notes, worst, worstLevel);
    check (worst < 12.0, "tuning accuracy");
    check (worstLevel < 4.0, "level");

    // 2. vibrato is flattened by hard tune and kept by amount = 0
    {
        const double sr = 48000;
        cobra::Tuner t; t.prepare (sr, 90);
        cobra::Settings s; s.scale = 4;
        const auto x = sing (sr, 60.0, 2.0, 0.35);
        auto spread = [&] (const std::vector<float>& y)
        {
            double lo = 1e9, hi = -1e9;
            for (size_t p = 48000; p < 80000; p += 1200)
            {
                const double c = 1200 * std::log2 (measureHz (y, sr, p, 1200, toHz (60)) / toHz (60));
                lo = std::min (lo, c); hi = std::max (hi, c);
            }
            return hi - lo;
        };
        const double hard = spread (run (t, x, s, 128));
        t.reset(); s.amount = 0.0f;
        const double off = spread (run (t, x, s, 128));
        std::printf ("vibrato spread: input-like %.0f cents, hard tune %.0f cents\n", off, hard);
        check (hard < off * 0.4, "hard tune flattens vibrato");
    }

    // 3. transpose moves pitch, formants stay put; formant control moves them
    {
        const double sr = 48000;
        cobra::Tuner t; t.prepare (sr, 90);
        cobra::Settings s; s.scale = 4; s.transpose = 5.0f;
        const auto x = sing (sr, 52.0, 1.0);
        auto y = run (t, x, s, 512);
        const double hz = measureHz (y, sr, 24000, 4800, toHz (57));
        check (std::abs (1200 * std::log2 (hz / toHz (57))) < 15, "transpose");
        auto centroid = [&] (const std::vector<float>& v, double f0)
        {
            double a = 0, b = 0;
            for (int h = 1; h * f0 < 2500; ++h) { const double m = magnitudeAt (v, sr, 24000, 9600, h * f0); a += m * h * f0; b += m; }
            return a / b;
        };
        const double before = centroid (x, toHz (52)), after = centroid (y, toHz (57));
        t.reset(); s.transpose = 0; s.formant = 5.0f;
        y = run (t, x, s, 512);
        const double raised = centroid (y, toHz (52));
        std::printf ("formant centre: input %.0f Hz, transposed %.0f Hz, formant +5 %.0f Hz\n", before, after, raised);
        check (std::abs (after / before - 1) < 0.15, "formants preserved");
        check (raised > before * 1.12, "formant control");
    }

    // 4. noise and silence, block-size independence, bad input
    {
        const double sr = 44100;
        cobra::Tuner t; t.prepare (sr, 90);
        cobra::Settings s;
        std::vector<float> noise (44100);
        uint32_t r = 1;
        for (auto& v : noise) { r ^= r << 13; r ^= r >> 17; r ^= r << 5; v = (float) (r / 4294967296.0 - 0.5) * 0.2f; }
        const auto y = run (t, noise, s, 333);
        double err = 0, ref = 0;
        for (size_t i = 8000; i < 40000; ++i)
        {
            const double d = y[i + (size_t) t.latencySamples()] - noise[i];
            err += d * d; ref += (double) noise[i] * noise[i];
        }
        std::printf ("unvoiced passthrough error: %.1f dB\n", 10 * std::log10 (err / ref + 1e-12));
        check (err / ref < 0.1, "unvoiced passthrough");

        t.reset();
        const auto silent = run (t, std::vector<float> (20000, 0.0f), s, 64);
        check (rms (silent, 0, silent.size()) == 0.0, "silence");

        const auto x = sing (sr, 61.4, 1.0);
        t.reset(); const auto a = run (t, x, s, 1);
        t.reset(); const auto b = run (t, x, s, 4096);
        check (a == b, "block size independence");

        auto bad = x; bad[100] = NAN; bad[200] = INFINITY;
        for (int i = 20000; i < 30000; ++i) bad[(size_t) i] = noise[(size_t) i] * 8;
        s.transpose = -12; s.formant = -12;
        t.reset(); const auto z = run (t, bad, s, 100);
        check (std::all_of (z.begin(), z.end(), [] (float v) { return std::isfinite (v) && std::abs (v) < 4; }), "stays finite");
    }

    // 5. speed
    {
        const double sr = 48000;
        cobra::Tuner t; t.prepare (sr, 70);
        const auto x = sing (sr, 50.3, 20.0);
        const auto start = std::chrono::steady_clock::now();
        run (t, x, {}, 256);
        const double taken = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
        std::printf ("speed: %.1f%% of one core; latency %.1f ms\n", taken / 20.0 * 100, t.latencySamples() / sr * 1000);
    }
    std::printf (failures == 0 ? "ALL PASSED\n" : "%d FAILURES\n", failures);
    return failures == 0 ? 0 : 1;
}
