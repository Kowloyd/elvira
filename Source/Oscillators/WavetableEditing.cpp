#include "WavetableEditing.h"

namespace qe
{
namespace
{
using Bins = std::vector<std::complex<double>>;
constexpr int N = WaveEdit::kSize;
const Fft& plan() { static const Fft f = [] { Fft x; x.setSize (N); return x; }(); return f; }

Bins forward (const WaveEdit::Frame& f) { Bins b ((size_t) N); for (size_t i = 0; i < (size_t) N; ++i) b[i] = f[i]; plan().forward (b.data()); return b; }
// Rebuilds the real signal from bins 0 to N/2 - 1.
void backward (Bins& b, WaveEdit::Frame& f)
{
    Bins w ((size_t) N); w[0] = b[0].real() / N; for (size_t k = 1; k < (size_t) N / 2; ++k) w[k] = b[k] * (2.0 / N);
    plan().inverse (w.data()); for (size_t i = 0; i < (size_t) N; ++i) f[i] = (float) w[i].real();
}
float peakOf (const WaveEdit::Frame& f) { float p = 0; for (float x : f) p = std::max (p, std::abs (x)); return p; }
void limit (WaveEdit::Frame& f) { if (const float p = peakOf (f); p > 1) for (auto& x : f) x /= p; }
} // namespace

WaveEdit::Table WaveEdit::fromAudio (const float* s, int n, int frameSize)
{
    Table t; if (s == nullptr || frameSize < 16 || n < 16) return t;
    frameSize = std::min (n, frameSize); const int count = std::clamp (n / frameSize, 1, kMaxFrames);
    for (int f = 0; f < count; ++f)
    {
        const float* src = s + (ptrdiff_t) f * frameSize; Frame x ((size_t) N);
        for (int i = 0; i < N; ++i)
        {
            const double p = (double) i * frameSize / N; const int a = (int) p, b = (a + 1) % frameSize;
            const double va = std::isfinite (src[a]) ? src[a] : 0.0, vb = std::isfinite (src[b]) ? src[b] : 0.0; x[(size_t) i] = (float) lerp (va, vb, p - a);
        }
        limit (x); t.push_back (std::move (x));
    }
    return t;
}

WaveEdit::Table WaveEdit::fromFactory (const Wavetable& w)
{
    Table t; for (auto& m : w.frames) { Frame x ((size_t) N); for (int i = 0; i < N; ++i) x[(size_t) i] = (float) m.read (0, (double) i / N); limit (x); t.push_back (std::move (x)); if ((int) t.size() == kMaxFrames) break; }
    return t;
}

std::vector<float> WaveEdit::flatten (const Table& t) { std::vector<float> v; v.reserve (t.size() * (size_t) N); for (auto& f : t) v.insert (v.end(), f.begin(), f.end()); return v; }

WaveEdit::Frame WaveEdit::shape (Shape s, uint64_t seed)
{
    Frame f ((size_t) N); Rng r; r.seed (seed);
    for (int i = 0; i < N; ++i)
    {
        const double p = (double) i / N; double y = 0;
        switch (s)
        {
            case Sine: y = std::sin (kTwoPi * p); break;
            case Triangle: y = p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4; break;
            case Saw: y = p < 0.5 ? 2 * p : 2 * p - 2; break;
            case Square: y = p < 0.5 ? 1 : -1; break;
            case Pulse: y = p < 0.2 ? 1 : -1; break;
            default: y = r.bi(); break;
        }
        f[(size_t) i] = (float) y;
    }
    return f;
}

void WaveEdit::process (Frame& f, Process p)
{
    switch (p)
    {
        case Normalise: { double mean = 0; for (float x : f) mean += x; mean /= N; for (auto& x : f) x -= (float) mean; if (const float k = peakOf (f); k > 1e-6f) for (auto& x : f) x /= k; break; }
        case Smooth: { const Frame s = f; constexpr int w = 12; double sum = 0; for (int i = -w; i <= w; ++i) sum += s[(size_t) ((i + N) % N)]; for (int i = 0; i < N; ++i) { f[(size_t) i] = (float) (sum / (2 * w + 1)); sum += s[(size_t) ((i + w + 1) % N)] - s[(size_t) ((i - w + N) % N)]; } break; }
        case Invert: for (auto& x : f) x = -x; break;
        case Reverse: std::reverse (f.begin(), f.end()); break;
        case CloseSeam:   // removes the jump between the end and the start with a ramp over the cycle's last quarter
        {
            const float jump = f.front() - f.back(); const int q = N / 4;
            for (int i = 0; i < q; ++i) { const double t = (i + 1.0) / q; f[(size_t) (N - q + i)] += (float) (jump * t * t * (3 - 2 * t)); }
            limit (f); break;
        }
        case OddOnly: { auto b = forward (f); for (size_t k = 0; k < (size_t) N / 2; k += 2) b[k] = 0; backward (b, f); limit (f); break; }
        case Brighten: { auto b = forward (f); for (size_t k = 1; k < (size_t) N / 2; ++k) b[k] *= std::min (std::sqrt ((double) k), 12.0); backward (b, f); process (f, Normalise); break; }
        default: break;
    }
}

void WaveEdit::line (Frame& f, int x0, float y0, int x1, float y1)
{
    if (x0 > x1) { std::swap (x0, x1); std::swap (y0, y1); }
    for (int x = std::max (0, x0); x <= std::min (N - 1, x1); ++x) f[(size_t) x] = std::clamp (x1 == x0 ? y1 : (float) lerp ((double) y0, (double) y1, (double) (x - x0) / (x1 - x0)), -1.0f, 1.0f);
}

std::array<float, WaveEdit::kBars> WaveEdit::harmonics (const Frame& f)
{
    const auto b = forward (f); std::array<float, kBars> h; for (size_t k = 0; k < kBars; ++k) h[k] = (float) (std::abs (b[k + 1]) * 2 / N); return h;
}

void WaveEdit::setHarmonic (Frame& f, int index, float amplitude)
{
    if (index < 0 || index >= kBars) return;
    auto b = forward (f); auto& x = b[(size_t) index + 1]; const double old = std::abs (x), want = std::clamp (amplitude, 0.0f, 1.0f) * N * 0.5;
    x = old > 1e-6 * N ? x * (want / old) : std::complex<double> (0, -want);   // a silent harmonic starts as a sine
    backward (b, f); limit (f);
}

void WaveEdit::blend (Table& t, int from, int to)
{
    if (from > to) std::swap (from, to);
    if (from < 0 || to >= (int) t.size() || to - from < 2) return;
    const auto a = forward (t[(size_t) from]), b = forward (t[(size_t) to]); const double floor = 1e-9 * N;
    for (int i = from + 1; i < to; ++i)
    {
        const double x = (double) (i - from) / (to - from); Bins c ((size_t) N);
        for (size_t k = 1; k < (size_t) N / 2; ++k)
        {
            const double ma = std::abs (a[k]), mb = std::abs (b[k]); const double pa = ma > floor ? std::arg (a[k]) : std::arg (b[k]), pb = mb > floor ? std::arg (b[k]) : pa;
            c[k] = std::polar (lerp (ma, mb, x), pa + std::remainder (pb - pa, kTwoPi) * x);   // phases take the short way
        }
        backward (c, t[(size_t) i]); limit (t[(size_t) i]);
    }
}
} // namespace qe
