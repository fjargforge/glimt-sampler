// Engine sanity tests: g++ -std=c++17 -O2 -I../Source engine_test.cpp -o engine_test && ./engine_test
#include "Engine.h"
#include <cstdio>
#include <random>

using namespace glimt;

static SamplePtr makeSine (double freq, double sr, double seconds, double noise = 0.0)
{
    auto s = std::make_shared<SampleData>();
    s->sampleRate = sr;
    const int n = (int) (sr * seconds);
    s->left.resize ((size_t) n); s->right.resize ((size_t) n);
    std::mt19937 rng (1); std::uniform_real_distribution<float> u (-1.0f, 1.0f);
    for (int i = 0; i < n; ++i)
    {
        float v = 0.5f * (float) std::sin (2.0 * M_PI * freq * i / sr)
                + 0.2f * (float) std::sin (2.0 * M_PI * 2 * freq * i / sr)
                + (float) noise * u (rng);
        s->left[(size_t) i] = v; s->right[(size_t) i] = v;
    }
    return s;
}

static int failures = 0;
static void check (bool ok, const char* what) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what); if (! ok) ++failures; }

struct RunResult { bool finite = true; float peak = 0; float maxJump = 0; int audibleTail = 0; };

static RunResult run (Engine& e, EngineParams p, int note, int holdSamples, int totalSamples)
{
    RunResult r;
    std::vector<float> L ((size_t) totalSamples, 0.0f), R ((size_t) totalSamples, 0.0f);
    e.beginBlock();
    e.noteOn (note, 1.0f);
    const int block = 256;
    for (int pos = 0; pos < totalSamples; pos += block)
    {
        if (pos <= holdSamples && pos + block > holdSamples) e.noteOff (note);
        e.beginBlock();
        e.render (L.data() + pos, R.data() + pos, std::min (block, totalSamples - pos), p);
    }
    for (int i = 0; i < totalSamples; ++i)
    {
        if (! std::isfinite (L[(size_t) i]) || ! std::isfinite (R[(size_t) i])) r.finite = false;
        r.peak = std::max (r.peak, std::abs (L[(size_t) i]));
        if (i > 0) r.maxJump = std::max (r.maxJump, std::abs (L[(size_t) i] - L[(size_t) i - 1]));
        if (i > holdSamples && std::abs (L[(size_t) i]) > 1e-4f) r.audibleTail = i;
    }
    return r;
}

// count rising zero crossings of L in [from, to)
static int cycles (const std::vector<float>& L, size_t from, size_t to)
{
    int c = 0; for (size_t i = from; i + 1 < to; ++i) if (L[i] <= 0 && L[i + 1] > 0) ++c; return c;
}

static std::vector<float> playNote (Engine& e, const EngineParams& p, int note, float vel, int samples, std::vector<float>* right = nullptr)
{
    std::vector<float> L ((size_t) samples, 0), R ((size_t) samples, 0);
    e.beginBlock(); e.noteOn (note, vel, p);
    for (int pos = 0; pos < samples; pos += 256) { e.beginBlock(); e.render (L.data() + pos, R.data() + pos, std::min (256, samples - pos), p); }
    if (right) *right = R;
    return L;
}

int main()
{
    const double sr = 48000.0;

    // Pitch detection
    {
        float m = detectPitchMidi (*makeSine (220.0, 44100.0, 2.0));       // A3 = 57
        std::printf ("  detected 220 Hz -> %.2f\n", m);
        check (std::abs (m - 57.0f) < 0.1f, "pitch: 220 Hz is A3 (57)");
        float m2 = detectPitchMidi (*makeSine (55.0, 48000.0, 3.0, 0.05)); // A1 = 33, low drone + noise
        std::printf ("  detected 55 Hz -> %.2f\n", m2);
        check (std::abs (m2 - 33.0f) < 0.2f, "pitch: 55 Hz drone with noise is A1 (33)");
        float m3 = detectPitchMidi (*makeSine (233.08, 44100.0, 2.0));    // A#3 = 58
        check (std::abs (m3 - 58.0f) < 0.1f, "pitch: 233 Hz is A#3 (58)");
        auto noise = std::make_shared<SampleData>();
        noise->sampleRate = 44100; noise->left.resize (88200); noise->right.resize (88200);
        std::mt19937 rng (7); std::uniform_real_distribution<float> u (-1, 1);
        for (size_t i = 0; i < 88200; ++i) noise->left[i] = noise->right[i] = u (rng);
        check (detectPitchMidi (*noise) < 0.0f, "pitch: white noise gives no pitch");
    }

    auto smp = makeSine (220.0, 44100.0, 2.0);

    // Forward loop with crossfade: sustains far beyond the sample length, no NaN, no big jumps
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = true; p.loopStart = 0.3137f; p.loopEnd = 0.8011f; p.xfade = 0.3f; p.rootNote = 57.0f;
        p.attack = 0.01f; p.release = 0.1f;
        auto r = run (e, p, 45, (int) (sr * 6), (int) (sr * 6.5));
        check (r.finite, "loop xfade: finite output");
        check (r.peak > 0.3f, "loop xfade: sustains 6 s on a 2 s sample");
        std::printf ("  max sample-to-sample jump %.4f\n", r.maxJump);
        check (r.maxJump < 0.1f, "loop xfade: no clicks at the loop seam");
        check (r.audibleTail < (int) (sr * 6.2), "loop xfade: release ends the voice");
    }

    // Forward loop with no crossfade at a bad point -> there should be a jump (proves the test can see clicks)
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = true; p.loopStart = 0.3137f; p.loopEnd = 0.8011f; p.xfade = 0.0f; p.rootNote = 57.0f;
        auto r = run (e, p, 45, (int) (sr * 4), (int) (sr * 4.5));
        std::printf ("  (no xfade) max jump %.4f\n", r.maxJump);
        check (r.maxJump > 0.1f, "control: loop without xfade clicks");
    }

    // Ping-pong + reverse
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = true; p.pingPong = true; p.reverse = true; p.loopStart = 0.2f; p.loopEnd = 0.7f; p.rootNote = 57.0f;
        auto r = run (e, p, 50, (int) (sr * 5), (int) (sr * 6));
        check (r.finite && r.peak > 0.3f, "ping-pong reverse: sustains, finite");
        check (r.maxJump < 0.1f, "ping-pong reverse: no clicks");
    }

    // One-shot: stops at region end even when held
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = false; p.start = 0.1f; p.end = 0.5f; p.rootNote = 57.0f;
        auto r = run (e, p, 57, (int) (sr * 3), (int) (sr * 3.5));
        // region = 0.8 s of audio at original pitch
        std::vector<float> L ((size_t) (sr * 2), 0), R ((size_t) (sr * 2), 0);
        Engine e2; e2.prepare (sr); e2.setSample (smp); e2.beginBlock(); e2.noteOn (57, 1.0f);
        for (int pos = 0; pos < (int) L.size(); pos += 512) { e2.beginBlock(); e2.render (L.data() + pos, R.data() + pos, std::min (512, (int) L.size() - pos), p); }
        int last = 0; for (int i = 0; i < (int) L.size(); ++i) if (std::abs (L[(size_t) i]) > 1e-4f) last = i;
        std::printf ("  one-shot lasted %.3f s (expect ~0.8)\n", last / sr);
        check (std::abs (last / sr - 0.8) < 0.02, "one-shot: plays the region once");
        check (r.finite && r.maxJump < 0.1f, "one-shot: no click at the end");
        check (e2.getPlayPosition() < 0.0f, "one-shot: play position cleared after end");
    }

    // Drone (brown noise): crossfade keeps the level steady across loop seams
    for (float lsPos : { 0.02f, 0.4f })
    {
        auto drone = std::make_shared<SampleData>();
        drone->sampleRate = 44100; const int n = 44100 * 3;
        drone->left.resize ((size_t) n); drone->right.resize ((size_t) n);
        std::mt19937 rng (3); std::normal_distribution<float> nd (0, 1);
        float acc = 0; for (int i = 0; i < n; ++i) { acc = acc * 0.995f + nd (rng) * 0.05f; drone->left[(size_t) i] = drone->right[(size_t) i] = acc; }
        Engine e; e.prepare (sr); e.setSample (drone);
        EngineParams p; p.loopOn = true; p.loopStart = lsPos; p.loopEnd = lsPos + 0.35f; p.xfade = 1.0f; p.rootNote = 60.0f;
        std::vector<float> L ((size_t) sr * 8, 0), R ((size_t) sr * 8, 0);
        e.beginBlock(); e.noteOn (60, 1.0f);
        for (int pos = 0; pos < (int) L.size(); pos += 256) { e.beginBlock(); e.render (L.data() + pos, R.data() + pos, std::min (256, (int) L.size() - pos), p); }
        // RMS in 50 ms windows after the first loop pass
        const int w = (int) (sr * 0.05); float lo = 1e9f, hi = 0, jump = 0;
        for (int st = (int) (sr * 2.0); st + w < (int) L.size(); st += w)
        { double q = 0; for (int i = st; i < st + w; ++i) q += (double) L[(size_t) i] * L[(size_t) i]; float rms = (float) std::sqrt (q / w); lo = std::min (lo, rms); hi = std::max (hi, rms); }
        for (int i = 1; i < (int) L.size(); ++i) jump = std::max (jump, std::abs (L[(size_t) i] - L[(size_t) i - 1]));
        float srcJump = 0; for (int i = 1; i < n; ++i) srcJump = std::max (srcJump, std::abs (drone->left[(size_t) i] - drone->left[(size_t) i - 1]));
        std::printf ("  drone loopStart %.2f: RMS range %.3f..%.3f, max jump %.4f\n", lsPos, lo, hi, jump);
        check (hi / lo < 2.5f, "drone: no level holes or bumps at the seam");
        std::printf ("  (source itself jumps up to %.4f)\n", srcJump);
        check (jump < srcJump * 1.3f, "drone: no clicks beyond the material's own steps");
    }

    // Reversed one-shot fades out by itself before running out
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = false; p.reverse = true; p.rootNote = 57.0f; p.release = 0.3f;
        std::vector<float> L ((size_t) sr * 3, 0), R ((size_t) sr * 3, 0);
        e.beginBlock(); e.noteOn (57, 1.0f);
        for (int pos = 0; pos < (int) L.size(); pos += 256) { e.beginBlock(); e.render (L.data() + pos, R.data() + pos, std::min (256, (int) L.size() - pos), p); }
        // level 0.15 s before the end should be about half (linear release of 0.3 s)
        int last = 0; for (int i = 0; i < (int) L.size(); ++i) if (std::abs (L[(size_t) i]) > 1e-4f) last = i;
        float pk = 0; const int c = last - (int) (sr * 0.15);
        for (int i = c - 300; i < c + 300; ++i) pk = std::max (pk, std::abs (L[(size_t) i]));
        std::printf ("  reverse one-shot ends at %.3f s, level 0.15 s before end %.3f\n", last / sr, pk);
        check (pk > 0.2f && pk < 0.5f, "reverse: release fades out before the sample runs out");
    }

    // Filter
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = true; p.rootNote = 57.0f; p.filterType = 1; p.cutoff = 60.0f; p.resonance = 0.707f;
        auto r = run (e, p, 57, (int) (sr * 2), (int) (sr * 2.2));
        std::printf ("  LP 60 Hz on 220 Hz tone, peak %.3f\n", r.peak);
        check (r.finite && r.peak < 0.15f, "filter: low-pass attenuates");
        p.filterType = 2; p.cutoff = 20.0f;
        Engine e2; e2.prepare (sr); e2.setSample (smp);
        auto r2 = run (e2, p, 57, (int) (sr * 2), (int) (sr * 2.2));
        check (r2.peak > 0.4f, "filter: high-pass at 20 Hz passes the tone");
        p.resonance = 12.0f; p.cutoff = 220.0f; p.filterType = 1;
        Engine e3; e3.prepare (sr); e3.setSample (smp);
        auto r3 = run (e3, p, 57, (int) (sr * 2), (int) (sr * 2.2));
        check (r3.finite, "filter: max resonance stays finite");
    }

    // Polyphony / stealing / sustain pedal / sample swap while playing
    {
        Engine e; e.prepare (sr); e.setSample (smp); e.beginBlock();
        EngineParams p; p.rootNote = 57.0f;
        for (int n = 30; n < 60; ++n) e.noteOn (n, 0.5f);
        std::vector<float> L (512, 0), R (512, 0);
        e.render (L.data(), R.data(), 512, p);
        bool fin = true; for (float v : L) fin = fin && std::isfinite (v);
        check (fin, "30 notes on 16 voices: stealing works");
        e.setSustainPedal (true);
        for (int n = 30; n < 60; ++n) e.noteOff (n);
        e.setSample (makeSine (110.0, 44100.0, 1.0));
        e.beginBlock();
        std::fill (L.begin(), L.end(), 0.0f); e.render (L.data(), R.data(), 512, p);
        float pk = 0; for (float v : L) pk = std::max (pk, std::abs (v));
        check (pk > 0.1f, "sustain pedal holds notes; sample swap keeps old voices playing");
        e.setSustainPedal (false);
        std::vector<float> big ((size_t) sr * 3, 0), bigR ((size_t) sr * 3, 0);
        e.render (big.data(), bigR.data(), (int) big.size(), p);
        check (std::abs (big.back()) < 1e-4f, "pedal up releases everything");
    }

    // Reference tone: with silence as the sample, output is a sine at the note's pitch
    {
        auto silent = std::make_shared<SampleData>(); silent->sampleRate = 48000;
        silent->left.assign (48000, 0.0f); silent->right.assign (48000, 0.0f);
        Engine e; e.prepare (sr); e.setSample (silent);
        EngineParams p; p.loopOn = true; p.refTone = true; p.rootNote = 60;
        std::vector<float> L ((size_t) sr, 0), R ((size_t) sr, 0);
        e.beginBlock(); e.noteOn (69, 1.0f); // A4 = 440 Hz
        e.render (L.data(), R.data(), (int) L.size(), p);
        int crossings = 0; for (size_t i = (size_t) sr / 2; i + 1 < L.size(); ++i) if (L[i] <= 0 && L[i + 1] > 0) ++crossings;
        std::printf ("  ref tone: %d cycles in 0.5 s (expect 220)\n", crossings);
        check (std::abs (crossings - 220) <= 1, "ref tone: A4 plays 440 Hz");

        for (int wave = 1; wave <= 3; ++wave)
        {
            Engine e2; e2.prepare (sr); e2.setSample (silent);
            p.refWave = wave; p.refGain = 0.5f;
            std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
            e2.beginBlock(); e2.noteOn (69, 1.0f);
            e2.render (L.data(), R.data(), (int) L.size(), p);
            int cyc = 0; float pk = 0; bool fin = true;
            for (size_t i = (size_t) sr / 2; i + 1 < L.size(); ++i)
            { if (L[i] <= 0 && L[i + 1] > 0) ++cyc; pk = std::max (pk, std::abs (L[i])); fin = fin && std::isfinite (L[i]); }
            std::printf ("  ref wave %d: %d cycles, peak %.2f\n", wave, cyc, pk);
            check (fin && std::abs (cyc - 220) <= 1 && pk > 0.4f && pk < 0.65f, "ref tone: triangle/saw/square right pitch and level");
        }
    }

    // Release tail: smooth exponential fade, no sudden drop
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.loopOn = true; p.rootNote = 57.0f; p.release = 1.0f;
        const int hold = (int) sr, total = (int) (sr * 3);
        std::vector<float> L ((size_t) total, 0), R ((size_t) total, 0);
        e.beginBlock(); e.noteOn (57, 1.0f);
        for (int pos = 0; pos < total; pos += 256)
        {
            if (pos <= hold && hold < pos + 256) e.noteOff (57);
            e.beginBlock(); e.render (L.data() + pos, R.data() + pos, std::min (256, total - pos), p);
        }
        const int w = (int) (sr * 0.02);
        float worst = 1.0f, prev = -1.0f, atHalf = 0.0f;
        for (int st = hold; st + w < total; st += w)
        {
            double q = 0; for (int i = st; i < st + w; ++i) q += (double) L[(size_t) i] * L[(size_t) i];
            const float rms = (float) std::sqrt (q / w);
            if (st >= hold + (int) (sr * 0.5) && atHalf == 0.0f) atHalf = rms;
            if (prev > 1e-4f && rms > 0) worst = std::min (worst, rms / prev);
            if (rms < 1e-5f) break;
            prev = rms;
        }
        std::printf ("  release: RMS after 0.5 s %.4f, steepest 20 ms drop x%.2f\n", atHalf, worst);
        check (atHalf > 0.005f && atHalf < 0.05f, "release: still audible halfway, exponential shape");
        check (worst > 0.6f, "release: no sudden drop at the end");
    }

    // Pitch bend: +1 with range 12 = one octave up
    {
        auto sine = makeSine (220.0, 48000.0, 3.0); // has 2nd harmonic, count fundamentals via a pure sine instead
        auto pure = std::make_shared<SampleData>(); pure->sampleRate = 48000; pure->left.resize (144000); pure->right.resize (144000);
        for (int i = 0; i < 144000; ++i) pure->left[(size_t) i] = pure->right[(size_t) i] = (float) std::sin (2 * M_PI * 220.0 * i / 48000.0);
        Engine e; e.prepare (sr); e.setSample (pure);
        EngineParams p; p.rootNote = 57; p.bendRange = 12; p.loopStart = 0.1f; p.loopEnd = 0.9f;
        e.setPitchBend (1.0f);
        auto L = playNote (e, p, 57, 1.0f, (int) sr);
        int c = cycles (L, (size_t) sr / 2, L.size());
        std::printf ("  bend +12 st: %d cycles in 0.5 s (expect 220)\n", c);
        check (std::abs (c - 220) <= 2, "pitch bend: range 12, full up = octave");
        (void) sine;
    }

    // Unison 3 with spread: finite, wider (L != R), not louder than ~1.8x
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.rootNote = 57; p.unison = 3; p.detune = 20; p.spread = 1.0f;
        std::vector<float> R;
        auto L = playNote (e, p, 57, 1.0f, (int) sr, &R);
        float diff = 0, pk = 0; bool fin = true;
        for (size_t i = 0; i < L.size(); ++i) { diff = std::max (diff, std::abs (L[i] - R[i])); pk = std::max (pk, std::abs (L[i])); fin = fin && std::isfinite (L[i]) && std::isfinite (R[i]); }
        std::printf ("  unison: L/R difference %.3f, peak %.3f\n", diff, pk);
        check (fin && diff > 0.05f && pk < 1.3f, "unison: three detuned copies spread in stereo");
    }

    // Drift: pitch wanders (cycle count over windows varies) and stays finite
    {
        auto pure = std::make_shared<SampleData>(); pure->sampleRate = 48000; pure->left.resize (48000 * 4); pure->right.resize (48000 * 4);
        for (size_t i = 0; i < pure->left.size(); ++i) pure->left[i] = pure->right[i] = (float) std::sin (2 * M_PI * 440.0 * (double) i / 48000.0);
        Engine e; e.prepare (sr); e.setSample (pure);
        EngineParams p; p.rootNote = 69; p.drift = 1.0f; p.driftSpeed = 2.0f; p.loopStart = 0.05f; p.loopEnd = 0.95f;
        auto L = playNote (e, p, 69, 1.0f, (int) sr * 4);
        int lo = 99999, hi = 0;
        for (size_t st = (size_t) sr / 2; st + (size_t) sr / 4 <= L.size(); st += (size_t) sr / 4) { int c = cycles (L, st, st + (size_t) sr / 4); lo = std::min (lo, c); hi = std::max (hi, c); }
        std::printf ("  drift: cycles per 0.25 s between %d and %d (110 = steady)\n", lo, hi);
        check (hi - lo >= 1 && lo > 100 && hi < 120, "drift: gentle pitch wander");
    }

    // Filter envelope opens a closed low-pass
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.rootNote = 57; p.filterType = 1; p.cutoff = 40.0f; p.fenvAmount = 6.0f; p.fenvAttack = 0.3f; p.fenvDecay = 0.5f;
        auto L = playNote (e, p, 57, 1.0f, (int) (sr * 3));
        auto peakIn = [&] (double a0, double a1) { float pk = 0; for (size_t i = (size_t) (a0 * sr); i < (size_t) (a1 * sr); ++i) pk = std::max (pk, std::abs (L[i])); return pk; };
        const float early = peakIn (0.0, 0.03), open = peakIn (0.28, 0.35), late = peakIn (2.5, 3.0);
        std::printf ("  filter env: start %.3f, open %.3f, after decay %.3f\n", early, open, late);
        check (open > early * 3 && open > late * 3, "filter envelope: opens and closes again");
    }

    // Velocity: soft note quieter when velAmp = 1, same when 0
    {
        EngineParams p; p.rootNote = 57;
        Engine e1; e1.prepare (sr); e1.setSample (smp); auto hard = playNote (e1, p, 57, 1.0f, 24000);
        Engine e2; e2.prepare (sr); e2.setSample (smp); auto soft = playNote (e2, p, 57, 0.25f, 24000);
        p.velAmp = 0.0f;
        Engine e3; e3.prepare (sr); e3.setSample (smp); auto flat = playNote (e3, p, 57, 0.25f, 24000);
        float ph = 0, ps = 0, pf = 0; for (size_t i = 0; i < hard.size(); ++i) { ph = std::max (ph, std::abs (hard[i])); ps = std::max (ps, std::abs (soft[i])); pf = std::max (pf, std::abs (flat[i])); }
        check (ps < ph * 0.35f && std::abs (pf - ph) < 0.01f, "velocity: amount controls how much it matters");
    }

    // Loop with unison, drift and ping-pong reverse together: no clicks
    for (int pp = 0; pp < 2; ++pp)
    {
        Engine e2; e2.prepare (sr); e2.setSample (smp);
        EngineParams q; q.rootNote = 57; q.loopStart = 0.3f; q.loopEnd = 0.6f; q.xfade = 0.5f;
        q.pingPong = pp == 1; q.reverse = pp == 1; q.unison = 3; q.detune = 15; q.drift = 0.5f; q.driftSpeed = 2.0f;
        std::vector<float> R;
        auto L2 = playNote (e2, q, 57, 1.0f, (int) (sr * 6), &R);
        float j2 = 0; bool f2 = true;
        for (size_t i = 1; i < L2.size(); ++i) { j2 = std::max ({ j2, std::abs (L2[i] - L2[i - 1]), std::abs (R[i] - R[i - 1]) }); f2 = f2 && std::isfinite (L2[i]); }
        std::printf ("  loop %s + unison + drift: max jump %.4f\n", pp ? "ping-pong reverse" : "forward", j2);
        check (f2 && j2 < 0.1f, "loop with unison and drift: no clicks");
    }

    // Fixed pitch: any key plays the sample at its own pitch
    {
        auto pure = std::make_shared<SampleData>(); pure->sampleRate = 48000; pure->left.resize (96000); pure->right.resize (96000);
        for (size_t i = 0; i < 96000; ++i) pure->left[i] = pure->right[i] = (float) std::sin (2 * M_PI * 220.0 * (double) i / 48000.0);
        EngineParams p; p.rootNote = 57; p.fixedPitch = true; p.loopStart = 0.1f; p.loopEnd = 0.9f;
        Engine e1; e1.prepare (sr); e1.setSample (pure); auto a = playNote (e1, p, 30, 1.0f, (int) sr);
        Engine e2; e2.prepare (sr); e2.setSample (pure); auto b = playNote (e2, p, 90, 1.0f, (int) sr);
        int ca = cycles (a, (size_t) sr / 2, a.size()), cb = cycles (b, (size_t) sr / 2, b.size());
        std::printf ("  fixed: note 30 -> %d, note 90 -> %d cycles (expect 110)\n", ca, cb);
        check (std::abs (ca - 110) <= 1 && std::abs (cb - 110) <= 1, "fixed pitch: every key sounds the same");
    }

    // Slot pan / volume
    {
        Engine e; e.prepare (sr); e.setSample (smp);
        EngineParams p; p.rootNote = 57; p.pan = -1.0f; p.gain = 0.5f;
        std::vector<float> R;
        auto L = playNote (e, p, 57, 1.0f, 24000, &R);
        float pl = 0, pr = 0; for (size_t i = 0; i < L.size(); ++i) { pl = std::max (pl, std::abs (L[i])); pr = std::max (pr, std::abs (R[i])); }
        check (pr < 1e-6f && pl > 0.2f && pl < 0.4f, "slot: pan hard left and half volume");
    }

    // Scan
    {
        auto pure = std::make_shared<SampleData>(); pure->sampleRate = 48000; pure->left.resize (48000 * 3); pure->right.resize (48000 * 3);
        for (size_t i = 0; i < pure->left.size(); ++i) pure->left[i] = pure->right[i] = (float) std::sin (2 * M_PI * 440.0 * (double) i / 48000.0);

        for (int shape = 0; shape < 3; ++shape)
        {
            // grain: pitch stays where it is, whatever the LFO does
            Engine e; e.prepare (sr); e.setSample (pure);
            EngineParams p; p.rootNote = 69; p.scan = true; p.scanRange = 0.8f; p.scanRate = 1.0f; p.scanShape = shape;
            auto L = playNote (e, p, 69, 1.0f, (int) sr * 3);
            int c = cycles (L, (size_t) sr, (size_t) sr * 2);
            float pk = 0; bool fin = true; for (float x : L) { pk = std::max (pk, std::abs (x)); fin = fin && std::isfinite (x); }
            std::printf ("  scan grain shape %d: %d cycles in 1 s (expect 440), peak %.2f\n", shape, c, pk);
            check (fin && std::abs (c - 440) <= 6 && pk > 0.5f && pk < 1.3f, "scan grain: steady pitch, sane level");
        }

        // grain jitter: spray / pitch / pan stay finite, pitch jitter spreads the pitch, pan spreads stereo
        {
            Engine e; e.prepare (sr); e.setSample (pure);
            EngineParams p; p.rootNote = 69; p.scan = true; p.scanRange = 0.5f; p.scanRate = 0.3f;
            p.grainSize = 0.05f; p.grainSpray = 0.3f; p.grainPitch = 300.0f;
            std::vector<float> R;
            auto L = playNote (e, p, 69, 1.0f, (int) sr * 3, &R);
            bool fin = true; float pk = 0, lr = 0;
            for (size_t i = 0; i < L.size(); ++i) { fin = fin && std::isfinite (L[i]) && std::isfinite (R[i]); pk = std::max (pk, std::abs (L[i])); lr = std::max (lr, std::abs (L[i] - R[i])); }
            std::printf ("  grain jitter: peak %.2f, L/R difference %.2f\n", pk, lr);
            check (fin && pk < 1.6f, "grain jitter: spray and pitch jitter stay sane");
            // big grains (1 s) still fine
            Engine e2; e2.prepare (sr); e2.setSample (pure);
            p.grainSize = 1.0f; p.grainSpray = 0.0f; p.grainPitch = 0.0f;
            auto L2 = playNote (e2, p, 69, 1.0f, (int) sr * 3);
            int c = cycles (L2, (size_t) sr, (size_t) sr * 2);
            check (std::abs (c - 440) <= 6, "grain: long grains keep the pitch");
        }

        // the playhead follows the scan LFO
        EngineParams p; p.rootNote = 69; p.scan = true; p.scanRange = 0.3f; p.scanRate = 0.25f; p.scanShape = 1;
        float pos1 = -1, pos2 = -1;
        {
            Engine e2; e2.prepare (sr); e2.setSample (pure);
            std::vector<float> a (4800), b (4800);
            e2.beginBlock(); e2.noteOn (69, 1.0f, p); e2.render (a.data(), b.data(), 4800, p); pos1 = e2.getPlayPosition();
            for (int k = 0; k < 50; ++k) e2.render (a.data(), b.data(), 4800, p);
            pos2 = e2.getPlayPosition();
        }
        std::printf ("  scan head: %.3f -> %.3f\n", pos1, pos2);
        check (std::abs (pos1 - pos2) > 0.05f, "scan: playhead moves");
    }

    // Scan intro: plays the sample as recorded up to P, then blends into grains without a click
    {
        auto smp2 = makeSine (220.0, 48000.0, 4.0);
        EngineParams pn; pn.rootNote = 57; pn.loopOn = false;
        Engine en; en.prepare (sr); en.setSample (smp2);
        auto ref = playNote (en, pn, 57, 1.0f, (int) sr);

        EngineParams p; p.rootNote = 57; p.scan = true; p.scanIntro = true; p.scanPos = 0.5f; p.scanBlend = 0.5f;
        p.scanRange = 0.3f; p.scanRate = 0.2f;
        Engine e; e.prepare (sr); e.setSample (smp2);
        std::vector<float> a (4800), b (4800), L;
        e.beginBlock(); e.noteOn (57, 1.0f, p);
        float posEarly = -1, posAfter = -1;
        for (int k = 0; k < 120; ++k)   // 12 s
        {
            std::fill (a.begin(), a.end(), 0.0f); std::fill (b.begin(), b.end(), 0.0f);
            e.beginBlock(); e.render (a.data(), b.data(), 4800, p);
            L.insert (L.end(), a.begin(), a.end());
            if (k == 5) posEarly = e.getPlayPosition();
            if (k == 100) posAfter = e.getPlayPosition();
        }
        float diff = 0; for (size_t i = 0; i < ref.size(); ++i) diff = std::max (diff, std::abs (ref[i] - L[i]));
        float jump = 0; bool fin = true; for (size_t i = 1; i < L.size(); ++i) { jump = std::max (jump, std::abs (L[i] - L[i - 1])); fin = fin && std::isfinite (L[i]); }
        float lateRms = 0; for (size_t i = L.size() - 48000; i < L.size(); ++i) lateRms += L[i] * L[i];
        lateRms = std::sqrt (lateRms / 48000);
        std::printf ("  intro: first second differs from normal playback by %.5f, max jump %.3f, late level %.2f, head %.2f -> %.2f\n",
                     diff, jump, lateRms, posEarly, posAfter);
        check (diff < 1e-4f, "scan intro: starts exactly like normal playback");
        check (fin && jump < 0.1f && lateRms > 0.1f, "scan intro: blends into grains without clicks and keeps sounding");
        check (posEarly < 0.2f && std::abs (posAfter - 0.5f) < 0.2f, "scan intro: the head runs from S, then scans around P");
    }

    // Scan intro with a long blend: no sudden change in level or sound at the switch
    {
        // a decaying noisy tone, so "a different part of the sample" sounds different
        auto s3 = std::make_shared<SampleData>(); s3->sampleRate = 48000; s3->left.resize (48000 * 6); s3->right.resize (48000 * 6);
        std::mt19937 rng (5); std::uniform_real_distribution<float> u (-1, 1);
        for (size_t i = 0; i < s3->left.size(); ++i)
        {
            const double t = (double) i / 48000.0;
            s3->left[i] = s3->right[i] = (float) (0.6 * std::sin (2 * M_PI * 196.0 * t) * std::exp (-t * 0.3) + 0.05 * u (rng));
        }
        EngineParams p; p.rootNote = 55; p.scan = true; p.scanIntro = true; p.scanPos = 0.3f; p.scanBlend = 4.0f;
        p.scanRange = 0.6f; p.scanRate = 0.3f; p.grainSpray = 0.3f; p.grainPitch = 40.0f;
        Engine e; e.prepare (sr); e.setSample (s3);
        auto L = playNote (e, p, 55, 1.0f, (int) sr * 10);
        const int w = (int) (sr * 0.05);
        float worst = 1.0f, maxDiffStart = 0.0f;
        std::vector<float> rms;
        for (int st = 0; st + w <= (int) L.size(); st += w)
        { double q = 0; for (int i = st; i < st + w; ++i) q += (double) L[(size_t) i] * L[(size_t) i]; rms.push_back ((float) std::sqrt (q / w)); }
        size_t wi = 0;
        // look at the intro and the blend itself (0.2 s .. 5.8 s); after that it's plain granular texture
        for (size_t i = 4; i < 116 && i < rms.size(); ++i) if (rms[i - 1] > 1e-3f) { const float rr = std::min (rms[i] / rms[i - 1], rms[i - 1] / rms[i]); if (rr < worst) { worst = rr; wi = i; } }
        (void) wi;
        // right when the slow-down starts the sound must still be the sample itself
        Engine en; en.prepare (sr); en.setSample (s3); EngineParams pn = p; pn.scan = false; pn.loopOn = false;
        auto ref = playNote (en, pn, 55, 1.0f, (int) sr * 3);
        // P = 0.3 of 6 s = 1.8 s, slowing down over 4 s covers 2 s: the blend starts at 0 s... so use a shorter blend check below
        for (size_t i = 0; i < (size_t) (sr * 0.1); ++i) maxDiffStart = std::max (maxDiffStart, std::abs (ref[i] - L[i]));
        // the same settings without intro: how much a plain grain cloud on this material moves by itself
        EngineParams pp = p; pp.scanIntro = false;
        Engine ep; ep.prepare (sr); ep.setSample (s3);
        auto P = playNote (ep, pp, 55, 1.0f, (int) sr * 10);
        float plainWorst = 1.0f;
        for (int st = w * 5, k = 0; st + w <= (int) P.size() && k < 110; st += w, ++k)
        {
            double q0 = 0, q1 = 0;
            for (int i = st - w; i < st; ++i) q0 += (double) P[(size_t) i] * P[(size_t) i];
            for (int i = st; i < st + w; ++i) q1 += (double) P[(size_t) i] * P[(size_t) i];
            if (q0 > 1e-9 && q1 > 1e-9) plainWorst = std::min (plainWorst, (float) std::sqrt (std::min (q0 / q1, q1 / q0)));
        }
        std::printf ("  long blend: smallest 50 ms level ratio %.2f (plain grain cloud: %.2f), difference just after P %.3f\n", worst, plainWorst, maxDiffStart);
        check (worst >= plainWorst * 0.9f, "scan intro: the blend is no bumpier than the grain cloud itself");
        check (maxDiffStart < 0.05f, "scan intro: at P the grains start as the same sound");
    }

    // Freeze: the grain source glides to a stop at P and never runs back
    {
        auto ramp = std::make_shared<SampleData>(); ramp->sampleRate = 48000; ramp->left.resize (48000 * 8); ramp->right.resize (48000 * 8);
        for (size_t i = 0; i < ramp->left.size(); ++i) ramp->left[i] = ramp->right[i] = (float) std::sin (2 * M_PI * 220.0 * (double) i / 48000.0);
        EngineParams p; p.rootNote = 57; p.scan = true; p.scanIntro = true; p.scanPos = 0.5f; p.scanBlend = 2.0f;
        p.scanRange = 0.0f; p.grainSpray = 0.0f; p.grainPitch = 0.0f;
        Engine e; e.prepare (sr); e.setSample (ramp);
        std::vector<float> a (480), b (480);
        e.beginBlock(); e.noteOn (57, 1.0f, p);
        float last = 0.0f, maxBack = 0.0f, finalPos = 0.0f;
        for (int k = 0; k < 1000; ++k)   // 10 s
        {
            e.beginBlock(); e.render (a.data(), b.data(), 480, p);
            const float now = e.getPlayPosition();
            maxBack = std::max (maxBack, last - now);
            last = now; finalPos = now;
        }
        std::printf ("  freeze: biggest step back %.4f, rests at %.3f (P = 0.5)\n", maxBack, finalPos);
        check (maxBack < 0.002f && std::abs (finalPos - 0.5f) < 0.01f, "scan intro: glides to a stop at P, never runs back");
    }

    // Scan in reverse: P stays where it is drawn
    {
        EngineParams p; p.rootNote = 57; p.scan = true; p.reverse = true; p.scanPos = 0.2f; p.scanRange = 0.0f;
        Engine e; e.prepare (sr); e.setSample (smp);
        std::vector<float> a (4800), b (4800);
        e.beginBlock(); e.noteOn (57, 1.0f, p);
        for (int k = 0; k < 10; ++k) { e.beginBlock(); e.render (a.data(), b.data(), 4800, p); }
        std::printf ("  reverse scan head at %.3f (expect 0.2)\n", e.getPlayPosition());
        check (std::abs (e.getPlayPosition() - 0.2f) < 0.02f, "scan reverse: centre where P is drawn");
    }

    // ---- per-note modulation: Velocity / Key / Random
    {
        const double sr = 48000.0;
        auto smp = makeSine (220.0, sr, 3.0);
        static float linGain[NoteMod::lutSize], panLut[NoteMod::lutSize], centsLut[NoteMod::lutSize];
        for (int i = 0; i < NoteMod::lutSize; ++i)
        {
            const float x = (float) i / (NoteMod::lutSize - 1);
            linGain[i] = x; panLut[i] = -1.0f + 2.0f * x; centsLut[i] = -100.0f + 200.0f * x;
        }
        EngineParams p; p.rootNote = 57; p.loopOn = true; p.loopStart = 0.2f; p.loopEnd = 0.8f; p.xfade = 0.3f;
        p.velAmp = 0.0f; p.gain = 0.5f;

        NoteMod vel; vel.field = &EngineParams::gain; vel.base = 0.5f; vel.lut = linGain; vel.amount[noteVelocity] = 0.5f;
        auto peakOf = [&] (int note, float v, const NoteMod* rows, int n, std::vector<float>* R = nullptr)
        {
            Engine e; e.prepare (sr); e.setSample (smp); e.setNoteMods (rows, n);
            auto L = playNote (e, p, note, v, 24000, R);
            float pk = 0; for (size_t i = 12000; i < L.size(); ++i) pk = std::max (pk, std::abs (L[i]));
            return pk;
        };
        const float loud = peakOf (57, 1.0f, &vel, 1), soft = peakOf (57, 0.01f, &vel, 1), none = peakOf (57, 1.0f, &vel, 0);
        std::printf ("  velocity->volume: hard %.3f soft %.3f no row %.3f\n", loud, soft, none);
        check (loud > soft * 1.8f && std::abs (soft - none) < 0.02f, "note mod: Velocity -> Volume");

        NoteMod key; key.field = &EngineParams::pan; key.base = 0.5f; key.lut = panLut; key.amount[noteKey] = 0.5f;
        std::vector<float> RH, RL;
        Engine eh; eh.prepare (sr); eh.setSample (smp); eh.setNoteMods (&key, 1);
        auto LH = playNote (eh, p, 96, 1.0f, 24000, &RH);
        Engine el; el.prepare (sr); el.setSample (smp); el.setNoteMods (&key, 1);
        auto LL = playNote (el, p, 24, 1.0f, 24000, &RL);
        float lh = 0, rh = 0, ll = 0, rl = 0;
        for (size_t i = 12000; i < 24000; ++i) { lh = std::max (lh, std::abs (LH[i])); rh = std::max (rh, std::abs (RH[i]));
                                                  ll = std::max (ll, std::abs (LL[i])); rl = std::max (rl, std::abs (RL[i])); }
        check (lh < 1e-4f && rh > 0.1f && rl < 1e-4f && ll > 0.1f, "note mod: Key -> Pan (high right, low left)");

        NoteMod rnd; rnd.field = &EngineParams::transpose; rnd.scale = 0.01f; rnd.base = 0.5f; rnd.lut = centsLut;
        rnd.amount[noteRandom] = 0.5f;
        Engine er; er.prepare (sr); er.setSample (smp); er.setNoteMods (&rnd, 1);
        int lo = 1 << 30, hi = 0;
        for (int k = 0; k < 8; ++k)
        {
            auto L = playNote (er, p, 57, 1.0f, 48000);
            er.allNotesOff();
            std::vector<float> a (48000), b (48000);
            for (int j = 0; j < 4; ++j) { er.beginBlock(); er.render (a.data(), b.data(), 48000, p); } // let it die
            const int c = cycles (L, 0, L.size());
            lo = std::min (lo, c); hi = std::max (hi, c);
        }
        std::printf ("  random->fine: cycles per second %d..%d\n", lo, hi);
        check (hi - lo >= 3 && lo > 200 && hi < 240, "note mod: Random -> Fine, every note its own pitch");

        // chords: two notes in one engine get different values
        Engine ec; ec.prepare (sr); ec.setSample (smp); ec.setNoteMods (&key, 1);
        std::vector<float> L2 (24000), R2 (24000);
        ec.beginBlock(); ec.noteOn (24, 1.0f, p); ec.noteOn (96, 1.0f, p);
        for (int pos = 0; pos < 24000; pos += 256) { ec.beginBlock(); ec.render (L2.data() + pos, R2.data() + pos, std::min (256, 24000 - pos), p); }
        float l2 = 0, r2 = 0; for (size_t i = 12000; i < 24000; ++i) { l2 = std::max (l2, std::abs (L2[i])); r2 = std::max (r2, std::abs (R2[i])); }
        check (l2 > 0.1f && r2 > 0.1f && std::isfinite (l2), "note mod: chord notes keep their own values");
    }

    // ---- scan: Position moves a held note's centre (an LFO on Position works live)
    {
        const double sr = 48000.0;
        auto smp = makeSine (220.0, sr, 4.0);
        EngineParams p; p.rootNote = 57; p.scan = true; p.scanPos = 0.2f; p.scanRange = 0.0f;
        Engine e; e.prepare (sr); e.setSample (smp);
        std::vector<float> a (4800), b (4800);
        e.beginBlock(); e.noteOn (57, 1.0f, p);
        for (int k = 0; k < 5; ++k) { e.beginBlock(); e.render (a.data(), b.data(), 4800, p); }
        const float before = e.getPlayPosition();
        p.scanPos = 0.7f;
        for (int k = 0; k < 5; ++k) { e.beginBlock(); e.render (a.data(), b.data(), 4800, p); }
        const float after = e.getPlayPosition();
        std::printf ("  held scan note centre %.2f -> %.2f\n", before, after);
        check (std::abs (before - 0.2f) < 0.03f && std::abs (after - 0.7f) < 0.03f, "scan: Position follows live on held notes");
    }

    // ---- scan: Position and Range are on the whole sample, moving S / E doesn't squeeze them
    {
        const double sr = 48000.0;
        auto smp = makeSine (220.0, sr, 4.0);
        EngineParams p; p.rootNote = 57; p.scan = true; p.scanPos = 0.6f; p.scanRange = 0.0f; p.start = 0.3f; p.end = 1.0f;
        Engine e; e.prepare (sr); e.setSample (smp);
        std::vector<float> a (4800), b (4800);
        e.beginBlock(); e.noteOn (57, 1.0f, p);
        for (int k = 0; k < 6; ++k) { e.beginBlock(); e.render (a.data(), b.data(), 4800, p); }
        const float at = e.getPlayPosition();
        std::printf ("  scan with S = 0.3: head at %.3f (Position 0.6)\n", at);
        check (std::abs (at - 0.6f) < 0.03f, "scan: Position is on the whole sample, not on Start..End");
    }

    // stopAll (a muted slot): silence at once, no release tail, nothing left playing
    {
        Engine e; e.prepare (sr, 512);
        e.setSample (makeSine (220.0, sr, 2.0)); e.beginBlock();
        EngineParams p; p.release = 5.0f;
        e.noteOn (60, 1.0f, p);
        std::vector<float> L (512), R (512);
        e.render (L.data(), R.data(), 512, p);
        e.stopAll();
        std::fill (L.begin(), L.end(), 0.0f); std::fill (R.begin(), R.end(), 0.0f);
        e.render (L.data(), R.data(), 512, p);
        float pk = 0.0f; for (float x : L) pk = std::max (pk, std::abs (x));
        check (pk == 0.0f && ! e.isPlaying(), "stopAll: silent at once, no voice left");
    }

    std::printf ("\n%s (%d failures)\n", failures == 0 ? "ALL PASSED" : "SOME FAILED", failures);
    return failures == 0 ? 0 : 1;
}
