#pragma once
#include "DspBlocks.h"

namespace qe
{
// Sixteen-line feedback delay network with input diffusion, modulated delays and separate
// low and high decay. Hall, Shimmer and Dark differ in tuning, diffusion and what sits in the loop.
class Reverb
{
public:
    enum Type { Hall, Shimmer, Dark };
    struct Settings { double size = 0.6, decay = 2, tone = 0.6, preDelay = 0.02, motion = 0.4, shimmer = 0, interval = 12, lowBoost = 0; };

    void prepare (double sampleRate, Type t)
    {
        fs = sampleRate; type = t;
        static constexpr double ms[kLines] = { 29.7, 33.1, 37.9, 41.3, 45.7, 49.9, 53.3, 58.9, 63.1, 68.3, 73.7, 79.1, 84.7, 90.1, 96.7, 103.9 };
        const double scale = t == Hall ? 1.0 : t == Shimmer ? 1.15 : 1.45;
        for (int i = 0; i < kLines; ++i) { base[i] = ms[i] * 0.001 * fs * scale; int n = 64; while (n < base[i] * 1.7 + 200) n <<= 1; line[i].assign ((size_t) n, 0.0f); phase[i] = i / (double) kLines; }
        static constexpr double dm[8] = { 4.77, 3.59, 12.73, 9.31, 5.31, 4.13, 11.17, 8.43 };
        for (int i = 0; i < 8; ++i) diff[i].assign ((size_t) (dm[i] * 0.001 * fs * (t == Dark ? 1.8 : 1.2)) + 1, 0.0f);
        pre.prepare ((int) (fs * 0.3)); pitch.prepare ((int) (fs * 0.2)); clear();
    }
    void clear() noexcept
    {
        age = 0;   // the long lines count as silent from now on; see StereoDelay
        for (auto& d : diff) std::fill (d.begin(), d.end(), 0.0f);
        pre.clear(); pitch.clear(); heads.reset(); pos = 0; for (auto& p : dpos) p = 0; for (auto* f : { low, high, dcf }) std::fill (f, f + kLines, 0.0); sizeNow = preNow = -1; shL = shR = 0;
    }

    void process (const Settings& s, double* l, double* r, int n) noexcept
    {
        const double sizeTo = lerp (0.45, 1.6, s.size);
        if (sizeNow < 0) { sizeNow = sizeTo; preNow = s.preDelay * fs; }
        const double hiHz = type == Dark ? lerp (9000.0, 900.0, s.tone) : lerp (1800.0, 16000.0, s.tone), hc = OnePole::coef (hiHz, fs), lc = OnePole::coef (type == Dark ? 220.0 : 160.0, fs), dc = OnePole::coef (12, fs);
        double g[kLines], gl[kLines];
        for (int i = 0; i < kLines; ++i)
        {
            const double loop = base[i] * sizeNow / fs;
            g[i] = std::pow (0.001, loop / s.decay); gl[i] = std::pow (0.001, loop / (s.decay * (1.0 + s.lowBoost)));   // low frequencies may ring longer
        }
        const double dep = s.motion * (type == Dark ? 0.0016 : 0.0007) * fs, ratio = std::exp2 (s.interval / 12), win = 0.06 * fs, k = type == Dark ? 0.72 : 0.65;
        // The slow movement of the lines is calculated at both ends of the block and straight in between.
        double sway[kLines], swayStep[kLines];
        for (int i = 0; i < kLines; ++i) { const double inc = (type == Dark ? 0.11 : 0.37) * (1 + 0.083 * i) / fs; sway[i] = dep * fastSin (phase[i]) + dep; phase[i] = wrap01 (phase[i] + inc * n); swayStep[i] = (dep * fastSin (phase[i]) + dep - sway[i]) / n; }

        for (int t = 0; t < n; ++t)
        {
            sizeNow += (sizeTo - sizeNow) * 0.00003 * 48000 / fs; preNow += (s.preDelay * fs - preNow) * 0.0002;
            pre.write (l[t], r[t]);
            double a = pre.read (0, preNow), b = pre.read (1, preNow);
            for (int d = 0; d < 4; ++d) { a = allpass (d, a, k); b = allpass (d + 4, b, k); }
            if (type == Shimmer)
            {
                // The tail is pitch-shifted and fed back into the input, so it climbs with every pass.
                pitch.write (tailL, tailR); heads.advance (pitch, ratio, win); const double amt = s.shimmer * 0.62;
                a += softSat (heads.read (pitch, 0) * amt); b += softSat (heads.read (pitch, 1) * amt);
            }
            double x[kLines], y[kLines];
            for (int i = 0; i < kLines; ++i)
            {
                sway[i] += swayStep[i];
                y[i] = readLine (i, clamp (base[i] * sizeNow + sway[i], 2.0, (double) line[i].size() - 4.0));
            }
            for (int i = 0; i < kLines; i += 2)
            {
                V2 h = V2::load (high + i), lo = V2::load (low + i); h += V2 (hc) * (V2::load (y + i) - h); lo += V2 (lc) * (h - lo); h.store (high + i); lo.store (low + i);
                ((h - lo) * V2::load (g + i) + lo * V2::load (gl + i)).store (x + i);
            }
            double outL = 0, outR = 0;
            for (int i = 0; i < kLines; ++i) { static constexpr int sL[kLines] = { 1, -1, 1, 1, -1, 1, -1, -1, 1, 1, -1, 1, 1, -1, -1, 1 }; ((i & 1) ? outR : outL) += x[i] * sL[i]; }
            tailL = outL * 0.35; tailR = outR * 0.35;
            hadamard (x);
            for (int i = 0; i < kLines; ++i)
            {
                const double in = ((i & 1) ? b : a) * ((i & 2) ? -0.35 : 0.35);
                const double z = x[i] + in; dcf[i] += dc * (z - dcf[i]);
                line[i][(size_t) (pos & (int) (line[i].size() - 1))] = (float) (z - dcf[i]);
            }
            ++pos; if (age < (1 << 28)) ++age;
            l[t] = tailL * 1.5; r[t] = tailR * 1.5;
        }
    }

private:
    static constexpr int kLines = 16;
    static void hadamard (double* x) noexcept   // energy-preserving mixing of all lines
    {
        for (int i = 0; i < kLines; i += 2) { const double a = x[i], b = x[i + 1]; x[i] = a + b; x[i + 1] = a - b; }
        for (int h = 2; h < kLines; h <<= 1) for (int i = 0; i < kLines; i += 2 * h) for (int j = i; j < i + h; j += 2) { const V2 a = V2::load (x + j), b = V2::load (x + j + h); (a + b).store (x + j); (a - b).store (x + j + h); }
        for (int i = 0; i < kLines; ++i) x[i] *= 0.25;
    }
    double readLine (int i, double d) const noexcept
    {
        const auto& b = line[i]; const int m = (int) b.size() - 1, k = (int) d; const double t = d - k;
        if (k + 2 >= age)   // reaches back beyond the last clear()
        {
            auto at = [&] (int j) { return j <= age && j > 0 ? (double) b[(size_t) ((pos - j) & m)] : 0.0; };
            const double ym = at (k - 1), y0 = at (k), y1 = at (k + 1), y2 = at (k + 2), c1 = 0.5 * (y1 - ym), c2 = ym - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
            return ((c3 * t + c2) * t + c1) * t + y0;
        }
        const double ym = b[(size_t) ((pos - k + 1) & m)], y0 = b[(size_t) ((pos - k) & m)], y1 = b[(size_t) ((pos - k - 1) & m)], y2 = b[(size_t) ((pos - k - 2) & m)];
        const double c1 = 0.5 * (y1 - ym), c2 = ym - 2.5 * y0 + 2 * y1 - 0.5 * y2, c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }
    double allpass (int i, double x, double k) noexcept { auto& b = diff[i]; auto& p = dpos[i]; const double z = b[(size_t) p], y = z - k * x; b[(size_t) p] = (float) (x + k * y); if (++p >= (int) b.size()) p = 0; return y; }

    double fs = 48000; Type type = Hall;
    std::array<std::vector<float>, kLines> line; std::array<std::vector<float>, 8> diff; std::array<int, 8> dpos {};
    double base[kLines] {}, phase[kLines] {}, low[kLines] {}, high[kLines] {}, dcf[kLines] {};
    StereoDelay pre, pitch; PitchHeads heads; int pos = 0, age = 0; double sizeNow = -1, preNow = -1, tailL = 0, tailR = 0, shL = 0, shR = 0;
};
} // namespace qe
