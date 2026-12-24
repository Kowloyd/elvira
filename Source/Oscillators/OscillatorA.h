#pragma once
#include "WavetableEngine.h"
#include <array>

namespace qe
{
// Primary oscillator: classic shapes, wavetable, additive, wavefolding and
// Chebyshev harmonic shaping, with band-limited hard/soft sync.
class OscillatorA
{
public:
    enum Wave { Sine, Triangle, Saw, RevSaw, Square, Pulse, WTable, Additive, Wavefold, Harmonic };

    struct Input
    {
        double inc = 0;          // cycles per sample, FM included; may be negative
        double pm = 0;           // phase offset in cycles
        double pw = 0.5, wtPos = 0, morph = 0, harm = 0;
        bool syncNow = false;    // master wrapped during this sample
        double syncFrac = 0;     // time since the wrap, in samples (0..1)
        double syncAmount = 0;   // 1 = hard, below 1 = partial reset
    };

    void reset (double startPhase) noexcept { phase = wrap01 (startPhase); lastEff = phase; peakInc = 0; prevOut = 0; }
    void setShape (int w, const Wavetable* t, const SharedTables* s) noexcept { wave = w; table = t; shared = s; }

    // Additive amplitudes, recalculated once per control block.
    void updateAdditive (double harm, double morph, double inc) noexcept
    {
        inc = std::max (std::abs (inc), 1e-9);
        const double want = 1.0 + harm * 31.0, slope = lerp (1.6, 0.35, morph);
        double sum = 0;
        numPartials = 0;
        for (int k = 1; k <= 32; ++k)
        {
            double a = clamp (want - (k - 1), 0.0, 1.0) * clamp ((0.48 - k * inc) * 25.0, 0.0, 1.0);
            if (a <= 0.0) break;
            a *= std::pow (k, -slope);
            amps[(size_t) k - 1] = a; sum += a * a; numPartials = k;
        }
        const double g = sum > 0 ? 0.9 / std::sqrt (sum) : 0.0;
        for (int k = 0; k < numPartials; ++k) amps[(size_t) k] *= g;
    }

    // Keeps the phase running without calculating the wave.
    double skip (const Input& in) noexcept { phase = wrap01 (phase + in.inc); lastEff = wrap01 (phase + in.pm); prevOut = 0; return 0; }

    double process (const Input& in) noexcept
    {
        phase = wrap01 (phase + in.inc);

        double correction = 0;
        if (in.syncNow && in.syncAmount > 0)
        {
            // Compare the waveform just before and after the reset, and spread the
            // step over two samples (2-point polyBLEP).
            const double before = shape (wrap01 (phase + in.pm), in);
            const double target = in.syncFrac * in.inc;
            double d = target - phase; d -= fastRound (d);
            phase = wrap01 (phase + d * in.syncAmount);
            const double after = shape (wrap01 (phase + in.pm), in);
            const double step = after - before, t = in.syncFrac;
            correction = 0.5 * step * (1 - t) * (1 - t);
            prevOut += 0.5 * step * t * t;
            // The naive waveform already steps at the current sample.
            correction = -correction;
        }

        const double eff = wrap01 (phase + in.pm);
        double d = eff - lastEff; d -= fastRound (d);
        lastEff = eff;
        peakInc = std::max (std::abs (d), peakInc * 0.998);

        const double y = shape (eff, in) + correction;
        const double out = prevOut;   // one sample of delay lets the BLEP reach back
        prevOut = y;
        return out;
    }

private:
    double classic (int w, double p, double pw, int lvl) const noexcept
    {
        switch (w)
        {
            case Triangle: return shared->classic[SharedTables::Triangle].read (lvl, p);
            case Saw:      return shared->classic[SharedTables::Saw].read (lvl, p);
            case RevSaw:   return -shared->classic[SharedTables::Saw].read (lvl, p);
            case Square:   return 0.8 * shared->classic[SharedTables::Square].read (lvl, p);
            case Pulse:
            {
                const auto& s = shared->classic[SharedTables::Saw];
                return 0.8 * (s.read (lvl, p) - s.read (lvl, wrap01 (p + pw)));
            }
            default:       return shared->classic[SharedTables::Sine].read (kSineLevel, p);
        }
    }

    double shape (double p, const Input& in) const noexcept
    {
        const int lvl = MipWave::levelFor (std::max (peakInc, std::abs (in.inc)));
        double y;
        switch (wave)
        {
            case WTable:
                y = table != nullptr ? table->read (lvl, p, in.wtPos) : 0.0;
                break;

            case Additive:
            {
                // sin(kx) by the Chebyshev recurrence: one sine and one cosine per sample.
                const double s1 = sine (p), c2 = 2.0 * sine (wrap01 (p + 0.25));
                double a = 0, b = s1; y = 0;
                for (int k = 0; k < numPartials; ++k) { y += amps[(size_t) k] * b; const double n = c2 * b - a; a = b; b = n; }
                return y;
            }

            case Wavefold:
            {
                // Sine folder. Fold depth is limited by pitch so the folds stay below Nyquist.
                const double maxGain = clamp (0.3 / (std::max (peakInc, std::abs (in.inc)) + 1e-6), 1.0, 10.0);
                const double g = std::min (1.0 + in.harm * 9.0, maxGain);
                const double x = lerp (sine (p), classic (Triangle, p, 0.5, lvl), in.morph) * g + (in.pw - 0.5) * 2.0;
                return sine (wrap01 (x * 0.25)) - sine (wrap01 ((in.pw - 0.5) * 0.5));
            }

            case Harmonic:
            {
                // Chebyshev polynomials: Tk(cos x) = cos(kx), so each weight is one exact harmonic.
                const double x = sine (p), h = in.harm * 0.95;
                double t0 = 1, t1 = x, w = 1, norm = 1; y = x;
                for (int k = 2; k <= 9; ++k)
                {
                    const double t2 = 2 * x * t1 - t0; t0 = t1; t1 = t2;
                    w *= h;
                    const double wk = w * ((k & 1) ? 1.0 : in.morph);   // morph brings in the even harmonics
                    y += wk * t2; norm += wk * 0.6;
                }
                return y / norm;
            }

            default:
                y = classic (wave, p, in.pw, lvl);
                if (in.morph > 0) y = lerp (y, classic ((wave + 1) % 6, p, in.pw, lvl), in.morph);
        }
        if (in.harm > 0)   // second and third harmonic shaping for the remaining shapes
            y = lerp (y, fastTanh (y * 2.5 + 0.6 * y * y) , in.harm);
        return y;
    }

    static constexpr int kSineLevel = MipWave::kLevels - 1;
    double sine (double p) const noexcept { return shared->classic[SharedTables::Sine].read (kSineLevel, p); }

    int wave = Saw;
    const Wavetable* table = nullptr;
    const SharedTables* shared = nullptr;
    double phase = 0, lastEff = 0, peakInc = 0, prevOut = 0;
    std::array<double, 32> amps {};
    int numPartials = 0;
};
} // namespace qe
