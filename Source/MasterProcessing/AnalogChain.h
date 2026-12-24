#pragma once
#include "../Effects/DspBlocks.h"
#include "../Effects/Shapers.h"

namespace qe
{
// Stereo master chain: tube stage, distortion, multimode filter. Behavioural models,
// run at four times the sample rate where they are nonlinear.
class AnalogChain
{
public:
    struct Settings
    {
        bool tubeOn = false, distOn = false, filterOn = false;
        int tubeType = 0, distMode = 0, filterMode = 0, filterSides = 0;    // sides: stereo, left only, right only, opposite
        double tubeIn = 1, tubeDrive = 0.3, tubeBias = 0.5, tubeHarm = 0.5, tubeAsym = 0.5, tubeSag = 0.3, tubeOut = 1, tubeMix = 1;
        double distDrive = 0.3, distTone = 0.8, distOut = 1, distMix = 1, distSpread = 0;
        double cutoff = 8000, reso = 0.1, filterDrive = 0, spread = 0, modulation = 0;   // modulation in octaves, already applied source
    };

    void prepare (double sampleRate) { fs = sampleRate; reset(); }
    void reset() noexcept { for (auto& c : ch) c = {}; tubeLevel = distLevel = filterLevel = 0; }
    bool idle (const Settings& s) const noexcept { return ! s.tubeOn && ! s.distOn && ! s.filterOn && tubeLevel <= 0 && distLevel <= 0 && filterLevel <= 0; }

    void process (const Settings& s, double* l, double* r, int n) noexcept
    {
        if (idle (s)) return;
        const double step = 1.0 / (0.01 * fs), dc = 1.0 - kTwoPi * 6.0 / fs;
        struct Tube { double asym, knee, bias, attack, release; };
        // Clean triode, warm triode, pentode, starved: they differ in symmetry, knee, bias shift and supply recovery.
        static constexpr Tube tubes[4] = { { 0.25, 1.0, 0.10, 0.004, 0.10 }, { 0.75, 0.9, 0.30, 0.008, 0.18 }, { 0.10, 0.55, 0.05, 0.002, 0.06 }, { 1.00, 0.7, 0.65, 0.015, 0.35 } };
        const auto& t = tubes[std::clamp (s.tubeType, 0, 3)];
        const double drive = std::pow (10.0, s.tubeDrive * 1.8), comp = 1.0 / std::pow (drive, 0.5), att = 1 - std::exp (-1 / (t.attack * fs)), rel = 1 - std::exp (-1 / (t.release * fs));
        const double tc = OnePole::coef (toneHz (s.distTone), fs), bend = s.modulation;
        for (int i = 0; i < n; ++i)
        {
            auto ramp = [step] (double& v, bool on) { v = on ? std::min (1.0, v + step) : std::max (0.0, v - step); };
            ramp (tubeLevel, s.tubeOn); ramp (distLevel, s.distOn); ramp (filterLevel, s.filterOn);
            if (i % 8 == 0 && filterLevel > 0) updateFilter (s, bend);
            double* io[2] = { l + i, r + i };
            for (int k = 0; k < 2; ++k)
            {
                auto& c = ch[(size_t) k]; double x = *io[k];
                if (tubeLevel > 0)
                {
                    const double in = x * s.tubeIn, a = std::abs (in) * drive;
                    c.supply += (a - c.supply) * (a > c.supply ? att : rel);
                    const double sag = 1.0 / (1.0 + s.tubeSag * 0.5 * c.supply), asym = t.asym * 2 * s.tubeAsym, bias = (s.tubeBias - 0.5) * 1.2 + t.bias * s.tubeSag * std::min (c.supply, 2.0) * 0.5;
                    const double rest = curve (bias, asym, t.knee);
                    const double y = c.osTube.process (in, [&] (double u) noexcept
                    {
                        double w = curve (u * drive * sag + bias, asym, t.knee) - rest;
                        w += s.tubeHarm * 0.35 * (w * std::abs (w) - 0.5 * w * w * w);   // even and odd emphasis
                        return lerp (u, w * comp * (0.7 + 0.3 * sag), s.tubeMix);
                    });
                    x = lerp (x, c.dcTube.process (y, dc) * s.tubeOut, tubeLevel);
                }
                if (distLevel > 0)
                {
                    const double d = std::pow (10.0, clamp (s.distDrive + (k ? 1 : -1) * s.distSpread * 0.25, 0.0, 1.2) * 2.0), g = 1.0 / std::pow (d, 0.45);
                    double y = c.osDist.process (x, [&] (double u) noexcept { return lerp (u, shape (s.distMode, u * d, c) * g, s.distMix); });
                    y = lerp (y, c.tone.lp (y, tc), s.distMix);
                    x = lerp (x, c.dcDist.process (y, dc) * s.distOut, distLevel);
                }
                if (filterLevel > 0 && (s.filterSides == 0 || s.filterSides == 3 || s.filterSides == k + 1))
                {
                    const double fd = 1 + 15 * s.filterDrive * s.filterDrive, u = s.filterDrive > 0 ? lerp (x, exactTanh (x * fd) / std::pow (fd, 0.6), std::min (1.0, s.filterDrive * 6)) : x;
                    const double kq = c.k, a1 = 1 / (1 + c.g * (c.g + kq)), hp = (u - (c.g + kq) * c.i1 - c.i2) * a1, v1 = c.g * hp, bp = v1 + c.i1, v2 = c.g * bp, lp = v2 + c.i2, n1 = bp + v1;
                    c.i1 = n1 / std::sqrt (1 + 0.01 * n1 * n1); c.i2 = lp + v2;
                    const int mode = s.filterSides == 3 && k == 1 && s.filterMode < 2 ? 1 - s.filterMode : s.filterMode;   // opposite: right swaps low and high pass
                    const double y = mode == 0 ? lp : mode == 1 ? hp : mode == 2 ? bp * std::sqrt (std::max (kq, 0.2)) : lp + hp;
                    x = lerp (x, y, filterLevel);
                }
                *io[k] = x;
            }
        }
    }

private:
    struct DcBlock { double x = 0, y = 0; double process (double in, double c) noexcept { const double o = in - x + c * y; x = in; y = o; return o; } };
    struct Channel { Oversampled4 osTube, osDist; DcBlock dcTube, dcDist; OnePole tone; double supply = 0, i1 = 0, i2 = 0, g = 0.1, k = 1, last = 0; };

    static double curve (double x, double asym, double knee) noexcept { return x >= 0 ? shaper::softKnee (x * (1 + 0.6 * asym), knee) / (1 + 0.25 * asym) : shaper::softKnee (x * (1 - 0.35 * std::min (asym, 1.5)), std::min (1.0, knee + 0.2)); }

    static double shape (int mode, double x, Channel& c) noexcept
    {
        switch (mode)
        {
            case 0: return shaper::softKnee (x, 1.0);
            case 1: return shaper::softKnee (x, 0.05);
            case 2: return shaper::triode (x, 0.6);
            case 3: return shaper::diode (x);
            case 4: return shaper::transistor (x * 0.8);
            case 5: return fastSin (clamp (x, -60.0, 60.0) * 0.25);
            case 6: return shaper::fold (x);
            default: { c.last = fastSin ((clamp (x, -30.0, 30.0) * 1.4 + 2.2 * c.last) / kTwoPi) * 0.9; return c.last; }   // experimental: remembers its last output
        }
    }

    void updateFilter (const Settings& s, double bend) noexcept
    {
        for (int k = 0; k < 2; ++k)
        {
            const double f = clamp (s.cutoff * std::exp2 (bend + (k ? 1 : -1) * s.spread * 1.5), 16.0, fs * 0.45);
            ch[(size_t) k].g = std::tan (kPi * f / fs); ch[(size_t) k].k = 1.41421356 * std::pow (0.02, clamp (s.reso, 0.0, 1.0));
        }
    }

    double fs = 48000, tubeLevel = 0, distLevel = 0, filterLevel = 0;
    std::array<Channel, 2> ch;
};
} // namespace qe
