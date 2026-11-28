// DIAMOND KING CORBA: AUTO TUNE - real-time vocal pitch correction (plain C++17, no JUCE).
// YIN pitch tracking + pitch-synchronous overlap-add, which keeps the voice's formants.
#pragma once
#include <array>
#include <vector>

namespace cobra
{
struct Settings
{
    int   key = 0;               // 0..11 = C..B
    int   scale = 0;             // index into scaleNames()
    float retuneMs = 0.0f;       // 0 = instant "hard tune"
    float humanize = 0.0f;       // 0..1, relaxes correction on held notes
    float amount = 1.0f;         // 0..1
    float transpose = 0.0f;      // semitones
    float formant = 0.0f;        // semitones
};

constexpr int numScales = 5;
const char* const* scaleNames();
bool noteAllowed (int midiNote, int key, int scale);

class Tuner
{
public:
    // lowestHz sets the longest pitch period handled, and therefore the latency
    void prepare (double sampleRate, double lowestHz);
    void reset();
    int  latencySamples() const { return latency; }
    void process (const float* input, float* output, int numSamples, const Settings&);

    float detectedMidi() const { return shownDetected; }   // below 0 when unvoiced
    float targetMidi() const   { return shownTarget; }     // below 0 when unvoiced

private:
    struct Mark { long long position; float period; bool voiced; };

    void detect (const Settings&);
    void placeAnalysisMarks();
    void placeGrains (const Settings&);
    float in (long long i) const { return i < 0 ? 0.0f : input[(size_t) (i & mask)]; }

    double rate = 44100.0;
    int minPeriod = 44, maxPeriod = 490, latency = 1274, hop = 128, decimation = 4;
    long long mask = 0, now = 0;
    std::vector<float> input, wet, weight, frame, diff;

    std::array<Mark, 512> marks {};
    long long markCount = 0;
    double nextGrain = 0.0;

    // latest pitch estimate and correction state
    float period = 0.0f, correction = 0.0f, ratio = 1.0f;
    bool voiced = false;
    int heldNote = -1, noteAge = 0, sinceHop = 0;
    float shownDetected = -1.0f, shownTarget = -1.0f;
};
}
