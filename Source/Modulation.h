// Glimt — LFOs and the modulation table (pure C++, no JUCE dependency)
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>

namespace glimt
{

// Tempo divisions for synced LFOs: one LFO cycle lasts this many quarter notes
inline constexpr int numDivisions = 11;
inline const char* const divisionNames[numDivisions] = { "4 bars", "2 bars", "1 bar", "1/2", "1/4", "1/8", "1/16",
                                                         "1/4 T", "1/8 T", "1/4 .", "1/8 ." };
inline constexpr double divisionBeats[numDivisions] = { 16.0, 8.0, 4.0, 2.0, 1.0, 0.5, 0.25,
                                                        2.0 / 3.0, 1.0 / 3.0, 1.5, 0.75 };

inline constexpr int numLfoShapes = 6;
inline const char* const lfoShapeNames[numLfoShapes] = { "Sine", "Triangle", "Saw", "Square", "Random", "Drift" };

struct LfoSettings
{
    int shape = 0;           // see lfoShapeNames
    bool sync = false;       // rate from the host tempo
    float rateHz = 1.0f;
    int division = 4;        // index into divisionBeats
    bool retrig = false;     // restart with every new note
};

class Lfo
{
public:
    // free running: move on by 'seconds'
    void advance (double seconds, const LfoSettings& s, double bpm) noexcept
    {
        const double hz = s.sync ? (bpm / 60.0) / divisionBeats[std::clamp (s.division, 0, numDivisions - 1)]
                                 : (double) s.rateHz;
        setPhase (phase + seconds * std::max (0.0, hz));
    }

    // synced to a playing host: the phase follows the song position, so it always lands on the beat
    void lockTo (double ppq, const LfoSettings& s) noexcept
    {
        const double beats = divisionBeats[std::clamp (s.division, 0, numDivisions - 1)];
        setPhase (std::floor (ppq / beats) + std::fmod (ppq, beats) / beats);
    }

    void restart() noexcept { cycle = -1; phase = 0.0; setPhase (0.0); }

    // -1..1
    float value (int shape) const noexcept
    {
        const double x = phase - std::floor (phase);
        switch (shape)
        {
            case 1:  return (float) (1.0 - 4.0 * std::abs (x - 0.5));             // triangle
            case 2:  return (float) (2.0 * x - 1.0);                                // saw (rising)
            case 3:  return x < 0.5 ? 1.0f : -1.0f;                                 // square
            case 4:  return held;                                                   // random: a new step each cycle
            case 5:  { const float t = (float) x;                                   // drift: smooth random
                       return prev + (next - prev) * (t * t * (3.0f - 2.0f * t)); }
            default: return (float) std::sin (6.283185307179586 * x);              // sine
        }
    }

private:
    void setPhase (double p) noexcept
    {
        phase = p;
        const auto c = (int64_t) std::floor (p);
        if (c != cycle)
        {
            cycle = c;
            prev = next;
            next = random();
            held = random();
        }
    }

    float random() noexcept
    {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float) (seed & 0xffffff) / 8388608.0f - 1.0f;
    }

    double phase = 0.0;
    int64_t cycle = -1;
    float prev = 0.0f, next = 0.0f, held = 0.0f;
    uint32_t seed = 0x2545f491u;
};

// One row of the modulation table: source -> target parameter, amount (-1..1 of the parameter's range).
// Written on the message thread, read on the audio thread.
struct ModRow
{
    std::atomic<int> source { -1 };   // 0..3 = LFO 1..4, 4 = modwheel, 5..7 = velocity / key / random, 8 = aftertouch; -1 = empty
    std::atomic<int> target { -1 };   // index into the processor's list of modulatable parameters
    std::atomic<float> amount { 0.0f };

    bool active() const noexcept { return source.load() >= 0 && target.load() >= 0; }
    void clear() noexcept { source = -1; target = -1; amount = 0.0f; }
};

inline constexpr int numLfos = 4;
inline constexpr int srcModwheel = numLfos;
// per-note sources: one value per note, taken when the key goes down
inline constexpr int srcVelocity = numLfos + 1;
inline constexpr int srcKey = numLfos + 2;
inline constexpr int srcRandom = numLfos + 3;
// added later, so it comes last: saved tables keep their source numbers
inline constexpr int srcAftertouch = numLfos + 4;   // channel pressure, like the modwheel
inline constexpr int numSources = numLfos + 5;
inline constexpr int maxModRows = 32;
inline const char* const sourceNames[numSources] = { "LFO 1", "LFO 2", "LFO 3", "LFO 4", "Modwheel",
                                                     "Velocity", "Key", "Random", "Aftertouch" };
// how the sources are listed in menus: the continuous ones first, then the per-note ones
inline constexpr int sourceMenuOrder[numSources] = { 0, 1, 2, 3, srcModwheel, srcAftertouch, srcVelocity, srcKey, srcRandom };
inline constexpr bool isNoteSource (int s) noexcept { return s >= srcVelocity && s <= srcRandom; }

} // namespace glimt
