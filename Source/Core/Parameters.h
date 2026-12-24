#pragma once
// The single definition of every parameter. The engine, host automation, saved
// state, interface and tests are all driven by these tables.
// IDs are permanent: append new entries, never rename or reuse one.

#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace qe
{
constexpr int kNumVoices = 8;

enum class Kind { Float, Int, Bool, Choice };

struct ParamDef
{
    const char* id;
    const char* name;
    double min, max, def;
    double centre;        // value at the middle of the control; 0 = linear
    const char* unit;
    Kind kind;
    const char* choices;  // '|' separated, Choice only
};

// clang-format off
#define QE_ENV_PARAMS(X, P, p, N, A, D, S, R, AMT) \
    X(P##Attack,  p "_attack",  N " Attack",   0.0005, 20.0, A, 0.3, "s", Kind::Float, "") \
    X(P##Decay,   p "_decay",   N " Decay",    0.001,  30.0, D, 0.6, "s", Kind::Float, "") \
    X(P##Sustain, p "_sustain", N " Sustain",  0.0, 1.0, S, 0, "", Kind::Float, "") \
    X(P##Release, p "_release", N " Release",  0.001,  30.0, R, 0.6, "s", Kind::Float, "") \
    X(P##Amount,  p "_amount",  N " Amount",   0.0, 1.0, AMT, 0, "", Kind::Float, "") \
    X(P##Vel,     p "_vel",     N " Velocity", 0.0, 1.0, 0.5, 0, "", Kind::Float, "") \
    X(P##Mode,    p "_mode",    N " Mode",     0, 1, 0, 0, "", Kind::Choice, "ADSR|ADR") \
    X(P##Retrig,  p "_retrig",  N " Retrigger",0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Legato,  p "_legato",  N " Legato",   0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Loop,    p "_loop",    N " Loop",     0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Invert,  p "_invert",  N " Invert",   0, 1, 0, 0, "", Kind::Bool, "")

#define QE_DIVISIONS "8/1|4/1|2/1|1/1|1/1T|1/1D|1/2|1/2T|1/2D|1/4|1/4T|1/4D|1/8|1/8T|1/8D|1/16|1/16T|1/16D|1/32|1/32T|1/32D|1/64|1/64T|1/64D"

// Twelve consecutive entries per LFO; see kLfoParamCount.
#define QE_LFO_PARAMS(X, P, p, N, RATE) \
    X(P##Wave,   p "_wave",   N " Wave", 0, 9, 0, 0, "", Kind::Choice, "Sine|Triangle|Saw|Reverse Saw|Square|Pulse|Random|Sample & Hold|Smooth Random|Drawn") \
    X(P##Rate,   p "_rate",   N " Rate", 0.01, 100, RATE, 1, "Hz", Kind::Float, "") \
    X(P##Sync,   p "_sync",   N " Tempo Sync", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Div,    p "_div",    N " Division", 0, 23, 9, 0, "", Kind::Choice, QE_DIVISIONS) \
    X(P##Depth,  p "_depth",  N " Depth", 0, 1, 1, 0, "", Kind::Float, "") \
    X(P##Phase,  p "_phase",  N " Phase", 0, 1, 0, 0, "", Kind::Float, "") \
    X(P##Offset, p "_offset", N " Offset", -1, 1, 0, 0, "", Kind::Float, "") \
    X(P##Delay,  p "_delay",  N " Delay", 0, 10, 0, 1, "s", Kind::Float, "") \
    X(P##Fade,   p "_fade",   N " Fade In", 0, 10, 0, 1, "s", Kind::Float, "") \
    X(P##Retrig, p "_retrig", N " Retrigger", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Uni,    p "_uni",    N " Unipolar", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(P##Width,  p "_width",  N " Width", 0.02, 0.98, 0.25, 0, "", Kind::Float, "")

#define QE_VOICE_PARAMS(X) \
    /* Oscillator A, primary */ \
    X(aWave,   "a_wave",   "A Wave", 0, 9, 2, 0, "", Kind::Choice, "Sine|Triangle|Saw|Reverse Saw|Square|Pulse|Wavetable|Additive|Wavefold|Harmonic") \
    X(aTable,  "a_table",  "A Table", 0, 5, 0, 0, "", Kind::Choice, "Sweep|Vocal|Metal|Digital|Organ|User") \
    X(aOct,    "a_oct",    "A Octave", -4, 4, 0, 0, "oct", Kind::Int, "") \
    X(aSemi,   "a_semi",   "A Semitone", -12, 12, 0, 0, "st", Kind::Int, "") \
    X(aFine,   "a_fine",   "A Fine", -100, 100, 0, 0, "ct", Kind::Float, "") \
    X(aDetune, "a_detune", "A Detune", -10, 10, 0, 0, "Hz", Kind::Float, "") \
    X(aTrack,  "a_track",  "A Key Track", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(aFreq,   "a_freq",   "A Frequency", 5, 8000, 110, 200, "Hz", Kind::Float, "") \
    X(aPhase,  "a_phase",  "A Phase", 0, 1, 0, 0, "", Kind::Float, "") \
    X(aRand,   "a_rand",   "A Random Phase", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(aLevel,  "a_level",  "A Level", 0, 1, 0.8, 0, "", Kind::Float, "") \
    X(aPan,    "a_pan",    "A Pan", -1, 1, 0, 0, "", Kind::Float, "") \
    X(aPW,     "a_pw",     "A Pulse Width", 0.02, 0.98, 0.5, 0, "", Kind::Float, "") \
    X(aWtPos,  "a_wtpos",  "A Table Position", 0, 1, 0, 0, "", Kind::Float, "") \
    X(aMorph,  "a_morph",  "A Morph", 0, 1, 0, 0, "", Kind::Float, "") \
    X(aHarm,   "a_harm",   "A Harmonics", 0, 1, 0, 0, "", Kind::Float, "") \
    /* Oscillator B, modulation */ \
    X(bWave,   "b_wave",   "B Wave", 0, 4, 0, 0, "", Kind::Choice, "Sine|Triangle|Saw|Square|Wavetable") \
    X(bMode,   "b_mode",   "B Mode", 0, 6, 1, 0, "", Kind::Choice, "Linear FM|Phase Mod|Exp FM|Ring Mod|Sync|Cross Mod|Table Mod") \
    X(bAmount, "b_amount", "B Mod Amount", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bRatio,  "b_ratio",  "B Mod Ratio", 0.125, 16, 1, 2, "x", Kind::Float, "") \
    X(bFRatio, "b_fratio", "B Freq Ratio", 0.5, 2, 1, 1, "x", Kind::Float, "") \
    X(bFeed,   "b_feed",   "B Feedback", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bDepth,  "b_depth",  "B Mod Depth", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bRate,   "b_rate",   "B Mod Rate", 0.01, 40, 0.5, 1, "Hz", Kind::Float, "") \
    X(bPhase,  "b_phase",  "B Phase", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bSync,   "b_sync",   "B Sync Amount", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bOct,    "b_oct",    "B Octave", -4, 4, 0, 0, "oct", Kind::Int, "") \
    X(bSemi,   "b_semi",   "B Semitone", -12, 12, 0, 0, "st", Kind::Int, "") \
    X(bFine,   "b_fine",   "B Fine", -100, 100, 0, 0, "ct", Kind::Float, "") \
    X(bTrack,  "b_track",  "B Key Track", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(bFreq,   "b_freq",   "B Frequency", 5, 8000, 110, 200, "Hz", Kind::Float, "") \
    X(bLevel,  "b_level",  "B Level", 0, 1, 0, 0, "", Kind::Float, "") \
    X(bPan,    "b_pan",    "B Pan", -1, 1, 0, 0, "", Kind::Float, "") \
    /* Oscillator C, experimental */ \
    X(cType,   "c_type",   "C Type", 0, 5, 0, 0, "", Kind::Choice, "Resonator|Noise|Granular|Spectral|Feedback|Additive") \
    X(cOct,    "c_oct",    "C Octave", -4, 4, 0, 0, "oct", Kind::Int, "") \
    X(cSemi,   "c_semi",   "C Semitone", -12, 12, 0, 0, "st", Kind::Int, "") \
    X(cFine,   "c_fine",   "C Fine", -100, 100, 0, 0, "ct", Kind::Float, "") \
    X(cTrack,  "c_track",  "C Key Track", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(cFreq,   "c_freq",   "C Frequency", 5, 8000, 110, 200, "Hz", Kind::Float, "") \
    X(cLevel,  "c_level",  "C Level", 0, 1, 0, 0, "", Kind::Float, "") \
    X(cPan,    "c_pan",    "C Pan", -1, 1, 0, 0, "", Kind::Float, "") \
    X(cNoise,  "c_noise",  "C Noise Type", 0, 4, 0, 0, "", Kind::Choice, "White|Pink|Brown|Digital|Metallic") \
    X(rDecay,  "c_r_decay",   "C Reso Decay", 0.02, 30, 2, 2, "s", Kind::Float, "") \
    X(rDamp,   "c_r_damp",    "C Reso Damping", 0, 1, 0.3, 0, "", Kind::Float, "") \
    X(rExcite, "c_r_excite",  "C Reso Excitation", 0, 1, 0, 0, "", Kind::Float, "") \
    X(rReso,   "c_r_reso",    "C Reso Resonance", 0, 1, 1, 0, "", Kind::Float, "") \
    X(rMat,    "c_r_material","C Reso Material", 0, 1, 0, 0, "", Kind::Float, "") \
    X(rInharm, "c_r_inharm",  "C Reso Inharmonicity", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gSource, "c_g_source",  "C Grain Source", 0, 3, 0, 0, "", Kind::Choice, "Glass|Choir|Machine|Osc A Live") \
    X(gSize,   "c_g_size",    "C Grain Size", 5, 500, 90, 80, "ms", Kind::Float, "") \
    X(gDens,   "c_g_density", "C Grain Density", 1, 120, 24, 20, "Hz", Kind::Float, "") \
    X(gPos,    "c_g_pos",     "C Grain Position", 0, 1, 0.2, 0, "", Kind::Float, "") \
    X(gPitch,  "c_g_pitch",   "C Grain Pitch", -24, 24, 0, 0, "st", Kind::Float, "") \
    X(gRand,   "c_g_random",  "C Grain Random", 0, 1, 0.2, 0, "", Kind::Float, "") \
    X(gEnv,    "c_g_env",     "C Grain Envelope", 0, 3, 0, 0, "", Kind::Choice, "Smooth|Triangle|Pluck|Reverse") \
    X(gSpread, "c_g_spread",  "C Grain Spread", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(sTilt,   "c_s_tilt",    "C Spectral Tilt", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(sBlur,   "c_s_blur",    "C Spectral Blur", 0, 1, 0.2, 0, "", Kind::Float, "") \
    X(sPeak,   "c_s_peak",    "C Spectral Peak", 0, 1, 0, 0, "", Kind::Float, "") \
    X(sStretch,"c_s_stretch", "C Spectral Stretch", 0, 1, 0, 0, "", Kind::Float, "") \
    X(fAmount, "c_f_amount",  "C Feedback Amount", 0, 1, 0.3, 0, "", Kind::Float, "") \
    X(fTone,   "c_f_tone",    "C Feedback Tone", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(dPart,   "c_d_partials","C Additive Partials", 1, 32, 16, 0, "", Kind::Int, "") \
    X(dTilt,   "c_d_tilt",    "C Additive Tilt", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(dOdd,    "c_d_odd",     "C Additive Odd/Even", -1, 1, 0, 0, "", Kind::Float, "") \
    /* Oscillator routing */ \
    X(route,   "osc_route",   "Osc Routing", 0, 3, 0, 0, "", Kind::Choice, "Parallel|Serial A>B>C|Hybrid A>B + C|Cross Mod") \
    X(lAB,     "link_ab",     "Link A>B", 0, 1, 0, 0, "", Kind::Float, "") \
    X(lBC,     "link_bc",     "Link B>C", 0, 1, 0, 0, "", Kind::Float, "") \
    X(lCA,     "link_ca",     "Link C>A", 0, 1, 0, 0, "", Kind::Float, "") \
    X(lAC,     "link_ac",     "Link A>C", 0, 1, 0, 0, "", Kind::Float, "") \
    /* Voice mixer and glide */ \
    X(vOn,     "v_on",     "Enabled", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(vLevel,  "v_level",  "Level", 0, 1, 0.8, 0, "", Kind::Float, "") \
    X(vPan,    "v_pan",    "Pan", -1, 1, 0, 0, "", Kind::Float, "") \
    X(vTune,   "v_tune",   "Tune", -12, 12, 0, 0, "st", Kind::Float, "") \
    X(glide,   "v_glide",  "Glide Time", 0, 5, 0.1, 0.5, "s", Kind::Float, "") \
    X(glideMode,"v_glidemode","Glide Mode", 0, 2, 0, 0, "", Kind::Choice, "Off|Always|Legato") \
    /* Voice filter */ \
    X(fType,   "f_type",   "Filter Type", 0, 9, 1, 0, "", Kind::Choice, "Low Pass 12|Low Pass 24|Low Pass 36|High Pass|Band Pass|Notch|Comb|Formant|Ladder|State Variable") \
    X(fCut,    "f_cutoff", "Filter Cutoff", 20, 20000, 20000, 640, "Hz", Kind::Float, "") \
    X(fRes,    "f_reso",   "Filter Resonance", 0, 1, 0.1, 0, "", Kind::Float, "") \
    X(fDrive,  "f_drive",  "Filter Drive", 0, 1, 0, 0, "", Kind::Float, "") \
    X(fSat,    "f_sat",    "Filter Saturation", 0, 1, 0.1, 0, "", Kind::Float, "") \
    X(fEnv,    "f_env",    "Filter Env Amount", -8, 8, 0, 0, "oct", Kind::Float, "") \
    X(fKey,    "f_key",    "Filter Key Track", 0, 1, 0, 0, "", Kind::Float, "") \
    X(fSlope,  "f_slope",  "Filter Slope", 0, 2, 0, 0, "", Kind::Choice, "12 dB|24 dB|36 dB") \
    X(fStereo, "f_stereo", "Filter Stereo", -1, 1, 0, 0, "", Kind::Float, "") \
    X(fMorph,  "f_morph",  "Filter Character", 0, 1, 0, 0, "", Kind::Float, "") \
    /* Envelopes */ \
    QE_ENV_PARAMS(X, ae, "ae", "Amp Env",    0.005, 0.5, 0.8, 0.3, 1.0) \
    QE_ENV_PARAMS(X, fe, "fe", "Filter Env", 0.005, 0.5, 0.3, 0.4, 1.0) \
    QE_ENV_PARAMS(X, me, "me", "Mod Env",    0.005, 0.5, 0.0, 0.4, 0.0) \
    X(meDest,  "me_dest",  "Mod Env Target", 0, 9, 1, 0, "", Kind::Choice, "All Pitch|B Mod Amount|A Pitch|A Table Position|A Pulse Width|A Harmonics|A Morph|Filter Resonance|C Pitch|C Level") \
    /* Modulation generators (version 0.3) */ \
    QE_LFO_PARAMS(X, l1, "l1", "LFO 1", 1.0) \
    QE_LFO_PARAMS(X, l2, "l2", "LFO 2", 0.2) \
    X(rndRate,   "rnd_rate",   "Random Rate", 0.02, 100, 2, 2, "Hz", Kind::Float, "") \
    X(rndSmooth, "rnd_smooth", "Random Smoothness", 0, 1, 0.5, 0, "", Kind::Float, "") \
    X(shSource,  "sh_source",  "S&H Input", 0, 7, 0, 0, "", Kind::Choice, "Noise|LFO 1|LFO 2|Mod Env|Osc A|Osc B|Osc C|Voice Out") \
    X(shRate,    "sh_rate",    "S&H Rate", 0.02, 100, 4, 4, "Hz", Kind::Float, "") \
    X(folAttack, "fol_attack", "Follower Attack", 0.001, 1, 0.01, 0.05, "s", Kind::Float, "") \
    X(folRelease,"fol_release","Follower Release", 0.005, 5, 0.2, 0.3, "s", Kind::Float, "") \
    /* Sequencer of this voice (version 0.4) */ \
    X(sqOn,      "sq_on",      "Seq On", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(sqMode,    "sq_mode",    "Seq Mode", 0, 6, 0, 0, "", Kind::Choice, "Forward|Reverse|Ping Pong|Random|Pendulum|Euclidean|Polymetric") \
    X(sqLength,  "sq_length",  "Seq Length", 1, 32, 16, 0, "", Kind::Int, "") \
    X(sqDiv,     "sq_div",     "Seq Division", 0, 23, 15, 0, "", Kind::Choice, QE_DIVISIONS) \
    X(sqSync,    "sq_sync",    "Seq Tempo Sync", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(sqRate,    "sq_rate",    "Seq Free Rate", 0.05, 50, 4, 4, "Hz", Kind::Float, "") \
    X(sqSwing,   "sq_swing",   "Seq Swing", 0, 1, 0, 0, "", Kind::Float, "") \
    X(sqProb,    "sq_prob",    "Seq Probability", 0, 1, 1, 0, "", Kind::Float, "") \
    X(sqSkip,    "sq_skip",    "Seq Random Skip", 0, 1, 0, 0, "", Kind::Float, "") \
    X(sqVar,     "sq_var",     "Seq Variation", 0, 1, 0, 0, "", Kind::Float, "") \
    X(sqGate,    "sq_gate",    "Seq Gate Scale", 0.05, 2, 1, 0, "x", Kind::Float, "") \
    X(sqRepeat,  "sq_repeat",  "Seq Step Repeat", 1, 8, 1, 0, "", Kind::Int, "") \
    X(sqTrans,   "sq_trans",   "Seq Transpose", -36, 36, 0, 0, "st", Kind::Int, "") \
    X(sqPulses,  "sq_pulses",  "Seq Pulses", 1, 32, 5, 0, "", Kind::Int, "") \
    X(sqRotate,  "sq_rotate",  "Seq Rotate", 0, 31, 0, 0, "", Kind::Int, "") \
    X(sqTarget,  "sq_target",  "Seq Plays", 0, 9, 0, 0, "", Kind::Choice, "Own voice|Voice 1|Voice 2|Voice 3|Voice 4|Voice 5|Voice 6|Voice 7|Voice 8|Free voices") \
    X(sqKeys,    "sq_keys",    "Seq Keyboard", 0, 2, 0, 0, "", Kind::Choice, "Ignore|Transpose|Gate + Transpose") \
    X(vArp,      "v_arp",      "In Arpeggiator", 0, 1, 1, 0, "", Kind::Bool, "")

#define QE_GLOBAL_PARAMS(X) \
    X(gMode,     "g_mode",      "Play Mode", 0, 2, 0, 0, "", Kind::Choice, "Poly|Mono|Unison") \
    X(gPoly,     "g_poly",      "Voices", 1, 8, 8, 0, "", Kind::Int, "") \
    X(gSteal,    "g_steal",     "Voice Stealing", 0, 3, 0, 0, "", Kind::Choice, "Oldest|Quietest|Keep Lowest|Off") \
    X(gPriority, "g_priority",  "Mono Priority", 0, 2, 0, 0, "", Kind::Choice, "Last|Low|High") \
    X(gUniDet,   "g_unidetune", "Unison Detune", 0, 100, 18, 0, "ct", Kind::Float, "") \
    X(gUniSpread,"g_unispread", "Unison Spread", 0, 1, 0.7, 0, "", Kind::Float, "") \
    X(gBend,     "g_bend",      "Bend Range", 0, 48, 2, 0, "st", Kind::Int, "") \
    X(gMpe,      "g_mpe",       "MPE", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(gMpeBend,  "g_mpebend",   "MPE Bend Range", 0, 96, 48, 0, "st", Kind::Int, "") \
    X(gWheelB,   "g_wheel_b",   "Wheel > B Amount", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gPressCut, "g_press_cut", "Pressure > Cutoff", 0, 6, 0, 0, "oct", Kind::Float, "") \
    X(gSlideWt,  "g_slide_wt",  "Slide > Table", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gQuality,  "g_quality",   "Quality", 0, 3, 1, 0, "", Kind::Choice, "Eco|Normal|High|Ultra") \
    X(gTune,     "g_tune",      "Tuning A4", 400, 480, 440, 0, "Hz", Kind::Float, "") \
    X(gVolume,   "g_volume",    "Volume", -60, 12, 0, -12, "dB", Kind::Float, "") \
    X(gClock,    "g_clock",     "Clock Source", 0, 2, 0, 0, "", Kind::Choice, "Host|MIDI Clock|Internal") \
    X(gBpm,      "g_bpm",       "Internal Tempo", 20, 300, 120, 0, "BPM", Kind::Float, "") \
    X(gMacro1,   "g_macro1",    "Macro 1", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gMacro2,   "g_macro2",    "Macro 2", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gMacro3,   "g_macro3",    "Macro 3", 0, 1, 0, 0, "", Kind::Float, "") \
    X(gMacro4,   "g_macro4",    "Macro 4", 0, 1, 0, 0, "", Kind::Float, "") \
    QE_LFO_PARAMS(X, gl1, "g_l1", "Global LFO 1", 0.1) \
    QE_LFO_PARAMS(X, gl2, "g_l2", "Global LFO 2", 0.5) \
    X(gPlay,     "g_play",      "Sequencer Play", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(gFollow,   "g_follow",    "Sequencer Follows Host", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(gMidiOut,  "g_midi_out",  "MIDI Output", 0, 2, 0, 0, "", Kind::Choice, "Off|Arpeggiator|Arp + Sequencers") \
    X(arOn,      "ar_on",       "Arp On", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(arMode,    "ar_mode",     "Arp Mode", 0, 6, 0, 0, "", Kind::Choice, "Up|Down|Up/Down|Random|As Played|Chord|Order Random") \
    X(arDiv,     "ar_div",      "Arp Division", 0, 23, 15, 0, "", Kind::Choice, QE_DIVISIONS) \
    X(arSync,    "ar_sync",     "Arp Tempo Sync", 0, 1, 1, 0, "", Kind::Bool, "") \
    X(arRate,    "ar_rate",     "Arp Free Rate", 0.05, 50, 8, 4, "Hz", Kind::Float, "") \
    X(arOct,     "ar_oct",      "Arp Octaves", 1, 4, 1, 0, "", Kind::Int, "") \
    X(arGate,    "ar_gate",     "Arp Gate", 0.02, 1, 0.5, 0, "", Kind::Float, "") \
    X(arSwing,   "ar_swing",    "Arp Swing", 0, 1, 0, 0, "", Kind::Float, "") \
    X(arAccent,  "ar_accent",   "Arp Accent Every", 0, 16, 0, 0, "", Kind::Int, "") \
    X(arVel,     "ar_vel",      "Arp Velocity", 0, 1, 0, 0, "", Kind::Float, "") \
    X(arProb,    "ar_prob",     "Arp Probability", 0, 1, 1, 0, "", Kind::Float, "") \
    X(arRatchet, "ar_ratchet",  "Arp Ratchet", 1, 8, 1, 0, "", Kind::Int, "") \
    X(arRepeat,  "ar_repeat",   "Arp Note Repeat", 1, 8, 1, 0, "", Kind::Int, "") \
    X(arBack,    "ar_back",     "Arp Direction", 0, 1, 0, 0, "", Kind::Choice, "Normal|Backward") \
    X(arHold,    "ar_hold",     "Arp Hold", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(arLatch,   "ar_latch",    "Arp Latch", 0, 1, 0, 0, "", Kind::Bool, "") \
    X(arTrans,   "ar_trans",    "Arp Transpose", -36, 36, 0, 0, "st", Kind::Int, "") \
    X(arSeq,     "ar_seq",      "Arp From Sequencer 1", 0, 2, 0, 0, "", Kind::Choice, "Off|Transpose|Rhythm")
// clang-format on

#define QE_ENUM(e, ...) e,
#define QE_DEF(e, id, name, mn, mx, df, ce, un, kd, ch) ParamDef { id, name, mn, mx, df, ce, un, kd, ch },

struct VP { enum : int { QE_VOICE_PARAMS (QE_ENUM) count }; };
struct GP { enum : int { QE_GLOBAL_PARAMS (QE_ENUM) count }; };

inline constexpr std::array<ParamDef, VP::count> voiceParams { { QE_VOICE_PARAMS (QE_DEF) } };
inline constexpr std::array<ParamDef, GP::count> globalParams { { QE_GLOBAL_PARAMS (QE_DEF) } };

#undef QE_ENUM
#undef QE_DEF

constexpr int kEnvParamCount = 11;  // consecutive entries per envelope
constexpr int kLfoParamCount = 12;  // consecutive entries per LFO

// Plain snapshot of all values, owned by the audio thread.
struct ParamSnapshot
{
    std::array<std::array<double, VP::count>, kNumVoices> voice {};
    std::array<double, GP::count> global {};

    ParamSnapshot() { reset(); }

    void reset()
    {
        for (auto& v : voice)
            for (int i = 0; i < VP::count; ++i) v[(size_t) i] = voiceParams[(size_t) i].def;
        for (int i = 0; i < GP::count; ++i) global[(size_t) i] = globalParams[(size_t) i].def;
    }

    void setAllVoices (int p, double value) { for (auto& v : voice) v[(size_t) p] = value; }
};

inline std::vector<std::string> splitChoices (const char* s)
{
    std::vector<std::string> out (1);
    for (; *s; ++s) { if (*s == '|') out.emplace_back(); else out.back() += *s; }
    return out;
}
} // namespace qe
