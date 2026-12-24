#pragma once
#include "../Sequencer/StepSequencer.h"

namespace qe
{
// Endless lines for Generative mode. Each voice has a phrase of its own prime length and
// speed. Between repeats some positions change, so the music evolves but stays recognisable.
struct Generative
{
    static constexpr int lengths[8] = { 7, 11, 13, 5, 17, 19, 9, 23 };
    static constexpr double speeds[8] = { 4, 2, 1, 3, 1.5, 1, 0.5, 2 };   // step length, in divisions

    static void phrase (Sequence& q, int voice, long long lap, double density, double length, double mutate, int range, int root, int scaleIndex) noexcept
    {
        const auto& sc = generatorScales[std::clamp (scaleIndex, 0, 7)]; const int L = lengths[voice & 7];
        const double centre = sc.count * range * (voice + 0.5) / 8.0;   // low voices below, high voices above
        for (int i = 0; i < L; ++i)
        {
            const uint64_t pos = (uint64_t) (voice * 64 + i);
            const long long epoch = (long long) std::floor ((double) lap * mutate + (hashRandom ((long long) pos, 5) * 0.5 + 0.5));   // positions change on different laps
            auto r = [&] (uint64_t salt) { return hashRandom (epoch, pos * 97 + salt) * 0.5 + 0.5; };
            const int degree = (int) std::floor (centre + (r (1) + r (2) - 1.0) * sc.count * 0.8), oct = (int) std::floor ((double) degree / sc.count);
            auto& s = q.steps[(size_t) i]; s.on = true; s.gate = r (3) < density; s.note = std::clamp (root + 12 * oct + sc.notes[degree - oct * sc.count], 0, 127);
            s.velocity = (float) (0.35 + 0.55 * r (4)); s.length = (float) clamp (length * (0.6 + 0.8 * r (5)), 0.05, 1.0); s.accent = r (6) < 0.12; s.glide = i > 0 && r (7) < 0.08; s.probability = 1; s.ratchet = r (8) < 0.03 ? 2 : 1; s.mod = (float) (r (9) * 2 - 1); s.pitch = 0;
        }
    }
};
} // namespace qe
