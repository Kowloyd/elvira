#pragma once
#include "../Effects/DspBlocks.h"

namespace qe
{
// Feedback between seven points and six inputs. Every signal is delayed by at least one
// control block. Each input passes a DC blocker, two low-passes, a level-riding protector
// and a saturator, so no setting can run away.
class FeedbackMatrix
{
public:
    enum Source { Osc, Filter, VoiceFx, AllVoices, Master, Delays, Grains, numSources };
    enum Dest { ToOsc, ToFilter, ToVoiceFx, ToMaster, ToDelays, ToGrains, numDests };
    static constexpr int kVoices = 8, kBlock = 32;
    struct Settings { bool on = false; double amount[numSources][numDests] {}; double cutoff = 8000, damping = 0.2, delayMs = 0, protection = 0.5; };

    void prepare (double sampleRate)
    {
        fs = sampleRate; int n = 128; while (n < fs * 0.1 + 3 * kBlock) n <<= 1; mask = n - 1;
        for (auto& p : taps) for (auto& c : p) c.assign ((size_t) n, 0.0f);
        clear();
    }
    void clear() noexcept { for (auto& p : taps) for (auto& c : p) std::fill (c.begin(), c.end(), 0.0f); for (auto& i : inputs) i = {}; pos = 0; dirty = false; }

    void begin (const Settings& s, int n) noexcept
    {
        set = s; count = n; active = false;
        if (s.on) for (int d = 0; d < numDests; ++d) { used[d] = false; for (int i = 0; i < numSources; ++i) used[d] |= std::abs (s.amount[i][d]) > 1e-4; active |= used[d]; }
        if (! active) { for (auto& u : used) u = false; if (dirty) clear(); return; }
        dirty = true;
        lp = OnePole::coef (s.cutoff, fs); damp = OnePole::coef (lerp (18000.0, 900.0, s.damping), fs); hp = OnePole::coef (22, fs);
        const double to = kBlock + s.delayMs * 0.001 * fs; if (delay <= 0) delay = to; delayStep = (to - delay) * (1 - std::exp (-n / (0.05 * fs))) / n; startDelay = delay; delay += delayStep * n;
    }
    bool isActive() const noexcept { return active; }
    bool needs (Dest d) const noexcept { return used[d]; }

    // Stores what left a point during this block.
    void capture (Source s, int voice, const double* l, const double* r) noexcept
    {
        if (! active) return;
        auto& t = taps[(size_t) slot (s, voice)];
        for (int i = 0; i < count; ++i) { t[0][(size_t) ((pos + i) & mask)] = (float) l[i]; t[1][(size_t) ((pos + i) & mask)] = (float) r[i]; }
    }
    void end() noexcept { pos = (pos + count) & mask; }

    // Writes the conditioned feedback for an input. Voice inputs hear their own voice's points.
    bool read (Dest d, int voice, double* l, double* r) noexcept
    {
        if (! used[d]) return false;
        for (int i = 0; i < count; ++i) l[i] = r[i] = 0;
        for (int s = 0; s < numSources; ++s)
        {
            const double a = set.amount[s][d]; if (std::abs (a) <= 1e-4) continue;
            if (s <= VoiceFx && d > ToVoiceFx) { for (int v = 0; v < kVoices; ++v) add (taps[(size_t) slot ((Source) s, v)], a * 0.5, l, r); }
            else add (taps[(size_t) slot ((Source) s, voice)], a, l, r);
        }
        auto& in = inputs[(size_t) (d <= ToVoiceFx ? d * kVoices + voice : 3 * kVoices + d - ToMaster)];
        const double limit = lerp (1.4, 0.2, set.protection);
        for (int i = 0; i < count; ++i)
        {
            double x = in.d[0].lp (in.b[0].lp (in.a[0].hp (l[i], hp), lp), damp) * 1.5, y = in.d[1].lp (in.b[1].lp (in.a[1].hp (r[i], hp), lp), damp) * 1.5;
            const double e = std::max (std::abs (x), std::abs (y)); in.env += (e - in.env) * (e > in.env ? 0.01 : 0.0002);
            const double g = in.env > limit ? limit / in.env : 1.0;
            l[i] = softSat (x * g); r[i] = softSat (y * g);
        }
        return true;
    }

private:
    static int slot (Source s, int voice) noexcept { return s <= VoiceFx ? s * kVoices + voice : 3 * kVoices + s - AllVoices; }
    using Tap = std::array<std::vector<float>, 2>;
    void add (const Tap& t, double a, double* l, double* r) const noexcept
    {
        for (int i = 0; i < count; ++i)
        {
            const double d = startDelay + delayStep * i, f = std::floor (d), w = d - f; const int k = pos + i - (int) f;
            l[i] += a * lerp ((double) t[0][(size_t) (k & mask)], (double) t[0][(size_t) ((k - 1) & mask)], w); r[i] += a * lerp ((double) t[1][(size_t) (k & mask)], (double) t[1][(size_t) ((k - 1) & mask)], w);
        }
    }
    struct Input { OnePole a[2], b[2], d[2]; double env = 0; };
    std::array<Tap, 3 * kVoices + 4> taps; std::array<Input, 3 * kVoices + 3> inputs;
    Settings set; double fs = 48000, lp = 1, damp = 1, hp = 0, delay = 0, startDelay = 32, delayStep = 0; int mask = 0, pos = 0, count = 0; bool active = false, dirty = false, used[numDests] {};
};
} // namespace qe
