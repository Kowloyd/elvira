#pragma once
#include <cmath>
#if defined(__SSE2__) || defined(_M_X64)
 #include <emmintrin.h>
 #define QEX_SSE2 1
#endif

namespace qe
{
// Two doubles processed together: usually left and right. Every operation gives exactly
// the result that two separate doubles would give.
struct V2
{
#if QEX_SSE2
    __m128d v;
    V2() noexcept : v (_mm_setzero_pd()) {}
    V2 (__m128d x) noexcept : v (x) {}
    V2 (double x) noexcept : v (_mm_set1_pd (x)) {}
    V2 (double a, double b) noexcept : v (_mm_set_pd (b, a)) {}
    double a() const noexcept { return _mm_cvtsd_f64 (v); }
    double b() const noexcept { return _mm_cvtsd_f64 (_mm_unpackhi_pd (v, v)); }
    static V2 load (const double* p) noexcept { return _mm_loadu_pd (p); }
    void store (double* p) const noexcept { _mm_storeu_pd (p, v); }
    friend V2 operator+ (V2 x, V2 y) noexcept { return _mm_add_pd (x.v, y.v); }
    friend V2 operator- (V2 x, V2 y) noexcept { return _mm_sub_pd (x.v, y.v); }
    friend V2 operator* (V2 x, V2 y) noexcept { return _mm_mul_pd (x.v, y.v); }
    friend V2 operator/ (V2 x, V2 y) noexcept { return _mm_div_pd (x.v, y.v); }
    static V2 sqrt (V2 x) noexcept { return _mm_sqrt_pd (x.v); }
    static V2 min (V2 x, V2 y) noexcept { return _mm_min_pd (x.v, y.v); }
    static V2 max (V2 x, V2 y) noexcept { return _mm_max_pd (x.v, y.v); }
#else
    double p, q;
    V2() noexcept : p (0), q (0) {}
    V2 (double x) noexcept : p (x), q (x) {}
    V2 (double a, double b) noexcept : p (a), q (b) {}
    double a() const noexcept { return p; }
    double b() const noexcept { return q; }
    static V2 load (const double* x) noexcept { return { x[0], x[1] }; }
    void store (double* x) const noexcept { x[0] = p; x[1] = q; }
    friend V2 operator+ (V2 x, V2 y) noexcept { return { x.p + y.p, x.q + y.q }; }
    friend V2 operator- (V2 x, V2 y) noexcept { return { x.p - y.p, x.q - y.q }; }
    friend V2 operator* (V2 x, V2 y) noexcept { return { x.p * y.p, x.q * y.q }; }
    friend V2 operator/ (V2 x, V2 y) noexcept { return { x.p / y.p, x.q / y.q }; }
    static V2 sqrt (V2 x) noexcept { return { std::sqrt (x.p), std::sqrt (x.q) }; }
    static V2 min (V2 x, V2 y) noexcept { return { x.p < y.p ? x.p : y.p, x.q < y.q ? x.q : y.q }; }
    static V2 max (V2 x, V2 y) noexcept { return { x.p > y.p ? x.p : y.p, x.q > y.q ? x.q : y.q }; }
#endif
    V2& operator+= (V2 y) noexcept { return *this = *this + y; }
};

// Remembers the last result of a slow function. Settings that stand still then cost nothing.
struct Memo
{
    double in = std::nan (""), out = 0;
    template <typename F> double operator() (double x, F&& f) noexcept { if (x != in) { in = x; out = f (x); } return out; }
};
} // namespace qe
