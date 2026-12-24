#pragma once
#include "../Core/Math.h"
#include <memory>
#include <vector>

namespace qe
{
// One waveform stored at 10 band limits: level 0 holds 512 harmonics, level 9 holds one.
class MipWave
{
public:
    static constexpr int kSize = 2048;
    static constexpr int kLevels = 10;

    void buildFromSpectrum (const std::vector<std::complex<double>>& harmonics, const Fft&, bool normalise);
    void buildFromCycle (const double* cycle, const Fft&, bool normalise);

    // |increment| in cycles per sample decides how many harmonics fit below Nyquist.
    static int levelFor (double inc) noexcept
    {
        const double x = std::abs (inc) * 1024.0; if (! (x > 1.0)) return 0;
        uint64_t bits; std::memcpy (&bits, &x, sizeof bits);   // the logarithm, rounded up, is in the exponent
        const int lvl = std::min ((int) (bits >> 52) - 1023 + ((bits & 0xFFFFFFFFFFFFFull) != 0), kLevels - 1);
        return lvl;
    }

    double read (int level, double phase01) const noexcept
    {
        const double p = phase01 * kSize;
        const int i = (int) p;
        const double t = p - i;
        const float* d = data.data() + (size_t) level * kStride + (i & (kSize - 1)) + 1;
        const double ym = d[-1], y0 = d[0], y1 = d[1], y2 = d[2];
        const double c1 = 0.5 * (y1 - ym);
        const double c2 = ym - 2.5 * y0 + 2.0 * y1 - 0.5 * y2;
        const double c3 = 0.5 * (y2 - ym) + 1.5 * (y0 - y1);
        return ((c3 * t + c2) * t + c1) * t + y0;
    }

private:
    static constexpr int kStride = kSize + 4;
    std::vector<float> data;
};

struct Wavetable
{
    std::vector<MipWave> frames;

    double read (int level, double phase, double pos) const noexcept
    {
        const int n = (int) frames.size();
        if (n == 0) return 0.0;
        const double p = clamp (pos, 0.0, 1.0) * (n - 1);
        const int i = std::min ((int) p, n - 1), j = std::min (i + 1, n - 1);
        const double a = frames[(size_t) i].read (level, phase);
        return i == j ? a : lerp (a, frames[(size_t) j].read (level, phase), p - i);
    }

    // Splits audio into single cycles of frameSize samples (up to 64 frames).
    static std::shared_ptr<Wavetable> fromAudio (const float* samples, int numSamples, int frameSize);
};

// Read-only data shared by all plugin instances in the process.
struct SharedTables
{
    enum { Sine, Triangle, Saw, Square, numClassic };
    MipWave classic[numClassic];
    Wavetable factory[5];
    static constexpr double kGrainRate = 48000.0;
    static constexpr double kGrainRoot = 130.8127826502993;  // C3
    std::vector<float> grainSource[3];

    static std::shared_ptr<const SharedTables> get();
    SharedTables();
};
} // namespace qe
