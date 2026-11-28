#include "Tuner.h"
#include <algorithm>
#include <cmath>

namespace cobra
{
const char* const* scaleNames()
{
    static const char* const names[] = { "Major", "Minor", "Harmonic Minor", "Minor Pentatonic", "Chromatic" };
    return names;
}

bool noteAllowed (int midiNote, int key, int scale)
{
    static const int masks[numScales] = {
        0b101010110101,   // major             0 2 4 5 7 9 11   (bit n = n semitones above the key)
        0b010110101101,   // minor             0 2 3 5 7 8 10
        0b100110101101,   // harmonic minor    0 2 3 5 7 8 11
        0b010010101001,   // minor pentatonic  0 3 5 7 10
        0b111111111111 };
    const int step = (((midiNote - key) % 12) + 12) % 12;
    return (masks[std::clamp (scale, 0, numScales - 1)] >> step) & 1;
}

void Tuner::prepare (double sampleRate, double lowestHz)
{
    rate = sampleRate > 0 ? sampleRate : 44100.0;
    maxPeriod = (int) std::ceil (rate / std::clamp (lowestHz, 50.0, 200.0));
    minPeriod = (int) (rate / 1100.0);
    latency = (int) (2.7 * maxPeriod);
    decimation = std::max (1, (int) (rate / 11000.0));
    hop = std::max (32, (int) (rate * 0.003));

    size_t size = 1;
    while (size < (size_t) latency * 4 + 16384) size <<= 1;
    mask = (long long) size - 1;
    input.assign (size, 0.0f);
    wet.assign (size, 0.0f);
    weight.assign (size, 0.0f);
    frame.assign ((size_t) (2 * maxPeriod / decimation + 4), 0.0f);
    diff.assign ((size_t) (maxPeriod / decimation + 4), 0.0f);
    reset();
}

void Tuner::reset()
{
    std::fill (input.begin(), input.end(), 0.0f);
    std::fill (wet.begin(), wet.end(), 0.0f);
    std::fill (weight.begin(), weight.end(), 0.0f);
    now = markCount = 0;
    nextGrain = 0.0;
    period = correction = 0.0f;
    ratio = 1.0f;
    voiced = false;
    heldNote = -1;
    noteAge = sinceHop = 0;
    shownDetected = shownTarget = -1.0f;
}

void Tuner::process (const float* source, float* dest, int numSamples, const Settings& s)
{
    for (int i = 0; i < numSamples; ++i)
    {
        const float x = std::isfinite (source[i]) ? source[i] : 0.0f;
        input[(size_t) (now & mask)] = x;
        ++now;
        if (++sinceHop >= hop)
        {
            sinceHop = 0;
            detect (s);
            placeAnalysisMarks();
            placeGrains (s);
        }
        const long long out = now - 1 - latency;
        float y = 0.0f;
        if (out >= 0)
        {
            const auto k = (size_t) (out & mask);
            y = wet[k] / std::max (1.0f, weight[k]);
            wet[k] = weight[k] = 0.0f;
        }
        dest[i] = y;
    }
}

// YIN on a down-sampled copy, then refined at the full sample rate
void Tuner::detect (const Settings& s)
{
    const int window = maxPeriod / decimation, lags = window;
    const long long start = now - 2LL * maxPeriod;
    if (start < 0) return;

    double energy = 0.0;
    for (int i = 0; i < window + lags; ++i)
    {
        float sum = 0.0f;
        for (int d = 0; d < decimation; ++d) sum += in (start + (long long) i * decimation + d);
        frame[(size_t) i] = sum / (float) decimation;
        energy += (double) frame[(size_t) i] * frame[(size_t) i];
    }

    int best = -1;
    float clarity = 1.0f;
    if (std::sqrt (energy / (window + lags)) > 0.004)
    {
        const int low = std::max (2, minPeriod / decimation);
        float running = 0.0f;
        diff[0] = 1.0f;
        for (int lag = 1; lag < lags; ++lag)
        {
            float sum = 0.0f;
            for (int i = 0; i < window; ++i)
            {
                const float d = frame[(size_t) i] - frame[(size_t) (i + lag)];
                sum += d * d;
            }
            running += sum;
            diff[(size_t) lag] = running > 0 ? sum * (float) lag / running : 1.0f;
        }
        for (int lag = low; lag < lags - 1; ++lag)
            if (diff[(size_t) lag] < 0.18f)
            {
                while (lag + 1 < lags - 1 && diff[(size_t) lag + 1] < diff[(size_t) lag]) ++lag;
                best = lag;
                clarity = diff[(size_t) lag];
                break;
            }
    }

    voiced = best > 0 && clarity < 0.18f;
    if (! voiced)
    {
        ratio = 1.0f;
        correction = 0.0f;
        heldNote = -1;
        noteAge = 0;
        shownDetected = shownTarget = -1.0f;
        return;
    }

    // refine the lag using the original samples
    const int centre = best * decimation, from = std::max (2, centre - decimation - 1), to = std::min (maxPeriod, centre + decimation + 1);
    auto difference = [&] (int lag)
    {
        double sum = 0.0;
        for (int i = 0; i < maxPeriod; ++i)
        {
            const double d = in (start + i) - in (start + i + lag);
            sum += d * d;
        }
        return sum;
    };
    int fine = from;
    double lowest = difference (from);
    for (int lag = from + 1; lag <= to; ++lag)
    {
        const double v = difference (lag);
        if (v < lowest) { lowest = v; fine = lag; }
    }
    const double a = difference (fine - 1), c = difference (fine + 1), curve = a - 2 * lowest + c;
    const double offset = curve > 0 ? std::clamp (0.5 * (a - c) / curve, -0.5, 0.5) : 0.0;
    period = (float) (fine + offset);

    const float midi = 69.0f + 12.0f * std::log2 ((float) rate / period / 440.0f);
    shownDetected = midi;

    // nearest note in the scale, with a little stickiness so it does not chatter between two notes
    int nearest = -1;
    for (int n = (int) std::floor (midi) - 4; n <= (int) std::ceil (midi) + 4; ++n)
        if (noteAllowed (n, s.key, s.scale) && (nearest < 0 || std::abs (midi - n) < std::abs (midi - nearest)))
            nearest = n;
    if (heldNote < 0 || ! noteAllowed (heldNote, s.key, s.scale)
        || std::abs (midi - nearest) + 0.2f < std::abs (midi - heldNote))
    {
        if (nearest != heldNote) noteAge = 0;
        heldNote = nearest;
    }
    ++noteAge;

    const float wanted = (float) heldNote - midi;
    const float seconds = (float) hop / (float) rate;
    // humanize: after the start of a note, correct more slowly
    const float settled = std::clamp (((float) noteAge * seconds - 0.12f) / 0.25f, 0.0f, 1.0f);
    const float timeMs = s.retuneMs + s.humanize * settled * 300.0f;
    const float follow = timeMs < 0.5f ? 1.0f : 1.0f - std::exp (-seconds * 1000.0f / timeMs);
    correction += (wanted - correction) * follow;

    const float total = correction * s.amount + s.transpose;
    ratio = std::clamp (std::pow (2.0f, total / 12.0f), 0.4f, 2.5f);
    shownTarget = (float) heldNote + s.transpose;
}

// One mark per pitch period, each lined up with the same point of the waveform as the one before
void Tuner::placeAnalysisMarks()
{
    const int unvoicedStep = std::max (32, (int) (rate * 0.005));
    for (;;)
    {
        const bool isVoiced = voiced;
        const int step = isVoiced ? (int) std::lround (period) : unvoicedStep;
        const long long previous = markCount > 0 ? marks[(size_t) ((markCount - 1) % 512)].position : 0;
        long long position = previous + step;
        const int search = isVoiced ? std::max (1, step / 6) : 0;
        if (position + search + step + 2 >= now) return;

        if (isVoiced && markCount > 0)
        {
            const bool follows = marks[(size_t) ((markCount - 1) % 512)].voiced;
            const int half = step / 2, stride = std::max (1, step / 96);
            double bestScore = -1.0e30;
            long long bestPosition = position;
            for (long long p = position - search; p <= position + search; ++p)
            {
                double score = 0.0;
                if (follows)
                {
                    double cross = 0.0, power = 1.0e-9;
                    for (int i = -half; i < half; i += stride)
                    {
                        cross += (double) in (p + i) * in (previous + i);
                        power += (double) in (p + i) * in (p + i);
                    }
                    score = cross / std::sqrt (power);
                }
                else score = std::abs (in (p));          // first voiced mark: start on a peak
                if (score > bestScore) { bestScore = score; bestPosition = p; }
            }
            position = bestPosition;
        }
        marks[(size_t) (markCount % 512)] = { position, isVoiced ? period : (float) unvoicedStep, isVoiced };
        ++markCount;
    }
}

// Re-spaces the pitch periods: closer together = higher, further apart = lower
void Tuner::placeGrains (const Settings& s)
{
    if (markCount < 2) return;
    const float formant = std::pow (2.0f, std::clamp (s.formant, -12.0f, 12.0f) / 12.0f);
    const long long newest = marks[(size_t) ((markCount - 1) % 512)].position;
    const long long limit = std::min (newest, now - latency + maxPeriod + maxPeriod / 4);

    while (nextGrain <= (double) limit)
    {
        // closest analysis mark to this output position
        const long long oldest = std::max (0LL, markCount - 512);
        long long index = markCount - 1;
        while (index > oldest && marks[(size_t) ((index - 1) % 512)].position >= (long long) nextGrain) --index;
        if (index > oldest
            && nextGrain - (double) marks[(size_t) ((index - 1) % 512)].position
               < (double) marks[(size_t) (index % 512)].position - nextGrain)
            --index;
        const Mark mark = marks[(size_t) (index % 512)];

        const double centre = mark.voiced ? nextGrain : (double) mark.position;
        const float formantHere = mark.voiced ? formant : 1.0f;
        const float half = mark.period;
        const int length = std::max (2, (int) (half / std::max (1.0f, formantHere)));
        const long long middle = (long long) std::floor (centre);
        const float shift = (float) (centre - (double) middle);

        for (int i = -length; i <= length; ++i)
        {
            const long long target = middle + i;
            if (target < 0 || target <= now - 1 - latency) continue;
            const float t = (float) i - shift;
            if (std::abs (t) >= (float) length) continue;
            const float w = 0.5f + 0.5f * std::cos (3.14159265f * t / (float) length);
            // reading faster or slower than normal moves the formants
            const double read = (double) mark.position + (double) t * formantHere;
            const long long r = (long long) std::floor (read);
            const float f = (float) (read - (double) r);
            const float sample = in (r) + f * (in (r + 1) - in (r));
            wet[(size_t) (target & mask)] += w * sample;
            weight[(size_t) (target & mask)] += w;
        }

        if (mark.voiced)
        {
            // space by the corrected period itself, taken from one estimate so the two always agree
            const double sung = voiced ? period : mark.period;
            nextGrain = centre + std::max (16.0, sung / ratio);
        }
        else
        {
            // unvoiced sound (breaths, "s", "t") passes straight through, one grain per mark
            nextGrain = index + 1 < markCount ? (double) marks[(size_t) ((index + 1) % 512)].position
                                              : centre + mark.period;
            if (nextGrain <= centre) nextGrain = centre + mark.period;
        }
    }
}
}
