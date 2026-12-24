#pragma once
#include <algorithm>
#include <cmath>
#include <complex>
#include <cstdint>
#include <cstring>
#include <vector>

#if defined(__SSE2__) || defined(_M_X64)
 #include <immintrin.h>
#endif

namespace qe
{
constexpr double kPi = 3.14159265358979323846;
constexpr double kTwoPi = 2.0 * kPi;

// Rounding without a library call. Exact for every value that occurs here (below 2^52).
inline double fastFloor (double x) noexcept { const double t = (double) (long long) x; return t > x ? t - 1.0 : t; }
inline double fastRound (double x) noexcept { return (double) (long long) (x + (x >= 0 ? 0.49999999999999994 : -0.49999999999999994)); }

inline double wrap01 (double x) noexcept { return x - fastFloor (x); }
inline double lerp (double a, double b, double t) noexcept { return a + (b - a) * t; }
inline double clamp (double x, double lo, double hi) noexcept { return x < lo ? lo : (x > hi ? hi : x); }

// Fast versions for sample loops. All are within 1e-9 of the library, far below 24-bit resolution.
inline double fastExp2 (double x) noexcept
{
    x = clamp (x, -1000.0, 1000.0); const double k = fastFloor (x + 0.5), r = (x - k) * 0.69314718055994530942;   // -0.35 .. 0.35
    const double p = 1 + r * (1 + r * (0.5 + r * (1.0 / 6 + r * (1.0 / 24 + r * (1.0 / 120 + r * (1.0 / 720 + r * (1.0 / 5040 + r * (1.0 / 40320))))))));
    const uint64_t bits = (uint64_t) ((long long) k + 1023) << 52; double scale; std::memcpy (&scale, &bits, sizeof scale); return p * scale;
}
inline double fastExp (double x) noexcept { return fastExp2 (x * 1.44269504088896340736); }
inline double fastSin (double turns) noexcept   // sin (2 pi turns)
{
    double x = turns - fastRound (turns); if (x > 0.25) x = 0.5 - x; else if (x < -0.25) x = -0.5 - x;
    x *= 6.28318530717958647692; const double q = x * x;
    return x * (1 + q * (-1.0 / 6 + q * (1.0 / 120 + q * (-1.0 / 5040 + q * (1.0 / 362880 + q * (-1.0 / 39916800 + q * (1.0 / 6227020800 - q * (1.0 / 1307674368000)))))))) ;
}
inline double fastCos (double turns) noexcept { return fastSin (turns + 0.25); }
inline double fastTan (double x) noexcept { const double t = x * (1.0 / 6.28318530717958647692); return fastSin (t) / fastSin (t + 0.25); }
inline double exactTanh (double x) noexcept { if (std::abs (x) < 0.02) { const double q = x * x; return x * (1 - q * (1.0 / 3 - q * (2.0 / 15 - q * (17.0 / 315)))); } const double e = fastExp (-2 * std::abs (x)); return std::copysign ((1 - e) / (1 + e), x); }

// Smooth bounded saturators. Neither can exceed +/-1.
inline double softSat (double x) noexcept { return x / std::sqrt (1.0 + x * x); }
inline double fastTanh (double x) noexcept
{
    x = clamp (x, -3.0, 3.0);
    const double x2 = x * x;
    return x * (27.0 + x2) / (27.0 + 9.0 * x2);
}

// xorshift64*: deterministic, allocation-free, one per voice.
struct Rng
{
    uint64_t s = 0x9E3779B97F4A7C15ull;
    void seed (uint64_t v) noexcept { s = v * 0x9E3779B97F4A7C15ull + 0x1234567ull; if (s == 0) s = 1; }
    uint64_t next() noexcept { s ^= s >> 12; s ^= s << 25; s ^= s >> 27; return s * 2685821657736338717ull; }
    double uni() noexcept { return (double) (next() >> 11) * (1.0 / 9007199254740992.0); }
    double bi() noexcept { return uni() * 2.0 - 1.0; }
};

// Flush denormals to zero while audio is processed, on x64 and ARM64.
class ScopedFlushDenormals
{
public:
#if defined(__SSE2__) || defined(_M_X64)
    ScopedFlushDenormals() noexcept : old (_mm_getcsr()) { _mm_setcsr (old | 0x8040u); }
    ~ScopedFlushDenormals() noexcept { _mm_setcsr (old); }
private:
    unsigned old;
#elif defined(__aarch64__) && ! defined(_MSC_VER)
    ScopedFlushDenormals() noexcept
    {
        asm volatile ("mrs %0, fpcr" : "=r" (old));
        const uint64_t v = old | (1ull << 24);
        asm volatile ("msr fpcr, %0" : : "r" (v));
    }
    ~ScopedFlushDenormals() noexcept { asm volatile ("msr fpcr, %0" : : "r" (old)); }
private:
    uint64_t old = 0;
#endif
};

// Radix-2 complex FFT with precomputed tables. perform() does not allocate.
class Fft
{
public:
    void setSize (int n)
    {
        size = n;
        rev.resize ((size_t) n);
        tw.resize ((size_t) n / 2);
        int bits = 0;
        while ((1 << bits) < n) ++bits;
        for (int i = 0; i < n; ++i)
        {
            int r = 0;
            for (int b = 0; b < bits; ++b) if (i & (1 << b)) r |= 1 << (bits - 1 - b);
            rev[(size_t) i] = r;
        }
        for (int i = 0; i < n / 2; ++i)
            tw[(size_t) i] = std::polar (1.0, kTwoPi * i / n);

        // Contiguous twiddles per stage, for the vectorisable split version.
        stages = bits;
        twRe.assign ((size_t) n, 1.0); twIm.assign ((size_t) n, 0.0);
        for (int half = 1; half < n; half <<= 1)
            for (int k = 0; k < half; ++k)
            {
                twRe[(size_t) (half + k)] = std::cos (kPi * k / half);
                twIm[(size_t) (half + k)] = std::sin (kPi * k / half);
            }
    }

    // Split-array inverse transform, run one stage at a time so that a caller can
    // spread it over several blocks. Input must be stored at bitReversed (k).
    int numStages() const noexcept { return stages; }
    int bitReversed (int k) const noexcept { return rev[(size_t) k]; }
    void inverseStage (int stage, double* re, double* im) const noexcept
    {
        const int half = 1 << stage;
        const double* wr = twRe.data() + half;
        const double* wi = twIm.data() + half;
        for (int i = 0; i < size; i += 2 * half)
            butterflies (re + i, im + i, re + i + half, im + i + half, wr, wi, half);
    }

    int getSize() const noexcept { return size; }

    // Unscaled inverse transform (positive exponent).
    void inverse (std::complex<double>* d) const noexcept { run<false> (d); }
    void forward (std::complex<double>* d) const noexcept { run<true> (d); }

private:
   #if defined(_MSC_VER)
    #define QE_RESTRICT __restrict
   #else
    #define QE_RESTRICT __restrict__
   #endif
    static void butterflies (double* QE_RESTRICT ar, double* QE_RESTRICT ai, double* QE_RESTRICT br, double* QE_RESTRICT bi,
                             const double* QE_RESTRICT wr, const double* QE_RESTRICT wi, int n) noexcept
    {
        for (int k = 0; k < n; ++k)
        {
            const double tr = br[k] * wr[k] - bi[k] * wi[k], ti = br[k] * wi[k] + bi[k] * wr[k];
            br[k] = ar[k] - tr; bi[k] = ai[k] - ti;
            ar[k] += tr;        ai[k] += ti;
        }
    }

    template <bool conj>
    void run (std::complex<double>* d) const noexcept
    {
        for (int i = 0; i < size; ++i)
            if (rev[(size_t) i] > i) std::swap (d[i], d[rev[(size_t) i]]);
        for (int len = 2; len <= size; len <<= 1)
        {
            const int half = len / 2, step = size / len;
            for (int i = 0; i < size; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = tw[(size_t) (k * step)];
                    const double wr = w.real(), wi = conj ? -w.imag() : w.imag();
                    const auto b = d[i + k + half];
                    const double br = b.real() * wr - b.imag() * wi, bi = b.real() * wi + b.imag() * wr;
                    const auto a = d[i + k];
                    d[i + k] = { a.real() + br, a.imag() + bi };
                    d[i + k + half] = { a.real() - br, a.imag() - bi };
                }
        }
    }

    int size = 0, stages = 0;
    std::vector<int> rev;
    std::vector<double> twRe, twIm;
    std::vector<std::complex<double>> tw;
};
} // namespace qe
