#pragma once
#include "../Core/Math.h"

namespace qe
{
// ADSR / ADR generator with exponential segments.
// Attack: time to reach full level from zero. Decay and release: time to fall 60 dB.
class VoiceEnvelope
{
public:
    struct Settings
    {
        double a = 0.005, d = 0.5, s = 0.8, r = 0.3, amount = 1, vel = 0.5;
        bool adr = false, retrig = false, legato = false, loop = false, invert = false;
    };
    enum class Stage { Idle, Restart, Attack, Decay, Hold, Release };

    void setSampleRate (double sr) noexcept { fs = sr; restartStep = 1.0 / (0.0015 * fs); set (cfg, true); }

    void set (const Settings& s, bool force = false) noexcept
    {
        if (force || s.a != cfg.a) aC = std::exp (std::log (kOver / (1 + kOver)) / (std::max (s.a, 0.0002) * fs));
        if (force || s.d != cfg.d) dC = std::exp (-kLn1000 / (std::max (s.d, 0.0005) * fs));
        if (force || s.r != cfg.r) rC = std::exp (-kLn1000 / (std::max (s.r, 0.0005) * fs));
        cfg = s;
    }

    // overlapped: another key was already held (mono modes).
    void noteOn (double velocity, bool overlapped) noexcept
    {
        gate = true;
        velGain = lerp (1.0, velocity, cfg.vel);
        if (overlapped && cfg.legato && stage != Stage::Idle && stage != Stage::Release) return;
        // Retrigger restarts from zero through a 1.5 ms fade; otherwise attack from the current level.
        stage = cfg.retrig && level > 0.0 ? Stage::Restart : Stage::Attack;
        fade = 1.0;
    }

    void noteOff() noexcept { gate = false; if (stage != Stage::Idle) { stage = Stage::Release; relStart = level; } }
    void kill() noexcept { gate = false; stage = Stage::Idle; level = 0; fade = 1; }

    double process() noexcept
    {
        switch (stage)
        {
            case Stage::Restart:
                level = std::max (0.0, level - restartStep);
                if (level <= 0.0) stage = Stage::Attack;
                break;
            case Stage::Attack:
                level = (1 + kOver) - ((1 + kOver) - level) * aC;
                if (level >= 1.0) { level = 1.0; stage = Stage::Decay; }
                break;
            case Stage::Decay:
            {
                const double target = cfg.adr ? 0.0 : cfg.s;
                level = target + (level - target) * dC;
                if (std::abs (level - target) < 1e-3)
                {
                    if (cfg.loop) stage = Stage::Attack;
                    else if (! cfg.adr) stage = Stage::Hold;
                    else if (level < kFloor) { level = 0; stage = Stage::Idle; }
                }
                break;
            }
            case Stage::Hold:
                level += (cfg.s - level) * 0.002;   // follows sustain changes without steps
                break;
            case Stage::Release:
                level *= rC;
                if (level < kFloor) { level = 0; stage = Stage::Idle; }
                break;
            default: break;
        }
        return level;
    }

    // Modulation output, -1..1.
    double modulation() const noexcept { const double v = level * cfg.amount * velGain; return cfg.invert ? -v : v; }

    // Gain output, never negative. Inverted: loud when the envelope is low, silent after release.
    double gain() noexcept
    {
        if (! cfg.invert) return level * cfg.amount * velGain;
        if (! gate) fade = stage == Stage::Release && relStart > 1e-3 ? std::min (fade, level / relStart) : std::max (0.0, fade - restartStep * 0.3);
        return (1.0 - level) * fade * cfg.amount * velGain;
    }

    bool finished() const noexcept { return stage == Stage::Idle && ! (cfg.invert && (gate || fade > 0.0)); }
    double getLevel() const noexcept { return level; }
    Stage getStage() const noexcept { return stage; }

private:
    static constexpr double kOver = 0.2, kLn1000 = 6.907755278982137, kFloor = 1e-4;
    Settings cfg;
    Stage stage = Stage::Idle;
    double fs = 48000, level = 0, aC = 0, dC = 0, rC = 0, velGain = 1, relStart = 1, fade = 1, restartStep = 0.01;
    bool gate = false;
};
} // namespace qe
