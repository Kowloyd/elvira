#pragma once
#include "../Core/Math.h"
#include "../Core/Simd.h"
#include <array>

namespace qe
{
// Modal resonator: 12 decaying complex rotators. A rotator keeps its amplitude
// when its frequency changes, so pitch can be modulated without blow-ups.
class ResonatorEngine
{
public:
    static constexpr int kModes = 12;
    struct Settings { double decay = 2, damping = 0.3, excite = 0, resonance = 1, material = 0, inharm = 0; };

    void reset() noexcept { re.fill (0); im.fill (0); burst = 0; }

    void update (const Settings& s, double inc, double fs) noexcept
    {
        static constexpr double bell[kModes] = { 1.0, 2.0, 2.4, 3.0, 4.0, 4.5, 5.33, 6.0, 6.67, 8.0, 9.13, 10.7 };
        set = s;
        burstCoef = std::exp (-1.0 / (0.006 * fs));
        double sum = 0;
        for (int m = 0; m < kModes; ++m)
        {
            const double n = m + 1, tube = 2 * n - 1;
            double ratio = s.material < 0.5 ? lerp (n, tube, s.material * 2) : lerp (tube, bell[m], s.material * 2 - 1);
            ratio *= std::sqrt (1.0 + s.inharm * s.inharm * 0.06 * (ratio * ratio - 1.0));
            const double w = inc * ratio;
            const size_t i = (size_t) m;
            const double nyq = clamp ((0.48 - w) * 25.0, 0.0, 1.0);
            const double t60 = s.decay / (1.0 + s.damping * s.damping * 6.0 * (ratio - 1.0));
            const double r = nyq > 0 ? std::exp (-6.9078 / (std::max (t60, 0.005) * fs)) : 0.0;
            cr[i] = r * std::cos (kTwoPi * w); ci[i] = r * std::sin (kTwoPi * w);
            gain[i] = nyq * std::pow (ratio, -0.8);
            drive[i] = std::sqrt (std::max (0.0, 1.0 - r * r));
            sum += gain[i] * gain[i];
        }
        const double g = sum > 0 ? 1.0 / std::sqrt (sum) : 0;
        for (auto& x : gain) x *= g;
    }

    void strike (Rng& rng, double a) noexcept
    {
        for (size_t m = 0; m < (size_t) kModes; ++m) re[m] += a * (0.7 + 0.5 * rng.uni());
        burst = a;
    }

    double process (double external, Rng& rng) noexcept
    {
        const double noise = rng.bi();
        const double cont = noise * set.excite;
        const double hit = noise * burst;
        burst *= burstCoef;
        const double x = cont * 1.6 + external * 0.8;
        double y = 0;
        static_assert (kModes % 2 == 0);
        const V2 xx (x);
        for (size_t m = 0; m < (size_t) kModes; m += 2)
        {
            const V2 a = V2::load (&re[m]) + xx * V2::load (&drive[m]), b = V2::load (&im[m]), c = V2::load (&cr[m]), s = V2::load (&ci[m]);
            (a * c - b * s).store (&re[m]);
            const V2 out = a * s + b * c; out.store (&im[m]);
            const V2 g = out * V2::load (&gain[m]); y += g.a(); y += g.b();
        }
        y = lerp ((cont + hit) * 0.6 + external * 0.5, y, set.resonance);
        return 1.5 * softSat (y / 1.5);   // bounded, whatever drives it
    }

private:
    Settings set;
    std::array<double, kModes> re {}, im {}, cr {}, ci {}, gain {}, drive {};
    double burst = 0, burstCoef = 0;
};
} // namespace qe
