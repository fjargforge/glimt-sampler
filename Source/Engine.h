// Glimt — simple sampler engine (pure C++, no JUCE dependency)
#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>

namespace glimt
{

struct SampleData
{
    std::vector<float> left, right; // always both filled (mono is duplicated)
    double sampleRate = 44100.0;
    int length() const noexcept { return (int) left.size(); }
};

using SamplePtr = std::shared_ptr<const SampleData>;

struct EngineParams
{
    float start = 0.0f, end = 1.0f;          // 0..1 of the file
    bool loopOn = true, pingPong = false, reverse = false;
    float loopStart = 0.3f, loopEnd = 0.9f;  // 0..1 of the file
    float xfade = 0.3f;                      // 0..1 of the loop length
    float rootNote = 60.0f;                  // MIDI note (with cents) where the sample sounds as recorded
    float transpose = 0.0f;                  // semitones (with cents)
    float attack = 0.01f, decay = 0.3f, sustain = 1.0f, release = 1.0f;
    int filterType = 0;                      // 0 off, 1 low-pass, 2 high-pass
    float cutoff = 2000.0f, resonance = 0.707f;
    float gain = 1.0f;
    bool refTone = false;                    // reference tone at the played note, to tune the sample by ear
    int tuneSemis = 0;                       // whole-semitone part of Tune (the reference follows it)
    int refWave = 0;                         // 0 sine, 1 triangle, 2 saw, 3 square
    float refGain = 0.25f;

    // playing
    float bendRange = 2.0f;                  // semitones
    float velAmp = 1.0f;                     // 0..1 how much velocity changes the volume
    float velFilter = 0.0f;                  // 0..1 how much velocity scales the filter envelope

    // filter envelope (attack / decay), amount in octaves
    float fenvAmount = 0.0f, fenvAttack = 0.5f, fenvDecay = 2.0f;

    // motion
    float drift = 0.0f;                      // 0..1 slow random pitch / volume wander
    float driftSpeed = 0.2f;                 // Hz

    // unison
    int unison = 1;                          // 1..3 copies per note
    float detune = 10.0f;                    // cents between the outer copies
    float spread = 0.5f;                     // 0..1 stereo width

    // slot
    bool fixedPitch = false;                 // every key plays the sample at its own pitch (drums, acoustic hits)
    float pan = 0.0f;                        // -1..1

    // scan: an LFO moves the playback position back and forth around a point of the sample
    bool scan = false;
    float scanPos = 0.5f;                    // 0..1 of the whole sample, the centre (kept inside Start..End)
    float scanRandom = 0.0f;                 // 0..1 random centre per note
    float scanRange = 0.2f;                  // 0..1 how far the LFO moves from the centre (of the whole sample)
    float scanRate = 0.2f;                   // Hz
    int scanShape = 0;                       // 0 sine, 1 triangle, 2 random

    // grain mode
    float grainSize = 0.12f;                 // seconds
    float grainSpray = 0.01f;                // seconds: random offset of each grain around the LFO point (jitter)
    float grainPitch = 0.0f;                 // cents: random detune of each grain
    bool scanIntro = false;                  // play the sample normally from S, turn into grains at P
    float scanBlend = 0.5f;                  // seconds: how long the turn from playing into grains takes
};

//==============================================================================
// Modulation that is different for every note: Velocity, Key and Random (one value per note,
// taken when the key goes down). Each row says which field of EngineParams it moves and how
// a position 0..1 on the knob turns into that field's value (a small lookup table).
enum NoteSource { noteVelocity = 0, noteKey = 1, noteRandom = 2, numNoteSources = 3 };

struct NoteMod
{
    static constexpr int lutSize = 65;
    float EngineParams::* field = nullptr;
    float scale = 1.0f;                      // e.g. 0.01 when cents go into semitones
    bool whole = false;                      // whole numbers only (Tune in semitones)
    float base = 0.0f;                       // knob position 0..1 (with the LFOs already in)
    float amount[numNoteSources] {};         // in knob units, -1..1
    const float* lut = nullptr;              // lutSize values: knob position -> field value

    float valueAt (float n) const noexcept
    {
        const float x = std::clamp (n, 0.0f, 1.0f) * (float) (lutSize - 1);
        const int i = std::min ((int) x, lutSize - 2);
        const float y = lut[i] + (lut[i + 1] - lut[i]) * (x - (float) i);
        return whole ? std::round (y) : y;
    }
};

//==============================================================================
class Envelope
{
public:
    void setSampleRate (double sr) noexcept { sampleRate = (float) sr; }

    void setParams (float a, float d, float s, float r) noexcept
    {
        attack = a; decay = d; sustain = std::clamp (s, 0.0f, 1.0f); release = r;
        // exponential curves: -60 dB over the set time, like an analog envelope (no sudden end)
        decayCoef   = (float) std::exp (std::log (0.001) / std::max (1.0, (double) d * sampleRate));
        releaseCoef = (float) std::exp (std::log (0.001) / std::max (1.0, (double) r * sampleRate));
    }

    void noteOn() noexcept   { level = 0.0f; stage = Stage::attack; }
    void noteOff() noexcept
    {
        if (stage == Stage::idle) return;
        stage = Stage::release;
    }
    void reset() noexcept    { level = 0.0f; stage = Stage::idle; }
    bool isActive() const noexcept { return stage != Stage::idle; }
    bool isReleasing() const noexcept { return stage == Stage::release; }
    float getLevel() const noexcept { return level; }

    float next() noexcept
    {
        switch (stage)
        {
            case Stage::idle: return 0.0f;
            case Stage::attack:
                level += 1.0f / std::max (1.0f, attack * sampleRate);
                if (level >= 1.0f) { level = 1.0f; stage = Stage::decay; }
                break;
            case Stage::decay:
                level = sustain + (level - sustain) * decayCoef;
                if (level - sustain < 1.0e-4f) { level = sustain; stage = Stage::sustain; }
                break;
            case Stage::sustain:
                level = sustain;
                break;
            case Stage::release:
                level *= releaseCoef;
                if (level < 1.0e-4f) { level = 0.0f; stage = Stage::idle; } // below -80 dB
                break;
        }
        return level;
    }

private:
    enum class Stage { idle, attack, decay, sustain, release };
    Stage stage = Stage::idle;
    float sampleRate = 44100.0f, level = 0.0f;
    float decayCoef = 0.999f, releaseCoef = 0.9999f;
    float attack = 0.01f, decay = 0.3f, sustain = 1.0f, release = 1.0f;
};

//==============================================================================
// Attack / decay envelope for the filter (decay is exponential down to zero)
class ADEnvelope
{
public:
    void trigger() noexcept { level = 0.0f; stage = 1; }
    void reset() noexcept   { level = 0.0f; stage = 0; }

    float next (float attackSamples, float decayCoef) noexcept
    {
        if (stage == 1)
        {
            level += 1.0f / std::max (1.0f, attackSamples);
            if (level >= 1.0f) { level = 1.0f; stage = 2; }
        }
        else if (stage == 2)
        {
            level *= decayCoef;
            if (level < 1.0e-4f) { level = 0.0f; stage = 0; }
        }
        return level;
    }

private:
    float level = 0.0f;
    int stage = 0;
};

// Smooth random wander in -1..1 (new random target every cycle, S-curve between them)
struct SmoothRandom
{
    float a = 0.0f, b = 0.0f;
    double phase = 1.0;

    float next (double inc, uint32_t& seed) noexcept
    {
        phase += inc;
        if (phase >= 1.0)
        {
            phase -= std::floor (phase);
            a = b;
            b = randomBipolar (seed);
        }
        const float t = (float) phase;
        return a + (b - a) * (t * t * (3.0f - 2.0f * t));
    }

    void reset (uint32_t& seed) noexcept
    {
        a = randomBipolar (seed);
        b = randomBipolar (seed);
        phase = randomUnit (seed);
    }

    static float randomUnit (uint32_t& s) noexcept
    {
        s ^= s << 13; s ^= s >> 17; s ^= s << 5;
        return (float) (s & 0xffffff) / 16777216.0f;
    }
    static float randomBipolar (uint32_t& s) noexcept { return randomUnit (s) * 2.0f - 1.0f; }
};

//==============================================================================
class Engine
{
public:
    static constexpr int maxVoices = 16;
    static constexpr int maxUnison = 3;

    void prepare (double sr, int maxBlock = 2048)
    {
        hostRate = sr;
        bufL.assign ((size_t) std::max (64, maxBlock), 0.0f);
        bufR.assign ((size_t) std::max (64, maxBlock), 0.0f);
        for (auto& v : voices) { v.env.setSampleRate (sr); v.env.reset(); v.fenv.reset(); v.sample.reset(); }
        playPos.store (-1.0f);
    }

    // Message thread. Thread-safe hand-over to the audio thread.
    void setSample (SamplePtr s)
    {
        while (lock.test_and_set (std::memory_order_acquire)) {}
        pending = std::move (s);
        hasPending = true;
        lock.clear (std::memory_order_release);
    }

    // Audio thread, once at the top of every block.
    void beginBlock() noexcept
    {
        if (! lock.test_and_set (std::memory_order_acquire))
        {
            if (hasPending) { current = pending; pending.reset(); hasPending = false; }
            lock.clear (std::memory_order_release);
        }
    }

    void setPitchBend (float minus1to1) noexcept { bend = std::clamp (minus1to1, -1.0f, 1.0f); }
    void setModWheel (float zeroTo1) noexcept    { modWheel = std::clamp (zeroTo1, 0.0f, 1.0f); }

    // per-note modulation rows for this slot (set before render, audio thread)
    static constexpr int maxNoteMods = 32;
    void setNoteMods (const NoteMod* rows, int count) noexcept
    {
        numNoteMods = std::clamp (count, 0, maxNoteMods);
        for (int i = 0; i < numNoteMods; ++i) noteMods[i] = rows[i];
    }

    // the newest note's Velocity / Key / Random (0 when nothing plays), for drawing
    float getShownNoteSource (int src) const noexcept
    {
        return src >= 0 && src < numNoteSources ? shownNoteSrc[src].load (std::memory_order_relaxed) : 0.0f;
    }

    // what a note's sources are: velocity 0..1, key -1..1 (C1..C7 around C4), random -1..1
    static float keySource (int note) noexcept { return std::clamp ((float) (note - 60) / 36.0f, -1.0f, 1.0f); }

    // p is needed for random start / unison layout at the moment the note starts
    void noteOn (int note, float velocity, const EngineParams& p = EngineParams()) noexcept
    {
        if (current == nullptr || current->length() < 16) return;

        Voice* target = nullptr;
        for (auto& v : voices) if (! v.env.isActive()) { target = &v; break; }
        if (target == nullptr)
            for (auto& v : voices)   // oldest released voice
                if (! v.held && (target == nullptr || v.order < target->order)) target = &v;
        if (target == nullptr)
            for (auto& v : voices)   // oldest voice
                if (target == nullptr || v.order < target->order) target = &v;

        Voice& v = *target;
        v.sample = current;
        v.note = note;
        v.velocity = velocity;
        v.noteSrc[noteVelocity] = std::clamp (velocity, 0.0f, 1.0f);
        v.noteSrc[noteKey] = keySource (note);
        v.noteSrc[noteRandom] = SmoothRandom::randomBipolar (seed);
        v.held = true;
        v.sustained = false;
        v.order = ++orderCounter;
        v.refPhase = 0.0;
        v.ic1L = v.ic2L = v.ic1R = v.ic2R = 0.0f;
        v.smoothedCutoff = -1.0f;
        v.driftPitch.reset (seed);
        v.driftAmp.reset (seed);

        for (int k = 0; k < maxUnison; ++k)
        {
            v.pos[k] = 0.0;
            v.dir[k] = 1;
            v.ended[k] = false;

            // scan: copies start at different points of the LFO
            v.scanPhase[k] = (double) k / maxUnison + (p.scanRandom > 0.0f ? SmoothRandom::randomUnit (seed) : 0.0f);
            v.scanRnd[k].reset (seed);
            v.grainCountdown[k] = 0;
            v.introDone[k] = false;
            v.blendCount[k] = 0;
            v.blendFrom[k] = 0.0;
            for (auto& gr : v.grains[k]) gr.on = false;
        }
        v.scanCenterRnd = SmoothRandom::randomUnit (seed) - 0.5f;
        v.displayPos = v.pos[0];

        v.env.noteOn();
        v.fenv.trigger();
    }

    void noteOff (int note) noexcept
    {
        for (auto& v : voices)
        {
            if (v.held && v.note == note)
            {
                v.held = false;
                if (sustainDown) v.sustained = true;
                else v.env.noteOff();
            }
        }
    }

    void setSustainPedal (bool down) noexcept
    {
        sustainDown = down;
        if (! down)
            for (auto& v : voices)
                if (v.sustained) { v.sustained = false; v.env.noteOff(); }
    }

    // silence at once (the slot was muted and has faded out): no release tails
    void stopAll() noexcept
    {
        // the pedal stays as it physically is: later notes are still held by it
        for (auto& v : voices) { v.held = false; v.sustained = false; v.env.reset(); v.fenv.reset(); v.sample.reset(); }
        playPos.store (-1.0f, std::memory_order_relaxed);
    }

    void allNotesOff() noexcept
    {
        sustainDown = false;
        for (auto& v : voices) { v.held = false; v.sustained = false; v.env.noteOff(); }
    }

    // Adds this slot's sound (with its volume and pan) into outL / outR.
    void render (float* outL, float* outR, int numSamples, const EngineParams& p) noexcept
    {
        if (bufL.empty()) prepare (hostRate);
        const int chunkMax = (int) bufL.size();

        for (int done = 0; done < numSamples;)
        {
            const int n = std::min (chunkMax, numSamples - done);
            std::fill (bufL.begin(), bufL.begin() + n, 0.0f);
            std::fill (bufR.begin(), bufR.begin() + n, 0.0f);
            renderVoices (bufL.data(), bufR.data(), n, p);
            for (int i = 0; i < n; ++i) { outL[done + i] += bufL[(size_t) i]; outR[done + i] += bufR[(size_t) i]; }
            done += n;
        }
    }

    bool isPlaying() const noexcept
    {
        for (auto& v : voices) if (v.env.isActive() && v.sample != nullptr) return true;
        return false;
    }

private:
    void renderVoices (float* outL, float* outR, int numSamples, const EngineParams& p) noexcept
    {
        const Voice* newest = nullptr;

        for (auto& v : voices)
        {
            if (! v.env.isActive() || v.sample == nullptr) continue;
            const EngineParams& vp = numNoteMods > 0 ? paramsForVoice (v, p) : p;
            v.env.setParams (vp.attack, vp.decay, vp.sustain, vp.release);
            renderVoice (v, outL, outR, numSamples, vp);
            if (v.env.isActive() && v.sample != nullptr && (newest == nullptr || v.order > newest->order))
                newest = &v;
        }

        if (newest != nullptr)
        {
            const int N = newest->sample->length();
            const Region r = makeRegion (N, p);
            playPos.store ((float) (r.actual (newest->displayPos) / (double) (N - 1)), std::memory_order_relaxed);
            shownLevel.store (newest->env.getLevel(), std::memory_order_relaxed);
            shownSpeed.store (newest->lastSpeed, std::memory_order_relaxed);
            shownReleasing.store (newest->env.isReleasing(), std::memory_order_relaxed);
            for (int k = 0; k < numNoteSources; ++k) shownNoteSrc[k].store (newest->noteSrc[k], std::memory_order_relaxed);
        }
        else
        {
            for (auto& a : shownNoteSrc) a.store (0.0f, std::memory_order_relaxed);
            shownReleasing.store (false, std::memory_order_relaxed);
            playPos.store (-1.0f, std::memory_order_relaxed);
        }
    }

public:

    // -1 when nothing plays, else 0..1 position in the file.
    float getPlayPosition() const noexcept { return playPos.load (std::memory_order_relaxed); }
    // how far the newest voice's loop window has wandered (0..1 of the file), for drawing

    // the newest note, for drawing its release live
    struct Shown { bool releasing = false; float level = 0.0f, speed = 1.0f; };
    Shown getShown() const noexcept
    {
        return { shownReleasing.load (std::memory_order_relaxed), shownLevel.load (std::memory_order_relaxed),
                 shownSpeed.load (std::memory_order_relaxed) };
    }

    struct Region
    {
        int s0 = 0, e0 = 0;
        bool rev = false, loop = false;
        double lsL = 0, leL = 0; // loop in logical coordinates
        double length() const noexcept { return (double) (e0 - s0); }
        double actual (double L) const noexcept { return rev ? (double) e0 - L : (double) s0 + L; }
    };

    static Region makeRegion (int N, const EngineParams& p) noexcept
    {
        Region r;
        const double last = (double) (N - 1);
        int s0 = (int) (std::min (p.start, p.end) * last);
        int e0 = (int) (std::max (p.start, p.end) * last);
        if (e0 - s0 < 16) { s0 = std::clamp (s0, 0, std::max (0, N - 17)); e0 = std::min (N - 1, s0 + 16); }
        r.s0 = s0; r.e0 = e0; r.rev = p.reverse;

        int ls = (int) (std::min (p.loopStart, p.loopEnd) * last);
        int le = (int) (std::max (p.loopStart, p.loopEnd) * last);
        ls = std::clamp (ls, s0, e0);
        le = std::clamp (le, s0, e0);
        r.loop = p.loopOn && (le - ls) >= 32;

        if (! r.rev) { r.lsL = ls - s0; r.leL = le - s0; }
        else         { r.lsL = e0 - le; r.leL = e0 - ls; }
        return r;
    }

    // Loop crossfade. The end of the loop [leL - xf, leL) fades out while the material
    // just BEFORE the loop start fades in, so the jump back lands in the middle of the
    // sound that naturally leads into the loop start. If there is not enough material
    // before the loop start, the rest is taken from the start of the loop itself.
    struct XfadePlan
    {
        double xf = 0;    // crossfade length (logical samples)
        double pre = 0;   // part taken from before the loop start
        double sourceStart (double lsL) const noexcept { return lsL - pre; }      // where the fade-in material begins
        double jumpTo (double lsL) const noexcept      { return lsL - pre + xf; } // where playback continues after the seam
    };

    static XfadePlan planXfade (const Region& r, float xfadeParam, bool pingPong) noexcept
    {
        XfadePlan x;
        if (! r.loop || pingPong) return x;
        const double loopLen = r.leL - r.lsL;
        double xf = std::clamp ((double) xfadeParam, 0.0, 1.0) * loopLen;
        if (xf > r.lsL)                                   // not enough material before the loop
            xf = std::min (xf, 0.5 * (loopLen + r.lsL));  // keep the landing point outside the fade zone
        x.xf = xf;
        x.pre = std::min (xf, r.lsL);
        return x;
    }

    // smooth equal-power curves (zero slope at both ends, no sudden entry)
    static inline float fadeIn (float g) noexcept
    {
        g = std::clamp (g, 0.0f, 1.0f);
        const float sm = g * g * (3.0f - 2.0f * g);
        return std::sin (1.5707963f * sm);
    }
    static inline float fadeOut (float g) noexcept { return fadeIn (1.0f - g); }

private:
    struct Voice
    {
        SamplePtr sample;
        int note = -1;
        float velocity = 0.0f;
        double pos[maxUnison] {};   // logical positions: 0 = where playback starts, grows in playback direction
        int dir[maxUnison] { 1, 1, 1 };
        bool ended[maxUnison] {};
        bool held = false, sustained = false;
        double refPhase = 0.0;
        Envelope env;
        ADEnvelope fenv;
        SmoothRandom driftPitch, driftAmp;
        float ic1L = 0, ic2L = 0, ic1R = 0, ic2R = 0;
        float smoothedCutoff = -1.0f;
        float lastSpeed = 1.0f;                // playback speed vs the original (pitch ratio)
        uint64_t order = 0;

        // scan
        struct Grain { double pos = 0; int age = 0, len = 1; double rate = 1.0; float gl = 1, gr = 1; bool on = false; };
        static constexpr int maxGrains = 8;
        float scanCenterRnd = 0.0f;            // -0.5..0.5, this note's share of Random (times Random)
        float noteSrc[numNoteSources] {};      // Velocity, Key, Random of this note
        bool introDone[maxUnison] {};          // intro: has this copy reached P yet
        int blendCount[maxUnison] {};          // intro: samples since the slow-down began
        double blendFrom[maxUnison] {};        // intro: where the slow-down began
        double scanPhase[maxUnison] {};
        SmoothRandom scanRnd[maxUnison];
        Grain grains[maxUnison][maxGrains];
        int grainCountdown[maxUnison] {};
        double displayPos = 0.0;               // logical position shown as the playhead
    };

    static inline double reflect (double x, double lo, double hi) noexcept
    {
        const double span = hi - lo;
        if (span <= 0.0) return lo;
        double y = std::fmod (x - lo, 2.0 * span);
        if (y < 0.0) y += 2.0 * span;
        return lo + (y > span ? 2.0 * span - y : y);
    }

    static inline float lfoShape (int shape, double phase) noexcept
    {
        const double x = phase - std::floor (phase);
        if (shape == 1) return (float) (1.0 - 4.0 * std::abs (x - 0.5));   // triangle: constant speed, turns at the ends
        return (float) std::sin (6.283185307179586 * x);                    // sine
    }

    // Scan, one unison copy, one output sample: short overlapping grains start where the
    // LFO points (plus Spray) and play at the note's pitch (plus Pitch jitter).
    // During an intro blend (morph < 1) the grains are first taken right where the sample is
    // playing ('follow'), so at the start they sound exactly like it, then drift out to the scan.
    void scanStep (Voice& v, int u, const SampleData& s, const Region& rg, const EngineParams& p,
                   double incU, float& l, float& r, double follow = 0.0, float morph = 1.0f) noexcept
    {
        const double L = std::max (2.0, rg.length());
        // Position and Range are measured on the whole sample, so moving S or E doesn't squeeze them;
        // the scan stays inside Start..End. In reverse the logical position runs the other way.
        // The centre follows Position live (so LFOs move it on held notes too), plus this note's random share.
        const double last = (double) std::max (1, s.length() - 1);
        const double c = std::clamp ((double) p.scanPos + (double) v.scanCenterRnd * p.scanRandom, 0.0, 1.0) * last;
        const double centre = std::clamp (rg.rev ? (double) rg.e0 - c : c - (double) rg.s0, 0.0, L - 1.0);
        const double amp = std::clamp ((double) p.scanRange, 0.0, 1.0) * 0.5 * last;
        const double sr = hostRate;

        auto lfoNow = [&] (double phaseInc)
        {
            if (p.scanShape == 2) return v.scanRnd[u].next (phaseInc, seed);
            v.scanPhase[u] += phaseInc;
            if (v.scanPhase[u] > 1.0e6) v.scanPhase[u] -= std::floor (v.scanPhase[u]);
            return lfoShape (p.scanShape, v.scanPhase[u]);
        };

        double target = reflect (centre + amp * lfoNow ((double) p.scanRate / sr), 0.0, L - 1.0);
        if (morph < 1.0f)
        {
            const double from = std::clamp (follow, 0.0, L - 1.0);
            target = from + (target - from) * (double) morph;
        }
        if (u == 0) v.displayPos = target;

        // a new grain every quarter of a grain: four overlap
        int grainLen = std::clamp ((int) ((double) p.grainSize * sr), 64, (int) (2.0 * sr));
        if (morph < 1.0f)
        {
            // during the intro blend the grains start long (almost plain playback) and shrink
            // to Grain size, so the sound breaks up into grains gradually instead of all at once
            const double longLen = std::max ((double) grainLen, 0.6 * sr);
            grainLen = (int) (longLen * std::pow ((double) grainLen / longLen, (double) morph));
        }
        if (--v.grainCountdown[u] <= 0)
        {
            v.grainCountdown[u] = std::max (16, grainLen / 4);
            for (auto& gr : v.grains[u])
            {
                if (gr.on) continue;
                const double spray = (double) SmoothRandom::randomBipolar (seed) * p.grainSpray * morph * s.sampleRate;
                const double rate = std::pow (2.0, (double) SmoothRandom::randomBipolar (seed) * p.grainPitch * morph / 1200.0);
                gr.pos = reflect (target + spray, 0.0, L - 1.0);
                gr.age = 0;
                gr.len = grainLen;
                gr.rate = rate;
                gr.on = true;
                break;
            }
        }

        l = r = 0.0f;
        for (auto& gr : v.grains[u])
        {
            if (! gr.on) continue;
            const float w = 0.5f - 0.5f * std::cos (6.2831853f * (float) gr.age / (float) gr.len);
            float sl, sr2;
            readAt (s, rg.actual (gr.pos), sl, sr2);
            l += sl * w * gr.gl;
            r += sr2 * w * gr.gr;
            gr.pos += incU * gr.rate;
            if (++gr.age >= gr.len || gr.pos >= L - 1.0 || gr.pos < 0.0) gr.on = false;
        }
        l *= 0.5f; r *= 0.5f; // four overlapping Hann windows add up to 2
    }

    // band-limited enough for tuning by ear (polyBLEP on the jumps)
    static inline float polyBlep (double t, double dt) noexcept
    {
        if (t < dt)       { const double x = t / dt;         return (float) (x + x - x * x - 1.0); }
        if (t > 1.0 - dt) { const double x = (t - 1.0) / dt; return (float) (x * x + x + x + 1.0); }
        return 0.0f;
    }

    static inline float refOsc (int wave, double t, double dt) noexcept
    {
        switch (wave)
        {
            case 1:  return (float) (1.0 - 4.0 * std::abs (t - 0.5));                       // triangle
            case 2:  return (float) (2.0 * t - 1.0) - polyBlep (t, dt);                       // saw
            case 3:  return (t < 0.5 ? 1.0f : -1.0f) + polyBlep (t, dt)                       // square
                            - polyBlep (std::fmod (t + 0.5, 1.0), dt);
            default: return (float) std::sin (6.283185307179586 * t);                        // sine
        }
    }

    static inline float hermite (float y0, float y1, float y2, float y3, float f) noexcept
    {
        const float c1 = 0.5f * (y2 - y0);
        const float c2 = y0 - 2.5f * y1 + 2.0f * y2 - 0.5f * y3;
        const float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
        return ((c3 * f + c2) * f + c1) * f + y1;
    }

    static inline void readAt (const SampleData& s, double x, float& l, float& r) noexcept
    {
        const int N = s.length();
        const int i = (int) std::floor (x);
        const float f = (float) (x - i);
        const int i0 = std::clamp (i - 1, 0, N - 1), i1 = std::clamp (i, 0, N - 1),
                  i2 = std::clamp (i + 1, 0, N - 1), i3 = std::clamp (i + 2, 0, N - 1);
        const float* L = s.left.data();
        const float* R = s.right.data();
        l = hermite (L[i0], L[i1], L[i2], L[i3], f);
        r = hermite (R[i0], R[i1], R[i2], R[i3], f);
    }

    static inline float svf (float v0, float& ic1, float& ic2, float a1, float a2, float a3, float k, bool lp) noexcept
    {
        const float v3 = v0 - ic2;
        const float v1 = a1 * ic1 + a2 * v3;
        const float v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0f * v1 - ic1;
        ic2 = 2.0f * v2 - ic2;
        return lp ? v2 : v0 - k * v1 - v2;
    }

    // Loop geometry: this pass plays in 'cur', the crossfade brings in the start of 'next'
    // (the same loop; kept apart so the seam logic stays general).
    struct SubPlan
    {
        Region cur, next;
        double xf = 0, partnerStart = 0, jumpTo = 0;
    };

    static SubPlan makeSubPlan (int N, const EngineParams& p) noexcept
    {
        SubPlan sp;
        sp.cur = makeRegion (N, p);
        sp.next = sp.cur;
        if (! sp.cur.loop || ! sp.next.loop || p.pingPong) return sp;
        const auto xc = planXfade (sp.cur, p.xfade, false);
        const auto xn = planXfade (sp.next, p.xfade, false);
        sp.xf = std::min (xc.xf, xn.xf);
        sp.partnerStart = sp.next.lsL - std::min (sp.xf, sp.next.lsL);
        sp.jumpTo = sp.partnerStart + sp.xf;
        return sp;
    }

    // one unison copy: reads one sample and moves on. Returns 1 normally, 0 when a one-shot copy
    // has run out, 2 when it passed a loop seam / turning point (the caller then moves the window).
    static inline int step (const SampleData& s, const SubPlan& sp, bool pingPong,
                            double& pos, int& dir, double inc, float& l, float& r) noexcept
    {
        const Region& rg = sp.cur;
        int result = 1;

        if (rg.loop && ! pingPong)
        {
            if (pos >= rg.leL) return 2; // caller swaps windows and calls again

            readAt (s, rg.actual (pos), l, r);

            const double fadeFrom = rg.leL - sp.xf;
            if (sp.xf > 0.0 && pos > fadeFrom)
            {
                const float g = (float) ((pos - fadeFrom) / sp.xf);
                float l2, r2;
                readAt (s, sp.next.actual (sp.partnerStart + (pos - fadeFrom)), l2, r2);
                const float a = fadeOut (g), b = fadeIn (g);
                l = l * a + l2 * b;
                r = r * a + r2 * b;
            }
            pos += inc;
            return result;
        }

        if (rg.loop && pingPong)
        {
            readAt (s, rg.actual (pos), l, r);
            pos += inc * dir;
            // turn around without moving the position (always continuous, even if the window moved)
            if (dir > 0 && pos >= rg.leL)      { dir = -1; result = 2; }
            else if (dir < 0 && pos <= rg.lsL) { dir = 1;  result = 2; }
            pos = std::clamp (pos, 0.0, rg.length());
            return result;
        }

        if (pos >= rg.length()) { l = r = 0.0f; return 0; }
        readAt (s, rg.actual (pos), l, r);
        pos += inc;
        return result;
    }

    void renderVoice (Voice& v, float* outL, float* outR, int numSamples, const EngineParams& p) noexcept
    {
        const SampleData& s = *v.sample;
        const int N = s.length();
        const double sr = hostRate;

        const int uni = std::clamp (p.unison, 1, maxUnison);
        const SubPlan plan = makeSubPlan (N, p);
        const Region& rg = plan.cur;
        const Region scanRegion = makeRegion (N, p);
        // intro: from the start of playback (S, or E in reverse) up to P
        // P on the whole sample, as a position inside Start..End (see scanStep)
        const double pAbs = (double) p.scanPos * (double) std::max (1, N - 1);
        const double introP = std::clamp (scanRegion.rev ? (double) scanRegion.e0 - pAbs : pAbs - (double) scanRegion.s0,
                                          0.0, scanRegion.length());
        const int blendLen = std::max (1, (int) (std::max (0.005f, p.scanBlend) * hostRate));
        const bool oneShot = ! rg.loop && ! p.scan;

        static const float detunePos[maxUnison + 1][maxUnison] = { { 0, 0, 0 }, { 0, 0, 0 }, { -0.5f, 0.5f, 0 }, { -0.5f, 0.0f, 0.5f } };
        static const float panPos[maxUnison + 1][maxUnison]    = { { 0, 0, 0 }, { 0, 0, 0 }, { -1.0f, 1.0f, 0 }, { -1.0f, 0.0f, 1.0f } };
        // slot volume and pan are applied per voice, so they can differ from note to note
        const float uniNorm = 1.0f / std::sqrt ((float) uni);
        const float slotL = p.gain * std::min (1.0f, 1.0f - std::clamp (p.pan, -1.0f, 1.0f));
        const float slotR = p.gain * std::min (1.0f, 1.0f + std::clamp (p.pan, -1.0f, 1.0f));
        float panL[maxUnison], panR[maxUnison], detuneRatio[maxUnison];
        for (int k = 0; k < uni; ++k)
        {
            const float pan = panPos[uni][k] * std::clamp (p.spread, 0.0f, 1.0f);
            panL[k] = std::min (1.0f, 1.0f - pan) * uniNorm;
            panR[k] = std::min (1.0f, 1.0f + pan) * uniNorm;
            detuneRatio[k] = std::pow (2.0f, detunePos[uni][k] * p.detune / 1200.0f);
        }

        // Fixed: the sample keeps its own pitch on every key (Tune / Fine still apply)
        const double baseSemis = p.fixedPitch ? (double) p.transpose
                                              : (double) v.note - p.rootNote + p.transpose + bend * p.bendRange;
        const double refNote = p.fixedPitch ? (double) p.rootNote + p.tuneSemis : (double) v.note + p.tuneSemis + bend * p.bendRange;
        const double rateRatio = s.sampleRate / sr;
        const double driftInc = (double) p.driftSpeed / sr;

        const float velGain = 1.0f - p.velAmp + p.velAmp * v.velocity;
        const float fenvScale = p.fenvAmount * (1.0f - p.velFilter + p.velFilter * v.velocity);
        const float fenvAttackSamples = (float) (p.fenvAttack * sr);
        const float fenvDecayCoef = (float) std::exp (std::log (0.001) / std::max (1.0, (double) p.fenvDecay * sr));
        const bool filterOn = p.filterType != 0;
        const bool lowPass = p.filterType == 1;
        const float k = 1.0f / std::max (0.3f, p.resonance);
        const float cutoffCoef = 1.0f - (float) std::exp (-1.0 / (0.005 * sr));

        float a1 = 0, a2 = 0, a3 = 0;
        float driftCents = 0.0f, driftGain = 1.0f;
        double inc0 = 1.0;
        double refInc = 0.0;

        for (int i = 0; i < numSamples; ++i)
        {
            const float fenvLevel = v.fenv.next (fenvAttackSamples, fenvDecayCoef);

            // slow things are updated every 16 samples
            if ((i & 15) == 0)
            {
                const double chunk = driftInc * 16.0;
                const float dp = v.driftPitch.next (chunk, seed);
                const float da = v.driftAmp.next (chunk * 0.7, seed);
                driftCents = p.drift * 30.0f * dp;
                driftGain  = 1.0f + p.drift * 0.3f * da;
                inc0 = std::pow (2.0, (baseSemis + driftCents / 100.0) / 12.0) * rateRatio;
                v.lastSpeed = (float) (inc0 / rateRatio);
                refInc = 440.0 * std::pow (2.0, (refNote - 69.0) / 12.0) / sr;

                if (filterOn)
                {
                    const float octaves = fenvScale * fenvLevel; // the modwheel is now a source in the modulation table
                    const float target = std::clamp (p.cutoff * std::pow (2.0f, octaves), 20.0f, 0.45f * (float) sr);
                    if (v.smoothedCutoff < 0.0f) v.smoothedCutoff = target;
                    v.smoothedCutoff += (target - v.smoothedCutoff) * std::min (1.0f, cutoffCoef * 16.0f);
                    const float g = std::tan (3.14159265f * v.smoothedCutoff / (float) sr);
                    a1 = 1.0f / (1.0f + g * (g + k));
                    a2 = g * a1;
                    a3 = g * a2;
                }
            }

            // one-shot (also reversed): fade out with the Release time so that it ends exactly
            // where the sample runs out, never longer than half of what is played
            float endGain = 1.0f;
            if (oneShot)
            {
                const double left = (rg.length() - v.pos[0]) / (inc0 * detuneRatio[0]);
                if (left <= 0.0) { v.env.reset(); v.sample.reset(); return; }
                const double totalOut = rg.length() / (inc0 * detuneRatio[0]);
                const double endFade = std::max (64.0, std::min ((double) p.release * sr, 0.5 * totalOut));
                const float x = (float) std::min (1.0, left / endFade);
                endGain = x * x * (3.0f - 2.0f * x); // soft S-curve, lands on zero gently
            }

            const float envLevel = v.env.next();
            if (! v.env.isActive()) { v.sample.reset(); return; }

            float sumL = 0.0f, sumR = 0.0f;
            for (int u = 0; u < uni; ++u)
            {
                if (v.ended[u]) continue;
                float l = 0.0f, r = 0.0f;
                const double incU = inc0 * detuneRatio[u];
                if (p.scan)
                {
                    if (p.scanIntro && ! v.introDone[u])
                    {
                        // intro: the sample plays as recorded until it reaches P
                        // the slow-down starts early enough to come to rest exactly at P
                        const double brake = 0.5 * (inc0 * detuneRatio[u]) * blendLen;
                        if (v.pos[u] >= std::max (0.0, introP - brake))
                        {
                            v.introDone[u] = true;
                            v.blendCount[u] = 0;
                            v.blendFrom[u] = v.pos[u];
                        }
                        else
                        {
                            readAt (s, scanRegion.actual (v.pos[u]), l, r);
                            v.pos[u] += incU;
                            if (u == 0) v.displayPos = v.pos[0];
                        }
                    }

                    if (! p.scanIntro || v.introDone[u])
                    {
                        float gl = 0.0f, gr = 0.0f;
                        const bool blending = p.scanIntro && v.blendCount[u] < blendLen;
                        const float g = blending ? (float) v.blendCount[u] / (float) blendLen : 1.0f;
                        const float morph = g * g * (3.0f - 2.0f * g);
                        // where the grains are taken from while blending: it moves on like the sample,
                        // slows down evenly and stops at P (a "freeze"), so it never jumps or runs back
                        const double t = (double) v.blendCount[u];
                        const double follow = v.blendFrom[u] + incU * (t - t * t / (2.0 * blendLen));
                        scanStep (v, u, s, scanRegion, p, incU, gl, gr, follow, morph);

                        if (blending)
                        {
                            // Blend: the grains start as an exact copy of the playing sample and slowly
                            // wander off to the scan; meanwhile the sample itself fades out underneath.
                            // Both are the same sound at first, so a plain (not equal-power) fade keeps the level.
                            float il = 0.0f, ir = 0.0f;
                            if (v.pos[u] < scanRegion.length()) readAt (s, scanRegion.actual (v.pos[u]), il, ir);
                            v.pos[u] += incU;
                            ++v.blendCount[u];
                            l = il * (1.0f - morph) + gl * morph;
                            r = ir * (1.0f - morph) + gr * morph;
                        }
                        else
                        {
                            l = gl;
                            r = gr;
                        }
                    }

                    sumL += l * panL[u];
                    sumR += r * panR[u];
                    continue;
                }
                int res = step (s, plan, p.pingPong, v.pos[u], v.dir[u], incU, l, r);
                if (res == 2 && ! p.pingPong)
                {
                    // seam: continue right after the faded-in part
                    const double over = v.pos[u] - plan.cur.leL;
                    v.pos[u] = plan.jumpTo + over;
                    if (v.pos[u] >= plan.next.leL) v.pos[u] = plan.next.lsL;
                    res = step (s, plan, false, v.pos[u], v.dir[u], incU, l, r);
                }
                if (res == 0) { v.ended[u] = true; continue; }
                if (u == 0) v.displayPos = v.pos[0];
                sumL += l * panL[u];
                sumR += r * panR[u];
            }

            if (p.refTone)
            {
                const float ref = p.refGain * refOsc (p.refWave, v.refPhase, refInc);
                v.refPhase += refInc;
                if (v.refPhase >= 1.0) v.refPhase -= 1.0;
                sumL += ref; sumR += ref;
            }

            if (filterOn)
            {
                sumL = svf (sumL, v.ic1L, v.ic2L, a1, a2, a3, k, lowPass);
                sumR = svf (sumR, v.ic1R, v.ic2R, a1, a2, a3, k, lowPass);
            }

            const float g = envLevel * velGain * endGain * driftGain;
            outL[i] += sumL * g * slotL;
            outR[i] += sumR * g * slotR;
        }
    }

    // a copy of the slot's parameters with this note's Velocity / Key / Random rows added
    const EngineParams& paramsForVoice (const Voice& v, const EngineParams& p) noexcept
    {
        voiceParams = p;
        for (int i = 0; i < numNoteMods; ++i)
        {
            const auto& m = noteMods[i];
            if (m.field == nullptr || m.lut == nullptr) continue;
            float n = m.base;
            for (int k = 0; k < numNoteSources; ++k) n += m.amount[k] * v.noteSrc[k];
            voiceParams.*m.field += m.scale * (m.valueAt (n) - m.valueAt (m.base));
        }
        return voiceParams;
    }

    Voice voices[maxVoices];
    NoteMod noteMods[maxNoteMods];
    int numNoteMods = 0;
    EngineParams voiceParams;
    std::atomic<float> shownNoteSrc[numNoteSources] {};
    SamplePtr current, pending;
    bool hasPending = false;
    std::atomic_flag lock = ATOMIC_FLAG_INIT;
    double hostRate = 44100.0;
    uint64_t orderCounter = 0;
    bool sustainDown = false;
    float bend = 0.0f, modWheel = 0.0f;
    uint32_t seed = 0x9e3779b9u;
    std::atomic<float> playPos { -1.0f };
    std::atomic<float> shownLevel { 0.0f }, shownSpeed { 1.0f };
    std::atomic<bool> shownReleasing { false };
    std::vector<float> bufL, bufR;
};

//==============================================================================
// YIN pitch detection. Returns MIDI note with fraction (e.g. 57.3), or -1 if no clear pitch.
inline float detectPitchMidi (const SampleData& s)
{
    const int N = s.length();
    const double sr = s.sampleRate;
    int W = sr > 60000.0 ? 8192 : 4096;
    if (N < 2048) return -1.0f;
    if (N < W) W = (N / 2) * 2;

    const int half = W / 2;
    const int tauMin = std::max (2, (int) (sr / 2000.0));
    const int tauMax = half - 1;
    if (tauMax <= tauMin + 4) return -1.0f;

    std::vector<float> x ((size_t) W), d ((size_t) half), cmnd ((size_t) half);
    std::vector<float> found;

    const int numWindows = 7;
    const int first = (int) (0.1 * N);
    const int span = std::max (0, (int) (0.8 * N) - W);

    for (int w = 0; w < numWindows; ++w)
    {
        const int start = std::min (N - W, first + (numWindows > 1 ? span * w / (numWindows - 1) : 0));
        if (start < 0) break;

        double energy = 0.0;
        for (int j = 0; j < W; ++j)
        {
            x[(size_t) j] = 0.5f * (s.left[(size_t) (start + j)] + s.right[(size_t) (start + j)]);
            energy += (double) x[(size_t) j] * x[(size_t) j];
        }
        if (energy / W < 1.0e-7) continue; // silence

        d[0] = 0.0f;
        for (int tau = 1; tau < half; ++tau)
        {
            double sum = 0.0;
            for (int j = 0; j < half; ++j)
            {
                const double diff = (double) x[(size_t) j] - x[(size_t) (j + tau)];
                sum += diff * diff;
            }
            d[(size_t) tau] = (float) sum;
        }

        cmnd[0] = 1.0f;
        double running = 0.0;
        for (int tau = 1; tau < half; ++tau)
        {
            running += d[(size_t) tau];
            cmnd[(size_t) tau] = running > 0.0 ? (float) (d[(size_t) tau] * tau / running) : 1.0f;
        }

        int best = -1;
        for (int tau = tauMin; tau < tauMax; ++tau)
        {
            if (cmnd[(size_t) tau] < 0.15f)
            {
                while (tau + 1 < tauMax && cmnd[(size_t) (tau + 1)] < cmnd[(size_t) tau]) ++tau;
                best = tau;
                break;
            }
        }
        if (best < 0)
        {
            int minTau = tauMin;
            for (int tau = tauMin; tau < tauMax; ++tau)
                if (cmnd[(size_t) tau] < cmnd[(size_t) minTau]) minTau = tau;
            if (cmnd[(size_t) minTau] < 0.3f) best = minTau;
        }
        if (best < 0) continue;

        double t = best;
        if (best > 1 && best < half - 1)
        {
            const double a = cmnd[(size_t) (best - 1)], b = cmnd[(size_t) best], c = cmnd[(size_t) (best + 1)];
            const double den = a - 2.0 * b + c;
            if (std::abs (den) > 1.0e-12) t += 0.5 * (a - c) / den;
        }

        const double freq = sr / t;
        if (freq < 20.0 || freq > 2500.0) continue;
        found.push_back ((float) (69.0 + 12.0 * std::log2 (freq / 440.0)));
    }

    if (found.size() < 2) return -1.0f;
    std::sort (found.begin(), found.end());
    return found[found.size() / 2];
}

} // namespace glimt
