// g++ -std=c++17 -O2 -I../Source mod_test.cpp -o mod_test && ./mod_test
#include "Modulation.h"
#include <cstdio>
using namespace glimt;
static int fails = 0;
static void check (bool ok, const char* w) { std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", w); if (! ok) ++fails; }

int main()
{
    // 1 Hz sine: a quarter second in = top
    { Lfo l; LfoSettings s; s.rateHz = 1.0f; l.restart();
      for (int i = 0; i < 250; ++i) l.advance (0.001, s, 120.0);
      check (std::abs (l.value (0) - 1.0f) < 0.01f, "sine 1 Hz peaks after 0.25 s"); }

    // synced 1/4 at 120 bpm = 2 Hz: after 0.25 s the saw is back in the middle of its cycle
    { Lfo l; LfoSettings s; s.sync = true; s.division = 4; s.shape = 2; l.restart();
      for (int i = 0; i < 250; ++i) l.advance (0.001, s, 120.0);
      check (std::abs (l.value (2)) < 0.01f, "sync 1/4 at 120 bpm = 2 Hz"); }

    // locked to song position: ppq 1.5 with 1 bar cycles -> phase 0.375
    { Lfo l; LfoSettings s; s.sync = true; s.division = 2; l.lockTo (1.5, s);
      check (std::abs (l.value (2) - (2.0f * 0.375f - 1.0f)) < 1e-4f, "locked to the song position"); }

    // drift: continuous, within -1..1; random: steps only at cycle changes
    { Lfo l; LfoSettings s; s.rateHz = 3.0f; l.restart(); float prev = l.value (5), maxStep = 0, lo = 1, hi = -1;
      for (int i = 0; i < 10000; ++i) { l.advance (0.001, s, 120.0); float v = l.value (5); maxStep = std::max (maxStep, std::abs (v - prev)); prev = v; lo = std::min (lo, v); hi = std::max (hi, v); }
      check (maxStep < 0.05f && lo >= -1.0f && hi <= 1.0f && hi - lo > 0.5f, "drift is smooth and wanders");
      int steps = 0; float last = l.value (4);
      for (int i = 0; i < 1000; ++i) { l.advance (0.001, s, 120.0); if (l.value (4) != last) { ++steps; last = l.value (4); } }
      check (steps >= 2 && steps <= 4, "random holds each step for a cycle"); }

    // restart puts the phase at 0
    { Lfo l; LfoSettings s; s.rateHz = 0.7f; for (int i = 0; i < 333; ++i) l.advance (0.001, s, 120.0);
      l.restart(); check (std::abs (l.value (0)) < 1e-6f && std::abs (l.value (2) + 1.0f) < 1e-6f, "retrig restarts the cycle"); }

    std::printf ("\n%s\n", fails == 0 ? "ALL PASSED" : "SOME FAILED");
    return fails;
}
