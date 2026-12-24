#pragma once
#include "../Core/Math.h"

namespace qe
{
// One control of an effect: 0..1 in the parameter, a real unit in the DSP and on screen.
struct FxCtl
{
    enum Unit { None, Percent, Ms, Hz, Semis, Cents, Count };
    const char* name; Unit unit; double lo, hi, def; bool log;
    double value (double p) const noexcept
    {
        p = clamp (p, 0.0, 1.0);
        const double v = log ? lo * std::pow (hi / lo, p) : lo + (hi - lo) * p;
        return unit == Count || unit == Semis ? std::round (v) : v;
    }
};

struct FxDef { const char* name; const char* group; bool sync; FxCtl ctl[5]; };

struct Fx { enum : int { Off, Chorus, Ensemble, Flanger, Phaser, Vibrato, StereoMod, AnalogDelay, DigitalDelay, TapeDelay, PingPong, Multitap, Rhythmic,
    Tube, Fuzz, SoftClip, HardClip, Wavefolder, Bitcrusher, Foldback, FreqShift, SpecFreeze, SpecProcess, Resonator, PitchShift, Octaver, Harmonizer,
    GrainDelay, Glitch, BufferRepeat, Stutter, FeedbackFx, RingMod, Stereoizer, Microshift, StereoSpread, count }; };

#define QE_P(n, d) { n, FxCtl::Percent, 0, 1, d, false }
#define QE_BI(n, d) { n, FxCtl::Percent, -1, 1, d, false }
#define QE_N { "", FxCtl::None, 0, 1, 0, false }
#define QE_TIME(d) { "Time", FxCtl::Ms, 10, 2000, d, true }
// clang-format off
inline constexpr FxDef voiceFx[Fx::count] = {
    { "Off", "", false, { QE_N, QE_N, QE_N, QE_N, QE_N } },
    { "Chorus", "Modulation", true, { { "Rate", FxCtl::Hz, 0.05, 8, 0.5, true }, QE_P ("Depth", 0.5), QE_P ("Tone", 0.8), QE_P ("Width", 1), QE_N } },
    { "Ensemble", "Modulation", true, { { "Rate", FxCtl::Hz, 0.05, 4, 0.5, true }, QE_P ("Depth", 0.5), QE_P ("Shimmer", 0.4), QE_P ("Width", 1), QE_N } },
    { "Flanger", "Modulation", true, { { "Rate", FxCtl::Hz, 0.01, 8, 0.4, true }, QE_P ("Depth", 0.7), QE_BI ("Feedback", 0.8), { "Delay", FxCtl::Ms, 0.2, 10, 0.5, true }, QE_N } },
    { "Phaser", "Modulation", true, { { "Rate", FxCtl::Hz, 0.01, 8, 0.4, true }, QE_P ("Depth", 0.7), QE_P ("Feedback", 0.5), { "Centre", FxCtl::Hz, 100, 6000, 0.5, true }, QE_N } },
    { "Vibrato", "Modulation", true, { { "Rate", FxCtl::Hz, 0.1, 15, 0.7, true }, QE_P ("Depth", 0.3), QE_P ("Drift", 0.1), QE_P ("Stereo", 0), QE_N } },
    { "Stereo Mod", "Modulation", true, { { "Rate", FxCtl::Hz, 0.05, 20, 0.5, true }, QE_P ("Pan", 0.7), QE_P ("Tremolo", 0.3), QE_P ("Shape", 0), QE_N } },
    { "Analog Delay", "Delay", true, { QE_TIME (0.65), QE_P ("Feedback", 0.45), QE_P ("Tone", 0.4), QE_P ("Grit", 0.4), QE_N } },
    { "Digital Delay", "Delay", true, { QE_TIME (0.65), QE_P ("Feedback", 0.4), QE_P ("Tone", 1), QE_BI ("Offset", 0.5), QE_N } },
    { "Tape Delay", "Delay", true, { QE_TIME (0.65), QE_P ("Feedback", 0.5), QE_P ("Wow", 0.35), QE_P ("Age", 0.5), QE_N } },
    { "Ping Pong", "Delay", true, { QE_TIME (0.6), QE_P ("Feedback", 0.5), QE_P ("Tone", 0.8), QE_P ("Width", 1), QE_N } },
    { "Multitap", "Delay", true, { QE_TIME (0.5), QE_P ("Feedback", 0.3), { "Taps", FxCtl::Count, 2, 8, 0.4, false }, QE_BI ("Slope", 0.25), QE_N } },
    { "Rhythmic Delay", "Delay", true, { QE_TIME (0.4), QE_P ("Feedback", 0.35), { "Pattern", FxCtl::Count, 1, 8, 0.3, false }, QE_P ("Tone", 0.8), QE_N } },
    { "Tube", "Distortion", false, { QE_P ("Drive", 0.4), QE_P ("Bias", 0.4), QE_P ("Sag", 0.3), QE_P ("Tone", 0.7), QE_N } },
    { "Fuzz", "Distortion", false, { QE_P ("Drive", 0.6), QE_P ("Gate", 0.1), QE_P ("Octave", 0), QE_P ("Tone", 0.6), QE_N } },
    { "Soft Clip", "Distortion", false, { QE_P ("Drive", 0.4), QE_P ("Bias", 0), QE_P ("Knee", 0.5), QE_P ("Tone", 0.8), QE_N } },
    { "Hard Clip", "Distortion", false, { QE_P ("Drive", 0.4), QE_P ("Bias", 0), QE_P ("Knee", 0), QE_P ("Tone", 0.8), QE_N } },
    { "Wavefolder", "Distortion", false, { QE_P ("Drive", 0.4), QE_P ("Bias", 0), QE_P ("Smooth", 0.5), QE_P ("Tone", 0.8), QE_N } },
    { "Bitcrusher", "Distortion", false, { { "Bits", FxCtl::None, 1, 16, 0.4, false }, { "Rate", FxCtl::Hz, 200, 48000, 0.75, true }, QE_P ("Jitter", 0), QE_P ("Tone", 1), QE_N } },
    { "Foldback", "Distortion", false, { QE_P ("Drive", 0.4), QE_P ("Bias", 0), QE_P ("Threshold", 0.5), QE_P ("Tone", 0.8), QE_N } },
    { "Frequency Shifter", "Spectral", false, { { "Shift", FxCtl::Hz, -1000, 1000, 0.53, false }, { "Fine", FxCtl::Hz, -10, 10, 0.5, false }, QE_P ("Feedback", 0), QE_P ("Stereo", 0), QE_N } },
    { "Spectral Freeze", "Spectral", false, { QE_P ("Freeze", 0), QE_P ("Blur", 0.2), QE_P ("Tone", 1), QE_P ("Fade", 0.3), QE_N } },
    { "Spectral Processor", "Spectral", false, { QE_P ("Gate", 0.2), QE_P ("Smear", 0.3), QE_BI ("Shift", 0.5), QE_BI ("Tilt", 0.5), QE_N } },
    { "Resonator", "Spectral", false, { { "Note", FxCtl::Semis, 24, 96, 0.4, false }, QE_P ("Decay", 0.6), QE_P ("Chord", 0.3), QE_P ("Tone", 0.7), QE_N } },
    { "Pitch Shifter", "Pitch", false, { { "Shift", FxCtl::Semis, -24, 24, 0.75, false }, { "Fine", FxCtl::Cents, -100, 100, 0.5, false }, { "Window", FxCtl::Ms, 15, 120, 0.5, true }, QE_P ("Feedback", 0), QE_N } },
    { "Octaver", "Pitch", false, { QE_P ("One down", 0.7), QE_P ("Two down", 0.2), QE_P ("One up", 0), QE_P ("Tone", 0.5), QE_N } },
    { "Harmonizer", "Pitch", false, { { "Voice 1", FxCtl::Semis, -24, 24, 0.6458, false }, { "Voice 2", FxCtl::Semis, -24, 24, 0.75, false }, { "Detune", FxCtl::Cents, 0, 50, 0.1, false }, QE_P ("Spread", 0.6), QE_N } },
    { "Granular Delay", "Experimental", true, { QE_TIME (0.55), { "Size", FxCtl::Ms, 10, 400, 0.55, true }, { "Pitch", FxCtl::Semis, -24, 24, 0.75, false }, QE_P ("Scatter", 0.4), QE_N } },
    { "Glitch", "Experimental", true, { { "Rate", FxCtl::Hz, 0.5, 30, 0.5, true }, QE_P ("Chance", 0.4), QE_P ("Crush", 0.2), QE_P ("Reverse", 0.3), QE_N } },
    { "Buffer Repeat", "Experimental", true, { QE_TIME (0.35), { "Repeats", FxCtl::Count, 1, 16, 0.2, false }, QE_P ("Decay", 0.2), { "Pitch", FxCtl::Semis, -12, 12, 0.5, false }, QE_N } },
    { "Stutter", "Experimental", true, { { "Rate", FxCtl::Hz, 1, 60, 0.5, true }, QE_P ("Chance", 0.5), QE_P ("Shape", 0.4), QE_P ("Reverse", 0), QE_N } },
    { "Exp. Feedback", "Experimental", false, { QE_P ("Amount", 0.5), { "Delay", FxCtl::Ms, 0.3, 300, 0.5, true }, QE_P ("Chaos", 0.3), QE_P ("Tone", 0.5), QE_N } },
    { "Ring Modulator", "Experimental", false, { { "Frequency", FxCtl::Hz, 1, 5000, 0.6, true }, QE_P ("Wobble", 0), QE_P ("Shape", 0), QE_P ("Stereo", 0.1), QE_N } },
    { "Stereoizer", "Spatial", false, { QE_P ("Amount", 0.7), { "Crossover", FxCtl::Hz, 50, 2000, 0.4, true }, QE_P ("Size", 0.5), QE_P ("Motion", 0.2), QE_N } },
    { "Microshift", "Spatial", false, { { "Detune", FxCtl::Cents, 0, 50, 0.2, false }, { "Delay", FxCtl::Ms, 1, 50, 0.6, true }, QE_P ("Width", 1), QE_P ("Tone", 0.8), QE_N } },
    { "Stereo Spread", "Spatial", false, { { "Width", FxCtl::Percent, 0, 2, 0.75, false }, { "Mono below", FxCtl::Hz, 20, 500, 0.5, true }, { "Haas", FxCtl::Ms, 0, 30, 0, false }, QE_BI ("Rotate", 0.5), QE_N } } };

struct MFx { enum : int { Hall, Shimmer, Dark, Multitap, TapeEcho, SpecDelay, Granular, FreqShift, Chorus, SpecFreeze, Glitch, Network, count }; };

inline constexpr FxDef masterFx[MFx::count] = {
    { "Hall", "Reverb", false, { QE_P ("Size", 0.6), { "Decay", FxCtl::Ms, 300, 30000, 0.5, true }, QE_P ("Tone", 0.6), { "Pre-delay", FxCtl::Ms, 0, 250, 0.08, false }, QE_P ("Motion", 0.4) } },
    { "Shimmer", "Reverb", false, { QE_P ("Size", 0.7), { "Decay", FxCtl::Ms, 500, 40000, 0.6, true }, QE_P ("Shimmer", 0.5), { "Interval", FxCtl::Semis, -12, 24, 0.6667, false }, QE_P ("Tone", 0.6) } },
    { "Dark", "Reverb", false, { QE_P ("Size", 0.85), { "Decay", FxCtl::Ms, 1000, 60000, 0.65, true }, QE_P ("Darkness", 0.6), QE_P ("Motion", 0.5), QE_P ("Low boost", 0.4) } },
    { "Multitap", "Delay", true, { QE_TIME (0.5), QE_P ("Feedback", 0.4), { "Taps", FxCtl::Count, 2, 8, 0.5, false }, QE_P ("Spread", 0.8), QE_P ("Tone", 0.8) } },
    { "Tape Echo", "Delay", true, { QE_TIME (0.65), QE_P ("Feedback", 0.5), QE_P ("Wow", 0.35), QE_P ("Drive", 0.4), QE_P ("Tone", 0.5) } },
    { "Spectral Delay", "Delay", true, { QE_TIME (0.5), QE_P ("Feedback", 0.5), QE_BI ("Tilt", 0.7), QE_P ("Scatter", 0.4), QE_P ("Tone", 0.8) } },
    { "Granular", "Experimental", false, { { "Size", FxCtl::Ms, 15, 800, 0.6, true }, { "Density", FxCtl::Hz, 1, 80, 0.6, true }, { "Pitch", FxCtl::Semis, -24, 24, 0.5, false }, QE_P ("Scatter", 0.5), QE_P ("Feedback", 0.3) } },
    { "Freq Shifter", "Spectral", false, { { "Shift", FxCtl::Hz, -1000, 1000, 0.502, false }, { "Fine", FxCtl::Hz, -10, 10, 0.5, false }, QE_P ("Feedback", 0.3), QE_P ("Stereo", 0.5), { "Delay", FxCtl::Ms, 1, 1000, 0.5, true } } },
    { "Chorus", "Modulation", true, { { "Rate", FxCtl::Hz, 0.02, 6, 0.5, true }, QE_P ("Depth", 0.5), { "Voices", FxCtl::Count, 2, 6, 0.5, false }, QE_P ("Width", 1), QE_P ("Tone", 0.8) } },
    { "Freeze", "Spectral", false, { QE_P ("Freeze", 0), QE_P ("Blur", 0.3), QE_P ("Tone", 1), QE_P ("Fade", 0.4), QE_BI ("Pitch", 0.5) } },
    { "Glitch", "Experimental", true, { { "Rate", FxCtl::Hz, 0.5, 30, 0.5, true }, QE_P ("Chance", 0.4), QE_P ("Crush", 0.2), QE_P ("Reverse", 0.3), QE_P ("Pitch", 0.2) } },
    { "Feedback Net", "Experimental", false, { QE_P ("Feedback", 0.6), QE_P ("Size", 0.5), QE_P ("Chaos", 0.3), QE_P ("Tone", 0.5), QE_P ("Drive", 0.4) } } };
// clang-format on

struct FxTime { double fs = 48000; bool sync = false; double divisionSeconds = 0.5; double beats = 0; double divisionBeats = 1; };
} // namespace qe
