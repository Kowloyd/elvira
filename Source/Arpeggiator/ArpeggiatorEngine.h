#pragma once
#include "../Modulation/Lfo.h"
#include <array>

namespace qe
{
// Polyphonic arpeggiator. Timing works like the sequencers; note order depends on the
// keys held at each step.
class ArpeggiatorEngine
{
public:
    enum Mode { Up, Down, UpDown, RandomNote, AsPlayed, Chord, OrderRandom };
    struct Settings
    {
        int mode = 0, octaves = 1, ratchet = 1, repeat = 1, transpose = 0, accentEvery = 0;
        bool backward = false, hold = false, latch = false;
        double gate = 0.5, swing = 0, velocity = 0, probability = 1;   // velocity: 0 = as played, above = fixed
    };
    struct Out { bool on; int note, channel; double velocity; };

    void reset() noexcept { count = down = offs = hits = 0; index = 0; }
    bool hasKeys() const noexcept { return count > 0; }

    // Returns true when this key starts a new pattern.
    bool keyDown (int note, int ch, double vel, const Settings& s) noexcept
    {
        const bool fresh = down == 0;
        ++down;
        if (s.latch)
        {
            for (int i = 0; i < count; ++i) if (keys[(size_t) i].note == note) { erase (i); return false; }   // latch: second press removes
        }
        else if (fresh && s.hold) count = 0;   // hold: a new chord replaces the old one
        const bool start = count == 0;
        for (int i = 0; i < count; ++i) if (keys[(size_t) i].note == note) { keys[(size_t) i].isDown = true; return false; }
        if (count < kMaxKeys) keys[(size_t) count++] = { note, ch, vel, true };
        if (start) { index = 0; steps = 0; }
        return start;
    }
    void keyUp (int note, const Settings& s) noexcept
    {
        down = std::max (0, down - 1);
        for (int i = 0; i < count; ++i)
            if (keys[(size_t) i].note == note) { keys[(size_t) i].isDown = false; if (! s.hold && ! s.latch) erase (i); return; }
    }
    // Hold and Latch were switched off: only keys still pressed remain.
    void dropReleased() noexcept { for (int i = count; --i >= 0;) if (! keys[(size_t) i].isDown) erase (i); }
    void clearKeys() noexcept { count = down = 0; }

    void locate (double pos, const Settings& s) noexcept { hits = 0; next = (long long) std::floor (pos) - 1; while (startOf (next, s) < pos - 1e-6) ++next; }
    static double startOf (long long k, const Settings& s) noexcept { return (double) k + ((k & 1) ? s.swing * 0.5 : 0.0); }

    double nextTime (const Settings& s, bool ownSteps) const noexcept
    {
        double t = ownSteps && count > 0 ? startOf (next, s) : 1e18;
        for (int i = 0; i < offs; ++i) t = std::min (t, off[(size_t) i].time);
        for (int i = 0; i < hits; ++i) t = std::min (t, hit[(size_t) i].time);
        return t;
    }

    // ownSteps false: steps come from step(), driven by a sequencer.
    template <typename Fn> void run (double pos, const Settings& s, bool ownSteps, Fn&& out) noexcept
    {
        for (int guard = 0; guard < 400; ++guard)
        {
            int o = -1, h = -1;
            for (int i = 0; i < offs; ++i) if (off[(size_t) i].time <= pos + kEps && (o < 0 || off[(size_t) i].time < off[(size_t) o].time)) o = i;
            for (int i = 0; i < hits; ++i) if (hit[(size_t) i].time <= pos + kEps && (h < 0 || hit[(size_t) i].time < hit[(size_t) h].time)) h = i;
            const double st = startOf (next, s); const bool due = ownSteps && st <= pos + kEps;
            const double hitTime = h >= 0 ? hit[(size_t) h].time : 1e18, onTime = std::min (hitTime, due ? st : 1e18);
            if (o >= 0 && off[(size_t) o].time <= onTime + kEps) { const auto x = off[(size_t) o]; off[(size_t) o] = off[(size_t) --offs]; out (Out { false, x.note, x.channel, 0 }); continue; }
            if (h >= 0 && hitTime <= (due ? st : 1e18) + kEps) { const auto x = hit[(size_t) h]; hit[(size_t) h] = hit[(size_t) --hits]; play (x, out); continue; }
            if (! due) return;
            step (st, startOf (next + 1, s) - st, s);
            ++next;
        }
    }

    // One arpeggio step at a given time and duration (in steps).
    void step (double t, double dur, const Settings& s) noexcept
    {
        if (count == 0) return;
        const long long n = steps++;
        const bool plays = hashRandom (n, 77) * 0.5 + 0.5 < s.probability;
        Hit h {};
        if (s.mode == Chord)
        {
            const int oct = (int) ((n / s.repeat) % s.octaves);
            for (int i = 0; i < count; ++i) h.notes[(size_t) h.count++] = make (keys[(size_t) i], (s.backward ? s.octaves - 1 - oct : oct) * 12, s, n);
        }
        else
        {
            int octave = 0; const int k = pick (index, s, octave);
            h.notes[(size_t) h.count++] = make (keys[(size_t) k], octave * 12, s, n);
            if (++repeats >= s.repeat) { repeats = 0; ++index; }
        }
        if (! plays) return;
        const int r = std::clamp (s.ratchet, 1, 8);
        for (int i = 0; i < r && hits < (int) hit.size(); ++i)
        {
            h.time = t + dur * i / r; h.length = dur / r * clamp (s.gate, 0.02, 1.0);
            hit[(size_t) hits++] = h;
        }
    }

    template <typename Fn> void silence (Fn&& out) noexcept { for (int i = 0; i < offs; ++i) out (Out { false, off[(size_t) i].note, off[(size_t) i].channel, 0 }); offs = hits = 0; }

private:
    static constexpr int kMaxKeys = 24;
    static constexpr double kEps = 1e-7;
    struct Key { int note = 0, channel = 0; double velocity = 0; bool isDown = false; };
    struct Off { double time; int note, channel; };
    struct Hit { double time = 0, length = 0; std::array<Out, kMaxKeys> notes; int count = 0; };

    void erase (int i) noexcept { for (; i + 1 < count; ++i) keys[(size_t) i] = keys[(size_t) i + 1]; --count; }

    static Out make (const Key& k, int shift, const Settings& s, long long n) noexcept
    {
        double v = s.velocity > 0 ? s.velocity : k.velocity;
        if (s.accentEvery > 0) v = n % s.accentEvery == 0 ? 0.6 + 0.4 * v : v * 0.7;
        return { true, std::clamp (k.note + shift + s.transpose, 0, 127), k.channel, v };
    }

    // i-th note of the pattern: which key, and how many octaves up.
    int pick (long long i, const Settings& s, int& octave) const noexcept
    {
        const int total = count * s.octaves;
        std::array<int, kMaxKeys> sorted; for (int k = 0; k < count; ++k) sorted[(size_t) k] = k;
        if (s.mode != AsPlayed && s.mode != OrderRandom)
            for (int a = 1; a < count; ++a) for (int b = a; b > 0 && keys[(size_t) sorted[(size_t) b]].note < keys[(size_t) sorted[(size_t) b - 1]].note; --b) std::swap (sorted[(size_t) b], sorted[(size_t) b - 1]);
        int p = (int) (i % total);
        switch (s.mode)
        {
            case Down:       p = total - 1 - p; break;
            case UpDown:     if (total > 1) { p = (int) (i % (2 * total - 2)); if (p >= total) p = 2 * total - 2 - p; } break;
            case RandomNote: p = std::min (total - 1, (int) ((hashRandom (i, 31) * 0.5 + 0.5) * total)); break;
            case OrderRandom:
            {
                // A new shuffled order each cycle, so every note plays once per cycle.
                std::array<int, kMaxKeys * 4> perm; for (int k = 0; k < total; ++k) perm[(size_t) k] = k;
                for (int k = total - 1; k > 0; --k) { const int j = std::min (k, (int) ((hashRandom ((i / total) * 131 + k, 53) * 0.5 + 0.5) * (k + 1))); std::swap (perm[(size_t) k], perm[(size_t) j]); }
                p = perm[(size_t) p]; break;
            }
            default: break;
        }
        if (s.backward) p = total - 1 - p;
        octave = p / count;
        return sorted[(size_t) (p % count)];
    }

    template <typename Fn> void play (const Hit& h, Fn&& out) noexcept
    {
        for (int i = 0; i < h.count; ++i)
        {
            const auto& n = h.notes[(size_t) i];
            for (int k = offs; --k >= 0;) if (off[(size_t) k].note == n.note && off[(size_t) k].channel == n.channel) { out (Out { false, n.note, n.channel, 0 }); off[(size_t) k] = off[(size_t) --offs]; }
            if (offs == (int) off.size()) return;
            out (n);
            off[(size_t) offs++] = { h.time + h.length, n.note, n.channel };
        }
    }

    std::array<Key, kMaxKeys> keys;
    std::array<Off, 256> off;
    std::array<Hit, 16> hit;
    int count = 0, down = 0, offs = 0, hits = 0, repeats = 0;
    long long next = 0, index = 0, steps = 0;
};
} // namespace qe
