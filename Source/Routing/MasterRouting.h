#pragma once
#include "../Effects/MasterEffects.h"
#include <memory>

namespace qe
{
struct RoutingMode { enum : int { Serial, Parallel, Hybrid, CrossVoice }; };
struct VoiceChain { enum : int { Full, EffectsOnly, AnalogOnly, Direct, OwnOutput }; };

using EffectOrder = std::array<int, MFx::count>;
inline EffectOrder defaultOrder() { return { MFx::FreqShift, MFx::Granular, MFx::Glitch, MFx::SpecFreeze, MFx::Chorus, MFx::Network, MFx::Multitap, MFx::TapeEcho, MFx::SpecDelay, MFx::Hall, MFx::Shimmer, MFx::Dark }; }
inline bool isValidOrder (const EffectOrder& o) { unsigned seen = 0; for (int k : o) { if (k < 0 || k >= MFx::count) return false; seen |= 1u << k; } return seen == (1u << MFx::count) - 1; }

// Runs the twelve master modules in the chosen order and topology.
class MasterRack
{
public:
    struct Module { bool on = false; double p[5] {}; double mix = 0.3, in = 1, out = 1; FxTime time; };
    struct Settings { int mode = 0; std::array<Module, MFx::count> m; };

    void prepare (double sampleRate) { fs = sampleRate; if (! fx) fx = std::make_unique<std::array<MasterEffect, MFx::count>>(); for (int i = 0; i < MFx::count; ++i) (*fx)[(size_t) i].prepare (fs, i); }
    void clear() noexcept { for (auto& f : *fx) { f.clear(); f.level = 0; f.running = false; } }
    void setOrder (const EffectOrder& o) noexcept { order = o; }
    static bool isDelay (int k) noexcept { return k == MFx::Multitap || k == MFx::TapeEcho || k == MFx::SpecDelay; }
    static bool isSpace (int k) noexcept { return k <= MFx::Dark || isDelay (k); }

    // extraDelay / extraGrain: feedback added to the inputs of those modules, or null.
    // delayOut / grainOut receive the wet signal of the delay modules and the granular module.
    void process (const Settings& s, double* l, double* r, int n, const double* const* extraDelay, const double* const* extraGrain, double* const* delayOut, double* const* grainOut) noexcept
    {
        for (int i = 0; i < n; ++i) delayOut[0][i] = delayOut[1][i] = grainOut[0][i] = grainOut[1][i] = 0;
        double sendL[32], sendR[32], sumL[32], sumR[32];
        const bool splits = s.mode == RoutingMode::Parallel || s.mode == RoutingMode::Hybrid;
        for (int pass = 0; pass < (s.mode == RoutingMode::Hybrid ? 2 : 1); ++pass)
        {
            const bool parallel = s.mode == RoutingMode::Parallel || (s.mode == RoutingMode::Hybrid && pass == 1);
            for (int i = 0; i < n; ++i) { sendL[i] = l[i]; sendR[i] = r[i]; sumL[i] = sumR[i] = 0; }
            for (int k : order)
            {
                if (s.mode == RoutingMode::Hybrid && isSpace (k) != (pass == 1)) continue;   // hybrid: colour in series, then space side by side
                auto& f = (*fx)[(size_t) k]; const auto& m = s.m[(size_t) k];
                if (! m.on && ! f.running) continue;
                if (m.on && ! f.running) { f.running = true; f.level = 0; f.mix = m.mix; f.inGain = m.in; f.outGain = m.out; }
                double wl[32], wr[32]; const double* inL = parallel ? sendL : l; const double* inR = parallel ? sendR : r;
                const double* const* extra = isDelay (k) ? extraDelay : k == MFx::Granular ? extraGrain : nullptr;
                for (int i = 0; i < n; ++i) { f.inGain += (m.in - f.inGain) * 0.004; wl[i] = inL[i] * f.inGain + (extra ? extra[0][i] : 0); wr[i] = inR[i] * f.inGain + (extra ? extra[1][i] : 0); }
                f.processWet (m.p, m.time, wl, wr, n);
                const double step = 1 / (0.02 * fs);
                for (int i = 0; i < n; ++i)
                {
                    f.level = m.on ? std::min (1.0, f.level + step) : std::max (0.0, f.level - step);
                    f.mix += (m.mix - f.mix) * 0.004; f.outGain += (m.out - f.outGain) * 0.004;
                    const double w = f.mix * f.level, a = wl[i] * f.outGain, b = wr[i] * f.outGain;
                    if (isDelay (k)) { delayOut[0][i] += a * f.level; delayOut[1][i] += b * f.level; } else if (k == MFx::Granular) { grainOut[0][i] += a * f.level; grainOut[1][i] += b * f.level; }
                    if (parallel) { sumL[i] += a * w; sumR[i] += b * w; } else { l[i] = l[i] * (1 - w) + a * w; r[i] = r[i] * (1 - w) + b * w; }
                }
                if (! m.on && f.level <= 0) { f.running = false; f.clear(); }
            }
            if (splits) for (int i = 0; i < n; ++i) { l[i] += sumL[i]; r[i] += sumR[i]; }
        }
    }

private:
    std::unique_ptr<std::array<MasterEffect, MFx::count>> fx; EffectOrder order = defaultOrder(); double fs = 48000;
};
} // namespace qe
