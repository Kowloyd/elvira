#pragma once
#include "../Core/Math.h"
#include <array>

namespace qe
{
// Musical time in beats, from the host, incoming MIDI clock, or an internal tempo.
class GlobalClock
{
public:
    enum Source { Host, Midi, Internal };

    void prepare (double sampleRate) noexcept { fs = sampleRate; reset(); }
    void reset() noexcept { beat = 0; now = 0; ticks = -1; history = 0; midiRunning = false; }

    // Between parts of one host block: the host position is where the last part ended.
    void continueHost() noexcept { hostPpq = beat; }
    bool isHostPlaying() const noexcept { return source == Host && hostPlaying; }
    bool isRunning() const noexcept { return source == Host ? hostPlaying : source == Midi && midiRunning; }
    unsigned jumps() const noexcept { return jumpCount; }   // grows when the position moves unexpectedly

    // Host position at the start of the next audio block.
    void setHost (double bpm, double ppq, bool isPlaying) noexcept { hostBpm = clamp (bpm, 1.0, 1000.0); hostPpq = ppq; hostPlaying = isPlaying; }

    void beginBlock (int src, double internalBpm) noexcept
    {
        source = src;
        if (source == Host)          { tempo = hostBpm; if (hostPlaying) { if (std::abs (hostPpq - beat) > 0.02) ++jumpCount; beat = hostPpq; } }
        else if (source == Internal) tempo = internalBpm;
        else                         tempo = midiBpm;
    }

    void setInternalTempo (double bpm) noexcept { if (source == Internal) tempo = bpm; }

    void midiTick() noexcept
    {
        if (history > 0) times[(size_t) (head = (head + 1) % kHistory)] = now; else { head = 0; times[0] = now; }
        history = std::min (history + 1, (int) kHistory);
        if (history > 1)
        {
            // Average over up to one beat, which removes the jitter of single ticks.
            const int span = history - 1;
            const double dt = now - times[(size_t) ((head - span + kHistory) % kHistory)];
            if (dt > 0) midiBpm = clamp (60.0 * fs * span / (24.0 * dt), 10.0, 400.0);
        }
        if (midiRunning) ++ticks;
        if (source == Midi) { tempo = midiBpm; if (midiRunning) beat = ticks / 24.0; }
    }
    void midiStart() noexcept    { ticks = -1; midiRunning = true; history = 0; ++jumpCount; if (source == Midi) beat = 0; }   // the next tick is beat zero
    void midiContinue() noexcept { midiRunning = true; history = 0; }
    void midiStop() noexcept     { midiRunning = false; }

    void advance (int n) noexcept
    {
        now += n;
        double next = beat + n * tempo / (60.0 * fs);
        if (source == Midi && midiRunning && ticks >= 0) next = std::min (next, (ticks + 1) / 24.0);   // wait for a late tick
        beat = next;
    }

    double beats() const noexcept { return beat; }
    double bpm() const noexcept { return tempo; }

    // Length of a tempo division in beats; order as in QE_DIVISIONS.
    static double divisionBeats (int i) noexcept
    {
        if (i < 3) return 32.0 / (1 << i);
        const int k = (i - 3) / 3, type = (i - 3) % 3;
        return 4.0 / (1 << k) * (type == 1 ? 2.0 / 3.0 : type == 2 ? 1.5 : 1.0);
    }

private:
    static constexpr int kHistory = 25;
    std::array<double, kHistory> times {};
    double fs = 48000, beat = 0, tempo = 120, hostBpm = 120, hostPpq = 0, midiBpm = 120, now = 0;
    long long ticks = -1;
    unsigned jumpCount = 0;
    int history = 0, head = 0, source = Host;
    bool hostPlaying = false, midiRunning = false;
};
} // namespace qe
