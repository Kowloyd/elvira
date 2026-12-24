#pragma once
#include "SequenceData.h"

namespace qe
{
// One 32-step sequencer. Every step is a pure function of its number since song start,
// so the same song position always gives the same notes, random ones included.
class StepSequencer
{
public:
    enum Mode { Forward, Reverse, PingPong, Random, Pendulum, Euclidean, Polymetric };

    struct Settings
    {
        int mode = 0, length = 16, repeat = 1, pulses = 4, rotate = 0, transpose = 0;
        double swing = 0, probability = 1, skip = 0, variation = 0, gate = 1;
    };
    struct Hit { double time = 0; bool on = false, tie = false, glide = false, accent = false; int note = 0, step = 0; double pitch = 0, velocity = 0; };
    struct Resolved { bool plays = false, sends = false; int index = 0; int note = 60; const SequenceStep* rhythm = nullptr; const SequenceStep* data = nullptr; };

    void setSeed (uint64_t s) noexcept { seed = s; }
    void stop() noexcept { queued = 0; }

    // Continue from a position in steps, without playing what lies before it.
    void locate (double pos, const Settings& s) noexcept
    {
        queued = 0;
        next = (long long) std::floor (pos) - 1;
        while (startOf (next, s) < pos - 1e-6) ++next;
    }

    static double startOf (long long k, const Settings& s) noexcept { return (double) k + ((k & 1) ? s.swing * 0.5 : 0.0); }

    static bool euclid (int step, int pulses, int length, int rotate) noexcept
    {
        pulses = std::clamp (pulses, 0, length);
        const int i = (((step - rotate) % length) + length) % length;
        return (i * pulses) % length < pulses;
    }

    static int order (long long k, int mode, int L, uint64_t seed) noexcept
    {
        auto mod = [] (long long a, long long b) { const long long m = a % b; return (int) (m < 0 ? m + b : m); };
        switch (mode)
        {
            case Reverse:  return L - 1 - mod (k, L);
            case PingPong: { const int p = mod (k, 2 * L); return p < L ? p : 2 * L - 1 - p; }                  // end steps play twice
            case Pendulum: { if (L == 1) return 0; const int p = mod (k, 2 * L - 2); return p < L ? p : 2 * L - 2 - p; }   // end steps play once
            case Random:   return std::min (L - 1, (int) ((hashRandom (k, seed) * 0.5 + 0.5) * L));
            default:       return mod (k, L);
        }
    }

    Resolved resolve (long long k, const Settings& s, const Sequence& q) const noexcept
    {
        auto chance = [&] (uint64_t salt) { return hashRandom (k, seed + salt) * 0.5 + 0.5; };
        const int L = std::clamp (s.length, 1, kMaxSteps), rep = std::max (1, s.repeat);
        const long long kk = k >= 0 ? k / rep : -((-k + rep - 1) / rep);
        Resolved r;
        r.index = order (kk, s.mode, L, seed);
        if (s.skip > 0 && chance (11) < s.skip) r.index = (r.index + 1) % L;
        const auto& st = q.steps[(size_t) r.index];
        // Polymetric: notes cycle over Length, rhythm over the Pulses control's value.
        const int P = std::clamp (s.pulses, 1, kMaxSteps);
        const auto& rh = s.mode == Polymetric ? q.steps[(size_t) order (kk, Forward, P, seed)] : st;
        r.data = &st; r.rhythm = &rh;
        r.sends = rh.on;
        const bool pattern = s.mode == Euclidean ? euclid (r.index, s.pulses, L, s.rotate) : rh.gate;
        r.plays = rh.on && pattern && chance (23) < s.probability * rh.probability;
        r.note = st.note + s.transpose;
        if (s.variation > 0 && chance (37) < s.variation)
        {
            const double u = chance (41);
            if (u < 0.6) r.note = q.steps[(size_t) order (k, Random, L, seed + 5)].note + s.transpose;   // another note of the sequence
            else r.note += u < 0.8 ? 12 : -12;
        }
        r.note = std::clamp (r.note, 0, 127);
        return r;
    }

    // Position of the next thing to happen.
    double nextTime (const Settings& s) const noexcept
    {
        double t = startOf (next, s);
        for (int i = 0; i < queued; ++i) t = std::min (t, queue[(size_t) i].time);
        return t;
    }

    // Calls note (Hit) and step (Resolved) for everything due at pos.
    template <typename NoteFn, typename StepFn>
    void run (double pos, const Settings& s, const Sequence& q, NoteFn&& note, StepFn&& step) noexcept
    {
        for (int guard = 0; guard < 64; ++guard)
        {
            int best = -1;
            for (int i = 0; i < queued; ++i)
            {
                const auto& h = queue[(size_t) i];
                if (h.time > pos + kEps) continue;
                if (best < 0 || h.time < queue[(size_t) best].time - kEps || (h.time < queue[(size_t) best].time + kEps && ! h.on && queue[(size_t) best].on)) best = i;
            }
            const double st = startOf (next, s);
            const bool stepDue = st <= pos + kEps;
            // Note-offs at the same moment come before the new step.
            if (best >= 0 && (! stepDue || queue[(size_t) best].time <= st + kEps))
            {
                const Hit h = queue[(size_t) best];
                queue[(size_t) best] = queue[(size_t) --queued];
                note (h);
                continue;
            }
            if (! stepDue) return;
            trigger (st, s, q, step);
            ++next;
        }
    }

    int currentStep() const noexcept { return shown; }

private:
    static constexpr double kEps = 1e-7;

    template <typename StepFn>
    void trigger (double t, const Settings& s, const Sequence& q, StepFn&& step) noexcept
    {
        const auto r = resolve (next, s, q);
        shown = r.index;
        step (r);
        if (! r.plays) return;
        const double dur = startOf (next + 1, s) - t;
        const auto& rh = *r.rhythm;
        const int n = std::clamp (rh.ratchet, 1, 8);
        const auto after = resolve (next + 1, s, q);
        const bool tied = after.plays && after.rhythm->glide;   // the next step slides: hold until it starts
        const double len = clamp (rh.length * s.gate, 0.02, 1.0);
        for (int i = 0; i < n; ++i)
        {
            Hit h; h.time = t + dur * i / n; h.on = true; h.note = r.note; h.pitch = r.data->pitch; h.step = r.index;
            h.accent = rh.accent; h.glide = rh.glide && i == 0;
            h.velocity = rh.accent ? 0.6 + 0.4 * rh.velocity : rh.velocity * 0.85;
            push (h);
            h.on = false; h.tie = tied && i == n - 1;
            if (! h.tie) { h.time = t + dur * (i + len) / n; push (h); }
        }
    }
    void push (const Hit& h) noexcept { if (queued < (int) queue.size()) queue[(size_t) queued++] = h; }

    std::array<Hit, 40> queue;
    int queued = 0, shown = 0;
    long long next = 0;
    uint64_t seed = 1;
};
} // namespace qe
