// Self-contained DSP tests: no JUCE, no test framework.
// Run with no arguments for all tests, or with part of a test name to filter.
#include "Core/SynthEngine.h"
#include "Oscillators/WavetableEditing.h"
#include "Performance/Randomizer.h"
#include "Presets/StarterPatches.h"
#include <chrono>
#include <memory>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <new>

using namespace qe;

#if defined(__GNUC__) && ! defined(__clang__)
 #pragma GCC diagnostic ignored "-Wmismatched-new-delete"
#endif

// Counts heap use, to prove that audio processing never allocates.
static std::atomic<long> gAllocs { 0 };
void* operator new (std::size_t n) { ++gAllocs; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

static int gChecks = 0, gFailed = 0;
static const char* gTest = "";
#define CHECK(cond, ...) do { ++gChecks; if (! (cond)) { ++gFailed; std::printf ("  FAIL %s:%d [%s] ", gTest, __LINE__, #cond); std::printf (__VA_ARGS__); std::printf ("\n"); } } while (0)

static const double kRates[] = { 44100, 48000, 88200, 96000, 176400, 192000 };

struct Audio
{
    std::vector<double> l, r;
    double peak (size_t from = 0) const { double p = 0; for (size_t i = from; i < l.size(); ++i) p = std::max ({ p, std::abs (l[i]), std::abs (r[i]) }); return p; }
    double rms (size_t from = 0, size_t to = 0) const { if (! to) to = l.size(); double s = 0; for (size_t i = from; i < to; ++i) s += l[i] * l[i]; return std::sqrt (s / (double) std::max<size_t> (1, to - from)); }
    bool finite() const { for (size_t i = 0; i < l.size(); ++i) if (! std::isfinite (l[i]) || ! std::isfinite (r[i])) return false; return true; }
};

static Audio render (SynthEngine& e, double seconds, double fs, std::vector<Event> ev = {}, int block = 256)
{
    Audio a; const size_t n = (size_t) (seconds * fs);
    a.l.resize (n); a.r.resize (n);
    size_t k = 0;
    std::vector<Event> now; now.reserve (ev.size() + 1);
    for (size_t p = 0; p < n; p += (size_t) block)
    {
        const int m = (int) std::min<size_t> ((size_t) block, n - p);
        now.clear();
        while (k < ev.size() && ev[k].offset < (int) p + m) { auto x = ev[k++]; x.offset -= (int) p; now.push_back (x); }
        e.process (a.l.data() + p, a.r.data() + p, m, now.data(), (int) now.size());
    }
    return a;
}

static Event on (int note, double t = 0, double fs = 48000, double vel = 1, int ch = 0) { return { Event::NoteOn, (int) (t * fs), ch, note, vel }; }
static Event off (int note, double t, double fs = 48000, int ch = 0) { return { Event::NoteOff, (int) (t * fs), ch, note, 0 }; }

// Plain sine through an open filter: the basis for measurements.
static void sinePatch (ParamSnapshot& p)
{
    p.reset();
    p.setAllVoices (VP::aWave, 0); p.setAllVoices (VP::aRand, 0); p.setAllVoices (VP::aeSustain, 1);
    p.setAllVoices (VP::aeAttack, 0.001); p.setAllVoices (VP::aeVel, 0); p.setAllVoices (VP::fSat, 0);
}

// Hann-windowed magnitude at one frequency (single-bin DFT), scaled to sine amplitude.
static double toneLevel (const std::vector<double>& x, size_t from, size_t n, double hz, double fs)
{
    std::complex<double> s = 0;
    for (size_t i = 0; i < n; ++i) s += x[from + i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) n)) * std::polar (1.0, -kTwoPi * hz * (double) i / fs);
    return 4.0 * std::abs (s) / (double) n;
}

// Frequency from the phase advance between two windows, accurate to far below a cent.
static double measureHz (const std::vector<double>& x, double guess, double fs, size_t from)
{
    const size_t n = (size_t) (0.4 * fs), hop = (size_t) (0.002 * fs);
    auto ph = [&] (size_t o) { std::complex<double> s = 0; for (size_t i = 0; i < n; ++i) s += x[from + o + i] * (0.5 - 0.5 * std::cos (kTwoPi * (double) i / (double) n)) * std::polar (1.0, -kTwoPi * guess * (double) i / fs); return std::arg (s); };
    double d = ph (hop) - ph (0) - kTwoPi * guess * (double) hop / fs;
    d -= kTwoPi * std::round (d / kTwoPi);
    return guess + d * fs / (kTwoPi * (double) hop);
}
static double cents (double a, double b) { return 1200 * std::log2 (a / b); }
// Bessel function of the first kind (power series). besselJ is missing on macOS.
static double besselJ (int k, double x)
{
    double term = 1; for (int i = 1; i <= k; ++i) term *= x / 2 / i;
    double sum = term;
    for (int m = 1; m < 30; ++m) { term *= -(x * x / 4) / (m * (double) (m + k)); sum += term; }
    return sum;
}
static double dB (double x) { return 20 * std::log10 (std::max (x, 1e-12)); }

//==============================================================================
static void testParameterTable()
{
    std::vector<std::string> ids;
    auto check = [&] (const ParamDef& d)
    {
        CHECK (d.min < d.max && d.def >= d.min && d.def <= d.max, "%s range", d.id);
        CHECK (d.centre == 0 || (d.centre > d.min && d.centre < d.max), "%s centre", d.id);
        if (d.kind == Kind::Choice) CHECK ((int) splitChoices (d.choices).size() == (int) d.max + 1, "%s choices", d.id);
        CHECK (std::find (ids.begin(), ids.end(), d.id) == ids.end(), "%s duplicate", d.id);
        ids.emplace_back (d.id);
    };
    for (auto& d : voiceParams) check (d);
    for (auto& d : globalParams) check (d);
    std::printf ("  %d parameters per voice, %d global, %d in total\n", VP::count, GP::count, VP::count * 8 + GP::count);
    for (auto& p : starterPatches())
    {
        for (auto& s : p.voice)  { const int i = findVoiceParam (s.id);  CHECK (i >= 0 && s.value >= voiceParams[(size_t) i].min && s.value <= voiceParams[(size_t) i].max, "%s: %s", p.name, s.id); }
        for (auto& s : p.global) { const int i = findGlobalParam (s.id); CHECK (i >= 0 && s.value >= globalParams[(size_t) i].min && s.value <= globalParams[(size_t) i].max, "%s: %s", p.name, s.id); }
        for (auto& v : p.perVoice) for (auto& s : v) CHECK (findVoiceParam (s.id) >= 0, "%s: %s", p.name, s.id);
    }
}

static void testFrequencyAccuracy()
{
    double worst = 0;
    for (double fs : kRates)
        for (int wave : { 0, 2, 5, 6, 7, 8, 9 })
            for (int note : { 33, 69, 96 })
            {
                SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aWave, wave); e.params.setAllVoices (VP::aHarm, 0.3); e.prepare (fs);
                const auto a = render (e, 0.7, fs, { on (note) });
                const double want = 440 * std::exp2 ((note - 69) / 12.0), got = measureHz (a.l, want, fs, (size_t) (0.2 * fs));
                worst = std::max (worst, std::abs (cents (got, want)));
                CHECK (std::abs (cents (got, want)) < 0.1, "wave %d note %d at %.0f: %.3f cents", wave, note, fs, cents (got, want));
            }
    std::printf ("  worst pitch error %.1e cents over 126 cases\n", worst);
}

static void testAllOscillatorTypes()
{
    for (double fs : { 44100.0, 192000.0 })
    {
        for (int w = 0; w < 10; ++w) for (int t = 0; t < (w == 6 ? 5 : 1); ++t)
        {
            SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aWave, w); e.params.setAllVoices (VP::aTable, t); e.params.setAllVoices (VP::aHarm, 0.5); e.params.setAllVoices (VP::aMorph, 0.4); e.params.setAllVoices (VP::aWtPos, 0.5); e.prepare (fs);
            const auto a = render (e, 0.5, fs, { on (57) });
            CHECK (a.finite() && a.rms (4800) > 0.03 && a.peak() < 0.8, "A wave %d table %d rms %.3f peak %.3f", w, t, a.rms (4800), a.peak());
        }
        for (int c = 0; c < 6; ++c) for (int sub = 0; sub < (c == 1 ? 5 : c == 2 ? 4 : 1); ++sub)
        {
            SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aLevel, c == 2 && sub == 3 ? 0.001 : 0); e.params.setAllVoices (VP::cLevel, 0.8);
            e.params.setAllVoices (VP::cType, c); e.params.setAllVoices (VP::cNoise, sub); e.params.setAllVoices (VP::gSource, sub); e.params.setAllVoices (VP::rExcite, 0.5); e.prepare (fs);
            const auto a = render (e, 1.0, fs, { on (57) });
            CHECK (a.finite() && a.rms ((size_t) (0.3 * fs)) > 0.015 && a.peak() < 0.9, "C type %d/%d rms %.3f peak %.3f", c, sub, a.rms ((size_t) (0.3 * fs)), a.peak());
        }
    }
    // Pitched C types follow the keyboard.
    for (int c : { 0, 3, 4, 5 })
    {
        SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aLevel, 0); e.params.setAllVoices (VP::cLevel, 0.8); e.params.setAllVoices (VP::cType, c);
        e.params.setAllVoices (VP::sBlur, 0); e.params.setAllVoices (VP::fAmount, 0.1); e.prepare (48000);
        const auto a = render (e, 0.8, 48000, { on (64) });
        const double want = 440 * std::exp2 (-5 / 12.0), got = measureHz (a.l, want, 48000, 12000);
        CHECK (std::abs (cents (got, want)) < 1.5, "C type %d off by %.2f cents", c, cents (got, want));
    }
}

static void testAliasing()
{
    // Energy that is not on a harmonic of a high saw, relative to the fundamental.
    static const char* names[] = { "Eco", "Normal", "High", "Ultra" };
    for (int q = 0; q < 4; ++q)
    {
        SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aWave, 2); e.params.global[GP::gQuality] = q; e.prepare (48000);
        const int note = 101; const double f0 = 440 * std::exp2 ((note - 69) / 12.0);
        const auto a = render (e, 0.5, 48000, { on (note) });
        const double ref = toneLevel (a.l, 8000, 16384, f0, 48000);
        double worst = 0;
        for (double f = 100; f < 20000; f += 37.3) { const double h = std::round (f / f0) * f0; if (std::abs (f - h) > 40) worst = std::max (worst, toneLevel (a.l, 8000, 16384, f, 48000)); }
        std::printf ("  saw at %.0f Hz, %s: worst alias %.1f dB\n", f0, names[q], dB (worst / ref));
        CHECK (dB (worst / ref) < -70, "quality %d", q);
    }
    // Decimator: 26 kHz at 96 kHz must not fold down to 22 kHz; 18 kHz must pass.
    Decimator d; d.setFactor (2);
    for (double f : { 18000.0, 26500.0 })
    {
        d.reset(); double pk = 0;
        for (int i = 0; i < 4000; ++i) { V2 x[2] = { { std::sin (kTwoPi * f * (2 * i) / 96000), 0.0 }, { std::sin (kTwoPi * f * (2 * i + 1) / 96000), 0.0 } }; const V2 y = d.process (x); if (i > 500) pk = std::max ({ pk, std::abs (y.a()), std::abs (y.b()) * 1e6 }); }   // the right side stays silent
        if (f < 20000) CHECK (std::abs (dB (pk)) < 0.05, "pass band %.3f dB", dB (pk)); else CHECK (dB (pk) < -75, "stop band %.1f dB", dB (pk));
    }
}

// The fast replacements against the library, and delays that are cleared without being filled.
static void testFastMath()
{
    double e = 0, si = 0, th = 0, ta = 0; bool rounding = true;
    for (double x = -40; x < 40; x += 0.000731) { e = std::max (e, std::abs (fastExp2 (x) / std::exp2 (x) - 1)); si = std::max (si, std::abs (fastSin (x) - std::sin (kTwoPi * std::remainder (x, 1.0)))); th = std::max (th, std::abs (exactTanh (x * 0.3) - std::tanh (x * 0.3))); rounding &= fastFloor (x) == std::floor (x) && fastRound (x) == std::round (x); }
    for (double x : { 0.0, -0.0, 0.5, -0.5, 1.0, -1.0, 2.5, -2.5, 1e9 + 0.5, -1e9 - 0.5, 0.49999999999999994, -1e-300 }) rounding &= fastFloor (x) == std::floor (x) && fastRound (x) == std::round (x);
    for (double x = 0.0001; x < 1.45; x += 0.00013) ta = std::max (ta, std::abs (fastTan (x) / std::tan (x) - 1));
    CHECK (e < 1e-9 && si < 1e-9 && th < 1e-9 && ta < 1e-9 && rounding, "exp2 %.1e, sin %.1e, tanh %.1e, tan %.1e, rounding %d", e, si, th, ta, rounding);
    for (double inc = 1e-6; inc < 2; inc *= 1.0007) { int lvl = 0; double top = 512 * inc; while (top > 0.5 && lvl < MipWave::kLevels - 1) { top *= 0.5; ++lvl; } if (MipWave::levelFor (inc) != lvl || MipWave::levelFor (-inc) != lvl) { CHECK (false, "level for %g", inc); break; } }
    for (int l = 0; l < 10; ++l) CHECK (MipWave::levelFor (std::exp2 (l - 10)) == l, "level at the edge %d", l);

    StereoDelay a, b; a.prepare (500); b.prepare (500); Rng r; for (int i = 0; i < 1500; ++i) a.write (r.bi(), r.bi()); a.clear(); double d = 0;   // a: used, then cleared; b: new
    for (int i = 0; i < 1500; ++i) { const double x = r.bi(), y = r.bi(); a.write (x, y); b.write (x, y); for (double t : { 0.0, 0.4, 1.7, 5.5, 60.25, 333.9, 499.0 }) d = std::max ({ d, std::abs (a.read (0, t) - b.read (0, t)), std::abs (a.read (1, t) - b.read (1, t)), std::abs (a.at (0, a.head() - t) - b.at (0, b.head() - t)) }); }
    CHECK (d < 1e-9, "a cleared delay differs from a new one by %g", d);
    auto one = std::make_unique<Reverb>(); Reverb::Settings s;
    for (auto type : { Reverb::Hall, Reverb::Shimmer, Reverb::Dark })
    {
        one->prepare (48000, type); double l[32], q[32], before = 0, after = 0;
        for (int i = 0; i < 6000; ++i) { for (int k = 0; k < 32; ++k) l[k] = q[k] = r.bi(); one->process (s, l, q, 32); before = std::max (before, std::abs (l[5])); }
        one->clear(); for (int i = 0; i < 6000; ++i) { std::fill (l, l + 32, 0.0); std::fill (q, q + 32, 0.0); one->process (s, l, q, 32); for (int k = 0; k < 32; ++k) after = std::max ({ after, std::abs (l[k]), std::abs (q[k]) }); }
        CHECK (before > 0.01 && after == 0, "reverb %d: %.3f before clear(), %g after", (int) type, before, after);
    }
}

static void testSync()
{
    // Hard-synced A must repeat at B's frequency, whatever A's own pitch is.
    for (double fs : { 48000.0, 96000.0 })
    {
        SynthEngine e; sinePatch (e.params);
        e.params.setAllVoices (VP::aWave, 2); e.params.setAllVoices (VP::bMode, 4); e.params.setAllVoices (VP::bAmount, 0.45); e.prepare (fs);
        const auto a = render (e, 0.7, fs, { on (57) });
        CHECK (std::abs (cents (measureHz (a.l, 220, fs, (size_t) (0.2 * fs)), 220)) < 0.2, "sync pitch");
        const double f0 = toneLevel (a.l, 9600, 19200, 220, fs), off1 = toneLevel (a.l, 9600, 19200, 330, fs), off2 = toneLevel (a.l, 9600, 19200, 1210, fs);
        CHECK (dB (std::max (off1, off2) / f0) < -55, "between harmonics %.1f dB", dB (std::max (off1, off2) / f0));
    }
}

static void testFm()
{
    // Phase modulation by a sine has known sidebands: check them against Bessel functions.
    SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::bMode, 1); e.params.setAllVoices (VP::bAmount, 0.35); e.params.setAllVoices (VP::bRatio, 0.25); e.prepare (48000);
    const auto a = render (e, 0.7, 48000, { on (81) });
    const double beta = 0.35 * 0.35 * 1.3 * kTwoPi;
    const double c = toneLevel (a.l, 9600, 19200, 880, 48000);
    for (int k = 1; k <= 3; ++k)
    {
        const double got = toneLevel (a.l, 9600, 19200, 880 + 220 * k, 48000) / c, want = std::abs (besselJ (k, beta) / besselJ (0, beta));
        CHECK (std::abs (dB (got / want)) < 0.3, "sideband %d: %.4f, expected %.4f", k, got, want);
    }
    // Linear FM keeps its pitch at full index with maximum feedback.
    for (double fs : kRates)
    {
        SynthEngine f; sinePatch (f.params); f.params.setAllVoices (VP::bMode, 0); f.params.setAllVoices (VP::bAmount, 1); f.params.setAllVoices (VP::bFeed, 0.5); f.prepare (fs);
        const auto x = render (f, 1.0, fs, { on (57) });
        CHECK (x.finite() && x.peak() < 0.6, "FM peak %.3f", x.peak());
        double onH = 0, offH = 0;
        for (int k = 1; k < 12; ++k) { onH += std::pow (toneLevel (x.l, (size_t) (0.3 * fs), (size_t) (0.5 * fs), 220.0 * k, fs), 2); offH += std::pow (toneLevel (x.l, (size_t) (0.3 * fs), (size_t) (0.5 * fs), 220.0 * k + 110, fs), 2); }
        CHECK (10 * std::log10 (offH / onH) < -40, "FM at %.0f drifts: %.1f dB", fs, 10 * std::log10 (offH / onH));
    }
}

// Filter gain at one frequency, tested on the filter itself.
static double filterGain (int type, int slope, double cut, double res, double hz, double fs = 96000, double morph = 0)
{
    VoiceFilter f; f.setType (type, slope); f.prepare (fs);
    double pk = 0;
    const int n = (int) (fs * 0.6);
    std::vector<double> y ((size_t) n);
    for (int i = 0; i < n; ++i) { f.setCoefficients (cut, cut, res, 0, 0, morph, fs); double l = 0.02 * std::sin (kTwoPi * hz * i / fs), r = l; f.process (l, r); y[(size_t) i] = l; }
    pk = toneLevel (y, (size_t) (fs * 0.1), (size_t) (fs * 0.5), hz, fs);
    return dB (pk / 0.02);
}

static void testFilterResponse()
{
    struct { int type, slope; double want; const char* n; } lp[] = { { 0, 0, -12, "LP12" }, { 1, 0, -24, "LP24" }, { 2, 0, -36, "LP36" } };
    for (auto& t : lp)
    {
        CHECK (std::abs (filterGain (t.type, 0, 1000, 0, 1000) + 3.01) < 0.15, "%s at cutoff %.2f dB", t.n, filterGain (t.type, 0, 1000, 0, 1000));
        CHECK (std::abs (filterGain (t.type, 0, 1000, 0, 100)) < 0.1, "%s pass band", t.n);
        const double s = filterGain (t.type, 0, 500, 0, 4000) - filterGain (t.type, 0, 500, 0, 2000);
        CHECK (std::abs (s - t.want) < 1.0, "%s slope %.1f dB/oct", t.n, s);
    }
    for (int s = 0; s < 3; ++s)
    {
        CHECK (std::abs (filterGain (3, s, 1000, 0, 1000) + 3.01) < 0.15, "HP corner");
        CHECK (std::abs (filterGain (3, s, 2000, 0, 250) - filterGain (3, s, 2000, 0, 500) + 12.0 * (s + 1)) < 1.0, "HP slope %d", s);
        CHECK (filterGain (5, s, 1000, 0.2, 1000) < -45 && std::abs (filterGain (5, s, 1000, 0.2, 60)) < 1, "notch %d: %.1f", s, filterGain (5, s, 1000, 0.2, 1000));
        CHECK (filterGain (4, s, 1000, 0.5, 1000) > filterGain (4, s, 1000, 0.5, 250) + 10, "band pass %d", s);
    }
    CHECK (std::abs (filterGain (8, 0, 500, 0, 4000, 192000) - filterGain (8, 0, 500, 0, 2000, 192000) + 24) < 1.5, "ladder slope");
    CHECK (std::abs (filterGain (9, 0, 1000, 0, 100, 96000, 0)) < 0.2 && std::abs (filterGain (9, 0, 1000, 0, 15000, 96000, 1)) < 0.4, "state variable morph ends");
    // Comb peaks at multiples of its frequency.
    CHECK (filterGain (6, 0, 500, 0.9, 1000) > filterGain (6, 0, 500, 0.9, 750) + 12, "comb peaks");
    // Each vowel puts its first formant in a different place.
    CHECK (filterGain (7, 0, 1500, 0.7, 730, 96000, 0) > filterGain (7, 0, 1500, 0.7, 270, 96000, 0) + 6, "formant A");
    CHECK (filterGain (7, 0, 1500, 0.7, 270, 96000, 0.5) > filterGain (7, 0, 1500, 0.7, 730, 96000, 0.5) + 6, "formant I");
}

static void testFilterResonance()
{
    double last = -100;
    for (double r : { 0.0, 0.3, 0.6, 0.9 }) { const double g = filterGain (1, 0, 1000, r, 1000); CHECK (g > last + 3, "resonance %.1f gives %.1f dB", r, g); last = g; }
    // Maximum resonance, drive and saturation with fast cutoff sweeps: bounded at every rate.
    Rng rng;
    for (double fs : kRates) for (int type = 0; type < 10; ++type) for (double sat : { 0.0, 1.0 })
    {
        VoiceFilter f; f.setType (type, 2); f.prepare (fs);
        double pk = 0;
        for (int i = 0; i < 60000; ++i)
        {
            const double c = 1000 * std::exp2 (4.3 * std::sin (i * 0.013));
            f.setCoefficients (c, c * 1.1, 1, sat, sat, 0.5 + 0.5 * std::sin (i * 0.001), fs);
            double l = 2 * rng.bi(), r = l; f.process (l, r); pk = std::max ({ pk, std::abs (l), std::abs (r) });
            if (! std::isfinite (l + r)) { pk = 1e9; break; }
        }
        CHECK (pk < 60, "type %d at %.0f reaches %.1f", type, fs, pk);
    }
}

static void testEnvelopeTiming()
{
    for (double fs : kRates)
    {
        VoiceEnvelope e; e.setSampleRate (fs);
        VoiceEnvelope::Settings s; s.a = 0.1; s.d = 0.2; s.s = 0.5; s.r = 0.3; s.vel = 0; e.set (s);
        auto runUntil = [&] (const std::function<bool()>& done) { int n = 0; while (! done() && n < fs * 5) { e.process(); ++n; } return n / fs; };
        e.noteOn (1, false);
        const double a = runUntil ([&] { return e.getStage() != VoiceEnvelope::Stage::Attack; });
        CHECK (std::abs (a - 0.1) < 0.001, "attack %.4f s at %.0f", a, fs);
        const double d = runUntil ([&] { return e.getLevel() < 0.5 + 0.5 * 0.001001 || e.getStage() == VoiceEnvelope::Stage::Hold; });
        CHECK (d > 0.17 && d < 0.205, "decay %.4f s", d);
        for (int i = 0; i < fs; ++i) e.process();
        CHECK (std::abs (e.getLevel() - 0.5) < 0.001, "sustain %.4f", e.getLevel());
        e.noteOff();
        const double r = runUntil ([&] { return e.getLevel() <= 0.0005; });
        CHECK (std::abs (r - 0.3) < 0.002, "release %.4f s", r);

        s.adr = true; e.set (s); e.kill(); e.noteOn (1, false);
        CHECK (runUntil ([&] { return e.finished(); }) < 0.45, "ADR must end while the key is held");

        s.loop = true; e.set (s); e.kill(); e.noteOn (1, false);
        int rises = 0; bool up = false;
        for (int i = 0; i < 3 * fs; ++i) { e.process(); const bool now = e.getStage() == VoiceEnvelope::Stage::Attack; rises += now && ! up; up = now; }
        CHECK (rises >= 8, "loop cycles %d", rises);
    }
}

static void testClicks()
{
    // Release, stealing, retrigger and filter type changes must not step the output.
    // A 110 Hz sine moves by at most ~1.5 % of its peak per sample at 48 kHz.
    auto worst = [] (const Audio& a) { double w = 0; for (size_t i = 1; i < a.l.size(); ++i) w = std::max (w, std::abs (a.l[i] - a.l[i - 1])); return w / a.peak(); };
    { SynthEngine e; sinePatch (e.params); e.params.global[GP::gPoly] = 1; e.params.setAllVoices (VP::aeAttack, 0.01); e.params.setAllVoices (VP::aeRelease, 0.02); e.prepare (48000);
      const auto a = render (e, 1.5, 48000, { on (45), on (47, 0.3), off (45, 0.5), off (47, 0.7), on (43, 0.71) });
      CHECK (worst (a) < 0.04, "steal and release: %.3f", worst (a)); }
    { SynthEngine e; sinePatch (e.params); e.params.global[GP::gMode] = 1; e.params.setAllVoices (VP::aeRetrig, 1); e.params.setAllVoices (VP::aeAttack, 0.01); e.prepare (48000);
      const auto a = render (e, 1.0, 48000, { on (45), on (47, 0.3), on (45, 0.6) });
      CHECK (worst (a) < 0.04, "retrigger: %.3f", worst (a)); }
    { SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::fCut, 800); e.params.setAllVoices (VP::aeAttack, 0.01); e.prepare (48000);
      Audio all = render (e, 0.2, 48000, { on (45) });
      for (int t : { 8, 3, 9, 0, 4 }) { e.params.setAllVoices (VP::fType, t); const auto b = render (e, 0.1, 48000); all.l.insert (all.l.end(), b.l.begin(), b.l.end()); all.r.insert (all.r.end(), b.r.begin(), b.r.end()); }
      CHECK (worst (all) < 0.05, "filter type change: %.3f", worst (all)); }
}

static void testAllocation()
{
    using A = VoiceAllocator;
    std::array<A::VoiceInfo, 8> info {};
    auto play = [&] (A& a, int note, const A::Config& c) { A::Commands k; a.noteOn (note, 0, 1, c, info, k); for (int i = 0; i < k.count; ++i) if (k.list[(size_t) i].type == A::Command::Start) info[(size_t) k.list[(size_t) i].voice] = { true, 1 }; return k; };

    { A a; A::Config c; info = {}; bool used[8] {}; for (int i = 0; i < 8; ++i) used[play (a, 60 + i, c).list[0].voice] = true;
      for (bool u : used) CHECK (u, "eight notes must use eight voices");
      CHECK (play (a, 80, c).list[0].voice == 0, "oldest voice is stolen first");
      A::Commands k; a.noteOff (65, 0, c, k); CHECK (k.count == 1 && k.list[0].voice == 5, "release finds its voice");
      CHECK (play (a, 81, c).list[0].voice == 5, "released voices are stolen before held ones"); }
    { A a; A::Config c; c.steal = A::KeepLowest; info = {}; for (int i = 0; i < 8; ++i) play (a, i == 0 ? 30 : 60 + i, c);
      CHECK (play (a, 90, c).list[0].voice != 0, "lowest note is protected"); }
    { A a; A::Config c; c.steal = A::Quietest; info = {}; for (int i = 0; i < 8; ++i) play (a, 60 + i, c); info[3].level = 0.1;
      CHECK (play (a, 90, c).list[0].voice == 3, "quietest"); }
    { A a; A::Config c; c.steal = A::Off; info = {}; for (int i = 0; i < 8; ++i) play (a, 60 + i, c); CHECK (play (a, 90, c).count == 0, "stealing off"); }
    { A a; A::Config c; c.voices = 3; c.enabled[1] = false; info = {}; int hi = 0; for (int i = 0; i < 6; ++i) { const int v = play (a, 60 + i, c).list[0].voice; CHECK (v != 1, "disabled voice used"); hi = std::max (hi, v); } CHECK (hi == 3, "voice limit"); }
    { A a; A::Config c; c.mode = A::Mono; info = {}; play (a, 60, c); auto k = play (a, 64, c); CHECK (k.count == 1 && k.list[0].voice == 0 && k.list[0].overlapped, "mono overlap");
      A::Commands r; a.noteOff (64, 0, c, r); CHECK (r.count == 1 && r.list[0].type == A::Command::Start && r.list[0].note == 60, "mono returns to the held note");
      A::Commands r2; a.noteOff (60, 0, c, r2); CHECK (r2.count == 1 && r2.list[0].type == A::Command::Release, "mono release"); }
    { A a; A::Config c; c.mode = A::Mono; c.priority = A::Low; info = {}; play (a, 60, c); CHECK (play (a, 64, c).count == 0, "low priority ignores higher notes"); CHECK (play (a, 50, c).count == 1, "low priority takes lower notes"); }
    { A a; A::Config c; c.mode = A::Unison; c.voices = 6; info = {}; const auto k = play (a, 60, c); CHECK (k.count == 6 && k.list[5].uniIndex == 5, "unison stack"); A::Commands r; a.noteOff (60, 0, c, r); CHECK (r.count == 6, "unison release"); }
    { A a; A::Config c; info = {}; play (a, 60, c); A::Commands k; a.sustain (0, true, c, k); a.noteOff (60, 0, c, k); CHECK (k.count == 0, "pedal holds"); a.sustain (0, false, c, k); CHECK (k.count == 1, "pedal up releases"); }
}

static void testMidi()
{
    // Notes start on the exact sample, whatever the block size.
    size_t first[3]; int bi = 0;
    for (int block : { 32, 441, 2048 })
    {
        SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aPhase, 0.25); e.params.setAllVoices (VP::aeAttack, 0.0005); e.params.global[GP::gQuality] = 0; e.prepare (48000);
        const auto a = render (e, 0.2, 48000, { { Event::NoteOn, 5003, 0, 69, 1.0 } }, block);
        size_t i = 0; while (i < a.l.size() && std::abs (a.l[i]) < 1e-9) ++i;
        first[bi++] = i;
    }
    CHECK (first[0] == first[1] && first[1] == first[2] && first[0] >= 5003 && first[0] <= 5005, "note starts at %zu %zu %zu", first[0], first[1], first[2]);

    { SynthEngine e; sinePatch (e.params); e.prepare (48000);
      const auto a = render (e, 0.8, 48000, { on (69), { Event::PitchBend, 0, 0, 0, 1.0 } });
      CHECK (std::abs (cents (measureHz (a.l, 493.88, 48000, 12000), 440)) - 200 < 0.5, "bend of two semitones"); }
    { SynthEngine e; sinePatch (e.params); e.prepare (48000);
      const auto a = render (e, 0.8, 48000, { on (69, 0, 48000, 0.2) }); const auto lv = a.rms (24000);
      SynthEngine f; sinePatch (f.params); f.params.setAllVoices (VP::aeVel, 1); f.prepare (48000);
      const auto b = render (f, 0.8, 48000, { on (69, 0, 48000, 0.2) });
      CHECK (b.rms (24000) < lv * 0.3, "velocity sensitivity"); }
    { SynthEngine e; e.prepare (48000); render (e, 0.1, 48000, { on (60), on (64), on (67) }); CHECK (e.activeVoices() == 3, "three voices"); render (e, 1.5, 48000, { { Event::Controller, 0, 0, 123, 0 } }); CHECK (e.activeVoices() == 0, "all notes off leaves %d", e.activeVoices()); }
}

static void testMpe()
{
    // Two notes on their own channels bend independently.
    SynthEngine e; sinePatch (e.params); e.params.global[GP::gMpe] = 1; e.prepare (48000);
    const auto a = render (e, 0.9, 48000, { on (69, 0, 48000, 1, 1), on (76, 0, 48000, 1, 2), { Event::PitchBend, 0, 1, 0, 3.0 / 48.0 } });
    const double c = 440 * std::exp2 (3 / 12.0), ee = 440 * std::exp2 (7 / 12.0);
    const double l1 = toneLevel (a.l, 14400, 24000, c, 48000), l2 = toneLevel (a.l, 14400, 24000, ee, 48000), l0 = toneLevel (a.l, 14400, 24000, 440, 48000);
    CHECK (std::abs (dB (l1 / l2)) < 0.5 && dB (l0 / l1) < -50, "bent %.1f, still %.1f, original %.1f dB", dB (l1), dB (l2), dB (l0));

    auto bright = [] (double pressure)
    {
        SynthEngine s; sinePatch (s.params); s.params.setAllVoices (VP::aWave, 2); s.params.setAllVoices (VP::fCut, 300); s.params.global[GP::gMpe] = 1; s.params.global[GP::gPressCut] = 5; s.prepare (48000);
        const auto x = render (s, 0.6, 48000, { on (57, 0, 48000, 1, 3), { Event::Pressure, 0, 3, 0, pressure } });
        return toneLevel (x.l, 9600, 19200, 2200, 48000);
    };
    CHECK (dB (bright (1) / bright (0)) > 25, "pressure opens the filter by %.1f dB", dB (bright (1) / bright (0)));
}

static void testGlide()
{
    SynthEngine e; sinePatch (e.params); e.params.global[GP::gMode] = 1; e.params.setAllVoices (VP::glideMode, 1); e.params.setAllVoices (VP::glide, 0.5); e.prepare (48000);
    render (e, 0.3, 48000, { on (48) });
    render (e, 0.25, 48000, { on (60) });
    CHECK (std::abs (e.voice (0).getPitch() - 54) < 0.05, "half way at %.2f", e.voice (0).getPitch());
    render (e, 0.3, 48000);
    CHECK (e.voice (0).getPitch() == 60, "arrives");
}

static void testStereo()
{
    SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::vPan, -1); e.prepare (48000);
    auto a = render (e, 0.4, 48000, { on (60) });
    double l = 0, r = 0; for (size_t i = 9600; i < a.l.size(); ++i) { l += a.l[i] * a.l[i]; r += a.r[i] * a.r[i]; }
    CHECK (r < l * 1e-12, "hard left leaks");
    SynthEngine c; sinePatch (c.params); c.prepare (48000);
    a = render (c, 0.4, 48000, { on (60) });
    double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - a.r[i]));
    CHECK (d < 1e-12, "centre must be identical on both sides");
}

static void testIndependentVoices()
{
    // Each voice keeps its own settings: voice 2 is tuned a fifth up.
    SynthEngine e; sinePatch (e.params); e.params.voice[1][VP::vTune] = 7; e.prepare (48000);
    const auto a = render (e, 0.8, 48000, { on (57), on (69) });
    CHECK (toneLevel (a.l, 9600, 19200, 220, 48000) > 0.1 && toneLevel (a.l, 9600, 19200, 659.255, 48000) > 0.1 && toneLevel (a.l, 9600, 19200, 440, 48000) < 0.001, "per-voice tuning");
}

static void testUserWavetable()
{
    std::vector<float> audio (4 * 512);
    for (size_t i = 0; i < audio.size(); ++i) audio[i] = (float) std::sin (kTwoPi * (double) (i % 512) / 512 * (double) (1 + i / 512));
    const auto wt = Wavetable::fromAudio (audio.data(), (int) audio.size(), 512);
    CHECK (wt && wt->frames.size() == 4, "four frames");
    SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aWave, 6); e.params.setAllVoices (VP::aTable, 5); e.params.setAllVoices (VP::aWtPos, 1);
    e.prepare (48000); e.setUserWavetable (wt.get());
    const auto a = render (e, 0.6, 48000, { on (57) });
    CHECK (toneLevel (a.l, 9600, 19200, 880, 48000) > 50 * toneLevel (a.l, 9600, 19200, 220, 48000), "last frame is the fourth harmonic");
    CHECK (Wavetable::fromAudio (nullptr, 0, 2048) == nullptr, "empty import");
}

static void randomPatch (ParamSnapshot& p, Rng& rng, bool extreme)
{
    auto pick = [&] (const ParamDef& d) { double u = rng.uni(); if (extreme && rng.uni() < 0.35) u = rng.uni() < 0.5 ? 0 : 1; const double v = d.min + (d.max - d.min) * (d.centre > 0 ? u * u * u : u); return d.kind == Kind::Float ? v : std::round (v); };
    for (auto& v : p.voice) for (int i = 0; i < VP::count; ++i) v[(size_t) i] = pick (voiceParams[(size_t) i]);
    for (int i = 0; i < GP::count; ++i) p.global[(size_t) i] = pick (globalParams[(size_t) i]);
}

static void testFeedbackStability()
{
    // Everything that feeds back, at maximum, for 20 s of audio per case.
    for (int route = 0; route < 4; ++route) for (int c = 0; c < 6; ++c)
    {
        SynthEngine e; auto& p = e.params; p.setAllVoices (VP::route, route); p.setAllVoices (VP::cType, c);
        for (int i : { VP::bAmount, VP::bFeed, VP::bLevel, VP::cLevel, VP::lAB, VP::lBC, VP::lCA, VP::lAC, VP::fAmount, VP::fTone, VP::fRes, VP::fDrive, VP::fSat, VP::rExcite, VP::aeSustain }) p.setAllVoices (i, 1);
        p.setAllVoices (VP::bMode, 5); p.setAllVoices (VP::rDecay, 30); p.setAllVoices (VP::fCut, 900); p.setAllVoices (VP::fType, 8); p.global[GP::gVolume] = 12; p.global[GP::gQuality] = 0;
        e.prepare (48000);
        const auto a = render (e, 20, 48000, { on (36), on (43), on (60) });
        double dc = 0; for (size_t i = a.l.size() / 2; i < a.l.size(); ++i) dc += a.l[i]; dc /= (double) (a.l.size() / 2);
        CHECK (a.finite() && a.peak() <= 1.0 && a.rms (480000) > 0.01 && std::abs (dc) < 0.005, "route %d C %d: peak %.2f rms %.3f dc %.4f", route, c, a.peak(), a.rms (480000), dc);
    }
}

static void testRandomStress()
{
    // Random patches, notes, controllers and block sizes. Checks bounds and that nothing allocates.
    Rng rng; rng.seed (2026);
    long allocs = 0; int cases = 0;
    for (int i = 0; i < 180; ++i)
    {
        const double fs = kRates[i % 6];
        SynthEngine e; randomPatch (e.params, rng, i & 1); e.prepare (fs);
        std::vector<double> l (2048), r (2048); std::vector<Event> ev; ev.reserve (64);
        double pk = 0; bool fin = true;
        for (double t = 0; t < 0.6;)
        {
            const int n = 1 + (int) (rng.uni() * 1500);
            ev.clear();
            for (int k = 0, m = (int) (rng.uni() * 5); k < m; ++k)
            {
                const int type = (int) (rng.uni() * 7);
                ev.push_back ({ (Event::Type) std::min (type, 5), (int) (rng.uni() * n), (int) (rng.uni() * 16), type == 5 ? (rng.uni() < 0.5 ? 64 : 1) : (int) (rng.uni() * 128), rng.uni() });
            }
            std::sort (ev.begin(), ev.end(), [] (auto& a, auto& b) { return a.offset < b.offset; });
            if (rng.uni() < 0.1) { randomPatch (e.params, rng, true); }
            const long before = gAllocs;
            e.process (l.data(), r.data(), n, ev.data(), (int) ev.size());
            allocs += gAllocs - before;
            for (int k = 0; k < n; ++k) { fin &= std::isfinite (l[(size_t) k]) && std::isfinite (r[(size_t) k]); pk = std::max ({ pk, std::abs (l[(size_t) k]), std::abs (r[(size_t) k]) }); }
            t += n / fs;
        }
        CHECK (fin && pk <= 1.0, "case %d: peak %.3f", i, pk); ++cases;
    }
    CHECK (allocs == 0, "%ld allocations during processing", allocs);
    std::printf ("  %d random sessions, %ld allocations while processing\n", cases, allocs);
}

static void testSampleRateChange()
{
    SynthEngine e; sinePatch (e.params);
    for (double fs : { 48000.0, 192000.0, 44100.0, 96000.0 }) for (int q : { 3, 0, 1 })
    {
        e.params.global[GP::gQuality] = q; e.prepare (fs);
        const auto a = render (e, 0.7, fs, { on (69) });
        CHECK (std::abs (cents (measureHz (a.l, 440, fs, (size_t) (0.2 * fs)), 440)) < 0.1, "%.0f quality %d", fs, q);
    }
    // Changing quality while a note sounds.
    e.params.global[GP::gQuality] = 1; e.prepare (48000);
    render (e, 0.2, 48000, { on (69) });
    for (int q : { 3, 0, 2, 1 }) { e.params.global[GP::gQuality] = q; const auto a = render (e, 0.3, 48000); CHECK (a.finite() && a.rms (4800) > 0.1 && a.peak() < 0.8, "live quality change to %d", q); }
}

static void testStarterPatches()
{
    for (auto& p : starterPatches())
    {
        SynthEngine e; applyPatch (p, e.params); e.prepare (48000); e.setModulation (patchWiring (p)); if (p.sequences) { e.setSequences (p.sequences()); e.params.global[GP::gPlay] = 1; }
        for (auto& w : p.wires) CHECK (ModDst::fromId (w.dest) >= 0, "%s: %s", p.name, w.dest);
        const auto a = render (e, 4, 48000, { on (48, 0, 48000, 0.8), on (55, 0, 48000, 0.8), on (63, 0, 48000, 0.8) });
        const double loud = dB (a.rms (0, 144000));
        std::printf ("  %-14s peak %5.1f dB   rms %5.1f dB\n", p.name, dB (a.peak()), loud);
        CHECK (a.finite() && loud > -32 && loud < -8, "%s rms %.1f", p.name, loud);
    }
}

//==============================================================================
static ModConnection wire (int src, int dst, double amount, int from = 0, int to = 0)
{
    ModConnection c; c.on = true; c.source = src; c.dest = dst; c.amount = amount; c.sourceVoice = from; c.targetVoice = to; return c;
}
static ModPatch wires (std::initializer_list<ModConnection> cs) { ModPatch p; size_t i = 0; for (auto& c : cs) p.slots[i++] = c; return p; }

static void testLfo()
{
    // Rate, counted over ten seconds at every sample rate, through the running engine.
    for (double fs : kRates) for (double hz : { 0.7, 5.0, 33.0 })
    {
        SynthEngine e; e.params.setAllVoices (VP::l1Rate, hz); e.prepare (fs);
        int rises = 0; double last = 0, firstT = -1, lastT = 0; std::vector<double> l (32), r (32);
        for (long i = 0; i < (long) (10 * fs / 32); ++i)
        {
            e.process (l.data(), r.data(), 32, nullptr, 0);
            const double v = e.sourceValue (0, ModSrc::Lfo1), t = (double) i * 32 / fs;
            if (last < 0 && v >= 0) { const double at = t + 32 / fs * (-last / (v - last)); if (firstT < 0) firstT = at; else ++rises; lastT = at; }
            last = v;
        }
        const double got = rises / (lastT - firstT);
        CHECK (std::abs (got / hz - 1) < 0.001, "LFO %.1f Hz runs at %.4f at %.0f", hz, got, fs);
    }
    GlobalClock clock; clock.prepare (48000); float drawn[kDrawnPoints]; for (int i = 0; i < kDrawnPoints; ++i) drawn[i] = i < 16 ? 1.f : -0.5f;
    Lfo lfo;
    for (int w = 0; w < 10; ++w)
    {
        double lo = 9, hi = -9, sum = 0; int n = 0;
        for (int c = 0; c < 40; ++c) for (double t = 0; t < 1; t += 0.01) { const double v = lfo.shape (w, t, c, 0.25, drawn); lo = std::min (lo, v); hi = std::max (hi, v); sum += v; ++n; }
        CHECK (lo >= -1 && hi <= 1 && hi - lo > 1.4, "shape %d spans %.2f to %.2f", w, lo, hi);
        if (w < 5) CHECK (std::abs (sum / n) < 0.03, "shape %d mean %.3f", w, sum / n);
    }
    CHECK (lfo.shape (Lfo::Triangle, 0.25, 0, 0, drawn) == 1 && lfo.shape (Lfo::Pulse, 0.24, 0, 0.25, drawn) == 1 && lfo.shape (Lfo::Pulse, 0.26, 0, 0.25, drawn) == -1, "exact points");
    CHECK (std::abs (lfo.shape (Lfo::Drawn, 0.1, 0, 0, drawn) - 1) < 1e-6 && std::abs (lfo.shape (Lfo::Drawn, 0.6, 0, 0, drawn) + 0.5) < 1e-6, "drawn shape");
    // Delay, then fade in.
    double p[12] { Lfo::Square, 0.01, 0, 0, 1, 0, 0, 0.5, 1.0, 1, 0, 0.5 };
    lfo.reset(); lfo.noteStart (p); double t = 0, at4 = 9, at10 = 0, at16 = 0;
    for (int i = 0; i < 3000; ++i) { const double v = lfo.process (p, false, clock, drawn, 32, 48000); t += 32 / 48000.0; if (t < 0.45) at4 = v; if (t < 1.0) at10 = v; if (t < 1.6) at16 = v; }
    CHECK (at4 == 0 && std::abs (at10 - 0.5) < 0.01 && at16 == 1, "delay and fade: %.3f %.3f %.3f", at4, at10, at16);
}

static void testClock()
{
    static const double want[] = { 32, 16, 8, 4, 8 / 3.0, 6, 2, 4 / 3.0, 3, 1, 2 / 3.0, 1.5, 0.5, 1 / 3.0, 0.75, 0.25, 1 / 6.0, 0.375, 0.125, 1 / 12.0, 0.1875, 0.0625, 1 / 24.0, 0.09375 };
    const auto names = splitChoices (QE_DIVISIONS);
    for (int i = 0; i < 24; ++i) CHECK (std::abs (GlobalClock::divisionBeats (i) - want[i]) < 1e-12, "division %s = %.4f", names[(size_t) i].c_str(), GlobalClock::divisionBeats (i));

    // Locked to song position: jumping to any place gives the same LFO phase.
    auto at = [] (double ppq) { SynthEngine e; e.params.setAllVoices (VP::l1Sync, 1); e.params.setAllVoices (VP::l1Wave, Lfo::Saw); e.prepare (48000); std::vector<double> b (32); e.setTransport (120, ppq, true); e.process (b.data(), b.data(), 32, nullptr, 0); return e.sourceValue (2, ModSrc::Lfo1); };
    CHECK (std::abs (at (0.5) - at (17.5)) < 1e-9 && std::abs (at (3.25) - (-0.5 + 2 * 32.0 / 24000)) < 1e-6, "host position lock: %.5f", at (3.25));

    // MIDI clock at 137 BPM with jitter.
    SynthEngine e; e.params.global[GP::gClock] = GlobalClock::Midi; e.prepare (48000);
    Rng rng; std::vector<Event> ev { { Event::ClockStart, 0, 0, 0, 0 } };
    const double tick = 48000 * 60 / 137.0 / 24;
    for (int i = 0; i < 24 * 16 + 1; ++i) ev.push_back ({ Event::ClockTick, (int) (10 + i * tick + rng.bi() * 20), 0, 0, 0 });
    render (e, (10 + 24 * 16 * tick) / 48000 + 0.002, 48000, ev);
    CHECK (std::abs (e.getClock().bpm() - 137) < 0.4 && std::abs (e.getClock().beats() - 16) < 0.03, "MIDI clock: %.2f BPM at beat %.3f", e.getClock().bpm(), e.getClock().beats());
    SynthEngine f; f.params.global[GP::gClock] = GlobalClock::Internal; f.params.global[GP::gBpm] = 90; f.prepare (44100); render (f, 4, 44100);
    CHECK (std::abs (f.getClock().beats() - 6) < 1e-6, "internal clock: beat %.4f", f.getClock().beats());
}

static void testConnectionShaping()
{
    auto c = wire (ModSrc::Lfo1, VP::fCut, 1);
    CHECK (c.shape (0.5, true) == 0.5, "plain");
    c.polarity = ModPolarity::Unipolar; CHECK (c.shape (-1, true) == 0 && c.shape (1, true) == 1, "to unipolar");
    c.polarity = ModPolarity::Bipolar; CHECK (c.shape (0, false) == -1 && c.shape (0.5, false) == 0, "to bipolar");
    c = wire (1, 1, 1); c.invert = true; CHECK (c.shape (0.25, true) == -0.25 && c.shape (0.25, false) == 0.75, "invert");
    c = wire (1, 1, 1); c.curve = 1; CHECK (std::abs (c.shape (-0.5, true) + std::pow (0.5, 8)) < 1e-12, "curve"); c.curve = -1; CHECK (c.shape (0.5, true) > 0.9, "curve");
    c = wire (1, 1, 1); c.sourceScale = 4; CHECK (c.shape (0.5, true) == 1, "source scale limits"); c.destScale = 0.5; CHECK (c.shape (0.5, true) == 0.5, "destination scale");
    c = wire (1, 1, 1); c.offset = 0.25; CHECK (c.shape (0.5, true) == 0.75, "offset");
    for (int i = 0; i < 2000; ++i) { const int d = i < 1000 ? i : i + 1000; if (ModDst::valid (d)) CHECK (ModDst::fromId (ModDst::id (d)) == d, "id of %d", d); }
}

static void testModulationRouting()
{
    // Every valid destination moves when wired, and returns when the wire is removed.
    int tested = 0;
    for (int d = 0; d < ModDst::GlobalEnd; ++d)
    {
        if (! ModDst::valid (d) || ModDst::isPitch (d)) continue;
        SynthEngine e; e.params.global[GP::gMacro1] = 0; e.prepare (48000);
        const auto* def = ModDst::param (d); const double sign = def->def > (def->min + def->max) / 2 ? -1 : 1;
        e.setModulation (wires ({ wire (ModSrc::Macro1, d, 0.3 * sign) }));
        render (e, 0.02, 48000, { on (60) });
        auto value = [&] { return ModDst::isGlobal (d) ? (double) e.globalView (d - ModDst::Global) : e.effective (0)[(size_t) d]; };
        const double before = value();
        e.params.global[GP::gMacro1] = 1; render (e, 0.05, 48000); const double during = value();
        e.setModulation (ModPatch()); render (e, 0.05, 48000);
        CHECK ((during - before) * sign > 1e-5 * (def->max - def->min) && std::abs (value() - before) < 1e-5 * (def->max - def->min), "%s: %.4f, %.4f, %.4f", ModDst::name (d).c_str(), before, during, value());
        ++tested;
    }
    std::printf ("  %d destinations tested\n", tested);

    // Pitch: a quarter of 48 semitones is exactly one octave.
    SynthEngine e; sinePatch (e.params); e.params.global[GP::gMacro1] = 1; e.prepare (48000); e.setModulation (wires ({ wire (ModSrc::Macro1, ModDst::PitchA, 0.25) }));
    auto a = render (e, 0.8, 48000, { on (57) });
    CHECK (std::abs (cents (measureHz (a.l, 440, 48000, 12000), 440)) < 0.1, "one octave");

    // Velocity reaches the first sample of a note, without sliding in from the previous one.
    SynthEngine v; sinePatch (v.params); v.prepare (48000); v.setModulation (wires ({ wire (ModSrc::Velocity, ModDst::PitchA, 0.25) }));
    a = render (v, 1.0, 48000, { on (45, 0, 48000, 0.2), off (45, 0.2), on (57, 0.4, 48000, 1.0) });
    CHECK (std::abs (cents (measureHz (a.l, 440, 48000, (size_t) (0.41 * 48000)), 440)) < 0.2, "velocity to pitch");

    // Values read only at note start are modulated too: glide of 0.1 s + half its range.
    SynthEngine gl; sinePatch (gl.params); gl.params.global[GP::gMode] = 1; gl.params.setAllVoices (VP::glideMode, 1); gl.params.setAllVoices (VP::glide, 0); gl.params.global[GP::gMacro1] = 1; gl.prepare (48000);
    gl.setModulation (wires ({ wire (ModSrc::Macro1, VP::glide, 0.1) })); render (gl, 0.3, 48000, { on (48) }); render (gl, 0.25, 48000, { on (60) });
    CHECK (std::abs (gl.voice (0).getPitch() - 54) < 0.1, "modulated glide: %.2f", gl.voice (0).getPitch());
    SynthEngine bp; bp.params.global[GP::gClock] = GlobalClock::Internal; bp.params.global[GP::gBpm] = 100; bp.params.global[GP::gMacro1] = 1; bp.prepare (48000);
    bp.setModulation (wires ({ wire (ModSrc::Macro1, ModDst::Global + (int) GP::gBpm, 0.5) })); render (bp, 6, 48000);
    CHECK (std::abs (bp.getClock().beats() - 24) < 0.05, "modulated tempo: beat %.3f", bp.getClock().beats());

    // Slew: after one time constant the value is 63 % there.
    SynthEngine s; s.prepare (48000); auto w = wire (ModSrc::Macro1, VP::aHarm, 1); w.slew = 0.5; s.setModulation (wires ({ w })); render (s, 0.05, 48000, { on (60) });
    s.params.global[GP::gMacro1] = 1; render (s, 0.5, 48000);
    CHECK (std::abs (s.effective (0)[VP::aHarm] - 0.632) < 0.01, "slew: %.3f", s.effective (0)[VP::aHarm]);

    // Modulating an LFO's rate from another LFO really changes its speed.
    SynthEngine q; q.params.setAllVoices (VP::l1Rate, 1); q.params.global[GP::gMacro1] = 1; q.prepare (48000);
    q.setModulation (wires ({ wire (ModSrc::Macro1, VP::l1Rate, std::log2 (8.0) / std::log2 (10000.0)) }));
    int rises = 0; double last = 0; for (int i = 0; i < 1500 * 4; ++i) { render (q, 32 / 48000.0, 48000); const double x = q.sourceValue (0, ModSrc::Lfo1); rises += last < 0 && x >= 0; last = x; }
    CHECK (std::abs (rises - 32) <= 1, "rate x8 for 4 s: %d cycles", rises);
}

static void testCrossVoice()
{
    // Control: voice 1's own LFO setting moves only voice 2.
    SynthEngine e; e.params.voice[0][VP::l1Wave] = Lfo::Square; e.params.voice[0][VP::l1Rate] = 0.01; e.prepare (48000);
    e.setModulation (wires ({ wire (ModSrc::Lfo1, VP::fCut, -0.5, 1, 2) }));
    render (e, 0.1, 48000, { on (60), on (64), on (67) });
    CHECK (e.effective (1)[VP::fCut] < 700 && e.effective (0)[VP::fCut] == 20000 && e.effective (2)[VP::fCut] == 20000, "voice 1 to voice 2 only");

    // Audio rate: voice 1's oscillator phase-modulates voice 2. Sidebands follow theory.
    for (double fs : { 48000.0, 192000.0 }) for (int quality : { 0, 2 })
    {
        SynthEngine x; sinePatch (x.params); x.params.global[GP::gQuality] = quality; x.params.voice[0][VP::vLevel] = 0; x.prepare (fs);
        x.setModulation (wires ({ wire (ModSrc::OscA, VP::aPhase, 0.2, 1, 2) }));
        const auto a = render (x, 0.7, fs, { on (57), on (81) });
        const size_t from = (size_t) (0.2 * fs), n = (size_t) (0.4 * fs);
        const double beta = 0.2 * kTwoPi, c = toneLevel (a.l, from, n, 880, fs);
        for (int k = 1; k <= 3; ++k)
        {
            const double got = toneLevel (a.l, from, n, 880 + 220 * k, fs) / c, want = std::abs (besselJ (k, beta) / besselJ (0, beta));
            CHECK (std::abs (dB (got / want)) < 0.3, "cross-voice sideband %d at %.0f: %.4f, expected %.4f", k, fs, got, want);
        }
    }
    // Audio-rate level modulation gives the two sum and difference tones of ring modulation.
    SynthEngine y; sinePatch (y.params); y.params.setAllVoices (VP::aLevel, 0.5); y.params.voice[0][VP::vLevel] = 0; y.prepare (48000);
    y.setModulation (wires ({ wire (ModSrc::OscA, VP::aLevel, 0.5, 1, 2) }));
    const auto a = render (y, 0.7, 48000, { on (57), on (81) });
    const double c = toneLevel (a.l, 9600, 19200, 880, 48000);
    CHECK (std::abs (dB (toneLevel (a.l, 9600, 19200, 1100, 48000) / c) + 6.02) < 0.2 && std::abs (dB (toneLevel (a.l, 9600, 19200, 660, 48000) / c) + 6.02) < 0.2, "amplitude modulation");
}

static ModPatch randomWires (Rng& rng, int count)
{
    ModPatch m; int n = 0;
    while (n < count)
    {
        ModConnection c; c.on = true; c.source = 1 + (int) (rng.uni() * (ModSrc::count - 1));
        const double u = rng.uni(); c.dest = u < 0.15 ? ModDst::PitchA + (int) (rng.uni() * 3) : u < 0.3 ? ModDst::Global + (int) (rng.uni() * (int) GP::count) : (int) (rng.uni() * (int) VP::count);
        if (! c.active()) continue;
        c.sourceVoice = rng.uni() < 0.5 ? 0 : 1 + (int) (rng.uni() * 8); c.targetVoice = rng.uni() < 0.5 ? 0 : 1 + (int) (rng.uni() * 8);
        c.amount = rng.bi(); c.offset = rng.bi() * 0.5; c.curve = rng.bi(); c.slew = rng.uni() < 0.5 ? 0 : rng.uni(); c.sourceScale = rng.uni() * 4; c.destScale = rng.uni() * 4;
        c.invert = rng.uni() < 0.3; c.polarity = (ModPolarity) (int) (rng.uni() * 3);
        m.slots[(size_t) n++] = c;
    }
    return m;
}

static void testModulationStress()
{
    // All 192 slots in use with random wiring, including changes while playing.
    Rng rng; rng.seed (99); long allocs = 0; double worst = 0;
    for (int i = 0; i < 60; ++i)
    {
        const double fs = kRates[i % 6];
        SynthEngine e; randomPatch (e.params, rng, true); e.params.global[GP::gQuality] = i % 2; e.prepare (fs); e.setModulation (randomWires (rng, ModPatch::kSlots));
        std::vector<double> l (512), r (512); double pk = 0; bool fin = true; int count = 0;
        for (int b = 0; b < (int) (0.8 * fs / 512); ++b)
        {
            if (rng.uni() < 0.04) e.setModulation (randomWires (rng, ModPatch::kSlots));
            Event ev[2] { { rng.uni() < 0.6 ? Event::NoteOn : Event::NoteOff, (int) (rng.uni() * 200), 0, 24 + (int) (rng.uni() * 80), 1 }, { Event::ClockTick, 300, 0, 0, 0 } };
            const long before = gAllocs; e.process (l.data(), r.data(), 512, ev, rng.uni() < 0.15 ? 2 : 0); allocs += gAllocs - before;
            count = std::max (count, e.modulation().activeCount());
            for (int k = 0; k < 512; ++k) { fin &= std::isfinite (l[(size_t) k] + r[(size_t) k]); pk = std::max ({ pk, std::abs (l[(size_t) k]), std::abs (r[(size_t) k]) }); }
        }
        CHECK (fin && pk <= 1.0 && count == ModPatch::kSlots, "case %d: peak %.3f, %d connections", i, pk, count); worst = std::max (worst, pk);
    }
    CHECK (allocs == 0, "%ld allocations", allocs);
    std::printf ("  60 sessions with 192 connections, %ld allocations while processing\n", allocs);
}

//==============================================================================
struct Note { long at; bool on; int note, channel; double velocity; };

// Plays the engine like a host with a running transport, and collects its MIDI output.
static std::vector<Note> playHost (SynthEngine& e, double seconds, double fs, double bpm, double startBeat, const std::function<int()>& blockSize, bool playing = true, std::vector<Event> keys = {}, Audio* audio = nullptr)
{
    std::vector<Note> out; long pos = 0; const long total = (long) (seconds * fs); std::vector<double> l (8192), r (8192); size_t k = 0;
    while (pos < total)
    {
        const int n = (int) std::min<long> (blockSize(), total - pos);
        std::vector<Event> ev; while (k < keys.size() && keys[k].offset < pos + n) { auto x = keys[k++]; x.offset -= (int) pos; ev.push_back (x); }
        e.setTransport (bpm, startBeat + (double) pos * bpm / 60 / fs, playing);
        e.process (l.data(), r.data(), n, ev.data(), (int) ev.size());
        for (int i = 0; i < e.midiOutCount(); ++i) { const auto& m = e.midiOut()[i]; out.push_back ({ pos + m.offset, m.type == Event::NoteOn, m.number, m.channel, m.value }); }
        if (audio) { audio->l.insert (audio->l.end(), l.begin(), l.begin() + n); audio->r.insert (audio->r.end(), r.begin(), r.begin() + n); }
        pos += n;
    }
    return out;
}
static std::vector<Note> onsets (const std::vector<Note>& v) { std::vector<Note> o; for (auto& n : v) if (n.on) o.push_back (n); return o; }
static void seqSetup (SynthEngine& e, int seq, int length = 16) { e.params.global[GP::gMidiOut] = 2; e.params.voice[(size_t) seq][VP::sqOn] = 1; e.params.voice[(size_t) seq][VP::sqLength] = length; }
static SequencePatch ladder() { SequencePatch p; for (auto& q : p.seq) for (int i = 0; i < kMaxSteps; ++i) { q.steps[(size_t) i].gate = true; q.steps[(size_t) i].note = 40 + i; } return p; }

static void testSequencerTiming()
{
    Rng rng; double worst = 0; int notes = 0;
    for (double fs : kRates) for (double bpm : { 61.3, 120.0, 174.0 }) for (int div : { 9, 16, 18, 21 })
    {
        SynthEngine e; seqSetup (e, 2); e.params.voice[2][VP::sqDiv] = div; e.params.global[GP::gQuality] = 0; e.prepare (fs); e.setSequences (ladder());
        const double beats = GlobalClock::divisionBeats (div), start = 3.4;
        const auto on = onsets (playHost (e, 1.5, fs, bpm, start, [&] { return 1 + (int) (rng.uni() * 1000); }));
        const long long first = (long long) std::ceil (start / beats - 1e-9);
        for (size_t i = 0; i < on.size(); ++i)
        {
            const double want = ((double) (first + (long long) i) * beats - start) * 60 / bpm * fs, err = (double) on[i].at - want;
            worst = std::max (worst, std::abs (err)); ++notes;
            CHECK (err > -0.01 && err < 1.01, "note %zu at %ld, expected %.2f", i, on[i].at, want);
            CHECK (on[i].note == 40 + (int) ((first + (long long) i) % 16), "position decides the step");
        }
        CHECK (std::abs ((double) on.size() - 1.5 * bpm / 60 / beats) <= 1.01, "%zu notes", on.size());
    }
    std::printf ("  %d notes, worst timing error %.2f samples\n", notes, worst);

    // Swing, gate length and ratchets at 120 BPM: a sixteenth is 6000 samples.
    auto run = [] (const std::function<void (SynthEngine&, SequencePatch&)>& f) { SynthEngine e; seqSetup (e, 0, 4); auto p = ladder(); for (auto& s : p.seq[0].steps) s.length = 0.5f; f (e, p); e.prepare (48000); e.setSequences (p); return playHost (e, 0.6, 48000, 120, 0, [] { return 256; }); };
    auto v = onsets (run ([] (SynthEngine& e, SequencePatch&) { e.params.voice[0][VP::sqSwing] = 0.5; }));
    CHECK (v.size() > 3 && v[1].at == 7500 && v[2].at == 12000 && v[3].at == 19500, "swing: %ld %ld", v[1].at, v[3].at);
    auto all = run ([] (SynthEngine&, SequencePatch&) {});
    CHECK (all.size() > 2 && ! all[1].on && all[1].at == 3000, "gate ends at %ld", all[1].at);
    v = onsets (run ([] (SynthEngine&, SequencePatch& p) { p.seq[0].steps[0].ratchet = 3; }));
    CHECK (v[0].at == 0 && v[1].at == 2000 && v[2].at == 4000 && v[3].at == 6000 && v[2].note == 40, "ratchet");
    v = onsets (run ([] (SynthEngine&, SequencePatch& p) { p.seq[0].steps[1].gate = false; p.seq[0].steps[2].on = false; }));
    CHECK (v.size() == 3 && v[1].note == 43 && v[1].at == 18000, "gate off and step off");
    v = onsets (run ([] (SynthEngine&, SequencePatch& p) { p.seq[0].steps[0].accent = true; }));
    CHECK (v[0].velocity > v[1].velocity + 0.2, "accent");
    // Looping back in the host repeats exactly the same notes, random settings included.
    SynthEngine e; seqSetup (e, 0); for (int i : { VP::sqVar, VP::sqSkip }) e.params.voice[0][(size_t) i] = 0.5; e.params.voice[0][VP::sqProb] = 0.6; e.params.voice[0][VP::sqMode] = StepSequencer::Random;
    e.prepare (48000); e.setSequences (ladder());
    const auto a = onsets (playHost (e, 3, 48000, 120, 8, [] { return 512; })), b = onsets (playHost (e, 3, 48000, 120, 8, [] { return 333; }));
    bool same = a.size() == b.size() && a.size() > 5; for (size_t i = 0; same && i < a.size(); ++i) same = a[i].at == b[i].at && a[i].note == b[i].note;
    CHECK (same, "host loop repeats: %zu and %zu notes", a.size(), b.size());
}

static void testSequencerModes()
{
    auto order = [] (int mode, int L, int n) { std::string s; for (int k = 0; k < n; ++k) s += (char) ('0' + StepSequencer::order (k, mode, L, 9)); return s; };
    CHECK (order (StepSequencer::Forward, 4, 6) == "012301", "forward"); CHECK (order (StepSequencer::Reverse, 4, 6) == "321032", "reverse");
    CHECK (order (StepSequencer::PingPong, 4, 9) == "012332100", "ping pong"); CHECK (order (StepSequencer::Pendulum, 4, 8) == "01232101", "pendulum");
    CHECK (StepSequencer::order (-1, StepSequencer::Forward, 4, 0) == 3, "before song start");
    std::array<int, 8> hist {}; for (int k = 0; k < 8000; ++k) ++hist[(size_t) StepSequencer::order (k, StepSequencer::Random, 8, 3)];
    for (int h : hist) CHECK (h > 850 && h < 1150, "random is even: %d", h);
    auto eu = [] (int p, int n, int r) { std::string s; for (int i = 0; i < n; ++i) s += StepSequencer::euclid (i, p, n, r) ? 'x' : '.'; return s; };
    CHECK (eu (3, 8, 0) == "x..x..x.", "E(3,8) %s", eu (3, 8, 0).c_str()); CHECK (eu (5, 8, 0) == "x.x.xx.x" || eu (5, 8, 0) == "x.xx.xx.", "E(5,8) %s", eu (5, 8, 0).c_str()); CHECK (eu (4, 16, 1) == ".x...x...x...x..", "rotation");
    for (int n = 1; n <= 32; ++n) for (int p = 0; p <= n; ++p) { int c = 0; for (int i = 0; i < n; ++i) c += StepSequencer::euclid (i, p, n, 3); CHECK (c == p, "E(%d,%d) has %d", p, n, c); }
    // Polymetric: five notes over a rhythm of three.
    StepSequencer q; StepSequencer::Settings s; s.mode = StepSequencer::Polymetric; s.length = 5; s.pulses = 3; auto p = ladder(); p.seq[0].steps[1].gate = false;
    std::string got; for (int k = 0; k < 15; ++k) { const auto r = q.resolve (k, s, p.seq[0]); got += r.plays ? (char) ('0' + r.note - 40) : '.'; }
    CHECK (got == "0.23.01.34.12.4", "polymetric %s", got.c_str());
    s = {}; s.length = 4; s.repeat = 2; got.clear(); for (int k = 0; k < 9; ++k) got += (char) ('0' + q.resolve (k, s, p.seq[0]).index); CHECK (got == "001122330", "repeat %s", got.c_str());
    int n = 0; s = {}; s.probability = 0.3; for (int k = 0; k < 10000; ++k) n += q.resolve (k, s, ladder().seq[0]).plays; CHECK (n > 2800 && n < 3200, "probability: %d of 10000", n);
    // Generated sequences stay in their scale and differ from each other.
    for (int sc = 0; sc < 8; ++sc) for (int seed = 0; seed < 20; ++seed)
    {
        Sequence x, y; generateSequence (x, 16, sc, 48, 0.6, (uint64_t) seed); generateSequence (y, 16, sc, 48, 0.6, (uint64_t) seed + 100);
        bool in = true, differ = false; for (int i = 0; i < 16; ++i) { const int pc = (x.steps[(size_t) i].note - 48 + 1200) % 12; bool f = false; for (int k = 0; k < generatorScales[sc].count; ++k) f |= generatorScales[sc].notes[k] == pc; in &= f; differ |= x.steps[(size_t) i].note != y.steps[(size_t) i].note; }
        CHECK (in && differ, "generator scale %d", sc);
    }
}

static void testSequencerVoices()
{
    // A running sequencer keeps its voice; the keyboard uses the other seven.
    SynthEngine e; seqSetup (e, 0, 1); e.params.global[GP::gFollow] = 0; e.params.global[GP::gPlay] = 1; e.params.setAllVoices (VP::aeSustain, 1); e.prepare (48000); auto p = ladder(); p.seq[0].steps[0].length = 1; e.setSequences (p);
    std::vector<Event> keys; for (int i = 0; i < 9; ++i) keys.push_back (on (70 + i, 0.05));
    render (e, 0.3, 48000, keys);
    CHECK (e.voice (0).getNote() == 40, "voice 1 still plays the sequence: %d", e.voice (0).getNote());
    // Switched off: the voice returns to the keyboard.
    e.params.global[GP::gPlay] = 0; e.params.setAllVoices (VP::aeRelease, 0.01); std::vector<Event> up; for (int i = 0; i < 9; ++i) up.push_back (off (70 + i, 0)); render (e, 0.5, 48000, up); CHECK (e.activeVoices() == 0, "all quiet: %d", e.activeVoices());
    keys.clear(); for (int i = 0; i < 8; ++i) keys.push_back (on (80 + i)); render (e, 0.05, 48000, keys); CHECK (e.activeVoices() == 8, "eight voices again");

    // Sequencer 1 plays voice 5, with microtonal pitch.
    SynthEngine t; sinePatch (t.params); seqSetup (t, 0, 1); t.params.global[GP::gPlay] = 1; t.params.voice[0][VP::sqTarget] = 5; t.params.voice[0][VP::sqDiv] = 0; t.prepare (48000); p = ladder(); p.seq[0].steps[0].note = 69; p.seq[0].steps[0].pitch = 0.5f; p.seq[0].steps[0].length = 1; t.setSequences (p);
    const auto a = render (t, 0.8, 48000);
    CHECK (t.voice (4).isActive() && ! t.voice (0).isActive() && std::abs (cents (measureHz (a.l, 452.9, 48000, 12000), 440) - 50) < 0.2, "quarter tone on voice 5: %.2f cents", cents (measureHz (a.l, 452.9, 48000, 12000), 440));

    // Slide: no new attack, and the pitch moves over the glide time.
    SynthEngine g; sinePatch (g.params); seqSetup (g, 0, 2); g.params.global[GP::gPlay] = 1; g.params.voice[0][VP::sqDiv] = 9; g.params.voice[0][VP::glide] = 0.2; g.prepare (48000); p = ladder(); p.seq[0].steps[0].note = 48; p.seq[0].steps[1].note = 60; p.seq[0].steps[1].glide = true; g.setSequences (p);
    render (g, 0.6, 48000); CHECK (std::abs (g.voice (0).getPitch() - 54) < 0.1 && g.voice (0).getLevel() > 0.99, "slide at %.2f, level %.2f", g.voice (0).getPitch(), g.voice (0).getLevel());

    // Free voices: goes through normal allocation.
    SynthEngine f; seqSetup (f, 3, 1); f.params.global[GP::gPlay] = 1; f.params.voice[3][VP::sqTarget] = 9; f.params.setAllVoices (VP::aeSustain, 1); f.params.setAllVoices (VP::aeRelease, 3); f.prepare (48000); f.setSequences (ladder()); render (f, 0.4, 48000); CHECK (f.activeVoices() >= 1, "free voices");

    // The step's modulation value reaches another voice through the matrix.
    SynthEngine m; seqSetup (m, 1, 2); m.params.global[GP::gPlay] = 1; m.params.voice[1][VP::sqDiv] = 9; m.prepare (48000); p = ladder(); p.seq[1].steps[0].mod = 1; p.seq[1].steps[1].mod = -1; m.setSequences (p);
    m.setModulation (wires ({ wire (ModSrc::SeqMod, VP::aPW, 0.25, 2, 7) }));
    render (m, 0.3, 48000); const double hi = m.effective (6)[VP::aPW]; render (m, 0.5, 48000); const double lo = m.effective (6)[VP::aPW];
    CHECK (hi > 0.73 && lo < 0.27, "sequencer 2 to voice 7: %.2f, %.2f", hi, lo);

    // Keyboard: transpose, and gate + transpose.
    SynthEngine k; seqSetup (k, 0, 1); k.params.global[GP::gPlay] = 1; k.params.voice[0][VP::sqKeys] = 2; k.prepare (48000); k.setSequences (ladder());
    auto n = onsets (playHost (k, 0.5, 48000, 120, 0, [] { return 64; }, false)); CHECK (n.empty(), "silent without a key");
    n = onsets (playHost (k, 0.5, 48000, 120, 0, [] { return 64; }, false, { on (67) })); CHECK (n.size() >= 3 && n[0].note == 47, "key 67 transposes by 7");
}

static void testArpeggiator()
{
    auto play = [] (int mode, int oct, const std::function<void (ParamSnapshot&)>& f, std::vector<Event> keys = { on (64), on (60), on (67) }, double sec = 1.5)
    {
        SynthEngine e; e.params.global[GP::arOn] = 1; e.params.global[GP::arMode] = mode; e.params.global[GP::arOct] = oct; e.params.global[GP::gMidiOut] = 1; f (e.params); e.prepare (48000);
        return playHost (e, sec, 48000, 120, 0, [] { return 480; }, false, keys);
    };
    auto text = [] (const std::vector<Note>& v, size_t n) { std::string s; size_t i = 0; for (auto& x : onsets (v)) if (i++ < n) s += std::to_string (x.note) + " "; return s; };
    auto none = [] (ParamSnapshot&) {};
    using A = ArpeggiatorEngine;
    CHECK (text (play (A::Up, 2, none), 7) == "60 64 67 72 76 79 60 ", "up: %s", text (play (A::Up, 2, none), 7).c_str());
    CHECK (text (play (A::Down, 1, none), 4) == "67 64 60 67 ", "down"); CHECK (text (play (A::UpDown, 1, none), 5) == "60 64 67 64 60 ", "up/down"); CHECK (text (play (A::AsPlayed, 1, none), 4) == "64 60 67 64 ", "as played");
    CHECK (text (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arBack] = 1; }), 3) == "67 64 60 ", "backward");
    CHECK (text (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arRepeat] = 2; p.global[GP::arTrans] = 5; }), 4) == "65 65 69 69 ", "repeat and transpose");
    auto c = onsets (play (A::Chord, 1, none)); CHECK (c.size() >= 6 && c[0].at == 0 && c[2].at == 0 && c[3].at == 6000, "chord");
    auto o = onsets (play (A::OrderRandom, 1, none, { on (60), on (62), on (64), on (65) }, 2)); bool perm = o.size() >= 12; for (size_t i = 0; perm && i + 4 <= 12; i += 4) { int sum = 0; for (size_t k = 0; k < 4; ++k) sum += 1 << (o[i + k].note - 60); perm = sum == 0b110101; } CHECK (perm, "each cycle plays every note once");
    auto r = onsets (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arRatchet] = 4; })); CHECK (r[1].at == 1500 && r[1].note == r[0].note && r[4].at == 6000, "ratchet");
    auto t = onsets (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arDiv] = 13; })); CHECK (t[1].at == 8000 && t[3].at == 24000, "eighth triplets: %ld", t[1].at);
    // Hold keeps playing after release, latch adds keys one by one.
    const std::vector<Event> tap { on (60), off (60, 0.1), on (64, 0.6), off (64, 0.7) };
    CHECK (onsets (play (A::Up, 1, none, tap)).size() <= 3, "stops with the keys");
    auto h = onsets (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arHold] = 1; }, tap)); CHECK (h.size() >= 11 && h.back().note == 64 && h[h.size() - 2].note == 64, "hold replaces");
    h = onsets (play (A::Up, 1, [] (ParamSnapshot& p) { p.global[GP::arLatch] = 1; }, tap)); CHECK (h.back().note + h[h.size() - 2].note == 124, "latch adds");
    // Every note that starts also ends.
    auto all = play (A::Up, 2, [] (ParamSnapshot& p) { p.global[GP::arGate] = 1; p.global[GP::arRatchet] = 3; p.global[GP::arSwing] = 0.7; }, { on (60), on (64), off (60, 0.8), off (64, 0.9) }, 2); int bal = 0; for (auto& x : all) bal += x.on ? 1 : -1; CHECK (bal == 0, "hanging notes: %d", bal);
    // Together with sequencer 1: transposed by it, or driven by its rhythm.
    SynthEngine e; seqSetup (e, 0, 4); e.params.global[GP::gMidiOut] = 1; e.params.global[GP::arOn] = 1; e.params.global[GP::arSeq] = 2; e.prepare (48000); auto p = ladder(); p.seq[0].steps[1].gate = p.seq[0].steps[2].gate = false; e.setSequences (p);
    auto s = onsets (playHost (e, 1.1, 48000, 120, 0, [] { return 512; }, true, { on (60), on (64) }));
    CHECK (s.size() >= 5 && s[1].at == 18000 && s[2].at == 24000 && s[3].at == 42000, "rhythm from sequencer 1: %ld %ld", s[1].at, s[2].at);
    // Voices outside the arpeggiator's pool are never used by it.
    SynthEngine v; v.params.global[GP::arOn] = 1; v.params.global[GP::arOct] = 3; for (size_t i = 4; i < 8; ++i) v.params.voice[i][VP::vArp] = 0; v.params.setAllVoices (VP::aeRelease, 3); v.prepare (48000); render (v, 1.5, 48000, { on (60), on (64), on (67) });
    CHECK (v.voice (3).isActive() && ! v.voice (4).isActive(), "voice pool");
}

static void testRecording()
{
    SynthEngine e; seqSetup (e, 2, 8); e.prepare (48000); e.recordSequence = 2;
    render (e, 0.4, 48000, { on (60), off (60, 0.05), on (62, 0.1), off (62, 0.15), on (64, 0.2) });
    SynthEngine::Recorded r; std::vector<SynthEngine::Recorded> got; while (e.popRecorded (r)) got.push_back (r);
    CHECK (got.size() == 3 && got[1].step == 1 && got[2].step == 2 && got[2].note == 64 && got[2].sequence == 2, "step recording");
    // Running at 120 BPM: a key 0.02 s late still lands on its step.
    SynthEngine f; seqSetup (f, 0, 8); f.prepare (48000); f.setSequences (SequencePatch()); f.recordSequence = 0;
    playHost (f, 1.2, 48000, 120, 0, [] { return 256; }, true, { on (60, 0.25 + 0.02), off (60, 0.25 + 0.02 + 0.0625), on (67, 0.75 - 0.03) });
    got.clear(); while (f.popRecorded (r)) got.push_back (r);
    CHECK (got.size() == 3 && got[0].step == 2 && got[1].step == 2 && std::abs (got[1].length - 0.5) < 0.01 && got[2].step == 6, "live recording");
}

static void testSequencerStress()
{
    Rng rng; rng.seed (404); long allocs = 0, notes = 0;
    for (int i = 0; i < 60; ++i)
    {
        const double fs = kRates[i % 6]; SynthEngine e; randomPatch (e.params, rng, i & 1); e.params.global[GP::gQuality] = 0; e.params.global[GP::gMidiOut] = 2; e.params.global[GP::arOn] = rng.uni() < 0.6; e.prepare (fs);
        auto fill = [&] { SequencePatch p; for (auto& q : p.seq) for (auto& s : q.steps) { s.on = rng.uni() < 0.9; s.gate = rng.uni() < 0.7; s.accent = rng.uni() < 0.3; s.glide = rng.uni() < 0.3; s.note = (int) (rng.uni() * 128); s.length = (float) rng.uni(); s.velocity = (float) rng.uni(); s.probability = (float) rng.uni(); s.mod = (float) rng.bi(); s.ratchet = 1 + (int) (rng.uni() * 8); s.pitch = (float) rng.bi(); } return p; };
        e.setSequences (fill()); e.setModulation (randomWires (rng, 40));
        std::vector<double> l (1024), r (1024); double beat = rng.uni() * 100 - 10, pk = 0; bool fin = true; int bal = 0;
        for (int b = 0; b < (int) (fs / 1024 * 1.2); ++b)
        {
            const int n = 1 + (int) (rng.uni() * 1023); const double bpm = 40 + rng.uni() * 240;
            if (rng.uni() < 0.03) beat = rng.uni() * 200;
            if (rng.uni() < 0.04) e.setSequences (fill());
            if (rng.uni() < 0.05) { const double keep = e.params.global[GP::gMidiOut]; randomPatch (e.params, rng, true); e.params.global[GP::gMidiOut] = keep; e.params.global[GP::gQuality] = 0; }
            e.setTransport (bpm, beat, rng.uni() < 0.95);
            Event ev[2] { { rng.uni() < 0.6 ? Event::NoteOn : Event::NoteOff, 0, 0, 40 + (int) (rng.uni() * 40), 1 }, { Event::Controller, 0, 0, 64, rng.uni() } };
            const long before = gAllocs; e.process (l.data(), r.data(), n, ev, (int) (rng.uni() * 3)); allocs += gAllocs - before; beat += n * bpm / 60 / fs;
            notes += e.midiOutCount(); for (int k = 0; k < e.midiOutCount(); ++k) { bal += e.midiOut()[k].type == Event::NoteOn ? 1 : -1; fin &= e.midiOut()[k].offset >= 0 && e.midiOut()[k].offset < n; }
            for (int k = 0; k < n; ++k) { fin &= std::isfinite (l[(size_t) k] + r[(size_t) k]); pk = std::max ({ pk, std::abs (l[(size_t) k]), std::abs (r[(size_t) k]) }); }
        }
        // Everything off: no note may hang.
        e.params.global[GP::gPlay] = e.params.global[GP::gFollow] = e.params.global[GP::arOn] = 0; e.process (l.data(), r.data(), 64, nullptr, 0); for (int k = 0; k < e.midiOutCount(); ++k) bal += e.midiOut()[k].type == Event::NoteOn ? 1 : -1;
        CHECK (fin && pk <= 1 && bal == 0, "case %d: peak %.2f, balance %d", i, pk, bal);
    }
    CHECK (allocs == 0, "%ld allocations", allocs); std::printf ("  60 sessions, %ld note messages, %ld allocations while processing\n", notes, allocs);
}

//==============================================================================
// Runs one effect unit on a signal made by f(i).
static Audio throughFx (const FxSettings& s, double fs, double seconds, const std::function<double (int)>& f, int index = 0)
{
    auto u = std::make_unique<EffectUnit>(); u->prepare (fs, index); Audio a; const int n = (int) (seconds * fs); a.l.resize ((size_t) n); a.r.resize ((size_t) n);
    for (int i = 0; i < n; ++i) a.l[(size_t) i] = a.r[(size_t) i] = f (i);
    for (int p = 0; p < n; p += 32) u->process (s, a.l.data() + p, a.r.data() + p, std::min (32, n - p));
    return a;
}
static FxSettings fxSet (int type, double fs, double mix = 1) { FxSettings s; s.type = type; s.mix = mix; s.time.fs = fs; for (size_t i = 0; i < 5; ++i) s.p[i] = voiceFx[type].ctl[i].def; return s; }
static double unmap (const FxCtl& c, double v) { return c.log ? std::log (v / c.lo) / std::log (c.hi / c.lo) : (v - c.lo) / (c.hi - c.lo); }

static void testVoiceEffects()
{
    Rng rng; rng.seed (8);
    auto music = [] (double fs) { return [fs] (int i) { const double t = i / fs; return 0.3 * std::sin (kTwoPi * 220 * t) + 0.2 * std::sin (kTwoPi * 331 * t) * (std::fmod (t, 0.5) < 0.25) + 0.1 * std::sin (kTwoPi * 1730 * t); }; };
    const auto choices = splitChoices (voiceParams[VP::x1Type].choices);
    CHECK ((int) choices.size() == Fx::count, "type list"); for (int t = 0; t < Fx::count; ++t) CHECK (choices[(size_t) t] == voiceFx[t].name, "name %d", t);
    for (int type = 1; type < Fx::count; ++type)
    {
        const auto dry = throughFx (fxSet (Fx::Off, 48000), 48000, 1.2, music (48000));
        const auto zero = throughFx (fxSet (type, 48000, 0), 48000, 1.2, music (48000)); double d = 0; for (size_t i = 0; i < dry.l.size(); ++i) d = std::max (d, std::abs (zero.l[i] - dry.l[i]));
        CHECK (d < 1e-12, "%s at mix 0 changes the signal by %.1e", voiceFx[type].name, d);
        auto s = fxSet (type, 48000); if (type == Fx::SpecFreeze) s.p[0] = 1; if (type == Fx::Glitch || type == Fx::Stutter) s.p[1] = 1; if (type == Fx::StereoSpread) s.p[2] = 0.3;
        const auto wet = throughFx (s, 48000, 1.2, music (48000)); double diff = 0; for (size_t i = 24000; i < dry.l.size(); ++i) diff += std::max (std::pow (wet.l[i] - dry.l[i], 2), std::pow (wet.r[i] - dry.r[i], 2));
        const double g = dB (wet.rms (24000) / dry.rms (24000));
        CHECK (wet.finite() && std::sqrt (diff / 33600) > 0.004 && g > -22 && g < 12, "%s: level %.1f dB, difference %.4f", voiceFx[type].name, g, std::sqrt (diff / 33600));
        // Extreme and random settings at every rate
        for (int k = 0; k < 8; ++k)
        {
            const double fs = kRates[(type + k) % 6]; auto x = fxSet (type, fs); for (double& p : x.p) p = k < 2 ? k : rng.uni() < 0.5 ? rng.uni() : std::round (rng.uni()); x.time.sync = k & 1; x.time.divisionSeconds = 0.01 + rng.uni() * 3; x.time.divisionBeats = x.time.divisionSeconds * 2;
            const auto a = throughFx (x, fs, 1.0, [&] (int) { return rng.bi(); }, k * 2);
            CHECK (a.finite() && a.peak() < 12, "%s extreme %d: peak %.1f", voiceFx[type].name, k, a.peak());
        }
    }
    // Delay times are exact, free and synced.
    for (int type : { Fx::DigitalDelay, Fx::PingPong }) for (bool sync : { false, true })
    {
        auto s = fxSet (type, 48000); s.p[0] = unmap (voiceFx[type].ctl[0], 250); s.p[1] = 0; s.p[2] = 1; s.p[3] = type == Fx::PingPong ? 1 : 0.5; s.time.sync = sync; s.time.divisionSeconds = 0.25;
        const auto a = throughFx (s, 48000, 0.6, [] (int i) { return i == 4800 ? 1.0 : 0.0; }); size_t at = 0; for (size_t i = 0; i < a.l.size(); ++i) if (std::abs (a.l[i]) > std::abs (a.l[at])) at = i;
        CHECK (std::abs ((double) at - 16800) <= 2, "%s repeats after %zu", voiceFx[type].name, at - 4800);
    }
    // Pitch and frequency
    auto tone = [] (int i) { return 0.5 * std::sin (kTwoPi * 440 * i / 48000); };
    for (int semis : { -12, -5, 7, 12 }) { auto s = fxSet (Fx::PitchShift, 48000); s.p[0] = unmap (voiceFx[Fx::PitchShift].ctl[0], semis); const double want = 440 * std::exp2 (semis / 12.0); const auto a = throughFx (s, 48000, 2, tone); double best = 0, f0 = 0; for (double f = want * 0.94; f < want * 1.06; f += 0.5) { const double l = toneLevel (a.l, 24000, 65536, f, 48000); if (l > best) { best = l; f0 = f; } } CHECK (std::abs (cents (f0, want)) < 6 && toneLevel (a.l, 24000, 65536, 440, 48000) < best * 0.3, "shift %d gives %.1f Hz", semis, f0); }
    { auto s = fxSet (Fx::FreqShift, 48000); s.p[0] = unmap (voiceFx[Fx::FreqShift].ctl[0], 100); s.p[2] = 0; const auto a = throughFx (s, 48000, 1, tone); CHECK (std::abs (dB (toneLevel (a.l, 9600, 38400, 540, 48000) / 0.5)) < 0.3 && dB (toneLevel (a.l, 9600, 38400, 340, 48000)) < -45, "frequency shift"); }
    { auto s = fxSet (Fx::RingMod, 48000); s.p[0] = unmap (voiceFx[Fx::RingMod].ctl[0], 100); s.p[3] = 0; const auto a = throughFx (s, 48000, 1, tone); CHECK (std::abs (dB (toneLevel (a.l, 9600, 38400, 540, 48000) / 0.25)) < 0.3 && dB (toneLevel (a.l, 9600, 38400, 440, 48000)) < -60, "ring modulator"); }
    // Distortion: aliases of a 5 kHz tone stay low at 4x oversampling.
    for (int type : { Fx::Tube, Fx::Fuzz, Fx::SoftClip, Fx::HardClip }) { auto s = fxSet (type, 48000); s.p[0] = 0.4; s.p[1] = 0; s.p[2] = type == Fx::SoftClip ? 1 : 0; s.p[3] = 1; const double f0 = 4987; const auto a = throughFx (s, 48000, 1, [f0] (int i) { return 0.5 * std::sin (kTwoPi * f0 * i / 48000); }); double worst = 0; for (double f = 150; f < 20000; f += 41) { const double h = std::round (f / f0) * f0; if (std::abs (f - h) > 60) worst = std::max (worst, toneLevel (a.l, 9600, 32768, f, 48000)); } CHECK (dB (worst / toneLevel (a.l, 9600, 32768, f0, 48000)) < -48, "%s aliases at %.1f dB", voiceFx[type].name, dB (worst / toneLevel (a.l, 9600, 32768, f0, 48000))); }
    // Freeze holds a tone after the input has ended.
    { auto u = std::make_unique<EffectUnit>(); u->prepare (48000, 0); auto s = fxSet (Fx::SpecFreeze, 48000); s.p[1] = 0; s.p[3] = 0; Audio a; for (int b = 0; b < 4500; ++b) { double l[32], r[32]; for (int i = 0; i < 32; ++i) l[i] = r[i] = b < 1500 ? tone (b * 32 + i) : 0; s.p[0] = b > 1200; u->process (s, l, r, 32); a.l.insert (a.l.end(), l, l + 32); a.r.insert (a.r.end(), r, r + 32); } const double held = toneLevel (a.l, 96000, 40000, 440, 48000); CHECK (std::abs (dB (held / 0.5)) < 3, "frozen tone at %.1f dB", dB (held / 0.5)); }
}

static void testReverbs()
{
    // Decay time by backward integration of an impulse response, against the Decay control.
    for (double fs : { 48000.0, 96000.0 }) for (int kind : { MFx::Hall, MFx::Shimmer, MFx::Dark }) for (double want : { 1.5, 4.0 })
    {
        auto fx = std::make_unique<MasterEffect>(); fx->prepare (fs, kind); double p[5]; for (int i = 0; i < 5; ++i) p[i] = masterFx[kind].ctl[i].def; p[1] = unmap (masterFx[kind].ctl[1], want * 1000);
        if (kind == MFx::Shimmer) { p[2] = 0; p[4] = 1; } if (kind == MFx::Hall) p[2] = 1; if (kind == MFx::Dark) { p[2] = 0; p[4] = 0; }
        const int n = (int) (fs * want * 1.6) / 32 * 32; std::vector<double> l ((size_t) n), r ((size_t) n); l[0] = r[0] = 1; FxTime t; t.fs = fs;
        for (int i = 0; i < n; i += 32) fx->processWet (p, t, l.data() + i, r.data() + i, 32);
        // Judged in the mid band, where neither the low nor the high decay control acts.
        for (auto* v : { &l, &r }) { OnePole a, b; const double ca = OnePole::coef (400, fs), cb = OnePole::coef (1500, fs); for (auto& x : *v) x = b.lp (a.hp (x, ca), cb); }
        std::vector<double> e ((size_t) n + 1, 0); for (int i = n; --i >= 0;) e[(size_t) i] = e[(size_t) i + 1] + l[(size_t) i] * l[(size_t) i];
        auto when = [&] (double db) { for (int i = 0; i < n; ++i) if (10 * std::log10 (e[(size_t) i] / e[0]) < db) return i / fs; return 99.0; };
        const double t60 = (when (-35) - when (-5)) * 2; CHECK (std::abs (t60 / want - 1) < 0.3, "%s %.1f s measures %.2f s at %.0f", masterFx[kind].name, want, t60, fs);
        double c = 0, a = 0, b = 0; for (int i = (int) (0.1 * fs); i < n; ++i) { c += l[(size_t) i] * r[(size_t) i]; a += l[(size_t) i] * l[(size_t) i]; b += r[(size_t) i] * r[(size_t) i]; } CHECK (std::abs (c / std::sqrt (a * b)) < 0.35, "%s correlation %.2f", masterFx[kind].name, c / std::sqrt (a * b));
        // Echo density: the tail must sound like noise, not like separate echoes (kurtosis near 3).
        double m2 = 0, m4 = 0; int k = 0; for (int i = (int) (0.25 * fs); i < (int) (0.4 * fs); ++i, ++k) { m2 += l[(size_t) i] * l[(size_t) i]; m4 += std::pow (l[(size_t) i], 4); } m2 /= k; m4 /= k; CHECK (m4 / (m2 * m2) < 5.5, "%s kurtosis %.1f", masterFx[kind].name, m4 / (m2 * m2));
    }
    // Shimmer: an octave appears above the input.
    auto fx = std::make_unique<MasterEffect>(); fx->prepare (48000, MFx::Shimmer); double p[5]; for (int i = 0; i < 5; ++i) p[i] = masterFx[MFx::Shimmer].ctl[i].def; p[2] = 1; p[4] = 1; FxTime t; std::vector<double> l (192000), r;
    for (size_t i = 0; i < l.size(); ++i) l[i] = 0.2 * std::sin (kTwoPi * 440 * (double) i / 48000); r = l; for (size_t i = 0; i < l.size(); i += 32) fx->processWet (p, t, l.data() + i, r.data() + i, 32);
    auto band = [&] (double f) { double s = 0; for (double q = -8; q <= 8; q += 1) s += std::pow (toneLevel (l, 144000, 48000, f + q, 48000), 2); return s; }; CHECK (10 * std::log10 (band (880) / band (440)) > -30 && band (880) > 30 * band (740), "octave at %.1f dB", 10 * std::log10 (band (880) / band (440)));
}

static void testMasterEffects()
{
    Rng rng; rng.seed (77); MasterRack rack; rack.prepare (48000);
    for (int kind = 0; kind < MFx::count; ++kind) for (int k = 0; k < 10; ++k)
    {
        const double fs = kRates[(kind + k) % 6]; auto fx = std::make_unique<MasterEffect>(); fx->prepare (fs, kind); double p[5]; for (int i = 0; i < 5; ++i) p[i] = k == 0 ? masterFx[kind].ctl[i].def : k < 3 ? k - 1 : rng.uni() < 0.5 ? rng.uni() : std::round (rng.uni());
        if (k == 0 && kind == MFx::SpecFreeze) p[0] = 1; if (k == 0 && kind == MFx::Glitch) p[1] = 1;
        FxTime t; t.fs = fs; t.sync = k & 1; t.divisionSeconds = 0.02 + rng.uni() * 2; t.divisionBeats = t.divisionSeconds * 2; const int n = (int) (fs * 2.5) / 32 * 32; std::vector<double> l ((size_t) n), r ((size_t) n);
        for (int i = 0; i < n; ++i) { l[(size_t) i] = 0.4 * rng.bi(); r[(size_t) i] = 0.4 * rng.bi(); } double pk = 0, e = 0; bool fin = true;
        for (int i = 0; i < n; i += 32) { t.beats = i / fs * 2; fx->processWet (p, t, l.data() + i, r.data() + i, 32); } for (int i = 0; i < n; ++i) { fin &= std::isfinite (l[(size_t) i] + r[(size_t) i]); pk = std::max ({ pk, std::abs (l[(size_t) i]), std::abs (r[(size_t) i]) }); if (i > n / 2) e += l[(size_t) i] * l[(size_t) i]; }
        CHECK (fin && pk < 14 && (k > 0 || std::sqrt (e / n * 2) > 0.01), "%s case %d: peak %.1f rms %.3f", masterFx[kind].name, k, pk, std::sqrt (e / n * 2));
    }
    CHECK (isValidOrder (defaultOrder()), "default order");
}

static void testRouting()
{
    auto level = [] (const std::function<void (ParamSnapshot&)>& f, double sec = 0.6) { auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); f (e->params); e->prepare (48000); return render (*e, sec, 48000, { on (69) }); };
    const auto dry = level ([] (ParamSnapshot&) {});
    auto same = [&] (const Audio& a) { double d = 0; for (size_t i = 0; i < a.l.size(); ++i) d = std::max (d, std::abs (a.l[i] - dry.l[i])); return d; };
    // The four chains: master distortion and a master effect act only where they should.
    for (int chain = 0; chain < 4; ++chain)
    {
        const double dist = same (level ([=] (ParamSnapshot& p) { p.setAllVoices (VP::vChain, chain); p.global[GP::dsOn] = 1; p.global[GP::dsDrive] = 0.8; })), fx = same (level ([=] (ParamSnapshot& p) { p.setAllVoices (VP::vChain, chain); p.global[GP::xShiftOn] = 1; p.global[GP::xShiftMix] = 1; }));
        CHECK ((dist > 0.01) == (chain == 0 || chain == 2) && (fx > 0.01) == (chain < 2), "chain %d: distortion %.3f, effects %.3f", chain, dist, fx);
        CHECK (same (level ([=] (ParamSnapshot& p) { p.setAllVoices (VP::vChain, chain); })) < 1e-12, "chain %d alone is transparent", chain);
    }
    // Own output: the voice leaves the main output and arrives, at the same level, on its own.
    { auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); e->params.voice[1][VP::vChain] = VoiceChain::OwnOutput; e->prepare (48000); std::vector<std::vector<double>> buf (16, std::vector<double> (24000)); double* outs[16]; for (size_t i = 0; i < 16; ++i) outs[i] = buf[i].data(); std::vector<double> l (24000), r (24000); Event ev[2] { on (57), on (69) }; e->process (l.data(), r.data(), 24000, ev, 2, outs);
      CHECK (toneLevel (l, 9600, 9600, 220, 48000) > 0.1 && toneLevel (l, 9600, 9600, 440, 48000) < 1e-4 && std::abs (dB (toneLevel (buf[2], 9600, 9600, 440, 48000) / toneLevel (l, 9600, 9600, 220, 48000))) < 0.05 && toneLevel (buf[0], 9600, 9600, 220, 48000) == 0, "own output"); }
    // Dual mono: voice 1 left, voice 2 right.
    { auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); e->params.global[GP::gDual] = 1; e->prepare (48000); const auto a = render (*e, 0.6, 48000, { on (57), on (69) }); CHECK (toneLevel (a.l, 9600, 9600, 440, 48000) < 1e-6 && toneLevel (a.r, 9600, 9600, 220, 48000) < 1e-6 && toneLevel (a.r, 9600, 9600, 440, 48000) > 0.1, "dual mono"); }
    // Serial with two full-wet shifters adds up; parallel keeps them apart.
    auto two = [&] (int mode) { return level ([=] (ParamSnapshot& p) { p.global[GP::gRoute] = mode; for (int b : { (int) GP::xShiftOn, (int) GP::xMultitapOn }) { p.global[(size_t) b] = 1; p.global[(size_t) b + 6] = 1; } p.global[GP::xShiftP1] = unmap (masterFx[MFx::FreqShift].ctl[0], 100); p.global[GP::xShiftP3] = 0; p.global[GP::xShiftP4] = 0; p.global[GP::xMultitapP2] = 0; p.global[GP::xMultitapP1] = 0; }); };
    const auto se = two (0), pa = two (1), hy = two (2);
    CHECK (toneLevel (se.l, 14400, 9600, 440, 48000) < 0.003 && toneLevel (pa.l, 14400, 9600, 440, 48000) > 0.1 && toneLevel (hy.l, 14400, 9600, 440, 48000) < 0.003 && toneLevel (hy.l, 14400, 9600, 540, 48000) > 0.1, "serial %.4f, parallel %.3f, hybrid %.4f, shifted %.4f", toneLevel (se.l, 14400, 9600, 440, 48000), toneLevel (pa.l, 14400, 9600, 440, 48000), toneLevel (hy.l, 14400, 9600, 440, 48000), toneLevel (hy.l, 14400, 9600, 540, 48000));
    // Cross-voice: voice 1's sound comes out of voice 2's effect.
    { auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); e->params.global[GP::gRoute] = RoutingMode::CrossVoice; e->params.global[GP::gCross] = 1; auto& v2 = e->params.voice[1]; v2[VP::x1Type] = Fx::FreqShift; v2[VP::x1Mix] = 1; v2[VP::x1P1] = unmap (voiceFx[Fx::FreqShift].ctl[0], 100); v2[VP::x1P3] = 0; v2[VP::x1P4] = 0; e->prepare (48000); const auto a = render (*e, 0.8, 48000, { on (69) }, 100); CHECK (toneLevel (a.l, 14400, 19200, 540, 48000) > 0.03, "cross-voice %.4f", toneLevel (a.l, 14400, 19200, 540, 48000)); }
    // Effect tails outlive the note, then the engine goes quiet.
    { auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); e->params.setAllVoices (VP::aeRelease, 0.01); e->params.setAllVoices (VP::x1Type, Fx::DigitalDelay); e->params.setAllVoices (VP::x1P1, unmap (voiceFx[Fx::DigitalDelay].ctl[0], 500)); e->params.setAllVoices (VP::x1P2, 0.5); e->prepare (48000); const auto a = render (*e, 14, 48000, { on (69), off (69, 0.1) }); CHECK (e->activeVoices() == 0 && a.rms (26000, 30000) > 0.02 && a.rms (50500, 52000) > 0.01 && a.rms (620000) < 1e-6, "tail %.4f, end %.1e", a.rms (26000, 30000), a.rms (620000)); }
    // Analog chain off is exact, and each stage does its work.
    CHECK (same (level ([] (ParamSnapshot& p) { p.global[GP::tbOn] = 1; p.global[GP::tbMix] = 0; })) < 0.2, "tube dry");
    const auto tube = level ([] (ParamSnapshot& p) { p.global[GP::tbOn] = 1; p.global[GP::tbDrive] = 0.6; p.global[GP::tbAsym] = 1; }); CHECK (toneLevel (tube.l, 14400, 9600, 880, 48000) > 0.02 * toneLevel (tube.l, 14400, 9600, 440, 48000), "asymmetric tube makes even harmonics");
    const auto lp = level ([] (ParamSnapshot& p) { p.global[GP::mfOn] = 1; p.global[GP::mfCut] = 110; p.global[GP::mfRes] = 0; }); CHECK (dB (toneLevel (lp.l, 14400, 9600, 440, 48000) / toneLevel (dry.l, 14400, 9600, 440, 48000)) < -20, "master low pass");
    const auto side = level ([] (ParamSnapshot& p) { p.global[GP::mfOn] = 1; p.global[GP::mfCut] = 110; p.global[GP::mfSides] = 1; }); CHECK (toneLevel (side.r, 14400, 9600, 440, 48000) > 8 * toneLevel (side.l, 14400, 9600, 440, 48000), "left only");
}

static void testFeedbackMatrix()
{
    // Each of the 42 paths alone at full amount, both signs, without protection: bounded for 6 s, and audible.
    int heard = 0;
    for (int s = 0; s < 7; ++s) for (int d = 0; d < 6; ++d) for (double amt : { 1.0, -1.0 })
    {
        auto run = [&] (double a) { auto e = std::make_unique<SynthEngine>(); auto& p = e->params; p.setAllVoices (VP::fCut, 2500); p.setAllVoices (VP::fRes, 0.8); p.setAllVoices (VP::aRand, 0); p.global[GP::gQuality] = 0; p.global[GP::fbOn] = 1; p.global[GP::fbProtect] = 0; p.global[GP::fbDamp] = 0; p.global[GP::fbCut] = 18000; p.global[GP::fbTime] = 3; p.global[GP::xTapeOn] = 1; p.global[GP::xGrainOn] = 1; p.global[(size_t) (GP::fOscOsc + s * 6 + d)] = a; e->prepare (48000); return render (*e, 6, 48000, { on (45), on (52) }); };
        const auto a = run (amt); double dc = 0; for (size_t i = 144000; i < a.l.size(); ++i) dc += a.l[i]; dc /= 144000; CHECK (a.finite() && a.peak() <= 1 && std::abs (dc) < 0.01, "path %d>%d %+.0f: peak %.2f dc %.4f", s, d, amt, a.peak(), dc);
        if (amt > 0) { const auto b = run (0); double diff = 0; for (size_t i = 24000; i < a.l.size(); ++i) diff += std::pow (a.l[i] - b.l[i], 2); const bool h = std::sqrt (diff / (double) a.l.size()) > 1e-4; heard += h; CHECK (h, "path %d>%d has no effect", s, d); }
    }
    std::printf ("  %d of 42 paths audible\n", heard);
    // Everything at once, at every rate; then the note ends. Protection limits the level.
    for (double fs : kRates) for (double protect : { 0.0, 1.0 })
    {
        auto e = std::make_unique<SynthEngine>(); auto& p = e->params; p.global[GP::fbOn] = 1; p.global[GP::fbProtect] = protect; p.global[GP::fbDamp] = 0; p.global[GP::gVolume] = 12; p.global[GP::gQuality] = 0; for (int i = 0; i < 42; ++i) p.global[(size_t) (GP::fOscOsc + i)] = (i % 5 == 0) ? -1 : 1; for (int k = 0; k < MFx::count; ++k) p.global[(size_t) (GP::xHallOn + k * 11)] = 1; p.setAllVoices (VP::x1Type, Fx::FeedbackFx); e->prepare (fs); const auto a = render (*e, 4, fs, { on (40), on (47), off (40, 2, fs), off (47, 2, fs) }); CHECK (a.finite() && a.peak() <= 1, "all paths at %.0f: %.2f", fs, a.peak());
    }
}

static void testEffectsStress()
{
    // Random effects, routing, order, feedback and wiring. No allocation, always bounded.
    Rng rng; rng.seed (555); long allocs = 0;
    for (int i = 0; i < 72; ++i)
    {
        const double fs = kRates[i % 6]; auto e = std::make_unique<SynthEngine>(); auto roll = [&] { const double q = i % 2; randomPatch (e->params, rng, i & 1); e->params.global[GP::gQuality] = q; e->params.global[GP::fbOn] = rng.uni() < 0.6; }; roll(); e->prepare (fs); e->setModulation (randomWires (rng, 30));
        std::vector<double> l (1024), r (1024); std::vector<std::vector<double>> own (16, std::vector<double> (1024)); double* outs[16]; for (size_t k = 0; k < 16; ++k) outs[k] = own[k].data(); double pk = 0; bool fin = true, useOwn = i % 3 == 0;
        for (int b = 0; b < (int) (fs / 1024 * 1.4); ++b)
        {
            const int n = 1 + (int) (rng.uni() * 1023); if (rng.uni() < 0.06) roll(); if (rng.uni() < 0.05) { auto o = defaultOrder(); for (int k = 11; k > 0; --k) std::swap (o[(size_t) k], o[(size_t) (rng.uni() * (k + 1))]); e->setEffectOrder (o); }
            e->setTransport (40 + rng.uni() * 200, b * 0.05, rng.uni() < 0.5); Event ev { rng.uni() < 0.6 ? Event::NoteOn : Event::NoteOff, 0, 0, 36 + (int) (rng.uni() * 48), 1 };
            const long before = gAllocs; e->process (l.data(), r.data(), n, &ev, rng.uni() < 0.3, useOwn ? outs : nullptr); allocs += gAllocs - before;
            for (int k = 0; k < n; ++k) { fin &= std::isfinite (l[(size_t) k] + r[(size_t) k] + own[3][(size_t) k]); pk = std::max ({ pk, std::abs (l[(size_t) k]), std::abs (r[(size_t) k]), std::abs (own[3][(size_t) k]) }); }
        }
        CHECK (fin && pk <= 1, "case %d: peak %.3f", i, pk);
    }
    CHECK (allocs == 0, "%ld allocations", allocs); std::printf ("  72 sessions, %ld allocations while processing\n", allocs);
}

static void testEffectsCpu()
{
    auto load = [] (const std::function<void (ParamSnapshot&)>& f, double* worst = nullptr) { auto e = std::make_unique<SynthEngine>(); f (e->params); e->params.setAllVoices (VP::aeSustain, 1); e->prepare (48000); std::vector<Event> ev; for (int i = 0; i < 8; ++i) ev.push_back (on (40 + 5 * i)); render (*e, 0.3, 48000, ev); std::vector<double> l (128), r (128); double w = 0; const auto t0 = std::chrono::steady_clock::now(); for (int i = 0; i < 750; ++i) { const auto a = std::chrono::steady_clock::now(); e->process (l.data(), r.data(), 128, nullptr, 0); w = std::max (w, std::chrono::duration<double> (std::chrono::steady_clock::now() - a).count()); } if (worst) *worst = w * 48000 / 128 * 100; return std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2 * 100; };
    const double base = load ([] (ParamSnapshot&) {}); std::printf ("  8 voices without effects: %.1f%% of a core\n  16 voice slots of one type, added cost:", base); double top = 0; int which = 0;
    for (int t = 1; t < Fx::count; ++t) { const double c = load ([t] (ParamSnapshot& p) { p.setAllVoices (VP::x1Type, t); p.setAllVoices (VP::x2Type, t); }) - base; if (c > top) { top = c; which = t; } if ((t - 1) % 6 == 0) std::printf ("\n   "); std::printf (" %s %.1f%%;", voiceFx[t].name, c); }
    std::printf ("\n  master modules:\n   "); for (int k = 0; k < MFx::count; ++k) std::printf (" %s %.1f%%;", masterFx[k].name, load ([k] (ParamSnapshot& p) { p.global[(size_t) (GP::xHallOn + k * 11)] = 1; }) - base);
    double worst = 0; const double analog = load ([] (ParamSnapshot& p) { p.global[GP::tbOn] = p.global[GP::dsOn] = p.global[GP::mfOn] = 1; }) - base, typical = load ([] (ParamSnapshot& p) { p.setAllVoices (VP::x1Type, Fx::Chorus); p.setAllVoices (VP::x2Type, Fx::TapeDelay); p.global[GP::tbOn] = p.global[GP::xHallOn] = p.global[GP::xTapeOn] = p.global[GP::mfOn] = 1; }, &worst);
    std::printf ("\n  analog chain %.1f%%; typical full patch %.1f%% in total, worst 128-sample block %.0f%%\n", analog, typical, worst); CHECK (typical < 100, "typical patch runs in real time"); (void) which;
}

//==============================================================================
static void testWaveEditing()
{
    using W = WaveEdit; auto diff = [] (const W::Frame& a, const W::Frame& b) { double d = 0; for (size_t i = 0; i < a.size(); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; };
    const auto saw = W::shape (W::Saw), sine = W::shape (W::Sine), square = W::shape (W::Square); const auto h = W::harmonics (saw), q = W::harmonics (square);
    for (int k = 1; k <= 20; ++k) CHECK (std::abs (h[(size_t) k - 1] - 2 / (kPi * k)) < 2e-3 && std::abs (q[(size_t) k - 1] - (k % 2 ? 4 / (kPi * k) : 0)) < 2e-3, "harmonic %d: saw %.4f square %.4f", k, h[(size_t) k - 1], q[(size_t) k - 1]);
    // One harmonic is changed, the others stay.
    auto x = sine; for (auto& s : x) s *= 0.3f; W::setHarmonic (x, 4, 0.25f); auto g = W::harmonics (x); CHECK (std::abs (g[0] - 0.3) < 1e-4 && std::abs (g[4] - 0.25) < 1e-4 && g[1] < 1e-4 && g[7] < 1e-4, "set harmonic %.4f %.4f", g[0], g[4]); W::setHarmonic (x, 4, 0); for (auto& s : x) s /= 0.3f; CHECK (diff (x, sine) < 1e-4, "and removed again");
    // Processes
    x = saw; W::process (x, W::Invert); W::process (x, W::Invert); CHECK (diff (x, saw) == 0, "invert twice"); W::process (x, W::Reverse); W::process (x, W::Reverse); CHECK (diff (x, saw) == 0, "reverse twice");
    x = sine; for (auto& s : x) s = s * 0.1f + 0.3f; W::process (x, W::Normalise); CHECK (diff (x, sine) < 1e-4, "normalise removes offset"); x = W::shape (W::Pulse); x.back() = -0.9f; W::process (x, W::CloseSeam); CHECK (std::abs (x.front() - x.back()) < 1e-4, "seam closed");
    x = saw; W::process (x, W::OddOnly); g = W::harmonics (x); CHECK (g[1] < 1e-4 && g[3] < 1e-4 && g[2] > 0.1, "odd harmonics only"); x = square; W::process (x, W::Smooth); g = W::harmonics (x); CHECK (std::abs (g[0] - q[0]) < 0.02 && W::harmonics (x)[62] < q[62] * 0.6, "smooth softens the top");
    x = sine; W::line (x, 100, 1, 50, 0); CHECK (x[50] == 0 && x[100] == 1 && std::abs (x[75] - 0.5f) < 1e-6 && x[49] == sine[49] && x[101] == sine[101], "line"); W::line (x, -50, 5, 5000, -5); CHECK (std::abs (x[0]) <= 1 && std::abs (x[2047]) <= 1, "line outside the frame");
    // Blend: the ends stay, the middle has the middle spectrum.
    W::Table t (9, sine); t[8] = W::shape (W::Saw); W::blend (t, 0, 8); g = W::harmonics (t[4]); CHECK (diff (t[0], sine) == 0 && std::abs (g[1] / g[0] - (h[1] / 2) / ((1 + h[0]) / 2)) < 0.01, "blend: %.3f", g[1] / g[0]); W::blend (t, 3, 4); W::blend (t, -1, 99); 
    // Edited frames sound as drawn: samples to engine, measured in the audio.
    t.assign (2, sine); W::setHarmonic (t[0], 2, 0.5f); const auto flat = W::flatten (t); auto table = Wavetable::fromAudio (flat.data(), (int) flat.size(), W::kSize); const auto back = W::fromAudio (flat.data(), (int) flat.size(), W::kSize); CHECK (table && table->frames.size() == 2 && back.size() == 2 && diff (back[0], t[0]) < 1e-6, "round trip");
    SynthEngine e; sinePatch (e.params); e.params.setAllVoices (VP::aWave, 6); e.params.setAllVoices (VP::aTable, 5); e.params.setAllVoices (VP::aWtPos, 0); e.setUserWavetable (table.get()); e.prepare (48000); const auto a = render (e, 0.6, 48000, { on (57) }); const double f1 = toneLevel (a.l, 9600, 19200, 220, 48000), f3 = toneLevel (a.l, 9600, 19200, 660, 48000); CHECK (std::abs (f3 / f1 - 0.5) < 0.01, "third harmonic at %.3f of the first", f3 / f1);
    auto shared = SharedTables::get(); for (auto& w : shared->factory) CHECK (W::fromFactory (w).size() == 16, "factory table to edit"); CHECK (W::fromAudio (nullptr, 10, 10).empty(), "empty input");
}

static void testTuning()
{
    Tuning t; HarmonyData h;
    for (int sys = 0; sys < 4; ++sys) { static constexpr int n[] = { 12, 19, 24, 31 }; t.update (sys, Tuning::Steps, 0, h); CHECK (std::abs (t.pitch (60) - 60) < 1e-12 && std::abs (t.pitch (60 + n[sys]) - 72) < 1e-9 && std::abs (t.pitch (61) - 60 - 12.0 / n[sys]) < 1e-9 && std::abs (t.pitch (59) - 60 + 12.0 / n[sys]) < 1e-9, "%d-TET", n[sys]); }
    t.update (Tuning::Tet19, Tuning::Nearest, 2, h); for (int k = 30; k < 100; ++k) CHECK (std::abs (t.pitch (k) - k) <= 6.0 / 19 + 1e-9, "nearest key %d: %.3f", k, t.pitch (k));
    std::string title; const auto bad = parseScala ("! just.scl\n!\nJust intonation\n 7\n!\n 9/8\n 5/4\n 4/3 fourth\n 3/2\n 5/3\n 15/8\n 2/1\n", h, &title);
    CHECK (bad.empty() && h.degrees == 7 && title == "Just intonation" && std::abs (h.cents[1] - 386.3137) < 1e-3 && std::abs (h.cents[6] - 1200) < 1e-9, "Scala: %s", bad.c_str());
    t.update (Tuning::Custom, Tuning::Steps, 0, h); CHECK (std::abs (t.pitch (64) - 67.01955) < 1e-4 && std::abs (t.pitch (67) - 72) < 1e-9 && std::abs (t.pitch (53) - 48) < 1e-9, "custom scale %.4f", t.pitch (64));
    HarmonyData c; CHECK (parseScala ("Pierce\n3\n 633.985\n 1266.0\n 1901.955\n", c).empty() && c.degrees == 3, "non-octave scale"); t.update (Tuning::Custom, Tuning::Steps, 0, c); CHECK (std::abs (t.pitch (63) - 79.01955) < 1e-6, "tritave period");
    for (const char* s : { "", "x\n0\n", "x\n3\n100.0\n", "x\n2\nabc\n2/1\n", "x\n2\n3/0\n2/1\n", "x\n1\n0.0\n", "x\n999\n" }) { HarmonyData k; CHECK (! parseScala (s, k).empty() && k.degrees == 0, "broken file accepted"); }
    // Through the engine, per voice offsets included.
    SynthEngine e; sinePatch (e.params); e.params.global[GP::mtSystem] = Tuning::Tet24; e.params.setAllVoices (VP::vTune, 0.25); e.prepare (48000); const auto a = render (e, 0.8, 48000, { on (61) }); const double want = 440 * std::exp2 ((60.75 - 69) / 12); CHECK (std::abs (cents (measureHz (a.l, want, 48000, 12000), want)) < 0.1, "quarter tone sounds");
}

static void testChords()
{
    Rng rng; HarmonyData h; auto text = [&] (ChordEngine::Settings s, int key = 60) { std::string o; const auto c = ChordEngine::build (key, s, h, rng); for (int i = 0; i < c.count; ++i) o += std::to_string (c.note[(size_t) i]) + " "; return o; };
    ChordEngine::Settings s; s.notes = 3; CHECK (text (s) == "60 64 67 ", "major %s", text (s).c_str()); s.type = ChordEngine::Min7; s.notes = 4; CHECK (text (s) == "60 63 67 70 ", "minor 7"); s.type = ChordEngine::Major; s.notes = 3; s.inversion = 1; CHECK (text (s) == "64 67 72 ", "first inversion %s", text (s).c_str()); s.inversion = -1; CHECK (text (s) == "55 60 64 ", "downward %s", text (s).c_str());
    s.inversion = 0; s.type = ChordEngine::Stack; s.interval = 7; s.notes = 4; CHECK (text (s) == "60 67 74 81 ", "interval stack"); s.type = ChordEngine::Memory; h.memory = { 0, 5, 14 }; h.memoryCount = 3; s.notes = 3; CHECK (text (s) == "60 65 74 ", "memory");
    s.random = 1; std::string first = text (s); bool varies = false; for (int i = 0; i < 20; ++i) varies |= text (s) != first; CHECK (varies, "randomizer"); s.random = 0; for (int key : { 0, 1, 126, 127 }) for (int type = 0; type < 16; ++type) { s.type = type; s.notes = 8; s.spread = 1; s.interval = 24; const auto c = ChordEngine::build (key, s, h, rng); CHECK (c.count >= 1, "edge key"); for (int i = 0; i < c.count; ++i) CHECK (c.note[(size_t) i] >= 0 && c.note[(size_t) i] < 128, "range"); }
    // Engine: strummed on the sample, all released, shared notes kept.
    auto e = std::make_unique<SynthEngine>(); auto& p = e->params.global; p[GP::chOn] = 1; p[GP::chType] = 1; p[GP::chNotes] = 3; p[GP::chStrum] = 100; e->params.setAllVoices (VP::aeRelease, 0.01); e->prepare (48000);
    render (*e, 0.05, 48000, { on (60) }); CHECK (e->activeVoices() == 1, "strum 1"); render (*e, 0.1, 48000); CHECK (e->activeVoices() == 2, "strum 2"); render (*e, 0.1, 48000); CHECK (e->activeVoices() == 3, "strum 3: %d", e->activeVoices()); render (*e, 0.2, 48000, { off (60, 0) }); CHECK (e->activeVoices() == 0, "chord released");
    render (*e, 0.01, 48000, { on (60) }); render (*e, 0.3, 48000, { off (60, 0) }); CHECK (e->activeVoices() == 0, "a waiting strum is cancelled"); p[GP::chStrum] = 0; render (*e, 0.01, 48000); render (*e, 0.1, 48000, { on (60), on (64) }); render (*e, 0.1, 48000, { off (60, 0) }); CHECK (e->activeVoices() == 3, "shared notes stay: %d", e->activeVoices()); p[GP::chOn] = 0; render (*e, 0.2, 48000, { off (64, 0) }); CHECK (e->activeVoices() == 0, "released after Chord is switched off");
}

static void testPlayModes()
{
    auto make = [] (int mode) { auto e = std::make_unique<SynthEngine>(); e->params.global[GP::gMode] = mode; e->params.setAllVoices (VP::aeRelease, 0.01); return e; };
    { auto e = make (4); e->params.voice[5][VP::vMidi] = 1; e->prepare (48000); render (*e, 0.05, 48000, { on (60, 0, 48000, 1, 0), on (64, 0, 48000, 1, 1), on (50, 0, 48000, 1, 2) }); CHECK (e->voice (0).getNote() == 60 && e->voice (1).getNote() == 64 && e->voice (2).getNote() == 50 && e->voice (5).getNote() == 60 && e->activeVoices() == 4, "independent channels");
      render (*e, 0.05, 48000, { on (67, 0, 48000, 1, 1) }); CHECK (e->voice (1).getNote() == 67, "last note"); render (*e, 0.05, 48000, { off (67, 0, 48000, 1) }); CHECK (e->voice (1).getNote() == 64 && e->voice (1).isGated(), "returns to the held note"); render (*e, 0.1, 48000, { { Event::Controller, 0, 1, 64, 1 }, off (64, 0, 48000, 1) }); CHECK (e->voice (1).isGated(), "pedal"); render (*e, 0.1, 48000, { { Event::Controller, 0, 1, 64, 0 } }); CHECK (! e->voice (1).isActive() && e->voice (0).isActive(), "pedal up"); }
    { auto e = make (5); e->params.global[GP::gLayers] = 4; e->prepare (48000); render (*e, 0.05, 48000, { on (60), on (64) }); CHECK (e->activeVoices() == 8 && e->voice (0).getNote() == 60 && e->voice (3).getNote() == 60 && e->voice (4).getNote() == 64, "layers"); render (*e, 0.1, 48000, { off (60, 0) }); CHECK (e->activeVoices() == 4, "layer release"); }
    { auto e = make (6); for (size_t v = 0; v < 8; ++v) { e->params.voice[v][VP::vHigh] = v < 3 ? 59 : 127; e->params.voice[v][VP::vLow] = v < 3 ? 0 : 60; } e->prepare (48000); render (*e, 0.05, 48000, { on (40), on (41), on (72), on (74), on (76) }); int low = 0, high = 0; for (int v = 0; v < 8; ++v) if (e->voice (v).isActive()) (v < 3 ? low : high) += (v < 3) == (e->voice (v).getNote() < 60); CHECK (low == 2 && high == 3, "split: %d low, %d high", low, high); render (*e, 0.1, 48000, { off (40, 0), off (72, 0) }); CHECK (e->activeVoices() == 3, "split release"); }
    { // Generative: plays by itself, evolves, repeats for the same position, stays in its scale
      auto e = make (7); e->params.global[GP::gMidiOut] = 2; e->params.global[GP::gnScale] = 4; e->params.global[GP::gnMutate] = 0.5; e->prepare (48000); const auto a = onsets (playHost (*e, 10, 48000, 120, 0, [] { return 480; })), b = onsets (playHost (*e, 10, 48000, 120, 0, [] { return 123; }));
      bool scale = true, same = a.size() == b.size(); std::array<bool, 8> used {}; for (size_t i = 0; i < a.size(); ++i) { const int pc = (a[i].note - 48 + 120) % 12; scale &= pc == 0 || pc == 3 || pc == 5 || pc == 7 || pc == 10; used[(size_t) a[i].channel] = true; if (same) same = a[i].note == b[i].note && a[i].at == b[i].at; } CHECK (a.size() > 25 && scale && same && used[0] && used[7], "generative: %zu notes, in scale %d, repeatable %d", a.size(), scale, same);
      Sequence x, y; Generative::phrase (x, 2, 0, 0.5, 0.5, 0.5, 3, 48, 0); Generative::phrase (y, 2, 1, 0.5, 0.5, 0.5, 3, 48, 0); int changed = 0; for (size_t i = 0; i < 13; ++i) changed += x.steps[i].note != y.steps[i].note || x.steps[i].gate != y.steps[i].gate; CHECK (changed > 1 && changed < 12, "mutation changes %d of 13", changed); Generative::phrase (y, 2, 1, 0.5, 0.5, 0, 3, 48, 0); changed = 0; for (size_t i = 0; i < 13; ++i) changed += x.steps[i].note != y.steps[i].note; CHECK (changed == 0, "no mutation, no change"); }
}

static void testDrones()
{
    // Hybrid: three drone voices sound without keys; the keyboard has the other five.
    auto e = std::make_unique<SynthEngine>(); sinePatch (e->params); for (size_t v = 0; v < 3; ++v) { auto& p = e->params.voice[v]; p[VP::drOn] = 1; p[VP::drIn] = 0.1; p[VP::drOut] = 0.2; p[VP::drDrift] = 0; p[VP::drNote] = 45 + 12 * (double) v; } e->params.setAllVoices (VP::aeRelease, 0.01); e->prepare (48000);
    auto a = render (*e, 1.0, 48000); CHECK (e->activeVoices() == 3 && std::abs (cents (measureHz (a.l, 110, 48000, 14400), 110)) < 0.1 && toneLevel (a.l, 14400, 24000, 440, 48000) > 0.1, "three drones");
    std::vector<Event> keys; for (int i = 0; i < 7; ++i) keys.push_back (on (72 + i, 0.01 * i)); render (*e, 0.3, 48000, keys); CHECK (e->voice (0).getNote() == 45 && e->voice (2).getNote() == 69 && e->activeVoices() == 8, "drones are never stolen"); render (*e, 0.2, 48000, { { Event::Controller, 0, 0, 123, 0 } }); CHECK (e->activeVoices() == 3, "all notes off leaves drones: %d", e->activeVoices());
    e->params.voice[1][VP::drGate] = 0; render (*e, 0.5, 48000); CHECK (e->activeVoices() == 2, "independent gate"); e->params.setAllVoices (VP::drOn, 0); render (*e, 0.5, 48000); CHECK (e->activeVoices() == 0, "drones off"); render (*e, 0.1, 48000, { on (60) }); CHECK (e->activeVoices() == 1, "voices return to the keyboard");
    // Infinite sustain, whatever the amp envelope; level and pan of their own.
    auto f = std::make_unique<SynthEngine>(); sinePatch (f->params); f->params.global[GP::gMode] = 3; f->params.setAllVoices (VP::aeSustain, 0); f->params.setAllVoices (VP::aeDecay, 0.05); f->params.setAllVoices (VP::drIn, 0.05); f->params.setAllVoices (VP::drDrift, 0); f->params.global[GP::drChord] = 3; f->params.global[GP::drRoot] = 33; f->params.voice[0][VP::drPan] = -1; f->prepare (48000); a = render (*f, 6, 48000); CHECK (f->activeVoices() == 8 && a.rms (240000) > 0.05, "infinite sustain"); CHECK (toneLevel (a.l, 240000, 40000, 55, 48000) > 0.01 && toneLevel (a.r, 240000, 40000, 55, 48000) < toneLevel (a.l, 240000, 40000, 55, 48000) * 0.35 && toneLevel (a.l, 240000, 40000, 82.407, 48000) > 0.01, "chord of fifths on the root, own pan");
    // By frequency; drift moves the pitch, Freeze stops it; keys set the root.
    auto g = std::make_unique<SynthEngine>(); sinePatch (g->params); auto& p = g->params.voice[0]; p[VP::drOn] = 1; p[VP::drByHz] = 1; p[VP::drFreq] = 123.4; p[VP::drIn] = 0.01; p[VP::drDrift] = 0; g->prepare (48000); a = render (*g, 0.8, 48000); CHECK (std::abs (cents (measureHz (a.l, 123.4, 48000, 12000), 123.4)) < 0.1, "drone by frequency"); p[VP::drDrift] = 1; p[VP::drRate] = 2; double lo = 999, hi = 0; for (int i = 0; i < 200; ++i) { render (*g, 0.02, 48000); lo = std::min (lo, g->voice (0).getPitch()); hi = std::max (hi, g->voice (0).getPitch()); } CHECK (hi - lo > 0.6 && hi - lo < 3.1, "drift spans %.2f semitones", hi - lo);
    g->params.global[GP::drFreeze] = 1; render (*g, 0.1, 48000); const double held = g->voice (0).getPitch(); render (*g, 1, 48000); CHECK (std::abs (g->voice (0).getPitch() - held) < 1e-6, "freeze"); g->params.global[GP::drFreeze] = 0; p[VP::drDrift] = 0; p[VP::drByHz] = 0; p[VP::drNote] = 36; g->params.global[GP::drKeys] = 1; render (*g, 0.5, 48000, { on (65) }); CHECK (std::abs (g->voice (0).getPitch() - 41) < 0.01, "keys move the drone: %.2f", g->voice (0).getPitch());
    // A sequencer on a drone voice moves its pitch without a new attack.
    auto q = std::make_unique<SynthEngine>(); sinePatch (q->params); q->params.global[GP::gPlay] = 1; auto& v = q->params.voice[0]; v[VP::drOn] = 1; v[VP::drIn] = 0.02; v[VP::drDrift] = 0; v[VP::drNote] = 48; v[VP::sqOn] = 1; v[VP::sqLength] = 2; v[VP::sqDiv] = 9; v[VP::glide] = 0.02; auto s = ladder(); s.seq[0].steps[0].note = 60; s.seq[0].steps[1].note = 67; q->prepare (48000); q->setSequences (s); render (*q, 0.4, 48000); const double one = q->voice (0).getPitch(); render (*q, 0.5, 48000); CHECK (std::abs (one - 48) < 0.01 && std::abs (q->voice (0).getPitch() - 55) < 0.01 && q->voice (0).getStartCount() == 1, "sequenced drone: %.2f, %.2f", one, q->voice (0).getPitch());
}

static std::unique_ptr<MorphPair> pairOf (int a, int b) { auto m = std::make_unique<MorphPair>(); int k = 0; for (int i : { a, b }) { auto& s = k++ ? m->b : m->a; const auto& p = starterPatches()[(size_t) i]; applyPatch (p, s.params); s.mods = patchWiring (p); if (p.sequences) s.sequences = p.sequences(); } m->ready = true; return m; }

static void testMorph()
{
    // At the ends the morph is each patch exactly; between them it lies between.
    auto m = pairOf (11, 14); ParamSnapshot out; MorphEngine::parameters (*m, 0, 0, out); bool a = true, b = true; auto cmp = [&] (const ParamSnapshot& w) { bool same = true; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < VP::count; ++i) same &= std::abs (out.voice[v][i] - w.voice[v][i]) < 1e-9; for (size_t i = 0; i < GP::count; ++i) if (! isSetup ((int) i)) same &= std::abs (out.global[i] - w.global[i]) < 1e-9; return same; }; a = cmp (m->a.params); MorphEngine::parameters (*m, 1, 1, out); b = cmp (m->b.params); CHECK (a && b, "ends are exact");
    CHECK (std::abs (MorphEngine::between (voiceParams[VP::fCut], 100, 10000, 0.5) - 1000) < 1e-6 && MorphEngine::between (voiceParams[VP::aPan], -1, 1, 0.5) == 0 && MorphEngine::between (voiceParams[VP::aWave], 2, 6, 0.49) == 2 && MorphEngine::between (voiceParams[VP::aWave], 2, 6, 0.51) == 6, "between");
    // The same sound as the plain patch at both ends.
    for (int end : { 0, 1 }) { auto pl = std::make_unique<SynthEngine>(), mo = std::make_unique<SynthEngine>(); const auto& s = end ? m->b : m->a; pl->params = s.params; pl->params.global[GP::gVolume] = s.params.global[GP::gVolume] - std::max (m->a.params.global[GP::gVolume], m->b.params.global[GP::gVolume]); mo->params.global[GP::mphOn] = 1; mo->params.global[GP::mph] = end; pl->prepare (48000); mo->prepare (48000); pl->setModulation (s.mods); mo->setMorph (*m); const auto x = render (*pl, 1, 48000, { on (48), on (55) }), y = render (*mo, 1, 48000, { on (48), on (55) }); double d = 0; for (size_t i = 4800; i < x.l.size(); ++i) d = std::max (d, std::abs (x.l[i] - y.l[i])); CHECK (d < 0.02 && x.rms() > 0.01, "end %d differs by %.4f", end, d); }
    // Every pair of starter patches, swept there and back: bounded, no clicks louder than the sound, no allocation.
    const int n = (int) starterPatches().size(); long allocs = 0; Rng rng;
    for (int i = 0; i < n; ++i)
    {
        auto pair = pairOf (i, (i * 7 + 3) % n); auto e = std::make_unique<SynthEngine>(); e->params.global[GP::mphOn] = 1; e->params.global[GP::gPlay] = 1; e->params.global[GP::gQuality] = 0; e->prepare (48000); e->setMorph (*pair); std::vector<double> l (256), r (256); Event ev[2] { on (48), on (55) }; double pk = 0; bool fin = true; for (int k = 0; k < 560; ++k) { e->params.global[GP::mph] = 0.5 - 0.5 * std::cos (k * 0.0225); const long before = gAllocs; e->process (l.data(), r.data(), 256, ev, k == 0 ? 2 : 0); allocs += gAllocs - before; for (size_t j = 0; j < 256; ++j) { fin &= std::isfinite (l[j] + r[j]); pk = std::max (pk, std::abs (l[j])); } } CHECK (fin && pk <= 1 && pk > 0.01, "morph %d: peak %.3f", i, pk);
        CHECK (e->params.global[GP::mph] >= 0 && e->params.voice[0][VP::fCut] == voiceParams[VP::fCut].def, "host values are restored");
    }
    CHECK (allocs == 0, "%ld allocations", allocs);
    // The change of choices in the middle is faded: a sine becomes a saw without a step.
    auto c = std::make_unique<MorphPair>(); sinePatch (c->a.params); sinePatch (c->b.params); c->b.params.setAllVoices (VP::aWave, 1); c->ready = true; auto e = std::make_unique<SynthEngine>(); e->params.global[GP::mphOn] = 1; e->prepare (48000); e->setMorph (*c); render (*e, 0.3, 48000, { on (45) }); e->params.global[GP::mph] = 1; const auto x = render (*e, 0.3, 48000); double step = 0; for (size_t i = 1; i < x.l.size(); ++i) step = std::max (step, std::abs (x.l[i] - x.l[i - 1])); CHECK (step < 0.03 * x.peak(), "step of %.3f at the middle", step / x.peak());
    // Morph follows a modulation source.
    e->params.global[GP::mph] = 0; e->params.global[GP::gMacro1] = 1; e->setMorph (*c); c->a.mods = c->b.mods = wires ({ wire (ModSrc::Macro1, ModDst::Global + (int) GP::mph, 0.3) }); e->setMorph (*c); render (*e, 0.3, 48000); CHECK (std::abs (e->morphView() - 0.3) < 0.01, "macro moves the morph: %.3f", e->morphView());
}

// Random playing with drones, chords, tunings and all play modes, switched while notes sound.
static void testPerformanceStress()
{
    Rng rng; long allocs = 0; int hanging = 0, silent = 0;
    for (int run = 0; run < 64; ++run)
    {
        rng.seed ((uint64_t) run + 77); auto e = std::make_unique<SynthEngine>(); auto& g = e->params.global; auto pick = [&rng] (int n) { return (int) (rng.uni() * n); };
        applyPatch (starterPatches()[(size_t) (run % (int) starterPatches().size())], e->params); g[GP::gQuality] = 0; const double fs = kRates[run % (int) std::size (kRates)]; e->prepare (fs); e->setModulation (patchWiring (starterPatches()[(size_t) (run % (int) starterPatches().size())]));
        HarmonyData h; parseScala ("s\n5\n 240.\n 480.\n 720.\n 960.\n 2/1\n", h); e->setHarmony (h); std::vector<double> l (512), r (512); double pk = 0; bool fin = true; std::vector<Event> ev; ev.reserve (32);
        for (int b = 0; b < 260; ++b)
        {
            if (b % 13 == 0)
            {
                if (pick (3) == 0) g[GP::gMode] = pick (8);
                if (pick (3) == 0) g[GP::chOn] = pick (2); g[GP::chType] = pick (16); g[GP::chNotes] = 1 + pick (8); g[GP::chInv] = pick (9) - 4; g[GP::chStrum] = rng.uni() * 300; g[GP::chRandom] = rng.uni(); g[GP::chSpread] = rng.uni();
                g[GP::mtSystem] = pick (5); g[GP::mtMap] = pick (2); g[GP::mtRoot] = pick (12); g[GP::drChord] = pick (10); g[GP::drKeys] = pick (2); g[GP::drFreeze] = pick (2); g[GP::drEvolve] = rng.uni(); g[GP::gLayers] = 2 + pick (7);
                if (pick (4) == 0) g[GP::arOn] = pick (2);
                g[GP::gPlay] = pick (2);
                g[GP::gnDensity] = rng.uni(); g[GP::gnMutate] = rng.uni(); g[GP::gnDiv] = pick (24); auto& v = e->params.voice[(size_t) pick (8)]; v[VP::drOn] = pick (2); v[VP::drGate] = pick (4) > 0; v[VP::drMove] = rng.uni(); v[VP::drMoveRate] = 5; v[VP::sqOn] = pick (3) == 0; v[VP::vLow] = pick (70); v[VP::vHigh] = 50 + pick (78); v[VP::vMidi] = pick (17); v[VP::vOn] = pick (6) > 0;
            }
            ev.clear(); for (int k = pick (4); k > 0; --k) { const int type = pick (10); ev.push_back ({ type < 5 ? Event::NoteOn : type < 9 ? Event::NoteOff : Event::Controller, pick (512), pick (8), type == 9 ? 64 : 30 + pick (60), type == 9 ? (double) pick (2) : 0.2 + 0.8 * rng.uni() }); }
            std::sort (ev.begin(), ev.end(), [] (auto& a, auto& c) { return a.offset < c.offset; }); const long before = gAllocs; e->process (l.data(), r.data(), 512, ev.data(), (int) ev.size()); allocs += gAllocs - before;
            for (size_t i = 0; i < 512; ++i) { fin &= std::isfinite (l[i] + r[i]); pk = std::max ({ pk, std::abs (l[i]), std::abs (r[i]) }); }
        }
        CHECK (fin && pk <= 1, "run %d: peak %.3f", run, pk); silent += pk < 1e-3;
        // Everything can be brought to silence.
        g[GP::gPlay] = 0; g[GP::arOn] = 0; g[GP::gMode] = 0; e->params.setAllVoices (VP::drOn, 0); e->params.setAllVoices (VP::sqOn, 0); e->params.setAllVoices (VP::aeRelease, 0.02); e->params.setAllVoices (VP::drOut, 0.05); Event off[2] { { Event::Controller, 0, 0, 64, 0 }, { Event::Controller, 0, 0, 123, 0 } }; std::vector<Event> stop; for (int c = 0; c < 16; ++c) for (auto x : off) { x.channel = c; stop.push_back (x); }
        for (int b = 0; b < 400; ++b) e->process (l.data(), r.data(), 512, stop.data(), b == 0 ? (int) stop.size() : 0); if (e->activeVoices() > 0) { ++hanging; std::printf ("  run %d: %d voices hang\n", run, e->activeVoices()); }
    }
    CHECK (allocs == 0, "%ld allocations", allocs); CHECK (hanging == 0, "%d runs with hanging voices", hanging); CHECK (silent == 0, "%d silent runs", silent);
    std::printf ("  64 sessions, %ld allocations, %d hanging\n", allocs, hanging);
}

static void testRandomizer()
{
    // Every parameter that belongs to a sound belongs to a part, or is left alone on purpose.
    HarmonyData h; int accepted = 0, tries = 0; double lo = 0, hi = -99; std::vector<double> cut;
    for (int i = 0; i < 40; ++i)
    {
        auto s = std::make_unique<SoundState>(); RandomRequest q; q.seed = 1000 + (uint64_t) i; q.style = i % 2 ? RandomRequest::Creative : RandomRequest::Global; const auto r = randomizeSound (*s, h, q); accepted += r.changed; tries += r.attempts;
        const auto a = auditionSound (*s, h); CHECK (r.changed && a.finite && a.rmsDb > -36 && a.rmsDb < -9 && a.peak <= 1, "seed %d: %.1f dB after %d", i, a.rmsDb, r.attempts); lo = std::min (lo, a.rmsDb); hi = std::max (hi, a.rmsDb); cut.push_back (s->params.voice[0][VP::fCut]);
        bool ok = true; for (auto& v : s->params.voice) for (size_t k = 0; k < VP::count; ++k) ok &= v[k] >= voiceParams[k].min && v[k] <= voiceParams[k].max; for (size_t k = 0; k < GP::count; ++k) ok &= s->params.global[k] >= globalParams[k].min && s->params.global[k] <= globalParams[k].max; for (auto& w : s->mods.slots) ok &= w.source == 0 || w.active(); CHECK (ok && isValidOrder (s->order), "values in range");
    }
    std::sort (cut.begin(), cut.end()); CHECK (std::unique (cut.begin(), cut.end()) == cut.end(), "results differ"); std::printf ("  %d of 40 accepted, %.2f attempts on average, loudness %.1f to %.1f dB\n", accepted, tries / 40.0, lo, hi);
    // Locked parts do not move; one voice means one voice; a small amount stays close.
    auto base = std::make_unique<SoundState>(); applyPatch (starterPatches()[10], base->params); base->mods = patchWiring (starterPatches()[10]);
    for (int part = 0; part < SoundPart::count; ++part)
    {
        auto s = std::make_unique<SoundState> (*base); RandomRequest q; q.parts = 1u << part; q.seed = 50 + (uint64_t) part; const auto r = randomizeSound (*s, h, q); bool only = true, moved = std::memcmp (&s->sequences, &base->sequences, sizeof (SequencePatch)) != 0 || s->order != base->order; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < VP::count; ++i) if (s->params.voice[v][i] != base->params.voice[v][i]) { moved = true; only &= partOfVoiceParam ((int) i) == part; }
        for (size_t i = 0; i < GP::count; ++i) if (s->params.global[i] != base->params.global[i]) { moved = true; only &= partOfGlobalParam ((int) i) == part || i == GP::gVolume; } bool wiresMoved = false; for (size_t i = 0; i < ModPatch::kSlots; ++i) wiresMoved |= s->mods.slots[i].source != base->mods.slots[i].source || s->mods.slots[i].dest != base->mods.slots[i].dest; CHECK (r.changed && only && (moved || wiresMoved) && wiresMoved == (part == SoundPart::Modulation), "part %s alone", soundPartNames[part]);
    }
    { auto s = std::make_unique<SoundState> (*base); RandomRequest q; q.voice = 3; q.seed = 9; randomizeSound (*s, h, q); bool others = true, mine = false; for (size_t v = 0; v < 8; ++v) for (size_t i = 0; i < VP::count; ++i) if (s->params.voice[v][i] != base->params.voice[v][i]) { others &= v == 3; mine |= v == 3; } CHECK (others && mine && s->params.global == base->params.global, "one voice"); }
    { auto s = std::make_unique<SoundState> (*base); RandomRequest q; q.amount = 0.1; q.seed = 4; randomizeSound (*s, h, q); double far = 0; int num = 0; for (size_t i = 0; i < VP::count; ++i) if (voiceParams[i].kind == Kind::Float && partOfVoiceParam ((int) i) >= 0) { far += std::abs (s->params.voice[0][i] - base->params.voice[0][i]) / (voiceParams[i].max - voiceParams[i].min); ++num; } CHECK (far / num < 0.06, "amount 10%% moves %.3f on average", far / num); }
}

static void testCpu()
{
    static const char* names[] = { "Eco", "Normal", "High", "Ultra" };
    struct { const char* n; int aw, bm, c, f; } patches[] = { { "saw + FM + ladder", 2, 0, -1, 8 }, { "wavetable + PM + resonator", 6, 1, 0, 2 }, { "additive + sync + granular", 7, 4, 2, 1 }, { "spectral", 9, 1, 3, 1 } };
    for (auto& t : patches)
    {
        std::printf ("  8 voices, 48 kHz, %-27s", t.n);
        for (int q = 0; q < 4; ++q)
        {
            SynthEngine e; auto& p = e.params; p.setAllVoices (VP::aWave, t.aw); p.setAllVoices (VP::bMode, t.bm); p.setAllVoices (VP::bAmount, 0.4); p.setAllVoices (VP::aHarm, 0.5); p.setAllVoices (VP::fCut, 3000); p.setAllVoices (VP::fType, t.f); p.setAllVoices (VP::bLevel, 0.3);
            if (t.c >= 0) { p.setAllVoices (VP::cType, t.c); p.setAllVoices (VP::cLevel, 0.5); }
            p.global[GP::gQuality] = q; e.prepare (48000);
            std::vector<Event> ev; for (int i = 0; i < 8; ++i) ev.push_back (on (40 + 5 * i));
            render (e, 0.2, 48000, ev);
            const auto t0 = std::chrono::steady_clock::now();
            render (e, 2, 48000);
            const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2 * 100;
            std::printf ("  %s %4.1f%%", names[q], load);
            if (q == 1) CHECK (load < 100, "Normal must run in real time");
        }
        std::printf ("\n");
    }
    for (int wiresUsed : { 0, 16, 64, 128, 192 })
    {
        SynthEngine e; e.prepare (48000); Rng rng; rng.seed (5); auto m = randomWires (rng, ModPatch::kSlots);
        for (int i = 0; i < ModPatch::kSlots; ++i) { auto& c = m.slots[(size_t) i]; c.on = i < wiresUsed; c.targetVoice = 0; c.amount *= 0.02; if (i % 8 && c.isAudioRate()) c.source = ModSrc::Lfo1; }
        e.setModulation (m);
        std::vector<Event> ev; for (int i = 0; i < 8; ++i) ev.push_back (on (40 + 5 * i));
        e.params.setAllVoices (VP::aeSustain, 1); render (e, 0.2, 48000, ev);
        const auto t0 = std::chrono::steady_clock::now(); render (e, 2, 48000);
        std::printf ("  %3d connections to all 8 voices, Normal: %4.1f%%\n", wiresUsed, std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count() / 2 * 100);
    }
}

int main (int argc, char** argv)
{
    struct { const char* name; void (*fn)(); } tests[] = {
        { "parameter table", testParameterTable }, { "frequency accuracy", testFrequencyAccuracy }, { "oscillator output", testAllOscillatorTypes },
        { "aliasing", testAliasing }, { "fast math", testFastMath }, { "oscillator sync", testSync }, { "FM", testFm }, { "filter response", testFilterResponse }, { "filter resonance", testFilterResonance },
        { "envelope timing", testEnvelopeTiming }, { "clicks", testClicks }, { "voice allocation and stealing", testAllocation }, { "MIDI", testMidi }, { "MPE", testMpe },
        { "glide", testGlide }, { "stereo", testStereo }, { "independent voices", testIndependentVoices }, { "user wavetable", testUserWavetable },
        { "feedback stability", testFeedbackStability }, { "random stress", testRandomStress }, { "sample rate and quality changes", testSampleRateChange }, { "LFO", testLfo }, { "clock", testClock }, { "connection shaping", testConnectionShaping }, { "modulation routing", testModulationRouting }, { "cross-voice modulation", testCrossVoice }, { "modulation stress", testModulationStress }, { "sequencer timing", testSequencerTiming }, { "sequencer modes", testSequencerModes }, { "sequencer voices", testSequencerVoices }, { "arpeggiator", testArpeggiator }, { "recording", testRecording }, { "sequencer stress", testSequencerStress }, { "voice effects", testVoiceEffects }, { "reverbs", testReverbs }, { "master effects", testMasterEffects }, { "routing chains", testRouting }, { "feedback matrix", testFeedbackMatrix }, { "effects stress", testEffectsStress }, { "effects load", testEffectsCpu }, { "wave editing", testWaveEditing }, { "tuning", testTuning }, { "chords", testChords }, { "play modes", testPlayModes }, { "drones", testDrones }, { "morph", testMorph }, { "performance stress", testPerformanceStress }, { "randomizer", testRandomizer }, { "starter patches", testStarterPatches }, { "cpu", testCpu } };
    // "--part 2 4" runs the second of four parts, so that a test runner can work in parallel.
    const bool parts = argc == 4 && std::strcmp (argv[1], "--part") == 0; int index = 0;
    for (auto& t : tests)
    {
        const int i = index++;
        if (parts && i % std::atoi (argv[3]) != std::atoi (argv[2]) - 1) continue;
        if (! parts && argc > 1 && ! std::strstr (t.name, argv[1])) continue;
        gTest = t.name; const int before = gFailed;
        std::printf ("%s\n", t.name); std::fflush (stdout);
        const auto t0 = std::chrono::steady_clock::now();
        t.fn();
        std::printf ("  %s (%.1f s)\n", gFailed == before ? "passed" : "FAILED", std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count());
    }
    std::printf ("\n%d checks, %d failed\n", gChecks, gFailed);
    return gFailed ? 1 : 0;
}
