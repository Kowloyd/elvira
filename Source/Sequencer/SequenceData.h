#pragma once
#include "../Modulation/Lfo.h"
#include <array>

namespace qe
{
constexpr int kMaxSteps = 32;

struct SequenceStep
{
    bool on = true;            // off: the step is silent and changes nothing
    bool gate = false;         // a note sounds; without it only the modulation value is sent
    bool accent = false, glide = false;
    int note = 60;
    float pitch = 0;           // semitones added to the note, for microtonal steps
    float length = 0.6f;       // share of the step
    float velocity = 0.75f, probability = 1, mod = 0;   // mod: -1..1
    int ratchet = 1;           // 1-8 repeats inside the step
};

struct Sequence { std::array<SequenceStep, kMaxSteps> steps; };

// All eight sequences. Copied as a whole to the audio thread.
struct SequencePatch { std::array<Sequence, 8> seq; };

struct ScaleDef { const char* name; int count; int notes[12]; };
inline constexpr ScaleDef generatorScales[] = {
    { "Minor", 7, { 0, 2, 3, 5, 7, 8, 10 } }, { "Major", 7, { 0, 2, 4, 5, 7, 9, 11 } }, { "Dorian", 7, { 0, 2, 3, 5, 7, 9, 10 } }, { "Phrygian", 7, { 0, 1, 3, 5, 7, 8, 10 } },
    { "Pentatonic", 5, { 0, 3, 5, 7, 10 } }, { "Whole tone", 6, { 0, 2, 4, 6, 8, 10 } }, { "Octatonic", 8, { 0, 1, 3, 4, 6, 7, 9, 10 } }, { "Chromatic", 12, { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11 } } };

// Writes a new musical sequence: strong beats favour chord tones, motion is mostly by step.
inline void generateSequence (Sequence& s, int length, int scaleIndex, int root, double density, uint64_t seed)
{
    Rng r; r.seed (seed);
    const auto& sc = generatorScales[std::clamp (scaleIndex, 0, 7)];
    int degree = 0;
    for (int i = 0; i < kMaxSteps; ++i)
    {
        auto& st = s.steps[(size_t) i];
        if (i >= length) { st = {}; st.note = root; continue; }
        const bool strong = i % 4 == 0;
        const double u = r.uni();
        if (strong && r.uni() < 0.6) { static constexpr int chord[4] = { 0, 2, 4, 0 }; degree = chord[(int) (r.uni() * 4)] + (r.uni() < 0.25 ? sc.count : 0); }
        else degree += u < 0.4 ? 1 : u < 0.8 ? -1 : (int) (r.bi() * 5);
        degree = std::clamp (degree, -sc.count, 2 * sc.count);
        const int oct = (int) std::floor ((double) degree / sc.count);
        st.on = true; st.note = std::clamp (root + 12 * oct + sc.notes[degree - oct * sc.count], 0, 127);
        st.gate = r.uni() < (strong ? std::min (1.0, density * 1.5) : density);
        st.velocity = (float) (0.45 + 0.35 * r.uni() + (strong ? 0.15 : 0));
        st.accent = strong && r.uni() < 0.35;
        st.length = (float) (0.25 + 0.65 * r.uni());
        st.probability = r.uni() < 0.2 ? 0.6f : 1.0f;
        st.ratchet = r.uni() < 0.08 ? 2 + (int) (r.uni() * 2) : 1;
        st.glide = r.uni() < 0.12;
        st.mod = (float) (r.bi() * 0.9); st.pitch = 0;
    }
}
} // namespace qe
