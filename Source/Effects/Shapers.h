#pragma once
#include "../Core/Math.h"

namespace qe
{
// Static distortion curves, used inside a 4x oversampled block. All are bounded.
namespace shaper
{
inline double fold (double x) noexcept { x = std::fmod (x + 1.0, 4.0); if (x < 0) x += 4.0; return x < 2.0 ? x - 1.0 : 3.0 - x; }   // reflects at +/-1
inline double softKnee (double x, double knee) noexcept   // knee 0: hard clip, 1: smooth from zero
{
    const double t = 1.0 - clamp (knee, 0.0, 0.999), a = std::abs (x);
    return a <= t ? x : std::copysign (t + (1.0 - t) * std::tanh ((a - t) / (1.0 - t)), x);
}
// Triode-like stage: grid conduction rounds the positive side early, cut-off is softer and later.
inline double triode (double x, double asym) noexcept { return x >= 0 ? std::tanh (x * (1.0 + asym)) / (1.0 + 0.35 * asym) : std::tanh (x * (1.0 - 0.45 * asym)); }
inline double diode (double x) noexcept { return x >= 0 ? 1.0 - std::exp (-1.8 * x) : -(1.0 - std::exp (1.1 * x)) * 0.9; }
inline double transistor (double x) noexcept { const double y = 1.5 * x - 0.5 * x * x * x; return x > 1 ? 1.0 : x < -1 ? -1.0 : y; }
}
} // namespace qe
