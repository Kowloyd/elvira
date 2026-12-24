#include "MasterEffects.h"
#include "../Modulation/Lfo.h"

namespace qe
{
void MasterEffect::prepare (double sampleRate, int k)
{
    fs = sampleRate; kind = k; rng.seed ((uint64_t) k + 4000);
    if (kind <= MFx::Dark) reverb.prepare (fs, (Reverb::Type) kind);
    else delay.prepare ((int) (fs * (kind == MFx::Chorus ? 0.1 : 4.2)));
    if (kind == MFx::SpecDelay || kind == MFx::SpecFreeze) stft.prepare (Stft::sizeFor (fs));
    if (kind == MFx::SpecFreeze) hold.prepare (stft.bins());
    if (kind == MFx::SpecDelay)
    {
        specFrames = (int) (fs * 2.6 / stft.hopSize()) + 2;
        specL.assign ((size_t) (specFrames * stft.bins()), {}); specR = specL;
        binRandom.resize ((size_t) stft.bins()); for (auto& x : binRandom) x = (float) rng.bi();
    }
    clear();
}

void MasterEffect::clear() noexcept
{
    if (kind <= MFx::Dark) reverb.clear(); else delay.clear();
    if (kind == MFx::SpecDelay || kind == MFx::SpecFreeze) stft.reset (kind * 37);
    if (kind == MFx::SpecFreeze) hold.reset();
    specPos = specAge = 0;   // older frames count as silent
    for (size_t i = 0; i < 8; ++i) lfo[i] = (double) i / 8;
    for (auto& f : filt) f.z = 0;
    for (auto& s : shifter) s.reset();
    for (auto& g : grains) g.on = false;
    time = env = fbL = fbR = wait = 0; lastCycle = -1; cyclePos = 0; sliceLen = sliceAge = 0; sliceOn = false; net.fill (0); fresh = true;
}

void MasterEffect::processWet (const double* p, const FxTime& tm, double* l, double* r, int n) noexcept
{
    const auto& def = masterFx[kind]; double v[5]; const double pc = fresh ? 1.0 : 1.0 - std::exp (-n / (0.02 * fs));
    for (size_t i = 0; i < 5; ++i) { smooth[i] += (p[i] - smooth[i]) * pc; v[i] = def.ctl[i].value (def.ctl[i].unit == FxCtl::Count || def.ctl[i].unit == FxCtl::Semis ? p[i] : smooth[i]); }
    fresh = false;
    auto sine = [] (double x) noexcept { return fastSin (x); };
    auto spin = [] (double& x, double inc) noexcept { x = wrap01 (x + inc); };
    const double target = clamp (tm.sync ? tm.divisionSeconds * fs : v[0] * 0.001 * fs, 1.0, 2.0 * fs), slew = 1.0 - std::exp (-1.0 / (0.08 * fs));
    auto glide = [&] (double to) noexcept { if (time <= 0) time = to; return time += (to - time) * slew; };

    switch (kind)
    {
        case MFx::Hall:    { Reverb::Settings s; s.size = v[0]; s.decay = v[1] * 0.001; s.tone = v[2]; s.preDelay = v[3] * 0.001; s.motion = v[4]; s.lowBoost = 0.25; reverb.process (s, l, r, n); break; }
        case MFx::Shimmer: { Reverb::Settings s; s.size = v[0]; s.decay = v[1] * 0.001; s.shimmer = v[2]; s.interval = v[3]; s.tone = v[4]; s.preDelay = 0.02; s.motion = 0.6; reverb.process (s, l, r, n); break; }
        case MFx::Dark:    { Reverb::Settings s; s.size = v[0]; s.decay = v[1] * 0.001; s.tone = v[2]; s.motion = v[3]; s.lowBoost = v[4] * 1.5; s.preDelay = 0.03; reverb.process (s, l, r, n); break; }

        case MFx::Multitap:
        {
            const int taps = (int) v[2]; const double tc = OnePole::coef (toneHz (v[4]), fs), to = std::min (target, (delay.capacity() - 10.0) / taps), fb = v[1] * 0.92, g = 1.3 / std::sqrt ((double) taps);
            for (int i = 0; i < n; ++i)
            {
                const double d = glide (to); double a = 0, b = 0;
                for (int k = 0; k < taps; ++k) { const double pan = 0.5 + 0.5 * v[3] * ((k & 1) ? 1 : -1) * (0.4 + 0.6 * (k + 1) / taps), x = 0.5 * (delay.read (0, d * (k + 1)) + delay.read (1, d * (k + 1))) * g * (1.0 - 0.07 * k); a += x * fastCos (pan * 0.25) * 1.41; b += x * fastSin (pan * 0.25) * 1.41; }
                delay.write (l[i] + softSat (filt[2].lp (delay.read (0, d * taps), tc) * fb), r[i] + softSat (filt[3].lp (delay.read (1, d * taps), tc) * fb)); l[i] = filt[0].lp (a, tc); r[i] = filt[1].lp (b, tc);
            }
            break;
        }
        case MFx::TapeEcho:
        {
            const double lc = OnePole::coef (lerp (1200.0, 9000.0, v[4]), fs), hc = OnePole::coef (80, fs), drive = 1 + 5 * v[3] * v[3], fb = v[1] * 1.08;
            const double makeUp = 1.0 / std::pow (drive, 0.8);
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], 0.61 / fs); spin (lfo[1], 6.7 / fs); env += (rng.bi() - env) * 0.0002;
                const double d = glide (target) + v[2] * (0.0024 * (1 + sine (lfo[0])) + 0.00035 * (1 + sine (lfo[1])) + env * 0.004 + 0.003) * fs;
                const double a = filt[0].lp (filt[2].hp (delay.read (0, d), hc), lc), b = filt[1].lp (filt[3].hp (delay.read (1, d + 0.0011 * fs), hc), lc);
                auto tape = [&] (double x) { return exactTanh (x * drive) * makeUp; };
                delay.write (tape (l[i] + a * fb * 0.92 + b * fb * 0.08), tape (r[i] + b * fb * 0.92 + a * fb * 0.08)); l[i] = a; r[i] = b;
            }
            break;
        }
        case MFx::SpecDelay:
        {
            // Every frequency band has its own delay time.
            const double frames = std::max (1.0, (target - stft.size()) / stft.hopSize());
            for (int i = 0; i < n; ++i) stft.process (l[i], r[i], [&]
            {
                const int B = stft.bins();
                for (int k = 0; k < B; ++k)
                {
                    const double x = std::log2 (1.0 + k) / std::log2 ((double) B);
                    const int d = (int) clamp (frames * std::exp2 (v[2] * 2.0 * (x - 0.5)) * (1 + v[3] * 0.8 * binRandom[(size_t) k]) + 0.5, 1.0, specFrames - 2.0);
                    const size_t w = (size_t) (specPos * B + k), q = (size_t) (((specPos - d + specFrames) % specFrames) * B + k);
                    const bool there = d <= specAge; const std::complex<double> a = there ? std::complex<double> (specL[q]) : std::complex<double>(), b = there ? std::complex<double> (specR[q]) : std::complex<double>(); const double tone = v[4] >= 0.999 ? 1.0 : 1.0 / (1.0 + std::pow (k / (B * (0.02 + v[4] * v[4])), 2.0)), fb = v[1] * 0.93 * tone;
                    specL[w] = std::complex<float> (stft.left[(size_t) k] + b * fb); specR[w] = std::complex<float> (stft.right[(size_t) k] + a * fb);   // crosses sides on every repeat
                    stft.left[(size_t) k] = a; stft.right[(size_t) k] = b;
                }
                specPos = (specPos + 1) % specFrames; specAge = std::min (specAge + 1, specFrames);
            });
            break;
        }
        case MFx::Granular:
        {
            const double size = v[0] * 0.001 * fs, every = fs / v[1], ratio = std::exp2 (v[2] / 12), norm = 0.9 / std::sqrt (clamp (size / every * 0.4, 1.0, 18.0));
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i] + softSat (fbL * v[4] * 0.95), r[i] + softSat (fbR * v[4] * 0.95));
                if (--wait <= 0)
                {
                    wait = std::max (1.0, every * (1 + 0.9 * v[3] * rng.bi()));
                    for (auto& g : grains) if (! g.on)
                    {
                        g.on = true; g.age = 0; g.len = std::max (32.0, size * (1 + 0.4 * v[3] * rng.bi())); g.inc = ratio * std::exp2 (0.02 * v[3] * rng.bi()) * (rng.uni() < 0.25 * v[3] ? -1 : 1);
                        const double need = g.len * std::max (0.0, g.inc - 1) + 8; g.pos = delay.head() - clamp (need + v[3] * rng.uni() * fs * 1.2, 8.0, delay.capacity() - g.len * 2.2 - 100.0);
                        const double a = (0.5 + 0.5 * (0.3 + 0.7 * v[3]) * rng.bi()) * kPi / 2; g.gl = std::cos (a) * 1.41 * norm; g.gr = std::sin (a) * 1.41 * norm; break;
                    }
                }
                double a = 0, b = 0;
                for (auto& g : grains) if (g.on) { const double x = g.age / g.len, w = 4 * x * (1 - x); a += delay.at (0, g.pos) * w * w * g.gl; b += delay.at (1, g.pos) * w * w * g.gr; g.pos += g.inc; if (++g.age >= g.len) g.on = false; }
                l[i] = fbL = a; r[i] = fbR = b;
            }
            break;
        }
        case MFx::FreqShift:
        {
            const double hz = v[0] + v[1], a = hz / fs, b = lerp (hz, -hz, v[3]) / fs, d = v[4] * 0.001 * fs;
            for (int i = 0; i < n; ++i)
            {
                spin (lfo[0], a); spin (lfo[1], b); const double x = shifter[0].process (l[i] + softSat (delay.read (0, glide (d)) * v[2] * 0.95), lfo[0]), y = shifter[1].process (r[i] + softSat (delay.read (1, time) * v[2] * 0.95), lfo[1]);
                delay.write (x, y); l[i] = x; r[i] = y;
            }
            break;
        }
        case MFx::Chorus:
        {
            const int voices = (int) v[2]; const double inc = (tm.sync ? 1 / tm.divisionSeconds : v[0]) / fs, tc = OnePole::coef (toneHz (v[4]), fs), g = 1.5 / std::sqrt ((double) voices);
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); spin (lfo[0], inc); double a = 0, b = 0;
                for (int k = 0; k < voices; ++k)
                {
                    const double o = (double) k / voices, d = (0.008 + 0.0035 * k + 0.006 * v[1] * (1 + sine (lfo[0] + o))) * fs, x = delay.read (k & 1, d), pan = 0.5 + 0.5 * v[3] * (voices > 1 ? 2.0 * k / (voices - 1) - 1 : 0);
                    a += x * fastCos (pan * 0.25); b += x * fastSin (pan * 0.25);
                }
                l[i] = filt[0].lp (a * g, tc); r[i] = filt[1].lp (b * g, tc);
            }
            break;
        }
        case MFx::SpecFreeze:
        {
            const double fc = 1 - std::exp (-stft.hopSize() / (fs * (0.01 + 5 * v[3] * v[3])));
            for (int i = 0; i < n; ++i) stft.process (l[i], r[i], [&] { hold.frame (stft, v[0] > 0.5, v[1], v[2], fc, v[4], rng); });
            break;
        }
        case MFx::Glitch:
        {
            const double hz = tm.sync ? 1 / tm.divisionSeconds : v[0];
            for (int i = 0; i < n; ++i)
            {
                delay.write (l[i], r[i]); long long c;
                if (tm.sync) c = (long long) fastFloor ((tm.beats + i * tm.divisionBeats / (tm.divisionSeconds * fs)) / tm.divisionBeats); else { cyclePos += hz / fs; c = (long long) fastFloor (cyclePos); }
                if (c != lastCycle)
                {
                    lastCycle = c; sliceOn = rng.uni() < v[1]; sliceReverse = rng.uni() < v[3]; sliceAge = 0; holdPhase = 0;
                    sliceLen = (int) clamp (fs / hz / (1 << (int) (rng.uni() * 5)), 64.0, delay.capacity() * 0.3); sliceRatio = rng.uni() < v[4] ? std::exp2 ((double) (int) (rng.uni() * 5 - 2)) : 1.0;
                    slicePos = delay.head() - sliceLen * std::max (1.0, sliceRatio) - 2;
                }
                double a = l[i], b = r[i];
                if (sliceOn)
                {
                    const int k = sliceAge++ % sliceLen; const double q = slicePos + (sliceReverse ? sliceLen - 1 - k : k) * sliceRatio, e = clamp (std::min (k, sliceLen - k) / std::min (0.002 * fs, sliceLen * 0.25), 0.0, 1.0);
                    a = delay.at (0, q) * e; b = delay.at (1, q) * e;
                    if (v[2] > 0) { holdPhase += std::pow (0.05, v[2]); if (holdPhase >= 1) { holdPhase -= 1; held[0] = fastRound (a * 12) / 12; held[1] = fastRound (b * 12) / 12; } a = lerp (a, held[0], v[2]); b = lerp (b, held[1], v[2]); }
                }
                env += ((sliceOn ? 1.0 : 0.0) - env) * (1 - std::exp (-1 / (0.0015 * fs))); l[i] = lerp (l[i], a, env); r[i] = lerp (r[i], b, env);
            }
            break;
        }
        default:   // Experimental feedback network: four nonlinear delay lines with a rotating mix
        {
            static constexpr double ms[4] = { 11.3, 29.9, 67.1, 151.7 }; const double tc = OnePole::coef (toneHz (v[3]), fs), hc = OnePole::coef (30, fs), g = 1 + 6 * v[4] * v[4], fb = v[0] * 1.15, sz = 0.2 + 2.2 * v[1] * v[1];
            for (int i = 0; i < n; ++i)
            {
                double x[4];
                for (int k = 0; k < 4; ++k) { spin (lfo[(size_t) k], (0.05 + 0.31 * k * v[2]) / fs); x[k] = filt[(size_t) k].lp (delay.read (k & 1, ms[k] * 0.001 * fs * sz * (1 + 0.3 * v[2] * sine (lfo[(size_t) k])) + 2), tc); }
                spin (lfo[4], (0.02 + 1.5 * v[2] * v[2]) / fs); const double c = fastCos (lfo[4]), s = fastSin (lfo[4]);
                const double a = x[0] * c - x[1] * s + x[2] * s * 0.7, b = x[1] * c + x[0] * s - x[3] * c * 0.7;
                auto sh = [&] (double q) { return lerp (exactTanh (q * g), fastSin (clamp (q * g, -20.0, 20.0) / kTwoPi), v[2]) * 0.9; };
                delay.write (filt[8].hp (sh (l[i] + a * fb), hc), filt[9].hp (sh (r[i] + b * fb), hc)); l[i] = 0.6 * (x[0] + x[2]); r[i] = 0.6 * (x[1] + x[3]);
            }
        }
    }
}
} // namespace qe
