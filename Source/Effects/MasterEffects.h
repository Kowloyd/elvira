#pragma once
#include "EffectUnit.h"
#include "Reverb.h"

namespace qe
{
// The twelve master modules. Switched off, a module costs nothing and passes nothing.
class MasterEffect
{
public:
    void prepare (double sampleRate, int kind);
    void clear() noexcept;
    // Replaces l and r by the wet signal only. The routing adds the dry part.
    void processWet (const double* p, const FxTime&, double* l, double* r, int n) noexcept;

    // Smoothed gains owned by the routing
    double level = 0, inGain = 1, outGain = 1, mix = 0; bool running = false;

private:
    int kind = 0; double fs = 48000; std::array<double, 5> smooth {}; bool fresh = true;
    Reverb reverb; StereoDelay delay; Rng rng;
    std::array<double, 8> lfo {}; std::array<OnePole, 16> filt; double time = 0, env = 0, fbL = 0, fbR = 0;
    FrequencyShifter shifter[2]; Stft stft; SpectralHold hold; PitchHeads heads[2];
    struct Grain { bool on = false; double pos = 0, inc = 1, age = 0, len = 1, gl = 1, gr = 1; }; std::array<Grain, 48> grains; double wait = 0;
    std::vector<std::complex<float>> specL, specR; int specFrames = 0, specPos = 0, specAge = 0; std::vector<float> binRandom;
    long long lastCycle = -1; double cyclePos = 0, slicePos = 0, sliceRatio = 1, held[2] {}, holdPhase = 0; int sliceLen = 0, sliceAge = 0; bool sliceOn = false, sliceReverse = false;
    std::array<double, 4> net {};
};
} // namespace qe
