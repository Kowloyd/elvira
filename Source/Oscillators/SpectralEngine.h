#pragma once
#include "../Core/Math.h"
#include <array>

namespace qe
{
// Inverse-FFT synthesis: each partial is drawn into the spectrum as the main lobe
// of a Hann window, then frames are overlap-added at 75 %. Up to 256 partials cost
// little more than one FFT per hop.
class SpectralEngine
{
public:
    static constexpr int kMaxPartials = 256;
    struct Settings { double tilt = 0.5, blur = 0.2, peak = 0, stretch = 0; };

    static int frameSize (double fs) { int n = 512; while (n < fs * 0.03) n <<= 1; return n; }

    void prepare (int maxFrame)
    {
        re.assign ((size_t) maxFrame, 0.0); im.assign ((size_t) maxFrame, 0.0);
        olaL.assign ((size_t) maxFrame, 0.0); olaR.assign ((size_t) maxFrame, 0.0);
    }

    void start (const Fft* f, Rng& rng) noexcept
    {
        fft = f; n = f->getSize(); hop = n / 4; pos = 0; fresh = true;
        std::fill (olaL.begin(), olaL.begin() + n, 0.0);
        std::fill (olaR.begin(), olaR.begin() + n, 0.0);
        for (auto& p : ph) p = rng.uni();
    }

    void update (const Settings& s, double i, double fs) noexcept { set = s; inc = i; sampleRate = fs; }

    void process (Rng& rng, double& l, double& r) noexcept
    {
        if (fresh)
        {
            // Fill the overlap at note start, so the sound begins at full level.
            fresh = false;
            beginFrame();
            for (int k = 0; k < 4; ++k) { finishFrame (rng); if (k < 3) advance(); }
            pos = 0;
        }
        else if (pos == hop) { advance(); finishFrame (rng); pos = 0; }

        // The next frame is prepared in small slices across the hop, so eight voices
        // never land their FFTs in the same audio block.
        if ((pos & (hop / 16 - 1)) == 0) slice (rng);

        l = olaL[(size_t) pos]; r = olaR[(size_t) pos];
        ++pos;
    }

private:
    static constexpr int kPartialSlices = 4;

    void advance() noexcept
    {
        std::copy (olaL.begin() + hop, olaL.begin() + n, olaL.begin());
        std::copy (olaR.begin() + hop, olaR.begin() + n, olaR.begin());
        std::fill (olaL.begin() + n - hop, olaL.begin() + n, 0.0);
        std::fill (olaR.begin() + n - hop, olaR.begin() + n, 0.0);
    }

    void beginFrame() noexcept
    {
        std::fill (re.begin(), re.begin() + n, 0.0);
        std::fill (im.begin(), im.begin() + n, 0.0);
        stepIndex = 0; energy = 0;
    }

    int numSteps() const noexcept { return kPartialSlices + (fft->numStages() + 1) / 2; }

    void slice (Rng& rng) noexcept
    {
        if (stepIndex >= numSteps()) return;
        if (stepIndex < kPartialSlices) partials (stepIndex * kMaxPartials / kPartialSlices + 1, (stepIndex + 1) * kMaxPartials / kPartialSlices, rng);
        else
        {
            const int s = (stepIndex - kPartialSlices) * 2;
            fft->inverseStage (s, re.data(), im.data());
            if (s + 1 < fft->numStages()) fft->inverseStage (s + 1, re.data(), im.data());
        }
        ++stepIndex;
    }

    void finishFrame (Rng& rng) noexcept
    {
        while (stepIndex < numSteps()) slice (rng);
        const double g = energy > 0 ? 0.5 * 0.85 / std::sqrt (std::max (energy, 0.2)) : 0.0;   // 0.5: four Hann windows sum to 2
        const double c = std::cos (set.blur * kPi / 2), s = std::sin (set.blur * kPi / 2);
        for (int i = 0; i < n; ++i)
        {
            olaL[(size_t) i] += g * re[(size_t) i];
            olaR[(size_t) i] += g * (re[(size_t) i] * c + im[(size_t) i] * s);   // quadrature gives width that still sums to mono
        }
        beginFrame();
    }

    void partials (int from, int to, Rng& rng) noexcept
    {
        const double limit = std::min (0.47, 20000.0 / sampleRate);
        const double slope = lerp (0.2, 2.0, set.tilt);
        const double peakHz = 200.0 * std::exp2 (set.peak * 5.5);
        for (int k = from; k <= to; ++k)
        {
            const double f = inc * std::pow (k, 1.0 + 0.2 * set.stretch);
            if (f >= limit) break;
            double a = std::pow (k, -slope);
            if (set.peak > 0) { const double q = (f * sampleRate - peakHz) / (0.18 * peakHz); a = a * 0.35 + 0.9 * std::exp (-q * q); }
            a *= 1.0 - set.blur * 0.7 * rng.uni();
            energy += a * a;
            auto& p = ph[(size_t) k - 1];
            p = wrap01 (p + f * hop + set.blur * set.blur * 0.5 * rng.bi());
            addLobe (f * n, std::polar (a, kTwoPi * p));
        }
    }

    void addLobe (double bin, std::complex<double> amp) noexcept
    {
        const int c = (int) std::lround (bin);
        const double sn = std::sin (kPi * (bin - c));
        for (int k = std::max (1, c - 5); k <= std::min (n / 2 - 1, c + 5); ++k)
        {
            const double d = bin - k;
            double h;
            if (std::abs (d) < 1e-6) h = 0.5;
            else if (std::abs (std::abs (d) - 1.0) < 1e-6) h = 0.25;
            else h = 0.5 * (((k - c) & 1) ? -sn : sn) / (kPi * d * (1.0 - d * d));
            if (k & 1) h = -h;
            const size_t i = (size_t) fft->bitReversed (k);
            re[i] += amp.real() * h; im[i] += amp.imag() * h;
        }
    }

    Settings set;
    const Fft* fft = nullptr;
    std::vector<double> re, im, olaL, olaR;
    std::array<double, kMaxPartials> ph {};
    double inc = 0.001, sampleRate = 48000, energy = 0;
    int n = 0, hop = 0, pos = 0, stepIndex = 0;
    bool fresh = true;
};
} // namespace qe
