#pragma once
#include "../Core/Math.h"
#include "../Core/Simd.h"
#include <array>

namespace qe
{
// Stereo circular delay with fractional reading. Sizes are powers of two.
class StereoDelay
{
public:
    void prepare (int minSamples) { int n = 16; while (n < minSamples + 8) n <<= 1; mask = n - 1; for (auto& b : buf) b.assign ((size_t) n, 0.0f); pos = 0; age = 0; }
    // Costs nothing: what was written before counts as silence from now on. Filling the memory of
    // sixteen delays at a preset change took longer than a short audio block lasts.
    void clear() noexcept { age = 0; }
    void write (double l, double r) noexcept { pos = (pos + 1) & mask; if (age <= mask) ++age; buf[0][(size_t) pos] = (float) l; buf[1][(size_t) pos] = (float) r; }
    // delay 0 = the sample written last
    double read (int ch, double delay) const noexcept
    {
        delay = clamp (delay, 0.0, (double) mask - 4.0);
        const int i = (int) delay; const double t = delay - i; const auto& b = buf[(size_t) ch];
        if (i + 2 >= age) return young (ch, i, t);
        const double y0 = b[(size_t) ((pos - i) & mask)], y1 = b[(size_t) ((pos - i - 1) & mask)];
        if (i < 1) return lerp (y0, y1, t);
        const double ym = b[(size_t) ((pos - i + 1) & mask)], y2 = b[(size_t) ((pos - i - 2) & mask)];
        const double c1 = 0.5 * (y1 - ym), c2 = ym - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }
    int capacity() const noexcept { return mask - 8; }
    // Absolute positions, for grains and slices that move independently of the write head
    int head() const noexcept { return pos; }
    double at (int ch, double p) const noexcept { const double f = fastFloor (p); const int i = (int) f; return lerp (stored (ch, i), stored (ch, i + 1), p - f); }
private:
    double stored (int ch, int i) const noexcept { return ((pos - i) & mask) < age ? (double) buf[(size_t) ch][(size_t) (i & mask)] : 0.0; }
    double young (int ch, int i, double t) const noexcept   // part of the range is older than the last clear()
    {
        const double y0 = stored (ch, pos - i), y1 = stored (ch, pos - i - 1); if (i < 1) return lerp (y0, y1, t);
        const double ym = stored (ch, pos - i + 1), y2 = stored (ch, pos - i - 2);
        const double c1 = 0.5 * (y1 - ym), c2 = ym - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }
    std::array<std::vector<float>, 2> buf;
    int mask = 15, pos = 0, age = 0;   // age: samples written since the last clear()
};

struct OnePole
{
    double z = 0;
    double lp (double x, double c) noexcept { return z += c * (x - z); }
    double hp (double x, double c) noexcept { z += c * (x - z); return x - z; }
    static double coef (double hz, double fs) noexcept { return 1.0 - std::exp (-kTwoPi * clamp (hz, 0.0, fs * 0.49) / fs); }
};
// Tone control 0..1 as a low-pass frequency
inline double toneHz (double t) noexcept { return 200.0 * std::pow (100.0, t); }

// 2x resampler from two chains of all-pass sections (half-band, about 110 dB; the light version about 80 dB).
// Nearly no delay, so wet and dry stay together.
template <int kN>
class HalfBandIir
{
    static constexpr double kSteepA[6] = { 0.036681502163648017, 0.2746317593794541, 0.56109896978791948, 0.769741833862266, 0.8922608180038789, 0.962094548378084 };
    static constexpr double kSteepB[6] = { 0.13654762463195771, 0.42313861743656667, 0.6775400499741616, 0.839889624849638, 0.9315419599631839, 0.9878163707328971 };
    static constexpr double kLightA[3] = { 0.06029739095712437, 0.4125907203610563, 0.7727156537429234 };
    static constexpr double kLightB[3] = { 0.21597144456092948, 0.6043586264658363, 0.9238861386532906 };
    static const double* coefA() noexcept { return kN == 6 ? kSteepA : kLightA; }
    static const double* coefB() noexcept { return kN == 6 ? kSteepB : kLightB; }
public:
    void reset() noexcept { for (auto* s : { &us, &ds }) for (auto& x : *s) x = {};  }
    void up (double x, double& a, double& b) noexcept { const V2 y = chain (us, V2 (x)); a = y.a(); b = y.b(); }
    double down (double first, double second) noexcept { const V2 y = chain (ds, V2 (second, first)); return 0.5 * (y.a() + y.b()); }
private:
    struct S { V2 x, y; };
    using Chain = std::array<S, kN>;
    // Both chains run side by side.
    static V2 chain (Chain& s, V2 x) noexcept
    {
        const double *a = coefA(), *b = coefB();
        for (int i = 0; i < kN; ++i) { const V2 y = s[(size_t) i].x + V2 (a[i], b[i]) * (x - s[(size_t) i].y); s[(size_t) i].x = x; s[(size_t) i].y = y; x = y; }
        return x;
    }
    Chain us {}, ds {};
};

// Runs a memoryless or slowly varying shaper at four times the sample rate.
class Oversampled4
{
public:
    void reset() noexcept { a.reset(); b.reset(); }
    template <typename F> double process (double x, F&& f) noexcept
    {
        double u0, u1, v[4];
        a.up (x, u0, u1); b.up (u0, v[0], v[1]); b.up (u1, v[2], v[3]);
        for (auto& s : v) s = f (s);
        const double d0 = b.down (v[0], v[1]), d1 = b.down (v[2], v[3]);
        return a.down (d0, d1);
    }
private:
    HalfBandIir<6> a;   // steep, next to the audio band
    HalfBandIir<3> b;   // the second stage has a wide transition band
};

// Two all-pass chains 90 degrees apart (after O. Niemitalo): the basis of the frequency shifter.
class Hilbert
{
public:
    void reset() noexcept { for (auto& s : st) s = {}; delay = 0; }
    void process (double x, double& re, double& im) noexcept
    {
        static constexpr double c[8] = { 0.6923878, 0.9360654322959, 0.9882295226860, 0.9987488452737, 0.4021921162426, 0.8561710882420, 0.9722909545651, 0.9952884791278 };
        double p = x, q = x;
        for (int i = 0; i < 4; ++i) p = section (st[(size_t) i], c[i] * c[i], p);
        for (int i = 4; i < 8; ++i) q = section (st[(size_t) i], c[i] * c[i], q);
        re = delay; delay = p; im = q;
    }
private:
    struct S { double x1 = 0, x2 = 0, y1 = 0, y2 = 0; };
    static double section (S& s, double a, double x) noexcept { const double y = a * (x + s.y2) - s.x2; s.x2 = s.x1; s.x1 = x; s.y2 = s.y1; s.y1 = y; return y; }
    std::array<S, 8> st {}; double delay = 0;
};

class FrequencyShifter
{
public:
    void reset() noexcept { h.reset(); }
    double process (double x, double phase) noexcept { double re, im; h.process (x, re, im); return re * fastCos (phase) + im * fastSin (phase); }
private:
    Hilbert h;
};

// Time-domain pitch shifter. One read head drifts through the delay line; when it leaves the
// window it jumps back to the place where the waveform matches best, under a short cross-fade.
struct PitchHeads
{
    double phase = 0;          // starting point in the window, 0..1
    double now = -1, old = 0, blend = 1;

    void reset() noexcept { now = -1; blend = 1; }
    void advance (const StereoDelay& d, double ratio, double window, double base = 2) noexcept
    {
        if (now < 0) { now = base + phase * window; old = now; }
        const double drift = 1.0 - ratio;
        now += drift; old += drift;
        blend = std::min (1.0, blend + 5.0 / window);
        if (blend < 1.0) return;
        const bool under = now < base + 1, over = now > base + window;
        if (under || over) { old = now; now = match (d, now, under ? base + window * 0.5 : base + 1, under ? base + window : base + window * 0.5); blend = 0; }
    }
    double read (const StereoDelay& d, int ch) const noexcept
    {
        const double y = d.read (ch, std::max (now, 1.0));
        return blend >= 1.0 ? y : lerp (d.read (ch, std::max (old, 1.0)), y, blend);
    }
private:
    static double match (const StereoDelay& d, double from, double lo, double hi) noexcept
    {
        // Compares the waveform here with every place in the target range. The signal is read once
        // on a grid; the comparison then takes every third point.
        constexpr int kPoints = 48, kStride = 3, kGrid = 170; const double coarse = std::max (2.0, (hi - lo) / 160), step = coarse * kStride;
        const int places = std::min (kGrid, (int) ((hi - lo) / coarse) + 1), count = places + (kPoints - 1) * kStride;
        double ref[kPoints], grid[kGrid + (kPoints - 1) * kStride]; from = std::max (from, 1.0);
        for (int i = 0; i < kPoints; ++i) ref[i] = d.read (0, from + i * step) + d.read (1, from + i * step);
        for (int i = 0; i < count; ++i) grid[i] = d.read (0, lo + i * coarse) + d.read (1, lo + i * coarse);
        double best = lo, top = -1e30;
        for (int q = 0; q < places; ++q) { double c = 0, e = 1e-9; for (int i = 0; i < kPoints; ++i) { const double x = grid[q + i * kStride]; c += x * ref[i]; e += x * x; } if (const double v = c / std::sqrt (e); v > top) { top = v; best = lo + q * coarse; } }
        auto score = [&] (double p) { double c = 0, e = 1e-9; for (int i = 0; i < kPoints; ++i) { const double x = d.read (0, p + i * step) + d.read (1, p + i * step); c += x * ref[i]; e += x * x; } return c / std::sqrt (e); };
        for (double w = coarse * 0.5; w > 0.2; w *= 0.5) for (double p : { best - w, best + w }) { const double q = score (p); if (q > top) { top = q; best = p; } }
        return best;
    }
};

// Short-time Fourier transform for a stereo signal: one complex FFT carries both channels.
class Stft
{
public:
    static int sizeFor (double fs) { int n = 1024; while (n < fs * 0.03) n <<= 1; return n; }
    void prepare (int size)
    {
        n = size; hop = n / 4; fft.setSize (n);
        for (auto* v : { &inL, &inR, &outL, &outR, &re, &im }) v->assign ((size_t) n, 0.0);
        window.resize ((size_t) n); for (int i = 0; i < n; ++i) window[(size_t) i] = 0.5 - 0.5 * std::cos (kTwoPi * i / n);
        left.assign ((size_t) n / 2 + 1, {}); right = left; count = 0;
    }
    void reset (int stagger) noexcept { for (auto* v : { &inL, &inR, &outL, &outR }) std::fill (v->begin(), v->end(), 0.0); count = stagger % hop; pos = 0; }
    int bins() const noexcept { return n / 2 + 1; }
    int size() const noexcept { return n; }
    int hopSize() const noexcept { return hop; }
    std::vector<std::complex<double>> left, right;

    // frame() edits left and right, once per hop.
    template <typename F> void process (double& l, double& r, F&& frame) noexcept
    {
        inL[(size_t) pos] = l; inR[(size_t) pos] = r;
        l = outL[(size_t) pos]; r = outR[(size_t) pos]; outL[(size_t) pos] = outR[(size_t) pos] = 0;
        pos = (pos + 1) & (n - 1);
        if (++count < hop) return;
        count = 0;
        for (int i = 0; i < n; ++i)
        {
            const size_t j = (size_t) fft.bitReversed (i), k = (size_t) ((pos + i) & (n - 1));
            im[j] = inL[k] * window[(size_t) i]; re[j] = inR[k] * window[(size_t) i];   // swapped: the inverse FFT then runs forward
        }
        for (int s = 0; s < fft.numStages(); ++s) fft.inverseStage (s, re.data(), im.data());
        const int half = n / 2;
        for (int k = 0; k <= half; ++k)
        {
            const size_t a = (size_t) k, b = (size_t) ((n - k) & (n - 1));
            const std::complex<double> x (im[a], re[a]), y (im[b], -re[b]);
            left[a] = 0.5 * (x + y); const auto d = 0.5 * (x - y); right[a] = { d.imag(), -d.real() };
        }
        frame();
        left[0] = left[0].real(); right[0] = right[0].real(); left[(size_t) half] = left[(size_t) half].real(); right[(size_t) half] = right[(size_t) half].real();
        for (int k = 0; k <= half; ++k)
        {
            const auto L = left[(size_t) k], R = right[(size_t) k];
            const size_t a = (size_t) fft.bitReversed (k); re[a] = L.real() - R.imag(); im[a] = L.imag() + R.real();
            if (k > 0 && k < half) { const size_t b = (size_t) fft.bitReversed (n - k); re[b] = L.real() + R.imag(); im[b] = -L.imag() + R.real(); }
        }
        for (int s = 0; s < fft.numStages(); ++s) fft.inverseStage (s, re.data(), im.data());
        const double g = 1.0 / (1.5 * n);
        for (int i = 0; i < n; ++i) { const size_t k = (size_t) ((pos + i) & (n - 1)); outL[k] += re[(size_t) i] * window[(size_t) i] * g; outR[k] += im[(size_t) i] * window[(size_t) i] * g; }
    }
private:
    Fft fft; std::vector<double> inL, inR, outL, outR, re, im, window;
    int n = 0, hop = 0, pos = 0, count = 0;
};

// Holds a spectrum and keeps it sounding: magnitudes stay, phases move at the captured rate.
class SpectralHold
{
public:
    void prepare (int bins) { for (int c = 0; c < 2; ++c) { mag[c].assign ((size_t) bins, 0); phase[c] = step[c] = prev[c] = mag[c]; } level = 0; }
    void reset() noexcept { level = 0; for (int c = 0; c < 2; ++c) { std::fill (prev[c].begin(), prev[c].end(), 0); std::fill (mag[c].begin(), mag[c].end(), 0); } }
    void frame (Stft& s, bool freeze, double blur, double tone, double fadeCoef, double pitch, Rng& rng) noexcept
    {
        const int B = s.bins();
        const bool capture = freeze && ! frozen; frozen = freeze;
        level += ((freeze ? 1.0 : 0.0) - level) * fadeCoef;
        for (int c = 0; c < 2; ++c)
        {
            auto& X = c == 0 ? s.left : s.right;
            for (int k = 0; k < B; ++k)
            {
                const size_t i = (size_t) k; const double m = std::abs (X[i]), a = std::arg (X[i]);
                if (capture) { mag[c][i] = m; step[c][i] = a - prev[c][i]; phase[c][i] = a; }
                prev[c][i] = a;
            }
            if (level < 1e-4 && ! freeze) continue;
            const double ratio = std::exp2 (pitch);
            for (int k = 0; k < B; ++k)
            {
                const size_t i = (size_t) k;
                phase[c][i] = std::remainder (phase[c][i] + step[c][i] * ratio + (ratio != 1.0 ? kTwoPi * k * (ratio - 1.0) * 0.25 : 0.0) + blur * blur * kPi * rng.bi(), kTwoPi);
            }
            for (int k = B; --k >= 0;)
            {
                const double src = k / ratio; const int j = (int) src; double m = 0, p = 0;
                if (j + 1 < B) { m = lerp (mag[c][(size_t) j], mag[c][(size_t) j + 1], src - j); p = phase[c][(size_t) (src - j < 0.5 ? j : j + 1)]; }
                const double t = (double) k / B; if (tone < 1) m *= 1.0 / (1.0 + std::pow (t / (0.02 + tone * tone), 4.0));
                X[(size_t) k] = X[(size_t) k] * (1.0 - level) + std::polar (m, p) * level;
            }
        }
    }
private:
    std::vector<double> mag[2], phase[2], step[2], prev[2]; double level = 0; bool frozen = false;
};
} // namespace qe
