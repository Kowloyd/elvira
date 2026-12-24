#pragma once
#include "../Core/Math.h"
#include <array>
#include <vector>

namespace qe
{
// Per-voice stereo multimode filter with four distinct models: zero-delay-feedback
// state-variable cascades, a nonlinear ladder, a tuned comb, and parallel formants.
class VoiceFilter
{
public:
    enum Type { LP12, LP24, LP36, HighPass, BandPass, Notch, Comb, Formant, Ladder, StateVar };

    void prepare (double maxRate)
    {
        for (auto& c : ch) c.comb.assign ((size_t) (maxRate / 18.0) + 8, 0.0);
        reset();
    }

    void reset() noexcept
    {
        type = nextType; stages = nextStages;
        for (auto& c : ch)
        {
            c.ic.fill (0); c.lad.fill (0); c.combLp = 0;
            if (type == Comb) std::fill (c.comb.begin(), c.comb.end(), 0.0);
        }
        wPos = 0; switchGain = 1;
    }

    void setType (int t, int slope) noexcept
    {
        nextType = t;
        nextStages = t == LP12 ? 1 : t == LP24 ? 2 : t == LP36 ? 3 : slope + 1;
        if (t == type) stages = nextStages;
    }

    // Called once per base-rate sample.
    void setCoefficients (double cutL, double cutR, double res, double drive, double sat, double morph, double fs) noexcept
    {
        // Changing the type fades out, swaps, and fades in over about 2 ms each way.
        if (nextType != type)
        {
            switchGain -= 0.01;
            if (switchGain <= 0) { reset(); switchGain = 0; }
        }
        else if (switchGain < 1) switchGain = std::min (1.0, switchGain + 0.01);

        reso = clamp (res, 0.0, 1.0); mph = morph;
        driveGain = 1.0 + drive * drive * 24.0; driveMix = std::min (1.0, drive * 8.0);
        driveComp = 1.0 / std::pow (driveGain, 0.55);
        satScale = 0.15 + sat * 1.6;
        coeffs (ch[0], cutL, fs);
        if (cutR == cutL) copyCoeffs(); else coeffs (ch[1], cutR, fs);
    }

    void process (double& l, double& r) noexcept
    {
        l = run (ch[0], l) * switchGain;
        r = run (ch[1], r) * switchGain;
        if (type == Comb && ++wPos >= (int) ch[0].comb.size()) wPos = 0;
    }

private:
    struct Channel
    {
        std::array<double, 6> ic {};     // three SVF stages, two integrators each
        std::array<double, 4> lad {};
        std::vector<double> comb;
        double combLp = 0;
        double g = 0, G = 0, delay = 100, damp = 1;
        std::array<double, 3> k { 1, 1, 1 }, fg {}, fk {}, fa {};
    };

    void coeffs (Channel& c, double cut, double fs) noexcept
    {
        cut = clamp (cut, 16.0, std::min (22000.0, fs * 0.45));
        if (type == Formant)
        {
            static constexpr double F[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
            const double p = mph * 4; const int i = std::min ((int) p, 3); const double u = p - i;
            const double scale = clamp (std::sqrt (cut / 1500.0), 0.4, 2.5);   // cutoff shifts the vocal tract size
            for (size_t m = 0; m < 3; ++m)
            {
                const double f = std::min (lerp (F[i][m], F[i + 1][m], u) * scale, fs * 0.45);
                c.fg[m] = std::tan (kPi * f / fs);
                c.fk[m] = lerp (0.5, 0.05, reso) * (1.0 + 0.3 * (double) m) * 0.6;
                c.fa[m] = m == 0 ? 1.0 : m == 1 ? 0.7 : 0.4;
            }
            return;
        }
        if (type == Comb)
        {
            c.delay = clamp (fs / cut, 4.0, (double) c.comb.size() - 6);
            c.damp = 1.0 - std::exp (-kTwoPi * std::min (lerp (18000.0, 700.0, mph), fs * 0.45) / fs);
            return;
        }
        c.g = std::tan (kPi * cut / fs);
        c.G = c.g / (1 + c.g);
        // Butterworth damping per stage. Resonance acts on the last stage only.
        static constexpr double q[3][3] = { { 1.41421356, 0, 0 }, { 1.84775907, 0.76536686, 0 }, { 1.93185165, 1.41421356, 0.51763809 } };
        const int n = type == StateVar || type == Ladder ? 1 : stages;
        for (int s = 0; s < n; ++s) c.k[(size_t) s] = q[n - 1][s];
        const double peak = 0.008, base = c.k[(size_t) n - 1];
        c.k[(size_t) n - 1] = base * std::pow (peak / base, reso);
    }

    void copyCoeffs() noexcept
    {
        ch[1].g = ch[0].g; ch[1].G = ch[0].G; ch[1].k = ch[0].k; ch[1].delay = ch[0].delay; ch[1].damp = ch[0].damp;
        ch[1].fg = ch[0].fg; ch[1].fk = ch[0].fk; ch[1].fa = ch[0].fa;
    }

    // Zero-delay-feedback SVF (trapezoidal). The saturated band-pass state bounds the
    // resonance and gives the filter its compression at high settings.
    void svf (Channel& c, size_t s, double g, double k, double x, double& lp, double& bp, double& hp) const noexcept
    {
        double& i1 = c.ic[2 * s]; double& i2 = c.ic[2 * s + 1];
        const double a1 = 1.0 / (1.0 + g * (g + k));
        hp = (x - (g + k) * i1 - i2) * a1;
        const double v1 = g * hp; bp = v1 + i1;
        const double v2 = g * bp; lp = v2 + i2;
        const double n1 = bp + v1;
        const double z = n1 * satScale * 0.25;
        i1 = n1 / std::sqrt (1.0 + z * z);
        i2 = lp + v2;
    }

    double run (Channel& c, double x) noexcept
    {
        if (driveMix > 0) x = lerp (x, fastTanh (x * driveGain) * driveComp * 1.8, driveMix);
        double lp = 0, bp = 0, hp = 0;
        switch (type)
        {
            case Comb:
            {
                const int size = (int) c.comb.size();
                double rp = wPos - (c.delay - 1.0); if (rp < 0) rp += size;
                const int i = (int) rp; const double t = rp - i;
                auto at = [&] (int k) { k = i + k; if (k < 0) k += size; if (k >= size) k -= size; return c.comb[(size_t) k]; };
                const double ym = at (-1), y0 = at (0), y1 = at (1), y2 = at (2);
                const double c1 = 0.5 * (y1 - ym), c2 = ym - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
                const double d = ((c3 * t + c2) * t + c1) * t + y0;
                c.combLp += c.damp * (d - c.combLp);
                const double fb = 0.985 * std::sqrt (reso) * c.combLp;
                const double w = x + 2.0 * softSat (fb / 2.0);
                c.comb[(size_t) wPos] = w;
                return w * (1.0 - 0.45 * reso);
            }
            case Formant:
            {
                double y = 0;
                for (size_t m = 0; m < 3; ++m) { svf (c, m, c.fg[m], c.fk[m], x, lp, bp, hp); y += bp * c.fk[m] * c.fa[m]; }
                return y * 2.2;
            }
            case Ladder:
            {
                // Four one-poles in a zero-delay loop. The linear solution predicts the
                // feedback, which is then saturated at the input (one-step estimate).
                const double G = c.G, k = reso * 4.15;
                const double b = 1.0 / (1.0 + c.g);
                const double S = b * (G * G * G * c.lad[0] + G * G * c.lad[1] + G * c.lad[2] + c.lad[3]);
                const double G4 = G * G * G * G;
                const double y4 = (G4 * x * (1 + 0.5 * k) + S) / (1 + k * G4);
                const double sc = 0.5 + satScale;
                double u = fastTanh ((x * (1 + 0.5 * k) - k * y4) * sc) / sc;
                for (auto& s : c.lad) { const double v = (u - s) * G; u = v + s; s = u + v; }
                return u;
            }
            case StateVar:
                svf (c, 0, c.g, c.k[0], x, lp, bp, hp);
                return mph < 0.5 ? lerp (lp, bp, mph * 2) : lerp (bp, hp, mph * 2 - 1);
            default:
                for (int s = 0; s < stages; ++s)
                {
                    const double k = c.k[(size_t) s];
                    svf (c, (size_t) s, c.g, k, x, lp, bp, hp);
                    x = type <= LP36 ? lp : type == HighPass ? hp : type == BandPass ? bp * std::sqrt (std::max (k, 0.15)) : lp + hp;
                }
                return x;
        }
    }

    std::array<Channel, 2> ch;
    int type = LP24, nextType = LP24, stages = 2, nextStages = 2, wPos = 0;
    double reso = 0, mph = 0, driveGain = 1, driveMix = 0, driveComp = 1, satScale = 0.1, switchGain = 1;
};
} // namespace qe
