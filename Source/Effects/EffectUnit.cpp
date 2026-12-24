#include "EffectUnit.h"
#include "../Modulation/Lfo.h"

namespace qe
{
void EffectUnit::prepare (double sampleRate, int index)
{
    fs = sampleRate; id = index;
    delay.prepare ((int) (fs * 4.2));
    stft.prepare (Stft::sizeFor (fs));
    hold.prepare (stft.bins());
    for (auto& b : binSmooth) b.assign ((size_t) stft.bins(), 0.0);
    rng.seed ((uint64_t) index + 900);
    reset();
}

void EffectUnit::reset() noexcept { active = Fx::Off; fade = 0; clearState (Fx::SpecFreeze); }

void EffectUnit::clearState (int next) noexcept
{
    delay.clear(); lfo = { 0.0, 0.33, 0.67, 0.1 }; for (auto& f : filt) f.z = 0;
    time[0] = time[1] = 0; env = fbL = fbR = 0; for (auto& a : ap) a.fill (0);
    for (int c = 0; c < 2; ++c) { os[c].reset(); shifter[c].reset(); held[c] = 0; subPhase[c] = 0; }
    for (int i = 0; i < 4; ++i) { heads[i].reset(); heads[i].phase = 0.1 + 0.25 * i; }
    if (next == Fx::SpecFreeze || next == Fx::SpecProcess)   // the others do not touch this memory
    {
        for (auto& b : binSmooth) std::fill (b.begin(), b.end(), 0.0);
        stft.reset (id * stft.hopSize() / 16);   // staggered, so sixteen slots never transform together
        hold.reset();
    }
    holdPhase = 0; slicePos = 0; sliceLen = sliceAge = repeatsLeft = 0; sliceOn = false; lastCycle = -1; cyclePos = 0;
    for (auto& g : grains) g.on = false;
    grainWait = 0; fresh = true;
}

void EffectUnit::process (const FxSettings& s, double* l, double* r, int n) noexcept
{
    if (isIdle (s)) return;
    if (active == Fx::Off && s.type != Fx::Off) { clearState (s.type); active = s.type; fade = 0; }

    double v[5];
    const double pc = fresh ? 1.0 : 1.0 - std::exp (-n / (0.015 * fs));
    const auto& def = voiceFx[active];
    for (size_t i = 0; i < 5; ++i)
    {
        if (active == s.type) smooth[i] += (s.p[i] - smooth[i]) * pc;
        v[i] = def.ctl[i].unit == FxCtl::Count || def.ctl[i].unit == FxCtl::Semis ? def.ctl[i].value (s.p[i]) : def.ctl[i].value (smooth[i]);
    }
    const bool leaving = active != s.type || s.bypass;
    // Equal-gain mix. Fully dry is exactly the input.
    const double wetTo = leaving ? 0.0 : clamp (s.mix, 0.0, 1.0), step = 1.0 / (0.006 * fs);
    double wl[32], wr[32];
    if (fresh) { inGain = s.in; outGain = s.out; dryLevel = 1; wetLevel = 0; }
    for (int i = 0; i < n; ++i) { inGain += (s.in - inGain) * 0.005; wl[i] = l[i] * inGain; wr[i] = r[i] * inGain; }
    fresh = false;

    const bool shaping = active >= Fx::Tube && active <= Fx::Foldback && active != Fx::Bitcrusher;
    if (shaping) distort (active, v, clamp (s.mix, 0.0, 1.0), wl, wr, n); else render (s, v, wl, wr, n);

    for (int i = 0; i < n; ++i)
    {
        // Shapers mix inside their oversampled block, where dry and wet are in phase.
        const double target = shaping ? (leaving || s.mix <= 0 ? 0.0 : 1.0) : wetTo;
        if (wetLevel < target) wetLevel = std::min (target, wetLevel + step); else wetLevel = std::max (target, wetLevel - step);
        const double og = s.bypass || leaving ? 1.0 : s.out;
        outGain += (og - outGain) * 0.005;
        l[i] = (l[i] * (1.0 - wetLevel) + wl[i] * wetLevel) * outGain;
        r[i] = (r[i] * (1.0 - wetLevel) + wr[i] * wetLevel) * outGain;
    }
    if (active != s.type && wetLevel <= 0) { active = s.type; clearState (s.type); }
}

void EffectUnit::distort (int type, const double* v, double mix, double* l, double* r, int n) noexcept
{
    const double drive = std::pow (10.0, v[0] * 2.2), tone = OnePole::coef (toneHz (v[3]), fs);
    const double comp = 1.0 / std::pow (drive, type == Fx::Fuzz ? 0.35 : 0.45), dc = 1.0 - kTwoPi * 8.0 / fs;
    for (int i = 0; i < n; ++i)
    {
        const double level = std::max (std::abs (l[i]), std::abs (r[i]));
        env += (level - env) * (level > env ? 0.02 : 0.0004);
        double* ch[2] = { l + i, r + i };
        for (int c = 0; c < 2; ++c)
        {
            const double x = *ch[c];
            auto f = [&] (double u) noexcept
            {
                double y;
                switch (type)
                {
                    case Fx::Tube:       { const double g = drive / (1.0 + v[2] * env * drive * 0.6), b = v[1] * 0.6; y = shaper::triode (u * g + b, v[1]) - shaper::triode (b, v[1]); break; }
                    case Fx::Fuzz:
                    {
                        const double w = lerp (u, std::abs (u) * 2.0 - env, v[2]), gate = clamp ((env - v[1] * 0.1) * 60.0 + (v[1] <= 0 ? 1 : 0), 0.0, 1.0);
                        y = shaper::softKnee (w * drive * 3.0 + 0.15, 0.25) * gate - 0.15 * gate; break;
                    }
                    case Fx::SoftClip:   y = shaper::softKnee (u * drive + v[1] * 0.7, 0.4 + 0.6 * v[2]) - shaper::softKnee (v[1] * 0.7, 0.4 + 0.6 * v[2]); break;
                    case Fx::HardClip:   y = shaper::softKnee (u * drive + v[1] * 0.7, v[2] * 0.4) - v[1] * 0.7; break;
                    case Fx::Wavefolder: { const double w = u * drive * 0.6 + v[1]; y = lerp (shaper::fold (w), fastSin (w * 0.25), v[2]) - lerp (shaper::fold (v[1]), std::sin (v[1] * kPi / 2), v[2]); break; }
                    default:             { const double th = 1.0 - 0.9 * v[2]; y = shaper::fold ((u * drive * 0.5 + v[1] * th) / th) * std::sqrt (th) - v[1] * std::sqrt (th); break; }
                }
                return lerp (u, y * comp, mix);
            };
            double y = os[c].process (x, f);
            // Tone and DC removal touch only the shaped part of the signal
            const double low = filt[(size_t) c].lp (y, tone); y = lerp (y, low, mix);
            auto& d = ap[(size_t) c]; const double h = y - d[0] + dc * d[1]; d[0] = y; d[1] = h;
            *ch[c] = h;
        }
    }
}

void EffectUnit::render (const FxSettings& s, const double* v, double* l, double* r, int n) noexcept
{
    const double slew = 1.0 - std::exp (-1.0 / (0.05 * fs));
    auto glide = [&] (int c, double target) noexcept { if (time[c] <= 0) time[c] = target; time[c] += (target - time[c]) * slew; return time[c]; };
    auto sine = [] (double p) noexcept { return fastSin (p); };
    auto spin = [] (double& p, double inc) noexcept { p = wrap01 (p + inc); };

    // Position in a repeating cycle, locked to the beat when synced
    auto newCycle = [&] (double hz, int i, double& frac) noexcept
    {
        long long c;
        if (s.time.sync) { const double p = (s.time.beats + i * (s.time.divisionBeats / (s.time.divisionSeconds * fs))) / s.time.divisionBeats; c = (long long) fastFloor (p); frac = p - fastFloor (p); }
        else { cyclePos += hz / fs; c = (long long) fastFloor (cyclePos); frac = cyclePos - fastFloor (cyclePos); }
        const bool isNew = c != lastCycle; lastCycle = c; return isNew;
    };

    switch (active)
    {
        case Fx::Chorus:
        {
            const double inc = rate (s, v[0]) / fs, tc = OnePole::coef (toneHz (v[2]), fs), base = 0.012 * fs, dep = v[1] * 0.007 * fs;
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); spin (lfo[0], inc); spin (lfo[1], inc * 0.83);
                const double a = delay.read (0, base + dep * sine (lfo[0])), b = delay.read (1, base * 1.23 + dep * sine (lfo[1])), a2 = delay.read (1, base * 1.5 - dep * sine (lfo[0] + 0.25)), b2 = delay.read (0, base * 1.77 - dep * sine (lfo[1] + 0.25));
                const double x = filt[0].lp (0.7 * (a + a2), tc), y = filt[1].lp (0.7 * (b + b2), tc), m = 0.5 * (x + y);
                l[i] = lerp (m, x, v[3]); r[i] = lerp (m, y, v[3]);
            }
            break;
        }
        case Fx::Ensemble:
        {
            const double inc = rate (s, v[0]) / fs, fast = 6.1 / fs, dep = v[1] * 0.004 * fs, sh = v[2] * 0.0006 * fs;
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); spin (lfo[0], inc); spin (lfo[1], fast);
                double t[3];
                for (int k = 0; k < 3; ++k) { const double o = k / 3.0; t[k] = 0.5 * (delay.read (0, 0.009 * fs + dep * (1 + sine (lfo[0] + o)) + sh * sine (lfo[1] + o)) + delay.read (1, 0.0093 * fs + dep * (1 + sine (lfo[0] + o)) + sh * sine (lfo[1] + o))); }
                const double m = (t[0] + t[1] + t[2]) * 0.6, x = (t[0] + 0.5 * t[1]) * 1.1, y = (t[2] + 0.5 * t[1]) * 1.1;
                l[i] = lerp (m, x, v[3]); r[i] = lerp (m, y, v[3]);
            }
            break;
        }
        case Fx::Flanger:
        {
            const double inc = rate (s, v[0]) / fs, base = v[3] * 0.001 * fs, fb = v[2] * 0.93;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], inc);
                const double a = delay.read (0, base * (1 + v[1] * 3 * (0.5 + 0.5 * sine (lfo[0])))), b = delay.read (1, base * (1 + v[1] * 3 * (0.5 + 0.5 * sine (lfo[0] + 0.2))));
                delay.write (l[i] + softSat (a * fb), r[i] + softSat (b * fb)); l[i] = a; r[i] = b;
            }
            break;
        }
        case Fx::Phaser:
        {
            const double inc = rate (s, v[0]) / fs;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], inc);
                double* io[2] = { l + i, r + i }; double* fb[2] = { &fbL, &fbR };
                for (int c = 0; c < 2; ++c)
                {
                    const double f = clamp (v[3] * fastExp2 (v[1] * 2.5 * sine (lfo[0] + 0.15 * c)), 30.0, fs * 0.4), t = fastTan (kPi * f / fs), a = (t - 1) / (t + 1);
                    double x = *io[c] + softSat (*fb[c] * v[2] * 0.95);
                    for (size_t k = 0; k < 6; ++k) { auto& z = ap[k][(size_t) c]; const double y = a * x + z; z = x - a * y; x = y; }
                    *fb[c] = x; *io[c] = 0.5 * (*io[c] - x) * 1.4;
                }
            }
            break;
        }
        case Fx::Vibrato:
        {
            const double inc = rate (s, v[0]) / fs, dep = v[1] * v[1] * 0.006 * fs;
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); spin (lfo[0], inc); env += (rng.bi() - env) * 0.00004; const double drift = env * 60 * v[2];
                l[i] = delay.read (0, 4 + dep * (1 + sine (lfo[0]) + drift) + dep * 1.5); r[i] = delay.read (1, 4 + dep * (1 + sine (lfo[0] + 0.5 * v[3]) + drift) + dep * 1.5);
            }
            break;
        }
        case Fx::StereoMod:
        {
            const double inc = rate (s, v[0]) / fs;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], inc);
                auto w = [&] (double p) { const double q = sine (p); return lerp (q, exactTanh (q * 8.0), v[3]); };
                const double pan = v[1] * w (lfo[0]), trem = 1 - v[2] * (0.5 + 0.5 * w (lfo[0] * 1 + 0.25)), a = (pan + 1) * kPi / 4;
                const double x = l[i], y = r[i];
                l[i] = x * std::cos (a) * 1.41421356 * trem; r[i] = y * std::sin (a) * 1.41421356 * trem;
            }
            break;
        }
        case Fx::AnalogDelay: case Fx::TapeDelay:
        {
            const bool tape = active == Fx::TapeDelay; const double target = samples (s, v[0]), fb = v[1] * 1.08;   // may self-oscillate into the saturator
            const double lc = OnePole::coef (tape ? lerp (9000.0, 1800.0, v[3]) : toneHz (v[2] * 0.75 + 0.1), fs), hc = OnePole::coef (tape ? 60.0 + 180 * v[3] : 90.0, fs), drive = tape ? 1 + 2 * v[3] : 1 + 5 * v[3];
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], 0.7 / fs); spin (lfo[1], 7.3 / fs); env += (rng.bi() - env) * 0.0002;
                const double wow = tape ? v[2] * (0.0022 * sine (lfo[0]) + 0.0003 * sine (lfo[1]) + env * 0.004) * fs : 0;
                const double d = glide (0, target) + wow + (tape ? 0.007 * fs * v[2] : 0);
                const double a = filt[0].lp (filt[2].hp (delay.read (0, d), hc), lc), b = filt[1].lp (filt[3].hp (delay.read (1, d * (tape ? 1.0 : 1.003)), hc), lc);
                delay.write (softSat ((l[i] + a * fb) * drive) / drive, softSat ((r[i] + b * fb) * drive) / drive); l[i] = a; r[i] = b;
            }
            break;
        }
        case Fx::DigitalDelay:
        {
            // Time changes cross-fade between two taps: no pitch movement.
            const double target = samples (s, v[0]), fb = v[1] * 0.98, tc = OnePole::coef (toneHz (v[2]), fs), ratio = std::exp2 (v[3] * 0.585);
            if (crossPos[0] <= 0) { crossPos[0] = crossPos[1] = target; crossPos[2] = 1; }
            if (crossPos[2] >= 1 && std::abs (crossPos[1] - target) > 1) { crossPos[0] = crossPos[1]; crossPos[1] = target; crossPos[2] = 0; }
            for (int i = 0; i < n; ++i)
            {
                crossPos[2] = std::min (1.0, crossPos[2] + 1 / (0.03 * fs)); const double x = crossPos[2];
                auto tap = [&] (int c, double k) { return x >= 1 ? delay.read (c, crossPos[1] * k - 1) : lerp (delay.read (c, crossPos[0] * k - 1), delay.read (c, crossPos[1] * k - 1), x); };
                const double a = v[2] >= 0.999 ? tap (0, 1) : filt[0].lp (tap (0, 1), tc), b = v[2] >= 0.999 ? tap (1, ratio) : filt[1].lp (tap (1, ratio), tc);
                delay.write (l[i] + 1.5 * softSat (a * fb / 1.5), r[i] + 1.5 * softSat (b * fb / 1.5)); l[i] = a; r[i] = b;
            }
            break;
        }
        case Fx::PingPong:
        {
            const double target = samples (s, v[0]), fb = v[1] * 0.98, tc = OnePole::coef (toneHz (v[2]), fs);
            for (int i = 0; i < n; ++i)
            {
                const double d = glide (0, target), a = filt[0].lp (delay.read (0, d), tc), b = filt[1].lp (delay.read (1, d), tc);
                delay.write (0.5 * (l[i] + r[i]) + softSat (b * fb), softSat (a * 0.98)); const double m = 0.5 * (a + b); l[i] = lerp (m, a, v[3]); r[i] = lerp (m, b, v[3]);
            }
            break;
        }
        case Fx::Multitap: case Fx::Rhythmic:
        {
            static constexpr unsigned pattern[8] = { 0b10001000, 0b10010010, 0b10110110, 0b10100101, 0b11010010, 0b10010110, 0b11101110, 0b10101011 };
            const bool rhythm = active == Fx::Rhythmic; const int taps = rhythm ? 8 : (int) v[2]; const double tc = OnePole::coef (toneHz (rhythm ? v[3] : 0.95), fs);
            const double target = std::min (samples (s, v[0]) * (rhythm ? 0.5 : 1.0), (delay.capacity() - 10.0) / taps), fb = v[1] * 0.9; const unsigned bits = pattern[(int) clamp (rhythm ? v[2] - 1 : 0, 0.0, 7.0)];
            double g[8], sum = 0; for (int k = 0; k < taps; ++k) { g[k] = rhythm ? ((bits >> (7 - k)) & 1 ? 1.0 - 0.06 * k : 0.0) : std::pow (10.0, v[3] * (double) k / taps); sum += g[k] * g[k]; }
            const double norm = 1 / std::sqrt (std::max (sum, 0.01));
            for (int i = 0; i < n; ++i)
            {
                const double d = glide (0, target); double a = 0, b = 0;
                for (int k = 0; k < taps; ++k) if (g[k] > 0) { const double p = (k & 1) ? 0.8 : 0.2, x = 0.5 * (delay.read (0, d * (k + 1)) + delay.read (1, d * (k + 1))) * g[k] * norm; a += x * std::sqrt (1 - p) * 1.4; b += x * std::sqrt (p) * 1.4; }
                a = filt[0].lp (a, tc); b = filt[1].lp (b, tc); const double e = delay.read (0, d * taps) * fb, f = delay.read (1, d * taps) * fb;
                delay.write (l[i] + softSat (e), r[i] + softSat (f)); l[i] = a; r[i] = b;
            }
            break;
        }
        case Fx::Bitcrusher:
        {
            const double q = std::exp2 (v[0] - 1), inc = std::min (1.0, v[1] / fs), tc = OnePole::coef (toneHz (v[3]), fs);
            for (int i = 0; i < n; ++i)
            {
                holdPhase += inc * (1 + v[2] * 0.8 * rng.bi());
                if (holdPhase >= 1 || inc >= 1) { holdPhase -= fastFloor (holdPhase); held[0] = fastRound (l[i] * q) / q; held[1] = fastRound (r[i] * q) / q; }
                l[i] = v[3] >= 0.999 ? held[0] : filt[0].lp (held[0], tc); r[i] = v[3] >= 0.999 ? held[1] : filt[1].lp (held[1], tc);
            }
            break;
        }
        case Fx::FreqShift:
        {
            const double hz = v[0] + v[1], a = hz / fs, b = lerp (hz, -hz, v[3]) / fs, fb = v[2] * 0.95;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], a); spin (lfo[1], b);
                const double x = shifter[0].process (l[i] + softSat (fbL * fb), lfo[0]), y = shifter[1].process (r[i] + softSat (fbR * fb), lfo[1]);
                delay.write (x, y); fbL = delay.read (0, 0.01 * fs); fbR = delay.read (1, 0.01 * fs); l[i] = x; r[i] = y;
            }
            break;
        }
        case Fx::SpecFreeze:
        {
            const double fc = 1 - std::exp (-stft.hopSize() / (fs * (0.01 + 3 * v[3] * v[3])));
            for (int i = 0; i < n; ++i) stft.process (l[i], r[i], [&] { hold.frame (stft, v[0] > 0.5, v[1], v[2], fc, 0, rng); });
            break;
        }
        case Fx::SpecProcess:
        {
            const double smear = 1 - std::exp (-stft.hopSize() / (fs * (0.001 + 2.5 * v[1] * v[1]))), ratio = std::exp2 (v[2]);
            for (int i = 0; i < n; ++i) stft.process (l[i], r[i], [&]
            {
                const int B = stft.bins();
                for (int c = 0; c < 2; ++c)
                {
                    auto& X = c ? stft.right : stft.left; auto& M = binSmooth[c]; double top = 0;
                    for (int k = 0; k < B; ++k) top = std::max (top, std::abs (X[(size_t) k]));
                    const double th = top * v[0] * v[0] * 0.5;
                    for (int k = 0; k < B; ++k) { auto& x = X[(size_t) k]; const double m = std::abs (x), g = m >= th ? m : m * m / std::max (th, 1e-12); auto& a = M[(size_t) k]; a += (g - a) * (g > a ? 1.0 : smear); x = m > 1e-12 ? x / m : std::polar (1.0, kTwoPi * rng.uni()); }
                    auto pick = [&] (int k) { const double src = k / ratio; const int j = (int) src; return j + 1 < B ? X[(size_t) j] * lerp (M[(size_t) j], M[(size_t) j + 1], src - j) : std::complex<double>(); };
                    auto tilt = [&] (int k) { return std::pow ((k + 1.0) / (0.05 * B), v[3] * 0.8); };
                    if (ratio >= 1) for (int k = B; --k >= 0;) X[(size_t) k] = pick (k) * clamp (tilt (k), 0.02, 6.0); else { for (int k = 0; k < B; ++k) X[(size_t) k] = pick (k) * clamp (tilt (k), 0.02, 6.0); }
                }
            });
            break;
        }
        case Fx::Resonator:
        {
            static constexpr double chord[6][4] = { { 0, 0.05, 12, 12.07 }, { 0, 7, 12, 19 }, { 0, 3, 7, 12 }, { 0, 4, 7, 11 }, { 0, 5, 10, 15 }, { 0, 1.1, 6.3, 13.7 } };
            const auto& ch = chord[(int) clamp (v[2] * 5.99, 0.0, 5.0)]; const double tc = OnePole::coef (toneHz (v[3]), fs), t60 = 0.05 * std::pow (200.0, v[1]);
            double d[4], g[4]; for (int k = 0; k < 4; ++k) { const double f = 440 * std::exp2 ((v[0] - 69 + ch[k]) / 12); d[k] = fs / f; g[k] = std::pow (0.001, 1 / (f * t60)); }
            for (int i = 0; i < n; ++i)
            {
                // Two tuned loops per channel
                double a = 0, b = 0;
                double wL = l[i] * 0.35, wR = r[i] * 0.35;
                for (int k = 0; k < 2; ++k) { const double y = filt[(size_t) k].lp (delay.read (0, d[2 * k] - 1), tc); a += y; wL += y * g[2 * k] * 0.5; const double z = filt[(size_t) k + 2].lp (delay.read (1, d[2 * k + 1] - 1), tc); b += z; wR += z * g[2 * k + 1] * 0.5; }
                delay.write (1.5 * softSat (wL / 1.5), 1.5 * softSat (wR / 1.5)); l[i] = a * 0.9 + b * 0.3; r[i] = b * 0.9 + a * 0.3;
            }
            break;
        }
        case Fx::PitchShift: case Fx::Octaver: case Fx::Harmonizer:
        {
            const double tc = OnePole::coef (toneHz (active == Fx::Octaver ? v[3] : 0.95), fs);
            const double win = (active == Fx::PitchShift ? v[2] : 45.0) * 0.001 * fs;
            const double r1 = active == Fx::PitchShift ? std::exp2 ((v[0] + v[1] * 0.01) / 12) : active == Fx::Octaver ? 0.5 : std::exp2 ((v[0] + v[2] * 0.01) / 12);
            const double r2 = active == Fx::Octaver ? 0.25 : std::exp2 ((v[1] - v[2] * 0.01) / 12);
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i] + (active == Fx::PitchShift ? softSat (fbL * v[3] * 0.95) : 0), r[i] + (active == Fx::PitchShift ? softSat (fbR * v[3] * 0.95) : 0));
                heads[0].advance (delay, r1, win);
                if (active == Fx::PitchShift) { l[i] = fbL = heads[0].read (delay, 0); r[i] = fbR = heads[0].read (delay, 1); continue; }
                heads[1].advance (delay, r2, win);
                if (active == Fx::Octaver)
                {
                    heads[2].advance (delay, 2.0, win);
                    double* io[2] = { l + i, r + i };
                    for (int c = 0; c < 2; ++c) *io[c] = filt[(size_t) c].lp (heads[0].read (delay, c) * v[0] + heads[1].read (delay, c) * v[1], tc) + heads[2].read (delay, c) * v[2];
                    continue;
                }
                const double m1 = 0.5 * (heads[0].read (delay, 0) + heads[0].read (delay, 1)), m2 = 0.5 * (heads[1].read (delay, 0) + heads[1].read (delay, 1)), w = 0.5 + 0.5 * v[3];
                l[i] = m1 * w + m2 * (1 - w); r[i] = m2 * w + m1 * (1 - w);
            }
            break;
        }
        case Fx::GrainDelay:
        {
            const double back = samples (s, v[0]), size = v[1] * 0.001 * fs, ratio = std::exp2 (v[2] / 12), every = size / 4;
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i] + softSat (fbL * 0.35), r[i] + softSat (fbR * 0.35));
                if (--grainWait <= 0)
                {
                    grainWait = every * (1 + 0.6 * v[3] * rng.bi());
                    for (auto& g : grains) if (! g.on)
                    {
                        g.on = true; g.age = 0; g.len = std::max (32.0, size); g.inc = ratio;
                        const double d = clamp (back * (1 + 0.5 * v[3] * rng.bi()) + g.len * std::max (0.0, ratio - 1) + 4, 4.0, (double) delay.capacity() - g.len - 100);
                        g.pos = delay.head() - d; const double a = (0.5 + 0.5 * v[3] * rng.bi()) * kPi / 2; g.gl = std::cos (a) * 1.41; g.gr = std::sin (a) * 1.41; break;
                    }
                }
                double a = 0, b = 0;
                for (auto& g : grains) if (g.on) { const double x = g.age / g.len, w = 4 * x * (1 - x); a += delay.at (0, g.pos) * w * w * g.gl; b += delay.at (1, g.pos) * w * w * g.gr; g.pos += g.inc; if (++g.age >= g.len) g.on = false; }
                l[i] = fbL = a * 0.55; r[i] = fbR = b * 0.55;
            }
            break;
        }
        case Fx::Glitch: case Fx::Stutter:
        {
            const bool glitch = active == Fx::Glitch; const double hz = rate (s, v[0]), chance = v[1];
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); double frac = 0;
                if (newCycle (hz, i, frac))
                {
                    const bool wasOn = sliceOn; sliceOn = hashRandom (lastCycle, 60 + (uint64_t) id) * 0.5 + 0.5 < chance;
                    sliceLen = (int) clamp (fs / hz / (glitch ? (double) (1 << (int) (rng.uni() * 4)) : 1.0), 64.0, delay.capacity() * 0.45);
                    // Stutter holds one slice for a while; Glitch takes a new one each time
                    if (glitch || ! wasOn || lastCycle % 8 == 0) slicePos = delay.head() - sliceLen;
                    sliceReverse = rng.uni() < v[3]; sliceAge = 0;
                    holdPhase = 0;
                }
                double a = l[i], b = r[i];
                const double xf = 0.002 * fs;
                if (sliceOn && sliceLen > 0)
                {
                    const int k = sliceAge % sliceLen; const double p = slicePos + (sliceReverse ? sliceLen - 1 - k : k), edge = clamp (std::min (k, sliceLen - k) / std::min (xf, sliceLen * 0.25), 0.0, 1.0);
                    a = delay.at (0, p) * edge; b = delay.at (1, p) * edge;
                    if (glitch && v[2] > 0) { holdPhase += std::pow (0.05, v[2]); if (holdPhase >= 1) { holdPhase -= 1; held[0] = fastRound (a * 12) / 12; held[1] = fastRound (b * 12) / 12; } a = lerp (a, held[0], v[2]); b = lerp (b, held[1], v[2]); }
                    if (! glitch) { const double sh = std::pow (1 - frac, 1 + 6 * v[2]); a *= sh; b *= sh; }
                    ++sliceAge;
                }
                env += ((sliceOn ? 1.0 : 0.0) - env) * (1 - std::exp (-1 / (0.0015 * fs)));   // cross-fade between live and slice
                l[i] = lerp (l[i], a, env); r[i] = lerp (r[i], b, env);
            }
            break;
        }
        case Fx::BufferRepeat:
        {
            const double len = std::min (samples (s, v[0]), delay.capacity() * 0.45), ratio = std::exp2 (v[3] / 12);
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]);
                if (sliceAge >= sliceLen || sliceLen == 0)
                {
                    if (repeatsLeft <= 0) { sliceLen = (int) len; repeatsLeft = (int) v[1]; slicePos = delay.head() - sliceLen; env = 1; } else { env *= 1 - v[2] * 0.6; }
                    --repeatsLeft; sliceAge = 0; crossPos[3] = 0;
                }
                const double e = clamp (std::min (sliceAge, sliceLen - sliceAge) / (0.003 * fs), 0.0, 1.0) * env, p = slicePos + std::fmod (crossPos[3], (double) sliceLen);
                l[i] = delay.at (0, p) * e; r[i] = delay.at (1, p) * e; crossPos[3] += ratio; ++sliceAge;
            }
            break;
        }
        case Fx::FeedbackFx:
        {
            const double tc = OnePole::coef (toneHz (v[3]), fs), hc = OnePole::coef (25, fs), amt = v[0] * 1.6;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], (0.13 + 2 * v[2]) / fs); env += (rng.bi() - env) * 0.0003;
                const double d = glide (0, v[1] * 0.001 * fs) * (1 + v[2] * (0.25 * sine (lfo[0]) + 3 * env));
                const double a = filt[0].lp (delay.read (0, d), tc), b = filt[1].lp (delay.read (1, d * 1.017), tc);
                const double c = lerp (0.0, 0.7, v[2]);   // chaos crosses the channels
                const double x = l[i] + amt * (a * (1 - c) - b * c), y = r[i] + amt * (b * (1 - c) + a * c);
                delay.write (filt[2].hp (std::sin (clamp (x, -8.0, 8.0) * (1 + v[2])) * 0.8, hc), filt[3].hp (std::sin (clamp (y, -8.0, 8.0) * (1 + v[2])) * 0.8, hc)); l[i] = a; r[i] = b;
            }
            break;
        }
        case Fx::RingMod:
        {
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[1], 0.37 / fs); const double f = v[0] * (1 + 0.5 * v[1] * sine (lfo[1])); spin (lfo[0], std::min (f, fs * 0.45) / fs); spin (lfo[2], std::min (f * (1 + 0.02 * v[3]), fs * 0.45) / fs);
                auto w = [&] (double p) { const double q = sine (p); return lerp (q, exactTanh (q * 5), v[2]); };
                l[i] *= w (lfo[0]); r[i] *= w (lfo[2]);
            }
            break;
        }
        case Fx::Stereoizer:
        {
            const double xc = OnePole::coef (v[1], fs); static constexpr double len[4] = { 0.0021, 0.0037, 0.0053, 0.0089 };
            for (int i = 0; i < n; ++i)
            {
                // Mid goes through modulated all-passes and returns as side: the mono sum stays intact.
                const double m = 0.5 * (l[i] + r[i]), sd = 0.5 * (l[i] - r[i]); spin (lfo[0], 0.23 / fs);
                double x = filt[0].hp (m, xc); const double in = x; double w = 0;
                for (int k = 0; k < 4; ++k) w += ((k & 1) ? -1 : 1) * delay.read (0, len[k] * fs * (0.4 + 1.4 * v[2]) * (1 + 0.1 * v[3] * sine (lfo[0] + 0.25 * k)));
                delay.write (in + 0.35 * softSat (w), 0); x = sd + w * 0.55 * v[0]; l[i] = m + x; r[i] = m - x;
            }
            break;
        }
        case Fx::Microshift:
        {
            const double win = 0.03 * fs, up = std::exp2 (v[0] / 1200), dn = 1 / up, tc = OnePole::coef (toneHz (v[3]), fs), d = v[1] * 0.001 * fs;
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); heads[0].advance (delay, up, win, d); heads[1].advance (delay, dn, win, d * 1.27);
                const double a = filt[0].lp (heads[0].read (delay, 0), tc), b = filt[1].lp (heads[1].read (delay, 1), tc), m = 0.5 * (a + b); l[i] = lerp (m, a, v[2]); r[i] = lerp (m, b, v[2]);
            }
            break;
        }
        case Fx::StereoSpread:
        {
            const double xc = OnePole::coef (v[1], fs), haas = v[2] * 0.001 * fs, c = std::cos (v[3] * kPi / 4), sn = std::sin (v[3] * kPi / 4);
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); const double y = haas > 0.5 ? delay.read (1, haas) : r[i], m = 0.5 * (l[i] + y), sd = filt[0].hp (0.5 * (l[i] - y), xc) * v[0];
                const double a = m + sd, b = m - sd; l[i] = a * c - b * sn; r[i] = a * sn + b * c;
            }
            break;
        }
        default: break;
    }
}
} // namespace qe
