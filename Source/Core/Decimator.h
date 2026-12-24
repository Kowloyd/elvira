#pragma once
#include "Math.h"
#include "Simd.h"
#include <array>

namespace qe
{
// 2:1 half-band FIR decimator. Every second coefficient is zero and the rest are
// symmetric, so a 111-tap filter costs 28 multiplications per output sample.
template <int Taps>
class HalfBand
{
    static_assert ((Taps - 3) % 4 == 0, "half-band length must be 4k + 3");
    static constexpr int kHalf = (Taps - 1) / 2;
    static constexpr int kPairs = (kHalf + 1) / 2;

public:
    HalfBand()
    {
        // Kaiser window, beta 8 (about 80 dB stop band), normalised for unity gain at DC.
        auto bessel = [] (double x) { double s = 1, t = 1; for (int k = 1; k < 40; ++k) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; };
        double sum = 0.5;
        for (int i = 0; i < kPairs; ++i)
        {
            const double n = 2 * i + 1, r = n / (kHalf + 1);
            h[(size_t) i] = std::sin (kPi * n / 2) / (kPi * n) * bessel (8.0 * std::sqrt (1 - r * r)) / bessel (8.0);
            sum += 2 * h[(size_t) i];
        }
        for (auto& c : h) c /= sum;
        mid = 0.5 / sum;
    }

    void reset() noexcept { buf.fill (V2()); pos = 0; }

    V2 process (V2 a, V2 b) noexcept
    {
        push (a); push (b);
        const V2* c = buf.data() + pos + kHalf;   // centre of the window
        V2 y = V2 (mid) * c[0];
        for (int i = 0; i < kPairs; ++i)
            y += V2 (h[(size_t) i]) * (c[-(2 * i + 1)] + c[2 * i + 1]);
        return y;
    }

    // Delay in samples at the input rate.
    static constexpr int latency() { return kHalf; }

private:
    void push (V2 x) noexcept
    {
        buf[(size_t) pos] = x;
        buf[(size_t) (pos + Taps)] = x;   // mirrored, so the window is always contiguous
        if (++pos == Taps) pos = 0;
    }

    std::array<double, (size_t) kPairs> h {};
    std::array<V2, (size_t) (2 * Taps + 1)> buf {};
    double mid = 0.5;
    int pos = 0;
};

// Stereo. Decimates by 1, 2, 4 or 8. Early stages have wide transition bands and use short filters.
class Decimator
{
public:
    void setFactor (int f) noexcept { factor = f; reset(); }
    void reset() noexcept { s8.reset(); s4.reset(); s2.reset(); }

    V2 process (V2* x) noexcept
    {
        if (factor == 8) for (int i = 0; i < 4; ++i) x[i] = s8.process (x[2 * i], x[2 * i + 1]);
        if (factor >= 4) for (int i = 0; i < 2; ++i) x[i] = s4.process (x[2 * i], x[2 * i + 1]);
        if (factor >= 2) x[0] = s2.process (x[0], x[1]);
        return x[0];
    }

    static double latency (int f) noexcept
    {
        double l = 0;
        if (f >= 2) l += HalfBand<111>::latency() / 2.0;
        if (f >= 4) l += HalfBand<31>::latency() / 4.0;
        if (f >= 8) l += HalfBand<19>::latency() / 8.0;
        return l;
    }

private:
    int factor = 1;
    HalfBand<19> s8;
    HalfBand<31> s4;
    HalfBand<111> s2;
};
} // namespace qe
