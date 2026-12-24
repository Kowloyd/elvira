#pragma once
#include "GranularEngine.h"
#include "ResonatorEngine.h"
#include "SpectralEngine.h"

namespace qe
{
// Experimental oscillator: resonator, five noises, granular, spectral, feedback, additive.
class OscillatorC
{
public:
    enum Type { Resonator, Noise, Granular, Spectral, Feedback, Additive };

    struct Settings
    {
        int type = 0, noise = 0;
        ResonatorEngine::Settings reso;
        GranularEngine::Settings grain;
        SpectralEngine::Settings spec;
        double fbAmount = 0, fbTone = 0.5;
        int partials = 16; double addTilt = 0.5, addOdd = 0;
    };

    void prepare (double baseRate, double maxRate)
    {
        gran.prepare (baseRate);
        spec.prepare (SpectralEngine::frameSize (maxRate));
        delay.assign ((size_t) (maxRate / 10.0) + 4, 0.0);
    }

    // strike: resonator excitation level. liveGrains: the granular source is oscillator A.
    void start (double startPhase, double strike, bool liveGrains, Rng& rng, const Fft* fft) noexcept
    {
        phase = wrap01 (startPhase); y1 = y2 = lp = 0; pink.fill (0); brown = 0; held = 0; holdPh = 1; hp = hpX = 0;
        for (auto& p : metalPh) p = rng.uni();
        std::fill (delay.begin(), delay.end(), 0.0); dPos = 0;
        gran.reset (liveGrains); spec.start (fft, rng); reso.reset(); reso.strike (rng, strike);
    }
    void retrigger (double strike, Rng& rng) noexcept { reso.strike (rng, strike); }

    void update (const Settings& s, double i, double fs, double grainStep, const SharedTables* t) noexcept
    {
        set = s; inc = i; rate = fs; shared = t;
        switch (s.type)
        {
            case Resonator: reso.update (s.reso, i, fs); break;
            case Granular:  gran.update (s.grain, grainStep, fs, t); break;
            case Spectral:  spec.update (s.spec, i, fs); break;
            case Noise:     brownCoef = std::exp (-kTwoPi * 20.0 / fs); noiseGain = std::sqrt (fs / 48000.0); break;
            case Feedback:  lpCoef = 1.0 - std::exp (-kTwoPi * (200.0 + 11000.0 * s.fbTone * s.fbTone) / fs); break;
            default:        updateAdditive(); break;
        }
    }

    void recordLive (double x) noexcept { if (set.type == Granular && set.grain.source == 3) gran.record (x); }

    // mod: audio-rate input from other oscillators, about +/-1.
    void process (double mod, Rng& rng, double& l, double& r) noexcept
    {
        switch (set.type)
        {
            case Resonator: l = r = reso.process (mod, rng); return;
            case Granular:  gran.process (mod, rng, l, r); return;
            case Spectral:  spec.process (rng, l, r); break;
            case Noise:     l = r = noise (rng); break;
            case Feedback:
            {
                // Sine driven by its own filtered past; a half-period tap adds chaotic behaviour.
                phase = wrap01 (phase + inc);
                const double period = clamp (0.5 / std::max (inc, 1e-6), 1.0, (double) delay.size() - 2);
                double rp = dPos - period; if (rp < 0) rp += (double) delay.size();
                const size_t a = (size_t) rp; const size_t b = a + 1 >= delay.size() ? 0 : a + 1;
                const double tap = lerp (delay[a], delay[b], rp - (double) a);
                const double fb = 0.6 * 0.5 * (y1 + y2) + 0.4 * tap;
                lp += lpCoef * (fb - lp);
                const double y = sine (wrap01 (phase + mod + set.fbAmount * 0.9 * lp));
                delay[(size_t) dPos] = y; if (++dPos >= (int) delay.size()) dPos = 0;
                y2 = y1; y1 = y;
                l = r = y; return;
            }
            default:
            {
                phase = wrap01 (phase + inc);
                const double p = wrap01 (phase + mod);
                const double c2 = 2.0 * sine (wrap01 (p + 0.25));
                double a = 0, b = sine (p), y = 0;
                for (int k = 0; k < numPartials; ++k) { y += amps[(size_t) k] * b; const double n = c2 * b - a; a = b; b = n; }
                l = r = y; return;
            }
        }
        // Noise and spectral have no phase to modulate: the input ring-modulates them.
        if (mod != 0.0) { const double g = 1.0 + 2.0 * mod; l *= g; r *= g; }
    }

private:
    double sine (double p) const noexcept { return shared->classic[SharedTables::Sine].read (MipWave::kLevels - 1, p); }

    void updateAdditive() noexcept
    {
        double sum = 0; numPartials = 0;
        const double slope = lerp (2.2, 0.0, set.addTilt);
        for (int k = 1; k <= std::min (set.partials, 32); ++k)
        {
            double a = clamp ((0.48 - k * inc) * 25.0, 0.0, 1.0);
            if (a <= 0) break;
            a *= std::pow (k, -slope);
            if (k > 1) a *= (k & 1) ? clamp (1.0 + set.addOdd, 0.0, 1.0) : clamp (1.0 - set.addOdd, 0.0, 1.0);
            amps[(size_t) k - 1] = a; sum += a * a; numPartials = k;
        }
        const double g = sum > 0 ? 0.9 / std::sqrt (sum) : 0;
        for (int k = 0; k < numPartials; ++k) amps[(size_t) k] *= g;
    }

    double noise (Rng& rng) noexcept
    {
        const double w = rng.bi();
        switch (set.noise)
        {
            case 1:  // Pink, Paul Kellet's three-pole filter. Its density is rate-independent.
                pink[0] = 0.99765 * pink[0] + w * 0.0990460;
                pink[1] = 0.96300 * pink[1] + w * 0.2965164;
                pink[2] = 0.57000 * pink[2] + w * 1.0526913;
                return 0.2 * (pink[0] + pink[1] + pink[2] + w * 0.1848);
            case 2:  // Brown: leaky integration
                brown = brownCoef * brown + w * std::sqrt (1.0 - brownCoef * brownCoef);
                return 1.2 * brown;
            case 3:  // Digital: 3-bit random steps at 16 x pitch
                holdPh += std::min (inc * 16.0, 1.0);
                if (holdPh >= 1.0) { holdPh -= std::floor (holdPh); held = std::floor (rng.uni() * 8.0) / 3.5 - 1.0; }
                return 0.8 * held;
            case 4:  // Metallic: six inharmonic squares, high-passed
            {
                static constexpr double ratio[6] = { 2.0, 3.0406, 4.1626, 5.4344, 6.7886, 8.2107 };
                double s = 0;
                for (size_t i = 0; i < 6; ++i)
                {
                    const double fi = inc * ratio[i];
                    metalPh[i] = wrap01 (metalPh[i] + fi);
                    if (fi < 0.45) s += shared->classic[SharedTables::Square].read (MipWave::levelFor (fi), metalPh[i]);
                }
                const double c = std::exp (-kTwoPi * std::min (0.2, inc * 2.0));
                hp = c * (hp + s - hpX); hpX = s;
                return 0.2 * hp;
            }
            default: return 0.7 * w * noiseGain;   // same loudness at every oversampling factor
        }
    }

    Settings set;
    ResonatorEngine reso;
    GranularEngine gran;
    SpectralEngine spec;
    const SharedTables* shared = nullptr;
    std::vector<double> delay;
    std::array<double, 32> amps {};
    std::array<double, 3> pink {};
    std::array<double, 6> metalPh {};
    double phase = 0, inc = 0, rate = 48000, y1 = 0, y2 = 0, lp = 0, lpCoef = 1, brown = 0, brownCoef = 0.99;
    double noiseGain = 1, held = 0, holdPh = 1, hp = 0, hpX = 0;
    int numPartials = 0, dPos = 0;
};
} // namespace qe
