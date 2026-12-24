#pragma once
#include "GlobalClock.h"

namespace qe
{
// Repeatable random value in -1..1 for a cycle number.
inline double hashRandom (long long cycle, uint64_t seed) noexcept
{
    uint64_t x = (uint64_t) cycle * 0x9E3779B97F4A7C15ull + seed * 0xD1B54A32D192ED03ull + 0x632BE59BD9B4E019ull;
    x = (x ^ (x >> 30)) * 0xBF58476D1CE4E5B9ull; x = (x ^ (x >> 27)) * 0x94D049BB133111EBull; x ^= x >> 31;
    return (double) (x >> 11) * (2.0 / 9007199254740992.0) - 1.0;
}

constexpr int kDrawnPoints = 64;

// Low-frequency oscillator, evaluated once per control block (at most 32 samples).
// With tempo sync and no retrigger the phase follows song position exactly.
class Lfo
{
public:
    enum Wave { Sine, Triangle, Saw, RevSaw, Square, Pulse, Random, SampleHold, SmoothRandom, Drawn };
    enum Param { PWave, PRate, PSync, PDiv, PDepth, PPhase, POffset, PDelay, PFade, PRetrig, PUni, PWidth };

    void setSeed (uint64_t s) noexcept { seed = s; }
    void reset() noexcept { pos = 0; age = 1e9; }

    // A note started. p: the LFO's twelve parameters.
    void noteStart (const double* p) noexcept { age = 0; if (p[PRetrig] > 0.5) { pos = 0; seed += 0x51; } }

    double process (const double* p, bool rateModulated, const GlobalClock& clock, const float* drawn, int n, double fs) noexcept
    {
        const bool sync = p[PSync] > 0.5;
        const double div = GlobalClock::divisionBeats ((int) p[PDiv]);
        if (sync && p[PRetrig] < 0.5 && ! rateModulated) pos = clock.beats() / div;
        else
        {
            // In sync the Rate control is replaced by the division; modulation of Rate scales it.
            const double hz = sync ? clock.bpm() / 60.0 / div * rateScale : p[PRate];
            pos += hz * n / fs;
        }
        const double x = pos + p[PPhase], cyc = std::floor (x);
        const double y = shape ((int) p[PWave], x - cyc, (long long) cyc, p[PWidth], drawn);

        age += n / fs;
        double fade = 1.0;
        if (age < p[PDelay]) fade = 0;
        else if (p[PFade] > 0 && age < p[PDelay] + p[PFade]) fade = (age - p[PDelay]) / p[PFade];

        const double v = p[PUni] > 0.5 ? 0.5 + 0.5 * y : y;
        return clamp (v * p[PDepth] * fade + p[POffset], -1.0, 1.0);
    }

    double rateScale = 1;

    double shape (int wave, double t, long long c, double width, const float* drawn) const noexcept
    {
        switch (wave)
        {
            case Triangle:     return t < 0.25 ? 4 * t : t < 0.75 ? 2 - 4 * t : 4 * t - 4;
            case Saw:          return 2 * t - 1;
            case RevSaw:       return 1 - 2 * t;
            case Square:       return t < 0.5 ? 1 : -1;
            case Pulse:        return t < width ? 1 : -1;
            case Random:       return hashRandom (t >= 0.3 * (1 + hashRandom (c, seed + 7)) ? c : c - 1, seed);   // steps at uneven times
            case SampleHold:   return hashRandom (c, seed);
            case SmoothRandom: return lerp (hashRandom (c, seed), hashRandom (c + 1, seed), 0.5 - 0.5 * std::cos (kPi * t));
            case Drawn:
            {
                const double q = t * kDrawnPoints; const int i = std::min ((int) q, kDrawnPoints - 1);
                return lerp ((double) drawn[i], (double) drawn[(i + 1) % kDrawnPoints], q - i);
            }
            default:           return std::sin (kTwoPi * t);
        }
    }

private:
    double pos = 0, age = 1e9;
    uint64_t seed = 1;
};
} // namespace qe
