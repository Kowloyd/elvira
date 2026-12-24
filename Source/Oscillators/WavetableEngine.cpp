#include "WavetableEngine.h"
#include <mutex>

namespace qe
{
using Spectrum = std::vector<std::complex<double>>;   // [k] = harmonic k; [0] unused

void MipWave::buildFromSpectrum (const Spectrum& h, const Fft& fft, bool normalise)
{
    data.assign ((size_t) (kStride * kLevels), 0.0f);
    std::vector<std::complex<double>> work ((size_t) kSize);
    double scale = 1.0;

    for (int lvl = 0; lvl < kLevels; ++lvl)
    {
        const int maxH = std::min (512 >> lvl, (int) h.size() - 1);
        std::fill (work.begin(), work.end(), std::complex<double>());
        for (int k = 1; k <= maxH; ++k)
        {
            // Lanczos taper on the top quarter, against Gibbs ringing.
            double w = 1.0;
            if (maxH >= 8 && k > maxH * 3 / 4)
            {
                const double x = (k - maxH * 0.75) / (maxH * 0.25 + 1.0);
                w = 0.5 + 0.5 * std::cos (kPi * x);
            }
            work[(size_t) k] = h[(size_t) k] * w;
        }
        fft.inverse (work.data());

        if (lvl == 0 && normalise)
        {
            double peak = 1e-9;
            for (auto& s : work) peak = std::max (peak, std::abs (s.real()));
            scale = 1.0 / peak;
        }
        float* d = data.data() + (size_t) lvl * kStride;
        for (int i = 0; i < kStride; ++i)
            d[i] = (float) (work[(size_t) ((i - 1 + kSize) % kSize)].real() * scale);
    }
}

void MipWave::buildFromCycle (const double* cycle, const Fft& fft, bool normalise)
{
    std::vector<std::complex<double>> work ((size_t) kSize);
    for (int i = 0; i < kSize; ++i) work[(size_t) i] = cycle[i];
    fft.forward (work.data());
    Spectrum h (513);
    for (int k = 1; k <= 512; ++k) h[(size_t) k] = work[(size_t) k] * (2.0 / kSize);
    buildFromSpectrum (h, fft, normalise);
}

std::shared_ptr<Wavetable> Wavetable::fromAudio (const float* s, int n, int frameSize)
{
    if (s == nullptr || frameSize < 16 || n < 16) return {};
    frameSize = std::min (frameSize, n);
    const int frames = std::min (64, std::max (1, n / frameSize));
    Fft fft; fft.setSize (MipWave::kSize);
    auto wt = std::make_shared<Wavetable>();
    wt->frames.resize ((size_t) frames);
    std::vector<double> cycle ((size_t) MipWave::kSize);
    for (int f = 0; f < frames; ++f)
    {
        const float* src = s + (ptrdiff_t) f * frameSize;
        for (int i = 0; i < MipWave::kSize; ++i)
        {
            const double p = (double) i * frameSize / MipWave::kSize;
            const int a = (int) p, b = (a + 1) % frameSize;
            const double va = std::isfinite (src[a]) ? src[a] : 0.0, vb = std::isfinite (src[b]) ? src[b] : 0.0;
            cycle[(size_t) i] = lerp (va, vb, p - a);
        }
        wt->frames[(size_t) f].buildFromCycle (cycle.data(), fft, true);
    }
    return wt;
}

static std::complex<double> sinPart (double amp) { return { 0.0, -amp }; }   // amp * sin(k x)

SharedTables::SharedTables()
{
    Fft fft; fft.setSize (MipWave::kSize);

    Spectrum sine (513), tri (513), saw (513), sqr (513);
    sine[1] = sinPart (1.0);
    for (int k = 1; k <= 512; ++k)
    {
        saw[(size_t) k] = sinPart ((k % 2 ? 1.0 : -1.0) * 2.0 / (kPi * k));       // rising ramp, jump at phase 0.5
        if (k % 2)
        {
            sqr[(size_t) k] = sinPart (4.0 / (kPi * k));
            tri[(size_t) k] = sinPart ((k % 4 == 1 ? 1.0 : -1.0) * 8.0 / (kPi * kPi * k * k));
        }
    }
    classic[Sine].buildFromSpectrum (sine, fft, false);
    classic[Triangle].buildFromSpectrum (tri, fft, false);
    classic[Saw].buildFromSpectrum (saw, fft, false);
    classic[Square].buildFromSpectrum (sqr, fft, false);

    constexpr int kFrames = 16;
    Rng rng;
    for (int t = 0; t < 5; ++t)
    {
        rng.seed ((uint64_t) t + 77);
        double rndPh[513]; for (auto& p : rndPh) p = rng.uni() * kTwoPi;
        double rndAmp[513]; for (auto& p : rndAmp) p = rng.uni();
        factory[t].frames.resize (kFrames);
        for (int f = 0; f < kFrames; ++f)
        {
            const double x = f / (kFrames - 1.0);
            Spectrum h (513);
            for (int k = 1; k <= 512; ++k)
            {
                double a = 0, ph = 0;
                switch (t)
                {
                    case 0:  // Sweep: a resonant peak climbing through a saw
                    {
                        const double c = 1.0 + 63.0 * x * x;
                        a = (1.0 / k) * (k <= c ? 1.0 : std::exp (-(k - c) * 0.35)) + 0.5 * std::exp (-0.5 * std::pow ((k - c) / (1.0 + c * 0.08), 2.0)) * (x > 0 ? 1 : 0);
                        break;
                    }
                    case 1:  // Vocal: moving formants over a 110 Hz-like source
                    {
                        static const double F[5][3] = { { 730, 1090, 2440 }, { 530, 1840, 2480 }, { 270, 2290, 3010 }, { 570, 840, 2410 }, { 300, 870, 2240 } };
                        const double p = x * 4; const int i = std::min ((int) p, 3); const double u = p - i;
                        const double hz = k * 130.0;
                        a = 0.02 / k;
                        for (int m = 0; m < 3; ++m)
                        {
                            const double c = lerp (F[i][m], F[i + 1][m], u), bw = 70.0 + 40.0 * m;
                            a += (m == 0 ? 1.0 : m == 1 ? 0.6 : 0.35) / (1.0 + std::pow ((hz - c) / bw, 2.0));
                        }
                        ph = rndPh[k] * 0.3;
                        break;
                    }
                    case 2:  // Metal: sparse random partials that shift upward
                        a = (std::fmod (rndAmp[k] * 7.0 + x * 1.5, 1.0) > 0.72 ? 1.0 : 0.03) / std::pow (k, 0.65) * (k < 160 ? 1 : 0);
                        if (k == 1) a = 0.8;
                        ph = rndPh[k];
                        break;
                    case 3:  // Digital: binary masks over the harmonics
                        a = (((k * (1 + f)) ^ (k >> 1)) & 5) ? 0.12 / k : 1.0 / k;
                        ph = ((k >> 2) & 1) ? kPi : 0;
                        break;
                    default: // Organ: octave and fifth ranks fading in
                    {
                        static const int rank[8] = { 1, 2, 3, 4, 6, 8, 12, 16 };
                        for (int r = 0; r < 8; ++r)
                            if (rank[r] == k) a = r == 0 ? 1.0 : clamp (x * 8.0 - r + 1.0, 0.0, 1.0) * 0.7 / std::sqrt ((double) r + 1);
                        break;
                    }
                }
                h[(size_t) k] = std::polar (a, ph - kPi / 2);
            }
            factory[t].frames[(size_t) f].buildFromSpectrum (h, fft, true);
        }
    }

    // Four-second source textures for the granular oscillator, all at C3.
    for (int t = 0; t < 3; ++t)
    {
        const int n = (int) (kGrainRate * 4);
        std::vector<double> acc ((size_t) n, 0.0);
        rng.seed ((uint64_t) t + 500);
        const int partials = t == 0 ? 18 : t == 1 ? 30 : 24;
        for (int k = 1; k <= partials; ++k)
        {
            double f = kGrainRoot * k, amp = 1.0 / k, amRate = 0.1 + rng.uni() * 0.7, amPh = rng.uni() * kTwoPi;
            if (t == 0) { f = kGrainRoot * k * (1.0 + 0.0009 * k * k); amp = 1.0 / std::pow (k, 0.8); }
            if (t == 1) { const double hz = f; amp = 0.15 / k + 1.0 / (1 + std::pow ((hz - 600) / 140, 2.0)) + 0.5 / (1 + std::pow ((hz - 1100) / 160, 2.0)); amRate = 3 + rng.uni() * 3; }
            if (t == 2) { f = kGrainRoot * std::pow (k, 1.17); amRate = 1 + rng.uni() * 9; }
            std::complex<double> z = std::polar (1.0, rng.uni() * kTwoPi), w = std::polar (1.0, kTwoPi * f / kGrainRate);
            std::complex<double> m = std::polar (1.0, amPh), mw = std::polar (1.0, kTwoPi * amRate / kGrainRate);
            const double depth = t == 1 ? 0.3 : 0.8;
            for (int i = 0; i < n; ++i)
            {
                acc[(size_t) i] += amp * z.imag() * (1.0 - depth * (0.5 + 0.5 * m.real()));
                z *= w; m *= mw;
            }
        }
        double peak = 1e-9;
        for (double v : acc) peak = std::max (peak, std::abs (v));
        grainSource[t].resize ((size_t) n);
        for (int i = 0; i < n; ++i) grainSource[t][(size_t) i] = (float) (acc[(size_t) i] / peak);
    }
}

std::shared_ptr<const SharedTables> SharedTables::get()
{
    static std::mutex m;
    static std::weak_ptr<const SharedTables> weak;
    const std::lock_guard<std::mutex> lock (m);
    if (auto p = weak.lock()) return p;
    auto p = std::make_shared<const SharedTables>();
    weak = p;
    return p;
}
} // namespace qe
