#pragma once
#include "WavetableEngine.h"
#include <array>

namespace qe
{
// 32-grain cloud reading a stored texture or the live output of oscillator A.
class GranularEngine
{
public:
    static constexpr int kGrains = 32;
    struct Settings { int source = 0, env = 0; double sizeMs = 90, density = 24, pos = 0.2, ratio = 1, random = 0.2, spread = 0.5; };

    void prepare (double baseRate)
    {
        int n = 1; while (n < (int) (baseRate * 2.0)) n <<= 1;
        live.assign ((size_t) n, 0.0f);
        rate = baseRate;
    }
    void reset (bool clearLive) noexcept
    {
        for (auto& g : grains) g.on = false;
        countdown = 0; writePos = 0;
        if (clearLive) std::fill (live.begin(), live.end(), 0.0f);
    }

    void record (double x) noexcept { writePos = (writePos + 1) & (int) (live.size() - 1); live[(size_t) writePos] = (float) x; }

    // incPerSample: source samples advanced per output sample at the grain's pitch.
    void update (const Settings& s, double incPerSample, double fs, const SharedTables* t) noexcept
    {
        set = s; step = incPerSample; shared = t; fsOs = fs;
        const double overlap = s.density * s.sizeMs * 0.001;
        norm = 0.9 / std::sqrt (clamp (overlap * 0.4, 1.0, (double) kGrains * 0.4));
    }

    void process (double fm, Rng& rng, double& l, double& r) noexcept
    {
        if (--countdown <= 0) spawn (rng);
        l = r = 0;
        for (auto& g : grains)
        {
            if (! g.on) continue;
            const double x = g.age * g.invLen;
            const double s = readSource (g.live, g.source, g.pos + fm * 60.0) * window (g.env, x);
            l += s * g.gl; r += s * g.gr;
            g.pos += g.inc;
            if ((g.age += 1.0) * g.invLen >= 1.0) g.on = false;
        }
        l *= norm; r *= norm;
    }

private:
    struct Grain { bool on = false, live = false; int source = 0, env = 0; double pos = 0, inc = 1, age = 0, invLen = 1, gl = 0.7, gr = 0.7; };

    static double window (int type, double x) noexcept
    {
        switch (type)
        {
            case 1:  return 1.0 - std::abs (2.0 * x - 1.0);
            case 2:  { const double d = 1.0 - x; return std::min (1.0, x * 40.0) * d * d * d; }
            case 3:  return std::min (1.0, (1.0 - x) * 40.0) * x * x * x;
            default: { const double p = 4.0 * x * (1.0 - x); return p * p; }
        }
    }

    double readSource (bool isLive, int src, double p) const noexcept
    {
        const double f = std::floor (p); const double t = p - f;
        const auto& d = isLive ? live : shared->grainSource[src];
        const int n = (int) d.size();
        int i = (int) ((long long) f % n); if (i < 0) i += n;
        const int j = i + 1 == n ? 0 : i + 1;
        return lerp ((double) d[(size_t) i], (double) d[(size_t) j], t);
    }

    void spawn (Rng& rng) noexcept
    {
        const double period = fsOs / std::max (set.density, 0.5);
        countdown = std::max (1, (int) (period * (1.0 + set.random * 0.9 * rng.bi())));
        for (auto& g : grains)
        {
            if (g.on) continue;
            const double len = std::max (16.0, set.sizeMs * 0.001 * fsOs * (1.0 + 0.5 * set.random * rng.bi()));
            g.on = true; g.age = 0; g.invLen = 1.0 / len; g.env = set.env;
            g.inc = step * std::exp2 (set.random * set.random * rng.bi() * 0.5);
            g.live = set.source == 3; g.source = std::min (set.source, 2);
            const double scatter = set.random * 0.25 * rng.uni();
            if (g.live)
            {
                // Start far enough back that a fast grain never overtakes the recording.
                const double span = len * std::max (0.0, g.inc - rate / fsOs) + 8.0;
                const double room = (double) live.size() * 0.9 - span;
                g.pos = writePos - span - clamp ((set.pos + scatter) * rate, 0.0, std::max (0.0, room));
            }
            else g.pos = (set.pos + scatter) * (double) shared->grainSource[g.source].size();
            const double a = (0.5 + 0.5 * set.spread * rng.bi()) * kPi / 2;
            g.gl = std::cos (a) * 1.41421356; g.gr = std::sin (a) * 1.41421356;
            return;
        }
    }

    Settings set;
    std::array<Grain, kGrains> grains;
    std::vector<float> live;
    const SharedTables* shared = nullptr;
    double step = 1, fsOs = 48000, rate = 48000, norm = 1;
    int writePos = 0, countdown = 0;
};
} // namespace qe
