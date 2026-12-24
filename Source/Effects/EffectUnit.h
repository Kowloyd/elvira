#pragma once
#include "DspBlocks.h"
#include "EffectTypes.h"
#include "Shapers.h"

namespace qe
{
struct FxSettings { int type = 0; double p[5] {}; double mix = 0.5, in = 1, out = 1; bool bypass = false; FxTime time; };

// One per-voice effect slot. Holds the state of whichever effect is selected; a change of
// type fades out, clears and fades in. Runs in blocks of at most 32 samples.
class EffectUnit
{
public:
    void prepare (double sampleRate, int index);
    void reset() noexcept;
    void process (const FxSettings&, double* l, double* r, int n) noexcept;
    bool isIdle (const FxSettings& s) const noexcept { return s.type == Fx::Off && active == Fx::Off; }
    int current() const noexcept { return active; }

private:
    void clearState (int nextType) noexcept;
    void render (const FxSettings&, const double* v, double* l, double* r, int n) noexcept;
    void distort (int type, const double* v, double mix, double* l, double* r, int n) noexcept;
    double rate (const FxSettings& s, double hz) const noexcept { return s.time.sync ? 1.0 / s.time.divisionSeconds : hz; }
    double samples (const FxSettings& s, double ms) const noexcept { return clamp (s.time.sync ? s.time.divisionSeconds * fs : ms * 0.001 * fs, 1.0, (double) delay.capacity() - 200); }

    double fs = 48000;
    int id = 0, active = 0;
    double fade = 0, dryLevel = 1, wetLevel = 0, inGain = 1, outGain = 1;
    std::array<double, 5> smooth {};
    bool fresh = true;

    StereoDelay delay;
    Rng rng;
    std::array<double, 4> lfo {};
    std::array<OnePole, 12> filt;
    double time[2] {}, env = 0, fbL = 0, fbR = 0;
    std::array<std::array<double, 2>, 8> ap {};
    Oversampled4 os[2];
    FrequencyShifter shifter[2];
    PitchHeads heads[4];
    Stft stft; SpectralHold hold;
    std::vector<double> binSmooth[2];
    double held[2] {}, holdPhase = 0, subPhase[2] {}, slicePos = 0; int sliceLen = 0, sliceAge = 0, repeatsLeft = 0; bool sliceOn = false, sliceReverse = false;
    long long lastCycle = -1; double cyclePos = 0;
    struct Grain { bool on = false; double pos = 0, inc = 1, age = 0, len = 1, gl = 1, gr = 1; };
    std::array<Grain, 24> grains; double grainWait = 0;
    std::array<double, 4> crossPos {};
};
} // namespace qe
