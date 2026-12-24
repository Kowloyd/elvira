#pragma once
#include "WavetableEngine.h"

namespace qe
{
// Modulation oscillator. Reports its cycle wraps so it can act as a sync master.
class OscillatorB
{
public:
    enum Mode { LinearFM, PhaseMod, ExpFM, RingMod, Sync, CrossMod, TableMod };

    void reset (double startPhase) noexcept { phase = wrap01 (startPhase); lastEff = phase; peakInc = y1 = y2 = dcX = dcY = 0; wrapped = false; }
    void setShape (int w, const Wavetable* t, const SharedTables* s) noexcept { wave = w; table = t; shared = s; }

    // Keeps the phase running without calculating the wave.
    double skip (double inc, double pm) noexcept { phase = wrap01 (phase + inc); lastEff = wrap01 (phase + pm); wrapped = false; y1 = y2 = 0; return 0; }

    double process (double inc, double pm, double feedback, double wtPos) noexcept
    {
        phase += inc;
        wrapped = phase >= 1.0;
        if (wrapped) { phase -= fastFloor (phase); wrapFrac = inc > 0 ? clamp (phase / inc, 0.0, 1.0) : 0.0; }

        // Averaging the last two outputs damps the feedback's oscillation at Nyquist.
        const double eff = wrap01 (phase + pm + feedback * 0.35 * 0.5 * (y1 + y2));
        double d = eff - lastEff; d -= fastRound (d);
        lastEff = eff;
        peakInc = std::max (std::abs (d), peakInc * 0.998);
        const int lvl = MipWave::levelFor (std::max (peakInc, inc));

        double y = 0;
        switch (wave)
        {
            case 0: y = shared->classic[SharedTables::Sine].read (MipWave::kLevels - 1, eff); break;
            case 1: y = shared->classic[SharedTables::Triangle].read (lvl, eff); break;
            case 2: y = shared->classic[SharedTables::Saw].read (lvl, eff); break;
            case 3: y = 0.8 * shared->classic[SharedTables::Square].read (lvl, eff); break;
            default: y = table != nullptr ? table->read (lvl, eff, wtPos) : 0.0; break;
        }
        y2 = y1; y1 = y;
        return y;
    }

    // Feedback makes the wave asymmetric. Without this, linear FM would drift off pitch.
    double dcBlocked (double x, double coef) noexcept
    {
        const double y = x - dcX + coef * dcY;
        dcX = x; dcY = y;
        return y;
    }

    bool wrapped = false;
    double wrapFrac = 0;   // time since the wrap, in samples

private:
    int wave = 0;
    const Wavetable* table = nullptr;
    const SharedTables* shared = nullptr;
    double phase = 0, lastEff = 0, peakInc = 0, y1 = 0, y2 = 0, dcX = 0, dcY = 0;
};
} // namespace qe
